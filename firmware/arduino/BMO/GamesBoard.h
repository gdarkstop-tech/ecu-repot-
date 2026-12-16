#pragma once
// Board games on an 8 x 8 board (34-pixel squares): Chess and Reversi against BMO.
// Included by Games.h. A move redraws only the squares that changed.
static const int BOARD_X = 104, BOARD_Y = 46, BOARD_S = 34;

// ---------------------------------------------------------------- chess rules
// Pieces: 1 pawn, 2 knight, 3 bishop, 4 rook, 5 queen, 6 king; + you (white, moving up), - BMO.
struct ChessPos {
  int8_t b[64];
  int8_t turn;     // 1 you, -1 BMO
  uint8_t castle;  // bits: 0 your short, 1 your long, 2 BMO short, 3 BMO long
  int8_t ep;       // en passant square, -1 none
  uint8_t half;    // moves since a capture or pawn move (draw at 100)

  void reset() {
    static const int8_t back[8] = {4, 2, 3, 5, 6, 3, 2, 4};
    memset(b, 0, sizeof(b));
    for (int i = 0; i < 8; i++) {
      b[i] = -back[i];
      b[8 + i] = -1;
      b[48 + i] = 1;
      b[56 + i] = back[i];
    }
    turn = 1;
    castle = 15;
    ep = -1;
    half = 0;
  }
  bool attack(int f, int t) const {  // does the piece on f attack square t (ignoring check)?
    int p = b[f], a = abs(p);
    if (!p || f == t) return false;
    int dx = t % 8 - f % 8, dy = t / 8 - f / 8, ax = abs(dx), ay = abs(dy);
    if (a == 1) return ax == 1 && dy == (p > 0 ? -1 : 1);
    if (a == 2) return ax * ay == 2;
    if (a == 6) return ax <= 1 && ay <= 1;
    if (!((a == 3 && ax == ay) || (a == 4 && (!ax || !ay)) || (a == 5 && (ax == ay || !ax || !ay)))) return false;
    int step = (dx > 0) - (dx < 0) + ((dy > 0) - (dy < 0)) * 8;
    for (int k = f + step; k != t; k += step)
      if (b[k]) return false;
    return true;
  }
  bool attacked(int t, int by) const {
    for (int i = 0; i < 64; i++)
      if (b[i] * by > 0 && attack(i, t)) return true;
    return false;
  }
  bool check(int side) const {
    for (int i = 0; i < 64; i++)
      if (b[i] == 6 * side) return attacked(i, -side);
    return true;
  }
  bool pseudo(int f, int t) const {
    if (f < 0 || f >= 64 || t < 0 || t >= 64 || f == t || b[f] * turn <= 0 || b[t] * turn > 0 || abs(b[t]) == 6) return false;
    int p = abs(b[f]), dx = t % 8 - f % 8, dy = t / 8 - f / 8, d = -turn;
    if (p == 1) {
      if (!dx && !b[t] && dy == d) return true;
      if (!dx && !b[t] && dy == 2 * d && f / 8 == (turn == 1 ? 6 : 1) && !b[f + 8 * d]) return true;
      return abs(dx) == 1 && dy == d && (b[t] * turn < 0 || (!b[t] && t == ep));
    }
    if (p == 6 && dy == 0 && abs(dx) == 2) {  // castling: not out of, through or into check
      int base = turn == 1 ? 56 : 0, rook = base + (dx > 0 ? 7 : 0), s = dx > 0 ? 1 : -1;
      if (f != base + 4 || !(castle & (1 << ((turn == 1 ? 0 : 2) + (dx > 0 ? 0 : 1)))) || b[rook] != 4 * turn || check(turn)) return false;
      for (int i = f + s; i != rook; i += s)
        if (b[i]) return false;
      ChessPos mid = *this;
      mid.b[f + s] = mid.b[f];
      mid.b[f] = 0;
      return !mid.check(turn);
    }
    return attack(f, t);
  }
  void apply(int f, int t) {
    int p = b[f], cap = b[t], side = turn, dx = t % 8 - f % 8;
    if (abs(p) == 1 && t == ep && !cap && dx) b[t + 8 * side] = 0;  // en passant
    if (abs(p) == 6 && abs(dx) == 2) {                             // castling moves the rook too
      int r = f / 8 * 8 + (dx > 0 ? 7 : 0);
      b[f + (dx > 0 ? 1 : -1)] = b[r];
      b[r] = 0;
    }
    if (abs(p) == 6) castle &= side == 1 ? 12 : 3;
    static const int rooks[4] = {63, 56, 7, 0};
    for (int k = 0; k < 4; k++)
      if (f == rooks[k] || t == rooks[k]) castle &= ~(1 << k);
    b[t] = p;
    b[f] = 0;
    if (abs(p) == 1 && (t / 8 == 0 || t / 8 == 7)) b[t] = 5 * side;  // a pawn at the end becomes a queen
    ep = abs(p) == 1 && abs(t - f) == 16 ? (f + t) / 2 : -1;
    half = (abs(p) == 1 || cap) ? 0 : half + 1;
    turn = -turn;
  }
  bool legal(int f, int t) const {
    if (!pseudo(f, t)) return false;
    ChessPos q = *this;
    q.apply(f, t);
    return !q.check(turn);
  }
  int moves(uint8_t* mf, uint8_t* mt, int cap) const {  // every legal move, captures first
    static const int8_t kn[8][2] = {{1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}};
    static const int8_t dir[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
    int n = 0, quiet = 0;
    uint8_t qf[128], qt[128];
    auto add = [&](int f, int t) {
      if (!legal(f, t)) return;
      if (b[t] || (abs(b[f]) == 1 && t % 8 != f % 8)) {
        if (n < cap) mf[n] = f, mt[n] = t, n++;
      } else if (quiet < 128) {
        qf[quiet] = f, qt[quiet] = t, quiet++;
      }
    };
    for (int f = 0; f < 64; f++) {
      int p = b[f] * turn;
      if (p <= 0) continue;
      int x = f % 8, y = f / 8;
      auto at = [&](int cx, int cy) { return cx >= 0 && cx < 8 && cy >= 0 && cy < 8 ? cy * 8 + cx : -1; };
      if (p == 1) {
        int d = -turn;
        int c[4] = {at(x, y + d), at(x, y + 2 * d), at(x - 1, y + d), at(x + 1, y + d)};
        for (int t : c)
          if (t >= 0) add(f, t);
      } else if (p == 2 || p == 6) {
        for (int k = 0; k < 8; k++) {
          int t = p == 2 ? at(x + kn[k][0], y + kn[k][1]) : at(x + dir[k][0], y + dir[k][1]);
          if (t >= 0) add(f, t);
        }
        if (p == 6) {
          add(f, f + 2);
          add(f, f - 2);
        }
      } else {
        for (int k = p == 3 ? 4 : 0; k < (p == 4 ? 4 : 8); k++)
          for (int s = 1; s < 8; s++) {
            int t = at(x + dir[k][0] * s, y + dir[k][1] * s);
            if (t < 0) break;
            add(f, t);
            if (b[t]) break;
          }
      }
    }
    for (int k = 0; k < quiet && n < cap; k++) mf[n] = qf[k], mt[n] = qt[k], n++;
    return n;
  }
  int score() const {  // for the side to move: material, centre, pawns moving up
    static const int value[7] = {0, 100, 320, 330, 500, 900, 0};
    int s = 0;
    for (int i = 0; i < 64; i++) {
      int p = b[i];
      if (!p) continue;
      int a = abs(p), r = i / 8, c = i % 8, v = value[a];
      int centre = 14 - abs(2 * c - 7) - abs(2 * r - 7);
      if (a == 2 || a == 3) v += centre * 2;
      if (a == 1) v += (p > 0 ? 6 - r : r - 1) * 6 + (c >= 2 && c <= 5 ? centre : 0);
      s += p > 0 ? v : -v;
    }
    return s * turn;
  }
  int search(int depth, int alpha, int beta) const {
    if (!depth) return score();
    uint8_t mf[96], mt[96];
    int n = moves(mf, mt, 96);
    if (!n) return check(turn) ? -29000 - depth : 0;  // checkmate, or stalemate
    for (int k = 0; k < n; k++) {
      ChessPos q = *this;
      q.apply(mf[k], mt[k]);
      int s = -q.search(depth - 1, -beta, -alpha);
      if (s >= beta) return s;
      if (s > alpha) alpha = s;
    }
    return alpha;
  }
};

// ---------------------------------------------------------------- chess game
static ChessPos chess;
static int chessSel = -1, chessFrom = -1, chessTo = -1;  // your picked piece; BMO's last move

static void chessReset() {
  chess.reset();
  chessSel = chessFrom = chessTo = -1;
  cursor = 52;  // your king's pawn
}

static void chessAfterMove() {
  uint8_t mf[1], mt[1];
  if (!chess.moves(mf, mt, 1)) finishGame(chess.check(chess.turn) ? (chess.turn == 1 ? 2 : 1) : 3);
  else if (chess.half >= 100) finishGame(3);
  player = chess.turn == 1 ? 1 : 2;
  moveAt = millis();
}

static void chessInput(int dx, int dy, bool a) {  // move the cursor; A picks a piece, A again moves it
  if (dx || dy) cursor = ((cursor / 8 + dy + 8) % 8) * 8 + (cursor % 8 + dx + 8) % 8;
  if (!a) return;
  if (chess.b[cursor] > 0) {
    chessSel = chessSel == cursor ? -1 : cursor;
  } else if (chessSel >= 0 && chess.legal(chessSel, cursor)) {
    chess.apply(chessSel, cursor);
    chessSel = chessFrom = chessTo = -1;
    chessAfterMove();
  }
}

static void chessBot() {  // Easy: 1 move ahead (a little random), Medium: 2, Hard: 4
  int depth = levelChoice == 2 ? 4 : levelChoice + 1, best = -32000, bf = -1, bt = -1;
  uint8_t mf[96], mt[96];
  int n = chess.moves(mf, mt, 96);
  for (int k = 0; k < n; k++) {
    ChessPos q = chess;
    q.apply(mf[k], mt[k]);
    int s = -q.search(depth - 1, -32000, -best + 1) + (int)random(levelChoice == 0 ? 60 : 4);
    if (s > best) best = s, bf = mf[k], bt = mt[k];
  }
  if (bf < 0) return chessAfterMove();
  chess.apply(bf, bt);
  chessFrom = bf;
  chessTo = bt;
  chessAfterMove();
}

static String chessStat() {
  if (winner) return "Game over";
  if (player == 2) return "BMO thinking...";
  if (chessSel < 0) return chess.check(1) ? "Check! A: pick" : "A: pick a piece";
  return "A: move it here";
}

// A piece in a 34 x 34 square: base, body and top in the piece's colour; holes in the square's.
static void chessPiece(int x, int y, int p, uint16_t hole) {
  uint16_t c = p > 0 ? WHITE : INK;
  int cx = x + 17, a = abs(p);
  G->fillRoundRect(cx - 11, y + 26, 22, 5, 2, c);  // base
  switch (a) {
    case 1:  // pawn
      G->fillTriangle(cx - 7, y + 26, cx + 7, y + 26, cx, y + 13, c);
      G->fillCircle(cx, y + 12, 5, c);
      break;
    case 2:  // knight: a horse's head looking left
      G->fillTriangle(cx - 8, y + 26, cx + 9, y + 26, cx + 6, y + 8, c);
      G->fillTriangle(cx + 6, y + 6, cx - 11, y + 15, cx - 2, y + 20, c);
      G->fillTriangle(cx + 2, y + 7, cx + 7, y + 3, cx + 7, y + 10, c);  // ear
      G->fillCircle(cx + 1, y + 11, 1, hole);                          // eye
      break;
    case 3:  // bishop: mitre with a slit and a ball on top
      G->fillTriangle(cx - 7, y + 26, cx + 7, y + 26, cx, y + 16, c);
      G->fillEllipse(cx, y + 14, 6, 8, c);
      G->drawLine(cx + 1, y + 10, cx + 4, y + 15, hole);
      G->fillCircle(cx, y + 4, 2, c);
      break;
    case 4:  // rook: tower with battlements
      G->fillRect(cx - 7, y + 12, 14, 15, c);
      G->fillRect(cx - 9, y + 6, 18, 7, c);
      G->fillRect(cx - 4, y + 6, 3, 3, hole);
      G->fillRect(cx + 2, y + 6, 3, 3, hole);
      break;
    case 5:  // queen: crown with five points
      G->fillTriangle(cx - 9, y + 26, cx + 9, y + 26, cx, y + 12, c);
      G->fillRect(cx - 9, y + 10, 19, 5, c);
      for (int k = -2; k <= 2; k++) G->fillCircle(cx + k * 4 + (k > 0) - (k < 0), y + 7 + abs(k), 2, c);
      break;
    default:  // king: crown with a cross
      G->fillTriangle(cx - 9, y + 26, cx + 9, y + 26, cx, y + 13, c);
      G->fillRoundRect(cx - 8, y + 10, 17, 8, 3, c);
      G->fillRect(cx - 1, y + 2, 3, 9, c);  // (no piece reaches the 2-pixel cursor ring)
      G->fillRect(cx - 4, y + 4, 9, 3, c);
      break;
  }
}

static void drawChess(int16_t* cache) {
  uint16_t light = c565(161, 196, 178), dark = c565(84, 128, 118), pick = c565(232, 196, 92), last = c565(196, 214, 140);
  bool targets = chessSel >= 0 && !winner;
  for (int i = 0; i < 64; i++) {
    int p = chess.b[i];
    bool target = targets && chess.legal(chessSel, i);
    int code = (p + 6) | (i == cursor) << 4 | (i == chessSel) << 5 | target << 6 | (i == chessFrom || i == chessTo) << 7;
    if (cache[i] == code) continue;
    bool ringOnly = cache[i] >= 0 && (cache[i] ^ code) == 1 << 4;  // only the cursor came or went
    bool dotOnly = cache[i] >= 0 && (cache[i] ^ code) == 1 << 6 && target;  // a move dot appears
    cache[i] = code;
    int x = BOARD_X + i % 8 * BOARD_S, y = BOARD_Y + i / 8 * BOARD_S;
    uint16_t bg = i == chessSel ? pick : (i == chessFrom || i == chessTo) ? last : (i / 8 + i % 8) % 2 ? dark : light;
    if (dotOnly) {
      G->fillCircle(p ? x + 6 : x + 17, p ? y + 6 : y + 17, p ? 4 : 5, p ? RED : YELLOW);
      continue;
    }
    if (ringOnly) {
      G->drawRect(x, y, BOARD_S, BOARD_S, i == cursor ? YELLOW : bg);
      G->drawRect(x + 1, y + 1, BOARD_S - 2, BOARD_S - 2, i == cursor ? YELLOW : bg);
      continue;
    }
    G->fillRect(x, y, BOARD_S, BOARD_S, bg);
    if (p) chessPiece(x, y, p, bg);
    if (target) G->fillCircle(p ? x + 6 : x + 17, p ? y + 6 : y + 17, p ? 4 : 5, p ? RED : YELLOW);
    if (i == cursor) {
      G->drawRect(x, y, BOARD_S, BOARD_S, YELLOW);
      G->drawRect(x + 1, y + 1, BOARD_S - 2, BOARD_S - 2, YELLOW);
    }
  }
}

// ---------------------------------------------------------------- Reversi
// Put a disc so that a line of BMO's discs lies between it and one of yours: they become yours.
static uint8_t rv[64];  // 0 empty, 1 you (yellow), 2 BMO (red)

static int reversiFlips(int i, int p, bool doIt) {
  if (rv[i]) return 0;
  static const int8_t d[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
  int total = 0;
  for (auto& v : d) {
    int x = i % 8 + v[0], y = i / 8 + v[1], n = 0;
    while (x >= 0 && x < 8 && y >= 0 && y < 8 && rv[y * 8 + x] == 3 - p) x += v[0], y += v[1], n++;
    if (!n || x < 0 || x >= 8 || y < 0 || y >= 8 || rv[y * 8 + x] != p) continue;
    total += n;
    if (doIt)
      for (int k = 1; k <= n; k++) rv[(i / 8 + v[1] * k) * 8 + i % 8 + v[0] * k] = p;
  }
  if (doIt && total) rv[i] = p;
  return total;
}
static bool reversiCanMove(int p) {
  for (int i = 0; i < 64; i++)
    if (reversiFlips(i, p, false)) return true;
  return false;
}
static int reversiCount(int p) {
  int n = 0;
  for (uint8_t c : rv) n += c == p;
  return n;
}

static void reversiReset() {
  memset(rv, 0, sizeof(rv));
  rv[27] = rv[36] = 2;
  rv[28] = rv[35] = 1;
  cursor = 19;
}

static void reversiAfterMove(int mover) {
  int next = 3 - mover;
  if (reversiCanMove(next)) player = next;
  else if (reversiCanMove(mover)) player = mover;  // the other one must pass
  else {
    int a = reversiCount(1), b = reversiCount(2);
    finishGame(a > b ? 1 : a < b ? 2 : 3);
  }
  moveAt = millis();
}

static void reversiInput(int dx, int dy, bool a) {
  if (dx || dy) cursor = ((cursor / 8 + dy + 8) % 8) * 8 + (cursor % 8 + dx + 8) % 8;
  if (a && reversiFlips(cursor, 1, true)) reversiAfterMove(1);
}

static void reversiBot() {  // Easy: any move; Medium: best square now; Hard: also your best reply
  static const int8_t w[64] = {100, -20, 10, 5, 5, 10, -20, 100, -20, -50, -2, -2, -2, -2, -50, -20, 10, -2, 1, 1, 1, 1, -2, 10,
                               5, -2, 1, 0, 0, 1, -2, 5, 5, -2, 1, 0, 0, 1, -2, 5, 10, -2, 1, 1, 1, 1, -2, 10,
                               -20, -50, -2, -2, -2, -2, -50, -20, 100, -20, 10, 5, 5, 10, -20, 100};
  int best = -100000, choice = -1;
  for (int i = 0; i < 64; i++) {
    int f = reversiFlips(i, 2, false);
    if (!f) continue;
    int s = levelChoice == 0 ? (int)random(100) : w[i] * 4 + f;
    if (levelChoice == 2) {
      uint8_t keep[64];
      memcpy(keep, rv, 64);
      reversiFlips(i, 2, true);
      int reply = 0;
      for (int j = 0; j < 64; j++) {
        int g = reversiFlips(j, 1, false);
        if (g && w[j] * 4 + g > reply) reply = w[j] * 4 + g;
      }
      s -= reply;
      memcpy(rv, keep, 64);
    }
    if (s > best) best = s, choice = i;
  }
  if (choice < 0) return reversiAfterMove(2);
  reversiFlips(choice, 2, true);
  reversiAfterMove(2);
}

static String reversiStat() {
  return "You " + String(reversiCount(1)) + " : " + String(reversiCount(2)) + " BMO" + (winner ? "" : player == 2 ? "  ..." : "");
}

// Only what changed in a square: its 2-pixel ring (the cursor), its disc, or its hint dot.
static void drawReversi(int16_t* cache) {
  uint16_t felt = c565(46, 110, 92);
  for (int i = 0; i < 64; i++) {
    bool hint = !winner && player == 1 && reversiFlips(i, 1, false);
    int code = rv[i] | (i == cursor) << 2 | hint << 3, was = cache[i];
    if (was == code) continue;
    cache[i] = code;
    int x = BOARD_X + i % 8 * BOARD_S, y = BOARD_Y + i / 8 * BOARD_S, s = BOARD_S;
    uint16_t ring = i == cursor ? WHITE : BG, disc = rv[i] == 1 ? YELLOW : RED;
    if (was < 0) {  // the whole square
      G->fillRect(x, y, s, s, ring);
      G->fillRect(x + 2, y + 2, s - 4, s - 4, felt);
      if (rv[i]) G->fillCircle(x + 17, y + 17, 12, disc);
      else if (hint) G->fillCircle(x + 17, y + 17, 3, MINT);
      continue;
    }
    if ((was ^ code) & 4) {
      G->fillRect(x, y, s, 2, ring);
      G->fillRect(x, y + s - 2, s, 2, ring);
      G->fillRect(x, y + 2, 2, s - 4, ring);
      G->fillRect(x + s - 2, y + 2, 2, s - 4, ring);
    }
    if (rv[i] && (was & 3) != rv[i]) {
      G->fillCircle(x + 17, y + 17, 12, disc);  // covers a hint dot too
    } else if (!rv[i] && ((was & 3) || ((was >> 3) & 1) != hint)) {
      if (was & 3) G->fillCircle(x + 17, y + 17, 12, felt);  // a new game: the disc goes
      G->fillCircle(x + 17, y + 17, 3, hint ? MINT : felt);
    }
  }
}
