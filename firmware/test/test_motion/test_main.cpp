// Safety rules of MotionController / ServoController (lib/robot_logic/src/motion.h).
#include <unity.h>

#include "motion.h"

using namespace robot;

void setUp() {}
void tearDown() {}

// ------------------------------------------------------------------ helpers
static MotionController armed(uint32_t& now, MotionConfig cfg = MotionConfig()) {
  MotionController m(cfg);
  m.begin(0);
  m.setEnabled(true, 0);
  now = cfg.armDelayMs;
  m.tick(now);
  return m;
}

static void run(MotionController& m, uint32_t& now, uint32_t ms, uint32_t step = 10) {
  for (uint32_t t = 0; t < ms; t += step) {
    now += step;
    m.tick(now);
  }
}

// ------------------------------------------------------------------ wheels
static void test_parse_names() {
  Drive d;
  TEST_ASSERT_TRUE(parseDrive("forward", d));
  TEST_ASSERT_EQUAL((int)Drive::Forward, (int)d);
  TEST_ASSERT_TRUE(parseDrive("BACK", d));
  TEST_ASSERT_EQUAL((int)Drive::Backward, (int)d);
  TEST_ASSERT_TRUE(parseDrive("halt", d));
  TEST_ASSERT_EQUAL((int)Drive::Stop, (int)d);
  TEST_ASSERT_FALSE(parseDrive("up", d));
  TEST_ASSERT_FALSE(parseDrive(nullptr, d));
  TEST_ASSERT_EQUAL_STRING("right", toString(Drive::Right));
  TEST_ASSERT_EQUAL_STRING("not_armed", toString(MoveResult::NotArmed));
  Gesture g;
  TEST_ASSERT_TRUE(parseGesture("Wave", g));
  TEST_ASSERT_EQUAL((int)Gesture::Wave, (int)g);
  TEST_ASSERT_FALSE(parseGesture("dance", g));
}

static void test_nothing_moves_at_boot() {
  MotionController m;
  m.begin(0);
  for (uint32_t t = 0; t < 5000; t += 10) {
    m.tick(t);
    WheelOutput o = m.output();
    TEST_ASSERT_EQUAL(0, o.left);
    TEST_ASSERT_EQUAL(0, o.right);
    TEST_ASSERT_FALSE(o.brake);
  }
  TEST_ASSERT_FALSE(m.active());
  TEST_ASSERT_FALSE(m.enabled());
}

static void test_disabled_by_default_refuses() {
  MotionController m;
  m.begin(0);
  TEST_ASSERT_EQUAL((int)MoveResult::Disabled, (int)m.command(Drive::Forward, 50, 500, 10000));
  m.tick(10010);
  TEST_ASSERT_EQUAL(0, m.output().left);
}

static void test_arm_delay() {
  MotionController m;
  m.begin(0);
  m.setEnabled(true, 0);
  TEST_ASSERT_EQUAL((int)MoveResult::NotArmed, (int)m.command(Drive::Forward, 50, 500, 2999));
  TEST_ASSERT_EQUAL((int)MoveResult::Ok, (int)m.command(Drive::Forward, 50, 500, 3000));
}

static void test_ramp_and_direction() {
  uint32_t now;
  MotionController m = armed(now);
  TEST_ASSERT_EQUAL((int)MoveResult::Ok, (int)m.command(Drive::Forward, 60, 2000, now));
  run(m, now, 30);
  WheelOutput o = m.output();
  TEST_ASSERT_TRUE(o.left > 0 && o.left < 60);  // ramping, not a jump
  TEST_ASSERT_EQUAL(o.left, o.right);
  run(m, now, 400);
  o = m.output();
  TEST_ASSERT_EQUAL(60, o.left);
  TEST_ASSERT_EQUAL(60, o.right);

  m.stop(now);
  run(m, now, 500);
  m.command(Drive::Left, 50, 2000, now);
  run(m, now, 500);
  o = m.output();
  TEST_ASSERT_EQUAL(-50, o.left);
  TEST_ASSERT_EQUAL(50, o.right);

  m.stop(now);
  run(m, now, 500);
  m.command(Drive::Right, 50, 2000, now);
  run(m, now, 500);
  o = m.output();
  TEST_ASSERT_EQUAL(50, o.left);
  TEST_ASSERT_EQUAL(-50, o.right);

  m.stop(now);
  run(m, now, 500);
  m.command(Drive::Backward, 50, 2000, now);
  run(m, now, 500);
  o = m.output();
  TEST_ASSERT_EQUAL(-50, o.left);
  TEST_ASSERT_EQUAL(-50, o.right);
}

