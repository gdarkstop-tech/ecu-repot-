// Xbox BLE report decoding and the two-controller hub (pairing policy, players, driving, e-stop).
#include <math.h>
#include <string.h>
#include <unity.h>

#include "pad_hub.h"
#include "xbox_report.h"

using namespace robot;

void setUp() {}
void tearDown() {}

// A 16-byte main report as the controller sends it.
struct Report {
  uint8_t b[16];
  Report() {
    memset(b, 0, sizeof(b));
    stick(0, 0x8000);
    stick(2, 0x8000);
    stick(4, 0x8000);
    stick(6, 0x8000);
  }
  Report& stick(int at, uint16_t v) {
    b[at] = v & 0xFF;
    b[at + 1] = v >> 8;
    return *this;
  }
};

// ------------------------------------------------------------------ decoding
void test_neutral_report_is_centred() {
  GamepadState s;
  Report r;
  TEST_ASSERT_TRUE(parseXboxMain(r.b, 16, s));
  TEST_ASSERT_TRUE(s.connected);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0, s.lx);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0, s.ly);
  TEST_ASSERT_EQUAL_FLOAT(0, s.lt);
  TEST_ASSERT_EQUAL_HEX32(0, s.buttons);
}

void test_sticks_triggers_and_up_is_positive() {
  GamepadState s;
  Report r;
  r.stick(0, 65535).stick(2, 0).stick(4, 0).stick(6, 65535).stick(8, 1023).stick(10, 512);
  TEST_ASSERT_TRUE(parseXboxMain(r.b, 16, s));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, s.lx);   // right
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, s.ly);   // raw 0 = pushed up -> +1
  TEST_ASSERT_FLOAT_WITHIN(0.001f, -1.0f, s.rx);  // left
  TEST_ASSERT_FLOAT_WITHIN(0.001f, -1.0f, s.ry);  // down
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, s.lt);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.5f, s.rt);
  r.stick(8, 0xFFFF);  // the 6 padding bits are ignored
  TEST_ASSERT_TRUE(parseXboxMain(r.b, 16, s));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, s.lt);
}

void test_buttons_and_dpad() {
  GamepadState s;
  Report r;
  r.b[13] = 0x01 | 0x02 | 0x08 | 0x10 | 0x40 | 0x80;
  r.b[14] = 0x04 | 0x08 | 0x10 | 0x20 | 0x40;
  r.b[15] = 0x01;
  r.b[12] = 2;  // up-right
  TEST_ASSERT_TRUE(parseXboxMain(r.b, 16, s));
  uint32_t want = kPadA | kPadB | kPadX | kPadY | kPadLB | kPadRB | kPadView | kPadMenu | kPadXbox | kPadLS |
                  kPadRS | kPadShare | kPadUp | kPadRight;
  TEST_ASSERT_EQUAL_HEX32(want, s.buttons);
  const uint32_t hats[9] = {0,       kPadUp,  kPadUp | kPadRight, kPadRight, kPadDown | kPadRight,
                            kPadDown, kPadDown | kPadLeft, kPadLeft, kPadUp | kPadLeft};
  for (uint8_t h = 0; h <= 8; h++) {
    Report q;
    q.b[12] = h;
    parseXboxMain(q.b, 16, s);
    TEST_ASSERT_EQUAL_HEX32(hats[h], s.buttons);
  }
  Report q;
  q.b[12] = 15;  // out-of-range hat = centred
  parseXboxMain(q.b, 16, s);
  TEST_ASSERT_EQUAL_HEX32(0, s.buttons);
}

void test_lengths_report_id_prefix_and_garbage() {
  GamepadState s;
  Report r;
  r.b[13] = 0x01;
  uint8_t with[17];
  with[0] = 0x01;
  memcpy(with + 1, r.b, 16);
  TEST_ASSERT_TRUE(parseXboxMain(with, 17, s));  // stack included the report id
  TEST_ASSERT_EQUAL_HEX32(kPadA, s.buttons);
  TEST_ASSERT_FALSE(parseXboxMain(r.b, 15, s));
  TEST_ASSERT_FALSE(parseXboxMain(r.b, 0, s));
  TEST_ASSERT_FALSE(parseXboxMain(nullptr, 16, s));
  uint8_t big[40] = {0};
  TEST_ASSERT_FALSE(parseXboxMain(big, 40, s));
}

