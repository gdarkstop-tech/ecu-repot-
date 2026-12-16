#pragma once
// Games against BMO with one controller (dark background). A frame sends only what changed (at
// 1 MHz every pixel costs ~24 us): every game keeps, per square, a code of what is on the screen
// and redraws a square only when its code changes. Turn-based games never pause.
//   XO, 4 in a Row, Ping Pong: this file. Chess, Reversi: GamesBoard.h.
//   Snake, Breakout, Memory, Puzzle 15, Math Quiz: GamesArcade.h.
#include "BoardLogic.h"

enum : int { G_XO = 1, G_CHESS = 2, G_CONNECT4 = 3, G_PONG = 4, G_SNAKE = 5, G_MEMORY = 6, G_REVERSI = 7, G_BREAKOUT = 8, G_MATH = 9, G_PUZZLE = 10 };
static const int GAME_COUNT = 10;
static const int kGames[GAME_COUNT] = {G_XO, G_CONNECT4, G_PONG, G_CHESS, G_REVERSI, G_SNAKE, G_BREAKOUT, G_MEMORY, G_PUZZLE, G_MATH};  // menu order
static const char* gameName(int g) {
  switch (g) {
    case G_XO: return "XO";
    case G_CHESS: return "Chess";
    case G_CONNECT4: return "4 in a Row";
    case G_PONG: return "Ping Pong";
    case G_SNAKE: return "Snake";
    case G_MEMORY: return "Memory";
    case G_REVERSI: return "Reversi";
    case G_BREAKOUT: return "Breakout";
    case G_MATH: return "Math Quiz";
    default: return "Puzzle 15";
  }
}
static bool realTime(int g) { return g == G_PONG || g == G_SNAKE || g == G_BREAKOUT; }  // only these pause

static int game = -1, levelChoice = 1, cursor = 0, player = 1, winner = 0, scoreA = 0, scoreB = 0;
static bool paused = false, gameDirty = false, gameFull = false, pongServe = false;
static uint32_t gameTick = 0, moveAt = 0;
static uint8_t board[42] = {};
static int ballX, ballY, ballDX, ballDY, paddle[2];

static uint16_t c565(int r, int g, int b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }

// A square's drawing record: CELL_BLANK = plain background (the screen was just filled), so an
// empty square needs nothing; CELL_REDRAW = unknown (half under the message box): draw it whole.
static const int16_t CELL_BLANK = -1000, CELL_REDRAW = -999;
struct GameView {  // what is on the screen now
  int16_t cache[400];  // per square: the code of what is drawn, or CELL_BLANK / CELL_REDRAW
  String header;
  TextSlot stat, text[6];
  int ballX = -100, ballY = -100, paddle[2] = {-100, -100}, cursorFrame = -1;
  int boxX = 0, boxW = 0;  // the message box ("You win!", "Paused"): just as wide as its text
  String boxText;
};
static const int BOX_Y = 144, BOX_H = 34;
static GameView view;

static void finishGame(int w) {  // 1 you, 2 BMO (or "game over"), 3 draw
  if (!winner) winner = w;
  gameDirty = true;
}
static void boxFrame(int x, int y, int w, int h, uint16_t color) {  // a 2-pixel frame around a box
  for (int k = 1; k <= 2; k++) G->drawRect(x - k, y - k, w + 2 * k, h + 2 * k, color);
}
static void slotAt(TextSlot& t, int x, int y, int size, const String& s, uint16_t c, uint16_t bg) {  // text that may move
  if (t.x != x || t.y != y || t.size != size) {
    t.erase(bg);
    t.place(x, y, size);
  }
  t.set(s, c, bg);
}
static bool boxesMeet(int x, int y, int w, int h, int x2, int y2, int w2, int h2) { return x < x2 + w2 && x2 < x + w && y < y2 + h2 && y2 < y + h; }

