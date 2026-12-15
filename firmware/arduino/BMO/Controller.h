#pragma once
// Two Xbox 1708 controllers over BLE (NimBLE), and driving with DRV8833 (IN1..IN4 = 39..42).
// All pairing and reconnecting runs in a background task ("BMO-ble", core 0): a 4 s scan never
// freezes the screen or the buttons. Notes:
//  - Menus, games and driving use the controller's LAST report while it is connected: an Xbox
//    controller sends a report only when something changes, so a stick held still sends
//    nothing. (V19.4 drove only on reports <= 300 ms old, so the wheels stopped 0.3 s after
//    the last change.) Losing the controller is caught by the Bluetooth link timeout (0.6 s,
//    which clears its state); and driving stops after 2 s without any report (DRIVE_QUIET_MS),
//    in case a controller stays linked but stops reporting.
//  - Driving needs ARM + the deadman (LB held) + a centred stick first; it is never automatic.
//  - SPEED sets the top speed (default 50 % power, as before); WHEELS tests the motors alone.
#include <atomic>
#include <Preferences.h>
#include "BmoLogic.h"

struct PadState {
  int x = 0, y = 0, rx = 0, ry = 0;
  uint16_t buttons = 0;
  uint8_t hat = 0;
  uint32_t at = 0, reports = 0;
  bool valid = false;
};
static constexpr uint16_t PA = 1, PB = 2, PX = 8, PY = 16, PLB = 64, PRB = 128, PVIEW = 1024, PMENU = 2048;
static const uint32_t DRIVE_QUIET_MS = 2000;  // driving stops after this long without a report

static PadState padData[2];
static NimBLEClient* padClient[2] = {nullptr, nullptr};
static portMUX_TYPE padMux = portMUX_INITIALIZER_UNLOCKED;
static String padAddress[2];              // BLE task only
static std::atomic<bool> padKnown[2];     // a paired address is saved
static std::atomic<int> pairState[2];     // 0 idle, 1 working, 2 paired, 3 failed
static char pairWhy[2][64];               // why pairing failed (written before pairState = 3)
static QueueHandle_t bleQueue = nullptr;
static std::atomic<bool> bleBusy{false}, bleReady{false};
enum : uint8_t { BLE_PAIR = 0x10, BLE_RECONNECT = 0x20 };

static bool padConnected(int i) { return padClient[i] && padClient[i]->isConnected(); }

// Every report that arrives, understood or not, for PADSTATUS: if raw goes up but reports does
// not, the controller sends a layout this code does not know (the bytes are printed).
static uint32_t padRaw[2] = {0, 0};
static uint8_t padRawBytes[2][20];
static uint8_t padRawLen[2] = {0, 0};

static void padNotify(NimBLERemoteCharacteristic* c, uint8_t* p, size_t n, bool) {
  NimBLEClient* from = c ? c->getClient() : nullptr;
  int i = from && from == padClient[0] ? 0 : from && from == padClient[1] ? 1 : -1;
  if (i < 0 || !p) return;
  portENTER_CRITICAL(&padMux);
  padRaw[i]++;
  padRawLen[i] = n > 255 ? 255 : (uint8_t)n;
  memcpy(padRawBytes[i], p, n < 20 ? n : 20);
  portEXIT_CRITICAL(&padMux);
  bmo::PadReport rep;
  if (!bmo::parseXboxReport(p, n, rep)) return;
  portENTER_CRITICAL(&padMux);
  PadState& s = padData[i];
  s.x = rep.x;
  s.y = rep.y;
  s.rx = rep.rx;
  s.ry = rep.ry;
  s.hat = rep.hat;
  s.buttons = rep.buttons;
  s.at = millis();
  s.reports++;
  s.valid = true;
  portEXIT_CRITICAL(&padMux);
}

class PadLinkCallbacks : public NimBLEClientCallbacks {
  void onDisconnect(NimBLEClient* c, int reason) override {
    int i = c == padClient[0] ? 0 : c == padClient[1] ? 1 : -1;
    if (i < 0) return;
    portENTER_CRITICAL(&padMux);
    padData[i] = PadState{};
    portEXIT_CRITICAL(&padMux);
    Serial.printf("P%d disconnected (reason %d)\n", i + 1, reason);
  }
};
static PadLinkCallbacks padLinkCallbacks;

// Last report while connected (menus, games).
static PadState padLive(int i) {
  PadState s;
  portENTER_CRITICAL(&padMux);
  s = padData[i];
  portEXIT_CRITICAL(&padMux);
  if (!padConnected(i) || !s.valid) s = PadState{};
  return s;
}

// ---------------------------------------------------------------- BLE task
static void pairFail(int i, const char* why) { snprintf(pairWhy[i], sizeof(pairWhy[i]), "%s", why); }

