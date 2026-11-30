// XO (tic-tac-toe): two players on one robot, or one player against BMO.
//
// BMO plays perfectly on Hard (minimax: never loses), makes the best move about 70 % of the time
// on Medium and 30 % on Easy, otherwise a random legal move. Portable, no display code.
#pragma once
#include <stdint.h>

#include "game_rng.h"

namespace games {

enum class Mark : uint8_t { None, X, O };

class Xo {
 public:
  void reset(Mark first = Mark::X);  // keeps the scores
  void resetScores();

  Mark at(int cell) const { return board_[cell]; }  // cell 0..8, row-major
  Mark turn() const { return turn_; }
  bool over() const { return winner_ != Mark::None || draw_; }
  Mark winner() const { return winner_; }
  bool draw() const { return draw_; }
  // The three winning cells (valid when winner() != None).
  const int8_t* winLine() const { return line_; }
  int moves() const { return moves_; }
  int lastMove() const { return last_; }

  bool play(int cell);  // false if not legal (occupied, out of range or game over)

  // Cursor (controller): moves within the 3x3 grid, wrapping at the edges.
  int cursor() const { return cursor_; }
  void moveCursor(int dx, int dy);
  void setCursor(int cell) { cursor_ = (cell >= 0 && cell < 9) ? cell : cursor_; }

  // BMO's move for the side to play (-1 if the game is over).
  int bestMove(Difficulty d, Rng& rng) const;

  int scoreX = 0, scoreO = 0, draws = 0;
  Mark nextFirst = Mark::X;  // who starts the next round (alternates)

 private:
  static Mark lineWinner(const Mark* b, int8_t* line);
  static int minimax(Mark* b, Mark toMove, Mark me, int depth);

  Mark board_[9] = {};
  Mark turn_ = Mark::X;
  Mark winner_ = Mark::None;
  bool draw_ = false;
  int8_t line_[3] = {-1, -1, -1};
  int moves_ = 0;
  int last_ = -1;
  int cursor_ = 4;
};

}  // namespace games
