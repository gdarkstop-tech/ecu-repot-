// Differential drive, distance monitor and motor safety (all simulated: no hardware outputs).
#include <math.h>
#include <unity.h>

#include "distance_monitor.h"
#include "drive.h"
#include "motor_safety.h"

using namespace robot;

void setUp() {}
void tearDown() {}

static const DriveLimits L;

// ------------------------------------------------------------------ drive mixing
void test_stick_to_wheels() {
  WheelCmd w = wheelsFromStick(0, 1, 0, 0, L);  // full forward, no trigger
  TEST_ASSERT_FLOAT_WITHIN(0.001f, L.normalMax, w.left);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, L.normalMax, w.right);
  w = wheelsFromStick(0, -1, 0, 0, L);  // backward
  TEST_ASSERT_TRUE(w.left < 0 && w.right < 0);
  w = wheelsFromStick(0.6f, 0.8f, 0, 0, L);  // forward + right: left wheel faster
  TEST_ASSERT_TRUE(w.left > w.right && w.right > 0);
  w = wheelsFromStick(-0.6f, 0.8f, 0, 0, L);
  TEST_ASSERT_TRUE(w.right > w.left);
  w = wheelsFromStick(1, 0, 0, 0, L);  // sideways only: rotate in place, wheels opposite
  TEST_ASSERT_TRUE(w.left > 0 && w.right < 0);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, -w.left, w.right);
  TEST_ASSERT_TRUE(w.left <= L.spinMax + 0.001f);
  w = wheelsFromStick(0.1f, 0.1f, 0, 0, L);  // inside the dead zone
  TEST_ASSERT_TRUE(w.zero());
  w = wheelsFromStick(NAN, 1, 0, 0, L);
  TEST_ASSERT_TRUE(w.zero());
}

void test_speed_is_proportional_and_limited_by_triggers() {
  WheelCmd half = wheelsFromStick(0, 0.6f, 0, 0, L), full = wheelsFromStick(0, 1, 0, 0, L);
  TEST_ASSERT_TRUE(half.left > 0 && half.left < full.left);  // proportional
  WheelCmd turbo = wheelsFromStick(0, 1, 0, 1, L);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, L.turboMax, turbo.left);  // RT raises the permitted speed
  WheelCmd precise = wheelsFromStick(0, 1, 1, 1, L);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, L.precisionMax, precise.left);  // LT wins over RT
  for (float x = -1; x <= 1; x += 0.25f)
    for (float y = -1; y <= 1; y += 0.25f) {
      WheelCmd w = wheelsFromStick(x, y, 0, 1, L);
      TEST_ASSERT_TRUE(fabsf(w.left) <= 1.0f && fabsf(w.right) <= 1.0f);
    }
}

void test_acceleration_is_smooth_and_braking_faster() {
  SlewLimiter s;
  WheelCmd target{1, 1};
  s.step(target, 100, L);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, L.accelPerSec * 0.1f, s.value().left);  // 0.16 after 100 ms
  for (int i = 0; i < 20; i++) s.step(target, 50, L);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, s.value().left);
  s.step(WheelCmd(), 100, L);  // release: braking rate
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f - L.decelPerSec * 0.1f, s.value().left);
  s.reset();
  s.jumpTo(WheelCmd{0.3f, 0.3f});
  s.step(WheelCmd{-1, -1}, 50, L);  // reversing: brake to zero first, never jump across
  TEST_ASSERT_TRUE(s.value().left >= 0);
  float before = s.value().left;
  s.step(WheelCmd{1, 1}, 5000, L);  // a stalled loop cannot cause a big jump (dt capped at 200 ms)
  TEST_ASSERT_FLOAT_WITHIN(0.001f, before + L.accelPerSec * 0.2f, s.value().left);
}

// ------------------------------------------------------------------ distance monitor
static DistanceMonitor readyMonitor(uint16_t mm, uint32_t& t) {
  DistanceMonitor d;
  d.setPresent(true);
  for (int i = 0; i < 3; i++) d.onReading(mm, t += 33);
  return d;
}

