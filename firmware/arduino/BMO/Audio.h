#pragma once
// Speaker: MAX98357A on I2S0 (BCLK 15, LRC 16, DIN 17, SD 18 = amplifier on/off).
// Microphone: INMP441 on I2S1 (SCK 5, WS 6, SD 7, L/R to GND = left slot). Pins unchanged.
// The speaker plays at the sample rate of what it plays (the gateway's voice is 24 kHz), so the
// answer is not resampled. Microphone and speaker never run at the same time.
#include "BmoLogic.h"

static const int AMP_SD = 18;
static const uint32_t MIC_RATE = 16000;
static const size_t MIC_MAX_SAMPLES = MIC_RATE * 8;    // at most 8 s per question
static const size_t MIC_MIN_SAMPLES = MIC_RATE / 2;    // shorter recordings are not sent
static const size_t TX_FRAMES = 240, TX_DESC = 8;      // 80 ms of buffer at 24 kHz
static const size_t LEAD_MS = 150, TAIL_MS = 200;      // silence around every sound

enum class Sound : uint8_t { None, Reply, Recording, Tone };

static i2s_chan_handle_t audioTX = nullptr, micRX = nullptr;
static bool audioReady = false, audioActive = false, ampOn = false;
static bool micReady = false, micActive = false;
static Sound playing = Sound::None;
static uint32_t playRate = 16000;
static int16_t* replyPCM = nullptr;  // PSRAM, owned here while an answer is playing
static size_t replySamples = 0;
static uint32_t replyRate = 24000;
static int16_t* micPCM = nullptr;    // PSRAM
static size_t micCount = 0;
static size_t audioCursor = 0, leadFrames = 0, bodyFrames = 0, tailFrames = 0;
static uint32_t audioLastProgress = 0;

static void freeReply() {
  if (replyPCM) heap_caps_free(replyPCM);
  replyPCM = nullptr;
  replySamples = 0;
}

// ---------------------------------------------------------------- speaker
static bool initAudio() {
  pinMode(AMP_SD, OUTPUT);
  digitalWrite(AMP_SD, LOW);
  i2s_chan_config_t ch = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  ch.dma_desc_num = TX_DESC;
  ch.dma_frame_num = TX_FRAMES;
  ch.auto_clear = true;  // silence if the queue runs dry
  if (i2s_new_channel(&ch, &audioTX, nullptr) != ESP_OK) return false;
  i2s_std_config_t cfgStd = {};
  cfgStd.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000);
  cfgStd.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
  cfgStd.gpio_cfg.mclk = I2S_GPIO_UNUSED;
  cfgStd.gpio_cfg.bclk = GPIO_NUM_15;
  cfgStd.gpio_cfg.ws = GPIO_NUM_16;
  cfgStd.gpio_cfg.dout = GPIO_NUM_17;
  cfgStd.gpio_cfg.din = I2S_GPIO_UNUSED;
  if (i2s_channel_init_std_mode(audioTX, &cfgStd) != ESP_OK) {
    i2s_del_channel(audioTX);
    audioTX = nullptr;
    return false;
  }
  return true;
}

static void stopAudio() {
  digitalWrite(AMP_SD, LOW);
  ampOn = false;
  if (audioActive && i2s_channel_disable(audioTX) != ESP_OK) audioReady = false;
  audioActive = false;
  if (playing == Sound::Reply) freeReply();
  playing = Sound::None;
}

static bool startSound(Sound what, uint32_t rate, size_t frames) {
  if (!audioReady || audioActive || micActive || !frames) return false;
  digitalWrite(AMP_SD, LOW);
  i2s_std_clk_config_t clk = I2S_STD_CLK_DEFAULT_CONFIG(rate);
  if (i2s_channel_reconfig_std_clock(audioTX, &clk) != ESP_OK) {
    Serial.printf("I2S RATE %lu FAILED\n", (unsigned long)rate);
    return false;
  }
  static const int16_t silence[TX_DESC * TX_FRAMES * 2] = {};
  size_t loaded = 0;
  i2s_channel_preload_data(audioTX, silence, sizeof(silence), &loaded);
  if (i2s_channel_enable(audioTX) != ESP_OK) {
    Serial.println("I2S ENABLE FAILED");
    return false;
  }
  playing = what;
  playRate = rate;
  leadFrames = rate * LEAD_MS / 1000;
  bodyFrames = frames;
  tailFrames = rate * TAIL_MS / 1000;
  if (tailFrames < TX_DESC * TX_FRAMES + 64) tailFrames = TX_DESC * TX_FRAMES + 64;  // drain the DMA
  audioCursor = 0;
  audioLastProgress = millis();
  audioActive = true;
  ampOn = false;
  return true;
}

