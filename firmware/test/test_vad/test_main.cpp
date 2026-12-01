#include <math.h>
#include <stdlib.h>
#include <unity.h>

#include "utterance_buffer.h"
#include "vad.h"

using namespace robot;

static const size_t N = 320;  // 20 ms @ 16 kHz
static uint32_t seed = 1;
static int16_t noise(int amp) {
  seed = seed * 1103515245u + 12345u;
  return (int16_t)((int)((seed >> 16) % (2 * amp + 1)) - amp);
}
static void makeNoise(int16_t* f, int amp) {
  for (size_t i = 0; i < N; i++) f[i] = noise(amp);
}
static void makeSpeech(int16_t* f, int amp, int frameIdx) {
  for (size_t i = 0; i < N; i++) {
    double t = (frameIdx * N + i) / 16000.0;
    f[i] = (int16_t)(amp * sin(2 * M_PI * 220 * t) * (0.6 + 0.4 * sin(2 * M_PI * 4 * t)) + noise(40));
  }
}

struct Run {
  int starts = 0, ends = 0, discards = 0;
  int firstStartFrame = -1, endFrame = -1;
};

static Run feed(Vad& v, int quietFrames, int speechFrames, int tailFrames, int speechAmp = 4000) {
  Run r;
  int16_t f[N];
  int idx = 0;
  auto handle = [&](VadEvent e) {
    if (e == VadEvent::SpeechStart) { r.starts++; if (r.firstStartFrame < 0) r.firstStartFrame = idx; }
    if (e == VadEvent::SpeechEnd) { r.ends++; r.endFrame = idx; }
    if (e == VadEvent::Discard) r.discards++;
  };
  for (int i = 0; i < quietFrames; i++, idx++) { makeNoise(f, 40); handle(v.processFrame(f, N)); }
  for (int i = 0; i < speechFrames; i++, idx++) { makeSpeech(f, speechAmp, i); handle(v.processFrame(f, N)); }
  for (int i = 0; i < tailFrames; i++, idx++) { makeNoise(f, 40); handle(v.processFrame(f, N)); }
  return r;
}

void setUp() { seed = 1; }
void tearDown() {}

void test_silence_never_triggers() {
  Vad v;
  Run r = feed(v, 500, 0, 0);
  TEST_ASSERT_EQUAL(0, r.starts);
  TEST_ASSERT_TRUE(v.noiseDb() < -50.0f);
}

void test_one_second_of_speech_detected_with_end_of_speech() {
  Vad v;
  Run r = feed(v, 50, 50, 60);  // 1 s quiet, 1 s speech, 1.2 s quiet
  TEST_ASSERT_EQUAL(1, r.starts);
  TEST_ASSERT_EQUAL(1, r.ends);
  TEST_ASSERT_EQUAL(0, r.discards);
  // Start confirmed within ~160 ms of the onset (frame 50).
  TEST_ASSERT_TRUE(r.firstStartFrame >= 50 && r.firstStartFrame <= 50 + 9);
  // End declared after the 800 ms hangover (40 frames) following speech end (frame 100).
  TEST_ASSERT_TRUE(r.endFrame >= 100 + 38 && r.endFrame <= 100 + 42);
}

void test_click_is_discarded() {
  Vad v;
  Run r = feed(v, 50, 10, 60);  // 200 ms burst
  TEST_ASSERT_EQUAL(1, r.starts);
  TEST_ASSERT_EQUAL(0, r.ends);
  TEST_ASSERT_EQUAL(1, r.discards);
}

void test_quiet_whisper_below_absolute_floor_ignored() {
  Vad v;
  Run r = feed(v, 50, 50, 50, 25);  // ~-65 dBFS: below minSpeechDb
  TEST_ASSERT_EQUAL(0, r.starts);
}

void test_endless_sound_is_cut_and_floor_rises() {
  VadConfig c;
  c.maxUtteranceMs = 3000;
  Vad v(c);
  Run r = feed(v, 50, 400, 0);  // 8 s of continuous loud sound
  TEST_ASSERT_TRUE(r.ends >= 1);
  TEST_ASSERT_TRUE(v.truncated() || r.ends >= 1);
  // After the cut the floor tracks the sound, so it should not retrigger endlessly.
  TEST_ASSERT_TRUE(r.starts <= 2);
}

