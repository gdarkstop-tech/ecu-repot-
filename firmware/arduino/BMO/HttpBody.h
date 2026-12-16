#pragma once
// Reading HTTP reply bodies on the network task (included by BMO_Network.h, which declares
// netCancelled first). Tested on a PC by tests/body_test.cpp with a fake server.
//
// BMO reads every body itself instead of HTTPClient::writeToStream(): while that waits for the
// next piece of a chunked body it spins without a pause (Stream::timedRead), so core 0 never
// rests, and after 5 s the task watchdog restarts the board (V21.0 did, on every long answer).
// Here every wait sleeps 2 ms, and a long steady download also rests 1 ms every 100 ms.
// Handles Content-Length, chunked, and read-until-the-server-closes bodies.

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
    uint8_t* q = p && used ? (uint8_t*)heap_caps_realloc(p, used, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) : nullptr;
    return q ? q : p;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
};

static int bodyByte(WiFiClient* s, uint32_t idleMs) {  // -1: timeout, cancelled or closed
  for (uint32_t t0 = millis();;) {
    if (s->available() > 0) {
      int c = s->read();
      if (c >= 0) return c;
    }
    if (!s->connected() || netCancelled || millis() - t0 >= idleMs) return -1;
    delay(2);
  }
}

static bool bodyLine(WiFiClient* s, char* line, size_t cap, uint32_t idleMs) {  // up to '\n', '\r' dropped
  size_t k = 0;
  for (int c; (c = bodyByte(s, idleMs)) != '\n';) {
    if (c < 0) return false;
    if (c != '\r' && k + 1 < cap) line[k++] = (char)c;
  }
  line[k] = 0;
  return true;
}

static bool bodyBlock(WiFiClient* s, BoundedSink& out, long n, uint32_t idleMs) {  // n < 0: until closed
  uint8_t buf[1024];
  uint32_t lastData = millis(), rested = millis();
  while (n != 0) {
    int a = s->available();
    if (a > 0) {
      size_t want = a > (int)sizeof(buf) ? sizeof(buf) : (size_t)a;
      if (n > 0 && (long)want > n) want = (size_t)n;
      int got = s->read(buf, want);
      if (got > 0) {
        if (out.write(buf, (size_t)got) != (size_t)got) return false;  // too long, or cancelled
        if (n > 0) n -= got;
        lastData = millis();
        if (lastData - rested >= 100) delay(1), rested = millis();
        continue;
      }
    }
    if (!s->connected()) return n < 0;  // the server closed: the end of an unsized body
    if (netCancelled || millis() - lastData >= idleMs) return false;
    delay(2);
    rested = millis();
  }
  return true;
}

// The body of the reply h has just received, into out. Bytes read, or -1.
static int readBody(HTTPClient& h, BoundedSink& out, uint32_t idleMs) {
  WiFiClient* s = h.getStreamPtr();
  if (!s) return -1;
  String te = h.header("Transfer-Encoding");  // collected by beginGateway / cameraCall
  te.toLowerCase();
  bool ok = true;
  if (te.indexOf("chunked") >= 0) {
    char line[40];
    for (;;) {
      if (!bodyLine(s, line, sizeof(line), idleMs)) return -1;
      char* end = nullptr;
      long n = strtol(line, &end, 16);  // ";extensions" after the size are ignored
      if (end == line || n < 0) return -1;
      if (n == 0) break;  // the last chunk (trailers are not read)
      if (!bodyBlock(s, out, n, idleMs) || !bodyLine(s, line, sizeof(line), idleMs)) return -1;
    }
  } else {
    ok = bodyBlock(s, out, h.getSize(), idleMs);  // getSize() is -1 without Content-Length
  }
  return ok && !out.overflow ? (int)out.used : -1;
}
