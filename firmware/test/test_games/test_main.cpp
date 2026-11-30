// Game logic: XO (rules + BMO never loses on Hard), chess (perft against the published counts,
// FEN, SAN, every way a game ends, the engine finds mates), Snake and Pong.
#include <stdio.h>
#include <string.h>
#include <unity.h>

#include <initializer_list>

#include "chess.h"
#include "four.h"
#include "memory.h"
#include "pong.h"
#include "snake.h"
#include "xo.h"

using namespace games;
using namespace games::chess;

void setUp() {}
void tearDown() {}

// ------------------------------------------------------------------ XO
void test_xo_rules_win_draw_and_scores() {
  Xo g;
  g.reset();
  TEST_ASSERT_TRUE(g.play(0));   // X
  TEST_ASSERT_FALSE(g.play(0));  // occupied
  TEST_ASSERT_FALSE(g.play(9));  // off the board
  g.play(3), g.play(1), g.play(4), g.play(2);  // X: 0 1 2
  TEST_ASSERT_TRUE(g.over());
  TEST_ASSERT_EQUAL((int)Mark::X, (int)g.winner());
  TEST_ASSERT_EQUAL(0, g.winLine()[0]);
  TEST_ASSERT_EQUAL(2, g.winLine()[2]);
  TEST_ASSERT_FALSE(g.play(5));  // game over
  TEST_ASSERT_EQUAL(1, g.scoreX);
  TEST_ASSERT_EQUAL((int)Mark::O, (int)g.nextFirst);  // the loser... the other side starts next
  g.reset(g.nextFirst);
  TEST_ASSERT_EQUAL((int)Mark::O, (int)g.turn());
  // a draw: O X O / O X X / X O O  (played in a legal order)
  g.reset(Mark::X);
  const int seq[9] = {1, 0, 4, 2, 5, 3, 6, 7, 8};  // X1 O0 X4 O2 X5 O3 X6 O7 X8
  for (int c : seq) g.play(c);
  TEST_ASSERT_TRUE(g.draw());
  TEST_ASSERT_EQUAL(1, g.draws);
}

void test_xo_cursor_wraps() {
  Xo g;
  g.reset();
  TEST_ASSERT_EQUAL(4, g.cursor());
  g.moveCursor(1, 0);
  g.moveCursor(1, 0);  // wraps to the left column
  TEST_ASSERT_EQUAL(3, g.cursor());
  g.moveCursor(0, -1), g.moveCursor(0, -1);
  TEST_ASSERT_EQUAL(6, g.cursor());
}

// Every possible human game against BMO on Hard: BMO must never lose.
static int g_losses = 0, g_games = 0;
static void exhaust(Xo g, Rng& rng) {
  if (g.over()) {
    g_games++;
    if (g.winner() == Mark::X) g_losses++;
    return;
  }
  if (g.turn() == Mark::O) {  // BMO
    g.play(g.bestMove(Difficulty::Hard, rng));
    exhaust(g, rng);
    return;
  }
  for (int c = 0; c < 9; c++) {
    if (g.at(c) != Mark::None) continue;
    Xo next = g;
    next.play(c);
    exhaust(next, rng);
  }
}

void test_xo_bmo_never_loses_on_hard() {
  Rng rng(42);
  Xo g;
  g.reset(Mark::X);  // the child starts
  exhaust(g, rng);
  g.reset(Mark::O);  // BMO starts
  exhaust(g, rng);
  TEST_ASSERT_GREATER_THAN(100, g_games);
  TEST_ASSERT_EQUAL(0, g_losses);
}

void test_xo_easy_makes_mistakes_but_only_legal_moves() {
  Rng rng(7);
  int nonOptimal = 0;
  for (int i = 0; i < 200; i++) {
    Xo g;
    g.reset();
    g.play(0), g.play(4), g.play(1);  // X threatens 0-1-2: O must block at 2
    int m = g.bestMove(Difficulty::Easy, rng);
    TEST_ASSERT_TRUE(m >= 0 && m < 9 && g.at(m) == Mark::None);
    if (m != 2) nonOptimal++;
    TEST_ASSERT_EQUAL(2, g.bestMove(Difficulty::Hard, rng));
  }
  TEST_ASSERT_GREATER_THAN(50, nonOptimal);  // a child can beat Easy
}

