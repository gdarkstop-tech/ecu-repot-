#include "hw_settings.h"

#include <Preferences.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace robot {

namespace {
const char* kNs = "robot";  // NVS namespace

void copy(char* dst, size_t cap, const char* src) {
  strncpy(dst, src ? src : "", cap - 1);
  dst[cap - 1] = 0;
}

bool parseInt(const char* v, long lo, long hi, long& out) {
  if (!v || !*v) return false;
  char* end = nullptr;
  long n = strtol(v, &end, 10);
  if (*end != 0 || n < lo || n > hi) return false;
  out = n;
  return true;
}

// Private (RFC 1918) IPv4 hosts may use plain http:// for local development only.
bool isPrivateHost(const char* host, size_t len) {
  char h[40];
  if (len >= sizeof(h)) return false;
  memcpy(h, host, len);
  h[len] = 0;
  int a, b, c, d;
  if (sscanf(h, "%d.%d.%d.%d", &a, &b, &c, &d) != 4) return false;
  return a == 10 || (a == 192 && b == 168) || (a == 172 && b >= 16 && b <= 31);
}
}  // namespace

bool SettingsStore::isSecret(const char* key) {
  return strcmp(key, "wifi_pass") == 0 || strcmp(key, "device_token") == 0;
}

bool SettingsStore::isValidGatewayUrl(const char* url) {
  if (!url || !*url) return true;  // empty = not configured
  size_t n = strlen(url);
  if (n > 128) return false;
  for (size_t i = 0; i < n; i++) {
    if (url[i] <= ' ' || url[i] > '~') return false;  // no spaces / control / non-ASCII
  }
  if (strncmp(url, "https://", 8) == 0) return n > 8;
  if (strncmp(url, "http://", 7) == 0) {
    const char* host = url + 7;
    size_t hl = strcspn(host, ":/");
    return isPrivateHost(host, hl);
  }
  return false;
}

bool SettingsStore::load(Settings& s) {
  Preferences p;
  if (!p.begin(kNs, true)) return false;  // namespace may not exist yet: defaults stay
  p.getString("wifi_ssid", s.wifiSsid, sizeof(s.wifiSsid));
  p.getString("wifi_pass", s.wifiPass, sizeof(s.wifiPass));
  p.getString("gw_url", s.gatewayUrl, sizeof(s.gatewayUrl));
  p.getString("dev_token", s.deviceToken, sizeof(s.deviceToken));
  if (p.isKey("lang")) p.getString("lang", s.lang, sizeof(s.lang));
  s.childAge = p.getUChar("age", s.childAge);
  s.volume = p.getUChar("volume", s.volume);
  s.micGain = p.getUChar("mic_gain", s.micGain);
  if (p.isKey("oled_drv")) p.getString("oled_drv", s.oledDriver, sizeof(s.oledDriver));
  if (p.isKey("mic_ch")) p.getString("mic_ch", s.micChannel, sizeof(s.micChannel));
  s.speaker = p.getBool("spk", s.speaker);
  s.lightScreen = p.getBool("scr_light", s.lightScreen);
  s.motion = p.getBool("motion", s.motion);
  s.servo = p.getBool("servo", s.servo);
  s.servoMin = p.getUChar("srv_min", s.servoMin);
  s.servoMax = p.getUChar("srv_max", s.servoMax);
  s.servoHome = p.getUChar("srv_home", s.servoHome);
  s.maxSpeed = p.getUChar("max_speed", s.maxSpeed);
  s.obstacleMm = p.getUShort("obst_mm", s.obstacleMm);
  if (p.isKey("mot_inv")) p.getString("mot_inv", s.motorInvert, sizeof(s.motorInvert));
  // Stored limits are re-checked: an inconsistent set falls back to the safe defaults.
  if (s.servoMin >= s.servoMax || s.servoMax > 180 || s.servoHome < s.servoMin || s.servoHome > s.servoMax) {
    Settings d;
    s.servoMin = d.servoMin;
    s.servoMax = d.servoMax;
    s.servoHome = d.servoHome;
  }
  p.end();
  return true;
}