void test_decoder_merges_the_1708_xbox_button_report() {
  XboxDecoder d;
  GamepadState s;
  uint8_t home = 0x01;
  TEST_ASSERT_FALSE(d.feed(2, &home, 1, s));  // no main report yet
  Report r;
  r.b[13] = 0x01;
  TEST_ASSERT_TRUE(d.feed(1, r.b, 16, s));
  TEST_ASSERT_EQUAL_HEX32(kPadA | kPadXbox, s.buttons);  // home held from report 2
  home = 0;
  TEST_ASSERT_TRUE(d.feed(2, &home, 1, s));
  TEST_ASSERT_EQUAL_HEX32(kPadA, s.buttons);
  uint8_t battery = 80;
  TEST_ASSERT_FALSE(d.feed(4, &battery, 1, s));  // battery report: not input
  TEST_ASSERT_EQUAL_UINT32(1, d.mainReports());
}

// ------------------------------------------------------------------ hub
static GamepadState stick(float x, float y, uint32_t buttons = 0) {
  GamepadState s;
  s.connected = true;
  s.lx = x;
  s.ly = y;
  s.buttons = buttons;
  return s;
}

struct Rig {
  PadHub hub;
  MotorSafety safety;
  DistanceMonitor range;
  uint32_t t = 1000;
  PadAct acts[8];
  int n = 0;
  Rig() {
    safety.begin(0);
    safety.finishInit(0);
    safety.setAuthorized(true, 0);
    range.setPresent(true);
    for (int i = 0; i < 3; i++) range.onReading(900, t += 10);
  }
  WheelCmd step(uint32_t ms = 20, OpMode mode = OpMode::Driving) {
    t += ms;
    range.onReading(900, t);
    n = hub.tick(t, mode, &safety, acts, 8);
    return safety.update(t, &range);
  }
  WheelCmd hold(uint64_t addr, GamepadState s, uint32_t ms, OpMode mode = OpMode::Driving) {
    WheelCmd w;
    for (uint32_t e = 0; e < ms; e += 20) {
      hub.onReport(addr, s, t + 20);
      w = step(20, mode);
    }
    return w;
  }
};

void test_pairing_needs_the_window_but_bonded_controllers_reconnect() {
  Rig r;
  TEST_ASSERT_EQUAL(0, r.hub.onConnected(0xA1, false, r.t, &r.safety));  // stranger, window closed
  r.hub.openPairing(r.t);
  TEST_ASSERT_TRUE(r.hub.pairingOpen(r.t));
  TEST_ASSERT_EQUAL(1, r.hub.onConnected(0xA1, false, r.t, &r.safety));
  TEST_ASSERT_TRUE(r.hub.pairingOpen(r.t));                       // still open for a second one
  TEST_ASSERT_EQUAL(2, r.hub.onConnected(0xB2, false, r.t, &r.safety));
  TEST_ASSERT_FALSE(r.hub.pairingOpen(r.t));                      // both slots used: closed
  r.hub.onDisconnected(0xA1, r.t, &r.safety);
  TEST_ASSERT_FALSE(r.hub.acceptConnection(0xC3, true, r.t));     // player 1's slot stays reserved
  TEST_ASSERT_EQUAL(1, r.hub.onConnected(0xA1, true, r.t, &r.safety));  // same number back
  PadHub fresh;  // after a reboot: a bonded controller is accepted without a pairing window
  TEST_ASSERT_TRUE(fresh.acceptConnection(0xA1, true, r.t));
  TEST_ASSERT_FALSE(fresh.acceptConnection(0xEE, false, r.t));
  r.hub.openPairing(r.t, 1000);
  r.step(1200);
  TEST_ASSERT_FALSE(r.hub.pairingOpen(r.t));  // the window closes by itself
}

void test_player1_drives_player2_never_does() {
  Rig r;
  r.hub.openPairing(r.t);
  r.hub.onConnected(0xA1, false, r.t, &r.safety);
  r.hub.onConnected(0xB2, false, r.t, &r.safety);
  r.hold(0xA1, stick(0, 0), 60);  // neutral first
  WheelCmd w = r.hold(0xA1, stick(0, 1), 1200);
  TEST_ASSERT_TRUE(w.left > 0.4f && w.right > 0.4f);
  TEST_ASSERT_EQUAL((int)DriveSource::Pad1, (int)r.safety.owner());
  r.hold(0xA1, stick(0, 0), 900);  // player 1 lets go
  r.hub.onReport(0xB2, stick(0, 1), r.t);
  w = r.hold(0xB2, stick(0, 1), 600);
  TEST_ASSERT_TRUE(w.zero());  // player 2's stick never reaches the wheels
}

void test_no_driving_outside_driving_mode() {
  Rig r;
  r.hub.openPairing(r.t);
  r.hub.onConnected(0xA1, false, r.t, &r.safety);
  r.hold(0xA1, stick(0, 0), 60, OpMode::Menu);
  WheelCmd w = r.hold(0xA1, stick(0, 1), 600, OpMode::Menu);
  TEST_ASSERT_TRUE(w.zero());
}