static void test_speed_and_duration_caps() {
  uint32_t now;
  MotionController m = armed(now);
  m.command(Drive::Forward, 100, 60000, now);  // asks for 100 % for a minute
  uint32_t start = now;
  run(m, now, 1000);
  TEST_ASSERT_EQUAL(80, m.output().left);  // maxSpeedPct
  while (m.drive() != Drive::Stop && now - start < 10000) run(m, now, 10);
  TEST_ASSERT_TRUE(now - start <= 3000 + 10);  // maxMoveMs
  TEST_ASSERT_EQUAL_STRING("done", m.lastStopReason());
}

static void test_auto_stop_then_brake_then_coast() {
  uint32_t now;
  MotionController m = armed(now);
  m.command(Drive::Forward, 0, 0, now);  // defaults: 60 %, 800 ms
  run(m, now, 790);
  TEST_ASSERT_EQUAL((int)Drive::Forward, (int)m.drive());
  run(m, now, 20);
  TEST_ASSERT_EQUAL((int)Drive::Stop, (int)m.drive());
  TEST_ASSERT_TRUE(m.output().brake);
  TEST_ASSERT_TRUE(m.active());
  run(m, now, 200);
  WheelOutput o = m.output();
  TEST_ASSERT_FALSE(o.brake);
  TEST_ASSERT_EQUAL(0, o.left);
  TEST_ASSERT_EQUAL(0, o.right);
  TEST_ASSERT_FALSE(m.active());
}

static void test_stop_always_works() {
  MotionController m;
  m.begin(0);
  // even disabled and unarmed
  TEST_ASSERT_EQUAL((int)MoveResult::Ok, (int)m.command(Drive::Stop, 0, 0, 5));
  uint32_t now;
  MotionController a = armed(now);
  a.command(Drive::Forward, 50, 3000, now);
  run(a, now, 200);
  a.command(Drive::Stop, 0, 0, now);
  TEST_ASSERT_TRUE(a.output().brake);
  TEST_ASSERT_EQUAL((int)Drive::Stop, (int)a.drive());
}

static void test_disable_stops_at_once() {
  uint32_t now;
  MotionController m = armed(now);
  m.command(Drive::Forward, 50, 3000, now);
  run(m, now, 300);
  m.setEnabled(false, now);
  TEST_ASSERT_EQUAL((int)Drive::Stop, (int)m.drive());
  TEST_ASSERT_EQUAL_STRING("disabled", m.lastStopReason());
  TEST_ASSERT_EQUAL((int)MoveResult::Disabled, (int)m.command(Drive::Forward, 50, 500, now + 5000));
}

static void test_emergency_cooldown() {
  uint32_t now;
  MotionController m = armed(now);
  m.command(Drive::Backward, 50, 3000, now);
  run(m, now, 100);
  m.emergencyStop(now, "button");
  TEST_ASSERT_TRUE(m.output().brake);
  TEST_ASSERT_EQUAL((int)MoveResult::Cooldown, (int)m.command(Drive::Forward, 50, 500, now + 500));
  TEST_ASSERT_EQUAL((int)MoveResult::Ok, (int)m.command(Drive::Forward, 50, 500, now + 1000));
}

static void test_obstacle_refuses_and_brakes_forward_only() {
  uint32_t now;
  MotionController m = armed(now);
  m.setDistance(100, now);
  TEST_ASSERT_EQUAL((int)MoveResult::Obstacle, (int)m.command(Drive::Forward, 50, 1000, now));
  // backing away and turning stay possible
  TEST_ASSERT_EQUAL((int)MoveResult::Ok, (int)m.command(Drive::Backward, 50, 300, now));
  m.stop(now);
  run(m, now, 300);

  m.setDistance(500, now);
  TEST_ASSERT_EQUAL((int)MoveResult::Ok, (int)m.command(Drive::Forward, 50, 2000, now));
  run(m, now, 100);
  m.setDistance(120, now);
  m.tick(now + 1);
  now += 1;
  TEST_ASSERT_EQUAL((int)Drive::Stop, (int)m.drive());
  TEST_ASSERT_EQUAL_STRING("obstacle", m.lastStopReason());
  TEST_ASSERT_TRUE(m.output().brake);
}

