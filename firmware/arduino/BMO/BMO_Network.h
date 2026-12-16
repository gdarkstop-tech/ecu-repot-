#pragma once
// Wi-Fi, the AI gateway (docs/PROTOCOL.md) and the ESP32-CAM. All network work runs in one
// background task ("BMO-net", core 0): the loop starts a job and later receives its result.
// The device token (the robot's own revocable gateway token, never an AI key) is sent only to
// BMO_GATEWAY over verified HTTPS. TLS verification is never turned off.
#include <ArduinoJson.h>
#include <atomic>
#include "BmoLogic.h"

enum class NetJob : uint8_t { VoiceTurn, TextTurn, Photo, SpeechTest, Health };

struct NetRequest {
  NetJob job = NetJob::TextTurn;
  String text;         // TextTurn: the question; SpeechTest: "en" or "ar"
  size_t samples = 0;  // VoiceTurn: micPCM samples (16 kHz mono)
  String lang = "auto", voice, context;
};

struct NetResult {
  NetJob job = NetJob::TextTurn;
  String error;  // short, for the screen and Serial
  bool ignore = false, rateLimited = false, displayRtl = false, photo = false;
  bool early = false, shownEarly = false;  // early: the answer's text, its voice follows; shownEarly: the text was sent before
  int command = 0;                         // bmo::voiceCommand: BMO does it itself
  String lang, text, emotion, transcript, display, context;
  bmo::CtxAction ctx = bmo::CtxAction::Keep;
  int16_t* pcm = nullptr;  // PSRAM; the receiver takes it or frees it
  size_t samples = 0, jpegLen = 0;
  uint32_t rate = 0;
  uint8_t* jpeg = nullptr;  // PSRAM
};

static QueueHandle_t netResults = nullptr;
static std::atomic<bool> netBusy{false}, netCancelled{false};

// What the network task is doing, kept in RTC memory: after a crash or watchdog restart BMO
// says what it was doing (with the crash record, BMO.ino).
enum NetStage : uint8_t { NS_IDLE, NS_ASK, NS_ANSWER, NS_VOICE, NS_CAMERA, NS_CHECK, NS_COUNT };
RTC_NOINIT_ATTR static uint8_t netStageNow;
static const char* const kNetStage[NS_COUNT] = {"", "sending what you said", "reading the answer", "downloading the voice",
                                                 "talking to the camera", "checking the gateway"};
static void netStage(NetStage s) { netStageNow = s; }
static String conversationContext;  // main loop only
static uint32_t netCooldownUntil = 0;

static void freeResult(NetResult* r) {
  if (!r) return;
  if (r->pcm) heap_caps_free(r->pcm);
  if (r->jpeg) heap_caps_free(r->jpeg);
  delete r;
}

#include "HttpBody.h"  // BoundedSink and readBody(): reading replies without busy-waiting

// ---------------------------------------------------------------- Wi-Fi
static bool wifiWasUp = false;

static void wifiStart() {
  if (!BMO_WIFI_SSID[0]) return (void)Serial.println("WIFI: LocalConfig.h has no SSID");
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(BMO_WIFI_SSID, BMO_WIFI_PASSWORD);
  Serial.println("WIFI: connecting...");
}