// Erase a square ball: the background, and the parts of the given boxes it covered.
static void ballGone(int bx, int by, int r, const int (*boxes)[5], int n) {
  G->fillRect(bx - r, by - r, 2 * r + 1, 2 * r + 1, BG);
  for (int k = 0; k < n; k++) {
    const int* b = boxes[k];  // x, y, w, h, colour
    int x0 = max(bx - r, b[0]), y0 = max(by - r, b[1]), x1 = min(bx + r + 1, b[0] + b[2]), y1 = min(by + r + 1, b[1] + b[3]);
    if (x0 < x1 && y0 < y1) G->fillRect(x0, y0, x1 - x0, y1 - y0, (uint16_t)b[4]);
  }
}

// A bar that moved: only the strip it left (background) and the strip it entered (colour).
// pos is the bar's first pixel along its moving axis; vertical = it moves up and down.
static void barMoved(int was, int now, int fixed, int len, int thick, bool vertical, uint16_t color) {
  auto box = [&](int from, int n, uint16_t c) { vertical ? G->fillRect(fixed, from, thick, n, c) : G->fillRect(from, fixed, n, thick, c); };
  if (was < -50 || abs(now - was) >= len) {
    if (was >= -50) box(was, len, BG);
    box(now, len, color);
  } else if (now > was) {
    box(was, now - was, BG);
    box(was + len, now - was, color);
  } else if (now < was) {
    box(now + len, was - now, BG);
    box(now, was - now, color);
  }
}

#include "GamesBoard.h"
#include "GamesArcade.h"

// ---------------------------------------------------------------- XO, 4 in a Row, Ping Pong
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

static void xoBot() {
  int best = -10000, choice = -1;
  for (int i = 0; i < 9; i++) {
    if (board[i]) continue;
    board[i] = 2;
    int s = levelChoice == 0 ? random(9) : -xoSearch(board, 1, levelChoice == 2 ? 9 : 2);
    board[i] = 0;
    if (s > best) best = s, choice = i;
  }
  if (choice >= 0) place(choice, 2);
}

static void connect4Bot() {
  int best = -10000, choice = -1;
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
  if (choice >= 0) place(choice, 2);
}

static void pongTick(const PadState& p, uint16_t pressed) {  // Ping Pong: left stick vs BMO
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

static void xoFrame(int i, uint16_t color) { boxFrame(126 + i % 3 * 76, 57 + i / 3 * 76, 70, 70, color); }  // XO cursor

static void xoMark(int i, int mark, uint16_t c) { label(126 + i % 3 * 76 + 21, 57 + i / 3 * 76 + 15, mark == 1 ? "X" : "O", 4, c); }

static void drawClassic(int16_t* cache) {
  if (game == G_XO) {
    for (int i = 0; i < 9; i++) {
      if (cache[i] == board[i]) continue;
      if (cache[i] < 0) {  // the whole square
        G->fillRoundRect(126 + i % 3 * 76, 57 + i / 3 * 76, 70, 70, 8, SOFT);
      } else if (cache[i]) {
        xoMark(i, cache[i], SOFT);  // only the letter goes
      }
      if (board[i]) xoMark(i, board[i], board[i] == 1 ? YELLOW : MINT);
      cache[i] = board[i];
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
      bool disc = cache[i] < 0 || (cache[i] & 7) != board[i];  // else only the column marker changed
      cache[i] = code;
      int x = 100 + i % 7 * 40, y = 62 + i / 7 * 40;
      if (disc) G->fillCircle(x + 20, y + 19, 17, board[i] == 1 ? YELLOW : board[i] == 2 ? RED : SOFT);
      if (i < 7) G->drawRect(x, y - 6, 40, 40, i % 7 == cursor ? WHITE : BG);
    }
  }
  if (game == G_PONG) {  // a square ball, and only the strips the paddles moved by
    for (int i = 0; i < 2; i++) {
      barMoved(view.paddle[i] - 31, paddle[i] - 31, i ? 455 : 14, 62, 11, true, MINT);
      view.paddle[i] = paddle[i];
    }
    const int boxes[2][5] = {{14, paddle[0] - 31, 11, 62, MINT}, {455, paddle[1] - 31, 11, 62, MINT}};
    if (view.ballX >= 0) ballGone(view.ballX, view.ballY, 6, boxes, 2);
    G->fillRect(ballX - 6, ballY - 6, 13, 13, YELLOW);
    view.ballX = ballX;
    view.ballY = ballY;
  }
}

// ---------------------------------------------------------------- one entry per action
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
  if (g == G_CHESS) chessReset();
  if (g == G_REVERSI) reversiReset();
  if (g == G_SNAKE) snakeReset();
  if (g == G_BREAKOUT) breakoutReset();
  if (g == G_MEMORY) memoryReset();
  if (g == G_PUZZLE) puzzleReset();
  if (g == G_MATH) mathReset();
  gameFull = gameDirty = true;
}

