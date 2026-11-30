#include "ui_pad.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace ui {

using namespace gfx;
using namespace robot;

namespace {

constexpr Color kBody = rgb(0x30383E), kBodyHi = rgb(0x434C53), kWell = rgb(0x1A1F23), kCap = rgb(0x4A545B);

void faceButton(Canvas& c, float x, float y, char b, bool on) {
  Color col = buttonColor(b);
  if (on) {
    c.glow(x, y, 26, col, 170);
    c.gradientCircle(x, y, 11.5f, lighten(col, 0.25f), col);
  } else {
    c.gradientCircle(x, y, 11.5f, rgb(0x3A4349), rgb(0x262D32));
  }
  char s[2] = {b, 0};
  c.text(kFontSmall, x, y + 5.5f, s, on ? rgb(0xFFFFFF) : col, Align::Center);
}

void stick(Canvas& c, float x, float y, float sx, float sy, bool click) {
  c.fillCircle(x, y, 25, kWell);
  c.strokeCircle(x, y, 25, 1.5f, rgb(0x4E585F), 160);
  float px = x + sx * 12, py = y - sy * 12;  // +y = pushed away from the player = up on screen
  bool moved = fabsf(sx) > 0.05f || fabsf(sy) > 0.05f;
  if (moved) c.glow(px, py, 30, pal::mint, 90);
  c.gradientCircle(px, py, 15, lighten(kCap, 0.2f), darken(kCap, 0.2f));
  c.strokeCircle(px, py, 10.5f, 1.5f, rgb(0x2A3237), 200);
  if (click) c.strokeCircle(px, py, 16.5f, 3, pal::mint);
}

void bumper(Canvas& c, float x, float y, const char* name, bool on) {
  if (on) c.glow(x + 31, y + 8, 40, pal::mint, 110);
  c.gradientRoundRect(x, y, 62, 17, 8, on ? lighten(pal::mint, 0.2f) : rgb(0x4A545B), on ? pal::teal : rgb(0x30383E));
  c.text(kFontSmall, x + 31, y + 13.5f, name, on ? rgb(0x062026) : pal::dim, Align::Center);
}

void trigger(Canvas& c, float x, float y, const char* name, float v, bool on) {
  c.fillRoundRect(x, y, 62, 14, 7, kWell);
  if (v > 0.01f) c.fillRoundRect(x, y, 6 + 56 * (v > 1 ? 1 : v), 14, 7, on ? pal::gold : mix(pal::gold, kWell, 0.45f));
  char s[16];
  snprintf(s, sizeof(s), "%s %d%%", name, (int)lroundf(v * 100));
  c.text(kFontSmall, x + 31, y - 5, s, on ? pal::gold : pal::dim, Align::Center);
}

void dpad(Canvas& c, float x, float y, uint32_t b) {
  c.fillRoundRect(x - 26, y - 9, 52, 18, 5, kWell);
  c.fillRoundRect(x - 9, y - 26, 18, 52, 5, kWell);
  struct Arm {
    uint32_t bit;
    float dx, dy;
  } arms[4] = {{kPadUp, 0, -17}, {kPadDown, 0, 17}, {kPadLeft, -17, 0}, {kPadRight, 17, 0}};
  for (const auto& a : arms) {
    bool on = b & a.bit;
    if (on) c.glow(x + a.dx, y + a.dy, 22, pal::mint, 140);
    c.fillRoundRect(x + a.dx - 7.5f, y + a.dy - 7.5f, 15, 15, 4, on ? pal::mint : rgb(0x3A4349));
  }
}

void signalBars(Canvas& c, float x, float y, int16_t rssi) {
  int bars = rssi == 0 ? 0 : rssi > -60 ? 4 : rssi > -70 ? 3 : rssi > -80 ? 2 : 1;
  for (int i = 0; i < 4; i++)
    c.fillRoundRect(x + i * 7, y - 4 - i * 4, 5, 4 + i * 4, 1.5f, i < bars ? pal::mint : rgb(0x2C4A50));
}

void battery(Canvas& c, float x, float y, int pct) {
  c.strokeRoundRect(x, y - 12, 26, 13, 3, 1.6f, pal::dim);
  c.fillRoundRect(x + 26.5f, y - 8, 2.5f, 5, 1, pal::dim);
  if (pct >= 0) {
    Color col = pct > 30 ? pal::mint : (pct > 15 ? pal::gold : pal::danger);
    c.fillRoundRect(x + 2.5f, y - 9.5f, 21 * pct / 100.0f, 8, 1.5f, col);
  }
}

void wheelBar(Canvas& c, float x, float y, float h, float v, const char* name) {
  c.fillRoundRect(x, y, 18, h, 9, kWell);
  float mid = y + h / 2;
  c.line(x - 3, mid, x + 21, mid, 1.5f, pal::faint);
  if (fabsf(v) > 0.005f) {
    float len = (h / 2 - 3) * (v > 1 ? 1 : (v < -1 ? 1 : fabsf(v)));
    Color col = v > 0 ? pal::mint : pal::coral;
    if (v > 0) c.fillRoundRect(x + 3, mid - len, 12, len, 5, col);
    else c.fillRoundRect(x + 3, mid, 12, len, 5, col);
  }
  char s[12];
  snprintf(s, sizeof(s), "%+d%%", (int)lroundf(v * 100));
  c.text(kFontSmall, x + 9, y + h + 16, name, pal::dim, Align::Center);
  c.text(kFontSmall, x + 9, y - 6, s, pal::text, Align::Center);
}

}  // namespace

