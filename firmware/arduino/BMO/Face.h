#pragma once
// BMO's face on the mint screen, and the message area under it (3 lines, English or Arabic).
// At 1 MHz the screen sends ~40,000 pixels a second, so nothing here fills big areas: a face
// change erases the old shapes by drawing them again in mint, then draws the new ones.
#if BMO_ARABIC_TEXT
#include <U8g2lib.h>  // only for its Arabic font (Library Manager: "U8g2" by oliver)
static const lgfx::U8g2font arabicFont(u8g2_font_unifont_t_arabic);
#endif

static const char* const faceNames[31] = {
    "neutral", "happy", "sad", "angry", "laughing", "love", "confused", "surprised", "sleepy", "sleeping",
    "listening", "thinking", "speaking", "muted", "excited", "scared", "bored", "celebrating", "disappointed",
    "offline", "wink", "curious", "proud", "shy", "worried", "silly", "focused", "calm", "grumpy", "embarrassed",
    "friendly"};
enum : int { F_NEUTRAL = 0, F_HAPPY = 1, F_SAD = 2, F_LISTENING = 10, F_THINKING = 11, F_SPEAKING = 12,
             F_MUTED = 13, F_OFFLINE = 19 };

// The gateway's emotions (docs/PROTOCOL.md) to these faces; unknown ones look happy.
static int faceForEmotion(const String& e) {
  for (int i = 0; i < 31; i++)
    if (e == faceNames[i]) return i;
  static const char* const extra[][2] = {{"idle", "neutral"},     {"playful", "silly"},  {"starstruck", "excited"},
                                         {"dizzy", "confused"},   {"crying", "sad"},     {"annoyed", "grumpy"},
                                         {"mischievous", "wink"}, {"cool", "calm"},      {"laugh", "laughing"},
                                         {"surprise", "surprised"}};
  for (auto& m : extra)
    if (e == m[0]) return faceForEmotion(m[1]);
  return F_HAPPY;
}

struct FaceLook {
  int f = -1;           // -1: nothing drawn
  bool closed = false;  // blinking
  bool operator==(const FaceLook& o) const { return f == o.f && closed == o.closed; }
  bool operator!=(const FaceLook& o) const { return !(*this == o); }
};
static FaceLook faceShown;
static TextSlot faceTitle;

static int eyeHeight(int f) {
  if (f == 8 || f == 9 || f == 18 || f == 25) return 5;  // sleepy, sleeping, disappointed, silly
  if (f == 7 || f == 14 || f == 15) return 38;           // surprised, excited, scared
  return 26;
}

// Draws the eyes, or erases them (same shapes in mint).
static void faceEyes(const FaceLook& k, bool erase) {
  if (k.f < 0) return;
  const int f = k.f;
  const uint16_t ink = erase ? MINT : INK, shine = erase ? MINT : WHITE;
  for (int i = 0; i < 2; i++) {
    int x = i ? 305 : 175;
    int eh = (k.closed || (f == 20 && i == 1)) ? 3 : eyeHeight(f);
    G->fillRoundRect(x - 13, 132 - eh, 26, eh * 2, eh < 12 ? eh : 12, ink);
    if (eh > 10) G->fillCircle(x + 4, 123, 5, shine);
    if (f == 3 || f == 28) G->drawLine(x - 22, 92 + (i ? 0 : 10), x + 22, 92 + (i ? 10 : 0), ink);  // brows
  }
}

// Mouth and cheeks.
static void faceMouth(const FaceLook& k, bool erase) {
  if (k.f < 0) return;
  const int f = k.f;
  const uint16_t ink = erase ? MINT : INK, cheek = erase ? MINT : PINK;
  if (f == 4 || f == 7 || f == 12 || f == 14 || f == 15 || f == 25) {
    G->fillEllipse(240, 223, 27, f == 12 ? 12 : 18, ink);  // open mouth
  } else if (f == 2 || f == 18 || f == 23 || f == 28 || f == 29) {
    for (int i = -28; i <= 28; i += 2) G->fillCircle(240 + i, 231 - (28 - abs(i)) / 3, 3, ink);  // frown
  } else if (f == 11 || f == 13 || f == 19) {
    G->fillRoundRect(218, 223, 44, 6, 3, ink);  // flat
  } else {
    for (int i = -28; i <= 28; i += 2) G->fillCircle(240 + i, 216 + (28 - abs(i)) / 3, 3, ink);  // smile
  }
  if (f == 5 || f == 22 || f == 29) {
    G->fillCircle(145, 174, 12, cheek);
    G->fillCircle(335, 174, 12, cheek);
  }
}

static void faceShapes(const FaceLook& k, bool erase) {
  faceEyes(k, erase);
  faceMouth(k, erase);
}

static void faceSet(const FaceLook& want) {
  if (want == faceShown) return;
  if (want.f == faceShown.f) {  // only blinking
    faceEyes(faceShown, true);
    faceEyes(want, false);
    faceShown = want;
    return;
  }
  faceShapes(faceShown, true);
  faceShapes(want, false);
  faceShown = want;
  faceTitle.set(want.f >= 0 ? faceNames[want.f] : "", INK, MINT);
}

// ---------------------------------------------------------------- message area (y 262..318)
struct MsgLine {
  String text;
  int16_t x = 0, y = 0;
  bool arabic = false;
};
static MsgLine msgLines[3];
static int msgCount = 0;

static void useMsgFont(bool arabic) {
#if BMO_ARABIC_TEXT
  if (arabic) {
    G->setFont(&arabicFont);
    G->setTextSize(1);
    return;
  }
#endif
  (void)arabic;
  G->setFont(&fonts::Font0);
  G->setTextSize(2);
}

static void drawMsgLine(const MsgLine& m, uint16_t color) {
  useMsgFont(m.arabic);
  G->setTextColor(color);
  G->drawString(m.text, m.x, m.y);
}

static void msgErase() {
  for (int i = 0; i < msgCount; i++) drawMsgLine(msgLines[i], MINT);
  msgCount = 0;
}
static void msgRedraw() {
  for (int i = 0; i < msgCount; i++) drawMsgLine(msgLines[i], INK);
}

static bool hasNonAscii(const String& s) {
  for (unsigned i = 0; i < s.length(); i++)
    if ((uint8_t)s[i] >= 128) return true;
  return false;
}

// rtl: the text is right-to-left in visual order (the gateway's display.long_text).
static void msgShow(String text, bool rtl = false) {
  bool arabic = hasNonAscii(text);
#if !BMO_ARABIC_TEXT
  if (arabic) {
    text = "(Arabic answer: see Serial Monitor)";
    arabic = rtl = false;
  }
#endif
  msgErase();
  if (!text.length()) return;
  useMsgFont(arabic);
  bmo::Span spans[3];
  auto measure = [](const char* s, int len) {
    String t;
    t.concat(s, len);
    return (int)G->textWidth(t);
  };
  int n = bmo::wrapLines(text.c_str(), rtl, 464, measure, spans, 3);
  for (int i = 0; i < n; i++) {
    MsgLine& m = msgLines[i];
    m.text = "";
    m.text.concat(text.c_str() + spans[i].start, spans[i].len);
    m.arabic = arabic;
    m.y = 262 + i * 19;
    useMsgFont(arabic);
    m.x = rtl ? 472 - (int)G->textWidth(m.text) : 8;
    drawMsgLine(m, INK);
  }
  msgCount = n;
}