// Takes ownership of pcm (PSRAM).
static bool playReply(int16_t* pcm, size_t samples, uint32_t rate) {
  freeReply();
  replyPCM = pcm;
  replySamples = samples;
  replyRate = rate;
  if (startSound(Sound::Reply, rate, samples)) return true;
  freeReply();
  return false;
}
static bool playRecording() { return micCount && startSound(Sound::Recording, MIC_RATE, micCount); }
static bool playTone() { return startSound(Sound::Tone, 16000, 16000); }  // 1 s, 440 Hz

static int16_t soundSample(size_t i) {
  switch (playing) {
    case Sound::Reply: return replyPCM[i];
    case Sound::Recording: return micPCM[i] / 2;
    case Sound::Tone: {
      // 440 Hz with a 50 ms fade in and out
      float v = sinf(2.f * 3.14159265f * 440.f * (float)i / 16000.f) * 9000.f;
      size_t edge = i < 800 ? i : (16000 - i < 800 ? 16000 - i : 800);
      return (int16_t)(v * (float)edge / 800.f);
    }
    default: return 0;
  }
}

// Returns true when a sound just finished.
static bool updateAudio() {
  if (!audioActive) return false;
  if (millis() - audioLastProgress > 500) {
    stopAudio();
    Serial.println("AUDIO TIMEOUT");
    return true;
  }
  static int16_t pcm[TX_FRAMES * 2];
  size_t total = leadFrames + bodyFrames + tailFrames;
  size_t n = total - audioCursor;
  if (n > TX_FRAMES) n = TX_FRAMES;
  for (size_t i = 0; i < n; ++i) {
    size_t pos = audioCursor + i;
    int32_t v = 0;
    if (pos >= leadFrames && pos - leadFrames < bodyFrames) v = (int32_t)soundSample(pos - leadFrames) * cfg.volume / 100;
    pcm[2 * i] = pcm[2 * i + 1] = (int16_t)v;  // same sound on both I2S slots
  }
  size_t written = 0;
  esp_err_t err = i2s_channel_write(audioTX, pcm, n * 4, &written, 10);
  if ((err != ESP_OK && err != ESP_ERR_TIMEOUT) || written % 4 || written > n * 4) {
    stopAudio();
    Serial.printf("I2S WRITE ERROR: %d\n", (int)err);
    return true;
  }
  if (written) {
    audioCursor += written / 4;
    audioLastProgress = millis();
  }
  if (!ampOn && audioCursor >= TX_DESC * TX_FRAMES) {  // old DMA contents replaced by silence
    digitalWrite(AMP_SD, HIGH);
    ampOn = true;
  }
  if (audioCursor >= total) {
    stopAudio();
    return true;
  }
  return false;
}

// ---------------------------------------------------------------- microphone
static bool micStopEarly = false;     // Talk pressed again: send what we have
static bool micUseVad = true, micQuietNoted = false;
static size_t micLimit = MIC_MAX_SAMPLES;
static bmo::SpeechEnd vad;
static uint32_t micStarted = 0, micLastProgress = 0, micLastLog = 0;
static int32_t micPeak = 0;
static size_t micCalibrate = 0;
static long blockSum = 0;
static int blockN = 0;
enum class MicEnd : uint8_t { Running, Full, Silence, NoSpeech, Early, Failed };
static MicEnd micEnd = MicEnd::Running;

static bool initMic() {
  micPCM = (int16_t*)heap_caps_malloc(MIC_MAX_SAMPLES * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!micPCM) return false;
  i2s_chan_config_t ch = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
  ch.dma_desc_num = 6;
  ch.dma_frame_num = 480;  // 180 ms of buffer
  if (i2s_new_channel(&ch, nullptr, &micRX) == ESP_OK) {
    i2s_std_config_t c = {};
    c.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(MIC_RATE);
    c.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
    c.slot_cfg.slot_mask = I2S_STD_SLOT_BOTH;
    c.gpio_cfg.mclk = I2S_GPIO_UNUSED;
    c.gpio_cfg.bclk = GPIO_NUM_5;
    c.gpio_cfg.ws = GPIO_NUM_6;
    c.gpio_cfg.din = GPIO_NUM_7;
    c.gpio_cfg.dout = I2S_GPIO_UNUSED;
    if (i2s_channel_init_std_mode(micRX, &c) == ESP_OK) return true;
    i2s_del_channel(micRX);
    micRX = nullptr;
  }
  heap_caps_free(micPCM);
  micPCM = nullptr;
  return false;
}

