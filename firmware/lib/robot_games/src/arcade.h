// Arcade: BMO's mini-games shell, independent of any display or hardware.
//
// It owns every game and all the screen state (menu pages, game setup, playing, pause, stats),
// takes the controllers' input once per frame and runs the games and BMO's turns. A screen
// (the 3.5" colour ILI9488, or the 1.3" SH1106 OLED for now) only READS this state and draws it,
// so the same games run unchanged on either display, on the robot and in the PC tests.
//
//   Menu   : D-pad / left stick = choose, A = open, X = other page, Y = stats, B = leave games
//   Setup  : up/down = Play solo / Play with friend / BMO's level, left/right = level, A = start
//   Playing: each game's controls; Menu (or B where B has no other use) = pause
//   Pause  : Resume / Restart / Main menu
//
// Two controllers: player 2 uses controller 2 when it is connected, otherwise both players share
// controller 1 ("pass the controller").
#pragma once
#include <stdint.h>

#include "chess.h"
#include "four.h"
#include "game_rng.h"
#include "memory.h"
#include "pong.h"
#include "snake.h"
#include "xo.h"

namespace games {

// Button bits: the same values as robot::PadButton (gamepad.h), checked where they are joined.
enum : uint32_t {
  kBtnA = 1u << 0, kBtnB = 1u << 1, kBtnX = 1u << 2, kBtnY = 1u << 3, kBtnLB = 1u << 4, kBtnRB = 1u << 5,
  kBtnMenu = 1u << 8, kBtnView = 1u << 9, kBtnUp = 1u << 12, kBtnDown = 1u << 13, kBtnLeft = 1u << 14,
  kBtnRight = 1u << 15
};
constexpr uint32_t kDirMask = kBtnUp | kBtnDown | kBtnLeft | kBtnRight;

struct PadIn {
  bool connected = false;
  uint32_t pressed = 0;  // buttons that went down this frame
  uint32_t held = 0;     // buttons down now
  float lx = 0, ly = 0;  // left stick -1..1 (+ly = pushed away = up)
};

enum class GameId : uint8_t {
  Chess, Xo, Snake, Four, Pong, Bricks, Simon, Blocks,       // page 1
  Rps, Reaction, Memory, Checkers, Tanks, SnakeDuel,         // page 2
  kCount
};
constexpr int kGames = (int)GameId::kCount;
constexpr int kPage1 = 8;  // games on the first menu page

struct GameInfo {
  const char* title;
  const char* subtitle;
  bool vsBmo;    // can be played against BMO
  bool twoPlay;  // two players on one robot
  bool ready;    // playable in this build (others are shown as "Soon")
};
const GameInfo& gameInfo(GameId g);

enum class View : uint8_t { Menu, Setup, Play, Pause, Stats };

struct ChessCursor {
  int cursor = 0x14;  // e2
  int selected = -1;
  bool promoting = false;
  int promoChoice = 0;  // 0 Q, 1 R, 2 B, 3 N
  int promoFrom = -1, promoTo = -1;
};

struct GameStats {
  uint16_t played = 0, won = 0;  // won = the player beat BMO (or finished a solo game)
  int32_t best = 0;              // snake: top score; memory: fewest moves (0 = none yet)
};

class Arcade {
 public:
  static constexpr uint32_t kRepeatDelayMs = 320, kRepeatEveryMs = 110, kBmoThinkMs = 550;

  void begin(uint32_t seed = 1);
  void update(uint32_t ms, const PadIn& p1, const PadIn& p2);
  bool takeExitRequest();  // B on the menu: the robot leaves the games (true once)

  // ---- what the screens draw
  View view() const { return view_; }
  int selected() const { return sel_; }           // index of the highlighted game (0..kGames-1)
  int page() const { return sel_ < kPage1 ? 0 : 1; }
  GameId current() const { return game_; }
  int setupChoice() const { return setupChoice_; }  // 0 solo, 1 friend, 2 level
  Difficulty level() const { return level_; }
  bool twoPlayers() const { return twoPlayers_; }
  bool vsBmo() const { return !twoPlayers_ && gameInfo(game_).vsBmo; }
  int pauseChoice() const { return pauseChoice_; }  // 0 resume, 1 restart, 2 menu
  bool bmoThinking() const { return thinking_; }
  uint32_t viewMs() const { return viewMs_; }       // time in the current view (animations)
  uint32_t frame() const { return frame_; }
  bool paused() const { return view_ == View::Pause; }
  const GameStats& stats(GameId g) const { return stats_[(int)g]; }
  void setStats(GameId g, const GameStats& s) { stats_[(int)g] = s; }  // loaded from storage

  const Xo& xo() const { return xo_; }
  const chess::ChessGame& chess() const { return chess_; }
  const ChessCursor& chessCursor() const { return chessUi_; }
  const Snake& snake() const { return snake_; }
  bool snakePaused() const { return snakePaused_; }
  const Pong& pong() const { return pong_; }
  const Four& four() const { return four_; }
  int fourOverChoice() const { return fourChoice_; }
  const Memory& memory() const { return memory_; }

 private:
  uint32_t dirEvents(int pad, const PadIn& p, uint32_t ms);
  void setView(View v);
  void menuInput(uint32_t dirs, uint32_t pressed);
  void setupInput(uint32_t dirs, uint32_t pressed);
  void pauseInput(uint32_t dirs, uint32_t pressed);
  void startGame();
  void play(uint32_t ms, const PadIn* pads, const uint32_t* dirs);
  void playChess(const PadIn& p, uint32_t dirs);
  void bmo(uint32_t ms);
  void recordResult();
  bool isBmoTurn() const;
  int humanPadFor(int player, const PadIn* pads) const;

  View view_ = View::Menu;
  int sel_ = 0, setupChoice_ = 0, pauseChoice_ = 0, fourChoice_ = 0;
  GameId game_ = GameId::Chess;
  Difficulty level_ = Difficulty::Medium;
  bool twoPlayers_ = false, thinking_ = false, recorded_ = false, exit_ = false;
  uint32_t thinkMs_ = 0, viewMs_ = 0, frame_ = 0;
  uint32_t lastDirs_[2] = {0, 0}, repeatMs_[2] = {0, 0};
  uint32_t seed_ = 1;
  Rng rng_;
  GameStats stats_[kGames];

  Xo xo_;
  chess::ChessGame chess_;
  ChessCursor chessUi_;
  Snake snake_;
  bool snakePaused_ = false;
  Pong pong_;
  Four four_;
  Memory memory_;
};

}  // namespace games
