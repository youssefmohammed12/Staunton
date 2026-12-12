// Staunton - engine.cpp
#include "Staunton.h"
#include "online_game.h"
#include <thread>
#include <atomic>
#include <mutex>
#include <condition_variable> // the test synchronization hooks
#include <chrono>
#include <random>
#ifndef _WIN32
#include <unistd.h>
#include <fcntl.h>
#else
#include <io.h>
#include <process.h>
#endif

// the search measures time on the monotonic clock, not GLUT's -
// GLUT entry points belong to the main thread, and the AI search
// runs on a worker thread
static std::atomic<bool> g_testClockArmed{false};
static std::atomic<long long> g_testClockMs{0};
void TestClockSet(long long ms) { g_testClockMs.store(ms); g_testClockArmed.store(true); }
void TestClockClear() { g_testClockArmed.store(false); }
static long long NowMs() {
    if (g_testClockArmed.load()) return g_testClockMs.load();
    using namespace std::chrono;
    return (long long)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}
static std::mt19937 aiRng((unsigned)std::chrono::steady_clock::now().time_since_epoch().count());
static std::mutex searchMutex; // one search at a time, whichever thread asks

// ----------------------------- game state -----------------------------


Move Mk(int from, int to, int promo , bool ep , bool ck , bool cq ) {
    Move m; m.from = from; m.to = to; m.promo = promo;
    m.isEP = ep; m.isCastleK = ck; m.isCastleQ = cq;
    return m;
}


GameState state;
vector<GameState> undoStack;
vector<string> positionHistory;
vector<string> moveLog;
vector<string> coordHistory;
vector<Move> currentLegal;
bool gameOver = false;
string gameResult = "*";
bool started = false;
// the current game status as (code, payload) - Step 2's re-keying:
// display text exists only at the point of display
// (GameStatusDisplayIn, ui_text.cpp). The initial status is
// GS_SIDE_TO_MOVE{side=White, inCheck=false} by default member
// init (spec §0). gameEnd is the independent end state (§0):
// gameOver == (gameEnd.kind != GameEndKind::NoEnd) at all times.
GameStatus gameStatus;
GameEndState gameEnd;
void SetGameStatus(GameStatusId code) { gameStatus.code = code; gameStatus.payload = GameStatusPayload(); }
int selectedFrom = -1;
int hoverSq = -1; // square under the mouse
int lastMoveFrom = -1, lastMoveTo = -1;
bool promoPending = false;
int promoFrom = -1, promoTo = -1;
bool aiEnabled = false;
bool aiPlaysWhite = false;
int aiLevel = 1;               // 0 Easy, 1 Medium, 2 Hard
bool aiPending = false;
bool aiAfterAnim = false;
float aiWait = 0.0f;
AnimState anim;
// a captured piece's flight to its tray slot: it holds on its
// square for the impact, then arcs to the tray, shrinking to
// tray size, and the tray starts drawing it the frame it lands
CapFlight capFlight;
float promoSpin = 0.0f;
int lastTickMs = 0;
void OnTimer(int);
void KickTimer();
int hintFrom = -1, hintTo = -1;
int hintUntilMs = 0;
string hintSan;

// ----------------------------- time controls, themes, review -----------------------------
const TimeControl TC_LIST[6] = {
    {"10+0", 600.0f, 0.0f}, {"5+0", 300.0f, 0.0f}, {"3+2", 180.0f, 2.0f},
    {"5+3", 300.0f, 3.0f}, {"15+10", 900.0f, 10.0f}, {"No clock", 0.0f, 0.0f}
};
int tcIndex = 0;        // chosen preset (applies at Restart)
int activeTc = 0;       // preset the current game's clocks came from
bool clocksOn = true;

const Theme THEMES[4] = {
    {"Classic",    {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.45f, 0.30f, 0.16f}, {0.87f, 0.79f, 0.63f}}, // Classic theme: pure black and white squares, as the theme has always been. v1.99.0 pulled the pair toward each other chasing piece-separation ratios; the owner playthrough (C8) restored the identity - the rim and the warm black finish carry black-on-dark (measured: the amended floor still clears, see the v1.99.1 report). Frame/coords unchanged
    {"Walnut",     {0.93f, 0.85f, 0.71f}, {0.52f, 0.35f, 0.19f}, {0.30f, 0.19f, 0.10f}, {0.85f, 0.75f, 0.58f}},
    {"Tournament", {0.95f, 0.93f, 0.82f}, {0.24f, 0.44f, 0.29f}, {0.16f, 0.26f, 0.18f}, {0.80f, 0.85f, 0.75f}},
    {"Slate",      {0.78f, 0.83f, 0.88f}, {0.33f, 0.40f, 0.51f}, {0.20f, 0.22f, 0.26f}, {0.75f, 0.79f, 0.84f}}
};
int themeIndex = 0;

bool reviewing = false;
int reviewPly = -1;
GameState liveBackup;
bool liveGameOverBackup = false;
string liveGameResultBackup = "*";
GameStatus liveStatusBackup;
GameEndState liveGameEndBackup;
void ExitReview();
void HintInvalidate(); // defined with the hint worker below - declared here for the position-changing paths above it
int EvalBoard(const GameState& s);

// resign + draw-offer state
bool resignArmed = false;
bool resignArmWhite = false;
int resignArmUntilMs = 0;
bool drawOfferPending = false;
bool drawOfferByWhite = false;
int lastDrawDeclinePly = -1;

// UI states, menu, music
UiState ui = UI_MENU;
bool paused = false;
MenuPage menuPage = MenuPage::Main;
int mainMenuSel = 1; // initial focus is the New Game row
int newGameSel = 0;
int pauseSel = 0;
int controlsReturn = 0; // 0 = main menu, 1 = pause
int settingsSel = 0;
int settingsReturn = 0; // 0 = main menu, 1 = pause
int graphicsSel = 0;    // graphics tab state (functions live below)
int graphicsReturn = 0; // 0 = main menu, 1 = pause
int testsSel = 0;       // Tests screen state (functions in ui.cpp)
int testsReturn = 0;    // 0 = main menu, 1 = pause
int arrowPopRow = -1, arrowPopDir = 0, arrowPopStartMs = 0;
bool playAsBlack = false;
// (menuStatus lived here until v1.98.4: the status line is a
// mechanism owned by pawn.cpp now - see Staunton.h's status API.)

string SquareName(int sq) {
    string s;
    s += char('a' + (sq % 8));
    s += char('8' - (sq / 8));
    return s;
}

GameState InitialState() {
    GameState s;
    int back[8] = {ROOK, KNIGHT, BISHOP, QUEEN, KING, BISHOP, KNIGHT, ROOK};
    for (int i = 0; i < 64; i++) s.b[i] = 0;
    for (int c = 0; c < 8; c++) {
        s.b[c] = -back[c];
        s.b[8 + c] = -PAWN;
        s.b[48 + c] = PAWN;
        s.b[56 + c] = back[c];
    }
    s.wt = true; s.castling = 15; s.ep = -1; s.half = 0;
    s.wc = TC_LIST[tcIndex].base; s.bc = TC_LIST[tcIndex].base;
    return s;
}

string PositionKey(const GameState& s) {
    string k;
    for (int i = 0; i < 64; i++) { k += char('a' + (s.b[i] + 6)); }
    k += s.wt ? 'w' : 'b';
    k += char('0' + s.castling);
    // the en-passant target belongs to the position's identity only
    // when a pawn of the side to move actually stands to capture it - an
    // unusable target grants no extra move, so positions differing only
    // by it are the same position for repetition
    int epKey = -1;
    if (s.ep >= 0) {
        int ef = s.ep % 8, pawnRow = s.wt ? s.ep / 8 + 1 : s.ep / 8 - 1;
        int pawnCode = s.wt ? PAWN : -PAWN;
        if (pawnRow >= 0 && pawnRow < 8)
            for (int df = -1; df <= 1; df += 2) {
                int f = ef + df;
                if (f < 0 || f >= 8 || s.b[pawnRow * 8 + f] != pawnCode) continue;
                // presence is not enough - the capture must be legal.
                // The rare pinned case (both pawns leaving the rank/file
                // exposes the king) grants no extra move, so the capture
                // is played on a scratch copy and the king tested
                Move m; m.from = pawnRow * 8 + f; m.to = s.ep; m.promo = 0;
                m.isEP = true; m.isCastleK = false; m.isCastleQ = false;
                GameState child = s; Apply(child, m);
                if (!InCheck(child, s.wt)) { epKey = s.ep; break; }
            }
    }
    k += to_string(epKey);
    return k;
}

int FindKing(const GameState& s, bool white) {
    int target = white ? KING : -KING;
    for (int i = 0; i < 64; i++) if (s.b[i] == target) return i;
    return -1;
}

// ----------------------------- rules engine -----------------------------
bool IsAttacked(const GameState& s, int sq, bool byWhite) {
    int r = sq / 8, c = sq % 8;
    int pr = byWhite ? r + 1 : r - 1;
    if (pr >= 0 && pr < 8) {
        for (int dc = -1; dc <= 1; dc += 2) {
            int cc = c + dc;
            if (cc >= 0 && cc < 8 && s.b[pr * 8 + cc] == (byWhite ? PAWN : -PAWN)) return true;
        }
    }
    const int kn[8][2] = {{-2,-1},{-2,1},{-1,-2},{-1,2},{1,-2},{1,2},{2,-1},{2,1}};
    for (int i = 0; i < 8; i++) {
        int rr = r + kn[i][0], cc = c + kn[i][1];
        if (rr >= 0 && rr < 8 && cc >= 0 && cc < 8 && s.b[rr * 8 + cc] == (byWhite ? KNIGHT : -KNIGHT)) return true;
    }
    for (int dr = -1; dr <= 1; dr++) for (int dc = -1; dc <= 1; dc++) {
        if (dr == 0 && dc == 0) continue;
        int rr = r + dr, cc = c + dc;
        if (rr >= 0 && rr < 8 && cc >= 0 && cc < 8 && s.b[rr * 8 + cc] == (byWhite ? KING : -KING)) return true;
    }
    const int dg[4][2] = {{-1,-1},{-1,1},{1,-1},{1,1}};
    for (int d = 0; d < 4; d++) {
        int rr = r, cc = c;
        while (true) {
            rr += dg[d][0]; cc += dg[d][1];
            if (rr < 0 || rr > 7 || cc < 0 || cc > 7) break;
            int p = s.b[rr * 8 + cc];
            if (p != 0) {
                if ((p > 0) == byWhite && (abs(p) == BISHOP || abs(p) == QUEEN)) return true;
                break;
            }
        }
    }
    const int st[4][2] = {{-1,0},{1,0},{0,-1},{0,1}};
    for (int d = 0; d < 4; d++) {
        int rr = r, cc = c;
        while (true) {
            rr += st[d][0]; cc += st[d][1];
            if (rr < 0 || rr > 7 || cc < 0 || cc > 7) break;
            int p = s.b[rr * 8 + cc];
            if (p != 0) {
                if ((p > 0) == byWhite && (abs(p) == ROOK || abs(p) == QUEEN)) return true;
                break;
            }
        }
    }
    return false;
}

bool InCheck(const GameState& s, bool white) {
    int k = FindKing(s, white);
    return k >= 0 && IsAttacked(s, k, !white);
}

void Apply(GameState& s, const Move& m) {
    int piece = s.b[m.from];
    bool white = piece > 0;
    int captured = s.b[m.to];
    if (m.isEP) {
        int capSq = white ? m.to + 8 : m.to - 8;
        captured = s.b[capSq];
        s.b[capSq] = 0;
    }
    s.half = (abs(piece) == PAWN || captured != 0) ? 0 : s.half + 1;
    s.b[m.to] = piece;
    s.b[m.from] = 0;
    if (m.promo != 0) s.b[m.to] = white ? m.promo : -m.promo;
    if (m.isCastleK) { int base = white ? 56 : 0; s.b[base + 5] = s.b[base + 7]; s.b[base + 7] = 0; }
    if (m.isCastleQ) { int base = white ? 56 : 0; s.b[base + 3] = s.b[base + 0]; s.b[base + 0] = 0; }
    if (piece == KING) s.castling &= ~3;
    if (piece == -KING) s.castling &= ~12;
    if (m.from == 63 || m.to == 63) s.castling &= ~1;
    if (m.from == 56 || m.to == 56) s.castling &= ~2;
    if (m.from == 7 || m.to == 7) s.castling &= ~4;
    if (m.from == 0 || m.to == 0) s.castling &= ~8;
    s.ep = -1;
    if (abs(piece) == PAWN && abs(m.to - m.from) == 16)
        s.ep = white ? m.from - 8 : m.from + 8;
    s.wt = !s.wt;
}

