// I2S audio for the standalone robot.
//
// MicInput  : INMP441 on I2S0 (RX), 16 kHz. A capture task converts 24-bit samples to 16-bit
//             with gain + DC removal and queues 20 ms frames. Software mute STOPS the I2S
//             peripheral — muted means no audio is captured at all, not just ignored.
//
// SpeakerOutput : MAX98357A on I2S1 (TX). Reply audio is streamed into an 256 KB PSRAM stream
//             buffer by the network task and drained by a player task. The amplifier's SD pin
//             is driven LOW whenever nothing plays (no hiss, and nothing for the mic to hear).
//
// Neither device can report its own presence over I2S. MicInput therefore reports whether it
// has seen a real, varying signal; the speaker can only be confirmed by a person listening.
#pragma once
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/stream_buffer.h>

#include "conversation.h"
#include "pcm_shaper.h"

namespace robot {

class MicInput {
 public:
  static constexpr uint32_t kRate = 16000;
  static constexpr size_t kFrame = 320;  // 20 ms

  bool begin(bool rightChannel, uint8_t gain);
  void setEnabled(bool on);
  bool enabled() const { return enabled_; }
  void setGain(uint8_t g) { gain_ = g ? g : 1; }
  bool readFrame(int16_t* out, uint32_t timeoutMs);
  bool installed() const { return installed_; }
  bool signalSeen() const { return signalSeen_; }
  uint32_t droppedFrames() const { return dropped_; }
  uint32_t zeroFrames() const { return zeroFrames_; }
  uint32_t framesRead() const { return framesRead_; }

 private:
  static void taskFn(void* self);
  void run();

  QueueHandle_t queue_ = nullptr;
  volatile bool enabled_ = false;
  volatile bool running_ = false;
  bool installed_ = false;
  volatile uint8_t gain_ = 8;
  volatile bool signalSeen_ = false;
  volatile uint32_t dropped_ = 0, zeroFrames_ = 0, framesRead_ = 0;
};

// The MAX98357A speaker path: every sound (tones, AI speech, voice previews, game effects) goes
// through one stream and one task, with the same start-up / shutdown sequence:
//
//   boot   : amp SD (GPIO18) LOW first, I2S installed with zeroed DMA buffers, clocks then run
//            continuously, so the amp only ever sees a valid, stable clock.
//   start  : DMA zeroed -> (after a sample-rate change, clocks settle for kClockSettleMs) ->
//            amp on -> settleMs of pure silence (amp start-up, pop suppression) -> fade-in.
//   play   : volume, soft limiter, fade back in after a network underrun (PcmShaper).
//   end    : fade-out to zero -> silence pushed through the whole DMA ring -> amp off.
//   stop   : the same quick fade-out, the queue is discarded, amp off.
class SpeakerOutput : public IAudioOutput {
 public:
  bool begin();
  bool installed() const { return installed_; }

  // Streaming API used by the gateway client (network task) and by tones / effects.
  bool beginStream(uint32_t sampleRate);
  size_t write(const uint8_t* pcm16le, size_t bytes, uint32_t timeoutMs);
  // delivered = the WHOLE sound arrived; false (with a short reason) when it failed or broke off.
  void endStream(bool delivered = true, const char* why = nullptr);

  void playTone(uint32_t hz, uint32_t ms);
  void setVolume(uint8_t v) { volume_ = v > 100 ? 100 : v; }
  void setSettleMs(uint16_t ms) { settleMs_ = ms > 300 ? 300 : ms; }  // amp start-up silence
  void setAmpHold(bool on) { ampHold_ = on; }  // diagnostic: keep the amp on between sounds

  // IAudioOutput
  bool active() const override;
  uint8_t level() const override { return level_; }
  void stop() override;
  bool lastStreamFailed() const override { return streamFailed_; }
  const char* lastStreamError() const override { return streamError_; }

  bool stopRequested() const { return stopReq_; }
  uint32_t underruns() const { return underruns_; }
  uint32_t ampStarts() const { return ampStarts_; }

  static constexpr uint32_t kClockSettleMs = 20;  // after a sample-rate change, before the amp turns on
  static constexpr uint32_t kFadeInMs = 12, kFadeOutMs = 12, kResumeFadeMs = 5;

 private:
  static void taskFn(void* self);
  void run();
  void ampEnable(bool on);
  void startSound();
  void finishSound(bool quick);
  void writeFrames(const int16_t* stereo, size_t frames);
  void writeSilence(uint32_t ms);

  StreamBufferHandle_t sb_ = nullptr;
  StaticStreamBuffer_t sbStruct_;
  uint8_t* sbStorage_ = nullptr;
  bool installed_ = false;
  volatile bool streaming_ = false;
  volatile bool streamFailed_ = false;
  const char* volatile streamError_ = "";
  volatile bool playing_ = false;
  volatile bool stopReq_ = false;
  volatile uint8_t level_ = 0;
  volatile uint8_t volume_ = 34;
  volatile uint16_t settleMs_ = 40;
  volatile bool ampHold_ = false;
  volatile uint32_t rate_ = 16000;
  volatile uint32_t pendingRate_ = 16000;
  volatile uint32_t underruns_ = 0;
  volatile uint32_t ampStarts_ = 0;
  uint32_t clocksChangedAt_ = 0;
  bool underrun_ = false;
  bool ampOn_ = false;
  PcmShaper shaper_;
};

}  // namespace robot
