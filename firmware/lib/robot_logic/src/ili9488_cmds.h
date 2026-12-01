// ILI9488 command set for the 3.5" 480 x 320 SPI panel: power-on sequence, orientation and
// window addressing. Portable (no Arduino), unit-tested; hw_tft.cpp sends these over SPI.
//
// Over SPI the ILI9488 only takes 18-bit colour (COLMOD 0x66): three bytes per pixel, R, G, B,
// of which the top 6 bits are used. That is exactly the RGB888 frame the colour canvas draws, so
// pixels go to the panel with no conversion.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace tft {

constexpr uint8_t kCASET = 0x2A, kPASET = 0x2B, kRAMWR = 0x2C, kMADCTL = 0x36, kINVOFF = 0x20, kINVON = 0x21;
constexpr uint8_t kSLPOUT = 0x11, kDISPON = 0x29, kSWRESET = 0x01, kCOLMOD = 0x3A;
constexpr uint8_t kMadMY = 0x80, kMadMX = 0x40, kMadMV = 0x20, kMadBGR = 0x08;
constexpr uint16_t kNativeW = 320, kNativeH = 480;  // the panel's own (portrait) size

struct InitStep {
  uint8_t cmd;
  uint8_t len;
  uint8_t data[15];
  uint16_t delayMs;  // wait after the command
};
extern const InitStep kInit[];
extern const int kInitCount;

// Rotation 0 / 2 = portrait (320 x 480), 1 / 3 = landscape (480 x 320, 3 = turned 180 degrees).
uint8_t madctl(int rotation, bool bgr);
inline uint16_t width(int rotation) { return (rotation & 1) ? kNativeH : kNativeW; }
inline uint16_t height(int rotation) { return (rotation & 1) ? kNativeW : kNativeH; }
// The 4 data bytes of CASET / PASET for the inclusive range [a, b].
void rangeBytes(uint16_t a, uint16_t b, uint8_t out[4]);
// Bytes of pixel data for a w x h window (3 per pixel).
inline size_t pixelBytes(uint16_t w, uint16_t h) { return (size_t)w * h * 3; }

}  // namespace tft
