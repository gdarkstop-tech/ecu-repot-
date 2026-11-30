#include "gfx_canvas.h"

#include <math.h>
#include <string.h>

namespace gfx {

namespace {
inline float clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
inline float maxf(float a, float b) { return a > b ? a : b; }
inline float minf(float a, float b) { return a < b ? a : b; }
inline uint8_t lerp8(uint8_t a, uint8_t b, float t) { return (uint8_t)lroundf(a + (b - a) * t); }

// Signed distance from (px, py) to a rounded box centred at (cx, cy) with half size (hx, hy).
inline float sdRoundBox(float px, float py, float cx, float cy, float hx, float hy, float r) {
  float qx = fabsf(px - cx) - (hx - r), qy = fabsf(py - cy) - (hy - r);
  float ox = maxf(qx, 0), oy = maxf(qy, 0);
  return sqrtf(ox * ox + oy * oy) + minf(maxf(qx, qy), 0.0f) - r;
}

inline float sdSegment(float px, float py, float ax, float ay, float bx, float by) {
  float pax = px - ax, pay = py - ay, bax = bx - ax, bay = by - ay;
  float len2 = bax * bax + bay * bay;
  float h = len2 > 0 ? clamp01((pax * bax + pay * bay) / len2) : 0;
  float dx = pax - bax * h, dy = pay - bay * h;
  return sqrtf(dx * dx + dy * dy);
}

// Next code point of a UTF-8 string (invalid bytes are skipped as U+FFFD).
uint32_t nextCp(const char*& s) {
  const uint8_t* p = (const uint8_t*)s;
  uint32_t cp;
  int n;
  if (p[0] < 0x80) cp = p[0], n = 1;
  else if ((p[0] & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) cp = ((p[0] & 0x1F) << 6) | (p[1] & 0x3F), n = 2;
  else if ((p[0] & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80)
    cp = ((p[0] & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F), n = 3;
  else if ((p[0] & 0xF8) == 0xF0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80 && (p[3] & 0xC0) == 0x80)
    cp = ((p[0] & 0x07) << 18) | ((p[1] & 0x3F) << 12) | ((p[2] & 0x3F) << 6) | (p[3] & 0x3F), n = 4;
  else
    cp = 0xFFFD, n = 1;
  s += n;
  return cp;
}
}  // namespace

Color mix(Color a, Color b, float t) {
  t = clamp01(t);
  return Color{lerp8(a.r, b.r, t), lerp8(a.g, b.g, t), lerp8(a.b, b.b, t)};
}
Color lighten(Color c, float t) { return mix(c, Color{255, 255, 255}, t); }
Color darken(Color c, float t) { return mix(c, Color{0, 0, 0}, t); }

Rect unite(Rect a, Rect b) {
  if (a.empty()) return b;
  if (b.empty()) return a;
  int x0 = a.x < b.x ? a.x : b.x, y0 = a.y < b.y ? a.y : b.y;
  int x1 = a.x + a.w > b.x + b.w ? a.x + a.w : b.x + b.w;
  int y1 = a.y + a.h > b.y + b.h ? a.y + a.h : b.y + b.h;
  return Rect{x0, y0, x1 - x0, y1 - y0};
}

const Glyph* findGlyph(const Font& f, uint32_t cp) {
  int lo = 0, hi = (int)f.count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    if (f.glyphs[mid].cp == cp) return &f.glyphs[mid];
    if (f.glyphs[mid].cp < cp) lo = mid + 1;
    else hi = mid - 1;
  }
  return nullptr;
}

Canvas::Canvas(uint8_t* buf, int screenW, int screenH) : Canvas(buf, screenW, screenH, Rect{0, 0, screenW, screenH}) {}

Canvas::Canvas(uint8_t* buf, int screenW, int screenH, Rect window)
    : buf_(buf), sw_(screenW), sh_(screenH), win_(window), clip_(window) {}

void Canvas::setClip(Rect r) {
  int x0 = r.x > win_.x ? r.x : win_.x, y0 = r.y > win_.y ? r.y : win_.y;
  int x1 = r.x + r.w < win_.x + win_.w ? r.x + r.w : win_.x + win_.w;
  int y1 = r.y + r.h < win_.y + win_.h ? r.y + r.h : win_.y + win_.h;
  clip_ = Rect{x0, y0, x1 > x0 ? x1 - x0 : 0, y1 > y0 ? y1 - y0 : 0};
}
void Canvas::clearClip() { clip_ = win_; }

void Canvas::clear(Color c) {
  size_t n = (size_t)win_.w * win_.h;
  for (size_t i = 0; i < n; i++) {
    buf_[i * 3] = c.r;
    buf_[i * 3 + 1] = c.g;
    buf_[i * 3 + 2] = c.b;
  }
}

Color Canvas::get(int x, int y) const {
  const uint8_t* p = buf_ + ((size_t)(y - win_.y) * win_.w + (x - win_.x)) * 3;
  return Color{p[0], p[1], p[2]};
}

inline void Canvas::put(int x, int y, Color c, uint8_t a) {
  uint8_t* p = buf_ + ((size_t)(y - win_.y) * win_.w + (x - win_.x)) * 3;
  if (a == 255) {
    p[0] = c.r, p[1] = c.g, p[2] = c.b;
  } else if (a) {
    // Integer blend, exact at both ends: (src * a + dst * (255 - a)) / 255, rounded.
    unsigned ia = 255 - a;
    p[0] = (uint8_t)((c.r * a + p[0] * ia + 127) / 255);
    p[1] = (uint8_t)((c.g * a + p[1] * ia + 127) / 255);
    p[2] = (uint8_t)((c.b * a + p[2] * ia + 127) / 255);
  }
}

void Canvas::blend(int x, int y, Color c, uint8_t alpha) {
  if (x < clip_.x || y < clip_.y || x >= clip_.x + clip_.w || y >= clip_.y + clip_.h) return;
  put(x, y, c, alpha);
}

// Calls cov(px, py) at every pixel centre of the box (clipped) and blends c with that coverage.
template <typename Coverage>
void Canvas::shade(float x0, float y0, float x1, float y1, Color c, uint8_t alpha, Coverage cov) {
  int ix0 = (int)floorf(x0), iy0 = (int)floorf(y0), ix1 = (int)ceilf(x1), iy1 = (int)ceilf(y1);
  if (ix0 < clip_.x) ix0 = clip_.x;
  if (iy0 < clip_.y) iy0 = clip_.y;
  if (ix1 > clip_.x + clip_.w) ix1 = clip_.x + clip_.w;
  if (iy1 > clip_.y + clip_.h) iy1 = clip_.y + clip_.h;
  for (int y = iy0; y < iy1; y++) {
    for (int x = ix0; x < ix1; x++) {
      float k = cov(x + 0.5f, y + 0.5f);
      if (k <= 0) continue;
      put(x, y, c, (uint8_t)lroundf(clamp01(k) * alpha));
    }
  }
}

void Canvas::fillRect(float x, float y, float w, float h, Color c, uint8_t alpha) {
  shade(x, y, x + w, y + h, c, alpha, [&](float px, float py) {
    // exact area of the pixel inside the rectangle (crisp when aligned to whole pixels)
    float cx = minf(px + 0.5f, x + w) - maxf(px - 0.5f, x);
    float cy = minf(py + 0.5f, y + h) - maxf(py - 0.5f, y);
    return clamp01(cx) * clamp01(cy);
  });
}

void Canvas::fillRoundRect(float x, float y, float w, float h, float r, Color c, uint8_t alpha) {
  float hx = w / 2, hy = h / 2, cx = x + hx, cy = y + hy;
  r = minf(r, minf(hx, hy));
  shade(x - 1, y - 1, x + w + 1, y + h + 1, c, alpha,
        [&](float px, float py) { return 0.5f - sdRoundBox(px, py, cx, cy, hx, hy, r); });
}

void Canvas::strokeRoundRect(float x, float y, float w, float h, float r, float t, Color c, uint8_t alpha) {
  float hx = w / 2, hy = h / 2, cx = x + hx, cy = y + hy;
  r = minf(r, minf(hx, hy));
  shade(x - 1, y - 1, x + w + 1, y + h + 1, c, alpha, [&](float px, float py) {
    float d = sdRoundBox(px, py, cx, cy, hx, hy, r);
    return 0.5f - (fabsf(d + t / 2) - t / 2);  // a band of width t inside the edge
  });
}

void Canvas::gradientRoundRect(float x, float y, float w, float h, float r, Color top, Color bottom, uint8_t alpha) {
  float hx = w / 2, hy = h / 2, cx = x + hx, cy = y + hy;
  r = minf(r, minf(hx, hy));
  int iy0 = (int)floorf(y - 1), iy1 = (int)ceilf(y + h + 1);
  for (int row = iy0; row < iy1; row++) {  // one colour per row, so shade() a row at a time
    Color c = mix(top, bottom, h > 1 ? (row + 0.5f - y) / h : 0);
    shade(x - 1, (float)row, x + w + 1, (float)row + 1, c, alpha,
          [&](float px, float py) { return 0.5f - sdRoundBox(px, py, cx, cy, hx, hy, r); });
  }
}

void Canvas::fillCircle(float cx, float cy, float r, Color c, uint8_t alpha) {
  shade(cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1, c, alpha, [&](float px, float py) {
    float dx = px - cx, dy = py - cy;
    return r + 0.5f - sqrtf(dx * dx + dy * dy);
  });
}

void Canvas::strokeCircle(float cx, float cy, float r, float t, Color c, uint8_t alpha) {
  shade(cx - r - t - 1, cy - r - t - 1, cx + r + t + 1, cy + r + t + 1, c, alpha, [&](float px, float py) {
    float dx = px - cx, dy = py - cy;
    return t / 2 + 0.5f - fabsf(sqrtf(dx * dx + dy * dy) - r);  // ring centred on radius r
  });
}

void Canvas::gradientCircle(float cx, float cy, float r, Color top, Color bottom, uint8_t alpha) {
  int iy0 = (int)floorf(cy - r - 1), iy1 = (int)ceilf(cy + r + 1);
  for (int row = iy0; row < iy1; row++) {
    Color c = mix(top, bottom, (row + 0.5f - (cy - r)) / (2 * r));
    shade(cx - r - 1, (float)row, cx + r + 1, (float)row + 1, c, alpha, [&](float px, float py) {
      float dx = px - cx, dy = py - cy;
      return r + 0.5f - sqrtf(dx * dx + dy * dy);
    });
  }
}

void Canvas::line(float x0, float y0, float x1, float y1, float width, Color c, uint8_t alpha) {
  float hw = width / 2;
  shade(minf(x0, x1) - hw - 1, minf(y0, y1) - hw - 1, maxf(x0, x1) + hw + 1, maxf(y0, y1) + hw + 1, c, alpha,
        [&](float px, float py) { return hw + 0.5f - sdSegment(px, py, x0, y0, x1, y1); });
}

void Canvas::fillTriangle(float x0, float y0, float x1, float y1, float x2, float y2, Color c, uint8_t alpha) {
  // Signed area -> orientation, so the inside is the same side of all three edges.
  float s = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0) < 0 ? -1.0f : 1.0f;
  auto edge = [&](float px, float py, float ax, float ay, float bx, float by) {
    float ex = bx - ax, ey = by - ay, len = sqrtf(ex * ex + ey * ey);
    return len > 0 ? s * ((px - ax) * ey - (py - ay) * ex) / len : 0.0f;  // > 0 outside
  };
  shade(minf(x0, minf(x1, x2)) - 1, minf(y0, minf(y1, y2)) - 1, maxf(x0, maxf(x1, x2)) + 1,
        maxf(y0, maxf(y1, y2)) + 1, c, alpha, [&](float px, float py) {
          float d = maxf(edge(px, py, x0, y0, x1, y1), maxf(edge(px, py, x1, y1, x2, y2), edge(px, py, x2, y2, x0, y0)));
          return 0.5f - d;
        });
}

void Canvas::arc(float cx, float cy, float r, float t, float a0, float a1, Color c, uint8_t alpha) {
  // Round-capped arc from angle a0 to a1 (radians, clockwise on screen, 0 = right).
  float ax = cx + r * cosf(a0), ay = cy + r * sinf(a0), bx = cx + r * cosf(a1), by = cy + r * sinf(a1);
  float span = a1 - a0;
  shade(cx - r - t - 1, cy - r - t - 1, cx + r + t + 1, cy + r + t + 1, c, alpha, [&](float px, float py) {
    float dx = px - cx, dy = py - cy;
    float ang = atan2f(dy, dx) - a0;
    while (ang < 0) ang += 6.2831853f;
    while (ang >= 6.2831853f) ang -= 6.2831853f;
    float d;
    if (ang <= span) {
      d = fabsf(sqrtf(dx * dx + dy * dy) - r);
    } else {
      float da = sqrtf((px - ax) * (px - ax) + (py - ay) * (py - ay));
      float db = sqrtf((px - bx) * (px - bx) + (py - by) * (py - by));
      d = minf(da, db);
    }
    return t / 2 + 0.5f - d;
  });
}

void Canvas::shadow(float x, float y, float w, float h, float r, float blur, Color c, uint8_t alpha) {
  float hx = w / 2, hy = h / 2, cx = x + hx, cy = y + hy;
  r = minf(r, minf(hx, hy));
  shade(x - blur - 1, y - blur - 1, x + w + blur + 1, y + h + blur + 1, c, alpha, [&](float px, float py) {
    float d = sdRoundBox(px, py, cx, cy, hx, hy, r);
    float t = clamp01(0.5f - d / (2 * blur));  // 1 well inside, 0 at blur outside
    return t * t * (3 - 2 * t);                // smoothstep: a soft, natural edge
  });
}

void Canvas::glow(float cx, float cy, float r, Color c, uint8_t alpha) {
  shade(cx - r, cy - r, cx + r, cy + r, c, alpha, [&](float px, float py) {
    float dx = px - cx, dy = py - cy;
    float t = clamp01(1 - sqrtf(dx * dx + dy * dy) / r);
    return t * t;
  });
}

void Canvas::verticalGradient(Color top, Color bottom) {
  for (int y = win_.y; y < win_.y + win_.h; y++) {
    Color c = mix(top, bottom, sh_ > 1 ? (float)y / (sh_ - 1) : 0);
    uint8_t* p = buf_ + (size_t)(y - win_.y) * win_.w * 3;
    for (int x = 0; x < win_.w; x++, p += 3) p[0] = c.r, p[1] = c.g, p[2] = c.b;
  }
}

void Canvas::drawMask(const uint8_t* m, int w, int h, int x, int y, Color c, uint8_t alpha) {
  for (int j = 0; j < h; j++) {
    int py = y + j;
    if (py < clip_.y || py >= clip_.y + clip_.h) continue;
    for (int i = 0; i < w; i++) {
      int px = x + i;
      if (px < clip_.x || px >= clip_.x + clip_.w) continue;
      uint8_t a = m[j * w + i];
      if (a) put(px, py, c, (uint8_t)((a * alpha + 127) / 255));
    }
  }
}

int Canvas::textWidth(const Font& f, const char* s) {
  int w = 0;
  while (*s) {
    const Glyph* g = findGlyph(f, nextCp(s));
    if (g) w += g->adv;
  }
  return w;
}

int Canvas::text(const Font& f, float x, float y, const char* s, Color c, Align a, uint8_t alpha) {
  int w = textWidth(f, s);
  int pen = (int)lroundf(a == Align::Left ? x : a == Align::Center ? x - w / 2.0f : x - w);
  int base = (int)lroundf(y);
  while (*s) {
    const Glyph* g = findGlyph(f, nextCp(s));
    if (!g) continue;
    const uint8_t* bits = f.bits + g->off;
    for (int j = 0; j < g->h; j++) {
      int py = base + g->yoff + j;
      if (py < clip_.y || py >= clip_.y + clip_.h) continue;
      for (int i = 0; i < g->w; i++) {
        int px = pen + g->xoff + i;
        if (px < clip_.x || px >= clip_.x + clip_.w) continue;
        int k = j * g->w + i;
        uint8_t v = (k & 1) ? (bits[k >> 1] & 0x0F) : (bits[k >> 1] >> 4);
        if (v) put(px, py, c, (uint8_t)((v * 17 * alpha + 127) / 255));
      }
    }
    pen += g->adv;
  }
  return w;
}

void Canvas::piece(const PieceSet& set, Piece p, int x, int y, Color body, Color lines, uint8_t alpha) {
  size_t n = (size_t)set.size * set.size;
  drawMask(set.body + n * (size_t)p, set.size, set.size, x, y, body, alpha);
  drawMask(set.lines + n * (size_t)p, set.size, set.size, x, y, lines, alpha);
}

}  // namespace gfx
