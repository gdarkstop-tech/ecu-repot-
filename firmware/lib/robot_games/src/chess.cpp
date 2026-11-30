#include "chess.h"

#include <stdio.h>
#include <string.h>

#include <initializer_list>

namespace games {
namespace chess {

namespace {

const int kKnight[8] = {33, 31, 18, 14, -33, -31, -18, -14};
const int kKing[8] = {1, -1, 16, -16, 17, 15, -17, -15};
const int kBishopDir[4] = {17, 15, -17, -15};
const int kRookDir[4] = {1, -1, 16, -16};

inline bool on(int s) { return !(s & 0x88); }
inline int type(int8_t p) { return p < 0 ? -p : p; }
inline Side colorOf(int8_t p) { return p < 0 ? Black : White; }
inline int idx64(int s) { return rankOf(s) * 8 + fileOf(s); }

// ---- Zobrist keys (fixed seed: hashes are the same on every run and on the robot)
struct Keys {
  uint64_t piece[13][64];
  uint64_t side, castle[16], epFile[8];
  Keys() {
    uint64_t x = 0x2545F4914F6CDD1DULL;
    auto next = [&]() {  // splitmix64
      x += 0x9E3779B97F4A7C15ULL;
      uint64_t z = x;
      z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
      z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
      return z ^ (z >> 31);
    };
    for (auto& row : piece)
      for (auto& k : row) k = next();
    side = next();
    for (auto& k : castle) k = next();
    for (auto& k : epFile) k = next();
  }
};
const Keys& keys() {
  static const Keys k;
  return k;
}
inline uint64_t pieceKey(int8_t p, int s) { return keys().piece[p + 6][idx64(s)]; }

// Castling rights lost when a piece moves from / to a square.
uint8_t castleMask(int s) {
  switch (s) {
    case 0: return 2;     // a1
    case 7: return 1;     // h1
    case 4: return 3;     // e1
    case 112: return 8;   // a8
    case 119: return 4;   // h8
    case 116: return 12;  // e8
    default: return 0;
  }
}

}  // namespace

// ------------------------------------------------------------------ Position
void Position::clear() {
  memset(board_, 0, sizeof(board_));
  side_ = White;
  castle_ = 0;
  ep_ = -1;
  half_ = 0;
  full_ = 1;
  king_[0] = king_[1] = -1;
  ply_ = 0;
}

void Position::reset() { setFen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"); }

bool Position::setFen(const char* fen) {
  // Parse into small locals first: a malformed FEN changes nothing (and no 14 KB copy on the stack).
  int8_t board[128];
  memset(board, 0, sizeof(board));
  int kings[2] = {-1, -1};
  Side side;
  uint8_t castle = 0;
  int8_t ep = -1;
  const char* s = fen;
  int rank = 7, file = 0;
  for (; *s && *s != ' '; s++) {
    char c = *s;
    if (c == '/') {
      if (file != 8 || rank == 0) return false;
      rank--, file = 0;
    } else if (c >= '1' && c <= '8') {
      file += c - '0';
      if (file > 8) return false;
    } else {
      const char* names = "pnbrqk";
      const char* f = strchr(names, c | 32);
      if (!f || file > 7) return false;
      int8_t p = (int8_t)(f - names + 1);
      bool white = c < 'a';
      if (p == King) {
        if (kings[white ? White : Black] >= 0) return false;  // one king per side
        kings[white ? White : Black] = squareOf(file, rank);
      }
      board[squareOf(file, rank)] = white ? p : (int8_t)-p;
      file++;
    }
  }
  if (rank != 0 || file != 8 || *s != ' ') return false;
  s++;
  if (*s == 'w') side = White;
  else if (*s == 'b') side = Black;
  else return false;
  s++;
  if (*s++ != ' ') return false;
  if (*s == '-') {
    s++;
  } else {
    for (; *s && *s != ' '; s++) {
      if (*s == 'K') castle |= 1;
      else if (*s == 'Q') castle |= 2;
      else if (*s == 'k') castle |= 4;
      else if (*s == 'q') castle |= 8;
      else return false;
    }
  }
  if (*s++ != ' ') return false;
  if (*s == '-') {
    s++;
  } else {
    if (s[0] < 'a' || s[0] > 'h' || (s[1] != '3' && s[1] != '6')) return false;
    ep = (int8_t)squareOf(s[0] - 'a', s[1] - '1');
    s += 2;
  }
  int half = 0, full = 1;
  if (*s == ' ') sscanf(s, " %d %d", &half, &full);
  if (kings[0] < 0 || kings[1] < 0) return false;
  // Castling rights need the king and rook on their squares.
  if (board[4] != King) castle &= ~3;
  if (board[7] != Rook) castle &= ~1;
  if (board[0] != Rook) castle &= ~2;
  if (board[116] != -King) castle &= ~12;
  if (board[119] != -Rook) castle &= ~4;
  if (board[112] != -Rook) castle &= ~8;
  memcpy(board_, board, sizeof(board_));
  side_ = side;
  castle_ = castle;
  ep_ = ep;
  half_ = half < 0 ? 0 : half;
  full_ = full < 1 ? 1 : full;
  king_[0] = kings[0];
  king_[1] = kings[1];
  ply_ = 0;
  computeHash();
  return true;
}

void Position::toFen(char* out, size_t n) const {
  char buf[100];
  int k = 0;
  for (int rank = 7; rank >= 0; rank--) {
    int empty = 0;
    for (int file = 0; file < 8; file++) {
      int8_t p = board_[squareOf(file, rank)];
      if (!p) {
        empty++;
        continue;
      }
      if (empty) buf[k++] = (char)('0' + empty), empty = 0;
      char c = " pnbrqk"[type(p)];
      buf[k++] = p > 0 ? (char)(c - 32) : c;
    }
    if (empty) buf[k++] = (char)('0' + empty);
    if (rank) buf[k++] = '/';
  }
  buf[k++] = ' ';
  buf[k++] = side_ == White ? 'w' : 'b';
  buf[k++] = ' ';
  if (!castle_) buf[k++] = '-';
  if (castle_ & 1) buf[k++] = 'K';
  if (castle_ & 2) buf[k++] = 'Q';
  if (castle_ & 4) buf[k++] = 'k';
  if (castle_ & 8) buf[k++] = 'q';
  buf[k++] = ' ';
  if (ep_ < 0) {
    buf[k++] = '-';
  } else {
    buf[k++] = (char)('a' + fileOf(ep_));
    buf[k++] = (char)('1' + rankOf(ep_));
  }
  buf[k] = 0;
  snprintf(out, n, "%s %d %d", buf, half_, full_);
}

uint64_t Position::epKey() const {
  if (ep_ < 0) return 0;
  // Only when a pawn of the side to move can actually capture there (FIDE repetition rule).
  int8_t pawn = side_ == White ? Pawn : -Pawn;
  int from = ep_ + (side_ == White ? -16 : 16);
  for (int d : {-1, 1}) {
    int s = from + d;
    if (on(s) && board_[s] == pawn) return keys().epFile[fileOf(ep_)];
  }
  return 0;
}

void Position::computeHash() {
  uint64_t h = 0;
  for (int s = 0; s < 128; s++)
    if (on(s) && board_[s]) h ^= pieceKey(board_[s], s);
  if (side_ == Black) h ^= keys().side;
  h ^= keys().castle[castle_];
  hash_ = h ^ epKey();
}

bool Position::attacked(int s, Side by) const {
  // pawns
  int8_t pawn = by == White ? Pawn : -Pawn;
  int back = by == White ? -16 : 16;
  for (int d : {-1, 1}) {
    int f = s + back + d;
    if (on(f) && board_[f] == pawn) return true;
  }
  int8_t sgn = by == White ? 1 : -1;
  for (int d : kKnight) {
    int f = s + d;
    if (on(f) && board_[f] == sgn * Knight) return true;
  }
  for (int d : kKing) {
    int f = s + d;
    if (on(f) && board_[f] == sgn * King) return true;
  }
  for (int d : kBishopDir) {
    for (int f = s + d; on(f); f += d) {
      int8_t p = board_[f];
      if (!p) continue;
      if (p == sgn * Bishop || p == sgn * Queen) return true;
      break;
    }
  }
  for (int d : kRookDir) {
    for (int f = s + d; on(f); f += d) {
      int8_t p = board_[f];
      if (!p) continue;
      if (p == sgn * Rook || p == sgn * Queen) return true;
      break;
    }
  }
  return false;
}

int Position::pseudoMoves(Move* out, bool capturesOnly) const {
  int n = 0;
  auto add = [&](int from, int to, uint8_t flags, int8_t promo = 0) {
    Move m;
    m.from = (uint8_t)from;
    m.to = (uint8_t)to;
    m.flags = flags;
    m.promo = promo;
    out[n++] = m;
  };
  int8_t sgn = side_ == White ? 1 : -1;
  for (int s = 0; s < 128; s++) {
    if (!on(s)) {
      s += 7;
      continue;
    }
    int8_t p = board_[s];
    if (!p || colorOf(p) != side_) continue;
    int t = type(p);
    if (t == Pawn) {
      int up = side_ == White ? 16 : -16;
      int startRank = side_ == White ? 1 : 6, lastRank = side_ == White ? 7 : 0;
      int f = s + up;
      auto pawnTo = [&](int to, uint8_t flags) {
        if (rankOf(to) == lastRank) {
          for (int8_t pr : {Queen, Rook, Bishop, Knight}) add(s, to, flags, pr);
        } else {
          add(s, to, flags);
        }
      };
      if (on(f) && !board_[f] && (!capturesOnly || rankOf(f) == lastRank)) {
        pawnTo(f, 0);
        int f2 = f + up;
        if (!capturesOnly && rankOf(s) == startRank && !board_[f2]) add(s, f2, Move::DoublePush);
      }
      for (int d : {-1, 1}) {
        int c = f + d;
        if (!on(c)) continue;
        if (board_[c] && colorOf(board_[c]) != side_) pawnTo(c, Move::Capture);
        else if (c == ep_) add(s, c, Move::Capture | Move::EnPassant);
      }
    } else if (t == Knight || t == King) {
      const int* dirs = t == Knight ? kKnight : kKing;
      for (int i = 0; i < 8; i++) {
        int f = s + dirs[i];
        if (!on(f)) continue;
        if (!board_[f]) {
          if (!capturesOnly) add(s, f, 0);
        } else if (colorOf(board_[f]) != side_) {
          add(s, f, Move::Capture);
        }
      }
      if (t == King && !capturesOnly) {
        Side them = (Side)(side_ ^ 1);
        int home = side_ == White ? 4 : 116;
        uint8_t kRight = side_ == White ? 1 : 4, qRight = side_ == White ? 2 : 8;
        if (s == home && (castle_ & (kRight | qRight)) && !attacked(home, them)) {
          if ((castle_ & kRight) && !board_[home + 1] && !board_[home + 2] && board_[home + 3] == sgn * Rook &&
              !attacked(home + 1, them) && !attacked(home + 2, them))
            add(s, home + 2, Move::Castle);
          if ((castle_ & qRight) && !board_[home - 1] && !board_[home - 2] && !board_[home - 3] &&
              board_[home - 4] == sgn * Rook && !attacked(home - 1, them) && !attacked(home - 2, them))
            add(s, home - 2, Move::Castle);
        }
      }
    } else {
      const int* dirs = t == Bishop ? kBishopDir : kRookDir;
      int nd = 4;
      int all[8];
      if (t == Queen) {
        for (int i = 0; i < 4; i++) all[i] = kBishopDir[i], all[4 + i] = kRookDir[i];
        dirs = all;
        nd = 8;
      }
      for (int i = 0; i < nd; i++) {
        for (int f = s + dirs[i]; on(f); f += dirs[i]) {
          if (!board_[f]) {
            if (!capturesOnly) add(s, f, 0);
            continue;
          }
          if (colorOf(board_[f]) != side_) add(s, f, Move::Capture);
          break;
        }
      }
    }
  }
  (void)sgn;
  return n;
}

bool Position::make(const Move& m) {
  if (ply_ >= kMaxPly) return false;
  Undo& u = undo_[ply_];
  u.m = m;
  u.moved = board_[m.from];
  u.castle = castle_;
  u.ep = ep_;
  u.half = (uint16_t)half_;
  u.hash = hash_;
  int8_t p = board_[m.from];
  int8_t captured = board_[m.to];
  int capSq = m.to;
  if (m.flags & Move::EnPassant) {
    capSq = m.to + (side_ == White ? -16 : 16);
    captured = board_[capSq];
  }
  u.captured = captured;

  uint64_t h = hash_ ^ epKey() ^ keys().castle[castle_];
  if (captured) {
    h ^= pieceKey(captured, capSq);
    board_[capSq] = 0;
  }
  h ^= pieceKey(p, m.from);
  board_[m.from] = 0;
  int8_t placed = m.promo ? (int8_t)(p > 0 ? m.promo : -m.promo) : p;
  board_[m.to] = placed;
  h ^= pieceKey(placed, m.to);
  if (type(p) == King) {
    king_[side_] = m.to;
    if (m.flags & Move::Castle) {
      int rFrom = m.to > m.from ? m.from + 3 : m.from - 4, rTo = m.to > m.from ? m.from + 1 : m.from - 1;
      int8_t rook = board_[rFrom];
      board_[rFrom] = 0;
      board_[rTo] = rook;
      h ^= pieceKey(rook, rFrom) ^ pieceKey(rook, rTo);
    }
  }
  castle_ &= (uint8_t)~(castleMask(m.from) | castleMask(m.to));
  ep_ = (m.flags & Move::DoublePush) ? (int8_t)((m.from + m.to) / 2) : (int8_t)-1;
  half_ = (type(p) == Pawn || captured) ? 0 : half_ + 1;
  if (side_ == Black) full_++;
  side_ = (Side)(side_ ^ 1);
  h ^= keys().side ^ keys().castle[castle_];
  hash_ = h;
  hash_ ^= epKey();
  ply_++;
  if (attacked(king_[side_ ^ 1], side_)) {  // the mover's king is in check: illegal
    unmake();
    return false;
  }
  return true;
}

void Position::unmake() {
  if (ply_ == 0) return;
  ply_--;
  const Undo& u = undo_[ply_];
  const Move& m = u.m;
  side_ = (Side)(side_ ^ 1);
  if (side_ == Black) full_--;
  board_[m.from] = u.moved;
  board_[m.to] = 0;
  if (u.captured) {
    int capSq = (m.flags & Move::EnPassant) ? m.to + (side_ == White ? -16 : 16) : m.to;
    board_[capSq] = u.captured;
  }
  if (type(u.moved) == King) {
    king_[side_] = m.from;
    if (m.flags & Move::Castle) {
      int rFrom = m.to > m.from ? m.from + 3 : m.from - 4, rTo = m.to > m.from ? m.from + 1 : m.from - 1;
      board_[rFrom] = board_[rTo];
      board_[rTo] = 0;
    }
  }
  castle_ = u.castle;
  ep_ = u.ep;
  half_ = u.half;
  hash_ = u.hash;
}

int Position::legalMoves(Move* out) const {
  // make/unmake restore the position exactly, so this does not change it.
  Position& self = const_cast<Position&>(*this);
  Move tmp[kMaxMoves];
  int n = pseudoMoves(tmp), k = 0;
  for (int i = 0; i < n; i++) {
    if (self.make(tmp[i])) {
      self.unmake();
      out[k++] = tmp[i];
    }
  }
  return k;
}

bool Position::isLegal(const Move& m) const {
  Move list[kMaxMoves];
  int n = legalMoves(list);
  for (int i = 0; i < n; i++)
    if (list[i] == m) return true;
  return false;
}

bool Position::insufficientMaterial() const {
  int minors[2] = {0, 0}, bishopsOn[2] = {0, 0};
  for (int s = 0; s < 128; s++) {
    if (!on(s) || !board_[s]) continue;
    int t = type(board_[s]);
    if (t == Pawn || t == Rook || t == Queen) return false;
    if (t == Knight || t == Bishop) minors[colorOf(board_[s])]++;
    if (t == Bishop) bishopsOn[(fileOf(s) + rankOf(s)) & 1]++;
  }
  int total = minors[0] + minors[1];
  if (total <= 1) return true;  // K v K, K+minor v K
  // Only bishops, all on squares of one colour: no mate is possible.
  int bishops = bishopsOn[0] + bishopsOn[1];
  return bishops == total && (bishopsOn[0] == 0 || bishopsOn[1] == 0);
}

int movesFrom(const Position& p, int from, Move* out) {
  Move all[kMaxMoves];
  int n = p.legalMoves(all), k = 0;
  for (int i = 0; i < n; i++)
    if (all[i].from == from) out[k++] = all[i];
  return k;
}

uint64_t perft(Position& p, int depth) {
  Move list[kMaxMoves];
  int n = p.pseudoMoves(list);
  uint64_t total = 0;
  for (int i = 0; i < n; i++) {
    if (!p.make(list[i])) continue;
    total += depth <= 1 ? 1 : perft(p, depth - 1);
    p.unmake();
  }
  return total;
}

void squareName(int s, char* out) {
  out[0] = (char)('a' + fileOf(s));
  out[1] = (char)('1' + rankOf(s));
  out[2] = 0;
}

void toSan(const Position& cp, const Move& m, char* out, size_t n) {
  Position& p = const_cast<Position&>(cp);  // make/unmake below restore it exactly
  char s[16];
  int k = 0;
  int8_t piece = p.at(m.from);
  int t = type(piece);
  if (m.flags & Move::Castle) {
    k = snprintf(s, sizeof(s), "%s", m.to > m.from ? "O-O" : "O-O-O");
  } else {
    if (t != Pawn) {
      s[k++] = " PNBRQK"[t];
      // Disambiguation: another piece of the same kind can reach the same square.
      Move list[kMaxMoves];
      int cnt = p.legalMoves(list);
      bool sameFile = false, sameRank = false, other = false;
      for (int i = 0; i < cnt; i++) {
        const Move& o = list[i];
        if (o.to != m.to || o.from == m.from || p.at(o.from) != piece) continue;
        other = true;
        if (fileOf(o.from) == fileOf(m.from)) sameFile = true;
        if (rankOf(o.from) == rankOf(m.from)) sameRank = true;
      }
      if (other) {
        if (!sameFile) s[k++] = (char)('a' + fileOf(m.from));
        else if (!sameRank) s[k++] = (char)('1' + rankOf(m.from));
        else s[k++] = (char)('a' + fileOf(m.from)), s[k++] = (char)('1' + rankOf(m.from));
      }
    } else if (m.flags & Move::Capture) {
      s[k++] = (char)('a' + fileOf(m.from));
    }
    if (m.flags & Move::Capture) s[k++] = 'x';
    squareName(m.to, s + k);
    k += 2;
    if (m.promo) s[k++] = '=', s[k++] = " PNBRQK"[m.promo];
    s[k] = 0;
  }
  if (p.make(m)) {
    if (p.inCheck()) {
      Move reply[kMaxMoves];
      s[k++] = p.legalMoves(reply) ? '+' : '#';
      s[k] = 0;
    }
    p.unmake();
  }
  snprintf(out, n, "%s", s);
}

// ------------------------------------------------------------------ game
const char* resultText(Result r) {
  switch (r) {
    case Result::Playing: return "Playing";
    case Result::WhiteMates: return "Checkmate - White wins";
    case Result::BlackMates: return "Checkmate - Black wins";
    case Result::Stalemate: return "Stalemate - draw";
    case Result::FiftyMoves: return "50-move rule - draw";
    case Result::Repetition: return "Repetition - draw";
    case Result::Material: return "Not enough pieces - draw";
    case Result::WhiteResigned: return "White resigned - Black wins";
    case Result::BlackResigned: return "Black resigned - White wins";
    case Result::WhiteTimeout: return "White's time is up - Black wins";
    case Result::BlackTimeout: return "Black's time is up - White wins";
  }
  return "";
}

bool isDraw(Result r) {
  return r == Result::Stalemate || r == Result::FiftyMoves || r == Result::Repetition || r == Result::Material;
}

void ChessGame::newGame(uint32_t clockMs) {
  pos_.reset();
  result_ = Result::Playing;
  n_ = 0;
  hashes_[0] = pos_.hash();
  timed_ = clockMs > 0;
  clock_[0] = clock_[1] = clockMs;
}

void ChessGame::updateResult() {
  Move list[kMaxMoves];
  if (pos_.legalMoves(list) == 0) {
    result_ = pos_.inCheck() ? (pos_.side() == White ? Result::BlackMates : Result::WhiteMates) : Result::Stalemate;
    return;
  }
  if (pos_.insufficientMaterial()) {
    result_ = Result::Material;
    return;
  }
  if (pos_.halfmove() >= 100 || n_ >= kMaxPly - 64) {
    result_ = Result::FiftyMoves;
    return;
  }
  int same = 0;  // threefold repetition: same position, same side, same rights
  for (int i = n_; i >= 0 && i >= n_ - pos_.halfmove(); i -= 2)
    if (hashes_[i] == pos_.hash()) same++;
  if (same >= 3) result_ = Result::Repetition;
}

bool ChessGame::play(const Move& want) {
  if (over()) return false;
  Move list[kMaxMoves];
  int n = pos_.legalMoves(list);
  for (int i = 0; i < n; i++) {
    if (!(list[i] == want)) continue;
    toSan(pos_, list[i], san_[n_], sizeof(san_[n_]));
    taken_[n_] = (list[i].flags & Move::EnPassant) ? (int8_t)Pawn : (int8_t)type(pos_.at(list[i].to));
    pos_.make(list[i]);
    moves_[n_++] = list[i];
    hashes_[n_] = pos_.hash();
    updateResult();
    return true;
  }
  return false;
}

bool ChessGame::play(int from, int to, int8_t promo) {
  Move m;
  m.from = (uint8_t)from;
  m.to = (uint8_t)to;
  int8_t p = pos_.at(from);
  bool promotes = (p == Pawn && rankOf(to) == 7) || (p == -Pawn && rankOf(to) == 0);
  m.promo = promotes ? promo : 0;
  return play(m);
}

bool ChessGame::undo() {
  if (n_ == 0) return false;
  pos_.unmake();
  n_--;
  result_ = Result::Playing;
  return true;
}

void ChessGame::resign(Side s) {
  if (!over()) result_ = s == White ? Result::WhiteResigned : Result::BlackResigned;
}

void ChessGame::tick(uint32_t ms) {
  if (!timed_ || over()) return;
  Side s = pos_.side();
  if (clock_[s] <= ms) {
    clock_[s] = 0;
    result_ = s == White ? Result::WhiteTimeout : Result::BlackTimeout;
  } else {
    clock_[s] -= ms;
  }
}

int ChessGame::captured(Side s, int8_t* out) const {
  int k = 0;
  for (int i = 0; i < n_; i++) {
    // Ply i was played by white when i is even (games always start from the initial position).
    Side mover = (i & 1) ? Black : White;
    if (taken_[i] && mover != s) out[k++] = taken_[i];
  }
  return k;
}

// ------------------------------------------------------------------ engine
namespace {
const int kValue[7] = {0, 100, 320, 330, 500, 900, 0};
// Piece-square tables (white's view, a8..h1 rows as printed; index = (7 - rank) * 8 + file).
const int8_t kPst[7][64] = {
    {0},
    {0,  0,  0,  0,  0,  0,  0,  0,  50, 50, 50, 50, 50, 50, 50, 50, 10, 10, 20, 30, 30, 20, 10, 10,
     5,  5,  10, 25, 25, 10, 5,  5,  0,  0,  0,  20, 20, 0,  0,  0,  5,  -5, -10, 0, 0,  -10, -5, 5,
     5,  10, 10, -20, -20, 10, 10, 5, 0, 0,  0,  0,  0,  0,  0,  0},
    {-50, -40, -30, -30, -30, -30, -40, -50, -40, -20, 0,   0,   0,   0,   -20, -40, -30, 0,   10,  15, 15, 10,
     0,   -30, -30, 5,   15,  20,  20,  15,  5,   -30, -30, 0,   15,  20,  20,  15,  0,   -30, -30, 5,  10, 15,
     15,  10,  5,   -30, -40, -20, 0,   5,   5,   0,   -20, -40, -50, -40, -30, -30, -30, -30, -40, -50},
    {-20, -10, -10, -10, -10, -10, -10, -20, -10, 0,   0,   0,   0,   0,   0,   -10, -10, 0,   5,   10, 10, 5,
     0,   -10, -10, 5,   5,   10,  10,  5,   5,   -10, -10, 0,   10,  10,  10,  10,  0,   -10, -10, 10, 10, 10,
     10,  10,  10,  -10, -10, 5,   0,   0,   0,   0,   5,   -10, -20, -10, -10, -10, -10, -10, -10, -20},
    {0,  0, 0, 0, 0, 0, 0, 0,  5,  10, 10, 10, 10, 10, 10, 5,  -5, 0,  0,  0,  0,  0,  0,  -5, -5, 0,
     0,  0, 0, 0, 0, -5, -5, 0, 0, 0,  0,  0,  0,  -5, -5, 0,  0,  0,  0,  0,  0,  -5, -5, 0,  0,  0,
     0,  0, 0, -5, 0,  0, 0, 5, 5, 0,  0,  0},
    {-20, -10, -10, -5, -5, -10, -10, -20, -10, 0,   0,   0,  0,  0,   0,   -10, -10, 0,  5,  5,  5,  5,
     0,   -10, -5,  0,  5,  5,   5,   5,   0,   -5,  0,   0,  5,  5,   5,   5,   0,   -5, -10, 5, 5,  5,
     5,   5,   0,   -10, -10, 0,  5,  0,   0,   0,   0,   -10, -20, -10, -10, -5, -5, -10, -10, -20},
    {-30, -40, -40, -50, -50, -40, -40, -30, -30, -40, -40, -50, -50, -40, -40, -30, -30, -40, -40, -50, -50, -40,
     -40, -30, -30, -40, -40, -50, -50, -40, -40, -30, -20, -30, -30, -40, -40, -30, -30, -20, -10, -20, -20, -20,
     -20, -20, -20, -10, 20,  20,  0,   0,   0,   0,   20,  20,  20,  30,  10,  0,   0,   10,  30,  20}};
constexpr int kMate = 30000;

struct Searcher {
  Position& p;
  uint32_t budget, nodes = 0;
  bool stop = false;
  int ply0;

  int quiesce(int alpha, int beta) {
    if (++nodes >= budget) stop = true;
    if (stop) return 0;
    int standPat = evaluate(p);
    if (standPat >= beta) return beta;
    if (standPat > alpha) alpha = standPat;
    Move list[kMaxMoves];
    int n = p.pseudoMoves(list, true);
    order(list, n, Move{});
    for (int i = 0; i < n; i++) {
      if (!p.make(list[i])) continue;
      int s = -quiesce(-beta, -alpha);
      p.unmake();
      if (stop) return 0;
      if (s >= beta) return beta;
      if (s > alpha) alpha = s;
    }
    return alpha;
  }

  void order(Move* list, int n, const Move& first) {
    int score[kMaxMoves];
    for (int i = 0; i < n; i++) {
      const Move& m = list[i];
      int s = 0;
      if (m == first) s = 1000000;
      else if (m.flags & Move::Capture) s = 10000 + 10 * kValue[type(p.at(m.to)) ? type(p.at(m.to)) : Pawn] - kValue[type(p.at(m.from))] / 10;
      if (m.promo) s += 9000;
      score[i] = s;
    }
    for (int i = 1; i < n; i++) {  // insertion sort, highest first
      Move m = list[i];
      int s = score[i], j = i - 1;
      while (j >= 0 && score[j] < s) list[j + 1] = list[j], score[j + 1] = score[j], j--;
      list[j + 1] = m, score[j + 1] = s;
    }
  }

  int negamax(int depth, int alpha, int beta) {
    if (++nodes >= budget) stop = true;
    if (stop) return 0;
    if (p.ply() > ply0 && (p.halfmove() >= 100)) return 0;
    if (depth <= 0) return quiesce(alpha, beta);
    Move list[kMaxMoves];
    int n = p.pseudoMoves(list);
    order(list, n, Move{});
    int legal = 0;
    for (int i = 0; i < n; i++) {
      if (!p.make(list[i])) continue;
      legal++;
      int s = -negamax(depth - 1, -beta, -alpha);
      p.unmake();
      if (stop) return 0;
      if (s >= beta) return beta;
      if (s > alpha) alpha = s;
    }
    if (!legal) return p.inCheck() ? -kMate + (p.ply() - ply0) : 0;
    return alpha;
  }
};
}  // namespace

int evaluate(const Position& p) {
  int score = 0;
  for (int s = 0; s < 128; s++) {
    if (s & 0x88) continue;
    int8_t pc = p.at(s);
    if (!pc) continue;
    int t = type(pc);
    int idx = pc > 0 ? (7 - rankOf(s)) * 8 + fileOf(s) : rankOf(s) * 8 + fileOf(s);
    int v = kValue[t] + kPst[t][idx];
    score += pc > 0 ? v : -v;
  }
  return p.side() == White ? score : -score;
}

SearchLimits limitsFor(Difficulty d) {
  SearchLimits l;
  switch (d) {
    case Difficulty::Easy: l.depth = 1, l.nodes = 20000, l.noiseCp = 120; break;
    case Difficulty::Medium: l.depth = 2, l.nodes = 60000, l.noiseCp = 25; break;
    case Difficulty::Hard: l.depth = 4, l.nodes = 400000, l.noiseCp = 0; break;
  }
  return l;
}

SearchResult search(Position& p, const SearchLimits& lim, Rng& rng) {
  SearchResult res;
  Move root[kMaxMoves];
  int n = p.legalMoves(root);
  if (n == 0) return res;
  res.best = root[0];
  Searcher se{p, lim.nodes, 0, false, p.ply()};
  int scores[kMaxMoves];
  Move pv = root[0];
  for (int depth = 1; depth <= lim.depth; depth++) {
    se.order(root, n, pv);
    int alpha = -kMate - 1, bestHere = -kMate - 1;
    Move bestMove = root[0];
    int done = 0;
    for (int i = 0; i < n; i++) {
      p.make(root[i]);
      // With noise, every root move needs an exact score (no cut against the best).
      int a = lim.noiseCp ? -kMate - 1 : alpha;
      int s = -se.negamax(depth - 1, -kMate - 1, -a);
      p.unmake();
      if (se.stop) break;
      scores[i] = s;
      done++;
      if (s > bestHere) bestHere = s, bestMove = root[i];
      if (s > alpha) alpha = s;
    }
    if (done < n) break;  // out of budget: keep the last COMPLETED depth
    pv = bestMove;
    res.best = bestMove;
    res.score = bestHere;
    res.depth = depth;
    if (lim.noiseCp) {
      Move near[kMaxMoves];
      int k = 0;
      for (int i = 0; i < n; i++)
        if (scores[i] >= bestHere - lim.noiseCp && bestHere < kMate - 1000) near[k++] = root[i];
      if (k) res.best = near[rng.below(k)];
    }
    if (bestHere >= kMate - 1000) break;  // mate found
  }
  res.nodes = se.nodes;
  return res;
}

}  // namespace chess
}  // namespace games
