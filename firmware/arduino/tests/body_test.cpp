// HttpBody.h (how BMO reads reply bodies) on a PC with a fake server and a virtual clock.
// g++ -std=c++17 -O1 -I ../BMO body_test.cpp -o body_test && ./body_test
//
// The point of HttpBody.h: never spin while waiting. V21.0 used HTTPClient::writeToStream(), which
// spins between the pieces of a chunked body; a 5 s pause there restarted BMO (task watchdog).
// Here time only moves when the reader sleeps (delay) or reads (a read costs 1 ms per KB), so a
// busy-wait shows up as many calls without a delay, and the test stops it.
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

// ---------------------------------------------------------------- the Arduino parts it uses
enum { MALLOC_CAP_SPIRAM = 1, MALLOC_CAP_8BIT = 2 };
static void* heap_caps_malloc(size_t n, int) { return malloc(n); }
static void* heap_caps_realloc(void* p, size_t n, int) { return realloc(p, n); }
static void heap_caps_free(void* p) { free(p); }

static uint64_t nowUs = 0;
static uint32_t millis() { return (uint32_t)(nowUs / 1000); }
static int callsSinceRest = 0, worstCalls = 0;
static uint32_t lastRest = 0, worstGapMs = 0, rests = 0;
static void delay(uint32_t ms) {
  uint32_t gap = millis() - lastRest;
  if (gap > worstGapMs) worstGapMs = gap;
  nowUs += ms * 1000ull;
  lastRest = millis();
  callsSinceRest = 0;
  rests++;
}
static void spinCheck() {
  if (++callsSinceRest > worstCalls) worstCalls = callsSinceRest;
  if (callsSinceRest > 100000) {
    printf("FAIL: busy-wait (100000 calls without a pause at %u ms)\n", millis());
    exit(1);
  }
}

class Stream {
 public:
  virtual ~Stream() {}
  virtual size_t write(uint8_t) = 0;
  virtual size_t write(const uint8_t*, size_t) = 0;
  virtual int available() = 0;
  virtual int read() = 0;
  virtual int peek() = 0;
  virtual void flush() = 0;
};

class String {
 public:
  std::string s;
  String(const char* c = "") : s(c) {}
  void toLowerCase() {
    for (char& c : s) c = (char)tolower((unsigned char)c);
  }
  int indexOf(const char* t) const {
    size_t i = s.find(t);
    return i == std::string::npos ? -1 : (int)i;
  }
};

static std::atomic<bool> netCancelled{false};

// A server: pieces of bytes that arrive at given times, then maybe the connection closes.
class WiFiClient {
 public:
  struct Piece { uint32_t at; std::string bytes; };
  std::vector<Piece> pieces;
  std::string got;  // arrived and not read yet
  size_t next = 0;
  uint32_t closeAt = UINT32_MAX, cancelAt = UINT32_MAX;
  void arrive() {
    if (millis() >= cancelAt) netCancelled = true;  // the loop task pressed Talk (mute)
    while (next < pieces.size() && pieces[next].at <= millis()) got += pieces[next++].bytes;
  }
  int available() {
    spinCheck();
    arrive();
    return (int)got.size();
  }
  int read() {
    spinCheck();
    arrive();
    if (got.empty()) return -1;
    int c = (uint8_t)got[0];
    got.erase(0, 1);
    return c;
  }
  int read(uint8_t* b, size_t n) {
    spinCheck();
    arrive();
    if (got.empty()) return -1;
    n = n < got.size() ? n : got.size();
    memcpy(b, got.data(), n);
    got.erase(0, n);
    nowUs += n;  // reading and decrypting: 1 ms per KB
    return (int)n;
  }
  bool connected() { return millis() < closeAt; }
};

class HTTPClient {
 public:
  WiFiClient* client = nullptr;
  String te;
  int size = -1;
  WiFiClient* getStreamPtr() { return client; }
  String header(const char* k) { return strcmp(k, "Transfer-Encoding") ? String("") : te; }
  int getSize() { return size; }
};

#include "HttpBody.h"