void GenPseudo(const GameState& s, bool white, vector<Move>& out) {
    const int kn[8][2] = {{-2,-1},{-2,1},{-1,-2},{-1,2},{1,-2},{1,2},{2,-1},{2,1}};
    const int dg[4][2] = {{-1,-1},{-1,1},{1,-1},{1,1}};
    const int st[4][2] = {{-1,0},{1,0},{0,-1},{0,1}};
    for (int sq = 0; sq < 64; sq++) {
        int p = s.b[sq];
        if (p == 0 || (p > 0) != white) continue;
        int r = sq / 8, c = sq % 8, t = abs(p);
        if (t == PAWN) {
            int dir = white ? -1 : 1;
            int startRow = white ? 6 : 1;
            int promoRow = white ? 0 : 7;
            int r1 = r + dir;
            if (r1 >= 0 && r1 < 8 && s.b[r1 * 8 + c] == 0) {
                if (r1 == promoRow) {
                    out.push_back(Mk(sq, r1 * 8 + c, QUEEN));
                    out.push_back(Mk(sq, r1 * 8 + c, ROOK));
                    out.push_back(Mk(sq, r1 * 8 + c, BISHOP));
                    out.push_back(Mk(sq, r1 * 8 + c, KNIGHT));
                } else {
                    out.push_back(Mk(sq, r1 * 8 + c));
                    int r2 = r + 2 * dir;
                    if (r == startRow && s.b[r2 * 8 + c] == 0)
                        out.push_back(Mk(sq, r2 * 8 + c));
                }
            }
            for (int dc = -1; dc <= 1; dc += 2) {
                int cc = c + dc;
                if (cc < 0 || cc > 7 || r1 < 0 || r1 > 7) continue;
                int tsq = r1 * 8 + cc;
                int tp = s.b[tsq];
                if (tp != 0 && (tp > 0) != white) {
                    if (r1 == promoRow) {
                        out.push_back(Mk(sq, tsq, QUEEN));
                        out.push_back(Mk(sq, tsq, ROOK));
                        out.push_back(Mk(sq, tsq, BISHOP));
                        out.push_back(Mk(sq, tsq, KNIGHT));
                    } else out.push_back(Mk(sq, tsq));
                } else if (tsq == s.ep) {
                    out.push_back(Mk(sq, tsq, 0, true));
                }
            }
        }
        else if (t == KNIGHT) {
            for (int i = 0; i < 8; i++) {
                int rr = r + kn[i][0], cc = c + kn[i][1];
                if (rr < 0 || rr > 7 || cc < 0 || cc > 7) continue;
                int tp = s.b[rr * 8 + cc];
                if (tp == 0 || (tp > 0) != white) out.push_back(Mk(sq, rr * 8 + cc));
            }
        }
        else if (t == KING) {
            for (int dr = -1; dr <= 1; dr++) for (int dc = -1; dc <= 1; dc++) {
                if (dr == 0 && dc == 0) continue;
                int rr = r + dr, cc = c + dc;
                if (rr < 0 || rr > 7 || cc < 0 || cc > 7) continue;
                int tp = s.b[rr * 8 + cc];
                if (tp == 0 || (tp > 0) != white) out.push_back(Mk(sq, rr * 8 + cc));
            }
            int base = white ? 56 : 0;
            int rightsK = white ? 1 : 4, rightsQ = white ? 2 : 8;
            if (sq == base + 4) {
                if ((s.castling & rightsK) && s.b[base + 5] == 0 && s.b[base + 6] == 0
                    && s.b[base + 7] == (white ? ROOK : -ROOK)
                    && !IsAttacked(s, base + 4, !white) && !IsAttacked(s, base + 5, !white)
                    && !IsAttacked(s, base + 6, !white))
                    out.push_back(Mk(sq, base + 6, 0, false, true, false));
                if ((s.castling & rightsQ) && s.b[base + 3] == 0 && s.b[base + 2] == 0 && s.b[base + 1] == 0
                    && s.b[base + 0] == (white ? ROOK : -ROOK)
                    && !IsAttacked(s, base + 4, !white) && !IsAttacked(s, base + 3, !white)
                    && !IsAttacked(s, base + 2, !white))
                    out.push_back(Mk(sq, base + 2, 0, false, false, true));
            }
        }
        else {
            for (int set = 0; set < 2; set++) {
                if (set == 0 && t == ROOK) continue;
                if (set == 1 && t == BISHOP) continue;
                const int (*dirs)[2] = (set == 0) ? dg : st;
                for (int d = 0; d < 4; d++) {
                    int rr = r, cc = c;
                    while (true) {
                        rr += dirs[d][0]; cc += dirs[d][1];
                        if (rr < 0 || rr > 7 || cc < 0 || cc > 7) break;
                        int tp = s.b[rr * 8 + cc];
                        if (tp == 0) out.push_back(Mk(sq, rr * 8 + cc));
                        else { if ((tp > 0) != white) out.push_back(Mk(sq, rr * 8 + cc)); break; }
                    }
                }
            }
        }
    }
}

vector<Move> LegalMoves(const GameState& s, bool white) {
    vector<Move> pseudo, legal;
    GenPseudo(s, white, pseudo);
    for (size_t i = 0; i < pseudo.size(); i++) {
        GameState copy = s;
        Apply(copy, pseudo[i]);
        if (!InCheck(copy, white)) legal.push_back(pseudo[i]);
    }
    return legal;
}

bool InsufficientMaterial(const GameState& s) {
    int minors = 0, bishopColor = -1;
    bool bishopsOnly = true, sameColor = true;
    for (int i = 0; i < 64; i++) {
        int t = abs(s.b[i]);
        if (t == PAWN || t == ROOK || t == QUEEN) return false;
        if (t == BISHOP) {
            minors++;
            int col = (i / 8 + i % 8) % 2;
            if (bishopColor == -1) bishopColor = col;
            else if (bishopColor != col) sameColor = false;
        }
        if (t == KNIGHT) { minors++; bishopsOnly = false; }
    }
    if (minors <= 1) return true;
    if (bishopsOnly && sameColor) return true;
    return false;
}

// ----------------------------- notation & flow -----------------------------
string Notation(const GameState& s, const Move& m, const vector<Move>& legal) {
    if (m.isCastleK) return "O-O";
    if (m.isCastleQ) return "O-O-O";
    int piece = abs(s.b[m.from]);
    bool capture = s.b[m.to] != 0 || m.isEP;
    string out;
    if (piece == PAWN) {
        if (capture) { out += char('a' + (m.from % 8)); out += 'x'; }
        out += SquareName(m.to);
        if (m.promo != 0) {
            out += '=';
            out += (m.promo == QUEEN ? 'Q' : m.promo == ROOK ? 'R' : m.promo == BISHOP ? 'B' : 'N');
        }
        return out;
    }
    out += (piece == KNIGHT ? 'N' : piece == BISHOP ? 'B' : piece == ROOK ? 'R' : piece == QUEEN ? 'Q' : 'K');
    bool need = false, sameFile = false, sameRank = false;
    for (size_t i = 0; i < legal.size(); i++) {
        const Move& o = legal[i];
        if (o.from != m.from && o.to == m.to && abs(s.b[o.from]) == piece) {
            need = true;
            if (o.from % 8 == m.from % 8) sameFile = true;
            if (o.from / 8 == m.from / 8) sameRank = true;
        }
    }
    if (need) {
        if (!sameFile) out += char('a' + (m.from % 8));
        else if (!sameRank) out += char('8' - (m.from / 8));
        else out += SquareName(m.from);
    }
    if (capture) out += 'x';
    out += SquareName(m.to);
    return out;
}

void EvaluateEnd() {
    currentLegal = LegalMoves(state, state.wt);
    bool inChk = InCheck(state, state.wt);
    gameOver = false;
    gameResult = "*";
    gameEnd = GameEndState(); // the position's own verdict recomputes the end state whole; event endings (resignation, agreement, flag fall, imported results) are restored over this by their snapshot carriers, never recomputed (spec §0)
    if (currentLegal.empty()) {
        gameOver = true;
        gameResult = inChk ? (state.wt ? "0-1" : "1-0") : "1/2-1/2";
        if (inChk) {
            SetGameStatus(GS_CHECKMATE);
            gameStatus.payload.side = state.wt ? Side::Black : Side::White; // the winner: the side NOT to move
            gameEnd.kind = GameEndKind::Checkmate;
            gameEnd.side = gameStatus.payload.side;
        } else {
            SetGameStatus(GS_STALEMATE);
            gameEnd.kind = GameEndKind::Stalemate;
        }
    }
    else if (state.half >= 100) { gameOver = true; gameResult = "1/2-1/2"; SetGameStatus(GS_DRAW_FIFTY); gameEnd.kind = GameEndKind::FiftyMove; }
    else if (InsufficientMaterial(state)) { gameOver = true; gameResult = "1/2-1/2"; SetGameStatus(GS_DRAW_MATERIAL); gameEnd.kind = GameEndKind::InsufficientMaterial; }
    else {
        string key = PositionKey(state);
        int count = 0;
        for (size_t i = 0; i < positionHistory.size(); i++) if (positionHistory[i] == key) count++;
        if (count >= 3) { gameOver = true; gameResult = "1/2-1/2"; SetGameStatus(GS_DRAW_THREEFOLD); gameEnd.kind = GameEndKind::Threefold; }
        else { SetGameStatus(GS_SIDE_TO_MOVE); gameStatus.payload.side = SideOfWt(state.wt); gameStatus.payload.inCheck = inChk; }
    }
}