bool SettingsStore::set(Settings& s, const char* key, const char* v, char* err, size_t errLen) {
  auto fail = [&](const char* code) {
    snprintf(err, errLen, "%s", code);
    return false;
  };
  Preferences p;
  if (!p.begin(kNs, false)) return fail("nvs_unavailable");
  bool ok = true;
  long n = 0;
  size_t len = strlen(v);
  if (strcmp(key, "wifi_ssid") == 0) {
    if (len > 32) ok = fail("ssid_too_long");
    else { copy(s.wifiSsid, sizeof(s.wifiSsid), v); p.putString("wifi_ssid", v); }
  } else if (strcmp(key, "wifi_pass") == 0) {
    if (len != 0 && (len < 8 || len > 63)) ok = fail("wifi_pass_len_8_63");
    else { copy(s.wifiPass, sizeof(s.wifiPass), v); p.putString("wifi_pass", v); }
  } else if (strcmp(key, "gateway_url") == 0) {
    if (!isValidGatewayUrl(v)) ok = fail("https_required");
    else {
      copy(s.gatewayUrl, sizeof(s.gatewayUrl), v);
      size_t l = strlen(s.gatewayUrl);
      while (l > 0 && s.gatewayUrl[l - 1] == '/') s.gatewayUrl[--l] = 0;  // no trailing slash
      p.putString("gw_url", s.gatewayUrl);
    }
  } else if (strcmp(key, "device_token") == 0) {
    bool charsOk = true;
    for (size_t i = 0; i < len; i++) {
      char c = v[i];
      if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
            c == '.'))
        charsOk = false;
    }
    if (len != 0 && (len < 16 || len > 128 || !charsOk)) ok = fail("bad_token_format");
    else { copy(s.deviceToken, sizeof(s.deviceToken), v); p.putString("dev_token", v); }
  } else if (strcmp(key, "lang") == 0) {
    if (strcmp(v, "auto") && strcmp(v, "en") && strcmp(v, "ar")) ok = fail("lang_auto_en_ar");
    else { copy(s.lang, sizeof(s.lang), v); p.putString("lang", v); }
  } else if (strcmp(key, "child_age") == 0) {
    if (!parseInt(v, 3, 12, n)) ok = fail("age_3_12");
    else { s.childAge = (uint8_t)n; p.putUChar("age", s.childAge); }
  } else if (strcmp(key, "volume") == 0) {
    if (!parseInt(v, 0, 100, n)) ok = fail("volume_0_100");
    else { s.volume = (uint8_t)n; p.putUChar("volume", s.volume); }
  } else if (strcmp(key, "mic_gain") == 0) {
    if (!parseInt(v, 1, 32, n)) ok = fail("mic_gain_1_32");
    else { s.micGain = (uint8_t)n; p.putUChar("mic_gain", s.micGain); }
  } else if (strcmp(key, "oled_driver") == 0) {
    if (strcmp(v, "sh1106") && strcmp(v, "ssd1306")) ok = fail("oled_sh1106_ssd1306");
    else { copy(s.oledDriver, sizeof(s.oledDriver), v); p.putString("oled_drv", v); }
  } else if (strcmp(key, "speaker") == 0) {
    if (strcmp(v, "on") && strcmp(v, "off")) ok = fail("speaker_on_off");
    else { s.speaker = strcmp(v, "on") == 0; p.putBool("spk", s.speaker); }
  } else if (strcmp(key, "screen") == 0) {
    if (strcmp(v, "light") && strcmp(v, "dark")) ok = fail("screen_light_dark");
    else { s.lightScreen = strcmp(v, "light") == 0; p.putBool("scr_light", s.lightScreen); }
  } else if (strcmp(key, "mic_channel") == 0) {
    if (strcmp(v, "left") && strcmp(v, "right")) ok = fail("mic_left_right");
    else { copy(s.micChannel, sizeof(s.micChannel), v); p.putString("mic_ch", v); }
  } else if (strcmp(key, "motion") == 0 || strcmp(key, "servo") == 0) {
    bool motion = strcmp(key, "motion") == 0;
    if (strcmp(v, "on") && strcmp(v, "off")) ok = fail(motion ? "motion_on_off" : "servo_on_off");
    else if (motion) { s.motion = strcmp(v, "on") == 0; p.putBool("motion", s.motion); }
    else { s.servo = strcmp(v, "on") == 0; p.putBool("servo", s.servo); }
  } else if (strcmp(key, "servo_min") == 0 || strcmp(key, "servo_max") == 0 || strcmp(key, "servo_home") == 0) {
    uint8_t lo = s.servoMin, hi = s.servoMax, home = s.servoHome;
    if (!parseInt(v, 0, 180, n)) ok = fail("deg_0_180");
    else {
      if (key[6] == 'm' && key[7] == 'i') lo = (uint8_t)n;
      else if (key[6] == 'm') hi = (uint8_t)n;
      else home = (uint8_t)n;
      // home must stay inside the limits; widen/narrow the limits first, then move home
      if (lo >= hi) ok = fail("servo_min_lt_max");
      else if (home < lo || home > hi) ok = fail("servo_home_in_limits");
      else {
        s.servoMin = lo;
        s.servoMax = hi;
        s.servoHome = home;
        p.putUChar("srv_min", lo);
        p.putUChar("srv_max", hi);
        p.putUChar("srv_home", home);
      }
    }
  } else if (strcmp(key, "max_speed") == 0) {
    if (!parseInt(v, 20, 100, n)) ok = fail("max_speed_20_100");
    else { s.maxSpeed = (uint8_t)n; p.putUChar("max_speed", s.maxSpeed); }
  } else if (strcmp(key, "obstacle_mm") == 0) {
    if (!parseInt(v, 50, 1000, n)) ok = fail("obstacle_mm_50_1000");
    else { s.obstacleMm = (uint16_t)n; p.putUShort("obst_mm", s.obstacleMm); }
  } else if (strcmp(key, "motor_invert") == 0) {
    if (strcmp(v, "none") && strcmp(v, "left") && strcmp(v, "right") && strcmp(v, "both"))
      ok = fail("invert_none_left_right_both");
    else { copy(s.motorInvert, sizeof(s.motorInvert), v); p.putString("mot_inv", v); }
  } else {
    ok = fail("unknown_key");
  }
  p.end();
  return ok;
}

}  // namespace robot
