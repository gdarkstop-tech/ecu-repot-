#pragma once
// Pure logic with no Arduino or hardware calls, so it is unit-tested on a PC
// (firmware/arduino/tests/logic_test.cpp). Everything here follows docs/PROTOCOL.md.
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace bmo {

// ---------------------------------------------------------------- conversation token (ctx)
// Reply carries "ctx": present -> replace; present but empty/invalid (> 3000 chars or not
// base64url) -> clear; absent -> keep the one we have.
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
// "audio/L16;rate=24000;channels=1" -> 1 and *rate; other types -> 0; L16 that the robot
// cannot play (stereo, odd rate) -> -1.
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
// Only these exact phrases of the speech-to-text transcript (never the AI's answer) take a
// photo. Case, spaces and final punctuation (. ! ? ، ؟) are ignored.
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

// ---------------------------------------------------------------- front distance (VL53L0X)
// status = the sensor's RangeStatus (255 = I2C/driver error); mm = Adafruit readRangeResult()
// (0xFFFF when status is 4). Nothing within range ("phase fail", status 4) = CLEAR: the robot
// keeps driving. Too close, or a weak reading that is near, = BLOCKED. A broken sensor = INVALID.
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
// Left stick: Y forward/back, X steering. Dead zone, then at most 125/255 duty (~49 %).
inline int axisDuty(int a) {
  if (a > -6500 && a < 6500) return 0;
  long v = (long)a * 125 / 32768;
  return v > 125 ? 125 : (v < -125 ? -125 : (int)v);
}

struct DriveMix {
  int left, right;
  bool forwardBlocked;  // the request was refused because something is close in front
};

// frontBlocked: the front distance sensor has a VALID reading that is too close. Then only
// pure reverse (both wheels backwards or stopped) is allowed: the sensor looks forward only.
inline DriveMix mixDrive(int stickX, int stickY, bool frontBlocked) {
  int throttle = axisDuty(-stickY), steer = axisDuty(stickX);
  int l = throttle + steer, r = throttle - steer;
  l = l > 125 ? 125 : (l < -125 ? -125 : l);
  r = r > 125 ? 125 : (r < -125 ? -125 : r);
  DriveMix m{l, r, false};
  if (frontBlocked && (l > 0 || r > 0)) m = DriveMix{0, 0, true};
  return m;
}

// ---------------------------------------------------------------- Xbox 1708 / Series X|S (BLE firmware 5.x)
// HID input report 1, 16 bytes or more without the report id: LX LY RX RY (16-bit, centre 32768),
// LT RT (10-bit in 16), hat (1..8, 0 = centre), 15 buttons, then byte 15 (bit 0 = Share on
// Series X|S). Some controllers send more bytes after those 16: they are accepted and ignored
// (V19.2 accepted exactly 16 bytes, so such a controller connected but every report was dropped).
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
// Fed with the mean absolute level of each 20 ms block of the microphone. The first 10 blocks
// (200 ms, also discarded from the recording) measure the room's noise floor.
class SpeechEnd {
 public:
  enum Result { Continue, Ended, NoSpeech };
  int floorLevel = 0, peakLevel = 0;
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
      if (loudRun >= 3) speechSeen = true;               // 60 ms of clear speech
      else if (blocks >= kNoSpeechBlocks) return NoSpeech; // 4 s without speech
      return Continue;
    }
    quietRun = level < keep ? quietRun + 1 : 0;
    if (quietRun >= kQuietBlocks && blocks >= kMinBlocks) return Ended;
    return Continue;
  }

 private:
  static constexpr int kCalBlocks = 10, kQuietBlocks = 60, kMinBlocks = 50, kNoSpeechBlocks = 200;
  static constexpr int kMinStart = 180, kMinKeep = 110;
  int blocks = 0, loudRun = 0, quietRun = 0;
  long calSum = 0;
};

// ---------------------------------------------------------------- text lines
// Splits text into lines no wider than maxWidth. measure(text, len) gives a width in pixels.
// Left-to-right text: words from the start. Right-to-left text from the gateway is already in
// visual order (display.long_text), so its first words are at the END of the string: lines are
// built from the end, and each line is still a plain substring to draw left to right.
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
// Decodes standard base64 (A-Z a-z 0-9 + /, '=' padding). Returns the bytes written, or -1 for
// a bad character or a too small buffer.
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
