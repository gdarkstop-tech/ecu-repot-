#include "vad.h"

#include <math.h>
#include <string.h>

namespace robot {

const char* toString(VadEvent e) {
  switch (e) {
    case VadEvent::None: return "none";
    case VadEvent::SpeechStart: return "speech_start";
    case VadEvent::SpeechEnd: return "speech_end";
    case VadEvent::Discard: return "discard";
  }
  return "?";
}

VadConfig vadConfigForSensitivity(int s) {
  if (s < 1) s = 1;
  if (s > 10) s = 10;
  float t = (s - 1) / 9.0f;  // 0 = least sensitive .. 1 = most sensitive
  VadConfig c;
  c.startMarginDb = 18.0f - 11.0f * t;                                  // 18 .. 7 dB above the noise
  c.minSpeechMs = (uint32_t)(lroundf((280.0f - 160.0f * t) / 20.0f) * 20);  // 280 .. 120 ms
  c.minSpeechDb = -45.0f - 17.0f * t;                                   // -45 .. -62 dBFS
  c.voicingThreshold = 0.55f - 0.2f * t;                                // 0.55 .. 0.35
  c.startVoicedRatio = 0.6f - 0.3f * t;                                 // 60 % .. 30 %
  c.minVoicedMs = (uint32_t)(lroundf((280.0f - 160.0f * t) / 20.0f) * 20);  // 280 .. 120 ms
  return c;
}

Vad::Vad(const VadConfig& cfg) : cfg_(cfg) { reset(); }

void Vad::reset() {
  resetSpeech();
  levelDb_ = -100.0f;
  noiseDb_ = cfg_.initialNoiseDb;
  hpPrevIn_ = hpPrevOut_ = hp2PrevIn_ = hp2PrevOut_ = 0;
  framesSeen_ = 0;
}

void Vad::resetSpeech() {
  inSpeech_ = false;
  truncated_ = false;
  quietMs_ = speechMs_ = voicedMs_ = 0;
  memset(loudHist_, 0, sizeof(loudHist_));
  memset(voicedHist_, 0, sizeof(voicedHist_));
  histPos_ = 0;
}

float Vad::frameDb(const int16_t* pcm, size_t n) {
  if (!pcm || n == 0) return -100.0f;
  double acc = 0;
  for (size_t i = 0; i < n; i++) acc += (double)pcm[i] * (double)pcm[i];
  double meanSq = acc / (double)n / (32768.0 * 32768.0);
  return (float)(10.0 * log10(meanSq + 1e-10));
}

float Vad::voicing(const float* x, size_t n, uint32_t rate) {
  // Work at about 8 kHz (average sample pairs): enough for pitch, a quarter of the cost.
  const size_t kMax = 512;
  float d[kMax];
  int step = rate >= 16000 ? 2 : 1;
  size_t m = 0;
  for (size_t i = 0; i + step - 1 < n && m < kMax; i += step) d[m++] = step == 2 ? 0.5f * (x[i] + x[i + 1]) : x[i];
  float r = (float)rate / step;
  int lagMin = (int)(r / 400.0f), lagMax = (int)(r / 80.0f);
  if (lagMax >= (int)m - 8) lagMax = (int)m - 8;
  int lagLo = lagMin / 2;  // from half the shortest period, so a dip before the peak can be seen
  if (lagLo < 1 || lagMax <= lagMin) return 0;
  float rk[160];
  if (lagMax - lagLo + 1 > 160) lagMax = lagLo + 159;
  for (int k = lagLo; k <= lagMax; k++) {
    double xy = 0, xx = 0, yy = 0;
    for (size_t i = 0; i + k < m; i++) {
      xy += (double)d[i] * d[i + k];
      xx += (double)d[i] * d[i];
      yy += (double)d[i + k] * d[i + k];
    }
    rk[k - lagLo] = (xx <= 1e-9 || yy <= 1e-9) ? 0.0f : (float)(xy / sqrt(xx * yy));
  }
  // A voice gives a real pitch PEAK: the correlation dips (half a period) and rises again.
  // A smooth low hum or rumble only decays, and noise never rises high: neither counts.
  float best = 0, lowest = rk[0];
  for (int k = lagLo + 1; k <= lagMax; k++) {
    float c = rk[k - lagLo];
    if (c < lowest) lowest = c;
    if (k < lagMin) continue;
    bool peak = c >= rk[k - 1 - lagLo] && (k == lagMax || c >= rk[k + 1 - lagLo]);
    if (peak && c - lowest >= 0.25f && c > best) best = c;
  }
  return best;
}

uint8_t Vad::uiLevel() const {
  float above = levelDb_ - noiseDb_;  // 0 dB .. ~40 dB above noise
  if (above <= 0) return 0;
  int v = (int)(above * 2.5f);
  return (uint8_t)(v > 100 ? 100 : v);
}

VadEvent Vad::processFrame(const int16_t* pcm, size_t n) {
  // 1. high-pass (~150 Hz at 16 kHz): DC offset, rumble and bumps do not count as sound
  const size_t kMaxN = 640;
  float x[kMaxN];
  if (n > kMaxN) n = kMaxN;
  const float a = 1.0f / (1.0f + 2.0f * 3.14159265f * 150.0f / (float)cfg_.sampleRate);
  double acc = 0;
  for (size_t i = 0; i < n; i++) {  // two one-pole stages: 12 dB per octave below ~150 Hz
    float in = (float)pcm[i];
    float o1 = a * (hpPrevOut_ + in - hpPrevIn_);
    hpPrevIn_ = in;
    hpPrevOut_ = o1;
    float o2 = a * (hp2PrevOut_ + o1 - hp2PrevIn_);
    hp2PrevIn_ = o1;
    hp2PrevOut_ = o2;
    x[i] = o2;
    acc += (double)o2 * o2;
  }
  levelDb_ = n ? (float)(10.0 * log10(acc / (double)n / (32768.0 * 32768.0) + 1e-10)) : -100.0f;
  framesSeen_++;
  const uint32_t f = cfg_.frameMs;

  // Fast initial convergence: the first 0.5 s sets the floor from real room noise.
  if (framesSeen_ <= 25 && !inSpeech_) {
    noiseDb_ = framesSeen_ == 1 ? levelDb_ : noiseDb_ + (levelDb_ - noiseDb_) * 0.3f;
  }

  float startThresh = noiseDb_ + cfg_.startMarginDb;
  if (startThresh < cfg_.minSpeechDb) startThresh = cfg_.minSpeechDb;
  float stopThresh = noiseDb_ + cfg_.stopMarginDb;
  if (stopThresh < cfg_.minSpeechDb - 4.0f) stopThresh = cfg_.minSpeechDb - 4.0f;

  bool loud = levelDb_ > startThresh;
  // 2. voicing (only worth computing when something is there)
  voicing_ = (loud || inSpeech_) ? voicing(x, n, cfg_.sampleRate) : 0;
  voiced_ = !cfg_.requireVoicing || voicing_ >= cfg_.voicingThreshold;

  if (!inSpeech_) {
    loudHist_[histPos_] = loud;
    voicedHist_[histPos_] = loud && voiced_;
    histPos_ = (histPos_ + 1) % kWindow;
    int need = (int)((cfg_.minSpeechMs + f - 1) / f);
    if (need < 1) need = 1;
    if (need > kWindow) need = kWindow;
    int loudN = 0, voicedN = 0;
    for (int k = 1; k <= need; k++) {
      int idx = (histPos_ - k + kWindow) % kWindow;
      if (!loudHist_[idx]) break;  // must be consecutive
      loudN++;
      voicedN += voicedHist_[idx];
    }
    if (loudN >= need) {
      if (voicedN >= cfg_.startVoicedRatio * need) {
        // 3. start of speech
        inSpeech_ = true;
        truncated_ = false;
        speechMs_ = loudN * f;
        voicedMs_ = voicedN * f;
        quietMs_ = 0;
        return VadEvent::SpeechStart;
      }
      // Loud but not voice-like (fan, hiss, rustling): let the floor creep up towards it.
      noiseDb_ += (levelDb_ - noiseDb_) * cfg_.unvoicedRise;
    } else if (!loud) {
      // 6. adapt on quiet frames; faster downward than upward so onsets do not leak in
      float k = levelDb_ < noiseDb_ ? cfg_.noiseAdapt * 2.0f : cfg_.noiseAdapt;
      noiseDb_ += (levelDb_ - noiseDb_) * k;
    }
    return VadEvent::None;
  }

  // In speech
  speechMs_ += f;
  if (voiced_ && levelDb_ > stopThresh) voicedMs_ += f;
  if (levelDb_ < stopThresh) quietMs_ += f;
  else quietMs_ = 0;

  if (speechMs_ >= cfg_.maxUtteranceMs) {
    inSpeech_ = false;
    truncated_ = true;
    memset(loudHist_, 0, sizeof(loudHist_));
    // A sound that never stops (fan, TV) should not keep triggering: raise the floor to it.
    noiseDb_ = levelDb_ - cfg_.stopMarginDb * 0.5f;
    if (voicedMs_ < cfg_.minVoicedMs) {
      discardReason_ = "not_speech";
      return VadEvent::Discard;
    }
    return VadEvent::SpeechEnd;
  }
  if (quietMs_ >= cfg_.hangoverMs) {
    inSpeech_ = false;
    memset(loudHist_, 0, sizeof(loudHist_));
    uint32_t sounded = speechMs_ - quietMs_;
    // 5. long enough, and voice-like enough
    if (sounded < cfg_.minUtteranceMs) {
      discardReason_ = "too_short";
      return VadEvent::Discard;
    }
    if (voicedMs_ < cfg_.minVoicedMs) {
      discardReason_ = "not_speech";
      return VadEvent::Discard;
    }
    return VadEvent::SpeechEnd;
  }
  return VadEvent::None;
}

}  // namespace robot
