#pragma once
// Pure logic, no Arduino calls: unit-tested on a PC (tests/logic_test.cpp). Follows docs/PROTOCOL.md.
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace bmo {

// ---------------------------------------------------------------- conversation token (ctx)
// "ctx" present -> replace; present but empty/invalid (> 3000 chars, not base64url) -> clear; absent -> keep.
enum class CtxAction { Keep, Replace, Clear };

inline bool isBase64UrlChar(char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
         c == '=';
}

inline CtxAction ctxAction(bool present, const char* value) {
  if (!present) return CtxAction::Keep;
  size_t n = value ? strlen(value) : 0;
  if (n == 0 || n > 3000) return CtxAction::Clear;
  for (size_t i = 0; i < n; i++)
    if (!isBase64UrlChar(value[i])) return CtxAction::Clear;
  return CtxAction::Replace;
}

// ---------------------------------------------------------------- audio
// "audio/L16;rate=24000;channels=1" -> 1 and *rate; other types -> 0; stereo or odd rate -> -1.
inline int parseL16(const char* contentType, uint32_t* rate) {
  if (!contentType) return 0;
  const char* p = contentType;
  while (*p == ' ') p++;
  const char* want = "audio/l16";
  for (size_t i = 0; want[i]; i++) {
    char c = p[i];
    if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    if (c != want[i]) return 0;
  }
  uint32_t r = 16000, ch = 1;
  const char* s = p + 9;
  while ((s = strchr(s, ';')) != nullptr) {
    s++;
    while (*s == ' ') s++;
    if (!strncmp(s, "rate=", 5)) r = (uint32_t)strtoul(s + 5, nullptr, 10);
    else if (!strncmp(s, "channels=", 9)) ch = (uint32_t)strtoul(s + 9, nullptr, 10);
  }
  if (ch != 1 || r < 8000 || r > 48000) return -1;
  if (rate) *rate = r;
  return 1;
}

// The robot sends its token only to a relative /v1/... path on the same gateway.
inline bool safeAudioPath(const char* p) {
  if (!p || strncmp(p, "/v1/", 4) != 0) return false;
  size_t n = strlen(p);
  if (n > 1023 || strstr(p, "..")) return false;
  for (size_t i = 0; i < n; i++) {
    char c = p[i];
    bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '/' || c == '_' ||
              c == '.' || c == '-';
    if (!ok) return false;
  }
  return true;
}

// ---------------------------------------------------------------- photo by voice
// Only these exact phrases of the transcript (never the AI's answer) take a photo.
// Case, spaces and final punctuation (. ! ? ، ؟) are ignored.
inline bool isCameraCommand(const char* transcript) {
  if (!transcript) return false;
  char buf[96];
  size_t n = strlen(transcript);
  if (n >= sizeof(buf)) return false;
  size_t start = 0;
  while (start < n && (transcript[start] == ' ' || transcript[start] == '\t')) start++;
  size_t len = 0;
  for (size_t i = start; i < n; i++) {
    char c = transcript[i];
    if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    buf[len++] = c;
  }
  buf[len] = 0;
  for (;;) {  // strip trailing spaces and punctuation, ASCII and Arabic (UTF-8 D8 9F / D8 8C)
    if (len && (buf[len - 1] == ' ' || buf[len - 1] == '.' || buf[len - 1] == '!' || buf[len - 1] == '?' ||
                buf[len - 1] == ',')) {
      buf[--len] = 0;
    } else if (len >= 2 && (uint8_t)buf[len - 2] == 0xD8 &&
               ((uint8_t)buf[len - 1] == 0x9F || (uint8_t)buf[len - 1] == 0x8C)) {
      len -= 2;
      buf[len] = 0;
    } else {
      break;
    }
  }
  static const char* const kPhrases[] = {
      "take a picture", "take a photo", "take my picture", "take my photo", "bmo take a picture",
      "bmo, take a picture", "bmo take a photo", "bmo, take a photo",
      "\xd8\xb5\xd9\x88\xd8\xb1\xd9\x86\xd9\x8a",                                      // صورني
      "\xd8\xae\xd8\xaf \xd8\xb5\xd9\x88\xd8\xb1\xd8\xa9",                              // خد صورة
      "\xd8\xae\xd8\xb0 \xd8\xb5\xd9\x88\xd8\xb1\xd8\xa9",                              // خذ صورة
      "\xd8\xa7\xd9\x84\xd8\xaa\xd9\x82\xd8\xb7 \xd8\xb5\xd9\x88\xd8\xb1\xd8\xa9",      // التقط صورة
      "\xd8\xa7\xd9\x84\xd8\xaa\xd9\x82\xd8\xb7 \xd9\x84\xd9\x8a \xd8\xb5\xd9\x88\xd8\xb1\xd8\xa9",  // التقط لي صورة
  };
  for (const char* phrase : kPhrases)
    if (!strcmp(buf, phrase)) return true;
  return false;
}

// ---------------------------------------------------------------- words in what the child said
// Whole words only: "made" is not "mad", and Arabic "\xd9\x85\xd8\xa7\xd8\xaa" (died) is not inside
// "\xd9\x85\xd8\xb9\xd9\x84\xd9\x88\xd9\x85\xd8\xa7\xd8\xaa" (information). An Arabic word may start with
// a prefix (wa-, fa-, bi-, li-, al-, ya ...). ASCII letters are compared lower-case.
inline bool wordEdge(const char* t, size_t n, size_t i, bool after) {
  if (after ? i >= n : i == 0) return true;
  uint8_t c = (uint8_t)t[after ? i : i - 1];
  if (c < 128) return !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '\'');
  const uint8_t* p = (const uint8_t*)t + (after ? i : i - 2);  // Arabic comma, semicolon, question mark
  return (after ? i + 1 < n : i >= 2) && p[0] == 0xD8 && (p[1] == 0x8C || p[1] == 0x9B || p[1] == 0x9F);
}
inline bool hasWord(const char* t, const char* w) {
  size_t n = strlen(t), m = strlen(w);
  static const char* const kPrefix[] = {"\xd9\x88", "\xd9\x81", "\xd8\xa8", "\xd9\x84", "\xd8\xa7\xd9\x84", "\xd9\x88\xd8\xa7\xd9\x84", "\xd8\xa8\xd8\xa7\xd9\x84", "\xd9\x81\xd8\xa7\xd9\x84", "\xd9\x84\xd9\x84", "\xd9\x8a\xd8\xa7"};  // و ف ب ل ال وال بال فال لل يا
  for (const char* p = strstr(t, w); p; p = strstr(p + 1, w)) {
    size_t i = (size_t)(p - t);
    if (!wordEdge(t, n, i + m, true)) continue;
    if (wordEdge(t, n, i, false)) return true;
    for (const char* pre : kPrefix) {
      size_t k = strlen(pre);
      if (i >= k && !memcmp(t + i - k, pre, k) && wordEdge(t, n, i - k, false)) return true;
    }
  }
  return false;
}
inline bool hasAny(const char* t, const char* const* words) {
  for (; *words; words++)
    if (hasWord(t, *words)) return true;
  return false;
}
inline void lowerAscii(const char* in, char* out, size_t cap) {
  size_t i = 0;
  for (; in && in[i] && i + 1 < cap; i++) out[i] = (in[i] >= 'A' && in[i] <= 'Z') ? char(in[i] - 'A' + 'a') : in[i];
  out[i] = 0;
}

