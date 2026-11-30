// games: BMO's mini-games on the CURRENT hardware (1.3" SH1106 OLED + Xbox controllers over BLE).
//
// The same display-independent arcade (lib/robot_games/arcade.h) that will drive the 3.5"
// ILI9488 runs here and is drawn in black and white on the OLED (arcade_oled.h). Controllers use
// the same verified path as pad_diag: NimBLE -> XboxDecoder -> PadHub (pairing policy, player
// slots, stale-link handling).
//
//   Pairing : opens by itself on the first start (no bonded controller), or hold the robot's
//             button ~1 s. Then hold the controller's pairing button until the Xbox logo flashes.
//   Safety  : games never drive: motor and servo pins are held LOW from the first line, no motor
//             code runs, no Wi-Fi, no microphone, no network.
//   Stats   : saved in flash (NVS "arcade") only after a game ends, never every frame.
//
//   pio run -e games -t upload && pio device monitor -e games
#include <Arduino.h>
#include <Preferences.h>
#include <esp_system.h>
#include <string.h>

#include "arcade.h"
#include "arcade_oled.h"
#include "ble_pads.h"
#include "board_pins.h"
#include "board_safety.h"
#include "gamepad.h"
#include "hw_debug_link.h"
#include "hw_display.h"
#include "hw_settings.h"
#include "motor_safety.h"
#include "pad_hub.h"
#include "xbox_report.h"

#ifndef GAMES_VERSION
#define GAMES_VERSION "0.9.0-games"
#endif

// BMO's chess search recurses (about 1-2 KB of stack per ply): give the loop task room.
SET_LOOP_TASK_STACK_SIZE(32 * 1024);

using namespace robot;

// The arcade's button bits are the controller's (gamepad.h): checked at compile time.
static_assert(games::kBtnA == kPadA && games::kBtnB == kPadB && games::kBtnX == kPadX && games::kBtnY == kPadY &&
                  games::kBtnMenu == kPadMenu && games::kBtnView == kPadView && games::kBtnUp == kPadUp &&
                  games::kBtnDown == kPadDown && games::kBtnLeft == kPadLeft && games::kBtnRight == kPadRight &&
                  games::kBtnLB == kPadLB && games::kBtnRB == kPadRB,
              "arcade button bits must match gamepad.h");

namespace {

DebugLink g_link;
SettingsStore g_store;
Settings g_settings;
OledDisplay g_oled;
Button g_button;
MotorSafety g_safety;  // only for the hub's bookkeeping; its outputs are never used here
PadHub g_hub;
BlePads g_ble;
XboxDecoder g_decoder[BlePads::kSlots];
uint32_t g_seen[BlePads::kSlots] = {0, 0}, g_auxSeen[BlePads::kSlots] = {0, 0};
int g_playerOfSlot[BlePads::kSlots] = {0, 0};
games::Arcade g_arcade;  // ~30 KB, static (internal RAM)
games::GameStats g_saved[games::kGames];
Preferences g_prefs;

void handleBleEvents(uint32_t now) {
  BlePadEvent ev;
  char line[120];
  while (g_ble.pollEvent(ev)) {
    switch (ev.type) {
      case BlePadEvent::Type::Connected: {
        int p = g_hub.onConnected(ev.addr, ev.bonded, now, &g_safety);
        if (!p) {
          g_ble.disconnect(ev.addr);
          g_link.writeLine("{\"evt\":\"ble\",\"state\":\"refused\",\"why\":\"pairing_closed\"}");
          break;
        }
        g_playerOfSlot[ev.slot] = p;
        g_decoder[ev.slot].reset();
        g_seen[ev.slot] = g_auxSeen[ev.slot] = 0;
        snprintf(line, sizeof(line), "{\"evt\":\"ble\",\"state\":\"connected\",\"player\":%d,\"bonded\":%s}", p,
                 ev.bonded ? "true" : "false");
        g_link.writeLine(line);
        break;
      }
      case BlePadEvent::Type::Disconnected: {
        int p = g_hub.playerOf(ev.addr);
        g_hub.onDisconnected(ev.addr, now, &g_safety);
        if (ev.slot < BlePads::kSlots) g_playerOfSlot[ev.slot] = 0;
        snprintf(line, sizeof(line), "{\"evt\":\"ble\",\"state\":\"disconnected\",\"player\":%d}", p);
        g_link.writeLine(line);
        break;
      }
      case BlePadEvent::Type::Battery: g_hub.setBattery(ev.addr, ev.value); break;
      case BlePadEvent::Type::Rssi: g_hub.setRssi(ev.addr, ev.value); break;
      case BlePadEvent::Type::Info:
        snprintf(line, sizeof(line), "{\"evt\":\"ble\",\"info\":\"%s\"}", ev.text);
        g_link.writeLine(line);
        break;
    }
  }
}

void handleReports(uint32_t now) {
  for (int slot = 0; slot < BlePads::kSlots; slot++) {
    BlePadReport rep;
    if (!g_ble.latest(slot, rep) || !g_playerOfSlot[slot]) continue;
    GamepadState st;
    bool changed = false;
    if (rep.auxSeq != g_auxSeen[slot]) {
      g_auxSeen[slot] = rep.auxSeq;
      changed |= g_decoder[slot].feed(rep.auxId ? rep.auxId : 2, rep.aux, rep.auxLen, st);
    }
    if (rep.seq != g_seen[slot]) {
      g_seen[slot] = rep.seq;
      changed |= g_decoder[slot].feed(rep.mainId ? rep.mainId : 1, rep.main, rep.mainLen, st);
    }
    if (changed) g_hub.onReport(rep.addr, st, now);
  }
}

games::PadIn padIn(int player) {
  const PadSlot& s = g_hub.slot(player);
  games::PadIn in;
  in.connected = s.connected && !s.stale;
  if (!in.connected) return in;  // a lost controller presses nothing
  in.pressed = s.pending.pressed;
  in.held = s.state.buttons;
  in.lx = s.state.lx;
  in.ly = s.state.ly;
  return in;
}

void loadStats() {
  g_prefs.begin("arcade", true);
  size_t n = g_prefs.getBytes("stats", g_saved, sizeof(g_saved));
  g_prefs.end();
  if (n != sizeof(g_saved)) memset(g_saved, 0, sizeof(g_saved));
  for (int i = 0; i < games::kGames; i++) g_arcade.setStats((games::GameId)i, g_saved[i]);
}

void saveStatsIfChanged() {
  games::GameStats now[games::kGames];
  for (int i = 0; i < games::kGames; i++) now[i] = g_arcade.stats((games::GameId)i);
  if (memcmp(now, g_saved, sizeof(now)) == 0) return;
  memcpy(g_saved, now, sizeof(now));
  g_prefs.begin("arcade", false);
  g_prefs.putBytes("stats", g_saved, sizeof(g_saved));
  g_prefs.end();
}

// A small banner on the OLED's last line when there is something to do with the controllers.
void statusOverlay(u8g2_t* g, uint32_t now) {
  const char* msg = nullptr;
  char buf[32];
  if (g_hub.pairingOpen(now)) {
    snprintf(buf, sizeof(buf), "Pairing open %lus", (unsigned long)(g_hub.pairingLeftMs(now) / 1000));
    msg = buf;
  } else if (!g_hub.slot(1).connected && !g_hub.slot(2).connected) {
    msg = "Hold button: pair pad";
  }
  if (!msg) return;
  u8g2_SetFont(g, u8g2_font_5x7_tr);
  int w = u8g2_GetStrWidth(g, msg) + 6;
  u8g2_SetDrawColor(g, 1);
  u8g2_DrawRBox(g, 64 - w / 2, 54, w, 10, 2);
  u8g2_SetDrawColor(g, 0);
  u8g2_DrawStr(g, 64 - w / 2 + 3, 62, msg);
  u8g2_SetDrawColor(g, 1);
}

}  // namespace

