// Controller diagnostic firmware (Phase 2) — Xbox Wireless Controller 1708 over Bluetooth LE.
//
// A SEPARATE firmware: the robot's AI firmware is untouched. It pairs up to two controllers
// (NimBLE, no framework change), shows their input on the OLED and as JSON lines on USB,
// measures the Bluetooth link (report rate, longest gap, RSSI, connection parameters,
// reconnects), feeds player 1's stick to the motor-safety layer with SIMULATED wheel outputs,
// gated by the real VL53L0X, and can run a Wi-Fi + Bluetooth coexistence check.
//
// Safety: no motor or servo pin is ever driven HIGH (boardSafeOutputs() holds them LOW).
// Settings and Bluetooth bonds live in NVS: flashing the robot firmware back keeps both.
//
// USB console (type a word + Enter, e.g. in `pio device monitor`):
//   pair | pair off | forget | view 1|2 | mode drive|menu|companion|game | raw on|off | stats
//   drive_auth on|off | estop | estop off | wifi on|off | help
#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <math.h>
#include <string.h>

#include "board_pins.h"
#include "board_safety.h"
#include "ble_pads.h"
#include "ca_roots.h"
#include "distance_monitor.h"
#include "gamepad.h"
#include "hw_debug_link.h"
#include "hw_display.h"
#include "hw_distance.h"
#include "hw_settings.h"
#include "motor_safety.h"
#include "pad_hub.h"
#include "pad_screen.h"
#include <clib/u8g2.h>
#include "xbox_report.h"

using namespace robot;

#ifndef PAD_DIAG_VERSION
#define PAD_DIAG_VERSION "0.8.0-paddiag"
#endif

