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

// A rounded panel with a dark inside (game boards, side panels).
void panel(Canvas& c, float x, float y, float w, float h, float r = 14) {
  c.shadow(x, y + 3, w, h, r, 10, pal::shadow, 150);
  c.fillRoundRect(x, y, w, h, r, rgb(0x0C1C3C), 235);
  c.strokeRoundRect(x, y, w, h, r, 1.5f, pal::edge, 200);
}

// A score row: icon area, label, number in a chip.
template <typename Icon>
void scoreRow(Canvas& c, float x, float y, float w, Icon icon, const char* label, int value, Color chip) {
  c.fillRoundRect(x, y, w, 36, 10, rgb(0x0F2247));
  c.strokeRoundRect(x, y, w, 36, 10, 1.2f, pal::edge, 160);
  icon(x + 20, y + 18);
  c.text(fit(label, w - 90, kFontPlay, kFontSmall), x + 40, y + 24, label, pal::text);
  char s[8];
  snprintf(s, sizeof(s), "%d", value);
  c.fillRoundRect(x + w - 42, y + 5, 36, 26, 8, darken(chip, 0.55f));
  c.strokeRoundRect(x + w - 42, y + 5, 36, 26, 8, 1.5f, chip, 220);
  c.text(kFontPlay, x + w - 24, y + 24, s, lighten(chip, 0.35f), Align::Center);
}

// A big status banner ("YOUR TURN", "YOU WIN!").
void statusBanner(Canvas& c, float x, float y, float w, float h, const char* text, Color col, bool strong) {
  if (strong) c.shadow(x, y, w, h, 16, 14, col, 120);
  c.gradientRoundRect(x, y, w, h, 16, mix(rgb(0x0C1C3C), col, strong ? 0.3f : 0.14f), mix(rgb(0x081530), col, 0.08f));
  c.strokeRoundRect(x, y, w, h, 16, 3, col, strong ? 255 : 170);
  c.text(fit(text, w - 70, kFontPlayMid, kFontPlay), x + 58, y + h / 2 + 8, text, lighten(col, 0.35f));
}

void dimArea(Canvas& c, float x, float y, float w, float h, float r = 14) {
  c.fillRoundRect(x, y, w, h, r, rgb(0x030A18), 160);
}

// Result card in the middle of an area, with two hints.
void resultCard(Canvas& c, float cx, float cy, const char* big, Color col, const char* small, const char* a,
                const char* b) {
  float w = 250, h = 124;
  c.shadow(cx - w / 2, cy - h / 2, w, h, 20, 14, col, 120);
  c.gradientRoundRect(cx - w / 2, cy - h / 2, w, h, 20, rgb(0x1A3A6A), rgb(0x0E2247));
  c.strokeRoundRect(cx - w / 2, cy - h / 2, w, h, 20, 3, col);
  c.text(kFontPlayMid, cx, cy - 16, big, lighten(col, 0.25f), Align::Center);
  if (small) c.text(kFontSmall, cx, cy + 10, small, pal::dim, Align::Center);
  float wa = 27 + Canvas::textWidth(kFontSmall, a) + 16, wb = 27 + Canvas::textWidth(kFontSmall, b);
  float x = cx - (wa + wb) / 2;
  x = hint(c, x, cy + 44, 'A', a);
  hint(c, x, cy + 44, 'B', b);
}

// ---- chess helpers
gfx::Piece gfxPiece(int8_t p) {
  static const gfx::Piece map[7] = {gfx::Piece::Pawn, gfx::Piece::Pawn,   gfx::Piece::Knight, gfx::Piece::Bishop,
                                    gfx::Piece::Rook, gfx::Piece::Queen, gfx::Piece::King};
  return map[p < 0 ? -p : p];
}
constexpr Color kWhiteBody = rgb(0xFFFBF0), kWhiteLines = rgb(0x26323A);
constexpr Color kBlackBody = rgb(0x1E2530), kBlackLines = rgb(0xC9D6E6);

void chessPiece(Canvas& c, const PieceSet& set, int8_t p, int x, int y, uint8_t a = 255) {
  size_t n = (size_t)set.size * set.size;
  c.drawMask(set.body + n * (size_t)gfxPiece(p), set.size, set.size, x + 1, y + 2, rgb(0x000000), (uint8_t)(80 * a / 255));
  c.piece(set, gfxPiece(p), x, y, p > 0 ? kWhiteBody : kBlackBody, p > 0 ? kWhiteLines : kBlackLines, a);
}

void fmtClock(uint32_t ms, char* out, size_t n) {
  uint32_t s = (ms + 999) / 1000;
  snprintf(out, n, "%u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
}

}  // namespace

// ==================================================================== menu
const MenuItem kGames[kGameCount] = {
    {"Chess", kIconChess, pal::gold, true},          {"XO", kIconXo, pal::purple, true},
    {"Snake", kIconSnake, pal::green, true},         {"4 in a Row", kIconFour, pal::red, true},
    {"Ping Pong", kIconPong, pal::neon, true},       {"Bricks", kIconBricks, pal::orange, true},
    {"Simon Says", kIconSimon, rgb(0x8E5CF0), true}, {"Blocks", kIconBlocks, pal::cyan, true},
    {"Rock Paper Scissors", kIconRps, rgb(0x22C7C0), true}, {"Reaction Time", kIconReaction, rgb(0x9B59F0), true},
    {"Memory Game", kIconMemory, rgb(0xF5B820), true},      {"Checkers", kIconCheckers, rgb(0xFF8A3D), true},
    {"Tank Battle", kIconTanks, rgb(0x3D9BFF), true},       {"Snake Battle", kIconSnakeDuel, rgb(0x8E5CF0), true},
};

