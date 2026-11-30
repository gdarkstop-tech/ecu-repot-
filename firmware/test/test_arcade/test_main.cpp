// The arcade shell driven like a real controller: menus, pages, setup, every playable game,
// BMO's turns, pause, results and stats. No display involved.
#include <string.h>
#include <unity.h>

#include "arcade.h"

using namespace games;

void setUp() {}
void tearDown() {}

static Arcade A;  // ~30 KB (chess): kept off the stack, as on the robot

static PadIn pad(uint32_t pressed = 0, uint32_t held = 0) {
  PadIn p;
  p.connected = true;
  p.pressed = pressed;
  p.held = held | pressed;
  return p;
}
static void tap(uint32_t btn, uint32_t ms = 16) {  // press, then release on the next frame
  A.update(ms, pad(btn), PadIn());
  A.update(ms, pad(), PadIn());
}
static void wait(uint32_t ms) {
  for (uint32_t t = 0; t < ms; t += 16) A.update(16, pad(), PadIn());
}

void test_menu_navigation_pages_and_soon_games() {
  A.begin(1);
  TEST_ASSERT_EQUAL((int)View::Menu, (int)A.view());
  TEST_ASSERT_EQUAL(0, A.selected());  // Chess
  tap(kBtnRight), tap(kBtnRight), tap(kBtnRight);
  TEST_ASSERT_EQUAL(3, A.selected());  // 4 in a Row
  tap(kBtnRight);                      // off the right edge -> page 2, first tile
  TEST_ASSERT_EQUAL(1, A.page());
  TEST_ASSERT_EQUAL((int)GameId::Rps, A.selected());
  tap(kBtnLeft);  // and back
  TEST_ASSERT_EQUAL(3, A.selected());
  tap(kBtnDown);
  TEST_ASSERT_EQUAL(7, A.selected());  // Blocks (bottom row)
  tap(kBtnX);                          // page 2, same row
  TEST_ASSERT_EQUAL((int)GameId::SnakeDuel, A.selected());
  tap(kBtnX);
  TEST_ASSERT_EQUAL(6, A.selected());
  tap(kBtnA);  // Simon Says is not ready yet: stays in the menu
  TEST_ASSERT_EQUAL((int)View::Menu, (int)A.view());
  tap(kBtnY);
  TEST_ASSERT_EQUAL((int)View::Stats, (int)A.view());
  tap(kBtnB);
  TEST_ASSERT_EQUAL((int)View::Menu, (int)A.view());
  tap(kBtnB);
  TEST_ASSERT_TRUE(A.takeExitRequest());
  TEST_ASSERT_FALSE(A.takeExitRequest());
}

void test_held_direction_repeats() {
  A.begin(1);
  A.update(16, pad(kBtnRight), PadIn());  // press (1 step)
  for (int t = 0; t < 320 + 110 + 50; t += 10) A.update(10, pad(0, kBtnRight), PadIn());  // repeats at 320, 430 ms
  A.update(16, pad(), PadIn());
  TEST_ASSERT_EQUAL(3, A.selected());  // 1 + 2 repeats
}

static void openGame(GameId g, int setupChoice, Difficulty level = Difficulty::Medium) {
  A.begin(5);
  int idx = (int)g;
  if (idx >= kPage1) tap(kBtnX), idx -= kPage1;  // page 2 (3 columns)
  int cols = (int)g >= kPage1 ? 3 : 4;
  for (int r = 0; r < idx / cols; r++) tap(kBtnDown);
  for (int c = 0; c < idx % cols; c++) tap(kBtnRight);
  TEST_ASSERT_EQUAL((int)g, A.selected());
  tap(kBtnA);
  TEST_ASSERT_EQUAL((int)View::Setup, (int)A.view());
  for (int i = 0; i < setupChoice; i++) tap(kBtnDown);
  if (setupChoice == 2) {  // set the level, then back up to "Play solo"
    while (A.level() != level) tap(kBtnRight);
    if (level == Difficulty::Easy)
      while (A.level() != level) tap(kBtnLeft);
    tap(kBtnDown);
  }
  tap(kBtnA);
  TEST_ASSERT_EQUAL((int)View::Play, (int)A.view());
  TEST_ASSERT_EQUAL((int)g, (int)A.current());
}

