#include "arcade.h"

namespace games {

namespace {
const GameInfo kInfo[kGames] = {
    {"Chess", "Play BMO or a friend", true, true, true},
    {"Tic-Tac-Toe", "Classic XO game", true, true, true},
    {"Snake", "Eat, grow, survive", false, false, true},
    {"4 in a Row", "Line up four discs", true, true, true},
    {"Ping Pong", "First to seven", true, true, true},
    {"Bricks", "Break every brick", false, false, false},
    {"Simon Says", "Copy BMO's colours", false, false, false},
    {"Blocks", "Fill the lines", false, false, false},
    {"Rock Paper Scissors", "Best of five", true, true, false},
    {"Reaction Time", "How fast are you?", false, true, false},
    {"Memory Match", "Find the pairs", false, true, true},
    {"Checkers", "Jump them all", true, true, false},
    {"Tank Battle", "Two tanks, one arena", true, true, false},
    {"Snake Battle", "Two snakes, one apple", true, true, false},
};

int dirX(uint32_t d) { return (d & kBtnRight) ? 1 : (d & kBtnLeft) ? -1 : 0; }
int dirY(uint32_t d) { return (d & kBtnDown) ? 1 : (d & kBtnUp) ? -1 : 0; }
}  // namespace

const GameInfo& gameInfo(GameId g) { return kInfo[(int)g < kGames ? (int)g : 0]; }

void Arcade::begin(uint32_t seed) {
  seed_ = seed ? seed : 1;
  rng_.reseed(seed_);
  sel_ = 0;
  setView(View::Menu);
}

bool Arcade::takeExitRequest() {
  bool e = exit_;
  exit_ = false;
  return e;
}

void Arcade::setView(View v) {
  view_ = v;
  viewMs_ = 0;
}

// Direction "presses" from the D-pad or the left stick, repeating while held (menus, cursors).
uint32_t Arcade::dirEvents(int i, const PadIn& p, uint32_t ms) {
  uint32_t dirs = p.held & kDirMask;
  if (p.lx < -0.55f) dirs |= kBtnLeft;
  if (p.lx > 0.55f) dirs |= kBtnRight;
  if (p.ly > 0.55f) dirs |= kBtnUp;
  if (p.ly < -0.55f) dirs |= kBtnDown;
  uint32_t fresh = (dirs & ~lastDirs_[i]) | (p.pressed & kDirMask);
  if (dirs != lastDirs_[i]) {
    repeatMs_[i] = 0;
  } else if (dirs) {
    repeatMs_[i] += ms;
    if (repeatMs_[i] >= kRepeatDelayMs) {
      repeatMs_[i] -= kRepeatEveryMs;
      fresh |= dirs;
    }
  }
  lastDirs_[i] = dirs;
  return fresh;
}

void Arcade::update(uint32_t ms, const PadIn& p1, const PadIn& p2) {
  frame_++;
  viewMs_ += ms;
  PadIn pads[2] = {p1, p2};
  uint32_t dirs[2] = {dirEvents(0, p1, ms), dirEvents(1, p2, ms)};
  // menus answer to either controller
  uint32_t anyDirs = dirs[0] | dirs[1], anyPressed = p1.pressed | p2.pressed;
  switch (view_) {
    case View::Menu: menuInput(anyDirs, anyPressed); break;
    case View::Stats:
      if (anyPressed & (kBtnB | kBtnY | kBtnA)) setView(View::Menu);
      break;
    case View::Setup: setupInput(anyDirs, anyPressed); break;
    case View::Pause: pauseInput(anyDirs, anyPressed); break;
    case View::Play: play(ms, pads, dirs); break;
  }
}

void Arcade::menuInput(uint32_t dirs, uint32_t pressed) {
  if (pressed & kBtnB) {
    exit_ = true;
    return;
  }
  if (pressed & kBtnY) {
    setView(View::Stats);
    return;
  }
  if (pressed & kBtnX) {  // the other page, same row and (nearest) column
    if (sel_ < kPage1) {
      int c = sel_ % 4, r = sel_ / 4;
      sel_ = kPage1 + r * 3 + (c > 2 ? 2 : c);
    } else {
      int i = sel_ - kPage1;
      sel_ = (i / 3) * 4 + i % 3;
    }
    return;
  }
  // page 1: 4 x 2 grid; page 2: 3 x 2 grid
  bool p1 = sel_ < kPage1;
  int cols = p1 ? 4 : 3, base = p1 ? 0 : kPage1, n = p1 ? kPage1 : kGames - kPage1;
  int i = sel_ - base, x = i % cols, y = i / cols;
  int dx = dirX(dirs), dy = dirY(dirs);
  if (dx) {
    x += dx;
    if (x < 0) {  // off the left edge of page 2 -> page 1, and back
      if (!p1) {
        sel_ = (y == 0 ? 3 : 7);
        return;
      }
      x = 0;
    } else if (x >= cols) {
      if (p1) {
        sel_ = kPage1 + (y == 0 ? 0 : 3);
        return;
      }
      x = cols - 1;
    }
  }
  if (dy) y = (y + dy + 2) % 2;
  int j = y * cols + x;
  if (j < n) sel_ = base + j;
  if (pressed & kBtnA) {
    game_ = (GameId)sel_;
    if (!gameInfo(game_).ready) return;  // "Soon"
    setupChoice_ = 0;
    twoPlayers_ = false;
    setView(View::Setup);
  }
}

void Arcade::setupInput(uint32_t dirs, uint32_t pressed) {
  const GameInfo& info = gameInfo(game_);
  if (pressed & kBtnB) {
    setView(View::Menu);
    return;
  }
  int dy = dirY(dirs), dx = dirX(dirs);
  int maxChoice = info.vsBmo ? 2 : (info.twoPlay ? 1 : 0);
  if (dy) setupChoice_ = (setupChoice_ + dy + maxChoice + 1) % (maxChoice + 1);
  if (dx && setupChoice_ == 2) {
    int lv = (int)level_ + dx;
    level_ = (Difficulty)(lv < 0 ? 0 : lv > 2 ? 2 : lv);
  }
  if (pressed & kBtnA) {
    if (setupChoice_ == 2) {  // A on the level row: next level
      level_ = (Difficulty)(((int)level_ + 1) % 3);
      return;
    }
    twoPlayers_ = setupChoice_ == 1;
    startGame();
  }
}

void Arcade::startGame() {
  uint32_t seed = seed_ + frame_ * 2654435761u;
  thinking_ = false;
  thinkMs_ = 0;
  recorded_ = false;
  switch (game_) {
    case GameId::Xo: xo_.reset(xo_.nextFirst); break;
    case GameId::Chess:
      chess_.newGame();
      chessUi_ = ChessCursor();
      break;
    case GameId::Snake:
      snake_.reset(14, 14, seed);
      snakePaused_ = false;
      break;
    case GameId::Pong: pong_.reset(!twoPlayers_, level_, seed); break;
    case GameId::Four:
      four_.reset(four_.nextFirst);
      fourChoice_ = 0;
      break;
    case GameId::Memory: memory_.reset(twoPlayers_ ? 2 : 1, seed); break;
    default: return;
  }
  stats_[(int)game_].played++;
  setView(View::Play);
}

void Arcade::pauseInput(uint32_t dirs, uint32_t pressed) {
  if (pressed & (kBtnB | kBtnMenu)) {
    setView(View::Play);
    return;
  }
  int dy = dirY(dirs);
  if (dy) pauseChoice_ = (pauseChoice_ + dy + 3) % 3;
  if (pressed & kBtnA) {
    if (pauseChoice_ == 0) setView(View::Play);
    else if (pauseChoice_ == 1) startGame();
    else setView(View::Menu);
  }
}

bool Arcade::isBmoTurn() const {
  if (!vsBmo()) return false;
  switch (game_) {
    case GameId::Xo: return !xo_.over() && xo_.turn() == Mark::O;
    case GameId::Chess: return !chess_.over() && chess_.pos().side() == chess::Black && !chessUi_.promoting;
    case GameId::Four: return !four_.over() && four_.turn() == Four::Red;
    default: return false;  // pong: BMO plays inside the game's own update
  }
}

// Which controller a player uses: their own when connected, otherwise controller 1 (shared).
int Arcade::humanPadFor(int player, const PadIn* pads) const {
  return (player == 2 && pads[1].connected) ? 1 : 0;
}

void Arcade::recordResult() {
  if (recorded_) return;
  recorded_ = true;
  GameStats& s = stats_[(int)game_];
  bool humanWon = false;
  switch (game_) {
    case GameId::Xo: humanWon = xo_.winner() == Mark::X; break;
    case GameId::Chess: {
      chess::Result r = chess_.result();
      humanWon = r == chess::Result::WhiteMates || r == chess::Result::BlackResigned || r == chess::Result::BlackTimeout;
      break;
    }
    case GameId::Four: humanWon = four_.winner() == Four::Yellow; break;
    case GameId::Pong: humanWon = pong_.winner() == 0; break;
    case GameId::Snake:
      if (snake_.score() > s.best) s.best = snake_.score();
      humanWon = snake_.won();
      break;
    case GameId::Memory:
      if (s.best == 0 || memory_.moves() < s.best) s.best = memory_.moves();
      humanWon = true;
      break;
    default: break;
  }
  if (humanWon) s.won++;
}

void Arcade::bmo(uint32_t ms) {
  if (!isBmoTurn()) {
    thinking_ = false;
    thinkMs_ = 0;
    return;
  }
  thinking_ = true;
  thinkMs_ += ms;
  if (thinkMs_ < kBmoThinkMs) return;  // a short pause so BMO's move can be seen coming
  thinking_ = false;
  thinkMs_ = 0;
  switch (game_) {
    case GameId::Xo: xo_.play(xo_.bestMove(level_, rng_)); break;
    case GameId::Four: four_.drop(four_.bestMove(level_, rng_)); break;
    case GameId::Chess: {
      chess::Position& p = const_cast<chess::Position&>(chess_.pos());  // search restores it exactly
      chess::SearchResult r = chess::search(p, chess::limitsFor(level_), rng_);
      chess_.play(r.best);
      break;
    }
    default: break;
  }
}

void Arcade::playChess(const PadIn& p, uint32_t dirs) {
  using namespace chess;
  ChessCursor& u = chessUi_;
  if (u.promoting) {
    u.promoChoice = (u.promoChoice + dirX(dirs) + 4) % 4;
    if (p.pressed & kBtnA) {
      const int8_t opts[4] = {Queen, Rook, Bishop, Knight};
      chess_.play(u.promoFrom, u.promoTo, opts[u.promoChoice]);
      u.promoting = false;
      u.selected = -1;
    } else if (p.pressed & kBtnB) {
      u.promoting = false;
    }
    return;
  }
  // cursor on the 0x88 board (up = towards rank 8 for white)
  int f = fileOf(u.cursor) + dirX(dirs), r = rankOf(u.cursor) - dirY(dirs);
  f = f < 0 ? 0 : f > 7 ? 7 : f;
  r = r < 0 ? 0 : r > 7 ? 7 : r;
  u.cursor = squareOf(f, r);
  if (p.pressed & kBtnA) {
    const Position& pos = chess_.pos();
    int8_t pc = pos.at(u.cursor);
    bool own = pc && ((pc > 0) == (pos.side() == White));
    if (own) {
      u.selected = u.selected == u.cursor ? -1 : u.cursor;
    } else if (u.selected >= 0) {
      Move list[kMaxMoves];
      int n = movesFrom(pos, u.selected, list);
      for (int i = 0; i < n; i++) {
        if (list[i].to != u.cursor) continue;
        if (list[i].promo) {
          u.promoting = true, u.promoChoice = 0, u.promoFrom = u.selected, u.promoTo = u.cursor;
        } else {
          chess_.play(list[i]);
          u.selected = -1;
        }
        break;
      }
    }
  } else if ((p.pressed & kBtnB) && u.selected >= 0) {
    u.selected = -1;
  }
}

void Arcade::play(uint32_t ms, const PadIn* pads, const uint32_t* dirs) {
  uint32_t anyPressed = pads[0].pressed | pads[1].pressed;
  bool over = false;
  switch (game_) {
    case GameId::Xo: over = xo_.over(); break;
    case GameId::Chess: over = chess_.over(); break;
    case GameId::Snake: over = snake_.over(); break;
    case GameId::Pong: over = pong_.over(); break;
    case GameId::Four: over = four_.over(); break;
    case GameId::Memory: over = memory_.over(); break;
    default: break;
  }
  if (over) {
    recordResult();
    if (game_ == GameId::Four) {
      fourChoice_ = (fourChoice_ + dirY(dirs[0] | dirs[1]) + 2) % 2;
      if (anyPressed & kBtnA) fourChoice_ == 0 ? startGame() : setView(View::Menu);
      else if (anyPressed & kBtnB) setView(View::Menu);
      return;
    }
    if (anyPressed & kBtnA) startGame();
    else if (anyPressed & (kBtnB | kBtnMenu)) setView(View::Menu);
    return;
  }
  if (anyPressed & kBtnMenu) {
    pauseChoice_ = 0;
    setView(View::Pause);
    return;
  }
  bool bmoTurn = isBmoTurn();
  // the controller of the player whose turn it is (turn-based games)
  auto turnPad = [&](bool secondPlayer) -> int { return humanPadFor(secondPlayer ? 2 : 1, pads); };
  switch (game_) {
    case GameId::Xo: {
      if (bmoTurn) break;
      int i = turnPad(xo_.turn() == Mark::O);
      xo_.moveCursor(dirX(dirs[i]), dirY(dirs[i]));
      if (pads[i].pressed & kBtnA) xo_.play(xo_.cursor());
      else if (pads[i].pressed & kBtnB) pauseChoice_ = 0, setView(View::Pause);
      break;
    }
    case GameId::Chess: {
      if (bmoTurn) break;
      int i = turnPad(chess_.pos().side() == chess::Black);
      if ((pads[i].pressed & kBtnB) && chessUi_.selected < 0 && !chessUi_.promoting) {
        pauseChoice_ = 0;
        setView(View::Pause);
        break;
      }
      playChess(pads[i], dirs[i]);
      break;
    }
    case GameId::Four: {
      if (bmoTurn) break;
      int i = turnPad(four_.turn() == Four::Red);
      four_.moveCursor(dirX(dirs[i]));
      if (pads[i].pressed & kBtnA) four_.drop(four_.cursor);
      else if (pads[i].pressed & kBtnB) pauseChoice_ = 0, setView(View::Pause);
      break;
    }
    case GameId::Memory: {
      int i = turnPad(memory_.players() == 2 && memory_.player() == 1);
      memory_.moveCursor(dirX(dirs[i]), dirY(dirs[i]));
      if (pads[i].pressed & kBtnA) memory_.flip(memory_.cursor);
      else if (pads[i].pressed & kBtnB) pauseChoice_ = 0, setView(View::Pause);
      memory_.update(ms);
      break;
    }
    case GameId::Snake: {
      uint32_t d = dirs[0];
      if (d & kBtnUp) snake_.turn(Snake::Dir::Up);
      else if (d & kBtnDown) snake_.turn(Snake::Dir::Down);
      else if (d & kBtnLeft) snake_.turn(Snake::Dir::Left);
      else if (d & kBtnRight) snake_.turn(Snake::Dir::Right);
      if (pads[0].pressed & kBtnA) snakePaused_ = !snakePaused_;
      if (pads[0].pressed & kBtnB) {
        pauseChoice_ = 0;
        setView(View::Pause);
        break;
      }
      if (!snakePaused_) snake_.update(ms);
      break;
    }
    case GameId::Pong: {
      auto axis = [](const PadIn& p) {
        float v = -p.ly;  // court y grows downwards
        if (p.held & kBtnUp) v = -1;
        if (p.held & kBtnDown) v = 1;
        return v;
      };
      if (anyPressed & kBtnA) pong_.serve();
      if (pads[0].pressed & kBtnB) {
        pauseChoice_ = 0;
        setView(View::Pause);
        break;
      }
      const PadIn& second = pads[humanPadFor(2, pads)];
      pong_.update(ms, axis(pads[0]), twoPlayers_ && pads[1].connected ? axis(second) : 0);
      break;
    }
    default: break;
  }
  bmo(ms);
}

}  // namespace games
