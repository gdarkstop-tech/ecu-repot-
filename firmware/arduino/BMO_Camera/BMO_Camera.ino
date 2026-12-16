// BMO camera V21.0: separate firmware for the AI Thinker ESP32-CAM (board "AI Thinker ESP32-CAM").
// Local trusted Wi-Fi only: plain HTTP, never forward a port to it or expose it to the internet.
// One photo is kept in RAM and replaced by the next one; power off clears it.
//   POST /snapshot  header X-BMO-Camera-Key: <password>   takes a new photo (BMO does this)
//   GET  /photo     header X-BMO-Camera-Key: <password>   the last photo (BMO shows it on screen);
//                   /photo?from=N sends the rest from byte N (BMO resumes a download that stopped)
//   GET  /latest    browser login "bmo" + password          the last photo, for you
//   GET  /health    browser login                            "BMO camera ready"
// No GET request takes a photo, so a browser preview can never trigger the camera.
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <esp_camera.h>

static const char WIFI_SSID[] = "";
static const char WIFI_PASSWORD[] = "";
static const char CAMERA_USER[] = "bmo";
static const char CAMERA_PASSWORD[] = "";  // 12+ characters, the same as BMO_CAMERA_PASSWORD
static const bool ROTATE_180 = true;        // the camera is mounted upside down

WebServer server(80);
static bool cameraReady = false, configured = false;
static uint8_t* latest = nullptr;
static size_t latestSize = 0;

static bool cameraKey() {
  return server.hasHeader("X-BMO-Camera-Key") && server.header("X-BMO-Camera-Key") == CAMERA_PASSWORD;
}

static bool browserLogin() {
  if (server.authenticate(CAMERA_USER, CAMERA_PASSWORD)) return true;
  server.requestAuthentication(DIGEST_AUTH, "BMO Camera", "Authentication required");
  return false;
}

static bool wholeJpeg(const camera_fb_t* fb) {  // starts with FFD8 and ends with FFD9
  if (!fb || fb->len < 2048 || fb->buf[0] != 0xFF || fb->buf[1] != 0xD8) return false;
  for (size_t i = fb->len - 1; i > fb->len - 64; i--)  // the end may carry a few padding bytes
    if (fb->buf[i - 1] == 0xFF && fb->buf[i] == 0xD9) return true;
  return false;
}

static void snapshot() {
  if (!cameraKey()) {
    server.send(401, "text/plain", "Unauthorized");
    return;
  }
  if (!cameraReady) {
    server.send(503, "text/plain", "Camera unavailable");
    return;
  }
  // The driver may hold a frame captured earlier: drop it, so the photo is taken now. A frame is
  // kept only if it is a whole JPEG (FFD8 ... FFD9): on the robot a cut-off frame showed as a
  // photo whose lower half was grey (browser) or navy (BMO). Up to 4 tries.
  camera_fb_t* fb = esp_camera_fb_get();
  if (fb) esp_camera_fb_return(fb);
  for (int tries = 1; tries <= 4; tries++) {
    fb = esp_camera_fb_get();
    if (fb && wholeJpeg(fb)) break;
    Serial.printf("Frame %d incomplete (%u bytes): trying again\n", tries, fb ? (unsigned)fb->len : 0);
    if (fb) esp_camera_fb_return(fb);
    fb = nullptr;
  }
  if (!fb) {
    server.send(503, "text/plain", "Capture failed");
    return;
  }
  if (fb->len > 512 * 1024) {
    esp_camera_fb_return(fb);
    server.send(507, "text/plain", "Image too large");
    return;
  }
  uint8_t* img = (uint8_t*)(psramFound() ? ps_malloc(fb->len) : malloc(fb->len));
  if (!img) {
    esp_camera_fb_return(fb);
    server.send(507, "text/plain", "No memory");
    return;
  }
  memcpy(img, fb->buf, fb->len);
  size_t n = fb->len;
  esp_camera_fb_return(fb);
  free(latest);
  latest = img;
  latestSize = n;
  Serial.printf("Photo taken: %u bytes, whole JPEG\n", (unsigned)n);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", "{\"ok\":true}");
}

// Sends the photo (from byte `from`) while it keeps moving: it gives up only after 5 s with no
// progress (or 20 s in all). On the robot a send stalled after 3-4 KB; BMO then asks for the rest.
static void sendLatest(size_t from = 0) {
  if (!latest || !latestSize) {
    server.send(404, "text/plain", "No photo yet");
    return;
  }
  if (from >= latestSize) from = 0;
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("X-Photo-Size", String((unsigned)latestSize));
  server.sendHeader("X-Photo-From", String((unsigned)from));
  server.setContentLength(latestSize - from);
  server.send(200, "image/jpeg", "");
  WiFiClient client = server.client();
  size_t offset = from;
  uint32_t start = millis(), moved = start;
  while (offset < latestSize && client.connected()) {
    size_t sent = client.write(latest + offset, min((size_t)1436, latestSize - offset));
    if (sent) {
      offset += sent;
      moved = millis();
    } else if (millis() - moved > 5000 || millis() - start > 20000) {
      break;
    } else {
      delay(2);
    }
  }
  unsigned ms = millis() - start;
  if (offset == latestSize) {
    Serial.printf("Photo sent: bytes %u..%u in %u ms (signal %d dBm)\n", (unsigned)from, (unsigned)offset, ms, (int)WiFi.RSSI());
  } else {
    Serial.printf("Photo sent only %u of %u bytes in %u ms (signal %d dBm): the Wi-Fi link stopped. %s\n", (unsigned)offset,
                  (unsigned)latestSize, ms, (int)WiFi.RSSI(), WiFi.RSSI() < -75 ? "Weak signal: move the camera nearer the router." : "");
    client.stop();
  }
}