void test_distance_thresholds_hysteresis_and_median() {
  uint32_t t = 1000;
  DistanceMonitor d = readyMonitor(400, t);
  TEST_ASSERT_EQUAL((int)RangeState::Clear, (int)d.state(t));
  TEST_ASSERT_TRUE(d.forwardSafe(t));
  d.onReading(100, t += 33);  // one stray reading: the median ignores it
  TEST_ASSERT_EQUAL((int)RangeState::Clear, (int)d.state(t));
  d.onReading(120, t += 33);  // a real obstacle
  TEST_ASSERT_EQUAL((int)RangeState::Obstacle, (int)d.state(t));
  TEST_ASSERT_TRUE(d.takeObstacleEdge());
  TEST_ASSERT_FALSE(d.takeObstacleEdge());
  for (int i = 0; i < 3; i++) d.onReading(165, t += 33);  // between 15 and 18 cm: stays an obstacle
  TEST_ASSERT_EQUAL((int)RangeState::Obstacle, (int)d.state(t));
  for (int i = 0; i < 3; i++) d.onReading(190, t += 33);  // above 18 cm: clear
  TEST_ASSERT_EQUAL((int)RangeState::Clear, (int)d.state(t));
  for (int i = 0; i < 3; i++) d.onReading(165, t += 33);  // in the band after clear: stays clear
  TEST_ASSERT_EQUAL((int)RangeState::Clear, (int)d.state(t));
  for (int i = 0; i < 3; i++) d.onReading(10, t += 33);  // too close to measure = obstacle
  TEST_ASSERT_EQUAL((int)RangeState::Obstacle, (int)d.state(t));
  TEST_ASSERT_EQUAL_UINT16(0, d.mm());
}

void test_stale_invalid_and_missing_readings_are_never_clear() {
  uint32_t t = 0;
  DistanceMonitor absent;
  TEST_ASSERT_EQUAL((int)RangeState::Fault, (int)absent.state(t));  // no sensor
  DistanceMonitor d;
  d.setPresent(true);
  TEST_ASSERT_EQUAL((int)RangeState::Unknown, (int)d.state(t));
  TEST_ASSERT_FALSE(d.forwardSafe(t));
  d = readyMonitor(500, t);
  TEST_ASSERT_TRUE(d.forwardSafe(t));
  TEST_ASSERT_FALSE(d.forwardSafe(t + 300));  // no new reading for 300 ms: stale
  TEST_ASSERT_EQUAL((int)RangeState::Stale, (int)d.state(t + 300));
  for (int i = 0; i < 5; i++) d.onReading(DistanceMonitor::kTimeoutRaw, t += 10);  // driver timeouts
  TEST_ASSERT_EQUAL((int)RangeState::Fault, (int)d.state(t));
  d.onReading(500, t += 10);  // recovers on a good reading
  TEST_ASSERT_NOT_EQUAL((int)RangeState::Fault, (int)d.state(t));
  // "Nothing in range" (8190) counts as clear only after several in a row.
  DistanceMonitor f;
  f.setPresent(true);
  f.onReading(8190, t += 33);
  f.onReading(8190, t += 33);
  TEST_ASSERT_FALSE(f.forwardSafe(t));
  f.onReading(8190, t += 33);
  TEST_ASSERT_TRUE(f.forwardSafe(t));
  TEST_ASSERT_EQUAL_UINT16(DistanceMonitor::kFar, f.mm());
}

// ------------------------------------------------------------------ motor safety
struct Rig {
  MotorSafety m;
  DistanceMonitor d;
  uint32_t t = 0;
  Rig(bool authorize = true) {
    m.begin(t);
    m.finishInit(t);
    if (authorize) m.setAuthorized(true, t);
    d.setPresent(true);
    for (int i = 0; i < 3; i++) d.onReading(800, t += 10);
  }
  Submit send(float x, float y, DriveSource s = DriveSource::Pad1, float lt = 0, float rt = 0) {
    DriveRequest r;
    r.src = s;
    r.x = x;
    r.y = y;
    r.lt = lt;
    r.rt = rt;
    return m.submit(r, t);
  }
  // Drive for ms, refreshing the command and the sensor every 20 ms.
  WheelCmd drive(float x, float y, uint32_t ms, DriveSource s = DriveSource::Pad1, uint16_t mm = 800) {
    WheelCmd w;
    for (uint32_t e = 0; e < ms; e += 20) {
      t += 20;
      d.onReading(mm, t);
      send(x, y, s);
      w = m.update(t, &d);
    }
    return w;
  }
};

void test_outputs_off_during_init_and_until_authorized() {
  MotorSafety m;
  m.begin(0);
  DriveRequest r;
  r.src = DriveSource::Pad1;
  r.y = 1;
  TEST_ASSERT_EQUAL((int)SafetyState::Init, (int)m.state());
  TEST_ASSERT_EQUAL((int)Submit::Locked, (int)m.submit(r, 10));
  TEST_ASSERT_TRUE(m.update(20, nullptr).zero());
  m.finishInit(30);
  TEST_ASSERT_EQUAL((int)SafetyState::Locked, (int)m.state());  // still needs explicit authorization
  TEST_ASSERT_EQUAL((int)Submit::Locked, (int)m.submit(r, 40));
  m.setAuthorized(true, 50);
  TEST_ASSERT_EQUAL((int)SafetyState::WaitNeutral, (int)m.state());
}