static void wifiWatch() {  // reports connect/disconnect and starts the clock (TLS needs the date)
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
static String trimSlash(String s) {
  while (s.endsWith("/")) s.remove(s.length() - 1);
  return s;
}

static bool beginGateway(HTTPClient& h, WiFiClientSecure& tls, const String& path, uint32_t timeoutMs) {
  tls.setCACert(BMO_ROOTS);
  tls.setHandshakeTimeout(10);
  h.setConnectTimeout(6000);
  h.setTimeout(timeoutMs);
  h.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  h.setReuse(false);
  if (!h.begin(tls, trimSlash(BMO_GATEWAY) + path)) return false;
  static const char* keys[] = {"Content-Type", "Transfer-Encoding"};  // read by fetchAudio / readBody
  h.collectHeaders(keys, 2);
  h.addHeader("Authorization", String("Bearer ") + BMO_DEVICE_TOKEN);
  h.addHeader("X-Robot-Fw", BMO_VERSION);
  return true;
}

static String httpProblem(int status, HTTPClient* h = nullptr) {  // h: read the {"error": code} body
  String c;
  if (h && h->getSize() > 0 && h->getSize() <= 512) {
    JsonDocument d;
    BoundedSink raw(512);
    if (readBody(*h, raw, 5000) > 0 && !deserializeJson(d, raw.bytes, raw.used) && d["error"].is<const char*>())
      c = " (" + String((const char*)d["error"]) + ")";
  }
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
  else if (!trimSlash(BMO_GATEWAY).startsWith("https://")) r.error = "BMO_GATEWAY must start with https://";
  else if (time(nullptr) < 1700000000) r.error = "Clock not set yet (NTP): try again in a moment";
  else return true;
  return false;
}

// POST a JSON body; on HTTP 200 the reply is read into `out`, else r.error is set.
static bool postJson(const char* path, JsonDocument& body, BoundedSink& out, NetResult& r, uint32_t timeoutMs = 30000) {
  WiFiClientSecure tls;
  HTTPClient h;
  if (!beginGateway(h, tls, path, timeoutMs)) return (r.error = "Gateway request failed to start"), false;
  String s;
  serializeJson(body, s);
  h.addHeader("Content-Type", "application/json");
  int status = h.POST(s);
  if (status != 200) {
    r.error = httpProblem(status, &h);
    r.rateLimited = status == 429;
    h.end();
    return false;
  }
  int got = readBody(h, out, timeoutMs);
  h.end();
  return got > 0;
}

// ---------------------------------------------------------------- camera (LAN only, HTTP)
static bool cameraConfigured() { return !strncmp(BMO_CAMERA_URL, "http://", 7) && strlen(BMO_CAMERA_PASSWORD) >= 12; }

static int cameraCall(HTTPClient& h, WiFiClient& c, const char* path, bool post) {
  h.setConnectTimeout(3000);
  h.setTimeout(8000);
  if (!h.begin(c, trimSlash(BMO_CAMERA_URL) + path)) return -1000;
  h.addHeader("X-BMO-Camera-Key", BMO_CAMERA_PASSWORD);
  static const char* keys[] = {"X-Photo-Size", "X-Photo-From", "Transfer-Encoding"};  // camera V21 and later
  h.collectHeaders(keys, 3);
  return post ? h.POST("") : h.GET();
}

// POST /snapshot (the camera keeps one JPEG in RAM), then GET /photo to show it on BMO.
static void capturePhoto(NetResult& r) {
  if (!cameraConfigured()) return (void)(r.error = "Camera not set: BMO_CAMERA_URL / BMO_CAMERA_PASSWORD");
  if (WiFi.status() != WL_CONNECTED) return (void)(r.error = "Wi-Fi offline");
  netStage(NS_CAMERA);
  {
    WiFiClient c;
    HTTPClient h;
    int s = cameraCall(h, c, "/snapshot", true);
    h.end();
    Serial.printf("CAMERA snapshot HTTP %d\n", s);
    if (s != 200) {
      String at = trimSlash(BMO_CAMERA_URL).substring(7);  // the address BMO tried, without http://
      r.error = s == -1000 ? "Camera URL invalid" : s == 401 ? "Camera password does not match" : s < 0 ? "Camera not reachable: " + at : "Camera HTTP " + String(s);
      return;
    }
  }
  r.photo = true;
  // The photo stays on the camera. A download that stops half way goes on from where it stopped
  // (camera V21: /photo?from=N); an older camera sends it all again. Up to 6 tries.
  BoundedSink jpg(300 * 1024);
  int total = -1;
  for (int attempt = 1; attempt <= 6 && !netCancelled; attempt++) {
    WiFiClient c;
    HTTPClient h;
    size_t before = jpg.used;
    int s = cameraCall(h, c, before ? ("/photo?from=" + String((unsigned)before)).c_str() : "/photo", false);
    if (s == 200) {
      int size = h.header("X-Photo-Size").toInt();
      if (size <= 0) size = h.getSize();  // an older camera: the whole photo every time
      if (total < 0 || size != total) total = size;
      if (!h.hasHeader("X-Photo-From") || h.header("X-Photo-From").toInt() != (int)before) jpg.used = 0;  // it starts again
      readBody(h, jpg, 8000);
    }
    h.end();
    bool whole = total > 4 && !jpg.overflow && (int)jpg.used == total && jpg.bytes[0] == 0xFF && jpg.bytes[1] == 0xD8;
    Serial.printf("CAMERA photo try %d: HTTP %d, %u of %d bytes%s\n", attempt, s, (unsigned)jpg.used, total, whole ? "" : " (not complete yet)");
    if (whole) {
      r.jpegLen = jpg.used;
      r.jpeg = jpg.take();
      r.error = "";
      return;
    }
    r.error = s != 200 ? "Photo taken, but the camera answered HTTP " + String(s)
                       : "Photo taken, but only " + String(jpg.used / 1024) + " of " + String(total / 1024) + " KB arrived: the camera's Wi-Fi is too weak";
    if (jpg.overflow) break;
    delay(200);
  }
}

// ---------------------------------------------------------------- one conversation turn
static String freeRam() {  // internal RAM: a TLS connection needs about 40 KB of it
  return String(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024) + " KB free, largest block " +
         String(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024) + " KB";
}

// The reply's voice: GET audio/L16 (24 kHz mono) from the gateway. A connection that cannot be
// opened (on the robot: "connection refused" right after a good answer) is tried once more.
static void fetchAudio(const String& path, uint32_t rate, NetResult& r) {
  netStage(NS_VOICE);
  WiFiClientSecure tls;
  HTTPClient a;
  int s = 0;
  uint32_t t0 = millis();
  for (int attempt = 1; attempt <= 2; attempt++) {
    if (!beginGateway(a, tls, path, 30000)) return (void)(r.error = "Voice request failed to start");
    s = a.GET();
    if (s != HTTPC_ERROR_CONNECTION_REFUSED || netCancelled) break;
    char why[96] = "";
    tls.lastError(why, sizeof(why));
    Serial.printf("AI audio: could not connect (try %d): %s | RAM %s\n", attempt, why, freeRam().c_str());
    a.end();
    tls.stop();
    if (attempt == 1) delay(500);
  }
  String ct = a.header("Content-Type");
  Serial.printf("AI audio HTTP %d, %s\n", s, ct.c_str());
  if (s != 200) {
    r.error = s == 429 ? "Voice quota used up for today: answer shown as text" : "Voice failed: " + httpProblem(s, &a);
    return a.end();
  }
  if (bmo::parseL16(ct.c_str(), &rate) != 1) {
    r.error = "Voice format not supported: " + ct;
    return a.end();
  }
  BoundedSink audio(3 * 1024 * 1024);  // ~60 s at 24 kHz
  int got = readBody(a, audio, 20000);
  a.end();
  if (netCancelled) return;
  if (got < 0 || audio.overflow || audio.used < 2) return (void)(r.error = audio.overflow ? "Voice answer too long" : "Voice download failed");
  Serial.printf("AI audio: %u KB in %lu ms\n", (unsigned)(audio.used / 1024), (unsigned long)(millis() - t0));
  r.rate = rate;
  r.samples = audio.used / 2;
  r.pcm = (int16_t*)audio.take();
}

// The answer's text (and photo) go to the screen at once, while the voice is still downloading.
static void sendEarly(NetResult& r) {
  NetResult* e = new NetResult(r);  // a copy; the photo moves to it
  e->early = true;
  r.jpeg = nullptr;
  r.jpegLen = 0;
  if (xQueueSend(netResults, &e, pdMS_TO_TICKS(1000)) == pdTRUE) return (void)(r.shownEarly = true);
  r.jpeg = e->jpeg;
  r.jpegLen = e->jpegLen;
  e->jpeg = nullptr;
  freeResult(e);
}

// The gateway's answer (the JSON of a turn) into r, and where its voice is.
struct VoiceInfo {
  String path, warning;  // path: the old way (a second request); warning: why there is no voice
  uint32_t rate = 24000;
  bool inlined = false;  // the voice follows in the same reply
};
static bool takeAnswer(const uint8_t* json, size_t n, bool text, const NetRequest& q, NetResult& r, VoiceInfo& v) {
  JsonDocument doc;
  if (deserializeJson(doc, json, n)) return false;
  r.ignore = doc["ignore"] | false;
  r.lang = (const char*)(doc["lang"] | "");
  r.text = (const char*)(doc["reply_text"] | "");
  r.emotion = (const char*)(doc["emotion"] | "");
  r.transcript = text ? q.text : String((const char*)(doc["transcript"] | ""));
  r.display = (const char*)(doc["display"]["long_text"] | "");
  r.displayRtl = doc["display"]["long_rtl"] | false;
  const char* ctx = doc["ctx"] | "";
  r.ctx = bmo::ctxAction(doc["ctx"].is<const char*>(), ctx);
  if (r.ctx == bmo::CtxAction::Replace) r.context = ctx;
  v.path = (const char*)(doc["audio"]["path"] | "");
  v.inlined = doc["audio"]["inline"] | false;
  v.rate = doc["audio"]["sample_rate"] | 24000;
  v.warning = (const char*)(doc["warnings"][0] | "");
  return true;
}

static String noVoiceWhy(const String& warning) {
  if (warning.indexOf("rate_limited") >= 0) return "Voice quota used up for today: answer shown as text";
  return "the gateway sent no voice" + (warning.length() ? " (" + warning + ")" : String(""));
}

// Gateway 0.9+: the answer and then its voice come in this one reply (docs/PROTOCOL.md, "One
// connection per turn"), so BMO needs one TLS connection per turn, not two: the second one could
// fail for lack of memory ("Voice failed: connection refused"). The text goes to the screen as
// soon as it arrives; the voice is read on. True when the child asked for a photo.
static bool inlineTurn(HTTPClient& h, const NetRequest& q, NetResult& r, bool text) {
  BodyReader body(h, 30000);
  char type = 0;
  uint32_t len = 0;
  VoiceInfo v;
  {
    if (!frameStart(body) || !frameHead(body, type, len) || type != 'J' || len > 48 * 1024)
      return (void)(r.error = "AI reply could not be read"), false;
    BoundedSink json(len + 1);
    if (!json.bytes || !body.exact(json.bytes, len) || !takeAnswer(json.bytes, len, text, q, r, v))
      return (void)(r.error = "AI reply could not be read"), false;
  }
  if (r.ignore || netCancelled) return false;
  r.command = bmo::voiceCommand(r.transcript.c_str());
  if (r.command) return false;  // "play chess": done on BMO; closing the connection drops the voice
  // Only an exact phrase of what the child said takes a photo, never the AI's own answer.
  bool photo = bmo::isCameraCommand(r.transcript.c_str()) && cameraConfigured();
  if (!v.inlined) return (void)(r.error = noVoiceWhy(v.warning)), photo;
  if (!photo) sendEarly(r);  // the text and face now (with a photo, all come together)
  netStage(NS_VOICE);
  uint32_t t0 = millis();
  BoundedSink audio(3 * 1024 * 1024);  // ~60 s at 24 kHz
  String problem;
  for (bool end = false; !end && !netCancelled;) {
    if (!frameHead(body, type, len)) {
      problem = "Voice download failed";
      break;
    }
    if (type == 'A') {
      if (!audio.bytes || len > audio.cap - audio.used) {
        problem = "Voice answer too long";
        break;
      }
      if (!body.exact(audio.bytes + audio.used, len)) {
        problem = "Voice download failed";
        break;
      }
      audio.used += len;
    } else if (type == 'E') {
      BoundedSink e(len + 1);
      JsonDocument d;
      if (e.bytes && len <= 1024 && body.exact(e.bytes, len) && !deserializeJson(d, e.bytes, len))
        v.warning = (const char*)(d["warning"] | "");
      end = true;
    } else if (!body.skip(len)) {  // a frame type from a newer gateway
      problem = "Voice download failed";
      break;
    }
  }
  if (netCancelled) return false;
  audio.used &= ~(size_t)1;  // whole samples
  Serial.printf("AI voice: %u KB in %lu ms on the same connection%s%s\n", (unsigned)(audio.used / 1024),
                (unsigned long)(millis() - t0), problem.length() ? " - " : "", problem.c_str());
  if (audio.used < 2) return (void)(r.error = problem.length() ? problem : noVoiceWhy(v.warning)), photo;
  r.rate = v.rate;  // what arrived is spoken, even if the rest did not come
  r.samples = audio.used / 2;
  r.pcm = (int16_t*)audio.take();
  return photo;
}

static void runTurn(const NetRequest& q, NetResult& r) {
  if (!gatewayReady(r)) return;
  bool text = q.job == NetJob::TextTurn;
  VoiceInfo v;
  netStage(NS_ASK);
  {  // the connection and the reply live only in this block: with an older gateway, their memory
     // is free again before the voice download, which needs a second TLS connection
    WiFiClientSecure tls;
    HTTPClient h;
    if (!beginGateway(h, tls, text ? "/v1/turns/text" : "/v1/turns", 30000)) return (void)(r.error = "Gateway request failed to start");
    h.addHeader("X-Robot-Lang", q.lang);
    h.addHeader("X-Robot-Audio", "inline");  // the voice in this same reply (gateway 0.9+)
    if (q.voice.length()) h.addHeader("X-Robot-Voice", q.voice);
    if (q.context.length()) h.addHeader("X-Robot-Context", q.context);
    int status;
    uint32_t t0 = millis();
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
    Serial.printf("AI turn HTTP %d in %lu ms\n", status, (unsigned long)(millis() - t0));
    if (status != 200) {
      r.error = httpProblem(status, &h);
      r.rateLimited = status == 429;
      return h.end();
    }
    netStage(NS_ANSWER);
    if (h.header("Content-Type").startsWith("application/x-bmo-turn")) {
      bool photo = inlineTurn(h, q, r, text);
      h.end();
      if (photo && !netCancelled) {
        String why = r.error;  // the voice's problem, if any
        capturePhoto(r);
        if (!r.jpeg) Serial.println("CAMERA: " + r.error);
        r.error = why;
      }
      return;
    }
    BoundedSink json(48 * 1024);  // an older gateway: the answer only
    int got = readBody(h, json, 30000);
    h.end();
    if (got <= 0 || netCancelled || !takeAnswer(json.bytes, json.used, text, q, r, v)) {
      if (!netCancelled) r.error = "AI reply could not be read";
      return;
    }
  }
  if (r.ignore || netCancelled) return;
  r.command = bmo::voiceCommand(r.transcript.c_str());
  if (r.command) return;  // "play chess", "the secret photo": done on BMO, no voice needed
  // Only an exact phrase of what the child said takes a photo, never the AI's own answer.
  if (bmo::isCameraCommand(r.transcript.c_str()) && cameraConfigured()) {
    capturePhoto(r);
    if (!r.jpeg) Serial.println("CAMERA: " + r.error);
    r.error = "";
  }
  if (!v.path.length()) {  // text-only answer: the gateway puts the reason in "warnings"
    r.error = noVoiceWhy(v.warning);
  } else if (!bmo::safeAudioPath(v.path.c_str())) {
    r.error = "Voice path refused";
  } else {
    sendEarly(r);  // the text and face now; the voice follows
    fetchAudio(v.path, v.rate, r);
  }
}

// ---------------------------------------------------------------- checks through the gateway
// /v1/diag/speech: which voice speaks the language, and its test sentence as base64 audio,
// which is played on BMO's speaker (one command checks gateway, download and speaker).
static void runSpeechTest(const NetRequest& q, NetResult& r) {
  if (!gatewayReady(r)) return;
  netStage(NS_CHECK);
  JsonDocument req, filter, doc;
  req["lang"] = q.text;
  req["audio"] = true;
  if (q.voice.length()) req["voice"] = q.voice;
  BoundedSink json(1024 * 1024);  // ~185 KB with the audio
  if (!postJson("/v1/diag/speech", req, json, r)) return (void)(r.error = "Speech test: " + (r.error.length() ? r.error : "no reply"));
  filter["speaks"] = true;  // everything but the audio data, which is read from the raw reply below
  filter["voices"] = true;
  filter["audio"]["sample_rate"] = true;
  if (deserializeJson(doc, json.bytes, json.used, DeserializationOption::Filter(filter))) return (void)(r.error = "Speech test reply unreadable");
  bool speaks = doc["speaks"] | false;
  String first;
  for (JsonObject v : doc["voices"].as<JsonArray>()) {
    String model = (const char*)(v["model"] | "?"), err = (const char*)(v["error"] | "");
    bool ok = v["ok"] | false;
    Serial.printf("  voice %s %s: %s %s\n", (const char*)(v["provider"] | "?"), model.c_str(), ok ? "OK" : err.c_str(), (const char*)(v["hint"] | ""));
    if (!first.length()) first = ok ? model : err;
  }
  r.text = String(q.text == "ar" ? "Arabic" : "English") + (speaks ? " voice OK: " : " voice FAILED: ") + first;
  uint32_t rate = doc["audio"]["sample_rate"] | 0;
  const char* raw = (const char*)json.bytes;
  static const char kKey[] = "\"data\":\"";
  size_t at = 0, k = sizeof(kKey) - 1;
  while (at + k <= json.used && memcmp(raw + at, kKey, k)) at++;
  if (!speaks || !rate || at + k > json.used) return;
  size_t start = at + k, end = start;
  while (end < json.used && raw[end] != '"') end++;
  size_t cap = (end - start) / 4 * 3 + 3;
  uint8_t* pcm = (uint8_t*)heap_caps_malloc(cap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  long n = pcm ? bmo::base64Decode(raw + start, end - start, pcm, cap) : -1;
  if (n < 2) {
    if (pcm) heap_caps_free(pcm);
    return (void)Serial.println("SPEECH TEST: the audio could not be read");
  }
  r.pcm = (int16_t*)pcm;
  r.samples = (size_t)n / 2;
  r.rate = rate;
}

static void runHealth(NetResult& r) {
  if (WiFi.status() != WL_CONNECTED) return (void)(r.error = "Wi-Fi offline");
  if (time(nullptr) < 1700000000) return (void)(r.error = "Clock not set yet (NTP): try again in a moment");
  netStage(NS_CHECK);
  WiFiClientSecure tls;
  HTTPClient h;
  if (!beginGateway(h, tls, "/healthz", 10000)) return (void)(r.error = "Gateway URL invalid");
  int s = h.GET();
  BoundedSink raw(4096);
  String body = s > 0 && readBody(h, raw, 10000) > 0 ? String((const char*)raw.bytes, raw.used) : String();
  h.end();
  Serial.printf("GATEWAY HTTP %d %s\n", s, body.c_str());
  if (s < 0) return (void)(r.error = httpProblem(s));
  JsonDocument d;
  bool ok = s == 200 && !deserializeJson(d, body) && (d["ok"] | false);
  r.text = ok ? "Gateway OK, version " + String((const char*)(d["version"] | "?")) : "Gateway problem, HTTP " + String(s);
}

// ---------------------------------------------------------------- the background task
static void netWorker(void* arg) {
  NetRequest* q = (NetRequest*)arg;
  NetResult* r = new NetResult;
  r->job = q->job;
  if (q->job == NetJob::VoiceTurn || q->job == NetJob::TextTurn) runTurn(*q, *r);
  else if (q->job == NetJob::Photo) capturePhoto(*r);
  else if (q->job == NetJob::SpeechTest) runSpeechTest(*q, *r);
  else runHealth(*r);
  delete q;
  netStage(NS_IDLE);
  Serial.printf("NET: done | stack never used: %u bytes | RAM %s\n", (unsigned)uxTaskGetStackHighWaterMark(nullptr), freeRam().c_str());
  if (xQueueSend(netResults, &r, pdMS_TO_TICKS(3000)) != pdTRUE) {
    freeResult(r);
    netBusy = false;
  }
  vTaskDelete(nullptr);
}

// Takes ownership of q. False if busy, cooling down after a 429, or the task cannot start.
static bool startNet(NetRequest* q) {
  bool turn = q->job == NetJob::VoiceTurn || q->job == NetJob::TextTurn;
  bool ok = !netBusy && netResults && !(turn && (int32_t)(millis() - netCooldownUntil) < 0);
  if (ok) {
    netCancelled = false;
    netBusy = true;
    ok = xTaskCreatePinnedToCore(netWorker, "BMO-net", 16384, q, 1, nullptr, 0) == pdPASS;
    if (!ok) netBusy = false;
  }
  if (!ok) delete q;
  return ok;
}