// The face for what the child said (English, Arabic, Egyptian), or nullptr: then the AI's own
// emotion is used. Checked in this order: rude words, fear, sadness, love, surprise, laughter, joy.
inline const char* moodFromWords(const char* said) {
  static const char* const k_angry[] = {
      "stupid",
      "idiot",
      "i hate you",
      "hate you",
      "shut up",
      "dumb",
      "\xd8\xba\xd8\xa8\xd9\x8a",  // غبي
      "\xd8\xba\xd8\xa8\xd9\x8a\xd8\xa9",  // غبية
      "\xd8\xa8\xd9\x83\xd8\xb1\xd9\x87\xd9\x83",  // بكرهك
      "\xd8\xa7\xd9\x83\xd8\xb1\xd9\x87\xd9\x83",  // اكرهك
      "\xd8\xa3\xd9\x83\xd8\xb1\xd9\x87\xd9\x83",  // أكرهك
      "\xd8\xa7\xd8\xb3\xd9\x83\xd8\xaa",  // اسكت
      "\xd8\xa7\xd8\xae\xd8\xb1\xd8\xb3",  // اخرس
      "\xd8\xad\xd9\x85\xd8\xa7\xd8\xb1",  // حمار
      nullptr};
  static const char* const k_scared[] = {
      "scared",
      "afraid",
      "monster",
      "ghost",
      "nightmare",
      "frightened",
      "\xd8\xae\xd8\xa7\xd9\x8a\xd9\x81",  // خايف
      "\xd8\xae\xd8\xa7\xd9\x8a\xd9\x81\xd8\xa9",  // خايفة
      "\xd8\xa8\xd8\xae\xd8\xa7\xd9\x81",  // بخاف
      "\xd8\xb9\xd9\x81\xd8\xb1\xd9\x8a\xd8\xaa",  // عفريت
      "\xd9\x83\xd8\xa7\xd8\xa8\xd9\x88\xd8\xb3",  // كابوس
      "\xd9\x85\xd8\xb1\xd8\xb9\xd9\x88\xd8\xa8",  // مرعوب
      nullptr};
  static const char* const k_sad[] = {
      "sad",
      "sick",
      "died",
      "dead",
      "hurt",
      "hurts",
      "cry",
      "crying",
      "cried",
      "lonely",
      "lost my",
      "miss my",
      "bad day",
      "upset",
      "unhappy",
      "\xd8\xb2\xd8\xb9\xd9\x84\xd8\xa7\xd9\x86",  // زعلان
      "\xd8\xb2\xd8\xb9\xd9\x84\xd8\xa7\xd9\x86\xd8\xa9",  // زعلانة
      "\xd8\xb2\xd8\xb9\xd9\x84\xd8\xa7\xd9\x86\xd9\x87",  // زعلانه
      "\xd8\xad\xd8\xb2\xd9\x8a\xd9\x86",  // حزين
      "\xd8\xad\xd8\xb2\xd9\x8a\xd9\x86\xd8\xa9",  // حزينة
      "\xd8\xad\xd8\xb2\xd9\x8a\xd9\x86\xd9\x87",  // حزينه
      "\xd8\xaa\xd8\xb9\xd8\xa8\xd8\xa7\xd9\x86",  // تعبان
      "\xd8\xaa\xd8\xb9\xd8\xa8\xd8\xa7\xd9\x86\xd8\xa9",  // تعبانة
      "\xd8\xaa\xd8\xb9\xd8\xa8\xd8\xa7\xd9\x86\xd9\x87",  // تعبانه
      "\xd9\x85\xd8\xb1\xd9\x8a\xd8\xb6",  // مريض
      "\xd9\x85\xd8\xb1\xd9\x8a\xd8\xb6\xd8\xa9",  // مريضة
      "\xd9\x85\xd8\xa7\xd8\xaa",  // مات
      "\xd9\x85\xd8\xa7\xd8\xaa\xd8\xaa",  // ماتت
      "\xd8\xa8\xd8\xb9\xd9\x8a\xd8\xb7",  // بعيط
      "\xd8\xb9\xd9\x8a\xd8\xb7\xd8\xaa",  // عيطت
      "\xd8\xa8\xd9\x83\xd9\x8a\xd8\xaa",  // بكيت
      "\xd9\x88\xd8\xad\xd9\x8a\xd8\xaf",  // وحيد
      "\xd9\x85\xd8\xb6\xd8\xa7\xd9\x8a\xd9\x82",  // مضايق
      "\xd9\x85\xd8\xb6\xd8\xa7\xd9\x8a\xd9\x82\xd8\xa9",  // مضايقة
      "\xd9\x85\xd8\xb6\xd8\xa7\xd9\x8a\xd9\x82\xd9\x87",  // مضايقه
      "\xd9\x88\xd8\xad\xd8\xb4 \xd8\xa7\xd9\x88\xd9\x8a",  // وحش اوي
      "\xd8\xb2\xd9\x87\xd9\x82\xd8\xa7\xd9\x86",  // زهقان
      nullptr};
  static const char* const k_love[] = {
      "i love you",
      "love you",
      "my best friend",
      "\xd8\xa8\xd8\xad\xd8\xa8\xd9\x83",  // بحبك
      "\xd8\xa7\xd8\xad\xd8\xa8\xd9\x83",  // احبك
      "\xd8\xa3\xd8\xad\xd8\xa8\xd9\x83",  // أحبك
      "\xd8\xad\xd8\xa8\xd9\x8a\xd8\xa8\xd9\x8a",  // حبيبي
      "\xd8\xad\xd8\xa8\xd9\x8a\xd8\xa8\xd8\xaa\xd9\x8a",  // حبيبتي
      "\xd8\xa8\xd9\x85\xd9\x88\xd8\xaa \xd9\x81\xd9\x8a\xd9\x83",  // بموت فيك
      nullptr};
  static const char* const k_surprised[] = {
      "surprise",
      "guess what",
      "wow",
      "can you believe",
      "no way",
      "\xd9\x85\xd9\x81\xd8\xa7\xd8\xac\xd8\xa3\xd8\xa9",  // مفاجأة
      "\xd9\x85\xd9\x81\xd8\xa7\xd8\xac\xd8\xa7\xd8\xa9",  // مفاجاة
      "\xd9\x85\xd9\x81\xd8\xa7\xd8\xac\xd8\xa3\xd9\x87",  // مفاجأه
      "\xd9\x85\xd9\x81\xd8\xa7\xd8\xac\xd8\xa7\xd9\x87",  // مفاجاه
      "\xd9\x85\xd9\x81\xd8\xa7\xd8\xac\xd8\xa6\xd8\xa9",  // مفاجئة
      "\xd8\xaa\xd8\xae\xd9\x8a\xd9\x84",  // تخيل
      "\xd8\xaa\xd8\xae\xd9\x8a\xd9\x84\xd9\x8a",  // تخيلي
      "\xd9\x88\xd8\xa7\xd9\x88",  // واو
      "\xd9\x85\xd8\xb4 \xd9\x87\xd8\xaa\xd8\xb5\xd8\xaf\xd9\x82",  // مش هتصدق
      "\xd8\xa8\xd8\xac\xd8\xaf",  // بجد
      nullptr};
  static const char* const k_laughing[] = {
      "haha",
      "hahaha",
      "joke",
      "funny",
      "lol",
      "\xd9\x87\xd9\x87\xd9\x87",  // ههه
      "\xd9\x87\xd9\x87\xd9\x87\xd9\x87",  // هههه
      "\xd9\x86\xd9\x83\xd8\xaa\xd8\xa9",  // نكتة
      "\xd9\x86\xd9\x83\xd8\xaa\xd9\x87",  // نكته
      "\xd8\xa8\xd8\xb6\xd8\xad\xd9\x83",  // بضحك
      "\xd8\xb6\xd8\xad\xd9\x83\xd9\x86\xd9\x8a",  // ضحكني
      nullptr};
  static const char* const k_happy[] = {
      "happy",
      "great",
      "awesome",
      "yay",
      "i won",
      "we won",
      "gift",
      "present",
      "birthday",
      "love it",
      "good news",
      "excited",
      "nice",
      "cool",
      "fun",
      "\xd9\x85\xd8\xa8\xd8\xb3\xd9\x88\xd8\xb7",  // مبسوط
      "\xd9\x85\xd8\xa8\xd8\xb3\xd9\x88\xd8\xb7\xd8\xa9",  // مبسوطة
      "\xd9\x85\xd8\xa8\xd8\xb3\xd9\x88\xd8\xb7\xd9\x87",  // مبسوطه
      "\xd9\x81\xd8\xb1\xd8\xad\xd8\xa7\xd9\x86",  // فرحان
      "\xd9\x81\xd8\xb1\xd8\xad\xd8\xa7\xd9\x86\xd8\xa9",  // فرحانة
      "\xd9\x81\xd8\xb1\xd8\xad\xd8\xa7\xd9\x86\xd9\x87",  // فرحانه
      "\xd8\xb3\xd8\xb9\xd9\x8a\xd8\xaf",  // سعيد
      "\xd8\xb3\xd8\xb9\xd9\x8a\xd8\xaf\xd8\xa9",  // سعيدة
      "\xd8\xb3\xd8\xb9\xd9\x8a\xd8\xaf\xd9\x87",  // سعيده
      "\xd9\x87\xd8\xaf\xd9\x8a\xd8\xa9",  // هدية
      "\xd9\x87\xd8\xaf\xd9\x8a\xd9\x87",  // هديه
      "\xd8\xb9\xd9\x8a\xd8\xaf \xd9\x85\xd9\x8a\xd9\x84\xd8\xa7\xd8\xaf",  // عيد ميلاد
      "\xd9\x83\xd8\xb3\xd8\xa8\xd8\xaa",  // كسبت
      "\xd9\x86\xd8\xac\xd8\xad\xd8\xaa",  // نجحت
      "\xd8\xad\xd9\x84\xd9\x88",  // حلو
      "\xd8\xad\xd9\x84\xd9\x88\xd8\xa9",  // حلوة
      "\xd8\xac\xd9\x85\xd9\x8a\xd9\x84",  // جميل
      "\xd8\xac\xd9\x85\xd9\x8a\xd9\x84\xd8\xa9",  // جميلة
      "\xd8\xb1\xd8\xa7\xd8\xa6\xd8\xb9",  // رائع
      "\xd8\xaa\xd8\xad\xd9\x81\xd8\xa9",  // تحفة
      "\xd8\xaa\xd8\xad\xd9\x81\xd9\x87",  // تحفه
      "\xd9\x8a\xd8\xa7 \xd8\xb3\xd9\x84\xd8\xa7\xd9\x85",  // يا سلام
      nullptr};
  struct Mood { const char* face; const char* const* words; };
  static const Mood kMoods[] = {{"angry", k_angry}, {"scared", k_scared}, {"sad", k_sad}, {"love", k_love}, {"surprised", k_surprised}, {"laughing", k_laughing}, {"happy", k_happy}};
  char t[512];
  lowerAscii(said, t, sizeof(t));
  for (const Mood& m : kMoods)
    if (hasAny(t, m.words)) return m.face;
  return nullptr;
}

