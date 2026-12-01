#include "hw_tft.h"

#include <Arduino.h>
#include <driver/gpio.h>
#include <string.h>

#include "ili9488_cmds.h"

namespace robot {

namespace {
// The D/C line is set just before each SPI transaction starts (0 = command, 1 = data).
void IRAM_ATTR preTransfer(spi_transaction_t* t) {
  int dc = (int)(intptr_t)t->user;
  gpio_set_level((gpio_num_t)(dc >> 1), dc & 1);
}
}  // namespace

bool Ili9488::attach(uint32_t hz) {
  if (dev_) {
    waitDone();
    spi_bus_remove_device(dev_);
    dev_ = nullptr;
  }
  spi_device_interface_config_t dc = {};
  dc.mode = 0;
  dc.clock_speed_hz = (int)hz;
  dc.spics_io_num = cfg_.cs;
  dc.queue_size = 4;
  dc.pre_cb = preTransfer;
  dc.flags = SPI_DEVICE_NO_DUMMY;  // write-only device: no read timing limits on the clock
  if (spi_bus_add_device(SPI2_HOST, &dc, &dev_) != ESP_OK) {
    dev_ = nullptr;
    return false;
  }
  actualHz_ = (uint32_t)spi_get_actual_clock(APB_CLK_FREQ, (int)hz, 128);
  return true;
}

bool Ili9488::begin(const TftConfig& cfg) {
  cfg_ = cfg;
  pinMode(cfg_.dc, OUTPUT);
  digitalWrite(cfg_.dc, HIGH);
  if (!busReady_) {
    spi_bus_config_t bus = {};
    bus.mosi_io_num = cfg_.mosi;
    bus.miso_io_num = -1;  // write-only panel
    bus.sclk_io_num = cfg_.sck;
    bus.quadwp_io_num = -1;
    bus.quadhd_io_num = -1;
    bus.max_transfer_sz = kMaxTransfer;
    if (spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK) return false;
    busReady_ = true;
  }
  if (!attach(cfg_.hz)) return false;
  // hardware reset
  if (cfg_.rst >= 0) {
    pinMode(cfg_.rst, OUTPUT);
    digitalWrite(cfg_.rst, HIGH);
    delay(5);
    digitalWrite(cfg_.rst, LOW);
    delay(20);
    digitalWrite(cfg_.rst, HIGH);
    delay(150);
  }
  for (int i = 0; i < tft::kInitCount; i++) {
    const tft::InitStep& s = tft::kInit[i];
    command(s.cmd, s.data, s.len);
    if (s.delayMs) delay(s.delayMs);
  }
  setRotation(cfg_.rotation);
  setInvert(cfg_.invert);
  return true;
}

void Ili9488::end() {
  if (dev_) {
    waitDone();
    spi_bus_remove_device(dev_);
    dev_ = nullptr;
  }
  if (busReady_) {
    spi_bus_free(SPI2_HOST);
    busReady_ = false;
  }
}

bool Ili9488::setSpeed(uint32_t hz) {
  if (!attach(hz)) return false;
  cfg_.hz = hz;
  return true;
}

void Ili9488::setRotation(uint8_t r) {
  cfg_.rotation = r & 3;
  uint8_t m = tft::madctl(cfg_.rotation, cfg_.bgr);
  command(tft::kMADCTL, &m, 1);
}

void Ili9488::setBgr(bool on) {
  cfg_.bgr = on;
  setRotation(cfg_.rotation);
}

void Ili9488::setInvert(bool on) {
  cfg_.invert = on;
  command(on ? tft::kINVON : tft::kINVOFF);
}

uint16_t Ili9488::width() const { return tft::width(cfg_.rotation); }
uint16_t Ili9488::height() const { return tft::height(cfg_.rotation); }

void Ili9488::waitDone() {
  if (!pending_ || !dev_) return;
  spi_transaction_t* done = nullptr;
  spi_device_get_trans_result(dev_, &done, portMAX_DELAY);
  pending_ = false;
}

// Commands and their parameters are short: sent with polling (no queue, no DMA setup cost).
void Ili9488::command(uint8_t c, const uint8_t* data, size_t n) {
  if (!dev_) return;
  waitDone();
  spi_transaction_t t = {};
  t.length = 8;
  t.tx_buffer = &c;
  t.user = (void*)(intptr_t)((cfg_.dc << 1) | 0);
  spi_device_polling_transmit(dev_, &t);
  if (n) {
    spi_transaction_t d = {};
    d.length = n * 8;
    if (n <= 4) {
      d.flags = SPI_TRANS_USE_TXDATA;
      memcpy(d.tx_data, data, n);
    } else {
      d.tx_buffer = data;
    }
    d.user = (void*)(intptr_t)((cfg_.dc << 1) | 1);
    spi_device_polling_transmit(dev_, &d);
  }
}

void Ili9488::window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
  uint8_t b[4];
  tft::rangeBytes(x0, x1, b);
  command(tft::kCASET, b, 4);
  tft::rangeBytes(y0, y1, b);
  command(tft::kPASET, b, 4);
  command(tft::kRAMWR);
}

bool Ili9488::pushRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const uint8_t* rgb) {
  size_t n = tft::pixelBytes(w, h);
  if (!dev_ || !w || !h || n > kMaxTransfer) return false;
  window(x, y, x + w - 1, y + h - 1);  // waits for the previous block first
  trans_ = spi_transaction_t{};
  trans_.length = n * 8;
  trans_.tx_buffer = rgb;
  trans_.user = (void*)(intptr_t)((cfg_.dc << 1) | 1);
  if (spi_device_queue_trans(dev_, &trans_, portMAX_DELAY) != ESP_OK) return false;
  pending_ = true;
  bytes_ += n;
  return true;
}

void Ili9488::fill(uint8_t r, uint8_t g, uint8_t b, uint8_t* scratch, size_t scratchBytes) {
  uint16_t w = width(), h = height();
  uint16_t rows = (uint16_t)(scratchBytes / ((size_t)w * 3));
  if (rows == 0) return;
  waitDone();
  for (size_t i = 0; i < (size_t)w * rows; i++) scratch[i * 3] = r, scratch[i * 3 + 1] = g, scratch[i * 3 + 2] = b;
  for (uint16_t y = 0; y < h; y += rows) {
    uint16_t k = (uint16_t)(y + rows > h ? h - y : rows);
    pushRect(0, y, w, k, scratch);  // same data every time: no double buffer needed
  }
  waitDone();
}

}  // namespace robot
