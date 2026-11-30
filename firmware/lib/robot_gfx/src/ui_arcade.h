// Draws BMO's arcade (games/arcade.h) on the 3.5" colour screen: whatever the arcade is doing
// (menu page 1 or 2, game setup, a game, the pause menu, stats) becomes one 480 x 320 frame.
#pragma once
#include "arcade.h"
#include "ui_games.h"

namespace ui {

void drawArcade(Canvas& c, const games::Arcade& a);
void drawStats(Canvas& c, const games::Arcade& a);
void drawPauseOverlay(Canvas& c, int choice);

}  // namespace ui
