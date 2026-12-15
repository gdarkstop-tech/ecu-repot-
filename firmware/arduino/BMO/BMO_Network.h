#pragma once
#include <ArduinoJson.h>
#include <atomic>
// Main loop owns recording/playback; worker only reads a completed recording.
struct NetResult { String text, emotion, transcript, context, error; int16_t* pcm=nullptr; size_t samples=0; bool photo=false; };
static QueueHandle_t netResults=nullptr;
static std::atomic<bool> netBusy{false}, netCancelled{false};
static String conversationContext, netText;
static size_t netSamples=0;
static bool netCameraOnly=false;
static uint32_t retryAt=0;
static std::atomic<int> languageChoice{0};
static uint32_t le32(const uint8_t* p) {return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);}
static uint16_t le16(const uint8_t* p) {return uint16_t(p[0])|(uint16_t(p[1])<<8);}
static void putLE(uint8_t* p,uint32_t v,int n){while(n--){*p++=v&255;v>>=8;}}
class BoundedSink: public Stream {
 public:
  uint8_t* bytes=nullptr; size_t used=0,cap; bool overflow=false;
  explicit BoundedSink(size_t c):cap(c){bytes=(uint8_t*)heap_caps_malloc(c,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);}
  ~BoundedSink(){if(bytes)heap_caps_free(bytes);}
  size_t write(uint8_t b) override{return write(&b,1);}
  size_t write(const uint8_t* b,size_t n) override {if(!bytes||netCancelled||n>cap-used){overflow=true;return 0;} memcpy(bytes+used,b,n);used+=n;return n;}
  int available() override{return 0;} int read() override{return -1;} int peek() override{return -1;} void flush() override{}
};
static void authHeaders(HTTPClient& h){h.addHeader(BMO_AUTH_HEADER,String(BMO_AUTH_PREFIX)+BMO_DEVICE_TOKEN);}
static bool cameraCommand(String s){s.trim();s.toLowerCase();while(s.endsWith(".")||s.endsWith("!")||s.endsWith("؟")||s.endsWith("?")) {if(s.endsWith("؟"))s.remove(s.length()-2);else s.remove(s.length()-1);} return s=="take a picture"||s=="take a photo"||s=="bmo take a picture"||s=="bmo, take a picture"||s=="صورني"||s=="خد صورة"||s=="التقط صورة"||s=="التقط لي صورة";}
static bool captureRemote(NetResult& r){
  String url=BMO_CAMERA_URL;
  if(!url.startsWith("http://")||strlen(BMO_CAMERA_PASSWORD)<12){r.error="Configure camera URL/password";return false;}
  if(url.endsWith("/"))url.remove(url.length()-1);
  WiFiClient c; HTTPClient h; h.setConnectTimeout(2500);h.setTimeout(5000);
  if(!h.begin(c,url+"/snapshot")){r.error="Camera HTTP init failed";return false;}
  h.addHeader("X-BMO-Camera-Key",BMO_CAMERA_PASSWORD);int status=h.POST("");h.end();
  r.photo=status==200; if(!r.photo)r.error="Camera HTTP "+String(status); return r.photo;
}
static bool decodeAudio(const uint8_t* b,size_t n,String type,const String& format,uint32_t advertisedRate,NetResult& r){
  uint32_t rate=advertisedRate?advertisedRate:24000; uint16_t channels=1; const uint8_t* data=b; size_t length=n;
  if(n>=12&&!memcmp(b,"RIFF",4)&&!memcmp(b+8,"WAVE",4)){
    bool fmt=false,found=false;for(size_t i=12;i+8<=n;){uint32_t len=le32(b+i+4);size_t pos=i+8;if(len>n-pos)return false;
      if(!memcmp(b+i,"fmt ",4)&&len>=16){if(le16(b+pos)!=1||le16(b+pos+14)!=16)return false;channels=le16(b+pos+2);rate=le32(b+pos+4);fmt=true;}
      if(!memcmp(b+i,"data",4)){data=b+pos;length=len;found=true;} i=pos+len+(len&1);}
    if(!fmt||!found)return false;
  }else if(format.length()?format!="pcm_s16le":(type.indexOf("pcm")<0&&type.indexOf("octet-stream")<0)){return false;}
  if((channels!=1&&channels!=2)||rate<8000||rate>48000||length%(2*channels))return false;
  size_t frames=length/(2*channels); size_t out=(uint64_t)frames*16000/rate;if(!out||out>16000*45)return false;
  r.pcm=(int16_t*)heap_caps_malloc(out*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(!r.pcm)return false;
  for(size_t i=0;i<out;++i){size_t j=(uint64_t)i*rate/16000;int32_t v=(int16_t)le16(data+j*2*channels);if(channels==2)v=(v+(int16_t)le16(data+j*4+2))/2;r.pcm[i]=v;}
  r.samples=out;return true;
}
static void runTurn(NetResult& r){
  if(WiFi.status()!=WL_CONNECTED){r.error="Wi-Fi offline";return;}
  if(netCameraOnly){captureRemote(r);return;}
  if(!BMO_DEVICE_TOKEN[0]){r.error="Configure existing device token locally";return;}
  if(time(nullptr)<1700000000){r.error="TLS clock not synchronized";return;}
  WiFiClientSecure tls;tls.setCACert(BMO_ROOTS);tls.setHandshakeTimeout(8);
  HTTPClient h;h.setConnectTimeout(5000);h.setTimeout(30000);h.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  String base=BMO_GATEWAY;while(base.endsWith("/"))base.remove(base.length()-1);if(!base.startsWith("https://")){r.error="HTTPS required";return;}
  bool text=netText.length()>0;
  if(!h.begin(tls,base+(text?"/v1/turns/text":"/v1/turns"))){r.error="Gateway HTTP init failed";return;}
  authHeaders(h); if(conversationContext.length())h.addHeader("X-Robot-Context",conversationContext);
  h.addHeader("X-Robot-Sample-Rate","16000");h.addHeader("X-Robot-Language",languageChoice==1?"en":languageChoice==2?"ar":"auto");
  int status=0;
  if(text){h.addHeader("Content-Type","application/json");JsonDocument doc;doc["text"]=netText;String s;serializeJson(doc,s);status=h.POST(s);}
  else if(BMO_SEND_WAV){size_t n=netSamples*2;uint8_t* wav=(uint8_t*)heap_caps_malloc(n+44,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(!wav){h.end();r.error="No WAV buffer";return;}memcpy(wav,"RIFF",4);putLE(wav+4,n+36,4);memcpy(wav+8,"WAVEfmt ",8);putLE(wav+16,16,4);putLE(wav+20,1,2);putLE(wav+22,1,2);putLE(wav+24,16000,4);putLE(wav+28,32000,4);putLE(wav+32,2,2);putLE(wav+34,16,2);memcpy(wav+36,"data",4);putLE(wav+40,n,4);memcpy(wav+44,micPCM,n);h.addHeader("Content-Type","audio/wav");status=h.POST(wav,n+44);heap_caps_free(wav);}
  else {h.addHeader("Content-Type",BMO_AUDIO_CONTENT_TYPE);status=h.POST((uint8_t*)micPCM,netSamples*2);}
  Serial.printf("AI turn HTTP %d\n",status);
  if(status!=200){h.end();r.error="AI HTTP "+String(status)+(status==429?" (rate limit)":"");return;}
  BoundedSink json(32768);if(h.writeToStream(&json)<0||json.overflow||!json.used){h.end();r.error="AI JSON read failed";return;}h.end();
  JsonDocument doc;if(deserializeJson(doc,json.bytes,json.used)){r.error="Invalid AI JSON";return;}
  r.text=doc["reply_text"]|"";r.emotion=doc["emotion"]|"neutral";r.context=doc["ctx"]|"";
  r.transcript=doc["transcript"]|"";if(!r.transcript.length())r.transcript=doc["transcript_text"]|"";if(text)r.transcript=netText;
  if(netCancelled)return;
  if(cameraCommand(r.transcript)&&!netCancelled)captureRemote(r);
  String path=doc["audio"]["path"]|"";String format=doc["audio"]["format"]|"";uint32_t replyRate=doc["audio"]["sample_rate"]|24000;
  if(!path.startsWith("/v1/turns/")||path.indexOf("..")>=0||path.indexOf('\\')>=0){if(!r.error.length())r.error="No supported audio path (text only)";return;}
  WiFiClientSecure audioTLS;audioTLS.setCACert(BMO_ROOTS);audioTLS.setHandshakeTimeout(8);HTTPClient a;a.setConnectTimeout(5000);a.setTimeout(15000);
  if(!a.begin(audioTLS,base+path)){r.error="Audio HTTP init failed";return;}authHeaders(a);const char* keys[]={"Content-Type"};a.collectHeaders(keys,1);int as=a.GET();String ct=a.header("Content-Type");Serial.printf("AI audio HTTP %d, %s\n",as,ct.c_str());
  if(as!=200){a.end();r.error="TTS HTTP "+String(as);return;}
  BoundedSink audio(2*1024*1024);int got=a.writeToStream(&audio);a.end();if(got<0||audio.overflow||!decodeAudio(audio.bytes,audio.used,ct,format,replyRate,r)){r.error="Unsupported/failed PCM or WAV audio";return;}
}
static void netWorker(void*){NetResult* r=new NetResult;runTurn(*r);if(xQueueSend(netResults,&r,0)!=pdTRUE){if(r->pcm)heap_caps_free(r->pcm);delete r;}vTaskDelete(nullptr);}
static bool startNet(size_t samples,const String& text,bool photo){
  if(netBusy||!netResults||(!photo&&(!samples&&!text.length()))||(!photo&&int32_t(millis()-retryAt)<0))return false;
  netSamples=samples;netText=text;netCameraOnly=photo;netCancelled=false;netBusy=true;
  if(xTaskCreate(netWorker,"BMO-net",12288,nullptr,1,nullptr)!=pdPASS){netBusy=false;return false;}return true;
}
