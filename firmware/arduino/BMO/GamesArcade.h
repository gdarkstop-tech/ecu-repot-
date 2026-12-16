#pragma once
// Snake, Breakout, Memory, Puzzle 15 and Math Quiz (works without internet). Included by Games.h.

// ---------------------------------------------------------------- Snake
// D-pad / stick turns; eat the red apples; the walls and your own tail end the game.
static const int SNAKE_X = 6, SNAKE_Y = 46, SNAKE_S = 18, SNAKE_W = 26, SNAKE_H = 15;
static int16_t snakeBody[SNAKE_W * SNAKE_H];  // ring buffer of squares, head at snakeHead
static int snakeHead = 0, snakeLen = 0, snakeDX = 1, snakeDY = 0, snakeNextDX = 1, snakeNextDY = 0, snakeFood = -1;
static uint8_t snakeGrid[SNAKE_W * SNAKE_H];  // 0 empty, 1 body, 2 head, 3 apple
static bool snakeGo = false;

static void snakeFoodPlace() {
  for (int tries = 0; tries < 2000; tries++) {
    int i = random(SNAKE_W * SNAKE_H);
    if (!snakeGrid[i]) {
      snakeFood = i;
      snakeGrid[i] = 3;
      return;
    }
  }
}
static void snakeReset() {
  memset(snakeGrid, 0, sizeof(snakeGrid));
  snakeLen = 3;
  snakeHead = 2;
  for (int k = 0; k < 3; k++) {
    snakeBody[k] = 7 * SNAKE_W + 10 + k;
    snakeGrid[snakeBody[k]] = k == 2 ? 2 : 1;
  }
  snakeDX = snakeNextDX = 1;
  snakeDY = snakeNextDY = 0;
  snakeGo = false;
  snakeFoodPlace();
}
static void snakeTurn(int dx, int dy) {
  if (!dx && !dy) return;
  if (dx && dy) dy = 0;
  if (dx == -snakeDX && dy == -snakeDY) return;  // no turning back into yourself
  snakeNextDX = dx;
  snakeNextDY = dy;
  if (!snakeGo) snakeGo = gameDirty = true;
}
static void snakeTick(uint16_t pressed) {
  if (pressed & PA && !snakeGo) snakeGo = gameDirty = true;
  int speed = levelChoice == 0 ? 220 : levelChoice == 1 ? 160 : 110;
  if (!snakeGo || millis() - gameTick < (uint32_t)speed) return;
  gameTick = millis();
  snakeDX = snakeNextDX;
  snakeDY = snakeNextDY;
  int h = snakeBody[snakeHead], x = h % SNAKE_W + snakeDX, y = h / SNAKE_W + snakeDY;
  int tail = snakeBody[(snakeHead - snakeLen + 1 + SNAKE_W * SNAKE_H) % (SNAKE_W * SNAKE_H)];
  int n = y * SNAKE_W + x;
  bool eat = n == snakeFood;
  if (x < 0 || x >= SNAKE_W || y < 0 || y >= SNAKE_H || ((snakeGrid[n] == 1 || snakeGrid[n] == 2) && (eat || n != tail))) {
    finishGame(2);
    return;
  }
  if (eat) {
    snakeLen++;
    scoreA++;
  } else {
    snakeGrid[tail] = 0;
  }
  snakeGrid[h] = 1;
  snakeHead = (snakeHead + 1) % (SNAKE_W * SNAKE_H);
  snakeBody[snakeHead] = n;
  snakeGrid[n] = 2;
  if (eat) snakeFoodPlace();
  gameDirty = true;
}
static String snakeStat() { return "Apples " + String(scoreA) + (snakeGo ? "" : "  turn to start"); }
static void drawSnake(int16_t* cache) {
  for (int i = 0; i < SNAKE_W * SNAKE_H; i++) {
    int code = snakeGrid[i];
    if (cache[i] == code) continue;
    cache[i] = code;
    int x = SNAKE_X + i % SNAKE_W * SNAKE_S, y = SNAKE_Y + i / SNAKE_W * SNAKE_S;
    G->fillRect(x, y, SNAKE_S, SNAKE_S, BG);
    if (code == 1) G->fillRoundRect(x + 1, y + 1, SNAKE_S - 2, SNAKE_S - 2, 5, MINT);
    if (code == 2) {
      G->fillRoundRect(x, y, SNAKE_S, SNAKE_S, 6, YELLOW);
      G->fillCircle(x + 6, y + 7, 2, INK);
      G->fillCircle(x + 12, y + 7, 2, INK);
    }
    if (code == 3) {
      G->fillCircle(x + 9, y + 10, 7, RED);
      G->fillRect(x + 9, y + 1, 2, 4, MINT);
    }
  }
}