void test_disconnect_and_silence_stop_the_wheels() {
  Rig r;
  r.hub.openPairing(r.t);
  r.hub.onConnected(0xA1, false, r.t, &r.safety);
  r.hold(0xA1, stick(0, 0), 60);
  r.hold(0xA1, stick(0, 1), 800);
  r.hub.onDisconnected(0xA1, r.t, &r.safety);
  TEST_ASSERT_TRUE(r.step().zero());
  TEST_ASSERT_EQUAL((int)StopReason::Disconnected, (int)r.safety.lastStop());
  // Reconnected: the held stick is refused until it is centred.
  r.hub.onConnected(0xA1, true, r.t, &r.safety);
  TEST_ASSERT_TRUE(r.hold(0xA1, stick(0, 1), 400).zero());
  r.hold(0xA1, stick(0, 0), 60);
  TEST_ASSERT_FALSE(r.hold(0xA1, stick(0, 1), 600).zero());
  // Reports stop arriving while the link stays up: neutral after kReportStaleMs.
  WheelCmd w;
  for (int i = 0; i < 100; i++) w = r.step(20);  // 2 s without a report
  TEST_ASSERT_TRUE(w.zero());
  TEST_ASSERT_TRUE(r.hub.slot(1).stale);
}

void test_estop_from_either_controller_and_deliberate_clear() {
  Rig r;
  r.hub.openPairing(r.t);
  r.hub.onConnected(0xA1, false, r.t, &r.safety);
  r.hub.onConnected(0xB2, false, r.t, &r.safety);
  r.hold(0xA1, stick(0, 0), 60);
  r.hold(0xA1, stick(0, 1), 600);
  r.hub.onReport(0xB2, stick(0, 0, kPadB), r.t);  // player 2 presses B
  TEST_ASSERT_TRUE(r.step().zero());
  TEST_ASSERT_EQUAL((int)SafetyState::EStop, (int)r.safety.state());
  bool sawEStop = false;
  for (int i = 0; i < r.n; i++) sawEStop |= r.acts[i].action == PadAction::EStop && r.acts[i].player == 2;
  TEST_ASSERT_TRUE(sawEStop);
  r.hold(0xA1, stick(0, 1, kPadA), 1500);  // A held but stick pushed: not cleared
  TEST_ASSERT_EQUAL((int)SafetyState::EStop, (int)r.safety.state());
  r.hold(0xA1, stick(0, 0, kPadA), 500);  // too short
  TEST_ASSERT_EQUAL((int)SafetyState::EStop, (int)r.safety.state());
  r.hold(0xA1, stick(0, 0, kPadA), 700);  // a full second with the stick centred
  TEST_ASSERT_NOT_EQUAL((int)SafetyState::EStop, (int)r.safety.state());
}

void test_actions_per_mode_link_stats_and_forget() {
  Rig r;
  r.hub.openPairing(r.t);
  r.hub.onConnected(0xA1, false, r.t, &r.safety);
  r.hub.onReport(0xA1, stick(0, 0, kPadRB), r.t + 10);
  r.step(20, OpMode::Companion);
  TEST_ASSERT_EQUAL(1, r.n);
  TEST_ASSERT_EQUAL((int)PadAction::NextFace, (int)r.acts[0].action);
  r.hub.onReport(0xA1, stick(0, 0, kPadRB), r.t + 10);  // still held: no repeat
  r.step(20, OpMode::Companion);
  TEST_ASSERT_EQUAL(0, r.n);
  r.hub.onReport(0xA1, stick(0, 0), r.t + 300);  // a 300+ ms gap
  TEST_ASSERT_TRUE(r.hub.slot(1).maxGapMs >= 300);
  TEST_ASSERT_EQUAL_UINT32(3, r.hub.slot(1).reports);
  r.hub.setBattery(0xA1, 140);
  TEST_ASSERT_EQUAL(100, r.hub.slot(1).battery);
  r.hub.forgetAll();
  r.hub.closePairing();
  TEST_ASSERT_EQUAL(0, r.hub.connectedCount());
  TEST_ASSERT_FALSE(r.hub.acceptConnection(0xA1, false, r.t));  // must pair again
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_neutral_report_is_centred);
  RUN_TEST(test_sticks_triggers_and_up_is_positive);
  RUN_TEST(test_buttons_and_dpad);
  RUN_TEST(test_lengths_report_id_prefix_and_garbage);
  RUN_TEST(test_decoder_merges_the_1708_xbox_button_report);
  RUN_TEST(test_pairing_needs_the_window_but_bonded_controllers_reconnect);
  RUN_TEST(test_player1_drives_player2_never_does);
  RUN_TEST(test_no_driving_outside_driving_mode);
  RUN_TEST(test_disconnect_and_silence_stop_the_wheels);
  RUN_TEST(test_estop_from_either_controller_and_deliberate_clear);
  RUN_TEST(test_actions_per_mode_link_stats_and_forget);
  return UNITY_END();
}
