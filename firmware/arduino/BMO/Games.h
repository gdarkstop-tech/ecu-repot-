#pragma once
// Three games, one player against BMO, one controller: XO, 4 in a Row, Ping Pong.
// (Chess, Snake, Memory and Tank Battle were removed in V19.6, as asked, to keep the code small.)
// The game numbers stay as they were (XO 1, 4 in a Row 3, Ping Pong 4), so the records already
// saved in flash ("bmo18stats") keep their meaning. Drawing uses the dark game background.
#include <Preferences.h>
#include "BoardLogic.h"

enum : int { G_XO = 1, G_CONNECT4 = 3, G_PONG = 4 };
static const int GAME_COUNT = 3;
static const int kGames[GAME_COUNT] = {G_XO, G_CONNECT4, G_PONG};  // menu order
static const char* gameName(int g) { return g == G_XO ? "XO" : g == G_CONNECT4 ? "4 in a Row" : "Ping Pong"; }

static int game = -1, levelChoice = 1, cursor = 0, player = 1, winner = 0;
static bool paused = false, gameDirty = false, gameFull = false, pongServe = false;
static uint32_t gameTick = 0, moveAt = 0;
static int scoreA = 0, scoreB = 0;
static int gameStats[7][3] = {};  // [game][P1 wins, P2/BMO wins, draws]: 7 rows, the saved layout
static uint8_t board[42] = {};
static int ballX, ballY, ballDX, ballDY, paddle[2];