void drawGameMenu(Canvas& c, const MenuItem* items, int count, int selected) {
  background(c);
  // title ribbon
  const float rx = 168, rw = 260;
  c.shadow(rx, 6, rw, 34, 17, 10, pal::gold, 90);
  c.gradientRoundRect(rx, 6, rw, 34, 17, rgb(0xFFE57E), rgb(0xFFBF2F));
  c.strokeRoundRect(rx, 6, rw, 34, 17, 2, rgb(0xFFF3C4), 200);
  c.text(kFontPlayMid, rx + rw / 2, 32, "BMO MINI GAMES", pal::ink, Align::Center);
  gamepadIcon(c, rx - 22, 22, 30, rgb(0xE6F2FF), pal::ink);
  bmoFace(c, rx + rw + 8, 10, 30, 24, true);
  // BMO says hi
  c.fillRoundRect(8, 58, 74, 40, 14, rgb(0xFFFFFF));
  c.fillTriangle(34, 96, 50, 96, 40, 110, rgb(0xFFFFFF));
  c.text(kFontPlayMid, 45, 87, "Hi!", pal::ink, Align::Center);
  for (int k = 0; k < 3; k++) c.line(86 + k * 5, 62 + k * 9, 92 + k * 6, 58 + k * 9, 3, pal::yellow);
  bmoMascot(c, 6, 104, 0.98f);
  // game tiles: 4 x 2
  const float tw = 84, th = 112, gap = 5, x0 = 126, y0 = 48;
  for (int i = 0; i < count && i < 8; i++) {
    const MenuItem& it = items[i];
    float x = x0 + (i % 4) * (tw + gap), y = y0 + (i / 4) * (th + gap);
    bool sel = i == selected;
    Color acc = it.ready ? it.accent : mix(it.accent, rgb(0x56607A), 0.6f);
    if (sel) c.shadow(x, y, tw, th, 14, 14, acc, 170);
    else c.shadow(x, y + 3, tw, th, 14, 8, pal::shadow, 150);
    c.gradientRoundRect(x, y, tw, th, 14, lighten(acc, 0.12f), darken(acc, 0.38f));
    c.fillRoundRect(x + 5, y + 5, tw - 10, 72, 10, darken(acc, 0.55f), 190);
    c.setClip(Rect{(int)x + 5, (int)y + 5, (int)tw - 10, 72});
    gameArt(c, it.icon, x + tw / 2, y + 41, 0.92f);
    c.clearClip();
    if (!it.ready) {
      c.fillRoundRect(x + 5, y + 5, tw - 10, 72, 10, rgb(0x0A1430), 110);
      float sw = Canvas::textWidth(kFontSmall, "Soon") + 20;
      pill(c, x + (tw - sw) / 2, y + 30, "Soon", rgb(0x0A1834), pal::text);
    }
    const Font& f = fit(it.title, tw - 8, kFontPlay, kFontSmall);
    c.text(f, x + tw / 2, y + 101, it.title, it.ready ? rgb(0xFFFFFF) : pal::dim, Align::Center);
    c.strokeRoundRect(x, y, tw, th, 14, sel ? 3.0f : 1.5f, sel ? rgb(0xFFF3C4) : lighten(acc, 0.3f), sel ? 255 : 150);
  }
  const Hint h[] = {{'D', "Navigate"}, {'A', "Play"}, {'B', "Back"}, {'Y', "Stats"}, {'X', "Page 2"}};
  hintBar(c, h, 5);
}

void drawGameSetup(Canvas& c, const SetupView& v) {
  background(c);
  topBar(c, v.title, v.accent);
  // title art
  c.glow(126, 120, 120, v.accent, 60);
  gameArt(c, v.icon, 126, 118, 1.7f);
  c.text(fit(v.title, 220, kFontPlayBig, kFontPlayMid), 126, 214, v.title, rgb(0xFFFFFF), Align::Center);
  c.text(kFontPlay, 126, 242, v.subtitle, pal::cyan, Align::Center);
  // choices
  const float bx = 252, bw = 212;
  button(c, bx, 56, bw, 50, v.levelOption ? "Play vs BMO" : (v.friendOption ? "Play solo" : "Play"), pal::cyan,
         v.selected == 0, v.selected == 0);
  personIcon(c, bx + 24, 81, 26, v.selected == 0 ? pal::ink : pal::text);
  if (v.friendOption) {
    button(c, bx, 116, bw, 50, "Play with friend", pal::cyan, v.selected == 1, v.selected == 1);
    personIcon(c, bx + 19, 141, 22, v.selected == 1 ? pal::ink : pal::text);
    personIcon(c, bx + 31, 143, 22, v.selected == 1 ? pal::ink : pal::text);
  }
  if (!v.levelOption) {
    const Hint h[] = {{'D', "Move"}, {'A', "Start"}, {'B', "Back"}};
    hintBar(c, h, 3);
    return;
  }
  // BMO's level
  bool lvSel = v.selected == 2;
  if (lvSel) c.shadow(bx, 178, bw, 96, 16, 12, pal::cyan, 120);
  c.fillRoundRect(bx, 178, bw, 96, 16, rgb(0x0E2146), 230);
  c.strokeRoundRect(bx, 178, bw, 96, 16, lvSel ? 3.0f : 2.0f, lvSel ? rgb(0xFFFFFF) : pal::edge, 220);
  bmoFace(c, bx + 14, 190, 30, 24, false);
  c.text(kFontPlay, bx + 54, 208, "BMO's level", pal::text);
  const char* names[3] = {"Easy", "Medium", "Hard"};
  for (int i = 0; i < 3; i++) {
    float sx = bx + 10 + i * 65, sy = 226;
    bool on = (int)v.level == i;
    if (on) c.gradientRoundRect(sx, sy, 62, 36, 12, lighten(v.accent, 0.2f), v.accent);
    else c.fillRoundRect(sx, sy, 62, 36, 12, rgb(0x16335F));
    c.text(kFontSmall, sx + 31, sy + 23, names[i], on ? pal::ink : pal::dim, Align::Center);
  }
  const Hint h[] = {{'D', "Move"}, {'A', "Select"}, {'B', "Back"}};
  hintBar(c, h, 3);
}

