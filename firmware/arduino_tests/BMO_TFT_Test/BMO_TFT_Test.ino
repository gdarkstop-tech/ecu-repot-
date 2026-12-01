// BMO screen test 1.1 - 3.5" ILI9488 480 x 320 SPI screen on an ESP32-S3 (N16R8).
// For the Arduino IDE. No extra libraries are needed.
//
// It repeats 3 steps forever (about 30 s per round). Open the Serial Monitor at 115200 baud:
// it says which colour the screen should show at each moment.
//   STEP 1  slow test: the pins are switched one by one by software (no SPI hardware, tolerant of
//           long or loose wires). RED, GREEN, BLUE. If the screen's SDO pin is wired to GPIO13 it
//           also reads the screen's reply, which proves the wiring.
//   STEP 2  normal speed (SPI hardware, 8 MHz): RED, GREEN, BLUE, WHITE, BLACK, colour bars, then a
//           moving square.
//   STEP 3  setup for the other common 3.5" chip (ST7796, 16-bit colour). On an ILI9488 screen
//           this step shows wrong or striped colours - that is normal.
//
// Messages go to both USB sockets of the board when Tools > USB CDC On Boot is "Enabled" (the
// native "USB" socket and the "COM"/"UART" socket); with "Disabled" only the COM/UART socket.
// The board's small RGB light (GPIO48, if the board has one) copies the colour the screen should show.
//
// Safety: the motor driver inputs, the servo and the speaker amplifier stay OFF (pins held LOW).

#include <Arduino.h>
#include <SPI.h>
#include <driver/gpio.h>
#include <esp_arduino_version.h>
#include <esp_attr.h>
#include <esp_system.h>
#include <stdarg.h>

// ---- wiring: screen pin -> ESP32-S3 GPIO ----
#define TFT_CS 47    // CS
#define TFT_RST 1    // RESET
#define TFT_DC 2     // DC/RS
#define TFT_MOSI 11  // SDI (MOSI)  - not T_DIN
#define TFT_SCK 12   // SCK         - not T_CLK
#define TFT_MISO 13  // SDO (MISO)  - optional: lets STEP 1 read the screen's reply
#define SD_CS 10     // spare chip select on the same bus: kept HIGH (inactive)

const uint32_t kFastHz = 8000000;  // SPI clock for steps 2 and 3
const int kScreenW = 480, kScreenH = 320;
const int kOffPins[] = {39, 40, 41, 42, 21, 18};  // motor driver IN1-IN4, servo, amplifier enable

struct InitStep {
  uint8_t cmd, len;
  uint8_t data[15];
  uint16_t waitMs;
};

struct NamedColour {
  const char* name;
  uint8_t r, g, b;
};

// ILI9488 power-on setup (the panel makers' reference values), landscape, BGR colour order.
const InitStep kIli9488[] = {
    {0x01, 0, {0}, 150},                                                                                  // software reset
    {0xE0, 15, {0x00, 0x03, 0x09, 0x08, 0x16, 0x0A, 0x3F, 0x78, 0x4C, 0x09, 0x0A, 0x08, 0x16, 0x1A, 0x0F}, 0},  // gamma +
    {0xE1, 15, {0x00, 0x16, 0x19, 0x03, 0x0F, 0x05, 0x32, 0x45, 0x46, 0x04, 0x0E, 0x0D, 0x35, 0x37, 0x0F}, 0},  // gamma -
    {0xC0, 2, {0x17, 0x15}, 0},              // power control 1
    {0xC1, 1, {0x41}, 0},                    // power control 2
    {0xC5, 3, {0x00, 0x12, 0x80}, 0},        // VCOM
    {0x36, 1, {0x28}, 0},                    // landscape 480 x 320, BGR
    {0x3A, 1, {0x66}, 0},                    // 18-bit colour (3 bytes per pixel): the SPI format
    {0xB0, 1, {0x00}, 0},                    // interface mode
    {0xB1, 1, {0xA0}, 0},                    // frame rate
    {0xB4, 1, {0x02}, 0},                    // inversion control
    {0xB6, 3, {0x02, 0x02, 0x3B}, 0},        // display function control
    {0xB7, 1, {0xC6}, 0},                    // entry mode
    {0xF7, 4, {0xA9, 0x51, 0x2C, 0x82}, 0},  // adjust control 3
    {0x20, 0, {0}, 0},                       // colour inversion off
    {0x11, 0, {0}, 120},                     // sleep out
    {0x29, 0, {0}, 25},                      // display on
};

// Minimal setup that ST7796 screens accept (16-bit colour, 2 bytes per pixel).
const InitStep kSt7796[] = {
    {0x01, 0, {0}, 150},    // software reset
    {0x11, 0, {0}, 120},    // sleep out
    {0x36, 1, {0x28}, 0},   // landscape, BGR
    {0x3A, 1, {0x55}, 0},   // 16-bit colour
    {0x29, 0, {0}, 25},     // display on
};