static void test_stale_distance_is_unknown() {
  uint32_t now;
  MotionController m = armed(now);
  m.setDistance(50, now);
  TEST_ASSERT_EQUAL(50, m.distanceMm(now));
  TEST_ASSERT_EQUAL(-1, m.distanceMm(now + 401));
  // a stale close reading does not block (unknown is allowed by default)
  TEST_ASSERT_EQUAL((int)MoveResult::Ok, (int)m.command(Drive::Forward, 50, 500, now + 401));
}

static void test_require_sensor_forward() {
  MotionConfig cfg;
  cfg.requireSensorForward = true;
  uint32_t now;
  MotionController m = armed(now, cfg);
  TEST_ASSERT_EQUAL((int)MoveResult::NoSensor, (int)m.command(Drive::Forward, 50, 500, now));
  TEST_ASSERT_EQUAL((int)MoveResult::Ok, (int)m.command(Drive::Left, 50, 500, now));
  m.stop(now);
  run(m, now, 300);
  m.setDistance(800, now);
  TEST_ASSERT_EQUAL((int)MoveResult::Ok, (int)m.command(Drive::Forward, 50, 2000, now));
  // the sensor goes quiet while driving forward: stop
  run(m, now, 500);
  TEST_ASSERT_EQUAL((int)Drive::Stop, (int)m.drive());
  TEST_ASSERT_EQUAL_STRING("no_sensor", m.lastStopReason());
}

static void test_inversion() {
  MotionConfig cfg;
  cfg.invertLeft = true;
  uint32_t now;
  MotionController m = armed(now, cfg);
  m.command(Drive::Forward, 40, 2000, now);
  run(m, now, 500);
  TEST_ASSERT_EQUAL(-40, m.output().left);
  TEST_ASSERT_EQUAL(40, m.output().right);
}

static void test_stall_does_not_jump() {
  uint32_t now;
  MotionController m = armed(now);
  m.command(Drive::Forward, 80, 3000, now);
  now += 2000;  // the loop stalled for 2 s
  m.tick(now);
  TEST_ASSERT_TRUE(m.output().left <= 67);  // at most 200 ms of ramp (300 ms for 0->100)
}

static void test_millis_wraparound() {
  MotionConfig cfg;
  MotionController m(cfg);
  uint32_t t0 = 0xFFFFF000u;
  m.begin(t0);
  m.setEnabled(true, t0);
  uint32_t now = t0 + cfg.armDelayMs;  // wraps past zero
  TEST_ASSERT_EQUAL((int)MoveResult::Ok, (int)m.command(Drive::Forward, 50, 500, now));
  run(m, now, 400);
  TEST_ASSERT_EQUAL((int)Drive::Forward, (int)m.drive());
  run(m, now, 200);
  TEST_ASSERT_EQUAL((int)Drive::Stop, (int)m.drive());
}

// ------------------------------------------------------------------ servo
static void runServo(ServoController& s, uint32_t& now, uint32_t ms, uint32_t step = 10) {
  for (uint32_t t = 0; t < ms; t += step) {
    now += step;
    s.tick(now);
  }
}

static void test_servo_no_pulse_until_enabled_and_settled() {
  ServoController s;
  s.begin(0);
  uint32_t now = 0;
  runServo(s, now, 5000);
  TEST_ASSERT_EQUAL(0, s.pulseUs());  // never enabled
  ServoController e;
  e.begin(0);
  e.setEnabled(true, 0);
  now = 0;
  runServo(e, now, 1990);
  TEST_ASSERT_EQUAL(0, e.pulseUs());  // within startDelayMs
  runServo(e, now, 20);
  TEST_ASSERT_TRUE(e.attached());
  TEST_ASSERT_EQUAL(1450, e.pulseUs());  // home 90 deg: 500 + 1900 * 90/180
}

static void test_servo_clamps_and_eases() {
  ServoController s;
  s.begin(0);
  s.setEnabled(true, 0);
  uint32_t now = 0;
  runServo(s, now, 2100);
  TEST_ASSERT_FALSE(s.moveTo(200, now));  // clamped to maxDeg 150
  float last = s.angle();
  float maxStep = 0;
  for (int i = 0; i < 200; i++) {
    now += 10;
    s.tick(now);
    float d = s.angle() - last;
    if (d > maxStep) maxStep = d;
    TEST_ASSERT_TRUE(s.angle() >= last - 0.001f);  // monotonic toward the target
    TEST_ASSERT_TRUE(s.angle() <= 150.001f);
    last = s.angle();
  }
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 150.0f, s.angle());
  TEST_ASSERT_TRUE(maxStep <= 120.0f * 0.010f * 1.0f + 0.05f);  // peak <= degPerSec
  TEST_ASSERT_TRUE(s.moveTo(40, now));
  TEST_ASSERT_FALSE(s.moveTo(-10, now));  // below minDeg 30
}

