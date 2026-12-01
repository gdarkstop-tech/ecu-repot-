// ILI9488 3.5" 480 x 320 SPI display driver (ESP-IDF spi_master + DMA, write-only, no MISO).
//
// Pixels are sent as 3 bytes each (R, G, B; the panel's 18-bit SPI format), straight from the
// colour canvas. The screen is drawn in horizontal bands: while the DMA sends one band, the CPU
// draws the next one into a second buffer (pushBand + double buffering in the caller).
#pragma once
#include <driver/spi_master.h>
#include <stddef.h>
#include <stdint.h>

namespace robot {

struct TftConfig {
  int cs = -1, dc = -1, rst = -1, mosi = -1, sck = -1;
  uint32_t hz = 20000000;  // conservative start; tft_diag benchmarks faster clocks
  uint8_t rotation = 1;    // 1 = landscape 480 x 320, 3 = landscape turned 180 degrees
  bool bgr = true;         // most ILI9488 modules have BGR colour order
  bool invert = false;     // some panels need colour inversion
};

class Ili9488 {
 public:
  static constexpr size_t kMaxTransfer = 64 * 1024;

  bool begin(const TftConfig& cfg);
  void end();  // releases the device and the SPI bus (pins become free GPIOs again)
  bool setSpeed(uint32_t hz);  // re-attaches the device at the new clock
  uint32_t speed() const { return actualHz_; }
  void setRotation(uint8_t r);
  void setBgr(bool on);
  void setInvert(bool on);
  const TftConfig& config() const { return cfg_; }
  uint16_t width() const;
  uint16_t height() const;
  bool ready() const { return dev_ != nullptr; }

  // Queues a w x h block of RGB888 pixels at (x, y). `rgb` must be DMA-capable (internal RAM) and
  // stay untouched until waitDone(). Returns immediately (DMA runs in the background).
  bool pushRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const uint8_t* rgb);
  void waitDone();
  // Fills the screen with one colour (uses `scratch`, a DMA buffer of scratchBytes).
  void fill(uint8_t r, uint8_t g, uint8_t b, uint8_t* scratch, size_t scratchBytes);

  uint64_t bytesSent() const { return bytes_; }

 private:
  void command(uint8_t c, const uint8_t* data = nullptr, size_t n = 0);
  void window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);
  bool attach(uint32_t hz);

  TftConfig cfg_;
  spi_device_handle_t dev_ = nullptr;
  bool pending_ = false;
  spi_transaction_t trans_ = {};
  uint32_t actualHz_ = 0;
  uint64_t bytes_ = 0;
  bool busReady_ = false;
};

}  // namespace robot
