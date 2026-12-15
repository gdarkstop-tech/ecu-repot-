// Separate ESP32-CAM firmware, AI Thinker pinout ONLY. Arduino ESP32 core 3.x.
// Local trusted LAN only; no port forwarding. Latest image kept in RAM, replaced on next request.
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <esp_camera.h>
static const char WIFI_SSID[] = "";
static const char WIFI_PASSWORD[] = "";
static const char CAMERA_USER[] = "bmo";
static const char CAMERA_PASSWORD[] = ""; // choose a long unique local password
WebServer server(80);
bool cameraReady = false;
static uint8_t* latest=nullptr;
static size_t latestSize=0;
static bool cameraKey(){return server.hasHeader("X-BMO-Camera-Key") && server.header("X-BMO-Camera-Key")==CAMERA_PASSWORD;}
static void snapshot(){
 if(!cameraKey()){server.send(401,"text/plain","Unauthorized");return;}
 if(!cameraReady){server.send(503,"text/plain","Camera unavailable");return;}
 camera_fb_t* fb=esp_camera_fb_get();if(!fb){server.send(503,"text/plain","Capture failed");return;}
 if(fb->len>512*1024){esp_camera_fb_return(fb);server.send(507,"text/plain","Image too large");return;}
 uint8_t* img=(uint8_t*)malloc(fb->len);if(!img){esp_camera_fb_return(fb);server.send(507,"text/plain","No memory");return;}
 memcpy(img,fb->buf,fb->len);size_t n=fb->len;esp_camera_fb_return(fb);free(latest);latest=img;latestSize=n;
 server.sendHeader("Cache-Control","no-store");server.send(200,"application/json","{\"ok\":true}");
}

bool authorized() {
  if (server.authenticate(CAMERA_USER, CAMERA_PASSWORD)) return true;
  server.requestAuthentication(DIGEST_AUTH, "BMO Camera", "Authentication required");
  return false;
}
static void latestPhoto(){
 if(!authorized())return;if(!latest||!latestSize){server.send(404,"text/plain","No photo yet");return;}
 server.sendHeader("Cache-Control","no-store");server.setContentLength(latestSize);server.send(200,"image/jpeg","");
 WiFiClient client=server.client();size_t offset=0;uint32_t at=millis();while(offset<latestSize&&client.connected()&&millis()-at<5000){size_t sent=client.write(latest+offset,min((size_t)1024,latestSize-offset));offset+=sent;if(!sent)delay(1);}if(offset!=latestSize)client.stop();
}
void setup() {
  Serial.begin(115200);
  if (!WIFI_SSID[0] || strlen(CAMERA_PASSWORD)<12) {
    Serial.println("Configure Wi-Fi and unique camera password (12+ characters) locally."); return;
  }
  camera_config_t c = {};
  c.ledc_channel=LEDC_CHANNEL_0; c.ledc_timer=LEDC_TIMER_0;
  c.pin_d0=5; c.pin_d1=18; c.pin_d2=19; c.pin_d3=21;
  c.pin_d4=36; c.pin_d5=39; c.pin_d6=34; c.pin_d7=35;
  c.pin_xclk=0; c.pin_pclk=22; c.pin_vsync=25; c.pin_href=23;
  c.pin_sccb_sda=26; c.pin_sccb_scl=27; c.pin_pwdn=32; c.pin_reset=-1;
  c.xclk_freq_hz=20000000; c.pixel_format=PIXFORMAT_JPEG;
  c.frame_size=FRAMESIZE_VGA; c.jpeg_quality=12; c.fb_count=1;
  c.grab_mode=CAMERA_GRAB_WHEN_EMPTY;
  c.fb_location=psramFound()?CAMERA_FB_IN_PSRAM:CAMERA_FB_IN_DRAM;
  if (!psramFound()) c.frame_size=FRAMESIZE_QVGA;
  cameraReady = esp_camera_init(&c)==ESP_OK;
  if (!cameraReady) { Serial.println("Camera initialization failed; verify board model."); return; }
  WiFi.persistent(false); WiFi.mode(WIFI_STA); WiFi.begin(WIFI_SSID,WIFI_PASSWORD);
  WiFi.setAutoReconnect(true);
  server.on("/health", HTTP_GET, [](){ if(authorized()) server.send(200,"text/plain","BMO camera ready"); });
  // No direct GET capture: a browser prefetch must never trigger a photo.
  const char* headers[]={"X-BMO-Camera-Key"};server.collectHeaders(headers,1);
  server.on("/snapshot", HTTP_POST, snapshot);
  server.on("/latest", HTTP_GET, latestPhoto);
  server.begin();
}
void loop() {
  static bool wasOnline=false;
  bool online=WiFi.status()==WL_CONNECTED;
  if (online && !wasOnline) { Serial.print("Camera IP: "); Serial.println(WiFi.localIP()); }
  wasOnline=online;
  if (cameraReady && online) server.handleClient();
  delay(5);
}
