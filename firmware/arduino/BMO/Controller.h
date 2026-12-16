#pragma once
// One Xbox controller over Bluetooth LE (NimBLE), and driving with a DRV8833 (IN1..IN4 = 39..42).
// Pairing and reconnecting run in a background task ("BMO-ble", core 0), so a scan never freezes
// the screen. An Xbox controller reports only when something changes, so menus, games and
// driving use its last report while it is connected. Losing it is caught by the Bluetooth link
// timeout (0.6 s); driving also stops after 2 s without any report. Driving needs ARM + LB held
// (deadman) + a centred stick first: it is never automatic.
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
static constexpr uint16_t PA = 1, PB = 2, PX = 8, PY = 16, PLB = 64, PVIEW = 1024, PMENU = 2048;
static constexpr uint16_t PL3 = 8192, PR3 = 16384;  // the sticks' clicks

static PadState padData;
static NimBLEClient* padClient = nullptr;
static portMUX_TYPE padMux = portMUX_INITIALIZER_UNLOCKED;
static String padAddress;                  // BLE task only
static std::atomic<bool> padKnown{false};  // a paired address is saved
static std::atomic<int> pairState{0};      // 0 idle, 1 working, 2 paired, 3 failed
static char pairWhy[64];                   // why pairing failed (written before pairState = 3)
static QueueHandle_t bleQueue = nullptr;
static std::atomic<bool> bleBusy{false}, bleReady{false};

static bool padConnected() { return padClient && padClient->isConnected(); }

static void padNotify(NimBLERemoteCharacteristic* c, uint8_t* p, size_t n, bool) {
  bmo::PadReport rep;
  if (!c || c->getClient() != padClient || !bmo::parseXboxReport(p, n, rep)) return;
  portENTER_CRITICAL(&padMux);
  padData.x = rep.x;
  padData.y = rep.y;
  padData.rx = rep.rx;
  padData.ry = rep.ry;
  padData.hat = rep.hat;
  padData.buttons = rep.buttons;
  padData.at = millis();
  padData.reports++;
  padData.valid = true;
  portEXIT_CRITICAL(&padMux);
}

class PadLinkCallbacks : public NimBLEClientCallbacks {
  void onDisconnect(NimBLEClient* c, int reason) override {
    if (c != padClient) return;
    portENTER_CRITICAL(&padMux);
    padData = PadState{};
    portEXIT_CRITICAL(&padMux);
    Serial.printf("Controller disconnected (reason %d)\n", reason);
  }
};
static PadLinkCallbacks padLinkCallbacks;

static PadState padLive() {  // the last report while connected
  portENTER_CRITICAL(&padMux);
  PadState s = padData;
  portEXIT_CRITICAL(&padMux);
  return padConnected() && s.valid ? s : PadState{};
}

// ---------------------------------------------------------------- BLE task
static bool pairFail(const char* why) {
  snprintf(pairWhy, sizeof(pairWhy), "%s", why);
  return false;
}

static bool bindPad(const NimBLEAdvertisedDevice* dev) {
  if (padConnected()) return true;
  if (!padClient) {
    padClient = NimBLEDevice::createClient();
    if (!padClient) return false;
    padClient->setClientCallbacks(&padLinkCallbacks, false);
  }
  auto c = padClient;
  c->setConnectTimeout(5000);
  c->setConnectionParams(12, 24, 0, 60);  // 15-30 ms interval; link loss noticed within 0.6 s
  if (!c->connect(dev)) return pairFail("could not connect: hold it closer and try again");
  auto svc = c->secureConnection() ? c->getService("1812") : nullptr;
  int subscribed = 0;
  if (svc) {
    // Like Windows: read every readable HID value first (the controller may send no input before
    // that), then subscribe to every input report; padNotify keeps the gamepad report.
    for (auto chr : svc->getCharacteristics(true))
      if (chr->canRead() && !chr->readValue().size()) chr->readValue();
    for (auto chr : svc->getCharacteristics(false))
      if (chr->getUUID() == NimBLEUUID("2a4d") && chr->canNotify() && chr->subscribe(true, padNotify)) subscribed++;
  }
  if (!subscribed) {
    c->disconnect();
    return pairFail(svc ? "no input reports: update it (Xbox Accessories)" : "no secure gamepad link: hold pair again");
  }
  padAddress = dev->getAddress().toString().c_str();
  Preferences prefs;
  if (prefs.begin("bmo18pads", false)) {  // the same key as before: a paired controller is kept
    prefs.putString("p1", padAddress);
    prefs.end();
  }
  padKnown = true;
  return true;
}