// What the child asked BMO to do, from the words: 100 + game number (Games.h: 1 XO, 2 Chess,
// 3 4 in a Row, 4 Ping Pong, 5 Snake, 6 Memory, 7 Reversi, 8 Breakout, 9 Math Quiz, 10 Puzzle 15),
// 50 show the photos, 51 the secret photo, 99 any game ("I'm bored, open a game"), 0 nothing.
// A game needs a "play" / "open" word and its name (or the word "game").
enum : int { VC_NONE = 0, VC_PHOTOS = 50, VC_SECRET = 51, VC_ANY_GAME = 99, VC_GAME = 100 };  // 99: "open a game"
inline int voiceCommand(const char* said) {
  static const char* const kPlay[] = {
      "play",
      "open",
      "let's play",
      "lets play",
      "start",
      "\xd8\xa7\xd9\x84\xd8\xb9\xd8\xa8",  // العب
      "\xd8\xa5\xd9\x84\xd8\xb9\xd8\xa8",  // إلعب
      "\xd9\x86\xd9\x84\xd8\xb9\xd8\xa8",  // نلعب
      "\xd9\x8a\xd9\x84\xd8\xa7 \xd9\x86\xd9\x84\xd8\xb9\xd8\xa8",  // يلا نلعب
      "\xd8\xb4\xd8\xba\xd9\x84",  // شغل
      "\xd8\xb4\xd8\xba\xd9\x91\xd9\x84",  // شغّل
      "\xd8\xa7\xd9\x81\xd8\xaa\xd8\xad",  // افتح
      nullptr};
  static const char* const kPhotos[] = {
      "photos",
      "pictures",
      "my photos",
      "my pictures",
      "gallery",
      "\xd8\xa7\xd9\x84\xd8\xb5\xd9\x88\xd8\xb1",  // الصور
      "\xd8\xb5\xd9\x88\xd8\xb1\xd9\x8a",  // صوري
      "\xd8\xa7\xd9\x84\xd8\xa3\xd9\x84\xd8\xa8\xd9\x88\xd9\x85",  // الألبوم
      "\xd8\xa7\xd9\x84\xd8\xa7\xd9\x84\xd8\xa8\xd9\x88\xd9\x85",  // الالبوم
      nullptr};
  static const char* const kShow[] = {
      "show",
      "open",
      "see",
      "\xd9\x88\xd8\xb1\xd9\x91\xd9\x8a\xd9\x86\xd9\x8a",  // ورّيني
      "\xd9\x88\xd8\xb1\xd9\x8a\xd9\x86\xd9\x8a",  // وريني
      "\xd8\xa7\xd8\xb9\xd8\xb1\xd8\xb6",  // اعرض
      "\xd8\xa7\xd9\x81\xd8\xaa\xd8\xad",  // افتح
      "\xd8\xb4\xd9\x88\xd9\x81",  // شوف
      "\xd8\xb9\xd8\xa7\xd9\x8a\xd8\xb2 \xd8\xa7\xd8\xb4\xd9\x88\xd9\x81",  // عايز اشوف
      nullptr};
  static const char* const kSecret[] = {
      "secret",
      "\xd8\xa7\xd9\x84\xd8\xb3\xd8\xb1\xd9\x8a\xd8\xa9",  // السرية
      "\xd8\xa7\xd9\x84\xd8\xb3\xd8\xb1\xd9\x8a\xd9\x87",  // السريه
      "\xd8\xb3\xd8\xb1\xd9\x8a\xd8\xa9",  // سرية
      "\xd8\xb3\xd8\xb1\xd9\x8a\xd9\x87",  // سريه
      "\xd8\xa7\xd9\x84\xd8\xb3\xd8\xb1\xd9\x8a",  // السري
      nullptr};
  static const char* const kGame1[] = {
      "tic tac toe",
      "tic-tac-toe",
      "xo",
      "x o",
      "\xd8\xa7\xd9\x83\xd8\xb3 \xd8\xa7\xd9\x88",  // اكس او
      "\xd8\xa5\xd9\x83\xd8\xb3 \xd8\xa3\xd9\x88",  // إكس أو
      "\xd8\xa7\xd9\x83\xd8\xb3 \xd8\xa3\xd9\x88",  // اكس أو
      "\xd8\xa5\xd9\x83\xd8\xb3 \xd8\xa7\xd9\x88",  // إكس او
      "\xd8\xa7\xd9\x83\xd8\xb3",  // اكس
      "\xd8\xa5\xd9\x83\xd8\xb3",  // إكس
      nullptr};
  static const char* const kGame2[] = {
      "chess",
      "\xd8\xb4\xd8\xb7\xd8\xb1\xd9\x86\xd8\xac",  // شطرنج
      "\xd8\xa7\xd9\x84\xd8\xb4\xd8\xb7\xd8\xb1\xd9\x86\xd8\xac",  // الشطرنج
      nullptr};
  static const char* const kGame3[] = {
      "connect four",
      "connect 4",
      "four in a row",
      "4 in a row",
      "\xd8\xa7\xd8\xb1\xd8\xa8\xd8\xb9\xd8\xa9 \xd9\x81\xd9\x8a \xd8\xb5\xd9\x81",  // اربعة في صف
      "\xd8\xa3\xd8\xb1\xd8\xa8\xd8\xb9\xd8\xa9 \xd9\x81\xd9\x8a \xd8\xb5\xd9\x81",  // أربعة في صف
      "\xd9\xa4 \xd9\x81\xd9\x8a \xd8\xb5\xd9\x81",  // ٤ في صف
      "\xd9\x83\xd9\x88\xd9\x86\xd9\x83\xd8\xaa \xd9\x81\xd9\x88\xd8\xb1",  // كونكت فور
      nullptr};
  static const char* const kGame4[] = {
      "ping pong",
      "pong",
      "\xd8\xa8\xd9\x8a\xd9\x86\xd8\xac \xd8\xa8\xd9\x88\xd9\x86\xd8\xac",  // بينج بونج
      "\xd8\xa8\xd9\x86\xd8\xac \xd8\xa8\xd9\x88\xd9\x86\xd8\xac",  // بنج بونج
      "\xd8\xa8\xd9\x8a\xd9\x86\xd8\xba \xd8\xa8\xd9\x88\xd9\x86\xd8\xba",  // بينغ بونغ
      "\xd8\xaa\xd9\x86\xd8\xb3",  // تنس
      nullptr};
  static const char* const kGame5[] = {
      "snake",
      "\xd8\xb3\xd9\x86\xd9\x8a\xd9\x83",  // سنيك
      "\xd8\xa7\xd9\x84\xd8\xab\xd8\xb9\xd8\xa8\xd8\xa7\xd9\x86",  // الثعبان
      "\xd8\xab\xd8\xb9\xd8\xa8\xd8\xa7\xd9\x86",  // ثعبان
      "\xd8\xa7\xd9\x84\xd8\xaa\xd8\xb9\xd8\xa8\xd8\xa7\xd9\x86",  // التعبان
      "\xd8\xaa\xd8\xb9\xd8\xa8\xd8\xa7\xd9\x86",  // تعبان
      nullptr};
  static const char* const kGame6[] = {
      "memory",
      "\xd9\x85\xd9\x8a\xd9\x85\xd9\x88\xd8\xb1\xd9\x8a",  // ميموري
      "\xd8\xa7\xd9\x84\xd8\xb0\xd8\xa7\xd9\x83\xd8\xb1\xd8\xa9",  // الذاكرة
      "\xd8\xb0\xd8\xa7\xd9\x83\xd8\xb1\xd8\xa9",  // ذاكرة
      "\xd8\xa7\xd9\x84\xd8\xb0\xd8\xa7\xd9\x83\xd8\xb1\xd9\x87",  // الذاكره
      nullptr};
  static const char* const kGame7[] = {
      "reversi",
      "othello",
      "\xd8\xb1\xd9\x8a\xd9\x81\xd9\x8a\xd8\xb1\xd8\xb3\xd9\x8a",  // ريفيرسي
      "\xd8\xb9\xd8\xb7\xd9\x8a\xd9\x84",  // عطيل
      "\xd8\xa3\xd9\x88\xd8\xab\xd9\x8a\xd9\x84\xd9\x88",  // أوثيلو
      "\xd8\xa7\xd9\x88\xd8\xab\xd9\x8a\xd9\x84\xd9\x88",  // اوثيلو
      nullptr};
  static const char* const kGame8[] = {
      "breakout",
      "brick",
      "\xd8\xa8\xd8\xb1\xd9\x8a\xd9\x83 \xd8\xa7\xd9\x88\xd8\xaa",  // بريك اوت
      "\xd8\xa8\xd8\xb1\xd9\x8a\xd9\x83 \xd8\xa3\xd9\x88\xd8\xaa",  // بريك أوت
      "\xd8\xa7\xd9\x84\xd8\xb7\xd9\x88\xd8\xa8",  // الطوب
      nullptr};
  static const char* const kGame9[] = {
      "math",
      "maths",
      "\xd8\xb1\xd9\x8a\xd8\xa7\xd8\xb6\xd9\x8a\xd8\xa7\xd8\xaa",  // رياضيات
      "\xd8\xa7\xd9\x84\xd8\xb1\xd9\x8a\xd8\xa7\xd8\xb6\xd9\x8a\xd8\xa7\xd8\xaa",  // الرياضيات
      "\xd8\xa7\xd9\x84\xd8\xad\xd8\xb3\xd8\xa7\xd8\xa8",  // الحساب
      "\xd8\xad\xd8\xb3\xd8\xa7\xd8\xa8",  // حساب
      nullptr};
  static const char* const kGame10[] = {
      "puzzle",
      "\xd8\xa8\xd8\xa7\xd8\xb2\xd9\x84",  // بازل
      "\xd8\xa7\xd9\x84\xd8\xa8\xd8\xa7\xd8\xb2\xd9\x84",  // البازل
      "\xd8\xa7\xd9\x84\xd9\x84\xd8\xba\xd8\xb2",  // اللغز
      "\xd9\x84\xd8\xba\xd8\xb2",  // لغز
      nullptr};
  static const char* const* kGames[10] = {kGame1, kGame2, kGame3, kGame4, kGame5, kGame6, kGame7, kGame8, kGame9, kGame10};
  static const char* const kAnyGame[] = {
      "game",
      "a game",
      "games",
      "something",
      "\xd9\x84\xd8\xb9\xd8\xa8\xd8\xa9",  // لعبة
      "\xd9\x84\xd8\xb9\xd8\xa8\xd9\x87",  // لعبه
      "\xd8\xa7\xd9\x84\xd9\x84\xd8\xb9\xd8\xa8\xd8\xa9",  // اللعبة
      "\xd8\xa7\xd9\x84\xd9\x84\xd8\xb9\xd8\xa8\xd9\x87",  // اللعبه
      "\xd8\xa3\xd9\x8a \xd9\x84\xd8\xb9\xd8\xa8\xd8\xa9",  // أي لعبة
      "\xd8\xa7\xd9\x8a \xd9\x84\xd8\xb9\xd8\xa8\xd8\xa9",  // اي لعبة
      "\xd8\xa3\xd9\x84\xd8\xb9\xd8\xa7\xd8\xa8",  // ألعاب
      "\xd8\xa7\xd9\x84\xd8\xb9\xd8\xa7\xd8\xa8",  // العاب
      nullptr};
  char t[512];
  lowerAscii(said, t, sizeof(t));
  if (hasAny(t, kSecret) && (hasAny(t, kPhotos) || strstr(t, "photo") || strstr(t, "picture") || strstr(t, "\xd8\xb5\xd9\x88\xd8\xb1"))) return VC_SECRET;
  if (hasAny(t, kPlay)) {
    for (int g = 1; g <= 10; g++)
      if (hasAny(t, kGames[g - 1])) return VC_GAME + g;
    if (hasAny(t, kAnyGame)) return VC_ANY_GAME;
  }
  if (hasAny(t, kPhotos) && hasAny(t, kShow)) return VC_PHOTOS;
  return VC_NONE;
}