const NamedColour kBars[8] = {{"white", 255, 255, 255}, {"yellow", 255, 255, 0}, {"cyan", 0, 255, 255},
                              {"green", 0, 255, 0},     {"magenta", 255, 0, 255}, {"red", 255, 0, 0},
                              {"blue", 0, 0, 255},      {"black", 0, 0, 0}};

RTC_NOINIT_ATTR uint32_t g_bootMagic;  // survives a restart, not a power cut
RTC_NOINIT_ATTR uint32_t g_bootCount;
bool g_fast = false;      // false: software pins (step 1); true: SPI hardware (steps 2 and 3)
int g_bytesPerPixel = 3;  // 3 for ILI9488 (18-bit), 2 for ST7796 (16-bit)
uint32_t g_round = 0;
uint8_t g_buf[kScreenW * 3 * 4];  // 4 rows of pixels

// ---------------------------------------------------------------- messages and board light

// Prints one message on every serial port the board has open.
void say(const char* fmt, ...) {
  char line[256];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(line, sizeof(line), fmt, ap);
  va_end(ap);
  Serial.print(line);
#if ARDUINO_USB_CDC_ON_BOOT
  Serial0.print(line);  // Serial is the native USB socket here; Serial0 is the COM/UART socket
#endif
}

void boardLight(uint8_t r, uint8_t g, uint8_t b) {
#ifdef RGB_BUILTIN
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  rgbLedWrite(RGB_BUILTIN, r / 6, g / 6, b / 6);
#else
  neopixelWrite(RGB_BUILTIN, r / 6, g / 6, b / 6);
#endif
#endif
}

// ---------------------------------------------------------------- low level

void pinOut(int pin, int level) { gpio_set_level((gpio_num_t)pin, level); }

void slowByte(uint8_t b) {
  for (int i = 7; i >= 0; i--) {
    pinOut(TFT_MOSI, (b >> i) & 1);
    pinOut(TFT_SCK, 1);
    pinOut(TFT_SCK, 0);
  }
}

uint32_t slowBits(int n) {
  uint32_t v = 0;
  for (int i = 0; i < n; i++) {
    pinOut(TFT_SCK, 1);
    delayMicroseconds(1);
    v = (v << 1) | (uint32_t)gpio_get_level((gpio_num_t)TFT_MISO);
    pinOut(TFT_SCK, 0);
    delayMicroseconds(1);
  }
  return v;
}

void sendBytes(const uint8_t* p, size_t n) {
  if (g_fast) {
    SPI.writeBytes(p, n);
    return;
  }
  for (size_t i = 0; i < n; i++) slowByte(p[i]);
}

void command(uint8_t c, const uint8_t* data, int n) {
  pinOut(TFT_CS, 0);
  pinOut(TFT_DC, 0);  // command byte
  sendBytes(&c, 1);
  pinOut(TFT_DC, 1);  // its parameters
  if (n > 0) sendBytes(data, n);
  pinOut(TFT_CS, 1);
}

// Reads `bits` bits after command c (software pins only). Nothing wired to GPIO13 reads 0.
uint32_t readReg(uint8_t c, int bits, int dummyBits) {
  pinOut(TFT_CS, 0);
  pinOut(TFT_DC, 0);
  slowByte(c);
  pinOut(TFT_DC, 1);
  if (dummyBits > 0) slowBits(dummyBits);
  uint32_t v = slowBits(bits);
  pinOut(TFT_CS, 1);
  return v;
}

void useSoftwarePins() {
  if (g_fast) {
    SPI.endTransaction();
    SPI.end();
    g_fast = false;
  }
  pinMode(TFT_MOSI, OUTPUT);
  pinMode(TFT_SCK, OUTPUT);
  pinMode(TFT_MISO, INPUT_PULLDOWN);
  pinOut(TFT_SCK, 0);
  pinOut(TFT_MOSI, 0);
}

void useSpiHardware() {
  if (g_fast) return;
  SPI.begin(TFT_SCK, TFT_MISO, TFT_MOSI, -1);  // chip select is driven by this sketch
  SPI.beginTransaction(SPISettings(kFastHz, MSBFIRST, SPI_MODE0));
  g_fast = true;
}

void hardwareReset() {
  pinOut(TFT_RST, 1);
  delay(5);
  pinOut(TFT_RST, 0);
  delay(20);
  pinOut(TFT_RST, 1);
  delay(150);
}

void runSetup(const InitStep* steps, int count) {
  for (int i = 0; i < count; i++) {
    command(steps[i].cmd, steps[i].data, steps[i].len);
    if (steps[i].waitMs) delay(steps[i].waitMs);
  }
}

