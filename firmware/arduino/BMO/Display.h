#pragma once
// ILI9488 3.5" SPI screen (480 x 320 landscape) with the start-up timing and the anti-corruption
// measures proven in Robot_Face_Flat 1.5 (docs/TFT_TEST.md). Pins unchanged:
// SCK 12, MOSI 11, DC 2, CS 47, RESET 1. DMA stays off (proven).

#define ROTATION 3          // 3 = upright on this screen
#define START_WAIT_MS 150   // datasheet: 120 ms after RESET before Sleep Out
#define INIT_MHZ 1          // start-up always at the proven 1 MHz

class Panel_ILI9488_Timed : public lgfx::Panel_ILI9488 {
 public:
  // Every drawing window: finish the last transfer, pulse chip select (the chip restarts its
  // serial input, so a slipped bit cannot run on into the next block), re-send the orientation
  // and colour mode, then send the window twice (a clean second copy replaces a corrupted one).
  // Why the orientation each time: a byte garbled on the wires can reset the chip or change its
  // orientation. Every drawing after that came out turned sideways: a portrait copy stuck to the
  // landscape picture. With the orientation in front of every window, no drawing can come out
  // sideways (4 bytes, about 32 us at 1 MHz).
  void setWindow(uint_fast16_t xs, uint_fast16_t ys, uint_fast16_t xe, uint_fast16_t ye) override {
    _bus->wait();
    cs_control(true);
    delayMicroseconds(1);
    cs_control(false);
    // COLMOD + MADCTL with the same values as LovyanGFX's setRotation(), written directly so the
    // open transaction (and chip select) is never closed here.
    write_command(CMD_COLMOD);
    writeData(getColMod(_write_bits), 1);
    write_command(CMD_MADCTL);
    writeData(getMadCtl(_internal_rotation) | (_cfg.rgb_order ? MAD_RGB : MAD_BGR), 1);
    _bus->wait();  // a second pulse: a bit slipped in those 4 bytes cannot run on into the window
    cs_control(true);
    delayMicroseconds(1);
    cs_control(false);
    _xsxe = ~0u;
    _ysye = ~0u;
    lgfx::Panel_ILI9488::setWindow(xs, ys, xe, ye);
    _bus->wait();
    _xsxe = ~0u;
    _ysye = ~0u;
    lgfx::Panel_ILI9488::setWindow(xs, ys, xe, ye);
  }

 protected:
  // LovyanGFX runs list 0, 1, 2... List 0 waits, 1 is LovyanGFX's ILI9488 list, 2 wakes again.
  const uint8_t* getInitCommands(uint8_t listno) const override {
    static constexpr uint8_t waitFirst[] = {CMD_NOP, 0 + CMD_INIT_DELAY, START_WAIT_MS, 0xFF, 0xFF};
    static constexpr uint8_t wakeAgain[] = {CMD_SLPOUT, 0 + CMD_INIT_DELAY, 150,
                                            CMD_DISPON, 0 + CMD_INIT_DELAY, 50, 0xFF, 0xFF};
    switch (listno) {
      case 0: return waitFirst;
      case 1: return lgfx::Panel_ILI9488::getInitCommands(0);
      case 2: return wakeAgain;
      default: return nullptr;
    }
  }
};

class LGFX : public lgfx::LGFX_Device {
  Panel_ILI9488_Timed _panel;
  lgfx::Bus_SPI _bus;

 public:
  LGFX() {
    auto b = _bus.config();
    b.spi_host = SPI2_HOST;
    b.spi_mode = 0;
    b.freq_write = INIT_MHZ * 1000000;
    b.freq_read = INIT_MHZ * 1000000;
    b.spi_3wire = false;
    b.use_lock = true;
    b.dma_channel = 0;  // DMA off (proven)
    b.pin_sclk = 12;
    b.pin_mosi = 11;
    b.pin_miso = -1;
    b.pin_dc = 2;
    _bus.config(b);
    _panel.setBus(&_bus);
    auto c = _panel.config();
    c.pin_cs = 47;
    c.pin_rst = 1;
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
    _panel.config(c);
    setPanel(&_panel);
  }
  // New SPI clock for the next transfers (call outside startWrite/endWrite).
  void setSpeedMHz(int mhz) {
    auto b = _bus.config();
    b.freq_write = (uint32_t)mhz * 1000000u;
    b.freq_read = (uint32_t)mhz * 1000000u;
    _bus.config(b);
  }
};

static LGFX tft;
static bool screenReady = false;
// Pages draw through G: normally the screen; during the band repair, an off-screen copy.
static lgfx::LovyanGFX* G = &tft;
static LGFX_Sprite canvas(&tft);
static bool canvasReady = false;

