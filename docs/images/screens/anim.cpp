// Animation frames drawn with BMO's own Games.h / Face.h code (same fake screen as shots.cpp),
// turned into the GIFs in anim/ (used by docs/presentation/BMO_Presentation.pptx).
// From docs/images/screens:
//   mkdir -p frames && cd frames && mkdir -p face faces pong xo c4
//   g++ -std=c++17 -O1 -I ../inc -I .. -I ../../../../firmware/arduino ../anim.cpp -o anim && ./anim
//   for d in face faces pong xo c4; do mkdir -p png_$d; node ../render.js $d png_$d; done
//   python3 ../anim_gifs.py      (writes ../anim/*.gif)
#define BMO_ARABIC_TEXT 0
#include "shim.h"
#include "BMO/BmoLogic.h"
#include "BMO/Games.h"
#include "BMO/Face.h"
#include <fstream>
#include <string>
#include <cstdio>

static std::ofstream times;
static int frameNo = 0;
static std::string dir;
static void begin(const char* d) { dir = d; frameNo = 0; times.close(); times.open(dir + "/times.txt"); }
static void save(int ms) {
  char n[64]; snprintf(n, sizeof n, "/f%03d.svg", frameNo++);
  std::ofstream f(dir + n);
  f << "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 480 320' width='960' height='640'>" << tft.out.str() << "</svg>";
  tft.reset();
  times << ms << "\n";
}
static void drawG(int ms) { gameFull = gameDirty = true; drawGame(); save(ms); }
static void face(int f, bool closed, const char* msg, int ms, int talk = -1, int cloud = 0) {
  tft.fillScreen(MINT);
  label(12, 10, "BMO", 2, INK);
  faceTitle = TextSlot(); faceTitle.place(300, 10, 2); faceShown = FaceLook{};
  faceSet(FaceLook{f, closed, talk, cloud});
  msgCount = 0;
  msgShow(msg);
  save(ms);
}
static void think(int cycles) {  // the thought cloud grows, as on the robot (a step every 450 ms)
  for (int c = 0; c < cycles; c++)
    for (int k = 1; k <= 3; k++) face(F_THINKING, false, "Thinking...", 450, -1, k);
}
static void say(int f, const char* text, int ms) {  // the mouth follows the voice
  static const int lv[] = {1, 3, 2, 0, 2, 3, 1, 2, 0, 3, 2, 1};
  for (int t = 0, k = 0; t < ms; t += 110, k++) face(f, false, text, 110, lv[k % 12]);
}

int main() {
  palette();
  std::srand(7);
  // ---- a conversation, as the face page shows it
  begin("face");
  // V21: you just talk (the screen does not change while you speak), BMO thinks (cloud), then
  // answers with the mood that fits your words while its mouth moves with the voice.
  const char* idle = "Just talk to me! (Talk = mute)";
  face(F_NEUTRAL, false, idle, 1400);
  face(F_NEUTRAL, true, idle, 130);
  face(F_NEUTRAL, false, idle, 1600);
  think(2);
  const char* a1 = "Volcanoes are openings in the Earth's crust where hot magma comes out.";
  say(faceForEmotion("curious"), a1, 2400);
  face(faceForEmotion("curious"), false, a1, 1100);
  think(1);
  const char* a2 = "I'm really sorry your dog is sick. Tell a grown-up so a vet can help.";
  say(faceForEmotion("sad"), a2, 2200);
  face(faceForEmotion("sad"), false, a2, 1100);
  think(1);
  const char* a3 = "Wow, you won the race? That's amazing!";
  say(faceForEmotion("surprised"), a3, 1800);
  face(faceForEmotion("surprised"), false, a3, 1100);
  face(F_MUTED, false, "Muted: press Talk to listen again", 1600);

  // ---- every face in the gallery (one second each)
  begin("faces");
  const char* names[] = {"happy", "laughing", "love", "surprised", "confused", "sleepy", "excited", "wink", "proud", "silly", "cool", "sad"};
  for (auto n : names) face(faceForEmotion(n), false, n, 700);

  // ---- Ping Pong: you (left stick) vs BMO; now and then you stop moving and BMO scores
  begin("pong");
  resetGame(G_PONG, 1);
  pongServe = true;
  PadState p; p.valid = true;
  drawG(400);
  for (int i = 0; i < 260 && !winner; i++) {
    fakeMillis += 90;
    bool lazy = (i / 45) % 2 == 1;
    int err = ballY - paddle[0];
    p.y = lazy ? 0 : err > 6 ? 32000 : err < -6 ? -32000 : 0;
    realGame(p, 0);
    if (!pongServe) { drawG(600); fakeMillis += 90; realGame(p, PA); }
    drawG(90);
  }
  drawG(1200);

  // ---- XO: you (X) play perfectly against BMO on Hard -> a draw
  begin("xo");
  resetGame(G_XO, 2);
  drawG(700);
  auto walk = [&](int target, int cols) {
    while (cursor != target) {
      int dx = (target % cols) - (cursor % cols), dy = cols == 3 ? (target / 3) - (cursor / 3) : 0;
      gameMove(dx > 0 ? 1 : dx < 0 ? -1 : 0, dx ? 0 : (dy > 0 ? 1 : -1), false);
      drawG(240);
    }
    gameMove(0, 0, true);
    drawG(550);
  };
  int pref[] = {4, 0, 2, 6, 8, 1, 3, 5, 7};
  while (!winner) {
    int best = -1000, choice = -1;
    for (int i : pref) {
      if (board[i]) continue;
      board[i] = 1;
      int s = -xoSearch(board, 2, 9);
      board[i] = 0;
      if (s > best) best = s, choice = i;
    }
    walk(choice, 3);
    if (winner) break;
    fakeMillis += 400; botMove(); drawG(800);
  }
  drawG(2600);

  // ---- 4 in a Row: you against BMO (Normal: it blocks your winning drops)
  begin("c4");
  resetGame(G_CONNECT4, 1);
  drawG(700);
  auto wins = [&](int c, int who) { int i = dropRow(c); if (i < 0) return false; board[i] = who; bool w = lineWinner(board, 7, 6, 4) == who; board[i] = 0; return w; };
  int cpref[] = {3, 2, 4, 1, 5, 0, 6};
  while (!winner) {
    int choice = -1;
    for (int c = 0; c < 7 && choice < 0; c++) if (wins(c, 1)) choice = c;
    for (int c = 0; c < 7 && choice < 0; c++) if (wins(c, 2)) choice = c;
    for (int c : cpref) {
      if (choice >= 0) break;
      int i = dropRow(c);
      if (i < 0) continue;
      board[i] = 1; bool gift = i >= 7 && wins(c, 2); board[i] = 0;
      if (!gift) choice = c;
    }
    if (choice < 0) for (int c : cpref) if (dropRow(c) >= 0) { choice = c; break; }
    walk(choice, 7);
    if (winner) break;
    fakeMillis += 400; botMove(); drawG(800);
  }
  drawG(2600);
  puts("ok");
}
