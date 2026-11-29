#include "ble_pads.h"

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <string.h>

namespace robot {
namespace {

const NimBLEUUID kHidService((uint16_t)0x1812);
const NimBLEUUID kHidReport((uint16_t)0x2A4D);
const NimBLEUUID kReportRef((uint16_t)0x2908);
const NimBLEUUID kBatteryService((uint16_t)0x180F);
const NimBLEUUID kBatteryLevel((uint16_t)0x2A19);
constexpr uint16_t kAppearanceGamepad = 0x03C4;

// Connection request: 7.5-15 ms interval, no latency, 500 ms supervision timeout, so a lost
// link is noticed (and the motors stopped by the loop) within about half a second.
constexpr uint16_t kMinItvl = 6, kMaxItvl = 12, kLatency = 0, kTimeout = 50;

portMUX_TYPE g_mux = portMUX_INITIALIZER_UNLOCKED;
QueueHandle_t g_events = nullptr;
QueueHandle_t g_commands = nullptr;
TaskHandle_t g_task = nullptr;

BlePadReport g_box[BlePads::kSlots];
NimBLEClient* g_client[BlePads::kSlots] = {nullptr, nullptr};

volatile bool g_allowNew = false;
volatile bool g_wanted = true;
volatile bool g_candidateReady = false;
NimBLEAddress g_candidate;
bool g_candidateBonded = false;

struct Command {
  enum Kind : uint8_t { Disconnect, ForgetAll } kind;
  uint64_t addr;
};

void push(const BlePadEvent& ev) {
  if (g_events) xQueueSend(g_events, &ev, 0);  // never blocks the BLE host
}

void info(const char* text, uint64_t addr = 0) {
  BlePadEvent ev;
  ev.type = BlePadEvent::Type::Info;
  ev.addr = addr;
  snprintf(ev.text, sizeof(ev.text), "%s", text);
  push(ev);
}

int slotOfClient(const NimBLEClient* c) {
  for (int i = 0; i < BlePads::kSlots; i++)
    if (g_client[i] == c) return i;
  return -1;
}

bool alreadyConnected(uint64_t a) {
  bool hit = false;
  portENTER_CRITICAL(&g_mux);
  for (const auto& b : g_box) hit |= b.addr == a;
  portEXIT_CRITICAL(&g_mux);
  return hit;
}

int freeSlot() {
  int s = -1;
  portENTER_CRITICAL(&g_mux);
  for (int i = 0; i < BlePads::kSlots && s < 0; i++)
    if (g_box[i].addr == 0) s = i;
  portEXIT_CRITICAL(&g_mux);
  return s;
}

void onReport(int slot, uint8_t reportId, const uint8_t* data, size_t len) {
  uint32_t now = millis();
  portENTER_CRITICAL(&g_mux);
  BlePadReport& b = g_box[slot];
  if (b.addr) {
    if (b.count) {
      uint32_t gap = now - b.lastAt;
      if (gap > b.maxGap) b.maxGap = gap;
    }
    b.lastAt = now;
    b.count++;
    bool isMain = reportId == 1 || (reportId == 0 && len >= 16);
    if (isMain) {
      b.mainLen = (uint8_t)(len > sizeof(b.main) ? sizeof(b.main) : len);
      memcpy(b.main, data, b.mainLen);
      b.mainId = reportId;
      b.seq++;
    } else {
      b.auxLen = (uint8_t)(len > sizeof(b.aux) ? sizeof(b.aux) : len);
      memcpy(b.aux, data, b.auxLen);
      b.auxId = reportId;
      b.auxSeq++;
    }
  }
  portEXIT_CRITICAL(&g_mux);
}

class ClientCallbacks : public NimBLEClientCallbacks {
  void onDisconnect(NimBLEClient* c, int reason) override {
    int slot = slotOfClient(c);
    BlePadEvent ev;
    ev.type = BlePadEvent::Type::Disconnected;
    ev.value = reason;
    ev.addr = (uint64_t)c->getPeerAddress();
    if (slot >= 0) {
      portENTER_CRITICAL(&g_mux);
      ev.slot = (uint8_t)slot;
      g_box[slot] = BlePadReport();
      portEXIT_CRITICAL(&g_mux);
    }
    push(ev);
  }
};
ClientCallbacks g_clientCallbacks;

class ScanCallbacks : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice* d) override {
    if (g_candidateReady) return;
    const NimBLEAddress& a = d->getAddress();
    if (alreadyConnected((uint64_t)a)) return;
    bool bonded = NimBLEDevice::isBonded(a);
    bool pad = d->isAdvertisingService(kHidService) || d->getAppearance() == kAppearanceGamepad ||
               (d->haveName() && d->getName().find("Xbox") != std::string::npos);
    if (!bonded && !(pad && g_allowNew)) return;  // strangers only while pairing is allowed
    g_candidate = a;
    g_candidateBonded = bonded;
    g_candidateReady = true;
  }
};
ScanCallbacks g_scanCallbacks;

