// Pong: one player against BMO, or two players (two controllers). Fixed-step physics in a
// 480 x 320 court (same units as the colour screen); the ball speeds up on every hit and its angle
// depends on where it meets the paddle.
#pragma once
#include <stdint.h>

#include "game_rng.h"

namespace games {

class Pong {
 public:
  static constexpr float kW = 480, kH = 320, kTop = 56, kBottom = 312;  // court inside the header
  static constexpr float kPaddleH = 64, kPaddleW = 12, kPaddleX = 24, kBall = 7;  // ball radius
  static constexpr int kWinScore = 7;

  void reset(bool vsBmo, Difficulty d = Difficulty::Medium, uint32_t seed = 1);
  // Paddle input -1 (up) .. +1 (down) per player; p2 is ignored against BMO.
  void update(uint32_t ms, float p1, float p2);
  void serve();  // after a point the ball waits until served (A) or 1.5 s pass

  float paddleY(int player) const { return paddle_[player]; }  // centre
  float ballX() const { return bx_; }
  float ballY() const { return by_; }
  float ballVX() const { return vx_; }
  float ballVY() const { return vy_; }
  bool waiting() const { return wait_ > 0; }
  int score(int player) const { return score_[player]; }
  bool over() const { return score_[0] >= kWinScore || score_[1] >= kWinScore; }
  int winner() const { return score_[0] >= kWinScore ? 0 : (score_[1] >= kWinScore ? 1 : -1); }
  bool vsBmo() const { return vsBmo_; }
  int rally() const { return rally_; }
  uint32_t hitFlashMs(int player) const { return flash_[player]; }  // > 0 just after a hit

 private:
  void step(float dt, float p1, float p2);
  void launch(int towards);
  float bmoInput(float dt);

  float paddle_[2] = {0, 0};
  float bx_ = 0, by_ = 0, vx_ = 0, vy_ = 0;
  int score_[2] = {0, 0};
  int rally_ = 0;
  int serveTo_ = 0;
  uint32_t wait_ = 0;
  uint32_t flash_[2] = {0, 0};
  bool vsBmo_ = true;
  Difficulty diff_ = Difficulty::Medium;
  float aimOffset_ = 0;  // BMO's deliberate imprecision for this rally
  Rng rng_;
};

}  // namespace games