// ---------------------------------------------------------------- front distance (VL53L0X)
// status = RangeStatus (255 = I2C error). Nothing in range (status 4) = CLEAR, keep driving;
// too close, or a weak reading that is near = BLOCKED; a broken sensor = INVALID.
enum class RangeVerdict { Clear, Blocked, Invalid };

inline RangeVerdict classifyRange(uint8_t status, uint16_t mm, bool wasBlocked, uint16_t stopMM = 200,
                                  uint16_t releaseMM = 220) {
  switch (status) {
    case 4: return RangeVerdict::Clear;      // nothing in front within the sensor's range
    case 3: return RangeVerdict::Blocked;    // closer than the sensor's minimum distance
    case 0:
      if (mm == 0 || mm <= stopMM) return RangeVerdict::Blocked;
      if (mm >= releaseMM) return RangeVerdict::Clear;
      return wasBlocked ? RangeVerdict::Blocked : RangeVerdict::Clear;  // 2 cm hysteresis
    case 1:                                  // noisy (sigma) or weak (signal) reading:
    case 2:                                  // clear only if it says far away
      return (mm != 0xFFFF && mm >= releaseMM) ? RangeVerdict::Clear : RangeVerdict::Blocked;
    default: return RangeVerdict::Invalid;   // hardware fail, I2C error
  }
}

