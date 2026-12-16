#pragma once
// Speaker: MAX98357A on I2S0 (BCLK 15, LRC 16, DIN 17, SD 18 = amplifier on/off), played at the
// rate of the sound itself (the gateway's voice is 24 kHz). Microphone: INMP441 on I2S1 (SCK 5,
// WS 6, SD 7, L/R to GND). They never run at the same time: a sound stops hands-free listening.
#include "BmoLogic.h"

static const int AMP_SD = 18;
static const uint32_t MIC_RATE = 16000;
static const size_t MIC_MAX_SAMPLES = MIC_RATE * 8, MIC_MIN_SAMPLES = MIC_RATE / 2;  // 8 s max, 0.5 s min
static const size_t TX_FRAMES = 240, TX_DESC = 8, LEAD_MS = 150, TAIL_MS = 200;    // silence around sounds

enum class Sound : uint8_t { None, Reply, Recording, Tone, Chirp };  // Chirp: BMO's offline "beep-boop" voice
static i2s_chan_handle_t audioTX = nullptr, micRX = nullptr;
static bool audioReady = false, audioActive = false, ampOn = false, micReady = false, micActive = false;
static Sound playing = Sound::None;
static int16_t* replyPCM = nullptr;  // PSRAM, owned here while an answer plays
static int16_t* micPCM = nullptr;    // PSRAM
static size_t micCount = 0, audioCursor = 0, leadFrames = 0, bodyFrames = 0, tailFrames = 0;
static uint32_t audioLastProgress = 0;

static void micYield();  // below: ends hands-free waiting so a sound can play

static void freeReply() {
  if (replyPCM) heap_caps_free(replyPCM);
  replyPCM = nullptr;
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
  i2s_std_config_t c = {};
  c.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000);
  c.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
  c.gpio_cfg.mclk = I2S_GPIO_UNUSED;
  c.gpio_cfg.bclk = GPIO_NUM_15;
  c.gpio_cfg.ws = GPIO_NUM_16;
  c.gpio_cfg.dout = GPIO_NUM_17;
  c.gpio_cfg.din = I2S_GPIO_UNUSED;
  if (i2s_channel_init_std_mode(audioTX, &c) == ESP_OK) return true;
  i2s_del_channel(audioTX);
  audioTX = nullptr;
  return false;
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
  micYield();
  if (!audioReady || audioActive || micActive || !frames) return false;
  digitalWrite(AMP_SD, LOW);
  i2s_std_clk_config_t clk = I2S_STD_CLK_DEFAULT_CONFIG(rate);
  if (i2s_channel_reconfig_std_clock(audioTX, &clk) != ESP_OK) return false;
  static const int16_t silence[TX_DESC * TX_FRAMES * 2] = {};
  size_t loaded = 0;
  i2s_channel_preload_data(audioTX, silence, sizeof(silence), &loaded);
  if (i2s_channel_enable(audioTX) != ESP_OK) return false;
  playing = what;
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

static bool playReply(int16_t* pcm, size_t samples, uint32_t rate) {  // takes ownership of pcm
  freeReply();
  replyPCM = pcm;
  if (startSound(Sound::Reply, rate, samples)) return true;
  freeReply();
  return false;
}
static bool playRecording() { return micCount && startSound(Sound::Recording, MIC_RATE, micCount); }
static bool playTone() { return startSound(Sound::Tone, 16000, 16000); }  // 1 s, 440 Hz
static uint8_t chirpSeed = 0;
static bool playChirp() {  // six gliding robot notes, 0.6 s, a different tune each time
  chirpSeed = random(6);
  return startSound(Sound::Chirp, 16000, 9600);
}

static int16_t soundSample(size_t i) {
  if (playing == Sound::Reply) return replyPCM[i];
  if (playing == Sound::Recording) return micPCM[i] / 2;
  if (playing == Sound::Chirp) {  // pure function of i: a note is 100 ms, its pitch glides up or down
    static const uint16_t base[6] = {880, 1320, 990, 1480, 760, 1170};
    size_t note = i / 1600, t = i % 1600;
    float f0 = base[(note + chirpSeed) % 6], f1 = f0 * ((note + chirpSeed) % 2 ? 1.35f : 0.75f), s = t / 16000.f;
    float phase = 2.f * 3.14159265f * (f0 * s + (f1 - f0) * s * s / 0.2f);
    return (int16_t)(sinf(phase) * sinf(3.14159265f * t / 1600.f) * 7000.f);
  }
  if (playing != Sound::Tone) return 0;
  float v = sinf(2.f * 3.14159265f * 440.f * (float)i / 16000.f) * 9000.f;  // 50 ms fade in and out
  size_t edge = i < 800 ? i : (16000 - i < 800 ? 16000 - i : 800);
  return (int16_t)(v * (float)edge / 800.f);
}

