// Screen driver + speed test 1.0 - 3.5" 480 x 320 SPI screen on an ESP32-S3 (N16R8).
// Arduino IDE + the LovyanGFX library (the only way of talking to this screen that has worked).
//
// It runs 4 tests in a row. Each test has its own BACKGROUND COLOUR, so a photo shows which test
// it is:
//   TEST 1  dark BLUE   background: ILI9488 driver at 1 MHz
//   TEST 2  dark GREEN  background: ILI9488 driver at 4 MHz
//   TEST 3  dark RED    background: ILI9481 driver at 1 MHz
//   TEST 4  dark GREY   background: ILI9481 driver at 4 MHz
// In each test: 5 small squares (4 corners + centre, 4 s), then a simple face (4 s).
// If squares and face look right in one test, that driver + speed is the one to use.
//   * only the 1 MHz tests right -> the wiring cannot carry 4 MHz cleanly (signal problem)
//   * only the ILI9488 tests right -> the screen needs the ILI9488 driver
//
// Safety: motor driver inputs, servo and speaker amplifier are held OFF (pins LOW).

#include <Arduino.h>
#include <LovyanGFX.hpp>

#define PIN_CS 47
#define PIN_RST 1
#define PIN_DC 2
#define PIN_MOSI 11
#define PIN_SCK 12

const int kOffPins[] = {39, 40, 41, 42, 21, 18};  // motor driver IN1-IN4, servo, amplifier enable

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ILI9481 _p9481;
  lgfx::Panel_ILI9488 _p9488;
  lgfx::Bus_SPI _bus;

 public:
  // Chooses the driver and the SPI clock. Call before init().
  void choose(bool ili9488, uint32_t hz) {
    auto b = _bus.config();
    b.spi_host = SPI2_HOST;
    b.spi_mode = 0;
    b.freq_write = hz;
    b.freq_read = hz;
    b.spi_3wire = false;
    b.use_lock = true;
    b.dma_channel = SPI_DMA_CH_AUTO;
    b.pin_sclk = PIN_SCK;
    b.pin_mosi = PIN_MOSI;
    b.pin_miso = -1;
    b.pin_dc = PIN_DC;
    _bus.config(b);
    lgfx::Panel_Device* p = ili9488 ? (lgfx::Panel_Device*)&_p9488 : (lgfx::Panel_Device*)&_p9481;
    p->setBus(&_bus);
    auto c = p->config();
    c.pin_cs = PIN_CS;
    c.pin_rst = PIN_RST;
    c.pin_busy = -1;
    c.panel_width = 320;
    c.panel_height = 480;
    c.memory_width = 320;
    c.memory_height = 480;
    c.readable = false;
    c.invert = false;
    c.rgb_order = false;
    c.dlen_16bit = false;
    c.bus_shared = false;
    p->config(c);
    setPanel(p);
  }
};

LGFX tft;

static inline uint32_t rgb(uint8_t r, uint8_t g, uint8_t b) { return tft.color888(r, g, b); }

// A simple, original robot face from basic shapes (no anti-aliasing - this is a test).
void drawFace() {
  const int cx = tft.width() / 2;
  tft.fillScreen(rgb(120, 220, 180));  // mint green
  const uint32_t ink = rgb(22, 32, 40), shine = rgb(255, 255, 255), cheek = rgb(255, 140, 160);
  for (int side = -1; side <= 1; side += 2) {
    int ex = cx + side * 92;
    tft.fillRoundRect(ex - 32, 80, 64, 96, 32, ink);  // eye
    tft.fillCircle(ex + 11, 104, 12, shine);          // big shine
    tft.fillCircle(ex - 12, 150, 6, shine);           // small shine
    tft.fillEllipse(cx + side * 150, 204, 34, 18, cheek);
  }
  tft.fillArc(cx, 176, 59, 73, 35, 145, ink);  // smile
}

void runTest(int n, bool ili9488, uint32_t hz, uint32_t bg, const char* bgName) {
  Serial.printf("\nTEST %d of 4 (%s background): %s driver at %lu MHz\n", n, bgName, ili9488 ? "ILI9488" : "ILI9481",
                (unsigned long)(hz / 1000000));
  tft.choose(ili9488, hz);
  bool ok = tft.init();
  tft.setRotation(1);
  Serial.printf("  init %s, size %d x %d\n", ok ? "ok" : "FAILED", (int)tft.width(), (int)tft.height());
  const int w = tft.width(), h = tft.height(), s = 64, m = 16;
  tft.fillScreen(bg);
  tft.fillRect(m, m, s, s, TFT_WHITE);
  tft.fillRect(w - m - s, m, s, s, TFT_YELLOW);
  tft.fillRect(m, h - m - s, s, s, TFT_CYAN);
  tft.fillRect(w - m - s, h - m - s, s, s, TFT_MAGENTA);
  tft.fillRect((w - s) / 2, (h - s) / 2, s, s, TFT_ORANGE);
  Serial.println("  squares: WHITE top-left, YELLOW top-right, CYAN bottom-left, MAGENTA bottom-right, ORANGE centre");
  delay(4000);
  drawFace();
  Serial.println("  face: green background, two dark eyes, pink cheeks, smile");
  delay(4000);
  tft.releaseBus();
}

void setup() {
  for (int p : kOffPins) {  // motors, servo and amplifier OFF first
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
  Serial.begin(115200);
  delay(1000);
  Serial.println();
  Serial.println("==================== Screen driver + speed test 1.0 ====================");
  runTest(1, true, 1000000, rgb(0, 0, 110), "dark BLUE");
  runTest(2, true, 4000000, rgb(0, 90, 0), "dark GREEN");
  runTest(3, false, 1000000, rgb(110, 0, 0), "dark RED");
  runTest(4, false, 4000000, rgb(70, 70, 70), "dark GREY");
  Serial.println("\nDone. Send Claude a photo of each test (squares and face) - the background colour tells which.");
}

void loop() { delay(1000); }