void DoMove(const Move& m, bool instant, int moveSource) {
    // Batch 1B firewall: while a session owns the game, only
    // the session's own commits (OnlineInternalMutation scope)
    // may move a piece. Local input routes through
    // OnlineLocalMove; an AI move here would diverge silently.
    if (OnlineLocalMutationBlocked()) { SetGameStatus(GS_ONLINE_LOCKED); glutPostRedisplay(); return; }
    AIInvalidate(); // the position is about to change - any AI think in flight is stale
    bool moverWhite = state.wt;
    resignArmed = false;
    if (drawOfferPending && state.wt != drawOfferByWhite) drawOfferPending = false; // moving declines an offer
    vector<Move> legal = LegalMoves(state, state.wt);
    string note = Notation(state, m, legal);
    bool capture = state.b[m.to] != 0 || m.isEP;
    undoStack.push_back(state);

    string coord = SquareName(m.from) + SquareName(m.to);
    if (m.promo != 0) coord += (m.promo == QUEEN ? 'q' : m.promo == ROOK ? 'r' : m.promo == BISHOP ? 'b' : 'n');
    coordHistory.push_back(coord);

    anim.active = !instant && settings.anim;
    anim.code = state.b[m.from];
    anim.from = m.from;
    anim.to = m.to;
    anim.capturedCode = 0;
    anim.capturedSq = -1;
    if (m.isEP) {
        anim.capturedSq = (anim.code > 0) ? m.to + 8 : m.to - 8;
        anim.capturedCode = state.b[anim.capturedSq];
    } else if (state.b[m.to] != 0) {
        anim.capturedSq = m.to;
        anim.capturedCode = state.b[m.to];
    }
    anim.castle = m.isCastleK || m.isCastleQ;
    if (anim.castle) {
        int base = (anim.code > 0) ? 56 : 0;
        anim.rookFrom = m.isCastleK ? base + 7 : base + 0;
        anim.rookTo = m.isCastleK ? base + 5 : base + 3;
        anim.rookCode = state.b[anim.rookFrom];
    }
    int dr = abs(m.to / 8 - m.from / 8), dc = abs(m.to % 8 - m.from % 8);
    int dist = dr > dc ? dr : dc;
    anim.dur = 0.22f + 0.05f * dist;
    if (anim.dur > 0.45f) anim.dur = 0.45f;
    anim.hop = (abs(anim.code) == KNIGHT) ? 0.55f : (0.12f + 0.05f * dist > 0.30f ? 0.30f : 0.12f + 0.05f * dist);
    anim.t = 0.0f;

    Apply(state, m);
    if (anim.active && anim.capturedCode != 0) {
        capFlight.active = true;
        capFlight.code = anim.capturedCode;
        capFlight.sx = anim.capturedSq % 8 - 4 + 0.5f;
        capFlight.sz = anim.capturedSq / 8 - 4 + 0.5f;
        capFlight.t = 0.0f;
        // destination: the slot this piece will occupy in its tray,
        // replicating the tray layout on the post-capture position
        const int initC[7] = {0, 8, 2, 2, 2, 1, 1};
        int cur[7] = {0};
        for (int i = 0; i < 64; i++) {
            int p = state.b[i];
            if ((capFlight.code > 0 && p > 0) || (capFlight.code < 0 && p < 0)) cur[abs(p)]++;
        }
        int tc = abs(capFlight.code), total = 0, idx = 0;
        for (int t = 1; t < 7; t++) total += initC[t] - cur[t];
        for (int t = QUEEN; t > tc; t--) idx += initC[t] - cur[t];
        idx += (initC[tc] - cur[tc]) - 1;
        capFlight.tx = (capFlight.code > 0) ? -4.85f : 4.85f;
        capFlight.tz = (idx - (total - 1) / 2.0f) * 0.52f;
    }
    if (!instant && clocksOn && TC_LIST[activeTc].inc > 0.0f) {
        if (moverWhite) state.wc += TC_LIST[activeTc].inc;
        else state.bc += TC_LIST[activeTc].inc;
    }
    positionHistory.push_back(PositionKey(state));
    started = true;
    lastMoveFrom = m.from;
    lastMoveTo = m.to;
    selectedFrom = -1;
    promoPending = false;
    hintFrom = hintTo = -1;
    hintSan.clear();
    EvaluateEnd();
    if (InCheck(state, state.wt)) note += (currentLegal.empty() ? "#" : "+");
    moveLog.push_back(note);
    if (!instant) Snd(gameOver ? 2 : InCheck(state, state.wt) ? 3 : capture ? 1 : 0);
    if (!instant && aiEnabled && !gameOver && state.wt == aiPlaysWhite) aiAfterAnim = true;
    // the Guider's tutorial seam, last so every game fact is
    // settled (EvaluateEnd above has run): the mover is
    // moverWhite, captured before Apply; the move gives check
    // when the mover attacks the opponent's king in the
    // resulting position. Apply() itself stays uninstrumented -
    // search and simulation call it constantly and must never
    // reach the notes.
    if (!instant) PawnNoteMove(moveSource, m.promo != 0, InCheck(state, !moverWhite));
    // the Guider's recorder seam (Stage 3): a SEPARATE observer,
    // deliberately NOT inside the !instant guard above - it reads
    // only settled facts (EvaluateEnd has run, the moveLog append
    // has landed, anim.capturedCode was computed before Apply),
    // on every path. What keeps a PGN import from recording is
    // the import transaction's suppression in pawn.cpp, never
    // this placement. The queen fact precedes the finish note:
    // a queen capture on the mating move still counts.
    PawnNoteQueenCapture(moveSource, anim.capturedCode);
    PawnNoteGameFinished();
    glutPostRedisplay();
}

void Undo() {
    if (OnlineLocalMutationBlocked()) { SetGameStatus(GS_ONLINE_LOCKED); glutPostRedisplay(); return; }
    AIInvalidate();
    if (reviewing) { ExitReview(); glutPostRedisplay(); return; }
    if (undoStack.empty()) return;
    // two plies only when the AI has actually replied - i.e. it is
    // the human's turn again. Testing aiEnabled && at least two
    // snapshots alone would also fire when the human had just moved
    // and the AI was still to respond, silently taking back the AI's
    // previous move along with the human's.
    int n = (aiEnabled && state.wt != aiPlaysWhite && undoStack.size() >= 2) ? 2 : 1;
    while (n-- > 0 && !undoStack.empty()) {
        state = undoStack.back(); undoStack.pop_back();
        if (!positionHistory.empty()) positionHistory.pop_back();
        if (!moveLog.empty()) moveLog.pop_back();
        if (!coordHistory.empty()) coordHistory.pop_back();
    }
    selectedFrom = -1;
    promoPending = false;
    resignArmed = false;
    drawOfferPending = false;
    lastDrawDeclinePly = -1;
    aiPending = false;
    aiAfterAnim = false;
    anim.active = false;
    capFlight.active = false;
    hintFrom = hintTo = -1;
    hintSan.clear();
    if (!coordHistory.empty()) {
        const string& co = coordHistory.back();
        lastMoveFrom = SquareFromName(co, 0);
        lastMoveTo = SquareFromName(co, 2);
    } else lastMoveFrom = lastMoveTo = -1;
    started = !moveLog.empty();
    EvaluateEnd();
    if (aiEnabled && !gameOver && state.wt == aiPlaysWhite) { aiPending = true; aiWait = 0.0f; }
    glutPostRedisplay();
}

void Restart() {
    if (OnlineLocalMutationBlocked()) { SetGameStatus(GS_ONLINE_LOCKED); glutPostRedisplay(); return; }
    AIInvalidate();
    activeTc = tcIndex;
    clocksOn = TC_LIST[tcIndex].base > 0.0f;
    reviewing = false;
    reviewPly = -1;
    resignArmed = false;
    drawOfferPending = false;
    lastDrawDeclinePly = -1;
    state = InitialState();
    undoStack.clear();
    moveLog.clear();
    coordHistory.clear();
    positionHistory.clear();
    positionHistory.push_back(PositionKey(state));
    selectedFrom = -1;
    promoPending = false;
    aiPending = false;
    aiAfterAnim = false;
    anim.active = false;
    capFlight.active = false;
    hintFrom = hintTo = -1;
    hintSan.clear();
    started = false;
    lastMoveFrom = lastMoveTo = -1;
    EvaluateEnd();
    if (aiEnabled && !gameOver && state.wt == aiPlaysWhite) { aiPending = true; aiWait = 0.0f; }
    glutPostRedisplay();
}

// ----------------------------- PGN save / load -----------------------------
string GameResult() {
    if (!gameOver) return "*";
    return gameResult;
}

string BuildPGN() {
    char dateBuf[16] = "????.??.??";
    time_t nowT = time(0);
    tm* lt = localtime(&nowT);
    if (lt) strftime(dateBuf, sizeof(dateBuf), "%Y.%m.%d", lt);
    string whiteName = (aiEnabled && aiPlaysWhite) ? "Staunton AI" : "Player";
    string blackName = (aiEnabled && !aiPlaysWhite) ? "Staunton AI" : "Player";
    string out;
    out += "[Event \"Casual game\"]\n";
    out += "[Site \"Staunton\"]\n";
    out += string("[Date \"") + dateBuf + "\"]\n";
    out += "[Round \"-\"]\n";
    out += "[White \"" + whiteName + "\"]\n";
    out += "[Black \"" + blackName + "\"]\n";
    out += "[Result \"" + GameResult() + "\"]\n\n";
    for (size_t i = 0; i < moveLog.size(); i++) {
        if (i % 2 == 0) out += to_string(i / 2 + 1) + ". ";
        out += moveLog[i] + " ";
    }
    out += GameResult();
    out += "\n";
    return out;
}

bool FileSync(FILE* f) { // Batch 2A L7: stdio flush BEFORE descriptor sync, conservative
    if (!f || fflush(f) != 0) return false;
#ifdef _WIN32
    return _commit(_fileno(f)) == 0;
#else
    return fsync(fileno(f)) == 0;
#endif
}
bool gFileReplaceFailDirSyncForTest = false;
FileReplaceResult FileReplaceEx(const char* tmpPath, const char* finalPath) {
#ifdef _WIN32
    if (MoveFileExA(tmpPath, finalPath, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == 0)
        return FileReplaceResult::Failed; // not published
    return gFileReplaceFailDirSyncForTest ? FileReplaceResult::PublishedUnconfirmed
                                           : FileReplaceResult::PublishedDurable;
#else
    if (rename(tmpPath, finalPath) != 0) return FileReplaceResult::Failed;
    // Published. Directory sync only confirms durability of the
    // directory entry; its failure does NOT unpublish the file.
    if (gFileReplaceFailDirSyncForTest) return FileReplaceResult::PublishedUnconfirmed;
    string dir = "."; const char* slash = strrchr(finalPath, '/');
    if (slash && slash != finalPath) dir.assign(finalPath, slash - finalPath);
    else if (slash == finalPath) dir = "/";
    int fd = open(dir.c_str(), O_RDONLY);
    if (fd < 0) return FileReplaceResult::PublishedUnconfirmed;
    bool ok = fsync(fd) == 0; close(fd);
    return ok ? FileReplaceResult::PublishedDurable : FileReplaceResult::PublishedUnconfirmed;
#endif
}
bool FileReplace(const char* tmpPath, const char* finalPath) {
    return FileReplaceEx(tmpPath, finalPath) != FileReplaceResult::Failed;
}
static string PgnTmpPath() {
#ifdef _WIN32
    return "game.pgn." + to_string((long long)_getpid()) + ".tmp";
#else
    return "game.pgn." + to_string((long long)getpid()) + ".tmp";
#endif
}

void SavePGN() {
    string pgn = BuildPGN();
    string tmp = PgnTmpPath(); // Batch 2A L8: instance-safe temp, final target unchanged
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) { SetGameStatus(GS_PGN_WRITE_FAILED); gameStatus.payload.filename = "game.pgn"; glutPostRedisplay(); return; }
    bool wok = fwrite(pgn.data(), 1, pgn.size(), f) == pgn.size();
    bool sok = wok && FileSync(f);
    bool cok = (fclose(f) == 0);
    FileReplaceResult rr = (wok && sok && cok) ? FileReplaceEx(tmp.c_str(), "game.pgn")
                                               : FileReplaceResult::Failed;
    if (rr == FileReplaceResult::Failed) {
        remove(tmp.c_str());
        SetGameStatus(GS_PGN_WRITE_FAILED); gameStatus.payload.filename = "game.pgn";
        glutPostRedisplay();
        return;
    }
    // PublishedUnconfirmed: game.pgn IS the new game; only power-loss
    // durability of the directory entry is unconfirmed. Reporting
    // write-failed would misstate the published state.
    SetGameStatus(GS_PGN_SAVED); gameStatus.payload.filename = "game.pgn";
    glutPostRedisplay();
}

