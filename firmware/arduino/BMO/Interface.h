#pragma once
// Pages, input (buttons, controller, Serial) and what BMO does with network results.
// Rules: no drawing while the microphone or speaker runs (their I2S buffers must be fed), and no
// full-screen fill unless the background colour changes.
enum Page : int { PAGE_FACE, PAGE_HOME, PAGE_GAMES, PAGE_DRIVE, PAGE_CAMERA, PAGE_FACES, PAGE_SETTINGS };
static int page = PAGE_FACE, shownPage = -1;  // shownPage: -1 unknown (full repaint), -2 blank mint
static int menuIndex = 0, gameIndex = 0, settingsIndex = 0, faceIndex = 0, healBand = 0, gameBand = 0;
static int shownPair = 0, prevDir = 0;
static bool screenDark = false, photoOnScreen = false, muted = false, micEcho = false;  // starts listening
static bool blinkClosed = false, pendingMsgSet = false, shownArmed = false, shownWifi = false;
static String faceEmotion, pendingMsg, laterNotice;  // laterNotice: why the board restarted / why no voice
static uint16_t prevButtons = 0;
static uint32_t photoUntil = 0, faceUntil = 0, nextBlinkAt = 0, blinkOpenAt = 0, laterNoticeAt = 0, dirAt = 0;
static uint32_t lastPadRetry = 0, lastHeal = 0, lastReassert = 0, lastInputAt = 0, lastFullReset = 0;

static void navigate(int p);
static void showPage();

// ---------------------------------------------------------------- menu widgets
struct Tile {
  int16_t x, y, w, h;
};
static Tile tiles[8];
static TextSlot slots[16];
static int tileCount = 0, tileSel = -1, slotCount = 0;
static TextSlot *noticeSlot = nullptr, *stateSlot = nullptr;  // stateSlot: drive state / game level

