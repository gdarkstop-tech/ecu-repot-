// Screen read-back test 1.0 - asks the 3.5" SPI screen what it is and what it received.
// ESP32-S3 N16R8, Arduino IDE + LovyanGFX. NEEDS ONE EXTRA WIRE: screen SDO (MISO) -> GPIO13.
// (Header pin "SDO(MISO)" of the screen, not "T_DO" which belongs to the touch chip.)
//
// It uses the setup that reacts the same way every time (LovyanGFX ILI9481 driver, 4 MHz) and
// then READS FROM THE SCREEN instead of guessing from photos:
//   1. chip ID (which controller this really is)
//   2. orientation setting written vs read back (do commands arrive intact?)
//   3. colour format the screen is using (16-bit or 18-bit)
//   4. pixels written to known places and read back (does the drawing area work?)
// Everything is printed on the Serial Monitor (115200). Copy all of it to Claude.
//
// Safety: motor driver inputs, servo and speaker amplifier are held OFF (pins LOW).

#include <Arduino.h>
#include <LovyanGFX.hpp>

const int kOffPins[] = {39, 40, 41, 42, 21, 18};  // motor driver IN1-IN4, servo, amplifier enable

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ILI9481 _panel;
  lgfx::Bus_SPI _bus;

 public:
  LGFX() {
    {
      auto b = _bus.config();
      b.spi_host = SPI2_HOST;
      b.spi_mode = 0;
      b.freq_write = 4000000;
      b.freq_read = 1000000;  // reading needs a slower clock
      b.spi_3wire = false;
      b.use_lock = true;
      b.dma_channel = SPI_DMA_CH_AUTO;
      b.pin_sclk = 12;  // SCK
      b.pin_mosi = 11;  // SDI / MOSI
      b.pin_miso = 13;  // SDO / MISO  <- the extra wire
      b.pin_dc = 2;     // DC / RS
      _bus.config(b);
      _panel.setBus(&_bus);
    }
    {
      auto c = _panel.config();
      c.pin_cs = 47;
      c.pin_rst = 1;
      c.pin_busy = -1;
      c.panel_width = 320;
      c.panel_height = 480;
      c.memory_width = 320;
      c.memory_height = 480;
      c.dummy_read_pixel = 8;
      c.dummy_read_bits = 0;  // raw reads: the code below looks for answers at every bit position
      c.readable = true;
      c.invert = false;
      c.rgb_order = false;
      c.dlen_16bit = false;
      c.bus_shared = false;
      _panel.config(c);
    }
    setPanel(&_panel);
  }
};

LGFX tft;

// 4 bytes read after command `cmd`, first byte in the top 8 bits.
uint32_t readReg(uint8_t cmd) {
  uint32_t v = tft.getPanel()->readCommand(cmd, 0, 4);
  return ((v & 0xFF) << 24) | (((v >> 8) & 0xFF) << 16) | (((v >> 16) & 0xFF) << 8) | ((v >> 24) & 0xFF);
}

// True if `code` (codeBits wide) appears at any bit position: chips add 0, 1 or 8 dummy bits.
bool hasCode(uint32_t v, uint32_t code, int codeBits) {
  uint32_t mask = (codeBits >= 32) ? 0xFFFFFFFFu : ((1u << codeBits) - 1);
  for (int s = 0; s + codeBits <= 32; s++)
    if (((v >> s) & mask) == code) return true;
  return false;
}

void writeReg1(uint8_t cmd, uint8_t value) {
  tft.startWrite();
  tft.writeCommand(cmd);
  tft.writeData(value);
  tft.endWrite();
}

lgfx::rgb888_t readPx(int x, int y) {
  lgfx::rgb888_t p;
  tft.readRect(x, y, 1, 1, &p);
  return p;
}

bool near(const lgfx::rgb888_t& p, uint8_t r, uint8_t g, uint8_t b) {
  return abs((int)p.r - r) < 40 && abs((int)p.g - g) < 40 && abs((int)p.b - b) < 40;
}