// ==================================================================== XO
void drawXo(Canvas& c, const games::Xo& g, const PlayerInfo& who, uint32_t animMs) {
  background(c);
  topBar(c, "Tic-Tac-Toe (XO)", pal::cyan);
  const float fx = 16, fy = 48, cell = 70, gap = 6, pad = 6, size = 3 * cell + 2 * gap + 2 * pad;
  c.shadow(fx, fy, size, size, 18, 16, pal::neon, 110);
  c.fillRoundRect(fx, fy, size, size, 18, rgb(0x0A1834));
  c.strokeRoundRect(fx, fy, size, size, 18, 3, pal::neon);
  c.strokeRoundRect(fx + 3.5f, fy + 3.5f, size - 7, size - 7, 15, 1, lighten(pal::neon, 0.4f), 120);
  bool won = g.winner() != Mark::None;
  auto cellXY = [&](int i, float& x, float& y) {
    x = fx + pad + (i % 3) * (cell + gap);
    y = fy + pad + (i / 3) * (cell + gap);
  };
  for (int i = 0; i < 9; i++) {
    float x, y;
    cellXY(i, x, y);
    c.fillRoundRect(x, y, cell, cell, 8, i == g.lastMove() ? rgb(0x13284C) : rgb(0x0D1D3B));
    c.strokeRoundRect(x, y, cell, cell, 8, 1.5f, rgb(0x2A5FA8), 170);
    if (!g.over() && i == g.cursor()) {
      c.fillRoundRect(x, y, cell, cell, 8, pal::gold, 40);
      c.strokeRoundRect(x - 2, y - 2, cell + 4, cell + 4, 10, 3, pal::gold);
      if (g.at(i) == Mark::None) {
        if (g.turn() == Mark::X) markX(c, x + cell / 2, y + cell / 2, 34, 80, false);
        else markO(c, x + cell / 2, y + cell / 2, 34, 80, false);
      }
    }
    bool inLine = won && (i == g.winLine()[0] || i == g.winLine()[1] || i == g.winLine()[2]);
    uint8_t a = (won && !inLine) ? 90 : 255;
    if (g.at(i) == Mark::X) markX(c, x + cell / 2, y + cell / 2, 40, a, !won || inLine);
    if (g.at(i) == Mark::O) markO(c, x + cell / 2, y + cell / 2, 40, a, !won || inLine);
  }
  if (won) {
    const int8_t* l = g.winLine();
    float x0, y0, x1, y1;
    cellXY(l[0], x0, y0);
    cellXY(l[2], x1, y1);
    x0 += cell / 2, y0 += cell / 2, x1 += cell / 2, y1 += cell / 2;
    float t = animMs ? (animMs > 400 ? 1.0f : animMs / 400.0f) : 1.0f;
    float ex = x0 + (x1 - x0) * t, ey = y0 + (y1 - y0) * t;
    for (int k = 0; k <= 4; k++) c.glow(x0 + (ex - x0) * k / 4, y0 + (ey - y0) * k / 4, 44, pal::gold, 60);
    c.line(x0, y0, ex, ey, 12, pal::gold);
    c.line(x0, y0, ex, ey, 4, rgb(0xFFF6D6));
  }

  // scoreboard
  const float px = 262, pw = 206;
  panel(c, px, 48, pw, 156, 16);
  trophy(c, px + 26, 72, 28);
  c.text(kFontPlay, px + 48, 79, "SCOREBOARD", pal::text);
  c.fillRect(px + 12, 92, pw - 24, 1.5f, pal::edge, 200);
  const char* n1 = who.vsBmo ? "YOU" : "PLAYER 1";
  const char* n2 = who.vsBmo ? "BMO" : "PLAYER 2";
  scoreRow(c, px + 8, 102, pw - 16, [&](float x, float y) { markX(c, x, y, 16, 255, false); }, n1, g.scoreX, pal::cyan);
  scoreRow(c, px + 8, 142, pw - 16, [&](float x, float y) { markO(c, x, y, 16, 255, false); }, n2, g.scoreO, pal::coral);
  char d[24];
  snprintf(d, sizeof(d), "Ties  %d", g.draws);
  menuIcon(c, px + 28, 190, 14, pal::dim);
  c.text(kFontSmall, px + 48, 195, d, pal::dim);
  // turn / result banner
  const char* status;
  Color col;
  bool strong = true;
  if (g.winner() == Mark::X) status = who.vsBmo ? "YOU WIN!" : "X WINS!", col = pal::gold;
  else if (g.winner() == Mark::O) status = who.vsBmo ? "BMO WINS!" : "O WINS!", col = pal::coral;
  else if (g.draw()) status = "DRAW!", col = pal::dim;
  else if (who.vsBmo && g.turn() == Mark::O) status = who.bmoThinking ? "BMO THINKS..." : "BMO'S TURN", col = pal::coral, strong = false;
  else if (who.vsBmo) status = "YOUR TURN", col = pal::green;
  else status = g.turn() == Mark::X ? "X'S TURN" : "O'S TURN", col = g.turn() == Mark::X ? pal::cyan : pal::coral;
  statusBanner(c, px, 210, pw, 66, status, col, strong);
  if (g.winner() != Mark::None) trophy(c, px + 30, 243, 30);
  else if (g.turn() == Mark::X || g.draw()) markX(c, px + 30, 243, 26, 255, false);
  else markO(c, px + 30, 243, 26, 255, false);
  if (g.over()) {
    const Hint h[] = {{'A', "Play again"}, {'B', "Back"}, {'M', "Game menu"}};
    hintBar(c, h, 3);
  } else {
    const Hint h[] = {{'D', "Move"}, {'A', "Place"}, {'B', "Back"}, {'M', "Game menu"}};
    hintBar(c, h, 4);
  }
}

