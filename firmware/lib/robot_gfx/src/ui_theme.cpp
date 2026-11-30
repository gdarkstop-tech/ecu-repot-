#include "ui_theme.h"

#include <math.h>
#include <string.h>

#include <initializer_list>

#include "chess.h"

namespace ui {

using namespace gfx;

void background(Canvas& c) {
  c.verticalGradient(pal::bgTop, pal::bgBottom);
  c.glow(60, 30, 280, pal::neon, 26);
  c.glow(450, 320, 260, pal::purple, 20);
  // a few faint "pixel" squares in the corners (BMO's video-game world)
  const float sq[][3] = {{6, 60, 9}, {15, 69, 6}, {6, 78, 6}, {465, 66, 9}, {456, 75, 6}, {8, 262, 8}, {464, 250, 7}};
  for (const auto& s : sq) c.fillRect(s[0], s[1], s[2], s[2], pal::neon, 46);
}

void topBar(Canvas& c, const char* game, Color accent) {
  c.fillRect(0, 0, kW, 40, rgb(0x0A1834), 235);
  c.fillRect(0, 39, kW, 1, pal::edge, 150);
  bmoFace(c, 10, 8, 30, 24, true);
  c.text(kFontPlay, 48, 27, "BMO Games", pal::cyan);
  float x0 = 48 + Canvas::textWidth(kFontPlay, "BMO Games") + 16;
  float w = 34 + Canvas::textWidth(kFontPlay, game) + 16;
  c.setClip(Rect{0, 0, kW, 39});
  c.fillRoundRect(x0, 4, w, 44, 12, rgb(0x16335F));
  c.strokeRoundRect(x0, 4, w, 44, 12, 1.5f, pal::edge, 200);
  c.clearClip();
  gamepadIcon(c, x0 + 19, 22, 22, rgb(0xE6F2FF), pal::ink);
  c.text(kFontPlay, x0 + 34, 28, game, pal::text);
  c.glow(x0 + w / 2, 37, w * 0.5f, accent, 70);
  c.fillRoundRect(x0 + 12, 35, w - 24, 4, 2, accent);
}

void header(Canvas& c, const char* title, const char* subtitle) {
  c.text(kFontPlayMid, 20, 34, title, pal::text);
  if (subtitle) {
    float x = 20 + Canvas::textWidth(kFontPlayMid, title) + 12;
    c.text(kFontSmall, x, 33, subtitle, pal::dim);
  }
}

void card(Canvas& c, float x, float y, float w, float h, float r, Color top, Color bottom) {
  c.shadow(x, y + 4, w, h, r, 10, pal::shadow, 160);
  c.gradientRoundRect(x, y, w, h, r, top, bottom);
  c.strokeRoundRect(x, y, w, h, r, 1.5f, lighten(top, 0.25f), 120);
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
  if (button == 'D') {
    dpadIcon(c, x + r, cy, 20, pal::cyan);
  } else if (button == 'M') {
    menuIcon(c, x + r, cy, 18, pal::cyan);
  } else {
    c.gradientCircle(x + r, cy, r, lighten(buttonColor(button), 0.15f), darken(buttonColor(button), 0.15f));
    char s[2] = {button, 0};
    c.text(kFontSmall, x + r, cy + 5.5f, s, rgb(0xFFFFFF), Align::Center);
  }
  float tx = x + 2 * r + 7;
  c.text(kFontSmall, tx, baseline, label, pal::dim);
  return tx + Canvas::textWidth(kFontSmall, label) + 16;
}

void hintBar(Canvas& c, const Hint* hints, int n) {
  const float y = 288, h = 28, x0 = 10, w = kW - 20;
  c.fillRoundRect(x0, y, w, h, h / 2, rgb(0x0A1834), 235);
  c.strokeRoundRect(x0, y, w, h, h / 2, 1.5f, pal::neon, 150);
  float widths[8], total = 0;
  for (int i = 0; i < n && i < 8; i++) total += widths[i] = 27 + Canvas::textWidth(kFontSmall, hints[i].label);
  float gap = n > 1 ? (w - 40 - total) / (n - 1) : 0;
  if (gap > 60) gap = 60;
  float x = x0 + (w - total - gap * (n - 1)) / 2;
  for (int i = 0; i < n && i < 8; i++) {
    hint(c, x, y + 19, hints[i].button, hints[i].label);
    x += widths[i] + gap;
    if (i + 1 < n) c.fillRect(x - gap / 2, y + 7, 1.5f, h - 14, pal::edge, 200);
  }
}

void button(Canvas& c, float x, float y, float w, float h, const char* label, Color col, bool filled, bool selected,
            const Font& f) {
  if (selected) c.shadow(x, y, w, h, h / 2.6f, 12, col, 140);
  if (filled) {
    c.gradientRoundRect(x, y, w, h, h / 2.6f, lighten(col, 0.2f), darken(col, 0.12f));
  } else {
    c.fillRoundRect(x, y, w, h, h / 2.6f, rgb(0x0E2146), 230);
  }
  c.strokeRoundRect(x, y, w, h, h / 2.6f, selected ? 3.0f : 2.0f, selected ? rgb(0xFFFFFF) : lighten(col, 0.15f),
                    selected ? 230 : 200);
  c.text(f, x + 46, y + h / 2 + f.ascent * 0.36f, label, filled ? pal::ink : pal::text);
}

const Font& fit(const char* s, float maxW, const Font& big, const Font& small) {
  return Canvas::textWidth(big, s) <= maxW ? big : small;
}

// ------------------------------------------------------------------ icons
void bmoFace(Canvas& c, float x, float y, float w, float h, bool happy) {
  c.fillRoundRect(x, y, w, h, h * 0.26f, pal::bmoScreen);
  c.strokeRoundRect(x, y, w, h, h * 0.26f, h * 0.07f, rgb(0x1E6E66));
  Color ink = rgb(0x123B36);
  float ey = y + h * 0.42f, r = h * 0.085f;
  if (happy) {  // ^ ^ eyes
    c.arc(x + w * 0.32f, ey + r, r * 1.5f, r * 0.9f, 3.5f, 5.9f, ink);
    c.arc(x + w * 0.68f, ey + r, r * 1.5f, r * 0.9f, 3.5f, 5.9f, ink);
  } else {
    c.fillCircle(x + w * 0.32f, ey, r, ink);
    c.fillCircle(x + w * 0.68f, ey, r, ink);
  }
  c.arc(x + w * 0.5f, y + h * 0.5f, w * 0.17f, h * 0.07f, 0.45f, 2.7f, ink);
}

void bmoMascot(Canvas& c, float x, float y, float k) {
  // legs and the waving arm behind the body
  Color body = pal::bmo, deep = rgb(0x3BA593), ink = rgb(0x123B36);
  c.line(x + 34 * k, y + 136 * k, x + 30 * k, y + 156 * k, 8 * k, deep);
  c.line(x + 66 * k, y + 136 * k, x + 70 * k, y + 156 * k, 8 * k, deep);
  c.line(x + 92 * k, y + 74 * k, x + 112 * k, y + 46 * k, 9 * k, deep);
  c.fillCircle(x + 113 * k, y + 43 * k, 8 * k, body);
  c.line(x + 8 * k, y + 88 * k, x - 2 * k, y + 110 * k, 9 * k, deep);
  c.shadow(x + 4 * k, y + 30 * k, 92 * k, 110 * k, 16 * k, 10, pal::shadow, 150);
  c.gradientRoundRect(x + 4 * k, y + 30 * k, 92 * k, 110 * k, 16 * k, lighten(body, 0.12f), deep);
  // the screen with a happy face
  c.fillRoundRect(x + 14 * k, y + 40 * k, 72 * k, 52 * k, 10 * k, rgb(0x1E6E66));
  c.fillRoundRect(x + 17 * k, y + 43 * k, 66 * k, 46 * k, 8 * k, pal::bmoScreen);
  c.arc(x + 36 * k, y + 64 * k, 6 * k, 3 * k, 3.5f, 5.9f, ink);
  c.arc(x + 64 * k, y + 64 * k, 6 * k, 3 * k, 3.5f, 5.9f, ink);
  c.fillCircle(x + 50 * k, y + 72 * k, 7 * k, rgb(0x1E4D44));
  c.fillRect(x + 42 * k, y + 64 * k, 16 * k, 8 * k, pal::bmoScreen);  // flat top of the open mouth
  c.fillCircle(x + 27 * k, y + 74 * k, 4 * k, rgb(0xF59AB0), 160);  // cheeks
  c.fillCircle(x + 73 * k, y + 74 * k, 4 * k, rgb(0xF59AB0), 160);
  // controls: slot, d-pad, buttons
  c.fillRoundRect(x + 18 * k, y + 99 * k, 40 * k, 5 * k, 2.5f * k, rgb(0x2A7F72));
  c.fillRect(x + 22 * k, y + 116 * k, 22 * k, 7 * k, pal::yellow);
  c.fillRect(x + 29.5f * k, y + 108.5f * k, 7 * k, 22 * k, pal::yellow);
  c.fillCircle(x + 76 * k, y + 124 * k, 8 * k, pal::red);
  c.fillCircle(x + 84 * k, y + 106 * k, 4.5f * k, pal::green);
  c.fillTriangle(x + 64 * k, y + 112 * k, x + 72 * k, y + 112 * k, x + 68 * k, y + 105 * k, rgb(0x3D7BFF));
}

void personIcon(Canvas& c, float cx, float cy, float s, Color col) {
  c.fillCircle(cx, cy - s * 0.17f, s * 0.2f, col);
  c.fillRoundRect(cx - s * 0.33f, cy + s * 0.08f, s * 0.66f, s * 0.32f, s * 0.16f, col);
}

void trophy(Canvas& c, float cx, float cy, float s) {
  Color g = pal::gold, d = rgb(0xD99A1E);
  c.strokeCircle(cx - s * 0.33f, cy - s * 0.18f, s * 0.13f, s * 0.07f, d);
  c.strokeCircle(cx + s * 0.33f, cy - s * 0.18f, s * 0.13f, s * 0.07f, d);
  c.gradientRoundRect(cx - s * 0.3f, cy - s * 0.42f, s * 0.6f, s * 0.48f, s * 0.22f, lighten(g, 0.3f), g);
  c.fillRect(cx - s * 0.06f, cy + s * 0.04f, s * 0.12f, s * 0.18f, d);
  c.fillRoundRect(cx - s * 0.24f, cy + s * 0.2f, s * 0.48f, s * 0.14f, s * 0.04f, g);
}

void crown(Canvas& c, float cx, float cy, float s, Color col) {
  float b = cy + s * 0.25f, t = cy - s * 0.3f;
  c.fillTriangle(cx - s * 0.45f, b, cx - s * 0.45f, t, cx - s * 0.1f, b, col);
  c.fillTriangle(cx - s * 0.25f, b, cx, t - s * 0.08f, cx + s * 0.25f, b, col);
  c.fillTriangle(cx + s * 0.45f, b, cx + s * 0.45f, t, cx + s * 0.1f, b, col);
  c.fillRoundRect(cx - s * 0.45f, cy, s * 0.9f, s * 0.3f, s * 0.05f, col);
  for (float dx : {-0.45f, 0.0f, 0.45f}) c.fillCircle(cx + s * dx, t - (dx == 0 ? s * 0.08f : 0), s * 0.08f, lighten(col, 0.3f));
}

void dpadIcon(Canvas& c, float cx, float cy, float s, Color col) {
  float a = s * 0.3f;
  c.strokeRoundRect(cx - a / 2, cy - s / 2, a, s, a * 0.35f, 1.6f, col);
  c.strokeRoundRect(cx - s / 2, cy - a / 2, s, a, a * 0.35f, 1.6f, col);
  c.fillRect(cx - a / 2 + 1.2f, cy - a / 2 + 1.2f, a - 2.4f, a - 2.4f, rgb(0x0A1834));
}

void menuIcon(Canvas& c, float cx, float cy, float s, Color col) {
  for (int k = -1; k <= 1; k++) c.line(cx - s * 0.4f, cy + k * s * 0.3f, cx + s * 0.4f, cy + k * s * 0.3f, s * 0.14f, col);
}

void pauseIcon(Canvas& c, float cx, float cy, float s, Color col) {
  c.fillRoundRect(cx - s * 0.36f, cy - s * 0.45f, s * 0.24f, s * 0.9f, s * 0.08f, col);
  c.fillRoundRect(cx + s * 0.12f, cy - s * 0.45f, s * 0.24f, s * 0.9f, s * 0.08f, col);
}

void checkBadge(Canvas& c, float cx, float cy, float r) {
  c.fillCircle(cx, cy, r + 2, rgb(0x0A1834));
  c.gradientCircle(cx, cy, r, rgb(0x6BE87F), rgb(0x23B04A));
  c.line(cx - r * 0.45f, cy + r * 0.02f, cx - r * 0.1f, cy + r * 0.38f, r * 0.24f, rgb(0xFFFFFF));
  c.line(cx - r * 0.1f, cy + r * 0.38f, cx + r * 0.48f, cy - r * 0.32f, r * 0.24f, rgb(0xFFFFFF));
}

void clockIcon(Canvas& c, float cx, float cy, float s, Color col) {
  c.strokeCircle(cx, cy, s * 0.4f, s * 0.11f, col);
  c.line(cx, cy, cx, cy - s * 0.22f, s * 0.1f, col);
  c.line(cx, cy, cx + s * 0.16f, cy, s * 0.1f, col);
}

void gamepadIcon(Canvas& c, float cx, float cy, float w, Color body, Color detail) {
  float h = w * 0.5f;
  c.fillCircle(cx - w * 0.3f, cy + h * 0.15f, h * 0.48f, body);
  c.fillCircle(cx + w * 0.3f, cy + h * 0.15f, h * 0.48f, body);
  c.fillRoundRect(cx - w * 0.42f, cy - h * 0.45f, w * 0.84f, h * 0.8f, h * 0.35f, body);
  c.fillRect(cx - w * 0.3f, cy - h * 0.07f, w * 0.18f, h * 0.14f, detail);
  c.fillRect(cx - w * 0.28f, cy - h * 0.27f, h * 0.14f, h * 0.54f, detail);
  c.fillCircle(cx + w * 0.22f, cy - h * 0.12f, h * 0.1f, pal::padY);
  c.fillCircle(cx + w * 0.32f, cy + h * 0.05f, h * 0.1f, pal::padB);
  c.fillCircle(cx + w * 0.12f, cy + h * 0.05f, h * 0.1f, pal::padX);
  c.fillCircle(cx + w * 0.22f, cy + h * 0.22f, h * 0.1f, pal::padA);
}

void disc(Canvas& c, float cx, float cy, float r, bool yellow, uint8_t a) {
  Color top = yellow ? rgb(0xFFE76E) : rgb(0xFF6E6E), bottom = yellow ? rgb(0xF2B100) : rgb(0xD41F2E);
  c.fillCircle(cx, cy + r * 0.06f, r, darken(bottom, 0.35f), a);
  c.gradientCircle(cx, cy, r, top, bottom, a);
  c.strokeCircle(cx, cy, r * 0.68f, r * 0.12f, darken(bottom, 0.12f), (uint8_t)(150 * a / 255));
  c.fillCircle(cx - r * 0.35f, cy - r * 0.4f, r * 0.22f, rgb(0xFFFFFF), (uint8_t)(120 * a / 255));
}

void markX(Canvas& c, float cx, float cy, float s, uint8_t a, bool glow) {
  if (glow) c.glow(cx, cy, s * 1.5f, pal::cyan, (uint8_t)(80 * a / 255));
  float d = s * 0.5f;
  Color deep = rgb(0x18B4D6), hi = rgb(0x8EF2FF);
  c.line(cx - d, cy - d, cx + d, cy + d, s * 0.38f, deep, a);
  c.line(cx + d, cy - d, cx - d, cy + d, s * 0.38f, deep, a);
  c.line(cx - d, cy - d, cx + d, cy + d, s * 0.22f, hi, a);
  c.line(cx + d, cy - d, cx - d, cy + d, s * 0.22f, hi, a);
}

void markO(Canvas& c, float cx, float cy, float s, uint8_t a, bool glow) {
  if (glow) c.glow(cx, cy, s * 1.5f, pal::coral, (uint8_t)(80 * a / 255));
  c.strokeCircle(cx, cy, s * 0.5f, s * 0.36f, pal::coralDeep, a);
  c.strokeCircle(cx, cy, s * 0.5f, s * 0.18f, rgb(0xFF8A98), a);
}

// ------------------------------------------------------------------ game art
void gameArt(Canvas& c, int icon, float cx, float cy, float k) {
  switch (icon) {
    case kIconChess: {
      c.glow(cx, cy, 44 * k, pal::gold, 60);
      for (int i = 0; i < 4; i++)  // a strip of board under the pieces
        c.fillRect(cx - 40 * k + i * 20 * k, cy + 12 * k, 20 * k, 10 * k, (i & 1) ? rgb(0x2B7F8A) : rgb(0xC6EEE8), 200);
      const PieceSet& set = k > 1.2f ? kPieces32 : kPieces22;
      float ps = set.size;
      c.piece(set, Piece::Knight, (int)(cx - 36 * k), (int)(cy + 14 * k - ps), rgb(0x2A3550), rgb(0xC9D6EE));
      c.piece(set, Piece::Rook, (int)(cx + 36 * k - ps), (int)(cy + 14 * k - ps), rgb(0x2A3550), rgb(0xC9D6EE));
      const PieceSet& big = kPieces32;
      c.piece(big, Piece::King, (int)(cx - 16), (int)(cy + 14 * k - 34), rgb(0xFFFDF6), rgb(0x26323A));
      break;
    }
    case kIconXo: {
      for (int i = 1; i <= 2; i++) {
        c.line(cx - 30 * k + i * 20 * k, cy - 28 * k, cx - 30 * k + i * 20 * k, cy + 28 * k, 3 * k, rgb(0xE8E4FF), 220);
        c.line(cx - 30 * k, cy - 28 * k + i * 19 * k, cx + 30 * k, cy - 28 * k + i * 19 * k, 3 * k, rgb(0xE8E4FF), 220);
      }
      markX(c, cx - 20 * k, cy - 19 * k, 11 * k, 255, false);
      markO(c, cx, cy - 19 * k, 11 * k, 255, false);
      markX(c, cx + 20 * k, cy - 19 * k, 11 * k, 255, false);
      markO(c, cx - 20 * k, cy, 11 * k, 255, false);
      markX(c, cx, cy, 11 * k, 255, false);
      markO(c, cx + 20 * k, cy, 11 * k, 255, false);
      break;
    }
    case kIconSnake: {
      const float pts[][2] = {{-34, 14}, {-22, 14}, {-22, 2}, {-10, 2}, {2, 2}, {2, -10}, {14, -10}};
      for (int i = 0; i < 7; i++) {
        Color col = mix(rgb(0x23B04A), rgb(0x57F07A), i / 6.0f);
        c.fillRoundRect(cx + (pts[i][0] - 6) * k, cy + (pts[i][1] - 6) * k, 12.5f * k, 12.5f * k, 3.5f * k, col);
      }
      c.fillRoundRect(cx + 9 * k, cy - 17 * k, 15 * k, 14 * k, 4 * k, rgb(0x6BFF8E));
      c.fillRoundRect(cx + 13 * k, cy - 13 * k, 2.6f * k, 5 * k, 1, rgb(0x0B2A12));
      c.fillRoundRect(cx + 18 * k, cy - 13 * k, 2.6f * k, 5 * k, 1, rgb(0x0B2A12));
      c.gradientCircle(cx + 30 * k, cy + 12 * k, 8 * k, rgb(0xFF7A7A), rgb(0xD32F2F));
      c.fillCircle(cx + 33 * k, cy + 2 * k, 3 * k, rgb(0x66BB6A));
      break;
    }
    case kIconFour: {
      c.gradientRoundRect(cx - 34 * k, cy - 24 * k, 68 * k, 48 * k, 8 * k, rgb(0x2E74F0), rgb(0x1A4FC0));
      const int pat[3][5] = {{0, 0, 1, 0, 0}, {0, 2, 2, 1, 0}, {2, 1, 1, 2, 1}};
      for (int r = 0; r < 3; r++)
        for (int col = 0; col < 5; col++) {
          float x = cx - 26 * k + col * 13 * k, y = cy - 13 * k + r * 13 * k;
          if (pat[r][col]) disc(c, x, y, 5.5f * k, pat[r][col] == 2);
          else c.fillCircle(x, y, 5.5f * k, rgb(0x071733));
        }
      break;
    }
    case kIconPong: {
      c.gradientRoundRect(cx - 34 * k, cy - 22 * k, 8 * k, 36 * k, 4 * k, rgb(0x7FD3FF), rgb(0x2B9EE0));
      c.gradientRoundRect(cx + 26 * k, cy - 12 * k, 8 * k, 36 * k, 4 * k, rgb(0xFF8A98), rgb(0xE23B55));
      for (float y = cy - 26 * k; y < cy + 26 * k; y += 9 * k) c.fillRect(cx - 1 * k, y, 2 * k, 5 * k, rgb(0xFFFFFF), 120);
      for (int i = 3; i >= 1; i--) c.fillCircle(cx + 6 * k - i * 6 * k, cy + 2 * k + i * 3 * k, (6 - i) * k, rgb(0xFFFFFF), (uint8_t)(120 - i * 30));
      c.glow(cx + 6 * k, cy + 2 * k, 16 * k, rgb(0xFFFFFF), 120);
      c.fillCircle(cx + 6 * k, cy + 2 * k, 6 * k, rgb(0xFFFFFF));
      break;
    }
    case kIconBricks: {
      const Color rows[3] = {rgb(0xFF5A5A), rgb(0xFFD23F), rgb(0x5BE37A)};
      for (int r = 0; r < 3; r++)
        for (int b = 0; b < 4; b++)
          c.fillRoundRect(cx - 34 * k + b * 17.5f * k + (r & 1) * 4 * k, cy - 26 * k + r * 9 * k, 15 * k, 7 * k, 2 * k, rows[r]);
      c.fillRoundRect(cx - 14 * k, cy + 20 * k, 28 * k, 6 * k, 3 * k, rgb(0xE6F2FF));
      c.fillCircle(cx + 8 * k, cy + 8 * k, 5 * k, rgb(0xFFFFFF));
      break;
    }
    case kIconMemory: {
      c.gradientRoundRect(cx - 34 * k, cy - 24 * k, 30 * k, 44 * k, 6 * k, rgb(0x9B7CFF), rgb(0x5A3FD0));
      bmoFace(c, cx - 29 * k, cy - 10 * k, 20 * k, 15 * k, false);
      c.gradientRoundRect(cx + 2 * k, cy - 18 * k, 30 * k, 44 * k, 6 * k, rgb(0x46D6C4), rgb(0x1E9C8E));
      c.fillCircle(cx + 12.5f * k, cy - 1 * k, 5 * k, pal::coral);  // a heart
      c.fillCircle(cx + 21.5f * k, cy - 1 * k, 5 * k, pal::coral);
      c.fillTriangle(cx + 7.8f * k, cy + 1 * k, cx + 26.2f * k, cy + 1 * k, cx + 17 * k, cy + 11 * k, pal::coral);
      checkBadge(c, cx + 30 * k, cy - 18 * k, 6 * k);
      break;
    }
    case kIconBlocks: {
      const float cells[][3] = {{-30, 14, 0}, {-18, 14, 0}, {-18, 2, 0}, {-6, 14, 1}, {6, 14, 1}, {6, 2, 1},
                                {18, 14, 2}, {30, 14, 2}, {30, 2, 2}, {-6, -22, 3}, {6, -22, 3}, {6, -10, 3}};
      const Color cols[4] = {rgb(0x3DA9FF), rgb(0xFFD23F), rgb(0xFF9A3D), rgb(0xB57BFF)};
      for (const auto& q : cells)
        c.gradientRoundRect(cx + (q[0] - 6) * k, cy + (q[1] - 6) * k, 11.5f * k, 11.5f * k, 2.5f * k,
                            lighten(cols[(int)q[2]], 0.25f), cols[(int)q[2]]);
      break;
    }
    case kIconSimon: {  // four colour pads around a centre
      const Color cols[4] = {rgb(0xFF4D4D), rgb(0x3DA9FF), rgb(0xFFD23F), rgb(0x45D46A)};
      for (int q = 0; q < 4; q++) c.arc(cx, cy, 18 * k, 14 * k, q * 1.5708f + 0.12f, (q + 1) * 1.5708f - 0.12f, cols[q]);
      c.fillCircle(cx, cy, 8 * k, rgb(0x1E2A4A));
      c.fillCircle(cx, cy, 4 * k, rgb(0x3DDCF5));
      break;
    }
    case kIconRps: {  // rock, paper, scissors
      Color skin = rgb(0xFFE0C2), rock = rgb(0xA9B4C6);
      c.fillCircle(cx - 24 * k, cy + 6 * k, 11 * k, rock);
      for (int f = 0; f < 3; f++) c.fillRoundRect(cx - 34 * k + f * 6.5f * k, cy - 4 * k, 6 * k, 8 * k, 3 * k, lighten(rock, 0.15f));
      c.fillRoundRect(cx - 9 * k, cy - 4 * k, 18 * k, 20 * k, 6 * k, skin);
      for (int f = 0; f < 4; f++) c.fillRoundRect(cx - 9 * k + f * 4.6f * k, cy - 18 * k, 4 * k, 16 * k, 2 * k, skin);
      c.fillRoundRect(cx + 15 * k, cy, 14 * k, 16 * k, 5 * k, skin);
      c.line(cx + 19 * k, cy + 2 * k, cx + 15 * k, cy - 16 * k, 4 * k, skin);
      c.line(cx + 25 * k, cy + 2 * k, cx + 31 * k, cy - 15 * k, 4 * k, skin);
      break;
    }
    case kIconReaction: {  // stopwatch with a lightning bolt
      for (int s = -1; s <= 1; s += 2) c.line(cx + s * 26 * k, cy - 4 * k, cx + s * 33 * k, cy - 8 * k, 3 * k, pal::yellow);
      c.fillRoundRect(cx - 5 * k, cy - 27 * k, 10 * k, 6 * k, 2 * k, pal::red);
      c.gradientCircle(cx, cy + 2 * k, 21 * k, rgb(0xFFE57E), rgb(0xF2B705));
      c.fillCircle(cx, cy + 2 * k, 16 * k, rgb(0xFFF8E1));
      c.fillTriangle(cx + 3 * k, cy - 11 * k, cx - 7 * k, cy + 4 * k, cx + 1 * k, cy + 4 * k, rgb(0xF29A2E));
      c.fillTriangle(cx - 1 * k, cy, cx + 7 * k, cy, cx - 3 * k, cy + 15 * k, rgb(0xF29A2E));
      break;
    }
    case kIconCheckers: {  // a tilted board corner with red and black pieces
      for (int r = 0; r < 3; r++)
        for (int f = 0; f < 5; f++)
          c.fillRect(cx - 36 * k + f * 14.4f * k, cy - 12 * k + r * 12 * k, 14.4f * k, 12 * k, ((r + f) & 1) ? rgb(0x5A3A2A) : rgb(0xF3E3C3));
      const float pcs[][3] = {{-22, -6, 0}, {7, 6, 1}, {-7, 18, 0}, {22, -6, 1}};
      for (const auto& p : pcs) {
        Color top = p[2] ? rgb(0x3A3F4A) : rgb(0xFF5A5A), bot = p[2] ? rgb(0x1A1D24) : rgb(0xC62828);
        c.fillCircle(cx + p[0] * k, cy + p[1] * k + 3 * k, 7 * k, darken(bot, 0.3f));
        c.gradientCircle(cx + p[0] * k, cy + p[1] * k, 7 * k, top, bot);
      }
      break;
    }
    case kIconTanks: {  // two tanks firing at each other
      for (int side = -1; side <= 1; side += 2) {
        float tx = cx + side * 20 * k;
        Color body = side < 0 ? rgb(0x45C95A) : rgb(0xFF5A5A);
        c.fillRoundRect(tx - 14 * k, cy + 6 * k, 28 * k, 9 * k, 4 * k, rgb(0x2A2F3A));
        for (int w = 0; w < 4; w++) c.fillCircle(tx - 10 * k + w * 6.7f * k, cy + 10.5f * k, 2.4f * k, rgb(0x8A93A6));
        c.gradientRoundRect(tx - 12 * k, cy - 2 * k, 24 * k, 10 * k, 3 * k, lighten(body, 0.2f), darken(body, 0.15f));
        c.fillCircle(tx, cy - 3 * k, 6 * k, body);
        c.line(tx, cy - 4 * k, tx - side * 15 * k, cy - 9 * k, 3 * k, darken(body, 0.25f));
      }
      c.fillCircle(cx, cy - 12 * k, 5 * k, rgb(0xFFF59D));
      for (int s = 0; s < 6; s++) {
        float a = s * 1.047f;
        c.line(cx, cy - 12 * k, cx + 9 * k * cosf(a), cy - 12 * k + 9 * k * sinf(a), 2 * k, pal::yellow);
      }
      break;
    }
    case kIconSnakeDuel: {  // a green and a pink snake facing each other over an apple
      const float body[5][2] = {{-38, 16}, {-28, 16}, {-18, 16}, {-18, 6}, {-18, -4}};  // tail -> neck
      for (int side = -1; side <= 1; side += 2) {
        Color col = side < 0 ? rgb(0x45E36A) : rgb(0xFF7AB6);
        for (const auto& b : body) c.fillRoundRect(cx - side * b[0] * k - 5.5f * k, cy + b[1] * k - 5.5f * k, 11 * k, 11 * k, 3 * k, col);
        float hx = cx + side * 18 * k, hy = cy - 15 * k;
        c.fillRoundRect(hx - 7 * k, hy - 6 * k, 14 * k, 12 * k, 4 * k, lighten(col, 0.2f));
        c.fillRoundRect(hx - 4 * k, hy - 3 * k, 2.4f * k, 5 * k, 1, rgb(0x102030));
        c.fillRoundRect(hx + 1.6f * k, hy - 3 * k, 2.4f * k, 5 * k, 1, rgb(0x102030));
      }
      c.gradientCircle(cx, cy + 9 * k, 7 * k, rgb(0xFF7A7A), rgb(0xD32F2F));
      c.fillCircle(cx + 3 * k, cy, 2.6f * k, rgb(0x66BB6A));
      break;
    }
  }
}

}  // namespace ui
