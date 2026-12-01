// Speaker sample shaping, the same for every sound (tones, AI speech, voice previews, game
// effects): mono 16-bit PCM in, stereo 16-bit out for the MAX98357A, with
//   * a perceptual volume curve (0..100),
//   * a fade-in at the start of a sound and after a network underrun (no click, no buzz),
//   * a fade-out from the last sample to silence when a sound ends or is stopped,
//   * a soft limiter instead of hard clipping (a loud peak bends, it never wraps or flat-tops).
// Portable (no Arduino), unit-tested on the PC; hw_audio.cpp only moves the samples.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace robot {

class PcmShaper {
 public:
  void setSampleRate(uint32_t hz) { rate_ = hz ? hz : 16000; }
  void setVolume(uint8_t v);  // 0..100; the gain is (v/100)^2
  float gain() const { return gain_; }

  void startFadeIn(uint32_t ms);  // the next samples rise from silence to full level over `ms`
  bool fadingIn() const { return ramp_ < 1.0f; }

  // Mono in -> stereo out (both channels), with volume, fade and limiter. Returns the peak.
  int32_t process(const int16_t* in, size_t n, int16_t* stereoOut);
  // A short ramp from the last output sample down to zero (stereo frames written; <= maxFrames).
  size_t fadeOutTail(int16_t* stereoOut, size_t maxFrames, uint32_t ms);
  int16_t lastSample() const { return last_; }
  void reset() {
    last_ = 0;
    ramp_ = 1.0f;
    rampStep_ = 0;
  }

  static int16_t softLimit(int32_t s);  // |s| above the knee is compressed towards 32767

 private:
  uint32_t rate_ = 16000;
  float gain_ = 0.36f;
  float ramp_ = 1.0f, rampStep_ = 0;
  int16_t last_ = 0;
};

}  // namespace robot