// ==================================================================== chess
void drawChess(Canvas& c, const games::chess::ChessGame& g, const ChessUi& u, const PlayerInfo& who) {
  using namespace games::chess;
  background(c);
  const Position& p = g.pos();
  const int bx = 30, by = 14, s = 32;
  // board in a glowing frame, coordinates outside the squares
  c.shadow(bx - 9, by - 9, 8 * s + 18, 8 * s + 18, 14, 14, pal::cyan, 70);
  c.fillRoundRect(bx - 9, by - 9, 8 * s + 18, 8 * s + 18, 14, rgb(0x0B2238));
  c.strokeRoundRect(bx - 9, by - 9, 8 * s + 18, 8 * s + 18, 14, 2.5f, pal::cyan, 220);
  const Color light = rgb(0xC6EEE8), dark = rgb(0x2B7F8A);
  auto sqXY = [&](int q, int& x, int& y) {
    int f = fileOf(q), r = rankOf(q);
    x = bx + (u.flip ? 7 - f : f) * s;
    y = by + (u.flip ? r : 7 - r) * s;
  };
  for (int i = 0; i < 8; i++) {
    char t1[2] = {(char)('a' + (u.flip ? 7 - i : i)), 0};
    c.text(kFontPlay, bx + i * s + s / 2.0f, by + 8 * s + 26, t1, pal::cyan, Align::Center);
    char t2[2] = {(char)('8' - (u.flip ? 7 - i : i)), 0};
    c.text(kFontPlay, bx - 18, by + i * s + s / 2.0f + 6, t2, pal::cyan, Align::Center);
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
      if (last.valid() && (q == last.from || q == last.to)) c.fillRect(x, y, s, s, pal::gold, 110);
      if (q == u.selected) c.fillRect(x, y, s, s, rgb(0x2F8CFF), 130);
      if (q == checkSq) c.glow(x + s / 2.0f, y + s / 2.0f, s * 0.8f, rgb(0xFF2D2D), 235);
    }
  }
  for (int q = 0; q < 128; q++) {
    if ((q & 0x88) || !p.at(q)) continue;
    int x, y;
    sqXY(q, x, y);
    chessPiece(c, kPieces32, p.at(q), x, y);
  }
  for (int i = 0; i < nTargets; i++) {
    int x, y;
    sqXY(targets[i].to, x, y);
    if (p.at(targets[i].to) || (targets[i].flags & Move::EnPassant))
      c.strokeCircle(x + s / 2.0f, y + s / 2.0f, s / 2.0f - 3, 3.5f, rgb(0x0B2A30), 130);
    else
      c.fillCircle(x + s / 2.0f, y + s / 2.0f, 5.5f, rgb(0x0B2A30), 130);
  }
  if (u.cursor >= 0 && !g.over()) {
    int x, y;
    sqXY(u.cursor, x, y);
    c.strokeRoundRect(x + 1, y + 1, s - 2, s - 2, 5, 3, pal::gold);
  }

  // ---- side panel
  const float px = 302, pw = 170;
  bmoFace(c, px, 8, 30, 24, true);
  c.text(kFontPlayMid, px + 40, 30, "Chess", pal::text);
  // turn / result banner
  const char* banner;
  Color bc;
  if (g.over()) {
    Result r = g.result();
    bool whiteWon = r == Result::WhiteMates || r == Result::BlackResigned || r == Result::BlackTimeout;
    banner = isDraw(r) ? "DRAW" : (who.vsBmo ? (whiteWon ? "YOU WIN!" : "BMO WINS!") : (whiteWon ? "WHITE WINS!" : "BLACK WINS!"));
    bc = isDraw(r) ? pal::dim : pal::gold;
  } else if (p.inCheck()) {
    banner = "CHECK!", bc = pal::danger;
  } else {
    banner = p.side() == White ? "TURN: WHITE" : "TURN: BLACK", bc = pal::cyan;
  }
  c.shadow(px, 40, pw, 34, 14, 10, bc, 110);
  c.gradientRoundRect(px, 40, pw, 34, 14, lighten(bc, 0.25f), darken(bc, 0.1f));
  crown(c, px + 22, 57, 22, rgb(0xFFE07A));
  c.text(fit(banner, pw - 50, kFontPlay, kFontSmall), px + 42, 63, banner, pal::ink);

  auto playerCard = [&](float y, Side side) {
    bool toMove = !g.over() && p.side() == side;
    bool isBmo = who.vsBmo && side == Black;
    Color accent = isBmo ? pal::cyan : pal::orange;
    card(c, px, y, pw, 56, 14);
    if (toMove) c.strokeRoundRect(px, y, pw, 56, 14, 2.5f, p.inCheck() ? pal::danger : accent);
    c.fillRoundRect(px + 7, y + 7, 42, 42, 10, rgb(0x0A1834));
    c.strokeRoundRect(px + 7, y + 7, 42, 42, 10, 2, accent);
    if (isBmo) bmoFace(c, px + 12, y + 15, 32, 26, false);
    else personIcon(c, px + 28, y + 28, 34, lighten(accent, 0.3f));
    const char* name = side == White ? who.name1 : (who.vsBmo ? "BMO (AI)" : who.name2);
    c.text(fit(name, pw - 64, kFontPlay, kFontSmall), px + 56, y + 23, name, pal::text);
    if (g.timed()) {
      char t[12];
      fmtClock(g.clock(side), t, sizeof(t));
      c.text(kFontPlay, px + pw - 10, y + 23, t, toMove ? pal::gold : pal::dim, Align::Right);
    }
    int8_t taken[16];
    int n = g.captured(side == White ? Black : White, taken);
    if (n) {
      int shown = n > 8 ? 8 : n;
      c.fillRoundRect(px + 54, y + 29, 8 + shown * 12.0f, 22, 7, rgb(0xC6EEE8), 220);
      for (int i = 0; i < shown; i++)
        chessPiece(c, kPieces22, side == White ? (int8_t)-taken[i] : taken[i], (int)(px + 53 + i * 12), y + 29);
    } else {
      c.text(kFontSmall, px + 56, y + 45, isBmo ? levelName(who.level) : (side == White ? "White" : "Black"), pal::dim);
    }
  };
  bool whiteBottom = !u.flip;
  playerCard(80, whiteBottom ? Black : White);
  playerCard(142, whiteBottom ? White : Black);

  // moves / result
  panel(c, px, 204, pw, 82, 14);
  if (g.over()) {
    char reason[40];
    snprintf(reason, sizeof(reason), "%s", resultText(g.result()));
    char* dash = strstr(reason, " - ");
    if (dash) *dash = 0;
    c.text(kFontPlay, px + pw / 2, 234, reason, pal::text, Align::Center);
    char moves[24];
    snprintf(moves, sizeof(moves), "after %d moves", (g.moveCount() + 1) / 2);
    c.text(kFontSmall, px + pw / 2, 258, moves, pal::dim, Align::Center);
  } else {
    c.text(kFontSmall, px + 12, 224, who.bmoThinking ? "BMO is thinking..." : "Moves", who.bmoThinking ? pal::mint : pal::faint);
    int plies = g.moveCount(), full = (plies + 1) / 2;
    int first = full > 2 ? full - 2 : 0;
    float y = 248;
    if (plies == 0) c.text(kFontSmall, px + 12, y, "White moves first", pal::dim);
    for (int m = first; m < full; m++, y += 24) {
      char num[12];
      snprintf(num, sizeof(num), "%d.", m + 1);
      c.text(kFontSmall, px + 12, y, num, pal::faint);
      c.text(kFontPlay, px + 42, y, g.san(2 * m), pal::text);
      if (2 * m + 1 < plies) c.text(kFontPlay, px + 104, y, g.san(2 * m + 1), pal::text);
    }
  }
  float hx = px + 4;
  if (g.over()) {
    hx = hint(c, hx, 310, 'A', "New game");
    hint(c, hx, 310, 'B', "Menu");
  } else {
    hx = hint(c, hx, 310, 'A', u.selected >= 0 ? "Drop" : "Pick");
    hint(c, hx, 310, 'B', u.selected >= 0 ? "Back" : "Menu");
  }

  if (u.promoting) {
    c.fillRect(bx, by, 8 * s, 8 * s, rgb(0x030A18), 130);
    float w = 220, h = 100, x0 = bx + 4 * s - w / 2, y0 = by + 4 * s - h / 2;
    card(c, x0, y0, w, h, 18, rgb(0x1A3A6A), rgb(0x0E2247));
    c.strokeRoundRect(x0, y0, w, h, 18, 2.5f, pal::cyan);
    c.text(kFontPlay, x0 + w / 2, y0 + 26, "Promote to", pal::text, Align::Center);
    const int8_t opts[4] = {Queen, Rook, Bishop, Knight};
    bool white = p.side() == White;
    for (int i = 0; i < 4; i++) {
      float ox = x0 + 14 + i * 49, oy = y0 + 40;
      bool on = i == u.promoChoice;
      c.fillRoundRect(ox, oy, 44, 44, 10, on ? pal::gold : rgb(0x1E4170));
      chessPiece(c, kPieces32, white ? opts[i] : (int8_t)-opts[i], (int)ox + 6, (int)oy + 6);
    }
  }
}

