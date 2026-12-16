#pragma once
// Three games against BMO with one controller: XO, 4 in a Row, Ping Pong (dark background).
// A frame sends only what changed (at 1 MHz every pixel costs ~24 us).
#include "BoardLogic.h"

enum : int { G_XO = 1, G_CONNECT4 = 3, G_PONG = 4 };
static const int GAME_COUNT = 3, kGames[GAME_COUNT] = {G_XO, G_CONNECT4, G_PONG};  // menu order
static const char* gameName(int g) { return g == G_XO ? "XO" : g == G_CONNECT4 ? "4 in a Row" : "Ping Pong"; }

static int game = -1, levelChoice = 1, cursor = 0, player = 1, winner = 0, scoreA = 0, scoreB = 0;
static bool paused = false, gameDirty = false, gameFull = false, pongServe = false;
static uint32_t gameTick = 0, moveAt = 0;
static uint8_t board[42] = {};
static int ballX, ballY, ballDX, ballDY, paddle[2];

static void finishGame(int w) {  // 1 you, 2 BMO, 3 draw
  if (!winner) winner = w;
  gameDirty = true;
}

static void resetGame(int g, int lvl) {
  game = g;
  levelChoice = lvl;
  cursor = winner = scoreA = scoreB = 0;
  player = 1;
  paused = pongServe = false;
  gameTick = moveAt = millis();
  memset(board, 0, sizeof(board));
  ballX = 240;
  ballY = 173;
  ballDX = 4;
  ballDY = 3;
  paddle[0] = paddle[1] = 173;
  gameFull = gameDirty = true;
}

static int dropRow(int col) {
  for (int y = 5; y >= 0; y--)
    if (!board[y * 7 + col]) return y * 7 + col;
  return -1;
}

static void place(int i, int p) {  // a move in XO or 4 in a Row, then the other player's turn
  board[i] = p;
  int w = game == G_XO ? lineWinner(board, 3, 3, 3) : lineWinner(board, 7, 6, 4);
  if (w) finishGame(w);
  else player = 3 - p;
}

static void gameMove(int dx, int dy, bool a) {  // a D-pad / stick direction, A
  if (game < 0 || paused) return;
  if (winner) {
    if (a) resetGame(game, levelChoice);
    return;
  }
  if (game == G_PONG || player == 2) return;  // Ping Pong uses the stick; player 2 is BMO
  int cols = game == G_XO ? 3 : 7, rows = game == G_XO ? 3 : 1;
  if (dx || dy) cursor = ((cursor / cols + dy + rows) % rows) * cols + (cursor % cols + dx + cols) % cols;
  if (a && game == G_XO && !board[cursor]) place(cursor, 1);
  if (a && game == G_CONNECT4 && dropRow(cursor) >= 0) place(dropRow(cursor), 1);
  gameDirty = true;
}

static void botMove() {  // BMO's turn in XO and 4 in a Row
  if (game < 0 || player != 2 || winner || paused || millis() - moveAt < 250) return;
  int best = -10000, choice = -1;
  if (game == G_XO) {
    for (int i = 0; i < 9; i++) {
      if (board[i]) continue;
      board[i] = 2;
      int s = levelChoice == 0 ? random(9) : -xoSearch(board, 1, levelChoice == 2 ? 9 : 2);
      board[i] = 0;
      if (s > best) best = s, choice = i;
    }
  } else if (game == G_CONNECT4) {
    for (int c = 0; c < 7; c++) {
      int i = dropRow(c);
      if (i < 0) continue;
      board[i] = 2;
      int s = lineWinner(board, 7, 6, 4) == 2 ? 1000 : 10 - abs(3 - c);
      for (int j = 0; s < 1000 && levelChoice > 0 && j < 7; j++) {  // block your winning drops
        int q = dropRow(j);
        if (q < 0) continue;
        board[q] = 1;
        if (lineWinner(board, 7, 6, 4) == 1) s -= 100;
        board[q] = 0;
      }
      board[i] = 0;
      if (s > best) best = s, choice = i;
    }
  } else {
    return;
  }
  if (choice >= 0) place(choice, 2);
  gameDirty = true;
}

