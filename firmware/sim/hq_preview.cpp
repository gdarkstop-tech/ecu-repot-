// Renders the colour (3.5" ILI9488, 480 x 320) screens with the firmware's own drawing code and
// game logic, to PPM files that render_hq.py turns into PNGs:
//
//   make hq      -> docs/media/hq/*.png and docs/media/hq_screens.png
//
// These are exact renders of what the firmware draws into its frame buffer. They are not photos
// of the physical screen (colours on a real panel differ slightly).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

#include "chess.h"
#include "pong.h"
#include "snake.h"
#include "ui_games.h"
#include "ui_pad.h"
#include "xo.h"

using namespace games;

static std::string g_dir;
static std::vector<uint8_t> g_buf(ui::kW * ui::kH * 3);

static void save(const char* name) {
  std::string path = g_dir + "/" + name + ".ppm";
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) {
    fprintf(stderr, "cannot write %s\n", path.c_str());
    return;
  }
  fprintf(f, "P6 %d %d 255\n", ui::kW, ui::kH);
  fwrite(g_buf.data(), 1, g_buf.size(), f);
  fclose(f);
  printf("  %s\n", path.c_str());
}

static void playSan(chess::ChessGame& g, const char* const* moves, int n) {
  for (int i = 0; i < n; i++) {
    chess::Move list[chess::kMaxMoves];
    int k = g.pos().legalMoves(list);
    bool ok = false;
    for (int j = 0; j < k && !ok; j++) {
      char s[8];
      chess::toSan(g.pos(), list[j], s, sizeof(s));
      if (strcmp(s, moves[i]) == 0) ok = g.play(list[j]);
    }
    if (!ok) fprintf(stderr, "move %s not legal\n", moves[i]);
  }
}

int main(int argc, char** argv) {
  g_dir = argc > 1 ? argv[1] : ".";
  gfx::Canvas c(g_buf.data(), ui::kW, ui::kH);
  ui::PlayerInfo vsBmo;
  vsBmo.vsBmo = true;
  vsBmo.level = Difficulty::Medium;

  // ---- menu
  ui::MenuItem items[4] = {{"XO", "1-2 players", 0}, {"Chess", "1-2 players", 1},
                           {"Snake", "Eat and grow", 2}, {"Pong", "1-2 players", 3}};
  ui::drawGameMenu(c, items, 4, 1);
  save("01_menu");

  // ---- XO
  Xo xo;
  xo.reset();
  xo.scoreX = 2, xo.scoreO = 1, xo.draws = 1;
  xo.play(4), xo.play(0), xo.play(2), xo.play(6);
  xo.setCursor(3);
  ui::drawXo(c, xo, vsBmo);
  save("02_xo_play");
  xo.play(3);  // O to move... BMO blocks? Make X win for the picture:
  xo.reset();
  xo.play(0), xo.play(4), xo.play(1), xo.play(8), xo.play(2);
  ui::drawXo(c, xo, vsBmo);
  save("03_xo_win");

  // ---- chess
  chess::ChessGame cg;
  cg.newGame();
  const char* opening[] = {"e4", "e5", "Nf3", "Nc6", "Bc4", "Bc5", "c3", "Nf6", "d4", "exd4", "cxd4", "Bb4+"};
  playSan(cg, opening, 12);
  ui::ChessUi cu;
  cu.selected = chess::squareOf(1, 0);  // b1 knight: blocks the check
  cu.cursor = chess::squareOf(2, 2);
  ui::drawChess(c, cg, cu, vsBmo);
  save("04_chess_play");

  chess::ChessGame mate;
  mate.newGame();
  const char* scholar[] = {"e4", "e5", "Qh5", "Nc6", "Bc4", "Nf6", "Qxf7#"};
  playSan(mate, scholar, 7);
  ui::ChessUi none;
  ui::drawChess(c, mate, none, vsBmo);
  save("05_chess_mate");

  chess::ChessGame promo;
  promo.newGame();
  const char* race[] = {"a4", "b5", "axb5", "a6", "bxa6", "Bb7", "axb7", "Nc6"};
  playSan(promo, race, 8);
  ui::ChessUi pu;
  pu.selected = chess::squareOf(1, 6);
  pu.promoting = true;
  pu.promoChoice = 0;
  ui::PlayerInfo twoPlayers;
  twoPlayers.vsBmo = false;
  twoPlayers.name1 = "Omar";
  twoPlayers.name2 = "Lina";
  ui::drawChess(c, promo, pu, twoPlayers);
  save("06_chess_promotion");

  // ---- snake
  Snake sn;
  sn.reset(22, 13, 7);
  // A careful autopilot (preview only): head for the food, never into a wall or the body.
  auto safe = [&](Snake::Dir d) {
    Snake::Cell h = sn.segment(0);
    if (d == Snake::Dir::Up) h.y--;
    if (d == Snake::Dir::Down) h.y++;
    if (d == Snake::Dir::Left) h.x--;
    if (d == Snake::Dir::Right) h.x++;
    if (h.x < 0 || h.y < 0 || h.x >= sn.width() || h.y >= sn.height()) return -1;
    for (int i = 0; i < sn.length() - 1; i++)
      if (sn.segment(i) == h) return -1;
    Snake::Cell f = sn.food();
    return 100 - (abs(f.x - h.x) + abs(f.y - h.y));
  };
  while (!sn.over() && sn.length() < 16) {
    Snake::Dir best = sn.dir();
    int bestScore = -2;
    for (int d = 0; d < 4; d++) {
      int s = safe((Snake::Dir)d);
      if (s > bestScore) bestScore = s, best = (Snake::Dir)d;
    }
    sn.turn(best);
    sn.update(sn.stepMs());
  }
  sn.best = 180;
  ui::drawSnake(c, sn);
  save("07_snake_play");
  for (int step = 0; step < 400 && !sn.over(); step++) {
    sn.turn(Snake::Dir::Up);
    sn.update(sn.stepMs());
  }
  ui::drawSnake(c, sn);
  save("08_snake_over");

  // ---- pong
  Pong pg;
  pg.reset(true, Difficulty::Medium, 3);
  pg.serve();
  for (int t = 0; t < 2600; t += 16) pg.update(16, (pg.ballY() > pg.paddleY(0)) ? 0.9f : -0.9f, 0);
  ui::drawPong(c, pg, vsBmo);
  save("09_pong_play");

  // ---- controller check
  ui::PadView pv;
  pv.connected[0] = true;
  pv.battery[0] = 80;
  pv.rssi[0] = -58;
  pv.state.connected = true;
  pv.state.lx = -0.55f, pv.state.ly = 0.7f, pv.state.rx = 0.2f, pv.state.ry = -0.1f;
  pv.state.lt = 0.25f, pv.state.rt = 0.8f;
  pv.state.buttons = robot::kPadA | robot::kPadRB | robot::kPadUp;
  pv.rate = 62;
  pv.maxGapMs = 34;
  pv.wheels.left = 0.31f, pv.wheels.right = 0.62f;
  pv.safety = "driving (simulated)";
  pv.range = "clear";
  pv.rangeMm = 742;
  ui::drawPadScreen(c, pv);
  save("10_controller");
  return 0;
}