// Fills the speaker's whole buffer (80 ms at 24 kHz) each call, so a small drawing (BMO's moving
// mouth) can run between two calls without a gap in the sound. True when a sound just finished.
static bool updateAudio() {
  if (!audioActive) return false;
  if (millis() - audioLastProgress > 500) {
    stopAudio();
    Serial.println("AUDIO TIMEOUT");
    return true;
  }
  static int16_t pcm[TX_FRAMES * 2];
  size_t total = leadFrames + bodyFrames + tailFrames;
  for (size_t round = 0; round <= TX_DESC; round++) {
    size_t n = total - audioCursor;
    if (n > TX_FRAMES) n = TX_FRAMES;
    for (size_t i = 0; i < n; ++i) {
      size_t pos = audioCursor + i;
      int32_t v = pos >= leadFrames && pos - leadFrames < bodyFrames ? (int32_t)soundSample(pos - leadFrames) * cfg.volume / 100 : 0;
      pcm[2 * i] = pcm[2 * i + 1] = (int16_t)v;  // same sound on both I2S slots
    }
    size_t written = 0;
    esp_err_t err = i2s_channel_write(audioTX, pcm, n * 4, &written, round ? 0 : 10);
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
    if (written < n * 4) break;  // the buffer is full
  }
  return false;
}

// 0..3: how loud BMO's voice is right now, for the moving mouth (what the speaker plays is about
// one buffer behind what was last written).
static int speechLevel() {
  if (playing == Sound::Chirp) return 1 + millis() / 100 % 3;
  if (playing != Sound::Reply || !replyPCM) return 0;
  long pos = (long)audioCursor - (long)leadFrames - (long)(TX_DESC * TX_FRAMES);
  if (pos < 0 || (size_t)pos >= bodyFrames) return 0;
  long sum = 0;
  int n = 0;
  for (size_t i = (size_t)pos; i < bodyFrames && n < 600; i += 2, n++) sum += abs(replyPCM[i]);
  long avg = n ? sum / n : 0;
  return avg < 600 ? 0 : avg < 2200 ? 1 : avg < 5500 ? 2 : 3;
}

// ---------------------------------------------------------------- microphone
// Hands-free: micStandby = waiting for speech (the screen may draw meanwhile; only the last 0.4 s
// is kept, so the first word is not cut). Once speech starts it records like before, until
// 1.2 s of quiet. micHandsFree = this recording came from hands-free listening.
enum class MicEnd : uint8_t { Running, Full, Silence, NoSpeech, Failed };
static MicEnd micEnd = MicEnd::Running;
static bool micUseVad = true, micQuietNoted = false, micStandby = false, micHandsFree = false;
static const size_t MIC_PREROLL = MIC_RATE * 2 / 5;
static const int HANDS_FREE_START = 6;  // 120 ms of clear sound, so a click is not speech
static size_t micLimit = MIC_MAX_SAMPLES, micCalibrate = 0;
static bmo::SpeechEnd vad;
static uint32_t micStarted = 0, micLastProgress = 0, micLastLog = 0;
static int32_t micPeak = 0;
static long blockSum = 0;
static int blockN = 0;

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

static bool micRecording() { return micActive && !micStandby; }  // no drawing while true

static void stopMic(MicEnd why) {
  if (micActive && i2s_channel_disable(micRX) != ESP_OK) micReady = false;
  micActive = micStandby = false;
  micEnd = why;
}

static void micYield() {  // ends hands-free waiting (not a recording in progress)
  if (!micActive || !micStandby) return;
  stopMic(MicEnd::Failed);
  micHandsFree = false;
}

