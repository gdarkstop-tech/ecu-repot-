// Colour game screens for the 3.5" screen (480 x 320). Each function draws one complete frame of
// a game from its state (games/*.h) plus what the screen needs to know (cursor, who is playing).
// Drawing is idempotent, so the robot may redraw only a changed band and get the same pixels.
#pragma once
#include "chess.h"
#include "four.h"
#include "memory.h"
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

// ---- menu and game setup
struct MenuItem {
  const char* title;
  int icon;      // GameIcon
  Color accent;  // the game's colour
  bool ready;    // false: shown as "Soon"
};
// The robot's games in menu order (games::GameId): page 1 = the first 8, page 2 = the last 6.
// `ready` here is only the look; the arcade decides what is playable (games::gameInfo).
constexpr int kGameCount = 14;
extern const MenuItem kGames[kGameCount];
void drawGameMenu(Canvas& c, const MenuItem* items, int count, int selected);       // page 1 (4 x 2)
void drawGameMenuPage2(Canvas& c, const MenuItem* items, int count, int selected);  // page 2 (3 x 2)

struct SetupView {
  const char* title;
  const char* subtitle;
  int icon;
  Color accent;
  int selected = 0;  // 0 play solo, 1 play with a friend, 2 BMO's level
  games::Difficulty level = games::Difficulty::Medium;
  bool friendOption = true;  // "Play with friend" offered
  bool levelOption = true;   // BMO's level offered (games against BMO)
};
void drawGameSetup(Canvas& c, const SetupView& v);

// ---- games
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
// Four in a Row: player 1 = Yellow, BMO / player 2 = Red.
void drawFour(Canvas& c, const games::Four& g, const PlayerInfo& who, int overChoice = 0);
void drawMemory(Canvas& c, const games::Memory& g);

}  // namespace ui