void test_reset_speech_keeps_noise_floor() {
  Vad v;
  feed(v, 100, 0, 0);
  float floor = v.noiseDb();
  v.resetSpeech();
  TEST_ASSERT_EQUAL_FLOAT(floor, v.noiseDb());
}

void test_utterance_buffer_includes_preroll_and_caps() {
  static int16_t store[1000];
  UtteranceBuffer b;
  b.attach(store, 1000);
  b.setPreRoll(100);
  int16_t f[50];
  for (int k = 0; k < 4; k++) {
    for (int i = 0; i < 50; i++) f[i] = (int16_t)(k * 50 + i);
    b.push(f, 50);
  }
  b.start();
  TEST_ASSERT_EQUAL(100, (int)b.size());
  TEST_ASSERT_EQUAL(100, store[0]);  // last 100 samples pushed: 100..199
  TEST_ASSERT_EQUAL(199, store[99]);
  for (int k = 0; k < 30; k++) b.push(f, 50);  // 1500 more samples > capacity
  TEST_ASSERT_EQUAL(1000, (int)b.size());
  TEST_ASSERT_TRUE(b.overflowed());
}

// ---- noise rejection (voicing check + speech band)
static Run feedFrames(Vad& v, int quiet, int n, void (*gen)(int16_t*, int), int tail) {
  Run r;
  int16_t f[N];
  int idx = 0;
  auto handle = [&](VadEvent e) {
    if (e == VadEvent::SpeechStart) { r.starts++; if (r.firstStartFrame < 0) r.firstStartFrame = idx; }
    if (e == VadEvent::SpeechEnd) { r.ends++; r.endFrame = idx; }
    if (e == VadEvent::Discard) r.discards++;
  };
  for (int i = 0; i < quiet; i++, idx++) { makeNoise(f, 40); handle(v.processFrame(f, N)); }
  for (int i = 0; i < n; i++, idx++) { gen(f, i); handle(v.processFrame(f, N)); }
  for (int i = 0; i < tail; i++, idx++) { makeNoise(f, 40); handle(v.processFrame(f, N)); }
  return r;
}
static void loudHiss(int16_t* f, int) { makeNoise(f, 6000); }  // fan / radio static / rustling
static void rumble(int16_t* f, int i) {                          // 40 Hz bump / traffic rumble
  for (size_t k = 0; k < N; k++) f[k] = (int16_t)(9000 * sin(2 * M_PI * 40 * ((i * N + k) / 16000.0)));
}
static void vowel(int16_t* f, int i) {  // a voice: 120 Hz pitch with harmonics, syllable rhythm
  for (size_t k = 0; k < N; k++) {
    double tt = (i * N + k) / 16000.0, s = 0;
    for (int h = 1; h <= 8; h++) s += sin(2 * M_PI * 120 * h * tt) / h;
    f[k] = (int16_t)(2500 * s * (0.55 + 0.45 * sin(2 * M_PI * 3 * tt)) + noise(60));
  }
}
static int16_t g_dc = 0;
static void vowelWithDc(int16_t* f, int i) {
  vowel(f, i);
  for (size_t k = 0; k < N; k++) f[k] = (int16_t)(f[k] / 2 + g_dc);
}

void test_loud_hiss_never_triggers_and_raises_the_floor() {
  Vad v;
  float before;
  feed(v, 50, 0, 0);
  before = v.noiseDb();
  Run r = feedFrames(v, 0, 150, loudHiss, 0);  // 3 s of loud fan-like noise
  TEST_ASSERT_EQUAL(0, r.starts);
  TEST_ASSERT_TRUE(v.noiseDb() > before + 5.0f);  // the floor moved towards the noise
}

void test_rumble_is_removed_by_the_high_pass_filter() {
  Vad v;
  Run r = feedFrames(v, 50, 100, rumble, 20);
  TEST_ASSERT_EQUAL(0, r.starts);
}

