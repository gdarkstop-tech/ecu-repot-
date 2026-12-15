// BMO camera V19: separate firmware for the AI Thinker ESP32-CAM (board "AI Thinker ESP32-CAM").
// Local trusted Wi-Fi only: plain HTTP, never forward a port to it or expose it to the internet.
// One photo is kept in RAM and replaced by the next one; power off clears it.
//   POST /snapshot  header X-BMO-Camera-Key: <password>   takes a new photo (BMO does this)
//   GET  /photo     header X-BMO-Camera-Key: <password>   the last photo (BMO shows it on screen)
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
static bool cameraReady = false;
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

static void snapshot() {
  if (!cameraKey()) {
    server.send(401, "text/plain", "Unauthorized");
    return;
  }
  if (!cameraReady) {
    server.send(503, "text/plain", "Camera unavailable");
    return;
  }
  // The driver may hold a frame captured earlier: drop it, so the photo is taken now.
  camera_fb_t* fb = esp_camera_fb_get();
  if (fb) esp_camera_fb_return(fb);
  fb = esp_camera_fb_get();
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
  Serial.printf("Photo taken: %u bytes\n", (unsigned)n);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", "{\"ok\":true}");
}

static void sendLatest() {
  if (!latest || !latestSize) {
    server.send(404, "text/plain", "No photo yet");
    return;
  }
  server.sendHeader("Cache-Control", "no-store");
  server.setContentLength(latestSize);
  server.send(200, "image/jpeg", "");
  WiFiClient client = server.client();
  size_t offset = 0;
  uint32_t at = millis();
  while (offset < latestSize && client.connected() && millis() - at < 5000) {
    size_t sent = client.write(latest + offset, min((size_t)1024, latestSize - offset));
    offset += sent;
    if (!sent) delay(1);
  }
  if (offset != latestSize) client.stop();
}

static void photoForBmo() {
  if (!cameraKey()) {
    server.send(401, "text/plain", "Unauthorized");
    return;
  }
  sendLatest();
}

static void latestForBrowser() {
  if (browserLogin()) sendLatest();
}

void setup() {
  Serial.begin(115200);
  if (!WIFI_SSID[0] || strlen(CAMERA_PASSWORD) < 12) {
    Serial.println("Set WIFI_SSID, WIFI_PASSWORD and a 12+ character CAMERA_PASSWORD at the top of this sketch.");
    return;
  }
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
  c.xclk_freq_hz = 20000000;
  c.pixel_format = PIXFORMAT_JPEG;
  c.jpeg_quality = 12;
  if (psramFound()) {
    c.frame_size = FRAMESIZE_VGA;  // 640 x 480: BMO shows it at 320 x 240
    c.fb_count = 2;
    c.fb_location = CAMERA_FB_IN_PSRAM;
    c.grab_mode = CAMERA_GRAB_LATEST;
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
  const char* headers[] = {"X-BMO-Camera-Key"};
  server.collectHeaders(headers, 1);
  server.on("/health", HTTP_GET, []() {
    if (browserLogin()) server.send(200, "text/plain", "BMO camera ready");
  });
  server.on("/snapshot", HTTP_POST, snapshot);
  server.on("/photo", HTTP_GET, photoForBmo);
  server.on("/latest", HTTP_GET, latestForBrowser);
  server.begin();
  Serial.printf("BMO camera V19 started (rotate 180: %s)\n", ROTATE_180 ? "yes" : "no");
}

void loop() {
  static bool wasOnline = false;
  bool online = WiFi.status() == WL_CONNECTED;
  if (online && !wasOnline) {
    Serial.print("Camera IP: ");
    Serial.println(WiFi.localIP());
  }
  wasOnline = online;
  if (cameraReady && online) server.handleClient();
  delay(5);
}