// ---------------------------------------------------------------- driving
// Left stick: Y forward/back, X steering. Dead zone, then -125..125 (scaled by SPEED later).
inline int axisDuty(int a) {
  if (a > -6500 && a < 6500) return 0;
  long v = (long)a * 125 / 32768;
  return v > 125 ? 125 : (v < -125 ? -125 : (int)v);
}

struct DriveMix {
  int left, right;
  bool forwardBlocked;  // the request was refused because something is close in front
};

// frontBlocked (a valid reading that is too close): only reverse is allowed (the sensor looks forward).
inline DriveMix mixDrive(int stickX, int stickY, bool frontBlocked) {
  int throttle = axisDuty(-stickY), steer = axisDuty(stickX);
  int l = throttle + steer, r = throttle - steer;
  l = l > 125 ? 125 : (l < -125 ? -125 : l);
  r = r > 125 ? 125 : (r < -125 ? -125 : r);
  DriveMix m{l, r, false};
  if (frontBlocked && (l > 0 || r > 0)) m = DriveMix{0, 0, true};
  return m;
}

// ---------------------------------------------------------------- Xbox controller (BLE firmware 5.x)
// Input report, 16+ bytes: LX LY RX RY (16-bit, centre 32768), LT RT, hat (1..8, 0 = centre),
// 15 buttons, byte 15 bit 0 = Share. Extra bytes after these are ignored.
struct PadReport {
  int x, y, rx, ry;
  uint8_t hat;
  uint16_t buttons;
};

