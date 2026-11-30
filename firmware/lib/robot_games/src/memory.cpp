#include "memory.h"

namespace games {

void Memory::reset(int players, uint32_t seed) {
  Rng rng(seed);
  for (int i = 0; i < kCards; i++) face_[i] = (uint8_t)(i / 2);
  for (int i = kCards - 1; i > 0; i--) {  // Fisher-Yates shuffle
    int j = rng.below(i + 1);
    uint8_t t = face_[i];
    face_[i] = face_[j];
    face_[j] = t;
  }
  for (int i = 0; i < kCards; i++) open_[i] = matched_[i] = false, matchedAt_[i] = 0;
  first_ = second_ = -1;
  lookLeft_ = elapsed_ = 0;
  moves_ = pairsFound_ = player_ = 0;
  players_ = players == 2 ? 2 : 1;
  score_[0] = score_[1] = 0;
  started_ = false;
  cursor = 0;
}

void Memory::moveCursor(int dx, int dy) {
  int x = (cursor % kCols + dx + kCols) % kCols, y = (cursor / kCols + dy + kRows) % kRows;
  cursor = y * kCols + x;
}

bool Memory::flip(int card) {
  if (card < 0 || card >= kCards || over() || matched_[card] || open_[card] || second_ >= 0) return false;
  started_ = true;
  open_[card] = true;
  if (first_ < 0) {
    first_ = card;
    return true;
  }
  second_ = card;
  moves_++;
  if (face_[first_] == face_[second_]) {
    matched_[first_] = matched_[second_] = true;
    matchedAt_[first_] = matchedAt_[second_] = elapsed_;
    open_[first_] = open_[second_] = false;
    pairsFound_++;
    score_[player_]++;
    first_ = second_ = -1;  // same player goes again
  } else {
    lookLeft_ = kLookMs;
  }
  return true;
}

void Memory::update(uint32_t ms) {
  if (started_ && !over()) elapsed_ += ms;
  if (second_ < 0) return;
  if (lookLeft_ > ms) {
    lookLeft_ -= ms;
    return;
  }
  lookLeft_ = 0;
  open_[first_] = open_[second_] = false;
  first_ = second_ = -1;
  if (players_ == 2) player_ ^= 1;
}

}  // namespace games
