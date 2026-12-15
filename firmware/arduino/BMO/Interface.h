#pragma once
// Pages, input (buttons, controllers, Serial) and what BMO does with network results.
// Rules: no screen drawing while the microphone or speaker runs (the I2S buffers must be fed),
// and no page is drawn with a full-screen fill unless the background colour changes.

enum Page : int { PAGE_FACE = 0, PAGE_HOME, PAGE_GAMES, PAGE_DRIVE, PAGE_CAMERA, PAGE_FACES, PAGE_SETTINGS };
static int page = PAGE_FACE;
static int shownPage = -1;  // page on screen; -1 = unknown (full repaint), -2 = blank mint
static bool screenDark = false, photoOnScreen = false;
static uint32_t photoUntil = 0;
static bool muted = true, voiceCapture = false, micEcho = false;
static int menuIndex = 0, gameIndex = 0, settingsIndex = 0, faceIndex = 0;
static String faceEmotion;
static uint32_t faceUntil = 0, nextBlinkAt = 0, blinkOpenAt = 0;
static bool blinkClosed = false;
static String pendingMsg;
static bool pendingMsgSet = false;
static uint32_t lastPadRetry = 0, lastHeal = 0, lastReassert = 0;
static int healBand = 0, gameBand = 0;
static int shownPair[2] = {0, 0};
static uint16_t prevButtons[2] = {0, 0};
static int prevDir[2] = {0, 0};
static uint32_t dirAt[2] = {0, 0};
static bool shownArmed = false, shownWifi = false;
static uint32_t padTestUntil = 0;  // PADTEST: controller presses are only shown, nothing acts on them
static String laterNotice;         // a message shown later: why the board restarted, why no voice
static uint32_t laterNoticeAt = 0;
static uint32_t lastInputAt = 0, lastFullReset = 0;  // the automatic screen restart waits for quiet

static void navigate(int p);
static void showPage();

// ---------------------------------------------------------------- widgets of the menu pages
struct Tile {
  int16_t x, y, w, h;
};
static Tile tiles[8];
static int tileCount = 0, tileSel = -1;
static TextSlot slots[16];
static int slotCount = 0;
static TextSlot* noticeSlot = nullptr;
static TextSlot* stateSlot = nullptr;  // drive: armed / disarmed; games: mode and level

