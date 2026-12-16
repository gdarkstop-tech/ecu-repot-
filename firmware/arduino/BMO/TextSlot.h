#pragma once
// Text that is replaced cheaply (included after label(): Display.h, tests/game_draw_test.cpp).
// Old letters are erased by drawing them again in the background colour. When only some letters
// change ("Moves 12" -> "Moves 13"), only those are erased and drawn: every letter costs the
// 1 MHz screen about 4 ms (2 ms of it just to open its drawing windows), so redrawing a whole
// score line each time made the games stutter.
struct TextSlot {
  int16_t x = 0, y = 0;
  uint8_t size = 2;
  String shown;
  uint16_t color = 0;
  void place(int px, int py, int psize) { x = px; y = py; size = psize; }
  void erase(uint16_t bg) { if (shown.length()) label(x, y, shown, size, bg); shown = ""; }
  void redraw() { if (shown.length()) label(x, y, shown, size, color); }
  static bool plain(const String& t) {  // one byte = one letter 6 x size wide (Font0, ASCII)
    for (unsigned i = 0; i < t.length(); i++)
      if ((uint8_t)t.c_str()[i] >= 128 || t.c_str()[i] < 32) return false;
    return true;
  }
  void set(const String& text, uint16_t c, uint16_t bg) {
    if (text == shown && c == color) return;
    if (c != color || !shown.length() || !plain(text) || !plain(shown)) {
      erase(bg);
      shown = text;
      color = c;
      redraw();
      return;
    }
    unsigned n = text.length() > shown.length() ? text.length() : shown.length();
    for (unsigned i = 0; i < n; i++) {
      char was = i < shown.length() ? shown.c_str()[i] : ' ', now = i < text.length() ? text.c_str()[i] : ' ';
      if (was == now) continue;
      int cx = x + (int)i * 6 * size;
      if (was != ' ') label(cx, y, String(was), size, bg);
      if (now != ' ') label(cx, y, String(now), size, c);
    }
    shown = text;
  }
};
