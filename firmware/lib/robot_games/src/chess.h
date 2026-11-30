// Chess: complete rules and BMO's own engine (no network, no external library).
//
//   Position : 0x88 board, legal move generation (checks, pins, castling through/out of check,
//              en passant, promotion), make / unmake, FEN, Zobrist hash. Verified with perft.
//   ChessGame: a game between two players or against BMO: history, SAN move list, undo, result
//              (checkmate, stalemate, 50-move rule, threefold repetition, insufficient
//              material, resignation, time), optional clocks.
//   Engine   : iterative-deepening alpha-beta with quiescence search, material + piece-square
//              evaluation; difficulty = depth, node budget and a little deliberate imprecision.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "game_rng.h"

namespace games {
namespace chess {

// Pieces: 0 empty; white 1..6, black -1..-6.
enum : int8_t { Empty = 0, Pawn = 1, Knight = 2, Bishop = 3, Rook = 4, Queen = 5, King = 6 };
enum Side : uint8_t { White = 0, Black = 1 };

inline int squareOf(int file, int rank) { return rank * 16 + file; }  // 0x88 square, rank 0 = rank 1
inline int fileOf(int s) { return s & 7; }
inline int rankOf(int s) { return s >> 4; }

struct Move {
  uint8_t from = 0, to = 0;
  int8_t promo = 0;  // promotion piece type (Knight..Queen) or 0
  uint8_t flags = 0;
  enum : uint8_t { Capture = 1, EnPassant = 2, Castle = 4, DoublePush = 8 };
  bool operator==(const Move& o) const { return from == o.from && to == o.to && promo == o.promo; }
  bool valid() const { return from != to; }
};

constexpr int kMaxMoves = 256;
constexpr int kMaxPly = 600;  // game length limit (plies) kept in the undo stack

class Position {
 public:
  Position() { reset(); }
  void reset();                         // standard start position
  bool setFen(const char* fen);         // false (position unchanged) if malformed
  void toFen(char* out, size_t n) const;

  int8_t at(int s) const { return board_[s]; }
  Side side() const { return side_; }
  int epSquare() const { return ep_; }
  uint8_t castling() const { return castle_; }
  int halfmove() const { return half_; }
  int fullmove() const { return full_; }
  uint64_t hash() const { return hash_; }
  int kingSquare(Side s) const { return king_[s]; }

  bool attacked(int s, Side by) const;
  bool inCheck() const { return attacked(king_[side_], (Side)(side_ ^ 1)); }

  int pseudoMoves(Move* out, bool capturesOnly = false) const;
  int legalMoves(Move* out) const;      // up to kMaxMoves
  bool isLegal(const Move& m) const;

  // make() returns false and changes nothing if the move leaves the own king in check.
  bool make(const Move& m);
  void unmake();
  int ply() const { return ply_; }

  bool insufficientMaterial() const;

 private:
  struct Undo {
    Move m;
    int8_t captured, moved;
    uint8_t castle;
    int8_t ep;
    uint16_t half;
    uint64_t hash;
  };
  void clear();
  void computeHash();
  uint64_t epKey() const;  // en passant only counts when a capture there is possible

  int8_t board_[128];
  Side side_ = White;
  uint8_t castle_ = 0;  // 1 = white O-O, 2 = white O-O-O, 4 = black O-O, 8 = black O-O-O
  int8_t ep_ = -1;
  int half_ = 0, full_ = 1;
  int king_[2] = {4, 116};
  uint64_t hash_ = 0;
  Undo undo_[kMaxPly];
  int ply_ = 0;
};

// Moves from `from` (for the UI's move hints). Returns the count.
int movesFrom(const Position& p, int from, Move* out);

uint64_t perft(Position& p, int depth);

// SAN, e.g. "Nf3", "exd5", "O-O", "e8=Q+", "Qh7#". Must be called BEFORE the move is made.
void toSan(const Position& p, const Move& m, char* out, size_t n);
void squareName(int s, char* out);  // "e4"

enum class Result : uint8_t {
  Playing, WhiteMates, BlackMates, Stalemate, FiftyMoves, Repetition, Material, WhiteResigned,
  BlackResigned, WhiteTimeout, BlackTimeout
};
const char* resultText(Result r);  // English, short ("Checkmate - White wins")
bool isDraw(Result r);

class ChessGame {
 public:
  void newGame(uint32_t clockMs = 0);  // 0 = no clocks
  const Position& pos() const { return pos_; }
  Result result() const { return result_; }
  bool over() const { return result_ != Result::Playing; }

  bool play(const Move& m);            // legal moves only; updates result
  bool play(int from, int to, int8_t promo = Queen);
  bool undo();                         // takes back one ply
  void resign(Side s);
  void tick(uint32_t ms);              // runs the clock of the side to move
  uint32_t clock(Side s) const { return clock_[s]; }
  bool timed() const { return timed_; }

  int moveCount() const { return n_; }  // plies played
  const char* san(int i) const { return san_[i]; }
  Move lastMove() const { return n_ ? moves_[n_ - 1] : Move{}; }
  int captured(Side s, int8_t* out) const;  // types of side s's pieces captured so far, in order

 private:
  void updateResult();
  Position pos_;
  Result result_ = Result::Playing;
  Move moves_[kMaxPly];
  char san_[kMaxPly][8];
  int8_t taken_[kMaxPly];  // type of the piece captured by each ply (0 = none)
  uint64_t hashes_[kMaxPly + 1];
  int n_ = 0;
  uint32_t clock_[2] = {0, 0};
  bool timed_ = false;
};

// ---- engine
struct SearchLimits {
  int depth = 4;            // full-width depth (plies)
  uint32_t nodes = 200000;  // node budget (time limit on the robot)
  int noiseCp = 0;          // pick among moves within this many centipawns of the best
};
SearchLimits limitsFor(Difficulty d);
struct SearchResult {
  Move best;
  int score = 0;  // centipawns, side to move
  int depth = 0;  // last completed depth
  uint32_t nodes = 0;
};
SearchResult search(Position& p, const SearchLimits& lim, Rng& rng);
int evaluate(const Position& p);  // centipawns from the side to move's point of view

}  // namespace chess
}  // namespace games