static bool bindPad(int i, const NimBLEAdvertisedDevice* dev) {
  if (!dev) return false;
  if (padConnected(i)) return true;
  if (!padClient[i]) {
    padClient[i] = NimBLEDevice::createClient();
    if (!padClient[i]) return false;
    padClient[i]->setClientCallbacks(&padLinkCallbacks, false);
  }
  auto c = padClient[i];
  c->setConnectTimeout(5000);
  c->setConnectionParams(12, 24, 0, 60);  // 15-30 ms interval; link loss noticed within 0.6 s
  if (!c->connect(dev)) {
    pairFail(i, "could not connect: hold it closer and try again");
    return false;
  }
  if (!c->secureConnection()) {
    pairFail(i, "it refused the secure link: hold pair again");
    c->disconnect();
    return false;
  }
  auto svc = c->getService("1812");
  if (!svc) {
    pairFail(i, "no gamepad service: update it (Xbox Accessories)");
    c->disconnect();
    return false;
  }
  // As Windows does (and the ESP32 library this was checked against, asukiaaa's
  // XboxSeriesXControllerESP32: "reading value is required for subscribe"): read every readable
  // value of the HID service first - the controller may send no input before that - then
  // subscribe to every report that can notify. padNotify keeps the ones that parse as the
  // gamepad report (16+ bytes). V19.3 subscribed to one report only and read nothing.
  for (auto chr : svc->getCharacteristics(true)) {
    if (!chr->canRead()) continue;
    if (!chr->readValue().size()) chr->readValue();
  }
  int subscribed = 0;
  for (auto chr : svc->getCharacteristics(false)) {
    if (chr->getUUID() == NimBLEUUID("2a4d") && chr->canNotify() && chr->subscribe(true, padNotify)) subscribed++;
  }
  if (!subscribed) {
    pairFail(i, "no input reports: update it (Xbox Accessories)");
    c->disconnect();
    return false;
  }
  Serial.printf("P%d: %d input reports subscribed\n", i + 1, subscribed);
  padAddress[i] = dev->getAddress().toString().c_str();
  Preferences prefs;
  if (prefs.begin("bmo18pads", false)) {
    prefs.putString(i ? "p2" : "p1", padAddress[i]);
    prefs.end();
  }
  padKnown[i] = true;
  return true;
}

// knownOnly: reconnect the saved address; otherwise pair the one Xbox that is advertising.
static bool pairPad(int i, bool knownOnly) {
  auto scan = NimBLEDevice::getScan();
  scan->setActiveScan(true);
  scan->setMaxResults(35);
  scan->clearResults();
  if (!knownOnly) Serial.printf("P%d: scanning 4.5 s - hold the Xbox pair button until it blinks fast\n", i + 1);
  NimBLEScanResults results = scan->getResults(knownOnly ? 3000 : 4500, false);
  int matches = 0;
  const NimBLEAdvertisedDevice* candidate = nullptr;
  for (int j = 0; j < results.getCount(); ++j) {
    auto d = results.getDevice(j);
    if (!d) continue;
    String name = d->getName().c_str(), addr = d->getAddress().toString().c_str();
    name.toLowerCase();
    if (addr == padAddress[1 - i]) continue;  // the other player's controller
    bool match = knownOnly ? (padAddress[i].length() && addr == padAddress[i]) : name.indexOf("xbox") >= 0;
    if (!knownOnly && name.indexOf("xbox") >= 0)
      Serial.printf("P%d: found \"%s\" %s signal %d dBm%s\n", i + 1, d->getName().c_str(), addr.c_str(), d->getRSSI(),
                    addr == padAddress[1 - i] ? " (already the other player's)" : "");
    if (match) {
      candidate = d;
      ++matches;
    }
  }
  if (matches == 0) pairFail(i, "no Xbox in pairing mode found (logo must flash fast)");
  else if (matches > 1) pairFail(i, "more than one Xbox in pairing mode: one at a time");
  bool ok = matches == 1 && bindPad(i, candidate);
  scan->clearResults();
  if (ok) Serial.printf("P%d %s - check with PADSTATUS\n", i + 1, knownOnly ? "reconnected" : "paired");
  else if (!knownOnly) Serial.printf("P%d pairing failed: %s\n", i + 1, pairWhy[i]);
  return ok;
}

