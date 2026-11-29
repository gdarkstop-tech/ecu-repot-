#include "pad_hub.h"

#include <math.h>

namespace robot {

void PadHub::openPairing(uint32_t now, uint32_t ms) {
  pairingOpen_ = true;
  pairingUntil_ = now + ms;
}

bool PadHub::pairingOpen(uint32_t now) const { return pairingOpen_ && (int32_t)(pairingUntil_ - now) > 0; }

uint32_t PadHub::pairingLeftMs(uint32_t now) const { return pairingOpen(now) ? pairingUntil_ - now : 0; }

bool PadHub::acceptConnection(uint64_t addr, bool bonded, uint32_t now) const {
  int known = players_.playerOf(addr);
  if (known) return !players_.connected(known);   // our controller coming back
  if (!players_.hasFreeSlot()) return false;      // two controllers already
  if (bonded) return true;                        // paired earlier (e.g. before a reboot)
  return pairingOpen(now);                        // a stranger: only while a person allows pairing
}

int PadHub::onConnected(uint64_t addr, bool bonded, uint32_t now, MotorSafety* safety) {
  if (!acceptConnection(addr, bonded, now)) return 0;
  int p = players_.connect(addr);
  if (!p) return 0;
  PadSlot& s = slots_[p - 1];
  uint32_t connects = s.connects + 1, disconnects = s.disconnects;
  s = PadSlot();
  s.connected = true;
  s.addr = addr;
  s.connectedAt = now;
  s.connects = connects;
  s.disconnects = disconnects;
  trackers_[p - 1].reset();
  if (safety) safety->onSourceConnected(sourceOf(p), now);  // neutral stick needed before driving
  if (players_.count() == kPlayers) closePairing();
  return p;
}

void PadHub::onDisconnected(uint64_t addr, uint32_t now, MotorSafety* safety) {
  int p = players_.playerOf(addr);
  if (!p) return;
  players_.disconnect(addr);
  PadSlot& s = slots_[p - 1];
  if (!s.connected) return;
  s.connected = false;
  s.disconnects++;
  GamepadState off;  // releases every held button
  PadEdges e = trackers_[p - 1].update(off);
  s.pending.released |= e.released;
  s.state = off;
  if (safety) safety->onSourceDisconnected(sourceOf(p), now);
}

void PadHub::onReport(uint64_t addr, const GamepadState& in, uint32_t now) {
  int p = players_.playerOf(addr);
  if (!p || !slots_[p - 1].connected) return;
  PadSlot& s = slots_[p - 1];
  if (s.reports > 0) {
    s.lastGapMs = now - s.lastReportAt;
    if (s.lastGapMs > s.maxGapMs) s.maxGapMs = s.lastGapMs;
  }
  s.lastReportAt = now;
  s.reports++;
  s.stale = false;
  GamepadState st = in;
  st.connected = true;
  PadEdges e = trackers_[p - 1].update(st);  // also sanitises st
  s.state = st;
  s.pending.pressed |= e.pressed;
  s.pending.released |= e.released;
}

void PadHub::setBattery(uint64_t addr, int percent) {
  int p = players_.playerOf(addr);
  if (p) slots_[p - 1].battery = (int8_t)(percent < 0 ? -1 : (percent > 100 ? 100 : percent));
}

void PadHub::setRssi(uint64_t addr, int rssi) {
  int p = players_.playerOf(addr);
  if (p) slots_[p - 1].rssi = (int16_t)rssi;
}

void PadHub::forgetAll() {
  for (int p = 1; p <= kPlayers; p++) players_.release(p);
  for (auto& s : slots_) s = PadSlot();
  for (auto& t : trackers_) t.reset();
}

int PadHub::tick(uint32_t now, OpMode mode, MotorSafety* safety, PadAct* out, int max) {
  if (pairingOpen_ && !pairingOpen(now)) pairingOpen_ = false;
  int n = 0;
  for (int p = 1; p <= kPlayers; p++) {
    PadSlot& s = slots_[p - 1];
    if (s.connected) {
      uint32_t since = now - (s.reports ? s.lastReportAt : s.connectedAt);
      s.stale = since > kReportStaleMs;
    }
    PadAction acts[8];
    int k = mapping_.actions(mode, s.pending.pressed, acts, 8);
    for (int i = 0; i < k; i++) {
      if (acts[i] == PadAction::EStop && safety) safety->emergencyStop(sourceOf(p), now);  // anyone may stop
      if (n < max) out[n++] = PadAct{p, acts[i]};
    }
    s.pending = PadEdges();
  }
  if (!safety) return n;

  const PadSlot& p1 = slots_[0];
  // Clearing an emergency stop is deliberate: player 1 holds A for a second with the stick centred.
  bool aHeld = p1.connected && (p1.state.buttons & kPadA);
  bool centred = sqrtf(p1.state.lx * p1.state.lx + p1.state.ly * p1.state.ly) <= safety->config().limits.deadzone;
  if (safety->state() == SafetyState::EStop && aHeld && centred) {
    if (!aHeldSince_) aHeldSince_ = now ? now : 1;
    if (now - aHeldSince_ >= kClearEStopHoldMs) {
      safety->clearEmergencyStop(now);
      aHeldSince_ = 0;
    }
  } else {
    aHeldSince_ = 0;
  }

  // Player 1 drives, only in driving mode. The held stick is re-sent every loop while the link
  // is up; input that stopped arriving counts as neutral.
  if (mode == OpMode::Driving && p1.connected) {
    DriveRequest r;
    r.src = DriveSource::Pad1;
    if (!p1.stale) {
      r.x = p1.state.lx;
      r.y = p1.state.ly;
      r.lt = p1.state.lt;
      r.rt = p1.state.rt;
    }
    safety->submit(r, now);
  }
  return n;
}

}  // namespace robot