// knownOnly: reconnect the saved address; otherwise pair the one Xbox in pairing mode.
static bool pairPad(bool knownOnly) {
  auto scan = NimBLEDevice::getScan();
  scan->setActiveScan(true);
  scan->setMaxResults(35);
  scan->clearResults();
  NimBLEScanResults results = scan->getResults(knownOnly ? 3000 : 4500, false);
  int matches = 0;
  const NimBLEAdvertisedDevice* candidate = nullptr;
  for (int j = 0; j < results.getCount(); ++j) {
    auto d = results.getDevice(j);
    if (!d) continue;
    String name = d->getName().c_str(), addr = d->getAddress().toString().c_str();
    name.toLowerCase();
    if (knownOnly ? (padAddress.length() && addr == padAddress) : name.indexOf("xbox") >= 0) {
      candidate = d;
      ++matches;
    }
  }
  bool ok = matches == 1 ? bindPad(candidate)
                         : pairFail(matches ? "more than one Xbox in pairing mode" : "no Xbox in pairing mode found (logo must flash fast)");
  scan->clearResults();
  if (ok) Serial.printf("Controller %s - check with PADSTATUS\n", knownOnly ? "reconnected" : "paired");
  else if (!knownOnly) Serial.printf("Controller pairing failed: %s\n", pairWhy);
  return ok;
}

static void bleTask(void*) {
  NimBLEDevice::init("BMO");
  NimBLEDevice::setSecurityAuth(true, false, true);  // bonding, no MITM, secure connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  Preferences p;
  if (p.begin("bmo18pads", true)) {
    padAddress = p.getString("p1", "");
    p.end();
  }
  padKnown = padAddress.length() > 0;
  bleReady = true;
  for (;;) {
    uint8_t reconnect;
    if (xQueueReceive(bleQueue, &reconnect, portMAX_DELAY) != pdTRUE) continue;
    bleBusy = true;
    if (!reconnect) pairState = 1;
    bool ok = pairPad(reconnect);
    if (!reconnect) pairState = ok ? 2 : 3;
    bleBusy = false;
  }
}

static bool startBle() {
  bleQueue = xQueueCreate(4, sizeof(uint8_t));
  return bleQueue && xTaskCreatePinnedToCore(bleTask, "BMO-ble", 8192, nullptr, 1, nullptr, 0) == pdPASS;
}

static bool requestPair(bool reconnectOnly) {
  uint8_t req = reconnectOnly;
  return bleQueue && !bleBusy && xQueueSend(bleQueue, &req, 0) == pdTRUE;
}

static void printPad() {
  PadState p = padLive();
  Serial.printf("Controller connected=%d reports=%lu age=%ldms x=%d y=%d hat=%u buttons=%04x\n", padConnected(),
                (unsigned long)p.reports, p.valid ? (long)(millis() - p.at) : -1L, p.x, p.y, p.hat, p.buttons);
}

// ---------------------------------------------------------------- driving
static bool reverseA = false, reverseB = true;  // wheel directions (FLIPA / FLIPB, not saved)
static bool pwmReady = false, motorTaskReady = false;
static bool driveMode = false, driveArmed = false, driveNeutral = false, driveForwardBlocked = false, driveQuiet = false;
static std::atomic<uint32_t> motorLeaseAt{0};
static uint32_t wheelTestAt = 0;  // WHEELS running since (0 = off)
static String driveNotice;        // shown by the interface

static void drivePair(int p, int q, int duty, bool reverse) {
  ledcWrite(reverse ? p : q, 0);
  ledcWrite(reverse ? q : p, duty);
}

static void disarmDrive(const char* why = nullptr) {
  if (driveArmed && why) {
    driveNotice = why;
    Serial.printf("DRIVE DISARMED: %s\n", why);
  }
  wheelTestAt = 0;
  driveArmed = driveNeutral = false;
  motorRequest.store(0);
}