void test_neutral_required_then_drives_smoothly() {
  Rig r;
  TEST_ASSERT_EQUAL((int)Submit::NeedNeutral, (int)r.send(0, 1));  // stick already pushed: refused
  TEST_ASSERT_TRUE(r.m.update(r.t, &r.d).zero());
  TEST_ASSERT_EQUAL((int)Submit::Accepted, (int)r.send(0, 0));  // neutral arms this source
  TEST_ASSERT_EQUAL((int)SafetyState::Ready, (int)r.m.state());
  WheelCmd w = r.drive(0, 1, 100);
  TEST_ASSERT_TRUE(w.left > 0 && w.left < L.normalMax);  // still ramping up
  w = r.drive(0, 1, 1000);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, L.normalMax, w.left);
  TEST_ASSERT_EQUAL((int)SafetyState::Driving, (int)r.m.state());
}

void test_commands_older_than_250ms_stop_the_motors() {
  Rig r;
  r.send(0, 0);
  r.drive(0, 1, 600);
  r.t += 240;
  TEST_ASSERT_FALSE(r.m.update(r.t, &r.d).zero());  // 240 ms: still fresh
  r.t += 20;
  r.d.onReading(800, r.t);
  TEST_ASSERT_TRUE(r.m.update(r.t, &r.d).zero());  // 260 ms: stopped at once
  TEST_ASSERT_EQUAL((int)StopReason::Timeout, (int)r.m.lastStop());
  TEST_ASSERT_EQUAL((int)Submit::NeedNeutral, (int)r.send(0, 1));  // the held stick must return to neutral
}

void test_disconnect_stops_and_reconnect_requires_neutral() {
  Rig r;
  r.send(0, 0);
  r.drive(0, 1, 500);
  r.m.onSourceDisconnected(DriveSource::Pad1, r.t);
  TEST_ASSERT_TRUE(r.m.update(r.t, &r.d).zero());
  TEST_ASSERT_EQUAL((int)StopReason::Disconnected, (int)r.m.lastStop());
  r.m.onSourceConnected(DriveSource::Pad1, r.t);
  TEST_ASSERT_EQUAL((int)Submit::NeedNeutral, (int)r.send(0, 1));
}

void test_emergency_stop_has_top_priority_and_latches() {
  Rig r;
  r.send(0, 0);
  r.drive(0, 1, 500);
  r.m.emergencyStop(DriveSource::Pad2, r.t);  // any source may stop the robot, even player 2
  TEST_ASSERT_TRUE(r.m.update(r.t, &r.d).zero());
  TEST_ASSERT_EQUAL((int)SafetyState::EStop, (int)r.m.state());
  TEST_ASSERT_EQUAL((int)Submit::EStopped, (int)r.send(0, 0));
  TEST_ASSERT_TRUE(r.drive(0, 1, 500).zero());  // stays stopped
  TEST_ASSERT_TRUE(r.m.clearEmergencyStop(r.t));
  TEST_ASSERT_EQUAL((int)Submit::NeedNeutral, (int)r.send(0, 1));  // neutral again before driving
  // Even during start-up an e-stop is accepted.
  MotorSafety m;
  m.begin(0);
  m.emergencyStop(DriveSource::Console, 1);
  m.finishInit(2);
  m.setAuthorized(true, 3);
  TEST_ASSERT_EQUAL((int)SafetyState::EStop, (int)m.state());
}

void test_one_driver_at_a_time_and_player2_never_drives() {
  Rig r;
  r.send(0, 0, DriveSource::Pad1);
  r.send(0, 0, DriveSource::App);
  r.drive(0, 1, 300, DriveSource::Pad1);
  TEST_ASSERT_EQUAL((int)Submit::Conflict, (int)r.send(0.5f, -1, DriveSource::App));
  TEST_ASSERT_EQUAL((int)DriveSource::Pad1, (int)r.m.owner());
  TEST_ASSERT_EQUAL((int)Submit::NotAllowed, (int)r.send(0, 0, DriveSource::Pad2));
  // Owner lets go (neutral for a while) -> another source may drive.
  r.drive(0, 0, 1200, DriveSource::Pad1);
  TEST_ASSERT_EQUAL((int)DriveSource::None, (int)r.m.owner());
  TEST_ASSERT_EQUAL((int)Submit::Accepted, (int)r.send(0, -1, DriveSource::App));
  TEST_ASSERT_EQUAL((int)DriveSource::App, (int)r.m.owner());
}

