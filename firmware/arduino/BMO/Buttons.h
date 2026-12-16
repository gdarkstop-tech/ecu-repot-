#pragma once
// Two buttons to GND (INPUT_PULLUP): Talk GPIO13, Stop GPIO14. GPIO4 (broken Mute) is not used.
// No mute: the microphone is always ready and records only after Talk is pressed. Both buttons
// act the moment they are pressed (30 ms debounce), not on release.
// A 5 ms task reads them, so no press is lost while the loop draws; Stop also zeroes the motor
// request at once (the motor task reads GPIO14 itself too).
enum ButtonId : uint8_t { BTN_TALK, BTN_STOP };
static QueueHandle_t buttonQueue = nullptr;

static void buttonTask(void*) {
  const int pins[2] = {13, 14};
  bool stable[2] = {HIGH, HIGH};
  uint8_t count[2] = {0, 0};
  for (;;) {
    for (int i = 0; i < 2; i++) {
      bool raw = digitalRead(pins[i]);
      if (raw == stable[i]) {
        count[i] = 0;
        continue;
      }
      if (++count[i] < 6) continue;  // 30 ms without bouncing
      stable[i] = raw;
      count[i] = 0;
      if (raw != LOW) continue;  // the press counts, the release does nothing
      uint8_t id = i ? BTN_STOP : BTN_TALK;
      if (id == BTN_STOP) motorRequest.store(0);
      xQueueSend(buttonQueue, &id, 0);
    }
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

static bool startButtons() {
  pinMode(13, INPUT_PULLUP);
  pinMode(14, INPUT_PULLUP);
  buttonQueue = xQueueCreate(8, sizeof(uint8_t));
  return buttonQueue && xTaskCreatePinnedToCore(buttonTask, "BMO-buttons", 2048, nullptr, 3, nullptr, 1) == pdPASS;
}

static int nextButton() {
  uint8_t id;
  return buttonQueue && xQueueReceive(buttonQueue, &id, 0) == pdTRUE ? id : -1;
}