bool ParsePGN(const string& text) {
    // Refused whole, before any parsing side effect: importing
    // over a session-owned game is a local mutation (1B). The
    // status says why, replacing the old not-found post.
    if (OnlineLocalMutationBlocked()) { SetGameStatus(GS_ONLINE_LOCKED); glutPostRedisplay(); return false; }
    // strip tag pairs [ ... ] and { ... } comments, then tokenise
    string body;
    bool inTag = false, inTagQuote = false, inTagEsc = false, inBrace = false;
    int varDepth = 0;
    bool malformed = false;
    for (size_t i = 0; i < text.size(); i++) {
        char ch = text[i];
        if (inTag) {
            if (inTagQuote) {
                if (inTagEsc) { inTagEsc = false; }
                else if (ch == '\\') { inTagEsc = true; }
                else if (ch == '"') { inTagQuote = false; }
            } else {
                if (ch == '"') inTagQuote = true;
                else if (ch == ']') inTag = false;
            }
            continue;
        }
        if (inBrace) { if (ch == '}') inBrace = false; continue; }
        // a ';' comment runs to end-of-line and is recognised BEFORE
        // any structural character, inside variations too - its
        // contents (brackets included) must never touch the depth counter
        if (ch == ';') { while (i < text.size() && text[i] != '\n') i++; continue; }
        if (ch == '[') { inTag = true; inTagQuote = false; inTagEsc = false; continue; }
        if (ch == '{') { inBrace = true; continue; }
        if (ch == '(') { varDepth++; continue; }
        if (ch == ')') { if (varDepth > 0) varDepth--; else malformed = true; continue; }
        if (varDepth > 0) continue; // variation contents are not mainline moves
        if (ch == ']' || ch == '}') { malformed = true; continue; } // a closer with nothing open
        body += ch;
    }
    // the structure must balance. An unclosed tag, comment or
    // variation (or a stray closer) makes the file malformed - reject
    // it here, before Restart(), so a truncated PGN can never replace
    // the live game with a partial import
    if (inTag || inBrace || varDepth > 0) malformed = true;
    if (malformed) {
        SetGameStatus(GS_PGN_MALFORMED);
        glutPostRedisplay();
        return false;
    }
    // loading is transactional - snapshot the live game and restore it
    // whole if the file turns out to be invalid, instead of destroying
    // the game in progress and leaving a half-import behind
    struct Snap {
        GameState state; vector<GameState> undoStack;
        vector<string> positionHistory, moveLog, coordHistory;
        vector<Move> currentLegal;
        bool gameOver, started, promoPending, aiPending, aiAfterAnim;
        bool reviewing, resignArmed, drawOfferPending, clocksOn;
        GameStatus status; GameEndState end;
        string hintSan, gameResult; float aiWait;
        int hintFrom, hintTo;
        int selectedFrom, lastMoveFrom, lastMoveTo, reviewPly, lastDrawDeclinePly, activeTc;
        AnimState anim; CapFlight capFlight;
    } snap;
    snap.state = state; snap.undoStack = undoStack;
    snap.positionHistory = positionHistory; snap.moveLog = moveLog; snap.coordHistory = coordHistory;
    snap.currentLegal = currentLegal;
    snap.gameOver = gameOver; snap.started = started; snap.promoPending = promoPending;
    snap.aiPending = aiPending; snap.aiAfterAnim = aiAfterAnim;
    snap.reviewing = reviewing; snap.resignArmed = resignArmed; snap.drawOfferPending = drawOfferPending;
    snap.clocksOn = clocksOn; snap.status = gameStatus; snap.end = gameEnd; snap.aiWait = aiWait;
    snap.selectedFrom = selectedFrom; snap.lastMoveFrom = lastMoveFrom; snap.lastMoveTo = lastMoveTo;
    snap.reviewPly = reviewPly; snap.lastDrawDeclinePly = lastDrawDeclinePly; snap.activeTc = activeTc;
    snap.anim = anim; snap.capFlight = capFlight;
    snap.hintFrom = hintFrom; snap.hintTo = hintTo; snap.hintSan = hintSan; snap.gameResult = gameResult;
    PawnRecorderImportBegin(); // the recorder's own transaction (Stage 3) opens beside this one: its notes are suppressed for the import's internal restart and instant moves, and its saved state joins the restore discipline below
    Restart();
    stringstream ss(body);
    string tok;
    string result;
    int applied = 0;
    while (ss >> tok) {
        if (tok == "1-0" || tok == "0-1" || tok == "1/2-1/2" || tok == "*") { result = tok; break; }
        // compact move numbers glued to the move - "1.e4", "1...e5",
        // "23.Nf3" - strip a leading digits-and-dots prefix before the
        // SAN match. The result tokens are checked first, and "0-0"
        // castling is safe: its digit is followed by '-', not a dot,
        // so nothing is stripped.
        {
            size_t p = 0;
            while (p < tok.size() && tok[p] >= '0' && tok[p] <= '9') p++;
            if (p > 0 && p < tok.size() && tok[p] == '.') {
                while (p < tok.size() && tok[p] == '.') p++;
                tok = tok.substr(p);
                if (tok.empty()) continue;
            }
        }
        // skip move numbers like "1." or "3..."
        bool isNum = true;
        for (size_t i = 0; i < tok.size(); i++) {
            char ch = tok[i];
            if ((ch >= '0' && ch <= '9') || ch == '.') continue;
            isNum = false; break;
        }
        if (isNum) continue;
        if (tok[0] == '$') continue;
        // normalise: zeros castling, drop ( ) variation marks, + # ! ?
        string san;
        for (size_t i = 0; i < tok.size(); i++) {
            char ch = tok[i];
            if (ch == '(' || ch == ')' || ch == '+' || ch == '#' || ch == '!' || ch == '?') continue;
            san += ch;
        }
        if (san.rfind("0-0-0", 0) == 0) san = "O-O-O" + san.substr(5);
        else if (san.rfind("0-0", 0) == 0) san = "O-O" + san.substr(3);
        if (san.empty()) continue;
        vector<Move> legal = LegalMoves(state, state.wt);
        bool found = false;
        for (size_t i = 0; i < legal.size(); i++) {
            if (Notation(state, legal[i], legal) == san) {
                DoMove(legal[i], true);
                found = true; applied++;
                break;
            }
        }
        if (!found) {
            state = snap.state; undoStack = snap.undoStack;
            positionHistory = snap.positionHistory; moveLog = snap.moveLog; coordHistory = snap.coordHistory;
            currentLegal = snap.currentLegal;
            gameOver = snap.gameOver; started = snap.started; promoPending = snap.promoPending;
            aiPending = snap.aiPending; aiAfterAnim = snap.aiAfterAnim;
            reviewing = snap.reviewing; resignArmed = snap.resignArmed; drawOfferPending = snap.drawOfferPending;
            clocksOn = snap.clocksOn; aiWait = snap.aiWait;
            selectedFrom = snap.selectedFrom; lastMoveFrom = snap.lastMoveFrom; lastMoveTo = snap.lastMoveTo;
            reviewPly = snap.reviewPly; lastDrawDeclinePly = snap.lastDrawDeclinePly; activeTc = snap.activeTc;
            anim = snap.anim; capFlight = snap.capFlight;
            hintFrom = snap.hintFrom; hintTo = snap.hintTo; hintSan = snap.hintSan; gameResult = snap.gameResult;
            gameEnd = snap.end; // the kept game's end state returns with it; the failure becomes the status (the snapshot's own status is NOT restored - the failure is the news)
            SetGameStatus(GS_PGN_FAILED_AT); gameStatus.payload.san = san; gameStatus.payload.count = applied;
            PawnRecorderImportEnd(false); // a failed import restores the recorder whole (Stage 3)
            glutPostRedisplay();
            return false;
        }
    }
    // a PGN that ended by resignation or agreement carries its
    // result as a token, not a mating position - honour it, so the loaded
    // game is finished rather than playable-on
    string outcome;
    if (!gameOver && (result == "1-0" || result == "0-1" || result == "1/2-1/2")) {
        gameOver = true;
        gameResult = result;
        gameEnd.kind = GameEndKind::ImportedResult; // this path fires only when !gameOver, so it never overwrites a board kind the replay set (spec §0)
        gameEnd.imported = result == "1-0" ? PgnLoadedEndingKind::WhiteWins
                         : result == "0-1" ? PgnLoadedEndingKind::BlackWins
                         : PgnLoadedEndingKind::Draw; // the result kind lives in the end state, so the panel keeps it after the loaded status is replaced (Step 2 fix round)
        outcome = result; // the honoured token; its kind is derived at the status assignment below
    }
    if (applied == 0 && outcome.empty()) {
        state = snap.state; undoStack = snap.undoStack;
        positionHistory = snap.positionHistory; moveLog = snap.moveLog; coordHistory = snap.coordHistory;
        currentLegal = snap.currentLegal;
        gameOver = snap.gameOver; started = snap.started; promoPending = snap.promoPending;
        aiPending = snap.aiPending; aiAfterAnim = snap.aiAfterAnim;
        reviewing = snap.reviewing; resignArmed = snap.resignArmed; drawOfferPending = snap.drawOfferPending;
        clocksOn = snap.clocksOn; aiWait = snap.aiWait;
        selectedFrom = snap.selectedFrom; lastMoveFrom = snap.lastMoveFrom; lastMoveTo = snap.lastMoveTo;
        reviewPly = snap.reviewPly; lastDrawDeclinePly = snap.lastDrawDeclinePly; activeTc = snap.activeTc;
        anim = snap.anim; capFlight = snap.capFlight;
        hintFrom = snap.hintFrom; hintTo = snap.hintTo; hintSan = snap.hintSan; gameResult = snap.gameResult;
        gameEnd = snap.end;
        SetGameStatus(GS_PGN_NO_MOVES);
        PawnRecorderImportEnd(false); // a failed import restores the recorder whole (Stage 3)
        glutPostRedisplay();
        return false;
    }
    aiPending = aiEnabled && !gameOver && state.wt == aiPlaysWhite;
    aiWait = 0.0f;
    // the loaded status replaces the replay's own status; gameEnd
    // is NOT touched by this assignment - the board-ended reason
    // stays in the end state, where the display and the game-over
    // panel read it (spec §0/Note C)
    SetGameStatus(GS_PGN_LOADED);
    gameStatus.payload.pgn.moveCount = applied;
    if (!gameOver) {
        gameStatus.payload.pgn.ending = PgnLoadedEndingKind::SideToMove;
        gameStatus.payload.pgn.sideToMove = SideOfWt(state.wt);
    } else if (!outcome.empty()) {
        gameStatus.payload.pgn.ending = outcome == "1-0" ? PgnLoadedEndingKind::WhiteWins
                                       : outcome == "0-1" ? PgnLoadedEndingKind::BlackWins
                                       : PgnLoadedEndingKind::Draw;
    } else {
        // board-ended: the payload carries the kind the end identity implies (Note C)
        gameStatus.payload.pgn.ending = gameEnd.kind == GameEndKind::Checkmate
            ? (gameEnd.side == Side::White ? PgnLoadedEndingKind::WhiteWins : PgnLoadedEndingKind::BlackWins)
            : PgnLoadedEndingKind::Draw;
    }
    PawnRecorderImportEnd(true); // a successful import leaves the recorder disarmed: the loaded game is never eligible (Stage 3)
    glutPostRedisplay();
    return true;
}

bool LoadPGN() {
    // Entry guard (1B fix round): refuse before any file read,
    // so a future caller cannot bypass the pre-read refusal the
    // visible callers already promise. ParsePGN stays guarded too.
    if (OnlineLocalMutationBlocked()) { SetGameStatus(GS_ONLINE_LOCKED); glutPostRedisplay(); return false; }
    ifstream in("game.pgn");
    if (!in) { SetGameStatus(GS_PGN_NOT_FOUND); gameStatus.payload.filename = "game.pgn"; glutPostRedisplay(); return false; }
    stringstream ss;
    ss << in.rdbuf();
    return ParsePGN(ss.str());
}

// ----------------------------- full game snapshot -----------------------------
// The self-test driver plays real moves in a scratch game and hands the
// owner's game back untouched afterwards. The snapshot field set mirrors
// ParsePGN's exactly - the proven list of everything a game in progress
// consists of.
namespace {
struct GameSnap {
    GameState state; vector<GameState> undoStack;
    vector<string> positionHistory, moveLog, coordHistory;
    vector<Move> currentLegal;
    bool gameOver, started, promoPending, aiPending, aiAfterAnim;
    bool reviewing, resignArmed, drawOfferPending, clocksOn;
    GameStatus status; GameEndState end;
    string hintSan, gameResult; float aiWait;
    int hintFrom, hintTo;
    int selectedFrom, lastMoveFrom, lastMoveTo, reviewPly, lastDrawDeclinePly, activeTc;
    AnimState anim; CapFlight capFlight;
    GameState liveBackup; // one field beyond ParsePGN's set - the suite's own review step overwrites liveBackup via EnterReview, so an owner who launched the tests mid-review would otherwise get the scratch game back when exiting review
    bool liveGameOverBackup; string liveGameResultBackup; GameStatus liveStatusBackup; GameEndState liveGameEndBackup;
};
GameSnap g_gameSnap;
bool g_gameSnapValid = false;
}