static void gameMove(int dx, int dy, bool a) {  // a D-pad / stick direction, A
  if (game < 0 || paused) return;
  if (winner) {
    if (a) {  // play again: only what changed is drawn (no 4 s full-screen fill)
      resetGame(game, levelChoice);
      gameFull = false;
    }
    return;
  }
  if (game == G_SNAKE) return snakeTurn(dx, dy);
  if (game == G_PUZZLE) return puzzleSlide(dx, dy);
  if (realTime(game) || player == 2) return;  // the stick drives the real-time games; player 2 is BMO
  gameDirty = true;
  if (game == G_CHESS) return chessInput(dx, dy, a);
  if (game == G_REVERSI) return reversiInput(dx, dy, a);
  if (game == G_MEMORY) return memoryInput(dx, dy, a);
  if (game == G_MATH) return mathInput(dx, dy, a);
  int cols = game == G_XO ? 3 : 7, rows = game == G_XO ? 3 : 1;
  if (dx || dy) cursor = ((cursor / cols + dy + rows) % rows) * cols + (cursor % cols + dx + cols) % cols;
  if (a && game == G_XO && !board[cursor]) place(cursor, 1);
  if (a && game == G_CONNECT4 && dropRow(cursor) >= 0) place(dropRow(cursor), 1);
  moveAt = millis();
}

static void botMove() {  // BMO's turn, and the games' timers (called every loop while playing)
  if (game < 0 || winner || paused) return;
  if (game == G_MEMORY) return memoryTick();
  if (game == G_MATH) return mathTick();
  if (player != 2 || millis() - moveAt < 250) return;  // let your move show first
  if (game == G_XO) xoBot();
  else if (game == G_CONNECT4) connect4Bot();
  else if (game == G_CHESS) chessBot();
  else if (game == G_REVERSI) reversiBot();
  else return;
  gameDirty = true;
}

static void realGame(const PadState& p, uint16_t pressed) {  // the real-time games' ticks
  if (game < 0 || winner || paused) return;
  if (game == G_PONG) pongTick(p, pressed);
  if (game == G_SNAKE) snakeTick(pressed);
  if (game == G_BREAKOUT) breakoutTick(p, pressed);
}

static void pauseGame() {  // Stop, Menu, View: only a real-time game pauses
  if (game >= 0 && realTime(game) && !winner) paused = gameDirty = true;
}

// ---------------------------------------------------------------- drawing
static String gameStat() {
  switch (game) {
    case G_PONG: return String(scoreA) + " : " + String(scoreB) + (!pongServe ? "  A: serve" : "");
    case G_CHESS: return chessStat();
    case G_REVERSI: return reversiStat();
    case G_SNAKE: return snakeStat();
    case G_BREAKOUT: return breakoutStat();
    case G_MEMORY: return memoryStat();
    case G_PUZZLE: return puzzleStat();
    case G_MATH: return mathStat();
    default: return "Turn: P" + String(player);
  }
}

static String overlayText() {
  if (paused) return "Paused - A: continue";
  switch (game) {
    case G_SNAKE: return "Game over: " + String(scoreA) + " points  A";
    case G_BREAKOUT: return winner == 1 ? "You cleared it! A: replay" : "Game over: " + String(scoreA) + "  A: replay";
    case G_MEMORY: return "Done in " + String(scoreB) + " tries! A: again";
    case G_PUZZLE: return "Solved in " + String(scoreB) + " moves! A";
    case G_MATH: return "Score " + String(scoreA) + " / 10!  A: again";
  }
  if (winner == 3) return "Draw! A: replay";
  if (game == G_CHESS || game == G_REVERSI) return winner == 1 ? "You win! A: replay" : "BMO wins! A: replay";
  return "P" + String(winner) + " wins! A: replay";
}