static void tileFrame(int i, bool selected, bool erase) {
  const Tile& t = tiles[i];
  uint16_t outer = erase ? MINT : SOFTINK, inner = (erase || !selected) ? MINT : INK;
  G->drawRoundRect(t.x, t.y, t.w, t.h, 10, outer);
  G->drawRoundRect(t.x + 1, t.y + 1, t.w - 2, t.h - 2, 9, outer);
  G->drawRoundRect(t.x + 2, t.y + 2, t.w - 4, t.h - 4, 8, inner);
  G->drawRoundRect(t.x + 3, t.y + 3, t.w - 6, t.h - 6, 7, inner);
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
static int addTile(int x, int y, int w, int h, const String& text) {
  tiles[tileCount] = Tile{(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h};
  tileFrame(tileCount, false, false);
  addSlot(x + 14, y + (h - 16) / 2, 2, text);
  return tileCount++;
}
static void clearWidgets() {
  for (int i = 0; i < tileCount; i++) tileFrame(i, false, true);
  for (int i = 0; i < slotCount; i++) slots[i].erase(MINT);
  tileCount = slotCount = 0;
  tileSel = -1;
  noticeSlot = stateSlot = nullptr;
}
static void forgetWidgets() {  // the screen was filled: nothing to erase
  tileCount = slotCount = 0;
  tileSel = -1;
  noticeSlot = stateSlot = nullptr;
  msgCount = 0;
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
  if (!pendingMsgSet || audioActive || micActive || game >= 0 || photoOnScreen) return;
  pendingMsgSet = false;
  if (page == PAGE_FACE || page == PAGE_FACES) msgShow(pendingMsg);
  else if (noticeSlot) noticeSlot->set(pendingMsg.substring(0, (472 - noticeSlot->x) / (6 * noticeSlot->size)), INK, MINT);
}

static String settingLabel(int i) {
  switch (i) {
    case 0: return padConnected(0) ? "Controller 1: connected" : "Pair controller 1";
    case 1: return padConnected(1) ? "Controller 2: connected" : "Pair controller 2";
    case 2: return String("Language: ") + langName(cfg.lang);
    case 3: return String("Arabic voice: ") + arVoiceName(cfg.arVoice);
    case 4: return "Volume: " + String(cfg.volume) + "%";
    case 5: return String("Stop listening on silence: ") + (cfg.vad ? "on" : "off");
    case 6: return "Test Arabic voice";
    default: return "Gateway check";
  }
}

// ---------------------------------------------------------------- pages
static int desiredFace() {
  if (page == PAGE_FACES) return faceIndex;
  if (micActive) return F_LISTENING;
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
  switch (page) {
    case PAGE_FACE:
    case PAGE_FACES:
      addSlot(12, 10, 2, "BMO");
      faceTitle.place(300, 10, 2);
      faceTitle.shown = "";
      faceShown = FaceLook{};
      faceSet(FaceLook{desiredFace(), false});
      if (page == PAGE_FACES) msgShow("D-pad: change face    B: back");
      else msgShow(muted ? "Mic off: hold Talk 1 s to turn it on" : "Press Talk and ask me something!");
      break;
    case PAGE_HOME: {
      addSlot(16, 14, 3, "BMO  HOME");
      static const char* const names[] = {"AI Assistant", "Games", "Drive", "Camera", "Faces", "Settings"};
      for (int i = 0; i < 6; i++) addTile(16 + (i % 2) * 232, 54 + (i / 2) * 76, 216, 66, names[i]);
      tileSelect(menuIndex);
      addSlot(16, 290, 2, "A: open   B: face   D-pad: move", SOFTINK);
      break;
    }
    case PAGE_GAMES:
      addSlot(16, 10, 3, "BMO ARCADE");
      for (int i = 0; i < 7; i++) addTile(12 + (i % 2) * 234, 44 + (i / 2) * 52, 222, 46, gameNames[i]);
      tileSelect(gameIndex);
      stateSlot = &addSlot(260, 260, 2, "");
      noticeSlot = &addSlot(16, 284, 2, "");
      addSlot(16, 304, 1, "X: 1P/2P   Y: level   A: play   B: back", SOFTINK);
      break;
    case PAGE_DRIVE:
      addSlot(18, 12, 3, "DRIVE");
      stateSlot = &addSlot(18, 56, 3, "");
      addSlot(18, 104, 2, "X: arm      B / Stop: disarm");
      addSlot(18, 130, 2, "Hold LB + left stick to drive");
      addSlot(18, 156, 2, "Release LB = stop at once");
      addSlot(18, 190, 2, "Stops by itself 20 cm before");
      addSlot(18, 212, 2, "something in front (front only)");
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
      for (int i = 0; i < 8; i++) addTile(8, 30 + i * 33, 464, 31, settingLabel(i));
      tileSelect(settingsIndex);
      noticeSlot = &addSlot(110, 8, 2, "", SOFTINK);
      break;
  }
  shownPage = page;
  shownArmed = !driveArmed;  // forces the drive state text
}

static void erasePage() {
  if (shownPage == PAGE_FACE || shownPage == PAGE_FACES) {
    faceShapes(faceShown, true);
    faceShown = FaceLook{};
    faceTitle.erase(MINT);
    msgErase();
  }
  clearWidgets();
}

// Makes the screen show `page` (cheap unless the background must change).
static void showPage() {
  if (!screenReady || game >= 0 || audioActive || micActive) return;
  if (screenDark || photoOnScreen || shownPage == -1) {
    fillRows(MINT);
    screenDark = photoOnScreen = false;
    forgetWidgets();
  } else if (shownPage == page) {
    return;
  } else if (shownPage != -2) {
    erasePage();
  }
  paintPage();
}

static void redrawAll() {  // used by the band repair, inside a clip rectangle
  if (shownPage == PAGE_FACE || shownPage == PAGE_FACES) {
    faceShapes(faceShown, false);
    faceTitle.redraw();
    msgRedraw();
  }
  for (int i = 0; i < tileCount; i++) tileFrame(i, i == tileSel, false);
  for (int i = 0; i < slotCount; i++) slots[i].redraw();
}

// Face page: emotion, blinking. Drive page: armed state.
static void updatePage() {
  if (shownPage != page) return;
  uint32_t now = millis();
  if (photoOnScreen) {
    if ((int32_t)(now - photoUntil) >= 0) showPage();
    return;
  }
  if (page == PAGE_FACE || page == PAGE_FACES) {
    int f = desiredFace();
    bool canBlink = page == PAGE_FACE && eyeHeight(f) >= 26 && f != 20;
    if (!canBlink) blinkClosed = false;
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
  if (page == PAGE_GAMES && stateSlot) {
    String s = String(modeChoice ? "2 players" : "1 player") + "  " +
               (levelChoice == 0 ? "Easy" : levelChoice == 1 ? "Medium" : "Hard");
    stateSlot->set(s, INK, MINT);
  }
  bool wifiUp = WiFi.status() == WL_CONNECTED;
  if (wifiUp != shownWifi && BMO_WIFI_SSID[0]) {
    shownWifi = wifiUp;
    if (!BMO_DEVICE_TOKEN[0]) uiMessage("Wi-Fi OK, but no device token in LocalConfig.h");
    else uiMessage(wifiUp ? (muted ? "Wi-Fi OK. Hold Talk 1 s, then press Talk" : "Wi-Fi OK. Press Talk") : "Wi-Fi lost");
  }
  if (driveNotice.length()) {
    uiMessage(driveNotice);
    driveNotice = "";
  }
  if (laterNotice.length() && (int32_t)(now - laterNoticeAt) >= 0) {
    uiMessage(laterNotice);
    laterNotice = "";
  }
  for (int i = 0; i < 2; i++) {
    int st = pairState[i].load();
    if (st == shownPair[i]) continue;
    shownPair[i] = st;
    if (st == 2) uiMessage("Controller " + String(i + 1) + " paired");
    if (st == 3) uiMessage("Controller " + String(i + 1) + " failed: " + String(pairWhy[i]));
    if (page == PAGE_SETTINGS && i < tileCount) slots[1 + i].set(settingLabel(i), INK, MINT);
  }
}

// Full screen restart: hardware RESET and the whole start-up, exactly as at power-on (the proven
// path), then the page is painted again. ~4.5 s at 1 MHz, with a short white flash.
// The message on the face (an answer, for example) is kept.
static bool restartScreen() {
  MsgLine keep[3];
  int keepCount = msgCount;
  for (int i = 0; i < 3; i++) keep[i] = msgLines[i];
  bool ok = startScreen(cfg.spiMHz, MINT);
  shownPage = -2;  // the start-up painted the screen mint
  screenDark = photoOnScreen = false;
  forgetWidgets();
  if (game >= 0) gameFull = gameDirty = true;
  else showPage();
  if (game < 0 && (page == PAGE_FACE || page == PAGE_FACES) && shownPage == page && keepCount) {
    msgErase();  // the page's default line, then the message that was on the screen
    for (int i = 0; i < 3; i++) msgLines[i] = keep[i];
    msgCount = keepCount;
    msgRedraw();
  }
  lastReassert = lastHeal = lastFullReset = millis();
  return ok;
}

// Keeps the screen correct over long runs: settings re-sent every 0.5 s, and the mint pages
// repainted in 20-row bands (one every 1.5 s, the whole screen in 24 s). The page is drawn
// off-screen first and only the finished band is sent, so nothing flickers. The band is sent
// one row per drawing window: in V19 it went as one 28 KB block, and one garbled byte on the
// wires turned the whole band blue or yellow, or put it upside down at the other edge.
static void screenMaintenance() {
  if (!screenReady || audioActive || micActive || motorRequest.load()) return;
  uint32_t now = millis();
  // Automatic full restart (AUTORESET), as a safety net for a screen that broke completely.
  // Never during a game, a photo, driving, a question to the AI, or within 5 s of a press.
  if (cfg.autoReset && now - lastFullReset >= (uint32_t)cfg.autoReset * 1000u && game < 0 && !photoOnScreen &&
      !driveArmed && !netBusy && now - lastInputAt > 5000) {
    restartScreen();
    return;
  }
  if (reassertMs && now - lastReassert >= reassertMs) {
    lastReassert = now;
    reassertPanel();
  }
  if (game >= 0) {  // during a game: 5 rows every 0.5 s (a ~60 ms pause), the whole screen in 32 s
    if (game == 3 || game == 4) return;  // Connect Four and Ping Pong: kept exactly as they were
    if (!cfg.heal || now - lastHeal < 500 || !renderGameToCanvas()) return;
    lastHeal = now;
    int g0 = gameBand * 5;
    gameBand = (gameBand + 1) % 64;
    tft.startWrite();
    for (int y = g0; y < g0 + 5; y++) {
      tft.setClipRect(0, y, 480, 1);
      canvas.pushSprite(&tft, 0, 0);
    }
    tft.endWrite();
    tft.clearClipRect();
    return;
  }
  if (!cfg.heal || photoOnScreen || shownPage != page || now - lastHeal < 1500) return;
  lastHeal = now;
  int y0 = healBand * 20;
  healBand = (healBand + 1) % 16;
  if (canvasReady) {
    canvas.fillScreen(MINT);
    G = &canvas;
    redrawAll();
    G = &tft;
    tft.startWrite();
    for (int y = y0; y < y0 + 20; y++) {  // one row per window
      tft.setClipRect(0, y, 480, 1);
      canvas.pushSprite(&tft, 0, 0);
    }
    tft.endWrite();
  } else {
    tft.setClipRect(0, y0, 480, 20);
    for (int y = y0; y < y0 + 20; y++) tft.fillRect(0, y, 480, 1, MINT);
    redrawAll();
  }
  tft.clearClipRect();
}

// ---------------------------------------------------------------- photo on screen
static bool jpegSize(const uint8_t* d, size_t n, int& w, int& h) {
  size_t i = 2;
  while (i + 9 < n) {
    if (d[i] != 0xFF) return false;
    uint8_t m = d[i + 1];
    if (m >= 0xC0 && m <= 0xC3) {
      h = (d[i + 5] << 8) | d[i + 6];
      w = (d[i + 7] << 8) | d[i + 8];
      return w > 0 && h > 0;
    }
    i += 2 + ((d[i + 2] << 8) | d[i + 3]);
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
  Serial.printf("PHOTO shown (%dx%d, %u bytes)\n", w, h, (unsigned)len);
}

// ---------------------------------------------------------------- actions
static void stopAll() {
  padTestUntil = 0;
  disarmDrive("stopped");
  voiceCapture = micEcho = false;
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

static bool askText(const String& text) {
  NetRequest* q = new NetRequest;
  q->job = NetJob::TextTurn;
  q->text = text;
  q->lang = langCode(cfg.lang);
  q->voice = voiceHeader();
  q->context = conversationContext;
  return startNet(q);
}

static void onTalk() {
  if (micActive) {  // second press: send what was said so far
    micStopEarly = true;
    return;
  }
  if (muted) {
    uiMessage("Microphone is off: hold Talk 1 s to turn it on");
    return;
  }
  if (netBusy) {
    uiMessage("Still thinking...");
    return;
  }
  if (audioActive) stopAudio();  // interrupt BMO and listen
  disarmDrive("Talk");
  if (game >= 0 || page != PAGE_FACE) navigate(PAGE_FACE);
  showPage();
  faceSet(FaceLook{F_LISTENING, false});
  msgShow(cfg.vad ? "Listening... (Talk again = send now)" : "Listening for 8 s (Talk again = send)");
  voiceCapture = startMic(cfg.vad);
  if (!voiceCapture) uiMessage("Microphone failed to start");
}

static void requestPhoto() {
  if (netBusy || audioActive || micActive) return;
  disarmDrive("photo");
  NetRequest* q = new NetRequest;
  q->job = NetJob::Photo;
  if (startNet(q)) uiMessage("Taking a photo...");
}

static void startSpeechTest(const char* lang) {
  NetRequest* q = new NetRequest;
  q->job = NetJob::SpeechTest;
  q->text = lang;
  q->voice = !strcmp(lang, "ar") && cfg.arVoice < 3 ? kArabicVoices[cfg.arVoice] : "";
  if (startNet(q)) uiMessage(String("Testing the ") + (!strcmp(lang, "ar") ? "Arabic" : "English") + " voice...");
  else uiMessage("Busy: try again");
}

static void startHealth() {
  NetRequest* q = new NetRequest;
  q->job = NetJob::Health;
  if (startNet(q)) uiMessage("Checking the gateway...");
}

// ---------------------------------------------------------------- results
static void handleMicEnd() {
  if (voiceCapture) {
    voiceCapture = false;
    if (micEnd == MicEnd::Failed || micCount < MIC_MIN_SAMPLES) {
      uiMessage("Recording failed or too short");
    } else {
      NetRequest* q = new NetRequest;
      q->job = NetJob::VoiceTurn;
      q->samples = micCount;
      q->lang = langCode(cfg.lang);
      q->voice = voiceHeader();
      q->context = conversationContext;
      if (startNet(q)) uiMessage("Thinking...");
      else uiMessage((int32_t)(millis() - netCooldownUntil) < 0 ? "Free limit reached: wait a minute" : "AI busy");
    }
  } else if (micEcho) {
    micEcho = false;
    if (micEnd != MicEnd::Failed && !playRecording()) Serial.println("PLAY FAILED");
  }
}

static void handleNetwork() {
  NetResult* r = nullptr;
  if (!netResults || xQueueReceive(netResults, &r, 0) != pdTRUE) return;
  bool cancelled = netCancelled;
  netBusy = false;
  if (cancelled) {
    Serial.println("NETWORK: result discarded (cancelled)");
    freeResult(r);
    return;
  }
  switch (r->job) {
    case NetJob::VoiceTurn:
    case NetJob::TextTurn: {
      if (r->ctx == bmo::CtxAction::Replace) conversationContext = r->context;
      else if (r->ctx == bmo::CtxAction::Clear) conversationContext = "";
      if (r->rateLimited) netCooldownUntil = millis() + 60000;
      if (r->transcript.length() && r->job == NetJob::VoiceTurn) Serial.println("YOU SAID: " + r->transcript);
      if (r->ignore) {
        uiMessage("I didn't catch that. Press Talk and try again.");
        break;
      }
      if (!r->text.length()) {
        faceEmotion = "sad";
        faceUntil = millis() + 4000;
        uiMessage(r->error.length() ? r->error : "No answer");
        break;
      }
      Serial.printf("BMO (%s, %s): %s\n", r->lang.c_str(), r->emotion.c_str(), r->text.c_str());
      String noVoice = r->error;  // why there is no voice (empty = there is one)
      if (r->photo) Serial.println("PHOTO TAKEN (open the camera's /latest page to see it)");
      faceEmotion = r->emotion;
      faceUntil = millis() + 6000;
      if (game < 0 && page != PAGE_FACE) navigate(PAGE_FACE);  // the answer is shown and spoken on the face
      if (r->jpeg) showPhoto(r->jpeg, r->jpegLen);
      bool here = page == PAGE_FACE && game < 0;
      if (here && !photoOnScreen) {
        pendingMsgSet = false;
        msgShow(r->display.length() ? r->display : r->text, r->display.length() && r->displayRtl);
        faceSet(FaceLook{faceForEmotion(faceEmotion), false});
      }
      if (r->pcm && here) {
        if (playReply(r->pcm, r->samples, r->rate)) {
          Serial.printf("BMO SPEAKING: %.1f s at %lu Hz, volume %d%%\n", r->samples / (float)r->rate,
                        (unsigned long)r->rate, cfg.volume);
          r->pcm = nullptr;  // owned by the speaker now
        } else {
          noVoice = audioReady ? "the speaker could not start" : "the speaker did not start at power-on (check its wires)";
        }
      } else if (r->pcm) {
        noVoice = "not spoken during a game";
      }
      if (noVoice.length()) {  // shown on the screen after the answer has been read
        Serial.println("NO VOICE: " + noVoice);
        laterNotice = "No voice: " + noVoice;
        laterNoticeAt = millis() + 6000;
      }
      break;
    }
    case NetJob::Photo:
      if (r->photo) {
        uiMessage(r->jpeg ? "Photo taken!" : "Photo taken (saved on the camera)");
        if (r->jpeg) showPhoto(r->jpeg, r->jpegLen);
      } else {
        uiMessage(r->error);
      }
      break;
    case NetJob::SpeechTest:
    case NetJob::Health:
      uiMessage(r->text.length() ? r->text : r->error);
      break;
  }
  freeResult(r);
}

// ---------------------------------------------------------------- controller input
static int hatDir(const PadState& p) {
  int h = p.hat;
  if (h == 1 || h == 2 || h == 8) return 1;  // up
  if (h == 3 || h == 4) return 2;            // right
  if (h == 5 || h == 6) return 3;            // down
  if (h == 7) return 4;                      // left
  if (abs(p.x) > 18000 || abs(p.y) > 18000) return abs(p.x) > abs(p.y) ? (p.x > 0 ? 2 : 4) : (p.y > 0 ? 3 : 1);
  return 0;
}

static void startGameFromMenu() {
  int two = gameIndex == 6 ? 1 : gameIndex == 2 ? 0 : modeChoice;
  if (two && (!padConnected(0) || !padConnected(1))) {
    uiMessage("Connect two controllers first");
    return;
  }
  stopAll();
  driveMode = false;
  resetGame(gameIndex, two, levelChoice);
}

static void settingsAction(int i) {
  switch (i) {
    case 0:
    case 1:
      stopAll();
      if (padConnected(i)) uiMessage("Controller " + String(i + 1) + " already connected");
      else if (requestPair(i, false)) uiMessage("Hold the Xbox pair button now...");
      else uiMessage("Bluetooth busy: try again");
      break;
    case 2: cfg.lang = (cfg.lang + 1) % 3; break;
    case 3: cfg.arVoice = (cfg.arVoice + 1) % 4; break;
    case 4: cfg.volume = cfg.volume >= 100 ? 10 : cfg.volume + 15 > 100 ? 100 : cfg.volume + 15; break;
    case 5: cfg.vad = !cfg.vad; break;
    case 6: startSpeechTest("ar"); break;
    default: startHealth(); break;
  }
  if (i >= 2 && i <= 5) {
    saveSettings();
    slots[1 + i].set(settingLabel(i), INK, MINT);
    Serial.println("SETTING " + settingLabel(i));
  }
}

static void uiInput(int dx, int dy, uint16_t edge, int who) {
  lastInputAt = millis();
  if (photoOnScreen) {
    if (edge) showPage();
    return;
  }
  if (game >= 0) {
    if ((edge & PB) && who == 0) {
      navigate(PAGE_GAMES);
      return;
    }
    if (((edge & PMENU) || (game == 2 && (edge & PA) && !winner)) && who == 0) {
      paused = !paused;
      gameFull = gameDirty = true;
      return;
    }
    gameMove(dx, dy, edge & PA, who);
    return;
  }
  if (who) return;
  if (edge & PB) {
    navigate(page == PAGE_HOME ? PAGE_FACE : PAGE_HOME);
    return;
  }
  switch (page) {
    case PAGE_FACE:
      if (edge & PA) navigate(PAGE_HOME);
      break;
    case PAGE_HOME:
      if (dx || dy) {
        menuIndex = (menuIndex + dx + dy * 2 + 6) % 6;
        tileSelect(menuIndex);
      }
      if (edge & PA) navigate(menuIndex == 0 ? PAGE_FACE : menuIndex + 1);
      break;
    case PAGE_GAMES:
      if (dx || dy) {
        gameIndex = (gameIndex + dx + dy * 2 + 7) % 7;
        tileSelect(gameIndex);
      }
      if (edge & PX) modeChoice = !modeChoice;
      if (edge & PY) levelChoice = (levelChoice + 1) % 3;
      if (edge & PA) startGameFromMenu();
      break;
    case PAGE_DRIVE:
      if (edge & PX) {
        String why;
        if (canArm(why)) {
          driveArmed = true;
          driveNeutral = false;
          uiMessage("Armed: release LB, centre the stick");
        } else {
          uiMessage("Cannot arm: " + why);
        }
      }
      break;
    case PAGE_CAMERA:
      if (edge & PA) requestPhoto();
      break;
    case PAGE_FACES:
      if (dx || dy) faceIndex = (faceIndex + dx + dy + 31) % 31;
      break;
    case PAGE_SETTINGS:
      if (dx || dy) {
        settingsIndex = (settingsIndex + dy + dx + 8) % 8;
        tileSelect(settingsIndex);
      }
      if (edge & PA) settingsAction(settingsIndex);
      break;
  }
}

// ---------------------------------------------------------------- controller test (PADTEST)
static bool padTestOn() { return padTestUntil && (int32_t)(millis() - padTestUntil) < 0; }

static String buttonNames(uint16_t b) {  // bit order of parseXboxReport (Xbox BLE firmware 5.x)
  static const char* const kNames[16] = {"A",    "B",    "bit2", "X",    "Y",  "bit5", "LB", "RB",
                                         "bit8", "bit9", "View", "Menu", "Xbox", "LS", "RS", "Share"};
  String s;
  for (int i = 0; i < 16; i++) {
    if (!(b & (1u << i))) continue;
    if (s.length()) s += ' ';
    s += kNames[i];
  }
  return s;
}

static void startPadTest() {
  if (game >= 0) navigate(PAGE_HOME);
  stopAll();  // wheels disarmed; nothing else runs while testing
  padTestUntil = millis() + 60000;
  String who = String("P1 ") + (padConnected(0) ? "connected" : "not connected") + ", P2 " +
               (padConnected(1) ? "connected" : "not connected");
  Serial.println("PADTEST on for 60 s: press buttons and move the sticks. Send PADTEST again to finish. " + who);
  uiMessage("Controller test: press buttons. " + who);
}

// One controller's new presses, shown on the screen and printed. Nothing acts on them.
static void reportPadTest(int i, const PadState& p, uint16_t pressed, int dir, bool dirChanged) {
  static const char* const kDir[5] = {"", "up", "right", "down", "left"};
  if (!pressed && !(dir && dirChanged)) return;
  String what = buttonNames(pressed);
  if (dir && dirChanged) {
    if (what.length()) what += " + ";
    what += kDir[dir];
  }
  uiMessage("P" + String(i + 1) + ": " + what);
  Serial.printf("PADTEST P%d new=%s held=%s | left stick x=%d y=%d | right stick x=%d y=%d | hat=%u | %lu reports\n",
                i + 1, what.c_str(), buttonNames(p.buttons).c_str(), p.x, p.y, p.rx, p.ry, p.hat,
                (unsigned long)p.reports);
}

static void pollPads() {
  PadState p[2] = {padLive(0), padLive(1)};
  uint16_t e[2] = {0, 0};
  bool testing = padTestOn();
  if (padTestUntil && !testing) {
    padTestUntil = 0;
    uiMessage("Controller test finished");
  }
  for (int i = 0; i < 2; i++) {
    if (!p[i].valid) {  // disconnected
      prevButtons[i] = 0;
      prevDir[i] = 0;
      continue;
    }
    e[i] = p[i].buttons & ~prevButtons[i];
    prevButtons[i] = p[i].buttons;
    if (testing) {
      int d = hatDir(p[i]);
      reportPadTest(i, p[i], e[i], d, d != prevDir[i]);
      prevDir[i] = d;
      e[i] = 0;
      continue;
    }
    int d = hatDir(p[i]), dx = 0, dy = 0;
    if (d && (d != prevDir[i] || millis() - dirAt[i] > 300)) {
      dirAt[i] = millis();
      dx = d == 2 ? 1 : d == 4 ? -1 : 0;
      dy = d == 3 ? 1 : d == 1 ? -1 : 0;
    }
    prevDir[i] = d;
    if (dx || dy || e[i]) uiInput(dx, dy, e[i], i);
  }
  if (game >= 0) {
    realGame(p[0], p[1], e[0], e[1]);
    botMove();
  }
}

static void handleButtons() {
  for (int b; (b = nextButton()) >= 0;) {
    lastInputAt = millis();
    if (b == BTN_STOP) {
      stopAll();
      if (game >= 0) {
        paused = true;
        gameDirty = true;
      }
      if (photoOnScreen) showPage();
      uiMessage("Stopped");
    } else if (b == BTN_MUTE) {
      muted = !muted;
      if (muted) stopAll();
      uiMessage(muted ? "Microphone off (hold Talk 1 s = on)" : "Microphone on: press Talk");
    } else if (b == BTN_TALK) {
      if (photoOnScreen) showPage();
      onTalk();
    }
  }
}

// Reconnect saved controllers now and then, only while nothing else is happening.
static void bleMaintenance() {
  if (!bleReady || bleBusy || driveArmed || game >= 0 || netBusy || audioActive || micActive) return;
  if (millis() - lastPadRetry < 20000) return;
  lastPadRetry = millis();
  for (int i = 0; i < 2; i++)
    if (padKnown[i] && !padConnected(i)) {
      requestPair(i, true);
      return;
    }
}

// ---------------------------------------------------------------- Serial commands
static void printStatus() {
  Serial.printf("BMO %s | screen=%d (%d MHz) mic=%d speaker=%d range=%d pwm=%d motorTask=%d\n", BMO_VERSION,
                screenReady, cfg.spiMHz, micReady, audioReady, rangeReady, pwmReady, motorTaskReady);
  Serial.printf("muted=%d net=%d wifi=%d ip=%s page=%d game=%d driveArmed=%d ctx=%u chars\n", muted, (bool)netBusy,
                WiFi.status() == WL_CONNECTED, WiFi.localIP().toString().c_str(), page, game, driveArmed,
                (unsigned)conversationContext.length());
  Serial.printf("lang=%s arabicVoice=%s volume=%d%% vad=%d heal=%d | heap=%u psram=%u\n", langName(cfg.lang),
                arVoiceName(cfg.arVoice), cfg.volume, cfg.vad, cfg.heal, (unsigned)ESP.getFreeHeap(),
                (unsigned)ESP.getFreePsram());
  Serial.printf("top speed %d%% | screen full restart every %d s (0 = off) | last restart: %s | unexpected restarts since power-on: %u | up %lu s\n", cfg.driveSpeed, cfg.autoReset, restartWhy,
                (unsigned)restartCount, (unsigned long)(millis() / 1000));
  Serial.printf("config: wifi=%s token=%s camera=%s motors=%s\n", BMO_WIFI_SSID[0] ? "set" : "MISSING",
                BMO_DEVICE_TOKEN[0] ? "set" : "MISSING", cameraConfigured() ? "set" : "not set",
                BMO_MOTOR_TEST_ENABLED ? "enabled" : "disabled");
  rangeReport();
  printPads();
}

static void printHelp() {
  Serial.println(
      "STATUS HELP WIFI HEALTH | MUTE UNMUTE TALK ASK <text> LANG AUTO|EN|AR VOICE FAHAD|SULTAN|LULWA|DEFAULT\n"
      "VOLUME <0-100> SPEECHTEST AR|EN TONE MIC PLAY VAD ON|OFF | STOP | HOME FACE FACES GAMES SETTINGS CAMERA\n"
      "GAME 1..7 [2P] [EASY|HARD] UP DOWN LEFT RIGHT A B X Y PAUSE STATS | PAIR1 PAIR2 PADSTATUS PADTEST\n"
      "DRIVE ARM DISARM DIST FLIPA FLIPB WHEELS SPEED <20-100> | PHOTO | SPI <1-20> SCREEN AUTORESET <s> HEAL ON|OFF KEEP <ms>\n"
      "Buttons: Talk = press; hold Talk 1 s = microphone on/off; Stop = stop everything");
}

static void command(String cmd) {
  lastInputAt = millis();
  cmd.trim();
  String up = cmd;
  up.toUpperCase();
  auto arg = [&](int n) { String a = cmd.substring(n); a.trim(); return a; };
  if (up == "STOP") {
    stopAll();
    if (game >= 0) {
      paused = true;
      gameDirty = true;
    }
    Serial.println("ALL STOPPED");
  } else if (up == "STATUS") printStatus();
  else if (up == "HELP" || up == "?") printHelp();
  else if (up == "WIFI") {
    if (WiFi.status() == WL_CONNECTED) Serial.printf("WIFI CONNECTED | IP %s\n", WiFi.localIP().toString().c_str());
    else wifiStart();
  } else if (up == "HEALTH") startHealth();
  else if (up == "MUTE") {
    muted = true;
    stopAll();
    uiMessage("Microphone off");
  } else if (up == "UNMUTE") {
    muted = false;
    uiMessage("Microphone on: press Talk");
  } else if (up == "TALK") onTalk();
  else if (up.startsWith("ASK ")) {
    if (netBusy || micActive) {
      Serial.println("BUSY");
      return;
    }
    stopAudio();
    if (game >= 0 || page != PAGE_FACE) navigate(PAGE_FACE);
    if (askText(arg(4))) uiMessage("Thinking...");
    else uiMessage("AI busy or cooling down after the free limit");
  } else if (up.startsWith("LANG ")) {
    cfg.lang = up.endsWith("AR") ? LANG_AR : up.endsWith("EN") ? LANG_EN : LANG_AUTO;
    saveSettings();
    Serial.printf("LANGUAGE %s\n", langName(cfg.lang));
  } else if (up.startsWith("VOICE ")) {
    String v = arg(6);
    v.toLowerCase();
    cfg.arVoice = kArabicVoiceDefault;
    for (int i = 0; i < 3; i++)
      if (v == kArabicVoices[i]) cfg.arVoice = i;
    saveSettings();
    Serial.printf("ARABIC VOICE %s (English answers use the gateway's English voice, Troy)\n", arVoiceName(cfg.arVoice));
  } else if (up.startsWith("VOLUME ")) {
    cfg.volume = constrain(arg(7).toInt(), 0, 100);
    saveSettings();
    Serial.printf("VOLUME %d%%\n", cfg.volume);
  } else if (up.startsWith("SPEECHTEST")) startSpeechTest(up.endsWith("EN") ? "en" : "ar");
  else if (up == "TONE") {
    if (micActive || netBusy) return;
    stopAudio();
    Serial.println(playTone() ? "TONE 440 Hz, 1 s" : "TONE FAILED");
  } else if (up == "MIC") {
    if (netBusy || audioActive || micActive) return;
    disarmDrive("MIC");
    micEcho = startMic(false, MIC_RATE * 4);
  } else if (up == "PLAY") {
    if (!micActive && !netBusy) Serial.println(playRecording() ? "PLAYING THE RECORDING" : "NOTHING TO PLAY");
  } else if (up == "VAD ON" || up == "VAD OFF") {
    cfg.vad = up == "VAD ON";
    saveSettings();
    Serial.printf("STOP ON SILENCE %s\n", cfg.vad ? "ON" : "OFF");
  } else if (up == "HOME") navigate(PAGE_HOME);
  else if (up == "FACE") navigate(PAGE_FACE);
  else if (up == "FACES") navigate(PAGE_FACES);
  else if (up == "GAMES") navigate(PAGE_GAMES);
  else if (up == "SETTINGS") navigate(PAGE_SETTINGS);
  else if (up == "CAMERA") navigate(PAGE_CAMERA);
  else if (up == "DRIVE") navigate(PAGE_DRIVE);
  else if (up == "ARM") {
    if (driveMode) uiInput(0, 0, PX, 0);
    else Serial.println("Send DRIVE first");
  } else if (up == "DISARM") disarmDrive("DISARM command");
  else if (up == "WHEELS") {
    String why;
    if (startWheelTest(why)) Serial.printf("WHEELS: left wheel 1 s, then right wheel 1 s, at %d%% (wheels lifted!). Stop ends it.\n", cfg.driveSpeed);
    else Serial.println("WHEELS: cannot start: " + why);
  } else if (up.startsWith("SPEED ")) {
    cfg.driveSpeed = constrain(arg(6).toInt(), 20, 100);
    saveSettings();
    Serial.printf("TOP SPEED %d%% power (saved)\n", cfg.driveSpeed);
  }
  else if (up == "FLIPA" || up == "FLIPB") {
    disarmDrive("wheel direction changed");
    bool& r = up == "FLIPA" ? reverseA : reverseB;
    r = !r;
    Serial.printf("reverseA=%d reverseB=%d (not saved; tell us which is right)\n", reverseA, reverseB);
  } else if (up == "PAIR1" || up == "PAIR2") settingsAction(up == "PAIR2" ? 1 : 0);
  else if (up == "PADSTATUS") printPads();
  else if (up == "PADTEST") {
    if (padTestOn()) {
      padTestUntil = 0;
      uiMessage("Controller test finished");
    } else {
      startPadTest();
    }
  }
  else if (up == "DIST") rangeReport();
  else if (up == "PHOTO") {
    if (game >= 0) navigate(PAGE_CAMERA);
    requestPhoto();
  } else if (up.startsWith("GAME ")) {
    int g = cmd.substring(5, 6).toInt() - 1;
    if (g >= 0 && g < 7) {
      navigate(PAGE_GAMES);
      gameIndex = g;
      modeChoice = up.indexOf(" 2P") >= 0;
      levelChoice = up.indexOf(" HARD") >= 0 ? 2 : up.indexOf(" EASY") >= 0 ? 0 : 1;
      startGameFromMenu();
    }
  } else if (up == "UP" || up == "DOWN" || up == "LEFT" || up == "RIGHT" || up == "A" || up == "B" || up == "X" ||
             up == "Y" || up == "PAUSE") {
    uiInput(up == "RIGHT" ? 1 : up == "LEFT" ? -1 : 0, up == "DOWN" ? 1 : up == "UP" ? -1 : 0,
            up == "A" ? PA : up == "B" ? PB : up == "X" ? PX : up == "Y" ? PY : up == "PAUSE" ? PMENU : 0, 0);
  } else if (up == "STATS") {
    for (int i = 0; i < 7; i++)
      Serial.printf("%s: P1=%d P2=%d draws=%d\n", gameNames[i], gameStats[i][0], gameStats[i][1], gameStats[i][2]);
    Serial.printf("Snake best=%d\n", bestSnake);
  } else if (up.startsWith("SPI ")) {
    int mhz = constrain(arg(4).toInt(), 1, 20);
    cfg.spiMHz = mhz;
    saveSettings();
    tft.setSpeedMHz(mhz);
    shownPage = -1;
    showPage();
    Serial.printf("SCREEN SPI %d MHz (saved). If the picture breaks: SPI 1, or hold Stop while powering on\n", mhz);
  } else if (up == "SCREEN") {
    stopAll();
    Serial.printf("SCREEN RESTART %s\n", restartScreen() ? "ok" : "FAILED");
  } else if (up.startsWith("AUTORESET")) {
    cfg.autoReset = constrain(arg(9).toInt(), 0, 600);
    saveSettings();
    if (cfg.autoReset) Serial.printf("SCREEN FULL RESTART EVERY %d s (saved)\n", cfg.autoReset);
    else Serial.println("SCREEN FULL RESTART OFF (saved)");
  } else if (up.startsWith("KEEP ")) {  // screen test: how often all settings are re-sent
    reassertMs = (uint32_t)constrain(arg(5).toInt(), 0, 60000);
    if (reassertMs) Serial.printf("SCREEN SETTINGS RE-SENT EVERY %lu ms (test only, not saved)\n", (unsigned long)reassertMs);
    else Serial.println("SCREEN SETTINGS NOT RE-SENT (test only; a restart goes back to every 500 ms)");
  } else if (up == "HEAL ON" || up == "HEAL OFF") {
    cfg.heal = up == "HEAL ON";
    saveSettings();
    Serial.printf("SCREEN BAND REPAIR %s\n", cfg.heal ? "ON" : "OFF");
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