namespace {

DebugLink g_link;
SettingsStore g_store;
Settings g_settings;
OledDisplay g_oled;
Button g_button;
RangeSensor g_tof;
DistanceMonitor g_range;
MotorSafety g_safety;
PadHub g_hub;
BlePads g_ble;
XboxDecoder g_decoder[BlePads::kSlots];
uint32_t g_seen[BlePads::kSlots] = {0, 0}, g_auxSeen[BlePads::kSlots] = {0, 0};
uint32_t g_rateBase[BlePads::kSlots] = {0, 0};
uint16_t g_rate[BlePads::kSlots] = {0, 0};
int g_playerOfSlot[BlePads::kSlots] = {0, 0};
uint16_t g_conn[BlePads::kSlots][3] = {};  // interval (1.25 ms), latency, timeout (10 ms)

OpMode g_mode = OpMode::Driving;
int g_view = 1;
bool g_raw = false;
char g_note[40] = "";
WheelCmd g_reported;
uint32_t g_lastMotorsEvt = 0, g_lastPadEvt[2] = {0, 0}, g_lastRaw[2] = {0, 0};
GamepadState g_padReported[2];
bool g_wasPairing = false;

// ---------------------------------------------------------------- Wi-Fi coexistence (own task)
volatile bool g_wifiWanted = false;
volatile int g_wifiHttp = 0;
volatile uint32_t g_wifiMs = 0, g_wifiChecks = 0, g_wifiFails = 0;

void wifiTask(void*) {
  bool started = false;
  uint32_t lastCheck = 0;
  for (;;) {
    if (!g_wifiWanted) {
      if (started) {
        WiFi.disconnect(true);
        WiFi.mode(WIFI_OFF);
        started = false;
      }
      vTaskDelay(pdMS_TO_TICKS(200));
      continue;
    }
    if (!started) {
      WiFi.mode(WIFI_STA);
      WiFi.begin(g_settings.wifiSsid, g_settings.wifiPass);
      started = true;
    }
    if (WiFi.status() == WL_CONNECTED && g_settings.gatewayUrl[0] && millis() - lastCheck > 15000) {
      lastCheck = millis();
      bool secure = strncmp(g_settings.gatewayUrl, "https://", 8) == 0;
      WiFiClientSecure tls;
      WiFiClient plain;
      WiFiClient* client = &plain;
      if (secure) {
        tls.setCACert(kGatewayRootCAs);  // certificate checked, never skipped
        tls.setHandshakeTimeout(15);
        client = &tls;
      }
      HTTPClient http;
      http.setConnectTimeout(8000);
      http.setTimeout(10000);
      uint32_t t0 = millis();
      int code = -1;
      if (http.begin(*client, String(g_settings.gatewayUrl) + "/healthz")) {  // public, no token sent
        code = http.GET();
        http.end();
      }
      g_wifiMs = millis() - t0;
      g_wifiHttp = code;
      g_wifiChecks++;
      if (code != 200) g_wifiFails++;
    }
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

// ---------------------------------------------------------------- output helpers
const char* resetReason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power_on";
    case ESP_RST_SW: return "software";
    case ESP_RST_PANIC: return "panic";
    case ESP_RST_INT_WDT: return "interrupt_watchdog";
    case ESP_RST_TASK_WDT: return "task_watchdog";
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_BROWNOUT: return "brownout";
    default: return "other";
  }
}

void addrText(uint64_t a, char* out, size_t n) {
  snprintf(out, n, "%02X:%02X:%02X:%02X:%02X:%02X", (unsigned)(a >> 40) & 0xFF, (unsigned)(a >> 32) & 0xFF,
           (unsigned)(a >> 24) & 0xFF, (unsigned)(a >> 16) & 0xFF, (unsigned)(a >> 8) & 0xFF, (unsigned)a & 0xFF);
}

void buttonList(uint32_t bits, char* out, size_t n) {
  size_t pos = 0;
  out[0] = 0;
  for (int i = 0; i < kPadButtonCount && pos + 8 < n; i++)
    if (bits & (1u << i)) pos += snprintf(out + pos, n - pos, "%s\"%s\"", pos ? "," : "", padButtonName(1u << i));
}

void note(const char* text) { snprintf(g_note, sizeof(g_note), "%s", text); }

void emitStats(uint32_t now) {
  char line[640];
  int pos = snprintf(line, sizeof(line),
                     "{\"evt\":\"stats\",\"uptime_s\":%lu,\"heap\":%u,\"heap_min\":%u,\"psram\":%u,"
                     "\"loop_stack_free\":%u,\"ble_stack_free\":%u,\"bonds\":%d,\"scanning\":%s,\"mode\":\"%s\","
                     "\"safety\":\"%s\",\"range\":\"%s\"",
                     (unsigned long)(now / 1000), (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(),
                     (unsigned)ESP.getFreePsram(), (unsigned)uxTaskGetStackHighWaterMark(nullptr),
                     (unsigned)g_ble.taskStackFree(), g_ble.bonds(), g_ble.scanning() ? "true" : "false",
                     toString(g_mode), toString(g_safety.state()), toString(g_range.state(now)));
  for (int p = 1; p <= 2; p++) {
    const PadSlot& s = g_hub.slot(p);
    int slot = g_playerOfSlot[0] == p ? 0 : (g_playerOfSlot[1] == p ? 1 : -1);
    BlePadReport rep;
    uint32_t gap = (slot >= 0 && g_ble.latest(slot, rep)) ? rep.maxGap : s.maxGapMs;
    pos += snprintf(line + pos, sizeof(line) - pos,
                    ",\"p%d\":{\"on\":%s,\"reports\":%lu,\"rate\":%u,\"max_gap_ms\":%lu,\"rssi\":%d,\"battery\":%d,"
                    "\"connects\":%lu,\"disconnects\":%lu",
                    p, s.connected ? "true" : "false", (unsigned long)s.reports, slot >= 0 ? g_rate[slot] : 0,
                    (unsigned long)gap, s.rssi, s.battery, (unsigned long)s.connects, (unsigned long)s.disconnects);
    if (slot >= 0)
      pos += snprintf(line + pos, sizeof(line) - pos, ",\"interval_ms\":%.2f,\"latency\":%u,\"timeout_ms\":%u",
                      g_conn[slot][0] * 1.25f, g_conn[slot][1], g_conn[slot][2] * 10u);
    pos += snprintf(line + pos, sizeof(line) - pos, "}");
  }
  if (g_wifiWanted)
    pos += snprintf(line + pos, sizeof(line) - pos,
                    ",\"wifi\":{\"connected\":%s,\"rssi\":%d,\"checks\":%lu,\"fails\":%lu,\"last_http\":%d,\"last_ms\":%lu}",
                    WiFi.status() == WL_CONNECTED ? "true" : "false", (int)WiFi.RSSI(), (unsigned long)g_wifiChecks,
                    (unsigned long)g_wifiFails, (int)g_wifiHttp, (unsigned long)g_wifiMs);
  snprintf(line + pos, sizeof(line) - pos, "}");
  g_link.writeLine(line);
}

// ---------------------------------------------------------------- console
void onLine(const char* raw, size_t len, void*) {
  char line[64];
  size_t n = len < sizeof(line) - 1 ? len : sizeof(line) - 1;
  memcpy(line, raw, n);
  line[n] = 0;
  while (n && (line[n - 1] == '\r' || line[n - 1] == ' ')) line[--n] = 0;
  uint32_t now = millis();
  char out[160];
  if (!strcmp(line, "pair")) {
    g_hub.openPairing(now);
    note("pairing open 60 s");
  } else if (!strcmp(line, "pair off")) {
    g_hub.closePairing();
  } else if (!strcmp(line, "forget")) {
    g_hub.forgetAll();
    g_ble.forgetAll();
    g_safety.onSourceDisconnected(DriveSource::Pad1, now);
    note("bonds deleted");
  } else if (!strncmp(line, "view ", 5)) {
    g_view = line[5] == '2' ? 2 : 1;
  } else if (!strncmp(line, "mode ", 5)) {
    const char* m = line + 5;
    g_mode = !strcmp(m, "menu") ? OpMode::Menu
             : !strcmp(m, "companion") ? OpMode::Companion
             : !strcmp(m, "game") ? OpMode::Game
                                  : OpMode::Driving;
    g_safety.setGameMode(g_mode == OpMode::Game, now);
  } else if (!strcmp(line, "raw on") || !strcmp(line, "raw off")) {
    g_raw = line[5] == 'n';
  } else if (!strcmp(line, "stats")) {
    emitStats(now);
    return;
  } else if (!strcmp(line, "drive_auth on") || !strcmp(line, "drive_auth off")) {
    g_safety.setAuthorized(line[12] == 'n', now);  // authorizes the SIMULATED outputs only
  } else if (!strcmp(line, "estop")) {
    g_safety.emergencyStop(DriveSource::Console, now);
  } else if (!strcmp(line, "estop off")) {
    g_safety.clearEmergencyStop(now);
  } else if (!strcmp(line, "wifi on")) {
    if (!g_settings.wifiConfigured()) {
      g_link.writeLine("{\"evt\":\"ack\",\"ok\":false,\"cmd\":\"wifi on\",\"err\":\"no_wifi_settings\",\"hint\":\"set Wi-Fi with the robot firmware first\"}");
      return;
    }
    g_wifiWanted = true;
  } else if (!strcmp(line, "wifi off")) {
    g_wifiWanted = false;
  } else if (!strcmp(line, "help")) {
    g_link.writeLine("{\"evt\":\"help\",\"commands\":\"pair | pair off | forget | view 1|2 | mode drive|menu|companion|game | "
                     "raw on|off | stats | drive_auth on|off | estop | estop off | wifi on|off\"}");
    return;
  } else if (n == 0 || line[0] == '{') {
    return;  // ignore blank lines and the robot firmware's JSON commands
  } else {
    snprintf(out, sizeof(out), "{\"evt\":\"ack\",\"ok\":false,\"err\":\"unknown_command\",\"cmd\":\"%.32s\"}", line);
    g_link.writeLine(out);
    return;
  }
  snprintf(out, sizeof(out), "{\"evt\":\"ack\",\"ok\":true,\"cmd\":\"%.32s\",\"safety\":\"%s\",\"mode\":\"%s\"}", line,
           toString(g_safety.state()), toString(g_mode));
  g_link.writeLine(out);
}

void onOverflow(void*) { g_link.writeLine("{\"evt\":\"ack\",\"ok\":false,\"err\":\"line_too_long\"}"); }

// ---------------------------------------------------------------- Bluetooth -> hub
void handleBleEvents(uint32_t now) {
  BlePadEvent ev;
  char a[20], line[220];
  while (g_ble.pollEvent(ev)) {
    addrText(ev.addr, a, sizeof(a));
    switch (ev.type) {
      case BlePadEvent::Type::Connected: {
        int p = g_hub.onConnected(ev.addr, ev.bonded, now, &g_safety);
        if (!p) {
          g_ble.disconnect(ev.addr);
          snprintf(line, sizeof(line), "{\"evt\":\"ble\",\"state\":\"refused\",\"addr\":\"%s\"}", a);
          note("refused (pairing closed?)");
          break;
        }
        g_playerOfSlot[ev.slot] = p;
        g_decoder[ev.slot].reset();
        g_seen[ev.slot] = g_auxSeen[ev.slot] = 0;
        g_conn[ev.slot][0] = ev.interval;
        g_conn[ev.slot][1] = ev.latency;
        g_conn[ev.slot][2] = ev.timeout;
        g_view = p;
        snprintf(line, sizeof(line),
                 "{\"evt\":\"ble\",\"state\":\"connected\",\"p\":%d,\"addr\":\"%s\",\"bonded\":%s,\"inputs\":%d,"
                 "\"interval_ms\":%.2f,\"latency\":%u,\"timeout_ms\":%u}",
                 p, a, ev.bonded ? "true" : "false", ev.value, ev.interval * 1.25f, ev.latency, ev.timeout * 10u);
        note("connected");
        break;
      }
      case BlePadEvent::Type::Disconnected: {
        int p = g_hub.playerOf(ev.addr);
        g_hub.onDisconnected(ev.addr, now, &g_safety);
        if (ev.slot < BlePads::kSlots) g_playerOfSlot[ev.slot] = 0;
        snprintf(line, sizeof(line), "{\"evt\":\"ble\",\"state\":\"disconnected\",\"p\":%d,\"addr\":\"%s\",\"reason\":%d}",
                 p, a, ev.value);
        note("disconnected");
        break;
      }
      case BlePadEvent::Type::Battery:
        g_hub.setBattery(ev.addr, ev.value);
        snprintf(line, sizeof(line), "{\"evt\":\"battery\",\"p\":%d,\"percent\":%d}", g_hub.playerOf(ev.addr), ev.value);
        break;
      case BlePadEvent::Type::Rssi:
        g_hub.setRssi(ev.addr, ev.value);
        continue;  // shown on the OLED and in stats, not printed every 2 s
      case BlePadEvent::Type::Info:
        snprintf(line, sizeof(line), "{\"evt\":\"ble\",\"info\":\"%s\",\"addr\":\"%s\"}", ev.text, a);
        note(ev.text);
        break;
    }
    g_link.writeLine(line);
  }
}

void hexOf(const uint8_t* d, size_t n, char* out, size_t cap) {
  size_t pos = 0;
  for (size_t i = 0; i < n && pos + 3 < cap; i++) pos += snprintf(out + pos, cap - pos, "%02x", d[i]);
}

void handleReports(uint32_t now) {
  static uint32_t lastRate = 0;
  bool rateTick = now - lastRate >= 1000;
  if (rateTick) lastRate = now;
  for (int slot = 0; slot < BlePads::kSlots; slot++) {
    BlePadReport rep;
    if (!g_ble.latest(slot, rep) || !g_playerOfSlot[slot]) continue;
    int p = g_playerOfSlot[slot];
    if (rateTick) {
      g_rate[slot] = (uint16_t)(rep.count - g_rateBase[slot]);
      g_rateBase[slot] = rep.count;
    }
    GamepadState st;
    bool changed = false;
    if (rep.auxSeq != g_auxSeen[slot]) {
      g_auxSeen[slot] = rep.auxSeq;
      changed |= g_decoder[slot].feed(rep.auxId ? rep.auxId : 2, rep.aux, rep.auxLen, st);
    }
    if (rep.seq != g_seen[slot]) {
      g_seen[slot] = rep.seq;
      if (g_decoder[slot].feed(rep.mainId ? rep.mainId : 1, rep.main, rep.mainLen, st)) changed = true;
      else if (now - g_lastRaw[p - 1] > 1000) {  // a layout we do not know yet: always show it
        char hex[48], line[120];
        hexOf(rep.main, rep.mainLen, hex, sizeof(hex));
        snprintf(line, sizeof(line), "{\"evt\":\"raw\",\"p\":%d,\"id\":%u,\"len\":%u,\"hex\":\"%s\",\"decoded\":false}", p,
                 rep.mainId, rep.mainLen, hex);
        g_link.writeLine(line);
        g_lastRaw[p - 1] = now;
      }
      if (g_raw && now - g_lastRaw[p - 1] >= 100) {
        char hex[48], line[120];
        hexOf(rep.main, rep.mainLen, hex, sizeof(hex));
        snprintf(line, sizeof(line), "{\"evt\":\"raw\",\"p\":%d,\"id\":%u,\"len\":%u,\"hex\":\"%s\"}", p, rep.mainId,
                 rep.mainLen, hex);
        g_link.writeLine(line);
        g_lastRaw[p - 1] = now;
      }
    }
    if (changed) g_hub.onReport(rep.addr, st, now);
  }
}

void emitPadEvents(uint32_t now) {
  char line[200], list1[100], list2[100];
  for (int p = 1; p <= 2; p++) {
    const PadSlot& s = g_hub.slot(p);
    if (s.pending.pressed || s.pending.released) {
      buttonList(s.pending.pressed, list1, sizeof(list1));
      buttonList(s.pending.released, list2, sizeof(list2));
      snprintf(line, sizeof(line), "{\"evt\":\"buttons\",\"p\":%d,\"pressed\":[%s],\"released\":[%s]}", p, list1, list2);
      g_link.writeLine(line);
      if (s.pending.pressed) g_view = p;
    }
    if (!s.connected) continue;
    const GamepadState& a = s.state;
    GamepadState& b = g_padReported[p - 1];
    bool moved = fabsf(a.lx - b.lx) > 0.03f || fabsf(a.ly - b.ly) > 0.03f || fabsf(a.rx - b.rx) > 0.03f ||
                 fabsf(a.ry - b.ry) > 0.03f || fabsf(a.lt - b.lt) > 0.03f || fabsf(a.rt - b.rt) > 0.03f;
    if (moved && now - g_lastPadEvt[p - 1] >= 100) {
      g_lastPadEvt[p - 1] = now;
      b = a;
      snprintf(line, sizeof(line),
               "{\"evt\":\"pad\",\"p\":%d,\"lx\":%.2f,\"ly\":%.2f,\"rx\":%.2f,\"ry\":%.2f,\"lt\":%.2f,\"rt\":%.2f}", p, a.lx,
               a.ly, a.rx, a.ry, a.lt, a.rt);
      g_link.writeLine(line);
    }
  }
}

void handleActions(const PadAct* acts, int n, uint32_t now) {
  char line[120];
  for (int i = 0; i < n; i++) {
    PadAction a = acts[i].action;
    if (a == PadAction::ModeSelect) {  // View cycles the operating mode
      g_mode = g_mode == OpMode::Driving ? OpMode::Menu
               : g_mode == OpMode::Menu ? OpMode::Companion
               : g_mode == OpMode::Companion ? OpMode::Game
                                             : OpMode::Driving;
      g_safety.setGameMode(g_mode == OpMode::Game, now);
    }
    snprintf(line, sizeof(line), "{\"evt\":\"action\",\"p\":%d,\"action\":\"%s\",\"mode\":\"%s\"}", acts[i].player,
             toString(a), toString(g_mode));
    g_link.writeLine(line);
  }
}

void emitMotors(uint32_t now, const WheelCmd& w) {
  StopReason why;
  bool stopped = g_safety.takeStopEvent(why);
  bool changed = fabsf(w.left - g_reported.left) > 0.04f || fabsf(w.right - g_reported.right) > 0.04f ||
                 w.zero() != g_reported.zero();
  if (!stopped && !(changed && now - g_lastMotorsEvt >= 100)) return;
  g_lastMotorsEvt = now;
  g_reported = w;
  char line[200];
  snprintf(line, sizeof(line),
           "{\"evt\":\"motors\",\"sim\":true,\"state\":\"%s\",\"owner\":\"%s\",\"l\":%d,\"r\":%d%s%s%s%s}",
           toString(g_safety.state()), toString(g_safety.owner()), (int)lroundf(w.left * 100), (int)lroundf(w.right * 100),
           g_safety.forwardBlocked() ? ",\"forward_blocked\":true" : "", stopped ? ",\"stop\":\"" : "",
           stopped ? toString(why) : "", stopped ? "\"" : "");
  g_link.writeLine(line);
}

void draw(uint32_t now, const WheelCmd& w) {
  PadScreenModel m;
  m.view = g_view;
  for (int p = 1; p <= 2; p++) {
    const PadSlot& s = g_hub.slot(p);
    m.connected[p - 1] = s.connected;
    m.battery[p - 1] = s.battery;
    m.rssi[p - 1] = s.rssi;
  }
  const PadSlot& v = g_hub.slot(g_view);
  m.state = v.state;
  int slot = g_playerOfSlot[0] == g_view ? 0 : (g_playerOfSlot[1] == g_view ? 1 : -1);
  if (slot >= 0) {
    BlePadReport rep;
    if (g_ble.latest(slot, rep)) m.maxGapMs = (uint16_t)(rep.maxGap > 65535 ? 65535 : rep.maxGap);
    m.rate = g_rate[slot];
  }
  m.pairing = g_hub.pairingOpen(now);
  m.pairingLeftS = (uint16_t)(g_hub.pairingLeftMs(now) / 1000);
  m.scanning = g_ble.scanning();
  m.mode = g_mode == OpMode::Driving ? "drive" : toString(g_mode);
  m.safety = toString(g_safety.state());
  m.wheels = w;
  m.forwardBlocked = g_safety.forwardBlocked();
  RangeState rs = g_range.state(now);
  m.range = toString(rs);
  m.rangeMm = (rs == RangeState::Clear || rs == RangeState::Obstacle) ? g_range.mm() : -1;
  m.note = g_note;
  drawPadScreen(g_oled.u8g2(), m);
  g_oled.flush();
}

}  // namespace

void setup() {
  boardSafeOutputs();  // motor driver inputs + servo signal LOW, before anything else
  g_link.begin(115200);
  uint32_t now = millis();
  bool settingsOk = g_store.load(g_settings);
  g_oled.begin(g_settings.oledDriver);
  g_button.begin(PIN_MUTE_BUTTON);
  bool tofOk = g_tof.begin();
  g_range.setPresent(tofOk);
  g_safety.begin(now);
  g_safety.finishInit(now);  // locked until `drive_auth on` (outputs are simulated anyway)
  bool bleOk = g_ble.begin("BMO");
  xTaskCreatePinnedToCore(wifiTask, "wifichk", 8192, nullptr, 1, nullptr, 0);
  char line[300];
  snprintf(line, sizeof(line),
           "{\"evt\":\"boot\",\"fw\":\"%s\",\"reset\":\"%s\",\"settings\":%s,\"oled\":%s,\"tof\":%s,\"ble\":%s,"
           "\"bonds\":%d,\"heap\":%u,\"psram\":%u,\"motor_pins\":[%d,%d,%d,%d],\"servo_pin\":%d,\"actuators\":\"held_low\"}",
           PAD_DIAG_VERSION, resetReason(), settingsOk ? "true" : "false", g_oled.present() ? "true" : "false",
           tofOk ? "true" : "false", bleOk ? "true" : "false", g_ble.bonds(), (unsigned)ESP.getFreeHeap(),
           (unsigned)ESP.getFreePsram(), PIN_MOTOR_IN1, PIN_MOTOR_IN2, PIN_MOTOR_IN3, PIN_MOTOR_IN4, PIN_SERVO);
  g_link.writeLine(line);
  // First start without any bonded controller: open the pairing window once, automatically.
  if (g_ble.bonds() == 0) g_hub.openPairing(now);
}

void loop() {
  static uint32_t lastFrame = 0, lastStats = 0;
  uint32_t now = millis();
  g_link.poll(onLine, onOverflow, nullptr);

  switch (g_button.poll(now)) {
    case Button::Event::Long:  // the robot's button held: allow pairing a new controller
      g_hub.openPairing(now);
      note("pairing open 60 s");
      break;
    case Button::Event::Short:
      g_view = g_view == 1 ? 2 : 1;
      break;
    default:
      break;
  }

  handleBleEvents(now);
  handleReports(now);

  uint16_t mm = 0;
  switch (g_tof.poll(now, mm)) {
    case RangeSensor::Poll::Reading: g_range.onReading(mm, now); break;
    case RangeSensor::Poll::Error: g_range.onError(now); break;
    default: break;
  }

  emitPadEvents(now);
  PadAct acts[8];
  int n = g_hub.tick(now, g_mode, &g_safety, acts, 8);
  handleActions(acts, n, now);
  WheelCmd w = g_safety.update(now, &g_range);  // SIMULATED: never written to a pin
  emitMotors(now, w);

  bool pairing = g_hub.pairingOpen(now);
  if (pairing != g_wasPairing) {
    g_wasPairing = pairing;
    char line[96];
    snprintf(line, sizeof(line), "{\"evt\":\"pairing\",\"open\":%s,\"seconds\":%lu}", pairing ? "true" : "false",
             (unsigned long)(g_hub.pairingLeftMs(now) / 1000));
    g_link.writeLine(line);
  }
  g_ble.allowNew(pairing);
  g_ble.setWanted(g_hub.wantsMoreControllers());

  if (now - lastFrame >= 50) {  // 20 fps; the I2C transfer takes ~25 ms
    lastFrame = now;
    draw(now, w);
  }
  g_oled.maintain(now);
  if (now - lastStats >= 5000) {
    lastStats = now;
    emitStats(now);
  }
  delay(1);
}