static void realGame(const PadState& p, uint16_t pressed) {  // Ping Pong: left stick vs BMO
  if (game != G_PONG || winner || paused) return;
  if (pressed & PA) pongServe = true;
  if (!pongServe || millis() - gameTick < 90) return;
  gameTick = millis();
  paddle[0] = constrain(paddle[0] + p.y / 5000 * 3, 92, 265);
  paddle[1] = constrain(paddle[1] + constrain((ballY - paddle[1]) / 3, -5, 5) * 3, 92, 265);
  ballX += ballDX * 2;
  ballY += ballDY * 2;
  if (ballY < 66 || ballY > 291) {
    ballDY = -ballDY;
    ballY = constrain(ballY, 66, 291);
  }
  if (ballDX < 0 && ballX <= 28 && ballX >= 15 && abs(ballY - paddle[0]) < 35) ballDX = abs(ballDX);
  if (ballDX > 0 && ballX >= 452 && ballX <= 465 && abs(ballY - paddle[1]) < 35) ballDX = -abs(ballDX);
  if (ballX < 8 || ballX > 472) {
    (ballX < 8 ? scoreB : scoreA)++;
    if (scoreA >= 7 || scoreB >= 7) finishGame(scoreA >= 7 ? 1 : 2);
    ballX = 240;
    ballY = 175;
    ballDX = -ballDX;
    pongServe = false;
  }
  gameDirty = true;
}

// ---------------------------------------------------------------- drawing
struct GameView {  // what is on the screen now
  int cellCache[42];
  String header;
  TextSlot stat;
  int ballX = -100, ballY = -100, paddle[2] = {-100, -100}, cursorFrame = -1;
};
static GameView view;

static void xoFrame(int i, uint16_t color) {  // XO cursor: a 3-pixel frame around the square
  for (int k = 1; k <= 3; k++) G->drawRect(126 + i % 3 * 76 - k, 57 + i / 3 * 76 - k, 70 + 2 * k, 70 + 2 * k, color);
}

static void drawGame() {  // through G: the screen, or the off-screen copy for the repair
  if (!screenReady || game < 0 || !gameDirty) return;
  gameDirty = false;
  if (gameFull) {
    if (G == &tft) fillRows(BG);
    else G->fillScreen(BG);
    gameFull = false;
    view = GameView{};
    for (int& c : view.cellCache) c = -999;
    view.stat.place(8, 26, 2);
  }
  String stat = game == G_PONG ? String(scoreA) + " : " + String(scoreB) + (!pongServe ? "  A: serve" : "") : "Turn: P" + String(player);
  if (stat != view.header) {
    if (!view.header.length()) {
      label(8, 5, gameName(game), 2, MINT);
      label(348, 5, "B: menu", 2);
    }
    view.stat.set(stat, WHITE, BG);
    view.header = stat;
  }
  int* cache = view.cellCache;
  if (game == G_XO) {
    for (int i = 0; i < 9; i++) {
      if (cache[i] == board[i]) continue;
      cache[i] = board[i];
      int x = 126 + i % 3 * 76, y = 57 + i / 3 * 76;
      G->fillRoundRect(x, y, 70, 70, 8, SOFT);
      if (board[i]) label(x + 21, y + 15, board[i] == 1 ? "X" : "O", 4, board[i] == 1 ? YELLOW : MINT);
    }
    if (view.cursorFrame != cursor) {
      if (view.cursorFrame >= 0) xoFrame(view.cursorFrame, BG);
      xoFrame(view.cursorFrame = cursor, YELLOW);
    }
  }
  if (game == G_CONNECT4) {
    for (int i = 0; i < 42; i++) {
      int code = board[i] + (i % 7 == cursor && i < 7 ? 8 : 0);
      if (cache[i] == code) continue;
      cache[i] = code;
      int x = 100 + i % 7 * 40, y = 62 + i / 7 * 40;
      G->fillCircle(x + 20, y + 19, 17, board[i] == 1 ? YELLOW : board[i] == 2 ? RED : SOFT);
      if (i < 7) G->drawRect(x, y - 6, 40, 40, i % 7 == cursor ? WHITE : BG);
    }
  }
  if (game == G_PONG) {
    if (view.ballX >= 0) G->fillCircle(view.ballX, view.ballY, 6, BG);
    for (int i = 0; i < 2; i++) {
      int x = i ? 455 : 14;
      if (view.paddle[i] >= 0) G->fillRect(x, view.paddle[i] - 31, 11, 62, BG);
      G->fillRect(x, paddle[i] - 31, 11, 62, MINT);
      view.paddle[i] = paddle[i];
    }
    G->fillCircle(ballX, ballY, 6, YELLOW);
    view.ballX = ballX;
    view.ballY = ballY;
  }
  if (winner || paused) {
    G->fillRect(48, 137, 384, 48, INK);
    label(60, 150, winner ? (winner == 3 ? "Draw! A: replay" : "P" + String(winner) + " wins! A: replay") : "Paused - Menu to resume", 2, YELLOW);
  }
}

// The whole game drawn into the off-screen canvas (screen repair); the screen's record is kept.
static bool renderGameToCanvas() {
  if (game < 0 || gameFull || !canvasReady) return false;
  static GameView keep;
  keep = view;
  bool dirty = gameDirty;
  G = &canvas;
  gameFull = gameDirty = true;
  drawGame();
  G = &tft;
  view = keep;
  gameDirty = dirty;
  gameFull = false;
  return true;
}