static void bleTask(void*) {
  NimBLEDevice::init("BMO");
  NimBLEDevice::setSecurityAuth(true, false, true);  // bonding, no MITM, secure connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  Preferences p;
  if (p.begin("bmo18pads", true)) {
    padAddress[0] = p.getString("p1", "");
    padAddress[1] = p.getString("p2", "");
    p.end();
  }
  padKnown[0] = padAddress[0].length() > 0;
  padKnown[1] = padAddress[1].length() > 0;
  bleReady = true;
  for (;;) {
    uint8_t req;
    if (xQueueReceive(bleQueue, &req, portMAX_DELAY) != pdTRUE) continue;
    int i = req & 1;
    bool reconnect = (req & 0xF0) == BLE_RECONNECT;
    bleBusy = true;
    if (!reconnect) pairState[i] = 1;
    bool ok = pairPad(i, reconnect);
    if (!reconnect) pairState[i] = ok ? 2 : 3;
    bleBusy = false;
  }
}

static bool startBle() {
  bleQueue = xQueueCreate(4, sizeof(uint8_t));
  return bleQueue && xTaskCreatePinnedToCore(bleTask, "BMO-ble", 8192, nullptr, 1, nullptr, 0) == pdPASS;
}

static bool requestPair(int i, bool reconnectOnly) {
  if (!bleQueue || bleBusy) return false;
  uint8_t req = (reconnectOnly ? BLE_RECONNECT : BLE_PAIR) | (i & 1);
  return xQueueSend(bleQueue, &req, 0) == pdTRUE;
}

static void printPads() {
  for (int i = 0; i < 2; i++) {
    PadState p = padLive(i);
    uint32_t raw;
    uint8_t len, bytes[20];
    portENTER_CRITICAL(&padMux);
    raw = padRaw[i];
    len = padRawLen[i];
    memcpy(bytes, padRawBytes[i], sizeof(bytes));
    portEXIT_CRITICAL(&padMux);
    Serial.printf("P%d connected=%d reports=%lu age=%ldms x=%d y=%d rx=%d ry=%d hat=%u buttons=%04x | raw=%lu", i + 1,
                  padConnected(i), (unsigned long)p.reports, p.valid ? (long)(millis() - p.at) : -1L, p.x, p.y, p.rx,
                  p.ry, p.hat, p.buttons, (unsigned long)raw);
    if (raw) {
      Serial.printf(" last=%u bytes:", len);
      for (int b = 0; b < len && b < 20; b++) Serial.printf(" %02x", bytes[b]);
    }
    Serial.println();
  }
  if (padConnected(0) || padConnected(1))
    Serial.println("(press a button first: the controller sends a report only when something changes)");
}

// ---------------------------------------------------------------- driving
static const int motorPins[] = {39, 40, 41, 42};
static bool reverseA = false;  // left wheel direction (FLIPA toggles, not saved)
static bool reverseB = true;   // right wheel, mirrored mounting (FLIPB toggles, not saved)
static bool pwmReady = false, motorTaskReady = false;
static bool driveMode = false, driveArmed = false, driveNeutral = false, driveForwardBlocked = false;
static std::atomic<uint32_t> motorLeaseAt{0};
static String driveNotice;  // set when the drive state changes, shown by the interface

static void drivePair(int p, int q, int duty, bool reverse) {
  if (reverse) {
    ledcWrite(p, 0);
    ledcWrite(q, duty);
  } else {
    ledcWrite(q, 0);
    ledcWrite(p, duty);
  }
}

static uint32_t wheelTestAt = 0;  // WHEELS running since (0 = off)
static bool driveQuiet = false;

static void disarmDrive(const char* why = nullptr) {
  if (driveArmed && why) {
    driveNotice = why;
    Serial.printf("DRIVE DISARMED: %s\n", why);
  }
  if (wheelTestAt && why) Serial.printf("WHEELS: stopped (%s)\n", why);
  wheelTestAt = 0;
  driveArmed = false;
  driveNeutral = false;
  motorRequest.store(0);
}

