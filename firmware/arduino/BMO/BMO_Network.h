#pragma once
// Wi-Fi, the AI gateway (docs/PROTOCOL.md section 2) and the ESP32-CAM.
// All network work runs in one background task ("BMO-net", core 0); the main loop only starts
// a job and later receives its result, so the screen and buttons keep working meanwhile.
// The device token is the robot's own revocable gateway token (never an AI provider key); it is
// sent only to BMO_GATEWAY over verified HTTPS. TLS verification is never turned off.
#include <ArduinoJson.h>
#include <atomic>
#include "BmoLogic.h"

enum class NetJob : uint8_t { VoiceTurn, TextTurn, Photo, SpeechTest, Health };

struct NetRequest {
  NetJob job = NetJob::TextTurn;
  String text;          // TextTurn: the question; SpeechTest: "en" or "ar"
  size_t samples = 0;   // VoiceTurn: micPCM samples (16 kHz mono)
  String lang = "auto";
  String voice;
  String context;       // conversation token from the last reply
};

struct NetResult {
  NetJob job = NetJob::TextTurn;
  int status = 0, audioStatus = 0;
  String error;                 // short, for the screen and Serial
  bool ignore = false, rateLimited = false;
  String lang, text, emotion, transcript, display;
  bool displayRtl = false;
  bmo::CtxAction ctx = bmo::CtxAction::Keep;
  String context;
  int16_t* pcm = nullptr;       // PSRAM; the receiver takes it or frees it
  size_t samples = 0;
  uint32_t rate = 0;
  bool photo = false;
  uint8_t* jpeg = nullptr;      // PSRAM
  size_t jpegLen = 0;
};

static QueueHandle_t netResults = nullptr;
static std::atomic<bool> netBusy{false}, netCancelled{false};
static String conversationContext;  // main loop only
static uint32_t netCooldownUntil = 0;

static void freeResult(NetResult* r) {
  if (!r) return;
  if (r->pcm) heap_caps_free(r->pcm);
  if (r->jpeg) heap_caps_free(r->jpeg);
  delete r;
}