// ==================================================================== snake
void drawSnake(Canvas& c, const games::Snake& g, bool paused) {
  background(c);
  const float cell = 20, x0 = 20, y0 = 18, fw = g.width() * cell, fh = g.height() * cell;
  // neon frame
  c.shadow(x0 - 12, y0 - 12, fw + 24, fh + 24, 16, 14, pal::cyan, 90);
  c.fillRoundRect(x0 - 12, y0 - 12, fw + 24, fh + 24, 16, rgb(0x050E1C));
  c.strokeRoundRect(x0 - 12, y0 - 12, fw + 24, fh + 24, 16, 3, pal::cyan);
  c.strokeRoundRect(x0 - 6, y0 - 6, fw + 12, fh + 12, 10, 1.5f, pal::neon, 170);
  for (int k = 0; k < 4; k++)
    c.fillCircle(k & 1 ? x0 + fw + 1 : x0 - 1, k & 2 ? y0 + fh + 1 : y0 - 1, 2.5f, pal::cyan);
  for (int i = 1; i < g.width(); i++) c.fillRect(x0 + i * cell, y0, 1, fh, rgb(0x15305A), 200);
  for (int j = 1; j < g.height(); j++) c.fillRect(x0, y0 + j * cell, fw, 1, rgb(0x15305A), 200);

  auto cellXY = [&](games::Snake::Cell k, float& x, float& y) {
    x = x0 + k.x * cell;
    y = y0 + k.y * cell;
  };
  // apple
  float ax, ay;
  cellXY(g.food(), ax, ay);
  ax += cell / 2, ay += cell / 2;
  c.glow(ax, ay, 24, rgb(0xFF3B3B), 120);
  c.gradientCircle(ax, ay + 1, 8, rgb(0xFF7A7A), rgb(0xD32F2F));
  c.fillCircle(ax - 3, ay - 2, 2.2f, rgb(0xFFFFFF), 170);
  c.line(ax, ay - 7, ax + 1.5f, ay - 11, 2, rgb(0x7A4A2A));
  c.fillCircle(ax + 4.5f, ay - 10, 3, rgb(0x5BD15F));

  // snake: rounded squares joined into one body, bright green
  int n = g.length();
  for (int i = n - 1; i >= 0; i--) {
    float x, y;
    cellXY(g.segment(i), x, y);
    float t = n > 1 ? 1.0f - (float)i / (n - 1) : 1;
    Color col = mix(rgb(0x1FA846), rgb(0x4BEA6E), t);
    if (i > 0) {  // bridge to the next segment so there is no gap
      float nx, ny;
      cellXY(g.segment(i - 1), nx, ny);
      float bx2 = (x < nx ? x : nx) + 3, by2 = (y < ny ? y : ny) + 3;
      float bw = (x == nx ? cell - 6 : cell * 2 - 6), bh = (y == ny ? cell - 6 : cell * 2 - 6);
      c.fillRect(bx2, by2, bw, bh, col);
    }
    c.fillRoundRect(x + 1, y + 1, cell - 2, cell - 2, 5, col);
  }
  float hx, hy;
  cellXY(g.segment(0), hx, hy);
  c.glow(hx + cell / 2, hy + cell / 2, 22, pal::green, 90);
  c.gradientRoundRect(hx, hy, cell, cell, 6, rgb(0x8BFF9E), rgb(0x45E36A));
  bool vert = g.dir() == games::Snake::Dir::Up || g.dir() == games::Snake::Dir::Down;
  for (int e = -1; e <= 1; e += 2) {
    float ex = hx + cell / 2 + (vert ? e * 4.0f : 0), ey = hy + cell / 2 + (vert ? 0 : e * 4.0f);
    c.fillRoundRect(ex - (vert ? 1.6f : 3), ey - (vert ? 3 : 1.6f), vert ? 3.2f : 6, vert ? 6 : 3.2f, 1.5f, rgb(0x0B2A12));
  }

  // side panel
  const float px = 322, pw = 150;
  c.fillRoundRect(px, 8, pw, 52, 14, rgb(0x0C1C3C), 235);
  c.strokeRoundRect(px, 8, pw, 52, 14, 2.5f, pal::cyan);
  c.fillRoundRect(px + 12, 20, 26, 24, 6, rgb(0x45E36A));
  c.fillRoundRect(px + 18, 26, 4, 8, 1.5f, rgb(0x0B2A12));
  c.fillRoundRect(px + 27, 26, 4, 8, 1.5f, rgb(0x0B2A12));
  c.text(kFontPlayMid, px + 48, 43, "SNAKE", pal::text);
  struct Row {
    float y;
    const char* label;
    char value[12];
    int icon;
  } rows[3] = {{68, "SCORE", "", 0}, {116, "BEST", "", 1}, {164, "SPEED", "", 2}};
  snprintf(rows[0].value, sizeof(rows[0].value), "%d", g.score());
  snprintf(rows[1].value, sizeof(rows[1].value), "%d", g.best);
  int level = 1 + (170 - (int)g.stepMs()) / 25;
  snprintf(rows[2].value, sizeof(rows[2].value), "x%d", level);
  for (const auto& r : rows) {
    c.fillRoundRect(px, r.y, pw, 42, 12, rgb(0x0C1C3C), 235);
    c.strokeRoundRect(px, r.y, pw, 42, 12, 2, pal::neon, 200);
    if (r.icon == 0) trophy(c, px + 20, r.y + 21, 22);
    else if (r.icon == 1) crown(c, px + 20, r.y + 22, 20);
    else
      for (int b = 0; b < 4; b++)
        c.fillRoundRect(px + 9 + b * 6, r.y + 30 - b * 4 - 4, 4.5f, b * 4 + 4, 1, b < level ? pal::cyan : rgb(0x1E3A66));
    c.text(kFontPlay, px + 38, r.y + 28, r.label, pal::text);
    c.text(kFontPlayMid, px + pw - 12, r.y + 31, r.value, pal::cyan, Align::Right);
  }
  const char* st = g.over() ? "GAME OVER" : paused ? "PAUSED" : "PLAYING";
  Color sc = g.over() ? pal::coral : paused ? pal::gold : pal::cyan;
  c.fillRoundRect(px, 214, pw, 46, 14, mix(rgb(0x0C1C3C), sc, 0.18f));
  c.strokeRoundRect(px, 214, pw, 46, 14, 3, sc);
  if (!g.over()) pauseIcon(c, px + 22, 237, 18, lighten(sc, 0.3f));
  c.text(fit(st, pw - 46, kFontPlay, kFontSmall), g.over() ? px + pw / 2 : px + 42, 244, st, lighten(sc, 0.3f),
         g.over() ? Align::Center : Align::Left);
  hint(c, px + 4, 286, 'A', paused || g.over() ? "Play" : "Pause");
  hint(c, px + 4, 310, 'B', "Menu");

  if (g.over() || paused) {
    dimArea(c, x0 - 12, y0 - 12, fw + 24, fh + 24, 16);
    char sc2[24];
    snprintf(sc2, sizeof(sc2), "Score %d   Best %d", g.score(), g.best);
    if (g.over())
      resultCard(c, x0 + fw / 2, y0 + fh / 2, g.won() ? "You filled it!" : "Game over", g.won() ? pal::gold : pal::coral,
                 sc2, "Again", "Menu");
    else
      resultCard(c, x0 + fw / 2, y0 + fh / 2, "Paused", pal::gold, sc2, "Resume", "Menu");
  }
}