// Colours. The face and the menus share the mint background, so changing page only repaints
// what changes (a full-screen fill takes ~3.7 s at 1 MHz). Games use the dark background.
static uint16_t MINT, INK, SOFTINK, PINK, WHITE, BG, SOFT, YELLOW, RED, BLUE, GAMEMINT;
static void palette() {
  MINT = tft.color565(110, 215, 167);
  INK = tft.color565(20, 36, 40);
  SOFTINK = tft.color565(52, 104, 88);
  PINK = tft.color565(244, 141, 158);
  WHITE = tft.color565(250, 248, 230);
  BG = tft.color565(24, 45, 58);
  SOFT = tft.color565(54, 80, 96);
  YELLOW = tft.color565(255, 205, 81);
  RED = tft.color565(239, 94, 107);
  BLUE = tft.color565(105, 170, 246);
  GAMEMINT = tft.color565(105, 225, 177);
}

static void label(int x, int y, const String& text, int size = 2, uint16_t color = 0) {
  G->setFont(&fonts::Font0);
  G->setTextSize(size);
  G->setTextColor(color ? color : WHITE);  // transparent background: only the letters are sent
  G->setCursor(x, y);
  G->print(text);
}

// A piece of text on a plain background that can be replaced cheaply: the old text is erased
// by drawing the same letters in the background colour, then the new text is drawn.
struct TextSlot {
  int16_t x = 0, y = 0;
  uint8_t size = 2;
  String shown;
  uint16_t color = 0;
  void place(int px, int py, int psize) { x = px; y = py; size = psize; }
  void erase(uint16_t bg) {
    if (shown.length()) label(x, y, shown, size, bg);
    shown = "";
  }
  void set(const String& text, uint16_t c, uint16_t bg) {
    if (text == shown && c == color) return;
    erase(bg);
    shown = text;
    color = c;
    if (shown.length()) label(x, y, shown, size, color);
  }
  void redraw() {
    if (shown.length()) label(x, y, shown, size, color);
  }
};

// Fills the whole screen one row per drawing window, instead of one 460 KB block. A byte
// garbled on the wires then spoils at most one row; the next window starts clean.
static void fillRows(uint16_t color) {
  tft.startWrite();
  for (int y = 0; y < 320; y++) tft.fillRect(0, y, 480, 1, color);
  tft.endWrite();
}

// Re-sends LovyanGFX 1.3.1's whole ILI9488 start-up list (plus Sleep Out and the colour mode)
// in case the screen lost its settings: a power dip or a corrupted byte can reset it or put it
// to sleep, which shows as a WHITE screen. If it was awake, nothing visible changes (~40 bytes
// and a 5 ms wait). Sent every 0.5 s (REASSERT_MS), so a white screen lasts at most ~0.5 s.
// The picture itself is then restored by the band repair (whole screen within 24 s).
#define REASSERT_MS 500
static uint32_t reassertMs = REASSERT_MS;  // KEEP <ms> changes it for a test (0 = off, not saved)
static void reassertPanel() {
  if (!screenReady) return;
  tft.startWrite();
  tft.writeCommand(0x11);  // Sleep Out (no effect when already awake)
  tft.endWrite();
  delay(5);                // datasheet: 5 ms before the next command
  static const uint8_t kSettings[] = {
      0xC0, 2, 0x17, 0x15,              // power control 1
      0xC1, 1, 0x41,                    // power control 2
      0xC5, 3, 0x00, 0x12, 0x80,        // VCOM
      0xB1, 1, 0xA0,                    // frame rate
      0xB4, 1, 0x02,                    // inversion control
      0xB6, 3, 0x02, 0x22, 0x3B,        // display function control
      0xB7, 1, 0xC6,                    // entry mode
      0xF7, 4, 0xA9, 0x51, 0x2C, 0x82,  // adjust control 3
      0x3A, 1, 0x66,                    // colour mode: 18 bit (the only SPI mode)
      0x13, 0,                          // normal display mode on
      0x38, 0,                          // idle mode off
      0x20, 0,                          // inversion off
      0x29, 0,                          // display on
  };
  tft.setRotation(ROTATION);  // orientation (MADCTL)
  tft.startWrite();
  for (size_t i = 0; i < sizeof(kSettings);) {
    tft.writeCommand(kSettings[i++]);
    for (uint8_t n = kSettings[i++]; n > 0; n--) tft.writeData(kSettings[i++]);
  }
  tft.endWrite();
}

// Start-up (also the SCREEN command): RESET, timed lists, then the chosen SPI clock.
static bool startScreen(int mhz, uint16_t baseColor) {
  tft.setSpeedMHz(INIT_MHZ);
  tft.setBaseColor(baseColor);  // the start-up clear paints this colour directly
  bool ok = tft.init();
  tft.setRotation(ROTATION);
  tft.setTextWrap(false);
  tft.setSpeedMHz(mhz);
  tft.startWrite();  // first transfer at the new clock
  tft.endWrite();
  if (!canvasReady) {  // 480 x 320 x 16 bit = 300 KB in PSRAM
    canvas.setPsram(true);
    canvas.setColorDepth(16);
    canvasReady = canvas.createSprite(480, 320) != nullptr;
    canvas.setTextWrap(false);
  }
  return ok;
}
