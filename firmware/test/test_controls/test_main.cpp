// Controller mapping (portable part) and the hardware action registry.
#include <math.h>
#include <string.h>
#include <unity.h>

#include <ArduinoJson.h>

#include "action_registry.h"
#include "gamepad.h"

using namespace robot;

void setUp() {}
void tearDown() {}

// ------------------------------------------------------------------ gamepad
void test_axes_triggers_and_deadzone() {
  TEST_ASSERT_FLOAT_WITHIN(0.01f, -1.0f, normAxis(0, 0, 65535));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, normAxis(32768, 0, 65535));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.0f, normAxis(65535, 0, 65535));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.0f, normTrigger(1023, 1023));  // Xbox triggers are 10-bit
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, normTrigger(5000, 0));
  TEST_ASSERT_EQUAL_FLOAT(0.0f, axisDeadzone(0.1f, 0.15f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, axisDeadzone(1.0f, 0.15f));  // still reaches full scale
  TEST_ASSERT_TRUE(axisDeadzone(-0.5f, 0.15f) < 0);
  TEST_ASSERT_EQUAL_FLOAT(0.0f, axisDeadzone(NAN, 0.15f));
}

void test_button_edges_trigger_hysteresis_and_disconnect() {
  PadTracker t;
  GamepadState s;
  s.connected = true;
  s.buttons = kPadA;
  PadEdges e = t.update(s);
  TEST_ASSERT_EQUAL_HEX32(kPadA, e.pressed);
  e = t.update(s);  // held: no new press
  TEST_ASSERT_EQUAL_HEX32(0, e.pressed);
  s.buttons = 0;
  s.rt = 0.6f;  // trigger past half-way becomes the RT button
  e = t.update(s);
  TEST_ASSERT_EQUAL_HEX32(kPadA, e.released);
  TEST_ASSERT_EQUAL_HEX32(kPadRT, e.pressed);
  s.rt = 0.45f;  // in the hysteresis band: still held, no chatter
  e = t.update(s);
  TEST_ASSERT_EQUAL_HEX32(0, e.released);
  s.rt = 0.2f;
  e = t.update(s);
  TEST_ASSERT_EQUAL_HEX32(kPadRT, e.released);
  s.buttons = kPadB;
  s.lx = NAN;  // garbage from the radio
  t.update(s);
  TEST_ASSERT_EQUAL_FLOAT(0.0f, s.lx);
  s.connected = false;  // disconnect releases everything
  e = t.update(s);
  TEST_ASSERT_EQUAL_HEX32(kPadB, e.released);
  TEST_ASSERT_EQUAL_HEX32(0, s.buttons);
}

void test_default_mapping_per_mode_and_reconfiguration() {
  PadMapping m;
  TEST_ASSERT_EQUAL((int)PadAction::EStop, (int)m.actionFor(OpMode::Driving, kPadB));
  TEST_ASSERT_EQUAL((int)PadAction::Back, (int)m.actionFor(OpMode::Menu, kPadB));
  TEST_ASSERT_EQUAL((int)PadAction::Back, (int)m.actionFor(OpMode::Game, kPadB));
  TEST_ASSERT_EQUAL((int)PadAction::Select, (int)m.actionFor(OpMode::Menu, kPadA));
  TEST_ASSERT_EQUAL((int)PadAction::MuteToggle, (int)m.actionFor(OpMode::Companion, kPadX));
  TEST_ASSERT_EQUAL((int)PadAction::Camera, (int)m.actionFor(OpMode::Companion, kPadY));
  TEST_ASSERT_EQUAL((int)PadAction::NextFace, (int)m.actionFor(OpMode::Companion, kPadRB));
  TEST_ASSERT_EQUAL((int)PadAction::None, (int)m.actionFor(OpMode::Game, kPadRB));  // free for games
  TEST_ASSERT_EQUAL((int)PadAction::MainMenu, (int)m.actionFor(OpMode::Game, kPadMenu));
  TEST_ASSERT_EQUAL((int)PadAction::ModeSelect, (int)m.actionFor(OpMode::Driving, kPadView));
  TEST_ASSERT_EQUAL((int)PadAction::NavUp, (int)m.actionFor(OpMode::Menu, kPadUp));
  m.bind(OpMode::Game, kPadY, PadAction::None);  // configurable
  TEST_ASSERT_EQUAL((int)PadAction::None, (int)m.actionFor(OpMode::Game, kPadY));
  // Several presses in one frame: the emergency stop is always handled first.
  PadAction out[4];
  int n = m.actions(OpMode::Driving, kPadA | kPadB | kPadX, out, 4);
  TEST_ASSERT_EQUAL(3, n);
  TEST_ASSERT_EQUAL((int)PadAction::EStop, (int)out[0]);
}

void test_player_slots_keep_numbers_and_never_promote_player2() {
  PlayerSlots p;
  TEST_ASSERT_EQUAL(1, p.connect(0xAA));
  TEST_ASSERT_EQUAL(2, p.connect(0xBB));
  TEST_ASSERT_EQUAL(0, p.connect(0xCC));  // only two controllers
  p.disconnect(0xAA);
  TEST_ASSERT_FALSE(p.connected(1));
  TEST_ASSERT_EQUAL(2, p.playerOf(0xBB));  // player 2 stays player 2
  TEST_ASSERT_EQUAL(0, p.connect(0xCC));   // player 1's slot is kept for its controller
  TEST_ASSERT_EQUAL(1, p.connect(0xAA));   // ...which gets it back on reconnect
  p.release(1);
  TEST_ASSERT_EQUAL(1, p.connect(0xCC));
  TEST_ASSERT_EQUAL(2, p.count());
}