// ==================================================================== ping pong
void drawPong(Canvas& c, const games::Pong& g, const PlayerInfo& who) {
  using games::Pong;
  background(c);
  const char* n1 = who.name1;
  const char* n2 = g.vsBmo() ? "BMO" : who.name2;
  c.text(kFontPlayMid, 18, 36, "Ping Pong", pal::text);
  char sc[8];
  float cx = 300;
  c.text(kFontPlay, cx - 54, 34, n1, pal::sky, Align::Right);
  snprintf(sc, sizeof(sc), "%d", g.score(0));
  c.text(kFontPlayBig, cx - 16, 38, sc, pal::text, Align::Right);
  c.text(kFontPlayMid, cx, 34, ":", pal::faint, Align::Center);
  snprintf(sc, sizeof(sc), "%d", g.score(1));
  c.text(kFontPlayBig, cx + 16, 38, sc, pal::text);
  c.text(kFontPlay, cx + 54, 34, n2, pal::coral);
  if (g.vsBmo()) pill(c, kW - 82, 14, levelName(who.level), rgb(0x16335F), pal::dim);

  c.shadow(6, Pong::kTop - 4, kW - 12, Pong::kBottom - Pong::kTop + 8, 14, 12, pal::neon, 80);
  c.gradientRoundRect(6, Pong::kTop - 4, kW - 12, Pong::kBottom - Pong::kTop + 8, 14, rgb(0x0B2350), rgb(0x081838));
  c.strokeRoundRect(6, Pong::kTop - 4, kW - 12, Pong::kBottom - Pong::kTop + 8, 14, 2.5f, pal::neon, 220);
  for (float y = Pong::kTop + 8; y < Pong::kBottom - 8; y += 20) c.fillRoundRect(kW / 2 - 2, y, 4, 11, 2, rgb(0x3A5F9A));
  c.strokeCircle(kW / 2, (Pong::kTop + Pong::kBottom) / 2, 34, 2, rgb(0x274A80));

  const Color col[2] = {pal::sky, pal::coral};
  for (int i = 0; i < 2; i++) {
    float x = i == 0 ? Pong::kPaddleX : kW - Pong::kPaddleX - Pong::kPaddleW;
    float y = g.paddleY(i) - Pong::kPaddleH / 2;
    bool flash = g.hitFlashMs(i) > 0;
    c.glow(x + Pong::kPaddleW / 2, g.paddleY(i), flash ? 64 : 46, col[i], flash ? 160 : 100);
    c.gradientRoundRect(x, y, Pong::kPaddleW, Pong::kPaddleH, 6, lighten(col[i], flash ? 0.5f : 0.25f), darken(col[i], 0.1f));
  }
  float bx = g.ballX(), by = g.ballY();
  if (!g.waiting())
    for (int k = 4; k >= 1; k--)
      c.fillCircle(bx - g.ballVX() * 0.012f * k, by - g.ballVY() * 0.012f * k, Pong::kBall * (1 - k * 0.15f),
                   rgb(0xBFE9FF), (uint8_t)(110 - k * 22));
  c.glow(bx, by, 30, rgb(0xFFFFFF), 120);
  c.fillCircle(bx, by, Pong::kBall, rgb(0xFFFFFF));
  if (g.over()) {
    dimArea(c, 6, Pong::kTop - 4, kW - 12, Pong::kBottom - Pong::kTop + 8);
    int w = g.winner();
    const char* big = g.vsBmo() ? (w == 0 ? "You win!" : "BMO wins!") : (w == 0 ? "Player 1 wins!" : "Player 2 wins!");
    char line[24];
    snprintf(line, sizeof(line), "%d : %d", g.score(0), g.score(1));
    resultCard(c, kW / 2, (Pong::kTop + Pong::kBottom) / 2, big, w == 0 ? pal::sky : pal::coral, line, "Again", "Menu");
  } else if (g.waiting()) {
    c.text(kFontPlay, kW / 2, Pong::kBottom - 22, "Get ready...", pal::dim, Align::Center);
    float hw = 27 + Canvas::textWidth(kFontSmall, "Serve");
    hint(c, kW / 2 - hw / 2, Pong::kTop + 30, 'A', "Serve");
  }
}

