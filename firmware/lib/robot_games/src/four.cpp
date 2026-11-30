#include "four.h"

namespace games {

namespace {
const int kDirs[4][2] = {{1, 0}, {0, 1}, {1, 1}, {1, -1}};
const int kOrder[7] = {3, 2, 4, 1, 5, 0, 6};  // centre first: better pruning, more natural play
Four::Disc other(Four::Disc d) { return d == Four::Red ? Four::Yellow : Four::Red; }
constexpr int kWin = 100000;
}  // namespace

void Four::reset(Disc first) {
  for (auto& row : cell_)
    for (auto& c : row) c = None;
  for (auto& h : height_) h = 0;
  turn_ = first == Yellow ? Yellow : Red;
  winner_ = None;
  draw_ = false;
  moves_ = 0;
  lastCol_ = lastRow_ = -1;
  cursor = 3;
}

bool Four::fourAt(int col, int row, bool record) {
  Disc d = cell_[row][col];
  if (d == None) return false;
  for (const auto& dir : kDirs) {
    int n = 1, c0 = col, r0 = row;
    for (int k = 1; k < 4; k++) {  // backwards
      int c = col - dir[0] * k, r = row - dir[1] * k;
      if (c < 0 || c >= kCols || r < 0 || r >= kRows || cell_[r][c] != d) break;
      n++, c0 = c, r0 = r;
    }
    for (int k = 1; k < 4; k++) {  // forwards
      int c = col + dir[0] * k, r = row + dir[1] * k;
      if (c < 0 || c >= kCols || r < 0 || r >= kRows || cell_[r][c] != d) break;
      n++;
    }
    if (n >= 4) {
      if (record)
        for (int k = 0; k < 4; k++) winC_[k] = (int8_t)(c0 + dir[0] * k), winR_[k] = (int8_t)(r0 + dir[1] * k);
      return true;
    }
  }
  return false;
}

int Four::drop(int col) {
  if (!canDrop(col)) return -1;
  int row = height_[col]++;
  cell_[row][col] = turn_;
  moves_++;
  lastCol_ = col, lastRow_ = row;
  if (fourAt(col, row, true)) {
    winner_ = turn_;
    (winner_ == Red ? winsRed : winsYellow)++;
  } else if (moves_ == kCols * kRows) {
    draw_ = true;
    draws++;
  }
  if (over()) nextFirst = other(nextFirst);
  turn_ = other(turn_);
  return row;
}

// Every window of four cells: points for windows only `me` can still complete, minus the same
// for the opponent; plus the centre column.
int Four::evaluate(Disc me) const {
  int score = 0;
  Disc them = other(me);
  for (int r = 0; r < kRows; r++)
    if (cell_[r][3] == me) score += 4;
    else if (cell_[r][3] == them) score -= 4;
  for (const auto& dir : kDirs) {
    for (int r = 0; r < kRows; r++) {
      for (int c = 0; c < kCols; c++) {
        int ec = c + dir[0] * 3, er = r + dir[1] * 3;
        if (ec < 0 || ec >= kCols || er < 0 || er >= kRows) continue;
        int mine = 0, theirs = 0;
        for (int k = 0; k < 4; k++) {
          Disc d = cell_[r + dir[1] * k][c + dir[0] * k];
          mine += d == me, theirs += d == them;
        }
        if (theirs == 0) score += mine == 3 ? 40 : mine == 2 ? 6 : 0;
        if (mine == 0) score -= theirs == 3 ? 50 : theirs == 2 ? 6 : 0;
      }
    }
  }
  return score;
}

// Search on the bare board (no scores, no "last move"): `me` is the side to move.
int Four::negamax(int depth, int alpha, int beta, Disc me) {
  int best = -kWin * 2, empty = 0;
  for (int c = 0; c < kCols; c++) empty += kRows - height_[c];
  if (empty == 0) return 0;
  for (int c : kOrder) {
    if (height_[c] >= kRows) continue;
    int row = height_[c]++;
    cell_[row][c] = me;
    int s;
    if (fourAt(c, row, false)) s = kWin + depth;  // sooner wins score higher
    else if (empty == 1) s = 0;
    else if (depth <= 1) s = -evaluate(other(me));
    else s = -negamax(depth - 1, -beta, -alpha, other(me));
    cell_[row][c] = None;
    height_[c]--;
    if (s > best) best = s;
    if (best > alpha) alpha = best;
    if (alpha >= beta) break;
  }
  return best;
}

int Four::bestMove(Difficulty d, Rng& rng) {
  if (over()) return -1;
  int depth = d == Difficulty::Hard ? 7 : d == Difficulty::Medium ? 4 : 2;
  int randomPct = d == Difficulty::Easy ? 35 : d == Difficulty::Medium ? 10 : 0;
  int legal[kCols], n = 0;
  for (int c : kOrder)
    if (canDrop(c)) legal[n++] = c;
  if (rng.below(100) < randomPct) return legal[rng.below(n)];
  Disc me = turn_;
  int best = -kWin * 3, choice = legal[0];
  for (int i = 0; i < n; i++) {
    int c = legal[i];
    int row = height_[c]++;
    cell_[row][c] = me;
    int s = fourAt(c, row, false) ? kWin * 2 : -negamax(depth - 1, -kWin * 3, kWin * 3, other(me));
    cell_[row][c] = None;
    height_[c]--;
    if (s > best) best = s, choice = c;
  }
  return choice;
}

}  // namespace games
