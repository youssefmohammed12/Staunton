// Staunton - engine_tests.cpp (v1.61, audit item: a permanent engine
// test target that needs no OpenGL window)
//
// The in-game suites (Tests screen) exercise the engine inside the
// running game; this file is the independent counterpart the audit
// asked for: a small console program that links ONLY engine.cpp and
// checks move generation, legality, draw rules, PGN import and undo
// behaviour - including the regressions behind the v1.61 fixes
// (compact PGN move numbers, undo before the AI has replied).
//
// It is deliberately NOT a unit in Staunton.cbp, so the game build is
// untouched by it. Build and run it by hand:
//
//   Linux:  g++ -O2 -std=c++17 engine_tests.cpp engine.cpp -o engine_tests -lGL -lGLU -lglut && ./engine_tests
//   MinGW:  g++ -O2 -std=c++17 engine_tests.cpp engine.cpp -o engine_tests.exe -lfreeglut -lopengl32 -lglu32
//
// No display or window is needed: the two GLUT calls engine.cpp makes
// are satisfied by inert test doubles defined in this file.
//
// Exit code is the number of failed checks (0 = all pass).
#include "Staunton.h"
#include <cstdio>
#include <cstring>

// ---- test doubles for the engine dependencies that live elsewhere
// in the game build (main.cpp / audio.cpp), plus the two GLUT entry
// points engine.cpp calls: with no window (and no display) the real
// freeglut treats a redisplay request as fatal, so the tests provide
// inert versions and stay truly windowless.
Settings settings;
void Snd(int) {}
void glutPostRedisplay() {}
int glutGet(int) { return 0; }

static int g_checks = 0, g_failures = 0;
static void Check(bool ok, const char* name) {
    g_checks++;
    if (!ok) { g_failures++; printf("FAIL: %s\n", name); }
    else printf("pass: %s\n", name);
}

// square from file (0-7) and rank (1-8); engine rows run rank8 -> rank1
static int SQ(int file, int rank) { return (8 - rank) * 8 + file; }

// build a position from 8 strings, rank 8 first; PNBRQK white, pnbrqk
// black, '.' empty
static GameState Pos(const char* rows[8], bool wt, int castling, int ep) {
    GameState s;
    memset(s.b, 0, sizeof(s.b));
    for (int r = 0; r < 8; r++)
        for (int f = 0; f < 8; f++) {
            char c = rows[r][f];
            int v = 0;
            switch (c) {
                case 'P': v = PAWN; break; case 'N': v = KNIGHT; break; case 'B': v = BISHOP; break;
                case 'R': v = ROOK; break; case 'Q': v = QUEEN; break; case 'K': v = KING; break;
                case 'p': v = -PAWN; break; case 'n': v = -KNIGHT; break; case 'b': v = -BISHOP; break;
                case 'r': v = -ROOK; break; case 'q': v = -QUEEN; break; case 'k': v = -KING; break;
            }
            s.b[r * 8 + f] = v;
        }
    s.wt = wt; s.castling = castling; s.ep = ep; s.half = 0; s.wc = s.bc = 0;
    return s;
}

static bool HasMove(const vector<Move>& mv, int from, int to) {
    for (size_t i = 0; i < mv.size(); i++) if (mv[i].from == from && mv[i].to == to) return true;
    return false;
}
static bool HasCastle(const vector<Move>& mv, bool kingSide) {
    for (size_t i = 0; i < mv.size(); i++)
        if ((kingSide && mv[i].isCastleK) || (!kingSide && mv[i].isCastleQ)) return true;
    return false;
}
static long long Perft(GameState& s, int depth) {
    vector<Move> mv = LegalMoves(s, s.wt);
    if (depth == 1) return (long long)mv.size();
    long long n = 0;
    for (size_t i = 0; i < mv.size(); i++) {
        GameState child = s;
        Apply(child, mv[i]);
        n += Perft(child, depth - 1);
    }
    return n;
}
// play a move in the live game by coordinates (instant: no animation)
static bool PlaySq(int from, int to, int promo = 0) {
    vector<Move> mv = LegalMoves(state, state.wt);
    for (size_t i = 0; i < mv.size(); i++)
        if (mv[i].from == from && mv[i].to == to && mv[i].promo == promo) { DoMove(mv[i], true); return true; }
    return false;
}