void fillRect(int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b) {
  if (w <= 0 || h <= 0) return;
  int x1 = x + w - 1, y1 = y + h - 1;
  uint8_t xs[4] = {(uint8_t)(x >> 8), (uint8_t)x, (uint8_t)(x1 >> 8), (uint8_t)x1};
  uint8_t ys[4] = {(uint8_t)(y >> 8), (uint8_t)y, (uint8_t)(y1 >> 8), (uint8_t)y1};
  command(0x2A, xs, 4);  // column range
  command(0x2B, ys, 4);  // row range
  const int bpp = g_bytesPerPixel;
  const uint32_t perBuf = sizeof(g_buf) / bpp;
  const uint16_t c565 = (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
  for (uint32_t i = 0; i < perBuf; i++) {
    uint8_t* p = g_buf + i * bpp;
    if (bpp == 3) {
      p[0] = r, p[1] = g, p[2] = b;
    } else {
      p[0] = (uint8_t)(c565 >> 8), p[1] = (uint8_t)c565;
    }
  }
  uint32_t left = (uint32_t)w * h;
  const uint8_t ramwr = 0x2C;  // memory write: pixels follow
  pinOut(TFT_CS, 0);
  pinOut(TFT_DC, 0);
  sendBytes(&ramwr, 1);
  pinOut(TFT_DC, 1);
  while (left > 0) {
    uint32_t n = left < perBuf ? left : perBuf;
    sendBytes(g_buf, n * bpp);
    left -= n;
  }
  pinOut(TFT_CS, 1);
}

// ---------------------------------------------------------------- screens

void showColour(const char* name, uint8_t r, uint8_t g, uint8_t b, uint32_t holdMs) {
  uint32_t t0 = millis();
  boardLight(r, g, b);
  fillRect(0, 0, kScreenW, kScreenH, r, g, b);
  say("    %-6s <- the screen should be %s now (painted in %lu ms)\n", name, name,
                (unsigned long)(millis() - t0));
  delay(holdMs);
}

void colourBars(uint32_t holdMs) {
  const int bw = kScreenW / 8;
  boardLight(255, 255, 255);
  for (int i = 0; i < 8; i++) fillRect(i * bw, 0, bw, kScreenH, kBars[i].r, kBars[i].g, kBars[i].b);
  say("    8 bars, left to right: white, yellow, cyan, green, magenta, red, blue, black\n");
  delay(holdMs);
}

void movingSquare(uint32_t ms) {
  const int size = 48;
  int x = 10, y = 10, dx = 7, dy = 5;
  uint32_t frames = 0, t0 = millis();
  boardLight(255, 200, 0);
  fillRect(0, 0, kScreenW, kScreenH, 0, 0, 0);
  while (millis() - t0 < ms) {
    fillRect(x, y, size, size, 0, 0, 0);  // erase the old square
    x += dx, y += dy;
    if (x < 0 || x > kScreenW - size) dx = -dx, x = constrain(x, 0, kScreenW - size);
    if (y < 0 || y > kScreenH - size) dy = -dy, y = constrain(y, 0, kScreenH - size);
    fillRect(x, y, size, size, 255, 200, 0);  // draw it in the new place
    frames++;
  }
  say("    a yellow square bounces on black (%lu moves in %lu ms)\n", (unsigned long)frames,
                (unsigned long)(millis() - t0));
}

// ---------------------------------------------------------------- the three steps

void step1Slow() {
  say("\n");
  say("STEP 1 of 3 - slow test (software pins, no SPI hardware)\n");
  say("    (the screen turns white for a moment at each reset - that is normal)\n");
  useSoftwarePins();
  hardwareReset();
  uint32_t before = readReg(0x0A, 8, 0);  // power mode just after the reset (0x08 expected)
  uint32_t id = readReg(0x04, 24, 1);     // display ID (one dummy clock first)
  g_bytesPerPixel = 3;
  runSetup(kIli9488, sizeof(kIli9488) / sizeof(kIli9488[0]));
  uint32_t after = readReg(0x0A, 8, 0);   // 0x9C = awake, normal mode, display on
  uint32_t mode = readReg(0x0C, 8, 0);    // colour mode, 0x66 = 18-bit
  say("    screen reply: before=0x%02X after=0x%02X colour-mode=0x%02X id=0x%06X\n", (unsigned)before,
                (unsigned)after, (unsigned)mode, (unsigned)id);
  if (after == 0x9C)
    say("    REPLY OK: the screen says it is awake and on. CS, DC, SCK, SDI and SDO wires are right.\n");
  else if (before == 0 && after == 0 && mode == 0 && id == 0)
    say("    No reply on GPIO13. Normal if the screen's SDO pin is not wired - judge by the colours.\n");
  else if (after == 0xFF && mode == 0xFF)
    say("    GPIO13 reads only 1s: check the SDO wire (it must not touch 3.3V or T_DO).\n");
  else
    say("    Unexpected reply - copy these lines to Claude.\n");
  showColour("RED", 255, 0, 0, 1500);
  showColour("GREEN", 0, 255, 0, 1500);
  showColour("BLUE", 0, 0, 255, 1500);
}

void step2Fast() {
  say("\n");
  say("STEP 2 of 3 - normal speed (SPI hardware, %lu MHz)\n", (unsigned long)(kFastHz / 1000000));
  useSpiHardware();
  hardwareReset();
  g_bytesPerPixel = 3;
  runSetup(kIli9488, sizeof(kIli9488) / sizeof(kIli9488[0]));
  showColour("RED", 255, 0, 0, 1200);
  showColour("GREEN", 0, 255, 0, 1200);
  showColour("BLUE", 0, 0, 255, 1200);
  showColour("WHITE", 255, 255, 255, 1200);
  showColour("BLACK", 0, 0, 0, 1200);
  colourBars(3000);
  movingSquare(3000);
}

void step3OtherChip() {
  say("\n");
  say("STEP 3 of 3 - setup for the other 3.5\" chip (ST7796)\n");
  say("    on an ILI9488 screen this step shows wrong or striped colours - that is normal\n");
  useSpiHardware();
  hardwareReset();
  g_bytesPerPixel = 2;
  runSetup(kSt7796, sizeof(kSt7796) / sizeof(kSt7796[0]));
  showColour("RED", 255, 0, 0, 1200);
  showColour("GREEN", 0, 255, 0, 1200);
  showColour("BLUE", 0, 0, 255, 1200);
  g_bytesPerPixel = 3;
}

const char* resetText(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON: return "power on (normal)";
    case ESP_RST_EXT: return "reset pin";
    case ESP_RST_SW: return "software restart";
    case ESP_RST_PANIC: return "CRASH - the program crashed";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: return "WATCHDOG - the program froze";
    case ESP_RST_BROWNOUT: return "BROWNOUT - the power dipped too low";
    case ESP_RST_DEEPSLEEP: return "wake from deep sleep";
    default: return "other";
  }
}

