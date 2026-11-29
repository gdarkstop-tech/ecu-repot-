// Hardware action registry: the only way a voice command, the AI gateway, a game or the USB
// console can ask the robot to DO something physical.
//
//   * A fixed allowlist of actions with typed, range-checked arguments — never code, never GPIO
//     numbers. Anything else is Rejected before it reaches a handler.
//   * Every run returns an explicit result: Success, Failure, Unavailable (hardware missing or
//     disabled — e.g. motors in this prototype), Pending (started, finishes later) or Rejected
//     (bad request). Nothing is reported as done unless its handler says so.
//   * Handlers are bound by the firmware; an unbound action is Unavailable ("not_supported").
//   * Motion still goes through MotorSafety; the registry adds no way around it.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include <ArduinoJson.h>

#include "robot_types.h"

namespace robot {

enum class ActionId : uint8_t {
  CapturePhoto, AnalyzeImage, OpenGame, ExitGame, ChangeExpression, SetVolume, MuteMic, UnmuteMic,
  EnterStandby, WakeUp, ReadDistance, EnablePairing, MoveRobot, StopRobot, WaveArm, Dance, kCount
};
enum class ActionStatus : uint8_t { Success, Failure, Unavailable, Pending, Rejected, kCount };
enum class MoveDir : uint8_t { None, Forward, Backward, Left, Right, kCount };

const char* toString(ActionId a);
const char* toString(ActionStatus s);
const char* toString(MoveDir d);
bool parseActionId(const char* s, ActionId& out);
// The games a request may name (the game library registers itself against these ids).
bool isKnownGame(const char* id);

constexpr size_t kGameIdBytes = 12;
constexpr uint16_t kMoveMinMs = 100, kMoveMaxMs = 3000, kMoveDefaultMs = 800;

struct ActionRequest {
  ActionId id = ActionId::StopRobot;
  char game[kGameIdBytes + 1] = {0};  // open_game
  Expression expr = Expression::Idle; // change_expression
  int16_t volume = -1;                // set_volume 0..100
  MoveDir dir = MoveDir::None;        // move_robot
  uint16_t ms = 0;                    // move_robot duration (clamped to 100..3000)
};

struct ActionResult {
  ActionStatus status = ActionStatus::Failure;
  char code[32] = {0};  // machine-readable reason / detail ("motors_disabled", "no_camera", "42cm"...)
  static ActionResult make(ActionStatus s, const char* code);
};

// Strict parse of {"name": "...", ...args} into a request. Unknown names, missing or out-of-range
// arguments and arguments that do not belong to the action are all refused.
bool parseActionRequest(JsonObjectConst obj, ActionRequest& out, char* err, size_t errLen);
// Re-checks a request (handlers can rely on it): returns false with a reason when invalid.
bool validateAction(const ActionRequest& r, char* err, size_t errLen);

class ActionRegistry {
 public:
  using Handler = ActionResult (*)(const ActionRequest& r, void* ctx);
  void bind(ActionId id, Handler h, void* ctx);
  bool bound(ActionId id) const;
  ActionResult run(const ActionRequest& r);
  uint32_t runs() const { return runs_; }

 private:
  Handler handlers_[(size_t)ActionId::kCount] = {};
  void* ctx_[(size_t)ActionId::kCount] = {};
  uint32_t runs_ = 0;
};

}  // namespace robot
