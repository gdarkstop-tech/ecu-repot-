// Four in a Row: 7 columns x 6 rows, discs fall to the lowest free cell; four in a line
// (across, down or diagonal) wins. Two players, or one against BMO (alpha-beta search; deeper and
// more careful on higher levels).
#pragma once
#include <stdint.h>

#include "game_rng.h"

namespace games {

class Four {
 public:
  static constexpr int kCols = 7, kRows = 6;
  enum Disc : uint8_t { None = 0, Red = 1, Yellow = 2 };

  void reset(Disc first = Yellow);  // keeps the scores; player 1 (yellow) starts
  Disc at(int col, int row) const { return cell_[row][col]; }  // row 0 = bottom
  Disc turn() const { return turn_; }
  bool over() const { return winner_ != None || draw_; }
  Disc winner() const { return winner_; }
  bool draw() const { return draw_; }
  bool canDrop(int col) const { return col >= 0 && col < kCols && !over() && height_[col] < kRows; }
  int drop(int col);  // row where the disc landed, -1 if not possible
  int lastCol() const { return lastCol_; }
  int lastRow() const { return lastRow_; }
  // The winning four (cols and rows), valid when winner() != None.
  const int8_t* winCols() const { return winC_; }
  const int8_t* winRows() const { return winR_; }

  int cursor = 3;  // column chosen with the controller
  void moveCursor(int d) { cursor = (cursor + d + kCols) % kCols; }

  int bestMove(Difficulty d, Rng& rng);  // BMO's column (-1 if over)

  int winsRed = 0, winsYellow = 0, draws = 0;
  Disc nextFirst = Yellow;

 private:
  bool fourAt(int col, int row, bool record);
  int negamax(int depth, int alpha, int beta, Disc me);
  int evaluate(Disc me) const;

  Disc cell_[kRows][kCols] = {};
  int8_t height_[kCols] = {};
  Disc turn_ = Red, winner_ = None;
  bool draw_ = false;
  int moves_ = 0;
  int lastCol_ = -1, lastRow_ = -1;
  int8_t winC_[4] = {}, winR_[4] = {};
};

}  // namespace games
