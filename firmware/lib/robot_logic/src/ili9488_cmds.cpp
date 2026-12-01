#include "ili9488_cmds.h"

namespace tft {

// The widely used ILI9488 power-on sequence (same values as the panel vendors' reference code and
// the TFT_eSPI / LovyanGFX drivers).
const InitStep kInit[] = {
    {kSWRESET, 0, {0}, 150},
    {0xE0, 15, {0x00, 0x03, 0x09, 0x08, 0x16, 0x0A, 0x3F, 0x78, 0x4C, 0x09, 0x0A, 0x08, 0x16, 0x1A, 0x0F}, 0},  // +gamma
    {0xE1, 15, {0x00, 0x16, 0x19, 0x03, 0x0F, 0x05, 0x32, 0x45, 0x46, 0x04, 0x0E, 0x0D, 0x35, 0x37, 0x0F}, 0},  // -gamma
    {0xC0, 2, {0x17, 0x15}, 0},              // power control 1
    {0xC1, 1, {0x41}, 0},                    // power control 2
    {0xC5, 3, {0x00, 0x12, 0x80}, 0},        // VCOM
    {kCOLMOD, 1, {0x66}, 0},                 // 18-bit colour: the only depth the SPI interface takes
    {0xB0, 1, {0x00}, 0},                    // interface mode
    {0xB1, 1, {0xA0}, 0},                    // frame rate ~60 Hz
    {0xB4, 1, {0x02}, 0},                    // 2-dot inversion
    {0xB6, 3, {0x02, 0x02, 0x3B}, 0},        // display function control
    {0xB7, 1, {0xC6}, 0},                    // entry mode
    {0xF7, 4, {0xA9, 0x51, 0x2C, 0x82}, 0},  // adjust control 3
    {kSLPOUT, 0, {0}, 120},                  // sleep out
    {kDISPON, 0, {0}, 25},                   // display on
};
const int kInitCount = sizeof(kInit) / sizeof(kInit[0]);

uint8_t madctl(int rotation, bool bgr) {
  uint8_t m;
  switch (rotation & 3) {
    case 0: m = kMadMX; break;                    // portrait
    case 1: m = kMadMV; break;                    // landscape
    case 2: m = kMadMY; break;                    // portrait, upside down
    default: m = kMadMX | kMadMY | kMadMV; break;  // landscape, upside down
  }
  return bgr ? (uint8_t)(m | kMadBGR) : m;
}

void rangeBytes(uint16_t a, uint16_t b, uint8_t out[4]) {
  out[0] = (uint8_t)(a >> 8);
  out[1] = (uint8_t)a;
  out[2] = (uint8_t)(b >> 8);
  out[3] = (uint8_t)b;
}

}  // namespace tft