// ---------------------------------------------------------------- Breakout
// Left stick or D-pad moves the paddle, A serves; clear the 40 bricks with 3 balls.
static uint8_t bricks[40];
static int lives = 3, paddleX = 240;

static void breakoutServe() {
  ballX = paddleX;
  ballY = 288;
  ballDX = random(2) ? 3 : -3;
  ballDY = -4;
  pongServe = false;
}
static void breakoutReset() {
  for (int i = 0; i < 40; i++) bricks[i] = 1 + i / 8;
  lives = 3;
  paddleX = 240;
  breakoutServe();
}
static void breakoutTick(const PadState& p, uint16_t pressed) {
  if (pressed & PA) pongServe = true;
  int tick = levelChoice == 0 ? 45 : levelChoice == 1 ? 35 : 26;
  if (millis() - gameTick < (uint32_t)tick) return;
  gameTick = millis();
  int dir = (p.hat >= 2 && p.hat <= 4) ? 1 : (p.hat >= 6 && p.hat <= 8) ? -1 : abs(p.x) > 9000 ? (p.x > 0 ? 1 : -1) : 0;
  int px = constrain(paddleX + dir * 9, 40, 440);
  if (px != paddleX) paddleX = px, gameDirty = true;
  if (!pongServe) {
    if (ballX != paddleX) ballX = paddleX, gameDirty = true;
    return;
  }
  ballX += ballDX;
  ballY += ballDY;
  if (ballX < 11 || ballX > 469) ballDX = -ballDX, ballX = constrain(ballX, 11, 469);
  if (ballY < 52) ballDY = abs(ballDY), ballY = 52;
  for (int i = 0; i < 40; i++) {  // a brick hit: it goes, the ball bounces
    int x = 8 + i % 8 * 58, y = 52 + i / 8 * 18;
    if (!bricks[i] || !boxesMeet(ballX - 5, ballY - 5, 11, 11, x, y, 56, 14)) continue;
    bricks[i] = 0;
    scoreA++;
    ballDY = -ballDY;
    break;
  }
  if (ballDY > 0 && ballY >= 290 && ballY <= 298 && abs(ballX - paddleX) <= 40) {  // the paddle
    ballDY = -ballDY;
    ballDX = constrain((ballX - paddleX) / 6, -5, 5);
    if (!ballDX) ballDX = random(2) ? 1 : -1;
  }
  if (ballY > 312) {
    if (--lives <= 0) return finishGame(2);
    breakoutServe();
  }
  bool any = false;
  for (uint8_t b : bricks) any |= b != 0;
  if (!any) finishGame(1);
  gameDirty = true;
}
static String breakoutStat() { return "Score " + String(scoreA) + "  Balls " + String(lives) + (pongServe ? "" : "  A: serve"); }
static void drawBreakout(int16_t* cache) {
  static const uint8_t rgb[6][3] = {{0, 0, 0}, {239, 94, 107}, {255, 160, 80}, {255, 205, 81}, {110, 215, 167}, {105, 170, 246}};
  if (view.ballX >= 0) {  // the old ball goes; bricks and paddle it touched are drawn again
    G->fillCircle(view.ballX, view.ballY, 5, BG);
    for (int i = 0; i < 40; i++)
      if (boxesMeet(view.ballX - 6, view.ballY - 6, 13, 13, 8 + i % 8 * 58, 52 + i / 8 * 18, 56, 14)) cache[i] = -999;
    if (boxesMeet(view.ballX - 6, view.ballY - 6, 13, 13, view.paddle[0] - 36, 296, 72, 8)) view.paddle[1] = -1;
  }
  for (int i = 0; i < 40; i++) {
    if (cache[i] == bricks[i]) continue;
    cache[i] = bricks[i];
    int x = 8 + i % 8 * 58, y = 52 + i / 8 * 18;
    G->fillRect(x, y, 56, 14, bricks[i] ? c565(rgb[bricks[i]][0], rgb[bricks[i]][1], rgb[bricks[i]][2]) : BG);
  }
  if (view.paddle[0] != paddleX || view.paddle[1] < 0) {
    if (view.paddle[0] >= 0) G->fillRect(view.paddle[0] - 36, 296, 72, 8, BG);
    G->fillRoundRect(paddleX - 36, 296, 72, 8, 4, MINT);
    view.paddle[0] = paddleX;
    view.paddle[1] = 1;
  }
  G->fillCircle(ballX, ballY, 5, YELLOW);
  view.ballX = ballX;
  view.ballY = ballY;
}