// ---------------------------------------------------------------- Arduino

void setup() {
  for (int p : kOffPins) {  // motors, servo and amplifier OFF before anything else
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
  pinMode(TFT_CS, OUTPUT);
  pinMode(SD_CS, OUTPUT);
  pinMode(TFT_DC, OUTPUT);
  pinMode(TFT_RST, OUTPUT);
  pinOut(TFT_CS, 1);
  pinOut(SD_CS, 1);
  pinOut(TFT_DC, 1);
  pinOut(TFT_RST, 1);

  Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT
  Serial0.begin(115200);
#endif
  boardLight(255, 255, 255);  // white flash: the sketch has started
  delay(1500);                // time for the Serial Monitor to connect
  boardLight(0, 0, 0);

  esp_reset_reason_t why = esp_reset_reason();
  if (g_bootMagic != 0xB0071ADu || why == ESP_RST_POWERON) g_bootMagic = 0xB0071ADu, g_bootCount = 0;
  g_bootCount++;

  say("\n");
  say("==================== BMO screen test 1.1 ====================\n");
  say("start #%lu since power-on, reason: %s\n", (unsigned long)g_bootCount, resetText(why));
  say("chip: %s rev %d, CPU %lu MHz, PSRAM %lu KB (0 is fine for this test)\n", ESP.getChipModel(),
      (int)ESP.getChipRevision(), (unsigned long)ESP.getCpuFreqMHz(),
      (unsigned long)(ESP.getPsramSize() / 1024));
  say("pins: CS=%d RESET=%d DC=%d SDI=%d SCK=%d SDO=%d (optional), LED and VCC on power\n", TFT_CS,
      TFT_RST, TFT_DC, TFT_MOSI, TFT_SCK, TFT_MISO);
  if (why == ESP_RST_BROWNOUT)
    say("!!! The board restarted because its power dipped. Try another USB port (back of the PC), "
        "a short cable, or move the screen's VCC wire from 3V3 to 5V.\n");
  if (g_bootCount > 2)
    say("!!! The board has restarted %lu times by itself. Copy these lines to Claude.\n",
        (unsigned long)g_bootCount);
}

void loop() {
  g_round++;
  say("\n");
  say("==================== round %lu ====================\n", (unsigned long)g_round);
  step1Slow();
  step2Fast();
  step3OtherChip();
  say("\n");
  say("---- round %lu done. Tell Claude what you saw in each step, for example:\n",
                (unsigned long)g_round);
  say("---- \"step 1: red green blue, step 2: ok, step 3: stripes\". Starting again...\n");
}