// Independent of the main loop: the wheels stop if the loop stops renewing the 150 ms lease,
// and whenever the Stop button (GPIO14) is low. Direction changes pass through 80 ms of zero.
static void motorTask(void*) {
  int lastL = 0, lastR = 0;
  uint32_t zeroSince = millis();
  for (;;) {
    uint32_t req = motorRequest.load();
    int l = 0, r = 0;
    if (digitalRead(14) == LOW) {
      motorRequest.store(0);
      req = 0;
    }
    if (req && millis() - motorLeaseAt.load() <= 150) {
      l = int(req & 255) - 128;
      r = int((req >> 8) & 255) - 128;
    }
    if (l * lastL < 0 || r * lastR < 0) {
      l = r = 0;
      zeroSince = millis();
    }
    if ((l || r) && millis() - zeroSince < 80) l = r = 0;
    if (!l && !r && (lastL || lastR)) zeroSince = millis();
    if (l != lastL || r != lastR) {  // -127..127 -> 0..255 PWM (8 bit)
      drivePair(39, 40, abs(l) * 255 / 127, (l < 0) != reverseA);
      drivePair(41, 42, abs(r) * 255 / 127, (r < 0) != reverseB);
      lastL = l;
      lastR = r;
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

static bool startMotors() {
  int attached = 0;
  for (int p : motorPins) {
    if (!ledcAttach(p, 20000, 8)) break;
    attached++;
    ledcWrite(p, 0);
  }
  pwmReady = attached == 4;
  if (!pwmReady) {  // never leave a half-configured driver: all pins plain LOW
    for (int i = 0; i < attached; i++) ledcDetach(motorPins[i]);
    for (int p : motorPins) {
      pinMode(p, OUTPUT);
      digitalWrite(p, LOW);
    }
    return false;
  }
  motorTaskReady = xTaskCreatePinnedToCore(motorTask, "BMO-motors", 3072, nullptr, 4, nullptr, 1) == pdPASS;
  return motorTaskReady;
}

static bool canArm(String& why) {
  if (!BMO_MOTOR_TEST_ENABLED) why = "motors disabled in LocalConfig.h";
  else if (!pwmReady || !motorTaskReady) why = "motor driver not ready";
  else if (!rangeFresh()) why = "distance sensor not working (DIST)";
  else if (!padConnected(0)) why = "controller 1 not connected";
  else return true;
  return false;
}

// WHEELS: the motor driver alone, without the controller or the laser (wheels lifted!): the left
// wheel forward 1 s, then the right wheel forward 1 s, at the SPEED setting. Stop ends it.
static bool startWheelTest(String& why) {
  if (!BMO_MOTOR_TEST_ENABLED) why = "motors disabled in LocalConfig.h (BMO_MOTOR_TEST_ENABLED)";
  else if (!pwmReady || !motorTaskReady) why = "motor driver not ready";
  else {
    disarmDrive();
    wheelTestAt = millis();
    return true;
  }
  return false;
}

static int speedScaled(int v) { return v * cfg.driveSpeed / 100; }  // +-125 at full stick -> +-125 * SPEED %

static void updateDrive() {
  if (digitalRead(14) == LOW) {
    disarmDrive("Stop button");
    return;
  }
  if (wheelTestAt) {
    uint32_t t = millis() - wheelTestAt;
    if (t >= 2400 || micActive || audioActive) {
      wheelTestAt = 0;
      motorRequest.store(0);
      Serial.println("WHEELS: done. Did the left wheel turn first, then the right one, both forwards?");
      return;
    }
    int l = t < 1000 ? speedScaled(125) : 0, r = (t >= 1200 && t < 2200) ? speedScaled(125) : 0;
    motorLeaseAt.store(millis());
    motorRequest.store((l || r) ? uint32_t((l + 128) | ((r + 128) << 8)) : 0);
    return;
  }
  if (!driveMode || !driveArmed) {
    motorRequest.store(0);
    return;
  }
  if (!BMO_MOTOR_TEST_ENABLED || !pwmReady || !motorTaskReady || micActive || audioActive || netBusy) {
    motorRequest.store(0);
    return;
  }
  if (!rangeFresh()) {
    motorRequest.store(0);
    if (!rangeRecovering()) disarmDrive("distance sensor not working");
    return;
  }
  if (!padConnected(0)) {
    disarmDrive("controller 1 disconnected");
    return;
  }
  PadState p = padLive(0);
  if (!p.valid) {  // no report yet: stop, stay armed
    motorRequest.store(0);
    return;
  }
  if (millis() - p.at > DRIVE_QUIET_MS && (p.buttons & PLB)) {  // linked but silent too long: stop
    motorRequest.store(0);
    if (!driveQuiet) {
      driveQuiet = true;
      driveNotice = "Stopped: move the stick a little";
    }
    return;
  }
  driveQuiet = false;
  if (!(p.buttons & PLB)) {  // deadman released
    motorRequest.store(0);
    driveNeutral = abs(p.x) < 6500 && abs(p.y) < 6500;
    return;
  }
  if (!driveNeutral) {  // LB was pressed with the stick off centre
    motorRequest.store(0);
    return;
  }
  bmo::DriveMix m = bmo::mixDrive(p.x, p.y, rangeBlocked);
  if (m.forwardBlocked != driveForwardBlocked) {
    driveForwardBlocked = m.forwardBlocked;
    if (m.forwardBlocked) {
      driveNotice = "Obstacle ahead: stopped";
      Serial.println("DRIVE: obstacle within 20 cm - stopped (pull back to reverse)");
    }
  }
  int l = speedScaled(m.left), r = speedScaled(m.right);
  motorLeaseAt.store(millis());
  motorRequest.store((l || r) ? uint32_t((l + 128) | ((r + 128) << 8)) : 0);
}