void test_xo_against_bmo_hard_is_never_lost_and_counts_stats() {
  A.begin(5);
  tap(kBtnRight);  // XO
  tap(kBtnA);
  tap(kBtnDown), tap(kBtnDown);       // BMO's level row
  tap(kBtnRight);                     // Medium -> Hard
  TEST_ASSERT_EQUAL((int)Difficulty::Hard, (int)A.level());
  tap(kBtnDown);                      // wraps to "Play solo"
  tap(kBtnA);
  TEST_ASSERT_TRUE(A.vsBmo());
  for (int moves = 0; moves < 9 && !A.xo().over(); moves++) {
    if (A.xo().turn() == Mark::X) {
      int target = 0;
      while (A.xo().at(target) != Mark::None) target++;  // the child takes the first free cell
      while (A.xo().cursor() != target) tap(A.xo().cursor() % 3 < target % 3 ? kBtnRight : A.xo().cursor() % 3 > target % 3 ? kBtnLeft : A.xo().cursor() / 3 < target / 3 ? kBtnDown : kBtnUp);
      tap(kBtnA);
    } else {
      TEST_ASSERT_TRUE(A.bmoThinking() || A.xo().turn() == Mark::O);
      wait(Arcade::kBmoThinkMs + 50);  // BMO answers after a short pause
    }
  }
  TEST_ASSERT_TRUE(A.xo().over());
  TEST_ASSERT_NOT_EQUAL((int)Mark::X, (int)A.xo().winner());
  wait(32);
  TEST_ASSERT_EQUAL(1, A.stats(GameId::Xo).played);
  TEST_ASSERT_EQUAL(0, A.stats(GameId::Xo).won);
  tap(kBtnA);  // again
  TEST_ASSERT_EQUAL((int)View::Play, (int)A.view());
  TEST_ASSERT_EQUAL(2, A.stats(GameId::Xo).played);
}

void test_pause_resume_restart_and_back_to_menu() {
  openGame(GameId::Snake, 0);
  int x0 = A.snake().segment(0).x;
  wait(400);
  TEST_ASSERT_TRUE(A.snake().segment(0).x > x0);
  tap(kBtnMenu);
  TEST_ASSERT_EQUAL((int)View::Pause, (int)A.view());
  int frozen = A.snake().segment(0).x;
  wait(1000);
  TEST_ASSERT_EQUAL(frozen, A.snake().segment(0).x);  // nothing moves while paused
  tap(kBtnA);                                         // resume
  TEST_ASSERT_EQUAL((int)View::Play, (int)A.view());
  tap(kBtnMenu), tap(kBtnDown), tap(kBtnA);  // restart
  TEST_ASSERT_EQUAL((int)View::Play, (int)A.view());
  TEST_ASSERT_EQUAL(3, A.snake().length());
  tap(kBtnMenu), tap(kBtnDown), tap(kBtnDown), tap(kBtnA);  // main menu
  TEST_ASSERT_EQUAL((int)View::Menu, (int)A.view());
}

void test_chess_pick_drop_and_bmo_answers() {
  openGame(GameId::Chess, 0);
  // cursor starts on e2: pick the pawn, move up twice, drop on e4
  tap(kBtnA);
  TEST_ASSERT_EQUAL(0x14, A.chessCursor().selected);
  tap(kBtnUp), tap(kBtnUp);
  tap(kBtnA);
  TEST_ASSERT_EQUAL(1, A.chess().moveCount());
  TEST_ASSERT_EQUAL_STRING("e4", A.chess().san(0));
  wait(Arcade::kBmoThinkMs + 100);
  TEST_ASSERT_EQUAL(2, A.chess().moveCount());  // BMO replied as black
  TEST_ASSERT_EQUAL((int)chess::White, (int)A.chess().pos().side());
}

void test_four_two_players_share_one_controller() {
  openGame(GameId::Four, 1);  // play with a friend
  TEST_ASSERT_TRUE(A.twoPlayers());
  for (int i = 0; i < 4; i++) {  // yellow column 3, red column 4 ... yellow wins vertically
    tap(kBtnA);                   // yellow drops at the cursor (column 3)
    if (A.four().over()) break;
    tap(kBtnRight), tap(kBtnA), tap(kBtnLeft);  // red drops in column 4
  }
  TEST_ASSERT_EQUAL(Four::Yellow, A.four().winner());
  wait(32);
  tap(kBtnDown), tap(kBtnA);  // "Main menu"
  TEST_ASSERT_EQUAL((int)View::Menu, (int)A.view());
}

void test_memory_and_pong_run_from_the_controller() {
  openGame(GameId::Memory, 0);
  tap(kBtnA);
  tap(kBtnRight);
  tap(kBtnA);
  TEST_ASSERT_EQUAL(1, A.memory().moves());
  wait(2000);
  TEST_ASSERT_TRUE(A.memory().elapsedMs() >= 1900);  // the timer runs while playing

  openGame(GameId::Pong, 0);
  TEST_ASSERT_TRUE(A.pong().vsBmo());
  float y0 = A.pong().paddleY(0);
  for (int t = 0; t < 500; t += 16) A.update(16, pad(0, kBtnUp), PadIn());
  TEST_ASSERT_TRUE(A.pong().paddleY(0) < y0);  // the D-pad moves the paddle up
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_menu_navigation_pages_and_soon_games);
  RUN_TEST(test_held_direction_repeats);
  RUN_TEST(test_xo_against_bmo_hard_is_never_lost_and_counts_stats);
  RUN_TEST(test_pause_resume_restart_and_back_to_menu);
  RUN_TEST(test_chess_pick_drop_and_bmo_answers);
  RUN_TEST(test_four_two_players_share_one_controller);
  RUN_TEST(test_memory_and_pong_run_from_the_controller);
  return UNITY_END();
}
