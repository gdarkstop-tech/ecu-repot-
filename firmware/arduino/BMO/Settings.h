#pragma once
// Settings kept in flash (NVS namespace "bmo18settings", the same one V18 used, so language
// and volume carry over). Only this namespace is written; no other NVS data is touched.
#include <Preferences.h>

enum Lang : int { LANG_AUTO = 0, LANG_EN = 1, LANG_AR = 2 };
static const char* const kArabicVoices[] = {"fahad", "sultan", "lulwa"};  // Groq Orpheus Arabic
static const int kArabicVoiceDefault = 3;                                  // 3 = the gateway's choice

struct BmoSettings {
  int lang = LANG_AUTO;
  int volume = 65;                     // percent
  int arVoice = kArabicVoiceDefault;   // 0 fahad, 1 sultan, 2 lulwa, 3 gateway default
  int spiMHz = 1;                      // screen SPI clock; 1 MHz is the proven value
  bool vad = true;                     // stop listening when the child stops talking
  bool heal = true;                    // repaint the screen slowly in bands (fixes stray pixels)
  int autoReset = 60;                  // full screen restart every N seconds (0 = off)
  int driveSpeed = 50;                 // top wheel power in percent (50 = the V18/V19 limit)
};
static BmoSettings cfg;

static void loadSettings() {
  Preferences p;
  if (!p.begin("bmo18settings", true)) return;  // read-only; missing namespace = defaults
  cfg.lang = constrain(p.getInt("lang", LANG_AUTO), 0, 2);
  cfg.volume = constrain(p.getInt("volume", 65), 0, 100);
  cfg.arVoice = constrain(p.getInt("arvoice", kArabicVoiceDefault), 0, 3);
  cfg.spiMHz = constrain(p.getInt("spi", 1), 1, 20);
  cfg.vad = p.getBool("vad", true);
  cfg.heal = p.getBool("heal", true);
  cfg.autoReset = constrain(p.getInt("areset", 60), 0, 600);
  cfg.driveSpeed = constrain(p.getInt("speed", 50), 20, 100);
  p.end();
}

static void saveSettings() {
  Preferences p;
  if (!p.begin("bmo18settings", false)) return;
  p.putInt("lang", cfg.lang);
  p.putInt("volume", cfg.volume);
  p.putInt("arvoice", cfg.arVoice);
  p.putInt("spi", cfg.spiMHz);
  p.putBool("vad", cfg.vad);
  p.putBool("heal", cfg.heal);
  p.putInt("areset", cfg.autoReset);
  p.putInt("speed", cfg.driveSpeed);
  p.end();
}

static const char* langName(int l) { return l == LANG_EN ? "English" : l == LANG_AR ? "Arabic" : "Auto"; }
static const char* langCode(int l) { return l == LANG_EN ? "en" : l == LANG_AR ? "ar" : "auto"; }
static const char* arVoiceName(int v) { return v >= 0 && v < 3 ? kArabicVoices[v] : "default"; }

// X-Robot-Voice: the gateway uses a voice name only for its own language (Arabic names are
// ignored for an English answer, which then gets the gateway's English voice, Troy).
static const char* voiceHeader() {
  if (cfg.lang == LANG_EN) return "troy";
  return cfg.arVoice < 3 ? kArabicVoices[cfg.arVoice] : "";
}