static void test_servo_detaches_after_hold() {
  ServoController s;
  s.begin(0);
  s.setEnabled(true, 0);
  uint32_t now = 0;
  runServo(s, now, 2010);
  TEST_ASSERT_TRUE(s.attached());
  runServo(s, now, 600);
  TEST_ASSERT_FALSE(s.attached());
  TEST_ASSERT_EQUAL(0, s.pulseUs());
  s.moveTo(100, now);
  TEST_ASSERT_TRUE(s.attached());
}

static void test_servo_gesture_returns_home() {
  ServoController s;
  s.begin(0);
  s.setEnabled(true, 0);
  uint32_t now = 0;
  runServo(s, now, 2010);
  s.gesture(Gesture::Wave, now);
  TEST_ASSERT_TRUE(s.moving());
  float lo = 999, hi = -999;
  for (int i = 0; i < 1000 && s.moving(); i++) {
    now += 10;
    s.tick(now);
    if (s.angle() < lo) lo = s.angle();
    if (s.angle() > hi) hi = s.angle();
  }
  TEST_ASSERT_FALSE(s.moving());
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 90.0f, s.angle());
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 60.0f, lo);
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 120.0f, hi);
}

static void test_servo_gesture_clamped_by_limits() {
  ServoConfig cfg;
  cfg.minDeg = 80;
  cfg.maxDeg = 100;
  ServoController s(cfg);
  s.begin(0);
  s.setEnabled(true, 0);
  uint32_t now = 0;
  runServo(s, now, 2010);
  s.gesture(Gesture::Wave, now);
  for (int i = 0; i < 1000 && s.moving(); i++) {
    now += 10;
    s.tick(now);
    TEST_ASSERT_TRUE(s.angle() >= 79.99f && s.angle() <= 100.01f);
  }
}

static void test_servo_command_before_settle_is_queued() {
  ServoController s;
  s.begin(0);
  s.setEnabled(true, 0);
  uint32_t now = 0;
  s.moveTo(120, now);
  runServo(s, now, 1000);
  TEST_ASSERT_EQUAL(0, s.pulseUs());  // still waiting
  runServo(s, now, 2000);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 120.0f, s.angle());
}

static void test_servo_disable_cuts_pulses() {
  ServoController s;
  s.begin(0);
  s.setEnabled(true, 0);
  uint32_t now = 0;
  runServo(s, now, 2010);
  s.moveTo(140, now);
  runServo(s, now, 100);
  s.setEnabled(false, now);
  TEST_ASSERT_EQUAL(0, s.pulseUs());
  TEST_ASSERT_FALSE(s.moving());
  TEST_ASSERT_FALSE(s.moveTo(100, now));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_parse_names);
  RUN_TEST(test_nothing_moves_at_boot);
  RUN_TEST(test_disabled_by_default_refuses);
  RUN_TEST(test_arm_delay);
  RUN_TEST(test_ramp_and_direction);
  RUN_TEST(test_speed_and_duration_caps);
  RUN_TEST(test_auto_stop_then_brake_then_coast);
  RUN_TEST(test_stop_always_works);
  RUN_TEST(test_disable_stops_at_once);
  RUN_TEST(test_emergency_cooldown);
  RUN_TEST(test_obstacle_refuses_and_brakes_forward_only);
  RUN_TEST(test_stale_distance_is_unknown);
  RUN_TEST(test_require_sensor_forward);
  RUN_TEST(test_inversion);
  RUN_TEST(test_stall_does_not_jump);
  RUN_TEST(test_millis_wraparound);
  RUN_TEST(test_servo_no_pulse_until_enabled_and_settled);
  RUN_TEST(test_servo_clamps_and_eases);
  RUN_TEST(test_servo_detaches_after_hold);
  RUN_TEST(test_servo_gesture_returns_home);
  RUN_TEST(test_servo_gesture_clamped_by_limits);
  RUN_TEST(test_servo_command_before_settle_is_queued);
  RUN_TEST(test_servo_disable_cuts_pulses);
  return UNITY_END();
}
