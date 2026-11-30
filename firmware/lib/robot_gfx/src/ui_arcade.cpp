#include "ui_arcade.h"

#include <stdio.h>

namespace ui {

using namespace gfx;
using games::GameId;

void drawGameMenuPage2(Canvas& c, const MenuItem* items, int count, int selected) {
  background(c);
  // title banner and page badge
  c.shadow(150, 6, 236, 36, 18, 10, pal::cyan, 90);
  c.gradientRoundRect(150, 6, 236, 36, 18, rgb(0x1F8C9A), rgb(0x0F5560));
  c.strokeRoundRect(150, 6, 236, 36, 18, 2.5f, pal::cyan);
  bmoFace(c, 160, 12, 30, 24, true);
  c.text(kFontPlayMid, 198, 33, "BMO", pal::cyan);
  c.text(kFontPlayMid, 198 + Canvas::textWidth(kFontPlayMid, "BMO "), 33, "MINI GAMES", pal::yellow);
  c.fillRoundRect(398, 12, 72, 26, 13, rgb(0xC9B8FF));
  c.text(kFontPlay, 434, 31, "PAGE 2", pal::ink, Align::Center);
  // BMO says hi again
  c.fillRoundRect(6, 58, 96, 40, 14, rgb(0xFFFFFF));
  c.fillTriangle(40, 96, 56, 96, 46, 110, rgb(0xFFFFFF));
  c.text(kFontPlay, 54, 84, "Hi again!", pal::ink, Align::Center);
  bmoMascot(c, 4, 104, 0.98f);
  // 3 x 2 big tiles, title on top
  const float tw = 116, th = 114, gap = 6, x0 = 116, y0 = 52;
  for (int i = 0; i < count && i < 6; i++) {
    const MenuItem& it = items[i];
    float x = x0 + (i % 3) * (tw + gap), y = y0 + (i / 3) * (th + gap);
    bool sel = i == selected;
    Color acc = it.ready ? it.accent : mix(it.accent, rgb(0x56607A), 0.6f);
    if (sel) c.shadow(x, y, tw, th, 16, 14, acc, 170);
    else c.shadow(x, y + 3, tw, th, 16, 8, pal::shadow, 150);
    c.gradientRoundRect(x, y, tw, th, 16, lighten(acc, 0.18f), darken(acc, 0.25f));
    c.fillRoundRect(x + 6, y + 6, tw - 12, 16, 8, rgb(0xFFFFFF), 40);  // glossy top
    // title: one or two lines
    const char* t = it.title;
    const char* sp = nullptr;
    if (Canvas::textWidth(kFontPlay, t) > tw - 12)
      for (const char* q = t; *q; q++)
        if (*q == ' ') {
          char head[24];
          int n = (int)(q - t);
          snprintf(head, sizeof(head), "%.*s", n, t);
          if (Canvas::textWidth(kFontPlay, head) <= tw - 12) sp = q;
        }
    if (sp) {
      char l1[24];
      snprintf(l1, sizeof(l1), "%.*s", (int)(sp - t), t);
      c.text(fit(l1, tw - 10, kFontPlay, kFontSmall), x + tw / 2, y + 24, l1, rgb(0xFFFFFF), Align::Center);
      c.text(fit(sp + 1, tw - 10, kFontPlay, kFontSmall), x + tw / 2, y + 42, sp + 1, rgb(0xFFFFFF), Align::Center);
    } else {
      c.text(fit(t, tw - 10, kFontPlay, kFontSmall), x + tw / 2, y + 30, t, rgb(0xFFFFFF), Align::Center);
    }
    c.setClip(Rect{(int)x + 4, (int)y + 44, (int)tw - 8, (int)th - 48});
    gameArt(c, it.icon, x + tw / 2, y + 78, 0.95f);
    c.clearClip();
    if (!it.ready) {
      float sw = Canvas::textWidth(kFontSmall, "Soon") + 20;
      pill(c, x + (tw - sw) / 2, y + 68, "Soon", rgb(0x0A1834), pal::text);
    }
    c.strokeRoundRect(x, y, tw, th, 16, sel ? 3.0f : 1.5f, sel ? rgb(0xFFF3C4) : lighten(acc, 0.35f), sel ? 255 : 160);
  }
  const Hint h[] = {{'D', "Navigate"}, {'A', "Play"}, {'B', "Back"}, {'X', "Page 1"}};
  hintBar(c, h, 4);
}

void drawPauseOverlay(Canvas& c, int choice) {
  c.fillRect(0, 0, kW, kH, rgb(0x030A18), 150);
  const float w = 240, h = 196, x = (kW - w) / 2, y = 54;
  c.shadow(x, y, w, h, 20, 14, pal::cyan, 110);
  c.gradientRoundRect(x, y, w, h, 20, rgb(0x1A3A6A), rgb(0x0E2247));
  c.strokeRoundRect(x, y, w, h, 20, 2.5f, pal::cyan);
  pauseIcon(c, x + 30, y + 30, 22, pal::cyan);
  c.text(kFontPlayMid, x + 52, y + 39, "Paused", pal::text);
  const char* opts[3] = {"Resume", "Restart", "Main menu"};
  for (int i = 0; i < 3; i++) button(c, x + 16, y + 58 + i * 44, w - 32, 38, opts[i], pal::cyan, i == choice, i == choice);
  const Hint hh[] = {{'D', "Choose"}, {'A', "OK"}, {'B', "Resume"}};
  hintBar(c, hh, 3);
}

void drawStats(Canvas& c, const games::Arcade& a) {
  background(c);
  topBar(c, "Stats", pal::yellow);
  const float colW = 226;
  for (int i = 0; i < games::kGames; i++) {
    float x = 12 + (i / 7) * (colW + 4), y = 48 + (i % 7) * 34;
    const games::GameStats& s = a.stats((GameId)i);
    c.fillRoundRect(x, y, colW, 30, 9, rgb(0x0F2247));
    c.fillRoundRect(x, y, 5, 30, 2.5f, kGames[i].accent);
    c.setClip(Rect{(int)x + 10, (int)y, (int)colW - 96, 30});
    c.text(fit(kGames[i].title, colW - 100, kFontPlay, kFontSmall), x + 12, y + 21, kGames[i].title, pal::text);
    c.clearClip();
    char n[12];
    // played (controller icon) and won (trophy); Snake / Memory show their best instead of wins
    gamepadIcon(c, x + colW - 80, y + 15, 18, s.played ? pal::cyan : pal::faint, pal::ink);
    snprintf(n, sizeof(n), "%u", (unsigned)s.played);
    c.text(kFontSmall, x + colW - 68, y + 20, n, s.played ? pal::text : pal::faint);
    bool best = (i == (int)GameId::Snake || i == (int)GameId::Memory) && s.best;
    if (best) crown(c, x + colW - 34, y + 16, 14);
    else trophy(c, x + colW - 34, y + 16, 16);
    snprintf(n, sizeof(n), "%ld", best ? (long)s.best : (long)s.won);
    c.text(kFontSmall, x + colW - 22, y + 20, n, s.won || best ? pal::yellow : pal::faint);
  }
  const Hint h[] = {{'B', "Back"}};
  hintBar(c, h, 1);
}

static void drawGame(Canvas& c, const games::Arcade& a) {
  PlayerInfo who;
  who.vsBmo = a.vsBmo();
  who.level = a.level();
  who.bmoThinking = a.bmoThinking();
  if (!who.vsBmo) who.name1 = "Player 1", who.name2 = "Player 2";
  switch (a.current()) {
    case GameId::Xo: drawXo(c, a.xo(), who, a.xo().over() ? a.viewMs() : 0); break;
    case GameId::Chess: {
      ChessUi u;
      const games::ChessCursor& k = a.chessCursor();
      u.cursor = k.cursor, u.selected = k.selected, u.promoting = k.promoting, u.promoChoice = k.promoChoice;
      drawChess(c, a.chess(), u, who);
      break;
    }
    case GameId::Snake: drawSnake(c, a.snake(), a.snakePaused()); break;
    case GameId::Pong: drawPong(c, a.pong(), who); break;
    case GameId::Four: drawFour(c, a.four(), who, a.fourOverChoice()); break;
    case GameId::Memory: drawMemory(c, a.memory()); break;
    default: background(c); break;
  }
}

void drawArcade(Canvas& c, const games::Arcade& a) {
  switch (a.view()) {
    case games::View::Menu: {
      MenuItem items[kGameCount];
      for (int i = 0; i < kGameCount; i++) items[i] = kGames[i], items[i].ready = games::gameInfo((GameId)i).ready;
      if (a.page() == 0) drawGameMenu(c, items, games::kPage1, a.selected());
      else drawGameMenuPage2(c, items + games::kPage1, kGameCount - games::kPage1, a.selected() - games::kPage1);
      break;
    }
    case games::View::Stats: drawStats(c, a); break;
    case games::View::Setup: {
      const games::GameInfo& info = games::gameInfo(a.current());
      const MenuItem& m = kGames[(int)a.current()];
      SetupView v{info.title, info.subtitle, m.icon, m.accent, a.setupChoice(), a.level(), info.twoPlay, info.vsBmo};
      drawGameSetup(c, v);
      break;
    }
    case games::View::Play: drawGame(c, a); break;
    case games::View::Pause:
      drawGame(c, a);
      drawPauseOverlay(c, a.pauseChoice());
      break;
  }
}

}  // namespace ui