void GameSnapshotSave() {
    g_gameSnap.state = state; g_gameSnap.undoStack = undoStack;
    g_gameSnap.positionHistory = positionHistory; g_gameSnap.moveLog = moveLog; g_gameSnap.coordHistory = coordHistory;
    g_gameSnap.currentLegal = currentLegal;
    g_gameSnap.gameOver = gameOver; g_gameSnap.started = started; g_gameSnap.promoPending = promoPending;
    g_gameSnap.aiPending = aiPending; g_gameSnap.aiAfterAnim = aiAfterAnim;
    g_gameSnap.reviewing = reviewing; g_gameSnap.resignArmed = resignArmed; g_gameSnap.drawOfferPending = drawOfferPending;
    g_gameSnap.clocksOn = clocksOn; g_gameSnap.status = gameStatus; g_gameSnap.end = gameEnd; g_gameSnap.gameResult = gameResult; g_gameSnap.aiWait = aiWait;
    g_gameSnap.selectedFrom = selectedFrom; g_gameSnap.lastMoveFrom = lastMoveFrom; g_gameSnap.lastMoveTo = lastMoveTo;
    g_gameSnap.reviewPly = reviewPly; g_gameSnap.lastDrawDeclinePly = lastDrawDeclinePly; g_gameSnap.activeTc = activeTc;
    g_gameSnap.anim = anim; g_gameSnap.capFlight = capFlight;
    g_gameSnap.liveBackup = liveBackup;
    g_gameSnap.liveGameOverBackup = liveGameOverBackup; g_gameSnap.liveGameResultBackup = liveGameResultBackup; g_gameSnap.liveStatusBackup = liveStatusBackup; g_gameSnap.liveGameEndBackup = liveGameEndBackup;
    g_gameSnap.hintFrom = hintFrom; g_gameSnap.hintTo = hintTo; g_gameSnap.hintSan = hintSan;
    g_gameSnapValid = true;
}

bool GameSnapshotRestore() {
    if (!g_gameSnapValid) return false;
    state = g_gameSnap.state; undoStack = g_gameSnap.undoStack;
    positionHistory = g_gameSnap.positionHistory; moveLog = g_gameSnap.moveLog; coordHistory = g_gameSnap.coordHistory;
    currentLegal = g_gameSnap.currentLegal;
    gameOver = g_gameSnap.gameOver; started = g_gameSnap.started; promoPending = g_gameSnap.promoPending;
    aiPending = g_gameSnap.aiPending; aiAfterAnim = g_gameSnap.aiAfterAnim;
    reviewing = g_gameSnap.reviewing; resignArmed = g_gameSnap.resignArmed; drawOfferPending = g_gameSnap.drawOfferPending;
    clocksOn = g_gameSnap.clocksOn; gameStatus = g_gameSnap.status; gameEnd = g_gameSnap.end; gameResult = g_gameSnap.gameResult; aiWait = g_gameSnap.aiWait;
    selectedFrom = g_gameSnap.selectedFrom; lastMoveFrom = g_gameSnap.lastMoveFrom; lastMoveTo = g_gameSnap.lastMoveTo;
    reviewPly = g_gameSnap.reviewPly; lastDrawDeclinePly = g_gameSnap.lastDrawDeclinePly; activeTc = g_gameSnap.activeTc;
    anim = g_gameSnap.anim; capFlight = g_gameSnap.capFlight;
    liveBackup = g_gameSnap.liveBackup;
    liveGameOverBackup = g_gameSnap.liveGameOverBackup; liveGameResultBackup = g_gameSnap.liveGameResultBackup; liveStatusBackup = g_gameSnap.liveStatusBackup; liveGameEndBackup = g_gameSnap.liveGameEndBackup;
    hintFrom = g_gameSnap.hintFrom; hintTo = g_gameSnap.hintTo; hintSan = g_gameSnap.hintSan;
    HintInvalidate(); // AFTER the snapshot's hint fields are restored - the restored overlay belongs to the snapshot's moment and must not reappear, and no worker result may land on the restored position
    glutPostRedisplay();
    return true;
}

// ----------------------------- review / step-through -----------------------------
int SquareFromName(const string& s, size_t off) {
    int c = s[off] - 'a';
    int r = 7 - (s[off + 1] - '1');
    return r * 8 + c;
}

void ShowPly(int ply) {
    state = undoStack[ply];
    if (ply == 0) { lastMoveFrom = lastMoveTo = -1; }
    else {
        const string& co = coordHistory[ply - 1];
        lastMoveFrom = SquareFromName(co, 0);
        lastMoveTo = SquareFromName(co, 2);
    }
    selectedFrom = -1;
    SetGameStatus(GS_REVIEWING); gameStatus.payload.ply = ply; gameStatus.payload.total = (int)moveLog.size();
    HintInvalidate(); // the board now shows a historical position - a hint for the live one must neither land nor linger
}

void EnterReview() {
    if (OnlineLocalMutationBlocked()) { SetGameStatus(GS_ONLINE_LOCKED); glutPostRedisplay(); return; } // review swaps the live board out (1B)
    if (reviewing || moveLog.empty() || promoPending || anim.active) return;
    liveBackup = state;
    liveGameOverBackup = gameOver;
    liveGameResultBackup = gameResult;
    liveStatusBackup = gameStatus;
    liveGameEndBackup = gameEnd;
    reviewing = true;
    hintFrom = hintTo = -1;
    hintSan.clear();
    reviewPly = (int)moveLog.size() - 1;
    ShowPly(reviewPly);
    glutPostRedisplay();
}

void ExitReview() {
    if (!reviewing) return;
    state = liveBackup;
    reviewing = false;
    reviewPly = -1;
    selectedFrom = -1;
    if (!coordHistory.empty()) {
        const string& co = coordHistory.back();
        lastMoveFrom = SquareFromName(co, 0);
        lastMoveTo = SquareFromName(co, 2);
    } else lastMoveFrom = lastMoveTo = -1;
    HintInvalidate(); // the live position is restored - hints computed against a reviewed position are stale
    EvaluateEnd();
    if (liveGameOverBackup) {
        gameOver = true;
        gameResult = liveGameResultBackup;
        gameStatus = liveStatusBackup;
        gameEnd = liveGameEndBackup; // the backup wins over EvaluateEnd's recomputation: resignation, agreement, flag fall and imported results are not derivable from the position (spec §0)
    }
}

void ReviewStep(int d) {
    if (!reviewing) { if (d < 0) EnterReview(); return; }
    int p = reviewPly + d;
    if (p >= (int)moveLog.size()) { ExitReview(); glutPostRedisplay(); return; }
    if (p < 0) p = 0;
    reviewPly = p;
    ShowPly(p);
    glutPostRedisplay();
}

// ----------------------------- resign & draw offers -----------------------------
void Resign() {
    // Resigning is a session operation in game; before the
    // game starts (hosting/connecting) there is nothing to
    // resign and the local board is session-owned (1B).
    if (OnlineSessionActive() && !OnlineActive()) return;
    if (gameOver || reviewing || promoPending || anim.active) return;
    if (aiEnabled && state.wt == aiPlaysWhite) return; // cannot resign on the AI's turn
    int now = glutGet(GLUT_ELAPSED_TIME);
    // Online, the resigner is the local colour on either turn
    // (1C): the arm and the record name that colour, not the
    // side to move.
    bool resignWhite = OnlineActive() ? gOnline.localIsWhite : state.wt;
    if (!resignArmed || resignArmWhite != resignWhite || now > resignArmUntilMs) {
        resignArmed = true;
        resignArmWhite = resignWhite;
        resignArmUntilMs = now + 4000;
        SetGameStatus(GS_RESIGN_ARM); gameStatus.payload.side = SideOfWt(resignWhite);
        glutPostRedisplay();
        return;
    }
    resignArmed = false;
    if (OnlineActive()) {
        // The manager records the result itself (local colour),
        // or refuses before anything changes (disconnected
        // joiner, 1C D7) - visibly, never silently.
        if (!OnlineLocalResign()) {
            SetGameStatus(GS_ONLINE_RECONNECT_FIRST);
            glutPostRedisplay();
            return;
        }
        PawnNoteGameResigned(gOnline.localIsWhite, (int)moveLog.size());
        return;
    }
    gameOver = true;
    gameResult = state.wt ? "0-1" : "1-0";
    aiPending = false;
    aiAfterAnim = false;
    HintInvalidate();
    SetGameStatus(GS_RESIGNED); gameStatus.payload.side = SideOfWt(state.wt); // the resigner
    gameEnd.kind = GameEndKind::Resignation; gameEnd.side = gameStatus.payload.side;
    PawnNoteGameResigned(state.wt, (int)moveLog.size()); // the recorder's resignation note (Stage 3): the resigning side and the game length, judged in pawn.cpp against the SNAPSHOT - this function's own refusal above reads the live mode, and the two can disagree after an A-toggle, by design
    Snd(2);
    glutPostRedisplay();
}

void OfferDraw() {
    if (OnlineSessionActive() && !OnlineActive()) return;
    if (gameOver || reviewing || promoPending || anim.active) return;
    if (OnlineActive()) {
        // online: a standing offer from the peer is accepted by
        // offering back; otherwise our offer goes on the wire.
        // Moving still declines, exactly as in local play (DoMove
        // clears the pending flag, the commit clears the peer's).
        if (drawOfferPending && drawOfferByWhite != gOnline.localIsWhite) {
            if (!OnlineLocalDrawAnswer(true)) {
                SetGameStatus(GS_ONLINE_RECONNECT_FIRST);
                glutPostRedisplay();
                return;
            }
            drawOfferPending = false;
            gameOver = true;
            gameResult = "1/2-1/2";
            HintInvalidate();
            SetGameStatus(GS_DRAW_AGREED);
            gameEnd.kind = GameEndKind::DrawAgreement;
            PawnNoteGameFinished();
            Snd(2);
        } else if (drawOfferPending) {
            SetGameStatus(GS_DRAW_OFFER_WAITING);
        } else {
            if (!OnlineLocalDrawOffer()) {
                SetGameStatus(GS_ONLINE_RECONNECT_FIRST);
                glutPostRedisplay();
                return;
            }
            drawOfferPending = true;
            drawOfferByWhite = gOnline.localIsWhite;
            SetGameStatus(GS_DRAW_OFFER_OPEN);
            gameStatus.payload.side = SideOfWt(!gOnline.localIsWhite);
        }
        glutPostRedisplay();
        return;
    }
    if (aiEnabled) {
        if (state.wt == aiPlaysWhite) return; // offers only on the human's turn
        if ((int)moveLog.size() == lastDrawDeclinePly) {
            SetGameStatus(GS_DRAW_DECLINED_ONCE);
            glutPostRedisplay();
            return;
        }
        int eval = EvalBoard(state);
        int aiEval = aiPlaysWhite ? eval : -eval;
        if (aiEval <= 50) {
            gameOver = true;
            gameResult = "1/2-1/2";
            HintInvalidate();
            SetGameStatus(GS_DRAW_AGREED_AI);
            gameEnd.kind = GameEndKind::DrawAgreementAI;
            PawnNoteGameFinished(); // the recorder's finish note (Stage 3), at the acceptance itself
            Snd(2);
        } else {
            lastDrawDeclinePly = (int)moveLog.size();
            SetGameStatus(GS_DRAW_DECLINED_AI);
        }
        glutPostRedisplay();
        return;
    }
    // two-player: the other side accepts with D on their turn
    if (drawOfferPending && drawOfferByWhite != state.wt) {
        drawOfferPending = false;
        gameOver = true;
        gameResult = "1/2-1/2";
        HintInvalidate();
        SetGameStatus(GS_DRAW_AGREED);
        gameEnd.kind = GameEndKind::DrawAgreement;
        PawnNoteGameFinished(); // the recorder's finish note (Stage 3), at the acceptance itself
        Snd(2);
    } else if (drawOfferPending) {
        SetGameStatus(GS_DRAW_OFFER_WAITING);
    } else {
        drawOfferPending = true;
        drawOfferByWhite = state.wt;
        SetGameStatus(GS_DRAW_OFFER_OPEN); gameStatus.payload.side = SideOfWt(!state.wt); // the responder: the side that did NOT offer
    }
    glutPostRedisplay();
}