void test_game_mode_disables_motors() {
  Rig r;
  r.send(0, 0);
  r.drive(0, 1, 400);
  r.m.setGameMode(true, r.t);
  TEST_ASSERT_TRUE(r.m.update(r.t, &r.d).zero());
  TEST_ASSERT_EQUAL((int)Submit::GameMode, (int)r.send(0, 0));
  r.m.setGameMode(false, r.t);
  TEST_ASSERT_EQUAL((int)Submit::NeedNeutral, (int)r.send(0, 1));
}

void test_obstacle_and_unsafe_range_block_forward_only() {
  Rig r;
  r.send(0, 0);
  r.drive(0, 1, 800);
  WheelCmd w = r.drive(0, 1, 100, DriveSource::Pad1, 100);  // hand at 10 cm
  TEST_ASSERT_TRUE(w.left <= 0.0f && w.right <= 0.0f);  // forward stopped at once
  TEST_ASSERT_TRUE(r.m.forwardBlocked());
  StopReason why;
  TEST_ASSERT_TRUE(r.m.takeStopEvent(why));
  TEST_ASSERT_EQUAL((int)StopReason::Obstacle, (int)why);
  w = r.drive(0, -1, 600, DriveSource::Pad1, 100);  // reversing away is allowed
  TEST_ASSERT_TRUE(w.left < 0 && w.right < 0);
  w = r.drive(1, 0, 600, DriveSource::Pad1, 100);  // turning in place is allowed
  TEST_ASSERT_TRUE(w.left > 0 && w.right < 0);
  // Without a distance monitor, or with a stale one, forward is refused too.
  Rig s;
  s.send(0, 0);
  for (int i = 0; i < 20; i++) {
    s.t += 20;
    s.send(0, 1);
    w = s.m.update(s.t, nullptr);
  }
  TEST_ASSERT_TRUE(w.zero());
  TEST_ASSERT_EQUAL((int)StopReason::RangeUnsafe, (int)s.m.lastStop());
  Rig u;
  u.send(0, 0);
  for (int i = 0; i < 20; i++) {  // the sensor stopped answering: stale -> no forward
    u.t += 20;
    u.send(0, 1);
    w = u.m.update(u.t, &u.d);
  }
  TEST_ASSERT_TRUE(w.zero());
}

void test_invalid_input_is_refused_and_stops_the_owner() {
  Rig r;
  r.send(0, 0);
  r.drive(0, 1, 400);
  TEST_ASSERT_EQUAL((int)Submit::Invalid, (int)r.send(NAN, 1));
  TEST_ASSERT_TRUE(r.m.update(r.t, &r.d).zero());
  TEST_ASSERT_EQUAL((int)StopReason::InvalidInput, (int)r.m.lastStop());
  TEST_ASSERT_EQUAL((int)Submit::Invalid, (int)r.send(0, 2.5f));
  TEST_ASSERT_EQUAL((int)Submit::Invalid, (int)r.send(0, 0.5f, DriveSource::None));
}

void test_deauthorizing_stops_immediately() {
  Rig r;
  r.send(0, 0);
  r.drive(0, 1, 600);
  r.m.setAuthorized(false, r.t);
  TEST_ASSERT_TRUE(r.m.update(r.t, &r.d).zero());
  TEST_ASSERT_EQUAL((int)SafetyState::Locked, (int)r.m.state());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_stick_to_wheels);
  RUN_TEST(test_speed_is_proportional_and_limited_by_triggers);
  RUN_TEST(test_acceleration_is_smooth_and_braking_faster);
  RUN_TEST(test_distance_thresholds_hysteresis_and_median);
  RUN_TEST(test_stale_invalid_and_missing_readings_are_never_clear);
  RUN_TEST(test_outputs_off_during_init_and_until_authorized);
  RUN_TEST(test_neutral_required_then_drives_smoothly);
  RUN_TEST(test_commands_older_than_250ms_stop_the_motors);
  RUN_TEST(test_disconnect_stops_and_reconnect_requires_neutral);
  RUN_TEST(test_emergency_stop_has_top_priority_and_latches);
  RUN_TEST(test_one_driver_at_a_time_and_player2_never_drives);
  RUN_TEST(test_game_mode_disables_motors);
  RUN_TEST(test_obstacle_and_unsafe_range_block_forward_only);
  RUN_TEST(test_invalid_input_is_refused_and_stops_the_owner);
  RUN_TEST(test_deauthorizing_stops_immediately);
  return UNITY_END();
}