// ==================================================================== four in a row
void drawFour(Canvas& c, const games::Four& g, const PlayerInfo& who, int overChoice) {
  using games::Four;
  background(c);
  topBar(c, "4 in a Row", pal::red);
  const float cell = 36, bx = 20, by = 80, bw = Four::kCols * cell + 12, bh = Four::kRows * cell + 12;
  // the disc about to drop, above the chosen column
  if (!g.over()) {
    float px = bx + 6 + g.cursor * cell + cell / 2;
    disc(c, px, 60, 14, g.turn() == Four::Yellow, 235);
    c.fillTriangle(px - 6, by - 7, px + 6, by - 7, px, by - 1, pal::text);
  }
  c.shadow(bx, by, bw, bh, 14, 14, rgb(0x1A4FC0), 120);
  c.gradientRoundRect(bx, by, bw, bh, 14, rgb(0x2E74F0), rgb(0x1A4FC0));
  c.strokeRoundRect(bx, by, bw, bh, 14, 2, rgb(0x7FB0FF), 200);
  for (int col = 0; col < Four::kCols; col++) {
    if (!g.over() && col == g.cursor) c.fillRoundRect(bx + 6 + col * cell, by + 4, cell, bh - 8, 10, rgb(0xFFFFFF), 30);
    for (int row = 0; row < Four::kRows; row++) {
      float x = bx + 6 + col * cell + cell / 2, y = by + 6 + (Four::kRows - 1 - row) * cell + cell / 2;
      Four::Disc d = g.at(col, row);
      if (d == Four::None) {
        c.fillCircle(x, y, 14, rgb(0x071733));
        c.strokeCircle(x, y, 14, 2, rgb(0x123A8A), 200);
      } else {
        disc(c, x, y, 14.5f, d == Four::Yellow);
      }
    }
  }
  if (g.winner() != Four::None) {
    const int8_t* wc = g.winCols();
    const int8_t* wr = g.winRows();
    float x0 = bx + 6 + wc[0] * cell + cell / 2, y0 = by + 6 + (Four::kRows - 1 - wr[0]) * cell + cell / 2;
    float x1 = bx + 6 + wc[3] * cell + cell / 2, y1 = by + 6 + (Four::kRows - 1 - wr[3]) * cell + cell / 2;
    c.line(x0, y0, x1, y1, 36, rgb(0xFFFFFF), 60);
    for (int k = 0; k < 4; k++) {
      float x = bx + 6 + wc[k] * cell + cell / 2, y = by + 6 + (Four::kRows - 1 - wr[k]) * cell + cell / 2;
      c.glow(x, y, 26, rgb(0xFFFFFF), 90);
      disc(c, x, y, 14.5f, g.winner() == Four::Yellow);
      c.strokeCircle(x, y, 16, 2.5f, rgb(0xFFFFFF));
    }
  }

  // side panel
  const float px = 296, pw = 174;
  const char* n1 = who.vsBmo ? "YOU" : "YELLOW";
  const char* n2 = who.vsBmo ? "BMO" : "RED";
  if (g.over()) {
    char msg[20];
    if (g.draw()) snprintf(msg, sizeof(msg), "DRAW!");
    else snprintf(msg, sizeof(msg), "%s WIN%s", g.winner() == Four::Yellow ? n1 : n2,
                  (g.winner() == Four::Yellow && who.vsBmo) ? "!" : "S!");
    Color bc = g.draw() ? pal::dim : pal::yellow;
    c.shadow(px, 50, pw, 50, 16, 14, bc, 120);
    c.gradientRoundRect(px, 50, pw, 50, 16, lighten(bc, 0.25f), darken(bc, 0.08f));
    c.strokeRoundRect(px, 50, pw, 50, 16, 2, rgb(0xFFF3C4));
    if (!g.draw()) trophy(c, px + 24, 75, 28);
    c.text(fit(msg, pw - 52, kFontPlayMid, kFontPlay), px + (g.draw() ? pw / 2 : 44), 84, msg, pal::ink,
           g.draw() ? Align::Center : Align::Left);
  } else {
    bool yellowTurn = g.turn() == Four::Yellow;
    const char* t = who.vsBmo ? (yellowTurn ? "YOUR TURN" : (who.bmoThinking ? "BMO THINKS" : "BMO'S TURN"))
                               : (yellowTurn ? "YELLOW'S TURN" : "RED'S TURN");
    statusBanner(c, px, 50, pw, 50, t, yellowTurn ? pal::yellow : pal::red, true);
    disc(c, px + 28, 75, 13, yellowTurn);
  }
  scoreRow(c, px, 110, pw, [&](float x, float y) { disc(c, x, y, 11, true); }, n1, g.winsYellow, pal::yellow);
  scoreRow(c, px, 152, pw, [&](float x, float y) { disc(c, x, y, 11, false); }, n2, g.winsRed, pal::red);
  if (g.over()) {
    button(c, px, 200, pw, 40, "Play again", pal::neon, overChoice == 0, overChoice == 0);
    c.strokeCircle(px + 24, 220, 8, 3, overChoice == 0 ? pal::ink : pal::text);
    c.fillTriangle(px + 28, 208, px + 36, 213, px + 28, 218, overChoice == 0 ? pal::ink : pal::text);
    button(c, px, 248, pw, 40, "Main menu", pal::neon, overChoice == 1, overChoice == 1);
    Color hc = overChoice == 1 ? pal::ink : pal::text;  // a little house
    c.fillTriangle(px + 14, 268, px + 24, 258, px + 34, 268, hc);
    c.fillRect(px + 17, 267, 14, 10, hc);
  } else {
    char d[24];
    snprintf(d, sizeof(d), "Draws  %d", g.draws);
    c.text(kFontSmall, px + 8, 212, d, pal::dim);
    hint(c, px + 4, 246, 'D', "Choose column");
    float hx = hint(c, px + 4, 274, 'A', "Drop");
    hint(c, hx, 274, 'B', "Menu");
  }
}

// ==================================================================== memory match
namespace {
const Color kFaceColor[6] = {rgb(0x1FB5A8), rgb(0xF29A2E), rgb(0xF06292), rgb(0x3D7BFF), rgb(0x7CCB4E), rgb(0x9B6BFF)};

void memoryPicture(Canvas& c, int face, float cx, float cy) {
  switch (face) {
    case 0:  // gamepad
      gamepadIcon(c, cx, cy, 52, rgb(0xEAF2FF), rgb(0x22304A));
      break;
    case 1: {  // pizza slice
      c.fillTriangle(cx - 20, cy - 16, cx + 22, cy - 6, cx - 10, cy + 22, rgb(0xFFD54F));
      c.line(cx - 20, cy - 16, cx + 22, cy - 6, 7, rgb(0xC8792B));
      c.fillCircle(cx - 6, cy - 4, 4, rgb(0xE53935));
      c.fillCircle(cx + 6, cy - 2, 3.5f, rgb(0xE53935));
      c.fillCircle(cx - 8, cy + 8, 3.5f, rgb(0xE53935));
      break;
    }
    case 2:  // heart
      c.glow(cx, cy, 30, rgb(0xFFFFFF), 60);
      c.fillCircle(cx - 9, cy - 5, 11, rgb(0xFFFFFF));
      c.fillCircle(cx + 9, cy - 5, 11, rgb(0xFFFFFF));
      c.fillTriangle(cx - 19.5f, cy - 1, cx + 19.5f, cy - 1, cx, cy + 20, rgb(0xFFFFFF));
      c.fillCircle(cx - 9, cy - 5, 8, rgb(0xFF3D6E));
      c.fillCircle(cx + 9, cy - 5, 8, rgb(0xFF3D6E));
      c.fillTriangle(cx - 16.5f, cy - 2, cx + 16.5f, cy - 2, cx, cy + 15, rgb(0xFF3D6E));
      break;
    case 3: {  // star
      float ro = 22, ri = 9;
      for (int i = 0; i < 5; i++) {
        float a = -1.5708f + i * 1.2566f, a1 = a + 0.6283f, a0 = a - 0.6283f;
        c.fillTriangle(cx + ro * cosf(a), cy + ro * sinf(a), cx + ri * cosf(a1), cy + ri * sinf(a1), cx + ri * cosf(a0),
                       cy + ri * sinf(a0), rgb(0xFFD23F));
      }
      c.fillCircle(cx, cy, ri + 0.5f, rgb(0xFFD23F));
      break;
    }
    case 4:  // apple
      c.gradientCircle(cx, cy + 3, 17, rgb(0xFF7A7A), rgb(0xD32F2F));
      c.fillCircle(cx - 6, cy - 3, 4, rgb(0xFFFFFF), 150);
      c.line(cx, cy - 13, cx + 2, cy - 20, 3, rgb(0x6D4C41));
      c.fillCircle(cx + 8, cy - 17, 5, rgb(0x66BB6A));
      break;
    default: {  // ice cream
      c.fillTriangle(cx - 12, cy - 2, cx + 12, cy - 2, cx, cy + 24, rgb(0xE0A458));
      c.fillCircle(cx - 6, cy - 8, 9, rgb(0xFFB3D1));
      c.fillCircle(cx + 6, cy - 8, 9, rgb(0xFFF1C1));
      c.fillCircle(cx, cy - 16, 9, rgb(0x9EE6FF));
      c.fillCircle(cx + 3, cy - 26, 3, rgb(0xE53935));
      break;
    }
  }
}
}  // namespace