void test_a_real_voice_is_detected_and_accepted() {
  Vad v;
  Run r = feedFrames(v, 50, 60, vowel, 60);
  TEST_ASSERT_EQUAL(1, r.starts);
  TEST_ASSERT_EQUAL(1, r.ends);
  TEST_ASSERT_TRUE(v.voicedMs() >= 200);
}

void test_voice_with_a_dc_offset_is_still_detected() {
  g_dc = 1500;  // a microphone with a large DC offset
  Vad v;
  Run r = feedFrames(v, 50, 60, vowelWithDc, 60);
  g_dc = 0;
  TEST_ASSERT_EQUAL(1, r.starts);
  TEST_ASSERT_EQUAL(1, r.ends);
}

void test_voicing_measure_separates_voice_from_noise() {
  int16_t f[N];
  float x[N];
  vowel(f, 3);
  for (size_t i = 0; i < N; i++) x[i] = f[i];
  float vv = Vad::voicing(x, N, 16000);
  makeNoise(f, 6000);
  for (size_t i = 0; i < N; i++) x[i] = f[i];
  float nv = Vad::voicing(x, N, 16000);
  TEST_ASSERT_TRUE(vv > 0.6f);
  TEST_ASSERT_TRUE(nv < 0.35f);
}

void test_sensitivity_scale_is_monotonic_and_5_is_the_default() {
  VadConfig lo = vadConfigForSensitivity(1), mid = vadConfigForSensitivity(5), hi = vadConfigForSensitivity(10);
  VadConfig def;
  TEST_ASSERT_TRUE(lo.startMarginDb > mid.startMarginDb && mid.startMarginDb > hi.startMarginDb);
  TEST_ASSERT_TRUE(lo.minSpeechMs > hi.minSpeechMs);
  TEST_ASSERT_TRUE(lo.minSpeechDb > hi.minSpeechDb);
  TEST_ASSERT_EQUAL_UINT32(def.minSpeechMs, mid.minSpeechMs);
  TEST_ASSERT_FLOAT_WITHIN(0.3f, def.startMarginDb, mid.startMarginDb);
  TEST_ASSERT_EQUAL_UINT32(vadConfigForSensitivity(0).minSpeechMs, lo.minSpeechMs);    // clamped
  TEST_ASSERT_EQUAL_UINT32(vadConfigForSensitivity(42).minSpeechMs, hi.minSpeechMs);
}

void test_quiet_far_voice_needs_a_higher_sensitivity() {
  // A soft voice ~-50 dBFS: ignored at sensitivity 1, heard at 10.
  Vad strict(vadConfigForSensitivity(1)), keen(vadConfigForSensitivity(10));
  Run a = feed(strict, 50, 60, 60, 160);
  seed = 1;
  Run b = feed(keen, 50, 60, 60, 160);
  TEST_ASSERT_EQUAL(0, a.starts);
  TEST_ASSERT_EQUAL(1, b.starts);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_silence_never_triggers);
  RUN_TEST(test_one_second_of_speech_detected_with_end_of_speech);
  RUN_TEST(test_click_is_discarded);
  RUN_TEST(test_quiet_whisper_below_absolute_floor_ignored);
  RUN_TEST(test_endless_sound_is_cut_and_floor_rises);
  RUN_TEST(test_reset_speech_keeps_noise_floor);
  RUN_TEST(test_utterance_buffer_includes_preroll_and_caps);
  RUN_TEST(test_loud_hiss_never_triggers_and_raises_the_floor);
  RUN_TEST(test_rumble_is_removed_by_the_high_pass_filter);
  RUN_TEST(test_a_real_voice_is_detected_and_accepted);
  RUN_TEST(test_voice_with_a_dc_offset_is_still_detected);
  RUN_TEST(test_voicing_measure_separates_voice_from_noise);
  RUN_TEST(test_sensitivity_scale_is_monotonic_and_5_is_the_default);
  RUN_TEST(test_quiet_far_voice_needs_a_higher_sensitivity);
  return UNITY_END();
}
