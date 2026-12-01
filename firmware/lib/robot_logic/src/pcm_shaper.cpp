#include "pcm_shaper.h"

namespace robot {

namespace {
constexpr int32_t kKnee = 24000;  // below this the signal passes unchanged
}

void PcmShaper::setVolume(uint8_t v) {
  if (v > 100) v = 100;
  float x = v / 100.0f;
  gain_ = x * x;  // perceptual-ish volume curve (34 -> 0.116)
}

void PcmShaper::startFadeIn(uint32_t ms) {
  uint32_t n = rate_ * ms / 1000;
  if (n == 0) {
    ramp_ = 1.0f;
    rampStep_ = 0;
    return;
  }
  ramp_ = 0.0f;
  rampStep_ = 1.0f / (float)n;
}

int16_t PcmShaper::softLimit(int32_t s) {
  int32_t a = s < 0 ? -s : s;
  if (a <= kKnee) return (int16_t)s;
  // y = knee + over / (1 + over / headroom): smooth, monotonic, never reaches 32767
  float over = (float)(a - kKnee), head = (float)(32767 - kKnee);
  int32_t y = kKnee + (int32_t)(over / (1.0f + over / head));
  if (y > 32766) y = 32766;
  return (int16_t)(s < 0 ? -y : y);
}

int32_t PcmShaper::process(const int16_t* in, size_t n, int16_t* out) {
  int32_t peak = 0;
  for (size_t i = 0; i < n; i++) {
    float g = gain_;
    if (ramp_ < 1.0f) {
      g *= ramp_;
      ramp_ += rampStep_;
      if (ramp_ > 1.0f) ramp_ = 1.0f;
    }
    int16_t s = softLimit((int32_t)((float)in[i] * g));
    out[2 * i] = s;
    out[2 * i + 1] = s;
    int32_t a = s < 0 ? -(int32_t)s : s;
    if (a > peak) peak = a;
    last_ = s;
  }
  return peak;
}

size_t PcmShaper::fadeOutTail(int16_t* out, size_t maxFrames, uint32_t ms) {
  size_t n = rate_ * ms / 1000;
  if (n > maxFrames) n = maxFrames;
  if (n == 0 || last_ == 0) {
    last_ = 0;
    return 0;
  }
  for (size_t i = 0; i < n; i++) {
    float k = 1.0f - (float)(i + 1) / (float)n;  // ends exactly at 0
    int16_t s = (int16_t)((float)last_ * k);
    out[2 * i] = s;
    out[2 * i + 1] = s;
  }
  last_ = 0;
  return n;
}

}  // namespace robot
