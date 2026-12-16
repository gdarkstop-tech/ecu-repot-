#pragma once
// ILI9488 3.5" SPI screen, 480 x 320 landscape, at the proven 1 MHz with DMA off.
// Pins: SCK 12, MOSI 11, DC 2, CS 47, RESET 1. Against bits garbled on the wires (docs/BMO_V19.md):
// every drawing window starts with a chip-select pulse and the orientation + colour mode, the
// window is sent twice, all settings are re-sent every 0.5 s, and big fills go one row at a time.
#define ROTATION 3         // upright on this screen
#define START_WAIT_MS 150  // datasheet: 120 ms after RESET before Sleep Out
#define REASSERT_MS 500

class Panel_ILI9488_Timed : public lgfx::Panel_ILI9488 {
 public:
  void setWindow(uint_fast16_t xs, uint_fast16_t ys, uint_fast16_t xe, uint_fast16_t ye) override {
    pulseCS();  // the chip restarts its serial input: a slipped bit cannot run on
    write_command(CMD_COLMOD);
    writeData(getColMod(_write_bits), 1);
    write_command(CMD_MADCTL);  // so no drawing can come out sideways
    writeData(getMadCtl(_internal_rotation) | (_cfg.rgb_order ? MAD_RGB : MAD_BGR), 1);
    pulseCS();
    for (int i = 0; i < 2; i++) {  // a clean second copy replaces a corrupted first one
      _xsxe = _ysye = ~0u;
      lgfx::Panel_ILI9488::setWindow(xs, ys, xe, ye);
      _bus->wait();
    }
  }

 protected:
  void pulseCS() {
    _bus->wait();
    cs_control(true);
    delayMicroseconds(1);
    cs_control(false);
  }
  // LovyanGFX runs list 0, 1, 2: wait after RESET, LovyanGFX's ILI9488 list, wake again.
  const uint8_t* getInitCommands(uint8_t listno) const override {
    static constexpr uint8_t waitFirst[] = {CMD_NOP, 0 + CMD_INIT_DELAY, START_WAIT_MS, 0xFF, 0xFF};
    static constexpr uint8_t wakeAgain[] = {CMD_SLPOUT, 0 + CMD_INIT_DELAY, 150, CMD_DISPON, 0 + CMD_INIT_DELAY, 50, 0xFF, 0xFF};
    return listno == 0 ? waitFirst : listno == 1 ? lgfx::Panel_ILI9488::getInitCommands(0) : listno == 2 ? wakeAgain : nullptr;
  }
};

class LGFX : public lgfx::LGFX_Device {
  Panel_ILI9488_Timed _panel;
  lgfx::Bus_SPI _bus;

 public:
  LGFX() {
    auto b = _bus.config();
    b.spi_host = SPI2_HOST; b.spi_mode = 0; b.freq_write = b.freq_read = 1000000;
    b.spi_3wire = false; b.use_lock = true; b.dma_channel = 0;
    b.pin_sclk = 12; b.pin_mosi = 11; b.pin_miso = -1; b.pin_dc = 2;
    _bus.config(b);
    _panel.setBus(&_bus);
    auto c = _panel.config();
    c.pin_cs = 47; c.pin_rst = 1; c.pin_busy = -1;
    c.panel_width = c.memory_width = 320; c.panel_height = c.memory_height = 480;
    c.readable = c.invert = c.rgb_order = c.dlen_16bit = c.bus_shared = false;
    _panel.config(c);
    setPanel(&_panel);
  }
  // The screen clock, changed between drawings: the bus works out its divider again on the next
  // drawing. 1 MHz is the proven speed on this robot's wires; SCREENSPEED tries 2 or 4.
  void setSpeed(uint32_t hz) {
    auto b = _bus.config();
    b.freq_write = b.freq_read = hz;
    _bus.config(b);
  }
};

static LGFX tft;
static bool screenReady = false;
static lgfx::LovyanGFX* G = &tft;  // pages draw through G: the screen, or the off-screen copy
static LGFX_Sprite canvas(&tft);    // 480 x 320 x 16 bit in PSRAM, for the slow repair
static bool canvasReady = false;

