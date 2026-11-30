// Colour game screens for the 3.5" screen (480 x 320). Each function draws one complete frame of
// a game from its state (games/*.h) plus what the screen needs to know (cursor, who is playing).
// Drawing is idempotent, so the robot may redraw only a changed band and get the same pixels.
#pragma once
#include "chess.h"
#include "pong.h"
#include "snake.h"
#include "ui_theme.h"
#include "xo.h"

namespace ui {

struct PlayerInfo {
  const char* name1 = "You";
  const char* name2 = "BMO";
  bool vsBmo = true;
  games::Difficulty level = games::Difficulty::Medium;
  bool bmoThinking = false;
};
const char* levelName(games::Difficulty d);

void drawXo(Canvas& c, const games::Xo& g, const PlayerInfo& who, uint32_t animMs = 0);

struct ChessUi {
  int cursor = -1;        // 0x88 square under the cursor (-1 none)
  int selected = -1;      // picked-up piece (-1 none)
  bool flip = false;      // draw from black's side
  bool promoting = false; // promotion picker shown
  int promoChoice = 0;    // 0 Q, 1 R, 2 B, 3 N
};
void drawChess(Canvas& c, const games::chess::ChessGame& g, const ChessUi& ui, const PlayerInfo& who);

void drawSnake(Canvas& c, const games::Snake& g, bool paused = false);
void drawPong(Canvas& c, const games::Pong& g, const PlayerInfo& who);

// Game picker: the playable games as cards; `selected` is highlighted.
struct MenuItem {
  const char* title;
  const char* subtitle;
  int icon;  // 0 XO, 1 chess, 2 snake, 3 pong
};
void drawGameMenu(Canvas& c, const MenuItem* items, int count, int selected);

}  // namespace ui