void GameOverParts(string& title, string& sub) {
    // Step 2 (spec §3/§4): the derivation runs on (code, payload,
    // gameEnd) directly. The parser this replaces searched the
    // composed English text - find("White wins") for the winner,
    // find("from PGN") + the prefix strip for the ending, and a
    // substr(7) remainder for the draw reasons; each of those is
    // now a typed read, and the reason phrases are table entries.
    int lang = UiCommittedLang();
    auto titleFor = [&](Side winner) -> string { return UiStringIn(winner == Side::White ? UIS_GO_T1 : UIS_GO_T2, lang); };
    auto partsForEnd = [&](GameEndKind kind, Side side, string& t, string& s) {
        switch (kind) {
            case GameEndKind::Checkmate: t = titleFor(side); s = UiStringIn(UIS_GO_S1, lang); return;
            case GameEndKind::Stalemate: t = UiStringIn(UIS_GO_T3, lang); s = UiStringIn(UIS_GO_S2, lang); return;
            case GameEndKind::FlagFall: t = titleFor(side); s = UiStringIn(UIS_GO_S3, lang); return;
            case GameEndKind::Resignation: t = titleFor(side == Side::White ? Side::Black : Side::White); s = UiStringIn(UIS_GO_S4, lang); return;
            case GameEndKind::FiftyMove: t = UiStringIn(UIS_GO_T3, lang); s = UiStringIn(UIS_GO_S6, lang); return;
            case GameEndKind::InsufficientMaterial: t = UiStringIn(UIS_GO_T3, lang); s = UiStringIn(UIS_GO_S7, lang); return;
            case GameEndKind::Threefold: t = UiStringIn(UIS_GO_T3, lang); s = UiStringIn(UIS_GO_S8, lang); return;
            case GameEndKind::DrawAgreement: t = UiStringIn(UIS_GO_T3, lang); s = UiStringIn(UIS_GO_S_AGREED, lang); return;
            case GameEndKind::DrawAgreementAI: t = UiStringIn(UIS_GO_T3, lang); s = UiStringIn(UIS_GO_S_AGREED_AI, lang); return;
            default: t = UiStringIn(UIS_GO_T4, lang); s = GameStatusDisplayIn(gameStatus, gameEnd, lang); return;
        }
    };
    // Step 2 fix round: gameEnd is the panel's authority whenever
    // an end stands. The Step 2 build consulted it only inside the
    // GS_PGN_LOADED branch, so a later status overwrite (a music
    // error after checkmate, a PGN error after a loaded result)
    // dropped the panel to the fallback and showed the overwriting
    // status instead of the game's result - the exact dependence
    // the independent end state exists to break (spec §0). The
    // imported result reads gameEnd.imported, not the loaded
    // payload, for the same reason. The status switch below now
    // serves only the no-end-standing case (in play, the panel is
    // not drawn then; the fallback keeps its GO-S9 meaning for a
    // status standing alone).
    if (gameEnd.kind == GameEndKind::ImportedResult) {
        // ended by the file's result token; the position itself is not over
        title = gameEnd.imported == PgnLoadedEndingKind::Draw ? UiStringIn(UIS_GO_T3, lang)
                : titleFor(gameEnd.imported == PgnLoadedEndingKind::WhiteWins ? Side::White : Side::Black);
        sub = UiStringIn(UIS_GO_S5, lang);
        return;
    }
    if (gameEnd.kind != GameEndKind::NoEnd) { partsForEnd(gameEnd.kind, gameEnd.side, title, sub); return; } // the position's real reason (the §3 recursion, now general)
    switch (gameStatus.code) {
        case GS_CHECKMATE: title = titleFor(gameStatus.payload.side); sub = UiStringIn(UIS_GO_S1, lang); return;
        case GS_STALEMATE: title = UiStringIn(UIS_GO_T3, lang); sub = UiStringIn(UIS_GO_S2, lang); return;
        case GS_FLAG_FALL: title = titleFor(gameStatus.payload.side); sub = UiStringIn(UIS_GO_S3, lang); return;
        case GS_RESIGNED: title = titleFor(gameStatus.payload.side == Side::White ? Side::Black : Side::White); sub = UiStringIn(UIS_GO_S4, lang); return;
        case GS_DRAW_FIFTY: title = UiStringIn(UIS_GO_T3, lang); sub = UiStringIn(UIS_GO_S6, lang); return;
        case GS_DRAW_MATERIAL: title = UiStringIn(UIS_GO_T3, lang); sub = UiStringIn(UIS_GO_S7, lang); return;
        case GS_DRAW_THREEFOLD: title = UiStringIn(UIS_GO_T3, lang); sub = UiStringIn(UIS_GO_S8, lang); return;
        case GS_DRAW_AGREED: title = UiStringIn(UIS_GO_T3, lang); sub = UiStringIn(UIS_GO_S_AGREED, lang); return;
        case GS_DRAW_AGREED_AI: title = UiStringIn(UIS_GO_T3, lang); sub = UiStringIn(UIS_GO_S_AGREED_AI, lang); return;
        default: title = UiStringIn(UIS_GO_T4, lang); sub = GameStatusDisplayIn(gameStatus, gameEnd, lang); return; // GO-S9: the status's own display text
    }
}

// ----------------------------- evaluation -----------------------------
// Piece-square tables (from White's side, rank 8 first — matching our rows).
const int PST_PAWN[64] = {
    0,  0,  0,  0,  0,  0,  0,  0,
    50, 50, 50, 50, 50, 50, 50, 50,
    10, 10, 20, 30, 30, 20, 10, 10,
    5,  5, 10, 25, 25, 10,  5,  5,
    0,  0,  0, 20, 20,  0,  0,  0,
    5, -5,-10,  0,  0,-10, -5,  5,
    5, 10, 10,-20,-20, 10, 10,  5,
    0,  0,  0,  0,  0,  0,  0,  0
};
const int PST_KNIGHT[64] = {
    -50,-40,-30,-30,-30,-30,-40,-50,
    -40,-20,  0,  0,  0,  0,-20,-40,
    -30,  0, 10, 15, 15, 10,  0,-30,
    -30,  5, 15, 20, 20, 15,  5,-30,
    -30,  0, 15, 20, 20, 15,  0,-30,
    -30,  5, 10, 15, 15, 10,  5,-30,
    -40,-20,  0,  5,  5,  0,-20,-40,
    -50,-40,-30,-30,-30,-30,-40,-50
};
const int PST_BISHOP[64] = {
    -20,-10,-10,-10,-10,-10,-10,-20,
    -10,  0,  0,  0,  0,  0,  0,-10,
    -10,  0,  5, 10, 10,  5,  0,-10,
    -10,  5,  5, 10, 10,  5,  5,-10,
    -10,  0, 10, 10, 10, 10,  0,-10,
    -10, 10, 10, 10, 10, 10, 10,-10,
    -10,  5,  0,  0,  0,  0,  5,-10,
    -20,-10,-10,-10,-10,-10,-10,-20
};
const int PST_ROOK[64] = {
    0,  0,  0,  0,  0,  0,  0,  0,
    5, 10, 10, 10, 10, 10, 10,  5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    0,  0,  0,  5,  5,  0,  0,  0
};
const int PST_QUEEN[64] = {
    -20,-10,-10, -5, -5,-10,-10,-20,
    -10,  0,  0,  0,  0,  0,  0,-10,
    -10,  0,  5,  5,  5,  5,  0,-10,
    -5,  0,  5,  5,  5,  5,  0, -5,
    0,  0,  5,  5,  5,  5,  0, -5,
    -10,  5,  5,  5,  5,  5,  0,-10,
    -10,  0,  5,  0,  0,  0,  0,-10,
    -20,-10,-10, -5, -5,-10,-10,-20
};
const int PST_KING[64] = {
    -30,-40,-40,-50,-50,-40,-40,-30,
    -30,-40,-40,-50,-50,-40,-40,-30,
    -30,-40,-40,-50,-50,-40,-40,-30,
    -30,-40,-40,-50,-50,-40,-40,-30,
    -20,-30,-30,-40,-40,-30,-30,-20,
    -10,-20,-20,-20,-20,-20,-20,-10,
    20, 20,  0,  0,  0,  0, 20, 20,
    20, 30, 10,  0,  0, 10, 30, 20
};

const int* PSTFor(int t) {
    switch (t) {
        case PAWN: return PST_PAWN;
        case KNIGHT: return PST_KNIGHT;
        case BISHOP: return PST_BISHOP;
        case ROOK: return PST_ROOK;
        case QUEEN: return PST_QUEEN;
        default: return PST_KING;
    }
}

int EvalBoard(const GameState& s) {
    const int val[7] = {0, 100, 320, 330, 500, 900, 0};
    int score = 0;
    int bishopsW = 0, bishopsB = 0;
    for (int i = 0; i < 64; i++) {
        int p = s.b[i];
        if (p == 0) continue;
        int t = abs(p);
        int idx = (p > 0) ? i : (7 - i / 8) * 8 + (i % 8);
        int v = val[t] + PSTFor(t)[idx];
        if (t == BISHOP) { if (p > 0) bishopsW++; else bishopsB++; }
        score += (p > 0 ? v : -v);
    }
    if (bishopsW >= 2) score += 30;
    if (bishopsB >= 2) score -= 30;
    return score;
}

int EvalSide(const GameState& s) {
    int e = EvalBoard(s);
    return s.wt ? e : -e;
}

// ----------------------------- search -----------------------------
int MoveScore(const GameState& s, const Move& m) {
    const int val[7] = {0, 100, 320, 330, 500, 900, 0};
    int sc = 0;
    int victim = s.b[m.to];
    if (m.isEP) victim = (s.b[m.from] > 0) ? -PAWN : PAWN;
    if (victim != 0) sc = 10000 + val[abs(victim)] * 10 - val[abs(s.b[m.from])];
    if (m.promo != 0) sc += 9000 + val[m.promo];
    return sc;
}

void OrderMoves(const GameState& s, vector<Move>& mv) {
    size_t n = mv.size();
    if (n <= 1) return;
    vector<pair<int, Move>> scored;
    scored.reserve(n);
    for (size_t i = 0; i < n; i++) scored.push_back(make_pair(MoveScore(s, mv[i]), mv[i]));
    sort(scored.begin(), scored.end(), [](const pair<int, Move>& a, const pair<int, Move>& b) {
        return a.first > b.first;
    });
    for (size_t i = 0; i < n; i++) mv[i] = scored[i].second;
}

// think-time budget: iterative deepening under a hard deadline -
// the search unwinds when the budget is spent and the best move
// of the last COMPLETED depth is played.
long long searchDeadlineMs = 4000000000000LL;
std::atomic<bool> searchAborted{false};
std::atomic<bool> searchCancel{false}; // set only by shutdown, never reset by a search
long searchNodes = 0;
// hint cancellation context. hintEpoch is bumped by
// HintInvalidate() on the main thread whenever the position changes;
// tlHintEpoch is THREAD-LOCAL - the hint worker sets it to its
// expected epoch only while it searches, so SearchTick's staleness
// check can only ever fire inside a hint search. An AI search (whose
// thread never sets it) cannot observe hint cancellation, and
// HintInvalidate never touches the shared searchAborted flag.
static std::atomic<int> hintEpoch{0};
static thread_local int tlHintEpoch = -1;
void SearchTick() {
    if ((++searchNodes & 1023) == 0) {
        if (searchCancel || NowMs() > searchDeadlineMs) searchAborted = true;
        if (tlHintEpoch >= 0 && tlHintEpoch != hintEpoch.load()) searchAborted = true; // the active hint search is stale - abandon it
    }
}

