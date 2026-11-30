#include "ui_games.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace ui {

using namespace gfx;
using games::Mark;

const char* levelName(games::Difficulty d) {
  switch (d) {
    case games::Difficulty::Easy: return "Easy";
    case games::Difficulty::Medium: return "Medium";
    case games::Difficulty::Hard: return "Hard";
  }
  return "";
}

namespace {

void dimOverlay(Canvas& c, uint8_t alpha = 150) { c.fillRect(0, 0, kW, kH, rgb(0x03090C), alpha); }

// A centred result banner with a big line, a small line and hints.
void banner(Canvas& c, float cx, float cy, const char* big, Color bigColor, const char* small,
            const char* hintA, const char* hintB) {
  float w = 300, h = 132;
  card(c, cx - w / 2, cy - h / 2, w, h, 22, rgb(0x1E5662), rgb(0x123942));
  c.text(kFontTitle, cx, cy - 18, big, bigColor, Align::Center);
  if (small) c.text(kFontBody, cx, cy + 12, small, pal::dim, Align::Center);
  float hw = 0;
  if (hintA) hw += 27 + Canvas::textWidth(kFontSmall, hintA) + 16;
  if (hintB) hw += 27 + Canvas::textWidth(kFontSmall, hintB) + 16;
  float x = cx - (hw - 16) / 2;
  if (hintA) x = hint(c, x, cy + 48, 'A', hintA);
  if (hintB) hint(c, x, cy + 48, 'B', hintB);
}

// ---- XO marks
void drawX(Canvas& c, float cx, float cy, float s, uint8_t a = 255, bool glow = true) {
  if (glow) c.glow(cx, cy, s * 1.5f, pal::coral, (uint8_t)(70 * a / 255));
  float d = s * 0.5f;
  c.line(cx - d, cy - d, cx + d, cy + d, s * 0.36f, pal::coralDeep, a);
  c.line(cx + d, cy - d, cx - d, cy + d, s * 0.36f, pal::coralDeep, a);
  c.line(cx - d, cy - d, cx + d, cy + d, s * 0.2f, lighten(pal::coral, 0.22f), a);
  c.line(cx + d, cy - d, cx - d, cy + d, s * 0.2f, lighten(pal::coral, 0.22f), a);
}

void drawO(Canvas& c, float cx, float cy, float s, uint8_t a = 255, bool glow = true) {
  if (glow) c.glow(cx, cy, s * 1.5f, pal::sky, (uint8_t)(70 * a / 255));
  c.strokeCircle(cx, cy, s * 0.52f, s * 0.34f, pal::skyDeep, a);
  c.strokeCircle(cx, cy, s * 0.52f, s * 0.17f, lighten(pal::sky, 0.3f), a);
}

void drawMark(Canvas& c, Mark m, float cx, float cy, float s, uint8_t a = 255, bool glow = true) {
  if (m == Mark::X) drawX(c, cx, cy, s, a, glow);
  else if (m == Mark::O) drawO(c, cx, cy, s, a, glow);
}

// ---- chess helpers
gfx::Piece gfxPiece(int8_t p) {
  static const gfx::Piece map[7] = {gfx::Piece::Pawn, gfx::Piece::Pawn,   gfx::Piece::Knight, gfx::Piece::Bishop,
                                    gfx::Piece::Rook, gfx::Piece::Queen, gfx::Piece::King};
  return map[p < 0 ? -p : p];
}
constexpr Color kWhiteBody = rgb(0xFFFDF6), kWhiteLines = rgb(0x26323A);
constexpr Color kBlackBody = rgb(0x26323A), kBlackLines = rgb(0xD5E2E6);

void chessPiece(Canvas& c, const PieceSet& set, int8_t p, int x, int y, uint8_t a = 255) {
  size_t n = (size_t)set.size * set.size;
  // soft shadow under the piece, then the piece
  c.drawMask(set.body + n * (size_t)gfxPiece(p), set.size, set.size, x + 1, y + 2, rgb(0x000000), (uint8_t)(70 * a / 255));
  c.piece(set, gfxPiece(p), x, y, p > 0 ? kWhiteBody : kBlackBody, p > 0 ? kWhiteLines : kBlackLines, a);
}

void fmtClock(uint32_t ms, char* out, size_t n) {
  uint32_t s = (ms + 999) / 1000;
  snprintf(out, n, "%u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
}

}  // namespace

// ==================================================================== XO
void drawXo(Canvas& c, const games::Xo& g, const PlayerInfo& who, uint32_t animMs) {
  background(c);
  char sub[40];
  if (who.vsBmo) snprintf(sub, sizeof(sub), "vs BMO  -  %s", levelName(who.level));
  else snprintf(sub, sizeof(sub), "2 players");
  header(c, "XO", sub);

  const float bx = 30, by = 62, tile = 76, gap = 11, size = 3 * tile + 2 * gap;
  card(c, bx - 12, by - 12, size + 24, size + 24, 24, rgb(0x174652), rgb(0x0F3038));
  bool won = g.winner() != Mark::None;
  for (int i = 0; i < 9; i++) {
    float tx = bx + (i % 3) * (tile + gap), ty = by + (i / 3) * (tile + gap);
    bool last = i == g.lastMove();
    c.gradientRoundRect(tx, ty, tile, tile, 16, last ? rgb(0x2A6874) : rgb(0x215A65), last ? rgb(0x1C4C56) : rgb(0x18454F));
    c.strokeRoundRect(tx, ty, tile, tile, 16, 1, rgb(0x3B7E89), 90);
    if (!g.over() && i == g.cursor()) {
      c.fillRoundRect(tx, ty, tile, tile, 16, pal::gold, 34);
      c.strokeRoundRect(tx - 3, ty - 3, tile + 6, tile + 6, 18, 3, pal::gold);
      if (g.at(i) == Mark::None) drawMark(c, g.turn(), tx + tile / 2, ty + tile / 2, 36, 70, false);  // preview
    }
    bool inLine = won && (i == g.winLine()[0] || i == g.winLine()[1] || i == g.winLine()[2]);
    drawMark(c, g.at(i), tx + tile / 2, ty + tile / 2, 40, (won && !inLine) ? 95 : 255, !won || inLine);
  }
  if (won) {
    const int8_t* l = g.winLine();
    float x0 = bx + (l[0] % 3) * (tile + gap) + tile / 2, y0 = by + (l[0] / 3) * (tile + gap) + tile / 2;
    float x1 = bx + (l[2] % 3) * (tile + gap) + tile / 2, y1 = by + (l[2] / 3) * (tile + gap) + tile / 2;
    float t = animMs ? (animMs > 400 ? 1.0f : animMs / 400.0f) : 1.0f;  // the line draws itself
    float ex = x0 + (x1 - x0) * t, ey = y0 + (y1 - y0) * t;
    for (int k = 0; k <= 4; k++) c.glow(x0 + (ex - x0) * k / 4, y0 + (ey - y0) * k / 4, 46, pal::gold, 60);
    c.line(x0, y0, ex, ey, 12, pal::gold);
    c.line(x0, y0, ex, ey, 4, rgb(0xFFF6D6));
  }

  // ---- players and scores
  const float px = 300, pw = 160;
  struct Row {
    Mark m;
    const char* name;
    int score;
  } rows[2] = {{Mark::X, who.name1, g.scoreX}, {Mark::O, who.vsBmo ? "BMO" : who.name2, g.scoreO}};
  for (int k = 0; k < 2; k++) {
    float y = 58 + k * 82;
    bool active = !g.over() && g.turn() == rows[k].m;
    Color accent = rows[k].m == Mark::X ? pal::coral : pal::sky;
    if (active) c.shadow(px, y, pw, 70, 16, 12, accent, 90);
    card(c, px, y, pw, 70, 16);
    if (active) c.strokeRoundRect(px, y, pw, 70, 16, 2.5f, accent);
    drawMark(c, rows[k].m, px + 30, y + 35, 22, 255, false);
    c.text(kFontBody, px + 56, y + 30, rows[k].name, pal::text);
    c.text(kFontSmall, px + 56, y + 52, active ? "to play" : (rows[k].m == Mark::X ? "plays X" : "plays O"),
           active ? accent : pal::faint);
    char s[8];
    snprintf(s, sizeof(s), "%d", rows[k].score);
    c.text(kFontTitle, px + pw - 16, y + 46, s, pal::text, Align::Right);
  }
  char d[24];
  snprintf(d, sizeof(d), "Draws  %d", g.draws);
  c.text(kFontSmall, px + 8, 238, d, pal::dim);

  const char* status;
  Color sc = pal::text;
  if (g.winner() == Mark::X) status = who.vsBmo ? "You win!" : "X wins!", sc = pal::coral;
  else if (g.winner() == Mark::O) status = who.vsBmo ? "BMO wins!" : "O wins!", sc = pal::sky;
  else if (g.draw()) status = "It's a draw", sc = pal::gold;
  else if (who.vsBmo && g.turn() == Mark::O) status = who.bmoThinking ? "BMO is thinking..." : "BMO's turn";
  else status = g.turn() == Mark::X ? "X to play" : "O to play";
  c.text(kFontBody, px + 8, 266, status, sc);

  float hx = px + 8;
  hx = hint(c, hx, 306, 'A', g.over() ? "Again" : "Place");
  hint(c, hx, 306, 'B', "Menu");
}

// ==================================================================== chess
void drawChess(Canvas& c, const games::chess::ChessGame& g, const ChessUi& u, const PlayerInfo& who) {
  using namespace games::chess;
  background(c);
  const Position& p = g.pos();
  const int bx = 30, by = 8, s = 36;
  // board: soft shadow and a slim rounded frame; coordinates outside the squares
  c.shadow(bx - 5, by - 5, 8 * s + 10, 8 * s + 10, 10, 12, pal::shadow, 190);
  c.fillRoundRect(bx - 5, by - 5, 8 * s + 10, 8 * s + 10, 10, rgb(0x123942));
  c.strokeRoundRect(bx - 5, by - 5, 8 * s + 10, 8 * s + 10, 10, 1.2f, pal::edge, 160);
  const Color light = rgb(0xDDEFE6), dark = rgb(0x58A394);
  auto sqXY = [&](int q, int& x, int& y) {
    int f = fileOf(q), r = rankOf(q);
    x = bx + (u.flip ? 7 - f : f) * s;
    y = by + (u.flip ? r : 7 - r) * s;
  };
  for (int i = 0; i < 8; i++) {
    char t1[2] = {(char)('a' + (u.flip ? 7 - i : i)), 0};
    c.text(kFontSmall, bx + i * s + s / 2.0f, by + 8 * s + 21, t1, pal::dim, Align::Center);
    char t2[2] = {(char)('8' - (u.flip ? 7 - i : i)), 0};
    c.text(kFontSmall, bx - 15, by + i * s + s / 2.0f + 5, t2, pal::dim, Align::Center);
  }
  Move last = g.lastMove();
  Move targets[kMaxMoves];
  int nTargets = u.selected >= 0 ? movesFrom(p, u.selected, targets) : 0;
  int checkSq = p.inCheck() ? p.kingSquare(p.side()) : -1;
  for (int r = 0; r < 8; r++) {
    for (int f = 0; f < 8; f++) {
      int q = squareOf(f, r), x, y;
      sqXY(q, x, y);
      c.fillRect(x, y, s, s, ((f + r) & 1) ? light : dark);
      if (last.valid() && (q == last.from || q == last.to)) c.fillRect(x, y, s, s, pal::gold, 105);
      if (q == u.selected) c.fillRect(x, y, s, s, rgb(0x1FA2FF), 120);
      if (q == checkSq) c.glow(x + s / 2.0f, y + s / 2.0f, s * 0.75f, rgb(0xFF2D2D), 230);
    }
  }
  for (int q = 0; q < 128; q++) {
    if (q & 0x88) continue;
    int8_t pc = p.at(q);
    if (!pc) continue;
    int x, y;
    sqXY(q, x, y);
    chessPiece(c, kPieces36, pc, x, y);
  }
  for (int i = 0; i < nTargets; i++) {
    int x, y;
    sqXY(targets[i].to, x, y);
    if (p.at(targets[i].to) || (targets[i].flags & Move::EnPassant))
      c.strokeCircle(x + s / 2.0f, y + s / 2.0f, s / 2.0f - 3, 4, rgb(0x0B2A30), 120);
    else
      c.fillCircle(x + s / 2.0f, y + s / 2.0f, 6, rgb(0x0B2A30), 120);
  }
  if (u.cursor >= 0 && !g.over()) {
    int x, y;
    sqXY(u.cursor, x, y);
    c.strokeRoundRect(x + 1, y + 1, s - 2, s - 2, 6, 3, pal::gold);
  }

  // ---- side panel
  const float px = 332, pw = 140;
  auto playerCard = [&](float y, Side side) {
    bool toMove = !g.over() && p.side() == side;
    bool checked = toMove && p.inCheck();
    Color accent = checked ? pal::danger : (side == White ? rgb(0xFFF3D9) : pal::sky);
    if (toMove) c.shadow(px, y, pw, 62, 14, 10, accent, 80);
    card(c, px, y, pw, 62, 14);
    if (toMove) c.strokeRoundRect(px, y, pw, 62, 14, 2.2f, accent);
    chessPiece(c, kPieces22, side == White ? King : -King, (int)px + 8, (int)y + 7);
    const char* name = side == White ? who.name1 : (who.vsBmo ? "BMO" : who.name2);
    c.text(kFontBody, px + 36, y + 24, name, pal::text);
    if (checked) {
      c.text(kFontSmall, px + pw - 10, y + 23, "Check!", pal::danger, Align::Right);
    } else if (g.timed()) {
      char t[12];
      fmtClock(g.clock(side), t, sizeof(t));
      c.text(kFontBody, px + pw - 10, y + 24, t, toMove ? pal::gold : pal::dim, Align::Right);
    } else if (who.vsBmo && side == Black) {
      // BMO's level as three dots: one = Easy, two = Medium, three = Hard
      int lv = (int)who.level + 1;
      for (int k = 0; k < 3; k++) c.fillCircle(px + pw - 38 + k * 12, y + 17, 4, k < lv ? pal::gold : rgb(0x2C5A63));
    }
    // pieces this player has taken, on a light strip so both colours read well
    int8_t taken[16];
    int n = g.captured(side == White ? Black : White, taken);
    if (n) {
      int shown = n > 11 ? 11 : n;
      c.fillRoundRect(px + 6, y + 33, 10 + shown * 11.5f, 24, 8, rgb(0xDDEFE6), 215);
      for (int i = 0; i < shown; i++)
        chessPiece(c, kPieces22, side == White ? (int8_t)-taken[i] : taken[i], (int)(px + 7 + i * 11.5f), (int)y + 34);
    }
  };
  bool whiteBottom = !u.flip;
  playerCard(8, whiteBottom ? Black : White);
  playerCard(226, whiteBottom ? White : Black);

  if (g.over()) {
    games::chess::Result r = g.result();
    bool draw = isDraw(r);
    bool whiteWon = r == Result::WhiteMates || r == Result::BlackResigned || r == Result::BlackTimeout;
    const char* big = draw ? "Draw" : (who.vsBmo ? (whiteWon ? "You win!" : "BMO wins!") : (whiteWon ? "White wins!" : "Black wins!"));
    Color col = draw ? pal::gold : (whiteWon ? pal::mint : pal::sky);
    c.shadow(px, 78, pw, 140, 14, 14, col, 90);
    card(c, px, 78, pw, 140, 14, rgb(0x1E5662), rgb(0x123942));
    c.strokeRoundRect(px, 78, pw, 140, 14, 2.2f, col);
    c.text(kFontTitle, px + pw / 2, 120, big, col, Align::Center);
    // the reason on two short lines ("Checkmate" / "White wins")
    char reason[40];
    snprintf(reason, sizeof(reason), "%s", resultText(r));
    char* dash = strstr(reason, " - ");
    if (dash) {
      *dash = 0;
      c.text(kFontSmall, px + pw / 2, 148, reason, pal::text, Align::Center);
      c.text(kFontSmall, px + pw / 2, 168, dash + 3, pal::dim, Align::Center);
    } else {
      c.text(kFontSmall, px + pw / 2, 150, reason, pal::text, Align::Center);
    }
    char moves[24];
    snprintf(moves, sizeof(moves), "%d moves", (g.moveCount() + 1) / 2);
    c.text(kFontSmall, px + pw / 2, 198, moves, pal::faint, Align::Center);
  } else {
    // move list
    card(c, px, 78, pw, 140, 14, rgb(0x17434D), rgb(0x10333B));
    int plies = g.moveCount();
    int fullMoves = (plies + 1) / 2;
    int first = fullMoves > 5 ? fullMoves - 5 : 0;
    float y = 103;
    if (plies == 0) c.text(kFontSmall, px + pw / 2, 152, "Your move", pal::faint, Align::Center);
    for (int m = first; m < fullMoves; m++, y += 24) {
      char num[12];
      snprintf(num, sizeof(num), "%d.", m + 1);
      c.text(kFontSmall, px + 10, y, num, pal::faint);
      c.text(kFontSmall, px + 38, y, g.san(2 * m), pal::text);
      if (2 * m + 1 < plies) c.text(kFontSmall, px + 88, y, g.san(2 * m + 1), pal::text);
    }
    if (who.bmoThinking) c.text(kFontSmall, px + pw / 2, 212, "BMO is thinking...", pal::mint, Align::Center);
  }
  float hx = px + 2;
  if (g.over()) {
    hx = hint(c, hx, 312, 'A', "New");
    hint(c, hx, 312, 'B', "Menu");
  } else {
    hx = hint(c, hx, 312, 'A', u.selected >= 0 ? "Drop" : "Pick");
    hint(c, hx, 312, 'B', u.selected >= 0 ? "Back" : "Menu");
  }

  if (u.promoting) {
    c.fillRect(bx, by, 8 * s, 8 * s, rgb(0x03090C), 120);
    float w = 236, h = 104, x0 = bx + 4 * s - w / 2, y0 = by + 4 * s - h / 2;
    card(c, x0, y0, w, h, 18, rgb(0x1E5662), rgb(0x123942));
    c.text(kFontBody, x0 + w / 2, y0 + 28, "Promote to", pal::text, Align::Center);
    const int8_t opts[4] = {Queen, Rook, Bishop, Knight};
    bool white = p.side() == White;
    for (int i = 0; i < 4; i++) {
      float ox = x0 + 18 + i * 52, oy = y0 + 42;
      c.fillRoundRect(ox, oy, 46, 46, 10, i == u.promoChoice ? pal::gold : rgb(0x2A6874), i == u.promoChoice ? 255 : 200);
      chessPiece(c, kPieces36, white ? opts[i] : (int8_t)-opts[i], (int)ox + 5, (int)oy + 5);
    }
  }
}

// ==================================================================== snake
void drawSnake(Canvas& c, const games::Snake& g, bool paused) {
  background(c);
  header(c, "Snake");
  char s[24];
  snprintf(s, sizeof(s), "Best %d", g.best);
  float w = Canvas::textWidth(kFontSmall, s) + 20;
  pill(c, kW - 20 - w, 14, s, rgb(0x1E4F59), pal::dim);
  snprintf(s, sizeof(s), "Score %d", g.score());
  float w2 = Canvas::textWidth(kFontSmall, s) + 20;
  pill(c, kW - 28 - w - w2, 14, s, pal::teal, rgb(0x062026));

  const float cell = 20, x0 = (kW - g.width() * cell) / 2, y0 = 54;
  const float fw = g.width() * cell, fh = g.height() * cell;
  c.shadow(x0 - 6, y0 - 6, fw + 12, fh + 12, 14, 10, pal::shadow, 170);
  c.fillRoundRect(x0 - 6, y0 - 6, fw + 12, fh + 12, 14, rgb(0x0E2C33));
  for (int y = 0; y < g.height(); y++)
    for (int x = 0; x < g.width(); x++)
      if ((x + y) & 1) c.fillRect(x0 + x * cell, y0 + y * cell, cell, cell, rgb(0x123740));
  c.strokeRoundRect(x0 - 6, y0 - 6, fw + 12, fh + 12, 14, 1.5f, pal::edge, 160);

  auto centre = [&](games::Snake::Cell k, float& cx, float& cy) {
    cx = x0 + k.x * cell + cell / 2;
    cy = y0 + k.y * cell + cell / 2;
  };
  // food: a shiny apple
  float fx, fy;
  centre(g.food(), fx, fy);
  c.glow(fx, fy, 26, rgb(0xFF4D4D), 110);
  c.gradientCircle(fx, fy + 1, 8, rgb(0xFF8A80), rgb(0xD32F2F));
  c.fillCircle(fx - 3, fy - 2, 2.4f, rgb(0xFFFFFF), 150);
  c.line(fx, fy - 7, fx + 1.5f, fy - 11, 2, rgb(0x6D4C41));
  c.fillCircle(fx + 4.5f, fy - 9.5f, 3.2f, rgb(0x66BB6A));

  // body from the tail to the head, colour sliding from deep teal to mint
  int n = g.length();
  const Color tail = rgb(0x1E8C7E), head = rgb(0x8DF0D2);
  for (int i = n - 1; i >= 1; i--) {
    float ax, ay, bx2, by2;
    centre(g.segment(i), ax, ay);
    centre(g.segment(i - 1), bx2, by2);
    float t = n > 1 ? 1.0f - (float)i / (n - 1) : 1;
    c.line(ax, ay, bx2, by2, 15 - 3 * (1 - t), mix(tail, head, t));
  }
  float hx, hy;
  centre(g.segment(0), hx, hy);
  c.glow(hx, hy, 22, pal::mint, 70);
  c.gradientCircle(hx, hy, 10, lighten(head, 0.2f), head);
  float dx = 0, dy = 0;
  switch (g.dir()) {
    case games::Snake::Dir::Up: dy = -1; break;
    case games::Snake::Dir::Down: dy = 1; break;
    case games::Snake::Dir::Left: dx = -1; break;
    case games::Snake::Dir::Right: dx = 1; break;
  }
  for (int e = -1; e <= 1; e += 2) {
    float ex = hx + dx * 3 + (-dy) * e * 4.5f, ey = hy + dy * 3 + dx * e * 4.5f;
    c.fillCircle(ex, ey, 3.2f, rgb(0xFFFFFF));
    c.fillCircle(ex + dx * 1.2f, ey + dy * 1.2f, 1.7f, rgb(0x0B2A30));
  }
  if (g.over()) {
    dimOverlay(c, 140);
    char sc[24];
    snprintf(sc, sizeof(sc), "Score %d   Best %d", g.score(), g.best);
    banner(c, kW / 2, kH / 2 + 10, g.won() ? "You filled it!" : "Game over", g.won() ? pal::gold : pal::coral, sc,
           "Again", "Menu");
  } else if (paused) {
    dimOverlay(c, 120);
    banner(c, kW / 2, kH / 2 + 10, "Paused", pal::text, nullptr, "Resume", "Menu");
  }
}

// ==================================================================== pong
void drawPong(Canvas& c, const games::Pong& g, const PlayerInfo& who) {
  using games::Pong;
  c.verticalGradient(rgb(0x0B1E2E), rgb(0x050B12));
  c.glow(kW / 2, 190, 260, rgb(0x2B6CB0), 30);
  const char* n1 = who.name1;
  const char* n2 = g.vsBmo() ? "BMO" : who.name2;
  c.text(kFontTitle, 20, 36, "Pong", pal::text);
  char sc[8];
  c.text(kFontBody, kW / 2 - 56, 34, n1, pal::coral, Align::Right);
  snprintf(sc, sizeof(sc), "%d", g.score(0));
  c.text(kFontTitle, kW / 2 - 20, 36, sc, pal::text, Align::Right);
  c.text(kFontTitle, kW / 2, 34, ":", pal::faint, Align::Center);
  snprintf(sc, sizeof(sc), "%d", g.score(1));
  c.text(kFontTitle, kW / 2 + 20, 36, sc, pal::text);
  c.text(kFontBody, kW / 2 + 56, 34, n2, pal::sky);
  if (g.vsBmo()) c.text(kFontSmall, kW - 20, 34, levelName(who.level), pal::faint, Align::Right);

  // court
  c.fillRoundRect(6, Pong::kTop - 4, kW - 12, Pong::kBottom - Pong::kTop + 8, 14, rgb(0x0A1A26));
  c.strokeRoundRect(6, Pong::kTop - 4, kW - 12, Pong::kBottom - Pong::kTop + 8, 14, 2, rgb(0x23506A), 200);
  for (float y = Pong::kTop + 8; y < Pong::kBottom - 8; y += 20) c.fillRoundRect(kW / 2 - 2, y, 4, 11, 2, rgb(0x2B4A60));
  c.strokeCircle(kW / 2, (Pong::kTop + Pong::kBottom) / 2, 34, 2, rgb(0x1E3E52));

  const Color col[2] = {pal::coral, pal::sky};
  for (int i = 0; i < 2; i++) {
    float x = i == 0 ? Pong::kPaddleX : kW - Pong::kPaddleX - Pong::kPaddleW;
    float y = g.paddleY(i) - Pong::kPaddleH / 2;
    bool flash = g.hitFlashMs(i) > 0;
    c.glow(x + Pong::kPaddleW / 2, g.paddleY(i), flash ? 64 : 46, col[i], flash ? 150 : 90);
    c.gradientRoundRect(x, y, Pong::kPaddleW, Pong::kPaddleH, 6, lighten(col[i], flash ? 0.5f : 0.25f), darken(col[i], 0.1f));
  }
  // ball with a short light trail
  float bx = g.ballX(), by = g.ballY();
  if (!g.waiting()) {
    for (int k = 4; k >= 1; k--) {
      float tx = bx - g.ballVX() * 0.012f * k, ty = by - g.ballVY() * 0.012f * k;
      c.fillCircle(tx, ty, Pong::kBall * (1 - k * 0.15f), rgb(0xBFE9FF), (uint8_t)(110 - k * 22));
    }
  }
  c.glow(bx, by, 30, rgb(0xFFFFFF), 110);
  c.fillCircle(bx, by, Pong::kBall, rgb(0xFFFFFF));
  if (g.over()) {
    c.fillRect(0, 0, kW, kH, rgb(0x03070C), 140);
    int w = g.winner();
    const char* big = g.vsBmo() ? (w == 0 ? "You win!" : "BMO wins!") : (w == 0 ? "Player 1 wins!" : "Player 2 wins!");
    char line[24];
    snprintf(line, sizeof(line), "%d : %d", g.score(0), g.score(1));
    banner(c, kW / 2, kH / 2 + 10, big, w == 0 ? pal::coral : pal::sky, line, "Again", "Menu");
  } else if (g.waiting()) {
    c.text(kFontBody, kW / 2, Pong::kBottom - 22, "Get ready...", pal::dim, Align::Center);
    float hw = 27 + Canvas::textWidth(kFontSmall, "Serve");
    hint(c, kW / 2 - hw / 2, Pong::kTop + 30, 'A', "Serve");
  }
}

// ==================================================================== menu
namespace {
void menuIcon(Canvas& c, int icon, float cx, float cy) {
  switch (icon) {
    case 0: {  // XO: a tiny board with an X and an O
      for (int k = 1; k <= 2; k++) {
        c.line(cx - 30 + k * 20, cy - 30, cx - 30 + k * 20, cy + 30, 3, pal::dim, 160);
        c.line(cx - 30, cy - 30 + k * 20, cx + 30, cy - 30 + k * 20, 3, pal::dim, 160);
      }
      drawX(c, cx - 20, cy - 20, 13, 255, false);
      drawO(c, cx, cy, 13, 255, false);
      drawX(c, cx + 20, cy + 20, 13, 255, false);
      break;
    }
    case 1: {  // chess: a white knight and a black pawn
      c.glow(cx, cy, 46, pal::gold, 50);
      chessPiece(c, kPieces36, games::chess::Knight, (int)cx - 28, (int)cy - 24);
      chessPiece(c, kPieces36, -games::chess::Pawn, (int)cx - 4, (int)cy - 12);
      break;
    }
    case 2: {  // snake: a wavy snake and an apple
      const Color tail = rgb(0x1E8C7E), head = rgb(0x8DF0D2);
      float px = cx - 32, py = cy + 10;
      for (int k = 1; k <= 12; k++) {
        float x = cx - 32 + k * 4.6f, y = cy + 10 - sinf(k * 0.55f) * 14;
        c.line(px, py, x, y, 10, mix(tail, head, k / 12.0f));
        px = x, py = y;
      }
      c.fillCircle(px, py, 7, head);
      c.fillCircle(px + 2, py - 2, 1.8f, rgb(0x0B2A30));
      c.glow(cx + 26, cy - 20, 16, rgb(0xFF4D4D), 110);
      c.gradientCircle(cx + 26, cy - 20, 7, rgb(0xFF8A80), rgb(0xD32F2F));
      break;
    }
    case 3: {  // pong: two paddles and a ball
      c.gradientRoundRect(cx - 34, cy - 22, 8, 36, 4, lighten(pal::coral, 0.25f), pal::coral);
      c.gradientRoundRect(cx + 26, cy - 8, 8, 36, 4, lighten(pal::sky, 0.25f), pal::sky);
      for (int k = 3; k >= 1; k--) c.fillCircle(cx - 4 - k * 7, cy + 2 - k * 4, 6 - k, rgb(0xBFE9FF), (uint8_t)(120 - k * 30));
      c.glow(cx - 2, cy + 4, 18, rgb(0xFFFFFF), 120);
      c.fillCircle(cx - 2, cy + 4, 6, rgb(0xFFFFFF));
      break;
    }
  }
}
}  // namespace

void drawGameMenu(Canvas& c, const MenuItem* items, int count, int selected) {
  background(c);
  header(c, "BMO Games", "Choose a game");
  const float w = 214, h = 112, gx = 18, gy = 14, x0 = (kW - 2 * w - gx) / 2, y0 = 58;
  for (int i = 0; i < count && i < 4; i++) {
    float x = x0 + (i % 2) * (w + gx), y = y0 + (i / 2) * (h + gy);
    bool sel = i == selected;
    if (sel) c.shadow(x, y, w, h, 20, 14, pal::mint, 90);
    card(c, x, y, w, h, 20, sel ? rgb(0x22606B) : pal::cardTop, sel ? rgb(0x174750) : pal::cardBottom);
    if (sel) c.strokeRoundRect(x, y, w, h, 20, 3, pal::mint);
    c.fillRoundRect(x + 12, y + 12, 88, 88, 18, rgb(0x0D2B32), 200);
    menuIcon(c, items[i].icon, x + 56, y + 56);
    c.setClip(gfx::Rect{(int)x + 104, (int)y, (int)w - 112, (int)h});
    c.text(kFontTitle, x + 110, y + 50, items[i].title, pal::text);
    c.text(kFontSmall, x + 110, y + 76, items[i].subtitle, sel ? pal::mint : pal::dim);
    c.clearClip();
  }
  float hx = 22;
  hx = hint(c, hx, 312, 'A', "Play");
  hint(c, hx, 312, 'B', "Back");
}

}  // namespace ui
