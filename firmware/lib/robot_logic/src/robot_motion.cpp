// Robot: motion safety, the distance sensor and the hardware action registry.
//
// In this prototype the wheel outputs are SIMULATED: MotorSafety computes what a DRV8833 would
// receive and the robot reports it, but no motor pin is ever driven by this firmware.
#include <ArduinoJson.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "robot.h"

namespace robot {

namespace {

void emitJson(IRobotPlatform& p, JsonDocument& doc) {
  char buf[320];
  if (measureJson(doc) >= sizeof(buf)) return;
  serializeJson(doc, buf, sizeof(buf));
  p.writeLine(buf);
}

// A gentle, fixed speed for spoken commands ("move forward"): no trigger, half stick.
void stickFor(MoveDir d, float& x, float& y) {
  x = y = 0;
  switch (d) {
    case MoveDir::Forward: y = 0.6f; break;
    case MoveDir::Backward: y = -0.6f; break;
    case MoveDir::Left: x = -0.8f; break;
    case MoveDir::Right: x = 0.8f; break;
    default: break;
  }
}

ActionResult unavailable(const ActionRequest&, void* code) {
  return ActionResult::make(ActionStatus::Unavailable, (const char*)code);
}

}  // namespace

// ------------------------------------------------------------------ actions the core can do
void Robot::bindCoreActions() {
  actions_.bind(ActionId::ChangeExpression, [](const ActionRequest& r, void* c) {
    Robot* self = (Robot*)c;
    self->setExpressionOverride(r.expr, self->lastNow_, 4000);
    return ActionResult::make(ActionStatus::Success, toString(r.expr));
  }, this);
  actions_.bind(ActionId::MuteMic, [](const ActionRequest&, void* c) {
    Robot* self = (Robot*)c;
    self->setMuted(true, self->lastNow_);
    return ActionResult::make(ActionStatus::Success, "muted");
  }, this);
  actions_.bind(ActionId::UnmuteMic, [](const ActionRequest&, void* c) {
    Robot* self = (Robot*)c;
    self->setMuted(false, self->lastNow_);
    return ActionResult::make(ActionStatus::Success, "listening");
  }, this);
  actions_.bind(ActionId::EnterStandby, [](const ActionRequest&, void* c) {
    Robot* self = (Robot*)c;  // standby = not listening; the sleepy face says so
    self->setMuted(true, self->lastNow_);
    self->setExpressionOverride(Expression::Sleepy, self->lastNow_, 3000);
    return ActionResult::make(ActionStatus::Success, "standby");
  }, this);
  actions_.bind(ActionId::WakeUp, [](const ActionRequest&, void* c) {
    Robot* self = (Robot*)c;
    self->sm_.noteActivity(self->lastNow_);
    self->setMuted(false, self->lastNow_);
    self->setExpressionOverride(Expression::Happy, self->lastNow_, 2000);
    return ActionResult::make(ActionStatus::Success, "awake");
  }, this);
  actions_.bind(ActionId::ReadDistance, [](const ActionRequest&, void* c) {
    Robot* self = (Robot*)c;
    if (!self->range_.present()) return ActionResult::make(ActionStatus::Unavailable, "no_sensor");
    RangeState s = self->range_.state(self->lastNow_);
    if (s != RangeState::Clear && s != RangeState::Obstacle)
      return ActionResult::make(ActionStatus::Failure, toString(s));  // no fresh reading: say so
    char code[32];
    if (self->range_.mm() == DistanceMonitor::kFar) snprintf(code, sizeof(code), "far");
    else snprintf(code, sizeof(code), "%umm", (unsigned)self->range_.mm());
    return ActionResult::make(ActionStatus::Success, code);
  }, this);
  actions_.bind(ActionId::StopRobot, [](const ActionRequest&, void* c) {
    Robot* self = (Robot*)c;  // always allowed, always safe
    self->moveDir_ = MoveDir::None;
    self->motion_.stop(self->lastNow_);
    return ActionResult::make(ActionStatus::Success, "stopped");
  }, this);
  actions_.bind(ActionId::MoveRobot, [](const ActionRequest& r, void* c) {
    Robot* self = (Robot*)c;
    SafetyState st = self->motion_.state();
    if (!self->motion_.authorized() || st == SafetyState::Init || st == SafetyState::Locked)
      return ActionResult::make(ActionStatus::Unavailable, "motors_disabled");
    if (st == SafetyState::EStop) return ActionResult::make(ActionStatus::Rejected, "emergency_stop");
    if (st == SafetyState::GameLock) return ActionResult::make(ActionStatus::Rejected, "game_mode");
    DriveRequest arm;  // a spoken command starts from neutral, like a controller
    arm.src = DriveSource::Voice;
    Submit s = self->motion_.submit(arm, self->lastNow_);
    if (s != Submit::Accepted) return ActionResult::make(ActionStatus::Rejected, toString(s));
    if (self->motion_.owner() != DriveSource::None && self->motion_.owner() != DriveSource::Voice)
      return ActionResult::make(ActionStatus::Rejected, "someone_else_is_driving");
    self->moveDir_ = r.dir;
    self->moveUntil_ = self->lastNow_ + r.ms;
    return ActionResult::make(ActionStatus::Pending, toString(r.dir));
  }, this);
  // Hardware that this firmware does not drive yet: say so, never pretend.
  actions_.bind(ActionId::WaveArm, unavailable, (void*)"servo_not_enabled");
  actions_.bind(ActionId::Dance, unavailable, (void*)"motors_disabled");
  actions_.bind(ActionId::CapturePhoto, unavailable, (void*)"no_camera");
  actions_.bind(ActionId::AnalyzeImage, unavailable, (void*)"no_camera");
  actions_.bind(ActionId::OpenGame, unavailable, (void*)"games_not_installed");
  actions_.bind(ActionId::ExitGame, unavailable, (void*)"games_not_installed");
  actions_.bind(ActionId::EnablePairing, unavailable, (void*)"bluetooth_not_enabled");
  // set_volume is bound by the platform (it owns the speaker).
}

// ------------------------------------------------------------------ every loop
bool Robot::canReact() const {
  RobotState st = sm_.state();
  return (st == RobotState::Idle || st == RobotState::Listening || st == RobotState::Muted) && !overrideActive_ &&
         !sm_.sleeping(lastNow_) && !selftestStep_;
}

void Robot::tickMotion(uint32_t now) {
  if (!motionInit_ && !sm_.inStartup()) {  // firmware start-up finished: still locked until authorized
    motion_.finishInit(now);
    motionInit_ = true;
  }
  // A timed spoken move: refreshed every loop (the 250 ms timeout still guards it).
  if (moveDir_ != MoveDir::None) {
    DriveRequest r;
    r.src = DriveSource::Voice;
    if ((int32_t)(now - moveUntil_) < 0) stickFor(moveDir_, r.x, r.y);
    else moveDir_ = MoveDir::None;  // done: a neutral request lets go
    Submit s = motion_.submit(r, now);
    if (s != Submit::Accepted) moveDir_ = MoveDir::None;
  }
  motion_.update(now, &range_);

  StopReason why;
  if (motion_.takeStopEvent(why)) {
    if ((why == StopReason::Obstacle) && canReact()) setExpressionOverride(Expression::Surprised, now, 1200);
    if (debugHostActive(now)) emitMotion(now, toString(why));
  }
  // A hand or object coming close: a surprised look (at most every 4 s, only when resting).
  if (range_.takeObstacleEdge() && canReact() && (lastObstacleFace_ == 0 || (uint32_t)(now - lastObstacleFace_) > 4000)) {
    lastObstacleFace_ = now;
    setExpressionOverride(Expression::Surprised, now, 1200);
  }
  // Report the simulated wheel outputs to a connected laptop when they change.
  const WheelCmd& w = motion_.output();
  bool changed = fabsf(w.left - reported_.left) > 0.04f || fabsf(w.right - reported_.right) > 0.04f ||
                 (w.zero() != reported_.zero());
  if (changed && debugHostActive(now) && (uint32_t)(now - lastMotionEvt_) >= 100) emitMotion(now, nullptr);
}

void Robot::emitMotion(uint32_t now, const char* why) {
  lastMotionEvt_ = now;
  reported_ = motion_.output();
  JsonDocument doc;
  doc["evt"] = "motors";
  doc["sim"] = true;
  doc["state"] = toString(motion_.state());
  doc["owner"] = toString(motion_.owner());
  doc["l"] = (int)lroundf(reported_.left * 100);  // percent of full duty
  doc["r"] = (int)lroundf(reported_.right * 100);
  if (motion_.forwardBlocked()) doc["forward_blocked"] = true;
  if (why) doc["stop"] = why;
  emitJson(platform_, doc);
}

void Robot::emitDistance() {
  JsonDocument doc;
  doc["evt"] = "distance";
  doc["present"] = range_.present();
  doc["state"] = toString(range_.state(lastNow_));
  if (range_.mm() == DistanceMonitor::kFar) doc["mm"] = "far";
  else doc["mm"] = range_.mm();
  doc["obstacle_mm"] = range_.config().obstacleMm;
  doc["clear_mm"] = range_.config().clearMm;
  doc["readings"] = range_.readings();
  doc["errors"] = range_.errors();
  emitJson(platform_, doc);
}

// ------------------------------------------------------------------ console commands
void Robot::handleMotionCommand(const DebugCommand& cmd, uint32_t now) {
  lastNow_ = now;  // action handlers and reports use the command's time
  switch (cmd.type) {
    case CmdType::Drive: {
      DriveRequest r;
      r.src = DriveSource::Console;
      if (cmd.key[0] && !parseDriveSource(cmd.key, r.src)) {
        ack(cmd.id, false, "bad_source", nullptr);
        return;
      }
      r.x = cmd.x;
      r.y = cmd.y;
      r.lt = cmd.lt;
      r.rt = cmd.rt;
      Submit s = motion_.submit(r, now);
      ack(cmd.id, s == Submit::Accepted, s == Submit::Accepted ? nullptr : toString(s), toString(motion_.state()));
      return;
    }
    case CmdType::DriveAuth:
      moveDir_ = MoveDir::None;
      motion_.setAuthorized(cmd.on, now);
      ack(cmd.id, true, nullptr, "simulated_outputs", false, toString(motion_.state()));
      return;
    case CmdType::EStop:
      if (cmd.on) {
        moveDir_ = MoveDir::None;
        motion_.emergencyStop(DriveSource::Console, now);
      } else if (!motion_.clearEmergencyStop(now)) {
        ack(cmd.id, false, "not_stopped", nullptr);
        return;
      }
      ack(cmd.id, true, nullptr, nullptr, false, toString(motion_.state()));
      emitMotion(now, cmd.on ? "estop" : nullptr);
      return;
    case CmdType::Distance:
      ack(cmd.id, true, nullptr, nullptr);
      emitDistance();
      return;
    case CmdType::Action: {
      ActionResult res = actions_.run(cmd.action);
      bool ok = res.status == ActionStatus::Success || res.status == ActionStatus::Pending;
      ack(cmd.id, ok, ok ? nullptr : toString(res.status), res.code);
      JsonDocument doc;
      doc["evt"] = "action";
      doc["name"] = toString(cmd.action.id);
      doc["status"] = toString(res.status);
      doc["code"] = res.code;
      emitJson(platform_, doc);
      return;
    }
    default:
      ack(cmd.id, false, "unsupported", nullptr);
      return;
  }
}

}  // namespace robot
