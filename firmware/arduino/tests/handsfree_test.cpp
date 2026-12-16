// Hands-free listening (Audio.h) on a PC with a fake I2S microphone: quiet room, a click, speech.
// g++ -std=c++17 -O1 -I ../BMO handsfree_test.cpp && ./a.out
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <string>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_ERR_TIMEOUT 0x107
struct i2s_chan { int x; };
typedef i2s_chan* i2s_chan_handle_t;
struct i2s_chan_config_t { int dma_desc_num, dma_frame_num; bool auto_clear; };
struct i2s_std_clk_config_t { int rate; };
struct i2s_slot_t { int slot_mask; };
struct i2s_gpio_t { int mclk, bclk, ws, dout, din; };
struct i2s_std_config_t { i2s_std_clk_config_t clk_cfg; i2s_slot_t slot_cfg; i2s_gpio_t gpio_cfg; };
#define I2S_CHANNEL_DEFAULT_CONFIG(a, b) i2s_chan_config_t{}
#define I2S_STD_CLK_DEFAULT_CONFIG(r) i2s_std_clk_config_t{(int)(r)}
#define I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(a, b) i2s_slot_t{}
enum { I2S_NUM_0, I2S_NUM_1, I2S_ROLE_MASTER, I2S_DATA_BIT_WIDTH_16BIT, I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH, I2S_GPIO_UNUSED,
       GPIO_NUM_5, GPIO_NUM_6, GPIO_NUM_7, GPIO_NUM_15, GPIO_NUM_16, GPIO_NUM_17, OUTPUT, LOW, HIGH, MALLOC_CAP_SPIRAM = 1, MALLOC_CAP_8BIT = 2 };
static uint32_t now = 1000;
static uint32_t millis() { return now; }
static long random(long n) { return n > 0 ? std::rand() % n : 0; }
static void pinMode(int, int) {}
static void digitalWrite(int, int) {}
template <class T> static T constrain(T v, T a, T b) { return v < a ? a : v > b ? b : v; }
static void* heap_caps_malloc(size_t n, int) { return malloc(n); }
static void heap_caps_free(void* p) { free(p); }
static i2s_chan fakeChan;
static int i2s_new_channel(i2s_chan_config_t*, i2s_chan_handle_t* tx, i2s_chan_handle_t* rx) { if (tx) *tx = &fakeChan; if (rx) *rx = &fakeChan; return 0; }
static int i2s_channel_init_std_mode(i2s_chan_handle_t, i2s_std_config_t*) { return 0; }
static int i2s_del_channel(i2s_chan_handle_t) { return 0; }
static int enabled = 0;
static int i2s_channel_enable(i2s_chan_handle_t) { enabled++; return 0; }
static int i2s_channel_disable(i2s_chan_handle_t) { enabled--; return 0; }
static int i2s_channel_reconfig_std_clock(i2s_chan_handle_t, i2s_std_clk_config_t*) { return 0; }
static int i2s_channel_preload_data(i2s_chan_handle_t, const void*, size_t, size_t* l) { *l = 0; return 0; }
static int i2s_channel_write(i2s_chan_handle_t, const void*, size_t n, size_t* w, int) { *w = n; return 0; }
static int level = 40;  // the "room": mean absolute level of the next 20 ms
static int i2s_channel_read(i2s_chan_handle_t, void* buf, size_t, size_t* got, int) {
  int32_t* f = (int32_t*)buf;
  for (int i = 0; i < 320; i++) f[2 * i] = (i % 2 ? level : -level) * 16384, f[2 * i + 1] = 0;
  *got = 320 * 8;
  now += 20;
  return 0;
}
struct { void println(const char* s) { std::printf("  serial: %s\n", s); } void println(const std::string& s) { println(s.c_str()); }
         template <class... A> void printf(const char* f, A... a) { std::printf("  serial: "); std::printf(f, a...); } } Serial;
struct { int volume = 50; } cfg;
#include "BmoLogic.h"
#include "Audio.h"
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static bool run(int ms, int lvl) { level = lvl; bool ended = false; for (int t = 0; t < ms && !ended; t += 20) ended = updateMic(); return ended; }

int main() {
  micReady = initMic();
  audioReady = initAudio();
  CHECK(micReady && audioReady);
  // 1) quiet room: waits, keeps at most 0.8 s, never ends by itself
  CHECK(startMic(true, MIC_MAX_SAMPLES, true) && micStandby && micHandsFree && !micRecording());
  CHECK(!run(9000, 40));  // includes two "4 s of quiet" restarts of the room measurement
  CHECK(micActive && micStandby && micCount <= 2 * MIC_PREROLL);
  // 2) a 100 ms click is not speech
  CHECK(!run(100, 1500));
  CHECK(!run(400, 40));
  CHECK(micStandby);
  // 3) speech: recording starts, the 0.4 s before it is kept
  CHECK(!run(140, 1500));
  CHECK(!micStandby && micRecording());
  size_t atStart = micCount;
  CHECK(atStart >= MIC_PREROLL);
  CHECK(!run(1500, 1200));       // talking 1.5 s
  bool ended = run(2000, 45);    // then quiet: ends after 1.2 s
  CHECK(ended && micEnd == MicEnd::Silence && micHandsFree && !micActive);
  CHECK(vad.voicedBlocks >= 70);
  printf("recorded %.2f s, %d blocks of speech\n", micCount / 16000.0, vad.voicedBlocks);
  // 4) a sound stops waiting-for-speech; a real recording is never cut by it
  micHandsFree = false;
  CHECK(startMic(true, MIC_MAX_SAMPLES, true));
  CHECK(playTone() && !micActive && !micHandsFree && audioActive);
  stopAudio();
  CHECK(startMic(false) && micRecording());
  CHECK(!playTone() && micActive);  // push recording keeps going
  stopMic(MicEnd::Failed);
  CHECK(enabled == 0);  // every channel that was turned on is off again
  printf(fails ? "SIM: %d FAILED\n" : "SIM: hands-free listening PASS\n", fails);
  return fails != 0;
}
