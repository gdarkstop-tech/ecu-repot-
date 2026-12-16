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
  puts("ok");
}