inline bool parseXboxReport(const uint8_t* p, size_t n, PadReport& out) {
  if (!p || n < 16 || n > 64 || (p[12] & 15) > 8) return false;
  auto u16 = [&](int i) { return (int)(p[i] | (p[i + 1] << 8)); };
  out.x = u16(0) - 32768;
  out.y = u16(2) - 32768;
  out.rx = u16(4) - 32768;
  out.ry = u16(6) - 32768;
  out.hat = p[12] & 15;
  out.buttons = (uint16_t)((u16(13) & 0x7fff) | ((p[15] & 1) ? 0x8000 : 0));  // bit 15 = Share
  return true;
}

// ---------------------------------------------------------------- end of speech
// Fed the mean level of each 20 ms microphone block; the first 10 blocks measure the room.
class SpeechEnd {
 public:
  enum Result { Continue, Ended, NoSpeech };
  int floorLevel = 0, peakLevel = 0;
  int startRun = 3;      // loud 20 ms blocks in a row that count as speech (hands-free uses more)
  int voicedBlocks = 0;  // blocks with speech-level sound after it started
  bool speechSeen = false;

  Result update(int level) {
    blocks++;
    if (level > peakLevel) peakLevel = level;
    if (blocks <= kCalBlocks) {
      calSum += level;
      if (blocks == kCalBlocks) floorLevel = (int)(calSum / kCalBlocks);
      return Continue;
    }
    int start = floorLevel * 4 > kMinStart ? floorLevel * 4 : kMinStart;
    int keep = floorLevel * 5 / 2 > kMinKeep ? floorLevel * 5 / 2 : kMinKeep;
    if (!speechSeen) {
      loudRun = level > start ? loudRun + 1 : 0;
      if (loudRun >= startRun) speechSeen = true;        // 60 ms of clear speech (startRun 3)
      else if (blocks >= kNoSpeechBlocks) return NoSpeech; // 4 s without speech
      return Continue;
    }
    if (level >= keep) voicedBlocks++;
    quietRun = level < keep ? quietRun + 1 : 0;
    if (quietRun >= kQuietBlocks && blocks >= kMinBlocks) return Ended;
    return Continue;
  }

