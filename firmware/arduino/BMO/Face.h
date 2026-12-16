#pragma once
// BMO's face on the mint screen and the message area under it (3 lines, English or Arabic).
// Nothing here fills big areas: a face change redraws the old shapes in mint, then the new ones.
#if BMO_ARABIC_TEXT
#include <U8g2lib.h>  // only for its Arabic font (Library Manager: "U8g2" by oliver)
static const lgfx::U8g2font arabicFont(u8g2_font_unifont_t_arabic);
#endif

static const char* const faceNames[31] = {
    "neutral", "happy", "sad", "angry", "laughing", "love", "confused", "surprised", "sleepy", "sleeping",
    "listening", "thinking", "speaking", "muted", "excited", "scared", "bored", "celebrating", "disappointed",
    "offline", "wink", "curious", "proud", "shy", "worried", "silly", "focused", "calm", "grumpy", "embarrassed",
    "friendly"};
enum : int { F_NEUTRAL = 0, F_HAPPY = 1, F_SAD = 2, F_LISTENING = 10, F_THINKING = 11, F_SPEAKING = 12, F_MUTED = 13, F_OFFLINE = 19 };

// The gateway's emotions (docs/PROTOCOL.md) to faces; unknown ones look happy.
static int faceForEmotion(const String& e) {
  for (int i = 0; i < 31; i++)
    if (e == faceNames[i]) return i;
  static const char* const extra[][2] = {{"idle", "neutral"}, {"playful", "silly"}, {"starstruck", "excited"},
                                         {"dizzy", "confused"}, {"crying", "sad"}, {"annoyed", "grumpy"},
                                         {"mischievous", "wink"}, {"cool", "calm"}, {"laugh", "laughing"},
                                         {"surprise", "surprised"}};
  for (auto& m : extra)
    if (e == m[0]) return faceForEmotion(m[1]);
  return F_HAPPY;
}

struct FaceLook {
  int f = -1;           // -1: nothing drawn
  bool closed = false;  // blinking
  int talk = -1;        // speaking: the mouth open 0..3 with the voice (-1: the face's own mouth)
  int cloud = 0;        // thinking: 0..3 bubbles of a thought cloud
  bool operator==(const FaceLook& o) const { return f == o.f && closed == o.closed && talk == o.talk && cloud == o.cloud; }
  bool operator!=(const FaceLook& o) const { return !(*this == o); }
};
static FaceLook faceShown;
static TextSlot faceTitle;

static int eyeHeight(int f) {
  if (f == 8 || f == 9 || f == 18 || f == 25) return 5;  // sleepy, sleeping, disappointed, silly
  if (f == 7 || f == 14 || f == 15) return 38;           // surprised, excited, scared
  return 26;
}

static void faceEyes(const FaceLook& k, bool erase) {  // erase = the same shapes in mint
  if (k.f < 0) return;
  const int f = k.f;
  const uint16_t ink = erase ? MINT : INK, shine = erase ? MINT : WHITE;
  for (int i = 0; i < 2; i++) {
    int x = i ? 305 : 175, eh = (k.closed || (f == 20 && i == 1)) ? 3 : eyeHeight(f);
    G->fillRoundRect(x - 13, 132 - eh, 26, eh * 2, eh < 12 ? eh : 12, ink);
    if (eh > 10) G->fillCircle(x + 4, 123, 5, shine);
    if (f == 3 || f == 28) G->drawLine(x - 22, 92 + (i ? 0 : 10), x + 22, 92 + (i ? 10 : 0), ink);  // brows
  }
}

static void faceMouth(const FaceLook& k, bool erase) {
  if (k.f < 0) return;
  const int f = k.f;
  const uint16_t ink = erase ? MINT : INK;
  if (k.talk >= 0) {  // talking: small shapes, so a change takes ~40 ms between two sound refills
    if (k.talk == 0) G->fillRoundRect(222, 225, 36, 6, 3, ink);
    else G->fillEllipse(240, 228, 14 + k.talk * 3, 3 + k.talk * 3, ink);
    return;
  }
  if (f == 4 || f == 7 || f == 12 || f == 14 || f == 15 || f == 25) G->fillEllipse(240, 223, 27, f == 12 ? 12 : 18, ink);
  else if (f == 2 || f == 18 || f == 23 || f == 28 || f == 29)
    for (int i = -28; i <= 28; i += 2) G->fillCircle(240 + i, 231 - (28 - abs(i)) / 3, 3, ink);  // frown
  else if (f == 11 || f == 13 || f == 19) G->fillRoundRect(218, 223, 44, 6, 3, ink);                // flat
  else
    for (int i = -28; i <= 28; i += 2) G->fillCircle(240 + i, 216 + (28 - abs(i)) / 3, 3, ink);  // smile
}

static void faceCheeks(const FaceLook& k, bool erase) {
  if (k.f == 5 || k.f == 22 || k.f == 29) {
    G->fillCircle(145, 174, 12, erase ? MINT : PINK);
    G->fillCircle(335, 174, 12, erase ? MINT : PINK);
  }
}

// Thinking: bubbles rise from BMO's head into a cloud (1: small, 2: bigger, 3: the cloud).
static void faceCloud(int level, bool erase) {
  uint16_t c = erase ? MINT : WHITE, dot = erase ? MINT : INK;
  if (level >= 1) G->fillCircle(352, 96, 4, c);
  if (level >= 2) G->fillCircle(372, 76, 7, c);
  if (level >= 3) {
    G->fillCircle(402, 56, 12, c);
    G->fillCircle(424, 48, 16, c);
    G->fillCircle(446, 56, 12, c);
    G->fillRoundRect(398, 54, 52, 16, 8, c);
    for (int i = 0; i < 3; i++) G->fillCircle(412 + i * 12, 56, 2, dot);
  }
}

static void faceShapes(const FaceLook& k, bool erase) {
  faceEyes(k, erase);
  faceMouth(k, erase);
  faceCheeks(k, erase);
  faceCloud(k.cloud, erase);
}

static void faceSet(const FaceLook& want) {  // draws only the parts that change
  if (want == faceShown) return;
  if (want.f != faceShown.f) {
    faceShapes(faceShown, true);
    faceShapes(want, false);
    faceTitle.set(want.f >= 0 ? faceNames[want.f] : "", INK, MINT);
  } else {
    if (want.closed != faceShown.closed) {
      faceEyes(faceShown, true);
      faceEyes(want, false);
    }
    if (want.talk != faceShown.talk) {
      faceMouth(faceShown, true);
      faceMouth(want, false);
    }
    if (want.cloud != faceShown.cloud) {
      if (want.cloud < faceShown.cloud) faceCloud(faceShown.cloud, true);
      faceCloud(want.cloud, false);
    }
  }
  faceShown = want;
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

// rtl: the text is right-to-left in visual order (the gateway's display.long_text).
static void msgShow(String text, bool rtl = false) {
  bool arabic = false;
  for (unsigned i = 0; i < text.length(); i++) arabic |= (uint8_t)text[i] >= 128;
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
