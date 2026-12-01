// Colour canvas: anti-aliased shapes have the right area, clipping is exact, text is measured
// consistently, and drawing a screen in strips gives exactly the pixels of a full-screen draw.
#include <math.h>
#include <string.h>
#include <unity.h>

#include <initializer_list>

#include "chess.h"
#include "gfx_assets.h"
#include "gfx_canvas.h"
#include "ili9488_cmds.h"
#include "ui_games.h"
#include "ui_pad.h"

using namespace gfx;

void setUp() {}
void tearDown() {}

static uint8_t g_full[ui::kW * ui::kH * 3];
static uint8_t g_band[ui::kW * 40 * 3];

static double coverage(const uint8_t* buf, int w, int h) {  // sum of the red channel / 255
  double s = 0;
  for (int i = 0; i < w * h; i++) s += buf[i * 3] / 255.0;
  return s;
}

void test_circle_area_matches_pi_r_squared() {
  static uint8_t buf[100 * 100 * 3];
  Canvas c(buf, 100, 100);
  for (float r : {5.0f, 12.5f, 30.0f, 44.3f}) {
    c.clear(Color{0, 0, 0});
    c.fillCircle(50.3f, 49.7f, r, Color{255, 255, 255});
    double want = M_PI * r * r;
    TEST_ASSERT_FLOAT_WITHIN(want * 0.01 + 1.0, want, coverage(buf, 100, 100));
  }
}

void test_rect_on_whole_pixels_is_crisp_and_fractional_is_exact() {
  static uint8_t buf[20 * 20 * 3];
  Canvas c(buf, 20, 20);
  c.clear(Color{0, 0, 0});
  c.fillRect(2, 3, 5, 4, Color{255, 0, 0});
  for (int y = 0; y < 20; y++)
    for (int x = 0; x < 20; x++) {
      bool in = x >= 2 && x < 7 && y >= 3 && y < 7;
      TEST_ASSERT_EQUAL_UINT8(in ? 255 : 0, c.get(x, y).r);
    }
  c.clear(Color{0, 0, 0});
  c.fillRect(2.5f, 2.25f, 3.0f, 2.5f, Color{255, 0, 0});
  TEST_ASSERT_FLOAT_WITHIN(0.05, 7.5, coverage(buf, 20, 20));
}

void test_blend_is_exact_at_both_ends_and_clipped() {
  static uint8_t buf[4 * 4 * 3];
  Canvas c(buf, 4, 4);
  c.clear(Color{10, 20, 30});
  c.blend(1, 1, Color{200, 100, 50}, 0);
  TEST_ASSERT_EQUAL_UINT8(10, c.get(1, 1).r);
  c.blend(1, 1, Color{200, 100, 50}, 255);
  TEST_ASSERT_EQUAL_UINT8(200, c.get(1, 1).r);
  c.blend(-1, 2, Color{255, 255, 255}, 255);  // outside: ignored, no crash
  c.blend(4, 0, Color{255, 255, 255}, 255);
  c.setClip(Rect{0, 0, 2, 2});
  c.fillRect(0, 0, 4, 4, Color{0, 0, 0});
  TEST_ASSERT_EQUAL_UINT8(0, c.get(1, 1).r);
  TEST_ASSERT_EQUAL_UINT8(10, c.get(3, 3).r);  // outside the clip: untouched
}

void test_text_width_matches_drawn_advance() {
  int w = Canvas::textWidth(kFontBody, "Hello BMO");
  TEST_ASSERT_GREATER_THAN(60, w);
  TEST_ASSERT_LESS_THAN(140, w);
  Canvas c(g_full, ui::kW, ui::kH);
  TEST_ASSERT_EQUAL(w, c.text(kFontBody, 10, 40, "Hello BMO", Color{255, 255, 255}));
  TEST_ASSERT_EQUAL(0, Canvas::textWidth(kFontBody, ""));
  // invalid UTF-8 and characters the font lacks are skipped safely
  TEST_ASSERT_EQUAL(Canvas::textWidth(kFontBody, "AB"), Canvas::textWidth(kFontBody, "A\xff\xfe" "B"));
}