static void tileFrame(int i, bool selected, bool erase) {
  const Tile& t = tiles[i];
  uint16_t outer = erase ? MINT : SOFTINK, inner = (erase || !selected) ? MINT : INK;
  for (int k = 0; k < 4; k++) G->drawRoundRect(t.x + k, t.y + k, t.w - 2 * k, t.h - 2 * k, 10 - k, k < 2 ? outer : inner);
  G->fillCircle(t.x + t.w - 18, t.y + t.h / 2, 5, inner);
}
static void tileSelect(int i) {
  if (i == tileSel) return;
  if (tileSel >= 0 && tileSel < tileCount) tileFrame(tileSel, false, false);
  tileSel = i;
  if (i >= 0 && i < tileCount) tileFrame(i, true, false);
}
static TextSlot& addSlot(int x, int y, int size, const String& text, uint16_t color = 0) {
  TextSlot& s = slots[slotCount++];
  s.shown = "";
  s.place(x, y, size);
  s.set(text, color ? color : INK, MINT);
  return s;
}
static void addTile(int x, int y, int w, int h, const String& text) {
  tiles[tileCount] = Tile{(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h};
  tileFrame(tileCount++, false, false);
  addSlot(x + 14, y + (h - 16) / 2, 2, text);
}
static void forgetWidgets() {  // the screen was filled: nothing to erase
  tileCount = slotCount = msgCount = 0;
  tileSel = -1;
  noticeSlot = stateSlot = nullptr;
  faceShown = FaceLook{};
  faceTitle.shown = "";
}

// ---------------------------------------------------------------- messages
static void uiMessage(const String& text) {
  Serial.println("BMO> " + text);
  pendingMsg = text;
  pendingMsgSet = true;
}
static void flushMessage() {
  if (!pendingMsgSet || audioActive || micRecording() || game >= 0 || photoOnScreen) return;
  pendingMsgSet = false;
  if (page == PAGE_FACE || page == PAGE_FACES) msgShow(pendingMsg);
  else if (noticeSlot) noticeSlot->set(pendingMsg.substring(0, (472 - noticeSlot->x) / (6 * noticeSlot->size)), INK, MINT);
}

static const int SETTING_COUNT = 7;
static String settingLabel(int i) {
  switch (i) {
    case 0: return padConnected() ? "Controller: connected" : "Pair the controller";
    case 1: return String("Language: ") + langName(cfg.lang);
    case 2: return String("Arabic voice: ") + arVoiceName(cfg.arVoice);
    case 3: return "Volume: " + String(cfg.volume) + "%";
    case 4: return String("Microphone: ") + (muted ? "muted" : "listening");
    case 5: return "Test Arabic voice";
    default: return "Gateway check";
  }
}

// ---------------------------------------------------------------- pages
static int desiredFace() {
  if (page == PAGE_FACES) return faceIndex;
  if (micRecording()) return F_LISTENING;
  if (audioActive) return F_SPEAKING;
  if (netBusy) return F_THINKING;
  if (faceUntil && (int32_t)(millis() - faceUntil) < 0 && faceEmotion.length()) return faceForEmotion(faceEmotion);
  if (muted) return F_MUTED;
  return (!BMO_WIFI_SSID[0] || WiFi.status() == WL_CONNECTED) ? F_NEUTRAL : F_OFFLINE;
}

static void paintPage() {  // the screen shows only mint
  tileCount = slotCount = 0;
  tileSel = -1;
  noticeSlot = stateSlot = nullptr;
  static const char* const homeNames[] = {"AI Assistant", "Games", "Drive", "Camera", "Faces", "Settings"};
  static const char* const driveLines[] = {"X: arm      B / Stop: disarm", "Hold LB + left stick to drive", "Release LB = stop at once",
                                           "Stops by itself 20 cm before", "something in front (front only)"};
  static const int driveY[] = {104, 130, 156, 190, 212};
  switch (page) {
    case PAGE_FACE:
    case PAGE_FACES:
      addSlot(12, 10, 2, "BMO");
      faceTitle.place(300, 10, 2);
      faceTitle.shown = "";
      faceShown = FaceLook{};
      faceSet(FaceLook{desiredFace(), false});
      msgShow(page == PAGE_FACES ? "D-pad: change face    B: back" : muted ? "Muted: press Talk to listen again" : "Just talk to me! (Talk = mute)");
      break;
    case PAGE_HOME:
      addSlot(16, 14, 3, "BMO  HOME");
      for (int i = 0; i < 6; i++) addTile(16 + (i % 2) * 232, 54 + (i / 2) * 76, 216, 66, homeNames[i]);
      tileSelect(menuIndex);
      addSlot(16, 290, 2, "A: open   B: face   D-pad: move", SOFTINK);
      break;
    case PAGE_GAMES:
      addSlot(16, 10, 3, "BMO ARCADE");
      for (int i = 0; i < GAME_COUNT; i++) addTile(60, 50 + i * 60, 360, 50, gameName(kGames[i]));
      tileSelect(gameIndex);
      stateSlot = &addSlot(260, 260, 2, "");
      noticeSlot = &addSlot(16, 284, 2, "");
      addSlot(16, 304, 1, "Y: level   A: play against BMO   B: back", SOFTINK);
      break;
    case PAGE_DRIVE:
      addSlot(18, 12, 3, "DRIVE");
      stateSlot = &addSlot(18, 56, 3, "");
      for (int i = 0; i < 5; i++) addSlot(18, driveY[i], 2, driveLines[i]);
      addSlot(18, 240, 2, "First test: wheels lifted!", RED);
      noticeSlot = &addSlot(18, 280, 2, "");
      break;
    case PAGE_CAMERA:
      addSlot(18, 12, 3, "CAMERA");
      addSlot(18, 70, 2, "A: take a picture");
      addSlot(18, 100, 2, "Or say: \"take a picture\"");
      addSlot(18, 140, 2, "It shows here for 10 seconds;");
      addSlot(18, 164, 2, "the camera keeps the last one.");
      noticeSlot = &addSlot(18, 240, 2, cameraConfigured() ? "" : "Camera not set in LocalConfig.h");
      break;
    case PAGE_SETTINGS:
      addSlot(16, 8, 2, "SETTINGS");
      for (int i = 0; i < SETTING_COUNT; i++) addTile(8, 30 + i * 33, 464, 31, settingLabel(i));
      tileSelect(settingsIndex);
      noticeSlot = &addSlot(110, 8, 2, "", SOFTINK);
      break;
  }
  shownPage = page;
  shownArmed = !driveArmed;  // forces the drive state text
}

static void showPage() {  // makes the screen show `page` (cheap unless the background changes)
  if (!screenReady || game >= 0 || audioActive || micRecording()) return;
  if (photoOnScreen && (int32_t)(millis() - photoUntil) < 0) return;  // a photo stays its 10 s
  if (screenDark || photoOnScreen || shownPage == -1) {
    fillRows(MINT);
    screenDark = photoOnScreen = false;
    forgetWidgets();
  } else if (shownPage == page) {
    return;
  } else if (shownPage != -2) {  // erase the old page's shapes and text
    if (shownPage == PAGE_FACE || shownPage == PAGE_FACES) {
      faceShapes(faceShown, true);
      faceShown = FaceLook{};
      faceTitle.erase(MINT);
      msgErase();
    }
    for (int i = 0; i < tileCount; i++) tileFrame(i, false, true);
    for (int i = 0; i < slotCount; i++) slots[i].erase(MINT);
  }
  paintPage();
}

static void closePhoto() {  // a press ends the photo early
  photoUntil = millis();
  showPage();
}

static void redrawAll() {  // the whole page again (into the off-screen copy, for the repair)
  if (shownPage == PAGE_FACE || shownPage == PAGE_FACES) {
    faceShapes(faceShown, false);
    faceTitle.redraw();
    msgRedraw();
  }
  for (int i = 0; i < tileCount; i++) tileFrame(i, i == tileSel, false);
  for (int i = 0; i < slotCount; i++) slots[i].redraw();
}

static void updatePage() {  // blinking, drive state, game level, notices
  if (shownPage != page) return;
  uint32_t now = millis();
  if (photoOnScreen) {
    if ((int32_t)(now - photoUntil) >= 0) showPage();
    return;
  }
  if (page == PAGE_FACE || page == PAGE_FACES) {
    int f = desiredFace();
    if (page != PAGE_FACE || eyeHeight(f) < 26 || f == 20) blinkClosed = false;
    else if (!blinkClosed && (int32_t)(now - nextBlinkAt) >= 0) {
      blinkClosed = true;
      blinkOpenAt = now + 130;
    } else if (blinkClosed && (int32_t)(now - blinkOpenAt) >= 0) {
      blinkClosed = false;
      nextBlinkAt = now + 3500 + random(3500);
    }
    faceSet(FaceLook{f, blinkClosed});
  }
  if (page == PAGE_DRIVE && stateSlot && shownArmed != driveArmed) {
    shownArmed = driveArmed;
    stateSlot->set(driveArmed ? "ARMED" : "DISARMED", driveArmed ? RED : INK, MINT);
  }
  if (page == PAGE_GAMES && stateSlot)
    stateSlot->set(String("Level: ") + (levelChoice == 0 ? "Easy" : levelChoice == 1 ? "Medium" : "Hard"), INK, MINT);
  bool wifiUp = WiFi.status() == WL_CONNECTED;
  if (wifiUp != shownWifi && BMO_WIFI_SSID[0]) {
    shownWifi = wifiUp;
    if (!BMO_DEVICE_TOKEN[0]) uiMessage("Wi-Fi OK, but no device token in LocalConfig.h");
    else uiMessage(!wifiUp ? "Wi-Fi lost" : "Wi-Fi OK. Just talk to me!");
  }
  if (driveNotice.length()) uiMessage(driveNotice), driveNotice = "";
  if (laterNotice.length() && (int32_t)(now - laterNoticeAt) >= 0) uiMessage(laterNotice), laterNotice = "";
  int st = pairState.load();
  if (st != shownPair) {
    shownPair = st;
    if (st == 2) uiMessage("Controller paired");
    if (st == 3) uiMessage("Controller failed: " + String(pairWhy));
    if (page == PAGE_SETTINGS && tileCount) slots[1].set(settingLabel(0), INK, MINT);
  }
}

// Full screen restart, exactly as at power-on (~4.5 s, a short white flash). The face's message
// (an answer, for example) is kept.
static bool restartScreen() {
  MsgLine keep[3];
  int keepCount = msgCount;
  for (int i = 0; i < 3; i++) keep[i] = msgLines[i];
  bool ok = startScreen(MINT);
  shownPage = -2;
  screenDark = photoOnScreen = false;
  forgetWidgets();
  if (game >= 0) gameFull = gameDirty = true;
  else showPage();
  if (game < 0 && (page == PAGE_FACE || page == PAGE_FACES) && shownPage == page && keepCount) {
    msgErase();
    for (int i = 0; i < 3; i++) msgLines[i] = keep[i];
    msgCount = keepCount;
    msgRedraw();
  }
  lastReassert = lastHeal = lastFullReset = millis();
  return ok;
}

static void pushRows(int y0, int rows) {  // canvas rows to the screen, one row per window
  tft.startWrite();
  for (int y = y0; y < y0 + rows; y++) {
    tft.setClipRect(0, y, 480, 1);
    canvas.pushSprite(&tft, 0, 0);
  }
  tft.endWrite();
  tft.clearClipRect();
}

// Keeps the screen correct over long runs: an automatic full restart (AUTORESET), the settings
// re-sent every 0.5 s, and a slow repair: the page drawn off-screen and sent a band at a time
// (mint pages: 20 rows every 1.5 s; games except 4 in a Row and Ping Pong: 5 rows every 0.5 s).
static void screenMaintenance() {
  if (!screenReady || audioActive || micRecording() || motorRequest.load()) return;
  uint32_t now = millis();
  if (cfg.autoReset && now - lastFullReset >= (uint32_t)cfg.autoReset * 1000u && game < 0 && !photoOnScreen && !driveArmed &&
      !netBusy && now - lastInputAt > 5000) {
    restartScreen();
    return;
  }
  if (now - lastReassert >= REASSERT_MS) {
    lastReassert = now;
    reassertPanel();
  }
  if (game >= 0) {
    if (game == G_CONNECT4 || game == G_PONG || now - lastHeal < 500 || !renderGameToCanvas()) return;
    lastHeal = now;
    pushRows(gameBand * 5, 5);
    gameBand = (gameBand + 1) % 64;
    return;
  }
  if (!canvasReady || photoOnScreen || shownPage != page || now - lastHeal < 1500) return;
  lastHeal = now;
  canvas.fillScreen(MINT);
  G = &canvas;
  redrawAll();
  G = &tft;
  pushRows(healBand * 20, 20);
  healBand = (healBand + 1) % 16;
}

// ---------------------------------------------------------------- photo on screen
static bool jpegSize(const uint8_t* d, size_t n, int& w, int& h) {
  for (size_t i = 2; i + 9 < n; i += 2 + ((d[i + 2] << 8) | d[i + 3])) {
    if (d[i] != 0xFF) return false;
    if (d[i + 1] >= 0xC0 && d[i + 1] <= 0xC3) {
      h = (d[i + 5] << 8) | d[i + 6];
      w = (d[i + 7] << 8) | d[i + 8];
      return w > 0 && h > 0;
    }
  }
  return false;
}

static void showPhoto(const uint8_t* jpg, size_t len) {
  int w = 0, h = 0;
  if (!screenReady || game >= 0 || !jpegSize(jpg, len, w, h)) return;
  float scale = w > 480 || h > 320 ? 0.5f : 1.f;  // VGA 640x480 -> 320x240 (about 2 s at 1 MHz)
  int dw = (int)(w * scale), dh = (int)(h * scale);
  if (dw > 480 || dh > 320) return;
  tft.fillRect((480 - dw) / 2 - 4, (320 - dh) / 2 - 4, dw + 8, dh + 8, INK);
  tft.drawJpg(jpg, len, (480 - dw) / 2, (320 - dh) / 2, dw, dh, 0, 0, scale, scale);
  photoOnScreen = true;
  photoUntil = millis() + 10000;
}

// ---------------------------------------------------------------- actions
static void stopAll() {
  disarmDrive("stopped");
  micEcho = micHandsFree = false;
  if (netBusy) netCancelled = true;
  stopAudio();
  if (micActive) stopMic(MicEnd::Failed);
}

static void navigate(int p) {
  stopAll();
  game = -1;
  driveMode = p == PAGE_DRIVE;
  page = p;
  showPage();
}

// Starts a network job; the text says what is happening, or why it cannot start.
static bool startJob(NetJob job, const String& text, const char* doing, const char* busy = "Busy: try again") {
  NetRequest* q = new NetRequest;
  q->job = job;
  q->text = text;
  q->samples = micCount;
  q->lang = job == NetJob::SpeechTest ? text : String(langCode(cfg.lang));
  q->voice = job == NetJob::SpeechTest ? (text == "ar" && cfg.arVoice < 3 ? kArabicVoices[cfg.arVoice] : "") : voiceHeader();
  q->context = conversationContext;
  bool ok = startNet(q);
  uiMessage(ok ? doing : busy);
  return ok;
}
static const char* kAiBusy = "AI busy, or wait a minute after the free limit";
static void startSpeechTest(const char* lang) { startJob(NetJob::SpeechTest, lang, "Testing the voice..."); }
static void startHealth() { startJob(NetJob::Health, "", "Checking the gateway..."); }
static void requestPhoto() {
  if (netBusy || audioActive || micRecording()) return;
  disarmDrive("photo");
  startJob(NetJob::Photo, "", "Taking a photo...");
}

// Muting stops BMO talking, drops the question in progress and turns the microphone off.
static void setMuted(bool m) {
  muted = m;
  if (muted) {
    if (netBusy) netCancelled = true;
    stopAudio();
    if (micActive) stopMic(MicEnd::Failed);
    micHandsFree = false;
  }
  uiMessage(muted ? "Muted: press Talk to listen again" : "I'm listening: just talk to me");
}

// Talk: on the face page it mutes / unmutes; from any other page it goes back to the face, listening.
static void onTalk() {
  if (game >= 0 || page != PAGE_FACE) {
    navigate(PAGE_FACE);
    return setMuted(false);
  }
  setMuted(!muted);
}

// Hands-free: when not muted, on the face page and idle, the microphone waits for speech and sends
// what was said once you stop talking. Never while BMO speaks, thinks, drives or plays a game.
static uint32_t listenAfter = 0;  // a short pause after BMO speaks, so it does not hear itself
static void handsFree() {
  bool want = !muted && micReady && page == PAGE_FACE && game < 0 && !driveArmed && !wheelTestAt && !netBusy && !audioActive &&
              !micEcho && WiFi.status() == WL_CONNECTED && BMO_DEVICE_TOKEN[0] && (int32_t)(millis() - listenAfter) >= 0 &&
              (int32_t)(millis() - netCooldownUntil) >= 0;
  if (!want) return micYield();
  if (!micActive && !startMic(true, MIC_MAX_SAMPLES, true)) listenAfter = millis() + 2000;  // try again later
}

// ---------------------------------------------------------------- results
static void handleMicEnd() {
  if (micHandsFree) {
    micHandsFree = false;
    if (micEnd == MicEnd::Failed || micCount < MIC_MIN_SAMPLES || vad.voicedBlocks < 10)
      Serial.printf("HANDS-FREE: a short sound, not sent (%d blocks of speech)\n", vad.voicedBlocks);
    else startJob(NetJob::VoiceTurn, "", "Thinking...", kAiBusy);
  } else if (micEcho) {
    micEcho = false;
    if (micEnd != MicEnd::Failed && !playRecording()) Serial.println("PLAY FAILED");
  }
}

static bool speak(NetResult* r) {  // plays r's audio (the speaker then owns it)
  if (!playReply(r->pcm, r->samples, r->rate)) return false;
  Serial.printf("BMO SPEAKING: %.1f s at %lu Hz, volume %d%%\n", r->samples / (float)r->rate, (unsigned long)r->rate, cfg.volume);
  r->pcm = nullptr;
  return true;
}

static void handleNetwork() {
  NetResult* r = nullptr;
  if (!netResults || xQueueReceive(netResults, &r, 0) != pdTRUE) return;
  netBusy = false;
  if (netCancelled) {
    Serial.println("NETWORK: result discarded (cancelled)");
    return freeResult(r);
  }
  if (r->job == NetJob::VoiceTurn || r->job == NetJob::TextTurn) {
    if (r->ctx == bmo::CtxAction::Replace) conversationContext = r->context;
    else if (r->ctx == bmo::CtxAction::Clear) conversationContext = "";
    if (r->rateLimited) netCooldownUntil = millis() + 60000;
    if (r->transcript.length() && r->job == NetJob::VoiceTurn) Serial.println("YOU SAID: " + r->transcript);
    if (r->ignore) {
      uiMessage("I didn't catch that. Press Talk and try again.");
    } else if (!r->text.length()) {
      faceEmotion = "sad";
      faceUntil = millis() + 4000;
      uiMessage(r->error.length() ? r->error : "No answer");
    } else {
      Serial.printf("BMO (%s, %s): %s\n", r->lang.c_str(), r->emotion.c_str(), r->text.c_str());
      String noVoice = r->error;  // why there is no voice (empty = there is one)
      faceEmotion = r->emotion;
      faceUntil = millis() + 6000;
      if (game < 0 && page != PAGE_FACE) navigate(PAGE_FACE);  // shown and spoken on the face
      if (r->jpeg) showPhoto(r->jpeg, r->jpegLen);
      bool here = page == PAGE_FACE && game < 0;
      if (here && !photoOnScreen) {
        pendingMsgSet = false;
        msgShow(r->display.length() ? r->display : r->text, r->display.length() && r->displayRtl);
        faceSet(FaceLook{faceForEmotion(faceEmotion), false});
      }
      if (r->pcm && !here) noVoice = "not spoken during a game";
      else if (r->pcm && !speak(r)) noVoice = audioReady ? "the speaker could not start" : "the speaker did not start at power-on (check its wires)";
      if (noVoice.length()) {  // shown after the answer has been read
        Serial.println("NO VOICE: " + noVoice);
        laterNotice = "No voice: " + noVoice;
        laterNoticeAt = millis() + 6000;
      }
    }
  } else if (r->job == NetJob::Photo) {
    uiMessage(!r->photo ? r->error : r->jpeg ? "Photo taken!" : r->error.length() ? r->error : "Photo taken (saved on the camera)");
    if (r->jpeg) showPhoto(r->jpeg, r->jpegLen);
  } else {  // SpeechTest, Health
    uiMessage(r->text.length() ? r->text : r->error);
    if (r->pcm && game < 0) {  // the speech test sentence, on BMO's own speaker
      flushMessage();
      if (!speak(r)) Serial.println("SPEECH TEST: the speaker could not start (TONE tests it)");
    }
  }
  freeResult(r);
}

// ---------------------------------------------------------------- controller input
static int hatDir(const PadState& p) {  // 1 up, 2 right, 3 down, 4 left
  int h = p.hat;
  if (h == 1 || h == 2 || h == 8) return 1;
  if (h == 3 || h == 4) return 2;
  if (h == 5 || h == 6) return 3;
  if (h == 7) return 4;
  if (abs(p.x) > 18000 || abs(p.y) > 18000) return abs(p.x) > abs(p.y) ? (p.x > 0 ? 2 : 4) : (p.y > 0 ? 3 : 1);
  return 0;
}

static void settingsAction(int i) {
  switch (i) {
    case 0:
      stopAll();
      uiMessage(padConnected() ? "Controller already connected" : requestPair(false) ? "Hold the Xbox pair button now..." : "Bluetooth busy: try again");
      return;
    case 1: cfg.lang = (cfg.lang + 1) % 3; break;
    case 2: cfg.arVoice = (cfg.arVoice + 1) % 4; break;
    case 3: cfg.volume = cfg.volume >= 100 ? 10 : min(cfg.volume + 15, 100); break;
    case 4:
      setMuted(!muted);
      return (void)slots[1 + i].set(settingLabel(i), INK, MINT);
    case 5: return startSpeechTest("ar");
    default: return startHealth();
  }
  saveSettings();
  slots[1 + i].set(settingLabel(i), INK, MINT);
  Serial.println("SETTING " + settingLabel(i));
}

static void uiInput(int dx, int dy, uint16_t edge) {
  lastInputAt = millis();
  if (photoOnScreen) {
    if (edge) closePhoto();
    return;
  }
  if (game >= 0) {
    if (edge & PB) return navigate(PAGE_GAMES);
    if (edge & PMENU) {
      paused = !paused;
      gameFull = gameDirty = true;
      return;
    }
    return gameMove(dx, dy, edge & PA);
  }
  if (edge & PB) return navigate(page == PAGE_HOME ? PAGE_FACE : PAGE_HOME);
  int* sel = page == PAGE_HOME ? &menuIndex : page == PAGE_GAMES ? &gameIndex : page == PAGE_SETTINGS ? &settingsIndex : nullptr;
  int count = page == PAGE_HOME ? 6 : page == PAGE_GAMES ? GAME_COUNT : SETTING_COUNT;
  if (sel && (dx || dy)) {  // move in the menu (two columns on Home)
    *sel = (*sel + dx + dy * (page == PAGE_HOME ? 2 : 1) + count) % count;
    tileSelect(*sel);
  }
  if (page == PAGE_FACES && (dx || dy)) faceIndex = (faceIndex + dx + dy + 31) % 31;
  if (page == PAGE_GAMES && (edge & PY)) levelChoice = (levelChoice + 1) % 3;
  if (!(edge & PA) && !(page == PAGE_DRIVE && (edge & PX))) return;
  String why;
  switch (page) {
    case PAGE_FACE: return navigate(PAGE_HOME);
    case PAGE_HOME: return navigate(menuIndex == 0 ? PAGE_FACE : menuIndex + 1);
    case PAGE_GAMES:
      stopAll();
      driveMode = false;
      return resetGame(kGames[gameIndex], levelChoice);
    case PAGE_CAMERA: return requestPhoto();
    case PAGE_SETTINGS: return settingsAction(settingsIndex);
    case PAGE_DRIVE:
      if (!(edge & PX)) return;
      if (!canArm(why)) return uiMessage("Cannot arm: " + why);
      driveArmed = true;
      driveNeutral = false;
      return uiMessage("Armed: release LB, centre the stick");
  }
}

static void pollPads() {
  PadState p = padLive();
  uint16_t pressed = p.buttons & ~prevButtons;
  prevButtons = p.buttons;  // 0 while disconnected
  int d = hatDir(p), dx = 0, dy = 0;
  if (d && (d != prevDir || millis() - dirAt > 300)) {  // a held direction repeats every 0.3 s
    dirAt = millis();
    dx = d == 2 ? 1 : d == 4 ? -1 : 0;
    dy = d == 3 ? 1 : d == 1 ? -1 : 0;
  }
  prevDir = d;
  if (dx || dy || pressed) uiInput(dx, dy, pressed);
  if (game >= 0) {
    realGame(p, pressed);
    botMove();
  }
}

static void handleButtons() {
  for (int b; (b = nextButton()) >= 0;) {
    lastInputAt = millis();
    if (b == BTN_STOP) {
      stopAll();
      if (game >= 0) paused = gameDirty = true;
      if (photoOnScreen) closePhoto();
      uiMessage("Stopped");
    } else if (photoOnScreen) {
      closePhoto();  // the first press only closes the photo
    } else {
      onTalk();
    }
  }
}

static void bleMaintenance() {  // reconnect the saved controller now and then, when nothing else runs
  if (!bleReady || bleBusy || driveArmed || game >= 0 || netBusy || audioActive || micRecording() || millis() - lastPadRetry < 20000) return;
  lastPadRetry = millis();
  if (padKnown && !padConnected()) requestPair(true);
}

// ---------------------------------------------------------------- Serial commands
static void printStatus() {
  Serial.printf("BMO %s | screen=%d mic=%d speaker=%d range=%d pwm=%d motorTask=%d | heap=%u psram=%u\n", BMO_VERSION,
                screenReady, micReady, audioReady, rangeReady, pwmReady, motorTaskReady, (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getFreePsram());
  Serial.printf("muted=%d listening=%d net=%d wifi=%d ip=%s page=%d game=%d driveArmed=%d\n", muted, micActive, (bool)netBusy,
                WiFi.status() == WL_CONNECTED, WiFi.localIP().toString().c_str(), page, game, driveArmed);
  Serial.printf("lang=%s arabicVoice=%s volume=%d%% speed=%d%% autoreset=%ds | last restart: %s (%u unexpected) | up %lus\n",
                langName(cfg.lang), arVoiceName(cfg.arVoice), cfg.volume, cfg.driveSpeed, cfg.autoReset, restartWhy,
                (unsigned)restartCount, (unsigned long)(millis() / 1000));
  Serial.printf("config: wifi=%s token=%s camera=%s motors=%s\n", BMO_WIFI_SSID[0] ? "set" : "MISSING", BMO_DEVICE_TOKEN[0] ? "set" : "MISSING",
                cameraConfigured() ? "set" : "not set", BMO_MOTOR_TEST_ENABLED ? "enabled" : "disabled");
  rangeReport();
  printPad();
}

static void printHelp() {
  Serial.println(
      "STATUS HELP WIFI HEALTH | MUTE UNMUTE TALK ASK <text> LANG AUTO|EN|AR VOICE FAHAD|SULTAN|LULWA|DEFAULT\n"
      "VOLUME <0-100> SPEECHTEST AR|EN TONE MIC PLAY | STOP | HOME FACE FACES GAMES SETTINGS CAMERA\n"
      "GAME 1..3 (XO, 4 in a Row, Ping Pong) [EASY|HARD] UP DOWN LEFT RIGHT A B X Y PAUSE | PAIR PADSTATUS\n"
      "DRIVE ARM DISARM DIST FLIPA FLIPB WHEELS SPEED <20-100> | PHOTO | SCREEN AUTORESET <s>\n"
      "Just talk: BMO listens by itself on the face page. Talk button = mute / unmute (from another page: back to\n"
      "the face, listening). Stop = stop everything");
}

static void command(String cmd) {
  lastInputAt = millis();
  cmd.trim();
  String up = cmd;
  up.toUpperCase();
  auto arg = [&](int n) { String a = cmd.substring(n); a.trim(); return a; };
  auto is = [&](const char* c) { return up == c; };
  auto starts = [&](const char* c) { return up.startsWith(c); };
  if (is("STOP")) {
    stopAll();
    if (game >= 0) paused = gameDirty = true;
    Serial.println("ALL STOPPED");
  } else if (is("STATUS")) printStatus();
  else if (is("HELP") || is("?")) printHelp();
  else if (is("WIFI")) {
    if (WiFi.status() == WL_CONNECTED) Serial.printf("WIFI CONNECTED | IP %s\n", WiFi.localIP().toString().c_str());
    else wifiStart();
  } else if (is("HEALTH")) startHealth();
  else if (is("TALK")) onTalk();
  else if (is("MUTE") || is("UNMUTE")) setMuted(is("MUTE"));
  else if (starts("ASK ")) {
    if (netBusy || micRecording()) return (void)Serial.println("BUSY");
    stopAudio();
    if (game >= 0 || page != PAGE_FACE) navigate(PAGE_FACE);
    startJob(NetJob::TextTurn, arg(4), "Thinking...", kAiBusy);
  } else if (starts("LANG ")) {
    cfg.lang = up.endsWith("AR") ? LANG_AR : up.endsWith("EN") ? LANG_EN : LANG_AUTO;
    saveSettings();
    Serial.printf("LANGUAGE %s\n", langName(cfg.lang));
  } else if (starts("VOICE ")) {
    String v = arg(6);
    v.toLowerCase();
    cfg.arVoice = kArabicVoiceDefault;
    for (int i = 0; i < 3; i++)
      if (v == kArabicVoices[i]) cfg.arVoice = i;
    saveSettings();
    Serial.printf("ARABIC VOICE %s (English answers use the gateway's English voice)\n", arVoiceName(cfg.arVoice));
  } else if (starts("VOLUME ")) {
    cfg.volume = constrain(arg(7).toInt(), 0, 100);
    saveSettings();
    Serial.printf("VOLUME %d%%\n", cfg.volume);
  } else if (starts("SPEECHTEST")) startSpeechTest(up.endsWith("EN") ? "en" : "ar");
  else if (is("TONE")) {
    if (micRecording() || netBusy) return;
    stopAudio();
    Serial.println(playTone() ? "TONE 440 Hz, 1 s" : "TONE FAILED");
  } else if (is("MIC")) {
    if (netBusy || audioActive || micRecording()) return;
    micYield();
    disarmDrive("MIC");
    micEcho = startMic(false, MIC_RATE * 4);
  } else if (is("PLAY")) {
    if (!micRecording() && !netBusy) Serial.println(playRecording() ? "PLAYING THE RECORDING" : "NOTHING TO PLAY");
  } else if (is("HOME")) navigate(PAGE_HOME);
  else if (is("FACE")) navigate(PAGE_FACE);
  else if (is("FACES")) navigate(PAGE_FACES);
  else if (is("GAMES")) navigate(PAGE_GAMES);
  else if (is("SETTINGS")) navigate(PAGE_SETTINGS);
  else if (is("CAMERA")) navigate(PAGE_CAMERA);
  else if (is("DRIVE")) navigate(PAGE_DRIVE);
  else if (is("ARM")) {
    if (driveMode) uiInput(0, 0, PX);
    else Serial.println("Send DRIVE first");
  } else if (is("DISARM")) disarmDrive("DISARM command");
  else if (is("WHEELS")) {
    String why;
    micYield();
    if (startWheelTest(why)) Serial.printf("WHEELS: left wheel 1 s, then right wheel 1 s, at %d%% (wheels lifted!). Stop ends it.\n", cfg.driveSpeed);
    else Serial.println("WHEELS: cannot start: " + why);
  } else if (starts("SPEED ")) {
    cfg.driveSpeed = constrain(arg(6).toInt(), 20, 100);
    saveSettings();
    Serial.printf("TOP SPEED %d%% power (saved)\n", cfg.driveSpeed);
  } else if (is("FLIPA") || is("FLIPB")) {
    disarmDrive("wheel direction changed");
    bool& r = is("FLIPA") ? reverseA : reverseB;
    r = !r;
    Serial.printf("reverseA=%d reverseB=%d (not saved; tell us which is right)\n", reverseA, reverseB);
  } else if (is("PAIR") || is("PAIR1")) settingsAction(0);
  else if (is("PADSTATUS")) printPad();
  else if (is("DIST")) rangeReport();
  else if (is("PHOTO")) {
    if (game >= 0) navigate(PAGE_CAMERA);
    requestPhoto();
  } else if (starts("GAME ")) {
    int g = cmd.substring(5, 6).toInt() - 1;
    if (g < 0 || g >= GAME_COUNT) return;
    navigate(PAGE_GAMES);
    gameIndex = g;
    levelChoice = up.indexOf(" HARD") >= 0 ? 2 : up.indexOf(" EASY") >= 0 ? 0 : 1;
    stopAll();
    driveMode = false;
    resetGame(kGames[gameIndex], levelChoice);
  } else if (is("UP") || is("DOWN") || is("LEFT") || is("RIGHT") || is("A") || is("B") || is("X") || is("Y") || is("PAUSE")) {
    uiInput(is("RIGHT") ? 1 : is("LEFT") ? -1 : 0, is("DOWN") ? 1 : is("UP") ? -1 : 0,
            is("A") ? PA : is("B") ? PB : is("X") ? PX : is("Y") ? PY : is("PAUSE") ? PMENU : 0);
  } else if (is("SCREEN")) {
    stopAll();
    Serial.printf("SCREEN RESTART %s\n", restartScreen() ? "ok" : "FAILED");
  } else if (starts("AUTORESET")) {
    cfg.autoReset = constrain(arg(9).toInt(), 0, 600);
    saveSettings();
    Serial.printf("SCREEN FULL RESTART %s %d s (saved)\n", cfg.autoReset ? "EVERY" : "OFF", cfg.autoReset);
  } else {
    Serial.println("Unknown command. HELP lists them.");
  }
}

static void readSerial() {
  static String line;
  for (int i = 0; i < 128 && Serial.available(); i++) {
    char c = Serial.read();
    if (c == '\r' || c == '\n') {
      if (line.length()) command(line);
      line = "";
    } else if (line.length() < 512) {
      line += c;
    }
  }
}
