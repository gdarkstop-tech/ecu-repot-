// Snake: classic grid snake with a turn queue (two quick presses both count, never a reversal),
// speeding up as it grows. Fixed-step: update(ms) moves the snake when its step time is reached.
#pragma once
#include <stdint.h>

#include "game_rng.h"

namespace games {

class Snake {
 public:
  static constexpr int kMaxW = 32, kMaxH = 20;
  struct Cell {
    int8_t x, y;
    bool operator==(const Cell& o) const { return x == o.x && y == o.y; }
  };
  enum class Dir : uint8_t { Up, Right, Down, Left };

  void reset(int w = 14, int h = 14, uint32_t seed = 1);  // the colour screen shows 14 x 14
  void turn(Dir d);         // queued; ignored if it would reverse into the neck
  bool update(uint32_t ms);  // true if the snake moved this call
  bool over() const { return over_; }
  bool won() const { return won_; }

  int width() const { return w_; }
  int height() const { return h_; }
  int length() const { return len_; }
  Cell segment(int i) const { return body_[(head_ - i + kCap) % kCap]; }  // 0 = head
  Cell food() const { return food_; }
  Dir dir() const { return dir_; }
  int score() const { return score_; }
  uint32_t stepMs() const;  // current speed
  uint32_t sinceStep() const { return acc_; }  // for smooth drawing between steps
  int best = 0;

 private:
  static constexpr int kCap = kMaxW * kMaxH;
  bool occupied(Cell c, bool ignoreTail) const;
  void placeFood();

  Cell body_[kCap];
  int head_ = 0, len_ = 0, w_ = 0, h_ = 0, grow_ = 0, score_ = 0;
  Dir dir_ = Dir::Right;
  Dir queue_[2];
  int queued_ = 0;
  Cell food_{0, 0};
  uint32_t acc_ = 0;
  bool over_ = false, won_ = false;
  Rng rng_;
};

}  // namespace games