// Collects an HTTP body into PSRAM, up to a limit; stops when the job is cancelled.
class BoundedSink : public Stream {
 public:
  uint8_t* bytes = nullptr;
  size_t used = 0, cap;
  bool overflow = false;
  explicit BoundedSink(size_t c) : cap(c) { bytes = (uint8_t*)heap_caps_malloc(c, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
  ~BoundedSink() { if (bytes) heap_caps_free(bytes); }
  size_t write(uint8_t b) override { return write(&b, 1); }
  size_t write(const uint8_t* b, size_t n) override {
    if (!bytes || netCancelled || n > cap - used) {
      overflow = true;
      return 0;
    }
    memcpy(bytes + used, b, n);
    used += n;
    return n;
  }
  uint8_t* take() {  // hand the buffer over, shrunk to what was used
    uint8_t* p = bytes;
    bytes = nullptr;
    if (p && used) {
      uint8_t* q = (uint8_t*)heap_caps_realloc(p, used, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
      if (q) p = q;
    }
    return p;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
};

// ---------------------------------------------------------------- Wi-Fi
static bool wifiWasUp = false;

static void wifiStart() {
  if (!BMO_WIFI_SSID[0]) {
    Serial.println("WIFI: LocalConfig.h has no SSID (copy your filled LocalConfig.h into this folder)");
    return;
  }
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(BMO_WIFI_SSID, BMO_WIFI_PASSWORD);
  Serial.println("WIFI: connecting...");
}

// Call from the loop: reports connect/disconnect and starts the clock (TLS needs the date).
static void wifiWatch() {
  bool up = WiFi.status() == WL_CONNECTED;
  if (up && !wifiWasUp) {
    Serial.printf("WIFI CONNECTED | IP %s | RSSI %d dBm\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
    configTime(0, 0, "pool.ntp.org", "time.google.com");
  } else if (!up && wifiWasUp) {
    Serial.println("WIFI DISCONNECTED (reconnecting automatically)");
  }
  wifiWasUp = up;
}

// ---------------------------------------------------------------- gateway helpers
static String gatewayBase() {
  String base = BMO_GATEWAY;
  while (base.endsWith("/")) base.remove(base.length() - 1);
  return base;
}

static bool beginGateway(HTTPClient& h, WiFiClientSecure& tls, const String& path, uint32_t timeoutMs) {
  tls.setCACert(BMO_ROOTS);
  tls.setHandshakeTimeout(10);
  h.setConnectTimeout(6000);
  h.setTimeout(timeoutMs);
  h.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  h.setReuse(false);
  if (!h.begin(tls, gatewayBase() + path)) return false;
  h.addHeader("Authorization", String("Bearer ") + BMO_DEVICE_TOKEN);
  h.addHeader("X-Robot-Fw", BMO_VERSION);
  return true;
}

// The gateway's {"error": "<code>"} body, if it is small.
static String errorCode(HTTPClient& h) {
  int n = h.getSize();
  if (n <= 0 || n > 512) return "";
  JsonDocument d;
  if (deserializeJson(d, h.getString())) return "";
  return String((const char*)(d["error"] | ""));
}

static String httpProblem(int status, const String& code) {
  String c = code.length() ? " (" + code + ")" : "";
  if (status == 401 || status == 403) return "Token rejected: check BMO_DEVICE_TOKEN" + c;
  if (status == 415 || status == 400) return "Gateway refused the request" + c;
  if (status == 413) return "Recording too long" + c;
  if (status == 429) return "Free limit reached: wait a minute" + c;
  if (status >= 500) return "AI service error " + String(status) + c;
  if (status < 0) return String("Network: ") + HTTPClient::errorToString(status);
  return "HTTP " + String(status) + c;
}

static bool gatewayReady(NetResult& r) {
  if (WiFi.status() != WL_CONNECTED) r.error = "Wi-Fi offline";
  else if (!BMO_DEVICE_TOKEN[0]) r.error = "No device token in LocalConfig.h";
  else if (!gatewayBase().startsWith("https://")) r.error = "BMO_GATEWAY must start with https://";
  else if (time(nullptr) < 1700000000) r.error = "Clock not set yet (NTP): try again in a moment";
  else return true;
  return false;
}

// ---------------------------------------------------------------- camera (LAN only, HTTP)
static bool cameraConfigured() {
  return !strncmp(BMO_CAMERA_URL, "http://", 7) && strlen(BMO_CAMERA_PASSWORD) >= 12;
}

static String cameraBase() {
  String url = BMO_CAMERA_URL;
  while (url.endsWith("/")) url.remove(url.length() - 1);
  return url;
}

// POST /snapshot (camera stores one JPEG in its RAM), then GET /photo to show it on BMO.
static void capturePhoto(NetResult& r) {
  if (!cameraConfigured()) {
    r.error = "Camera not set: BMO_CAMERA_URL / BMO_CAMERA_PASSWORD";
    return;
  }
  if (WiFi.status() != WL_CONNECTED) {
    r.error = "Wi-Fi offline";
    return;
  }
  {
    WiFiClient c;
    HTTPClient h;
    h.setConnectTimeout(3000);
    h.setTimeout(8000);
    if (!h.begin(c, cameraBase() + "/snapshot")) {
      r.error = "Camera URL invalid";
      return;
    }
    h.addHeader("X-BMO-Camera-Key", BMO_CAMERA_PASSWORD);
    int s = h.POST("");
    h.end();
    Serial.printf("CAMERA snapshot HTTP %d\n", s);
    if (s != 200) {
      r.error = s == 401 ? "Camera password does not match" : s < 0 ? "Camera not reachable" : "Camera HTTP " + String(s);
      return;
    }
  }
  r.photo = true;
  if (netCancelled) return;
  WiFiClient c;
  HTTPClient h;
  h.setConnectTimeout(3000);
  h.setTimeout(8000);
  if (!h.begin(c, cameraBase() + "/photo")) return;
  h.addHeader("X-BMO-Camera-Key", BMO_CAMERA_PASSWORD);
  int s = h.GET();
  if (s == 404) Serial.println("CAMERA: no /photo endpoint - upload the V19 camera sketch to see photos on BMO");
  if (s != 200) {
    h.end();
    return;
  }
  BoundedSink jpg(300 * 1024);
  int got = h.writeToStream(&jpg);
  h.end();
  if (got > 0 && !jpg.overflow && jpg.used > 4 && jpg.bytes[0] == 0xFF && jpg.bytes[1] == 0xD8) {
    r.jpegLen = jpg.used;
    r.jpeg = jpg.take();
  }
}

// ---------------------------------------------------------------- reply audio
static void fetchAudio(const String& path, const String& format, uint32_t jsonRate, NetResult& r) {
  WiFiClientSecure tls;
  HTTPClient a;
  if (!beginGateway(a, tls, path, 20000)) {
    r.error = "Voice request failed to start";
    return;
  }
  const char* keys[] = {"Content-Type"};
  a.collectHeaders(keys, 1);
  int s = a.GET();
  r.audioStatus = s;
  String ct = a.header("Content-Type");
  Serial.printf("AI audio HTTP %d, %s\n", s, ct.c_str());
  if (s != 200) {
    String code = errorCode(a);
    a.end();
    r.error = s == 429 ? "Voice quota used up for today: answer shown as text"
                       : "Voice failed: " + httpProblem(s, code);
    return;
  }
  uint32_t rate = jsonRate ? jsonRate : 24000;
  int l16 = bmo::parseL16(ct.c_str(), &rate);
  bool wav = ct.indexOf("wav") >= 0;
  if (l16 < 0 || (l16 == 0 && !wav && format != "pcm_s16le")) {
    a.end();
    r.error = "Voice format not supported: " + ct;
    return;
  }
  BoundedSink audio(3 * 1024 * 1024);  // ~60 s at 24 kHz
  int got = a.writeToStream(&audio);
  a.end();
  if (netCancelled) return;
  if (got < 0 || audio.overflow || audio.used < 2) {
    r.error = audio.overflow ? "Voice answer too long" : "Voice download failed";
    return;
  }
  uint8_t* data = audio.bytes;
  size_t len = audio.used;
  uint16_t channels = 1;
  if (len >= 44 && !memcmp(data, "RIFF", 4) && !memcmp(data + 8, "WAVE", 4)) {  // WAV: find fmt + data
    bool fmtOk = false;
    size_t pos = 12, dataAt = 0, dataLen = 0;
    while (pos + 8 <= len) {
      uint32_t n = data[pos + 4] | (data[pos + 5] << 8) | (data[pos + 6] << 16) | ((uint32_t)data[pos + 7] << 24);
      if (n > len - pos - 8) n = len - pos - 8;
      if (!memcmp(data + pos, "fmt ", 4) && n >= 16) {
        uint16_t fmt = data[pos + 8] | (data[pos + 9] << 8), bits = data[pos + 22] | (data[pos + 23] << 8);
        channels = data[pos + 10] | (data[pos + 11] << 8);
        rate = data[pos + 12] | (data[pos + 13] << 8) | (data[pos + 14] << 16) | ((uint32_t)data[pos + 15] << 24);
        fmtOk = fmt == 1 && bits == 16 && (channels == 1 || channels == 2);
      } else if (!memcmp(data + pos, "data", 4)) {
        dataAt = pos + 8;
        dataLen = n;
        break;
      }
      pos += 8 + n + (n & 1);
    }
    if (!fmtOk || !dataAt) {
      r.error = "Voice WAV not supported";
      return;
    }
    memmove(data, data + dataAt, dataLen);
    len = dataLen;
  }
  if (rate < 8000 || rate > 48000) {
    r.error = "Voice sample rate not supported";
    return;
  }
  size_t samples = len / 2;
  if (channels == 2) {  // mix to mono in place
    int16_t* s16 = (int16_t*)data;
    samples /= 2;
    for (size_t i = 0; i < samples; i++) s16[i] = (int16_t)(((int32_t)s16[2 * i] + s16[2 * i + 1]) / 2);
  }
  audio.used = samples * 2;
  r.rate = rate;
  r.samples = samples;
  r.pcm = (int16_t*)audio.take();
}

// ---------------------------------------------------------------- one conversation turn
static void runTurn(const NetRequest& q, NetResult& r) {
  if (!gatewayReady(r)) return;
  bool text = q.job == NetJob::TextTurn;
  WiFiClientSecure tls;
  HTTPClient h;
  if (!beginGateway(h, tls, text ? "/v1/turns/text" : "/v1/turns", 30000)) {
    r.error = "Gateway request failed to start";
    return;
  }
  h.addHeader("X-Robot-Lang", q.lang);
  if (q.voice.length()) h.addHeader("X-Robot-Voice", q.voice);
  if (q.context.length()) h.addHeader("X-Robot-Context", q.context);
  int status;
  if (text) {
    JsonDocument d;
    d["text"] = q.text;
    d["lang"] = q.lang;
    String body;
    serializeJson(d, body);
    h.addHeader("Content-Type", "application/json");
    status = h.POST(body);
  } else {
    h.addHeader("Content-Type", "audio/L16;rate=16000;channels=1");
    status = h.POST((uint8_t*)micPCM, q.samples * 2);
  }
  r.status = status;
  Serial.printf("AI turn HTTP %d\n", status);
  if (status != 200) {
    String code = errorCode(h);
    h.end();
    r.error = httpProblem(status, code);
    r.rateLimited = status == 429;
    return;
  }
  BoundedSink json(48 * 1024);
  int got = h.writeToStream(&json);
  h.end();
  if (netCancelled) return;
  if (got < 0 || json.overflow || !json.used) {
    r.error = "AI reply could not be read";
    return;
  }
  JsonDocument doc;
  if (deserializeJson(doc, json.bytes, json.used)) {
    r.error = "AI reply was not valid JSON";
    return;
  }
  r.ignore = doc["ignore"] | false;
  r.lang = (const char*)(doc["lang"] | "");
  r.text = (const char*)(doc["reply_text"] | "");
  r.emotion = (const char*)(doc["emotion"] | "");
  r.transcript = text ? q.text : String((const char*)(doc["transcript"] | ""));
  r.display = (const char*)(doc["display"]["long_text"] | "");
  r.displayRtl = doc["display"]["long_rtl"] | false;
  bool hasCtx = doc["ctx"].is<const char*>();
  const char* ctx = doc["ctx"] | "";
  r.ctx = bmo::ctxAction(hasCtx, ctx);
  if (r.ctx == bmo::CtxAction::Replace) r.context = ctx;
  if (r.ignore || netCancelled) return;
  // Only an exact phrase of what the child said takes a photo, never the AI's own answer.
  if (bmo::isCameraCommand(r.transcript.c_str()) && cameraConfigured()) {
    capturePhoto(r);
    if (!r.photo) Serial.println("CAMERA: " + r.error);
    r.error = "";
  }
  String path = (const char*)(doc["audio"]["path"] | "");
  if (!path.length()) {  // text-only answer: the gateway puts the reason in "warnings"
    String why = (const char*)(doc["warnings"][0] | "");
    r.error = "the gateway sent no voice" + (why.length() ? " (" + why + ")" : String(""));
    return;
  }
  if (!bmo::safeAudioPath(path.c_str())) {
    r.error = "Voice path refused";
    return;
  }
  fetchAudio(path, (const char*)(doc["audio"]["format"] | ""), doc["audio"]["sample_rate"] | 0, r);
}

// ---------------------------------------------------------------- diagnostics through the gateway
// POST /v1/diag/speech: which voice speaks this language, or the provider's error code and hint.
static void runSpeechTest(const NetRequest& q, NetResult& r) {
  if (!gatewayReady(r)) return;
  WiFiClientSecure tls;
  HTTPClient h;
  if (!beginGateway(h, tls, "/v1/diag/speech", 30000)) {
    r.error = "Gateway request failed to start";
    return;
  }
  JsonDocument d;
  d["lang"] = q.text;
  d["audio"] = true;  // the test sentence as audio too, played on BMO's speaker
  if (q.voice.length()) d["voice"] = q.voice;
  String body;
  serializeJson(d, body);
  h.addHeader("Content-Type", "application/json");
  int s = h.POST(body);
  r.status = s;
  if (s != 200) {
    String code = errorCode(h);
    h.end();
    r.error = "Speech test: " + httpProblem(s, code);
    return;
  }
  BoundedSink json(1024 * 1024);  // ~185 KB with the audio
  h.writeToStream(&json);
  h.end();
  JsonDocument filter, doc;  // everything but the audio data, which is read from the raw reply below
  filter["speaks"] = true;
  filter["voices"] = true;
  filter["audio"]["sample_rate"] = true;
  if (json.overflow || deserializeJson(doc, json.bytes, json.used, DeserializationOption::Filter(filter))) {
    r.error = "Speech test reply unreadable";
    return;
  }
  bool speaks = doc["speaks"] | false;
  Serial.printf("SPEECH TEST %s: %s\n", q.text.c_str(), speaks ? "the gateway can speak it" : "NO voice works");
  String first;
  for (JsonObject v : doc["voices"].as<JsonArray>()) {
    bool ok = v["ok"] | false;
    String model = (const char*)(v["model"] | "?");
    String err = (const char*)(v["error"] | "");
    String hint = (const char*)(v["hint"] | "");
    Serial.printf("  voice %d %s %s: %s %s\n", (int)(v["order"] | 0), (const char*)(v["provider"] | "?"), model.c_str(),
                  ok ? "OK" : err.c_str(), hint.c_str());
    if (!first.length()) first = ok ? model : err;
  }
  r.text = String(q.text == "ar" ? "Arabic" : "English") + (speaks ? " voice OK: " : " voice FAILED: ") + first;
  // The test sentence ("audio": {"data": "<base64 PCM>"}): decoded for the speaker, so one
  // command checks the gateway, the download and BMO's speaker together.
  uint32_t rate = doc["audio"]["sample_rate"] | 0;
  static const char kKey[] = "\"data\":\"";
  const char* raw = (const char*)json.bytes;
  size_t keyLen = sizeof(kKey) - 1, at = 0;
  while (at + keyLen <= json.used && memcmp(raw + at, kKey, keyLen)) at++;
  if (!speaks || !rate || at + keyLen > json.used) return;
  size_t start = at + keyLen, end = start;
  while (end < json.used && raw[end] != '"') end++;
  size_t cap = (end - start) / 4 * 3 + 3;
  uint8_t* pcm = (uint8_t*)heap_caps_malloc(cap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  long n = pcm ? bmo::base64Decode(raw + start, end - start, pcm, cap) : -1;
  if (n < 2) {
    if (pcm) heap_caps_free(pcm);
    Serial.println("SPEECH TEST: the audio could not be read");
    return;
  }
  r.pcm = (int16_t*)pcm;
  r.samples = (size_t)n / 2;
  r.rate = rate;
}

static void runHealth(NetResult& r) {
  if (WiFi.status() != WL_CONNECTED) {
    r.error = "Wi-Fi offline";
    return;
  }
  if (time(nullptr) < 1700000000) {
    r.error = "Clock not set yet (NTP): try again in a moment";
    return;
  }
  WiFiClientSecure tls;
  HTTPClient h;
  if (!beginGateway(h, tls, "/healthz", 10000)) {
    r.error = "Gateway URL invalid";
    return;
  }
  int s = h.GET();
  r.status = s;
  String body = (s > 0 && h.getSize() < 4096) ? h.getString() : "";
  h.end();
  Serial.printf("GATEWAY HTTP %d %s\n", s, body.c_str());
  if (s < 0) {
    r.error = httpProblem(s, "");
    return;
  }
  JsonDocument d;
  bool ok = s == 200 && !deserializeJson(d, body) && (d["ok"] | false);
  r.text = ok ? "Gateway OK, version " + String((const char*)(d["version"] | "?")) : "Gateway problem, HTTP " + String(s);
}

// ---------------------------------------------------------------- the background task
static void netWorker(void* arg) {
  NetRequest* q = (NetRequest*)arg;
  NetResult* r = new NetResult;
  r->job = q->job;
  switch (q->job) {
    case NetJob::VoiceTurn:
    case NetJob::TextTurn: runTurn(*q, *r); break;
    case NetJob::Photo: capturePhoto(*r); break;
    case NetJob::SpeechTest: runSpeechTest(*q, *r); break;
    case NetJob::Health: runHealth(*r); break;
  }
  delete q;
  if (xQueueSend(netResults, &r, 0) != pdTRUE) {
    freeResult(r);
    netBusy = false;
  }
  vTaskDelete(nullptr);
}

// Takes ownership of q. False if busy, cooling down after a 429, or the task cannot start.
static bool startNet(NetRequest* q) {
  bool turn = q->job == NetJob::VoiceTurn || q->job == NetJob::TextTurn;
  if (netBusy || !netResults || (turn && (int32_t)(millis() - netCooldownUntil) < 0)) {
    delete q;
    return false;
  }
  netCancelled = false;
  netBusy = true;
  if (xTaskCreatePinnedToCore(netWorker, "BMO-net", 16384, q, 1, nullptr, 0) != pdPASS) {
    netBusy = false;
    delete q;
    return false;
  }
  return true;
}