void connectTo(const NimBLEAddress& addr, bool wasBonded) {
  int slot = freeSlot();
  if (slot < 0) return;
  NimBLEClient* c = g_client[slot];
  if (!c) {
    c = NimBLEDevice::createClient();
    if (!c) {
      info("no_client");
      return;
    }
    c->setClientCallbacks(&g_clientCallbacks, false);
    g_client[slot] = c;
  }
  c->setConnectionParams(kMinItvl, kMaxItvl, kLatency, kTimeout);
  c->setConnectTimeout(5000);
  uint64_t a64 = (uint64_t)addr;
  if (!c->connect(addr, true, false, true)) {
    info("connect_failed", a64);
    return;
  }
  // Mark the slot as taken before notifications can arrive.
  portENTER_CRITICAL(&g_mux);
  g_box[slot] = BlePadReport();
  g_box[slot].addr = a64;
  portEXIT_CRITICAL(&g_mux);
  auto fail = [&](const char* why) {
    info(why, a64);
    c->disconnect();
  };
  if (!c->secureConnection()) return fail("secure_failed");  // pairs + bonds (Just Works)
  NimBLERemoteService* hid = c->getService(kHidService);
  if (!hid) return fail("no_hid_service");
  int subscribed = 0;
  for (NimBLERemoteCharacteristic* ch : hid->getCharacteristics(true)) {
    if (!(ch->getUUID() == kHidReport) || !ch->canNotify()) continue;
    uint8_t reportId = 0;
    NimBLERemoteDescriptor* ref = ch->getDescriptor(kReportRef);
    if (ref) {
      NimBLEAttValue v = ref->readValue();
      if (v.size() >= 2) {
        if (v.data()[1] != 1) continue;  // not an input report
        reportId = v.data()[0];
      }
    }
    int s = slot;
    if (ch->subscribe(true, [s, reportId](NimBLERemoteCharacteristic*, uint8_t* d, size_t n, bool) {
          onReport(s, reportId, d, n);
        }))
      subscribed++;
  }
  if (!subscribed) return fail("no_input_reports");

  NimBLEConnInfo ci = c->getConnInfo();
  BlePadEvent ev;
  ev.type = BlePadEvent::Type::Connected;
  ev.slot = (uint8_t)slot;
  ev.addr = a64;
  ev.bonded = ci.isBonded() || wasBonded;
  ev.value = subscribed;
  ev.interval = ci.getConnInterval();
  ev.latency = ci.getConnLatency();
  ev.timeout = ci.getConnTimeout();
  push(ev);

  if (NimBLERemoteService* bs = c->getService(kBatteryService)) {
    if (NimBLERemoteCharacteristic* bl = bs->getCharacteristic(kBatteryLevel)) {
      NimBLEAttValue v = bl->readValue();
      if (v.size()) {
        BlePadEvent b;
        b.type = BlePadEvent::Type::Battery;
        b.slot = (uint8_t)slot;
        b.addr = a64;
        b.value = v.data()[0];
        push(b);
      }
      if (bl->canNotify()) {
        bl->subscribe(true, [slot, a64](NimBLERemoteCharacteristic*, uint8_t* d, size_t n, bool) {
          if (!n) return;
          BlePadEvent b;
          b.type = BlePadEvent::Type::Battery;
          b.slot = (uint8_t)slot;
          b.addr = a64;
          b.value = d[0];
          push(b);
        });
      }
    }
  }
}