void drawPadScreen(Canvas& c, const PadView& v) {
  background(c);
  header(c, "Controller check");
  int p = v.view == 2 ? 1 : 0;
  char st[40];
  if (v.connected[p]) {
    snprintf(st, sizeof(st), "Player %d connected", p + 1);
    float w = Canvas::textWidth(kFontSmall, st) + 20;
    pill(c, kW - 20 - w, 14, st, pal::teal, rgb(0x062026));
  } else if (v.pairing) {
    snprintf(st, sizeof(st), "Pairing... %us", (unsigned)v.pairingLeftS);
    float w = Canvas::textWidth(kFontSmall, st) + 20;
    pill(c, kW - 20 - w, 14, st, pal::gold, rgb(0x2A1E00));
  } else {
    snprintf(st, sizeof(st), "No controller");
    float w = Canvas::textWidth(kFontSmall, st) + 20;
    pill(c, kW - 20 - w, 14, st, rgb(0x3A4A4E), pal::dim);
  }

  // ---- the controller
  const GamepadState& s = v.state;
  uint32_t b = s.buttons;
  card(c, 12, 52, 290, 232, 20, rgb(0x16414B), rgb(0x0E2C33));
  // everything below is drawn around the controller's centre line
  c.setClip(gfx::Rect{12, 52, 290, 232});
  trigger(c, 38, 76, "LT", s.lt, b & kPadLT);
  trigger(c, 230, 76, "RT", s.rt, b & kPadRT);
  bumper(c, 38, 96, "LB", b & kPadLB);
  bumper(c, 230, 96, "RB", b & kPadRB);
  // body: two grips and a centre, one colour so the joins are invisible
  c.shadow(40, 112, 250, 150, 60, 14, pal::shadow, 170);
  c.fillCircle(80, 214, 52, kBody);
  c.fillCircle(250, 214, 52, kBody);
  c.fillRoundRect(36, 108, 258, 118, 52, kBody);
  c.fillRoundRect(64, 112, 202, 4, 2, kBodyHi, 120);  // soft top highlight
  stick(c, 92, 156, s.lx, s.ly, b & kPadLS);
  dpad(c, 126, 214, b);
  stick(c, 206, 214, s.rx, s.ry, b & kPadRS);
  faceButton(c, 240, 132, 'Y', b & kPadY);
  faceButton(c, 216, 156, 'X', b & kPadX);
  faceButton(c, 264, 156, 'B', b & kPadB);
  faceButton(c, 240, 180, 'A', b & kPadA);
  bool xbox = b & kPadXbox;
  if (xbox) c.glow(165, 130, 26, rgb(0xFFFFFF), 150);
  c.gradientCircle(165, 130, 11, xbox ? rgb(0xFFFFFF) : rgb(0x56616A), xbox ? rgb(0xD8F5EC) : rgb(0x3A4349));
  // View (two windows) and Menu (three lines), lit when pressed
  bool view = b & kPadView, menu = b & kPadMenu;
  if (view) c.glow(142, 162, 18, pal::mint, 130);
  if (menu) c.glow(188, 162, 18, pal::mint, 130);
  c.fillCircle(142, 162, 9, view ? pal::mint : rgb(0x1E2428));
  c.fillCircle(188, 162, 9, menu ? pal::mint : rgb(0x1E2428));
  Color vi = view ? rgb(0x062026) : pal::dim, mi = menu ? rgb(0x062026) : pal::dim;
  c.strokeRoundRect(137.5f, 157.5f, 6, 6, 1, 1.2f, vi);
  c.strokeRoundRect(140.5f, 160.5f, 6, 6, 1, 1.2f, vi);
  for (int k = -1; k <= 1; k++) c.line(184, 162 + k * 3, 192, 162 + k * 3, 1.4f, mi);
  c.clearClip();

  // ---- link
  const float px = 312, pw = 156;
  card(c, px, 52, pw, 64, 16);
  char t[32];
  snprintf(t, sizeof(t), "Link  %u/s", (unsigned)v.rate);
  c.text(kFontSmall, px + 12, 74, t, pal::faint);
  battery(c, px + pw - 40, 76, v.connected[p] ? v.battery[p] : -1);
  signalBars(c, px + 12, 103, v.connected[p] ? v.rssi[p] : 0);
  if (v.connected[p]) snprintf(t, sizeof(t), "%d dBm", v.rssi[p]);
  else snprintf(t, sizeof(t), "--");
  c.text(kFontSmall, px + 46, 102, t, pal::text);


  // ---- simulated drive
  card(c, px, 124, pw, 112, 16);
  c.text(kFontSmall, px + 12, 144, "Wheels", pal::faint);
  pill(c, px + pw - 52, 130, "SIM", rgb(0x3A4A4E), pal::dim);
  wheelBar(c, px + 22, 170, 40, v.wheels.left, "L");
  wheelBar(c, px + 70, 170, 40, v.wheels.right, "R");
  bool locked = strstr(v.safety, "lock") || strstr(v.safety, "stop");
  c.text(kFontSmall, px + 104, 176, "Safety", pal::faint);
  c.text(kFontSmall, px + 104, 196, locked ? "locked" : "active", locked ? pal::gold : pal::mint);
  if (v.forwardBlocked) c.text(kFontSmall, px + 104, 216, "no fwd", pal::danger);

  // ---- distance sensor
  card(c, px, 244, pw, 40, 14);
  bool clear = strcmp(v.range, "clear") == 0, nearR = strcmp(v.range, "near") == 0;
  bool stopR = strcmp(v.range, "stop") == 0;
  Color rc = clear ? pal::mint : nearR ? pal::gold : stopR ? pal::danger : pal::faint;
  if (v.rangeMm == 0xFFFF) snprintf(t, sizeof(t), "> 2 m");
  else if (v.rangeMm >= 0) snprintf(t, sizeof(t), "%d mm", v.rangeMm);
  else snprintf(t, sizeof(t), "no reading");
  c.fillCircle(px + 18, 264, 6, rc);
  c.text(kFontSmall, px + 32, 269, t, pal::text);
  c.text(kFontSmall, px + pw - 12, 269, v.range, rc, Align::Right);

  float hx = 18;
  hx = hint(c, hx, 310, 'A', "hold 1 s: clear stop");
  hint(c, hx, 310, 'B', "stop");
  c.text(kFontSmall, kW - 14, 310, "Motors are simulated", pal::faint, Align::Right);
}

}  // namespace ui
