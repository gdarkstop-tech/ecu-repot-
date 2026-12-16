// Host tests for BmoLogic.h:  g++ -std=c++17 -I../BMO logic_test.cpp -o logic_test && ./logic_test
#include <cassert>
#include <cstdio>
#include <string>

#include "../BMO/BmoLogic.h"

using namespace bmo;

static int checks = 0;
#define CHECK(x) (assert(x), ++checks)

int main() {
  // ctx rules (docs/PROTOCOL.md "Conversation memory")
  CHECK(ctxAction(false, nullptr) == CtxAction::Keep);
  CHECK(ctxAction(true, "") == CtxAction::Clear);
  CHECK(ctxAction(true, "abc-_DEF012=") == CtxAction::Replace);
  CHECK(ctxAction(true, "abc def") == CtxAction::Clear);
  CHECK(ctxAction(true, std::string(3000, 'a').c_str()) == CtxAction::Replace);
  CHECK(ctxAction(true, std::string(3001, 'a').c_str()) == CtxAction::Clear);

  // audio content type
  uint32_t rate = 0;
  CHECK(parseL16("audio/L16;rate=24000;channels=1", &rate) == 1 && rate == 24000);
  CHECK(parseL16("audio/l16; rate=16000", &rate) == 1 && rate == 16000);
  CHECK(parseL16("audio/L16;rate=24000;channels=2", &rate) == -1);
  CHECK(parseL16("audio/L16;rate=96000", &rate) == -1);
  CHECK(parseL16("application/json", &rate) == 0);
  CHECK(parseL16(nullptr, &rate) == 0);

  // audio path
  CHECK(safeAudioPath("/v1/turns/XQtWAr7K-l_z/audio"));
  CHECK(!safeAudioPath("https://evil.example/v1/x"));
  CHECK(!safeAudioPath("/v1/turns/../../x"));
  CHECK(!safeAudioPath("/v1/turns/a b"));
  CHECK(!safeAudioPath("/v2/turns/x"));

  // photo by voice: transcript phrases only
  CHECK(isCameraCommand("Take a picture."));
  CHECK(isCameraCommand("  take a photo!"));
  CHECK(isCameraCommand("BMO, take a picture?"));
  CHECK(isCameraCommand("\xd8\xb5\xd9\x88\xd8\xb1\xd9\x86\xd9\x8a\xd8\x9f"));      // صورني؟
  CHECK(isCameraCommand("\xd8\xae\xd8\xaf \xd8\xb5\xd9\x88\xd8\xb1\xd8\xa9."));     // خد صورة.
  CHECK(!isCameraCommand("can you take a picture of the moon"));
  CHECK(!isCameraCommand("picture"));
  CHECK(!isCameraCommand(""));

  // driving: dead zone, 49 % cap, front sensor blocks forward only
  CHECK(axisDuty(6000) == 0 && axisDuty(-6000) == 0);
  CHECK(axisDuty(32767) == 124 && axisDuty(-32768) == -125);
  DriveMix m = mixDrive(0, -32768, false);  // stick fully up = forward
  CHECK(m.left == 125 && m.right == 125 && !m.forwardBlocked);
  m = mixDrive(0, -32768, true);
  CHECK(m.left == 0 && m.right == 0 && m.forwardBlocked);
  m = mixDrive(0, 32767, true);  // reverse is allowed when the front is blocked
  CHECK(m.left == -124 && m.right == -124 && !m.forwardBlocked);
  m = mixDrive(32767, 0, true);  // spinning in place swings the front: refused
  CHECK(m.left == 0 && m.right == 0 && m.forwardBlocked);
  m = mixDrive(32767, 0, false);
  CHECK(m.left == 124 && m.right == -124);

  // front distance: nothing in range keeps driving, close stops, broken sensor is invalid
  CHECK(classifyRange(4, 0xFFFF, false) == RangeVerdict::Clear);   // nothing in front
  CHECK(classifyRange(4, 0xFFFF, true) == RangeVerdict::Clear);
  CHECK(classifyRange(0, 1500, true) == RangeVerdict::Clear);
  CHECK(classifyRange(0, 8190, false) == RangeVerdict::Clear);
  CHECK(classifyRange(0, 200, false) == RangeVerdict::Blocked);
  CHECK(classifyRange(0, 150, false) == RangeVerdict::Blocked);
  CHECK(classifyRange(0, 0, false) == RangeVerdict::Blocked);
  CHECK(classifyRange(0, 210, true) == RangeVerdict::Blocked);     // hysteresis
  CHECK(classifyRange(0, 210, false) == RangeVerdict::Clear);
  CHECK(classifyRange(0, 220, true) == RangeVerdict::Clear);
  CHECK(classifyRange(3, 0, false) == RangeVerdict::Blocked);      // too close to measure
  CHECK(classifyRange(2, 900, false) == RangeVerdict::Clear);      // weak but far
  CHECK(classifyRange(2, 120, false) == RangeVerdict::Blocked);    // weak and near
  CHECK(classifyRange(1, 0xFFFF, false) == RangeVerdict::Blocked);
  CHECK(classifyRange(5, 900, false) == RangeVerdict::Invalid);    // hardware fail
  CHECK(classifyRange(255, 0xFFFF, false) == RangeVerdict::Invalid);  // I2C error

  // Xbox report
  uint8_t rep[16] = {0x00, 0x80, 0xff, 0xff, 0x00, 0x80, 0x00, 0x80, 0, 0, 0, 0, 3, 0x49, 0x08, 0};
  PadReport pr{};
  CHECK(parseXboxReport(rep, 16, pr));
  CHECK(pr.x == 0 && pr.y == 32767 && pr.hat == 3 && pr.buttons == 0x0849);  // A, X, LB, Menu
  CHECK(!parseXboxReport(rep, 15, pr));
  {  // longer report (newer firmware): accepted, Share = byte 15 bit 0 -> bit 15
    uint8_t rep17[17] = {0x00, 0x80, 0xff, 0xff, 0x00, 0x80, 0x00, 0x80, 0, 0, 0, 0, 3, 0x49, 0x08, 0x01, 0x00};
    PadReport p17{};
    CHECK(parseXboxReport(rep17, 17, p17));
    CHECK(p17.hat == 3 && p17.buttons == (0x0849 | 0x8000));
  }
  rep[12] = 9;
  CHECK(!parseXboxReport(rep, 16, pr));

  // base64 (speech test audio)
  {
    uint8_t out[16];
    CHECK(base64Decode("SGVsbG8h", 8, out, sizeof(out)) == 6 && !memcmp(out, "Hello!", 6));
    CHECK(base64Decode("AAEC/w==", 8, out, sizeof(out)) == 4 && out[0] == 0 && out[1] == 1 && out[2] == 2 && out[3] == 255);
    CHECK(base64Decode("A?==", 4, out, sizeof(out)) == -1);
    CHECK(base64Decode("SGVsbG8h", 8, out, 3) == -1);
  }

  // end of speech: quiet room 40, speech 1500 for 1 s, then quiet
  {
    SpeechEnd vad;
    int i = 0;
    SpeechEnd::Result r = SpeechEnd::Continue;
    for (; i < 10; i++) r = vad.update(40);
    CHECK(vad.floorLevel == 40);
    for (; i < 60 && r == SpeechEnd::Continue; i++) r = vad.update(1500);
    CHECK(vad.speechSeen && r == SpeechEnd::Continue);
    int quiet = 0;
    while (r == SpeechEnd::Continue) { r = vad.update(50); quiet++; }
    CHECK(r == SpeechEnd::Ended && quiet == 50);  // 1.0 s of quiet ends the recording
  }
  {
    SpeechEnd vad;  // nobody speaks: stop after 4 s
    SpeechEnd::Result r = SpeechEnd::Continue;
    int n = 0;
    while (r == SpeechEnd::Continue) { r = vad.update(60); n++; }
    CHECK(r == SpeechEnd::NoSpeech && n == 200);
  }
  {
    SpeechEnd vad;  // short pauses inside a sentence do not end it
    SpeechEnd::Result r = SpeechEnd::Continue;
    for (int i = 0; i < 10; i++) vad.update(40);
    for (int k = 0; k < 5 && r == SpeechEnd::Continue; k++) {
      for (int i = 0; i < 25; i++) r = vad.update(1200);
      for (int i = 0; i < 40; i++) r = vad.update(45);  // 0.8 s pause
    }
    CHECK(r == SpeechEnd::Continue);
  }
  {
    SpeechEnd vad;  // hands-free: a 100 ms click is not speech, 120 ms of sound is
    vad.startRun = 6;
    for (int i = 0; i < 10; i++) vad.update(40);
    for (int i = 0; i < 5; i++) vad.update(1500);
    vad.update(40);
    CHECK(!vad.speechSeen);
    for (int i = 0; i < 6; i++) vad.update(1500);
    CHECK(vad.speechSeen && vad.voicedBlocks == 0);
    for (int i = 0; i < 12; i++) vad.update(1200);
    for (int i = 0; i < 4; i++) vad.update(45);
    CHECK(vad.voicedBlocks == 12);  // only the loud blocks after the start count
  }

  // the face for what the child said (English, Arabic, Egyptian)
  auto mood = [](const char* t) { const char* m = moodFromWords(t); return std::string(m ? m : "-"); };
  CHECK(mood("my dog is very sick and I am sad") == "sad");
  CHECK(mood("I got a new bike today, I love it!") == "happy");
  CHECK(mood("Guess what, I have a big surprise for you!") == "surprised");
  CHECK(mood("you are stupid") == "angry");
  CHECK(mood("I'm scared of the dark") == "scared");
  CHECK(mood("I love you BMO") == "love");
  CHECK(mood("tell me a joke haha") == "laughing");
  CHECK(mood("\xd8\xa3\xd9\x86\xd8\xa7 \xd8\xb2\xd8\xb9\xd9\x84\xd8\xa7\xd9\x86 \xd9\x82\xd9\x88\xd9\x8a") == "sad");            // أنا زعلان قوي
  CHECK(mood("\xd8\xb9\xd9\x86\xd8\xaf\xd9\x8a \xd9\x85\xd9\x81\xd8\xa7\xd8\xac\xd8\xa3\xd8\xa9 \xd9\x84\xd9\x8a\xd9\x83") == "surprised");  // عندي مفاجأة ليك
  CHECK(mood("\xd8\xa3\xd9\x86\xd8\xa7 \xd8\xa8\xd8\xad\xd8\xa8\xd9\x83 \xd9\x8a\xd8\xa7 \xd8\xa8\xd9\x8a\xd9\x85\xd9\x88") == "love");      // أنا بحبك يا بيمو
  CHECK(mood("\xd9\x88\xd9\x85\xd8\xa7\xd8\xaa \xd9\x82\xd8\xb7\xd9\x8a") == "sad");                                  // ومات قطي (with the "wa-" prefix)
  CHECK(mood("\xd8\xb9\xd8\xa7\xd9\x8a\xd8\xb2 \xd9\x85\xd8\xb9\xd9\x84\xd9\x88\xd9\x85\xd8\xa7\xd8\xaa") == "-");     // عايز معلومات: "died" is not inside "information"
  CHECK(mood("I made a cake") == "-");    // "made" is not "mad"
  CHECK(mood("what is seven plus five?") == "-");
  // what the child asked BMO to do
  CHECK(voiceCommand("BMO, let's play chess!") == VC_GAME + 2);
  CHECK(voiceCommand("play tic tac toe") == VC_GAME + 1);
  CHECK(voiceCommand("\xd9\x8a\xd9\x84\xd8\xa7 \xd9\x86\xd9\x84\xd8\xb9\xd8\xa8 \xd8\xb4\xd8\xb7\xd8\xb1\xd9\x86\xd8\xac") == VC_GAME + 2);  // يلا نلعب شطرنج
  CHECK(voiceCommand("\xd8\xa7\xd9\x84\xd8\xb9\xd8\xa8 \xd8\xa7\xd9\x84\xd8\xab\xd8\xb9\xd8\xa8\xd8\xa7\xd9\x86") == VC_GAME + 5);  // العب الثعبان
  CHECK(voiceCommand("what is chess?") == VC_NONE);  // a question about chess is for the AI
  CHECK(voiceCommand("play the secret photo") == VC_SECRET);
  CHECK(voiceCommand("\xd8\xb4\xd8\xba\xd9\x84 \xd8\xa7\xd9\x84\xd8\xb5\xd9\x88\xd8\xb1\xd8\xa9 \xd8\xa7\xd9\x84\xd8\xb3\xd8\xb1\xd9\x8a\xd8\xa9") == VC_SECRET);  // شغل الصورة السرية
  CHECK(voiceCommand("show me my photos") == VC_PHOTOS);
  CHECK(voiceCommand("take a picture") == VC_NONE);  // the camera phrases are checked elsewhere
  CHECK(voiceCommand("I'm bored, let's play a game") == VC_ANY_GAME);
  CHECK(voiceCommand("\xd8\xa3\xd9\x86\xd8\xa7 \xd8\xb2\xd9\x87\xd9\x82\xd8\xa7\xd9\x86\xd8\x8c \xd8\xaa\xd8\xb9\xd8\xa7\xd9\x84\xd9\x89 \xd8\xa7\xd9\x81\xd8\xaa\xd8\xad \xd9\x84\xd9\x8a \xd9\x84\xd8\xb9\xd8\xa8\xd8\xa9") == VC_ANY_GAME);  // أنا زهقان، تعالى افتح لي لعبة
  CHECK(voiceCommand("\xd8\xa7\xd9\x81\xd8\xaa\xd8\xad \xd9\x84\xd9\x8a \xd9\x84\xd8\xb9\xd8\xa8\xd8\xa9 \xd8\xa7\xd9\x84\xd8\xb4\xd8\xb7\xd8\xb1\xd9\x86\xd8\xac") == VC_GAME + 2);  // افتح لي لعبة الشطرنج
  CHECK(voiceCommand("open the memory game") == VC_GAME + 6);
  CHECK(voiceCommand("what is your favourite game?") == VC_NONE);  // no "play" / "open": a question

  // line wrapping, 1 "pixel" per byte
  auto w = [](const char*, int len) { return len; };
  Span sp[8];
  const char* en = "seven plus five equals twelve";
  int n = wrapLines(en, false, 12, w, sp, 8);
  CHECK(n == 3);
  CHECK(std::string(en + sp[0].start, sp[0].len) == "seven plus");
  CHECK(std::string(en + sp[1].start, sp[1].len) == "five equals");
  CHECK(std::string(en + sp[2].start, sp[2].len) == "twelve");
  // visual-order RTL: logical "w1 w2 w3 w4" is stored as "w4 w3 w2 w1"; the first line on
  // screen must hold the logically first words, i.e. the END of the stored string.
  const char* rtl = "four three two one";
  n = wrapLines(rtl, true, 10, w, sp, 8);
  CHECK(n == 2);
  CHECK(std::string(rtl + sp[0].start, sp[0].len) == "two one");
  CHECK(std::string(rtl + sp[1].start, sp[1].len) == "four three");
  n = wrapLines("averyveryverylongword x", false, 5, w, sp, 8);  // a word wider than a line
  CHECK(n == 2 && sp[0].len == 21);
  CHECK(wrapLines("   ", false, 10, w, sp, 8) == 0);
  CHECK(wrapLines("a b c d e f", false, 1, w, sp, 3) == 3);  // maxLines respected

  printf("BmoLogic: %d checks PASS\n", checks);
  return 0;
}