// Where each square of the current game is (for the squares under the message box).
static bool cellBox(int i, int& x, int& y, int& w, int& h) {
  switch (game) {
    case G_XO: x = 126 + i % 3 * 76, y = 57 + i / 3 * 76, w = h = 70; return i < 9;
    case G_CONNECT4: x = 100 + i % 7 * 40, y = 56 + i / 7 * 40, w = 40, h = 46; return i < 42;
    case G_CHESS:
    case G_REVERSI: x = BOARD_X + i % 8 * BOARD_S, y = BOARD_Y + i / 8 * BOARD_S, w = h = BOARD_S; return i < 64;
    case G_SNAKE: x = SNAKE_X + i % SNAKE_W * SNAKE_S, y = SNAKE_Y + i / SNAKE_W * SNAKE_S, w = h = SNAKE_S; return i < SNAKE_W * SNAKE_H;
    case G_BREAKOUT: x = 8 + i % 8 * 58, y = 52 + i / 8 * 18, w = 56, h = 14; return i < 40;
    case G_MEMORY: x = MEM_X + i % 4 * 78, y = 52 + i / 4 * 64, w = 70, h = 56; return i < 16;
    case G_PUZZLE: x = 112 + i % 4 * 66, y = 50 + i / 4 * 66, w = h = 62; return i < 16;
    case G_MATH: x = 40 + i % 2 * 210, y = 146 + i / 2 * 72, w = 190, h = 56; return i < 4;
    default: return false;
  }
}

static void drawGame() {  // through G: the screen, or the off-screen copy for the repair
  if (!screenReady || game < 0 || !gameDirty) return;
  gameDirty = false;
  if (gameFull) {
    if (G != &tft) G->fillScreen(BG);
    else if (game == G_CHESS || game == G_REVERSI) fillRowsAround(BG, BOARD_X, BOARD_Y, 8 * BOARD_S, 8 * BOARD_S);  // the squares paint the board whole
    else fillRows(BG);
    gameFull = false;
    view = GameView{};
    for (int16_t& c : view.cache) c = CELL_BLANK;
    view.stat.place(8, 26, 2);
  }
  // The message box is as small as its text (a box across the screen cost ~0.45 s to show and
  // again to clear on the 1 MHz screen). When it goes or changes, what was under it is redrawn.
  String box = winner || paused ? overlayText() : String("");
  if (view.boxW && box != view.boxText) {
    G->fillRect(view.boxX, BOX_Y, view.boxW, BOX_H, BG);
    int x, y, w, h;
    for (int i = 0; cellBox(i, x, y, w, h); i++)
      if (boxesMeet(x - 3, y - 3, w + 6, h + 6, view.boxX, BOX_Y, view.boxW, BOX_H)) view.cache[i] = CELL_REDRAW;
    if (game == G_XO && view.cursorFrame >= 0) xoFrame(view.cursorFrame, YELLOW);
    arcadeUnderBox();
    view.boxW = 0;
    view.boxText = "";
  }
  String stat = gameStat();
  if (stat != view.header) {
    if (!view.header.length()) {
      label(8, 5, gameName(game), 2, MINT);
      label(348, 5, "B: menu", 2);
    }
    view.stat.set(stat, WHITE, BG);
    view.header = stat;
  }
  drawClassic(view.cache);
  if (game == G_CHESS) drawChess(view.cache);
  if (game == G_REVERSI) drawReversi(view.cache);
  if (game == G_SNAKE) drawSnake(view.cache);
  if (game == G_BREAKOUT) drawBreakout(view.cache);
  if (game == G_MEMORY) drawMemory(view.cache);
  if (game == G_PUZZLE) drawPuzzle(view.cache);
  if (game == G_MATH) drawMath(view.cache);
  if (box.length()) {  // drawn on top again whenever the game draws (something may lie under it)
    view.boxW = (int)box.length() * 12 + 24;
    view.boxX = 240 - view.boxW / 2;
    view.boxText = box;
    G->fillRect(view.boxX, BOX_Y, view.boxW, BOX_H, INK);
    label(view.boxX + 12, BOX_Y + 10, box, 2, YELLOW);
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