static void loadStats() {
  Preferences p;
  if (p.begin("bmo18stats", true)) {
    p.getBytes("records", gameStats, sizeof(gameStats));
    p.end();
  }
}
static void saveStats() {
  Preferences p;
  if (p.begin("bmo18stats", false)) {
    p.putBytes("records", gameStats, sizeof(gameStats));
    p.end();
  }
}
static void finishGame(int w) {
  if (winner) return;
  winner = w;
  int idx = w == 3 ? 2 : w - 1;
  if (game >= 0 && idx >= 0 && idx < 3) {
    gameStats[game][idx]++;
    saveStats();
  }
  gameDirty = true;
}
static void resetGame(int g, int lvl) {
  game = g;
  levelChoice = lvl;
  cursor = 0;
  player = 1;
  winner = 0;
  paused = false;
  gameTick = moveAt = millis();
  scoreA = scoreB = 0;
  memset(board, 0, sizeof(board));
  ballX = 240;
  ballY = 173;
  pongServe = false;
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

// One controller press (D-pad / stick direction, A).
static void gameMove(int dx, int dy, bool a) {
  if (game < 0 || paused) return;
  if (winner) {
    if (a) resetGame(game, levelChoice);
    return;
  }
  if (game == G_PONG) return;
  if (player == 2) return;  // BMO's turn
  int cols = game == G_XO ? 3 : 7, rows = game == G_XO ? 3 : 1;
  if (dx || dy) {
    cursor = ((cursor / cols + dy + rows) % rows) * cols + (cursor % cols + dx + cols) % cols;
    gameDirty = true;
  }
  if (!a) return;
  if (game == G_XO && !board[cursor]) {
    board[cursor] = player;
    int w = lineWinner(board, 3, 3, 3);
    if (w) finishGame(w);
    else player = 3 - player;
  }
  if (game == G_CONNECT4) {
    int i = dropRow(cursor);
    if (i >= 0) {
      board[i] = player;
      int w = lineWinner(board, 7, 6, 4);
      if (w) finishGame(w);
      else player = 3 - player;
    }
  }
  gameDirty = true;
}

// BMO's turn in XO and 4 in a Row.
static void botMove() {
  if (game < 0 || player != 2 || winner || paused) return;
  if (millis() - moveAt < 250) return;
  if (game == G_XO) {
    int best = -100, iBest = -1;
    for (int i = 0; i < 9; i++)
      if (!board[i]) {
        board[i] = 2;
        int s = levelChoice == 0 ? random(9) : -xoSearch(board, 1, levelChoice == 2 ? 9 : 2);
        board[i] = 0;
        if (s > best) {
          best = s;
          iBest = i;
        }
      }
    if (iBest >= 0) {
      board[iBest] = 2;
      int w = lineWinner(board, 3, 3, 3);
      if (w) finishGame(w);
      else player = 1;
    }
    gameDirty = true;
  }
  if (game == G_CONNECT4) {
    int best = -10000, choice = -1;
    for (int c = 0; c < 7; c++) {
      int i = dropRow(c);
      if (i < 0) continue;
      board[i] = 2;
      int s = lineWinner(board, 7, 6, 4) == 2 ? 1000 : 10 - abs(3 - c);
      if (s < 1000 && levelChoice > 0)
        for (int j = 0; j < 7; j++) {
          int q = dropRow(j);
          if (q >= 0) {
            board[q] = 1;
            if (lineWinner(board, 7, 6, 4) == 1) s -= 100;
            board[q] = 0;
          }
        }
      board[i] = 0;
      if (s > best) {
        best = s;
        choice = i;
      }
    }
    if (choice >= 0) {
      board[choice] = 2;
      int w = lineWinner(board, 7, 6, 4);
      if (w) finishGame(w);
      else player = 1;
    }
    gameDirty = true;
  }
}

// Ping Pong runs on its own clock: the left stick moves your paddle, BMO plays the right one.
static void realGame(const PadState& p, uint16_t pressed) {
  if (game < 0 || winner || paused) return;
  uint32_t now = millis();
  if (game == G_PONG) {
    if (pressed & PA) pongServe = true;
    if (!pongServe || now - gameTick < 90) return;
    gameTick = now;
    int v = p.y / 5000, w = constrain((ballY - paddle[1]) / 3, -5, 5);
    paddle[0] = constrain(paddle[0] + v * 3, 92, 265);
    paddle[1] = constrain(paddle[1] + w * 3, 92, 265);
    ballX += ballDX * 2;
    ballY += ballDY * 2;
    if (ballY < 66 || ballY > 291) {
      ballDY = -ballDY;
      ballY = constrain(ballY, 66, 291);
    }
    if (ballDX < 0 && ballX <= 28 && ballX >= 15 && abs(ballY - paddle[0]) < 35) ballDX = abs(ballDX);
    if (ballDX > 0 && ballX >= 452 && ballX <= 465 && abs(ballY - paddle[1]) < 35) ballDX = -abs(ballDX);
    if (ballX < 8 || ballX > 472) {
      if (ballX < 8) scoreB++;
      else scoreA++;
      if (scoreA >= 7 || scoreB >= 7) finishGame(scoreA >= 7 ? 1 : 2);
      ballX = 240;
      ballY = 175;
      ballDX = -ballDX;
      pongServe = false;
    }
    gameDirty = true;
  }
}

// ---------------------------------------------------------------- drawing
// What is on the screen now, so a frame sends only what changed (1 MHz: ~24 us per pixel).
// XO shows the cursor as a yellow frame around the square (recolouring two whole squares took
// ~0.25 s per move). Ping Pong and 4 in a Row draw exactly as in V19.
struct GameView {
  int cellCache[42];
  String header;
  TextSlot stat;
  int ballX = -100, ballY = -100;
  int paddle[2] = {-100, -100};
  int cursorFrame = -1;  // XO: the square the yellow frame is around
};
static GameView view;

// XO cursor: a 3-pixel yellow frame in the gap around the square, moved by erasing the old one.
static void cursorFrame(int i, uint16_t color) {
  int x = 126 + i % 3 * 76, y = 57 + i / 3 * 76;
  for (int k = 1; k <= 3; k++) G->drawRect(x - k, y - k, 70 + 2 * k, 70 + 2 * k, color);
}

// Draws the game through G (the screen, or the off-screen canvas for the repair).
static void drawGame() {
  if (!screenReady || game < 0 || !gameDirty) return;
  gameDirty = false;
  if (gameFull) {
    if (G == &tft) fillRows(BG);
    else G->fillScreen(BG);
    gameFull = false;
    view = GameView{};
    for (int i = 0; i < 42; i++) view.cellCache[i] = -999;
    view.stat.place(8, 26, 2);
  }
  String stat = game == G_PONG ? String(scoreA) + " : " + String(scoreB) + (!pongServe ? "  A: serve" : "")
                               : "Turn: P" + String(player);
  if (stat != view.header) {
    if (!view.header.length()) {
      label(8, 5, gameName(game), 2, MINT);
      label(348, 5, "B: menu", 2);
    }
    view.stat.set(stat, WHITE, BG);
    view.header = stat;
  }
  int* cellCache = view.cellCache;
  if (game == G_XO) {
    for (int i = 0; i < 9; i++) {
      int code = board[i];
      if (cellCache[i] == code) continue;
      cellCache[i] = code;
      int x = 126 + i % 3 * 76, y = 57 + i / 3 * 76;
      G->fillRoundRect(x, y, 70, 70, 8, SOFT);
      if (board[i]) label(x + 21, y + 15, board[i] == 1 ? "X" : "O", 4, board[i] == 1 ? YELLOW : MINT);
    }
    if (view.cursorFrame != cursor) {
      if (view.cursorFrame >= 0) cursorFrame(view.cursorFrame, BG);
      cursorFrame(cursor, YELLOW);
      view.cursorFrame = cursor;
    }
  }
  if (game == G_CONNECT4) {
    for (int i = 0; i < 42; i++) {
      int code = board[i] + (i % 7 == cursor && i < 7 ? 8 : 0);
      if (cellCache[i] == code) continue;
      cellCache[i] = code;
      int x = 100 + i % 7 * 40, y = 62 + i / 7 * 40;
      G->fillCircle(x + 20, y + 19, 17, board[i] == 1 ? YELLOW : board[i] == 2 ? RED : SOFT);
      if (i % 7 == cursor && i < 7) G->drawRect(x, y - 6, 40, 40, WHITE);
      else if (i < 7) G->drawRect(x, y - 6, 40, 40, BG);
    }
  }
  if (game == G_PONG) {  // drawn exactly as in V19 (it plays well; kept unchanged on purpose)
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

// The game drawn whole into the off-screen canvas (for the screen repair during a game). The
// screen's own record of what it shows is kept, so the next frame still sends only changes.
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
