#include "pong.h"

#include <math.h>

namespace games {

namespace {
float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
constexpr float kPaddleSpeed = 330;  // px/s at full stick
constexpr float kStartSpeed = 260, kMaxSpeed = 620;
}  // namespace

void Pong::reset(bool vsBmo, Difficulty d, uint32_t seed) {
  vsBmo_ = vsBmo;
  diff_ = d;
  rng_.reseed(seed);
  score_[0] = score_[1] = 0;
  paddle_[0] = paddle_[1] = (kTop + kBottom) / 2;
  serveTo_ = rng_.below(2);
  launch(serveTo_);
}

void Pong::launch(int towards) {
  bx_ = kW / 2;
  by_ = (kTop + kBottom) / 2;
  vx_ = vy_ = 0;
  serveTo_ = towards;
  wait_ = 1500;
  rally_ = 0;
  aimOffset_ = 0;
}

void Pong::serve() {
  if (!wait_ || over()) return;
  wait_ = 0;
  float ang = (rng_.unit() - 0.5f) * 0.8f;  // up to about +-23 degrees
  vx_ = (serveTo_ == 0 ? -1 : 1) * kStartSpeed * cosf(ang);
  vy_ = kStartSpeed * sinf(ang);
}

float Pong::bmoInput(float dt) {
  (void)dt;
  // BMO watches the ball only when it comes towards it; how precisely depends on the difficulty.
  float target = (kTop + kBottom) / 2;
  if (vx_ > 0) target = by_ + aimOffset_;
  float slack = diff_ == Difficulty::Easy ? 26 : diff_ == Difficulty::Medium ? 12 : 4;
  float d = target - paddle_[1];
  if (fabsf(d) < slack) return 0;
  float maxIn = diff_ == Difficulty::Easy ? 0.55f : diff_ == Difficulty::Medium ? 0.8f : 1.0f;
  return clampf(d / 40.0f, -maxIn, maxIn);
}

void Pong::update(uint32_t ms, float p1, float p2) {
  if (over()) return;
  for (auto& f : flash_) f = f > ms ? f - ms : 0;
  // Small fixed steps keep collisions exact even at full speed.
  while (ms > 0) {
    uint32_t s = ms > 8 ? 8 : ms;
    step(s / 1000.0f, clampf(p1, -1, 1), vsBmo_ ? bmoInput(s / 1000.0f) : clampf(p2, -1, 1));
    ms -= s;
  }
}

void Pong::step(float dt, float p1, float p2) {
  float in[2] = {p1, p2};
  for (int i = 0; i < 2; i++)
    paddle_[i] = clampf(paddle_[i] + in[i] * kPaddleSpeed * dt, kTop + kPaddleH / 2, kBottom - kPaddleH / 2);
  if (wait_) {
    uint32_t ms = (uint32_t)(dt * 1000);
    wait_ = wait_ > ms ? wait_ - ms : 0;
    if (!wait_) {
      wait_ = 1;  // serve() only works while waiting
      serve();
    }
    return;
  }
  bx_ += vx_ * dt;
  by_ += vy_ * dt;
  if (by_ - kBall < kTop) by_ = kTop + kBall, vy_ = fabsf(vy_);
  if (by_ + kBall > kBottom) by_ = kBottom - kBall, vy_ = -fabsf(vy_);
  for (int i = 0; i < 2; i++) {
    float faceX = i == 0 ? kPaddleX + kPaddleW : kW - kPaddleX - kPaddleW;
    bool towards = i == 0 ? vx_ < 0 : vx_ > 0;
    bool reached = i == 0 ? bx_ - kBall <= faceX : bx_ + kBall >= faceX;
    bool notPast = i == 0 ? bx_ > kPaddleX - kBall : bx_ < kW - kPaddleX + kBall;
    if (!towards || !reached || !notPast) continue;
    float off = (by_ - paddle_[i]) / (kPaddleH / 2 + kBall);  // -1 top .. +1 bottom of the paddle
    if (off < -1 || off > 1) continue;
    float speed = sqrtf(vx_ * vx_ + vy_ * vy_) * 1.06f;
    if (speed > kMaxSpeed) speed = kMaxSpeed;
    float ang = off * 1.0f;  // up to about 57 degrees at the paddle's ends
    vx_ = (i == 0 ? 1 : -1) * speed * cosf(ang);
    vy_ = speed * sinf(ang);
    bx_ = i == 0 ? faceX + kBall : faceX - kBall;
    rally_++;
    flash_[i] = 180;
    if (i == 0 && vsBmo_) {  // BMO plans its next return with some error
      float err = diff_ == Difficulty::Easy ? 46 : diff_ == Difficulty::Medium ? 24 : 6;
      aimOffset_ = (rng_.unit() - 0.5f) * 2 * err;
    }
  }
  if (bx_ < -kBall) {
    score_[1]++;
    launch(0);
  } else if (bx_ > kW + kBall) {
    score_[0]++;
    launch(1);
  }
}

}  // namespace games
