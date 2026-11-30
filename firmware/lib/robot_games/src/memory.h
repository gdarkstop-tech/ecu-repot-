// Memory Match: 12 face-down cards (6 pairs). Flip two; a pair stays open, otherwise both turn
// back after a short look. One player (beat your time and moves) or two players taking turns
// (a found pair gives another go).
#pragma once
#include <stdint.h>

#include "game_rng.h"

namespace games {

class Memory {
 public:
  static constexpr int kCols = 4, kRows = 3, kCards = kCols * kRows, kPairs = kCards / 2;
  static constexpr uint32_t kLookMs = 900;  // how long a wrong pair stays visible

  void reset(int players = 1, uint32_t seed = 1);
  bool flip(int card);       // false if not allowed now (matched, open, or two already open)
  void update(uint32_t ms);  // closes a wrong pair after kLookMs; runs the timer

  int face(int card) const { return face_[card]; }  // 0..5 picture
  bool open(int card) const { return open_[card] || matched_[card]; }
  bool matched(int card) const { return matched_[card]; }
  bool justMatched(int card) const { return matched_[card] && matchedAt_[card] + 600 > elapsed_; }
  int moves() const { return moves_; }
  int pairs() const { return pairsFound_; }
  bool over() const { return pairsFound_ == kPairs; }
  uint32_t elapsedMs() const { return elapsed_; }
  int player() const { return player_; }  // 0 or 1 (two players)
  int players() const { return players_; }
  int score(int p) const { return score_[p]; }

  int cursor = 0;
  void moveCursor(int dx, int dy);

 private:
  uint8_t face_[kCards] = {};
  bool open_[kCards] = {}, matched_[kCards] = {};
  uint32_t matchedAt_[kCards] = {};
  int first_ = -1, second_ = -1;
  uint32_t lookLeft_ = 0, elapsed_ = 0;
  int moves_ = 0, pairsFound_ = 0, player_ = 0, players_ = 1;
  int score_[2] = {0, 0};
  bool started_ = false;
};

}  // namespace games