// ---------------------------------------------------------------- Memory
// Find the pairs: A turns a card; two different cards turn back after a moment.
static const int MEM_X = 84;
static uint8_t memSym[16], memState[16];  // state: 0 hidden, 1 shown, 2 matched
static int memCards = 16, memFirst = -1, memSecond = -1;
static uint32_t memHideAt = 0;

static void memoryReset() {
  memCards = levelChoice == 0 ? 12 : 16;
  for (int i = 0; i < 16; i++) memSym[i] = i / 2, memState[i] = i < memCards ? 0 : 2;
  for (int i = memCards - 1; i > 0; i--) {
    int j = random(i + 1);
    uint8_t t = memSym[i];
    memSym[i] = memSym[j];
    memSym[j] = t;
  }
  memFirst = memSecond = -1;
}
static void memoryInput(int dx, int dy, bool a) {
  int rows = memCards / 4;
  if (dx || dy) cursor = ((cursor / 4 + dy + rows) % rows) * 4 + (cursor % 4 + dx + 4) % 4;
  if (!a || memState[cursor] || memSecond >= 0) return;
  memState[cursor] = 1;
  if (memFirst < 0) return (void)(memFirst = cursor);
  memSecond = cursor;
  scoreB++;
  memHideAt = millis() + (levelChoice == 2 ? 600 : 1000);
}
static void memoryTick() {
  if (memSecond < 0 || (int32_t)(millis() - memHideAt) < 0) return;
  bool pair = memSym[memFirst] == memSym[memSecond];
  memState[memFirst] = memState[memSecond] = pair ? 2 : 0;
  memFirst = memSecond = -1;
  bool done = true;
  for (int i = 0; i < memCards; i++) done &= memState[i] == 2;
  if (done) finishGame(1);
  gameDirty = true;
}
static String memoryStat() { return "Tries " + String(scoreB); }
static void memorySymbol(int cx, int cy, int s) {  // eight pictures, each its own shape and colour
  switch (s) {
    case 0: G->fillCircle(cx, cy, 15, YELLOW); break;
    case 1: G->fillRect(cx - 13, cy - 13, 27, 27, RED); break;
    case 2: G->fillTriangle(cx - 16, cy + 13, cx + 16, cy + 13, cx, cy - 15, MINT); break;
    case 3: G->fillTriangle(cx - 14, cy, cx + 14, cy, cx, cy - 17, PINK); G->fillTriangle(cx - 14, cy, cx + 14, cy, cx, cy + 17, PINK); break;
    case 4: G->fillCircle(cx, cy, 15, c565(105, 170, 246)); G->fillCircle(cx, cy, 7, WHITE); break;
    case 5: G->fillRect(cx - 15, cy - 4, 31, 9, WHITE); G->fillRect(cx - 4, cy - 15, 9, 31, WHITE); break;
    case 6:  // heart
      G->fillCircle(cx - 7, cy - 5, 8, RED);
      G->fillCircle(cx + 7, cy - 5, 8, RED);
      G->fillTriangle(cx - 15, cy - 2, cx + 15, cy - 2, cx, cy + 16, RED);
      break;
    default:  // star
      G->fillTriangle(cx - 16, cy - 4, cx + 16, cy - 4, cx, cy + 14, YELLOW);
      G->fillTriangle(cx, cy - 17, cx - 10, cy + 14, cx + 10, cy + 14, YELLOW);
      break;
  }
}
static void drawMemory(int16_t* cache) {
  for (int i = 0; i < memCards; i++) {
    int code = memState[i] ? 1 + memSym[i] + (memState[i] == 2 ? 16 : 0) : 0;
    if (cache[i] == code) continue;
    cache[i] = code;
    int x = MEM_X + i % 4 * 78, y = 52 + i / 4 * 64;
    G->fillRoundRect(x, y, 70, 56, 8, memState[i] == 2 ? c565(46, 110, 92) : memState[i] ? INK : SOFT);
    if (memState[i]) memorySymbol(x + 35, y + 28, memSym[i]);
    else label(x + 29, y + 17, "?", 3, c565(90, 130, 140));
  }
  if (view.cursorFrame != cursor) {
    if (view.cursorFrame >= 0) boxFrame(MEM_X + view.cursorFrame % 4 * 78, 52 + view.cursorFrame / 4 * 64, 70, 56, BG);
    view.cursorFrame = cursor;
    boxFrame(MEM_X + cursor % 4 * 78, 52 + cursor / 4 * 64, 70, 56, YELLOW);
  }
}

