// Renders BMO's arcade on the 1.3" OLED (128 x 64) with the firmware's own drawing code
// (arcade_oled.cpp + the real U8g2 library), driven by scripted controller input:
//   make arcade-oled   -> docs/media/oled_arcade.png (sheet) + docs/media/oled_arcade.gif (session)
#include <stdio.h>
#include <string.h>

#include <string>

#include "arcade.h"
#include "arcade_oled.h"

using namespace games;

static uint8_t nullByteCb(u8x8_t*, uint8_t, uint8_t, void*) { return 1; }
static uint8_t nullGpioCb(u8x8_t*, uint8_t, uint8_t, void*) { return 1; }

static u8g2_t g_u8g2;
static Arcade g_arc;
static std::string g_dir;
static FILE* g_session = nullptr;

static void frameBytes(uint8_t out[64 * 16]) {
  const uint8_t* buf = u8g2_GetBufferPtr(&g_u8g2);
  memset(out, 0, 64 * 16);
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 128; x++)
      if ((buf[(y >> 3) * 128 + x] >> (y & 7)) & 1) out[y * 16 + (x >> 3)] |= (uint8_t)(0x80 >> (x & 7));
}

static void shot(const char* name) {
  robot::drawArcadeOled(&g_u8g2, g_arc);
  uint8_t f[64 * 16];
  frameBytes(f);
  FILE* fp = fopen((g_dir + "/" + name + ".frames").c_str(), "wb");
  if (fp) fwrite(f, 1, sizeof(f), fp), fclose(fp);
}

static PadIn pad(uint32_t pressed, uint32_t held = 0) {
  PadIn p;
  p.connected = true;
  p.pressed = pressed;
  p.held = pressed | held;
  return p;
}

// Runs `frames` frames of 40 ms; the button is pressed on the first one. Records the session.
static void run(uint32_t btn, int frames, uint32_t held = 0) {
  for (int i = 0; i < frames; i++) {
    g_arc.update(40, pad(i == 0 ? btn : 0, held), PadIn());
    if (g_session) {
      robot::drawArcadeOled(&g_u8g2, g_arc);
      uint8_t f[64 * 16];
      frameBytes(f);
      fwrite(f, 1, sizeof(f), g_session);
    }
  }
}

int main(int argc, char** argv) {
  g_dir = argc > 1 ? argv[1] : ".";
  u8g2_Setup_sh1106_i2c_128x64_noname_f(&g_u8g2, U8G2_R0, nullByteCb, nullGpioCb);
  u8g2_InitDisplay(&g_u8g2);

  g_arc.begin(3);
  shot("a1_menu_page1");
  run(kBtnX, 1);
  run(kBtnRight, 1);
  shot("a2_menu_page2");
  run(kBtnX, 1);
  run(kBtnY, 1);
  shot("a3_stats");
  run(kBtnB, 1);
  // XO against BMO
  g_arc.begin(3);
  run(kBtnRight, 1), run(kBtnA, 1);
  shot("a4_setup_xo");
  run(kBtnA, 1);
  run(kBtnA, 2), run(0, 20);       // centre, BMO answers
  run(kBtnRight, 1), run(kBtnA, 2), run(0, 20);
  shot("a5_xo");
  // chess: 1. e4 and BMO's answer, then pick the g1 knight
  g_arc.begin(3);
  run(kBtnA, 1), run(kBtnA, 1);
  run(kBtnA, 1), run(kBtnUp, 1), run(kBtnUp, 1), run(kBtnA, 1), run(0, 20);
  run(kBtnDown, 1), run(kBtnDown, 1), run(kBtnRight, 1), run(kBtnRight, 1), run(kBtnA, 1);
  shot("a6_chess");
  // 4 in a row against BMO
  g_arc.begin(3);
  for (int i = 0; i < 3; i++) run(kBtnRight, 1);
  run(kBtnA, 1), run(kBtnA, 1);
  for (int i = 0; i < 3; i++) run(kBtnA, 1), run(0, 20);
  shot("a7_four");
  // memory: flip two cards
  g_arc.begin(3);
  run(kBtnX, 1), run(kBtnRight, 1), run(kBtnRight, 1), run(kBtnA, 1), run(kBtnA, 1);
  run(kBtnA, 1), run(kBtnRight, 1), run(kBtnA, 1);
  shot("a8_memory");
  // ping pong
  g_arc.begin(3);
  run(kBtnDown, 1), run(kBtnA, 1), run(kBtnA, 1), run(kBtnA, 1), run(0, 30);
  shot("a9_pong");

  // recorded session: menu -> Snake -> play -> pause
  g_session = fopen((g_dir + "/session.frames").c_str(), "wb");
  g_arc.begin(9);
  run(0, 6);
  run(kBtnRight, 6), run(kBtnRight, 6);
  run(kBtnA, 8), run(kBtnA, 4);
  const uint32_t steer[] = {kBtnDown, kBtnRight, kBtnUp, kBtnRight, kBtnDown, kBtnLeft};
  for (uint32_t s : steer) run(s, 7);
  run(kBtnMenu, 10);
  shot("a10_snake_pause");
  fclose(g_session);
  return 0;
}