static void stopMic(MicEnd why) {
  if (micActive && i2s_channel_disable(micRX) != ESP_OK) micReady = false;
  micActive = false;
  micEnd = why;
}

static bool startMic(bool useVad, size_t limit = MIC_MAX_SAMPLES) {
  if (!micReady || micActive || audioActive) return false;
  digitalWrite(AMP_SD, LOW);
  micCount = 0;
  micPeak = 0;
  micCalibrate = MIC_RATE / 5;  // first 200 ms: measure the room, not recorded
  blockSum = 0;
  blockN = 0;
  vad = bmo::SpeechEnd();
  micUseVad = useVad;
  micLimit = limit < MIC_MAX_SAMPLES ? limit : MIC_MAX_SAMPLES;
  micStopEarly = false;
  micQuietNoted = false;
  micEnd = MicEnd::Running;
  if (i2s_channel_enable(micRX) != ESP_OK) return false;
  micStarted = micLastProgress = micLastLog = millis();
  micActive = true;
  Serial.println("LISTENING (speaker and motors off)");
  return true;
}

// Returns true when the recording just ended (micEnd says why).
static bool updateMic() {
  if (!micActive) return false;
  static int32_t frames[480 * 2];
  size_t got = 0;
  esp_err_t err = i2s_channel_read(micRX, frames, sizeof(frames), &got, 20);
  if ((err != ESP_OK && err != ESP_ERR_TIMEOUT) || got % 8 || got > sizeof(frames)) {
    stopMic(MicEnd::Failed);
    Serial.printf("MIC READ ERROR: %d\n", (int)err);
    return true;
  }
  if (got) micLastProgress = millis();
  bmo::SpeechEnd::Result vr = bmo::SpeechEnd::Continue;
  for (size_t i = 0; i < got / 8; ++i) {
    int32_t v = frames[2 * i] / 16384;  // 24-bit sample in the top of 32 bits, gain x4
    if (v > 32767) v = 32767;
    if (v < -32768) v = -32768;
    int32_t a = v < 0 ? -v : v;
    blockSum += a;
    if (++blockN == (int)(MIC_RATE / 50)) {  // one 20 ms block
      bmo::SpeechEnd::Result r = vad.update((int)(blockSum / blockN));
      if (r != bmo::SpeechEnd::Continue) vr = r;
      blockSum = 0;
      blockN = 0;
    }
    if (micCalibrate) {
      --micCalibrate;
      continue;
    }
    if (micCount < micLimit) micPCM[micCount++] = (int16_t)v;
    if (a > micPeak) micPeak = a;
  }
  if (millis() - micLastLog >= 500) {
    Serial.printf("MIC peak=%ld floor=%d speech=%d samples=%u\n", (long)micPeak, vad.floorLevel, vad.speechSeen,
                  (unsigned)micCount);
    micPeak = 0;
    micLastLog = millis();
  }
  if (micCount >= micLimit) stopMic(MicEnd::Full);
  else if (micStopEarly) stopMic(MicEnd::Early);
  else if (micUseVad && vr == bmo::SpeechEnd::Ended) stopMic(MicEnd::Silence);
  else if (micUseVad && vr == bmo::SpeechEnd::NoSpeech && !micQuietNoted) {  // levels may just be low
    micQuietNoted = true;
    Serial.printf("MIC: no clear speech level yet (floor %d, peak %d) - recording to the limit\n", vad.floorLevel,
                  vad.peakLevel);
  }
  else if (millis() - micLastProgress > 500 || millis() - micStarted > 10000) {
    stopMic(MicEnd::Failed);
    Serial.println("MIC TIMEOUT");
  }
  if (micActive) return false;
  Serial.printf("RECORDED %.1f s (%s)\n", micCount / (float)MIC_RATE,
                micEnd == MicEnd::Full ? "time limit" : micEnd == MicEnd::Silence ? "you stopped talking"
                : micEnd == MicEnd::NoSpeech ? "no speech heard" : micEnd == MicEnd::Early ? "Talk pressed"
                : "failed");
  return true;
}