// ------------------------------------------------------------------ action registry
static bool parse(const char* json, ActionRequest& r, char* err = nullptr) {
  JsonDocument doc;
  if (deserializeJson(doc, json)) return false;
  char e[32];
  bool ok = parseActionRequest(doc.as<JsonObjectConst>(), r, e, sizeof(e));
  if (err) strcpy(err, e);
  return ok;
}

void test_action_parsing_is_strict() {
  ActionRequest r;
  char err[32];
  TEST_ASSERT_TRUE(parse(R"({"name":"move_robot","direction":"forward","ms":500})", r));
  TEST_ASSERT_EQUAL((int)ActionId::MoveRobot, (int)r.id);
  TEST_ASSERT_EQUAL((int)MoveDir::Forward, (int)r.dir);
  TEST_ASSERT_EQUAL_UINT16(500, r.ms);
  TEST_ASSERT_TRUE(parse(R"({"name":"move_robot","direction":"left","ms":99999})", r));
  TEST_ASSERT_EQUAL_UINT16(kMoveMaxMs, r.ms);  // duration is always bounded
  TEST_ASSERT_TRUE(parse(R"({"name":"open_game","game":"snake"})", r));
  TEST_ASSERT_EQUAL_STRING("snake", r.game);
  TEST_ASSERT_TRUE(parse(R"({"name":"change_expression","expression":"love"})", r));
  TEST_ASSERT_TRUE(parse(R"({"name":"set_volume","volume":40})", r));
  TEST_ASSERT_EQUAL(40, r.volume);
  TEST_ASSERT_TRUE(parse(R"({"name":"stop_robot"})", r));

  TEST_ASSERT_FALSE(parse(R"({"name":"gpio_write","pin":10,"value":1})", r, err));
  TEST_ASSERT_EQUAL_STRING("unknown_action", err);
  TEST_ASSERT_FALSE(parse(R"({"name":"stop_robot","pin":10})", r, err));  // no extra arguments
  TEST_ASSERT_EQUAL_STRING("unexpected_argument", err);
  TEST_ASSERT_FALSE(parse(R"({"name":"move_robot","direction":"up"})", r, err));
  TEST_ASSERT_FALSE(parse(R"({"name":"move_robot","direction":"forward","ms":"long"})", r, err));
  TEST_ASSERT_FALSE(parse(R"({"name":"open_game","game":"doom"})", r, err));
  TEST_ASSERT_FALSE(parse(R"({"name":"change_expression","expression":"error"})", r, err));  // system face
  TEST_ASSERT_FALSE(parse(R"({"name":"set_volume","volume":150})", r, err));
  TEST_ASSERT_FALSE(parse(R"({"name":"set_volume","volume":"loud"})", r, err));
  TEST_ASSERT_FALSE(parse(R"({"volume":10})", r, err));
}

static int g_calls = 0;
static ActionResult okHandler(const ActionRequest&, void* ctx) {
  g_calls++;
  return ActionResult::make(ActionStatus::Success, (const char*)ctx);
}
static ActionResult motorsOff(const ActionRequest&, void*) {
  return ActionResult::make(ActionStatus::Unavailable, "motors_disabled");
}

void test_registry_results_are_explicit() {
  ActionRegistry reg;
  ActionRequest r;
  r.id = ActionId::CapturePhoto;
  ActionResult res = reg.run(r);  // nothing bound: unavailable, never a pretend success
  TEST_ASSERT_EQUAL((int)ActionStatus::Unavailable, (int)res.status);
  TEST_ASSERT_EQUAL_STRING("not_supported", res.code);
  reg.bind(ActionId::SetVolume, okHandler, (void*)"volume_set");
  reg.bind(ActionId::MoveRobot, motorsOff, nullptr);
  r.id = ActionId::SetVolume;
  r.volume = 300;  // a corrupted request is caught again before the handler
  TEST_ASSERT_EQUAL((int)ActionStatus::Rejected, (int)reg.run(r).status);
  TEST_ASSERT_EQUAL(0, g_calls);
  r.volume = 30;
  res = reg.run(r);
  TEST_ASSERT_EQUAL((int)ActionStatus::Success, (int)res.status);
  TEST_ASSERT_EQUAL(1, g_calls);
  r = ActionRequest();
  r.id = ActionId::MoveRobot;
  r.dir = MoveDir::Forward;
  r.ms = 500;
  res = reg.run(r);
  TEST_ASSERT_EQUAL((int)ActionStatus::Unavailable, (int)res.status);
  TEST_ASSERT_EQUAL_STRING("motors_disabled", res.code);
  TEST_ASSERT_EQUAL_STRING("unavailable", toString(res.status));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_axes_triggers_and_deadzone);
  RUN_TEST(test_button_edges_trigger_hysteresis_and_disconnect);
  RUN_TEST(test_default_mapping_per_mode_and_reconfiguration);
  RUN_TEST(test_player_slots_keep_numbers_and_never_promote_player2);
  RUN_TEST(test_action_parsing_is_strict);
  RUN_TEST(test_registry_results_are_explicit);
  return UNITY_END();
}