 private:
  static constexpr int kCalBlocks = 10, kQuietBlocks = 50, kMinBlocks = 50, kNoSpeechBlocks = 200;  // 1.0 s of quiet ends it
  static constexpr int kMinStart = 180, kMinKeep = 110;
  int blocks = 0, loudRun = 0, quietRun = 0;
  long calSum = 0;
};

// ---------------------------------------------------------------- text lines
// Splits text into lines no wider than maxWidth (measure(text, len) = pixels). Right-to-left text
// is already in visual order, so its lines are built from the end of the string.
struct Span {
  int start, len;
};

template <typename Measure>
int wrapLines(const char* s, bool rtl, int maxWidth, Measure measure, Span* out, int maxLines) {
  int n = (int)strlen(s), lines = 0;
  if (!rtl) {
    int pos = 0;
    while (pos < n && lines < maxLines) {
      while (pos < n && s[pos] == ' ') pos++;
      if (pos >= n) break;
      int end = pos, lastFit = -1;
      while (end <= n) {
        if (end == n || s[end] == ' ') {
          if (measure(s + pos, end - pos) <= maxWidth || lastFit < 0) lastFit = end;
          else break;
          if (end == n) break;
        }
        end++;
      }
      out[lines++] = Span{pos, lastFit - pos};
      pos = lastFit;
    }
    return lines;
  }
  int end = n;
  while (end > 0 && lines < maxLines) {
    while (end > 0 && s[end - 1] == ' ') end--;
    if (end <= 0) break;
    int start = end, lastFit = -1;
    while (start >= 0) {
      if (start == 0 || s[start - 1] == ' ') {
        if (measure(s + start, end - start) <= maxWidth || lastFit < 0) lastFit = start;
        else break;
        if (start == 0) break;
      }
      start--;
    }
    out[lines++] = Span{lastFit, end - lastFit};
    end = lastFit;
  }
  return lines;
}

// ---------------------------------------------------------------- base64 (the speech test's audio)
// Returns the bytes written, or -1 for a bad character or a too small buffer.
inline long base64Decode(const char* src, size_t len, uint8_t* dst, size_t cap) {
  auto val = [](char c) -> int {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
  };
  size_t out = 0;
  uint32_t acc = 0;
  int bits = 0;
  for (size_t i = 0; i < len; i++) {
    char c = src[i];
    if (c == '=') break;
    int v = val(c);
    if (v < 0) return -1;
    acc = (acc << 6) | (uint32_t)v;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      if (out >= cap) return -1;
      dst[out++] = (uint8_t)(acc >> bits);
    }
  }
  return (long)out;
}

}  // namespace bmo