// search termination and draw recognition:
// - g_searchPath holds the positions along the current search path
//   (seeded with the root position by RootIteration / ShowHint); a
//   node whose position already appears on the path scores 0 - a
//   position repeating inside the search path is a draw. Both
//   searches run under searchMutex, so the shared path is safe.
// - Quiescence is capped at QSEARCH_MAX_PLY plies from the root, so
//   a chain of quiet checks and evasions cannot run unbounded.
// - InsufficientMaterial (the game-level test) also ends a search
//   node: dead material is a draw, not a position to evaluate.
// - Quiescence also honours the fifty-move rule (Search's depth-0
//   nodes land here), scores stalemate as the draw it is, and tests
//   terminal positions before the ply cap.
static unsigned long long SearchKey(const GameState& s) {
    unsigned long long h = 1469598103934665603ULL; // FNV-1a
    for (int i = 0; i < 64; i++) { h ^= (unsigned long long)(s.b[i] + 16); h *= 1099511628211ULL; }
    h ^= s.wt ? 0x9e3779b9ULL : 0x0ULL; h *= 1099511628211ULL;
    h ^= (unsigned long long)(s.castling + 1); h *= 1099511628211ULL;
    h ^= (unsigned long long)(s.ep + 2); h *= 1099511628211ULL;
    return h;
}
static vector<unsigned long long> g_searchPath;
static bool SearchPathHas(unsigned long long key) {
    for (size_t i = 0; i < g_searchPath.size(); i++) if (g_searchPath[i] == key) return true;
    return false;
}
static const int QSEARCH_MAX_PLY = 48;
// one mate convention for both searches: -MATE_SCORE + ply, ply
// always the distance from the root. A mate found sooner scores
// worse for the mated side; delaying a forced mate scores better;
// the same mate found through either search at the same root
// distance scores identically.
static const int MATE_SCORE = 100000;

int Quiescence(GameState& s, int alpha, int beta, int ply) {
    if (searchAborted) return 0;
    SearchTick();
    unsigned long long key = SearchKey(s);
    if (SearchPathHas(key)) return 0;          // repetition on the path: draw
    if (InsufficientMaterial(s)) return 0;     // dead material: draw
    bool inChk = InCheck(s, s.wt);
    // the terminal block. In check the full legal list is needed
    // anyway (every evasion is searched below), so it comes from
    // LegalMoves. Outside check, pseudo-moves are generated ONCE:
    // tactical candidates (captures, en passant, every promotion -
    // quiet promotions included) are legality-tested individually
    // with the same copy + Apply + InCheck test LegalMoves uses,
    // and only when NO legal tactical move exists does a quiet
    // existence pass run, stopping at the first legal quiet move;
    // if none exists the position is stalemate. The whole block
    // precedes the fifty-move rule, the ply cap AND the stand-pat
    // cutoff (a stalemate whose static eval beats beta still
    // scores 0). Generating the full LegalMoves here and discarding
    // the quiet moves unsearched would waste most of the cost -
    // the legality filter was ~87% of this function's cost.
    vector<Move> mv;
    if (inChk) {
        mv = LegalMoves(s, s.wt);
        if (mv.empty()) return -MATE_SCORE + ply; // checkmate
    } else {
        vector<Move> pseudo;
        GenPseudo(s, s.wt, pseudo);
        for (size_t i = 0; i < pseudo.size(); i++) {
            const Move& m = pseudo[i];
            if (s.b[m.to] == 0 && !m.isEP && m.promo == 0) continue; // quiet - not searched here
            GameState copy = s;
            Apply(copy, m);
            if (!InCheck(copy, s.wt)) mv.push_back(m);
        }
        if (mv.empty()) {
            bool anyLegal = false;
            for (size_t i = 0; i < pseudo.size(); i++) {
                const Move& m = pseudo[i];
                if (s.b[m.to] != 0 || m.isEP || m.promo != 0) continue; // tactical - already tested above
                GameState copy = s;
                Apply(copy, m);
                if (!InCheck(copy, s.wt)) { anyLegal = true; break; }
            }
            if (!anyLegal) return 0;              // stalemate is a draw - the static eval is NOT returned here
        }
    }
    // the fifty-move draw is tested only after terminal positions -
    // a mating move that lands on the 100th half-move wins the game,
    // it does not draw it. Testing the clock first would score a
    // mated position with half >= 100 as 0 here while Search (and
    // EvaluateEnd) score the same position mate.
    if (s.half >= 100) return 0;               // the fifty-move rule - Search's depth-0 nodes land here
    // the ply cap settles only NON-terminal positions - a mate or
    // stalemate sitting exactly at the cap must still score as
    // itself, not as the static evaluation
    if (ply >= QSEARCH_MAX_PLY) return EvalSide(s); // hard ceiling for check/evasion chains
    int stand = EvalSide(s);
    if (!inChk) {
        if (stand >= beta) return beta;
        if (stand > alpha) alpha = stand;
    }
    g_searchPath.push_back(key);
    OrderMoves(s, mv);
    int best = alpha;
    for (size_t i = 0; i < mv.size(); i++) {
        const Move& m = mv[i]; // outside check, mv holds ONLY the legal tactical moves (filtered above); in check it holds every legal evasion
        GameState child = s;
        Apply(child, m);
        int sc = -Quiescence(child, -beta, -best, ply + 1);
        if (sc >= beta) { best = beta; break; }
        if (sc > best) best = sc;
    }
    g_searchPath.pop_back();
    return best;
}

int Search(GameState& s, int depth, int alpha, int beta, int ply) {
    if (searchAborted) return 0;
    SearchTick();
    if (depth == 0) return Quiescence(s, alpha, beta, ply);
    vector<Move> mv = LegalMoves(s, s.wt);
    if (mv.empty()) {
        if (InCheck(s, s.wt)) return -MATE_SCORE + ply; // the shared distance-from-root mate score
        return 0;
    }
    if (s.half >= 100) return 0;
    unsigned long long key = SearchKey(s);
    if (SearchPathHas(key)) return 0;          // repetition on the path is a draw
    if (InsufficientMaterial(s)) return 0;     // dead material is a draw
    g_searchPath.push_back(key);
    OrderMoves(s, mv);
    int best = -2000000;
    for (size_t i = 0; i < mv.size(); i++) {
        GameState child = s;
        Apply(child, mv[i]);
        int sc = -Search(child, depth - 1, -beta, -alpha, ply + 1);
        if (sc > best) best = sc;
        if (best > alpha) alpha = best;
        if (alpha >= beta) break;
    }
    g_searchPath.pop_back();
    return best;
}

// ----------------------------- opening book -----------------------------
const char* BOOK_LINES[] = {
    "e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 b5a4 g8f6 e1g1 f8e7 f1e1 b7b5 a4b3 e8g8",
    "e2e4 e7e5 g1f3 b8c6 f1c4 f8c5 c2c3 g8f6 d2d3 a7a6",
    "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6",
    "e2e4 e7e6 d2d4 d7d5 b1c3 g8f6 e4e5 f6d7",
    "e2e4 c7c6 d2d4 d7d5 b1c3 d5e4 c3e4 c8f5 e4g3 f5g6",
    "d2d4 d7d5 c2c4 e7e6 b1c3 g8f6 c4d5 e6d5 c1g5",
    "d2d4 g8f6 c2c4 e7e6 b1c3 f8b4 e2e3 e8g8",
    "e2e4 e7e5 f2f4 e5f4 g1f3 g7g5 f1c4"
};

bool TryBookMove(const GameState& pos, const string& hist, Move& out) {
    vector<string> nextMoves;
    int nLines = sizeof(BOOK_LINES) / sizeof(BOOK_LINES[0]);
    for (int li = 0; li < nLines; li++) {
        string line = BOOK_LINES[li];
        if (hist.empty()) {
            nextMoves.push_back(line.substr(0, 4));
        } else if (line.compare(0, hist.size(), hist) == 0 && line.size() > hist.size() + 1) {
            nextMoves.push_back(line.substr(hist.size() + 1, 4));
        }
    }
    if (nextMoves.empty()) return false;
    string pick = nextMoves[aiRng() % nextMoves.size()];
    int from = (pick[1] - '1' >= 0) ? (7 - (pick[1] - '1')) * 8 + (pick[0] - 'a') : -1;
    int to = (7 - (pick[3] - '1')) * 8 + (pick[2] - 'a');
    if (from < 0) return false;
    vector<Move> legal = LegalMoves(pos, pos.wt);
    for (size_t i = 0; i < legal.size(); i++) {
        if (legal[i].from == from && legal[i].to == to && legal[i].promo == 0) {
            out = legal[i];
            return true;
        }
    }
    return false;
}

// ----------------------------- AI & hint -----------------------------
bool RootIteration(const GameState& root, int depth, int tolerance, Move& out, int& outScore) {
    vector<Move> mv = LegalMoves(root, root.wt);
    if (mv.empty()) return false;
    OrderMoves(root, mv);
    g_searchPath.clear(); // seed the search path with the root position
    g_searchPath.push_back(SearchKey(root));
    int bestScore = -2000000;
    vector<pair<Move, int> > scored;
    for (size_t i = 0; i < mv.size(); i++) {
        GameState child = root;
        Apply(child, mv[i]);
        int sc = -Search(child, depth - 1, -2000000, 2000000, 1);
        if (searchAborted) return false; // partial iteration - discard it whole
        if (sc > bestScore) bestScore = sc;
        scored.push_back(make_pair(mv[i], sc));
    }
    // select from the FINAL qualifying set - an incremental list
    // would keep early candidates that a later, slightly better
    // score had pushed outside the tolerance band
    vector<Move> best;
    for (size_t i = 0; i < scored.size(); i++)
        if (scored[i].second >= bestScore - tolerance) best.push_back(scored[i].first);
    if (best.empty()) return false;
    outScore = bestScore;
    out = best[aiRng() % best.size()];
    return true;
}

// the AI's move is COMPUTED here, on a snapshot, with no game
// state touched and nothing applied - safe to run on a worker
// thread. The search control block is shared with ShowHint, so
// it runs under searchMutex; only one search exists at any moment.
// The flags below are observable search activity, so tests can
// ESTABLISH that a worker is searching under searchMutex instead
// of assuming it from timing. Set by the workers themselves for
// exactly the span they hold the mutex in a search.
static std::atomic<bool> aiSearching{false}, hintSearching{false};
struct SearchActivityGuard {
    std::atomic<bool>& flag;
    explicit SearchActivityGuard(std::atomic<bool>& f) : flag(f) { flag = true; }
    ~SearchActivityGuard() { flag = false; }
};
bool AISearching() { return aiSearching; }
bool HintSearching() { return hintSearching; }

