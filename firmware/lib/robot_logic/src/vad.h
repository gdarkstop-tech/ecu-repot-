// Voice activity detector: speech-band energy over an adaptive noise floor, plus a voicing check.
//
// Runs on 20 ms frames of 16 kHz mono PCM, costs well under a millisecond per frame on the
// ESP32-S3, and is unit-tested with synthetic signals.
//
//   1. A two-stage high-pass filter (~150 Hz) removes DC offset, rumble and bumps first.
//   2. Voicing: speech (vowels) is periodic at the voice's pitch, 80..400 Hz. Each frame's
//      normalised autocorrelation must show a real pitch peak in that range (a dip, then a
//      rise): voiced sound (talking, singing) has one; noise (fans, hiss, clicks, claps, door
//      bangs, rustling) and smooth hum or rumble do not.
//   3. Start of speech: the last minSpeechMs are all louder than noise + startMarginDb (and
//      > minSpeechDb) AND at least startVoicedRatio of them are voiced.
//   4. End of speech: quieter than noise + stopMarginDb for hangoverMs.
//   5. An utterance is sent only if it lasted minUtteranceMs AND contained minVoicedMs of voiced
//      sound; otherwise it is discarded (too short / not speech).
//   6. The noise floor adapts on quiet frames, and also rises slowly towards LOUD UNVOICED sound,
//      so a running fan or a hissing radio stops triggering after a moment.
//
// One sensitivity knob (1 = only clear, close speech .. 10 = very sensitive) sets all thresholds
// (vadConfigForSensitivity). Background voices (a TV) are still voices: use push-to-talk there.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace robot {

struct VadConfig {
  uint32_t sampleRate = 16000;
  uint32_t frameMs = 20;
  // Defaults = sensitivity 5 (see vadConfigForSensitivity).
  float startMarginDb = 13.0f;
  float stopMarginDb = 6.0f;
  float minSpeechDb = -53.0f;      // absolute dBFS floor; quieter is never speech
  uint32_t minSpeechMs = 200;      // loud time needed to declare speech
  uint32_t hangoverMs = 800;       // trailing silence that ends an utterance
  uint32_t minUtteranceMs = 400;   // shorter utterances are discarded
  uint32_t maxUtteranceMs = 12000;
  float noiseAdapt = 0.05f;        // EMA weight per quiet frame
  float initialNoiseDb = -70.0f;
  // speech-likeness
  bool requireVoicing = true;
  float voicingThreshold = 0.46f;  // normalised autocorrelation peak at a pitch of 80..400 Hz
  float startVoicedRatio = 0.47f;  // share of the start window that must be voiced
  uint32_t minVoicedMs = 200;      // voiced time an utterance needs to be sent
  float unvoicedRise = 0.03f;      // floor rise per loud unvoiced frame (fans, hiss, TV static)
};

// 1 (least sensitive) .. 10 (most sensitive); 5 = the defaults above.
VadConfig vadConfigForSensitivity(int sensitivity);

enum class VadEvent : uint8_t {
  None = 0,
  SpeechStart,  // caller should begin capturing (including pre-roll)
  SpeechEnd,    // valid utterance complete
  Discard,      // too short or not speech: drop the capture (discardReason())
};

class Vad {
 public:
  explicit Vad(const VadConfig& cfg = VadConfig());
  void reset();
  // New thresholds (e.g. the sensitivity setting changed); keeps the learned noise floor.
  void setConfig(const VadConfig& cfg) { cfg_ = cfg; }
  // Forget any speech in progress but keep the learned noise floor (used when re-arming the
  // microphone after the robot has spoken).
  void resetSpeech();
  VadEvent processFrame(const int16_t* pcm, size_t n);

  bool inSpeech() const { return inSpeech_; }
  bool truncated() const { return truncated_; }  // last SpeechEnd hit maxUtteranceMs
  const char* discardReason() const { return discardReason_; }  // "too_short" | "not_speech"
  float levelDb() const { return levelDb_; }
  float noiseDb() const { return noiseDb_; }
  bool lastFrameVoiced() const { return voiced_; }
  float lastVoicing() const { return voicing_; }
  uint32_t speechMs() const { return speechMs_; }
  uint32_t voicedMs() const { return voicedMs_; }
  // 0..100 level for the OLED listening bars (relative to the noise floor).
  uint8_t uiLevel() const;
  const VadConfig& config() const { return cfg_; }

  static float frameDb(const int16_t* pcm, size_t n);
  // Normalised autocorrelation peak for pitches 80..400 Hz (0 = noise .. 1 = perfectly periodic).
  static float voicing(const float* x, size_t n, uint32_t sampleRate);

 private:
  static constexpr int kWindow = 32;  // start window, in frames (>= minSpeechMs / frameMs)

  VadConfig cfg_;
  bool inSpeech_ = false;
  bool truncated_ = false;
  bool voiced_ = false;
  const char* discardReason_ = "too_short";
  float levelDb_ = -100.0f;
  float noiseDb_ = -70.0f;
  float voicing_ = 0;
  float hpPrevIn_ = 0, hpPrevOut_ = 0, hp2PrevIn_ = 0, hp2PrevOut_ = 0;  // high-pass state
  uint32_t quietMs_ = 0;
  uint32_t speechMs_ = 0;
  uint32_t voicedMs_ = 0;
  uint32_t framesSeen_ = 0;
  // the last frames' flags for the start decision (ring)
  bool loudHist_[kWindow] = {};
  bool voicedHist_[kWindow] = {};
  int histPos_ = 0;
};

const char* toString(VadEvent e);

}  // namespace robot