static void photoForBmo() {
  if (!cameraKey()) {
    server.send(401, "text/plain", "Unauthorized");
    return;
  }
  sendLatest(server.hasArg("from") ? (size_t)server.arg("from").toInt() : 0);
}

static void latestForBrowser() {
  if (browserLogin()) sendLatest();
}

void setup() {
  Serial.begin(115200);
  configured = WIFI_SSID[0] && strlen(CAMERA_PASSWORD) >= 12;
  if (!configured) return;  // loop() keeps saying what is missing
  camera_config_t c = {};
  c.ledc_channel = LEDC_CHANNEL_0;
  c.ledc_timer = LEDC_TIMER_0;
  c.pin_d0 = 5;
  c.pin_d1 = 18;
  c.pin_d2 = 19;
  c.pin_d3 = 21;
  c.pin_d4 = 36;
  c.pin_d5 = 39;
  c.pin_d6 = 34;
  c.pin_d7 = 35;
  c.pin_xclk = 0;
  c.pin_pclk = 22;
  c.pin_vsync = 25;
  c.pin_href = 23;
  c.pin_sccb_sda = 26;
  c.pin_sccb_scl = 27;
  c.pin_pwdn = 32;
  c.pin_reset = -1;
  // 10 MHz and one frame buffer filled only when asked: at 20 MHz with two buffers filled all the
  // time, the camera could not always write a whole frame to PSRAM while Wi-Fi was busy.
  c.xclk_freq_hz = 10000000;
  c.pixel_format = PIXFORMAT_JPEG;
  c.jpeg_quality = 14;  // 0..63, lower = better; 14 keeps a VGA photo well inside the buffer
  if (psramFound()) {
    c.frame_size = FRAMESIZE_VGA;  // 640 x 480: BMO shows it at 320 x 240
    c.fb_count = 1;
    c.fb_location = CAMERA_FB_IN_PSRAM;
    c.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
  } else {
    c.frame_size = FRAMESIZE_QVGA;
    c.fb_count = 1;
    c.fb_location = CAMERA_FB_IN_DRAM;
    c.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
  }
  cameraReady = esp_camera_init(&c) == ESP_OK;
  if (!cameraReady) {
    Serial.println("Camera initialization failed: check the board is an AI Thinker ESP32-CAM and the ribbon cable.");
    return;
  }
  sensor_t* s = esp_camera_sensor_get();
  if (s && ROTATE_180) {  // upside down = flipped vertically and mirrored
    s->set_vflip(s, 1);
    s->set_hmirror(s, 1);
  }
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  // Wi-Fi power saving off (as in Espressif's own camera example): with it on, the radio sleeps
  // between router beacons and a photo transfer can stall after a few KB.
  WiFi.setSleep(false);
  const char* headers[] = {"X-BMO-Camera-Key"};
  server.collectHeaders(headers, 1);
  server.on("/health", HTTP_GET, []() {
    if (browserLogin()) server.send(200, "text/plain", "BMO camera ready");
  });
  server.on("/snapshot", HTTP_POST, snapshot);
  server.on("/photo", HTTP_GET, photoForBmo);
  server.on("/latest", HTTP_GET, latestForBrowser);
  server.begin();
  Serial.printf("BMO camera V21.0 started (PSRAM %s, rotate 180: %s)\n", psramFound() ? "found" : "NOT found", ROTATE_180 ? "yes" : "no");
}

void loop() {
  bool online = WiFi.status() == WL_CONNECTED;
  if (cameraReady && online) server.handleClient();
  // The state every 10 s while something is wrong, every 60 s once it works (so it is seen
  // whenever the monitor opens), with the Wi-Fi signal: -30 to -67 dBm good, below -75 weak.
  static uint32_t lastReport = 0;
  if (!lastReport || millis() - lastReport >= (online && cameraReady ? 60000u : 10000u)) {
    lastReport = millis() | 1;
    if (!configured) Serial.println("NOT SET: fill WIFI_SSID, WIFI_PASSWORD and a 12+ character CAMERA_PASSWORD at the top of this sketch, then upload again.");
    else if (!cameraReady) Serial.println("Camera initialization failed: check the board is an AI Thinker ESP32-CAM and the ribbon cable.");
    else if (!online) Serial.printf("Wi-Fi: connecting to \"%s\" (status %d). It must be 2.4 GHz and the password right.\n", WIFI_SSID, (int)WiFi.status());
    else {
      String ip = WiFi.localIP().toString();
      int rssi = WiFi.RSSI();
      Serial.printf("Camera IP: %s, signal %d dBm%s  ->  in BMO's LocalConfig.h: BMO_CAMERA_URL = \"http://%s\"\n", ip.c_str(), rssi,
                    rssi < -75 ? " (WEAK: move the camera nearer the router)" : "", ip.c_str());
    }
  }
  delay(5);
}