void setup() {
  boardSafeOutputs();  // motor driver inputs + servo signal LOW, before anything else
  g_link.begin(115200);
  uint32_t now = millis();
  g_store.load(g_settings);
  g_oled.begin(g_settings.oledDriver);
  g_button.begin(PIN_MUTE_BUTTON);
  g_safety.begin(now);
  g_safety.finishInit(now);
  g_safety.setGameMode(true, now);  // belt and braces: game mode refuses any drive request
  bool bleOk = g_ble.begin("BMO");
  g_arcade.begin(esp_random());
  loadStats();
  char line[200];
  snprintf(line, sizeof(line),
           "{\"evt\":\"boot\",\"fw\":\"%s\",\"oled\":%s,\"ble\":%s,\"bonds\":%d,\"heap\":%u,\"actuators\":\"held_low\"}",
           GAMES_VERSION, g_oled.present() ? "true" : "false", bleOk ? "true" : "false", g_ble.bonds(),
           (unsigned)ESP.getFreeHeap());
  g_link.writeLine(line);
  if (g_ble.bonds() == 0) g_hub.openPairing(now);  // first start: let a controller pair
}

void loop() {
  static uint32_t last = millis(), lastFrame = 0, lastSave = 0;
  uint32_t now = millis();
  uint32_t dt = now - last;
  last = now;
  if (dt > 100) dt = 100;  // after a long BMO chess move, do not jump the games forward

  if (g_button.poll(now) == Button::Event::Long) {
    g_hub.openPairing(now);
    g_link.writeLine("{\"evt\":\"pairing\",\"open\":true,\"seconds\":60}");
  }
  handleBleEvents(now);
  handleReports(now);

  games::PadIn p1 = padIn(1), p2 = padIn(2);
  PadAct acts[8];
  g_hub.tick(now, OpMode::Game, &g_safety, acts, 8);  // clears the collected button edges
  g_arcade.update(dt, p1, p2);
  g_arcade.takeExitRequest();  // nothing to leave to in this firmware: stay in the games

  g_ble.allowNew(g_hub.pairingOpen(now));
  g_ble.setWanted(g_hub.wantsMoreControllers());

  if (now - lastFrame >= 33) {  // ~30 fps (the I2C transfer takes ~25 ms)
    lastFrame = now;
    drawArcadeOled(g_oled.u8g2(), g_arcade);
    statusOverlay(g_oled.u8g2(), now);
    g_oled.flush();
  }
  g_oled.maintain(now);
  if (now - lastSave >= 2000) {
    lastSave = now;
    saveStatsIfChanged();
  }
  delay(1);
}
