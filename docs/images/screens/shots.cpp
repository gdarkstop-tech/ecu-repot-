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

static void startGame(int g, int two, int lvl) { resetGame(g, two, lvl); }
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
  startGame(0, 0, 2);  // chess: 1.e4 e5 2.Nf3, white to move, knight selected
  chess.apply(52, 36); chess.apply(12, 28); chess.apply(62, 45); chess.apply(1, 18);
  player = 1; cursor = 61; selectedSquare = 61;
  draw("game-chess");
  startGame(1, 0, 2);  // XO
  board[0] = 1; board[4] = 2; board[8] = 1; board[2] = 2; cursor = 6; player = 1;
  draw("game-xo");
  startGame(2, 0, 1);  // snake
  snakeLen = 7;
  { int xs[] = {11, 10, 9, 8, 8, 8, 7}, ys[] = {5, 5, 5, 5, 6, 7, 7};
    for (int i = 0; i < 7; i++) { snakeX[i] = xs[i]; snakeY[i] = ys[i]; } }
  foodX = 15; foodY = 3; scoreA = 4; bestSnake = 9;
  draw("game-snake");
  startGame(3, 0, 1);  // connect four
  { int moves[][2] = {{3, 1}, {3, 2}, {4, 1}, {2, 2}, {5, 1}, {4, 2}, {2, 1}};
    for (auto& m : moves) { int i = dropRow(m[0]); board[i] = m[1]; } }
  cursor = 6; player = 2;
  draw("game-connect4");
  startGame(4, 0, 1);  // ping pong
  pongServe = true; ballX = 300; ballY = 150; paddle[0] = 200; paddle[1] = 140; scoreA = 3; scoreB = 2;
  draw("game-pong");
  startGame(5, 0, 1);  // memory
  matched[0] = matched[5] = 1; cards[5] = cards[0]; firstCard = 7; cursor = 7; scoreA = 1; moves = 4;
  draw("game-memory");
  startGame(6, 1, 1);  // tank battle
  tankX[0] = 140; tankY[0] = 200; tankDX[0] = 1; tankDY[0] = 0; tankX[1] = 360; tankY[1] = 120; tankDX[1] = -1; tankDY[1] = 0;
  shots[0] = {220, 200, 1, 0, true}; scoreA = 2; scoreB = 1;
  draw("game-tank");
  winner = 0;
  startGame(1, 0, 2);
  board[0] = board[4] = board[8] = 1; board[1] = board[2] = 2; finishGame(1); winner = 1;
  draw("game-xo-win");
  // ---- faces
  facePage(F_NEUTRAL, false, "Press Talk and ask me something!", "face-neutral");
  facePage(F_MUTED, false, "Mic off: press Mute to turn it on", "face-muted");
  facePage(F_LISTENING, false, "Listening... (Talk again = send now)", "face-listening");
  facePage(F_THINKING, false, "Thinking...", "face-thinking");
  facePage(faceForEmotion("happy"), false, "7 + 5 = 12. Great question!", "face-happy");
  facePage(faceForEmotion("surprised"), false, "Wow, the sun is a star!", "face-surprised");
  facePage(faceForEmotion("sad"), false, "Free limit reached: wait a minute", "face-sad");
  facePage(faceForEmotion("love"), false, "I like you too!", "face-love");
  facePage(F_NEUTRAL, true, "(blink)", "face-blink");
  puts("ok");
}
