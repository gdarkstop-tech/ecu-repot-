#include "action_registry.h"

#include <stdio.h>
#include <string.h>

#include "gateway_reply.h"

namespace robot {
namespace {

const char* const kActions[] = {"capture_photo",  "analyze_camera_image", "open_game",   "exit_game",
                                "change_expression", "set_volume",        "mute_microphone",
                                "unmute_microphone", "enter_standby",     "wake_up",     "read_distance",
                                "enable_controller_pairing", "move_robot", "stop_robot", "wave_arm", "dance"};
const char* const kStatus[] = {"success", "failure", "unavailable", "pending", "rejected"};
const char* const kDirs[] = {"none", "forward", "backward", "left", "right"};
const char* const kGames[] = {"snake", "pong",     "xo",    "breakout", "blocks", "reaction", "simon",
                              "rps",   "chess",    "checkers", "connect4", "tanks", "memory"};
static_assert(sizeof(kActions) / sizeof(*kActions) == (size_t)ActionId::kCount, "actions");
static_assert(sizeof(kStatus) / sizeof(*kStatus) == (size_t)ActionStatus::kCount, "status");
static_assert(sizeof(kDirs) / sizeof(*kDirs) == (size_t)MoveDir::kCount, "dirs");

bool fail(char* err, size_t n, const char* why) {
  if (err && n) snprintf(err, n, "%s", why);
  return false;
}

// Keys each action accepts besides "name" (and "cmd"/"id" when it arrives on the USB console).
bool keyAllowed(ActionId a, const char* k) {
  if (!strcmp(k, "name") || !strcmp(k, "cmd") || !strcmp(k, "id") || !strcmp(k, "v")) return true;
  switch (a) {
    case ActionId::OpenGame: return !strcmp(k, "game");
    case ActionId::ChangeExpression: return !strcmp(k, "expression");
    case ActionId::SetVolume: return !strcmp(k, "volume");
    case ActionId::MoveRobot: return !strcmp(k, "direction") || !strcmp(k, "ms");
    default: return false;
  }
}

bool parseDir(const char* s, MoveDir& d) {
  for (size_t i = 1; i < (size_t)MoveDir::kCount; i++)
    if (!strcmp(s, kDirs[i])) {
      d = (MoveDir)i;
      return true;
    }
  return false;
}

}  // namespace

const char* toString(ActionId a) { return (size_t)a < (size_t)ActionId::kCount ? kActions[(size_t)a] : "?"; }
const char* toString(ActionStatus s) { return (size_t)s < (size_t)ActionStatus::kCount ? kStatus[(size_t)s] : "?"; }
const char* toString(MoveDir d) { return (size_t)d < (size_t)MoveDir::kCount ? kDirs[(size_t)d] : "?"; }

bool parseActionId(const char* s, ActionId& out) {
  if (!s) return false;
  for (size_t i = 0; i < (size_t)ActionId::kCount; i++)
    if (!strcmp(s, kActions[i])) {
      out = (ActionId)i;
      return true;
    }
  return false;
}

bool isKnownGame(const char* id) {
  if (!id) return false;
  for (const char* g : kGames)
    if (!strcmp(id, g)) return true;
  return false;
}

ActionResult ActionResult::make(ActionStatus s, const char* code) {
  ActionResult r;
  r.status = s;
  snprintf(r.code, sizeof(r.code), "%s", code ? code : "");
  return r;
}

bool parseActionRequest(JsonObjectConst obj, ActionRequest& out, char* err, size_t n) {
  if (obj.isNull()) return fail(err, n, "not_object");
  ActionRequest r;
  const char* name = obj["name"] | (const char*)nullptr;
  if (!name || !parseActionId(name, r.id)) return fail(err, n, "unknown_action");
  for (JsonPairConst kv : obj)
    if (!keyAllowed(r.id, kv.key().c_str())) return fail(err, n, "unexpected_argument");
  switch (r.id) {
    case ActionId::OpenGame: {
      const char* g = obj["game"] | "";
      if (strlen(g) > kGameIdBytes || !isKnownGame(g)) return fail(err, n, "unknown_game");
      snprintf(r.game, sizeof(r.game), "%s", g);
      break;
    }
    case ActionId::ChangeExpression: {
      const char* e = obj["expression"] | "";
      Expression x;
      if (!parseExpression(e, x) || !isReplyMood(x)) return fail(err, n, "bad_expression");
      r.expr = x;
      break;
    }
    case ActionId::SetVolume: {
      JsonVariantConst v = obj["volume"];
      if (!v.is<int>() || v.as<int>() < 0 || v.as<int>() > 100) return fail(err, n, "bad_volume");
      r.volume = (int16_t)v.as<int>();
      break;
    }
    case ActionId::MoveRobot: {
      if (!parseDir(obj["direction"] | "", r.dir)) return fail(err, n, "bad_direction");
      JsonVariantConst ms = obj["ms"];
      if (ms.isNull()) {
        r.ms = kMoveDefaultMs;
      } else {
        if (!ms.is<int>()) return fail(err, n, "bad_duration");
        int v = ms.as<int>();
        r.ms = (uint16_t)(v < kMoveMinMs ? kMoveMinMs : (v > kMoveMaxMs ? kMoveMaxMs : v));
      }
      break;
    }
    default:
      break;
  }
  out = r;
  return true;
}

bool validateAction(const ActionRequest& r, char* err, size_t n) {
  if ((size_t)r.id >= (size_t)ActionId::kCount) return fail(err, n, "unknown_action");
  switch (r.id) {
    case ActionId::OpenGame:
      if (!isKnownGame(r.game)) return fail(err, n, "unknown_game");
      break;
    case ActionId::ChangeExpression:
      if (!isReplyMood(r.expr)) return fail(err, n, "bad_expression");
      break;
    case ActionId::SetVolume:
      if (r.volume < 0 || r.volume > 100) return fail(err, n, "bad_volume");
      break;
    case ActionId::MoveRobot:
      if (r.dir == MoveDir::None || (size_t)r.dir >= (size_t)MoveDir::kCount) return fail(err, n, "bad_direction");
      if (r.ms < kMoveMinMs || r.ms > kMoveMaxMs) return fail(err, n, "bad_duration");
      break;
    default:
      break;
  }
  return true;
}

void ActionRegistry::bind(ActionId id, Handler h, void* ctx) {
  if ((size_t)id >= (size_t)ActionId::kCount) return;
  handlers_[(size_t)id] = h;
  ctx_[(size_t)id] = ctx;
}

bool ActionRegistry::bound(ActionId id) const {
  return (size_t)id < (size_t)ActionId::kCount && handlers_[(size_t)id] != nullptr;
}

ActionResult ActionRegistry::run(const ActionRequest& r) {
  char why[32];
  if (!validateAction(r, why, sizeof(why))) return ActionResult::make(ActionStatus::Rejected, why);
  if (!bound(r.id)) return ActionResult::make(ActionStatus::Unavailable, "not_supported");
  runs_++;
  return handlers_[(size_t)r.id](r, ctx_[(size_t)r.id]);
}

}  // namespace robot
