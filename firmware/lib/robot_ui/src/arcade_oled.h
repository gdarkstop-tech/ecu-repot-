// BMO's arcade on the 1.3" SH1106 OLED (128 x 64, one colour): a simplified version of the
// colour screens, drawn from the same games::Arcade state (menus, setup, every playable game,
// pause, stats). Pure U8g2 drawing, so the PC simulator renders exactly what the OLED shows.
#pragma once
#include <clib/u8g2.h>

#include "arcade.h"

namespace robot {

void drawArcadeOled(u8g2_t* g, const games::Arcade& a);

}  // namespace robot