void drawMemory(Canvas& c, const games::Memory& g) {
  using games::Memory;
  background(c);
  bmoFace(c, 12, 10, 34, 26, true);
  c.text(kFontPlayMid, 56, 32, "Memory Match", pal::text);
  c.fillRoundRect(58, 38, 150, 3, 1.5f, pal::yellow);
  // status pills: time, moves, pairs
  uint32_t s = g.elapsedMs() / 1000;
  float x = 220;
  char texts[3][16];
  snprintf(texts[0], sizeof(texts[0]), "%u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
  snprintf(texts[1], sizeof(texts[1]), "%d", g.moves());
  snprintf(texts[2], sizeof(texts[2]), "%d/%d", g.pairs(), Memory::kPairs);
  for (int i = 0; i < 3; i++) {
    float w = 36 + Canvas::textWidth(kFontPlay, texts[i]) + 10;
    c.fillRoundRect(x, 10, w, 30, 15, rgb(0x0C1C3C));
    c.strokeRoundRect(x, 10, w, 30, 15, 2, pal::cyan, 220);
    if (i == 0) {
      clockIcon(c, x + 18, 25, 18, pal::cyan);
    } else if (i == 1) {  // moves: two arrows
      c.line(x + 10, 21, x + 24, 21, 2, pal::cyan);
      c.fillTriangle(x + 24, 17, x + 29, 21, x + 24, 25, pal::cyan);
      c.line(x + 13, 29, x + 27, 29, 2, pal::cyan);
      c.fillTriangle(x + 13, 25, x + 8, 29, x + 13, 33, pal::cyan);
    } else {  // pairs: two cards
      c.strokeRoundRect(x + 9, 15, 11, 15, 2, 1.8f, pal::cyan);
      c.strokeRoundRect(x + 15, 19, 11, 15, 2, 1.8f, pal::cyan);
    }
    c.text(kFontPlay, x + 34, 31, texts[i], pal::yellow);
    x += w + 8;
  }
  // cards
  const float cw = 100, ch = 70, gx = 10, gy = 8, x0 = (kW - (4 * cw + 3 * gx)) / 2, y0 = 54;
  panel(c, x0 - 10, y0 - 8, 4 * cw + 3 * gx + 20, 3 * ch + 2 * gy + 16, 18);
  for (int i = 0; i < Memory::kCards; i++) {
    float cx = x0 + (i % 4) * (cw + gx), cy = y0 + (i / 4) * (ch + gy);
    bool up = g.open(i);
    bool sel = i == g.cursor && !g.over();
    if (up) {
      Color col = kFaceColor[g.face(i)];
      Color rim = g.matched(i) ? rgb(0x7CFF8A) : lighten(col, 0.45f);
      if (g.justMatched(i)) c.shadow(cx, cy, cw, ch, 12, 10, rgb(0x7CFF8A), 150);
      c.gradientRoundRect(cx, cy, cw, ch, 12, lighten(col, 0.12f), darken(col, 0.18f));
      c.strokeRoundRect(cx, cy, cw, ch, 12, 3, rim);
      memoryPicture(c, g.face(i), cx + cw / 2, cy + ch / 2);
      if (g.matched(i)) checkBadge(c, cx + cw - 8, cy + 8, 10);
    } else {
      c.gradientRoundRect(cx, cy, cw, ch, 12, rgb(0x8466F2), rgb(0x5A3FD0));
      c.strokeRoundRect(cx, cy, cw, ch, 12, 2, rgb(0xA68CFF), 200);
      // BMO's face drawn as a light outline
      Color o = rgb(0xB9A6FF);
      c.strokeRoundRect(cx + cw / 2 - 22, cy + ch / 2 - 16, 44, 32, 8, 2.5f, o);
      c.fillRoundRect(cx + cw / 2 - 12, cy + ch / 2 - 7, 3.5f, 7, 1.5f, o);
      c.fillRoundRect(cx + cw / 2 + 8.5f, cy + ch / 2 - 7, 3.5f, 7, 1.5f, o);
      c.arc(cx + cw / 2, cy + ch / 2 + 1, 8, 2.5f, 0.5f, 2.64f, o);
    }
    if (sel) {
      c.shadow(cx - 2, cy - 2, cw + 4, ch + 4, 14, 8, rgb(0xFFFFFF), 120);
      c.strokeRoundRect(cx - 3, cy - 3, cw + 6, ch + 6, 14, 3, rgb(0xFFFFFF));
    }
  }
  if (g.players() == 2) {
    char sc[40];
    snprintf(sc, sizeof(sc), "P1 %d  -  P2 %d   (P%d to play)", g.score(0), g.score(1), g.player() + 1);
    c.text(kFontSmall, kW / 2, 282, sc, pal::dim, Align::Center);
  }
  if (g.over()) {
    dimArea(c, x0 - 10, y0 - 8, 4 * cw + 3 * gx + 20, 3 * ch + 2 * gy + 16, 18);
    char line[32];
    snprintf(line, sizeof(line), "%d moves in %u:%02u", g.moves(), (unsigned)(s / 60), (unsigned)(s % 60));
    resultCard(c, kW / 2, y0 + 1.5f * ch + gy, "All pairs found!", pal::green, line, "Again", "Menu");
  }
  const Hint h[] = {{'D', "Move"}, {'A', "Flip"}, {'B', "Back"}, {'M', "Restart"}};
  hintBar(c, h, 4);
}

}  // namespace ui
