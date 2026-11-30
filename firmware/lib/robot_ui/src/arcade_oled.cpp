#include "arcade_oled.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace robot {

using games::GameId;

namespace {

const uint8_t* kSmall = u8g2_font_5x7_tr;
const uint8_t* kTiny = u8g2_font_4x6_tr;
const uint8_t* kBold = u8g2_font_helvB08_tr;

void text(u8g2_t* g, const uint8_t* f, int x, int y, const char* s) {
  u8g2_SetFont(g, f);
  u8g2_DrawStr(g, x, y, s);
}
void centred(u8g2_t* g, const uint8_t* f, int cx, int y, const char* s) {
  u8g2_SetFont(g, f);
  u8g2_DrawStr(g, cx - (int)u8g2_GetStrWidth(g, s) / 2, y, s);
}
int width(u8g2_t* g, const uint8_t* f, const char* s) {
  u8g2_SetFont(g, f);
  return u8g2_GetStrWidth(g, s);
}
// White box with dark text (selected items, title bars).
void inverted(u8g2_t* g, int x, int y, int w, int h, const char* s, const uint8_t* f, bool centre = true) {
  u8g2_DrawRBox(g, x, y, w, h, 2);
  u8g2_SetDrawColor(g, 0);
  u8g2_SetFont(g, f);
  int tw = u8g2_GetStrWidth(g, s);
  u8g2_DrawStr(g, centre ? x + (w - tw) / 2 : x + 3, y + h - 2, s);
  u8g2_SetDrawColor(g, 1);
}

// A message box in the middle of the screen (results).
void messageBox(u8g2_t* g, const char* big, const char* small) {
  u8g2_SetDrawColor(g, 0);
  u8g2_DrawBox(g, 14, 16, 100, 34);
  u8g2_SetDrawColor(g, 1);
  u8g2_DrawRFrame(g, 14, 16, 100, 34, 4);
  u8g2_DrawRFrame(g, 16, 18, 96, 30, 3);
  centred(g, kBold, 64, 31, big);
  if (small) centred(g, kTiny, 64, 43, small);
}

void bmoFace(u8g2_t* g, int x, int y) {  // 12 x 9
  u8g2_DrawRFrame(g, x, y, 12, 9, 2);
  u8g2_DrawPixel(g, x + 4, y + 3);
  u8g2_DrawPixel(g, x + 7, y + 3);
  u8g2_DrawLine(g, x + 4, y + 6, x + 7, y + 6);
}

// 16 x 16 game icons
void icon(u8g2_t* g, int id, int x, int y) {
  switch ((GameId)id) {
    case GameId::Chess:  // a king
      u8g2_DrawBox(g, x + 7, y, 2, 5);
      u8g2_DrawBox(g, x + 5, y + 2, 6, 1);
      u8g2_DrawRBox(g, x + 4, y + 5, 8, 6, 2);
      u8g2_DrawBox(g, x + 5, y + 11, 6, 2);
      u8g2_DrawBox(g, x + 3, y + 13, 10, 3);
      break;
    case GameId::Xo:
      u8g2_DrawLine(g, x, y, x + 7, y + 7), u8g2_DrawLine(g, x + 7, y, x, y + 7);
      u8g2_DrawLine(g, x + 1, y, x + 7, y + 6), u8g2_DrawLine(g, x + 6, y, x, y + 6);
      u8g2_DrawCircle(g, x + 12, y + 4, 3, U8G2_DRAW_ALL);
      u8g2_DrawCircle(g, x + 4, y + 12, 3, U8G2_DRAW_ALL);
      u8g2_DrawLine(g, x + 8, y + 8, x + 15, y + 15), u8g2_DrawLine(g, x + 15, y + 8, x + 8, y + 15);
      break;
    case GameId::Snake:
      u8g2_DrawBox(g, x, y + 11, 8, 3);
      u8g2_DrawBox(g, x + 5, y + 5, 3, 7);
      u8g2_DrawBox(g, x + 5, y + 5, 7, 3);
      u8g2_DrawBox(g, x + 10, y + 2, 5, 5);
      u8g2_DrawDisc(g, x + 13, y + 13, 2, U8G2_DRAW_ALL);
      break;
    case GameId::Four:
      u8g2_DrawFrame(g, x, y + 2, 16, 13);
      for (int r = 0; r < 2; r++)
        for (int c = 0; c < 3; c++)
          if ((r + c) & 1) u8g2_DrawDisc(g, x + 3 + c * 5, y + 6 + r * 5, 2, U8G2_DRAW_ALL);
          else u8g2_DrawCircle(g, x + 3 + c * 5, y + 6 + r * 5, 2, U8G2_DRAW_ALL);
      break;
    case GameId::Pong:
      u8g2_DrawBox(g, x, y + 2, 2, 7);
      u8g2_DrawBox(g, x + 14, y + 7, 2, 7);
      u8g2_DrawDisc(g, x + 8, y + 8, 2, U8G2_DRAW_ALL);
      for (int k = 0; k < 16; k += 4) u8g2_DrawPixel(g, x + 8, y + k);
      break;
    case GameId::Bricks:
      for (int r = 0; r < 2; r++)
        for (int c = 0; c < 3; c++) u8g2_DrawBox(g, x + c * 5 + (r ? 2 : 0), y + r * 4, 4, 3);
      u8g2_DrawDisc(g, x + 9, y + 10, 1, U8G2_DRAW_ALL);
      u8g2_DrawBox(g, x + 4, y + 14, 8, 2);
      break;
    case GameId::Simon:
      u8g2_DrawCircle(g, x + 8, y + 8, 7, U8G2_DRAW_ALL);
      u8g2_DrawLine(g, x + 1, y + 8, x + 15, y + 8);
      u8g2_DrawLine(g, x + 8, y + 1, x + 8, y + 15);
      u8g2_DrawDisc(g, x + 8, y + 8, 7, U8G2_DRAW_UPPER_LEFT);
      break;
    case GameId::Blocks:
      u8g2_DrawFrame(g, x + 5, y, 4, 4), u8g2_DrawFrame(g, x + 5, y + 4, 4, 4), u8g2_DrawFrame(g, x + 9, y + 4, 4, 4);
      u8g2_DrawBox(g, x, y + 12, 4, 4), u8g2_DrawBox(g, x + 4, y + 12, 4, 4), u8g2_DrawBox(g, x + 4, y + 8, 4, 4);
      u8g2_DrawBox(g, x + 12, y + 12, 4, 4);
      break;
    case GameId::Rps:  // a fist and a V
      u8g2_DrawRBox(g, x, y + 7, 7, 7, 2);
      u8g2_DrawLine(g, x + 10, y + 15, x + 9, y + 3), u8g2_DrawLine(g, x + 11, y + 15, x + 15, y + 4);
      u8g2_DrawRBox(g, x + 9, y + 11, 6, 5, 1);
      break;
    case GameId::Reaction:  // stopwatch
      u8g2_DrawCircle(g, x + 8, y + 9, 6, U8G2_DRAW_ALL);
      u8g2_DrawBox(g, x + 6, y, 4, 2);
      u8g2_DrawLine(g, x + 8, y + 9, x + 8, y + 5);
      u8g2_DrawLine(g, x + 8, y + 9, x + 11, y + 9);
      break;
    case GameId::Memory:
      u8g2_DrawRFrame(g, x, y + 2, 8, 12, 1);
      u8g2_DrawRBox(g, x + 8, y, 8, 12, 1);
      u8g2_SetDrawColor(g, 0);
      u8g2_DrawPixel(g, x + 10, y + 5), u8g2_DrawPixel(g, x + 13, y + 5);
      u8g2_DrawLine(g, x + 10, y + 8, x + 13, y + 8);
      u8g2_SetDrawColor(g, 1);
      break;
    case GameId::Checkers:
      for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
          if ((r + c) & 1) u8g2_DrawBox(g, x + c * 4, y + r * 4, 4, 4);
      u8g2_SetDrawColor(g, 0);
      u8g2_DrawDisc(g, x + 6, y + 6, 2, U8G2_DRAW_ALL);
      u8g2_SetDrawColor(g, 1);
      u8g2_DrawCircle(g, x + 6, y + 6, 2, U8G2_DRAW_ALL);
      break;
    case GameId::Tanks:
      u8g2_DrawRBox(g, x, y + 10, 7, 4, 1), u8g2_DrawBox(g, x + 2, y + 7, 3, 3), u8g2_DrawLine(g, x + 4, y + 8, x + 7, y + 6);
      u8g2_DrawRBox(g, x + 9, y + 10, 7, 4, 1), u8g2_DrawBox(g, x + 11, y + 7, 3, 3), u8g2_DrawLine(g, x + 11, y + 8, x + 8, y + 6);
      u8g2_DrawPixel(g, x + 8, y + 2), u8g2_DrawPixel(g, x + 7, y + 3), u8g2_DrawPixel(g, x + 9, y + 3);
      break;
    case GameId::SnakeDuel:
      u8g2_DrawBox(g, x, y + 12, 6, 3), u8g2_DrawBox(g, x + 3, y + 4, 3, 9), u8g2_DrawBox(g, x + 2, y + 2, 5, 4);
      u8g2_DrawFrame(g, x + 10, y + 12, 6, 3), u8g2_DrawFrame(g, x + 10, y + 4, 3, 9), u8g2_DrawFrame(g, x + 9, y + 2, 5, 4);
      u8g2_DrawDisc(g, x + 8, y + 9, 1, U8G2_DRAW_ALL);
      break;
    default: break;
  }
}

// ---------------------------------------------------------------- menu, setup, pause, stats
void menu(u8g2_t* g, const games::Arcade& a) {
  inverted(g, 0, 0, 128, 10, "", kSmall);
  u8g2_SetDrawColor(g, 0);
  text(g, kSmall, 3, 8, "BMO MINI GAMES");
  text(g, kSmall, 106, 8, a.page() == 0 ? "1/2" : "2/2");
  u8g2_SetDrawColor(g, 1);
  bool p1 = a.page() == 0;
  int cols = p1 ? 4 : 3, base = p1 ? 0 : games::kPage1, n = p1 ? games::kPage1 : games::kGames - games::kPage1;
  int cw = 128 / cols, ch = 22;
  for (int i = 0; i < n; i++) {
    int x = (i % cols) * cw, y = 12 + (i / cols) * ch;
    int id = base + i;
    bool sel = id == a.selected();
    int bob = sel ? (int)lroundf(sinf(a.viewMs() * 0.008f) * 1.2f) : 0;  // the chosen game bobs gently
    if (sel) {
      u8g2_DrawRBox(g, x + 1, y, cw - 2, ch - 1, 3);
      u8g2_SetDrawColor(g, 0);
    } else if (games::gameInfo((GameId)id).ready) {
      u8g2_DrawRFrame(g, x + 1, y, cw - 2, ch - 1, 3);
    }
    icon(g, id, x + (cw - 16) / 2, y + 2 + bob);
    u8g2_SetDrawColor(g, 1);
    if (!games::gameInfo((GameId)id).ready && !sel)
      for (int k = 0; k < cw - 4; k += 2) u8g2_DrawPixel(g, x + 2 + k, y + ch - 2);  // "soon": dotted line
  }
  const games::GameInfo& info = games::gameInfo((GameId)a.selected());
  char line[40];
  snprintf(line, sizeof(line), info.ready ? "%s" : "%s (soon)", info.title);
  centred(g, width(g, kSmall, line) > 126 ? kTiny : kSmall, 64, 63, line);
}

void setup(u8g2_t* g, const games::Arcade& a) {
  const games::GameInfo& info = games::gameInfo(a.current());
  icon(g, (int)a.current(), 2, 0);
  text(g, width(g, kBold, info.title) > 104 ? kSmall : kBold, 22, 11, info.title);
  u8g2_DrawHLine(g, 0, 17, 128);
  const char* first = info.vsBmo ? "Play vs BMO" : (info.twoPlay ? "Play solo" : "Play");
  int y = 21;
  const char* rows[3] = {first, "Play with friend", nullptr};
  char lv[24];
  snprintf(lv, sizeof(lv), "BMO level: < %s >",
           a.level() == games::Difficulty::Easy ? "Easy" : a.level() == games::Difficulty::Medium ? "Medium" : "Hard");
  rows[2] = lv;
  for (int i = 0; i < 3; i++) {
    if (i == 1 && !info.twoPlay) continue;
    if (i == 2 && !info.vsBmo) continue;
    if (a.setupChoice() == i) inverted(g, 2, y, 124, 11, rows[i], kSmall, false);
    else text(g, kSmall, 5, y + 9, rows[i]);
    y += 12;
  }
  text(g, kTiny, 0, 63, "A start   B back");
}

void pauseMenu(u8g2_t* g, int choice) {
  u8g2_SetDrawColor(g, 0);
  u8g2_DrawBox(g, 24, 6, 80, 52);
  u8g2_SetDrawColor(g, 1);
  u8g2_DrawRFrame(g, 24, 6, 80, 52, 4);
  centred(g, kBold, 64, 18, "Paused");
  const char* opts[3] = {"Resume", "Restart", "Main menu"};
  for (int i = 0; i < 3; i++) {
    if (i == choice) inverted(g, 28, 21 + i * 12, 72, 11, opts[i], kSmall);
    else centred(g, kSmall, 64, 30 + i * 12, opts[i]);
  }
}

void stats(u8g2_t* g, const games::Arcade& a) {
  inverted(g, 0, 0, 128, 9, "STATS  played/won", kTiny);
  for (int i = 0; i < games::kGames; i++) {
    int x = (i / 7) * 64, y = 15 + (i % 7) * 7;
    const games::GameStats& s = a.stats((GameId)i);
    char name[12], n[12];
    snprintf(name, sizeof(name), "%.9s", games::gameInfo((GameId)i).title);
    snprintf(n, sizeof(n), "%u/%u", (unsigned)s.played, (unsigned)s.won);
    text(g, kTiny, x + 1, y, name);
    text(g, kTiny, x + 63 - width(g, kTiny, n), y, n);
  }
}

// ---------------------------------------------------------------- games
void sideTitle(u8g2_t* g, const char* t) { text(g, kSmall, 66, 8, t); }

void xo(u8g2_t* g, const games::Arcade& a) {
  const games::Xo& b = a.xo();
  const int cs = 20, x0 = 2, y0 = 2;
  u8g2_DrawVLine(g, x0 + cs, y0, cs * 3), u8g2_DrawVLine(g, x0 + 2 * cs, y0, cs * 3);
  u8g2_DrawHLine(g, x0, y0 + cs, cs * 3), u8g2_DrawHLine(g, x0, y0 + 2 * cs, cs * 3);
  for (int i = 0; i < 9; i++) {
    int cx = x0 + (i % 3) * cs + cs / 2, cy = y0 + (i / 3) * cs + cs / 2;
    if (b.at(i) == games::Mark::X) {
      u8g2_DrawLine(g, cx - 5, cy - 5, cx + 5, cy + 5), u8g2_DrawLine(g, cx + 5, cy - 5, cx - 5, cy + 5);
      u8g2_DrawLine(g, cx - 4, cy - 5, cx + 5, cy + 4), u8g2_DrawLine(g, cx + 4, cy - 5, cx - 5, cy + 4);
    } else if (b.at(i) == games::Mark::O) {
      u8g2_DrawCircle(g, cx, cy, 6, U8G2_DRAW_ALL), u8g2_DrawCircle(g, cx, cy, 5, U8G2_DRAW_ALL);
    }
    if (!b.over() && i == b.cursor()) u8g2_DrawRFrame(g, cx - 9, cy - 9, 19, 19, 3);
  }
  if (b.winner() != games::Mark::None) {
    const int8_t* l = b.winLine();
    u8g2_DrawLine(g, x0 + (l[0] % 3) * cs + cs / 2, y0 + (l[0] / 3) * cs + cs / 2, x0 + (l[2] % 3) * cs + cs / 2,
                  y0 + (l[2] / 3) * cs + cs / 2);
  }
  bool bmo = a.vsBmo();
  sideTitle(g, "TIC-TAC-TOE");
  char s[24];
  snprintf(s, sizeof(s), "X %-6s %d", bmo ? "You" : "P1", b.scoreX);
  text(g, kSmall, 66, 20, s);
  snprintf(s, sizeof(s), "O %-6s %d", bmo ? "BMO" : "P2", b.scoreO);
  text(g, kSmall, 66, 30, s);
  snprintf(s, sizeof(s), "Ties %d", b.draws);
  text(g, kTiny, 66, 39, s);
  const char* st = b.winner() == games::Mark::X ? (bmo ? "You win!" : "X wins!")
                   : b.winner() == games::Mark::O ? (bmo ? "BMO wins!" : "O wins!")
                   : b.draw() ? "Draw!"
                   : (bmo && b.turn() == games::Mark::O) ? (a.frame() / 8 % 2 ? "BMO..." : "BMO.. ")
                   : (bmo ? "Your turn" : (b.turn() == games::Mark::X ? "X to play" : "O to play"));
  inverted(g, 64, 44, 64, 11, st, kSmall);
  text(g, kTiny, 66, 63, b.over() ? "A again" : "A place");
}

// 6 x 7 chess pieces (one bit per pixel, MSB left): K Q R B N P
const uint8_t kPieceBits[6][7] = {
    {0x30, 0x78, 0x30, 0x78, 0x78, 0x30, 0xFC},  // king
    {0xA8, 0xFC, 0x78, 0x78, 0x30, 0x78, 0xFC},  // queen
    {0xA8, 0xFC, 0x78, 0x78, 0x78, 0x78, 0xFC},  // rook
    {0x30, 0x68, 0x58, 0x78, 0x30, 0x78, 0xFC},  // bishop
    {0x70, 0xF8, 0xD8, 0x38, 0x78, 0x78, 0xFC},  // knight
    {0x00, 0x30, 0x78, 0x30, 0x30, 0x78, 0xFC},  // pawn
};

void chessPiece(u8g2_t* g, int8_t p, int x, int y) {
  static const int map[7] = {5, 5, 4, 3, 2, 1, 0};
  const uint8_t* bits = kPieceBits[map[p < 0 ? -p : p]];
  // a 1-pixel clear outline around the piece's shape, so it reads on a dotted (dark) square
  u8g2_SetDrawColor(g, 0);
  for (int r = 0; r < 7; r++)
    for (int c = 0; c < 6; c++)
      if (bits[r] & (0x80 >> c)) u8g2_DrawBox(g, x + c, y + r, 3, 3);
  u8g2_SetDrawColor(g, 1);
  for (int r = 0; r < 7; r++)
    for (int c = 0; c < 6; c++) {
      if (!(bits[r] & (0x80 >> c))) continue;
      bool edge = r == 0 || r == 6 || c == 0 || c == 5 || !(bits[r - 1] & (0x80 >> c)) || !(bits[r + 1] & (0x80 >> c)) ||
                  !(bits[r] & (0x80 >> (c - 1))) || !(bits[r] & (0x80 >> (c + 1)));
      if (p < 0 || edge) u8g2_DrawPixel(g, x + 1 + c, y + 1 + r);  // black filled, white outlined
    }
}

void chess(u8g2_t* g, const games::Arcade& a) {
  using namespace games::chess;
  const ChessGame& cg = a.chess();
  const Position& p = cg.pos();
  const games::ChessCursor& u = a.chessCursor();
  for (int r = 0; r < 8; r++)
    for (int f = 0; f < 8; f++) {
      int x = f * 8, y = (7 - r) * 8;
      if (!((f + r) & 1))  // dark squares: a light dot pattern
        for (int yy = 0; yy < 8; yy += 2)
          for (int xx = (yy / 2) & 1; xx < 8; xx += 2) u8g2_DrawPixel(g, x + xx, y + yy);
      int8_t pc = p.at(squareOf(f, r));
      if (pc) chessPiece(g, pc, x, y);
    }
  auto frameSq = [&](int q, bool thick) {
    int x = fileOf(q) * 8, y = (7 - rankOf(q)) * 8;
    u8g2_DrawFrame(g, x, y, 8, 8);
    if (thick) u8g2_DrawFrame(g, x + 1, y + 1, 6, 6);
  };
  if (u.selected >= 0) frameSq(u.selected, true);
  if (!cg.over() && (a.frame() / 10) % 3 != 0) frameSq(u.cursor, false);  // blinking cursor
  sideTitle(g, "CHESS");
  const char* who = p.side() == White ? (a.vsBmo() ? "You (white)" : "White") : (a.vsBmo() ? "BMO (black)" : "Black");
  text(g, kTiny, 66, 17, who);
  if (cg.moveCount()) {
    char last[16];
    snprintf(last, sizeof(last), "Last: %s", cg.san(cg.moveCount() - 1));
    text(g, kTiny, 66, 25, last);
  }
  if (u.promoting) {
    const char* names[4] = {"Queen", "Rook", "Bishop", "Knight"};
    char s[16];
    snprintf(s, sizeof(s), "< %s >", names[u.promoChoice]);
    text(g, kTiny, 66, 35, "Promote:");
    inverted(g, 65, 37, 62, 10, s, kTiny);
  } else if (cg.over()) {
    Result r = cg.result();
    bool whiteWon = r == Result::WhiteMates || r == Result::BlackResigned || r == Result::BlackTimeout;
    inverted(g, 65, 36, 62, 11, isDraw(r) ? "Draw" : (a.vsBmo() ? (whiteWon ? "You win!" : "BMO wins") : (whiteWon ? "White wins" : "Black wins")), kSmall);
  } else if (p.inCheck()) {
    inverted(g, 65, 36, 62, 11, "Check!", kSmall);
  } else if (a.bmoThinking()) {
    text(g, kSmall, 66, 45, a.frame() / 8 % 2 ? "BMO thinks" : "BMO thinks.");
  }
  text(g, kTiny, 66, 63, cg.over() ? "A new game" : (u.selected >= 0 ? "A drop B back" : "A pick"));
}

void snake(u8g2_t* g, const games::Arcade& a) {
  const games::Snake& s = a.snake();
  const int cs = 4, x0 = 2, y0 = 4;
  u8g2_DrawFrame(g, x0 - 2, y0 - 2, s.width() * cs + 4, s.height() * cs + 4);
  for (int i = 0; i < s.length(); i++) {
    games::Snake::Cell c = s.segment(i);
    if (i == 0) u8g2_DrawBox(g, x0 + c.x * cs - 1, y0 + c.y * cs - 1, cs + 2, cs + 2);
    else u8g2_DrawBox(g, x0 + c.x * cs, y0 + c.y * cs, cs - 1, cs - 1);
  }
  games::Snake::Cell f = s.food();
  if (a.frame() / 6 % 4) u8g2_DrawDisc(g, x0 + f.x * cs + 1, y0 + f.y * cs + 1, 2, U8G2_DRAW_ALL);  // apple blinks
  sideTitle(g, "SNAKE");
  char t[20];
  snprintf(t, sizeof(t), "Score %d", s.score());
  text(g, kSmall, 66, 22, t);
  snprintf(t, sizeof(t), "Best  %d", s.best);
  text(g, kSmall, 66, 32, t);
  snprintf(t, sizeof(t), "Speed x%d", 1 + (170 - (int)s.stepMs()) / 25);
  text(g, kTiny, 66, 41, t);
  if (s.over()) messageBox(g, s.won() ? "You filled it!" : "Game over", "A again  B menu");
  else if (a.snakePaused()) inverted(g, 65, 45, 62, 11, "PAUSED", kSmall);
  else text(g, kTiny, 66, 63, "A pause");
}

void pong(u8g2_t* g, const games::Arcade& a) {
  using games::Pong;
  const Pong& p = a.pong();
  auto X = [](float x) { return (int)lroundf(x * 128.0f / Pong::kW); };
  auto Y = [](float y) { return 10 + (int)lroundf((y - Pong::kTop) * 53.0f / (Pong::kBottom - Pong::kTop)); };
  char s[16];
  snprintf(s, sizeof(s), "%d : %d", p.score(0), p.score(1));
  centred(g, kSmall, 64, 7, s);
  text(g, kTiny, 0, 6, a.vsBmo() ? "You" : "P1");
  text(g, kTiny, 128 - width(g, kTiny, a.vsBmo() ? "BMO" : "P2"), 6, a.vsBmo() ? "BMO" : "P2");
  u8g2_DrawHLine(g, 0, 9, 128);
  u8g2_DrawHLine(g, 0, 63, 128);
  for (int y = 11; y < 63; y += 4) u8g2_DrawPixel(g, 64, y);
  for (int i = 0; i < 2; i++) {
    int px = i == 0 ? X(Pong::kPaddleX) : X(Pong::kW - Pong::kPaddleX - Pong::kPaddleW);
    int top = Y(p.paddleY(i) - Pong::kPaddleH / 2), bot = Y(p.paddleY(i) + Pong::kPaddleH / 2);
    u8g2_DrawBox(g, px, top, 3, bot - top);
  }
  u8g2_DrawDisc(g, X(p.ballX()), Y(p.ballY()), 2, U8G2_DRAW_ALL);
  if (p.over()) messageBox(g, p.winner() == 0 ? (a.vsBmo() ? "You win!" : "P1 wins!") : (a.vsBmo() ? "BMO wins!" : "P2 wins!"), "A again  B menu");
  else if (p.waiting()) centred(g, kTiny, 64, 58, "A serve");
}

void four(u8g2_t* g, const games::Arcade& a) {
  using games::Four;
  const Four& b = a.four();
  const int cs = 8, x0 = 2, y0 = 14;
  u8g2_DrawRFrame(g, x0 - 2, y0 - 2, Four::kCols * cs + 4, Four::kRows * cs + 4, 2);
  for (int c = 0; c < Four::kCols; c++)
    for (int r = 0; r < Four::kRows; r++) {
      int cx = x0 + c * cs + cs / 2, cy = y0 + (Four::kRows - 1 - r) * cs + cs / 2;
      Four::Disc d = b.at(c, r);
      if (d == Four::Yellow) u8g2_DrawDisc(g, cx, cy, 3, U8G2_DRAW_ALL);
      else if (d == Four::Red) u8g2_DrawCircle(g, cx, cy, 3, U8G2_DRAW_ALL), u8g2_DrawPixel(g, cx, cy);
      else u8g2_DrawPixel(g, cx, cy);
    }
  if (b.winner() != Four::None)
    u8g2_DrawLine(g, x0 + b.winCols()[0] * cs + cs / 2, y0 + (Four::kRows - 1 - b.winRows()[0]) * cs + cs / 2,
                  x0 + b.winCols()[3] * cs + cs / 2, y0 + (Four::kRows - 1 - b.winRows()[3]) * cs + cs / 2);
  if (!b.over()) {  // the disc waiting above the chosen column
    int cx = x0 + b.cursor * cs + cs / 2;
    if (b.turn() == Four::Yellow) u8g2_DrawDisc(g, cx, 6, 3, U8G2_DRAW_ALL);
    else u8g2_DrawCircle(g, cx, 6, 3, U8G2_DRAW_ALL);
  }
  bool bmo = a.vsBmo();
  sideTitle(g, "4 IN A ROW");
  char s[20];
  snprintf(s, sizeof(s), "%s %d", bmo ? "You (o)" : "P1 (o)", b.winsYellow);
  text(g, kTiny, 66, 20, s);
  u8g2_DrawDisc(g, 124, 17, 2, U8G2_DRAW_ALL);
  snprintf(s, sizeof(s), "%s %d", bmo ? "BMO" : "P2", b.winsRed);
  text(g, kTiny, 66, 28, s);
  u8g2_DrawCircle(g, 124, 25, 2, U8G2_DRAW_ALL);
  const char* st = b.winner() == Four::Yellow ? (bmo ? "You win!" : "P1 wins!")
                   : b.winner() == Four::Red ? (bmo ? "BMO wins" : "P2 wins!")
                   : b.draw() ? "Draw!"
                   : (bmo && b.turn() == Four::Red) ? "BMO..." : (b.turn() == Four::Yellow ? (bmo ? "Your turn" : "P1 turn") : "P2 turn");
  inverted(g, 64, 34, 64, 11, st, kSmall);
  if (b.over()) {
    text(g, kTiny, 66, 54, a.fourOverChoice() == 0 ? "> Play again" : "  Play again");
    text(g, kTiny, 66, 62, a.fourOverChoice() == 1 ? "> Main menu" : "  Main menu");
  } else {
    text(g, kTiny, 66, 62, "< > A drop");
  }
}

void memPicture(u8g2_t* g, int face, int cx, int cy) {
  switch (face) {
    case 0: u8g2_DrawRBox(g, cx - 6, cy - 3, 12, 6, 2); break;                            // gamepad
    case 1: u8g2_DrawTriangle(g, cx - 5, cy - 4, cx + 5, cy - 4, cx, cy + 5); break;   // pizza
    case 2:                                                                            // heart
      u8g2_DrawDisc(g, cx - 2, cy - 1, 2, U8G2_DRAW_ALL), u8g2_DrawDisc(g, cx + 2, cy - 1, 2, U8G2_DRAW_ALL);
      u8g2_DrawTriangle(g, cx - 4, cy, cx + 5, cy, cx, cy + 5);
      break;
    case 3:  // star
      u8g2_DrawTriangle(g, cx, cy - 5, cx - 4, cy + 4, cx + 4, cy + 4);
      u8g2_DrawTriangle(g, cx - 5, cy - 1, cx + 5, cy - 1, cx, cy + 3);
      break;
    case 4: u8g2_DrawDisc(g, cx, cy + 1, 4, U8G2_DRAW_ALL), u8g2_DrawLine(g, cx, cy - 3, cx + 2, cy - 5); break;  // apple
    default: u8g2_DrawTriangle(g, cx - 3, cy, cx + 3, cy, cx, cy + 5), u8g2_DrawDisc(g, cx, cy - 2, 3, U8G2_DRAW_ALL); break;
  }
}

void memory(u8g2_t* g, const games::Arcade& a) {
  using games::Memory;
  const Memory& m = a.memory();
  uint32_t s = m.elapsedMs() / 1000;
  char t[40];
  snprintf(t, sizeof(t), "%u:%02u  moves %d  %d/%d", (unsigned)(s / 60), (unsigned)(s % 60), m.moves(), m.pairs(), Memory::kPairs);
  text(g, kTiny, 1, 6, t);
  const int cw = 30, ch = 18, x0 = 3, y0 = 9;
  for (int i = 0; i < Memory::kCards; i++) {
    int x = x0 + (i % 4) * (cw + 1), y = y0 + (i / 4) * (ch + 1);
    if (m.open(i)) {
      u8g2_DrawRFrame(g, x, y, cw, ch, 2);
      memPicture(g, m.face(i), x + cw / 2, y + ch / 2);
      if (m.matched(i)) u8g2_DrawPixel(g, x + cw - 4, y + 3), u8g2_DrawLine(g, x + cw - 6, y + 3, x + cw - 4, y + 5),
                        u8g2_DrawLine(g, x + cw - 4, y + 5, x + cw - 2, y + 1);
    } else {
      u8g2_DrawRBox(g, x, y, cw, ch, 2);
      u8g2_SetDrawColor(g, 0);
      bmoFace(g, x + cw / 2 - 6, y + ch / 2 - 4);
      u8g2_SetDrawColor(g, 1);
    }
    if (i == m.cursor && !m.over() && (a.frame() / 8) % 3) {
      u8g2_SetDrawColor(g, 2);  // XOR frame: visible on open and closed cards
      u8g2_DrawFrame(g, x - 1, y - 1, cw + 2, ch + 2);
      u8g2_SetDrawColor(g, 1);
    }
  }
  if (m.over()) {
    char line[24];
    snprintf(line, sizeof(line), "%d moves  %u:%02u", m.moves(), (unsigned)(s / 60), (unsigned)(s % 60));
    messageBox(g, "All pairs!", line);
  }
}

}  // namespace

void drawArcadeOled(u8g2_t* g, const games::Arcade& a) {
  u8g2_ClearBuffer(g);
  u8g2_SetFontMode(g, 0);
  u8g2_SetDrawColor(g, 1);
  switch (a.view()) {
    case games::View::Menu: menu(g, a); break;
    case games::View::Setup: setup(g, a); break;
    case games::View::Stats: stats(g, a); break;
    case games::View::Play:
    case games::View::Pause:
      switch (a.current()) {
        case GameId::Xo: xo(g, a); break;
        case GameId::Chess: chess(g, a); break;
        case GameId::Snake: snake(g, a); break;
        case GameId::Pong: pong(g, a); break;
        case GameId::Four: four(g, a); break;
        case GameId::Memory: memory(g, a); break;
        default: break;
      }
      if (a.view() == games::View::Pause) pauseMenu(g, a.pauseChoice());
      break;
  }
}

}  // namespace robot
