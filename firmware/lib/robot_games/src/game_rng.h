// Small deterministic random generator for the games (seedable, so tests can replay a game).
#pragma once
#include <stdint.h>

namespace games {

class Rng {
 public:
  explicit Rng(uint32_t seed = 0x9E3779B9u) { reseed(seed); }
  void reseed(uint32_t s) { s_ = s ? s : 0x9E3779B9u; }
  uint32_t next() {  // xorshift32
    s_ ^= s_ << 13;
    s_ ^= s_ >> 17;
    s_ ^= s_ << 5;
    return s_;
  }
  int below(int n) { return n > 0 ? (int)(next() % (uint32_t)n) : 0; }  // 0 .. n-1
  float unit() { return (next() >> 8) * (1.0f / 16777216.0f); }        // 0 .. <1

 private:
  uint32_t s_;
};

enum class Difficulty : uint8_t { Easy, Medium, Hard };

}  // namespace games