// Independent of the loop: the wheels stop if the loop stops renewing the 150 ms lease, and
// whenever Stop (GPIO14) is low. Direction changes pass through 80 ms of zero.
static void motorTask(void*) {
  int lastL = 0, lastR = 0;
  uint32_t zeroSince = millis();
  for (;;) {
    uint32_t req = motorRequest.load();
    if (digitalRead(14) == LOW) {  // Stop wins even over a request made a moment ago
      motorRequest.store(0);
      req = 0;
    }
    int l = 0, r = 0;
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
    if (l != lastL || r != lastR) {  // -127..127 -> 0..255 PWM
      drivePair(39, 40, abs(l) * 255 / 127, (l < 0) != reverseA);
      drivePair(41, 42, abs(r) * 255 / 127, (r < 0) != reverseB);
      lastL = l;
      lastR = r;
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

static bool startMotors() {
  static const int pins[] = {39, 40, 41, 42};
  int attached = 0;
  while (attached < 4 && ledcAttach(pins[attached], 20000, 8)) ledcWrite(pins[attached++], 0);
  pwmReady = attached == 4;
  if (!pwmReady) {  // never leave a half-configured driver: all pins plain LOW
    for (int i = 0; i < attached; i++) ledcDetach(pins[i]);
    for (int p : pins) {
      pinMode(p, OUTPUT);
      digitalWrite(p, LOW);
    }
    return false;
  }
  return motorTaskReady = xTaskCreatePinnedToCore(motorTask, "BMO-motors", 3072, nullptr, 4, nullptr, 1) == pdPASS;
}

static bool motorsUsable(String& why) {
  if (!BMO_MOTOR_TEST_ENABLED) why = "motors disabled in LocalConfig.h";
  else if (!pwmReady || !motorTaskReady) why = "motor driver not ready";
  else return true;
  return false;
}

static bool canArm(String& why) {
  if (!motorsUsable(why)) return false;
  if (!rangeFresh()) why = "distance sensor not working (DIST)";
  else if (!padConnected()) why = "controller not connected";
  else return true;
  return false;
}

// WHEELS (wheels lifted!): left wheel forward 1 s, then right 1 s, at SPEED; no controller or laser.
static bool startWheelTest(String& why) {
  if (!motorsUsable(why)) return false;
  disarmDrive();
  wheelTestAt = millis();
  return true;
}

static void setWheels(int l, int r) {  // +-125 at full stick, scaled by SPEED %
  l = l * cfg.driveSpeed / 100;
  r = r * cfg.driveSpeed / 100;
  motorLeaseAt.store(millis());
  motorRequest.store((l || r) ? uint32_t((l + 128) | ((r + 128) << 8)) : 0);
}

static void updateDrive() {
  if (digitalRead(14) == LOW) return disarmDrive("Stop button");
  if (wheelTestAt) {
    uint32_t t = millis() - wheelTestAt;
    if (t < 2400 && !micActive && !audioActive) return setWheels(t < 1000 ? 125 : 0, t >= 1200 && t < 2200 ? 125 : 0);
    wheelTestAt = 0;
    motorRequest.store(0);
    return (void)Serial.println("WHEELS: done. Did the left wheel turn first, then the right one, both forwards?");
  }
  // Every path that does not drive sets the request to 0 itself (never 0 then a new value in one
  // pass: the motor task could see the 0 and pause the wheels for 80 ms).
  if (!driveMode || !driveArmed || !BMO_MOTOR_TEST_ENABLED || !pwmReady || !motorTaskReady || micActive || audioActive || netBusy)
    return motorRequest.store(0);
  if (!rangeFresh()) {
    motorRequest.store(0);
    if (!rangeRecovering()) disarmDrive("distance sensor not working");
    return;
  }
  if (!padConnected()) return disarmDrive("controller disconnected");
  PadState p = padLive();
  bool quiet = millis() - p.at > 2000 && (p.buttons & PLB);  // linked but silent too long
  if (quiet && !driveQuiet) driveNotice = "Stopped: move the stick a little";
  driveQuiet = quiet;
  if (!p.valid || quiet) return motorRequest.store(0);
  if (!(p.buttons & PLB)) driveNeutral = abs(p.x) < 6500 && abs(p.y) < 6500;  // deadman released
  if (!(p.buttons & PLB) || !driveNeutral) return motorRequest.store(0);  // resume only from a centred stick
  bmo::DriveMix m = bmo::mixDrive(p.x, p.y, rangeBlocked);
  if (m.forwardBlocked != driveForwardBlocked && (driveForwardBlocked = m.forwardBlocked)) {
    driveNotice = "Obstacle ahead: stopped";
    Serial.println("DRIVE: obstacle within 20 cm - stopped (pull back to reverse)");
  }
  setWheels(m.left, m.right);
}
