#pragma once
// Two buttons to GND with INPUT_PULLUP (active low): Talk GPIO13, Stop GPIO14.
// The Mute button on GPIO4 is broken on the robot, so GPIO4 is not used at all (V19.6, as asked:
// not configured, not read). Talk does both jobs:
//   short press (let go before 1 s) = Talk, sent when you let go;
//   hold 1 s                        = microphone on/off (Mute), sent while you are still holding.
// A small high-priority task samples them every 5 ms, so a press is never lost while the main
// loop is busy (the screen at 1 MHz can take a second to draw). The loop handles the queued
// presses in order. Stop also zeroes the motor request at once; the motor task reads GPIO14 itself.

enum ButtonId : uint8_t { BTN_MUTE = 0, BTN_TALK = 1, BTN_STOP = 2 };  // MUTE comes from holding Talk
static const int buttonPins[3] = {-1, 13, 14};                          // -1: GPIO4 not used
static QueueHandle_t buttonQueue = nullptr;

static const uint32_t TALK_HOLD_MS = 1000;  // hold Talk this long = Mute on/off

static void buttonTask(void*) {
  bool stable[3] = {HIGH, HIGH, HIGH};
  uint8_t count[3] = {0, 0, 0};
  uint32_t talkDownAt = 0;
  bool talkHeld = false, talkLongSent = false;
  for (;;) {
    for (uint8_t i = BTN_TALK; i <= BTN_STOP; i++) {
      bool raw = digitalRead(buttonPins[i]);
      if (raw == stable[i]) {
        count[i] = 0;
        continue;
      }
      if (++count[i] < 6) continue;  // 30 ms without bouncing
      stable[i] = raw;
      count[i] = 0;
      if (i == BTN_TALK) {  // Talk: decided by how long it is held
        if (raw == LOW) {
          talkHeld = true;
          talkLongSent = false;
          talkDownAt = millis();
        } else if (talkHeld) {
          talkHeld = false;
          if (!talkLongSent) xQueueSend(buttonQueue, &i, 0);  // short press = Talk
        }
        continue;
      }
      if (raw != LOW) continue;      // Stop acts on the press, not the release
      motorRequest.store(0);
      xQueueSend(buttonQueue, &i, 0);
    }
    if (talkHeld && !talkLongSent && millis() - talkDownAt >= TALK_HOLD_MS) {
      talkLongSent = true;
      uint8_t mute = BTN_MUTE;
      xQueueSend(buttonQueue, &mute, 0);  // held 1 s = Mute on/off
    }
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

static bool startButtons() {
  for (int p : buttonPins)
    if (p >= 0) pinMode(p, INPUT_PULLUP);
  buttonQueue = xQueueCreate(8, sizeof(uint8_t));
  return buttonQueue && xTaskCreatePinnedToCore(buttonTask, "BMO-buttons", 2048, nullptr, 3, nullptr, 1) == pdPASS;
}

static int nextButton() {
  uint8_t id;
  return buttonQueue && xQueueReceive(buttonQueue, &id, 0) == pdTRUE ? id : -1;
}
