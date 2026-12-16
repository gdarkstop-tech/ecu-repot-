// Draws BMO screens with the firmware's own Games.h / Face.h code into SVG files.
#define BMO_ARABIC_TEXT 0
#include "shim.h"
#include "BMO/BmoLogic.h"
#include "BMO/Games.h"
#include "BMO/Face.h"
#include <fstream>

static void save(const char* name) {
  std::ofstream f(std::string("out/") + name + ".svg");
  f << "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 480 320' width='960' height='640'>" << tft.out.str() << "</svg>";
  tft.reset();
}

static void startGame(int g, int lvl) { resetGame(g, lvl); }
static void draw(const char* name) { gameFull = gameDirty = true; drawGame(); save(name); }

// face page as Interface.h paints it (title, face, message)
static void facePage(int f, bool closed, const char* msg, const char* name) {
  tft.fillScreen(MINT);
  label(12, 10, "BMO", 2, INK);
  faceTitle = TextSlot(); faceTitle.place(300, 10, 2); faceShown = FaceLook{};
  faceSet(FaceLook{f, closed});
  msgCount = 0;
  msgShow(msg);
  save(name);
}

int main() {
  palette();
  std::srand(7);
  // ---- games
  startGame(G_XO, 2);  // XO
  board[0] = 1; board[4] = 2; board[8] = 1; board[2] = 2; cursor = 6; player = 1;
  draw("game-xo");
  startGame(G_CONNECT4, 1);  // 4 in a row
  { int moves[][2] = {{3, 1}, {3, 2}, {4, 1}, {2, 2}, {5, 1}, {4, 2}, {2, 1}};
    for (auto& m : moves) { int i = dropRow(m[0]); board[i] = m[1]; } }
  cursor = 6; player = 2;
  draw("game-connect4");
  startGame(G_PONG, 1);  // ping pong
  pongServe = true; ballX = 300; ballY = 150; paddle[0] = 200; paddle[1] = 140; scoreA = 3; scoreB = 2;
  draw("game-pong");
  // new games (V21)
  startGame(G_CHESS, 1);
  { int mv[][2] = {{52, 36}, {12, 28}, {62, 45}, {1, 18}, {61, 34}, {6, 21}};
    for (auto& m : mv) chess.apply(m[0], m[1]); }
  chessFrom = 6; chessTo = 21; chessSel = 45; cursor = 28; player = 1;
  draw("game-chess");
  startGame(G_REVERSI, 1);
  reversiFlips(19, 1, true); reversiFlips(18, 2, true); reversiFlips(17, 1, true); cursor = 26;
  draw("game-reversi");
  startGame(G_SNAKE, 1);
  snakeGo = true; for (int k = 0; k < 6; k++) { fakeMillis += 200; snakeTick(0); }
  snakeTurn(0, 1); for (int k = 0; k < 4; k++) { fakeMillis += 200; snakeTick(0); } scoreA = 4;
  draw("game-snake");
  startGame(G_BREAKOUT, 1);
  for (int i : {3, 4, 11, 12, 20}) bricks[i] = 0;
  pongServe = true; ballX = 300; ballY = 210; paddleX = 260; scoreA = 5;
  draw("game-breakout");
  startGame(G_MEMORY, 1);
  memState[0] = memState[5] = 1; memState[2] = memState[9] = 2; memSym[2] = memSym[9] = 4; memSym[0] = 6; memSym[5] = 1; cursor = 5; scoreB = 3;
  draw("game-memory");
  startGame(G_PUZZLE, 1);
  draw("game-puzzle");
  startGame(G_MATH, 1);
  mathPick = 1; scoreA = 2; mathQ = 3; cursor = 1;
  draw("game-math");
  winner = 0;
  startGame(G_XO, 2);
  board[0] = board[4] = board[8] = 1; board[1] = board[2] = 2; finishGame(1); winner = 1;
  draw("game-xo-win");
  // ---- faces
  facePage(F_NEUTRAL, false, "Just talk to me! (Talk = mute)", "face-neutral");
  facePage(F_MUTED, false, "Muted: press Talk to listen again", "face-muted");
  facePage(F_LISTENING, false, "D-pad: change face    B: back", "face-listening");  // in the face gallery
  facePage(F_THINKING, false, "Thinking...", "face-thinking");
  facePage(faceForEmotion("happy"), false, "7 + 5 = 12. Great question!", "face-happy");
  facePage(faceForEmotion("surprised"), false, "Wow, the sun is a star!", "face-surprised");
  facePage(faceForEmotion("sad"), false, "Free limit reached: wait a minute", "face-sad");
  facePage(faceForEmotion("love"), false, "I like you too!", "face-love");
  facePage(F_NEUTRAL, true, "Just talk to me! (Talk = mute)", "face-blink");
  // V21: talking (mouth open with the voice) and thinking (the thought cloud)
  tft.fillScreen(MINT); label(12, 10, "BMO", 2, INK); faceTitle = TextSlot(); faceTitle.place(300, 10, 2); faceShown = FaceLook{};
  faceSet(FaceLook{faceForEmotion("curious"), false, 3}); msgCount = 0; msgShow("Volcanoes are openings in the Earth's crust..."); save("face-talking");
  tft.fillScreen(MINT); label(12, 10, "BMO", 2, INK); faceTitle = TextSlot(); faceTitle.place(300, 10, 2); faceShown = FaceLook{};
  faceSet(FaceLook{F_THINKING, false, -1, 3}); msgCount = 0; msgShow("Thinking..."); save("face-thinking-cloud");
  puts("ok");
}