void setup() {
  for (int p : kOffPins) {  // motors, servo and amplifier OFF first
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
  Serial.begin(115200);
  delay(1000);
  Serial.println();
  Serial.println("==================== Screen read-back test 1.0 ====================");
  bool ok = tft.init();
  tft.setRotation(1);
  Serial.printf("init: %s, size %d x %d\n", ok ? "ok" : "FAILED", (int)tft.width(), (int)tft.height());

  // ---- 1. chip ID ----
  uint32_t id04a = readReg(0x04), id04b = readReg(0x04);
  uint32_t idD3 = readReg(0xD3), idBF = readReg(0xBF), idDA = readReg(0xDA);
  Serial.printf("\n1. ID replies: 04h=%08lX (again %08lX)  D3h=%08lX  BFh=%08lX  DAh=%08lX\n", (unsigned long)id04a,
                (unsigned long)id04b, (unsigned long)idD3, (unsigned long)idBF, (unsigned long)idDA);
  bool allZero = !id04a && !idD3 && !idBF && !idDA;
  bool allOnes = id04a == 0xFFFFFFFF && idD3 == 0xFFFFFFFF && idBF == 0xFFFFFFFF;
  bool answers = !allZero && !allOnes;
  if (!answers) {
    Serial.println("   NO REPLY: GPIO13 reads only 0s or only 1s. Is the screen's SDO (MISO) pin wired to GPIO13?");
  } else {
    const char* chip = "unknown (send these numbers to Claude)";
    if (hasCode(idBF, 0x9481, 16)) chip = "ILI9481";
    else if (hasCode(idD3, 0x9488, 16)) chip = "ILI9488";
    else if (hasCode(idD3, 0x9486, 16)) chip = "ILI9486";
    else if (hasCode(idD3, 0x7796, 16)) chip = "ST7796";
    else if (hasCode(idD3, 0x9341, 16)) chip = "ILI9341";
    Serial.printf("   The screen answers. Chip ID: %s\n", chip);
    if (id04a != id04b) Serial.println("   WARNING: the same question gave two different answers (noisy signal).");
  }

  // ---- 2. orientation written vs read back ----
  uint32_t mad0 = readReg(0x0B);
  writeReg1(0x36, 0x48);
  uint32_t mad1 = readReg(0x0B);
  writeReg1(0x36, 0x28);
  uint32_t mad2 = readReg(0x0B);
  tft.setRotation(1);  // put LovyanGFX's own orientation back
  bool madOk = hasCode(mad1, 0x48, 8) && hasCode(mad2, 0x28, 8);
  Serial.printf("\n2. orientation: after start-up %08lX, wrote 48 -> %08lX, wrote 28 -> %08lX  => %s\n",
                (unsigned long)mad0, (unsigned long)mad1, (unsigned long)mad2,
                madOk ? "COMMANDS ARRIVE INTACT" : "commands do NOT read back as written");

  // ---- 3. colour format ----
  uint32_t pf = readReg(0x0C), pm = readReg(0x0A);
  const char* fmt = hasCode(pf, 0x66, 8) || hasCode(pf, 0x06, 8) ? "18-bit (3 bytes per pixel)"
                    : hasCode(pf, 0x55, 8) || hasCode(pf, 0x05, 8) ? "16-bit (2 bytes per pixel)"
                                                                    : "not recognised";
  Serial.printf("\n3. colour format register %08lX => %s;  power mode %08lX (%s)\n", (unsigned long)pf, fmt,
                (unsigned long)pm, hasCode(pm, 0x9C, 8) ? "awake, display on" : "not the usual 9C");

  // ---- 4. pixels written and read back ----
  tft.fillScreen(TFT_BLACK);
  tft.fillRect(100, 60, 8, 8, tft.color888(255, 0, 0));  // red square at (100..107, 60..67)
  tft.fillRect(300, 200, 2, 2, tft.color888(0, 255, 0));  // green dot at (300, 200)
  lgfx::rgb888_t inRed = readPx(103, 63), inGreen = readPx(300, 200), origin = readPx(0, 0), mid = readPx(240, 160);
  Serial.printf("\n4. read back: red square (103,63)=%3u,%3u,%3u  green dot (300,200)=%3u,%3u,%3u\n", inRed.r, inRed.g,
                inRed.b, inGreen.r, inGreen.g, inGreen.b);
  Serial.printf("   corner (0,0)=%3u,%3u,%3u  middle (240,160)=%3u,%3u,%3u (both should be black)\n", origin.r, origin.g,
                origin.b, mid.r, mid.g, mid.b);
  bool areaOk = near(inRed, 255, 0, 0) && near(inGreen, 0, 255, 0) && near(origin, 0, 0, 0) && near(mid, 0, 0, 0);
  Serial.printf("   => drawing area and colours %s\n", areaOk ? "WORK (pixels are where they were written)"
                                                             : "do NOT read back as written - send these numbers");

  // something to see on the screen as well
  const int s = 64, m = 16, w = tft.width(), h = tft.height();
  tft.fillScreen(TFT_BLACK);
  tft.fillRect(m, m, s, s, TFT_WHITE);
  tft.fillRect(w - m - s, m, s, s, TFT_YELLOW);
  tft.fillRect(m, h - m - s, s, s, TFT_CYAN);
  tft.fillRect(w - m - s, h - m - s, s, s, TFT_MAGENTA);
  tft.fillRect((w - s) / 2, (h - s) / 2, s, s, TFT_ORANGE);
  Serial.println("\nDone. Copy everything above to Claude (and a photo of the screen if you can).");
}

void loop() { delay(1000); }
