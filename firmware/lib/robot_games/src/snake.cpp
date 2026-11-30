#include "snake.h"

namespace games {

namespace {
bool opposite(Snake::Dir a, Snake::Dir b) { return ((int)a + 2) % 4 == (int)b; }
}  // namespace

void Snake::reset(int w, int h, uint32_t seed) {
  w_ = w < 6 ? 6 : (w > kMaxW ? kMaxW : w);
  h_ = h < 6 ? 6 : (h > kMaxH ? kMaxH : h);
  rng_.reseed(seed);
  len_ = 3;
  head_ = 2;
  int y = h_ / 2;
  for (int i = 0; i < 3; i++) body_[i] = Cell{(int8_t)(w_ / 4 + i), (int8_t)y};
  dir_ = Dir::Right;
  queued_ = 0;
  grow_ = 0;
  score_ = 0;
  acc_ = 0;
  over_ = won_ = false;
  placeFood();
}

void Snake::turn(Dir d) {
  if (queued_ >= 2) return;
  Dir last = queued_ ? queue_[queued_ - 1] : dir_;
  if (d == last || opposite(d, last)) return;
  queue_[queued_++] = d;
}

uint32_t Snake::stepMs() const {
  int ms = 170 - (len_ - 3) * 3;  // faster as it grows
  return (uint32_t)(ms < 70 ? 70 : ms);
}

bool Snake::occupied(Cell c, bool ignoreTail) const {
  for (int i = 0; i < len_ - (ignoreTail ? 1 : 0); i++)
    if (segment(i) == c) return true;
  return false;
}

void Snake::placeFood() {
  int free = w_ * h_ - len_;
  if (free <= 0) {
    won_ = over_ = true;
    return;
  }
  int k = rng_.below(free);  // the k-th free cell: always terminates, uniform
  for (int y = 0; y < h_; y++)
    for (int x = 0; x < w_; x++) {
      Cell c{(int8_t)x, (int8_t)y};
      if (occupied(c, false)) continue;
      if (k-- == 0) {
        food_ = c;
        return;
      }
    }
}

bool Snake::update(uint32_t ms) {
  if (over_) return false;
  acc_ += ms;
  if (acc_ < stepMs()) return false;
  acc_ -= stepMs();
  if (acc_ > stepMs()) acc_ = 0;  // a long pause (e.g. a menu) does not make it jump
  if (queued_) {
    dir_ = queue_[0];
    queue_[0] = queue_[1];
    queued_--;
  }
  Cell h = segment(0);
  switch (dir_) {
    case Dir::Up: h.y--; break;
    case Dir::Down: h.y++; break;
    case Dir::Left: h.x--; break;
    case Dir::Right: h.x++; break;
  }
  bool eats = h == food_;
  // Moving into the cell the tail is leaving is allowed (unless the snake is growing).
  if (h.x < 0 || h.y < 0 || h.x >= w_ || h.y >= h_ || occupied(h, grow_ == 0 && !eats)) {
    over_ = true;
    if (score_ > best) best = score_;
    return true;
  }
  head_ = (head_ + 1) % kCap;
  body_[head_] = h;
  if (eats) {
    grow_ += 1;
    score_ += 10;
    if (score_ > best) best = score_;
  }
  if (grow_ > 0) {
    len_++;
    grow_--;
  }
  if (eats) placeFood();
  return true;
}

}  // namespace games