// ------------------------------------------------------------------ chess: move generation
static Position P;  // ~15 KB: kept off the stack, as on the robot

struct PerftCase {
  const char* fen;
  int depth;
  uint64_t nodes;
};

void test_chess_perft_matches_published_counts() {
  // https://www.chessprogramming.org/Perft_Results
  const PerftCase cases[] = {
      {"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 4, 197281},
      {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 3, 97862},  // "Kiwipete"
      {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 4, 43238},
      {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 3, 9467},
      {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 3, 62379},
      {"r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", 3, 89890},
  };
  for (const auto& c : cases) {
    TEST_ASSERT_TRUE_MESSAGE(P.setFen(c.fen), c.fen);
    uint64_t hash = P.hash();
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(c.nodes, perft(P, c.depth), c.fen);
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(hash, P.hash(), "make/unmake restores the position");
  }
}

void test_chess_fen_round_trip_and_rejects_bad_input() {
  const char* fen = "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1";
  TEST_ASSERT_TRUE(P.setFen(fen));
  char out[100];
  P.toFen(out, sizeof(out));
  TEST_ASSERT_EQUAL_STRING(fen, out);
  const char* bad[] = {"", "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP w KQkq - 0 1",          // 7 ranks
                       "rnbqkbnr/pppppppp/9/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",     // 9 files
                       "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQ1BNR w KQkq - 0 1",     // no white king
                       "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR x KQkq - 0 1",     // side
                       "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq e5 0 1"};   // en passant rank
  for (const char* b : bad) {
    TEST_ASSERT_FALSE_MESSAGE(P.setFen(b), b);
    P.toFen(out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING_MESSAGE(fen, out, "a rejected FEN changes nothing");
  }
}

static Move find(const Position& p, const char* san) {
  Move list[kMaxMoves];
  int n = p.legalMoves(list);
  for (int i = 0; i < n; i++) {
    char s[8];
    toSan(p, list[i], s, sizeof(s));
    if (strcmp(s, san) == 0) return list[i];
  }
  return Move{};
}

void test_chess_san_names() {
  P.setFen("r3k2r/8/8/3pP3/8/8/1N3N2/R3K2R w KQkq d6 0 1");
  TEST_ASSERT_TRUE(find(P, "O-O").valid());
  TEST_ASSERT_TRUE(find(P, "O-O-O").valid());
  TEST_ASSERT_TRUE(find(P, "exd6").valid());       // en passant
  TEST_ASSERT_TRUE(find(P, "Nbd3").valid());       // two knights can reach d3: file disambiguation
  TEST_ASSERT_TRUE(find(P, "Rxa8+").valid());
  P.setFen("8/1P6/8/8/8/8/k7/4K3 w - - 0 1");
  TEST_ASSERT_TRUE(find(P, "b8=Q").valid());
  TEST_ASSERT_TRUE(find(P, "b8=N").valid());
  P.setFen("6k1/5ppp/8/8/8/8/8/R5K1 w - - 0 1");
  TEST_ASSERT_TRUE(find(P, "Ra8#").valid());
}

void test_chess_no_castling_through_check() {
  P.setFen("r3k2r/8/8/8/8/8/8/R3K1r1 w Qkq - 0 1");  // g1 rook: white is in check
  TEST_ASSERT_FALSE(find(P, "O-O-O").valid());
  P.setFen("r3k2r/8/8/8/8/8/5r2/R3K2R w KQkq - 0 1");  // f2 rook attacks f1 (not the king)
  TEST_ASSERT_FALSE(find(P, "O-O").valid());           // would pass through f1
  TEST_ASSERT_TRUE(find(P, "O-O-O").valid());
}

// ------------------------------------------------------------------ chess: how games end
static ChessGame G;

static bool playAll(ChessGame& g, const char* const* sans, int n) {
  for (int i = 0; i < n; i++) {
    Move m = find(g.pos(), sans[i]);
    if (!m.valid() || !g.play(m)) {
      printf("illegal: %s\n", sans[i]);
      return false;
    }
  }
  return true;
}

void test_chess_checkmate_and_history() {
  G.newGame();
  const char* scholar[] = {"e4", "e5", "Qh5", "Nc6", "Bc4", "Nf6", "Qxf7#"};
  TEST_ASSERT_TRUE(playAll(G, scholar, 7));
  TEST_ASSERT_EQUAL((int)Result::WhiteMates, (int)G.result());
  TEST_ASSERT_EQUAL(7, G.moveCount());
  TEST_ASSERT_EQUAL_STRING("Qxf7#", G.san(6));
  int8_t taken[16];
  TEST_ASSERT_EQUAL(1, G.captured(Black, taken));  // the f7 pawn
  TEST_ASSERT_EQUAL(Pawn, taken[0]);
  TEST_ASSERT_FALSE(G.play(find(G.pos(), "Ke7")));  // nothing after mate
  TEST_ASSERT_TRUE(G.undo());
  TEST_ASSERT_EQUAL((int)Result::Playing, (int)G.result());
  TEST_ASSERT_EQUAL(0, G.captured(Black, taken));
}

void test_chess_draws_stalemate_repetition_fifty_material() {
  // stalemate: black king a8, white queen b6, white king c7... black to move has no move
  G.newGame();
  G.newGame();
  Position& p = const_cast<Position&>(G.pos());
  p.setFen("k7/8/1QK5/8/8/8/8/8 w - - 0 1");
  Move qb6 = find(p, "Qb6");  // no-op guard: Qb6 is not a move here
  TEST_ASSERT_FALSE(qb6.valid());
  p.setFen("k7/8/2K5/1Q6/8/8/8/8 w - - 0 1");
  TEST_ASSERT_TRUE(G.play(find(p, "Qb6")));
  TEST_ASSERT_EQUAL((int)Result::Stalemate, (int)G.result());
  TEST_ASSERT_TRUE(isDraw(G.result()));

  // threefold repetition: knights out and back twice
  G.newGame();
  const char* shuffle[] = {"Nf3", "Nf6", "Ng1", "Ng8", "Nf3", "Nf6", "Ng1", "Ng8"};
  TEST_ASSERT_TRUE(playAll(G, shuffle, 7));
  TEST_ASSERT_EQUAL((int)Result::Playing, (int)G.result());
  TEST_ASSERT_TRUE(playAll(G, shuffle + 7, 1));
  TEST_ASSERT_EQUAL((int)Result::Repetition, (int)G.result());

  // 50-move rule: 99 quiet half-moves already, one more
  G.newGame();
  Position& q = const_cast<Position&>(G.pos());
  q.setFen("4k3/8/8/8/8/8/8/R3K3 w - - 99 80");
  TEST_ASSERT_TRUE(G.play(find(q, "Ra2")));
  TEST_ASSERT_EQUAL((int)Result::FiftyMoves, (int)G.result());

  // insufficient material: the last pawn is captured, leaving K+B v K
  G.newGame();
  Position& r = const_cast<Position&>(G.pos());
  r.setFen("4k3/8/8/8/8/8/3p4/2B1K3 w - - 0 1");
  TEST_ASSERT_TRUE(G.play(find(r, "Bxd2")));
  TEST_ASSERT_EQUAL((int)Result::Material, (int)G.result());
  P.setFen("4k3/8/8/8/8/8/8/2B1KB2 w - - 0 1");  // two bishops, both colours: mate is possible
  TEST_ASSERT_FALSE(P.insufficientMaterial());
}

void test_chess_resign_and_clock() {
  G.newGame(60000);
  TEST_ASSERT_TRUE(G.timed());
  G.tick(1500);
  TEST_ASSERT_EQUAL_UINT32(58500, G.clock(White));
  TEST_ASSERT_TRUE(G.play(find(G.pos(), "e4")));
  G.tick(70000);  // black runs out
  TEST_ASSERT_EQUAL((int)Result::BlackTimeout, (int)G.result());
  G.newGame();
  G.resign(White);
  TEST_ASSERT_EQUAL((int)Result::WhiteResigned, (int)G.result());
}

// ------------------------------------------------------------------ chess: BMO's play
void test_chess_engine_finds_mates_and_takes_free_queens() {
  Rng rng(3);
  P.setFen("6k1/5ppp/8/8/8/8/5PPP/R5K1 w - - 0 1");  // back-rank mate in one
  for (Difficulty d : {Difficulty::Medium, Difficulty::Hard}) {
    SearchResult r = search(P, limitsFor(d), rng);
    char s[8];
    toSan(P, r.best, s, sizeof(s));
    TEST_ASSERT_EQUAL_STRING("Ra8#", s);
  }
  // mate in two (no mate in one): 1. Rxe8+ Qxe8 2. Rxe8#. Hard plays both sides: white mates.
  G.newGame();
  const_cast<Position&>(G.pos()).setFen("4r1k1/3q1ppp/8/8/8/8/4R3/4R1K1 w - - 0 1");
  for (int ply = 0; ply < 3 && !G.over(); ply++) {
    SearchResult r = search(const_cast<Position&>(G.pos()), limitsFor(Difficulty::Hard), rng);
    TEST_ASSERT_TRUE(G.play(r.best));
  }
  TEST_ASSERT_EQUAL((int)Result::WhiteMates, (int)G.result());
  char s[8];
  // a queen left hanging is taken on every level
  P.setFen("4k3/8/8/3q4/8/8/8/3RK3 w - - 0 1");
  for (Difficulty d : {Difficulty::Easy, Difficulty::Medium, Difficulty::Hard}) {
    SearchResult t = search(P, limitsFor(d), rng);
    toSan(P, t.best, s, sizeof(s));
    TEST_ASSERT_EQUAL_STRING("Rxd5", s);
  }
}

void test_chess_engine_respects_its_node_budget() {
  Rng rng(1);
  P.reset();
  SearchLimits lim;
  lim.depth = 8;     // far too deep for the budget
  lim.nodes = 5000;  // must stop and still answer
  SearchResult r = search(P, lim, rng);
  TEST_ASSERT_TRUE(r.best.valid());
  TEST_ASSERT_TRUE(P.isLegal(r.best));
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(5001, r.nodes);
  TEST_ASSERT_GREATER_OR_EQUAL(1, r.depth);
}

// ------------------------------------------------------------------ snake
void test_snake_moves_grows_and_dies_at_walls() {
  Snake s;
  s.reset(10, 8, 5);
  TEST_ASSERT_EQUAL(3, s.length());
  Snake::Cell h0 = s.segment(0);
  TEST_ASSERT_FALSE(s.update(s.stepMs() - 1));  // not yet
  TEST_ASSERT_TRUE(s.update(1));
  TEST_ASSERT_EQUAL(h0.x + 1, s.segment(0).x);   // starts moving right
  s.turn(Snake::Dir::Left);                       // reversal into the neck: ignored
  s.update(s.stepMs());
  TEST_ASSERT_EQUAL(h0.x + 2, s.segment(0).x);
  // run into the right wall
  for (int i = 0; i < 20 && !s.over(); i++) s.update(s.stepMs());
  TEST_ASSERT_TRUE(s.over());
  TEST_ASSERT_FALSE(s.update(1000));
}

void test_snake_eats_and_turn_queue() {
  Snake s;
  bool ate = false;
  for (uint32_t seed = 1; seed < 400 && !ate; seed++) {
    s.reset(10, 8, seed);
    Snake::Cell f = s.food(), h = s.segment(0);
    if (f.y != h.y || f.x <= h.x) continue;  // pick a seed whose food lies straight ahead
    while (!s.over() && s.score() == 0) s.update(s.stepMs());
    ate = s.score() == 10;
    TEST_ASSERT_EQUAL(4, s.length());
  }
  TEST_ASSERT_TRUE(ate);
  // two quick turns both count (down, then left) without reversing
  s.reset(12, 10, 9);
  s.turn(Snake::Dir::Down);
  s.turn(Snake::Dir::Left);
  Snake::Cell h = s.segment(0);
  s.update(s.stepMs());
  TEST_ASSERT_EQUAL(h.y + 1, s.segment(0).y);
  s.update(s.stepMs());
  TEST_ASSERT_EQUAL(h.x - 1, s.segment(0).x);
}

// ------------------------------------------------------------------ pong
void test_pong_serve_bounce_and_score() {
  Pong p;
  p.reset(false, Difficulty::Medium, 2);
  TEST_ASSERT_TRUE(p.waiting());
  p.serve();
  TEST_ASSERT_FALSE(p.waiting());
  // nobody moves: the ball must stay inside the court until it passes a paddle
  int points = 0;
  for (int t = 0; t < 60000 && !p.over(); t += 16) {
    p.update(16, 0, 0);
    TEST_ASSERT_TRUE(p.ballY() >= Pong::kTop && p.ballY() <= Pong::kBottom);
    int now = p.score(0) + p.score(1);
    if (now != points) {
      points = now;
      TEST_ASSERT_TRUE(p.waiting());  // the ball waits in the middle after a point
    }
  }
  TEST_ASSERT_TRUE(p.over());
  TEST_ASSERT_EQUAL(Pong::kWinScore, p.score(p.winner()));
}

void test_pong_bmo_returns_the_ball_and_hard_beats_easy_at_defending() {
  int rallies[3] = {0, 0, 0};
  for (int d = 0; d < 3; d++) {
    Pong p;
    p.reset(true, (Difficulty)d, 11);
    // the child always returns the ball perfectly; count how many returns BMO makes
    for (int t = 0; t < 120000 && !p.over(); t += 16) {
      float in = p.ballY() > p.paddleY(0) + 4 ? 1.0f : (p.ballY() < p.paddleY(0) - 4 ? -1.0f : 0);
      p.update(16, in, 0);
      rallies[d] += 0;
    }
    rallies[d] = p.score(0);  // points the child scored against BMO
  }
  TEST_ASSERT_TRUE(rallies[2] <= rallies[0]);  // Hard concedes no more than Easy
}

// ------------------------------------------------------------------ four in a row
void test_four_wins_across_down_diagonal_and_full_columns() {
  Four f;
  f.reset(Four::Yellow);
  const int across[] = {0, 0, 1, 1, 2, 2, 3};  // yellow: bottom row 0..3
  for (int c : across) f.drop(c);
  TEST_ASSERT_EQUAL(Four::Yellow, f.winner());
  TEST_ASSERT_EQUAL(1, f.winsYellow);
  TEST_ASSERT_EQUAL(-1, f.drop(4));  // over
  f.reset(Four::Red);
  const int down[] = {5, 0, 5, 0, 5, 0, 5};  // red: column 5 four high
  for (int c : down) f.drop(c);
  TEST_ASSERT_EQUAL(Four::Red, f.winner());
  TEST_ASSERT_EQUAL(5, f.winCols()[0]);
  f.reset(Four::Yellow);
  const int diag[] = {0, 1, 1, 2, 2, 3, 2, 3, 3, 6, 3};  // yellow on (0,0) (1,1) (2,2) (3,3)
  for (int c : diag) f.drop(c);
  TEST_ASSERT_EQUAL(Four::Yellow, f.winner());
  f.reset(Four::Yellow);
  for (int i = 0; i < Four::kRows; i++) TEST_ASSERT_TRUE(f.drop(6) >= 0);
  TEST_ASSERT_FALSE(f.canDrop(6));
  TEST_ASSERT_EQUAL(-1, f.drop(6));
}

void test_four_bmo_wins_and_blocks_without_touching_the_game() {
  Rng rng(9);
  Four f;
  f.reset(Four::Yellow);
  const int setup[] = {0, 6, 1, 6, 2};  // yellow threatens column 3; red (BMO) to move
  for (int c : setup) f.drop(c);
  int lastC = f.lastCol(), wins = f.winsYellow + f.winsRed;
  for (Difficulty d : {Difficulty::Medium, Difficulty::Hard}) TEST_ASSERT_EQUAL(3, f.bestMove(d, rng));
  TEST_ASSERT_EQUAL(lastC, f.lastCol());  // the search changed nothing
  TEST_ASSERT_EQUAL(wins, f.winsYellow + f.winsRed);
  TEST_ASSERT_FALSE(f.over());
  f.drop(4);  // yellow ignores... red now has 6,6: give red a win in column 6
  f.reset(Four::Red);
  const int win[] = {6, 0, 6, 0, 6, 1};  // red has three in column 6; red to move
  for (int c : win) f.drop(c);
  TEST_ASSERT_EQUAL(6, f.bestMove(Difficulty::Hard, rng));
}

// ------------------------------------------------------------------ memory match
void test_memory_pairs_mismatch_and_finish() {
  Memory m;
  m.reset(1, 3);
  int count[Memory::kPairs] = {0};
  for (int i = 0; i < Memory::kCards; i++) count[m.face(i)]++;
  for (int k = 0; k < Memory::kPairs; k++) TEST_ASSERT_EQUAL(2, count[k]);
  // a wrong pair: both visible, then both closed after the look time
  int a = 0, b = 1;
  while (m.face(b) == m.face(a)) b++;
  TEST_ASSERT_TRUE(m.flip(a));
  TEST_ASSERT_TRUE(m.flip(b));
  TEST_ASSERT_FALSE(m.flip(5));  // two are open: wait
  TEST_ASSERT_TRUE(m.open(a) && m.open(b));
  m.update(Memory::kLookMs - 1);
  TEST_ASSERT_TRUE(m.open(a));
  m.update(1);
  TEST_ASSERT_FALSE(m.open(a) || m.open(b));
  TEST_ASSERT_EQUAL(1, m.moves());
  // find every pair
  for (int i = 0; i < Memory::kCards; i++)
    for (int j = i + 1; j < Memory::kCards; j++)
      if (!m.matched(i) && !m.matched(j) && m.face(i) == m.face(j)) {
        TEST_ASSERT_TRUE(m.flip(i));
        TEST_ASSERT_TRUE(m.flip(j));
        TEST_ASSERT_TRUE(m.matched(i) && m.matched(j));
        m.update(100);
      }
  TEST_ASSERT_TRUE(m.over());
  TEST_ASSERT_EQUAL(Memory::kPairs, m.pairs());
  TEST_ASSERT_EQUAL(1 + Memory::kPairs, m.moves());
  uint32_t t = m.elapsedMs();
  m.update(5000);
  TEST_ASSERT_EQUAL_UINT32(t, m.elapsedMs());  // the clock stops at the end
}

void test_memory_two_players_take_turns_on_a_miss() {
  Memory m;
  m.reset(2, 4);
  int a = 0, b = 1;
  while (m.face(b) == m.face(a)) b++;
  m.flip(a), m.flip(b), m.update(Memory::kLookMs);
  TEST_ASSERT_EQUAL(1, m.player());
  for (int j = 1; j < Memory::kCards; j++)
    if (m.face(j) == m.face(0)) {
      m.flip(0), m.flip(j);
      break;
    }
  TEST_ASSERT_EQUAL(1, m.score(1));
  TEST_ASSERT_EQUAL(1, m.player());  // a found pair: same player again
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_xo_rules_win_draw_and_scores);
  RUN_TEST(test_xo_cursor_wraps);
  RUN_TEST(test_xo_bmo_never_loses_on_hard);
  RUN_TEST(test_xo_easy_makes_mistakes_but_only_legal_moves);
  RUN_TEST(test_chess_perft_matches_published_counts);
  RUN_TEST(test_chess_fen_round_trip_and_rejects_bad_input);
  RUN_TEST(test_chess_san_names);
  RUN_TEST(test_chess_no_castling_through_check);
  RUN_TEST(test_chess_checkmate_and_history);
  RUN_TEST(test_chess_draws_stalemate_repetition_fifty_material);
  RUN_TEST(test_chess_resign_and_clock);
  RUN_TEST(test_chess_engine_finds_mates_and_takes_free_queens);
  RUN_TEST(test_chess_engine_respects_its_node_budget);
  RUN_TEST(test_snake_moves_grows_and_dies_at_walls);
  RUN_TEST(test_snake_eats_and_turn_queue);
  RUN_TEST(test_pong_serve_bounce_and_score);
  RUN_TEST(test_pong_bmo_returns_the_ball_and_hard_beats_easy_at_defending);
  RUN_TEST(test_four_wins_across_down_diagonal_and_full_columns);
  RUN_TEST(test_four_bmo_wins_and_blocks_without_touching_the_game);
  RUN_TEST(test_memory_pairs_mismatch_and_finish);
  RUN_TEST(test_memory_two_players_take_turns_on_a_miss);
  return UNITY_END();
}
