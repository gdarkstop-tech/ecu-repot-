#include "pad_screen.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <clib/u8g2.h>

namespace robot {
namespace {

void label(u8g2_t* g, int x, int y, const char* s) { u8g2_DrawStr(g, x, y, s); }

// A small key: frame when up, filled with dark text when held.
void key(u8g2_t* g, int x, int y, int w, const char* s, bool on) {
  if (on) {
    u8g2_DrawBox(g, x, y, w, 8);
    u8g2_SetDrawColor(g, 0);
  } else {
    u8g2_DrawFrame(g, x, y, w, 8);
  }
  int tw = u8g2_GetStrWidth(g, s);
  u8g2_DrawStr(g, x + (w - tw + 1) / 2, y + 7, s);
  u8g2_SetDrawColor(g, 1);
}

void stick(u8g2_t* g, int cx, int cy, float x, float y, bool click) {
  u8g2_DrawCircle(g, cx, cy, 11, U8G2_DRAW_ALL);
  u8g2_DrawPixel(g, cx, cy);
  int px = cx + (int)lroundf(x * 9), py = cy - (int)lroundf(y * 9);
  if (click) u8g2_DrawDisc(g, px, py, 3, U8G2_DRAW_ALL);
  else u8g2_DrawCircle(g, px, py, 2, U8G2_DRAW_ALL);
}

void trigger(u8g2_t* g, int x, float v) {
  u8g2_DrawFrame(g, x, 9, 5, 28);
  int h = (int)lroundf(v * 26);
  if (h > 0) u8g2_DrawBox(g, x + 1, 36 - h, 3, h);
}

// Centre-zero bar for a wheel command (-1..1).
void wheel(u8g2_t* g, int x, int w, float v) {
  u8g2_DrawFrame(g, x, 40, w, 7);
  int mid = x + w / 2;
  u8g2_DrawVLine(g, mid, 39, 9);
  int len = (int)lroundf(fabsf(v) * (w / 2 - 2));
  if (len > 0) u8g2_DrawBox(g, v > 0 ? mid + 1 : mid - len, 42, len, 3);
}

}  // namespace

void drawPadScreen(u8g2_t* g, const PadScreenModel& m) {
  u8g2_ClearBuffer(g);
  u8g2_SetFontMode(g, 1);
  u8g2_SetDrawColor(g, 1);
  u8g2_SetFont(g, u8g2_font_4x6_tr);
  char buf[48];

  // ---- header: both controllers + pairing
  for (int p = 0; p < 2; p++) {
    int x = p * 46;
    if (m.connected[p]) {
      if (m.battery[p] >= 0) snprintf(buf, sizeof(buf), "P%d %d%% %d", p + 1, m.battery[p], m.rssi[p]);
      else snprintf(buf, sizeof(buf), "P%d on %d", p + 1, m.rssi[p]);
    } else {
      snprintf(buf, sizeof(buf), "P%d --", p + 1);
    }
    if (m.view == p + 1) {  // the drawn player is underlined
      u8g2_DrawHLine(g, x, 7, u8g2_GetStrWidth(g, buf));
    }
    label(g, x, 6, buf);
  }
  if (m.pairing) snprintf(buf, sizeof(buf), "PAIR %u", (unsigned)m.pairingLeftS);
  else snprintf(buf, sizeof(buf), "%s", m.scanning ? "scan" : "");
  label(g, 127 - u8g2_GetStrWidth(g, buf), 6, buf);

  const GamepadState& s = m.state;
  bool live = m.connected[m.view == 2 ? 1 : 0];
  if (!live) {  // nothing to show for this player: how to pair, and the last event
    label(g, 4, 20, m.pairing ? "Hold the controller's pair" : "Pairing: hold the robot");
    label(g, 4, 28, m.pairing ? "button until it flashes fast" : "button 2 s, or type: pair");
    if (m.note && m.note[0]) label(g, 4, 36, m.note);
  } else {
    stick(g, 13, 23, s.lx, s.ly, s.buttons & kPadLS);
    stick(g, 114, 23, s.rx, s.ry, s.buttons & kPadRS);
    trigger(g, 28, s.lt);
    trigger(g, 95, s.rt);
    key(g, 35, 9, 11, "LB", s.buttons & kPadLB);
    key(g, 47, 9, 9, "V", s.buttons & kPadView);
    key(g, 57, 9, 9, "X", s.buttons & kPadXbox);  // the Xbox button
    key(g, 67, 9, 9, "M", s.buttons & kPadMenu);
    key(g, 79, 9, 11, "RB", s.buttons & kPadRB);
    // D-pad
    key(g, 43, 19, 7, "", s.buttons & kPadUp);
    key(g, 36, 25, 7, "", s.buttons & kPadLeft);
    key(g, 50, 25, 7, "", s.buttons & kPadRight);
    key(g, 43, 31, 7, "", s.buttons & kPadDown);
    // A B X Y
    key(g, 79, 19, 7, "Y", s.buttons & kPadY);
    key(g, 72, 25, 7, "X", s.buttons & kPadX);
    key(g, 86, 25, 7, "B", s.buttons & kPadB);
    key(g, 79, 31, 7, "A", s.buttons & kPadA);
  }

  // ---- simulated wheels
  label(g, 0, 46, "L");
  wheel(g, 5, 58, m.wheels.left);
  label(g, 66, 46, "R");
  wheel(g, 71, 57, m.wheels.right);

  // ---- safety + distance
  if (m.rangeMm == 0xFFFF) snprintf(buf, sizeof(buf), "%s far", m.range);
  else if (m.rangeMm >= 0) snprintf(buf, sizeof(buf), "%s %dcm", m.range, (m.rangeMm + 5) / 10);
  else snprintf(buf, sizeof(buf), "%s", m.range);
  char line[64];
  snprintf(line, sizeof(line), "SIM %s%s", m.safety, m.forwardBlocked ? " NO-FWD" : "");
  label(g, 0, 55, line);
  label(g, 127 - u8g2_GetStrWidth(g, buf), 55, buf);
  // ---- link quality + mode
  if (live) snprintf(line, sizeof(line), "%u/s gap %ums", (unsigned)m.rate, (unsigned)m.maxGapMs);
  else line[0] = 0;
  label(g, 0, 63, line);
  snprintf(buf, sizeof(buf), "mode:%s", m.mode);
  label(g, 127 - u8g2_GetStrWidth(g, buf), 63, buf);
}

}  // namespace robot