// Draws the same screen into the full buffer and into 40-row strips: every byte must match.
template <typename Draw>
static void assertStripsMatchFull(Draw draw, const char* what) {
  Canvas full(g_full, ui::kW, ui::kH);
  draw(full);
  for (int y0 = 0; y0 < ui::kH; y0 += 40) {
    Canvas band(g_band, ui::kW, ui::kH, Rect{0, y0, ui::kW, 40});
    draw(band);
    TEST_ASSERT_EQUAL_MEMORY_MESSAGE(g_full + (size_t)y0 * ui::kW * 3, g_band, (size_t)ui::kW * 40 * 3, what);
  }
}

void test_strip_rendering_equals_full_screen_for_every_screen() {
  static games::Xo xo;
  xo.reset();
  xo.play(0), xo.play(4), xo.play(1), xo.play(8), xo.play(2);
  static games::chess::ChessGame cg;
  cg.newGame();
  cg.play(games::chess::squareOf(4, 1), games::chess::squareOf(4, 3));
  static games::Snake sn;
  sn.reset(14, 14, 3);
  static games::Pong pg;
  pg.reset(true);
  ui::PlayerInfo who;
  ui::ChessUi cu;
  cu.selected = games::chess::squareOf(6, 0);
  cu.cursor = games::chess::squareOf(5, 2);
  ui::PadView pv;
  pv.connected[0] = true;
  pv.state.buttons = robot::kPadA | robot::kPadUp;
  pv.state.lx = 0.4f;
  assertStripsMatchFull([&](Canvas& c) { ui::drawXo(c, xo, who); }, "xo");
  assertStripsMatchFull([&](Canvas& c) { ui::drawChess(c, cg, cu, who); }, "chess");
  assertStripsMatchFull([&](Canvas& c) { ui::drawSnake(c, sn); }, "snake");
  assertStripsMatchFull([&](Canvas& c) { ui::drawPong(c, pg, who); }, "pong");
  assertStripsMatchFull([&](Canvas& c) { ui::drawPadScreen(c, pv); }, "controller");
  assertStripsMatchFull([&](Canvas& c) { ui::drawGameMenu(c, ui::kGames, ui::kGameCount, 0); }, "menu");
}

void test_ili9488_orientation_window_and_init_sequence() {
  TEST_ASSERT_EQUAL(480, tft::width(1));
  TEST_ASSERT_EQUAL(320, tft::height(1));
  TEST_ASSERT_EQUAL(320, tft::width(0));
  TEST_ASSERT_EQUAL_HEX8(0x28, tft::madctl(1, true));   // landscape: row/column exchange + BGR
  TEST_ASSERT_EQUAL_HEX8(0xE8, tft::madctl(3, true));   // landscape turned 180 degrees
  TEST_ASSERT_EQUAL_HEX8(0x20, tft::madctl(1, false));  // RGB panels
  uint8_t b[4];
  tft::rangeBytes(0, 479, b);
  TEST_ASSERT_EQUAL_HEX8(0x00, b[0]);
  TEST_ASSERT_EQUAL_HEX8(0x00, b[1]);
  TEST_ASSERT_EQUAL_HEX8(0x01, b[2]);
  TEST_ASSERT_EQUAL_HEX8(0xDF, b[3]);
  TEST_ASSERT_EQUAL(480u * 20 * 3, tft::pixelBytes(480, 20));
  bool colmod18 = false, sleepOut = false, displayOn = false;
  for (int i = 0; i < tft::kInitCount; i++) {
    const tft::InitStep& s = tft::kInit[i];
    TEST_ASSERT_TRUE(s.len <= sizeof(s.data));
    if (s.cmd == tft::kCOLMOD) colmod18 = s.len == 1 && s.data[0] == 0x66;  // 18-bit: the SPI format
    if (s.cmd == tft::kSLPOUT) sleepOut = s.delayMs >= 120;                 // datasheet: wait 120 ms
    if (s.cmd == tft::kDISPON) displayOn = i == tft::kInitCount - 1;        // display on comes last
  }
  TEST_ASSERT_TRUE(colmod18 && sleepOut && displayOn);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_circle_area_matches_pi_r_squared);
  RUN_TEST(test_rect_on_whole_pixels_is_crisp_and_fractional_is_exact);
  RUN_TEST(test_blend_is_exact_at_both_ends_and_clipped);
  RUN_TEST(test_text_width_matches_drawn_advance);
  RUN_TEST(test_strip_rendering_equals_full_screen_for_every_screen);
  RUN_TEST(test_ili9488_orientation_window_and_init_sequence);
  return UNITY_END();
}
