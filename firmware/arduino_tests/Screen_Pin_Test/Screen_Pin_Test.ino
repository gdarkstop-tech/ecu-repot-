// Screen pin test 1.1 - checks every screen wire with a multimeter. No libraries needed.
// THE SCREEN STAYS WHITE DURING THIS TEST - that is expected: nothing is drawn.
// ESP32-S3 N16R8, Arduino IDE.
//
// The sketch drives ONE screen signal HIGH at a time (all others LOW) for 15 seconds, and the
// Serial Monitor (115200) says which one. Measure AT THE SCREEN's pins (multimeter on DC volts,
// black probe on the screen's GND pin, red probe on the pin named below):
//   * the named pin should read about 3.3 V
//   * the other four signal pins should read about 0 V
// This checks the whole wire from the ESP32 to the screen, that no two wires are swapped, and
// the real voltage of each ESP32 pin (GPIO47 must reach about 3.3 V, not 1.8 V).
//
// Safety: motor driver inputs, servo and speaker amplifier are held OFF (pins LOW).

#include <Arduino.h>

struct Signal {
  const char* screenPin;
  int gpio;
};

const Signal kSignals[] = {
    {"CS", 47},
    {"RESET", 1},
    {"DC/RS", 2},
    {"SDI (MOSI)", 11},
    {"SCK", 12},
};
const int kCount = sizeof(kSignals) / sizeof(kSignals[0]);
const int kOffPins[] = {39, 40, 41, 42, 21, 18};  // motor driver IN1-IN4, servo, amplifier enable

void allLow() {
  for (const Signal& s : kSignals) digitalWrite(s.gpio, LOW);
}

void setup() {
  for (int p : kOffPins) {
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
  for (const Signal& s : kSignals) pinMode(s.gpio, OUTPUT);
  allLow();
  Serial.begin(115200);
  delay(1000);
  Serial.println();
  Serial.println("==================== Screen pin test 1.1 ====================");
  Serial.println("The screen stays WHITE during this test - that is normal, nothing is drawn.");
  Serial.println("Multimeter on DC volts. Black probe: the SCREEN's GND pin. Red probe: the pin named below.");
  Serial.println("Also check once: screen VCC about 4.7 V, screen LED about 3.3 V.");
}

void loop() {
  Serial.println();
  Serial.println("ALL SIGNALS LOW (15 s): CS, RESET, DC/RS, SDI, SCK on the screen should all read about 0 V");
  allLow();
  delay(15000);
  for (int i = 0; i < kCount; i++) {
    allLow();
    digitalWrite(kSignals[i].gpio, HIGH);
    Serial.printf("\nSTEP %d of %d (15 s): screen pin %-10s should read about 3.3 V (ESP32 GPIO%d is HIGH).\n", i + 1,
                  kCount, kSignals[i].screenPin, kSignals[i].gpio);
    Serial.print("  Every other signal pin should read about 0 V:");
    for (int j = 0; j < kCount; j++)
      if (j != i) Serial.printf(" %s", kSignals[j].screenPin);
    Serial.println();
    delay(15000);
  }
}
