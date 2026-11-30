#include "ui_theme.h"

#include <string.h>

namespace ui {

using namespace gfx;

void background(Canvas& c) {
  c.verticalGradient(pal::bgTop, pal::bgBottom);
  // Two very soft lights give the screen depth (BMO's teal glow).
  c.glow(70, 20, 260, pal::teal, 26);
  c.glow(440, 330, 240, pal::skyDeep, 18);
}

void card(Canvas& c, float x, float y, float w, float h, float r, Color top, Color bottom) {
  c.shadow(x, y + 4, w, h, r, 10, pal::shadow, 150);
  c.gradientRoundRect(x, y, w, h, r, top, bottom);
  c.strokeRoundRect(x, y, w, h, r, 1.2f, lighten(top, 0.18f), 90);
}

void header(Canvas& c, const char* title, const char* subtitle) {
  c.text(kFontTitle, 20, 36, title, pal::text);
  if (subtitle) {
    float x = 20 + Canvas::textWidth(kFontTitle, title) + 12;
    c.text(kFontSmall, x, 35, subtitle, pal::dim);
  }
}

float pill(Canvas& c, float x, float y, const char* label, Color fill, Color fg, const Font& f) {
  float w = Canvas::textWidth(f, label) + 20, h = f.ascent + 10;
  c.fillRoundRect(x, y, w, h, h / 2, fill);
  c.text(f, x + w / 2, y + h / 2 + f.ascent * 0.36f, label, fg, Align::Center);
  return w;
}

Color buttonColor(char b) {
  switch (b) {
    case 'A': return pal::padA;
    case 'B': return pal::padB;
    case 'X': return pal::padX;
    case 'Y': return pal::padY;
    default: return rgb(0x6B7C80);
  }
}

float hint(Canvas& c, float x, float baseline, char button, const char* label) {
  float cy = baseline - 5, r = 10;
  c.gradientCircle(x + r, cy, r, lighten(buttonColor(button), 0.15f), darken(buttonColor(button), 0.15f));
  char s[2] = {button, 0};
  c.text(kFontSmall, x + r, cy + 5.5f, s, rgb(0xFFFFFF), Align::Center);
  float tx = x + 2 * r + 7;
  c.text(kFontSmall, tx, baseline, label, pal::dim);
  return tx + Canvas::textWidth(kFontSmall, label) + 16;
}

}  // namespace ui