int main(int, char**) {
    // ---------- move generation: perft ----------
    {
        GameState s = InitialState();
        Check(Perft(s, 1) == 20, "perft initial depth 1 = 20");
        Check(Perft(s, 2) == 400, "perft initial depth 2 = 400");
        Check(Perft(s, 3) == 8902, "perft initial depth 3 = 8902");
        const char* kiwipete[8] = {
            "r...k..r", "p.ppqpb.", "bn..pnp.", "...PN...",
            ".p..P...", "..N..Q.p", "PPPBBPPP", "R...K..R"
        };
        GameState k = Pos(kiwipete, true, 15, -1);
        Check(Perft(k, 1) == 48, "perft kiwipete depth 1 = 48");
        Check(Perft(k, 2) == 2039, "perft kiwipete depth 2 = 2039");
        Check(Perft(k, 3) == 97862, "perft kiwipete depth 3 = 97862");
    }
    // ---------- castling legality ----------
    {
        const char* base[8] = {
            "k....r..", "........", "........", "........",
            "........", "........", "........", "R...K..R"
        };
        GameState s = Pos(base, true, 3, -1); // black rook f8 covers f1
        vector<Move> mv = LegalMoves(s, true);
        Check(!HasCastle(mv, true), "castling through check (f1 covered) is illegal");
        Check(HasCastle(mv, false), "queenside castling remains legal in the same position");
        const char* inChk[8] = {
            "k...r...", "........", "........", "........",
            "........", "........", "........", "R...K..R"
        };
        GameState s2 = Pos(inChk, true, 3, -1); // black rook e8: white is in check
        vector<Move> mv2 = LegalMoves(s2, true);
        Check(!HasCastle(mv2, true) && !HasCastle(mv2, false), "no castling out of check");
    }
    // ---------- en passant ----------
    {
        const char* epPos[8] = {
            "....k...", "........", "........", "...pP...",
            "........", "........", "........", "....K..."
        };
        GameState s = Pos(epPos, true, 0, SQ(3, 6)); // black pawn just went d7-d5
        vector<Move> mv = LegalMoves(s, true);
        bool epFound = false;
        for (size_t i = 0; i < mv.size(); i++)
            if (mv[i].isEP && mv[i].from == SQ(4, 5) && mv[i].to == SQ(3, 6)) epFound = true;
        Check(epFound, "en passant capture is generated");
        const char* epPin[8] = {
            "....k...", "........", "........", "K..pP..r",
            "........", "........", "........", "........"
        };
        GameState sp = Pos(epPin, true, 0, SQ(3, 6)); // capturing opens rank 5 to the rook
        vector<Move> mvp = LegalMoves(sp, true);
        bool epLeaks = false;
        for (size_t i = 0; i < mvp.size(); i++) if (mvp[i].isEP) epLeaks = true;
        Check(!epLeaks, "en passant exposing the king (rank pin) is illegal");
    }
    // ---------- promotion ----------
    {
        const char* pr[8] = {
            ".r.....k", "P.......", "........", "........",
            "........", "........", "........", "....K..."
        };
        GameState s = Pos(pr, true, 0, -1);
        vector<Move> mv = LegalMoves(s, true);
        int quiet = 0, capture = 0;
        bool seen[7] = {false};
        for (size_t i = 0; i < mv.size(); i++) {
            if (mv[i].from != SQ(0, 7) || mv[i].promo == 0) continue;
            if (mv[i].to == SQ(0, 8)) { quiet++; seen[mv[i].promo] = true; }
            if (mv[i].to == SQ(1, 8)) capture++;
        }
        Check(quiet == 4 && capture == 4 && seen[QUEEN] && seen[ROOK] && seen[BISHOP] && seen[KNIGHT],
              "promotion generates all four pieces, quiet and capturing");
    }
    // ---------- pinned piece ----------
    {
        const char* pin[8] = {
            "k...r...", "........", "........", "........",
            "........", "........", "....N...", "....K..."
        };
        GameState s = Pos(pin, true, 0, -1);
        vector<Move> mv = LegalMoves(s, true);
        bool knightMoved = false;
        for (size_t i = 0; i < mv.size(); i++) if (mv[i].from == SQ(4, 2)) knightMoved = true;
        Check(!knightMoved, "a pinned knight has no moves");
    }
    // ---------- insufficient material ----------
    {
        const char* kk[8] = { "....k...", "........", "........", "........", "........", "........", "........", "....K..." };
        Check(InsufficientMaterial(Pos(kk, true, 0, -1)), "K vs K is insufficient material");
        const char* kb[8] = { "....k...", "........", "........", "........", "........", "........", "........", "..B.K..." };
        Check(InsufficientMaterial(Pos(kb, true, 0, -1)), "KB vs K is insufficient material");
        const char* kn[8] = { "....k...", "........", "........", "........", "........", "........", "........", ".N..K..." };
        Check(InsufficientMaterial(Pos(kn, true, 0, -1)), "KN vs K is insufficient material");
        const char* kbbSame[8] = { "....k...", "........", "........", "........", ".....b..", "........", "........", "..B.K..." };
        Check(InsufficientMaterial(Pos(kbbSame, true, 0, -1)), "KB vs KB on the same colour is insufficient material");
        const char* kbbDiff[8] = { "....k...", "........", "........", "........", "..b.....", "........", "........", "..B.K..." };
        Check(!InsufficientMaterial(Pos(kbbDiff, true, 0, -1)), "KB vs KB on opposite colours is NOT insufficient material");
        const char* knn[8] = { "....k...", "........", "........", "........", "........", "........", "........", ".N..K.N." };
        Check(!InsufficientMaterial(Pos(knn, true, 0, -1)), "KNN vs K is NOT insufficient material");
        const char* kr[8] = { "....k...", "........", "........", "........", "........", "........", "........", "R...K..." };
        Check(!InsufficientMaterial(Pos(kr, true, 0, -1)), "KR vs K is NOT insufficient material");
    }
    // ---------- game-level draw rules (EvaluateEnd) ----------
    {
        Restart();
        aiEnabled = false;
        state.half = 100;
        positionHistory.clear();
        EvaluateEnd();
        Check(gameOver && statusText.find("fifty-move") != string::npos, "fifty-move rule ends the game");
        Restart();
        string key = PositionKey(state);
        positionHistory.clear();
        positionHistory.push_back(key);
        positionHistory.push_back(key);
        positionHistory.push_back(key);
        EvaluateEnd();
        Check(gameOver && statusText.find("threefold") != string::npos, "threefold repetition ends the game");
    }
    // ---------- PGN import ----------
    {
        Restart();
        aiEnabled = false;
        Check(ParsePGN("1. e4 e5 2. Nf3 Nc6 3. Bb5 a6 1-0"), "PGN with spaced move numbers loads");
        Check(moveLog.size() == 6 && state.b[SQ(1, 5)] == BISHOP && gameOver,
              "spaced PGN reaches the expected position and honours the result token");
        Restart();
        Check(ParsePGN("1.e4 e5 2.Nf3 Nc6 3.Bb5 a6"), "PGN with compact move numbers loads (v1.61)");
        Check(moveLog.size() == 6 && state.b[SQ(1, 5)] == BISHOP && !gameOver,
              "compact PGN reaches the same position as the spaced form");
        Restart();
        Check(ParsePGN("1.e4 e5 2.Nf3 Nc6 3.Bc4 Bc5 4.O-O Nf6 5.d3 O-O"), "compact PGN with castling loads");
        Check(state.b[SQ(6, 1)] == KING && state.b[SQ(6, 8)] == -KING, "both kings castled in the compact game");
        Restart();
        Check(ParsePGN("1.e4 d6 2.e5 f5 3.exf6"), "compact PGN with en passant loads");
        Check(state.b[SQ(5, 6)] == PAWN, "the en passant pawn lands on f6");
        Restart();
        Check(ParsePGN("1.h4 a5 2.h5 a4 3.h6 a3 4.hxg7 axb2 5.gxh8=Q bxa1=Q"),
              "compact PGN with promotions and a 5... token loads");
        Check(state.b[SQ(7, 8)] == QUEEN && state.b[SQ(0, 1)] == -QUEEN, "both promotions landed");
        // malformed input must roll back and keep the live game
        Restart();
        Check(ParsePGN("1. e4"), "setup game for the rollback test loads");
        Check(!ParsePGN("1. d4 d5 2. Blah"), "a PGN with an illegal token is rejected");
        Check(moveLog.size() == 1 && state.b[SQ(4, 4)] == PAWN, "the live game survives a rejected PGN");
    }
    // ---------- undo behaviour (v1.61 regression) ----------
    {
        // human-only: one ply at a time
        Restart();
        aiEnabled = false;
        PlaySq(SQ(4, 2), SQ(4, 4));
        PlaySq(SQ(4, 7), SQ(4, 5));
        Undo();
        Check(moveLog.size() == 1 && state.wt == false, "undo without AI takes back one ply");
        // vs AI, after the AI has replied: two plies (the reply + your move)
        Restart();
        aiEnabled = true; aiPlaysWhite = false;
        PlaySq(SQ(4, 2), SQ(4, 4));   // human e4
        PlaySq(SQ(4, 7), SQ(4, 5));   // AI e5
        Undo();
        Check(moveLog.size() == 0 && state.wt == true, "undo after the AI reply takes back two plies");
        // vs AI, before the AI has replied: only your own last move
        Restart();
        aiEnabled = true; aiPlaysWhite = false;
        PlaySq(SQ(4, 2), SQ(4, 4));   // human e4
        PlaySq(SQ(4, 7), SQ(4, 5));   // AI e5
        PlaySq(SQ(6, 1), SQ(5, 3));   // human Nf3 - AI has not replied yet
        Undo();
        Check(moveLog.size() == 2 && state.wt == true && state.b[SQ(6, 1)] == KNIGHT,
              "undo before the AI reply takes back only the human's move (v1.61)");
        aiEnabled = false;
    }
    // ---------- search (v1.61: draws + termination) ----------
    {
        const char* mate[8] = {
            "R.....k.", ".....ppp", "........", "........",
            "........", "........", "........", "....K..."
        };
        // rook already on a8 is the delivered mate; step back one ply:
        const char* pre[8] = {
            "......k.", ".....ppp", "........", "........",
            "........", "........", "........", "R...K..."
        };
        (void)mate;
        GameState root = Pos(pre, true, 0, -1);
        Move out; int score = 0;
        Check(RootIteration(root, 2, 0, out, score) && out.from == SQ(0, 1) && out.to == SQ(0, 8) && score > 90000,
              "search finds the mate in one");
        const char* kbk[8] = { "....k...", "........", "........", "........", "........", "........", "........", "..B.K..." };
        GameState dead = Pos(kbk, true, 0, -1);
        Move out2; int score2 = -1;
        Check(RootIteration(dead, 2, 0, out2, score2) && score2 == 0,
              "search scores dead material as a draw (v1.61)");
        const char* kiwipete[8] = {
            "r...k..r", "p.ppqpb.", "bn..pnp.", "...PN...",
            ".p..P...", "..N..Q.p", "PPPBBPPP", "R...K..R"
        };
        GameState k = Pos(kiwipete, true, 15, -1);
        Move out3; int score3 = 0;
        bool okSearch = RootIteration(k, 3, 0, out3, score3);
        vector<Move> legal = LegalMoves(k, true);
        Check(okSearch && HasMove(legal, out3.from, out3.to), "search terminates on a tactical position with a legal move");
    }
    // ---------- quiescence draws + terminal order (v1.61.1) ----------
    {
        // fifty-move rule inside quiescence: Qxa8 wins a clean rook, but
        // at half=100 the position is a draw before any capture is seen
        const char* rook[8] = {
            "r...k...", "........", "........", "........",
            "........", "........", "........", "Q...K..."
        };
        GameState live = Pos(rook, true, 0, -1);
        live.half = 99;
        Check(Quiescence(live, -200000, 200000, 0) > 100,
              "quiescence finds the winning capture below the fifty-move limit");
        GameState drawn = Pos(rook, true, 0, -1);
        drawn.half = 100;
        Check(Quiescence(drawn, -200000, 200000, 0) == 0,
              "quiescence scores the fifty-move position as a draw (v1.61.1)");
        // stalemate: black king a8, white queen b6 + king c6 - not in
        // check, no legal move; v1.61 returned the static eval (a queen up)
        const char* stale[8] = {
            "k.......", "........", ".QK.....", "........",
            "........", "........", "........", "........"
        };
        GameState sm = Pos(stale, false, 0, -1);
        Check(Quiescence(sm, -200000, 200000, 0) == 0,
              "quiescence scores stalemate as a draw (v1.61.1)");
        Check(Quiescence(sm, -200000, 200000, 1000) == 0,
              "stalemate still scores as a draw beyond the ply cap (v1.61.1)");
        // checkmate exactly at the cap: queen b7 covers a7/b8, protected
        // by the king on c6; v1.61 returned the static eval at the cap
        const char* mate[8] = {
            "k.......", ".Q......", "..K.....", "........",
            "........", "........", "........", "........"
        };
        GameState mt = Pos(mate, false, 0, -1);
        Check(Quiescence(mt, -200000, 200000, 1000) == -100000,
              "checkmate still scores as mate beyond the ply cap (v1.61.1)");
        // mate delivered on the 100th half-move is a win, not a
        // fifty-move draw - terminal detection precedes the clock check
        GameState mt100 = Pos(mate, false, 0, -1);
        mt100.half = 100;
        Check(Quiescence(mt100, -200000, 200000, 0) == -100000,
              "checkmate at half=100 scores as mate, not a fifty-move draw (v1.61.2)");
    }
    printf("----\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures;
}
