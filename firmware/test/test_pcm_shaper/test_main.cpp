// Speaker sample shaping: fade-in from silence, fade-out to silence, volume curve, no clipping.
#include <math.h>
#include <stdlib.h>
#include <unity.h>

#include "pcm_shaper.h"

using namespace robot;

void setUp() {}
void tearDown() {}

static int16_t in[16000], out[32000];

static void tone(int amp, size_t n, float hz = 440) {
  for (size_t i = 0; i < n; i++) in[i] = (int16_t)(amp * sinf(2 * 3.14159265f * hz * i / 16000.0f));
}

void test_fade_in_starts_from_silence_and_reaches_full_level() {
  PcmShaper s;
  s.setSampleRate(16000);
  s.setVolume(100);
  tone(20000, 1600);
  s.startFadeIn(20);  // 320 samples
  s.process(in, 1600, out);
  TEST_ASSERT_EQUAL_INT16(0, out[0]);  // the very first sample is silent
  int32_t early = 0, late = 0;
  for (size_t i = 0; i < 40; i++) early = abs(out[2 * i]) > early ? abs(out[2 * i]) : early;
  for (size_t i = 800; i < 1600; i++) late = abs(out[2 * i]) > late ? abs(out[2 * i]) : late;
  TEST_ASSERT_TRUE(early < 3000);  // first 2.5 ms: still quiet
  TEST_ASSERT_TRUE(late > 19000);  // after the fade: full level
  TEST_ASSERT_FALSE(s.fadingIn());
  for (size_t i = 0; i < 1600; i++) TEST_ASSERT_EQUAL_INT16(out[2 * i], out[2 * i + 1]);  // both channels
}

void test_fade_out_tail_ends_exactly_at_zero_without_a_step() {
  PcmShaper s;
  s.setVolume(100);
  in[0] = 15000;
  s.process(in, 1, out);
  size_t n = s.fadeOutTail(out, 1000, 10);  // 10 ms at 16 kHz
  TEST_ASSERT_EQUAL(160, n);
  TEST_ASSERT_EQUAL_INT16(0, out[2 * (n - 1)]);
  for (size_t i = 1; i < n; i++) TEST_ASSERT_TRUE(abs(out[2 * i] - out[2 * (i - 1)]) <= 200);  // smooth ramp
  TEST_ASSERT_EQUAL_INT16(0, s.lastSample());
  TEST_ASSERT_EQUAL(0, s.fadeOutTail(out, 1000, 10));  // already silent: nothing to add
}

void test_volume_curve_34_is_the_new_default_level() {
  PcmShaper s;
  s.setVolume(34);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.1156f, s.gain());
  s.setVolume(0);
  tone(30000, 200);
  s.process(in, 200, out);
  for (size_t i = 0; i < 400; i++) TEST_ASSERT_EQUAL_INT16(0, out[i]);
  s.setVolume(250);  // clamped to 100
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, s.gain());
}

void test_loud_input_bends_instead_of_clipping() {
  PcmShaper s;
  s.setVolume(100);
  for (size_t i = 0; i < 1000; i++) in[i] = (i & 1) ? 32767 : -32768;
  s.process(in, 1000, out);
  for (size_t i = 0; i < 2000; i++) TEST_ASSERT_TRUE(out[i] < 32767 && out[i] > -32767);
  // monotonic: a louder input never gives a quieter output
  int16_t prev = 0;
  for (int32_t x = 0; x <= 32767; x += 97) {
    int16_t y = PcmShaper::softLimit(x);
    TEST_ASSERT_TRUE(y >= prev);
    prev = y;
  }
  TEST_ASSERT_EQUAL_INT16(12345, PcmShaper::softLimit(12345));  // below the knee: unchanged
}

void test_fade_length_follows_the_sample_rate() {
  PcmShaper s;
  s.setSampleRate(24000);
  s.setVolume(100);
  in[0] = 20000;
  s.process(in, 1, out);
  TEST_ASSERT_EQUAL(240, s.fadeOutTail(out, 1000, 10));  // 10 ms at 24 kHz
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_fade_in_starts_from_silence_and_reaches_full_level);
  RUN_TEST(test_fade_out_tail_ends_exactly_at_zero_without_a_step);
  RUN_TEST(test_volume_curve_34_is_the_new_default_level);
  RUN_TEST(test_loud_input_bends_instead_of_clipping);
  RUN_TEST(test_fade_length_follows_the_sample_rate);
  return UNITY_END();
}
