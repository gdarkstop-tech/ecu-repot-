#pragma once
// Buttons to GND with INPUT_PULLUP (active low): Mute GPIO4, Talk GPIO13, Stop GPIO14.
// A small high-priority task samples them every 5 ms, so a press is never lost while the main
// loop is busy (the screen at 1 MHz can take a second to draw). The loop handles the queued
// presses in order. Stop also zeroes the motor request at once; the motor task reads GPIO14 itself.

enum ButtonId : uint8_t { BTN_MUTE = 0, BTN_TALK = 1, BTN_STOP = 2 };
static const int buttonPins[3] = {4, 13, 14};
static QueueHandle_t buttonQueue = nullptr;

static void buttonTask(void*) {
  bool stable[3] = {HIGH, HIGH, HIGH};
  uint8_t count[3] = {0, 0, 0};
  for (;;) {
    for (uint8_t i = 0; i < 3; i++) {
      bool raw = digitalRead(buttonPins[i]);
      if (raw == stable[i]) {
        count[i] = 0;
        continue;
      }
      if (++count[i] < 6) continue;  // 30 ms without bouncing
      stable[i] = raw;
      count[i] = 0;
      if (raw != LOW) continue;      // act on the press, not the release
      if (i == BTN_STOP) motorRequest.store(0);
      xQueueSend(buttonQueue, &i, 0);
    }
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

static bool startButtons() {
  for (int p : buttonPins) pinMode(p, INPUT_PULLUP);
  buttonQueue = xQueueCreate(8, sizeof(uint8_t));
  return buttonQueue && xTaskCreatePinnedToCore(buttonTask, "BMO-buttons", 2048, nullptr, 3, nullptr, 1) == pdPASS;
}

static int nextButton() {
  uint8_t id;
  return buttonQueue && xQueueReceive(buttonQueue, &id, 0) == pdTRUE ? id : -1;
}