// -------------------- test synchronization hooks --------------------
// Inert in the game: nothing outside engine_tests.cpp ever arms
// them, and the hold points return immediately when unarmed. They
// exist because the contention interleavings must be FORCED, not
// observed: a worker held at one of these latches provably holds
// searchMutex at a known point, and a hint worker that has
// signalled it is about to block provably cannot acquire the
// mutex while the AI is latched - so the test sequences are
// deterministic by construction.
struct SearchTestHook {
    std::mutex m;
    std::condition_variable cv;
    bool aiArm = false, aiHeld = false, aiRelease = false;
    bool hintArm = false, hintHeld = false, hintRelease = false;
    bool hintWaiting = false; // the hint worker is at (or blocked on) the searchMutex acquisition
};
static SearchTestHook g_testHook;
void TestHookArmAIHold() { std::lock_guard<std::mutex> lk(g_testHook.m); g_testHook.aiArm = true; g_testHook.aiRelease = false; }
void TestHookArmHintHold() { std::lock_guard<std::mutex> lk(g_testHook.m); g_testHook.hintArm = true; g_testHook.hintRelease = false; }
bool TestHookAIHeld() { std::lock_guard<std::mutex> lk(g_testHook.m); return g_testHook.aiHeld; }
bool TestHookHintHeld() { std::lock_guard<std::mutex> lk(g_testHook.m); return g_testHook.hintHeld; }
bool TestHookHintWaiting() { std::lock_guard<std::mutex> lk(g_testHook.m); return g_testHook.hintWaiting; }
void TestHookReleaseAI() { { std::lock_guard<std::mutex> lk(g_testHook.m); g_testHook.aiRelease = true; } g_testHook.cv.notify_all(); }
void TestHookReleaseHint() { { std::lock_guard<std::mutex> lk(g_testHook.m); g_testHook.hintRelease = true; } g_testHook.cv.notify_all(); }
void TestHookReleaseAll() {
    { std::lock_guard<std::mutex> lk(g_testHook.m); g_testHook.aiArm = false; g_testHook.hintArm = false; g_testHook.aiRelease = true; g_testHook.hintRelease = true; }
    g_testHook.cv.notify_all();
}
static void TestHookHoldAI() { // the AI worker's hold point - called with searchMutex held
    std::unique_lock<std::mutex> lk(g_testHook.m);
    if (!g_testHook.aiArm) return;
    g_testHook.aiHeld = true;
    g_testHook.cv.notify_all();
    g_testHook.cv.wait(lk, [] { return g_testHook.aiRelease; });
    g_testHook.aiHeld = false; g_testHook.aiArm = false; g_testHook.aiRelease = false;
}
static void TestHookHoldHint() { // the hint worker's hold point - called with searchMutex held
    std::unique_lock<std::mutex> lk(g_testHook.m);
    if (!g_testHook.hintArm) return;
    g_testHook.hintHeld = true;
    g_testHook.cv.notify_all();
    g_testHook.cv.wait(lk, [] { return g_testHook.hintRelease; });
    g_testHook.hintHeld = false; g_testHook.hintArm = false; g_testHook.hintRelease = false;
}

static bool ComputeAIMove(const GameState& pos, const string& hist, int level, Move& out, int& msOut) {
    std::lock_guard<std::mutex> searchLock(searchMutex);
    SearchActivityGuard activity(aiSearching); // held for the whole computation, every return path included
    TestHookHoldAI(); // the deterministic tests may latch the AI here, provably holding searchMutex
    long long t0 = NowMs(); // the budget clock starts AFTER the mutex is held - time spent queued behind a hint search is not thinking time
    searchAborted = false; // reset once, here - a shutdown arriving mid-search is never undone by an iteration
    Move bookMove;
    if (TryBookMove(pos, hist, bookMove)) { out = bookMove; msOut = (int)(NowMs() - t0); return true; }
    vector<Move> mv = LegalMoves(pos, pos.wt);
    if (mv.empty()) return false;
    if (level == 0 && mv.size() > 1 && aiRng() % 8 == 0) {
        out = mv[aiRng() % mv.size()];
        msOut = (int)(NowMs() - t0);
        return true;
    }
    int maxDepth = (level == 0) ? 2 : (level == 1) ? 3 : 4;
    int tolerance = (level == 0) ? 120 : 15;
    int budgetMs = (level == 0) ? 300 : (level == 1) ? 800 : 1500;
    searchNodes = 0;
    searchDeadlineMs = t0 + budgetMs;
    Move chosen = mv[0];
    bool have = false;
    for (int d = 1; d <= maxDepth; d++) {
        Move cand; int candScore = 0;
        if (RootIteration(pos, d, tolerance, cand, candScore)) {
            chosen = cand;
            have = true;
            if (candScore > MATE_SCORE - 10000) break; // forced mate - stop thinking
        }
        if (searchAborted) break;
    }
    searchDeadlineMs = 4000000000000LL;
    if (!have) { OrderMoves(pos, mv); chosen = mv[0]; }
    out = chosen;
    msOut = (int)(NowMs() - t0);
    return true;
}

// -------------------- AI worker thread --------------------
// The worker searches a snapshot of the position; the main thread keeps
// rendering and ticking clocks, then applies the finished move itself
// (all GLUT/GL and game-state writes stay on the main thread). Every
// change to the game bumps aiEpoch, so a result computed for a position
// that no longer exists is dropped, never played.
static std::thread aiThread;
static std::atomic<bool> aiBusy{false}, aiDone{false};
static Move aiFoundMove;
static int aiFoundMs = 0, aiFoundEpoch = -1;
static int aiEpoch = 0;
static bool aiHeld = false;
static Move aiHeldMove;
static int aiHeldMs = 0;

void AIInvalidate() { aiEpoch++; aiHeld = false; HintInvalidate(); } // every AI-invalidating change also invalidates hints - the one central mechanism, plus the direct calls on the paths AIInvalidate does not cover

static string CoordHistoryText() {
    string hist;
    for (size_t i = 0; i < coordHistory.size(); i++) {
        if (i) hist += ' ';
        hist += coordHistory[i];
    }
    return hist;
}

void AIThinkStart() {
    if (aiBusy) return;
    if (aiThread.joinable()) aiThread.join();
    GameState pos = state;
    string hist = CoordHistoryText();
    int level = aiLevel, epoch = aiEpoch;
    aiDone = false;
    aiBusy = true;
    try {
        aiThread = std::thread([pos, hist, level, epoch]() {
            Move m; int ms = 0;
            if (ComputeAIMove(pos, hist, level, m, ms)) {
                aiFoundMove = m; aiFoundMs = ms; aiFoundEpoch = epoch;
            } else aiFoundEpoch = -1;
            aiDone = true;
        });
    } catch (...) {
        // the platform refused a thread: think on the spot rather than never
        Move m; int ms = 0;
        if (ComputeAIMove(pos, hist, level, m, ms) && epoch == aiEpoch) {
            aiHeldMove = m; aiHeldMs = ms; aiHeld = true;
        }
        aiBusy = false;
    }
}

bool AIThinkBusy() { return aiBusy; }

void AIThinkService() {
    if (!aiBusy || !aiDone) return;
    aiThread.join();
    aiBusy = false;
    if (aiFoundEpoch == aiEpoch) { aiHeldMove = aiFoundMove; aiHeldMs = aiFoundMs; aiHeld = true; }
}

bool AIPendingMove(Move& out, int& msOut) {
    if (!aiHeld) return false;
    out = aiHeldMove; msOut = aiHeldMs;
    return true;
}

void AIPendingConsume() { aiHeld = false; }

// -------------------- hint worker --------------------
// The hint search runs on its own worker thread, mirroring the
// AI worker pattern: ShowHint() snapshots the position on the
// main thread, the worker searches under searchMutex, and
// HintService() - called from the frame tick beside
// AIThinkService - applies the result on the main thread. All
// hint display state is written only there; the worker calls no
// GLUT functions. Staleness is the dedicated atomic hintEpoch:
// any position change bumps it via HintInvalidate(), an active
// hint search notices through its thread-local tick context and
// abandons, a queued one re-checks after acquiring the mutex and
// exits without searching, and the service drops a result whose
// epoch no longer matches.
static std::thread hintThread;
static std::atomic<bool> hintBusy{false}, hintDone{false};
static int hintWorkerEpoch = -1;
static int hintFoundFrom = -1, hintFoundTo = -1;
static string hintFoundSan;

void HintInvalidate() {
    hintEpoch++; // atomic - the main thread increments while the worker reads
    hintFrom = hintTo = -1; // a hint already on screen belongs to the old position too
    hintSan.clear();
    hintUntilMs = 0;
}

static void HintSearchRun(const GameState& pos, int epoch) {
    // searchMutex is HELD by the caller for the whole search. The
    // 600 ms budget starts here - after the mutex.
    SearchActivityGuard activity(hintSearching); // observable for the deterministic contention tests
    tlHintEpoch = epoch;
    searchAborted = false;
    searchNodes = 0;
    searchDeadlineMs = NowMs() + 600;
    TestHookHoldHint(); // the deterministic tests may latch the hint here - after its deadline is set, before any root move is searched
    g_searchPath.clear(); // seed the search path with the root position
    g_searchPath.push_back(SearchKey(pos));
    vector<Move> mv = LegalMoves(pos, pos.wt);
    if (!mv.empty()) {
        OrderMoves(pos, mv);
        int bestScore = -2000000;
        Move best = mv[0];
        bool haveBest = false; // a root move counts only when its search COMPLETED - if the deadline expires during the first one, there is no hint, never the unevaluated first move in the ordering
        for (size_t i = 0; i < mv.size(); i++) {
            GameState child = pos;
            Apply(child, mv[i]);
            int sc = -Search(child, 2, -2000000, 2000000, 1);
            if (searchAborted) break; // deadline (the normal completion), staleness, or shutdown - the service arbitrates which results may land
            if (!haveBest || sc > bestScore) { bestScore = sc; best = mv[i]; haveBest = true; }
        }
        if (haveBest) {
            hintFoundFrom = best.from;
            hintFoundTo = best.to;
            hintFoundSan = Notation(pos, best, mv); // the SAN only - the "Hint: " prefix is display text, composed through the table at draw time (spec §1G)
        }
    }
    searchDeadlineMs = 4000000000000LL;
    tlHintEpoch = -1;
}

static void HintThreadMain(GameState pos, int epoch) {
    { std::lock_guard<std::mutex> lk(g_testHook.m); g_testHook.hintWaiting = true; g_testHook.cv.notify_all(); } // the deterministic tests observe the queueing here - while the AI is latched this worker cannot proceed past the next line's lock
    {
        std::lock_guard<std::mutex> searchLock(searchMutex); // blocks HERE, on the worker - never on the GLUT thread
        { std::lock_guard<std::mutex> lk(g_testHook.m); g_testHook.hintWaiting = false; }
        // Re-check shutdown and staleness AFTER acquiring the mutex,
        // BEFORE touching any shared search state: a stale queued
        // request simply exits.
        if (!searchCancel && epoch == hintEpoch.load()) HintSearchRun(pos, epoch);
    }
    hintDone = true;
}

void ShowHint() {
    if (gameOver || reviewing || anim.active || promoPending) return;
    if (aiEnabled && state.wt == aiPlaysWhite) return;
    if (hintBusy) return; // at most one hint worker - a press while one computes is ignored
    vector<Move> mv = LegalMoves(state, state.wt);
    if (mv.empty()) return;
    if (hintThread.joinable()) hintThread.join(); // reap a finished worker the service has not collected yet - it is done, so this does not block
    GameState pos = state;
    int epoch = hintEpoch.load();
    hintWorkerEpoch = epoch;
    hintFoundFrom = -1; hintFoundTo = -1; hintFoundSan.clear();
    hintDone = false;
    hintBusy = true;
    try {
        hintThread = std::thread(HintThreadMain, pos, epoch);
    } catch (...) {
        hintBusy = false; // NO synchronous fallback - the hint is simply unavailable; the freeze never returns to the GLUT thread
    }
}

void HintService() {
    if (!hintBusy || !hintDone) return; // consumes only completed results - never joins an unfinished worker
    hintThread.join();
    hintBusy = false;
    if (hintWorkerEpoch != hintEpoch.load()) return; // the position changed while it thought - the result is stale
    if (gameOver) return; // the game may have ENDED while the worker searched (resign, agreed draw) - that changes no position, so the epoch cannot catch it; a hint never lands on a finished game
    if (hintFoundFrom < 0) return;
    hintFrom = hintFoundFrom;
    hintTo = hintFoundTo;
    hintSan = hintFoundSan;
    hintUntilMs = glutGet(GLUT_ELAPSED_TIME) + 4000;
    PawnNoteHintDisplayed(); // the Guider's tutorial seam: a hint actually landed - the H keypress (ShowHint) can return early or still be thinking, and never reaches this point
    glutPostRedisplay();
}

void AIThinkShutdown() {
    TestHookReleaseAll(); // a latched test worker is released before any join, so shutdown can never hang on a hook
    searchCancel = true; // dedicated flag: nothing in the search ever clears it
    searchAborted = true;
    if (aiThread.joinable()) aiThread.join();
    aiBusy = false;
    if (hintThread.joinable()) hintThread.join(); // shutdown cancels BOTH workers before joining them - the hint's tick sees searchCancel and unwinds, and a queued hint skips its search entirely
    hintBusy = false;
}

