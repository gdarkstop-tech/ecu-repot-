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

// The body of the reply an HTTPClient has just received, read in pieces of any size: the bytes
// of the body only (chunk sizes and their line ends are taken out).
class BodyReader {
 public:
  BodyReader(HTTPClient& h, uint32_t idleMs) : s(h.getStreamPtr()), idle(idleMs) {
    String te = h.header("Transfer-Encoding");  // collected by beginGateway / cameraCall
    te.toLowerCase();
    chunked = te.indexOf("chunked") >= 0;
    left = chunked ? 0 : h.getSize();  // Content-Length; -1: until the server closes
    bad = !s;
    rested = millis();
  }

  // Up to n bytes into dst: how many (0 at the end of the body), or -1 (timeout, cancelled, a
  // connection that closed early, a bad chunk size).
  int some(uint8_t* dst, size_t n) {
    if (bad) return -1;
    if (ended || !n) return 0;
    if (chunked && left == 0 && !nextChunk()) return bad ? -1 : 0;
    if (!chunked && left == 0) return ended = true, 0;
    size_t want = left > 0 && (long)n > left ? (size_t)left : n;
    if (want > 4096) want = 4096;  // short reads, so the rest below comes often enough
    for (uint32_t t0 = millis();;) {
      int a = netCancelled ? 0 : s->available();
      if (a > 0) {
        int got = s->read(dst, want > (size_t)a ? (size_t)a : want);
        if (got > 0) {
          if (left > 0) left -= got;
          if (millis() - rested >= 100) delay(1), rested = millis();  // let core 0 rest now and then
          return got;
        }
      }
      if (netCancelled) return bad = true, -1;
      if (!s->connected()) {
        if (!chunked && left < 0) return ended = true, 0;  // the end of an unsized body
        return bad = true, -1;
      }
      if (millis() - t0 >= idle) return bad = true, -1;
      delay(2);
      rested = millis();
    }
  }

  bool exact(uint8_t* dst, size_t n) {  // exactly n bytes, or false
    while (n) {
      int k = some(dst, n);
      if (k <= 0) return bad = true, false;
      dst += k;
      n -= (size_t)k;
    }
    return true;
  }

  bool skip(size_t n) {
    uint8_t junk[64];
    while (n) {
      size_t k = n < sizeof(junk) ? n : sizeof(junk);
      if (!exact(junk, k)) return false;
      n -= k;
    }
    return true;
  }

 private:
  WiFiClient* s;
  uint32_t idle, rested;
  long left = 0;  // body bytes left: in this chunk (chunked), in the body (-1: until closed)
  bool chunked = false, bad = false, ended = false, inChunk = false;

  int byteWait() {  // one raw byte of the stream (chunk framing included), or -1
    for (uint32_t t0 = millis();;) {
      if (!netCancelled && s->available() > 0) {
        int c = s->read();
        if (c >= 0) return c;
      }
      if (netCancelled || !s->connected() || millis() - t0 >= idle) return -1;
      delay(2);
      rested = millis();
    }
  }
  bool line(char* out, size_t cap) {  // up to '\n', '\r' dropped
    size_t k = 0;
    for (int c; (c = byteWait()) != '\n';) {
      if (c < 0) return false;
      if (c != '\r' && k + 1 < cap) out[k++] = (char)c;
    }
    out[k] = 0;
    return true;
  }
  bool nextChunk() {  // false at the last chunk (ended) or on a fault (bad)
    char ln[40];
    if (inChunk && !line(ln, sizeof(ln))) return bad = true, false;  // the line end after a chunk
    if (!line(ln, sizeof(ln))) return bad = true, false;
    char* end = nullptr;
    long n = strtol(ln, &end, 16);  // ";extensions" after the size are ignored
    if (end == ln || n < 0) return bad = true, false;
    inChunk = true;
    if (n == 0) return ended = true, false;  // the last chunk (trailers are not read)
    left = n;
    return true;
  }
};

// The whole body into out. Bytes read, or -1 (also when it is longer than out can hold).
static int readBody(HTTPClient& h, BoundedSink& out, uint32_t idleMs) {
  if (!out.bytes) return -1;
  BodyReader body(h, idleMs);
  for (;;) {
    if (out.used == out.cap) {  // full: there must be nothing more
      uint8_t one;
      int k = body.some(&one, 1);
      if (k != 0) out.overflow = true;
      return k == 0 ? (int)out.used : -1;
    }
    int k = body.some(out.bytes + out.used, out.cap - out.used);
    if (k < 0) return -1;
    if (k == 0) return (int)out.used;
    out.used += (size_t)k;
  }
}

// Turn replies with the voice inside (gateway 0.9+, docs/PROTOCOL.md "One connection per turn"):
// "BMO2", then frames: a type byte, a 4-byte little-endian length, the data.
static bool frameStart(BodyReader& b) {
  uint8_t m[4];
  return b.exact(m, 4) && !memcmp(m, "BMO2", 4);
}
static bool frameHead(BodyReader& b, char& type, uint32_t& len) {
  uint8_t h[5];
  if (!b.exact(h, 5)) return false;
  type = (char)h[0];
  len = h[1] | (uint32_t)h[2] << 8 | (uint32_t)h[3] << 16 | (uint32_t)h[4] << 24;
  return true;
}