void bleTask(void*) {
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setScanCallbacks(&g_scanCallbacks, false);
  scan->setActiveScan(true);
  uint32_t lastRssi = 0;
  for (;;) {
    Command cmd;
    while (xQueueReceive(g_commands, &cmd, 0) == pdTRUE) {
      for (int i = 0; i < BlePads::kSlots; i++) {
        NimBLEClient* c = g_client[i];
        if (c && c->isConnected() && (cmd.kind == Command::ForgetAll || (uint64_t)c->getPeerAddress() == cmd.addr))
          c->disconnect();
      }
      if (cmd.kind == Command::ForgetAll) {
        vTaskDelay(pdMS_TO_TICKS(300));
        NimBLEDevice::deleteAllBonds();
        info("bonds_deleted");
      }
    }
    if (g_candidateReady) {
      if (scan->isScanning()) scan->stop();
      NimBLEAddress a = g_candidate;
      bool bonded = g_candidateBonded;
      connectTo(a, bonded);
      g_candidateReady = false;
      continue;
    }
    bool want = g_wanted && freeSlot() >= 0;
    if (want && !scan->isScanning()) {
      // Lighter scanning while a controller is connected, so its link keeps most of the radio.
      bool anyConnected = freeSlot() != 0 || g_box[0].addr || g_box[1].addr;
      scan->setInterval(anyConnected ? 160 : 100);
      scan->setWindow(anyConnected ? 30 : 60);
      scan->start(0, false, true);
    } else if (!want && scan->isScanning()) {
      scan->stop();
    }
    uint32_t now = millis();
    if (now - lastRssi > 2000) {
      lastRssi = now;
      for (int i = 0; i < BlePads::kSlots; i++) {
        NimBLEClient* c = g_client[i];
        if (c && c->isConnected()) {
          BlePadEvent ev;
          ev.type = BlePadEvent::Type::Rssi;
          ev.slot = (uint8_t)i;
          ev.addr = (uint64_t)c->getPeerAddress();
          ev.value = c->getRssi();
          push(ev);
        }
      }
    }
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}

}  // namespace

bool BlePads::begin(const char* deviceName) {
  if (g_task) return true;
  g_events = xQueueCreate(24, sizeof(BlePadEvent));
  g_commands = xQueueCreate(4, sizeof(Command));
  if (!g_events || !g_commands) return false;
  NimBLEDevice::init(deviceName);
  NimBLEDevice::setSecurityAuth(true, false, true);  // bond, no MITM (controller has no display), LE Secure Connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  return xTaskCreatePinnedToCore(bleTask, "blepads", 6144, nullptr, 2, &g_task, 0) == pdPASS;
}

void BlePads::allowNew(bool on) { g_allowNew = on; }
void BlePads::setWanted(bool more) { g_wanted = more; }

bool BlePads::pollEvent(BlePadEvent& ev) { return g_events && xQueueReceive(g_events, &ev, 0) == pdTRUE; }

bool BlePads::latest(int slot, BlePadReport& out) {
  if (slot < 0 || slot >= kSlots) return false;
  portENTER_CRITICAL(&g_mux);
  out = g_box[slot];
  portEXIT_CRITICAL(&g_mux);
  return out.addr != 0;
}

void BlePads::disconnect(uint64_t addr) {
  Command c{Command::Disconnect, addr};
  if (g_commands) xQueueSend(g_commands, &c, 0);
}

void BlePads::forgetAll() {
  Command c{Command::ForgetAll, 0};
  if (g_commands) xQueueSend(g_commands, &c, 0);
}

bool BlePads::scanning() const { return g_task && NimBLEDevice::getScan()->isScanning(); }
int BlePads::bonds() const { return g_task ? NimBLEDevice::getNumBonds() : 0; }
uint32_t BlePads::taskStackFree() const { return g_task ? uxTaskGetStackHighWaterMark(g_task) : 0; }

}  // namespace robot