// Face and menus share the mint background (a full fill takes ~3.7 s); games use the dark one.
static uint16_t MINT, INK, SOFTINK, PINK, WHITE, BG, SOFT, YELLOW, RED;
static void palette() {
  MINT = tft.color565(110, 215, 167); INK = tft.color565(20, 36, 40); SOFTINK = tft.color565(52, 104, 88);
  PINK = tft.color565(244, 141, 158); WHITE = tft.color565(250, 248, 230); BG = tft.color565(24, 45, 58);
  SOFT = tft.color565(54, 80, 96); YELLOW = tft.color565(255, 205, 81); RED = tft.color565(239, 94, 107);
}

static void label(int x, int y, const String& text, int size = 2, uint16_t color = 0) {
  G->setFont(&fonts::Font0);
  G->setTextSize(size);
  G->setTextColor(color ? color : WHITE);  // transparent: only the letters are sent
  G->setCursor(x, y);
  G->print(text);
}

#include "TextSlot.h"  // text that is replaced cheaply (also used by tests/game_draw_test.cpp)

static void fillRows(uint16_t color) {  // one row per window: a garbled byte spoils one row
  tft.startWrite();
  for (int y = 0; y < 320; y++) tft.fillRect(0, y, 480, 1, color);
  tft.endWrite();
}

// The same, except a box the caller then paints whole (a game board): ~1.8 s less at 1 MHz.
static void fillRowsAround(uint16_t color, int bx, int by, int bw, int bh) {
  tft.startWrite();
  for (int y = 0; y < 320; y++) {
    if (y < by || y >= by + bh) {
      tft.fillRect(0, y, 480, 1, color);
      continue;
    }
    if (bx > 0) tft.fillRect(0, y, bx, 1, color);
    if (bx + bw < 480) tft.fillRect(bx + bw, y, 480 - bx - bw, 1, color);
  }
  tft.endWrite();
}

// Re-sends the whole ILI9488 start-up list: a power dip or a garbled byte can reset the chip or
// put it to sleep (a WHITE screen). If it was awake nothing visible changes.
static void reassertPanel() {
  if (!screenReady) return;
  tft.startWrite();
  tft.writeCommand(0x11);  // Sleep Out
  tft.endWrite();
  delay(5);
  static const uint8_t kSettings[] = {
      0xC0, 2, 0x17, 0x15, 0xC1, 1, 0x41, 0xC5, 3, 0x00, 0x12, 0x80,  // power, VCOM
      0xB1, 1, 0xA0, 0xB4, 1, 0x02, 0xB6, 3, 0x02, 0x22, 0x3B,        // frame rate, inversion, display function
      0xB7, 1, 0xC6, 0xF7, 4, 0xA9, 0x51, 0x2C, 0x82, 0x3A, 1, 0x66,  // entry mode, adjust 3, 18-bit colour
      0x13, 0, 0x38, 0, 0x20, 0, 0x29, 0};                            // normal, idle off, inversion off, on
  tft.setRotation(ROTATION);
  tft.startWrite();
  for (size_t i = 0; i < sizeof(kSettings);) {
    tft.writeCommand(kSettings[i++]);
    for (uint8_t n = kSettings[i++]; n > 0; n--) tft.writeData(kSettings[i++]);
  }
  tft.endWrite();
}

// Start-up (also SCREEN and AUTORESET): RESET, the timed lists, the screen painted baseColor.
static bool startScreen(uint16_t baseColor) {
  tft.setBaseColor(baseColor);
  tft.setSpeed(1000000);  // start-up commands at the proven speed
  bool ok = tft.init();
  tft.setSpeed(cfg.screenMHz * 1000000u);
  tft.setRotation(ROTATION);
  tft.setTextWrap(false);
  if (!canvasReady) {
    canvas.setPsram(true);
    canvas.setColorDepth(16);
    canvasReady = canvas.createSprite(480, 320) != nullptr;
    canvas.setTextWrap(false);
  }
  return ok;
}
