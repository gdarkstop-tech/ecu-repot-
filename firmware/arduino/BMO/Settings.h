#pragma once
// Settings kept in flash (NVS namespace "bmo18settings", as in V18). No other NVS data is touched;
// keys no longer used (vad, spi, heal) are left as they are.
#include <Preferences.h>

enum Lang : int { LANG_AUTO, LANG_EN, LANG_AR };
static const char* const kArabicVoices[] = {"fahad", "sultan", "lulwa"};
static const int kArabicVoiceDefault = 3;  // 3 = the gateway's choice

struct BmoSettings {
  int lang = LANG_AUTO, volume = 65, arVoice = kArabicVoiceDefault;
  int autoReset = 60;   // full screen restart every N seconds (0 = off)
  int driveSpeed = 50;  // top wheel power in percent
  int screenMHz = 1;    // screen clock: 1 (proven on this robot's wires), 2 or 4 (SCREENSPEED, to try)
};
static BmoSettings cfg;

static void loadSettings() {
  Preferences p;
  if (!p.begin("bmo18settings", true)) return;  // no namespace yet: defaults
  cfg.lang = constrain(p.getInt("lang", LANG_AUTO), 0, 2);
  cfg.volume = constrain(p.getInt("volume", 65), 0, 100);
  cfg.arVoice = constrain(p.getInt("arvoice", kArabicVoiceDefault), 0, 3);
  cfg.autoReset = constrain(p.getInt("areset", 60), 0, 600);
  cfg.driveSpeed = constrain(p.getInt("speed", 50), 20, 100);
  int mhz = p.getInt("screenmhz", 1);  // a new key: the old "spi" key is left alone
  cfg.screenMHz = mhz == 2 || mhz == 4 ? mhz : 1;
  p.end();
}

static void saveSettings() {
  Preferences p;
  if (!p.begin("bmo18settings", false)) return;
  p.putInt("lang", cfg.lang);
  p.putInt("volume", cfg.volume);
  p.putInt("arvoice", cfg.arVoice);
  p.putInt("areset", cfg.autoReset);
  p.putInt("speed", cfg.driveSpeed);
  p.putInt("screenmhz", cfg.screenMHz);
  p.end();
}

static const char* langName(int l) { return l == LANG_EN ? "English" : l == LANG_AR ? "Arabic" : "Auto"; }
static const char* langCode(int l) { return l == LANG_EN ? "en" : l == LANG_AR ? "ar" : "auto"; }
static const char* arVoiceName(int v) { return v >= 0 && v < 3 ? kArabicVoices[v] : "default"; }
// X-Robot-Voice: Arabic voice names are ignored by the gateway for English answers (voice Troy).
static const char* voiceHeader() { return cfg.lang == LANG_EN ? "troy" : cfg.arVoice < 3 ? kArabicVoices[cfg.arVoice] : ""; }