// ---------------------------------------------------------------- Puzzle 15
// The D-pad slides a tile into the empty square; put 1..15 in order.
static uint8_t pz[16];
static void puzzleSlideRaw(int dx, int dy) {
  int e = 0;
  while (pz[e]) e++;
  int x = e % 4 - dx, y = e / 4 - dy;  // the tile on the other side of the empty square moves in
  if (x < 0 || x > 3 || y < 0 || y > 3) return;
  pz[e] = pz[y * 4 + x];
  pz[y * 4 + x] = 0;
}
static void puzzleReset() {
  for (int i = 0; i < 16; i++) pz[i] = (i + 1) % 16;
  int last = -1;
  for (int k = 0, n = levelChoice == 0 ? 20 : levelChoice == 1 ? 60 : 160; k < n; k++) {
    int d = random(4);
    if (d == (last ^ 1)) continue;  // no step straight back
    static const int8_t dd[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    puzzleSlideRaw(dd[d][0], dd[d][1]);
    last = d;
  }
}
static void puzzleSlide(int dx, int dy) {
  if ((!dx && !dy) || (dx && dy)) return;
  uint8_t before[16];
  memcpy(before, pz, 16);
  puzzleSlideRaw(dx, dy);
  if (!memcmp(before, pz, 16)) return;
  scoreB++;
  bool solved = true;
  for (int i = 0; i < 16; i++) solved &= pz[i] == (i + 1) % 16;
  if (solved) finishGame(1);
  gameDirty = true;
}
static String puzzleStat() { return "Moves " + String(scoreB); }
static void drawPuzzle(int16_t* cache) {
  for (int i = 0; i < 16; i++) {
    if (cache[i] == pz[i]) continue;
    cache[i] = pz[i];
    int x = 112 + i % 4 * 66, y = 50 + i / 4 * 66;
    G->fillRect(x, y, 62, 62, BG);
    if (!pz[i]) continue;
    bool home = pz[i] == i + 1;
    G->fillRoundRect(x, y, 62, 62, 8, home ? c565(46, 110, 92) : SOFT);
    label(x + (pz[i] < 10 ? 22 : 13), y + 20, String((int)pz[i]), 3, home ? MINT : WHITE);
  }
}

// ---------------------------------------------------------------- Math Quiz
// Ten questions; pick the answer with the D-pad and A. Easy: + and - to 10; Medium: to 20 and
// small x; Hard: x and / to 12 x 12 and two-digit sums.
static int mathQ = 0, mathAnswer = 0, mathPick = -1, mathOptions[4];
static String mathText;
static uint32_t mathNextAt = 0;

static void mathNew() {
  int a, b, op = levelChoice == 0 ? random(2) : levelChoice == 1 ? random(3) : random(4);
  if (op == 0) a = random(levelChoice == 0 ? 10 : levelChoice == 1 ? 20 : 90) + 1, b = random(levelChoice == 0 ? 10 : 20) + 1, mathAnswer = a + b;
  else if (op == 1) a = random(levelChoice == 0 ? 10 : 20) + 2, b = random(a) + 1, mathAnswer = a - b;
  else if (op == 2) a = random(levelChoice == 1 ? 5 : 12) + 1, b = random(levelChoice == 1 ? 10 : 12) + 1, mathAnswer = a * b;
  else b = random(11) + 2, mathAnswer = random(12) + 1, a = mathAnswer * b;
  static const char* const sign[4] = {" + ", " - ", " x ", " / "};
  mathText = String(a) + sign[op] + String(b) + " = ?";
  int right = random(4);
  for (int k = 0; k < 4; k++) {
    int v = mathAnswer;
    for (int tries = 0; k != right && tries < 50; tries++) {
      v = mathAnswer + (int)random(11) - 5;
      if (v == mathAnswer || v < 0) continue;
      bool used = false;
      for (int j = 0; j < k; j++) used |= mathOptions[j] == v;
      if (!used) break;
    }
    mathOptions[k] = v;
  }
  mathOptions[right] = mathAnswer;
  for (int k = 0; k < 4; k++)  // the same number twice can only come from the 50 tries above
    for (int j = 0; j < k; j++)
      if (mathOptions[j] == mathOptions[k] && k != right) mathOptions[k] = mathAnswer + 6 + k;
  mathPick = -1;
}
static void mathReset() {
  mathQ = 1;
  mathNew();
}
static void mathInput(int dx, int dy, bool a) {
  if (mathPick >= 0) return;
  if (dx || dy) cursor = ((cursor / 2 + dy + 2) % 2) * 2 + (cursor % 2 + dx + 2) % 2;
  if (!a) return;
  mathPick = cursor;
  if (mathOptions[cursor] == mathAnswer) scoreA++;
  mathNextAt = millis() + 1500;
}
static void mathTick() {
  if (mathPick < 0 || (int32_t)(millis() - mathNextAt) < 0) return;
  if (mathQ >= 10) return finishGame(1);
  mathQ++;
  mathNew();
  gameDirty = true;
}
static String mathStat() { return "Question " + String(mathQ) + "/10   Score " + String(scoreA); }
static void drawMath(int16_t* cache) {
  slotAt(view.text[4], 240 - (int)mathText.length() * 12, 72, 4, mathText, WHITE, BG);
  for (int k = 0; k < 4; k++) {
    int x = 40 + k % 2 * 210, y = 146 + k / 2 * 72;
    int state = mathPick < 0 ? 0 : mathOptions[k] == mathAnswer ? 1 : k == mathPick ? 2 : 0;
    uint16_t bg = state == 1 ? c565(46, 110, 92) : state == 2 ? RED : SOFT;
    if (cache[k] != state) {
      cache[k] = state;
      G->fillRoundRect(x, y, 190, 56, 10, bg);
      view.text[k].shown = "";
    }
    String v = String(mathOptions[k]);
    slotAt(view.text[k], x + 95 - (int)v.length() * 9, y + 16, 3, v, WHITE, bg);
  }
  if (view.cursorFrame != cursor) {
    if (view.cursorFrame >= 0) boxFrame(40 + view.cursorFrame % 2 * 210, 146 + view.cursorFrame / 2 * 72, 190, 56, BG);
    view.cursorFrame = cursor;
    boxFrame(40 + cursor % 2 * 210, 146 + cursor / 2 * 72, 190, 56, YELLOW);
  }
  String note = mathPick < 0 ? "" : mathOptions[mathPick] == mathAnswer ? "Correct!" : "It is " + String(mathAnswer);
  slotAt(view.text[5], 40, 296, 2, note, mathPick >= 0 && mathOptions[mathPick] == mathAnswer ? MINT : YELLOW, BG);
}

// After the message box goes: what the arcade games draw outside their squares.
static void arcadeUnderBox() {
  if (game == G_BREAKOUT) view.paddle[1] = -1;
  if (game == G_MATH || game == G_MEMORY) {  // (the answer tiles under the box redraw their text themselves)
    if (view.cursorFrame >= 0 && game == G_MATH) boxFrame(40 + view.cursorFrame % 2 * 210, 146 + view.cursorFrame / 2 * 72, 190, 56, YELLOW);
    if (view.cursorFrame >= 0 && game == G_MEMORY) boxFrame(MEM_X + view.cursorFrame % 4 * 78, 52 + view.cursorFrame / 4 * 64, 70, 56, YELLOW);
  }
}