// ---------------------------------------------------------------- the checks
static int failures = 0;
static void check(bool ok, const char* what) {
  printf("%s %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) failures++;
}

static std::string bytes(size_t n, char seed) {
  std::string b(n, 0);
  for (size_t i = 0; i < n; i++) b[i] = (char)(seed + i * 7);
  return b;
}
static std::string hex(size_t n) {
  char t[16];
  snprintf(t, sizeof(t), "%zx", n);
  return t;
}

struct Run {
  int result;
  std::string body;
  uint32_t ms;
};
// One body read with a fresh clock; te "chunked" or "", size = Content-Length or -1.
static Run read(WiFiClient& c, const char* te, int size, size_t cap = 4 * 1024 * 1024, uint32_t idleMs = 20000) {
  nowUs = 0, lastRest = 0, worstGapMs = 0, worstCalls = 0, callsSinceRest = 0, rests = 0;
  HTTPClient h;
  h.client = &c;
  h.te = String(te);
  h.size = size;
  BoundedSink out(cap);
  int r = readBody(h, out, idleMs);
  return {r, std::string((const char*)out.bytes, out.used), millis()};
}

int main() {
  // 1. The voice of a long answer: two chunked pieces, 7 s apart (longer than the 5 s watchdog).
  {
    std::string a = bytes(406000, 'a'), b = bytes(406144, 'b');
    WiFiClient c;
    c.pieces = {{0, hex(a.size()) + "\r\n" + a + "\r\n"}, {7000, hex(b.size()) + "\r\n" + b + "\r\n0\r\n\r\n"}};
    Run r = read(c, "chunked", -1);
    check(r.result == (int)(a.size() + b.size()) && r.body == a + b, "chunked voice in two pieces 7 s apart: every byte");
    check(worstGapMs <= 110, "never more than ~100 ms without a pause (the old reader: 7000 ms)");
    printf("     %u pauses, at most %d calls between pauses, done at %u ms\n", rests, worstCalls, r.ms);
  }
  // 2. A chunk size line split across two arrivals, an extension, and a CR LF that comes late.
  {
    WiFiClient c;
    c.pieces = {{0, "1"}, {300, "0;name=x\r"}, {900, "\n0123456789ABCDEF"}, {2000, "\r"}, {2600, "\n0\r\n\r\n"}};
    Run r = read(c, "Chunked", -1);
    check(r.result == 16 && r.body == "0123456789ABCDEF", "chunk header in pieces, with an extension");
  }
  // 3. Content-Length, arriving in three bursts with 6 s gaps.
  {
    std::string a = bytes(30000, 'x');
    WiFiClient c;
    c.pieces = {{0, a.substr(0, 10000)}, {6000, a.substr(10000, 10000)}, {12000, a.substr(20000)}};
    Run r = read(c, "", (int)a.size());
    check(r.result == 30000 && r.body == a && worstGapMs <= 110, "Content-Length body with 6 s gaps");
  }
  // 4. No length, not chunked: read until the server closes.
  {
    WiFiClient c;
    c.pieces = {{0, "hello "}, {1500, "world"}};
    c.closeAt = 3000;
    Run r = read(c, "", -1);
    check(r.result == 11 && r.body == "hello world", "unsized body read until the server closes");
  }
  // 5. The server stops sending: give up after the idle time, without spinning.
  {
    WiFiClient c;
    c.pieces = {{0, "400\r\n" + bytes(100, 'q')}};
    Run r = read(c, "chunked", -1, 1 << 20, 20000);
    check(r.result == -1 && r.ms >= 20000 && r.ms < 20100, "a server that stops sending: -1 after 20 s");
  }
  // 6. Closed before the Content-Length was reached.
  {
    WiFiClient c;
    c.pieces = {{0, bytes(500, 'r')}};
    c.closeAt = 1000;
    Run r = read(c, "", 800);
    check(r.result == -1, "closed early: -1");
  }
  // 7. Too long for the buffer.
  {
    WiFiClient c;
    c.pieces = {{0, bytes(5000, 's')}};
    Run r = read(c, "", 5000, 4096);
    check(r.result == -1, "longer than the buffer: -1");
  }
  // 8. A bad chunk size.
  {
    WiFiClient c;
    c.pieces = {{0, "zz\r\nabc\r\n0\r\n\r\n"}};
    Run r = read(c, "chunked", -1);
    check(r.result == -1, "a bad chunk size: -1");
  }
  // 9. Talk pressed (cancel) at 3 s while waiting for the second piece, which would come at 60 s.
  {
    WiFiClient c;
    c.pieces = {{0, "5\r\nhello\r\n"}, {60000, "0\r\n\r\n"}};
    c.cancelAt = 3000;
    Run r = read(c, "chunked", -1);
    netCancelled = false;
    check(r.result == -1 && r.ms >= 3000 && r.ms < 3100, "Talk pressed while waiting: the read ends at once");
  }
  // 10. A long steady download (1.2 MB, all there at once): rests every 100 ms.
  {
    std::string a = bytes(1200000, 'z');
    WiFiClient c;
    c.pieces = {{0, a}};
    Run r = read(c, "", (int)a.size());
    check(r.result == (int)a.size() && r.body == a, "1.2 MB steady download: every byte");
    check(worstGapMs <= 110 && rests >= 10, "a steady download still rests every 100 ms");
    printf("     %u pauses in %u ms\n", rests, r.ms);
  }
  // 11. A turn reply with the voice inside (BMO2 frames), chunked at random places, with pauses:
  //     every frame comes out whole, as BMO_Network.h reads it.
  for (unsigned seed = 1; seed <= 50; seed++) {
    std::srand(seed);
    std::string json = "{\"reply_text\":\"hi\"}", a1 = bytes(300000 + seed, 'v'), a2 = bytes(250000, 'w');
    auto frame = [](char t, const std::string& d) {
      std::string f(1, t);
      for (int i = 0; i < 4; i++) f += (char)((d.size() >> (8 * i)) & 255);
      return f + d;
    };
    std::string body = "BMO2" + frame('J', json) + frame('X', "future") + frame('A', a1) + frame('A', a2) + frame('E', "{}");
    WiFiClient c;
    uint32_t at = 0;
    for (size_t i = 0; i < body.size();) {  // chunks of random sizes (1 byte to 40 KB), split on the wire too
      size_t n = 1 + std::rand() % (std::rand() % 4 ? 40000 : 7);
      n = std::min(n, body.size() - i);
      std::string chunk = hex(n) + "\r\n" + body.substr(i, n) + "\r\n";
      for (size_t j = 0; j < chunk.size();) {
        size_t m = 1 + std::rand() % 3000;
        c.pieces.push_back({at, chunk.substr(j, m)});
        j += m;
        at += std::rand() % 4 == 0 ? 1500 : 0;  // pauses, as when a voice piece is being made
      }
      i += n;
    }
    c.pieces.push_back({at, "0\r\n\r\n"});
    nowUs = 0, lastRest = 0, worstGapMs = 0, callsSinceRest = 0;
    HTTPClient h;
    h.client = &c;
    h.te = String("chunked");
    BodyReader b(h, 20000);
    std::string gotJson, voice;
    bool ok = frameStart(b), end = false;
    int unknown = 0;
    while (ok && !end) {
      char t;
      uint32_t len;
      ok = frameHead(b, t, len);
      if (!ok) break;
      std::string d(len, 0);
      if (t == 'X') {
        ok = b.skip(len), unknown++;
        continue;
      }
      ok = b.exact((uint8_t*)&d[0], len);
      if (t == 'J') gotJson = d;
      else if (t == 'A') voice += d;
      else if (t == 'E') end = true;
    }
    uint8_t one;
    bool good = ok && end && gotJson == json && voice == a1 + a2 && unknown == 1 && b.some(&one, 1) == 0 && worstGapMs <= 110;
    if (!good || seed == 50) check(good, "50 chunked BMO2 replies split at random places: every frame whole");
    if (!good) break;
  }
  printf(failures ? "\n%d FAILED\n" : "\nALL PASSED\n", failures);
  return failures ? 1 : 0;
}