static bool startMic(bool useVad, size_t limit = MIC_MAX_SAMPLES, bool handsFree = false) {
  if (!micReady || micActive || audioActive) return false;
  digitalWrite(AMP_SD, LOW);
  micCount = blockSum = blockN = micPeak = 0;
  micCalibrate = MIC_RATE / 5;  // first 200 ms: measure the room, not recorded
  vad = bmo::SpeechEnd();
  if (handsFree) vad.startRun = HANDS_FREE_START;
  micUseVad = useVad || handsFree;
  micStandby = micHandsFree = handsFree;
  micLimit = limit < MIC_MAX_SAMPLES ? limit : MIC_MAX_SAMPLES;
  micQuietNoted = false;
  micEnd = MicEnd::Running;
  if (i2s_channel_enable(micRX) != ESP_OK) return (void)(micStandby = micHandsFree = false), false;
  micStarted = micLastProgress = micLastLog = millis();
  micActive = true;
  Serial.println(handsFree ? "HANDS-FREE: waiting for you to talk" : "LISTENING (speaker and motors off)");
  return true;
}

static bool updateMic() {  // true when the recording just ended (micEnd says why)
  if (!micActive) return false;
  static int32_t frames[480 * 2];
  size_t got = 0;
  esp_err_t err = i2s_channel_read(micRX, frames, sizeof(frames), &got, micStandby ? 0 : 20);
  if ((err != ESP_OK && err != ESP_ERR_TIMEOUT) || got % 8 || got > sizeof(frames)) {
    stopMic(MicEnd::Failed);
    Serial.printf("MIC READ ERROR: %d\n", (int)err);
    return true;
  }
  if (got) micLastProgress = millis();
  bmo::SpeechEnd::Result vr = bmo::SpeechEnd::Continue;
  for (size_t i = 0; i < got / 8; ++i) {
    int32_t v = constrain(frames[2 * i] / 16384, -32768, 32767);  // 24-bit sample at the top, gain x4
    int32_t a = v < 0 ? -v : v;
    blockSum += a;
    if (++blockN == (int)(MIC_RATE / 50)) {  // one 20 ms block
      bmo::SpeechEnd::Result r = vad.update((int)(blockSum / blockN));
      if (r != bmo::SpeechEnd::Continue) vr = r;
      blockSum = blockN = 0;
    }
    if (micCalibrate) {
      --micCalibrate;
      continue;
    }
    if (micCount < micLimit) micPCM[micCount++] = (int16_t)v;
    if (a > micPeak) micPeak = a;
  }
  if (micStandby) {
    if (vad.speechSeen) {
      micStandby = false;
      micStarted = millis();
      Serial.println("HEARD YOU: recording until you stop talking");
    } else {
      if (micCount > 2 * MIC_PREROLL) {  // keep only the last 0.4 s
        memmove(micPCM, micPCM + micCount - MIC_PREROLL, MIC_PREROLL * sizeof(int16_t));
        micCount = MIC_PREROLL;
      }
      if (vr == bmo::SpeechEnd::NoSpeech) {  // 4 s of quiet: measure the room again
        vad = bmo::SpeechEnd();
        vad.startRun = HANDS_FREE_START;
        micStarted = millis();
      }
      if (millis() - micLastProgress > 500) {
        stopMic(MicEnd::Failed);
        micHandsFree = false;
        Serial.println("MIC TIMEOUT");
      }
      return false;
    }
  }
  if (millis() - micLastLog >= 500) {
    Serial.printf("MIC peak=%ld floor=%d speech=%d samples=%u\n", (long)micPeak, vad.floorLevel, vad.speechSeen, (unsigned)micCount);
    micPeak = 0;
    micLastLog = millis();
  }
  if (micCount >= micLimit) stopMic(MicEnd::Full);
  else if (micUseVad && vr == bmo::SpeechEnd::Ended) stopMic(MicEnd::Silence);
  else if (micUseVad && vr == bmo::SpeechEnd::NoSpeech && !micQuietNoted) {  // levels may just be low
    micQuietNoted = true;
    Serial.printf("MIC: no clear speech yet (floor %d, peak %d) - recording to the limit\n", vad.floorLevel, vad.peakLevel);
  } else if (millis() - micLastProgress > 500 || millis() - micStarted > 10000) {
    stopMic(MicEnd::Failed);
    Serial.println("MIC TIMEOUT");
  }
  if (micActive) return false;
  if (micEnd == MicEnd::Silence && micCount > MIC_RATE * 13 / 10) micCount -= MIC_RATE * 7 / 10;  // keep 0.3 s of the quiet end
  static const char* const why[] = {"", "time limit", "you stopped talking", "no speech heard", "failed"};
  Serial.printf("RECORDED %.1f s (%s)\n", micCount / (float)MIC_RATE, why[(int)micEnd]);
  return true;
}
