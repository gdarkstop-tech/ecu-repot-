#include "xo.h"

namespace games {

namespace {
const int8_t kLines[8][3] = {{0, 1, 2}, {3, 4, 5}, {6, 7, 8}, {0, 3, 6}, {1, 4, 7}, {2, 5, 8}, {0, 4, 8}, {2, 4, 6}};
Mark other(Mark m) { return m == Mark::X ? Mark::O : Mark::X; }
}  // namespace

void Xo::reset(Mark first) {
  for (auto& c : board_) c = Mark::None;
  turn_ = first == Mark::O ? Mark::O : Mark::X;
  winner_ = Mark::None;
  draw_ = false;
  line_[0] = line_[1] = line_[2] = -1;
  moves_ = 0;
  last_ = -1;
  cursor_ = 4;
}

void Xo::resetScores() {
  scoreX = scoreO = draws = 0;
  nextFirst = Mark::X;
}

Mark Xo::lineWinner(const Mark* b, int8_t* line) {
  for (const auto& l : kLines) {
    if (b[l[0]] != Mark::None && b[l[0]] == b[l[1]] && b[l[1]] == b[l[2]]) {
      if (line) line[0] = l[0], line[1] = l[1], line[2] = l[2];
      return b[l[0]];
    }
  }
  return Mark::None;
}

bool Xo::play(int cell) {
  if (over() || cell < 0 || cell > 8 || board_[cell] != Mark::None) return false;
  board_[cell] = turn_;
  moves_++;
  last_ = cell;
  winner_ = lineWinner(board_, line_);
  if (winner_ != Mark::None) {
    (winner_ == Mark::X ? scoreX : scoreO)++;
  } else if (moves_ == 9) {
    draw_ = true;
    draws++;
  }
  if (over()) nextFirst = other(nextFirst);
  turn_ = other(turn_);
  return true;
}

void Xo::moveCursor(int dx, int dy) {
  int x = (cursor_ % 3 + dx + 3) % 3, y = (cursor_ / 3 + dy + 3) % 3;
  cursor_ = y * 3 + x;
}

// Score from `me`'s point of view: +10 - depth for a win (faster is better), -10 + depth for a loss.
int Xo::minimax(Mark* b, Mark toMove, Mark me, int depth) {
  Mark w = lineWinner(b, nullptr);
  if (w != Mark::None) return w == me ? 10 - depth : depth - 10;
  bool full = true;
  int best = toMove == me ? -100 : 100;
  for (int i = 0; i < 9; i++) {
    if (b[i] != Mark::None) continue;
    full = false;
    b[i] = toMove;
    int s = minimax(b, other(toMove), me, depth + 1);
    b[i] = Mark::None;
    if (toMove == me ? s > best : s < best) best = s;
  }
  return full ? 0 : best;
}

int Xo::bestMove(Difficulty d, Rng& rng) const {
  if (over()) return -1;
  int free[9], nFree = 0;
  for (int i = 0; i < 9; i++)
    if (board_[i] == Mark::None) free[nFree++] = i;
  int optimalPct = d == Difficulty::Hard ? 100 : d == Difficulty::Medium ? 70 : 30;
  if (rng.below(100) >= optimalPct) return free[rng.below(nFree)];
  Mark b[9];
  for (int i = 0; i < 9; i++) b[i] = board_[i];
  int best = -1000, bestCells[9], nBest = 0;
  for (int k = 0; k < nFree; k++) {
    int i = free[k];
    b[i] = turn_;
    int s = minimax(b, other(turn_), turn_, 1);
    b[i] = Mark::None;
    if (s > best) best = s, nBest = 0;
    if (s == best) bestCells[nBest++] = i;
  }
  return bestCells[rng.below(nBest)];  // equally good moves: vary the game a little
}

}  // namespace games
