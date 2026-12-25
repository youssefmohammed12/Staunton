// Staunton online - protocol test suite (Phase A).
// This file covers the crypto foundation against published vectors;
// the protocol state machine and adversarial cases join it as the
// proto layer lands. Standalone runner: online-work/run_online_tests.sh
#ifdef _WIN32
// WSAPoll declaration floor (see online_net.h), set before
// any header can pull in winsock2.h at a lower floor.
#if !defined(_WIN32_WINNT) || _WIN32_WINNT < 0x0600
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#endif
#include "../online_crypto.h"
#include "../online_proto.h"
#include "../online_engine.h"
#include "../online_game.h"
#include "../Staunton.h"
#include "../online_net.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <chrono>
#include <utility>
#include <vector>
#ifndef _WIN32
#include <poll.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <unistd.h>
#include <fcntl.h>
#endif
#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#endif

// ---- inert doubles for engine.cpp's cross-module dependencies,
// the same set tests/engine_tests.cpp uses (the real versions live
// in main.cpp / pawn.cpp / ui_text.cpp and are covered by their own
// suites; this suite asserts protocol and engine-gluestate only).
Settings settings;
void Snd(int) {}
void PawnNoteMove(int, bool, bool) {}
// Press-me cue seam (pawn.cpp): counted, not inert (25 Dec
// hunt). The pawn suite proves the real function retires the
// cue; this counter proves the online entry transitions in
// online_game.cpp actually invoke it - host start and joiner
// START-received each exactly once per entry.
static int g_pawnGameEnteredCalls = 0;
void PawnNoteGameEntered() { g_pawnGameEnteredCalls++; }
void PawnNoteHintDisplayed() {}
void PawnNoteGameFinished() {}
void PawnNoteGameResigned(bool, int) {}
void PawnNoteQueenCapture(int, int) {}
void PawnRecorderImportBegin() {}
void PawnRecorderImportEnd(bool) {}
#ifndef _WIN32
// On Linux these two doubles satisfy engine.cpp's GLUT calls
// windowlessly. On Windows freeglut.lib exports the real symbols
// and a second definition fails the link, so the real ones are
// used there (the paths this suite exercises never call them).
void glutPostRedisplay() {}
static int g_testElapsedMs = 0;
int glutGet(int) { return g_testElapsedMs; }
#endif
const char* UiStringIn(UiStrId, int) { return ""; }
// Flippable so the settings-mid-online fixture can switch the
// committed language under a live session (audit 2026-12-22).
static int g_testLang = 0;
int UiCommittedLang() { return g_testLang; }
string GameStatusDisplayIn(const GameStatus&, const GameEndState&, int) { return ""; }

static int g_checks = 0, g_failed = 0;

static std::vector<uint8_t> Hex(const char* s) {
    std::vector<uint8_t> v;
    auto nib = [](char ch) -> uint8_t {
        if (ch >= '0' && ch <= '9') return uint8_t(ch - '0');
        if (ch >= 'a' && ch <= 'f') return uint8_t(ch - 'a' + 10);
        return uint8_t(ch - 'A' + 10);
    };
    for (size_t i = 0; s[2 * i] && s[2 * i + 1]; i++)
        v.push_back(uint8_t((nib(s[2 * i]) << 4) | nib(s[2 * i + 1])));
    return v;
}

static void CheckHash(const char* name, const uint8_t* got, const char* wantHex) {
    g_checks++;
    std::vector<uint8_t> want = Hex(wantHex);
    if (want.size() != 32 || memcmp(got, want.data(), 32) != 0) {
        g_failed++;
        printf("FAIL %s\n  got  ", name);
        for (int i = 0; i < 32; i++) printf("%02x", got[i]);
        printf("\n  want %s\n", wantHex);
    }
}

static void CheckTrue(const char* name, bool cond) {
    g_checks++;
    if (!cond) { g_failed++; printf("FAIL %s\n", name); }
}

// Raw message bodies for the non-compliant-peer tests (sent via
// SendRawForTest, bypassing the send-side guards).
static void RawPut32(std::vector<uint8_t>& v, uint32_t x) {
    v.push_back(uint8_t(x >> 24)); v.push_back(uint8_t(x >> 16));
    v.push_back(uint8_t(x >> 8)); v.push_back(uint8_t(x));
}
static std::vector<uint8_t> RawCommitBody(int from, int to, int promo,
                                          uint32_t ply, const uint8_t* id,
                                          uint32_t wc, uint32_t bc) {
    std::vector<uint8_t> b;
    b.push_back(uint8_t(from)); b.push_back(uint8_t(to)); b.push_back(uint8_t(promo));
    RawPut32(b, ply);
    b.insert(b.end(), id, id + 32);
    RawPut32(b, wc); RawPut32(b, bc);
    return b;
}
static std::vector<uint8_t> RawProposeBody(int from, int to, int promo,
                                           uint32_t ply, const uint8_t* id) {
    std::vector<uint8_t> b;
    b.push_back(uint8_t(from)); b.push_back(uint8_t(to)); b.push_back(uint8_t(promo));
    RawPut32(b, ply);
    b.insert(b.end(), id, id + 32);
    return b;
}

// ---------------- protocol-core test scaffolding ----------------
static uint64_t g_rngState = 0x9E3779B97F4A7C15ull;
static bool TestRng(uint8_t* dst, size_t len) {
    for (size_t i = 0; i < len; i++) {
        g_rngState ^= g_rngState << 13;
        g_rngState ^= g_rngState >> 7;
        g_rngState ^= g_rngState << 17;
        dst[i] = uint8_t(g_rngState >> 32);
    }
    return true;
}

static bool TestRngFail(uint8_t*, size_t) { return false; }

static bool HasKind(const std::vector<OnlineEvent>& evs, OnlineEventKind k) {
    for (auto& e : evs) if (e.kind == k) return true;
    return false;
}
static const OnlineEvent* FindKind(const std::vector<OnlineEvent>& evs, OnlineEventKind k) {
    for (auto& e : evs) if (e.kind == k) return &e;
    return nullptr;
}

// Shuttle outboxes between two sessions until both are empty.
static void Pump(OnlineSession& a, OnlineSession& b, uint64_t& nowMs) {
    for (int round = 0; round < 20; round++) {
        bool moved = false;
        std::vector<uint8_t> ab = a.TakeOutbox();
        if (!ab.empty()) { b.Feed(ab, nowMs); moved = true; }
        std::vector<uint8_t> ba = b.TakeOutbox();
        if (!ba.empty()) { a.Feed(ba, nowMs); moved = true; }
        nowMs += 50;
        if (!moved) break;
    }
}

struct Pair {
    OnlineSession host, joiner;
    uint8_t secret[32], sid[16];
    uint64_t now = 1000;
    Pair(const uint8_t* sec, const char* joinerName)
        : host(true, sec, DummySid(sec), TestRng, "Host"),
          joiner(false, sec, DummySid(sec), TestRng, joinerName) {
        memcpy(secret, sec, 32);
        memcpy(sid, DummySid(sec), 16);
    }
    static const uint8_t* DummySid(const uint8_t* sec) {
        static uint8_t s[16];
        for (int i = 0; i < 16; i++) s[i] = uint8_t(sec[i] ^ 0x5A);
        return s;
    }
    void Handshake() {
        host.BeginHost();
        joiner.BeginJoin();
        Pump(host, joiner, now);
        host.DrainEvents(); joiner.DrainEvents();
    }
};

static void ProtoTests() {
    uint8_t secret[32];
    for (int i = 0; i < 32; i++) secret[i] = uint8_t(0xA0 + i);

    // --- name validation ---
    CheckTrue("name simple", OnlineValidateName("Youssef"));
    CheckTrue("name arabic", OnlineValidateName("\xd9\x8a\xd9\x88\xd8\xb3\xd9\x81"));  // يوسف
    CheckTrue("name 24 chars", OnlineValidateName(std::string(24, 'x')));
    CheckTrue("name 25 chars rejected", !OnlineValidateName(std::string(25, 'x')));
    CheckTrue("name empty rejected", !OnlineValidateName(""));
    CheckTrue("name newline rejected", !OnlineValidateName("a\nb"));
    CheckTrue("name bidi override rejected",
              !OnlineValidateName("a\xe2\x80\xae" "b"));  // U+202E inside
    CheckTrue("name bad utf8 rejected", !OnlineValidateName("a\xff" "b"));

    // --- position identifier sensitivity ---
    {
        int board[64] = {};
        board[60] = 6; board[4] = -6;  // kings
        uint8_t base[32], v[32];
        OnlinePositionId(board, true, 15, -1, 0, 0, base);
        OnlinePositionId(board, false, 15, -1, 0, 0, v);
        CheckTrue("posid side matters", memcmp(base, v, 32) != 0);
        OnlinePositionId(board, true, 14, -1, 0, 0, v);
        CheckTrue("posid castling matters", memcmp(base, v, 32) != 0);
        OnlinePositionId(board, true, 15, 20, 0, 0, v);
        CheckTrue("posid en-passant matters", memcmp(base, v, 32) != 0);
        OnlinePositionId(board, true, 15, -1, 0, 2, v);
        CheckTrue("posid ply matters", memcmp(base, v, 32) != 0);
        OnlinePositionId(board, true, 15, -1, 0, 0, v);
        CheckTrue("posid deterministic", memcmp(base, v, 32) == 0);
    }

    // --- handshake: happy path ---
    {
        Pair p(secret, "Youssef");
        p.host.BeginHost();
        p.joiner.BeginJoin();
        Pump(p.host, p.joiner, p.now);
        auto hev = p.host.DrainEvents();
        auto jev = p.joiner.DrainEvents();
        CheckTrue("hs host authenticated", HasKind(hev, OnlineEventKind::Authenticated));
        CheckTrue("hs joiner authenticated", HasKind(jev, OnlineEventKind::Authenticated));
        const OnlineEvent* a = FindKind(hev, OnlineEventKind::Authenticated);
        CheckTrue("hs joiner name arrived", a && a->peerName == "Youssef");
        CheckTrue("hs fresh-join ply marker", a && a->peerLastPly == 0xFFFFFFFFu);
    }

    // --- handshake: wrong secret ---
    {
        uint8_t wrong[32]; memcpy(wrong, secret, 32); wrong[0] ^= 1;
        OnlineSession host(true, secret, Pair::DummySid(secret), TestRng, "Host");
        OnlineSession joiner(false, wrong, Pair::DummySid(secret), TestRng, "Mallory");
        uint64_t now = 1000;
        host.BeginHost(); joiner.BeginJoin();
        Pump(host, joiner, now);
        auto hev = host.DrainEvents();
        CheckTrue("wrong secret: host AuthFailed", HasKind(hev, OnlineEventKind::AuthFailed));
        CheckTrue("wrong secret: host not authenticated", !host.IsAuthenticated());
        CheckTrue("wrong secret: joiner not authenticated", !joiner.IsAuthenticated());
    }

    // --- handshake: replayed proof from a previous connection ---
    {
        // connection 1: capture the joiner's proof frame
        OnlineSession h1(true, secret, Pair::DummySid(secret), TestRng, "Host");
        OnlineSession j1(false, secret, Pair::DummySid(secret), TestRng, "Youssef");
        uint64_t now = 1000;
        h1.BeginHost(); j1.BeginJoin();
        std::vector<uint8_t> challenge = h1.TakeOutbox();
        j1.Feed(challenge, now);
        std::vector<uint8_t> proofFrame = j1.TakeOutbox();
        // connection 2: fresh host session (fresh host nonce); replay
        OnlineSession h2(true, secret, Pair::DummySid(secret), TestRng, "Host");
        h2.BeginHost();
        h2.TakeOutbox();  // discard the new challenge
        h2.Feed(proofFrame, now);
        auto hev = h2.DrainEvents();
        CheckTrue("replayed proof rejected", HasKind(hev, OnlineEventKind::AuthFailed));
        CheckTrue("replayed proof: not authenticated", !h2.IsAuthenticated());
    }

    // --- pause-clocks rule on the wire (22 Dec 2026) ---
    {
        int board[64] = {}; board[60] = 6; board[4] = -6;
        uint8_t id0[32];
        OnlinePositionId(board, true, 15, -1, 0, 0, id0);
        // Rule Off: joiner receives pauseClocksInMenus=false, tc intact.
        Pair p(secret, "Youssef");
        p.Handshake();
        p.host.SetAuthoritativeState(0, id0);
        p.host.SendStart(false, 2, id0, 900000, 900000, false);
        Pump(p.host, p.joiner, p.now);
        auto jev = p.joiner.DrainEvents();
        const OnlineEvent* sr = FindKind(jev, OnlineEventKind::StartReceived);
        CheckTrue("pauseclocks wire: Off received", sr && !sr->pauseClocksInMenus);
        CheckTrue("pauseclocks wire: tc survives flag bit", sr && sr->tcIndex == 2);
        // Rule On (default arg): byte-identical to pre-option START.
        Pair q(secret, "Youssef");
        q.Handshake();
        q.host.SetAuthoritativeState(0, id0);
        q.host.SendStart(true, 3, id0, 1800000, 1800000);
        Pump(q.host, q.joiner, q.now);
        jev = q.joiner.DrainEvents();
        sr = FindKind(jev, OnlineEventKind::StartReceived);
        CheckTrue("pauseclocks wire: default On received",
                  sr && sr->pauseClocksInMenus && sr->tcIndex == 3);
        // Reserved bits in the tc byte fail closed (violation, no start).
        Pair r(secret, "Youssef");
        r.Handshake();
        std::vector<uint8_t> body;
        body.push_back(0); body.push_back(0x09); // tc 1 + reserved bit
        body.insert(body.end(), id0, id0 + 32);
        for (int i = 0; i < 8; i++) body.push_back(0);
        r.host.SendRawForTest(OM_START, body);
        Pump(r.host, r.joiner, r.now);
        jev = r.joiner.DrainEvents();
        CheckTrue("pauseclocks wire: reserved bit is a violation, no start",
                  HasKind(jev, OnlineEventKind::Violation) &&
                  !HasKind(jev, OnlineEventKind::StartReceived));
        // SendStart refuses an out-of-range tc at its own
        // boundary: nothing is queued, the session is not
        // marked started, and a later valid START still works
        // (no silent masking of tcIndex=4 into TC 0).
        Pair s(secret, "Youssef");
        s.Handshake();
        s.host.DrainEvents(); s.joiner.DrainEvents();
        s.host.SetAuthoritativeState(0, id0);
        s.host.SendStart(true, 4, id0, 600000, 600000);
        CheckTrue("pauseclocks wire: invalid tc queues nothing",
                  s.host.OutboxEmpty());
        s.host.SendStart(true, -1, id0, 600000, 600000);
        CheckTrue("pauseclocks wire: negative tc queues nothing",
                  s.host.OutboxEmpty());
        s.host.SendStart(true, 1, id0, 600000, 600000);
        Pump(s.host, s.joiner, s.now);
        jev = s.joiner.DrainEvents();
        sr = FindKind(jev, OnlineEventKind::StartReceived);
        CheckTrue("pauseclocks wire: valid START after refused ones",
                  sr && sr->tcIndex == 1);
    }

    // --- menu-state sync (OM_MENU_STATE, delta 1) ---
    {
        int board[64] = {}; board[60] = 6; board[4] = -6;
        uint8_t id0[32];
        OnlinePositionId(board, true, 15, -1, 0, 0, id0);
        Pair p(secret, "Youssef");
        p.Handshake();
        // Pre-START: sender gate refuses, nothing queued.
        CheckTrue("menustate: pre-start send refused",
                  !p.joiner.SendMenuState(true) && p.joiner.OutboxEmpty());
        p.host.SetAuthoritativeState(0, id0);
        p.host.SendStart(true, 1, id0, 600000, 600000);
        Pump(p.host, p.joiner, p.now);
        p.joiner.DrainEvents(); p.host.DrainEvents();
        p.joiner.SendStartAck(0, id0);
        Pump(p.host, p.joiner, p.now);
        p.host.DrainEvents();
        // Joiner enters Settings: host receives in-menu.
        CheckTrue("menustate: joiner send accepted", p.joiner.SendMenuState(true));
        Pump(p.host, p.joiner, p.now);
        auto hev = p.host.DrainEvents();
        const OnlineEvent* ms = FindKind(hev, OnlineEventKind::MenuStateReceived);
        CheckTrue("menustate: host sees joiner in menu", ms && ms->peerInMenu);
        // Joiner exits: host receives clear.
        p.joiner.SendMenuState(false);
        Pump(p.host, p.joiner, p.now);
        hev = p.host.DrainEvents();
        ms = FindKind(hev, OnlineEventKind::MenuStateReceived);
        CheckTrue("menustate: host sees joiner exit", ms && !ms->peerInMenu);
        // Host enters Pause: joiner receives in-menu.
        p.host.SendMenuState(true);
        Pump(p.host, p.joiner, p.now);
        auto jev = p.joiner.DrainEvents();
        ms = FindKind(jev, OnlineEventKind::MenuStateReceived);
        CheckTrue("menustate: joiner sees host in menu", ms && ms->peerInMenu);
        p.host.SendMenuState(false);
        Pump(p.host, p.joiner, p.now);
        p.joiner.DrainEvents();
        // Malformed bodies are violations, session stays usable.
        p.joiner.SendRawForTest(OM_MENU_STATE, std::vector<uint8_t>{2});
        Pump(p.host, p.joiner, p.now);
        hev = p.host.DrainEvents();
        CheckTrue("menustate: body 2 is a violation",
                  HasKind(hev, OnlineEventKind::Violation) &&
                  !HasKind(hev, OnlineEventKind::MenuStateReceived));
        p.joiner.SendRawForTest(OM_MENU_STATE, std::vector<uint8_t>{1, 0});
        Pump(p.host, p.joiner, p.now);
        hev = p.host.DrainEvents();
        CheckTrue("menustate: two-byte body is a violation",
                  HasKind(hev, OnlineEventKind::Violation));
        p.joiner.SendMenuState(true);
        Pump(p.host, p.joiner, p.now);
        hev = p.host.DrainEvents();
        ms = FindKind(hev, OnlineEventKind::MenuStateReceived);
        CheckTrue("menustate: session usable after violations",
                  ms && ms->peerInMenu && !p.host.IsClosed());
        // Unknown message type (what an older peer does with
        // OM_MENU_STATE): Violation event only, session stays
        // up and later messages still flow - the compat
        // fail-safe the design relies on.
        p.host.SendRawForTest(0x7F, std::vector<uint8_t>{1});
        Pump(p.host, p.joiner, p.now);
        jev = p.joiner.DrainEvents();
        CheckTrue("menustate: unknown type is violation-only, session alive",
                  HasKind(jev, OnlineEventKind::Violation) &&
                  !p.joiner.IsClosed());
        p.host.SendMenuState(true);
        Pump(p.host, p.joiner, p.now);
        jev = p.joiner.DrainEvents();
        ms = FindKind(jev, OnlineEventKind::MenuStateReceived);
        CheckTrue("menustate: messages flow after unknown type",
                  ms && ms->peerInMenu);
    }

    // --- full game flow: start, propose, commit, stale propose ---
    {
        Pair p(secret, "Youssef");
        p.Handshake();
        int board[64] = {}; board[60] = 6; board[4] = -6;
        uint8_t id0[32], id1[32];
        OnlinePositionId(board, true, 15, -1, 0, 0, id0);
        p.host.SetAuthoritativeState(0, id0);
        p.host.SendStart(true, 1, id0, 600000, 600000);
        Pump(p.host, p.joiner, p.now);
        auto jev = p.joiner.DrainEvents();
        CheckTrue("start received", HasKind(jev, OnlineEventKind::StartReceived));
        p.joiner.SetAuthoritativeState(0, id0);
        p.joiner.SendStartAck(0, id0);
        Pump(p.host, p.joiner, p.now);
        auto hev = p.host.DrainEvents();
        CheckTrue("start acked", HasKind(hev, OnlineEventKind::StartAcked));
        // joiner proposes e2e4 (52 -> 36)
        p.joiner.SendPropose(52, 36, 0, 0, id0);
        Pump(p.host, p.joiner, p.now);
        hev = p.host.DrainEvents();
        const OnlineEvent* pr = FindKind(hev, OnlineEventKind::ProposeReceived);
        CheckTrue("propose received", pr && pr->from == 52 && pr->to == 36);
        board[36] = board[52]; board[52] = 0;
        OnlinePositionId(board, false, 15, -1, 0, 1, id1);
        p.host.SendCommit(52, 36, 0, 1, id1, 599000, 600000);
        p.host.SetAuthoritativeState(1, id1);
        Pump(p.host, p.joiner, p.now);
        jev = p.joiner.DrainEvents();
        const OnlineEvent* mc = FindKind(jev, OnlineEventKind::MoveCommitted);
        CheckTrue("commit received", mc && mc->ply == 1 && memcmp(mc->positionId, id1, 32) == 0);
        // stale propose (old ply/id) -> MOVE_REJECT with authoritative state
        p.joiner.SendPropose(50, 34, 0, 0, id0);
        Pump(p.host, p.joiner, p.now);
        jev = p.joiner.DrainEvents();
        const OnlineEvent* mr = FindKind(jev, OnlineEventKind::MoveRejected);
        CheckTrue("stale propose rejected", mr && mr->ply == 1 &&
                  mr->rejectReason == OR_STATE_MISMATCH &&
                  memcmp(mr->positionId, id1, 32) == 0);
        // a second consecutive commit must also land: the first
        // commit advances the joiner's authoritative registration
        // (regression: the two-process match test found the ply
        // gate rejecting every commit after the first)
        {
            int board2[64];
            memcpy(board2, board, sizeof board2);
            board2[27] = board2[11]; board2[11] = 0;
            uint8_t id2[32];
            OnlinePositionId(board2, true, 15, -1, 0, 2, id2);
            p.host.SendCommit(11, 27, 0, 2, id2, 599000, 599000);
            p.host.SetAuthoritativeState(2, id2);
            Pump(p.host, p.joiner, p.now);
            auto jev2 = p.joiner.DrainEvents();
            const OnlineEvent* mc2 = FindKind(jev2, OnlineEventKind::MoveCommitted);
            CheckTrue("second consecutive commit received",
                      mc2 && mc2->ply == 2 && !HasKind(jev2, OnlineEventKind::Violation));
        }
    }

    // --- tampered commit: one flipped body byte kills the session ---
    {
        Pair p(secret, "Youssef");
        p.Handshake();
        int board[64] = {}; board[60] = 6; board[4] = -6;
        uint8_t id0[32]; OnlinePositionId(board, true, 15, -1, 0, 0, id0);
        p.host.SetAuthoritativeState(0, id0);
        p.host.SendStart(true, 1, id0, 600000, 600000);
        Pump(p.host, p.joiner, p.now);
        p.joiner.DrainEvents();
        p.joiner.SendStartAck(0, id0);  // the host may only commit
        Pump(p.host, p.joiner, p.now);  // once the ack has landed
        p.host.DrainEvents();
        p.host.SendCommit(52, 36, 0, 1, id0, 1, 1);
        std::vector<uint8_t> frame = p.host.TakeOutbox();
        frame[10] ^= 0x01;  // inside the payload body
        bool alive = p.joiner.Feed(frame, p.now);
        auto jev = p.joiner.DrainEvents();
        CheckTrue("tampered commit: no MoveCommitted", !HasKind(jev, OnlineEventKind::MoveCommitted));
        CheckTrue("tampered commit: session closed", !alive && p.joiner.IsClosed());
    }

    // --- replayed frame: second delivery breaks the sequence ---
    {
        Pair p(secret, "Youssef");
        p.Handshake();
        p.host.SendPing(7);
        std::vector<uint8_t> frame = p.host.TakeOutbox();
        CheckTrue("ping first delivery ok", p.joiner.Feed(frame, p.now));
        p.joiner.TakeOutbox();  // drop the PONG
        CheckTrue("replayed frame closes session", !p.joiner.Feed(frame, p.now));
    }

    // --- skipped sequence ---
    {
        Pair p(secret, "Youssef");
        p.Handshake();
        p.host.SendPing(1);
        std::vector<uint8_t> f1 = p.host.TakeOutbox();
        p.host.SendPing(2);
        std::vector<uint8_t> f2 = p.host.TakeOutbox();
        (void)f1;  // never delivered
        CheckTrue("skipped sequence closes session", !p.joiner.Feed(f2, p.now));
    }

    // --- forged-but-authenticated state violation: draw accept
    //     with no standing offer (valid MAC, invalid state) ---
    {
        Pair p(secret, "Youssef");
        // run the handshake manually to capture the wire material
        p.host.BeginHost();
        p.joiner.BeginJoin();
        std::vector<uint8_t> challenge = p.host.TakeOutbox();
        // challenge frame: len(4) type(1) stage(1) sid(16) hostNonce(32) ver(2)
        uint8_t hostNonce[32], sid[16];
        memcpy(sid, challenge.data() + 6, 16);
        memcpy(hostNonce, challenge.data() + 22, 32);
        p.joiner.Feed(challenge, p.now);
        std::vector<uint8_t> proof = p.joiner.TakeOutbox();
        // proof frame: len(4) type(1) stage(1) joinerNonce(32) ...
        uint8_t joinerNonce[32];
        memcpy(joinerNonce, proof.data() + 6, 32);
        p.host.Feed(proof, p.now);
        std::vector<uint8_t> finish = p.host.TakeOutbox();
        p.joiner.Feed(finish, p.now);
        p.host.DrainEvents(); p.joiner.DrainEvents();
        // derive the joiner->host key exactly as a real peer would
        uint8_t salt[64];
        memcpy(salt, hostNonce, 32); memcpy(salt + 32, joinerNonce, 32);
        uint8_t j2h[32];
        HkdfSha256(salt, 64, secret, 32, (const uint8_t*)"staunton-j2h", 12, j2h, 32);
        // forge DRAW_ACCEPT, seq 0, empty body, valid MAC
        std::vector<uint8_t> macIn;
        macIn.insert(macIn.end(), sid, sid + 16);
        macIn.push_back(0); macIn.push_back(0); macIn.push_back(0); macIn.push_back(0);  // seq
        macIn.push_back(OM_DRAW_ACCEPT);
        uint32_t payloadLen = 1 + 4 + 0 + 32;
        macIn.push_back(uint8_t(payloadLen >> 24)); macIn.push_back(uint8_t(payloadLen >> 16));
        macIn.push_back(uint8_t(payloadLen >> 8)); macIn.push_back(uint8_t(payloadLen));
        uint8_t mac[32];
        HmacSha256(j2h, 32, macIn.data(), macIn.size(), mac);
        std::vector<uint8_t> frame;
        frame.push_back(uint8_t(payloadLen >> 24)); frame.push_back(uint8_t(payloadLen >> 16));
        frame.push_back(uint8_t(payloadLen >> 8)); frame.push_back(uint8_t(payloadLen));
        frame.push_back(OM_DRAW_ACCEPT);
        frame.insert(frame.end(), {0, 0, 0, 0});
        frame.insert(frame.end(), mac, mac + 32);
        bool alive = p.host.Feed(frame, p.now);
        auto hev = p.host.DrainEvents();
        CheckTrue("forged draw-accept: violation, not acceptance",
                  HasKind(hev, OnlineEventKind::Violation) &&
                  !HasKind(hev, OnlineEventKind::DrawAccepted));
        CheckTrue("forged draw-accept: session survives, game live",
                  alive && !p.host.IsClosed() && !p.host.IsGameOver());
    }

    // --- draw flow + post-game-over propose ---
    {
        Pair p(secret, "Youssef");
        p.Handshake();
        int board[64] = {}; board[60] = 6; board[4] = -6;
        uint8_t id0[32]; OnlinePositionId(board, true, 15, -1, 0, 0, id0);
        p.host.SetAuthoritativeState(0, id0);
        p.host.SendStart(true, 1, id0, 600000, 600000);
        Pump(p.host, p.joiner, p.now);
        p.joiner.DrainEvents();
        p.joiner.SetAuthoritativeState(0, id0);
        p.joiner.SendStartAck(0, id0);
        Pump(p.host, p.joiner, p.now);
        p.host.DrainEvents();
        p.host.SendDrawOffer();
        Pump(p.host, p.joiner, p.now);
        auto jev = p.joiner.DrainEvents();
        CheckTrue("draw offered", HasKind(jev, OnlineEventKind::DrawOffered));
        p.joiner.SendDrawAccept();
        Pump(p.host, p.joiner, p.now);
        auto hev = p.host.DrainEvents();
        CheckTrue("draw accepted ends game", HasKind(hev, OnlineEventKind::DrawAccepted) &&
                  p.host.IsGameOver());
        p.joiner.SendPropose(52, 36, 0, 0, id0);
        Pump(p.host, p.joiner, p.now);
        jev = p.joiner.DrainEvents();
        const OnlineEvent* mr = FindKind(jev, OnlineEventKind::MoveRejected);
        CheckTrue("post-game-over propose rejected", mr && mr->rejectReason == OR_GAME_OVER);
    }

    // --- SYNC round trip ---
    {
        Pair p(secret, "Youssef");
        p.Handshake();
        std::vector<uint8_t> moves = {52, 36, 0, 12, 28, 0};
        uint8_t idS[32]; for (int i = 0; i < 32; i++) idS[i] = uint8_t(i);
        p.host.SendSync(moves, 500000, 510000, true, 0, 0, 2, idS);
        Pump(p.host, p.joiner, p.now);
        auto jev = p.joiner.DrainEvents();
        const OnlineEvent* sy = FindKind(jev, OnlineEventKind::SyncReceived);
        CheckTrue("sync received intact", sy && sy->syncMoves == moves &&
                  sy->ply == 2 && sy->whiteClockMs == 500000 &&
                  memcmp(sy->positionId, idS, 32) == 0);
        uint8_t histD[32]; for (int i = 0; i < 32; i++) histD[i] = uint8_t(0x40 + i);
        p.host.SetExpectedSyncAck(2, idS, histD);
        p.joiner.SendSyncAck(2, idS, histD);
        Pump(p.host, p.joiner, p.now);
        auto hev = p.host.DrainEvents();
        CheckTrue("sync acked", HasKind(hev, OnlineEventKind::SyncAcked));
    }

    // --- malformed length prefix closes before allocation ---
    {
        Pair p(secret, "Youssef");
        p.joiner.BeginJoin();
        std::vector<uint8_t> junk = {0xFF, 0xFF, 0xFF, 0xFF, 1, 2, 3};
        CheckTrue("huge length closes session", !p.joiner.Feed(junk, p.now));
    }

    // --- byte-by-byte feeding equals whole-buffer feeding ---
    {
        Pair p(secret, "Youssef");
        p.host.BeginHost();
        p.joiner.BeginJoin();
        std::vector<uint8_t> challenge = p.host.TakeOutbox();
        for (uint8_t byte : challenge) p.joiner.Feed(&byte, 1, p.now);
        std::vector<uint8_t> proof = p.joiner.TakeOutbox();
        for (uint8_t byte : proof) p.host.Feed(&byte, 1, p.now);
        std::vector<uint8_t> finish = p.host.TakeOutbox();
        for (uint8_t byte : finish) p.joiner.Feed(&byte, 1, p.now);
        CheckTrue("byte-by-byte handshake authenticates",
                  p.host.IsAuthenticated() && p.joiner.IsAuthenticated());
    }

    // --- rate limit: 31 messages inside one second closes ---
    {
        Pair p(secret, "Youssef");
        p.Handshake();
        bool alive = true;
        for (int i = 0; i < 31 && alive; i++) {
            p.joiner.SendPing(uint32_t(i));
            std::vector<uint8_t> f = p.joiner.TakeOutbox();
            alive = p.host.Feed(f, 5000);  // frozen clock: all in-window
            p.host.TakeOutbox();
        }
        CheckTrue("rate limit closes the flooder", !alive && p.host.IsClosed());
    }
}

// ------------- Phase A review round: added coverage -------------
// Mirrors the spec's transcript construction so tests can forge
// handshake material the way a real (or malicious) peer would.
static void TestTranscript(std::vector<uint8_t>& out, const uint8_t sid[16],
                           const uint8_t hostNonce[32], const uint8_t joinerNonce[32]) {
    auto field = [&out](const uint8_t* p, size_t n) {
        out.push_back(uint8_t(n >> 8)); out.push_back(uint8_t(n));
        out.insert(out.end(), p, p + n);
    };
    const char* magic = "staunton-online-v1";
    field((const uint8_t*)magic, strlen(magic));
    field(sid, 16);
    field(hostNonce, 32);
    field(joinerNonce, 32);
    uint8_t ver[2] = {0, 1};
    field(ver, 2);
}
static void TestProof(const uint8_t secret[32], bool hostRole, const uint8_t sid[16],
                      const uint8_t hostNonce[32], const uint8_t joinerNonce[32],
                      uint8_t out[32]) {
    std::vector<uint8_t> msg;
    const char* label = hostRole ? "staunton-proof-H" : "staunton-proof-J";
    msg.insert(msg.end(), label, label + strlen(label));
    TestTranscript(msg, sid, hostNonce, joinerNonce);
    HmacSha256(secret, 32, msg.data(), msg.size(), out);
}
static std::vector<uint8_t> TestFrame(const std::vector<uint8_t>& payload) {
    std::vector<uint8_t> f;
    uint32_t n = uint32_t(payload.size());
    f.push_back(uint8_t(n >> 24)); f.push_back(uint8_t(n >> 16));
    f.push_back(uint8_t(n >> 8)); f.push_back(uint8_t(n));
    f.insert(f.end(), payload.begin(), payload.end());
    return f;
}

static void ProtoTests2() {
    uint8_t secret[32];
    for (int i = 0; i < 32; i++) secret[i] = uint8_t(0xA0 + i);

    // --- position id: placement and halfmove sensitivity ---
    {
        int board[64] = {}; board[60] = 6; board[4] = -6;
        uint8_t a[32], b[32];
        OnlinePositionId(board, true, 15, -1, 0, 0, a);
        board[52] = 1;
        OnlinePositionId(board, true, 15, -1, 0, 0, b);
        CheckTrue("posid placement matters", memcmp(a, b, 32) != 0);
        board[52] = 0;
        OnlinePositionId(board, true, 15, -1, 5, 0, b);
        CheckTrue("posid halfmove matters", memcmp(a, b, 32) != 0);
    }

    // --- HKDF RFC 5869 test case 3 (no salt, no info) ---
    {
        uint8_t ikm[22]; memset(ikm, 0x0b, sizeof ikm);
        uint8_t okm[42];
        CheckTrue("hkdf case3 runs", HkdfSha256(nullptr, 0, ikm, sizeof ikm,
                                                nullptr, 0, okm, sizeof okm));
        std::vector<uint8_t> want = Hex("8da4e775a563c18f715f802a063c5a31b8"
                                        "a11f5c5ee1879ec3454e5f3c738d2d9d2"
                                        "01395faa4b61a96c8");
        CheckTrue("hkdf rfc5869 case3 okm", want.size() == 42 && memcmp(okm, want.data(), 42) == 0);
    }

    // --- role reflection: the HOST-role proof is not a joiner proof ---
    {
        OnlineSession host(true, secret, Pair::DummySid(secret), TestRng, "Host");
        host.BeginHost();
        std::vector<uint8_t> challenge = host.TakeOutbox();
        uint8_t sid[16], hostNonce[32];
        memcpy(sid, challenge.data() + 6, 16);
        memcpy(hostNonce, challenge.data() + 22, 32);
        uint8_t joinerNonce[32]; memset(joinerNonce, 0x11, 32);
        uint8_t proofH[32];
        TestProof(secret, true, sid, hostNonce, joinerNonce, proofH);
        std::vector<uint8_t> payload;
        payload.push_back(OM_HELLO); payload.push_back(OH_PROOF);
        payload.insert(payload.end(), joinerNonce, joinerNonce + 32);
        payload.push_back(3);
        payload.insert(payload.end(), {'E', 'v', 'e'});
        payload.insert(payload.end(), {0xFF, 0xFF, 0xFF, 0xFF});
        payload.insert(payload.end(), proofH, proofH + 32);
        host.Feed(TestFrame(payload), 1000);
        auto hev = host.DrainEvents();
        CheckTrue("role reflection rejected", HasKind(hev, OnlineEventKind::AuthFailed) &&
                  !host.IsAuthenticated());
    }

    // --- nonce substitution: proof bound to the original nonce ---
    {
        OnlineSession host(true, secret, Pair::DummySid(secret), TestRng, "Host");
        OnlineSession joiner(false, secret, Pair::DummySid(secret), TestRng, "Youssef");
        uint64_t now = 1000;
        host.BeginHost(); joiner.BeginJoin();
        std::vector<uint8_t> challenge = host.TakeOutbox();
        joiner.Feed(challenge, now);
        std::vector<uint8_t> proof = joiner.TakeOutbox();
        proof[10] ^= 0x40;  // inside the joiner nonce field
        host.Feed(proof, now);
        auto hev = host.DrainEvents();
        CheckTrue("nonce substitution rejected", HasKind(hev, OnlineEventKind::AuthFailed));
    }

    // --- cross-session replay: another session's proof is worthless ---
    {
        OnlineSession hostA(true, secret, Pair::DummySid(secret), TestRng, "Host");
        OnlineSession joinerA(false, secret, Pair::DummySid(secret), TestRng, "Youssef");
        uint64_t now = 1000;
        hostA.BeginHost(); joinerA.BeginJoin();
        joinerA.Feed(hostA.TakeOutbox(), now);
        std::vector<uint8_t> proofA = joinerA.TakeOutbox();
        uint8_t secretB[32]; for (int i = 0; i < 32; i++) secretB[i] = uint8_t(0x50 + i);
        OnlineSession hostB(true, secretB, Pair::DummySid(secretB), TestRng, "Host");
        hostB.BeginHost();
        hostB.TakeOutbox();
        hostB.Feed(proofA, now);
        auto hev = hostB.DrainEvents();
        CheckTrue("cross-session proof rejected", HasKind(hev, OnlineEventKind::AuthFailed) &&
                  !hostB.IsAuthenticated());
    }

    // --- coalesced frames: two frames in one delivery ---
    {
        Pair p(secret, "Youssef");
        p.Handshake();
        int board[64] = {}; board[60] = 6; board[4] = -6;
        uint8_t id0[32]; OnlinePositionId(board, true, 15, -1, 0, 0, id0);
        p.host.SendStart(true, 1, id0, 600000, 600000);
        p.host.SendPing(9);
        std::vector<uint8_t> both = p.host.TakeOutbox();  // START+PING in one buffer
        CheckTrue("coalesced feed accepted", p.joiner.Feed(both, p.now));
        auto jev = p.joiner.DrainEvents();
        CheckTrue("coalesced: start parsed", HasKind(jev, OnlineEventKind::StartReceived));
        CheckTrue("coalesced: ping answered", !p.joiner.TakeOutbox().empty());
    }

    // --- frame cap boundary: exactly 65,536 accepted, 65,537 closed ---
    {
        Pair p(secret, "Youssef");
        p.host.BeginHost();
        p.joiner.BeginJoin();
        std::vector<uint8_t> challenge = p.host.TakeOutbox();
        uint8_t hostNonce[32], sid[16];
        memcpy(sid, challenge.data() + 6, 16);
        memcpy(hostNonce, challenge.data() + 22, 32);
        p.joiner.Feed(challenge, p.now);
        std::vector<uint8_t> proof = p.joiner.TakeOutbox();
        uint8_t joinerNonce[32];
        memcpy(joinerNonce, proof.data() + 6, 32);
        p.host.Feed(proof, p.now);
        p.joiner.Feed(p.host.TakeOutbox(), p.now);
        p.host.DrainEvents(); p.joiner.DrainEvents();
        uint8_t salt[64];
        memcpy(salt, hostNonce, 32); memcpy(salt + 32, joinerNonce, 32);
        uint8_t h2j[32];
        HkdfSha256(salt, 64, secret, 32, (const uint8_t*)"staunton-h2j", 12, h2j, 32);
        auto forgePong = [&](uint32_t seq, uint32_t payloadLen) {
            uint32_t bodyLen = payloadLen - 37;
            std::vector<uint8_t> macIn;
            macIn.insert(macIn.end(), sid, sid + 16);
            macIn.push_back(uint8_t(seq >> 24)); macIn.push_back(uint8_t(seq >> 16));
            macIn.push_back(uint8_t(seq >> 8)); macIn.push_back(uint8_t(seq));
            macIn.push_back(OM_PONG);
            macIn.push_back(uint8_t(payloadLen >> 24)); macIn.push_back(uint8_t(payloadLen >> 16));
            macIn.push_back(uint8_t(payloadLen >> 8)); macIn.push_back(uint8_t(payloadLen));
            std::vector<uint8_t> zeros(bodyLen, 0);
            macIn.insert(macIn.end(), zeros.begin(), zeros.end());
            // MAC covers the body only up to its real bytes; rebuild properly:
            macIn.resize(16 + 4 + 1 + 4);
            macIn.insert(macIn.end(), zeros.begin(), zeros.end());
            uint8_t mac[32];
            HmacSha256(h2j, 32, macIn.data(), macIn.size(), mac);
            std::vector<uint8_t> payload;
            payload.push_back(OM_PONG);
            payload.push_back(uint8_t(seq >> 24)); payload.push_back(uint8_t(seq >> 16));
            payload.push_back(uint8_t(seq >> 8)); payload.push_back(uint8_t(seq));
            payload.insert(payload.end(), zeros.begin(), zeros.end());
            payload.insert(payload.end(), mac, mac + 32);
            return TestFrame(payload);
        };
        CheckTrue("frame at exactly 65,536 accepted", p.joiner.Feed(forgePong(0, 65536), p.now) &&
                  !p.joiner.IsClosed());
        CheckTrue("frame at 65,537 closes the session", !p.joiner.Feed(forgePong(1, 65537), p.now));
    }

    // --- pre-auth frame over the 4,096 cap closes immediately ---
    {
        OnlineSession host(true, secret, Pair::DummySid(secret), TestRng, "Host");
        std::vector<uint8_t> payload(4097, 0);
        payload[0] = OM_HELLO; payload[1] = OH_PROOF;
        CheckTrue("pre-auth 4,097-byte frame closed", !host.Feed(TestFrame(payload), 1000));
    }

    // --- name boundaries: 1 char; 24 four-byte chars = 96 bytes ---
    {
        CheckTrue("name 1 char", OnlineValidateName("x"));
        std::string emoji;
        for (int i = 0; i < 24; i++) emoji += "\xf0\x9f\x98\x80";  // U+1F600
        CheckTrue("name 24 emoji = 96 bytes accepted", emoji.size() == 96 &&
                  OnlineValidateName(emoji));
    }

    // --- engine: en-passant, underpromotion, check, mate, purity ---
    {
        GameState s{};
        s.b[60] = KING; s.b[4] = -KING; s.b[28] = PAWN; s.b[27] = -PAWN;
        s.wt = true; s.castling = 0; s.ep = 19; s.half = 0;
        CheckTrue("engine: en-passant legal", OnlineTryMove(s, 28, 19, 0));
        CheckTrue("engine: en-passant removes the pawn", s.b[19] == PAWN && s.b[27] == 0);
    }
    {
        const int promos[3] = {KNIGHT, BISHOP, ROOK};
        const char* names[3] = {"knight", "bishop", "rook"};
        for (int i = 0; i < 3; i++) {
            GameState s{};
            s.b[60] = KING; s.b[4] = -KING; s.b[8] = PAWN;
            s.wt = true; s.castling = 0; s.ep = -1; s.half = 0;
            char buf[64];
            snprintf(buf, sizeof buf, "engine: underpromote to %s", names[i]);
            CheckTrue(buf, OnlineTryMove(s, 8, 0, promos[i]) && s.b[0] == promos[i]);
        }
    }
    {
        GameState s{};
        s.b[63] = KING; s.b[4] = -KING; s.b[56] = ROOK;
        s.wt = true; s.castling = 0; s.ep = -1; s.half = 0;
        CheckTrue("engine: rook lift applies", OnlineTryMove(s, 56, 60, 0));
        CheckTrue("engine: the move gives check", InCheck(s, false));
    }
    {
        GameState s = InitialState();
        bool seq = OnlineTryMove(s, 53, 45, 0) && OnlineTryMove(s, 12, 28, 0) &&
                   OnlineTryMove(s, 54, 38, 0) && OnlineTryMove(s, 3, 39, 0);
        CheckTrue("engine: fool's mate sequence applies", seq);
        CheckTrue("engine: checkmate via normal handling",
                  seq && LegalMoves(s, true).empty() && InCheck(s, true));
    }
    {
        GameState s{};
        s.b[60] = KING; s.b[63] = ROOK; s.b[4] = -KING; s.b[27] = -PAWN;
        s.wt = true; s.castling = 9; s.ep = 20; s.half = 7; s.wc = 123.5f; s.bc = 456.25f;
        GameState before = s;
        bool moved = OnlineTryMove(s, 60, 40, 0);
        bool same = !moved && memcmp(s.b, before.b, sizeof s.b) == 0 &&
                    s.wt == before.wt && s.castling == before.castling &&
                    s.ep == before.ep && s.half == before.half &&
                    s.wc == before.wc && s.bc == before.bc;
        CheckTrue("engine: rejected move leaves EVERY field unchanged", same);
    }
    {
        // repetition history: the game's own pattern (push the
        // initial key, then the key after every move) rebuilt from
        // the bare move list must equal the live history, and the
        // initial position must occur three times after two
        // knight-shuffle cycles.
        const int mv[8][2] = {{62,45},{6,21},{45,62},{21,6},{62,45},{6,21},{45,62},{21,6}};
        GameState live = InitialState();
        std::vector<std::string> liveHist{PositionKey(live)};
        bool ok = true;
        for (auto& m : mv) { ok = OnlineTryMove(live, m[0], m[1], 0) && ok; liveHist.push_back(PositionKey(live)); }
        GameState rebuilt = InitialState();
        std::vector<std::string> rebuiltHist{PositionKey(rebuilt)};
        for (auto& m : mv) { OnlineTryMove(rebuilt, m[0], m[1], 0); rebuiltHist.push_back(PositionKey(rebuilt)); }
        CheckTrue("history: shuffle applies", ok);
        CheckTrue("history: SYNC move list rebuilds identical history", liveHist == rebuiltHist);
        int count = 0;
        for (auto& k : liveHist) if (k == liveHist[0]) count++;
        CheckTrue("history: initial position occurs 3 times", count == 3);
    }
}

// ------------- Phase A source-review round: corrections -------------
static void ProtoTests3() {
    uint8_t secret[32];
    for (int i = 0; i < 32; i++) secret[i] = uint8_t(0xA0 + i);

    // --- HELLO metadata is authenticated: name tamper ---
    {
        OnlineSession host(true, secret, Pair::DummySid(secret), TestRng, "Host");
        OnlineSession joiner(false, secret, Pair::DummySid(secret), TestRng, "Youssef");
        uint64_t now = 1000;
        host.BeginHost(); joiner.BeginJoin();
        joiner.Feed(host.TakeOutbox(), now);
        std::vector<uint8_t> proof = joiner.TakeOutbox();
        proof[39] ^= 0x01;  // first name byte ('Y' in "Youssef")
        host.Feed(proof, now);
        auto hev = host.DrainEvents();
        CheckTrue("tampered name rejected", HasKind(hev, OnlineEventKind::AuthFailed) &&
                  !host.IsAuthenticated());
    }
    // --- HELLO metadata: last-known ply tamper ---
    {
        OnlineSession host(true, secret, Pair::DummySid(secret), TestRng, "Host");
        OnlineSession joiner(false, secret, Pair::DummySid(secret), TestRng, "Youssef");
        uint64_t now = 1000;
        host.BeginHost(); joiner.BeginJoin();
        joiner.Feed(host.TakeOutbox(), now);
        std::vector<uint8_t> proof = joiner.TakeOutbox();
        proof[46] ^= 0x01;  // first ply byte (name is 7 bytes: ply at 39+7)
        host.Feed(proof, now);
        auto hev = host.DrainEvents();
        CheckTrue("tampered ply rejected", HasKind(hev, OnlineEventKind::AuthFailed) &&
                  !host.IsAuthenticated());
    }
    // --- same secret, different session id: proof is worthless ---
    {
        OnlineSession hostA(true, secret, Pair::DummySid(secret), TestRng, "Host");
        OnlineSession joinerA(false, secret, Pair::DummySid(secret), TestRng, "Youssef");
        uint64_t now = 1000;
        hostA.BeginHost(); joinerA.BeginJoin();
        joinerA.Feed(hostA.TakeOutbox(), now);
        std::vector<uint8_t> proofA = joinerA.TakeOutbox();
        uint8_t sidB[16]; for (int i = 0; i < 16; i++) sidB[i] = uint8_t(0x77 + i);
        OnlineSession hostB(true, secret, sidB, TestRng, "Host");
        hostB.BeginHost();
        hostB.TakeOutbox();
        hostB.Feed(proofA, now);
        auto hev = hostB.DrainEvents();
        CheckTrue("same-secret other-session proof rejected",
                  HasKind(hev, OnlineEventKind::AuthFailed) && !hostB.IsAuthenticated());
    }
    // --- joiner with an invalid local name never gets on the wire ---
    {
        OnlineSession host(true, secret, Pair::DummySid(secret), TestRng, "Host");
        std::string longName(25, 'x');
        OnlineSession joiner(false, secret, Pair::DummySid(secret), TestRng, longName);
        uint64_t now = 1000;
        host.BeginHost(); joiner.BeginJoin();
        joiner.Feed(host.TakeOutbox(), now);
        auto jev = joiner.DrainEvents();
        CheckTrue("invalid local name: joiner refuses to prove",
                  HasKind(jev, OnlineEventKind::AuthFailed) && joiner.TakeOutbox().empty());
    }
    // --- START_ACK must match the expected state; duplicates rejected ---
    {
        Pair p(secret, "Youssef");
        p.Handshake();
        int board[64] = {}; board[60] = 6; board[4] = -6;
        uint8_t id0[32], idWrong[32];
        OnlinePositionId(board, true, 15, -1, 0, 0, id0);
        OnlinePositionId(board, false, 15, -1, 0, 0, idWrong);
        p.host.SendStart(true, 1, id0, 600000, 600000);
        Pump(p.host, p.joiner, p.now);
        p.joiner.DrainEvents();
        p.joiner.SendStartAck(0, idWrong);
        Pump(p.host, p.joiner, p.now);
        auto hev = p.host.DrainEvents();
        CheckTrue("wrong START_ACK is a violation, not an ack",
                  HasKind(hev, OnlineEventKind::Violation) &&
                  !HasKind(hev, OnlineEventKind::StartAcked));
        p.joiner.SendStartAck(0, id0);
        Pump(p.host, p.joiner, p.now);
        hev = p.host.DrainEvents();
        CheckTrue("correct START_ACK accepted", HasKind(hev, OnlineEventKind::StartAcked));
        p.joiner.SendStartAck(0, id0);
        Pump(p.host, p.joiner, p.now);
        hev = p.host.DrainEvents();
        CheckTrue("duplicate START_ACK is a violation",
                  HasKind(hev, OnlineEventKind::Violation) &&
                  !HasKind(hev, OnlineEventKind::StartAcked));
    }
    // --- SYNC_ACK must match ply, id AND history digest ---
    {
        Pair p(secret, "Youssef");
        p.Handshake();
        std::vector<uint8_t> moves = {52, 36, 0};
        uint8_t idS[32]; for (int i = 0; i < 32; i++) idS[i] = uint8_t(i);
        uint8_t histGood[32]; for (int i = 0; i < 32; i++) histGood[i] = uint8_t(0x40 + i);
        uint8_t histBad[32]; memcpy(histBad, histGood, 32); histBad[0] ^= 1;
        p.host.SendSync(moves, 500000, 510000, false, 0, 0, 1, idS);
        p.host.SetExpectedSyncAck(1, idS, histGood);
        Pump(p.host, p.joiner, p.now);
        p.joiner.DrainEvents();
        p.joiner.SendSyncAck(1, idS, histBad);
        Pump(p.host, p.joiner, p.now);
        auto hev = p.host.DrainEvents();
        CheckTrue("SYNC_ACK with wrong history digest is a violation",
                  HasKind(hev, OnlineEventKind::Violation) &&
                  !HasKind(hev, OnlineEventKind::SyncAcked));
        p.joiner.SendSyncAck(1, idS, histGood);
        Pump(p.host, p.joiner, p.now);
        hev = p.host.DrainEvents();
        CheckTrue("SYNC_ACK with correct digest accepted",
                  HasKind(hev, OnlineEventKind::SyncAcked));
    }
    // --- ACK payload matrix (Round 4): a correctly authenticated
    // acknowledgement with a wrong ply, wrong position id or wrong
    // history digest must not activate the host session, and
    // gameplay must stay blocked until the exact ack lands ---
    {
        Pair p(secret, "Youssef");
        p.Handshake();
        int board[64] = {}; board[60] = 6; board[4] = -6;
        uint8_t id0[32];
        OnlinePositionId(board, true, 15, -1, 0, 0, id0);
        p.host.SendStart(true, 1, id0, 600000, 600000);
        Pump(p.host, p.joiner, p.now);
        p.joiner.DrainEvents();
        p.joiner.SendStartAck(7, id0);  // right id, wrong ply
        Pump(p.host, p.joiner, p.now);
        auto hev = p.host.DrainEvents();
        CheckTrue("START_ACK with wrong ply is a violation, not an ack",
                  HasKind(hev, OnlineEventKind::Violation) &&
                  !HasKind(hev, OnlineEventKind::StartAcked));
        p.joiner.SendPropose(52, 36, 0, 0, id0);
        Pump(p.host, p.joiner, p.now);
        hev = p.host.DrainEvents();
        CheckTrue("propose after a wrong START_ACK stays blocked",
                  HasKind(hev, OnlineEventKind::Violation) &&
                  !HasKind(hev, OnlineEventKind::ProposeReceived));
        p.joiner.SendStartAck(0, id0);
        Pump(p.host, p.joiner, p.now);
        hev = p.host.DrainEvents();
        CheckTrue("correct START_ACK after wrong ones accepted",
                  HasKind(hev, OnlineEventKind::StartAcked));
        p.host.SetAuthoritativeState(0, id0);
        p.joiner.SendPropose(52, 36, 0, 0, id0);
        Pump(p.host, p.joiner, p.now);
        hev = p.host.DrainEvents();
        CheckTrue("propose flows once the exact ack landed",
                  HasKind(hev, OnlineEventKind::ProposeReceived));
    }
    {
        Pair p(secret, "Youssef");
        p.Handshake();
        std::vector<uint8_t> moves = {52, 36, 0};
        uint8_t idS[32]; for (int i = 0; i < 32; i++) idS[i] = uint8_t(i);
        uint8_t idWrong[32]; memcpy(idWrong, idS, 32); idWrong[0] ^= 1;
        uint8_t histGood[32]; for (int i = 0; i < 32; i++) histGood[i] = uint8_t(0x40 + i);
        p.host.SendSync(moves, 500000, 510000, false, 0, 0, 1, idS);
        p.host.SetExpectedSyncAck(1, idS, histGood);
        Pump(p.host, p.joiner, p.now);
        p.joiner.DrainEvents();
        p.joiner.SendSyncAck(2, idS, histGood);  // wrong ply
        Pump(p.host, p.joiner, p.now);
        auto hev = p.host.DrainEvents();
        CheckTrue("SYNC_ACK with wrong ply is a violation, not an ack",
                  HasKind(hev, OnlineEventKind::Violation) &&
                  !HasKind(hev, OnlineEventKind::SyncAcked));
        p.joiner.SendSyncAck(1, idWrong, histGood);  // wrong position id
        Pump(p.host, p.joiner, p.now);
        hev = p.host.DrainEvents();
        CheckTrue("SYNC_ACK with wrong position id is a violation",
                  HasKind(hev, OnlineEventKind::Violation) &&
                  !HasKind(hev, OnlineEventKind::SyncAcked));
        // While the host still waits for the exact ack, a proposal
        // is blocked, not played. (The state-mismatch REJECT path
        // for a genuinely sync-pending host is covered by the
        // reconnect scenario in ProtoTests5; this synthetic host
        // never armed syncPending_, so the ack gate fires first.)
        p.joiner.SendPropose(52, 36, 0, 1, idS);
        Pump(p.host, p.joiner, p.now);
        hev = p.host.DrainEvents();
        CheckTrue("propose before the exact SYNC_ACK is blocked, not played",
                  HasKind(hev, OnlineEventKind::Violation) &&
                  !HasKind(hev, OnlineEventKind::ProposeReceived));
        p.joiner.SendSyncAck(1, idS, histGood);
        Pump(p.host, p.joiner, p.now);
        hev = p.host.DrainEvents();
        CheckTrue("exact SYNC_ACK after wrong ones accepted",
                  HasKind(hev, OnlineEventKind::SyncAcked));
        p.joiner.SendSyncAck(1, idS, histGood);  // duplicate
        Pump(p.host, p.joiner, p.now);
        hev = p.host.DrainEvents();
        CheckTrue("duplicate SYNC_ACK is a violation",
                  HasKind(hev, OnlineEventKind::Violation) &&
                  !HasKind(hev, OnlineEventKind::SyncAcked));
    }
    // --- pre-start game messages are violations ---
    {
        Pair p(secret, "Youssef");
        p.Handshake();
        p.joiner.SendResign();
        Pump(p.host, p.joiner, p.now);
        auto hev = p.host.DrainEvents();
        CheckTrue("pre-start resign is a violation",
                  HasKind(hev, OnlineEventKind::Violation) &&
                  !HasKind(hev, OnlineEventKind::Resigned) && !p.host.IsGameOver());
    }
    {
        Pair p(secret, "Youssef");
        p.Handshake();
        p.joiner.SendDrawOffer();
        Pump(p.host, p.joiner, p.now);
        auto hev = p.host.DrainEvents();
        CheckTrue("pre-start draw offer is a violation",
                  HasKind(hev, OnlineEventKind::Violation) &&
                  !HasKind(hev, OnlineEventKind::DrawOffered));
    }
    {
        Pair p(secret, "Youssef");
        p.Handshake();
        int board[64] = {}; board[60] = 6; board[4] = -6;
        uint8_t id0[32]; OnlinePositionId(board, true, 15, -1, 0, 0, id0);
        p.host.SetAuthoritativeState(0, id0);
        p.joiner.SendPropose(52, 36, 0, 0, id0);
        std::vector<uint8_t> pf = p.joiner.TakeOutbox();
        p.host.Feed(pf, p.now);
        auto hev = p.host.DrainEvents();
        CheckTrue("pre-start propose is a violation with no reply",
                  HasKind(hev, OnlineEventKind::Violation) &&
                  !HasKind(hev, OnlineEventKind::ProposeReceived) &&
                  p.host.TakeOutbox().empty());
    }
    // --- MOVE_COMMIT for the wrong ply is a violation ---
    {
        Pair p(secret, "Youssef");
        p.Handshake();
        int board[64] = {}; board[60] = 6; board[4] = -6;
        uint8_t id0[32]; OnlinePositionId(board, true, 15, -1, 0, 0, id0);
        p.host.SetAuthoritativeState(0, id0);
        p.host.SendStart(true, 1, id0, 600000, 600000);
        Pump(p.host, p.joiner, p.now);
        p.joiner.DrainEvents();
        p.joiner.SetAuthoritativeState(0, id0);
        p.host.SendRawForTest(OM_MOVE_COMMIT, RawCommitBody(52, 36, 0, 5, id0, 1, 1));  // ply 5, expected 1
        Pump(p.host, p.joiner, p.now);
        auto jev = p.joiner.DrainEvents();
        CheckTrue("commit with wrong ply is a violation",
                  HasKind(jev, OnlineEventKind::Violation) &&
                  !HasKind(jev, OnlineEventKind::MoveCommitted));
    }
    // --- forged START with an out-of-range time-control index ---
    {
        Pair p(secret, "Youssef");
        p.host.BeginHost();
        p.joiner.BeginJoin();
        std::vector<uint8_t> challenge = p.host.TakeOutbox();
        uint8_t hostNonce[32], sid[16];
        memcpy(sid, challenge.data() + 6, 16);
        memcpy(hostNonce, challenge.data() + 22, 32);
        p.joiner.Feed(challenge, p.now);
        std::vector<uint8_t> proof = p.joiner.TakeOutbox();
        uint8_t joinerNonce[32];
        memcpy(joinerNonce, proof.data() + 6, 32);
        p.host.Feed(proof, p.now);
        p.joiner.Feed(p.host.TakeOutbox(), p.now);
        p.host.DrainEvents(); p.joiner.DrainEvents();
        uint8_t salt[64];
        memcpy(salt, hostNonce, 32); memcpy(salt + 32, joinerNonce, 32);
        uint8_t h2j[32];
        HkdfSha256(salt, 64, secret, 32, (const uint8_t*)"staunton-h2j", 12, h2j, 32);
        // START body: colour(1) tc(9!) id(32) clocks(8) = 42 bytes
        std::vector<uint8_t> body(42, 0);
        body[0] = 0; body[1] = 9;
        uint32_t payloadLen = 1 + 4 + 42 + 32;
        std::vector<uint8_t> macIn;
        macIn.insert(macIn.end(), sid, sid + 16);
        macIn.insert(macIn.end(), {0, 0, 0, 0});
        macIn.push_back(OM_START);
        macIn.push_back(uint8_t(payloadLen >> 24)); macIn.push_back(uint8_t(payloadLen >> 16));
        macIn.push_back(uint8_t(payloadLen >> 8)); macIn.push_back(uint8_t(payloadLen));
        macIn.insert(macIn.end(), body.begin(), body.end());
        uint8_t mac[32];
        HmacSha256(h2j, 32, macIn.data(), macIn.size(), mac);
        std::vector<uint8_t> payload;
        payload.push_back(OM_START);
        payload.insert(payload.end(), {0, 0, 0, 0});
        payload.insert(payload.end(), body.begin(), body.end());
        payload.insert(payload.end(), mac, mac + 32);
        p.joiner.Feed(TestFrame(payload), p.now);
        auto jev = p.joiner.DrainEvents();
        CheckTrue("START with tc index 9 is a violation",
                  HasKind(jev, OnlineEventKind::Violation) &&
                  !HasKind(jev, OnlineEventKind::StartReceived));
    }
}

// ------------- Phase A source review, round 2 corrections -------------
static void ProtoTests4() {
    uint8_t secret[32];
    for (int i = 0; i < 32; i++) secret[i] = uint8_t(0xA0 + i);

    // --- PONG carries the host clock snapshot to the joiner ---
    {
        Pair p(secret, "Youssef");
        p.Handshake();
        p.host.SetClockSnapshot(450000, 460000);
        p.joiner.SendPing(42);
        Pump(p.host, p.joiner, p.now);
        p.host.DrainEvents();
        auto jev = p.joiner.DrainEvents();
        bool snapOk = false;
        for (auto& e : jev)
            if (e.kind == OnlineEventKind::ClockSnapshot)
                snapOk = e.correlation == 42 && e.whiteClockMs == 450000 &&
                         e.blackClockMs == 460000;
        CheckTrue("host PONG delivers a ClockSnapshot with both clocks", snapOk);
        // a second ping supersedes the first; the stale PONG is a violation
        p.joiner.SendPing(43);
        p.joiner.SendPing(44);
        Pump(p.host, p.joiner, p.now);
        auto hev = p.host.DrainEvents();
        jev = p.joiner.DrainEvents();
        CheckTrue("stale-correlation PONG is a violation",
                  HasKind(jev, OnlineEventKind::Violation));
        (void)hev;
    }
    // --- propose before START_ACK is refused; after, accepted ---
    {
        Pair p(secret, "Youssef");
        p.Handshake();
        int board[64] = {}; board[60] = 6; board[4] = -6;
        uint8_t id0[32]; OnlinePositionId(board, true, 15, -1, 0, 0, id0);
        p.host.SetAuthoritativeState(0, id0);
        p.host.SendStart(true, 1, id0, 600000, 600000);
        Pump(p.host, p.joiner, p.now);
        p.joiner.DrainEvents();
        p.joiner.SetAuthoritativeState(0, id0);
        p.joiner.SendRawForTest(OM_MOVE_PROPOSE, RawProposeBody(52, 36, 0, 0, id0));  // no ack yet
        Pump(p.host, p.joiner, p.now);
        auto hev = p.host.DrainEvents();
        CheckTrue("propose before START_ACK is a violation",
                  HasKind(hev, OnlineEventKind::Violation) &&
                  !HasKind(hev, OnlineEventKind::ProposeReceived));
        p.joiner.SendStartAck(0, id0);
        Pump(p.host, p.joiner, p.now);
        p.host.DrainEvents();
        p.joiner.SendPropose(52, 36, 0, 0, id0);
        Pump(p.host, p.joiner, p.now);
        hev = p.host.DrainEvents();
        CheckTrue("propose after START_ACK accepted",
                  HasKind(hev, OnlineEventKind::ProposeReceived));
    }
    // --- reconnect: gameplay is gated until the SYNC cycle completes ---
    {
        uint8_t sid[16]; for (int i = 0; i < 16; i++) sid[i] = uint8_t(0x30 + i);
        int board[64] = {}; board[60] = 6; board[4] = -6;
        uint8_t idX[32]; OnlinePositionId(board, false, 15, -1, 0, 5, idX);
        uint8_t hist[32]; for (int i = 0; i < 32; i++) hist[i] = uint8_t(0x40 + i);
        OnlineSession host(true, secret, sid, TestRng, "Host");
        host.SetAuthoritativeState(5, idX);
        OnlineSession joiner(false, secret, sid, TestRng, "Youssef");
        joiner.SetLastKnownPly(5);
        uint64_t now = 1000;
        host.BeginHost(); joiner.BeginJoin();
        joiner.Feed(host.TakeOutbox(), now);
        host.Feed(joiner.TakeOutbox(), now);
        joiner.Feed(host.TakeOutbox(), now);
        host.DrainEvents(); joiner.DrainEvents();
        std::vector<uint8_t> moves = {52, 36, 0, 12, 28, 0};
        host.SendSync(moves, 500000, 510000, false, 0, 0, 5, idX);
        host.SetExpectedSyncAck(5, idX, hist);
        joiner.Feed(host.TakeOutbox(), now);
        auto jev = joiner.DrainEvents();
        CheckTrue("rejoiner receives SYNC", HasKind(jev, OnlineEventKind::SyncReceived));
        joiner.SendResign();  // SYNC parsed but not yet acked: the
                              // round-3 lifecycle keeps the joiner
                              // blocked, so its own send is suppressed
                              // and the host sees nothing at all
        std::vector<uint8_t> early = joiner.TakeOutbox();
        host.Feed(early, now);
        auto hev = host.DrainEvents();
        CheckTrue("resign before SYNC_ACK never leaves the joiner",
                  early.empty() &&
                  !HasKind(hev, OnlineEventKind::Resigned) && !host.IsGameOver());
        joiner.SendSyncAck(5, idX, hist);
        host.Feed(joiner.TakeOutbox(), now);
        hev = host.DrainEvents();
        CheckTrue("SYNC_ACK completes the cycle", HasKind(hev, OnlineEventKind::SyncAcked));
        joiner.SendResign();
        host.Feed(joiner.TakeOutbox(), now);
        hev = host.DrainEvents();
        CheckTrue("resign after SYNC_ACK accepted", HasKind(hev, OnlineEventKind::Resigned));
    }
    // --- a host PONG with a joiner-shaped (short) body is malformed ---
    {
        Pair p(secret, "Youssef");
        p.host.BeginHost();
        p.joiner.BeginJoin();
        std::vector<uint8_t> challenge = p.host.TakeOutbox();
        uint8_t hostNonce[32], sid[16];
        memcpy(sid, challenge.data() + 6, 16);
        memcpy(hostNonce, challenge.data() + 22, 32);
        p.joiner.Feed(challenge, p.now);
        std::vector<uint8_t> proof = p.joiner.TakeOutbox();
        uint8_t joinerNonce[32];
        memcpy(joinerNonce, proof.data() + 6, 32);
        p.host.Feed(proof, p.now);
        p.joiner.Feed(p.host.TakeOutbox(), p.now);
        p.host.DrainEvents(); p.joiner.DrainEvents();
        uint8_t salt[64];
        memcpy(salt, hostNonce, 32); memcpy(salt + 32, joinerNonce, 32);
        uint8_t h2j[32];
        HkdfSha256(salt, 64, secret, 32, (const uint8_t*)"staunton-h2j", 12, h2j, 32);
        std::vector<uint8_t> body = {0, 0, 0, 42};  // correlation only, no clocks
        uint32_t payloadLen = 1 + 4 + 4 + 32;
        std::vector<uint8_t> macIn;
        macIn.insert(macIn.end(), sid, sid + 16);
        macIn.insert(macIn.end(), {0, 0, 0, 0});
        macIn.push_back(OM_PONG);
        macIn.push_back(uint8_t(payloadLen >> 24)); macIn.push_back(uint8_t(payloadLen >> 16));
        macIn.push_back(uint8_t(payloadLen >> 8)); macIn.push_back(uint8_t(payloadLen));
        macIn.insert(macIn.end(), body.begin(), body.end());
        uint8_t mac[32];
        HmacSha256(h2j, 32, macIn.data(), macIn.size(), mac);
        std::vector<uint8_t> payload;
        payload.push_back(OM_PONG);
        payload.insert(payload.end(), {0, 0, 0, 0});
        payload.insert(payload.end(), body.begin(), body.end());
        payload.insert(payload.end(), mac, mac + 32);
        p.joiner.Feed(TestFrame(payload), p.now);
        auto jev = p.joiner.DrainEvents();
        CheckTrue("short host PONG is a violation, no snapshot",
                  HasKind(jev, OnlineEventKind::Violation) &&
                  !HasKind(jev, OnlineEventKind::ClockSnapshot));
    }
    // --- one oversized span: frames processed incrementally, then close ---
    {
        Pair p(secret, "Youssef");
        p.Handshake();
        p.joiner.SendPing(1);
        p.joiner.SendPing(2);
        std::vector<uint8_t> span = p.joiner.TakeOutbox();
        span.insert(span.end(), 100000, 0xFF);  // junk tail in the same span
        bool alive = p.host.Feed(span, p.now);
        std::vector<uint8_t> out = p.host.TakeOutbox();
        int frames = 0;
        for (size_t i = 0; i + 4 <= out.size();) {
            uint32_t l = (uint32_t(out[i]) << 24) | (uint32_t(out[i + 1]) << 16) |
                         (uint32_t(out[i + 2]) << 8) | uint32_t(out[i + 3]);
            i += 4 + l;
            frames++;
            if (i > out.size()) { frames = -1; break; }
        }
        CheckTrue("oversized span: both PINGs answered before the junk closes",
                  !alive && p.host.IsClosed() && frames == 2);
    }
}


static void ProtoTests5() {
    uint8_t secret[32];
    for (int i = 0; i < 32; i++) secret[i] = uint8_t(0xA0 + i);
    int board0[64] = {}; board0[60] = 6; board0[4] = -6;
    uint8_t id0[32]; OnlinePositionId(board0, true, 15, -1, 0, 0, id0);
    int board1[64] = {}; board1[60] = 6; board1[4] = -6; board1[36] = 1;
    uint8_t id1[32]; OnlinePositionId(board1, false, 15, -1, 0, 1, id1);

    // --- START parsed but not yet acked: gameplay is blocked ---
    {
        Pair p(secret, "Youssef");
        p.Handshake();
        p.host.SetAuthoritativeState(0, id0);
        p.host.SendStart(true, 1, id0, 600000, 600000);
        Pump(p.host, p.joiner, p.now);
        auto jev = p.joiner.DrainEvents();
        CheckTrue("ack-gate: start received", HasKind(jev, OnlineEventKind::StartReceived));
        p.host.SendRawForTest(OM_RESIGN, {});
        Pump(p.host, p.joiner, p.now);
        jev = p.joiner.DrainEvents();
        CheckTrue("ack-gate: resign before START_ACK rejected",
                  HasKind(jev, OnlineEventKind::Violation) &&
                  !HasKind(jev, OnlineEventKind::Resigned));
    }
    {
        Pair p(secret, "Youssef");
        p.Handshake();
        p.host.SetAuthoritativeState(0, id0);
        p.host.SendStart(true, 1, id0, 600000, 600000);
        Pump(p.host, p.joiner, p.now);
        p.joiner.DrainEvents();
        p.host.SendRawForTest(OM_MOVE_COMMIT, RawCommitBody(52, 36, 0, 1, id1, 599000, 600000));
        Pump(p.host, p.joiner, p.now);
        auto jev = p.joiner.DrainEvents();
        CheckTrue("ack-gate: commit before START_ACK rejected",
                  HasKind(jev, OnlineEventKind::Violation) &&
                  !HasKind(jev, OnlineEventKind::MoveCommitted));
    }
    // --- the same pair of frames in ONE coalesced Feed ---
    {
        Pair p(secret, "Youssef");
        p.Handshake();
        p.host.SetAuthoritativeState(0, id0);
        p.host.SendStart(true, 1, id0, 600000, 600000);
        p.host.SendRawForTest(OM_RESIGN, {});
        std::vector<uint8_t> both = p.host.TakeOutbox();
        CheckTrue("ack-gate: coalesced feed accepted", p.joiner.Feed(both, p.now));
        auto jev = p.joiner.DrainEvents();
        CheckTrue("ack-gate: coalesced START+RESIGN blocked",
                  HasKind(jev, OnlineEventKind::StartReceived) &&
                  HasKind(jev, OnlineEventKind::Violation) &&
                  !HasKind(jev, OnlineEventKind::Resigned));
    }
    // --- after START_ACK the joiner is live ---
    {
        Pair p(secret, "Youssef");
        p.Handshake();
        p.host.SetAuthoritativeState(0, id0);
        p.host.SendStart(true, 1, id0, 600000, 600000);
        Pump(p.host, p.joiner, p.now);
        p.joiner.DrainEvents();
        CheckTrue("ack-gate: SendStartAck succeeds", p.joiner.SendStartAck(0, id0));
        Pump(p.host, p.joiner, p.now);
        p.host.DrainEvents();
        p.host.SendResign();
        Pump(p.host, p.joiner, p.now);
        auto jev = p.joiner.DrainEvents();
        CheckTrue("ack-gate: resign after START_ACK lands",
                  HasKind(jev, OnlineEventKind::Resigned) &&
                  !HasKind(jev, OnlineEventKind::Violation));
    }

    // --- SYNC parsed but not yet acked: gameplay stays blocked ---
    auto rejoinPair = [&](Pair& p) {
        p.joiner.SetLastKnownPly(2);
        p.host.BeginHost();
        p.joiner.BeginJoin();
        Pump(p.host, p.joiner, p.now);
        p.host.DrainEvents(); p.joiner.DrainEvents();
    };
    auto sendSync = [&](Pair& p, const uint8_t* hist) {
        std::vector<uint8_t> moves = {52, 36, 0, 11, 27, 0};
        p.host.SetExpectedSyncAck(2, id1, hist);
        p.host.SendSync(moves, 599000, 599000, true, 0, 0, 2, id1);
        Pump(p.host, p.joiner, p.now);
        p.joiner.DrainEvents();
    };
    uint8_t hist[32] = {};
    {
        Pair p(secret, "Youssef");
        rejoinPair(p);
        sendSync(p, hist);
        p.host.SendRawForTest(OM_RESIGN, {});
        Pump(p.host, p.joiner, p.now);
        auto jev = p.joiner.DrainEvents();
        CheckTrue("ack-gate: resign before SYNC_ACK rejected",
                  HasKind(jev, OnlineEventKind::Violation) &&
                  !HasKind(jev, OnlineEventKind::Resigned));
    }
    {
        Pair p(secret, "Youssef");
        rejoinPair(p);
        sendSync(p, hist);
        uint8_t id3[32]; OnlinePositionId(board1, true, 15, -1, 0, 3, id3);
        p.host.SendRawForTest(OM_MOVE_COMMIT, RawCommitBody(62, 45, 0, 3, id3, 598000, 599000));
        Pump(p.host, p.joiner, p.now);
        auto jev = p.joiner.DrainEvents();
        CheckTrue("ack-gate: commit before SYNC_ACK rejected",
                  HasKind(jev, OnlineEventKind::Violation) &&
                  !HasKind(jev, OnlineEventKind::MoveCommitted));
    }
    {
        Pair p(secret, "Youssef");
        rejoinPair(p);
        std::vector<uint8_t> moves = {52, 36, 0, 11, 27, 0};
        p.host.SetExpectedSyncAck(2, id1, hist);
        p.host.SendSync(moves, 599000, 599000, true, 0, 0, 2, id1);
        p.host.SendRawForTest(OM_RESIGN, {});
        std::vector<uint8_t> both = p.host.TakeOutbox();
        CheckTrue("ack-gate: coalesced sync feed accepted", p.joiner.Feed(both, p.now));
        auto jev = p.joiner.DrainEvents();
        CheckTrue("ack-gate: coalesced SYNC+RESIGN blocked",
                  HasKind(jev, OnlineEventKind::SyncReceived) &&
                  HasKind(jev, OnlineEventKind::Violation) &&
                  !HasKind(jev, OnlineEventKind::Resigned));
    }
    // --- after SYNC_ACK the joiner is live again ---
    {
        Pair p(secret, "Youssef");
        rejoinPair(p);
        sendSync(p, hist);
        CheckTrue("ack-gate: SendSyncAck succeeds", p.joiner.SendSyncAck(2, id1, hist));
        Pump(p.host, p.joiner, p.now);
        auto hev = p.host.DrainEvents();
        CheckTrue("ack-gate: host saw SYNC_ACK", HasKind(hev, OnlineEventKind::SyncAcked));
        p.host.SendResign();
        Pump(p.host, p.joiner, p.now);
        auto jev = p.joiner.DrainEvents();
        CheckTrue("ack-gate: resign after SYNC_ACK lands",
                  HasKind(jev, OnlineEventKind::Resigned) &&
                  !HasKind(jev, OnlineEventKind::Violation));
    }
}

int main(int, char**) {
    uint8_t out[32];

    // --- SHA-256, FIPS 180-4 examples ---
    Sha256((const uint8_t*)"", 0, out);
    CheckHash("sha256 empty", out,
              "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    Sha256((const uint8_t*)"abc", 3, out);
    CheckHash("sha256 abc", out,
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    const char* m56 = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    Sha256((const uint8_t*)m56, strlen(m56), out);
    CheckHash("sha256 56-byte", out,
              "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    // streaming in odd-sized chunks must match one-shot
    {
        Sha256Ctx c; Sha256Init(c);
        const uint8_t* p = (const uint8_t*)m56;
        size_t left = strlen(m56);
        while (left) { size_t t = left > 7 ? 7 : left; Sha256Update(c, p, t); p += t; left -= t; }
        uint8_t out2[32]; Sha256Final(c, out2);
        CheckTrue("sha256 streaming == one-shot", memcmp(out, out2, 32) == 0);
    }
    // long input: 1,000,000 x 'a' (the FIPS example)
    {
        Sha256Ctx c; Sha256Init(c);
        uint8_t chunk[1000]; memset(chunk, 'a', sizeof chunk);
        for (int i = 0; i < 1000; i++) Sha256Update(c, chunk, sizeof chunk);
        Sha256Final(c, out);
        CheckHash("sha256 million a", out,
                  "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    }

    // --- HMAC-SHA-256, RFC 4231 ---
    {
        uint8_t key[20]; memset(key, 0x0b, sizeof key);
        HmacSha256(key, sizeof key, (const uint8_t*)"Hi There", 8, out);
        CheckHash("hmac rfc4231 case1", out,
                  "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7");
    }
    {
        const char* data = "what do ya want for nothing?";
        HmacSha256((const uint8_t*)"Jefe", 4, (const uint8_t*)data, strlen(data), out);
        CheckHash("hmac rfc4231 case2", out,
                  "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");
    }
    {
        uint8_t key[131]; memset(key, 0xaa, sizeof key);
        const char* data = "Test Using Larger Than Block-Size Key - Hash Key First";
        HmacSha256(key, sizeof key, (const uint8_t*)data, strlen(data), out);
        CheckHash("hmac rfc4231 case6 (key > block)", out,
                  "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54");
    }

    // --- HKDF-SHA-256, RFC 5869 test case 1 ---
    {
        uint8_t ikm[22]; memset(ikm, 0x0b, sizeof ikm);
        uint8_t salt[13]; for (int i = 0; i < 13; i++) salt[i] = uint8_t(i);
        uint8_t info[10]; for (int i = 0; i < 10; i++) info[i] = uint8_t(0xf0 + i);
        uint8_t okm[42];
        CheckTrue("hkdf case1 runs", HkdfSha256(salt, sizeof salt, ikm, sizeof ikm,
                                                info, sizeof info, okm, sizeof okm));
        std::vector<uint8_t> want = Hex("3cb25f25faacd57a90434f64d0362f2a"
                                        "2d2d0a90cf1a5a4c5db02d56ecc4c5bf"
                                        "34007208d5b887185865");
        CheckTrue("hkdf rfc5869 case1 okm", want.size() == 42 && memcmp(okm, want.data(), 42) == 0);
        uint8_t big[255 * 32 + 1];
        CheckTrue("hkdf oversize rejected", !HkdfSha256(salt, sizeof salt, ikm, sizeof ikm,
                                                        info, sizeof info, big, sizeof big));
    }

    // --- constant-time equality helper semantics ---
    {
        uint8_t a[4] = {1, 2, 3, 4}, b[4] = {1, 2, 3, 4}, c[4] = {1, 2, 3, 5};
        CheckTrue("cryptoEqual same", CryptoEqual(a, b, 4));
        CheckTrue("cryptoEqual diff", !CryptoEqual(a, c, 4));
    }

    // ================= protocol core =================
    ProtoTests();
    ProtoTests2();
    ProtoTests3();
    ProtoTests4();
    ProtoTests5();

    // ================= engine glue =================
    {
        GameState s = InitialState();
        std::vector<std::string> hist{PositionKey(s)};
        uint8_t idInit[32], idAfter[32];
        CheckTrue("engine: state id computes", OnlineStateId(s, 0, hist, idInit));
        CheckTrue("engine: e2e4 legal", OnlineTryMove(s, 52, 36, 0));
        hist.push_back(PositionKey(s));
        OnlineStateId(s, 1, hist, idAfter);
        CheckTrue("engine: state advanced", memcmp(idInit, idAfter, 32) != 0);
        // the glue id is the protocol fingerprint combined with
        // the history digest - recompute it by hand and compare
        uint8_t base[32], hd[32], both[64], manual[32];
        OnlinePositionId(s.b, s.wt, s.castling, s.ep, s.half, 1, base);
        OnlineHistoryDigest(hist, hd);
        memcpy(both, base, 32); memcpy(both + 32, hd, 32);
        Sha256(both, 64, manual);
        CheckTrue("engine: glue id == fingerprint + history digest",
                  memcmp(idAfter, manual, 32) == 0);
        // the same board with a different repetition history is a
        // DIFFERENT state identity (the review's core scenario)
        std::vector<std::string> hist3{hist[0], hist[1], hist[0], hist[1], hist[0]};
        uint8_t idHist3[32];
        OnlineStateId(s, 1, hist3, idHist3);
        CheckTrue("engine: repetition history separates identities",
                  memcmp(idAfter, idHist3, 32) != 0);
        uint8_t hd2[32];
        OnlineHistoryDigest(hist, hd2);
        CheckTrue("engine: history digest deterministic", memcmp(hd, hd2, 32) == 0);
        std::vector<std::string> huge{std::string(70000, 'k')};
        uint8_t hdBig[32];
        CheckTrue("engine: oversized history key refused",
                  !OnlineHistoryDigest(huge, hdBig));
    }
    {
        GameState s = InitialState();
        std::vector<std::string> hist0{PositionKey(s)};
        uint8_t before[32], after[32];
        OnlineStateId(s, 0, hist0, before);
        CheckTrue("engine: e2e5 illegal", !OnlineTryMove(s, 52, 28, 0));
        CheckTrue("engine: black move on white turn illegal", !OnlineTryMove(s, 12, 28, 0));
        CheckTrue("engine: blocked bishop illegal", !OnlineTryMove(s, 61, 34, 0));
        OnlineStateId(s, 0, hist0, after);
        CheckTrue("engine: failed tries leave state untouched",
                  memcmp(before, after, 32) == 0);
    }
    {
        // promotion: white pawn on a7, kings tucked away
        GameState s{};
        s.b[60] = KING; s.b[4] = -KING; s.b[8] = PAWN;
        s.wt = true; s.castling = 0; s.ep = -1; s.half = 0;
        CheckTrue("engine: promotion needs a piece choice", !OnlineTryMove(s, 8, 0, 0));
        CheckTrue("engine: promote to queen", OnlineTryMove(s, 8, 0, QUEEN));
        CheckTrue("engine: queen on a8", s.b[0] == QUEEN);
    }
    {
        // castling: cleared kingside, rights intact
        GameState s{};
        s.b[60] = KING; s.b[63] = ROOK; s.b[4] = -KING;
        s.wt = true; s.castling = 1; s.ep = -1; s.half = 0;
        Move applied;
        CheckTrue("engine: castle kingside legal", OnlineTryMove(s, 60, 62, 0, &applied));
        CheckTrue("engine: castle flags + rook placed",
                  applied.isCastleK && s.b[62] == KING && s.b[61] == ROOK && s.b[63] == 0);
    }

    {
        // Round 6 (Packet 8 review): the manual-address status
        // decision and the UPnP specific-entry parser - the two
        // pure pieces of the router/address corrections.
        using S = OnlineStatus;
        CheckTrue("r6: private manual address warns",
                  OnlineManualAddrStatus(true, true, true) == S::CgnatWarning);
        CheckTrue("r6: private manual address warns even unmapped",
                  OnlineManualAddrStatus(true, false, false) == S::CgnatWarning);
        CheckTrue("r6: public manual + agreeing mapping is ready",
                  OnlineManualAddrStatus(false, true, true) == S::HostingWait);
        CheckTrue("r6: public manual + different mapping warns mismatch",
                  OnlineManualAddrStatus(false, true, false) == S::AddrMismatch);
        CheckTrue("r6: public manual + no mapping is manual-forward",
                  OnlineManualAddrStatus(false, false, false) == S::ManualForward);
        const char* kEntry =
            "<u:GetSpecificPortMappingEntryResponse "
            "xmlns:u=\"urn:schemas-upnp-org:service:WANIPConnection:1\">"
            "<NewInternalPort>51820</NewInternalPort>"
            "<NewInternalClient>192.168.1.50</NewInternalClient>"
            "<NewPortMappingDescription>Staunton-a1b2c3d4</NewPortMappingDescription>"
            "<NewEnabled>1</NewEnabled></u:GetSpecificPortMappingEntryResponse>";
        std::string client, desc;
        int port = 0;
        CheckTrue("r6: specific entry parses",
                  upnp::ParseSpecificMappingEntry(kEntry, client, port, desc));
        CheckTrue("r6: specific entry values",
                  client == "192.168.1.50" && port == 51820 &&
                  desc == "Staunton-a1b2c3d4");
        CheckTrue("r6: fault body does not parse as an entry",
                  !upnp::ParseSpecificMappingEntry(
                      "<s:Fault><faultstring>UPnPError</faultstring></s:Fault>",
                      client, port, desc));
    }
    {
        // Round 7 (Packet 9 review): the UPnP query has three
        // outcomes, and only a recognised 714 fault may claim
        // NotFound; the address classifier excludes every
        // special-purpose range.
        using Q = upnp::MappingQuery;
        std::string client, desc;
        int port = 0;
        const char* kEntry =
            "<NewInternalPort>51820</NewInternalPort>"
            "<NewInternalClient>192.168.1.50</NewInternalClient>"
            "<NewPortMappingDescription>Staunton-a1b2c3d4</NewPortMappingDescription>";
        CheckTrue("r7: answered 200 with entry is Found",
                  upnp::ClassifySpecificEntry(true, true, 0, kEntry,
                                              client, port, desc) == Q::Found);
        CheckTrue("r7: fault 714 is NotFound",
                  upnp::ClassifySpecificEntry(true, false, 714, "",
                                              client, port, desc) == Q::NotFound);
        CheckTrue("r7: fault 401 is Unknown, not NotFound",
                  upnp::ClassifySpecificEntry(true, false, 401, "",
                                              client, port, desc) == Q::Unknown);
        CheckTrue("r7: unanswered is Unknown",
                  upnp::ClassifySpecificEntry(false, false, 0, "",
                                              client, port, desc) == Q::Unknown);
        CheckTrue("r7: 200 with unparseable body is Unknown",
                  upnp::ClassifySpecificEntry(true, true, 0, "<html>nope</html>",
                                              client, port, desc) == Q::Unknown);
        CheckTrue("r7: link-local is not public",
                  upnp::IpIsPrivateOrShared("169.254.1.1"));
        CheckTrue("r7: TEST-NET-2 is not public",
                  upnp::IpIsPrivateOrShared("198.51.100.7"));
        CheckTrue("r7: TEST-NET-3 is not public",
                  upnp::IpIsPrivateOrShared("203.0.113.9"));
        CheckTrue("r7: benchmarking range is not public",
                  upnp::IpIsPrivateOrShared("198.18.0.5"));
        CheckTrue("r7: multicast is not public",
                  upnp::IpIsPrivateOrShared("224.0.0.1"));
        CheckTrue("r7: ordinary public address stays public",
                  !upnp::IpIsPrivateOrShared("8.8.8.8"));
    }
    {
        // Round 8 (Packet 10 review): strict IPv4 parsing and
        // the two globally-reachable exceptions inside
        // 192.0.0.0/24.
        unsigned o[4] = {0, 0, 0, 0};
        CheckTrue("r8: strict parser accepts a dotted quad",
                  upnp::ParseIpv4Strict("192.168.0.1", o) &&
                  o[0] == 192 && o[1] == 168 && o[2] == 0 && o[3] == 1);
        CheckTrue("r8: strict parser rejects an octet over 255",
                  !upnp::ParseIpv4Strict("256.1.1.1", o));
        CheckTrue("r8: strict parser rejects trailing characters",
                  !upnp::ParseIpv4Strict("1.2.3.4x", o));
        CheckTrue("r8: strict parser rejects a missing octet",
                  !upnp::ParseIpv4Strict("1.2.3", o));
        CheckTrue("r8: strict parser rejects an extra octet",
                  !upnp::ParseIpv4Strict("1.2.3.4.5", o));
        CheckTrue("r8: strict parser rejects an empty octet",
                  !upnp::ParseIpv4Strict("1..2.3", o));
        CheckTrue("r8: 192.0.0.9 is globally reachable",
                  !upnp::IpIsPrivateOrShared("192.0.0.9"));
        CheckTrue("r8: 192.0.0.10 is globally reachable",
                  !upnp::IpIsPrivateOrShared("192.0.0.10"));
        CheckTrue("r8: the rest of 192.0.0.0/24 is not public",
                  upnp::IpIsPrivateOrShared("192.0.0.8"));
        CheckTrue("r8: malformed input is not public",
                  upnp::IpIsPrivateOrShared("999.1.1.1"));
    }
    {
        // Round 9 (Packet 11 review): a creation response lost
        // after the router applied the mapping must not orphan
        // it. A fake router on loopback scripts the SOAP
        // exchanges; an empty script step means "apply, then
        // drop the connection without answering". Entry
        // responses echo the client/port/marker captured from
        // the creation request, as a real router would store
        // them; the HTTP framing is built after substitution,
        // so Content-Length describes the final body.
        OnlineNetInit();
        struct FakeRouter {
            OnlineSock listener = OnlineInvalidSock();
            uint16_t port = 0;
            std::thread th;
            std::vector<std::string> script;
            std::vector<std::string> requests;
            std::string capClient, capDesc;
            int capPort = 0;

            static std::string Tag(const std::string& xml, const char* tag) {
                std::string open = std::string("<") + tag + ">",
                            close = std::string("</") + tag + ">";
                size_t a = xml.find(open), b = xml.find(close);
                if (a == std::string::npos || b == std::string::npos || b < a)
                    return "";
                return xml.substr(a + open.size(), b - a - open.size());
            }
            std::string ReadRequest(OnlineSock c) {
                std::string buf;
                char tmp[1024];
                for (;;) {
                    // poll/WSAPoll, not select: an fd >=
                    // FD_SETSIZE must not abort the suite
                    // (audit 2026-12-22).
#ifdef _WIN32
                    WSAPOLLFD pfd{};
                    pfd.fd = c;
                    pfd.events = POLLIN;
                    if (WSAPoll(&pfd, 1, 2000) <= 0) break;
#else
                    pollfd pfd{};
                    pfd.fd = c;
                    pfd.events = POLLIN;
                    if (poll(&pfd, 1, 2000) <= 0) break;
#endif
                    int n = recv(c, tmp, int(sizeof tmp), 0);
                    if (n <= 0) break;
                    buf.append(tmp, size_t(n));
                    if (buf.find("</s:Envelope>") != std::string::npos) break;
                }
                return buf;
            }
            std::string Fill(std::string resp) {
                auto sub = [&resp](const char* ph, const std::string& v) {
                    size_t p = resp.find(ph);
                    if (p != std::string::npos)
                        resp.replace(p, strlen(ph), v);
                };
                sub("%CLIENT%", capClient);
                sub("%PORT%", std::to_string(capPort));
                sub("%DESC%", capDesc);
                return resp;
            }
            void Run() {
                for (const std::string& step : script) {
                    OnlineSock c = OnlineAccept(listener, 5000);
                    if (c == OnlineInvalidSock()) return;
                    std::string req = ReadRequest(c);
                    requests.push_back(req);
                    if (req.find("AddPortMapping") != std::string::npos) {
                        capClient = Tag(req, "NewInternalClient");
                        capDesc = Tag(req, "NewPortMappingDescription");
                        capPort = atoi(Tag(req, "NewInternalPort").c_str());
                    }
                    if (!step.empty()) {
                        bool fault = step.rfind("FAULT\n", 0) == 0;
                        std::string body =
                            Fill(step.substr(step.find('\n') + 1));
                        std::string resp =
                            std::string(fault
                                ? "HTTP/1.1 500 Internal Server Error\r\n"
                                : "HTTP/1.1 200 OK\r\n") +
                            "Content-Type: text/xml\r\nContent-Length: " +
                            std::to_string(body.size()) +
                            "\r\nConnection: close\r\n\r\n" + body;
                        send(c, resp.data(), int(resp.size()), 0);
                    }
                    OnlineCloseSock(c);
                }
            }
            void Start(std::vector<std::string> s) {
                script = std::move(s);
                th = std::thread([this] { Run(); });
            }
            void Join() { if (th.joinable()) th.join(); }
        };
        // Script steps carry a status tag and a body template;
        // the router frames the response after substitution.
        auto httpOk = [](const std::string& body) { return "OK\n" + body; };
        auto httpFault = [](int code) {
            return "FAULT\n"
                "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\">"
                "<s:Body><s:Fault><faultcode>s:Client</faultcode>"
                "<faultstring>UPnPError</faultstring><detail><UPnPError>"
                "<errorCode>" + std::to_string(code) +
                "</errorCode></UPnPError></detail></s:Fault></s:Body>"
                "</s:Envelope>";
        };
        const std::string entryBody =
            "<u:GetSpecificPortMappingEntryResponse "
            "xmlns:u=\"urn:schemas-upnp-org:service:WANIPConnection:1\">"
            "<NewInternalPort>%PORT%</NewInternalPort>"
            "<NewInternalClient>%CLIENT%</NewInternalClient>"
            "<NewPortMappingDescription>%DESC%</NewPortMappingDescription>"
            "<NewEnabled>1</NewEnabled>"
            "</u:GetSpecificPortMappingEntryResponse>";
        // Fix round helpers: an entry body with a hardcoded
        // description (the router echoes the captured marker
        // otherwise, and an Add overwrites that capture), an
        // entry forwarding to another device, and the generic
        // (table-scan) form of the latter.
        auto entryWithDesc = [&entryBody](const std::string& d) {
            std::string b = entryBody;
            b.replace(b.find("%DESC%"), 6, d);
            return b;
        };
        const std::string entryElsewhereBody =
            "<u:GetSpecificPortMappingEntryResponse "
            "xmlns:u=\"urn:schemas-upnp-org:service:WANIPConnection:1\">"
            "<NewInternalPort>51820</NewInternalPort>"
            "<NewInternalClient>192.0.2.50</NewInternalClient>"
            "<NewPortMappingDescription>OtherApplication</NewPortMappingDescription>"
            "<NewEnabled>1</NewEnabled>"
            "</u:GetSpecificPortMappingEntryResponse>";
        const std::string genericElsewhereBody =
            "<u:GetGenericPortMappingEntryResponse "
            "xmlns:u=\"urn:schemas-upnp-org:service:WANIPConnection:1\">"
            "<NewRemoteHost></NewRemoteHost>"
            "<NewExternalPort>51820</NewExternalPort>"
            "<NewProtocol>TCP</NewProtocol>"
            "<NewInternalPort>51820</NewInternalPort>"
            "<NewInternalClient>192.0.2.50</NewInternalClient>"
            "<NewEnabled>1</NewEnabled>"
            "<NewPortMappingDescription>OtherApplication</NewPortMappingDescription>"
            "<NewLeaseDuration>0</NewLeaseDuration>"
            "</u:GetGenericPortMappingEntryResponse>";

        FakeRouter fr;
        fr.listener = OnlineListen(0, &fr.port);
        CheckTrue("r9: fake router listening",
                  fr.listener != OnlineInvalidSock() && fr.port != 0);
        const std::string ctrl =
            "http://127.0.0.1:" + std::to_string(fr.port) + "/ctl";
        const char* svc = "urn:schemas-upnp-org:service:WANIPConnection:1";
        bool owned = true;

        // The router applies the mapping; the answer is lost.
        fr.Start({httpFault(714), ""});
        bool ok = upnp::AddMappingAt(ctrl, svc, 51820, owned,
                                     "Staunton-testmarker");
        fr.Join();
        CheckTrue("r9: lost creation response reports no mapping",
                  !ok && !owned);
        CheckTrue("r9: provisional record survives the lost response",
                  upnp::MappingRecordActive());
        // Round 10 (Packet 12 review): a direct call into the
        // creation core must not overwrite the outstanding
        // record. The router cannot resolve it (401: Unknown),
        // so the attempt on another port must refuse, send no
        // AddPortMapping, and leave the record untouched -
        // proven by the verified delete below still matching
        // the original entry.
        {
            size_t before = fr.requests.size();
            fr.Start({httpFault(401)});
            bool ok2 = upnp::AddMappingAt(ctrl, svc, 51821, owned,
                                          "Staunton-othermarker");
            fr.Join();
            CheckTrue("r10: direct creation refuses over an active record",
                      !ok2 && !owned);
            CheckTrue("r10: the original record is still held",
                      upnp::MappingRecordActive());
            CheckTrue("r10: no AddPortMapping was sent by the refusal",
                      fr.requests.size() == before + 1 &&
                      fr.requests.back().find("AddPortMapping") ==
                          std::string::npos);
        }
        // Teardown resolves it through the normal checks.
        fr.Start({httpOk(entryBody),
                  httpOk("<u:DeletePortMappingResponse/>")});
        CheckTrue("r9: teardown resolves the provisional record",
                  upnp::RemoveMapping());
        fr.Join();
        CheckTrue("r9: record cleared after the verified delete",
                  !upnp::MappingRecordActive());
        CheckTrue("r9: the delete was actually sent",
                  !fr.requests.empty() &&
                  fr.requests.back().find("DeletePortMapping") !=
                      std::string::npos);
        // Fix round: a creation 718 is not the end of the
        // story - the entry is re-queried and judged. Here the
        // re-query finds a foreign entry forwarding to us:
        // usable while enabled, never claimed.
        fr.Start({httpFault(714), httpFault(718),
                  httpOk(entryWithDesc("OtherApplication"))});
        {
            upnp::UpnpFailReason reason;
            int fault = 0;
            ok = upnp::AddMappingAtEx(ctrl, svc, "", 51820, owned,
                                      "Staunton-testmarker", reason, fault);
            fr.Join();
            CheckTrue("fix: 718 re-query finds foreign entry to us - usable unclaimed",
                      ok && !owned && !upnp::MappingRecordActive() &&
                      fault == 718);
        }
        // Clean creation and removal, end to end.
        fr.Start({httpFault(714), httpOk("<u:AddPortMappingResponse/>")});
        ok = upnp::AddMappingAt(ctrl, svc, 51820, owned,
                                "Staunton-testmarker");
        fr.Join();
        CheckTrue("r9: clean creation succeeds and is owned",
                  ok && owned && upnp::MappingRecordActive());
        fr.Start({httpOk(entryBody),
                  httpOk("<u:DeletePortMappingResponse/>")});
        CheckTrue("r9: clean removal succeeds", upnp::RemoveMapping());
        fr.Join();
        CheckTrue("r9: record cleared after clean removal",
                  !upnp::MappingRecordActive());
        // Batch 1A (audit M2): creation asks for a finite
        // lease, so a crash cannot leave a permanent forward.
        {
            bool leaseSeen = false;
            for (const std::string& r : fr.requests)
                if (r.find("<NewLeaseDuration>3600</NewLeaseDuration>") !=
                    std::string::npos)
                    leaseSeen = true;
            CheckTrue("1a: creation requests a finite lease", leaseSeen);
        }
        // A permanent-only router (fault 725) is refused by
        // owner policy: no automatic permanent forward, ever.
        fr.Start({httpFault(714), httpFault(725)});
        ok = upnp::AddMappingAt(ctrl, svc, 51820, owned,
                                "Staunton-testmarker");
        fr.Join();
        CheckTrue("1a: 725 permanent-only router is refused",
                  !ok && !owned && !upnp::MappingRecordActive());
        // A stale Staunton entry forwarding to us (crashed or
        // window-closed earlier session) is re-adopted under
        // the current marker with a fresh finite lease, so it
        // cannot lapse mid-session (1A review).
        const std::string staleMarker =
            "Staunton-0123456789abcdef0123456789abcdef";
        const std::string newMarker =
            "Staunton-fedcba9876543210fedcba9876543210";
        fr.capDesc = staleMarker;
        fr.capPort = 51820;
        fr.Start({httpOk(entryBody),
                  httpOk("<u:AddPortMappingResponse/>")});
        ok = upnp::AddMappingAt(ctrl, svc, 51820, owned, newMarker);
        fr.Join();
        CheckTrue("1a: stale Staunton entry re-adopted with fresh lease",
                  ok && owned && upnp::MappingRecordActive() &&
                  fr.requests.back().find(newMarker) != std::string::npos &&
                  fr.requests.back().find(
                      "<NewLeaseDuration>3600</NewLeaseDuration>") !=
                      std::string::npos);
        // Renewal gates (1A review blockers): not entitled ->
        // no request at all, even past the deadline.
        {
            size_t before = fr.requests.size();
            upnp::RenewMappingIfDue(1000, true);   // seeds schedule
            upnp::RenewMappingIfDue(1000 + 3600 * 1000, false);
            CheckTrue("1a: no renewal without entitlement",
                      fr.requests.size() == before);
        }
        // Entitled at the deadline: ownership query, then renew.
        fr.capDesc = newMarker;
        fr.Start({httpOk(entryBody),
                  httpOk("<u:AddPortMappingResponse/>")});
        upnp::RenewMappingIfDue(1000 + 1800 * 1000, true);
        fr.Join();
        CheckTrue("1a: entitled renewal re-verifies then renews",
                  fr.requests.size() >= 2 &&
                  fr.requests.back().find("AddPortMapping") !=
                      std::string::npos &&
                  upnp::MappingRecordActive());
        // Entry replaced under us: renewal refuses, record drops.
        fr.capDesc = "OtherApplication";
        fr.Start({httpOk(entryBody)});
        upnp::RenewMappingIfDue(1000 + 3600 * 1000, true);
        fr.Join();
        CheckTrue("1a: renewal refuses a replaced entry",
                  fr.requests.back().find("AddPortMapping") ==
                      std::string::npos &&
                  !upnp::MappingRecordActive());
        // Pending cleanup: never renewed, removal retried.
        fr.Start({httpFault(714), httpOk("<u:AddPortMappingResponse/>")});
        ok = upnp::AddMappingAt(ctrl, svc, 51820, owned, newMarker);
        fr.Join();
        fr.capDesc = newMarker;
        upnp::MarkPendingCleanup();
        {
            size_t before = fr.requests.size();
            upnp::RenewMappingIfDue(5000, true);
            upnp::RenewMappingIfDue(5000 + 3600 * 1000, true);
            CheckTrue("1a: pending cleanup is never renewed",
                      fr.requests.size() == before &&
                      upnp::MappingRecordActive());
        }
        upnp::RetryPendingRemoval(10000);        // seeds schedule
        fr.Start({httpOk(entryBody),
                  httpOk("<u:DeletePortMappingResponse/>")});
        upnp::RetryPendingRemoval(10000 + 30000);  // backoff elapsed
        fr.Join();
        CheckTrue("1a: pending cleanup removal retries and clears",
                  !upnp::MappingRecordActive() &&
                  fr.requests.back().find("DeletePortMapping") !=
                      std::string::npos);
        // A foreign entry forwarding to us is used, never claimed;
        // a malformed Staunton- prefix is foreign too.
        fr.capDesc = "Staunton-nothex";
        fr.Start({httpOk(entryBody)});
        ok = upnp::AddMappingAt(ctrl, svc, 51820, owned, newMarker);
        fr.Join();
        CheckTrue("1a: malformed marker is not claimed",
                  ok && !owned && !upnp::MappingRecordActive());
        // A disabled foreign entry forwards nothing: not usable.
        {
            std::string disabledBody = entryBody;
            size_t p = disabledBody.find("<NewEnabled>1</NewEnabled>");
            disabledBody.replace(p, 26, "<NewEnabled>0</NewEnabled>");
            fr.capDesc = "OtherApplication";
            fr.Start({httpOk(disabledBody)});
            ok = upnp::AddMappingAt(ctrl, svc, 51820, owned, newMarker);
            fr.Join();
            CheckTrue("1a: disabled foreign entry is not usable",
                      !ok && !owned && !upnp::MappingRecordActive());
        }
        // Fix round: re-adoption refused with 718 (firmware
        // that will not treat Add as overwrite-renew) adopts
        // the still-enabled stale entry under its existing
        // marker, and renewal - due at once - moves it to the
        // session marker with a fresh lease.
        fr.capDesc = staleMarker;
        fr.capPort = 51820;
        fr.Start({httpOk(entryBody), httpFault(718),
                  httpOk(entryWithDesc(staleMarker))});
        {
            upnp::UpnpFailReason reason;
            int fault = 0;
            ok = upnp::AddMappingAtEx(ctrl, svc, "", 51820, owned, newMarker,
                                      reason, fault);
            fr.Join();
            CheckTrue("fix: 718 re-adoption adopts under the stale marker",
                      ok && owned && upnp::MappingRecordActive() &&
                      fault == 718);
        }
        fr.Start({httpOk(entryWithDesc(staleMarker)),
                  httpOk("<u:AddPortMappingResponse/>")});
        upnp::RenewMappingIfDue(2000, true);  // due immediately
        fr.Join();
        CheckTrue("fix: renewal after 718-adoption re-adopts under new marker",
                  fr.requests.back().find("AddPortMapping") !=
                      std::string::npos &&
                  fr.requests.back().find(newMarker) !=
                      std::string::npos &&
                  upnp::MappingRecordActive());
        fr.Start({httpOk(entryBody),
                  httpOk("<u:DeletePortMappingResponse/>")});
        CheckTrue("1a: claimed stale entry still deletes",
                  upnp::RemoveMapping());
        fr.Join();
        // Lost re-adoption response: ambiguous, reported as
        // failure, both markers recorded; renewal resolves.
        fr.capDesc = staleMarker;
        fr.Start({httpOk(entryBody), ""});
        ok = upnp::AddMappingAt(ctrl, svc, 51820, owned, newMarker);
        fr.Join();
        CheckTrue("1a: ambiguous re-adoption reports failure",
                  !ok && !owned && upnp::MappingRecordActive());
        fr.capDesc = newMarker;  // the new marker did land
        fr.Start({httpOk(entryBody),
                  httpOk("<u:AddPortMappingResponse/>")});
        upnp::RenewMappingIfDue(2000, true);  // due immediately
        fr.Join();
        CheckTrue("1a: renewal resolves ambiguous re-adoption",
                  fr.requests.back().find("AddPortMapping") !=
                      std::string::npos &&
                  upnp::MappingRecordActive());
        fr.Start({httpOk(entryBody),
                  httpOk("<u:DeletePortMappingResponse/>")});
        CheckTrue("1a: resolved entry deletes cleanly",
                  upnp::RemoveMapping());
        fr.Join();
        // Empty description never matches ownership (round 3
        // blocker): not deleted, not renewed, not promoted.
        fr.Start({httpFault(714), httpOk("<u:AddPortMappingResponse/>")});
        ok = upnp::AddMappingAt(ctrl, svc, 51820, owned, newMarker);
        fr.Join();
        {
            std::string noDesc = entryBody;
            size_t p = noDesc.find("%DESC%");
            noDesc.replace(p, 6, "");
            fr.Start({httpOk(noDesc)});
            CheckTrue("1a: empty description is not deleted",
                      upnp::RemoveMapping() &&
                      !upnp::MappingRecordActive() &&
                      fr.requests.back().find("DeletePortMapping") ==
                          std::string::npos);
            fr.Join();
        }
        // Ambiguous re-adoption, old marker remained: prompt
        // resolution re-adopts under the new marker (round 3).
        fr.capDesc = staleMarker;
        fr.capPort = 51820;
        fr.Start({httpOk(entryBody), ""});
        ok = upnp::AddMappingAt(ctrl, svc, 51820, owned, newMarker);
        fr.Join();
        CheckTrue("1a: ambiguous re-adoption (old remained) fails first",
                  !ok && upnp::MappingRecordActive());
        fr.Start({httpOk(entryBody),
                  httpOk("<u:AddPortMappingResponse/>")});
        upnp::RenewMappingIfDue(3000, true);  // due immediately
        fr.Join();
        CheckTrue("1a: prompt resolution re-adopts under new marker",
                  fr.requests.back().find("AddPortMapping") !=
                      std::string::npos &&
                  fr.requests.back().find(newMarker) !=
                      std::string::npos &&
                  upnp::MappingRecordActive());
        fr.capDesc = newMarker;
        fr.Start({httpOk(entryBody),
                  httpOk("<u:DeletePortMappingResponse/>")});
        CheckTrue("1a: resolved entry deletes cleanly (old-remained)",
                  upnp::RemoveMapping());
        fr.Join();
        // Ambiguous re-adoption, entry gone: recreation uses
        // the NEW marker, never the stale one (round 4).
        fr.capDesc = staleMarker;
        fr.capPort = 51820;
        fr.Start({httpOk(entryBody), ""});
        ok = upnp::AddMappingAt(ctrl, svc, 51820, owned, newMarker);
        fr.Join();
        fr.Start({httpFault(714),
                  httpOk("<u:AddPortMappingResponse/>")});
        upnp::RenewMappingIfDue(4000, true);
        fr.Join();
        CheckTrue("1a: NotFound recreation uses the new marker",
                  fr.requests.back().find(newMarker) !=
                      std::string::npos &&
                  fr.requests.back().find(staleMarker) ==
                      std::string::npos &&
                  upnp::MappingRecordActive());
        fr.capDesc = newMarker;
        fr.Start({httpOk(entryBody),
                  httpOk("<u:DeletePortMappingResponse/>")});
        CheckTrue("1a: recreated entry deletes cleanly",
                  upnp::RemoveMapping());
        fr.Join();
        // Empty description is not renewed either.
        fr.Start({httpFault(714), httpOk("<u:AddPortMappingResponse/>")});
        ok = upnp::AddMappingAt(ctrl, svc, 51820, owned, newMarker);
        fr.Join();
        {
            std::string noDesc = entryBody;
            size_t p = noDesc.find("%DESC%");
            noDesc.replace(p, 6, "");
            size_t before = fr.requests.size();
            fr.Start({httpOk(noDesc)});
            upnp::RenewMappingIfDue(5000, true);
            upnp::RenewMappingIfDue(5000 + 1800 * 1000, true);
            fr.Join();
            CheckTrue("1a: empty description is not renewed",
                      fr.requests.size() == before + 1 &&
                      fr.requests.back().find("AddPortMapping") ==
                          std::string::npos &&
                      !upnp::MappingRecordActive());
        }
        // Lost then restored: the warning state clears when a
        // later renewal verifies forwarding again (1B).
        fr.Start({httpFault(714), httpOk("<u:AddPortMappingResponse/>")});
        ok = upnp::AddMappingAt(ctrl, svc, 51820, owned, newMarker);
        fr.Join();
        upnp::RenewMappingIfDue(6000, true);  // first tick schedules
        // Fix round: the recreation Add faults 718, so renewal
        // re-queries; the entry is still absent (714) - lost.
        fr.Start({httpFault(714), httpFault(718), httpFault(714)});
        upnp::RenewMappingIfDue(6000 + 1800000, true);  // due: gone, recreation fails
        fr.Join();
        CheckTrue("1b: recreation failure reports mapping lost",
                  upnp::ConsumeMappingLost() &&
                  !upnp::ConsumeMappingRestored());
        fr.Start({httpFault(714),
                  httpOk("<u:AddPortMappingResponse/>")});
        upnp::RenewMappingIfDue(6000 + 1800000 + 60000, true);
        fr.Join();
        CheckTrue("1b: successful retry reports mapping restored",
                  upnp::ConsumeMappingRestored() &&
                  upnp::MappingRecordActive());
        fr.capDesc = newMarker;
        fr.Start({httpOk(entryBody),
                  httpOk("<u:DeletePortMappingResponse/>")});
        CheckTrue("1b: restored entry deletes cleanly",
                  upnp::RemoveMapping());
        fr.Join();
        // ---- Fix round (17 Dec 2026): the DG8045 failure
        // classes. The pre-check no longer vetoes hosting on
        // an inconclusive answer: 501s fall back to the
        // generic table scan, and an unestablished slot is
        // settled by Add + verify. 718 is judged by re-query,
        // never taken as a bare refusal.
        {
            upnp::UpnpFailReason reason;
            int fault = 0;
            // (a) specific query faults 501 twice; the scan
            // finds the table empty (713); creation proceeds.
            fr.Start({httpFault(501), httpFault(501), httpFault(713),
                      httpOk("<u:AddPortMappingResponse/>")});
            ok = upnp::AddMappingAtEx(ctrl, svc, "", 51820, owned, newMarker,
                                      reason, fault);
            fr.Join();
            CheckTrue("fix: 501 pre-check + empty scan creates the mapping",
                      ok && owned && upnp::MappingRecordActive() &&
                      reason == upnp::UpnpFailReason::NoFailure);
            fr.Start({httpOk(entryBody),
                      httpOk("<u:DeletePortMappingResponse/>")});
            CheckTrue("fix: scan-created entry deletes cleanly",
                      upnp::RemoveMapping());
            fr.Join();
            // (b) the scan finds the port forwarded elsewhere:
            // occupied, and no Add is ever sent.
            size_t before = fr.requests.size();
            fr.Start({httpFault(501), httpFault(501),
                      httpOk(genericElsewhereBody)});
            ok = upnp::AddMappingAtEx(ctrl, svc, "", 51820, owned, newMarker,
                                      reason, fault);
            fr.Join();
            CheckTrue("fix: scan finds the port elsewhere - occupied, no Add",
                      !ok && !owned && !upnp::MappingRecordActive() &&
                      reason == upnp::UpnpFailReason::PortOccupied &&
                      fr.requests.size() == before + 3);
            // (c) scan inconclusive (501): Add succeeds but
            // verification finds the port elsewhere - the Add
            // did not establish our forwarding.
            fr.Start({httpFault(501), httpFault(501), httpFault(501),
                      httpOk("<u:AddPortMappingResponse/>"),
                      httpOk(entryElsewhereBody)});
            ok = upnp::AddMappingAtEx(ctrl, svc, "", 51820, owned, newMarker,
                                      reason, fault);
            fr.Join();
            CheckTrue("fix: unverified Add landing elsewhere is occupied",
                      !ok && !owned && !upnp::MappingRecordActive() &&
                      reason == upnp::UpnpFailReason::PortOccupied);
            // (d) scan inconclusive, Add succeeds, verification
            // confirms our entry: owned.
            fr.Start({httpFault(501), httpFault(501), httpFault(501),
                      httpOk("<u:AddPortMappingResponse/>"),
                      httpOk(entryBody)});
            ok = upnp::AddMappingAtEx(ctrl, svc, "", 51820, owned, newMarker,
                                      reason, fault);
            fr.Join();
            CheckTrue("fix: unverified Add verified as ours is owned",
                      ok && owned && upnp::MappingRecordActive());
            fr.Start({httpOk(entryBody),
                      httpOk("<u:DeletePortMappingResponse/>")});
            CheckTrue("fix: verified entry deletes cleanly",
                      upnp::RemoveMapping());
            fr.Join();
            // (f) fresh 718, re-query finds nothing: conflict.
            fr.Start({httpFault(714), httpFault(718), httpFault(714)});
            ok = upnp::AddMappingAtEx(ctrl, svc, "", 51820, owned, newMarker,
                                      reason, fault);
            fr.Join();
            CheckTrue("fix: fresh 718 with no entry is a conflict",
                      !ok && !owned && !upnp::MappingRecordActive() &&
                      reason == upnp::UpnpFailReason::MappingConflict &&
                      fault == 718);
            // (g) fresh 718, re-query finds the port elsewhere.
            fr.Start({httpFault(714), httpFault(718),
                      httpOk(entryElsewhereBody)});
            ok = upnp::AddMappingAtEx(ctrl, svc, "", 51820, owned, newMarker,
                                      reason, fault);
            fr.Join();
            CheckTrue("fix: fresh 718 with the port elsewhere is occupied",
                      !ok && !owned && !upnp::MappingRecordActive() &&
                      reason == upnp::UpnpFailReason::PortOccupied &&
                      fault == 718);
            // (h) renewal 718 with our entry still standing:
            // not a loss; re-verification on a 10-minute
            // cadence instead of the half-life.
            fr.Start({httpFault(714),
                      httpOk("<u:AddPortMappingResponse/>")});
            ok = upnp::AddMappingAt(ctrl, svc, 51820, owned, newMarker);
            fr.Join();
            upnp::RenewMappingIfDue(7000, true);  // seeds schedule
            fr.Start({httpOk(entryBody), httpFault(718),
                      httpOk(entryBody)});
            upnp::RenewMappingIfDue(7000 + 1800000, true);
            fr.Join();
            CheckTrue("fix: renewal 718 with entry standing is not a loss",
                      upnp::MappingRecordActive() &&
                      !upnp::ConsumeMappingLost());
            before = fr.requests.size();
            fr.Start({httpOk(entryBody),
                      httpOk("<u:AddPortMappingResponse/>")});
            upnp::RenewMappingIfDue(7000 + 1800000 + 599999, true);
            CheckTrue("fix: 718 re-verification is not due before 10 minutes",
                      fr.requests.size() == before);
            upnp::RenewMappingIfDue(7000 + 1800000 + 600000, true);
            fr.Join();
            CheckTrue("fix: 718 re-verification renews at 10 minutes",
                      fr.requests.size() == before + 2 &&
                      fr.requests.back().find("AddPortMapping") !=
                          std::string::npos &&
                      upnp::MappingRecordActive());
            fr.Start({httpOk(entryBody),
                      httpOk("<u:DeletePortMappingResponse/>")});
            CheckTrue("fix: 718-watched entry deletes cleanly",
                      upnp::RemoveMapping());
            fr.Join();
            // (i) an outstanding record is resolved against
            // the candidate (verified delete) before the new
            // mapping is recorded - never overwritten.
            fr.Start({httpFault(714),
                      httpOk("<u:AddPortMappingResponse/>")});
            ok = upnp::AddMappingAt(ctrl, svc, 51820, owned, newMarker);
            fr.Join();
            before = fr.requests.size();
            fr.Start({httpOk(entryBody),
                      httpOk("<u:DeletePortMappingResponse/>"),
                      httpFault(714),
                      httpOk("<u:AddPortMappingResponse/>")});
            ok = upnp::AddMappingAtEx(ctrl, svc, "", 51820, owned, newMarker,
                                      reason, fault);
            fr.Join();
            CheckTrue("fix: outstanding record resolved, then recreated",
                      ok && owned && upnp::MappingRecordActive() &&
                      fr.requests[before + 1].find("DeletePortMapping") !=
                          std::string::npos &&
                      fr.requests.back().find("AddPortMapping") !=
                          std::string::npos);
            fr.Start({httpOk(entryBody),
                      httpOk("<u:DeletePortMappingResponse/>")});
            CheckTrue("fix: recreated entry deletes cleanly",
                      upnp::RemoveMapping());
            fr.Join();
        }
        // Second-bind exclusivity: the stale-adoption argument
        // rests on a successful bind excluding another owner.
        {
            uint16_t boundPort = 0;
            OnlineSock first = OnlineListen(0, &boundPort);
            CheckTrue("1a: first listener binds",
                      first != OnlineInvalidSock() && boundPort != 0);
            uint16_t p2 = 0;
            OnlineSock second = OnlineListen(boundPort, &p2);
            CheckTrue("1a: second bind to same port fails",
                      second == OnlineInvalidSock());
            if (second != OnlineInvalidSock()) OnlineCloseSock(second);
#ifdef _WIN32
            // Even a SO_REUSEADDR bind must fail against the
            // exclusive listener.
            OnlineSock raw = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            BOOL reuse = TRUE;
            CheckTrue("1a: reuse test socket valid and configured",
                      raw != OnlineInvalidSock() &&
                      setsockopt(raw, SOL_SOCKET, SO_REUSEADDR,
                                 (const char*)&reuse, sizeof reuse) == 0);
            sockaddr_in a{};
            a.sin_family = AF_INET;
            a.sin_addr.s_addr = htonl(INADDR_ANY);
            a.sin_port = htons(boundPort);
            CheckTrue("1a: SO_REUSEADDR bind also fails (Windows)",
                      bind(raw, (sockaddr*)&a, sizeof a) != 0);
            OnlineCloseSock(raw);
#endif
            OnlineCloseSock(first);
        }
        // ---- ChatGPT delta round (BLOCKER 2): candidate
        // iteration must not discard an unresolved record.
        // Candidate A applies the mapping but its answer is
        // lost; candidate B (a DIFFERENT connection device)
        // would report NotFound. B's NotFound must never
        // clear A's record, and no replacement Add may
        // proceed: iteration stops with the record preserved
        // for verified cleanup against A's own endpoint. A
        // same-table sibling endpoint (same
        // WANConnectionDevice), by contrast, may decide
        // once A's endpoint is transport-dead.
        {
            using R = upnp::UpnpFailReason;
            const std::string extBody =
                "<u:GetExternalIPAddressResponse "
                "xmlns:u=\"urn:schemas-upnp-org:service:WANIPConnection:1\">"
                "<NewExternalIPAddress>8.8.8.8</NewExternalIPAddress>"
                "</u:GetExternalIPAddressResponse>";
            FakeRouter frB;
            frB.listener = OnlineListen(0, &frB.port);
            CheckTrue("delta: second fake router listening",
                      frB.listener != OnlineInvalidSock() && frB.port != 0);
            const std::string ctrlB =
                "http://127.0.0.1:" + std::to_string(frB.port) + "/ctl";
            std::string extIp;
            R reason = R::NoFailure;
            int fault = 0;
            // A applies the mapping; the answer is lost.
            fr.Start({httpOk(extBody), httpFault(714), ""});
            bool okc = upnp::AddMappingCandidatesEx(
                {{ctrl, svc, "uuid-conn-a", ""}, {ctrlB, svc, "uuid-conn-b", ""}},
                51820, extIp, owned, newMarker, reason, fault);
            fr.Join();
            CheckTrue("delta: ambiguous creation stops iteration, record preserved",
                      !okc && reason == R::RecordUnresolved &&
                      upnp::MappingRecordActive());
            CheckTrue("delta: candidate B never probed, no replacement Add",
                      frB.requests.empty());
            // Verified cleanup against A's recorded endpoint
            // settles the record.
            fr.Start({httpOk(entryBody),
                      httpOk("<u:DeletePortMappingResponse/>")});
            CheckTrue("delta: cleanup at recorded endpoint clears the record",
                      upnp::RemoveMapping() && !upnp::MappingRecordActive());
            fr.Join();
            // Same-table sibling: A ambiguous again, then
            // A's endpoint goes transport-dead (script
            // exhausted); B shares A's connectionDeviceId,
            // so B may decide: resolution finds our entry,
            // deletes it, and B's own creation proceeds.
            fr.Start({httpOk(extBody), httpFault(714), ""});
            okc = upnp::AddMappingCandidatesEx(
                {{ctrl, svc, "uuid-conn-a", ""}},
                51820, extIp, owned, newMarker, reason, fault);
            fr.Join();
            CheckTrue("delta: ambiguous creation again leaves the record",
                      !okc && upnp::MappingRecordActive());
            const std::string oursAtB =
                "<u:GetSpecificPortMappingEntryResponse "
                "xmlns:u=\"urn:schemas-upnp-org:service:WANIPConnection:1\">"
                "<NewInternalPort>51820</NewInternalPort>"
                "<NewInternalClient>" + fr.capClient + "</NewInternalClient>"
                "<NewPortMappingDescription>" + newMarker +
                "</NewPortMappingDescription>"
                "<NewEnabled>1</NewEnabled>"
                "</u:GetSpecificPortMappingEntryResponse>";
            frB.Start({httpOk(extBody), httpOk(oursAtB),
                       httpOk("<u:DeletePortMappingResponse/>"),
                       httpFault(714),
                       httpOk("<u:AddPortMappingResponse/>")});
            okc = upnp::AddMappingCandidatesEx(
                {{ctrlB, svc, "uuid-conn-a", ""}},
                51820, extIp, owned, newMarker, reason, fault);
            frB.Join();
            CheckTrue("delta: same-table sibling resolves, then recreates",
                      okc && owned && upnp::MappingRecordActive() &&
                      frB.requests.size() == 5 &&
                      frB.requests[2].find("DeletePortMapping") !=
                          std::string::npos &&
                      frB.requests.back().find("AddPortMapping") !=
                          std::string::npos);
            frB.Start({httpOk(entryBody),
                       httpOk("<u:DeletePortMappingResponse/>")});
            CheckTrue("delta: sibling-created entry deletes cleanly",
                      upnp::RemoveMapping() && !upnp::MappingRecordActive());
            frB.Join();
            OnlineCloseSock(frB.listener);
        }
        // ---- ChatGPT delta-2 round: the mapping-table
        // identity is the WANConnectionDevice, not the
        // root. One root gateway hosts TWO connection
        // devices (two PVCs) with different tables.
        // Candidate A (conn-1) applies the mapping, answer
        // lost; A's endpoint then goes transport-dead.
        // Candidate B (conn-2, SAME root) would report
        // NotFound - under the old root-UDN identity that
        // NotFound cleared A's record while A's mapping
        // might still exist. Now: B is foreign evidence,
        // the record survives, iteration stops, and no
        // replacement Add proceeds. A same-connection-
        // device sibling (conn-1 at another endpoint) may
        // still decide and recreate.
        {
            using R = upnp::UpnpFailReason;
            const std::string extBody =
                "<u:GetExternalIPAddressResponse "
                "xmlns:u=\"urn:schemas-upnp-org:service:WANIPConnection:1\">"
                "<NewExternalIPAddress>8.8.8.8</NewExternalIPAddress>"
                "</u:GetExternalIPAddressResponse>";
            FakeRouter frB;
            frB.listener = OnlineListen(0, &frB.port);
            CheckTrue("delta2: second fake router listening",
                      frB.listener != OnlineInvalidSock() && frB.port != 0);
            const std::string ctrlB =
                "http://127.0.0.1:" + std::to_string(frB.port) + "/ctl";
            std::string extIp;
            R reason = R::NoFailure;
            int fault = 0;
            // Resolution queries to a transport-dead A sit
            // in its accept backlog; drain before scripted
            // starts so a stale connection cannot consume a
            // script step (the NIT 1 block's drainA pattern).
            auto drainA2 = [&fr]() {
                for (;;) {
                    OnlineSock stale = OnlineAccept(fr.listener, 50);
                    if (stale == OnlineInvalidSock()) break;
                    OnlineCloseSock(stale);
                }
            };
            // A (conn-1) applies the mapping; answer lost.
            drainA2(); // delta-1's dead-endpoint queries may linger
            fr.Start({httpOk(extBody), httpFault(714), ""});
            bool okc = upnp::AddMappingCandidatesEx(
                {{ctrl, svc, "uuid:conn-1", "uuid:root-1"}},
                51820, extIp, owned, newMarker, reason, fault);
            fr.Join();
            CheckTrue("delta2: ambiguous creation leaves the record",
                      !okc && reason == R::RecordUnresolved &&
                      upnp::MappingRecordActive());
            // B (conn-2, same root) attempts: A's endpoint
            // is transport-dead (script exhausted), B would
            // answer NotFound. B must not decide: the only
            // request B may receive is the external-IP
            // probe - no resolution query, no Add.
            frB.Start({httpOk(extBody), httpFault(714),
                       httpOk("<u:AddPortMappingResponse/>")});
            okc = upnp::AddMappingCandidatesEx(
                {{ctrlB, svc, "uuid:conn-2", "uuid:root-1"}},
                51820, extIp, owned, newMarker, reason, fault);
            frB.Join();
            CheckTrue("delta2: same-root foreign table cannot clear the record",
                      !okc && reason == R::RecordUnresolved &&
                      upnp::MappingRecordActive());
            CheckTrue("delta2: foreign endpoint got no resolution query or Add",
                      frB.requests.size() == 1 &&
                      frB.requests[0].find("GetExternalIPAddress") !=
                          std::string::npos);
            // Verified cleanup against A's recorded endpoint
            // settles the record.
            drainA2();
            fr.Start({httpOk(entryBody),
                      httpOk("<u:DeletePortMappingResponse/>")});
            CheckTrue("delta2: cleanup at recorded endpoint clears the record",
                      upnp::RemoveMapping() && !upnp::MappingRecordActive());
            fr.Join();
            // Same connection device, other endpoint: A
            // ambiguous again, A transport-dead; B carries
            // conn-1, so B may decide and recreate.
            drainA2();
            fr.Start({httpOk(extBody), httpFault(714), ""});
            okc = upnp::AddMappingCandidatesEx(
                {{ctrl, svc, "uuid:conn-1", "uuid:root-1"}},
                51820, extIp, owned, newMarker, reason, fault);
            fr.Join();
            CheckTrue("delta2: ambiguous creation again leaves the record",
                      !okc && upnp::MappingRecordActive());
            const std::string oursAtB =
                "<u:GetSpecificPortMappingEntryResponse "
                "xmlns:u=\"urn:schemas-upnp-org:service:WANIPConnection:1\">"
                "<NewInternalPort>51820</NewInternalPort>"
                "<NewInternalClient>" + fr.capClient + "</NewInternalClient>"
                "<NewPortMappingDescription>" + newMarker +
                "</NewPortMappingDescription>"
                "<NewEnabled>1</NewEnabled>"
                "</u:GetSpecificPortMappingEntryResponse>";
            frB.Start({httpOk(extBody), httpOk(oursAtB),
                       httpOk("<u:DeletePortMappingResponse/>"),
                       httpFault(714),
                       httpOk("<u:AddPortMappingResponse/>")});
            okc = upnp::AddMappingCandidatesEx(
                {{ctrlB, svc, "uuid:conn-1", "uuid:root-1"}},
                51820, extIp, owned, newMarker, reason, fault);
            frB.Join();
            CheckTrue("delta2: same-connection-device sibling resolves, recreates",
                      okc && owned && upnp::MappingRecordActive() &&
                      frB.requests.size() == 6 &&
                      frB.requests[3].find("DeletePortMapping") !=
                          std::string::npos &&
                      frB.requests.back().find("AddPortMapping") !=
                          std::string::npos);
            frB.Start({httpOk(entryBody),
                       httpOk("<u:DeletePortMappingResponse/>")});
            CheckTrue("delta2: sibling-created entry deletes cleanly",
                      upnp::RemoveMapping() && !upnp::MappingRecordActive());
            frB.Join();
            OnlineCloseSock(frB.listener);
        }
        // ---- ChatGPT delta round (NIT 1): the gate's LAN
        // exit retires a mapping the shared-address path
        // already created; unconfirmed removal keeps the
        // record as pending cleanup.
        {
            using R = upnp::UpnpFailReason;
            // Dead-endpoint probes (the sibling test's, and
            // each HostBegin teardown's removal attempt
            // against an unscripted router) leave half-closed
            // connections in router A's accept backlog; drain
            // before every scripted start so a stale
            // connection cannot consume a script step.
            auto drainA = [&fr]() {
                for (;;) {
                    OnlineSock stale = OnlineAccept(fr.listener, 50);
                    if (stale == OnlineInvalidSock()) break;
                    OnlineCloseSock(stale);
                }
            };
            drainA();
            fr.Start({httpFault(714),
                      httpOk("<u:AddPortMappingResponse/>")});
            bool okm = upnp::AddMappingAt(ctrl, svc, 51820, owned, newMarker);
            fr.Join();
            CheckTrue("delta: mapping created before the LAN choice",
                      okm && owned && upnp::MappingRecordActive());
            OnlineTestForceUpnp(true, "100.64.1.2", R::NoFailure, 0);
            CheckTrue("delta: shared-address host sits in the gate",
                      OnlineHostBegin(0, 0, 52110, true, "") &&
                      gOnline.status == OnlineStatus::HostGate &&
                      !gOnline.codeReady);
            drainA();
            fr.Start({httpOk(entryBody),
                      httpOk("<u:DeletePortMappingResponse/>")});
            CheckTrue("delta: LAN choice retires the mapping, builds LAN code",
                      OnlineHostChooseLan() && gOnline.codeReady &&
                      !gOnline.upnpOk && !upnp::MappingRecordActive());
            fr.Join();
            OnlineShutdown();
            // Unconfirmed removal: the record is retained and
            // the background retry settles it later.
            drainA();
            fr.Start({httpFault(714),
                      httpOk("<u:AddPortMappingResponse/>")});
            okm = upnp::AddMappingAt(ctrl, svc, 51820, owned, newMarker);
            fr.Join();
            CheckTrue("delta: mapping recreated for the retry case",
                      okm && upnp::MappingRecordActive());
            OnlineTestForceUpnp(true, "100.64.1.2", R::NoFailure, 0);
            CheckTrue("delta: shared-address host gated again",
                      OnlineHostBegin(0, 0, 52111, true, "") &&
                      gOnline.status == OnlineStatus::HostGate);
            drainA();
            fr.Start({""}); // verification query dropped: unproven
            CheckTrue("delta: LAN choice keeps an unconfirmed record",
                      OnlineHostChooseLan() && gOnline.codeReady &&
                      upnp::MappingRecordActive());
            fr.Join();
            drainA();
            fr.Start({httpOk(entryBody),
                      httpOk("<u:DeletePortMappingResponse/>")});
            upnp::RetryPendingRemoval(1000); // first tick schedules the retry
            upnp::RetryPendingRemoval(1000 + 30000); // due: settles it
            CheckTrue("delta: pending-cleanup retry settles the record",
                      !upnp::MappingRecordActive());
            fr.Join();
            OnlineShutdown();
            OnlineTestForceUpnp(false, "", R::NoFailure, 0); // clear the force
        }
        // ---- ChatGPT delta-5 round: unexpanded entities
        // must not forge mapping-table identity. Two
        // descriptions declare the same DTD entity name
        // for DIFFERENT connection-device UUIDs; both
        // spell their UDN "&connection;". The parser
        // skips DOCTYPEs, so the value is unknowable:
        // both identities must be empty, and candidate B
        // must not clear candidate A's unresolved record.
        // An unresolved controlURL, separately, may be
        // probed but must never reach the claim path.
        {
            using R = upnp::UpnpFailReason;
            const std::string extBody =
                "<u:GetExternalIPAddressResponse "
                "xmlns:u=\"urn:schemas-upnp-org:service:WANIPConnection:1\">"
                "<NewExternalIPAddress>8.8.8.8</NewExternalIPAddress>"
                "</u:GetExternalIPAddressResponse>";
            FakeRouter frB;
            frB.listener = OnlineListen(0, &frB.port);
            CheckTrue("delta5: second fake router listening",
                      frB.listener != OnlineInvalidSock() && frB.port != 0);
            const std::string ctrlB =
                "http://127.0.0.1:" + std::to_string(frB.port) + "/ctl";
            auto drainA5 = [&fr]() {
                for (;;) {
                    OnlineSock stale = OnlineAccept(fr.listener, 50);
                    if (stale == OnlineInvalidSock()) break;
                    OnlineCloseSock(stale);
                }
            };
            auto entityDesc = [](const std::string& uuid) {
                return "<!DOCTYPE root [<!ENTITY connection \"" + uuid +
                       "\">]><root><device><UDN>uuid:root-1</UDN>"
                       "<deviceList><device><deviceType>"
                       "urn:schemas-upnp-org:device:WANConnectionDevice:1"
                       "</deviceType><UDN>&connection;</UDN>"
                       "<serviceList><service><serviceType>"
                       "urn:schemas-upnp-org:service:WANIPConnection:1"
                       "</serviceType><controlURL>/ctl</controlURL>"
                       "</service></serviceList></device>"
                       "</deviceList></device></root>";
            };
            std::vector<upnp::UpnpCandidate> candA, candB;
            CheckTrue("delta5: same entity name, different UUIDs, both unproven",
                      upnp::ParseDescriptionServices(
                          entityDesc("uuid:connection-A"),
                          "http://127.0.0.1:" + std::to_string(fr.port) +
                              "/desc.xml",
                          candA) &&
                      upnp::ParseDescriptionServices(
                          entityDesc("uuid:connection-B"),
                          "http://127.0.0.1:" + std::to_string(frB.port) +
                              "/desc.xml",
                          candB) &&
                      candA.size() == 1 && candB.size() == 1 &&
                      candA[0].controlUrl == ctrl &&
                      candB[0].controlUrl == ctrlB &&
                      candA[0].connectionDeviceId.empty() &&
                      candB[0].connectionDeviceId.empty());
            std::string extIp;
            R reason = R::NoFailure;
            int fault = 0;
            drainA5();
            fr.Start({httpOk(extBody), httpFault(714), ""});
            bool okc = upnp::AddMappingCandidatesEx(
                candA, 51820, extIp, owned, newMarker, reason, fault);
            fr.Join();
            CheckTrue("delta5: ambiguous creation leaves the record",
                      !okc && reason == R::RecordUnresolved &&
                      upnp::MappingRecordActive());
            frB.Start({httpOk(extBody), httpFault(714),
                       httpOk("<u:AddPortMappingResponse/>")});
            okc = upnp::AddMappingCandidatesEx(
                candB, 51820, extIp, owned, newMarker, reason, fault);
            frB.Join();
            CheckTrue("delta5: entity-spelled twin cannot clear the record",
                      !okc && reason == R::RecordUnresolved &&
                      upnp::MappingRecordActive());
            CheckTrue("delta5: twin endpoint got no resolution query or Add",
                      frB.requests.size() == 1 &&
                      frB.requests[0].find("GetExternalIPAddress") !=
                          std::string::npos &&
                      frB.requests[0].find("AddPortMapping") ==
                          std::string::npos);
            drainA5();
            fr.Start({httpOk(entryBody),
                      httpOk("<u:DeletePortMappingResponse/>")});
            CheckTrue("delta5: cleanup at recorded endpoint clears the record",
                      upnp::RemoveMapping() && !upnp::MappingRecordActive());
            fr.Join();
            // A predefined entity in the controlURL decodes:
            // the probe goes to the decoded path, and the
            // ordinary claim path proceeds.
            auto plainDesc = [](const std::string& ctrlText) {
                return "<root><device><UDN>uuid:root-1</UDN>"
                       "<deviceList><device><deviceType>"
                       "urn:schemas-upnp-org:device:WANConnectionDevice:1"
                       "</deviceType><UDN>uuid:conn-1</UDN>"
                       "<serviceList><service><serviceType>"
                       "urn:schemas-upnp-org:service:WANIPConnection:1"
                       "</serviceType><controlURL>" + ctrlText +
                       "</controlURL></service></serviceList></device>"
                       "</deviceList></device></root>";
            };
            std::vector<upnp::UpnpCandidate> candAmp;
            CheckTrue("delta5: &amp; in controlURL decodes",
                      upnp::ParseDescriptionServices(
                          plainDesc("/ctl?a=1&amp;b=2"),
                          "http://127.0.0.1:" + std::to_string(fr.port) +
                              "/desc.xml",
                          candAmp) &&
                      candAmp.size() == 1 &&
                      candAmp[0].controlUrl == ctrl + "?a=1&b=2" &&
                      candAmp[0].connectionDeviceId == "uuid:conn-1" &&
                      !candAmp[0].controlUrlUnresolved);
            drainA5();
            const size_t ampBefore = fr.requests.size();
            fr.Start({httpOk(extBody), httpFault(714),
                      httpOk("<u:AddPortMappingResponse/>")});
            okc = upnp::AddMappingCandidatesEx(
                candAmp, 51820, extIp, owned, newMarker, reason, fault);
            fr.Join();
            CheckTrue("delta5: decoded URL is probed and claimed normally",
                      okc && owned && upnp::MappingRecordActive() &&
                      fr.requests[ampBefore].find(
                          "POST /ctl?a=1&b=2 ") != std::string::npos);
            fr.Start({httpOk(entryBody),
                      httpOk("<u:DeletePortMappingResponse/>")});
            CheckTrue("delta5: decoded-URL entry deletes cleanly",
                      upnp::RemoveMapping() && !upnp::MappingRecordActive());
            fr.Join();
            // An unresolved controlURL: the candidate is
            // flagged and identity-less; even a probe that
            // answers (this fake router answers any path)
            // must not reach the mapping/claim path.
            std::vector<upnp::UpnpCandidate> candRaw;
            CheckTrue("delta5: named entity in controlURL is unresolved",
                      upnp::ParseDescriptionServices(
                          plainDesc("/ctl&connection;"),
                          "http://127.0.0.1:" + std::to_string(fr.port) +
                              "/desc.xml",
                          candRaw) &&
                      candRaw.size() == 1 &&
                      candRaw[0].controlUrl == ctrl + "&connection;" &&
                      candRaw[0].connectionDeviceId.empty() &&
                      candRaw[0].controlUrlUnresolved);
            drainA5();
            const size_t rawBefore = fr.requests.size();
            fr.Start({httpOk(extBody), httpFault(714),
                      httpOk("<u:AddPortMappingResponse/>")});
            okc = upnp::AddMappingCandidatesEx(
                candRaw, 51820, extIp, owned, newMarker, reason, fault);
            fr.Join();
            CheckTrue("delta5: unresolved-URL probe never claims ownership",
                      !okc && reason == R::ServiceUnusable &&
                      !upnp::MappingRecordActive() &&
                      fr.requests.size() == rawBefore + 1 &&
                      fr.requests[rawBefore].find(
                          "POST /ctl&connection; ") != std::string::npos &&
                      fr.requests[rawBefore].find("AddPortMapping") ==
                          std::string::npos);
            OnlineCloseSock(frB.listener);
        }
        OnlineCloseSock(fr.listener);
    }

    // ---- Fix round: discovery description parsing ----
    {
        auto svcBlock = [](const std::string& type, const std::string& ctrl) {
            return "<service><serviceType>" + type + "</serviceType>"
                   "<controlURL>" + ctrl + "</controlURL></service>";
        };
        const std::string ip1 = "urn:schemas-upnp-org:service:WANIPConnection:1";
        const std::string ip2 = "urn:schemas-upnp-org:service:WANIPConnection:2";
        const std::string ppp1 = "urn:schemas-upnp-org:service:WANPPPConnection:1";
        const std::string loc = "http://192.168.1.1:1900/root/desc.xml";
        std::vector<upnp::UpnpCandidate> out;
        // PPP-only gateway (the DG8045 class): found, rooted
        // control URL resolved against the origin.
        CheckTrue("fix: PPP-only description yields its service",
                  upnp::ParseDescriptionServices(
                      "<root>" + svcBlock(ppp1, "/pppctl") + "</root>", loc, out) &&
                  out.size() == 1 &&
                  out[0].controlUrl == "http://192.168.1.1:1900/pppctl" &&
                  out[0].serviceType == ppp1);
        // Both services: WANIP candidates come first whatever
        // the document order (the caller probes in turn).
        CheckTrue("fix: IP candidates precede PPP candidates",
                  upnp::ParseDescriptionServices(
                      "<root>" + svcBlock(ppp1, "/pppctl") +
                      svcBlock(ip1, "/ipctl") + "</root>", loc, out) &&
                  out.size() == 2 && out[0].serviceType == ip1 &&
                  out[1].serviceType == ppp1);
        // A :2 service is a service (the old search saw :1 only).
        CheckTrue("fix: WANIPConnection:2 is recognised",
                  upnp::ParseDescriptionServices(
                      "<root>" + svcBlock(ip2, "/ipctl") + "</root>", loc, out) &&
                  out.size() == 1 && out[0].serviceType == ip2);
        // URLBase is honoured for a bare relative control URL.
        CheckTrue("fix: URLBase resolves a relative control URL",
                  upnp::ParseDescriptionServices(
                      "<root><URLBase>http://192.168.1.1:1900/upnp/</URLBase>" +
                      svcBlock(ip1, "ctl") + "</root>", loc, out) &&
                  out.size() == 1 &&
                  out[0].controlUrl == "http://192.168.1.1:1900/upnp/ctl");
        // Without URLBase, a bare relative URL takes the
        // description's own directory.
        CheckTrue("fix: relative control URL takes the description directory",
                  upnp::ParseDescriptionServices(
                      "<root>" + svcBlock(ip1, "ctl") + "</root>", loc, out) &&
                  out.size() == 1 &&
                  out[0].controlUrl == "http://192.168.1.1:1900/root/ctl");
        // An absolute control URL stands as written; a
        // non-WAN service is not a candidate.
        CheckTrue("fix: absolute control URL stands, non-WAN ignored",
                  upnp::ParseDescriptionServices(
                      "<root>" +
                      svcBlock("urn:schemas-upnp-org:service:Layer3Forwarding:1", "/l3") +
                      svcBlock(ip1, "http://192.168.1.1:5000/ctl") + "</root>",
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].controlUrl == "http://192.168.1.1:5000/ctl");
        CheckTrue("fix: no WAN service yields no candidates",
                  !upnp::ParseDescriptionServices(
                      "<root>" +
                      svcBlock("urn:schemas-upnp-org:service:Layer3Forwarding:1", "/l3") +
                      "</root>", loc, out) && out.empty());
        // Root identity (diagnostics only since delta-2):
        // the first UDN names the root gateway; embedded
        // devices later in the document do not shadow it,
        // and a description without one yields no identity.
        // A root UDN is never a mapping-table proof.
        CheckTrue("delta: root UDN extracted (diagnostics only)",
                  upnp::ParseDescriptionDeviceId(
                      "<root><device><UDN>uuid:root-1</UDN>"
                      "<deviceList><device><UDN>uuid:child-9</UDN>"
                      "</device></deviceList></device></root>") ==
                      "uuid:root-1");
        CheckTrue("delta: missing UDN is no identity",
                  upnp::ParseDescriptionDeviceId("<root></root>").empty());
        // Mapping-table identity (delta-2 round): each
        // service is attributed to the device element that
        // directly contains it. One root hosting TWO
        // WANConnectionDevices (two PVCs) yields two
        // distinct connection identities under one root.
        auto connDevice = [](const std::string& udn, const std::string& svc) {
            return "<device><deviceType>urn:schemas-upnp-org:device:"
                   "WANConnectionDevice:1</deviceType><UDN>" + udn +
                   "</UDN><serviceList>" + svc +
                   "</serviceList></device>";
        };
        const std::string twoConn =
            "<root><device><UDN>uuid:root-1</UDN><deviceList>"
            "<device><deviceType>urn:schemas-upnp-org:device:WANDevice:1"
            "</deviceType><UDN>uuid:wan-1</UDN><deviceList>" +
            connDevice("uuid:conn-1", svcBlock(ip1, "/ctl1")) +
            connDevice("uuid:conn-2", svcBlock(ppp1, "/ctl2")) +
            "</deviceList></device></deviceList></device></root>";
        CheckTrue("delta2: services take their containing device's UDN",
                  upnp::ParseDescriptionServices(twoConn, loc, out) &&
                  out.size() == 2 &&
                  out[0].connectionDeviceId == "uuid:conn-1" &&
                  out[1].connectionDeviceId == "uuid:conn-2" &&
                  out[0].rootDeviceId == "uuid:root-1" &&
                  out[1].rootDeviceId == "uuid:root-1");
        // Delta-3 round: structural containment alone is
        // not a mapping-table identity. The service must
        // sit in the serviceList of a device whose
        // deviceType identifies it as a
        // WANConnectionDevice. A service under the root
        // InternetGatewayDevice, under a WANDevice,
        // outside any serviceList, or under a device with
        // no determinable deviceType is unproven - empty
        // identity, never a shared-table proof.
        CheckTrue("delta3: root-contained service is unproven",
                  upnp::ParseDescriptionServices(
                      "<root><device><deviceType>urn:schemas-upnp-org:"
                      "device:InternetGatewayDevice:1</deviceType>"
                      "<UDN>uuid:root-9</UDN><serviceList>" +
                      svcBlock(ip1, "/ctl") +
                      "</serviceList></device></root>", loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId.empty());
        CheckTrue("delta3: service under a WANDevice is unproven",
                  upnp::ParseDescriptionServices(
                      "<root><device><UDN>uuid:root-1</UDN><deviceList>"
                      "<device><deviceType>urn:schemas-upnp-org:device:"
                      "WANDevice:1</deviceType><UDN>uuid:wan-1</UDN>"
                      "<serviceList>" +
                      svcBlock(ip1, "/ctl") +
                      "</serviceList></device>"
                      "</deviceList></device></root>", loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId.empty());
        CheckTrue("delta3: service outside serviceList is unproven",
                  upnp::ParseDescriptionServices(
                      "<root><device><UDN>uuid:root-1</UDN><deviceList>"
                      "<device><deviceType>urn:schemas-upnp-org:device:"
                      "WANConnectionDevice:1</deviceType>"
                      "<UDN>uuid:conn-1</UDN>" +
                      svcBlock(ip1, "/ctl") +
                      "</device></deviceList></device></root>",
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId.empty());
        CheckTrue("delta3: typeless containing device is unproven",
                  upnp::ParseDescriptionServices(
                      "<root><device><UDN>uuid:root-1</UDN><deviceList>"
                      "<device><UDN>uuid:conn-1</UDN><serviceList>" +
                      svcBlock(ip1, "/ctl") +
                      "</serviceList></device>"
                      "</deviceList></device></root>", loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId.empty());
        // A later canonical WANConnectionDevice version
        // counts (numeric version; tightened delta-4).
        CheckTrue("delta3: WANConnectionDevice:2 identity accepted",
                  upnp::ParseDescriptionServices(
                      "<root><device><UDN>uuid:root-1</UDN><deviceList>"
                      "<device><deviceType>urn:schemas-upnp-org:device:"
                      "WANConnectionDevice:2</deviceType>"
                      "<UDN>uuid:conn-2</UDN><serviceList>" +
                      svcBlock(ip2, "/ctl") +
                      "</serviceList></device>"
                      "</deviceList></device></root>", loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId == "uuid:conn-2");
        // Lexical regressions (delta-3 round): comments,
        // CDATA and processing instructions are not
        // markup. Markup-looking text inside them must
        // not name devices, move boundaries, or invent
        // services.
        auto connDoc = [&](const std::string& connInner) {
            return "<root><device><UDN>uuid:root-1</UDN><deviceList>"
                   "<device><deviceType>urn:schemas-upnp-org:device:"
                   "WANDevice:1</deviceType><UDN>uuid:wan-1</UDN>"
                   "<deviceList><device><deviceType>urn:schemas-upnp-org:"
                   "device:WANConnectionDevice:1</deviceType>" +
                   connInner +
                   "</device></deviceList></device>"
                   "</deviceList></device></root>";
        };
        CheckTrue("delta3: commented fake UDN does not name the device",
                  upnp::ParseDescriptionServices(
                      connDoc("<!-- <UDN>uuid:fake-connection</UDN> -->"
                              "<UDN>uuid:real-connection</UDN>"
                              "<serviceList>" +
                              svcBlock(ip1, "/ctl") +
                              "</serviceList>"),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId == "uuid:real-connection");
        CheckTrue("delta3: commented device boundaries do not move attribution",
                  upnp::ParseDescriptionServices(
                      connDoc("<UDN>uuid:conn-1</UDN>"
                              "<!-- </device><device><deviceType>"
                              "urn:schemas-upnp-org:device:"
                              "WANConnectionDevice:1</deviceType>"
                              "<UDN>uuid:fake</UDN> -->"
                              "<serviceList>" +
                              svcBlock(ip1, "/ctl") +
                              "</serviceList>"),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId == "uuid:conn-1");
        CheckTrue("delta3: service inside CDATA is not discovered",
                  upnp::ParseDescriptionServices(
                      connDoc("<UDN>uuid:conn-1</UDN><serviceList>" +
                              svcBlock(ip1, "/ctl") +
                              "</serviceList>") +
                          "<![CDATA[" + svcBlock(ip1, "/fake") + "]]>",
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].controlUrl == "http://192.168.1.1:1900/ctl");
        CheckTrue("delta3: CDATA-only service yields no candidates",
                  !upnp::ParseDescriptionServices(
                      "<root><![CDATA[" + svcBlock(ip1, "/fake") +
                          "]]></root>",
                      loc, out) && out.empty());
        CheckTrue("delta3: commented fake service is not discovered",
                  upnp::ParseDescriptionServices(
                      connDoc("<UDN>uuid:conn-1</UDN>"
                              "<!-- " + svcBlock(ip1, "/fake") + " -->"
                              "<serviceList>" +
                              svcBlock(ip1, "/ctl") +
                              "</serviceList>"),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].controlUrl == "http://192.168.1.1:1900/ctl");
        CheckTrue("delta3: processing instruction markup is ignored",
                  upnp::ParseDescriptionServices(
                      "<?pi <UDN>uuid:fake</UDN> " +
                          svcBlock(ip1, "/fake") + " ?>" +
                          connDoc("<UDN>uuid:conn-1</UDN><serviceList>" +
                                  svcBlock(ip1, "/ctl") +
                                  "</serviceList>"),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId == "uuid:conn-1");
        CheckTrue("delta3: commented UDN does not shadow the root identity",
                  upnp::ParseDescriptionDeviceId(
                      "<root><device><!-- <UDN>uuid:fake</UDN> -->"
                      "<UDN>uuid:root-1</UDN></device></root>") ==
                      "uuid:root-1");
        // Fail safe: an unterminated comment ends the
        // parse; a service before it stands, markup
        // after it is never interpreted.
        CheckTrue("delta3: unterminated comment stops the parse safely",
                  upnp::ParseDescriptionServices(
                      connDoc("<UDN>uuid:conn-1</UDN><serviceList>" +
                              svcBlock(ip1, "/ctl") +
                              "</serviceList>") +
                          "<!-- never closed " + svcBlock(ip1, "/fake"),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId == "uuid:conn-1");
        // Strict nesting (delta-4 round): a closing tag
        // must match the innermost open element. A
        // mismatch stops the walk - intervening frames
        // are never implicitly closed, so a service
        // without its own </service> is never recorded,
        // however complete its fields look. A close with
        // non-whitespace trailing content is a lexical
        // error with the same stop. Elements fully
        // closed before the malformed region stand.
        const std::string unclosedSvc =
            "<service><serviceType>" + ip1 + "</serviceType>"
            "<controlURL>/control</controlURL>";
        CheckTrue("delta4: unclosed service before </serviceList> is not recorded",
                  !upnp::ParseDescriptionServices(
                      "<root><device><deviceType>urn:schemas-upnp-org:"
                      "device:WANConnectionDevice:1</deviceType>"
                      "<UDN>uuid:connection-1</UDN><serviceList>" +
                      unclosedSvc +
                      "</serviceList></device></root>",
                      loc, out) && out.empty());
        CheckTrue("delta4: unclosed service before </device> is not recorded",
                  !upnp::ParseDescriptionServices(
                      connDoc("<UDN>uuid:conn-1</UDN><serviceList>" +
                              unclosedSvc + "</device>"),
                      loc, out) && out.empty());
        CheckTrue("delta4: invalid closing-tag content stops interpretation",
                  upnp::ParseDescriptionServices(
                      connDoc("<UDN>uuid:conn-1</UDN><serviceList>" +
                              svcBlock(ip1, "/ctl") +
                              "</serviceList></device garbage>" +
                              svcBlock(ip1, "/fake")),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].controlUrl == "http://192.168.1.1:1900/ctl" &&
                  out[0].connectionDeviceId == "uuid:conn-1");
        CheckTrue("delta4: garbage in </service> leaves the service unrecorded",
                  !upnp::ParseDescriptionServices(
                      connDoc("<UDN>uuid:conn-1</UDN><serviceList>"
                              "<service><serviceType>" + ip1 +
                              "</serviceType><controlURL>/ctl</controlURL>"
                              "</service garbage></serviceList>"),
                      loc, out) && out.empty());
        CheckTrue("delta4: mismatch after a valid service keeps it, drops later ones",
                  upnp::ParseDescriptionServices(
                      "<root><device><UDN>uuid:root-1</UDN><deviceList>"
                      "<device><deviceType>urn:schemas-upnp-org:device:"
                      "WANDevice:1</deviceType><UDN>uuid:wan-1</UDN>"
                      "<deviceList><device><deviceType>urn:schemas-upnp-org:"
                      "device:WANConnectionDevice:1</deviceType>"
                      "<UDN>uuid:conn-1</UDN><serviceList>" +
                      svcBlock(ip1, "/ctl1") + unclosedSvc +
                      "</serviceList></device>" +
                      connDevice("uuid:conn-2", svcBlock(ip1, "/ctl2")) +
                      "</deviceList></device></deviceList></device></root>",
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].controlUrl == "http://192.168.1.1:1900/ctl1" &&
                  out[0].connectionDeviceId == "uuid:conn-1");
        CheckTrue("delta4: stray close after a valid description keeps the service",
                  upnp::ParseDescriptionServices(
                      connDoc("<UDN>uuid:conn-1</UDN><serviceList>" +
                              svcBlock(ip1, "/ctl") +
                              "</serviceList>") +
                          "</bogus>" + svcBlock(ip1, "/fake"),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId == "uuid:conn-1");
        // Guard against over-strictness: a properly
        // nested description - generic elements nested
        // inside the service, XML whitespace allowed
        // before a close's '>' - parses as before.
        CheckTrue("delta4: well-formed nesting still parses identically",
                  upnp::ParseDescriptionServices(
                      connDoc("<UDN>uuid:conn-1</UDN><serviceList>"
                              "<service><serviceType>" + ip1 +
                              "</serviceType><controlURL>/ctl</controlURL>"
                              "<extra><nested>x</nested></extra>"
                              "</service ></serviceList\t>"),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].controlUrl == "http://192.168.1.1:1900/ctl" &&
                  out[0].connectionDeviceId == "uuid:conn-1");
        // Canonical deviceType only (delta-4 round): the
        // identity requires
        // urn:schemas-upnp-org:device:WANConnectionDevice:<n>
        // with a numeric version. The candidate is still
        // discovered; its identity stays empty.
        auto connWithType = [&](const std::string& type) {
            return std::string(
                       "<root><device><UDN>uuid:root-1</UDN><deviceList>"
                       "<device><deviceType>") +
                   type +
                   "</deviceType><UDN>uuid:conn-1</UDN><serviceList>" +
                   svcBlock(ip1, "/ctl") +
                   "</serviceList></device></deviceList></device></root>";
        };
        CheckTrue("delta4: canonical WANConnectionDevice:1 identity accepted",
                  upnp::ParseDescriptionServices(
                      connWithType("urn:schemas-upnp-org:device:"
                                   "WANConnectionDevice:1"),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId == "uuid:conn-1");
        CheckTrue("delta4: multi-digit numeric version accepted",
                  upnp::ParseDescriptionServices(
                      connWithType("urn:schemas-upnp-org:device:"
                                   "WANConnectionDevice:10"),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId == "uuid:conn-1");
        CheckTrue("delta4: whitespace-padded canonical type accepted",
                  upnp::ParseDescriptionServices(
                      connWithType("  urn:schemas-upnp-org:device:"
                                   "WANConnectionDevice:2\n"),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId == "uuid:conn-1");
        CheckTrue("delta4: unrelated URN prefix is unproven",
                  upnp::ParseDescriptionServices(
                      connWithType("urn:unrelated:device:"
                                   "WANConnectionDevice:1"),
                      loc, out) &&
                  out.size() == 1 && out[0].connectionDeviceId.empty());
        CheckTrue("delta4: missing version is unproven",
                  upnp::ParseDescriptionServices(
                      connWithType("urn:schemas-upnp-org:device:"
                                   "WANConnectionDevice:"),
                      loc, out) &&
                  out.size() == 1 && out[0].connectionDeviceId.empty());
        CheckTrue("delta4: versionless type is unproven",
                  upnp::ParseDescriptionServices(
                      connWithType("urn:schemas-upnp-org:device:"
                                   "WANConnectionDevice"),
                      loc, out) &&
                  out.size() == 1 && out[0].connectionDeviceId.empty());
        CheckTrue("delta4: dotted version is unproven",
                  upnp::ParseDescriptionServices(
                      connWithType("urn:schemas-upnp-org:device:"
                                   "WANConnectionDevice:1.0"),
                      loc, out) &&
                  out.size() == 1 && out[0].connectionDeviceId.empty());
        CheckTrue("delta4: alphanumeric version is unproven",
                  upnp::ParseDescriptionServices(
                      connWithType("urn:schemas-upnp-org:device:"
                                   "WANConnectionDevice:1a"),
                      loc, out) &&
                  out.size() == 1 && out[0].connectionDeviceId.empty());
        CheckTrue("delta4: lookalike device name is unproven",
                  upnp::ParseDescriptionServices(
                      connWithType("urn:schemas-upnp-org:device:"
                                   "WANConnectionDeviceExtra:1"),
                      loc, out) &&
                  out.size() == 1 && out[0].connectionDeviceId.empty());
        // Entity references (delta-5 round): only DTD-free
        // references decode. A DTD-declared named entity
        // leaves its field unresolved and fails closed -
        // its spelling is not its value.
        CheckTrue("delta5: DTD entity UDNs are unproven on both sides",
                  upnp::ParseDescriptionServices(
                      "<!DOCTYPE root [<!ENTITY connection "
                      "\"uuid:connection-A\">]>" +
                          connDoc("<UDN>&connection;</UDN><serviceList>" +
                                  svcBlock(ip1, "/ctl") +
                                  "</serviceList>"),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId.empty() &&
                  upnp::ParseDescriptionServices(
                      "<!DOCTYPE root [<!ENTITY connection "
                      "\"uuid:connection-B\">]>" +
                          connDoc("<UDN>&connection;</UDN><serviceList>" +
                                  svcBlock(ip1, "/ctl") +
                                  "</serviceList>"),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId.empty());
        CheckTrue("delta5: first UDN wins even when unresolved",
                  upnp::ParseDescriptionServices(
                      connDoc("<UDN>&connection;</UDN>"
                              "<UDN>uuid:conn-1</UDN><serviceList>" +
                              svcBlock(ip1, "/ctl") +
                              "</serviceList>"),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId.empty());
        // Numeric character references decode to the real
        // value, so a referenced spelling matches its
        // plain-text sibling (sameTable by value).
        {
            std::vector<upnp::UpnpCandidate> plain;
            CheckTrue("delta5: decimal reference UDN matches plain sibling",
                      upnp::ParseDescriptionServices(
                          connDoc("<UDN>uuid:conn&#45;1</UDN>"
                                  "<serviceList>" +
                                  svcBlock(ip1, "/ctl") +
                                  "</serviceList>"),
                          loc, out) &&
                      upnp::ParseDescriptionServices(
                          connDoc("<UDN>uuid:conn-1</UDN>"
                                  "<serviceList>" +
                                  svcBlock(ip1, "/ctl") +
                                  "</serviceList>"),
                          loc, plain) &&
                      out.size() == 1 && plain.size() == 1 &&
                      out[0].connectionDeviceId == "uuid:conn-1" &&
                      out[0].connectionDeviceId ==
                          plain[0].connectionDeviceId);
        }
        CheckTrue("delta5: hex reference UDN decodes",
                  upnp::ParseDescriptionServices(
                      connDoc("<UDN>uuid:conn&#x2D;1</UDN>"
                              "<serviceList>" +
                              svcBlock(ip1, "/ctl") +
                              "</serviceList>"),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId == "uuid:conn-1");
        CheckTrue("delta5: predefined entity UDN decodes",
                  upnp::ParseDescriptionServices(
                      connDoc("<UDN>uuid:a&amp;b</UDN>"
                              "<serviceList>" +
                              svcBlock(ip1, "/ctl") +
                              "</serviceList>"),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId == "uuid:a&b");
        CheckTrue("delta5: surrogate reference is unproven",
                  upnp::ParseDescriptionServices(
                      connDoc("<UDN>uuid:conn&#xD800;1</UDN>"
                              "<serviceList>" +
                              svcBlock(ip1, "/ctl") +
                              "</serviceList>"),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId.empty());
        CheckTrue("delta5: zero reference is unproven",
                  upnp::ParseDescriptionServices(
                      connDoc("<UDN>uuid:conn&#0;1</UDN>"
                              "<serviceList>" +
                              svcBlock(ip1, "/ctl") +
                              "</serviceList>"),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId.empty());
        CheckTrue("delta5: malformed numeric reference is unproven",
                  upnp::ParseDescriptionServices(
                      connDoc("<UDN>uuid:conn&#xZZ;1</UDN>"
                              "<serviceList>" +
                              svcBlock(ip1, "/ctl") +
                              "</serviceList>"),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId.empty());
        CheckTrue("delta5: bare ampersand is unproven",
                  upnp::ParseDescriptionServices(
                      connDoc("<UDN>uuid:a & b</UDN>"
                              "<serviceList>" +
                              svcBlock(ip1, "/ctl") +
                              "</serviceList>"),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId.empty());
        // CDATA is literal: no reference processing, so a
        // CDATA UDN keeps its exact spelling and cannot
        // match a DTD-entity description (whose identity
        // is empty).
        CheckTrue("delta5: CDATA UDN is literal, never expanded",
                  upnp::ParseDescriptionServices(
                      connDoc("<UDN><![CDATA[&connection;]]></UDN>"
                              "<serviceList>" +
                              svcBlock(ip1, "/ctl") +
                              "</serviceList>"),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId == "&connection;");
        CheckTrue("delta5: CDATA numeric spelling stays literal",
                  upnp::ParseDescriptionServices(
                      connDoc("<UDN><![CDATA[uuid:conn&#45;1]]>"
                              "</UDN><serviceList>" +
                              svcBlock(ip1, "/ctl") +
                              "</serviceList>"),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId == "uuid:conn&#45;1");
        CheckTrue("delta5: mixed CDATA and text keep CDATA literal",
                  upnp::ParseDescriptionServices(
                      connDoc("<UDN>uuid:<![CDATA[&x;]]>-1</UDN>"
                              "<serviceList>" +
                              svcBlock(ip1, "/ctl") +
                              "</serviceList>"),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId == "uuid:&x;-1");
        // The same rule on the other captured fields.
        CheckTrue("delta5: entity deviceType is unproven",
                  upnp::ParseDescriptionServices(
                      connWithType("&wcd;"), loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId.empty());
        CheckTrue("delta5: referenced colon in deviceType decodes",
                  upnp::ParseDescriptionServices(
                      connWithType("urn:schemas-upnp-org:device:"
                                   "WANConnectionDevice&#58;1"),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId == "uuid:conn-1");
        CheckTrue("delta5: entity serviceType is not discovered",
                  !upnp::ParseDescriptionServices(
                      connDoc("<UDN>uuid:conn-1</UDN><serviceList>" +
                              svcBlock("&svc;", "/ctl") +
                              "</serviceList>"),
                      loc, out) && out.empty());
        CheckTrue("delta5: unresolved tail voids a WAN-looking serviceType",
                  !upnp::ParseDescriptionServices(
                      connDoc("<UDN>uuid:conn-1</UDN><serviceList>" +
                              svcBlock(ip1 + "&x;", "/ctl") +
                              "</serviceList>"),
                      loc, out) && out.empty());
        CheckTrue("delta5: referenced colon in serviceType decodes",
                  upnp::ParseDescriptionServices(
                      connDoc("<UDN>uuid:conn-1</UDN><serviceList>" +
                              svcBlock("urn:schemas-upnp-org:service:"
                                       "WANIPConnection&#58;1",
                                       "/ctl") +
                              "</serviceList>"),
                      loc, out) &&
                  out.size() == 1 && out[0].serviceType == ip1 &&
                  out[0].connectionDeviceId == "uuid:conn-1");
        CheckTrue("delta5: &amp; in controlURL decodes for probing",
                  upnp::ParseDescriptionServices(
                      connDoc("<UDN>uuid:conn-1</UDN><serviceList>" +
                              svcBlock(ip1, "/ctl?a=1&amp;b=2") +
                              "</serviceList>"),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].controlUrl ==
                      "http://192.168.1.1:1900/ctl?a=1&b=2" &&
                  out[0].connectionDeviceId == "uuid:conn-1" &&
                  !out[0].controlUrlUnresolved);
        CheckTrue("delta5: entity controlURL is flagged, identity empty",
                  upnp::ParseDescriptionServices(
                      connDoc("<UDN>uuid:conn-1</UDN><serviceList>" +
                              svcBlock(ip1, "/ctl&connection;") +
                              "</serviceList>"),
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].controlUrl ==
                      "http://192.168.1.1:1900/ctl&connection;" &&
                  out[0].connectionDeviceId.empty() &&
                  out[0].controlUrlUnresolved);
        // URLBase is a captured field too: unresolved, it
        // leaves relative controlURLs unresolved; decoded,
        // it resolves as written.
        CheckTrue("delta5: entity URLBase leaves relative URL unresolved",
                  upnp::ParseDescriptionServices(
                      "<root><URLBase>http://192.168.1.1:1900/"
                      "upnp&x;/</URLBase><device>"
                      "<UDN>uuid:root-1</UDN><deviceList><device>"
                      "<deviceType>urn:schemas-upnp-org:device:"
                      "WANConnectionDevice:1</deviceType>"
                      "<UDN>uuid:conn-1</UDN><serviceList>" +
                      svcBlock(ip1, "ctl") +
                      "</serviceList></device></deviceList>"
                      "</device></root>",
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].connectionDeviceId.empty() &&
                  out[0].controlUrlUnresolved);
        CheckTrue("delta5: &amp; in URLBase decodes",
                  upnp::ParseDescriptionServices(
                      "<root><URLBase>http://192.168.1.1:1900/"
                      "a&amp;b/</URLBase><device>"
                      "<UDN>uuid:root-1</UDN><deviceList><device>"
                      "<deviceType>urn:schemas-upnp-org:device:"
                      "WANConnectionDevice:1</deviceType>"
                      "<UDN>uuid:conn-1</UDN><serviceList>" +
                      svcBlock(ip1, "ctl") +
                      "</serviceList></device></deviceList>"
                      "</device></root>",
                      loc, out) &&
                  out.size() == 1 &&
                  out[0].controlUrl ==
                      "http://192.168.1.1:1900/a&b/ctl" &&
                  out[0].connectionDeviceId == "uuid:conn-1" &&
                  !out[0].controlUrlUnresolved);
        // Root identity (diagnostics) follows the same
        // rule: an entity-spelled root UDN names nothing,
        // a referenced one decodes.
        CheckTrue("delta5: entity root UDN is no identity",
                  upnp::ParseDescriptionDeviceId(
                      "<!DOCTYPE root [<!ENTITY r \"uuid:root-1\">]>"
                      "<root><device><UDN>&r;</UDN></device></root>")
                      .empty());
        CheckTrue("delta5: referenced root UDN decodes",
                  upnp::ParseDescriptionDeviceId(
                      "<root><device><UDN>uuid:root&#45;1</UDN>"
                      "</device></root>") == "uuid:root-1");
        // DOCTYPE-internal comments and PIs (delta-6
        // round): both are legal inside a DTD internal
        // subset and their contents are not markup
        // declarations. A ']' or '>' inside one must not
        // move the bracket depth or end the DOCTYPE
        // early - resuming tokenization inside a comment
        // would let a commented-out fake device earn a
        // real identity.
        {
            const std::string fakeConn =
                "<device><deviceType>urn:schemas-upnp-org:"
                "device:WANConnectionDevice:1</deviceType>"
                "<UDN>uuid:fake-connection</UDN>"
                "<serviceList>" +
                svcBlock(ip1, "/ctl") +
                "</serviceList></device>";
            const std::string genuine =
                connDoc("<UDN>uuid:conn-1</UDN><serviceList>" +
                        svcBlock(ip1, "/ctl") +
                        "</serviceList>");
            // ChatGPT's structure: ']' inside the comment
            // must not close the subset, and the genuine
            // device after the real terminator is found.
            CheckTrue("delta6: DTD comment cannot smuggle a fake device",
                      upnp::ParseDescriptionServices(
                          "<!DOCTYPE root [<!-- ]>" + fakeConn +
                              " -->]>" + genuine,
                          loc, out) &&
                      out.size() == 1 &&
                      out[0].connectionDeviceId == "uuid:conn-1");
            CheckTrue("delta6: DTD comment alone yields no candidate",
                      !upnp::ParseDescriptionServices(
                          "<!DOCTYPE root [<!-- ]>" + fakeConn +
                              " -->]>"
                              "<root><device><UDN>uuid:root-1</UDN>"
                              "</device></root>",
                          loc, out) &&
                      out.empty());
            CheckTrue("delta6: DTD processing instruction cannot smuggle a fake device",
                      upnp::ParseDescriptionServices(
                          "<!DOCTYPE root [<?pi ]>" + fakeConn +
                              "?>]>" + genuine,
                          loc, out) &&
                      out.size() == 1 &&
                      out[0].connectionDeviceId == "uuid:conn-1");
            // The fabricated identity cannot reach
            // sameTable: a description whose comment
            // claims the recorded identity parses to its
            // genuine, different identity.
            CheckTrue("delta6: comment-claimed identity never reaches sameTable",
                      upnp::ParseDescriptionServices(
                          "<!DOCTYPE root [<!-- ]>"
                          "<device><deviceType>urn:schemas-upnp-org:"
                          "device:WANConnectionDevice:1</deviceType>"
                          "<UDN>uuid:conn-1</UDN><serviceList>" +
                              svcBlock(ip1, "/ctl") +
                              "</serviceList></device> -->]>" +
                              connDoc("<UDN>uuid:conn-2</UDN>"
                                      "<serviceList>" +
                                      svcBlock(ip1, "/ctl") +
                                      "</serviceList>"),
                          loc, out) &&
                      out.size() == 1 &&
                      out[0].connectionDeviceId == "uuid:conn-2");
            // Comments and PIs are skipped uniformly,
            // including before the subset opens.
            CheckTrue("delta6: comment before the subset is opaque",
                      upnp::ParseDescriptionServices(
                          "<!DOCTYPE root <!-- ]>" + fakeConn +
                              " --> [<!ENTITY x \"y\">]>" + genuine,
                          loc, out) &&
                      out.size() == 1 &&
                      out[0].connectionDeviceId == "uuid:conn-1");
            CheckTrue("delta6: PI before the subset is opaque",
                      upnp::ParseDescriptionServices(
                          "<!DOCTYPE root <?pi ]>" + fakeConn +
                              "?> [<!ENTITY x \"y\">]>" + genuine,
                          loc, out) &&
                      out.size() == 1 &&
                      out[0].connectionDeviceId == "uuid:conn-1");
            // Unterminated comment or PI inside the DTD:
            // tokenization stops, nothing is discovered.
            CheckTrue("delta6: unterminated DTD comment fails closed",
                      !upnp::ParseDescriptionServices(
                          "<!DOCTYPE root [<!-- ]>" + fakeConn +
                              genuine,
                          loc, out) &&
                      out.empty());
            CheckTrue("delta6: unterminated DTD PI fails closed",
                      !upnp::ParseDescriptionServices(
                          "<!DOCTYPE root [<?pi ]>" + fakeConn +
                              genuine,
                          loc, out) &&
                      out.empty());
            // Balanced brackets and a quoted ']' inside
            // the subset leave depth and quote handling
            // unaffected.
            CheckTrue("delta6: brackets and quoted ']' inside DTD are inert",
                      upnp::ParseDescriptionServices(
                          "<!DOCTYPE root [<!-- [a] ]> b -->"
                          "<!ENTITY x \"]>\">"
                          "<?pi [ ] ]> ?>]>" +
                              genuine,
                          loc, out) &&
                      out.size() == 1 &&
                      out[0].connectionDeviceId == "uuid:conn-1");
            // Plain DOCTYPEs still parse: no subset, and
            // a SYSTEM literal holding a quoted '>'.
            CheckTrue("delta6: plain DOCTYPE without subset parses",
                      upnp::ParseDescriptionServices(
                          "<!DOCTYPE root>" + genuine, loc, out) &&
                      out.size() == 1 &&
                      out[0].connectionDeviceId == "uuid:conn-1");
            CheckTrue("delta6: quoted '>' in SYSTEM literal is inert",
                      upnp::ParseDescriptionServices(
                          "<!DOCTYPE root SYSTEM \"a>b\">" + genuine,
                          loc, out) &&
                      out.size() == 1 &&
                      out[0].connectionDeviceId == "uuid:conn-1");
        }
        // Unproven identity: a containing device without a
        // UDN, and a service outside any device, both yield
        // an empty connection identity - never a proof.
        CheckTrue("delta2: UDN-less containing device is unproven",
                  upnp::ParseDescriptionServices(
                      "<root><device><deviceList>" +
                      connDevice("", svcBlock(ip1, "/ctl")) +
                      "</deviceList></device></root>", loc, out) &&
                  out.size() == 1 && out[0].connectionDeviceId.empty());
        CheckTrue("delta2: service outside any device is unproven",
                  upnp::ParseDescriptionServices(
                      "<root>" + svcBlock(ip1, "/ctl") + "</root>",
                      loc, out) &&
                  out.size() == 1 && out[0].connectionDeviceId.empty());
        // SSDP LOCATION extraction: case-insensitive header,
        // value to end of line; absent header is no location.
        std::string got;
        CheckTrue("fix: SSDP LOCATION extracted",
                  upnp::ExtractSsdpLocation(
                      "HTTP/1.1 200 OK\r\nLOCATION: http://192.168.1.1:1900/d.xml\r\nST: x\r\n\r\n",
                      got) && got == "http://192.168.1.1:1900/d.xml");
        CheckTrue("fix: lowercase location header extracted",
                  upnp::ExtractSsdpLocation(
                      "HTTP/1.1 200 OK\r\nlocation:\thttp://192.168.1.1/d.xml\r\n\r\n",
                      got) && got == "http://192.168.1.1/d.xml");
        CheckTrue("fix: missing LOCATION is not a location",
                  !upnp::ExtractSsdpLocation(
                      "HTTP/1.1 200 OK\r\nST: x\r\n\r\n", got));
    }

    // ---- Fix round: the host gate ----
    {
        using R = upnp::UpnpFailReason;
        auto codeStartsWith = [](const std::string& ip) {
            return gOnline.connectCode.rfind(ip + ":", 0) == 0;
        };
        // UPnP failure: no code is presented as ready.
        OnlineTestForceUpnp(false, "", R::NoGateway, 0);
        CheckTrue("fix: failed public host begins gated, no code",
                  OnlineHostBegin(0, 0, 52101, true, "") &&
                  gOnline.phase == OnlinePhase::Hosting &&
                  gOnline.status == OnlineStatus::HostGate &&
                  !gOnline.codeReady && gOnline.connectCode.empty() &&
                  gOnline.upnpReason == R::NoGateway);
        CheckTrue("fix: same-network exit builds the LAN code",
                  OnlineHostChooseLan() && gOnline.codeReady &&
                  !gOnline.publicMode &&
                  gOnline.status == OnlineStatus::HostingWait &&
                  codeStartsWith(gOnline.externalIp));
        OnlineShutdown();
        // The manual exit: an invalid address changes nothing,
        // a valid one builds the code and is judged as manual.
        OnlineTestForceUpnp(false, "", R::MappingRefused, 718);
        CheckTrue("fix: refused mapping gates with reason and fault",
                  OnlineHostBegin(0, 0, 52102, true, "") &&
                  gOnline.status == OnlineStatus::HostGate &&
                  gOnline.upnpReason == R::MappingRefused &&
                  gOnline.upnpFaultCode == 718 && !gOnline.codeReady);
        CheckTrue("fix: invalid manual IP leaves the gate up",
                  !OnlineHostSetManualIp("999.1.1.1") && !gOnline.codeReady);
        CheckTrue("fix: manual IP exit builds the code, judged manual",
                  OnlineHostSetManualIp("8.8.8.8") && gOnline.codeReady &&
                  gOnline.status == OnlineStatus::ManualForward &&
                  codeStartsWith("8.8.8.8"));
        OnlineShutdown();
        // A manual address at Begin is the player's informed
        // choice: ready at once, gate never engaged.
        OnlineTestForceUpnp(false, "", R::NoGateway, 0);
        CheckTrue("fix: manual address at Begin is ready (preserved)",
                  OnlineHostBegin(0, 0, 52103, true, "8.8.4.4") &&
                  gOnline.codeReady &&
                  gOnline.status == OnlineStatus::ManualForward &&
                  codeStartsWith("8.8.4.4"));
        OnlineShutdown();
        // Mapped, but the external address is shared space:
        // the code could not work from outside - gated.
        OnlineTestForceUpnp(true, "100.64.1.2", R::NoFailure, 0);
        CheckTrue("fix: mapped shared address gates as SharedAddress",
                  OnlineHostBegin(0, 0, 52104, true, "") &&
                  !gOnline.codeReady &&
                  gOnline.status == OnlineStatus::HostGate &&
                  gOnline.upnpReason == R::SharedAddress && gOnline.cgnat &&
                  gOnline.connectCode.empty());
        OnlineShutdown();
        // Mapped with a public address: ready, as before.
        OnlineTestForceUpnp(true, "8.8.8.8", R::NoFailure, 0);
        CheckTrue("fix: mapped public address is ready",
                  OnlineHostBegin(0, 0, 52105, true, "") &&
                  gOnline.codeReady && gOnline.upnpOk &&
                  gOnline.status == OnlineStatus::HostingWait &&
                  codeStartsWith("8.8.8.8"));
        OnlineShutdown();
        OnlineTestForceUpnp(false, "", R::NoFailure, 0); // clear the force
        // Stranger pass: a pasted code carrying whitespace
        // and line breaks parses like the clean code.
        // Migrated (T-JOIN-16, brief 4.3.4): JoinBegin now
        // returns true at attempt start; the closed loopback
        // port lands TcpRefused after the retries, never a
        // BadCode class. Junk in the port/address is the
        // BadCodeAddr damage class at once (D6).
        {
            std::string sec(43, 'A'); // 43 base64url chars = 32 zero bytes
            std::string spaced = " 127.0.0.1 : 52199 # " + sec + "\n";
            // Sync the manager clock BEFORE Begin (attempt
            // deadlines are measured from it), then advance
            // synthetic time at real-time rate: a refused
            // loopback connect takes ~2 s to report on
            // Windows, and synthetic time racing ahead hits
            // the attempt deadlines first, landing TcpTimeout
            // instead of TcpRefused (bug hunt, 25 Dec 2026).
            OnlinePoll(500000);
            bool began = OnlineJoinBegin(spaced, "Youssef");
            for (uint64_t t = 500000;
                 t < 540000 && gOnline.phase != OnlinePhase::Failed;
                 t += 25) {
                OnlinePoll(t);
                std::this_thread::sleep_for(std::chrono::milliseconds(25));
            }
            CheckTrue("T-JOIN-16 stranger: whitespace code starts, lands TcpRefused",
                      began &&
                      gOnline.status == OnlineStatus::TcpRefused &&
                      gOnline.phase == OnlinePhase::Failed);
            OnlineShutdown();
            CheckTrue("stranger: junk port is BadCodeAddr",
                      !OnlineJoinBegin("127.0.0.1:52199x#" + sec, "Youssef") &&
                      gOnline.status == OnlineStatus::BadCodeAddr);
            CheckTrue("stranger: out-of-range octet is BadCodeAddr",
                      !OnlineJoinBegin("999.1.1.1:52199#" + sec, "Youssef") &&
                      gOnline.status == OnlineStatus::BadCodeAddr);
            OnlineShutdown();
        }
        // UPnP disabled outright (the headless hook): the
        // public attempt gates as no-gateway. Last, because
        // the disable hook has no re-enable; every later host
        // in this suite is LAN-mode and never consults UPnP.
        OnlineTestDisableUpnp();
        CheckTrue("fix: UPnP disabled public host gates as NoGateway",
                  OnlineHostBegin(0, 0, 52106, true, "") &&
                  !gOnline.codeReady &&
                  gOnline.status == OnlineStatus::HostGate &&
                  gOnline.upnpReason == R::NoGateway);
        OnlineShutdown();
    }

    // ---- Batch 1B: mutation firewall + mapping restoration ----
    {
        Restart();
        // e2e4 locally, before any session.
        for (const Move& m : LegalMoves(state, state.wt))
            if (m.from == 52 && m.to == 36) { DoMove(m, true); break; }
        CheckTrue("1b: local move applies with no session",
                  moveLog.size() == 1);
        CheckTrue("1b: LAN host session begins",
                  OnlineHostBegin(0, 0, 51999, false, "") &&
                  OnlineSessionActive() && OnlineLocalMutationBlocked());
        Restart();
        CheckTrue("1b: Restart refused while session owns game",
                  moveLog.size() == 1);
        Undo();
        CheckTrue("1b: Undo refused while session owns game",
                  moveLog.size() == 1);
        CheckTrue("1b: ParsePGN refused whole",
                  ParsePGN("1. d4 d5") == PgnLoadResult::OnlineLocked && moveLog.size() == 1);
        // Batch 2B: the session guard precedes ALL new parsing -
        // a FEN/variant file hears OnlineLocked, never a refusal
        // reason computed from its contents
        CheckTrue("2B: FEN/variant PGN refused OnlineLocked before parsing",
                  ParsePGN("[Variant \"Atomic\"]\n[SetUp \"1\"]\n"
                           "[FEN \"4k3/8/8/8/8/8/8/4K2R w - - 0 1\"]\n\n") ==
                      PgnLoadResult::OnlineLocked &&
                  moveLog.size() == 1 && !gameSetup.fromFen);
        for (const Move& m : LegalMoves(state, state.wt))
            if (m.from == 12 && m.to == 28) { DoMove(m, true); break; }
        CheckTrue("1b: direct DoMove refused (AI path)",
                  moveLog.size() == 1);
        // Fix round: EnterReview refuses WITH the locked status,
        // review never begins, live position untouched.
        SetGameStatus(GS_NONE);
        EnterReview();
        CheckTrue("1b-fix: EnterReview refused with locked status",
                  !reviewing && moveLog.size() == 1 &&
                  gameStatus.code == GS_ONLINE_LOCKED);
        // Fix round: LoadPGN entry guard refuses before file read.
        SetGameStatus(GS_NONE);
        CheckTrue("1b-fix: LoadPGN refused at entry, locked status",
                  LoadPGN() == PgnLoadResult::OnlineLocked && moveLog.size() == 1 &&
                  gameStatus.code == GS_ONLINE_LOCKED);
        // The internal allowance is implementation-private now;
        // authoritative setup/commit paths are exercised by the
        // loopback match suite, not by constructing the scope here.
        OnlineShutdown();
        CheckTrue("1b: teardown lifts the firewall",
                  !OnlineSessionActive() && !OnlineLocalMutationBlocked());
        for (const Move& m : LegalMoves(state, state.wt))
            if (m.from == 52 && m.to == 36) { DoMove(m, true); break; }
        Restart();
        CheckTrue("1b: local play restored after teardown",
                  moveLog.empty());
    }


    // ================= Batch 1C: reconnect + recovery =================
    {
        // ---- helpers: raw peer over a real socket against the
        // manager (host or joiner side), driven on a synthetic
        // monotonic clock. Loopback only: real-network gates are
        // owner tests, not established here.
        static uint64_t tNow = 1000000;
        auto tick = [&](uint64_t ms) {
            tNow += ms;
#ifndef _WIN32
            g_testElapsedMs = int(tNow & 0x7fffffff);
#endif
        };
        auto b64dec = [](const std::string& s, uint8_t out[32]) {
            auto val = [](char ch) -> int {
                if (ch >= 'A' && ch <= 'Z') return ch - 'A';
                if (ch >= 'a' && ch <= 'z') return ch - 'a' + 26;
                if (ch >= '0' && ch <= '9') return ch - '0' + 52;
                if (ch == '-') return 62;
                if (ch == '_') return 63;
                return -1;
            };
            uint32_t acc = 0; int bits = 0, n = 0;
            for (char ch : s) {
                int v = val(ch); if (v < 0) return false;
                acc = (acc << 6) | uint32_t(v); bits += 6;
                if (bits >= 8) { bits -= 8; if (n < 32) out[n++] = uint8_t(acc >> bits); }
            }
            return n == 32;
        };
        auto b64enc = [](const uint8_t* d, size_t len) {
            static const char* T =
                "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
            std::string out;
            for (size_t i = 0; i < len; i += 3) {
                uint32_t v = uint32_t(d[i]) << 16;
                int rem = int(len - i);
                if (rem > 1) v |= uint32_t(d[i + 1]) << 8;
                if (rem > 2) v |= d[i + 2];
                out += T[(v >> 18) & 63]; out += T[(v >> 12) & 63];
                if (rem > 1) out += T[(v >> 6) & 63];
                if (rem > 2) out += T[v & 63];
            }
            return out;
        };
        struct RawPeer {
            OnlineSock sock = OnlineInvalidSock();
            OnlineSession* sess = nullptr;
            OnlineChannel* chan = nullptr;
            std::vector<OnlineEvent> ev;
            void PumpRaw(uint64_t now) {
                if (!chan) return;
                chan->Pump(now, 0);
                auto e = sess->DrainEvents();
                ev.insert(ev.end(), e.begin(), e.end());
            }
            bool Has(OnlineEventKind k) const { return HasKind(ev, k); }
            const OnlineEvent* Find(OnlineEventKind k) const { return FindKind(ev, k); }
            void Clear() { ev.clear(); }
            void Drop() {
                if (sock != OnlineInvalidSock()) OnlineCloseSock(sock);
                sock = OnlineInvalidSock();
                delete chan; chan = nullptr;
                delete sess; sess = nullptr;
            }
        };
        auto drive = [&](RawPeer* raw, int rounds = 60) {
            for (int i = 0; i < rounds; i++) {
                OnlinePoll(tNow);
                if (raw) raw->PumpRaw(tNow);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            OnlinePoll(tNow);
            if (raw) raw->PumpRaw(tNow);
        };
        auto computeId = [](const std::vector<uint8_t>& moves,
                            uint8_t id[32], uint8_t hist[32]) {
            GameState s = InitialState();
            std::vector<std::string> h{PositionKey(s)};
            for (size_t i = 0; i + 3 <= moves.size(); i += 3) {
                OnlineTryMove(s, moves[i], moves[i + 1], moves[i + 2]);
                h.push_back(PositionKey(s));
            }
            OnlineStateId(s, int(moves.size() / 3), h, id);
            OnlineHistoryDigest(h, hist);
        };

        // ---------- manager as HOST, raw joiner ----------
        auto hostSetup = [&](int colour, RawPeer& raw, uint8_t secret[32]) {
            OnlineShutdown();
            Restart();
            tick(1000);
            static int hostPort = 21000 + int(getpid() % 15000);
            bool ok = OnlineHostBegin(colour, 1, hostPort++, false, "");
            CheckTrue("1c: host begins", ok);
            std::string code = gOnline.connectCode;
            b64dec(code.substr(code.rfind('#') + 1), secret);
            raw.sock = OnlineConnect("127.0.0.1", uint16_t(gOnline.port), 3000);
            uint8_t zeroSid[16] = {};
            raw.sess = new OnlineSession(false, secret, zeroSid, TestRng, "Raw");
            raw.chan = new OnlineChannel{raw.sock, raw.sess, {}};
            raw.sess->BeginJoin();
            drive(&raw);
            CheckTrue("1c: raw joiner authenticated, PeerWaiting",
                      gOnline.phase == OnlinePhase::PeerWaiting);
            int enteredBefore = g_pawnGameEnteredCalls;
            OnlineHostStartGame();
            drive(&raw);
            CheckTrue("press-me: host game entry retires cue exactly once",
                      g_pawnGameEnteredCalls == enteredBefore + 1);
            const OnlineEvent* st = raw.Find(OnlineEventKind::StartReceived);
            CheckTrue("1c: raw got START", st != nullptr);
            if (st) raw.sess->SendStartAck(0, st->positionId);
            drive(&raw);
            CheckTrue("1c: host live after START_ACK",
                      gOnline.sessionLive &&
                      gOnline.peerState == OnlinePeerState::Live);
            raw.Clear();
        };
        auto rawRejoin = [&](RawPeer& raw, const uint8_t secret[32],
                             uint32_t lastPly) {
            raw.Drop();
            raw.sock = OnlineConnect("127.0.0.1", uint16_t(gOnline.port), 3000);
            uint8_t zeroSid[16] = {};
            raw.sess = new OnlineSession(false, secret, zeroSid, TestRng, "Raw");
            raw.sess->SetLastKnownPly(lastPly);
            raw.chan = new OnlineChannel{raw.sock, raw.sess, {}};
            raw.sess->BeginJoin();
            drive(&raw);
        };

        // Settings changed mid-online (audit 2026-12-22
        // coverage gap, session layer): a live host session
        // survives a settings trip - fields mutated, the
        // committed language flipped, then the whole Settings
        // struct replaced as a save/load cycle replaces it -
        // and the opponent's next move still lands. The UI
        // trip itself (Pause -> Settings page) is ui.cpp and
        // remains a ui-suite fixture, specced separately.
        {
            RawPeer raw; uint8_t secret[32];
            hostSetup(0, raw, secret);
            CheckTrue("auditfix-A settings-mid-online: host move e2e4",
                      OnlineLocalMove(52, 36, 0));
            drive(&raw);
            CheckTrue("auditfix-A settings-mid-online: raw saw commit",
                      raw.Has(OnlineEventKind::MoveCommitted));
            Settings settingsBefore = settings;
            settings.scene = 3;
            settings.quality = 0;
            settings.musicVol = 7;
            settings.rich = true;
            settings.anim = false;
            g_testLang = 1;  // language flip under the session
            drive(&raw);     // poll cycles while "in Settings"
            CheckTrue("auditfix-A settings-mid-online: session live through settings+language flip",
                      gOnline.phase == OnlinePhase::InGame &&
                      gOnline.sessionLive && !gOnline.peerGone);
            settings = Settings();  // save/load replaces the struct
            settings.scene = 1;
            settings.musicVol = 44;
            g_testLang = 0;
            anim.active = false;
            uint8_t id1[32], h1[32];
            std::vector<uint8_t> m1 = {52, 36, 0};
            computeId(m1, id1, h1);
            raw.sess->SendPropose(12, 28, 0, 1, id1);  // e7e5
            drive(&raw);
            CheckTrue("auditfix-A settings-mid-online: opponent move lands after the trip",
                      moveLog.size() == 2 &&
                      gOnline.phase == OnlinePhase::InGame &&
                      gOnline.sessionLive);
            CheckTrue("auditfix-A settings-mid-online: loaded settings not clobbered by online poll",
                      settings.scene == 1 && settings.musicVol == 44);
            settings = settingsBefore;
            g_testLang = 0;
            raw.Drop();
            OnlineShutdown();
        }

        // Menu-state manager integration (ChatGPT delta-1
        // NIT, 22 Dec 2026): ServicePeerChannel detects the
        // local menu transition, sends OM_MENU_STATE once per
        // transition (never repeats while unchanged), the
        // receiving manager stores it in gOnline.peerInMenu,
        // and a reconnect generation resets the edge tracker
        // so the current state is resent unconditionally.
        {
            RawPeer raw; uint8_t secret[32];
            hostSetup(0, raw, secret);
            auto menuEvents = [&]() {
                int n = 0; bool last = false;
                for (const auto& e : raw.ev)
                    if (e.kind == OnlineEventKind::MenuStateReceived) {
                        n++; last = e.peerInMenu;
                    }
                return std::pair<int,bool>(n, last);
            };
            UiState savedUi = ui; bool savedPaused = paused;
            bool savedPromo = promoPending; promoPending = false;
            ui = UI_GAME; paused = false;
            raw.Clear(); drive(&raw);
            CheckTrue("menustate mgr: no resend while state unchanged",
                      menuEvents().first == 0);
            ui = UI_SETTINGS; drive(&raw);
            CheckTrue("menustate mgr: entering Settings sends once (in-menu)",
                      menuEvents().first == 1 && menuEvents().second);
            drive(&raw); drive(&raw);
            CheckTrue("menustate mgr: still in menu, no repeat send",
                      menuEvents().first == 1);
            ui = UI_GAME; drive(&raw);
            CheckTrue("menustate mgr: leaving menu sends once (out)",
                      menuEvents().first == 2 && !menuEvents().second);
            // Promotion picker rides the same menu state
            // (owner decision 25 Dec): opening it reports
            // in-menu once, closing reports out once, so the
            // peer's clock freezes/resumes with the picker.
            promoPending = true; drive(&raw);
            CheckTrue("menustate mgr: promotion picker sends once (in-menu)",
                      menuEvents().first == 3 && menuEvents().second);
            drive(&raw);
            CheckTrue("menustate mgr: picker open, no repeat send",
                      menuEvents().first == 3);
            promoPending = false; drive(&raw);
            CheckTrue("menustate mgr: picker close sends once (out)",
                      menuEvents().first == 4 && !menuEvents().second);
            // receiving side: raw reports, manager stores it
            CheckTrue("menustate mgr: peerInMenu starts false",
                      !gOnline.peerInMenu);
            raw.sess->SendMenuState(true); drive(&raw);
            CheckTrue("menustate mgr: peer report stored in gOnline.peerInMenu",
                      gOnline.peerInMenu);
            raw.sess->SendMenuState(false); drive(&raw);
            CheckTrue("menustate mgr: peer exit stored",
                      !gOnline.peerInMenu);
            // reconnect: host sits in Settings across the drop;
            // the new generation must resend in-menu state even
            // though it never changed during the outage
            ui = UI_SETTINGS; drive(&raw);
            CheckTrue("menustate mgr: in-menu sent before drop",
                      menuEvents().first == 5 && menuEvents().second);
            raw.Drop(); tick(100); drive(nullptr);
            CheckTrue("menustate mgr: PeerGone after drop",
                      gOnline.phase == OnlinePhase::PeerGone);
            raw.Clear();
            rawRejoin(raw, secret, 0);
            const OnlineEvent* sy = raw.Find(OnlineEventKind::SyncReceived);
            CheckTrue("menustate mgr: reconnect SYNC received", sy != nullptr);
            if (sy) {
                uint8_t id[32], hist[32];
                computeId(sy->syncMoves, id, hist);
                raw.sess->SendSyncAck(sy->ply, sy->positionId, hist);
            }
            drive(&raw);
            CheckTrue("menustate mgr: live again after SYNC_ACK",
                      gOnline.sessionLive && !gOnline.peerGone);
            CheckTrue("menustate mgr: current state resent on new generation",
                      menuEvents().first == 1 && menuEvents().second);
            drive(&raw);
            CheckTrue("menustate mgr: no repeat after resend",
                      menuEvents().first == 1);
            ui = savedUi; paused = savedPaused; promoPending = savedPromo;
            raw.Drop();
            OnlineShutdown();
        }

        // Host White: move, drop, host resigns while gone,
        // reconnect lands on terminal SYNC code 3.
        {
            RawPeer raw; uint8_t secret[32];
            hostSetup(0, raw, secret);
            CheckTrue("1c: host move e2e4", OnlineLocalMove(52, 36, 0));
            drive(&raw);
            CheckTrue("1c: raw saw commit", raw.Has(OnlineEventKind::MoveCommitted));
            // generation isolation: stale event discarded whole
            OnlineStatus stBefore = gOnline.status;
            OnlineTestInjectStaleEvent();
            CheckTrue("1c: stale-generation event discarded",
                      gOnline.phase == OnlinePhase::InGame &&
                      gOnline.status == stBefore && moveLog.size() == 1);
            raw.Drop();
            tick(100);
            drive(nullptr);
            CheckTrue("1c: host PeerGone after drop",
                      gOnline.phase == OnlinePhase::PeerGone && gOnline.peerGone);
            float wcBefore = state.wc;
            tick(5000);
            drive(nullptr);
            CheckTrue("1c: host clock frozen while gone", state.wc == wcBefore);
            // draw refused while gone, nothing recorded
            CheckTrue("1c: host draw refused while gone",
                      !OnlineLocalDrawOffer() && !drawOfferPending);
            // host resignation while gone: authoritative, own colour
            anim.active = false;  // move animation settled
            Resign(); Resign();
            CheckTrue("1c: host resign while gone recorded (White)",
                      gameOver && gameResult == "0-1" &&
                      gameEnd.kind == GameEndKind::Resignation &&
                      gameEnd.side == Side::White);
            rawRejoin(raw, secret, 1);
            CheckTrue("1c: host syncing, not Connected, before ACK",
                      gOnline.status == OnlineStatus::Syncing &&
                      gOnline.peerGone && !gOnline.sessionLive &&
                      !OnlineHumanTurn());
            const OnlineEvent* sy = raw.Find(OnlineEventKind::SyncReceived);
            CheckTrue("1c: terminal SYNC code 3 (White resigned)",
                      sy && sy->syncTerminal == 3);
            if (sy) {
                uint8_t id[32], hist[32];
                computeId(sy->syncMoves, id, hist);
                raw.sess->SendSyncAck(sy->ply, sy->positionId, hist);
            }
            drive(&raw);
            // 1D: terminal SYNC acked -> Finished+Live, never
            // back to InGame.
            CheckTrue("1c/1d: host Finished+Live after terminal SYNC_ACK",
                      gOnline.sessionLive && !gOnline.peerGone &&
                      gOnline.phase == OnlinePhase::Finished &&
                      gOnline.status == OnlineStatus::GameFinished);
            raw.Drop();
            OnlineShutdown();
        }

        // Host Black, host offered draw, drop, reconnect:
        // role byte 1, seeded session accepts the accept.
        {
            RawPeer raw; uint8_t secret[32];
            hostSetup(1, raw, secret);  // host Black, raw White
            raw.sess->SendPropose(52, 36, 0, 0,
                [&]{ static uint8_t id[32]; std::vector<uint8_t> m;
                     uint8_t h[32]; computeId(m, id, h); return id; }());
            drive(&raw);
            CheckTrue("1c: proposal committed by host", moveLog.size() == 1);
            anim.active = false;
            OfferDraw();
            CheckTrue("1c: host (Black) draw offer sent", drawOfferPending);
            drive(&raw);
            CheckTrue("1c: raw saw draw offer", raw.Has(OnlineEventKind::DrawOffered));
            raw.Drop(); tick(100); drive(nullptr);
            rawRejoin(raw, secret, 1);
            const OnlineEvent* sy = raw.Find(OnlineEventKind::SyncReceived);
            CheckTrue("1c: SYNC draw byte is role 1 (host offered)",
                      sy && sy->syncDrawOffer == 1);
            if (sy) {
                uint8_t id[32], hist[32];
                computeId(sy->syncMoves, id, hist);
                raw.sess->SendSyncAck(sy->ply, sy->positionId, hist);
            }
            drive(&raw);
            CheckTrue("1c: joiner accept after SYNC sends (seeded)",
                      raw.sess->SendDrawAccept());
            drive(&raw);
            CheckTrue("1c: host recorded agreed draw",
                      gameOver && gameResult == "1/2-1/2");
            raw.Drop();
            OnlineShutdown();
        }

        // Host Black, JOINER offered, drop, reconnect: role
        // byte 2; host decline validates against seeded offer.
        {
            RawPeer raw; uint8_t secret[32];
            hostSetup(1, raw, secret);
            CheckTrue("1c: raw draw offer sends", raw.sess->SendDrawOffer());
            drive(&raw);
            CheckTrue("1c: host sees offer by White",
                      drawOfferPending && drawOfferByWhite);
            raw.Drop(); tick(100); drive(nullptr);
            rawRejoin(raw, secret, 0);
            const OnlineEvent* sy = raw.Find(OnlineEventKind::SyncReceived);
            CheckTrue("1c: SYNC draw byte is role 2 (joiner offered)",
                      sy && sy->syncDrawOffer == 2);
            if (sy) {
                uint8_t id[32], hist[32];
                computeId(sy->syncMoves, id, hist);
                raw.sess->SendSyncAck(sy->ply, sy->positionId, hist);
            }
            drive(&raw);
            CheckTrue("1c: host decline after SYNC sends (seeded)",
                      OnlineLocalDrawAnswer(false));
            drive(&raw);
            CheckTrue("1c: raw saw decline", raw.Has(OnlineEventKind::DrawDeclined));
            raw.Drop();
            OnlineShutdown();
        }

        // Double reconnect race + SYNC timeout + half-open.
        {
            RawPeer raw, raw2; uint8_t secret[32];
            hostSetup(0, raw, secret);
            OnlineLocalMove(52, 36, 0);
            drive(&raw);
            raw.Drop(); tick(100); drive(nullptr);
            rawRejoin(raw, secret, 1);  // candidate 1 syncing
            CheckTrue("1c: candidate 1 syncing",
                      gOnline.peerState == OnlinePeerState::Syncing);
            // candidate 2 authenticates during the SYNC cycle
            raw2.sock = OnlineConnect("127.0.0.1", uint16_t(gOnline.port), 3000);
            uint8_t zeroSid[16] = {};
            raw2.sess = new OnlineSession(false, secret, zeroSid, TestRng, "Raw2");
            raw2.sess->SetLastKnownPly(1);
            raw2.chan = new OnlineChannel{raw2.sock, raw2.sess, {}};
            raw2.sess->BeginJoin();
            for (int i = 0; i < 60; i++) {
                OnlinePoll(tNow); raw.PumpRaw(tNow); raw2.PumpRaw(tNow);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            CheckTrue("1c: second candidate rejected, first still syncing",
                      raw2.Has(OnlineEventKind::Closed) &&
                      gOnline.peerState == OnlinePeerState::Syncing);
            raw2.Drop();
            // SYNC_ACK never arrives: deadline poisons generation
            tick(11000);
            drive(&raw);
            CheckTrue("1c: SYNC timeout returns host to PeerGone",
                      gOnline.phase == OnlinePhase::PeerGone &&
                      gOnline.peerState == OnlinePeerState::Gone &&
                      !gOnline.sessionLive);
            raw.Drop();
            // fresh reconnect after timeout works
            rawRejoin(raw, secret, 1);
            const OnlineEvent* sy = raw.Find(OnlineEventKind::SyncReceived);
            if (sy) {
                uint8_t id[32], hist[32];
                computeId(sy->syncMoves, id, hist);
                raw.sess->SendSyncAck(sy->ply, sy->positionId, hist);
            }
            drive(&raw);
            CheckTrue("1c: reconnect after SYNC timeout goes live",
                      gOnline.sessionLive);
            // half-open: raw goes silent (never pumps, PINGs
            // unanswered); a reconnect candidate replaces it
            // only after the stale threshold.
            tick(3000); drive(&raw);          // ping/pong round trip
            tick(9000); drive(nullptr);       // raw silent 9s
            CheckTrue("1c: peer still live before stale threshold",
                      gOnline.sessionLive);
            tick(3000);                        // now >10s silent
            raw2.sock = OnlineConnect("127.0.0.1", uint16_t(gOnline.port), 3000);
            raw2.sess = new OnlineSession(false, secret, zeroSid, TestRng, "Raw2");
            raw2.sess->SetLastKnownPly(1);
            raw2.chan = new OnlineChannel{raw2.sock, raw2.sess, {}};
            raw2.sess->BeginJoin();
            for (int i = 0; i < 60; i++) {
                OnlinePoll(tNow); raw2.PumpRaw(tNow);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            CheckTrue("1c: stale half-open peer replaced by reconnect",
                      gOnline.peerState == OnlinePeerState::Syncing &&
                      raw2.Has(OnlineEventKind::SyncReceived));
            const OnlineEvent* sy2 = raw2.Find(OnlineEventKind::SyncReceived);
            if (sy2) {
                uint8_t id[32], hist[32];
                computeId(sy2->syncMoves, id, hist);
                raw2.sess->SendSyncAck(sy2->ply, sy2->positionId, hist);
            }
            drive(&raw2);
            CheckTrue("1c: replacement generation goes live",
                      gOnline.sessionLive);
            // missed PONGs alone declare the peer gone
            tick(12000);
            drive(nullptr);
            CheckTrue("1c-hb: missed PONGs declare PeerGone",
                      gOnline.phase == OnlinePhase::PeerGone &&
                      !gOnline.sessionLive);
            raw.Drop(); raw2.Drop();
            OnlineShutdown();
        }

        // Fresh joiner mid-game + second joiner while live.
        {
            RawPeer raw, raw2; uint8_t secret[32];
            hostSetup(0, raw, secret);
            raw2.sock = OnlineConnect("127.0.0.1", uint16_t(gOnline.port), 3000);
            uint8_t zeroSid[16] = {};
            raw2.sess = new OnlineSession(false, secret, zeroSid, TestRng, "Raw2");
            raw2.chan = new OnlineChannel{raw2.sock, raw2.sess, {}};
            raw2.sess->BeginJoin();  // fresh (lastPly = FFFFFFFF)
            for (int i = 0; i < 60; i++) {
                OnlinePoll(tNow); raw.PumpRaw(tNow); raw2.PumpRaw(tNow);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            CheckTrue("1c: second/fresh joiner rejected while live",
                      raw2.Has(OnlineEventKind::Closed) && gOnline.sessionLive);
            raw.Drop(); raw2.Drop();
            OnlineShutdown();
        }

        // ---------- manager as JOINER, raw host ----------
        struct RawHost {
            OnlineSock listener = OnlineInvalidSock();
            uint16_t port = 0;
            RawPeer peer;
            uint8_t secret[32];
            uint8_t sid[16];
            bool Listen(int p, const uint8_t* sec) {
                memcpy(secret, sec, 32);
                for (int i = 0; i < 16; i++) sid[i] = uint8_t(sec[i] ^ 0x5A);
                listener = OnlineListen(uint16_t(p), &port);
                return listener != OnlineInvalidSock();
            }
            void Accept() {
                peer.sock = OnlineAccept(listener, 3000);
                peer.sess = new OnlineSession(true, secret, sid, TestRng, "Host");
                peer.chan = new OnlineChannel{peer.sock, peer.sess, {}};
                peer.sess->BeginHost();
            }
            void CloseAll() {
                peer.Drop();
                if (listener != OnlineInvalidSock()) OnlineCloseSock(listener);
                listener = OnlineInvalidSock();
            }
        };
        int joinPort = 37000 + int(getpid() % 15000);
        auto joinerSetup = [&](RawHost& rh, bool hostWhite) {
            OnlineShutdown();
            Restart();
            tick(1000);
            uint8_t sec[32];
            for (int i = 0; i < 32; i++) sec[i] = uint8_t(0x40 + i);
            CheckTrue("1c: raw host listens", rh.Listen(joinPort++, sec));
            std::string code = "127.0.0.1:" + std::to_string(rh.port) +
                               "#" + b64enc(sec, 32);
            CheckTrue("1c: joiner begins", OnlineJoinBegin(code, "Youssef"));
            rh.Accept();
            drive(&rh.peer);
            uint8_t id0[32], h0[32];
            std::vector<uint8_t> none;
            computeId(none, id0, h0);
            rh.peer.sess->SetAuthoritativeState(0, id0);
            int enteredBefore = g_pawnGameEnteredCalls;
            rh.peer.sess->SendStart(hostWhite, 1, id0, 600000, 600000);
            drive(&rh.peer);
            CheckTrue("1c: joiner in game", gOnline.phase == OnlinePhase::InGame);
            CheckTrue("press-me: joiner game entry retires cue exactly once",
                      g_pawnGameEnteredCalls == enteredBefore + 1);
            rh.peer.Clear();
        };

        // Proposal pending across drop; refused actions while
        // gone; failed SYNC keeps proposal; good SYNC clears it.
        {
            RawHost rh;
            joinerSetup(rh, true);  // joiner Black
            uint8_t id1[32], h1[32];
            std::vector<uint8_t> m1 = {52, 36, 0};
            computeId(m1, id1, h1);
            rh.peer.sess->SetAuthoritativeState(1, id1);
            rh.peer.sess->SendCommit(52, 36, 0, 1, id1, 599000, 600000);
            drive(&rh.peer);
            CheckTrue("1c: joiner applied commit", moveLog.size() == 1);
            CheckTrue("1c: joiner proposes e7e5", OnlineLocalMove(12, 28, 0));
            CheckTrue("1c: proposal pending", gOnline.proposalPending);
            rh.peer.Drop();
            tick(100); drive(nullptr);
            CheckTrue("1c: joiner PeerGone", gOnline.phase == OnlinePhase::PeerGone);
            // D7: resign/draw refused, nothing recorded
            anim.active = false;
            Resign(); Resign();
            CheckTrue("1c: joiner resign refused while gone",
                      !gameOver && gameStatus.code == GS_ONLINE_RECONNECT_FIRST);
            OfferDraw();
            CheckTrue("1c: joiner draw refused while gone",
                      !drawOfferPending &&
                      gameStatus.code == GS_ONLINE_RECONNECT_FIRST);
            // no premature mutation while gone
            OnlineLocalMove(12, 28, 0);
            CheckTrue("1c: move refused while gone", moveLog.size() == 1);
            // reconnect (double press guarded), raw host returns
            OnlineReconnect();
            CheckTrue("1c: reconnect attempt in progress", gOnline.reconnecting);
            OnlineReconnect();
            CheckTrue("1c: duplicate reconnect refused", gOnline.reconnecting);
            rh.Accept();
            rh.peer.sess->SetAuthoritativeState(1, id1);
            drive(&rh.peer);
            CheckTrue("1c: joiner syncing after auth",
                      gOnline.status == OnlineStatus::Syncing &&
                      gOnline.proposalPending);
            // failed SYNC (wrong identity): proposal survives
            uint8_t badId[32] = {};
            rh.peer.sess->SetExpectedSyncAck(1, badId, h1);
            rh.peer.sess->SendSync(m1, 599000, 600000, false, 0, 0, 1, badId);
            drive(&rh.peer);
            CheckTrue("1c: bad SYNC fails closed, proposal kept",
                      gOnline.desynced && gOnline.proposalPending &&
                      gOnline.phase == OnlinePhase::PeerGone);
            rh.peer.Drop(); tick(100); drive(nullptr);
            // reconnect again: desync latch must not eat the
            // new generation's events
            OnlineReconnect();
            rh.Accept();
            rh.peer.sess->SetAuthoritativeState(1, id1);
            drive(&rh.peer);
            rh.peer.sess->SetExpectedSyncAck(1, id1, h1);
            rh.peer.sess->SendSync(m1, 599000, 600000, false, 0, 0, 1, id1);
            drive(&rh.peer);
            CheckTrue("1c: SYNC rebuild clears proposal + desync",
                      !gOnline.proposalPending && !gOnline.desynced &&
                      gOnline.phase == OnlinePhase::InGame);
            CheckTrue("1c: host got SYNC_ACK",
                      rh.peer.Has(OnlineEventKind::SyncAcked));
            CheckTrue("1c: joiner can move after recovery",
                      OnlineLocalMove(12, 28, 0) && gOnline.proposalPending);
            rh.CloseAll();
            OnlineShutdown();
        }

        // Terminal SYNC reconstruction matrix (joiner side).
        auto terminalCase = [&](const char* name, uint8_t term,
                                std::vector<uint8_t> moves,
                                uint32_t wc, uint32_t bc,
                                bool wantOver, const char* wantResult,
                                bool wantAck, bool hostWhite = true) {
            RawHost rh;
            joinerSetup(rh, hostWhite);
            rh.peer.Drop(); tick(100); drive(nullptr);
            OnlineReconnect();
            rh.Accept();
            uint8_t id[32], hist[32];
            computeId(moves, id, hist);
            rh.peer.sess->SetAuthoritativeState(
                uint32_t(moves.size() / 3), id);
            drive(&rh.peer);
            bool wt = (moves.size() / 3) % 2 == 0;
            rh.peer.sess->SetExpectedSyncAck(
                uint32_t(moves.size() / 3), id, hist);
            rh.peer.sess->SendSync(moves, wc, bc, wt, 0, term,
                                   uint32_t(moves.size() / 3), id);
            drive(&rh.peer);
            bool acked = rh.peer.Has(OnlineEventKind::SyncAcked);
            CheckTrue(name, gameOver == wantOver &&
                      (!wantOver || gameResult == wantResult) &&
                      acked == wantAck);
            rh.CloseAll();
            OnlineShutdown();
        };
        std::vector<uint8_t> e4 = {52, 36, 0};
        std::vector<uint8_t> mate = {53, 45, 0, 12, 28, 0,
                                     54, 38, 0, 3, 39, 0};  // fool's mate
        terminalCase("1c-term: code1 mate replay ends game",
                     1, mate, 599000, 599000, true, "0-1", true);
        terminalCase("1c-term: code1 live replay fails closed, no ACK",
                     1, e4, 599000, 600000, false, "", false);
        terminalCase("1c-term: code2 draw agreement",
                     2, e4, 599000, 600000, true, "1/2-1/2", true);
        terminalCase("1c-term: code3 White resigned",
                     3, e4, 599000, 600000, true, "0-1", true);
        terminalCase("1c-term: code4 Black resigned",
                     4, e4, 599000, 600000, true, "1-0", true);
        terminalCase("1c-term: code7 flag, White expired",
                     7, e4, 0, 600000, true, "0-1", true);
        terminalCase("1c-term: code7 flag, Black expired",
                     7, e4, 599000, 0, true, "1-0", true);
        terminalCase("1c-term: code7 both zero ambiguous, no ACK",
                     7, e4, 0, 0, false, "", false);
        terminalCase("1c-term: code7 both positive ambiguous, no ACK",
                     7, e4, 599000, 600000, false, "", false);
        // 1C fix round: code 7 must not overwrite a
        // board-derived result - mate replay + unambiguous
        // flag snapshot fails closed, no ACK.
        terminalCase("1c-fix: code7 over mate replay fails closed, no ACK",
                     7, mate, 0, 599000, true, "0-1", false);
        terminalCase("1c-term: host Black, code3 White resigned",
                     3, e4, 599000, 600000, true, "0-1", true, false);
        terminalCase("1c-term: host Black, code4 Black resigned",
                     4, e4, 599000, 600000, true, "1-0", true, false);
        terminalCase("1c-term: host Black, code2 draw agreement",
                     2, e4, 599000, 600000, true, "1/2-1/2", true, false);
        {
            // legacy code 6: honest status, no ACK
            RawHost rh;
            joinerSetup(rh, true);
            rh.peer.Drop(); tick(100); drive(nullptr);
            OnlineReconnect();
            rh.Accept();
            uint8_t id[32], hist[32];
            computeId(e4, id, hist);
            rh.peer.sess->SetAuthoritativeState(1, id);
            drive(&rh.peer);
            rh.peer.sess->SetExpectedSyncAck(1, id, hist);
            rh.peer.sess->SendSync(e4, 599000, 600000, false, 0, 6, 1, id);
            drive(&rh.peer);
            CheckTrue("1c-term: legacy code6 fails closed, no ACK, honest status",
                      !rh.peer.Has(OnlineEventKind::SyncAcked) &&
                      gOnline.status == OnlineStatus::LegacySession &&
                      gOnline.phase == OnlinePhase::PeerGone);
            // 1D fix: LegacySession is final - direct
            // OnlineReconnect refused in PeerGone AND in
            // Finished+Gone/Failed (no retry loop, 1C rule).
            OnlineReconnect();
            CheckTrue("1d-fix: no Reconnect from PeerGone+Legacy",
                      gOnline.phase == OnlinePhase::PeerGone &&
                      gOnline.status == OnlineStatus::LegacySession &&
                      !gOnline.reconnecting);
            gOnline.phase = OnlinePhase::Finished;
            OnlineReconnect();
            CheckTrue("1d-fix: no Reconnect from Finished+Legacy",
                      gOnline.phase == OnlinePhase::Finished &&
                      gOnline.status == OnlineStatus::LegacySession &&
                      !gOnline.reconnecting);
            rh.CloseAll();
            OnlineShutdown();
        }

        // Stale secret reconnect: auth failure, no hang.
        {
            RawHost rh;
            joinerSetup(rh, true);
            rh.peer.Drop(); tick(100); drive(nullptr);
            // host restarted with a different secret, same port
            uint8_t sec2[32];
            for (int i = 0; i < 32; i++) sec2[i] = uint8_t(0x90 + i);
            memcpy(rh.secret, sec2, 32);
            for (int i = 0; i < 16; i++) rh.sid[i] = uint8_t(sec2[i] ^ 0x5A);
            OnlineReconnect();
            rh.Accept();
            drive(&rh.peer);
            // Migrated (T-JOIN-14): stale secret is ProofRefused.
            CheckTrue("T-JOIN-14 1c: stale-secret reconnect -> ProofRefused PeerGone",
                      gOnline.phase == OnlinePhase::PeerGone &&
                      gOnline.status == OnlineStatus::ProofRefused &&
                      !gOnline.reconnecting);
            rh.CloseAll();
            OnlineShutdown();
        }

        // Joiner deadlines: silent host (handshake) and
        // authenticated-but-no-SYNC both return to PeerGone.
        {
            RawHost rh;
            joinerSetup(rh, true);
            rh.peer.Drop(); tick(100); drive(nullptr);
            OnlineReconnect();
            // accept the socket but never speak HELLO; one Poll
            // at frame cadence promotes the TCP attempt (the
            // greeting window anchors at TCP success, A4)
            OnlineSock silent = OnlineAccept(rh.listener, 3000);
            OnlinePoll(tNow);
            tick(11000);
            drive(nullptr);
            // Migrated (T-JOIN-15): silent host is NoHello.
            CheckTrue("T-JOIN-15 1c: handshake timeout -> PeerGone NoHello",
                      gOnline.phase == OnlinePhase::PeerGone &&
                      gOnline.status == OnlineStatus::NoHello &&
                      !gOnline.reconnecting);
            OnlineCloseSock(silent);
            // reconnect, authenticate, but host never sends SYNC
            OnlineReconnect();
            rh.Accept();
            uint8_t id0[32], h0[32];
            std::vector<uint8_t> none;
            computeId(none, id0, h0);
            rh.peer.sess->SetAuthoritativeState(0, id0);
            drive(&rh.peer);
            CheckTrue("1c: joiner syncing before SYNC timeout",
                      gOnline.status == OnlineStatus::Syncing);
            tick(11000);
            drive(nullptr);
            CheckTrue("1c: SYNC timeout -> PeerGone, reconnectable",
                      gOnline.phase == OnlinePhase::PeerGone &&
                      !gOnline.reconnecting);
            rh.CloseAll();
            OnlineShutdown();
        }


        // Draw-offer status side (1C fix round): payload.side
        // is the RESPONDER ("Black/White: D accepts"), for
        // both offerers x both host colours, via SYNC.
        {
            auto drawCase = [&](const char* name, bool hostWhite,
                                uint8_t roleByte, bool wantByWhite,
                                Side wantResponder) {
                RawHost rh;
                joinerSetup(rh, hostWhite);
                rh.peer.Drop(); tick(100); drive(nullptr);
                OnlineReconnect();
                rh.Accept();
                std::vector<uint8_t> none;
                uint8_t id[32], hist[32];
                computeId(none, id, hist);
                rh.peer.sess->SetAuthoritativeState(0, id);
                drive(&rh.peer);
                rh.peer.sess->SetExpectedSyncAck(0, id, hist);
                rh.peer.sess->SendSync(none, 600000, 600000, true,
                                       roleByte, 0, 0, id);
                drive(&rh.peer);
                CheckTrue(name,
                          drawOfferPending &&
                          drawOfferByWhite == wantByWhite &&
                          gameStatus.code == GS_DRAW_OFFER_OPEN &&
                          gameStatus.payload.side == wantResponder &&
                          rh.peer.Has(OnlineEventKind::SyncAcked));
                rh.CloseAll();
                OnlineShutdown();
            };
            // host White: role1 host offered (White) -> Black responds
            drawCase("1c-fix-draw: hostW host offered, Black responds",
                     true, 1, true, Side::Black);
            // host White: role2 joiner offered (Black) -> White responds
            drawCase("1c-fix-draw: hostW joiner offered, White responds",
                     true, 2, false, Side::White);
            // host Black: role1 host offered (Black) -> White responds
            drawCase("1c-fix-draw: hostB host offered, White responds",
                     false, 1, false, Side::White);
            // host Black: role2 joiner offered (White) -> Black responds
            drawCase("1c-fix-draw: hostB joiner offered, Black responds",
                     false, 2, true, Side::Black);
        }

        // PONG race (1C fix round, real socket): a PONG that
        // is already in the host's receive buffer before the
        // stale threshold must be read before the stale
        // decision on the first poll after it.
        {
            RawPeer raw; uint8_t secret[32];
            hostSetup(0, raw, secret);
            tick(3000); drive(&raw);   // ping/pong round trip
            CheckTrue("1c-fix-pong: live after round trip",
                      gOnline.sessionLive);
            tick(9000); drive(nullptr);  // host pings; raw silent
            // raw answers now: PONG enters host receive buffer
            // at ~9s, before the 10s threshold - but the host
            // does not poll again until after it.
            raw.PumpRaw(tNow);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            raw.PumpRaw(tNow);  // flush the queued PONG
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            tick(2000);  // first poll is now past the threshold
            OnlinePoll(tNow);
            CheckTrue("1c-fix-pong: buffered PONG read before stale decision",
                      gOnline.sessionLive &&
                      gOnline.phase == OnlinePhase::InGame &&
                      gOnline.peerState == OnlinePeerState::Live);
            raw.Drop();
            OnlineShutdown();
        }

        // Retained generation tuple (1C fix round): capture
        // the live connection's tuple, replace the peer via
        // reconnect, deliver the old tuple - discarded whole.
        {
            RawPeer raw; uint8_t secret[32];
            hostSetup(0, raw, secret);
            OnlineLocalMove(52, 36, 0);
            drive(&raw);
            OnlineTestRetainPeerEvent();
            raw.Drop(); tick(100); drive(nullptr);
            rawRejoin(raw, secret, 1);
            const OnlineEvent* sy = raw.Find(OnlineEventKind::SyncReceived);
            if (sy) {
                uint8_t id[32], hist[32];
                computeId(sy->syncMoves, id, hist);
                raw.sess->SendSyncAck(sy->ply, sy->positionId, hist);
            }
            drive(&raw);
            CheckTrue("1c-fix-gen: replacement generation live",
                      gOnline.sessionLive &&
                      gOnline.phase == OnlinePhase::InGame);
            OnlineStatus stBefore = gOnline.status;
            OnlineTestDeliverRetainedPeerEvent();
            CheckTrue("1c-fix-gen: retained old tuple discarded whole",
                      gOnline.sessionLive &&
                      gOnline.phase == OnlinePhase::InGame &&
                      gOnline.status == stBefore &&
                      moveLog.size() == 1);
            raw.Drop();
            OnlineShutdown();
        }

        // START_ACK window (1C fix round): host clock/status
        // frozen until the joiner acknowledges START; only
        // then Connected + live. Separate from reconnect SYNC.
        {
            RawPeer raw; uint8_t secret[32];
            OnlineShutdown(); Restart(); tick(1000);
            static int startPort = 26000 + int(getpid() % 15000);
            CheckTrue("1c-fix-start: host begins",
                      OnlineHostBegin(0, 1, startPort++, false, ""));
            std::string code = gOnline.connectCode;
            b64dec(code.substr(code.rfind('#') + 1), secret);
            raw.sock = OnlineConnect("127.0.0.1",
                                     uint16_t(gOnline.port), 3000);
            uint8_t zeroSid[16] = {};
            raw.sess = new OnlineSession(false, secret, zeroSid,
                                         TestRng, "Raw");
            raw.chan = new OnlineChannel{raw.sock, raw.sess, {}};
            raw.sess->BeginJoin();
            drive(&raw);
            OnlineHostStartGame();
            drive(&raw);  // START delivered; no ACK yet
            CheckTrue("1c-fix-start: frozen Syncing before START_ACK",
                      gOnline.peerGone && !gOnline.sessionLive &&
                      gOnline.status == OnlineStatus::Syncing &&
                      gOnline.peerState == OnlinePeerState::Syncing &&
                      !OnlineHumanTurn());
            const OnlineEvent* st = raw.Find(OnlineEventKind::StartReceived);
            if (st) raw.sess->SendStartAck(0, st->positionId);
            drive(&raw);
            CheckTrue("1c-fix-start: Connected + live after START_ACK",
                      !gOnline.peerGone && gOnline.sessionLive &&
                      gOnline.status == OnlineStatus::Connected &&
                      gOnline.peerState == OnlinePeerState::Live);
            raw.Drop();
            OnlineShutdown();
        }

        // Waiting-for-Start heartbeat guard (13 Dec 2026,
        // owner directive): no 10s auto-disconnect while the
        // host decides. The wait ends on Start, Leave/Reject,
        // transport drop, or a provably stale heartbeat.
        {
            // Joiner survives 30s of waiting with PONGs
            // flowing; host starts at 30s; game begins.
            RawHost rh;
            OnlineShutdown(); Restart(); tick(1000);
            uint8_t sec[32];
            for (int i = 0; i < 32; i++) sec[i] = uint8_t(0x40 + i);
            CheckTrue("waitstart: raw host listens",
                      rh.Listen(joinPort++, sec));
            std::string code = "127.0.0.1:" + std::to_string(rh.port) +
                               "#" + b64enc(sec, 32);
            CheckTrue("waitstart: joiner begins",
                      OnlineJoinBegin(code, "Youssef"));
            rh.Accept();
            drive(&rh.peer);
            CheckTrue("waitstart: joiner waiting for start",
                      gOnline.phase == OnlinePhase::WaitingStart);
            // ClockSnapshot sentinel (fix round): pre-game
            // PONGs carry no meaningful clock snapshot; the
            // joiner's display clocks must survive 30s of
            // them untouched, then START installs the real
            // game clocks.
            state.wc = 123.0f; state.bc = 456.0f;
            for (int i = 0; i < 15; i++) { tick(2000); drive(&rh.peer, 10); }
            CheckTrue("waitstart: still waiting at 30s, no 10s disconnect",
                      gOnline.phase == OnlinePhase::WaitingStart &&
                      gOnline.status == OnlineStatus::WaitingStart);
            CheckTrue("waitstart: pre-game PONGs leave display clocks untouched",
                      state.wc == 123.0f && state.bc == 456.0f);
            uint8_t id0[32], h0[32];
            std::vector<uint8_t> none;
            computeId(none, id0, h0);
            rh.peer.sess->SetAuthoritativeState(0, id0);
            rh.peer.sess->SendStart(true, 1, id0, 600000, 600000);
            drive(&rh.peer);
            CheckTrue("waitstart: late START begins the game",
                      gOnline.phase == OnlinePhase::InGame &&
                      gOnline.peerState == OnlinePeerState::Live);
            CheckTrue("waitstart: START installs the real game clocks",
                      state.wc == 600.0f && state.bc == 600.0f);
            rh.CloseAll();
            OnlineShutdown();
        }
        {
            // Joiner: host vanishes silently pre-game (socket
            // open, no PONGs) -> stale heartbeat ends the wait.
            RawHost rh;
            OnlineShutdown(); Restart(); tick(1000);
            uint8_t sec[32];
            for (int i = 0; i < 32; i++) sec[i] = uint8_t(0x40 + i);
            rh.Listen(joinPort++, sec);
            std::string code = "127.0.0.1:" + std::to_string(rh.port) +
                               "#" + b64enc(sec, 32);
            OnlineJoinBegin(code, "Youssef");
            rh.Accept();
            drive(&rh.peer);
            CheckTrue("waitstart-stale: waiting before silence",
                      gOnline.phase == OnlinePhase::WaitingStart);
            tick(3000); drive(&rh.peer, 10);  // PONG baseline
            tick(11000); drive(nullptr);      // host silent >10s
            CheckTrue("waitstart-stale: stale heartbeat -> Failed HostEnded",
                      gOnline.phase == OnlinePhase::Failed &&
                      gOnline.status == OnlineStatus::HostEnded);
            rh.CloseAll();
            OnlineShutdown();
        }
        {
            // Out-of-order: START lands in the joiner's
            // receive buffer after the stale threshold but
            // before its next poll - the buffered START is
            // read first (ServicePeerChannel precedes every
            // stale decision), so the game begins.
            RawHost rh;
            OnlineShutdown(); Restart(); tick(1000);
            uint8_t sec[32];
            for (int i = 0; i < 32; i++) sec[i] = uint8_t(0x40 + i);
            rh.Listen(joinPort++, sec);
            std::string code = "127.0.0.1:" + std::to_string(rh.port) +
                               "#" + b64enc(sec, 32);
            OnlineJoinBegin(code, "Youssef");
            rh.Accept();
            drive(&rh.peer);
            tick(3000); drive(&rh.peer, 10);  // PONG baseline ~now
            uint8_t id0[32], h0[32];
            std::vector<uint8_t> none;
            computeId(none, id0, h0);
            rh.peer.sess->SetAuthoritativeState(0, id0);
            tick(9000); drive(nullptr);  // joiner pings; host silent
            // host answers: PONG enters the joiner's receive
            // buffer at ~9s, before the threshold - but the
            // joiner does not poll again until after it. The
            // host also presses Start in that window.
            rh.peer.PumpRaw(tNow);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            rh.peer.PumpRaw(tNow);  // flush the queued PONG
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            tick(2000);  // first poll is now past the threshold
            rh.peer.sess->SendStart(true, 1, id0, 600000, 600000);
            rh.peer.chan->Flush(tNow, 100);
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
            OnlinePoll(tNow);  // buffered PONG + START read first
            // The stale decision must not fire on this poll:
            // either the START already landed (InGame) or the
            // buffered PONG refreshed liveness (still waiting).
            CheckTrue("waitstart-ooo: no stale drop on first poll",
                      gOnline.phase == OnlinePhase::InGame ||
                      gOnline.phase == OnlinePhase::WaitingStart);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            OnlinePoll(tNow);
            drive(&rh.peer, 20);  // frame loop drains the rest
            CheckTrue("waitstart-ooo: buffered START beats stale decision",
                      gOnline.phase == OnlinePhase::InGame &&
                      gOnline.peerState == OnlinePeerState::Live);
            rh.CloseAll();
            OnlineShutdown();
        }
        {
            // Host side: PeerWaiting survives 30s with the
            // joiner answering PINGs; late Start works. Then
            // a second wait where the joiner goes silent:
            // stale heartbeat returns the host to Hosting.
            RawPeer raw; uint8_t secret[32];
            OnlineShutdown(); Restart(); tick(1000);
            static int waitPort = 28000 + int(getpid() % 15000);
            CheckTrue("waitstart-host: host begins",
                      OnlineHostBegin(0, 1, waitPort++, false, ""));
            std::string code = gOnline.connectCode;
            b64dec(code.substr(code.rfind('#') + 1), secret);
            raw.sock = OnlineConnect("127.0.0.1",
                                     uint16_t(gOnline.port), 3000);
            uint8_t zeroSid[16] = {};
            raw.sess = new OnlineSession(false, secret, zeroSid,
                                         TestRng, "Raw");
            raw.chan = new OnlineChannel{raw.sock, raw.sess, {}};
            raw.sess->BeginJoin();
            drive(&raw);
            CheckTrue("waitstart-host: PeerWaiting after auth",
                      gOnline.phase == OnlinePhase::PeerWaiting);
            for (int i = 0; i < 15; i++) { tick(2000); drive(&raw, 10); }
            CheckTrue("waitstart-host: still PeerWaiting at 30s",
                      gOnline.phase == OnlinePhase::PeerWaiting);
            OnlineHostStartGame();
            drive(&raw);
            const OnlineEvent* st = raw.Find(OnlineEventKind::StartReceived);
            CheckTrue("waitstart-host: raw got late START", st != nullptr);
            if (st) raw.sess->SendStartAck(0, st->positionId);
            drive(&raw);
            CheckTrue("waitstart-host: live after late START_ACK",
                      gOnline.sessionLive &&
                      gOnline.peerState == OnlinePeerState::Live);
            raw.Drop();
            OnlineShutdown();

            // silent joiner variant
            OnlineShutdown(); Restart(); tick(1000);
            CheckTrue("waitstart-host-stale: host begins",
                      OnlineHostBegin(0, 1, waitPort++, false, ""));
            code = gOnline.connectCode;
            b64dec(code.substr(code.rfind('#') + 1), secret);
            raw.sock = OnlineConnect("127.0.0.1",
                                     uint16_t(gOnline.port), 3000);
            raw.sess = new OnlineSession(false, secret, zeroSid,
                                         TestRng, "Raw");
            raw.chan = new OnlineChannel{raw.sock, raw.sess, {}};
            raw.sess->BeginJoin();
            drive(&raw);
            tick(3000); drive(&raw, 10);  // PONG baseline
            tick(11000); drive(nullptr);  // joiner silent >10s
            CheckTrue("waitstart-host-stale: back to Hosting",
                      gOnline.phase == OnlinePhase::Hosting &&
                      gOnline.status == OnlineStatus::HostingWait &&
                      gOnline.peerState == OnlinePeerState::NoPeer);
            raw.Drop();
            OnlineShutdown();
        }
        {
            // Ordering race (fix round): a fresh joiner
            // completes authentication on the very poll that
            // retires the stale PeerWaiting peer. The stale
            // retirement runs before pending processing, so
            // the candidate sees the freed slot and is
            // accepted - not OB_REJECTED against a peer that
            // is already gone.
            RawPeer raw, raw2; uint8_t secret[32];
            OnlineShutdown(); Restart(); tick(1000);
            static int racePort = 30000 + int(getpid() % 15000);
            CheckTrue("waitstart-race: host begins",
                      OnlineHostBegin(0, 1, racePort++, false, ""));
            std::string code = gOnline.connectCode;
            b64dec(code.substr(code.rfind('#') + 1), secret);
            uint8_t zeroSid[16] = {};
            raw.sock = OnlineConnect("127.0.0.1",
                                     uint16_t(gOnline.port), 3000);
            raw.sess = new OnlineSession(false, secret, zeroSid,
                                         TestRng, "Raw");
            raw.chan = new OnlineChannel{raw.sock, raw.sess, {}};
            raw.sess->BeginJoin();
            drive(&raw);
            CheckTrue("waitstart-race: PeerWaiting after auth",
                      gOnline.phase == OnlinePhase::PeerWaiting);
            tick(3000); drive(&raw, 10);  // PONG baseline
            tick(8000);                   // 8s silent, not stale yet
            // raw2 handshakes to its final step: host accepts
            // and challenges on one poll; raw2's proof lands
            // in the host's receive buffer, unprocessed.
            raw2.sock = OnlineConnect("127.0.0.1",
                                      uint16_t(gOnline.port), 3000);
            raw2.sess = new OnlineSession(false, secret, zeroSid,
                                          TestRng, "Raw2");
            raw2.chan = new OnlineChannel{raw2.sock, raw2.sess, {}};
            raw2.sess->BeginJoin();
            raw2.PumpRaw(tNow);
            OnlinePoll(tNow);  // accept + challenge; old peer not stale yet
            raw2.PumpRaw(tNow);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            raw2.PumpRaw(tNow);  // proof flushed to the host
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            tick(3000);  // old peer now >10s silent: stale
            OnlinePoll(tNow);  // retire stale peer, then auth completes
            CheckTrue("waitstart-race: fresh joiner accepted on retirement poll",
                      gOnline.phase == OnlinePhase::PeerWaiting &&
                      gOnline.peerState == OnlinePeerState::Live &&
                      !raw2.Has(OnlineEventKind::Closed));
            drive(&raw2);
            CheckTrue("waitstart-race: new peer holds the slot",
                      gOnline.phase == OnlinePhase::PeerWaiting);
            OnlineHostStartGame();
            drive(&raw2);
            const OnlineEvent* st = raw2.Find(OnlineEventKind::StartReceived);
            CheckTrue("waitstart-race: new peer got START", st != nullptr);
            if (st) raw2.sess->SendStartAck(0, st->positionId);
            drive(&raw2);
            CheckTrue("waitstart-race: live with the replacement joiner",
                      gOnline.sessionLive &&
                      gOnline.peerState == OnlinePeerState::Live);
            raw.Drop(); raw2.Drop();
            OnlineShutdown();
        }

        // 1D fix: actual mutation boundaries after remote
        // retirement (Failed, board still locally owned).
        // StartGame lives in ui.cpp; its boundary is asserted
        // in ui_tests under the same retired state.
        auto mutationBoundariesBlocked = [&]() {
            size_t plies = moveLog.size();
            GameState before = state;
            // Legal black move (e7-e5) in the actual
            // post-departure position (e4 played): the
            // engine alone would accept it, so only the
            // Online firewall can be what blocks it.
            Move m; m.from = 12; m.to = 28; m.promo = 0;
            m.isEP = false; m.isCastleK = m.isCastleQ = false;
            DoMove(m, true, PAWN_SRC_PLAYER);
            Undo(); Restart();
            bool pgn = ParsePGN("1. d4 d5") == PgnLoadResult::Loaded;
            EnterReview();
            return OnlineSessionActive() && !OnlineActive() &&
                   gOnline.remoteRetired &&
                   moveLog.size() == plies && !pgn && !reviewing &&
                   state.wt == before.wt &&
                   memcmp(state.b, before.b, sizeof state.b) == 0;
        };

        // ================= Batch 1D: terminal / Leave / prefs ==
        // Preference round-trip (host) + Finished funnel +
        // firewall in Finished + PeerLeft retirement: prefs
        // restore only on the host's OWN Leave.
        {
            RawPeer raw; uint8_t secret[32];
            tcIndex = 2; aiEnabled = true; aiPlaysWhite = false;
            hostSetup(0, raw, secret);  // captures tc2/ai-on
            CheckTrue("1d-prefs: online setup overwrote prefs",
                      tcIndex == 0 && !aiEnabled && boardFromOnline);
            OnlineLocalMove(52, 36, 0);
            drive(&raw);
            drawOfferPending = true;
            gOnline.proposalPending = true;  // unresolved proposal
            CheckTrue("1d-term: local resign recorded",
                      OnlineLocalResign());
            CheckTrue("1d-term: Finished+Live, offer cleared, "
                      "proposal NOT cleared by terminal alone",
                      gOnline.phase == OnlinePhase::Finished &&
                      gOnline.peerState == OnlinePeerState::Live &&
                      gOnline.status == OnlineStatus::GameFinished &&
                      !drawOfferPending && gOnline.proposalPending);
            Restart(); Undo();
            bool pgnBlocked = ParsePGN("1. d4 d5") == PgnLoadResult::OnlineLocked;
            EnterReview();
            CheckTrue("1d-term: firewall holds in Finished",
                      moveLog.size() == 1 && OnlineActive() &&
                      pgnBlocked && !reviewing);
            int hostPort = gOnline.port;
            raw.sess->SendBye(OB_HOST_EXIT);  // joiner leaves
            drive(&raw);
            CheckTrue("1d-leave: joiner Leave -> Finished+Gone PeerLeft",
                      gOnline.phase == OnlinePhase::Finished &&
                      gOnline.peerState == OnlinePeerState::Gone &&
                      gOnline.status == OnlineStatus::PeerLeft &&
                      OnlineSessionActive());
            CheckTrue("1d-leave: prefs NOT restored by remote leave",
                      tcIndex == 0 && !aiEnabled);
            OnlineSock again = OnlineConnect("127.0.0.1",
                                             uint16_t(hostPort), 500);
            CheckTrue("1d-leave: old code cannot rejoin (no listener)",
                      again == OnlineInvalidSock());
            if (again != OnlineInvalidSock()) OnlineCloseSock(again);
            raw.Drop();
            OnlineShutdown();  // host's own Leave
            CheckTrue("1d-prefs: restored on own Leave, board still online",
                      tcIndex == 2 && aiEnabled && boardFromOnline &&
                      !OnlineSessionActive());
            tcIndex = 3; aiEnabled = false;
            OnlineShutdown();  // no snapshot held
            CheckTrue("1d-prefs: teardown without snapshot overwrites nothing",
                      tcIndex == 3 && !aiEnabled);
        }
        // Joiner Leave live game: host PeerLeft, Failed, no
        // resignation invented.
        {
            RawPeer raw; uint8_t secret[32];
            tcIndex = 1; aiEnabled = true; aiPlaysWhite = false;
            hostSetup(0, raw, secret);
            OnlineLocalMove(52, 36, 0);  // e4 on the owned board
            drive(&raw);
            raw.sess->SendBye(OB_HOST_EXIT);
            drive(&raw);
            CheckTrue("1d-leave: live joiner Leave -> Failed PeerLeft, no result",
                      gOnline.phase == OnlinePhase::Failed &&
                      gOnline.status == OnlineStatus::PeerLeft &&
                      !gameOver && OnlineSessionActive() &&
                      tcIndex == 0 && !aiEnabled);
            CheckTrue("1d-fix: mutation boundaries blocked after PeerLeft",
                      mutationBoundariesBlocked());
            raw.Drop();
            OnlineShutdown();
            CheckTrue("1d-prefs: host prefs restored at own Leave",
                      tcIndex == 1 && aiEnabled);
        }
        // Host leaves live game: joiner HostEnded, Failed, no
        // Reconnect, prefs held until joiner's own Leave.
        {
            RawHost rh;
            tcIndex = 2; aiEnabled = true; aiPlaysWhite = false;
            joinerSetup(rh, true);
            CheckTrue("1d-prefs: joiner setup overwrote prefs",
                      tcIndex == 0 && !aiEnabled && boardFromOnline);
            {
                std::vector<uint8_t> m1 = {52, 36, 0};
                uint8_t id[32], hist[32];
                computeId(m1, id, hist);
                rh.peer.sess->SetAuthoritativeState(1, id);
                rh.peer.sess->SendCommit(52, 36, 0, 1, id,
                                         599000, 600000);
                drive(&rh.peer);
            }
            rh.peer.sess->SendBye(OB_HOST_EXIT);
            drive(&rh.peer);
            CheckTrue("1d-leave: host Leave -> Failed HostEnded, no result",
                      gOnline.phase == OnlinePhase::Failed &&
                      gOnline.status == OnlineStatus::HostEnded &&
                      !gameOver && tcIndex == 0 && !aiEnabled);
            OnlineReconnect();
            CheckTrue("1d-leave: no Reconnect after HostEnded",
                      gOnline.phase == OnlinePhase::Failed &&
                      !gOnline.reconnecting);
            CheckTrue("1d-fix: mutation boundaries blocked after HostEnded",
                      mutationBoundariesBlocked());
            rh.CloseAll();
            OnlineShutdown();
            CheckTrue("1d-prefs: joiner prefs restored at own Leave",
                      tcIndex == 2 && aiEnabled && boardFromOnline);
        }
        // Cable drop in Finished stays reconnectable; terminal
        // SYNC re-carried; ack lands Finished+Live (host side).
        {
            RawPeer raw; uint8_t secret[32];
            hostSetup(0, raw, secret);
            OnlineLocalMove(52, 36, 0);
            drive(&raw);
            OnlineLocalResign();
            drive(&raw);
            raw.Drop(); tick(100); drive(nullptr);
            CheckTrue("1d-term: cable drop -> Finished+Gone PeerGone",
                      gOnline.phase == OnlinePhase::Finished &&
                      gOnline.peerState == OnlinePeerState::Gone &&
                      gOnline.status == OnlineStatus::PeerGone);
            rawRejoin(raw, secret, 1);
            const OnlineEvent* sy = raw.Find(OnlineEventKind::SyncReceived);
            CheckTrue("1d-term: terminal SYNC re-carried after drop",
                      sy && sy->syncTerminal == 3 &&
                      gOnline.phase == OnlinePhase::Finished);
            if (sy) {
                uint8_t id[32], hist[32];
                computeId(sy->syncMoves, id, hist);
                raw.sess->SendSyncAck(sy->ply, sy->positionId, hist);
            }
            drive(&raw);
            CheckTrue("1d-term: ack -> Finished+Live, never InGame",
                      gOnline.phase == OnlinePhase::Finished &&
                      gOnline.peerState == OnlinePeerState::Live &&
                      gOnline.status == OnlineStatus::GameFinished);
            // heartbeat stale in Finished+Live -> Finished+Gone
            tick(12000); drive(nullptr);
            CheckTrue("1d-term: stale peer in Finished -> Finished+Gone",
                      gOnline.phase == OnlinePhase::Finished &&
                      gOnline.peerState == OnlinePeerState::Gone);
            raw.Drop();
            OnlineShutdown();
        }
        // Reconnect after Finished (joiner): proposal survives
        // until terminal SYNC ack, then Finished+Live.
        {
            RawHost rh;
            joinerSetup(rh, true);
            gOnline.proposalPending = true;
            rh.peer.Drop(); tick(100); drive(nullptr);
            OnlineReconnect();
            rh.Accept();
            std::vector<uint8_t> m1 = {52, 36, 0};
            uint8_t id[32], hist[32];
            computeId(m1, id, hist);
            rh.peer.sess->SetAuthoritativeState(1, id);
            drive(&rh.peer);
            CheckTrue("1d-term: proposal kept through reconnect auth",
                      gOnline.proposalPending);
            rh.peer.sess->SetExpectedSyncAck(1, id, hist);
            rh.peer.sess->SendSync(m1, 599000, 600000, false, 0, 3, 1, id);
            drive(&rh.peer);
            CheckTrue("1d-term: terminal SYNC -> Finished+Live, proposal resolved",
                      gOnline.phase == OnlinePhase::Finished &&
                      gOnline.peerState == OnlinePeerState::Live &&
                      gOnline.status == OnlineStatus::GameFinished &&
                      !gOnline.proposalPending && gameOver &&
                      rh.peer.Has(OnlineEventKind::SyncAcked));
            rh.CloseAll();
            OnlineShutdown();
        }
        // Failed Begin restoration (both roles) + cross-role.
        {
            OnlineShutdown(); Restart();
            tcIndex = 2; aiEnabled = true; aiPlaysWhite = false;
            uint16_t bp = 0;
            OnlineSock occ = OnlineListen(0, &bp);
            CheckTrue("1d-prefs: host bind failure returns false",
                      occ != OnlineInvalidSock() &&
                      !OnlineHostBegin(0, 1, bp, false, ""));
            CheckTrue("1d-prefs: failed HostBegin restored prefs",
                      tcIndex == 2 && aiEnabled && !OnlineSessionActive());
            OnlineCloseSock(occ);
            std::string dead = "127.0.0.1:" + std::to_string(bp) +
                               "#" + b64enc((const uint8_t*)"01234567890123456789012345678901", 32);
            // Migrated (T-JOIN-16): Begin returns true at
            // attempt start; the dead port lands TcpRefused
            // after retries and prefs restore at the landing.
            CheckTrue("T-JOIN-16 1d-prefs: join attempt starts",
                      OnlineJoinBegin(dead, "Youssef") &&
                      gOnline.phase == OnlinePhase::Connecting);
            // Synthetic time at real-time rate (see T-JOIN-16
            // stranger above): Windows needs ~2 s real per
            // refused attempt; tick(1000) per 2 ms real
            // expired every attempt deadline first.
            for (int i = 0; i < 1600 &&
                 gOnline.phase != OnlinePhase::Failed; i++) {
                tick(25);
                OnlinePoll(tNow);
                std::this_thread::sleep_for(std::chrono::milliseconds(25));
            }
            CheckTrue("1d-prefs: failed join restored prefs, Failed/TcpRefused shown",
                      tcIndex == 2 && aiEnabled &&
                      gOnline.phase == OnlinePhase::Failed &&
                      gOnline.status == OnlineStatus::TcpRefused);
            tcIndex = 3; aiEnabled = false;
            OnlineShutdown();
            CheckTrue("1d-prefs: Failed Leave overwrites nothing",
                      tcIndex == 3 && !aiEnabled);
            // cross-role: Host -> restore -> Join -> restore
            tcIndex = 2; aiEnabled = true;
            RawPeer raw; uint8_t secret[32];
            hostSetup(0, raw, secret);
            raw.Drop(); OnlineShutdown();
            CheckTrue("1d-prefs: cross-role host leg restored",
                      tcIndex == 2 && aiEnabled);
            RawHost rh;
            joinerSetup(rh, true);
            rh.CloseAll(); OnlineShutdown();
            CheckTrue("1d-prefs: cross-role join leg restored originals",
                      tcIndex == 2 && aiEnabled);
        }
        // Peer resign + agreed draw clear a standing offer and
        // enter Finished (funnel completeness).
        {
            RawHost rh;
            joinerSetup(rh, true);
            drawOfferPending = true;
            rh.peer.sess->SendResign();
            drive(&rh.peer);
            CheckTrue("1d-term: peer resign -> Finished, offer cleared",
                      gOnline.phase == OnlinePhase::Finished &&
                      !drawOfferPending && gameResult == "0-1");
            rh.CloseAll(); OnlineShutdown();
        }
        {
            RawPeer raw; uint8_t secret[32];
            hostSetup(0, raw, secret);
            OfferDraw();  // real offer on the wire
            drive(&raw);
            raw.sess->SendDrawAccept();
            drive(&raw);
            CheckTrue("1d-term: agreed draw -> Finished, offer cleared",
                      gOnline.phase == OnlinePhase::Finished &&
                      !drawOfferPending && gameResult == "1/2-1/2");
            raw.Drop(); OnlineShutdown();
        }


        // ---------- protocol-level 1C ----------
        {
            uint8_t secret[32];
            for (int i = 0; i < 32; i++) secret[i] = uint8_t(0xA0 + i);
            // D3 ordering over real channels: SYNC_ACK and an
            // immediate MOVE_PROPOSE share one ordered FIFO;
            // the host must process ACK before proposal.
            uint16_t port = 0;
            OnlineSock listener = OnlineListen(0, &port);
            OnlineSock cs = OnlineConnect("127.0.0.1", port, 3000);
            OnlineSock hs = OnlineAccept(listener, 3000);
            uint8_t sid[16];
            for (int i = 0; i < 16; i++) sid[i] = uint8_t(secret[i] ^ 0x5A);
            OnlineSession hostS(true, secret, sid, TestRng, "Host");
            OnlineSession joinS(false, secret, sid, TestRng, "Raw");
            OnlineChannel hChan{hs, &hostS, {}}, jChan{cs, &joinS, {}};
            std::vector<uint8_t> m1 = {52, 36, 0};
            uint8_t id1[32], h1[32];
            computeId(m1, id1, h1);
            hostS.SetAuthoritativeState(1, id1);
            joinS.SetLastKnownPly(1);
            hostS.BeginHost();
            joinS.BeginJoin();
            uint64_t now = tNow;
            for (int i = 0; i < 60; i++) {
                hChan.Pump(now, 0); jChan.Pump(now, 0);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            hostS.DrainEvents(); joinS.DrainEvents();
            hostS.SetExpectedSyncAck(1, id1, h1);
            hostS.SendSync(m1, 599000, 600000, false, 0, 0, 1, id1);
            for (int i = 0; i < 60; i++) {
                hChan.Pump(now, 0); jChan.Pump(now, 0);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            joinS.DrainEvents();
            CheckTrue("1c-d3: ACK queued", joinS.SendSyncAck(1, id1, h1));
            joinS.SendPropose(12, 28, 0, 1, id1);  // immediately after
            for (int i = 0; i < 60; i++) {
                jChan.Pump(now, 0); hChan.Pump(now, 0);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            auto hev = hostS.DrainEvents();
            int ackAt = -1, propAt = -1;
            for (int i = 0; i < (int)hev.size(); i++) {
                if (hev[i].kind == OnlineEventKind::SyncAcked) ackAt = i;
                if (hev[i].kind == OnlineEventKind::ProposeReceived) propAt = i;
            }
            CheckTrue("1c-d3: host processes ACK before proposal (real FIFO)",
                      ackAt >= 0 && propAt > ackAt);
            OnlineCloseSock(cs); OnlineCloseSock(hs);
            OnlineCloseSock(listener);
        }
        {
            // Heartbeat: only a valid PONG stamps liveness.
            uint8_t secret[32];
            for (int i = 0; i < 32; i++) secret[i] = uint8_t(0xA0 + i);
            Pair p(secret, "Youssef");
            p.Handshake();
            uint8_t id0[32], h0[32];
            std::vector<uint8_t> none;
            computeId(none, id0, h0);
            p.host.SetAuthoritativeState(0, id0);
            p.host.SendStart(true, 1, id0, 600000, 600000);
            Pump(p.host, p.joiner, p.now);
            p.joiner.DrainEvents();
            p.joiner.SendStartAck(0, id0);
            Pump(p.host, p.joiner, p.now);
            p.host.DrainEvents(); p.joiner.DrainEvents();
            // arbitrary inbound (draw offer) is not PONG evidence
            p.joiner.SendDrawOffer();
            std::vector<uint8_t> bytes = p.joiner.TakeOutbox();
            p.host.Feed(bytes, 50000);
            CheckTrue("1c-hb: arbitrary inbound does not stamp PONG",
                      p.host.LastPongMs() == 0 &&
                      p.host.LastInboundMs() == 50000);
            p.host.DrainEvents();
            p.host.SendPing(77);
            bytes = p.host.TakeOutbox();
            p.joiner.Feed(bytes, 51000);
            bytes = p.joiner.TakeOutbox();
            p.host.Feed(bytes, 51500);
            CheckTrue("1c-hb: valid PONG stamps liveness",
                      p.host.LastPongMs() == 51500);
            CheckTrue("1c-hb: PongReceived event raised",
                      HasKind(p.host.DrainEvents(),
                              OnlineEventKind::PongReceived));
            // reserved terminal code 5 is a violation
            Pair q(secret, "Youssef");
            q.joiner.SetLastKnownPly(1);
            q.host.BeginHost(); q.joiner.BeginJoin();
            Pump(q.host, q.joiner, q.now);
            q.host.DrainEvents(); q.joiner.DrainEvents();
            std::vector<uint8_t> m1 = {52, 36, 0};
            uint8_t id1[32], h1[32];
            computeId(m1, id1, h1);
            q.host.SetExpectedSyncAck(1, id1, h1);
            q.host.SendSync(m1, 599000, 600000, false, 0, 5, 1, id1);
            Pump(q.host, q.joiner, q.now);
            auto jev = q.joiner.DrainEvents();
            CheckTrue("1c-term: reserved code5 rejected at protocol",
                      HasKind(jev, OnlineEventKind::Violation) &&
                      !HasKind(jev, OnlineEventKind::SyncReceived));
        }
        {
            // Draw-seed protocol gates: seeded role validates
            // accept/decline from the correct side only.
            uint8_t secret[32];
            for (int i = 0; i < 32; i++) secret[i] = uint8_t(0xA0 + i);
            auto livePair = [&](Pair& p) {
                p.Handshake();
                uint8_t id0[32], h0[32];
                std::vector<uint8_t> none;
                computeId(none, id0, h0);
                p.host.SetAuthoritativeState(0, id0);
                p.host.SendStart(true, 1, id0, 600000, 600000);
                Pump(p.host, p.joiner, p.now);
                p.joiner.DrainEvents();
                p.joiner.SendStartAck(0, id0);
                Pump(p.host, p.joiner, p.now);
                p.host.DrainEvents(); p.joiner.DrainEvents();
            };
            { Pair p(secret, "Youssef"); livePair(p);
              p.host.SeedDrawOffer(2);  // joiner offered
              CheckTrue("1c-draw: seeded host accept sends",
                        p.host.SendDrawAccept()); }
            { Pair p(secret, "Youssef"); livePair(p);
              p.host.SeedDrawOffer(2);
              CheckTrue("1c-draw: seeded host decline sends",
                        p.host.SendDrawDecline()); }
            { Pair p(secret, "Youssef"); livePair(p);
              p.host.SeedDrawOffer(1);  // host's own offer
              CheckTrue("1c-draw: host cannot accept own seeded offer",
                        !p.host.SendDrawAccept()); }
            { Pair p(secret, "Youssef"); livePair(p);
              CheckTrue("1c-draw: unseeded host accept refused",
                        !p.host.SendDrawAccept()); }
        }

        // ================= join diagnostics (brief rev6) =================
        // 94 named tests: T-TCP/T-RET/T-JOIN/T-HOST/T-LOC/
        // T-PROV here, T-UI in ui_tests, T-HW on hardware.
        // Fixtures: script seam S1, fake-host raw sockets,
        // real manager host/joiner on loopback, synthetic Poll
        // time (tick/drive above). One manager per process:
        // where a fixture needs both managers at once, the
        // wire/host side is proven here and the joiner landing
        // by its paired fixture (named in each check).
        {
            using CR = OnlineConnectResult;
            using HC = OnlineHostAttemptClass;
            static int jdPort = 44000 + int(getpid() % 8000);
            uint8_t jdSec[32];
            for (int i = 0; i < 32; i++) jdSec[i] = uint8_t(0x30 + i);
            auto jdCode = [&](int port) {
                return "127.0.0.1:" + std::to_string(port) + "#" +
                       b64enc(jdSec, 32);
            };
            auto frameOf = [](const std::vector<uint8_t>& payload) {
                std::vector<uint8_t> f;
                RawPut32(f, uint32_t(payload.size()));
                f.insert(f.end(), payload.begin(), payload.end());
                return f;
            };
            auto byeFrame = [&](uint8_t reason) {
                return frameOf(std::vector<uint8_t>{OM_BYE, reason});
            };
            auto helloFrame = [&](uint8_t stage, size_t extra, uint8_t fill) {
                std::vector<uint8_t> pl{OM_HELLO, stage};
                for (size_t i = 0; i < extra; i++) pl.push_back(fill);
                return frameOf(pl);
            };
            auto challengeBytes = [&](const uint8_t* sec) {
                uint8_t sid[16];
                for (int i = 0; i < 16; i++) sid[i] = uint8_t(sec[i] ^ 0x5A);
                OnlineSession host(true, sec, sid, TestRng, "Host");
                host.BeginHost();
                return host.TakeOutbox();
            };
            static auto setNonBlock = [](OnlineSock s) {
#ifndef _WIN32
                int fl = fcntl(s, F_GETFL, 0);
                fcntl(s, F_SETFL, fl | O_NONBLOCK);
#else
                u_long mode = 1; ioctlsocket(s, FIONBIO, &mode);
#endif
            };
            struct FakeHost {
                OnlineSock listener = OnlineInvalidSock();
                OnlineSock sock = OnlineInvalidSock();
                uint16_t port = 0;
                std::vector<uint8_t> got;
                bool Listen(int p) {
                    listener = OnlineListen(uint16_t(p), &port);
                    return listener != OnlineInvalidSock();
                }
                void Accept() {
                    sock = OnlineAccept(listener, 3000);
                    if (sock != OnlineInvalidSock()) setNonBlock(sock);
                }
                void Send(const std::vector<uint8_t>& b) {
                    if (sock != OnlineInvalidSock() && !b.empty())
                        send(sock, (const char*)b.data(), int(b.size()), 0);
                }
                // Drain whatever arrived; returns total buffered.
                size_t Recv() {
                    if (sock == OnlineInvalidSock()) return got.size();
                    uint8_t buf[8192];
                    for (;;) {
                        int n = recv(sock, (char*)buf, sizeof buf, 0);
                        if (n <= 0) break;
                        got.insert(got.end(), buf, buf + n);
                    }
                    return got.size();
                }
                bool PeerClosed() {
                    if (sock == OnlineInvalidSock()) return true;
                    uint8_t b;
                    int n = recv(sock, (char*)&b, 1, MSG_PEEK);
                    return n == 0;
                }
                void CloseSock() {
                    if (sock != OnlineInvalidSock()) OnlineCloseSock(sock);
                    sock = OnlineInvalidSock();
                }
                void CloseAll() {
                    CloseSock();
                    if (listener != OnlineInvalidSock())
                        OnlineCloseSock(listener);
                    listener = OnlineInvalidSock();
                }
            };
            auto jdPoll = [&]() {
                OnlinePoll(tNow);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            };
            auto jdDrive = [&](int rounds = 30) {
                for (int i = 0; i < rounds; i++) {
                    jdPoll();
                    std::this_thread::sleep_for(
                        std::chrono::milliseconds(1));
                }
            };
            // Joiner manager against a fake host; one Poll at
            // frame cadence promotes the TCP attempt.
            auto joinFake = [&](FakeHost& fh) {
                OnlineShutdown(); Restart(); tick(1000);
                fh.Listen(jdPort++);
                bool ok = OnlineJoinBegin(jdCode(fh.port), "Youssef");
                fh.Accept();
                jdPoll();  // promote
                return ok;
            };
            // Drive until the fake host holds a complete proof
            // frame (length prefix + payload).
            auto waitProof = [&](FakeHost& fh) {
                for (int i = 0; i < 60; i++) {
                    jdPoll();
                    fh.Recv();
                    if (fh.got.size() >= 4) {
                        uint32_t len = (uint32_t(fh.got[0]) << 24) |
                                       (uint32_t(fh.got[1]) << 16) |
                                       (uint32_t(fh.got[2]) << 8) |
                                       uint32_t(fh.got[3]);
                        if (fh.got.size() >= 4 + len) return true;
                    }
                }
                return false;
            };
            auto hostBeginJD = [&](uint8_t secret[32]) {
                OnlineShutdown(); Restart(); tick(1000);
                bool ok = OnlineHostBegin(0, 1, jdPort++, false, "");
                if (ok) b64dec(gOnline.connectCode.substr(
                                   gOnline.connectCode.rfind('#') + 1),
                               secret);
                return ok;
            };
            auto rawConnect = [&](RawPeer& raw, const uint8_t* sec,
                                  const char* name = "Raw") {
                raw.sock = OnlineConnect("127.0.0.1",
                                         uint16_t(gOnline.port), 3000);
                uint8_t zeroSid[16] = {};
                raw.sess = new OnlineSession(false, sec, zeroSid,
                                             TestRng, name);
                raw.chan = new OnlineChannel{raw.sock, raw.sess, {}};
                raw.sess->BeginJoin();
            };
            auto driveBoth = [&](RawPeer* a, RawPeer* b, int rounds = 60) {
                for (int i = 0; i < rounds; i++) {
                    OnlinePoll(tNow);
                    if (a) a->PumpRaw(tNow);
                    if (b) b->PumpRaw(tNow);
                    std::this_thread::sleep_for(
                        std::chrono::milliseconds(1));
                }
                OnlinePoll(tNow);
                if (a) a->PumpRaw(tNow);
                if (b) b->PumpRaw(tNow);
            };

            // ---------- T-TCP: classifier ----------
            {
                // POSIX arm only off Windows: there the mapper's
                // POSIX table is compiled out (MinGW's ECONN*
                // values, 107/108, are not Winsock codes) and
                // windowsCodes=false maps everything to
                // LocalError by design (bug hunt, 25 Dec 2026).
                CheckTrue("T-TCP-1 pure mapper POSIX+Windows+unmapped",
#ifndef _WIN32
                    OnlineClassifyConnectError(ECONNREFUSED, false) == CR::Refused &&
                    OnlineClassifyConnectError(ECONNRESET, false) == CR::Reset &&
                    OnlineClassifyConnectError(ETIMEDOUT, false) == CR::Timeout &&
                    OnlineClassifyConnectError(EHOSTUNREACH, false) == CR::Unreachable &&
                    OnlineClassifyConnectError(ENETUNREACH, false) == CR::Unreachable &&
#else
                    OnlineClassifyConnectError(ECONNREFUSED, false) == CR::LocalError &&
#endif
                    OnlineClassifyConnectError(10061, true) == CR::Refused &&
                    OnlineClassifyConnectError(10054, true) == CR::Reset &&
                    OnlineClassifyConnectError(10060, true) == CR::Timeout &&
                    OnlineClassifyConnectError(10065, true) == CR::Unreachable &&
                    OnlineClassifyConnectError(10051, true) == CR::Unreachable &&
                    OnlineClassifyConnectError(12345, false) == CR::LocalError &&
                    OnlineClassifyConnectError(12345, true) == CR::LocalError);
                // T-TCP-1b/2c/3/7 wrapper + loopback
                uint16_t lp = 0;
                OnlineSock listener = OnlineListen(0, &lp);
                CR r = CR::LocalError;
                OnlineSock cs = OnlineConnectStart("127.0.0.1", lp, &r);
                bool pendingOrConnected =
                    r == CR::Pending || r == CR::Connected;
                OnlineSock hs = OnlineAccept(listener, 3000);
                CR pr = r;
                for (int i = 0; i < 100 && pr == CR::Pending; i++) {
                    pr = OnlineConnectPollOnce(cs);
                    std::this_thread::sleep_for(
                        std::chrono::milliseconds(1));
                }
                CheckTrue("T-TCP-1d pending then Connected; T-TCP-3 socket usable",
                    pendingOrConnected && pr == CR::Connected &&
                    send(cs, "x", 1, 0) == 1);
                char ch = 0;
                CheckTrue("T-TCP-3 bytes flow",
                          recv(hs, &ch, 1, 0) == 1 && ch == 'x');
                OnlineTestConnectFault(
                    OnlineTestConnectFaultMode::SelectFail);
                CheckTrue("T-TCP-1b select failure -> LocalError",
                          OnlineConnectPollOnce(cs) == CR::LocalError);
                OnlineTestConnectFault(
                    OnlineTestConnectFaultMode::GetsockoptFail);
                CheckTrue("T-TCP-1b getsockopt failure -> LocalError",
                          OnlineConnectPollOnce(cs) == CR::LocalError);
                OnlineTestConnectFault(
                    OnlineTestConnectFaultMode::SelectEintrOnce);
                CheckTrue("T-TCP-1b select EINTR -> Pending, next poll completes",
                    OnlineConnectPollOnce(cs) == CR::Pending &&
                    OnlineConnectPollOnce(cs) == CR::Connected);
                // Inject the platform's own SO_ERROR values:
                // Winsock reports 10054/10061, never MinGW's
                // ECONNRESET/ECONNREFUSED (108/107).
#ifdef _WIN32
                const int kSoReset = 10054, kSoRefused = 10061;
#else
                const int kSoReset = ECONNRESET, kSoRefused = ECONNREFUSED;
#endif
                OnlineTestConnectFault(
                    OnlineTestConnectFaultMode::SoErrorValue, kSoReset);
                CheckTrue("T-TCP-2c SO_ERROR ECONNRESET -> Reset (wrapper)",
                          OnlineConnectPollOnce(cs) == CR::Reset);
                OnlineTestConnectFault(
                    OnlineTestConnectFaultMode::SoErrorValue, kSoRefused);
                CheckTrue("T-TCP-2c SO_ERROR ECONNREFUSED -> Refused",
                          OnlineConnectPollOnce(cs) == CR::Refused);
                OnlineTestConnectFault(
                    OnlineTestConnectFaultMode::SoErrorValue, 10054);
                // Windows numeric through the wrapper mapper path:
                // Reset on Windows, unmapped POSIX on Linux (the
                // pure-mapper arm, T-TCP-1, covers both tables);
                // either way the seam is consumed exactly once.
                CR wr = OnlineConnectPollOnce(cs);
                CheckTrue("T-TCP-2c scripted SO_ERROR consumed once",
#ifdef _WIN32
                          wr == CR::Reset &&
#else
                          wr == CR::LocalError &&
#endif
                          OnlineConnectPollOnce(cs) == CR::Connected);
                OnlineCloseSock(cs); OnlineCloseSock(hs);
                // T-TCP-7 blocking wrapper contract
                OnlineSock bs = OnlineConnect("127.0.0.1", lp, 3000);
                OnlineSock bh = OnlineAccept(listener, 3000);
                CheckTrue("T-TCP-7 OnlineConnect blocking contract preserved",
                          bs != OnlineInvalidSock() &&
                          bh != OnlineInvalidSock());
                OnlineCloseSock(bs); OnlineCloseSock(bh);
                OnlineCloseSock(listener);
                // T-TCP-2 closed port refused promptly
                uint16_t cp = 0;
                OnlineSock tmp = OnlineListen(0, &cp);
                OnlineCloseSock(tmp);
                r = CR::LocalError;
                OnlineSock rs = OnlineConnectStart("127.0.0.1", cp, &r);
                // "Promptly" is platform-real: refused loopback
                // reports in ~ms on Linux but ~2 s on Windows
                // (measured 2.03 s, bug hunt 25 Dec 2026), so
                // the bound is 5 s of 1 ms polls, not 100 ms.
                int polls = 0;
                while (r == CR::Pending && polls < 5000) {
                    r = OnlineConnectPollOnce(rs);
                    polls++;
                    std::this_thread::sleep_for(
                        std::chrono::milliseconds(1));
                }
                CheckTrue("T-TCP-2 closed port -> Refused promptly",
                          r == CR::Refused && polls < 5000);
                if (rs != OnlineInvalidSock()) OnlineCloseSock(rs);
                CheckTrue("T-TCP-7 OnlineConnect closed port invalid",
                    OnlineConnect("127.0.0.1", cp, 3000) ==
                        OnlineInvalidSock());
                // T-TCP-1c initial-connect EINTR
                uint16_t lp2 = 0;
                OnlineSock lis2 = OnlineListen(0, &lp2);
                OnlineTestConnectFault(
                    OnlineTestConnectFaultMode::ConnectEintrOnce);
                r = CR::Pending;
                OnlineSock es = OnlineConnectStart("127.0.0.1", lp2, &r);
                CheckTrue("T-TCP-1c connect EINTR -> invalid LocalError, socket closed",
                    es == OnlineInvalidSock() && r == CR::LocalError &&
                    OnlineTestConnectStartClosedCount() == 1 &&
                    OnlineTestConnectCallCount() == 1);
                OnlineTestConnectFault(
                    OnlineTestConnectFaultMode::SoErrorValue, 0);
                CheckTrue("T-TCP-1c bait SO_ERROR==0 never polled, no false Connected",
                          r == CR::LocalError);
                OnlineTestConnectFault(OnlineTestConnectFaultMode::NoFault);
                // manager lands TcpLocalError after one attempt
                OnlineShutdown(); Restart(); tick(1000);
                OnlineTestConnectFault(
                    OnlineTestConnectFaultMode::ConnectEintrOnce);
                OnlineJoinBegin(jdCode(lp2), "Youssef");
                jdDrive(5);
                CheckTrue("T-TCP-1c machine lands TcpLocalError, one attempt",
                    gOnline.phase == OnlinePhase::Failed &&
                    gOnline.status == OnlineStatus::TcpLocalError &&
                    !OnlineTestConnectMachineActive());
                OnlineShutdown();
                // T-TCP-1e checked nonblocking setup
                OnlineTestConnectFault(
                    OnlineTestConnectFaultMode::SetNonBlockingFail);
                r = CR::Pending;
                OnlineSock ns = OnlineConnectStart("127.0.0.1", lp2, &r);
                CheckTrue("T-TCP-1e SetNonBlocking fail -> LocalError, connect never attempted",
                    ns == OnlineInvalidSock() && r == CR::LocalError &&
                    OnlineTestConnectCallCount() == 0 &&
                    OnlineTestConnectStartClosedCount() == 1);
                OnlineShutdown(); Restart(); tick(1000);
                OnlineTestConnectFault(
                    OnlineTestConnectFaultMode::SetNonBlockingFail);
                OnlineJoinBegin(jdCode(lp2), "Youssef");
                jdDrive(5);
                CheckTrue("T-TCP-1e machine lands TcpLocalError",
                    gOnline.status == OnlineStatus::TcpLocalError &&
                    gOnline.phase == OnlinePhase::Failed);
                OnlineShutdown();
                OnlineCloseSock(lis2);
            }
            // T-TCP-5 scripted never-completes -> deadline Timeout
            {
                OnlineShutdown(); Restart(); tick(1000);
                OnlineTestSetConnectScript({{CR::Pending, 0},
                                            {CR::Refused, 0},
                                            {CR::Refused, 0}});
                jdPoll();  // sync manager clock to tNow
                OnlineJoinBegin(jdCode(jdPort++), "Youssef");
                jdPoll();
                tick(2999); jdPoll();
                bool beforeDeadline =
                    gOnline.phase == OnlinePhase::Connecting &&
                    gOnline.connectAttempt == 1;
                tick(1); jdPoll();  // deadline: Timeout -> gap
                bool inGap = gOnline.phase == OnlinePhase::Connecting &&
                             gOnline.connectAttempt == 1 &&
                             OnlineTestConnectMachineActive();
                tick(999); jdPoll();
                bool gapHeld = gOnline.connectAttempt == 1;
                tick(1); jdPoll();  // attempt 2 starts + completes
                CheckTrue("T-TCP-5 timeout exactly at attempt deadline, socket closed, gap then retry",
                    beforeDeadline && inGap && gapHeld &&
                    gOnline.connectAttempt == 2);
                OnlineShutdown();
                OnlineTestClearConnectScript();
            }
            // T-TCP-6 LocalError terminal after one attempt
            {
                OnlineShutdown(); Restart(); tick(1000);
                OnlineTestSetConnectScript({{CR::LocalError, 0},
                                            {CR::Connected, 0}});
                OnlineJoinBegin(jdCode(jdPort++), "Youssef");
                jdDrive(5);
                CheckTrue("T-TCP-6 LocalError lands TcpLocalError after one attempt",
                    gOnline.phase == OnlinePhase::Failed &&
                    gOnline.status == OnlineStatus::TcpLocalError &&
                    OnlineTestConnectScriptStarts() == 1);
                OnlineShutdown();
                OnlineTestClearConnectScript();
            }
            // T-TCP-2b scripted Reset landing (RST timing is
            // nondeterministic on loopback; brief allows S1)
            {
                OnlineShutdown(); Restart(); tick(1000);
                OnlineTestSetConnectScript({{CR::Reset, 0},
                                            {CR::Reset, 0},
                                            {CR::Reset, 0}});
                OnlineJoinBegin(jdCode(jdPort++), "Youssef");
                for (int i = 0; i < 10 &&
                     gOnline.phase != OnlinePhase::Failed; i++) {
                    jdPoll(); tick(1000);
                }
                CheckTrue("T-TCP-2b Reset retries land TcpReset, never TcpRefused",
                    gOnline.status == OnlineStatus::TcpReset &&
                    gOnline.phase == OnlinePhase::Failed);
                OnlineShutdown();
                OnlineTestClearConnectScript();
            }

            // ---------- T-RET: retry lifecycle ----------
            {
                // T-RET-1 Timeout, Timeout, Connected (real host)
                RawHost rh;
                OnlineShutdown(); Restart(); tick(1000);
                rh.Listen(jdPort++, jdSec);
                OnlineTestSetConnectScript({{CR::Timeout, 0},
                                            {CR::Timeout, 0},
                                            {CR::Connected, 0}});
                CheckTrue("T-RET-1 join begins",
                          OnlineJoinBegin(jdCode(rh.port), "Youssef"));
                jdPoll();  // attempt 1 timeout -> gap
                bool a1 = gOnline.connectAttempt == 1;
                tick(1000); jdPoll();  // attempt 2 -> gap
                bool a2 = gOnline.connectAttempt == 2;
                tick(1000); jdPoll();  // attempt 3 connected
                rh.Accept();
                driveBoth(&rh.peer, nullptr);
                CheckTrue("T-RET-1 attempts 1-2-3, session on 3rd, handshake proceeds",
                    a1 && a2 && OnlineTestConnectScriptStarts() == 3 &&
                    gOnline.phase == OnlinePhase::WaitingStart);
                rh.CloseAll(); OnlineShutdown();
                OnlineTestClearConnectScript();
            }
            {
                // T-RET-2 Refused x3, prefs restored at landing
                OnlineShutdown(); Restart(); tick(1000);
                tcIndex = 2; aiEnabled = true;
                OnlineTestSetConnectScript({{CR::Refused, 0},
                                            {CR::Refused, 0},
                                            {CR::Refused, 0}});
                OnlineJoinBegin(jdCode(jdPort++), "Youssef");
                for (int i = 0; i < 12 &&
                     gOnline.phase != OnlinePhase::Failed; i++) {
                    jdPoll(); tick(1000);
                }
                CheckTrue("T-RET-2 all-refused lands TcpRefused, prefs restored",
                    gOnline.phase == OnlinePhase::Failed &&
                    gOnline.status == OnlineStatus::TcpRefused &&
                    tcIndex == 2 && aiEnabled);
                OnlineShutdown();
                OnlineTestClearConnectScript();
                // T-RET-3 final attempt's class
                OnlineShutdown(); Restart(); tick(1000);
                OnlineTestSetConnectScript({{CR::Refused, 0},
                                            {CR::Timeout, 0},
                                            {CR::Unreachable, 0}});
                OnlineJoinBegin(jdCode(jdPort++), "Youssef");
                for (int i = 0; i < 12 &&
                     gOnline.phase != OnlinePhase::Failed; i++) {
                    jdPoll(); tick(1000);
                }
                CheckTrue("T-RET-3 landing is final attempt class TcpUnreachable",
                    gOnline.status == OnlineStatus::TcpUnreachable);
                OnlineShutdown();
                OnlineTestClearConnectScript();
            }
            {
                // T-RET-4 cancel mid-attempt; T-RET-7 double
                // Begin; X4 double activation
                OnlineShutdown(); Restart(); tick(1000);
                OnlineTestSetConnectScript({{CR::Pending, 0}});
                OnlineJoinBegin(jdCode(jdPort++), "Youssef");
                jdPoll();
                bool secondRefused =
                    !OnlineJoinBegin(jdCode(jdPort), "Youssef") &&
                    gOnline.connectAttempt == 1 &&
                    gOnline.phase == OnlinePhase::Connecting;
                OnlineJoinCancel();
                tick(20000); jdDrive(5);
                CheckTrue("T-RET-4/X4 cancel mid-attempt: Idle, no session, no landing, no resurrection",
                    gOnline.role == OnlineRole::Off &&
                    gOnline.phase == OnlinePhase::Idle &&
                    !OnlineTestConnectMachineActive());
                CheckTrue("T-RET-7/X4 double JoinBegin refused, state unchanged",
                          secondRefused);
                OnlineShutdown();
                OnlineTestClearConnectScript();
                // T-RET-5 cancel in gap
                OnlineShutdown(); Restart(); tick(1000);
                OnlineTestSetConnectScript({{CR::Refused, 0},
                                            {CR::Connected, 0}});
                OnlineJoinBegin(jdCode(jdPort++), "Youssef");
                jdPoll();  // refused -> gap
                OnlineJoinCancel();
                tick(5000); jdDrive(5);
                CheckTrue("T-RET-5 cancel in gap: no second attempt",
                    OnlineTestConnectScriptStarts() == 1 &&
                    gOnline.role == OnlineRole::Off);
                OnlineShutdown();
                OnlineTestClearConnectScript();
                // T-RET-8 cancel at the completing Poll
                OnlineShutdown(); Restart(); tick(1000);
                OnlineTestSetConnectScript({{CR::Connected, 1000}});
                OnlineJoinBegin(jdCode(jdPort++), "Youssef");
                tick(1000);
                OnlineJoinCancel();  // cancel processed first
                jdDrive(5);
                CheckTrue("T-RET-8 cancel before completing Poll: no session",
                    gOnline.role == OnlineRole::Off &&
                    gOnline.phase == OnlinePhase::Idle);
                OnlineShutdown();
                OnlineTestClearConnectScript();
            }
            {
                // T-RET-6 Connected then proof refusal: no retry
                FakeHost fh;
                OnlineShutdown(); Restart(); tick(1000);
                fh.Listen(jdPort++);
                OnlineTestSetConnectScript({{CR::Connected, 0}});
                OnlineJoinBegin(jdCode(fh.port), "Youssef");
                jdPoll();  // scripted Connected materialises
                fh.Accept();
                fh.Send(challengeBytes(jdSec));
                bool proof = waitProof(fh);
                fh.Send(byeFrame(OB_AUTH));
                jdDrive(10);
                CheckTrue("T-RET-6 proof refusal lands ProofRefused, connect starts == 1",
                    proof && gOnline.status == OnlineStatus::ProofRefused &&
                    OnlineTestConnectScriptStarts() == 1);
                fh.CloseAll(); OnlineShutdown();
                OnlineTestClearConnectScript();
            }
            // Reconnect fixtures (T-RET-9/10, X5): join to a
            // started game, drop, reconnect through the machine.
            auto jdJoinGame = [&](RawHost& rh) {
                OnlineShutdown(); Restart(); tick(1000);
                rh.Listen(jdPort++, jdSec);
                OnlineJoinBegin(jdCode(rh.port), "Youssef");
                rh.Accept();
                driveBoth(&rh.peer, nullptr);
                uint8_t id0[32], h0[32];
                std::vector<uint8_t> none;
                computeId(none, id0, h0);
                rh.peer.sess->SetAuthoritativeState(0, id0);
                rh.peer.sess->SendStart(true, 1, id0, 600000, 600000);
                driveBoth(&rh.peer, nullptr);
                return gOnline.phase == OnlinePhase::InGame;
            };
            {
                RawHost rh;
                bool inGame = jdJoinGame(rh);
                rh.peer.Drop(); tick(100); jdDrive(10);
                bool gone = gOnline.phase == OnlinePhase::PeerGone;
                OnlineTestSetConnectScript({{CR::Timeout, 0},
                                            {CR::Connected, 0}});
                OnlineReconnect();
                bool guard = gOnline.reconnecting;
                OnlineReconnect();  // X5: during TCP retries
                jdPoll();           // timeout -> gap
                tick(1000); jdPoll();  // connected
                rh.Accept();
                uint8_t id0[32], h0[32];
                std::vector<uint8_t> none;
                computeId(none, id0, h0);
                rh.peer.sess->SetAuthoritativeState(0, id0);
                driveBoth(&rh.peer, nullptr);
                bool syncing = gOnline.status == OnlineStatus::Syncing;
                rh.peer.sess->SetExpectedSyncAck(0, id0, h0);
                rh.peer.sess->SendSync(none, 600000, 600000, true,
                                       0, 0, 0, id0);
                driveBoth(&rh.peer, nullptr);
                CheckTrue("T-RET-9/X5 reconnect Timeout->Connected, SYNC proceeds, reconnecting cleared",
                    inGame && gone && guard && syncing &&
                    gOnline.phase == OnlinePhase::InGame &&
                    !gOnline.reconnecting);
                rh.CloseAll(); OnlineShutdown();
                OnlineTestClearConnectScript();
            }
            {
                RawHost rh;
                jdJoinGame(rh);
                rh.peer.Drop(); tick(100); jdDrive(10);
                int tcBefore = tcIndex;
                OnlineTestSetConnectScript({{CR::Refused, 0},
                                            {CR::Refused, 0},
                                            {CR::Refused, 0}});
                OnlineReconnect();
                for (int i = 0; i < 12 && gOnline.reconnecting; i++) {
                    jdPoll(); tick(1000);
                }
                bool landed = gOnline.phase == OnlinePhase::PeerGone &&
                              gOnline.status == OnlineStatus::TcpRefused &&
                              !gOnline.reconnecting &&
                              tcIndex == tcBefore && !aiEnabled;
                // Reconnect still offered
                OnlineTestSetConnectScript({{CR::Pending, 0}});
                OnlineReconnect();
                bool offered = gOnline.reconnecting &&
                               OnlineTestConnectMachineActive();
                CheckTrue("T-RET-10 reconnect all-fail: PeerGone TcpRefused, prefs held, Reconnect offered",
                    landed && offered);
                rh.CloseAll(); OnlineShutdown();
                OnlineTestClearConnectScript();
            }

            // ---------- T-JOIN: stage reporting ----------
            {
                FakeHost fh;  // T-JOIN-1 silent listener
                joinFake(fh);
                tick(4999); jdPoll();
                bool still = gOnline.phase == OnlinePhase::Connecting;
                tick(1); jdPoll();
                CheckTrue("T-JOIN-1 silent host: NoHello at 5 s greeting window",
                    still && gOnline.phase == OnlinePhase::Failed &&
                    gOnline.status == OnlineStatus::NoHello);
                fh.CloseAll(); OnlineShutdown();
            }
            {
                FakeHost fh;  // T-JOIN-2 garbage complete frame
                joinFake(fh);
                fh.Send(frameOf(std::vector<uint8_t>{0x55, 0x01, 0x02}));
                jdDrive(5);
                CheckTrue("T-JOIN-2 garbage frame: InvalidGreeting promptly",
                    gOnline.status == OnlineStatus::InvalidGreeting &&
                    gOnline.phase == OnlinePhase::Failed);
                fh.CloseAll(); OnlineShutdown();
            }
            {
                FakeHost fh;  // T-JOIN-3 / T-TCP-4 accept-then-close
                joinFake(fh);
                bool tcpOk = gOnline.phase == OnlinePhase::Connecting &&
                             gOnline.connectAttempt == 0;
                fh.CloseSock();
                jdDrive(10);
                CheckTrue("T-TCP-4/T-JOIN-3 TCP success then close: NoHello (X2 no deadline wait)",
                    tcpOk && gOnline.status == OnlineStatus::NoHello &&
                    gOnline.phase == OnlinePhase::Failed);
                fh.CloseAll(); OnlineShutdown();
            }
            {
                FakeHost fh;  // T-JOIN-4 partial CHALLENGE
                joinFake(fh);
                auto ch = challengeBytes(jdSec);
                fh.Send(std::vector<uint8_t>(ch.begin(), ch.begin() + 10));
                tick(5000); jdPoll();
                CheckTrue("T-JOIN-4 partial greeting at 5 s: NoHello",
                    gOnline.status == OnlineStatus::NoHello);
                fh.CloseAll(); OnlineShutdown();
            }
            {
                FakeHost fh;  // T-JOIN-5 version 99
                joinFake(fh);
                std::vector<uint8_t> pl{OM_HELLO, OH_CHALLENGE};
                for (int i = 0; i < 48; i++) pl.push_back(0x11);
                pl.push_back(0); pl.push_back(99);
                fh.Send(frameOf(pl));
                jdDrive(10);
                fh.Recv();
                auto wantBye = byeFrame(OB_VERSION);
                CheckTrue("T-JOIN-5 version 99: VersionMismatch, BYE/OB_VERSION on wire",
                    gOnline.status == OnlineStatus::VersionMismatch &&
                    fh.got == wantBye);
                fh.CloseAll(); OnlineShutdown();
            }
            {
                FakeHost fh;  // T-JOIN-6/24 proof then OB_AUTH
                joinFake(fh);
                fh.Send(challengeBytes(jdSec));
                bool proof = waitProof(fh);
                fh.Send(byeFrame(OB_AUTH));
                jdDrive(10);
                CheckTrue("T-JOIN-6/T-JOIN-24 complete proof then OB_AUTH: ProofRefused, never ConnectFailed",
                    proof && gOnline.status == OnlineStatus::ProofRefused &&
                    gOnline.phase == OnlinePhase::Failed);
                fh.CloseAll(); OnlineShutdown();
            }
            {
                FakeHost fh;  // T-JOIN-8 drop after proof
                joinFake(fh);
                fh.Send(challengeBytes(jdSec));
                bool proof = waitProof(fh);
                fh.CloseSock();
                jdDrive(10);
                CheckTrue("T-JOIN-8/X2 drop after proof: HelloStalled promptly",
                    proof && gOnline.status == OnlineStatus::HelloStalled);
                fh.CloseAll(); OnlineShutdown();
            }
            {
                FakeHost fh;  // T-JOIN-9 stall to handshake deadline
                joinFake(fh);
                uint64_t t0 = tNow;
                fh.Send(challengeBytes(jdSec));
                waitProof(fh);
                tick(t0 + 9999 - tNow); jdPoll();
                bool still = gOnline.phase == OnlinePhase::Connecting;
                tick(1); jdPoll();
                CheckTrue("T-JOIN-9 proof read, silence: HelloStalled at 10 s deadline",
                    still && gOnline.status == OnlineStatus::HelloStalled);
                fh.CloseAll(); OnlineShutdown();
            }
            {
                FakeHost fh;  // T-JOIN-10 wrong FINISH proof
                joinFake(fh);
                fh.Send(challengeBytes(jdSec));
                waitProof(fh);
                fh.Send(helloFrame(OH_FINISH, 32, 0));
                jdDrive(10);
                CheckTrue("T-JOIN-10 wrong host proof: HostProofInvalid",
                    gOnline.status == OnlineStatus::HostProofInvalid);
                fh.CloseAll(); OnlineShutdown();
            }
            {
                // T-JOIN-17..20 pre-proof BYE, every reason
                struct { uint8_t reason; const char* name; } cases[] = {
                    {OB_AUTH, "T-JOIN-17 pre-proof OB_AUTH: PreProofClosed, never ProofRefused"},
                    {OB_REJECTED, "T-JOIN-18 pre-proof OB_REJECTED: PreProofClosed, never SlotBusy"},
                    {OB_VERSION, "T-JOIN-19 pre-proof OB_VERSION: PreProofClosed, never VersionMismatch"},
                    {OB_PROTOCOL, "T-JOIN-20 pre-proof OB_PROTOCOL: PreProofClosed"},
                    {200, "T-JOIN-20 pre-proof undefined reason: PreProofClosed"},
                };
                for (auto& c : cases) {
                    FakeHost fh;
                    joinFake(fh);
                    fh.Send(byeFrame(c.reason));
                    jdDrive(10);
                    CheckTrue(c.name,
                        gOnline.status == OnlineStatus::PreProofClosed &&
                        gOnline.phase == OnlinePhase::Failed);
                    fh.CloseAll(); OnlineShutdown();
                }
            }
            {
                FakeHost fh;  // T-JOIN-21 post-proof OB_VERSION
                joinFake(fh);
                fh.Send(challengeBytes(jdSec));
                waitProof(fh);
                fh.Send(byeFrame(OB_VERSION));
                jdDrive(10);
                CheckTrue("T-JOIN-21 post-proof OB_VERSION: HelloStalled, never VersionMismatch",
                    gOnline.status == OnlineStatus::HelloStalled);
                fh.CloseAll(); OnlineShutdown();
            }
            {
                FakeHost fh;  // T-JOIN-25 post-proof pre-auth OB_REJECTED
                joinFake(fh);
                fh.Send(challengeBytes(jdSec));
                waitProof(fh);
                fh.Send(byeFrame(OB_REJECTED));
                jdDrive(10);
                CheckTrue("T-JOIN-25 pre-auth OB_REJECTED post-proof: HelloStalled, never SlotBusy",
                    gOnline.status == OnlineStatus::HelloStalled);
                fh.CloseAll(); OnlineShutdown();
            }
            {
                FakeHost fh;  // T-JOIN-22 CHALLENGE+BYE, seam S7
                joinFake(fh);
                fh.Recv();
                bool zeroProofBefore = fh.got.empty();
                auto span = challengeBytes(jdSec);
                auto bye = byeFrame(OB_AUTH);
                span.insert(span.end(), bye.begin(), bye.end());
                // Deterministic: span becomes Pump's receive
                // input after the send phase and funnels
                // through the one shared Feed() + fatal-Feed/
                // tail-flush path socket bytes use (delta-2).
                OnlineTestInjectChannelRecv(span);
                jdPoll();
                int feeds = OnlineTestInjectedFeedCount();
                int tailBytes = OnlineTestTailFlushBytes();
                jdDrive(5);  // drain/cleanup must not overwrite
                CheckTrue("T-JOIN-22 CHALLENGE+BYE one injected Feed: PreProofClosed, tail flush ran, latch survives",
                    zeroProofBefore && feeds == 1 && tailBytes > 0 &&
                    gOnline.status == OnlineStatus::PreProofClosed);
                fh.CloseAll(); OnlineShutdown();
            }
            {
                // T-JOIN-23 Pump A/B/C with S5 cap 10
                FakeHost fh;
                joinFake(fh);
                OnlineTestLimitSendBytes(10);
                fh.Send(challengeBytes(jdSec));
                jdPoll();  // Pump A: queues proof, sends zero
                fh.Recv();
                size_t afterA = fh.got.size();
                jdPoll();  // Pump B: send phase <= 10 B
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
                fh.Recv();
                size_t afterB = fh.got.size();
                fh.Send(byeFrame(OB_AUTH));
                jdPoll();  // Pump C: <=10 more, BYE, tail flush 0
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
                fh.Recv();
                size_t afterC = fh.got.size();
                jdDrive(5);
                OnlineTestLimitSendBytes(0);
                // Complete HELLO_PROOF frame: 4 B length +
                // 1 B stage + 32 B proof + name/reconnect tail
                // (> 37 B); partial means 0 < sent < frame.
                CheckTrue("T-JOIN-23 Pump A/B/C partial proof (0<sent<=20 B<frame): PreProofClosed",
                    afterA == 0 && afterB > 0 && afterB <= 10 &&
                    afterC > afterB && afterC <= 20 && afterC < 37 &&
                    gOnline.status == OnlineStatus::PreProofClosed);
                fh.CloseAll(); OnlineShutdown();
                // contrast arm: cap lifted, complete proof
                FakeHost fh2;
                joinFake(fh2);
                fh2.Send(challengeBytes(jdSec));
                bool proof = waitProof(fh2);
                fh2.Send(byeFrame(OB_AUTH));
                jdDrive(10);
                CheckTrue("T-JOIN-23 contrast complete proof: ProofRefused",
                    proof && gOnline.status == OnlineStatus::ProofRefused);
                fh2.CloseAll(); OnlineShutdown();
            }
            {
                // T-JOIN-26 S6 deterministic FINISH+BYE one Feed
                RawHost rh;
                OnlineShutdown(); Restart(); tick(1000);
                rh.Listen(jdPort++, jdSec);
                OnlineJoinBegin(jdCode(rh.port), "Youssef");
                rh.Accept();
                jdPoll();              // promote
                rh.peer.PumpRaw(tNow); // challenge out
                jdPoll();              // joiner queues proof
                jdPoll();              // joiner sends proof
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
                rh.peer.PumpRaw(tNow); // host authenticates, FINISH queued
                bool hostAuthed = rh.peer.sess->IsAuthenticated();
                rh.peer.sess->SendBye(OB_REJECTED);
                std::vector<uint8_t> span = rh.peer.sess->TakeOutbox();
                int feeds = OnlineTestFeedJoinerSpan(span);
                CheckTrue("T-JOIN-26 S6 FINISH+BYE one Feed: SlotBusy, cleanup preserves it",
                    hostAuthed && feeds == 1 &&
                    gOnline.phase == OnlinePhase::Failed &&
                    gOnline.status == OnlineStatus::SlotBusy);
                rh.CloseAll(); OnlineShutdown();
            }
            {
                // T-JOIN-27 malformed FINISH length
                FakeHost fh;
                joinFake(fh);
                fh.Send(challengeBytes(jdSec));
                waitProof(fh);
                fh.Send(helloFrame(OH_FINISH, 16, 0x22));
                jdDrive(10);
                CheckTrue("T-JOIN-27 malformed FINISH: InvalidHandshakeData, never HostProofInvalid/HelloStalled",
                    gOnline.status == OnlineStatus::InvalidHandshakeData);
                fh.CloseAll(); OnlineShutdown();
                // session arm provenance
                uint8_t sid[16] = {};
                OnlineSession js(false, jdSec, sid, TestRng, "Youssef");
                js.BeginJoin();
                js.Feed(challengeBytes(jdSec), 1000);
                js.TakeOutbox();
                js.Feed(helloFrame(OH_FINISH, 16, 0x22), 1100);
                auto ev = js.DrainEvents();
                const OnlineEvent* cl = FindKind(ev, OnlineEventKind::Closed);
                CheckTrue("T-JOIN-27 session provenance FinishVerify/InvalidData",
                    cl && cl->diagStage == OnlineDiagStage::FinishVerify &&
                    cl->diagOrigin == OnlineDiagOrigin::InvalidData);
            }
            {
                // T-JOIN-28 FINISH first, no joiner nonce
                FakeHost fh;
                joinFake(fh);
                fh.Send(helloFrame(OH_FINISH, 32, 0x33));
                jdDrive(10);
                CheckTrue("T-JOIN-28 FINISH without nonce: InvalidHandshakeData",
                    gOnline.status == OnlineStatus::InvalidHandshakeData);
                fh.CloseAll(); OnlineShutdown();
                uint8_t sid[16] = {};
                OnlineSession js(false, jdSec, sid, TestRng, "Youssef");
                js.BeginJoin();
                js.Feed(helloFrame(OH_FINISH, 32, 0x33), 1000);
                auto ev = js.DrainEvents();
                const OnlineEvent* cl = FindKind(ev, OnlineEventKind::Closed);
                CheckTrue("T-JOIN-28 session provenance FinishVerify/InvalidData",
                    cl && cl->diagStage == OnlineDiagStage::FinishVerify &&
                    cl->diagOrigin == OnlineDiagOrigin::InvalidData);
            }
            {
                // T-JOIN-29 unexpected HELLO stage arms
                struct { std::vector<uint8_t> bytes; const char* name; }
                arms[3];
                arms[0] = {helloFrame(OH_PROOF, 40, 0x44),
                           "T-JOIN-29 OH_PROOF to joiner: InvalidHandshakeData"};
                arms[1] = {helloFrame(99, 4, 0x44),
                           "T-JOIN-29 undefined stage: InvalidHandshakeData"};
                arms[2] = {challengeBytes(jdSec),
                           "T-JOIN-29 repeat CHALLENGE: InvalidHandshakeData, no second proof"};
                for (int a = 0; a < 3; a++) {
                    FakeHost fh;
                    joinFake(fh);
                    fh.Send(challengeBytes(jdSec));
                    waitProof(fh);
                    size_t proofBytes = fh.got.size();
                    fh.Send(arms[a].bytes);
                    jdDrive(10);
                    fh.Recv();
                    bool ok = gOnline.status ==
                                  OnlineStatus::InvalidHandshakeData;
                    if (a == 2) ok = ok && fh.got.size() == proofBytes;
                    CheckTrue(arms[a].name, ok);
                    fh.CloseAll(); OnlineShutdown();
                }
                uint8_t sid[16] = {};
                OnlineSession js(false, jdSec, sid, TestRng, "Youssef");
                js.BeginJoin();
                js.Feed(challengeBytes(jdSec), 1000);
                js.TakeOutbox();
                js.Feed(helloFrame(OH_PROOF, 40, 0x44), 1100);
                auto ev = js.DrainEvents();
                const OnlineEvent* cl = FindKind(ev, OnlineEventKind::Closed);
                CheckTrue("T-JOIN-29 session provenance AwaitFinish/InvalidData",
                    cl && cl->diagStage == OnlineDiagStage::AwaitFinish &&
                    cl->diagOrigin == OnlineDiagOrigin::InvalidData);
            }
            {
                // T-JOIN-13 joiner RNG failure (session arm;
                // manager LocalSignInError landing in T-PROV-4d)
                uint8_t sid[16] = {};
                OnlineSession js(false, jdSec, sid, TestRngFail, "Youssef");
                js.BeginJoin();
                js.Feed(challengeBytes(jdSec), 1000);
                auto ev = js.DrainEvents();
                const OnlineEvent* af =
                    FindKind(ev, OnlineEventKind::AuthFailed);
                CheckTrue("T-JOIN-13 joiner RNG fail: JoinerProofGen/LocalCrypto, no PROOF sent",
                    af && af->diagStage == OnlineDiagStage::JoinerProofGen &&
                    af->diagOrigin == OnlineDiagOrigin::LocalCrypto &&
                    js.TakeOutbox().empty() &&
                    OnlineJoinerDiagStatus(*af) ==
                        OnlineStatus::LocalSignInError);
            }

            // ---------- T-HOST: host classification ----------
            {
                // T-HOST-1 wrong secret
                uint8_t secret[32];
                hostBeginJD(secret);
                std::string codeBefore = gOnline.connectCode;
                uint8_t wrong[32]; memcpy(wrong, secret, 32); wrong[0] ^= 1;
                RawPeer raw; rawConnect(raw, wrong);
                driveBoth(&raw, nullptr);
                const OnlineEvent* cl =
                    FindKind(raw.ev, OnlineEventKind::Closed);
                CheckTrue("T-HOST-1 wrong secret: HostProofRejected counter 1, joiner OB_AUTH, still Hosting",
                    gOnline.hostAttemptClass == HC::HostProofRejected &&
                    gOnline.hostAttemptsRecorded == 1 &&
                    cl && cl->byeReason == OB_AUTH &&
                    gOnline.phase == OnlinePhase::Hosting &&
                    gOnline.connectCode == codeBefore);
                raw.Drop(); OnlineShutdown();
            }
            {
                // T-HOST-2 host RNG failure (manager, extra seam)
                OnlineShutdown(); Restart(); tick(1000);
                OnlineTestFailGameRngAfter(2);  // session params ok,
                // BeginHost challenge RNG fails
                bool ok = OnlineHostBegin(0, 1, jdPort++, false, "");
                OnlineSock c = OnlineConnect("127.0.0.1",
                                             uint16_t(gOnline.port), 3000);
                jdDrive(10);
                setNonBlock(c);
                uint8_t b; int n = recv(c, (char*)&b, 1, 0);
                CheckTrue("T-HOST-2 host RNG fail: HostLocalCrypto counter 0, no greeting/BYE bytes (joiner NoHello per T-JOIN-3)",
                    ok && gOnline.hostAttemptClass == HC::HostLocalCrypto &&
                    gOnline.hostAttemptsRecorded == 0 && n <= 0);
                OnlineCloseSock(c); OnlineShutdown();
            }
            {
                // T-HOST-3 peer BYE/OB_VERSION; 8b/8c/8d/8e mapping
                struct { uint8_t reason; HC cls; const char* name; }
                cases[] = {
                    {OB_VERSION, HC::HostVersion,
                     "T-HOST-3 BYE/OB_VERSION: HostVersion counter 1"},
                    {OB_AUTH, HC::HostAttemptDied,
                     "T-HOST-8b BYE/OB_AUTH: HostAttemptDied, never HostProofRejected"},
                    {OB_REJECTED, HC::HostAttemptDied,
                     "T-HOST-8c BYE/OB_REJECTED: HostAttemptDied, never HostSlotBusy"},
                    {OB_PROTOCOL, HC::HostAttemptDied,
                     "T-HOST-8d BYE/OB_PROTOCOL: HostAttemptDied"},
                    {OB_GAME_OVER, HC::HostAttemptDied,
                     "T-HOST-8d BYE/OB_GAME_OVER: HostAttemptDied"},
                    {OB_HOST_EXIT, HC::HostAttemptDied,
                     "T-HOST-8d BYE/OB_HOST_EXIT: HostAttemptDied"},
                    {200, HC::HostInvalidData,
                     "T-HOST-8e BYE undefined reason: HostInvalidData counter 1"},
                };
                for (auto& c : cases) {
                    uint8_t secret[32];
                    hostBeginJD(secret);
                    OnlineSock s = OnlineConnect(
                        "127.0.0.1", uint16_t(gOnline.port), 3000);
                    jdPoll();  // accept + challenge
                    auto bye = byeFrame(c.reason);
                    send(s, (const char*)bye.data(), int(bye.size()), 0);
                    jdDrive(10);
                    CheckTrue(c.name,
                        gOnline.hostAttemptClass == c.cls &&
                        gOnline.hostAttemptsRecorded == 1);
                    OnlineCloseSock(s); OnlineShutdown();
                }
            }
            {
                // T-HOST-4 garbage / oversized / flood
                uint8_t secret[32];
                hostBeginJD(secret);
                auto garbageConn = [&](const std::vector<uint8_t>& bytes) {
                    OnlineSock s = OnlineConnect(
                        "127.0.0.1", uint16_t(gOnline.port), 3000);
                    jdPoll();
                    if (!bytes.empty())
                        send(s, (const char*)bytes.data(),
                             int(bytes.size()), 0);
                    jdDrive(10);
                    OnlineCloseSock(s);
                    jdDrive(3);
                };
                garbageConn(frameOf(std::vector<uint8_t>{0x55, 1, 2}));
                bool g1 = gOnline.hostAttemptClass == HC::HostInvalidData &&
                          gOnline.hostAttemptsRecorded == 1;
                std::vector<uint8_t> over;
                RawPut32(over, 9999); over.push_back(0x55);
                garbageConn(over);
                bool g2 = gOnline.hostAttemptsRecorded == 2;
                std::vector<uint8_t> flood;
                for (int i = 0; i < 31; i++) {
                    auto f = frameOf(std::vector<uint8_t>{0x55, 1});
                    flood.insert(flood.end(), f.begin(), f.end());
                }
                garbageConn(flood);
                CheckTrue("T-HOST-4 garbage/oversized/flood: HostInvalidData per connection",
                    g1 && g2 && gOnline.hostAttemptsRecorded == 3 &&
                    gOnline.hostAttemptClass == HC::HostInvalidData &&
                    gOnline.phase == OnlinePhase::Hosting);
                OnlineShutdown();
            }
            {
                // T-HOST-5/T-JOIN-12 pending cap
                uint8_t secret[32];
                hostBeginJD(secret);
                OnlineSock held[4];
                for (int i = 0; i < 4; i++) {
                    held[i] = OnlineConnect("127.0.0.1",
                                            uint16_t(gOnline.port), 3000);
                    jdPoll();
                }
                int counterBefore5 = gOnline.hostAttemptsRecorded;
                OnlineSock fifth = OnlineConnect(
                    "127.0.0.1", uint16_t(gOnline.port), 3000);
                jdDrive(10);
                setNonBlock(fifth);
                // drain any challenge bytes (there must be none:
                // silent close) then confirm closure
                uint8_t buf[256]; int total = 0, n;
                while ((n = recv(fifth, (char*)buf, sizeof buf, 0)) > 0)
                    total += n;
                CheckTrue("T-HOST-5/T-JOIN-12 pending cap: HostPendingCap exactly once, silent close, no greeting (joiner NoHello)",
                    gOnline.hostAttemptClass == HC::HostPendingCap &&
                    gOnline.hostAttemptsRecorded == counterBefore5 + 1 &&
                    total == 0);
                for (auto s : held) OnlineCloseSock(s);
                OnlineCloseSock(fifth);
                jdDrive(5);
                OnlineShutdown();
            }
            {
                // T-HOST-8 silent pending expiry
                uint8_t secret[32];
                hostBeginJD(secret);
                OnlineSock s = OnlineConnect("127.0.0.1",
                                             uint16_t(gOnline.port), 3000);
                jdPoll();
                tick(10001); jdDrive(5);
                setNonBlock(s);
                uint8_t buf[256];
                while (recv(s, (char*)buf, sizeof buf, 0) > 0) {}
                uint8_t b; int n = recv(s, (char*)&b, 1, MSG_PEEK);
                CheckTrue("T-HOST-8 silent pending 10 s: HostAttemptDied counter 1, pending destroyed",
                    gOnline.hostAttemptClass == HC::HostAttemptDied &&
                    gOnline.hostAttemptsRecorded == 1 && n == 0);
                OnlineCloseSock(s); OnlineShutdown();
            }
            {
                // T-HOST-7/T-JOIN-11 rate limit 11th; window slide
                uint8_t secret[32];
                hostBeginJD(secret);
                for (int i = 0; i < 10; i++) {
                    OnlineSock s = OnlineConnect(
                        "127.0.0.1", uint16_t(gOnline.port), 3000);
                    jdPoll();
                    OnlineCloseSock(s);
                    jdDrive(3);
                }
                int counterBefore7 = gOnline.hostAttemptsRecorded;
                OnlineSock eleventh = OnlineConnect(
                    "127.0.0.1", uint16_t(gOnline.port), 3000);
                jdDrive(10);
                setNonBlock(eleventh);
                uint8_t buf[256]; int total = 0, n;
                while ((n = recv(eleventh, (char*)buf, sizeof buf, 0)) > 0)
                    total += n;
                bool limited =
                    gOnline.hostAttemptClass == HC::HostRateLimited &&
                    gOnline.hostAttemptsRecorded == counterBefore7 + 1 &&
                    total == 0;
                OnlineCloseSock(eleventh);
                tick(61000); jdDrive(3);
                RawPeer raw; rawConnect(raw, secret);
                driveBoth(&raw, nullptr);
                CheckTrue("T-HOST-7/T-JOIN-11 11th rate-limited exactly once, silent (joiner NoHello); after window valid promotes",
                    limited &&
                    gOnline.phase == OnlinePhase::PeerWaiting);
                raw.Drop(); OnlineShutdown();
            }
            {
                // T-HOST-6 refusals never poison the slot
                uint8_t secret[32];
                hostBeginJD(secret);
                uint8_t wrong[32]; memcpy(wrong, secret, 32); wrong[0] ^= 1;
                RawPeer bad; rawConnect(bad, wrong);
                driveBoth(&bad, nullptr);
                bad.Drop();
                OnlineSock g = OnlineConnect("127.0.0.1",
                                             uint16_t(gOnline.port), 3000);
                jdPoll();
                auto junk = frameOf(std::vector<uint8_t>{0x55, 1});
                send(g, (const char*)junk.data(), int(junk.size()), 0);
                jdDrive(10);
                OnlineCloseSock(g);
                for (int i = 0; i < 8; i++) {  // trip the limiter
                    OnlineSock s = OnlineConnect(
                        "127.0.0.1", uint16_t(gOnline.port), 3000);
                    jdPoll(); OnlineCloseSock(s); jdDrive(3);
                }
                OnlineSock over = OnlineConnect(
                    "127.0.0.1", uint16_t(gOnline.port), 3000);
                jdDrive(10);
                bool tripped =
                    gOnline.hostAttemptClass == HC::HostRateLimited;
                OnlineCloseSock(over);
                tick(61000); jdDrive(3);
                RawPeer raw; rawConnect(raw, secret);
                driveBoth(&raw, nullptr);
                CheckTrue("T-HOST-6 bad proof+garbage+rate trip, then valid joiner promotes",
                    tripped &&
                    gOnline.phase == OnlinePhase::PeerWaiting);
                raw.Drop(); OnlineShutdown();
            }
            {
                // T-HOST-9/T-JOIN-7 slot occupied, exactly once
                uint8_t secret[32];
                hostBeginJD(secret);
                RawPeer raw1; rawConnect(raw1, secret);
                driveBoth(&raw1, nullptr);
                bool waiting = gOnline.phase == OnlinePhase::PeerWaiting;
                RawPeer raw2; rawConnect(raw2, secret, "Second");
                driveBoth(&raw1, &raw2);
                const OnlineEvent* cl =
                    FindKind(raw2.ev, OnlineEventKind::Closed);
                bool authedFirst =
                    HasKind(raw2.ev, OnlineEventKind::Authenticated);
                int counterAfter = gOnline.hostAttemptsRecorded;
                jdDrive(10);  // further polls: no second recording
                CheckTrue("T-HOST-9/T-JOIN-7 slot busy: signed OB_REJECTED, HostSlotBusy exactly once (joiner SlotBusy per T-JOIN-26)",
                    waiting && authedFirst && cl &&
                    cl->byeReason == OB_REJECTED &&
                    cl->diagStage == OnlineDiagStage::FinishAdmission &&
                    gOnline.hostAttemptClass == HC::HostSlotBusy &&
                    counterAfter == 1 &&
                    gOnline.hostAttemptsRecorded == 1);
                raw1.Drop(); raw2.Drop(); OnlineShutdown();
            }
            {
                // T-HOST-10 manual Reject records nothing;
                // T-HOST-11 line persists through promotion
                uint8_t secret[32];
                hostBeginJD(secret);
                uint8_t wrong[32]; memcpy(wrong, secret, 32); wrong[0] ^= 1;
                RawPeer bad; rawConnect(bad, wrong);
                driveBoth(&bad, nullptr);
                bad.Drop();
                RawPeer raw; rawConnect(raw, secret);
                driveBoth(&raw, nullptr);
                bool persists =
                    gOnline.phase == OnlinePhase::PeerWaiting &&
                    gOnline.hostAttemptClass == HC::HostProofRejected &&
                    gOnline.hostAttemptsRecorded == 1;
                OnlineHostRejectPeer();
                jdDrive(5);
                CheckTrue("T-HOST-11 attempt line persists into PeerWaiting",
                          persists);
                CheckTrue("T-HOST-10 manual Reject: attempt line unchanged",
                    gOnline.hostAttemptClass == HC::HostProofRejected &&
                    gOnline.hostAttemptsRecorded == 1 &&
                    gOnline.phase == OnlinePhase::Hosting);
                raw.Drop(); OnlineShutdown();
            }
            {
                // T-HOST-13 concurrent pendings
                uint8_t secret[32];
                hostBeginJD(secret);
                uint8_t wrong[32]; memcpy(wrong, secret, 32); wrong[0] ^= 1;
                RawPeer raw1; rawConnect(raw1, secret);
                RawPeer raw2; rawConnect(raw2, wrong, "Second");
                driveBoth(&raw1, &raw2);
                CheckTrue("T-HOST-13 concurrent pendings: first promotes, second HostProofRejected",
                    gOnline.phase == OnlinePhase::PeerWaiting &&
                    gOnline.hostAttemptClass == HC::HostProofRejected);
                raw1.Drop(); raw2.Drop(); OnlineShutdown();
            }
            {
                // T-HOST-14 stop + re-host resets attempt state
                uint8_t secret[32];
                hostBeginJD(secret);
                OnlineSock s = OnlineConnect("127.0.0.1",
                                             uint16_t(gOnline.port), 3000);
                jdPoll();
                auto junk = frameOf(std::vector<uint8_t>{0x55, 1});
                send(s, (const char*)junk.data(), int(junk.size()), 0);
                jdDrive(10);
                OnlineCloseSock(s);
                bool recorded = gOnline.hostAttemptsRecorded == 1;
                OnlineHostCancel();
                bool ok = OnlineHostBegin(0, 1, jdPort++, false, "");
                CheckTrue("T-HOST-14 re-host: attempt class/counter reset",
                    recorded && ok &&
                    gOnline.hostAttemptClass == HC::NoAttempt &&
                    gOnline.hostAttemptsRecorded == 0);
                OnlineShutdown();
            }
            {
                // T-HOST-15 second fresh joiner mid-game, no peer
                uint8_t secret[32];
                hostBeginJD(secret);
                RawPeer raw1; rawConnect(raw1, secret);
                driveBoth(&raw1, nullptr);
                OnlineHostStartGame();
                driveBoth(&raw1, nullptr);
                const OnlineEvent* st =
                    FindKind(raw1.ev, OnlineEventKind::StartReceived);
                if (st) raw1.sess->SendStartAck(0, st->positionId);
                driveBoth(&raw1, nullptr);
                // Departure by transport drop: gPeer cleared,
                // listener stays live, phase PeerGone (a signed
                // Leave would retire the session and listener).
                raw1.Drop();
                jdDrive(10);
                int counterBefore = gOnline.hostAttemptsRecorded;
                RawPeer raw2; rawConnect(raw2, secret, "Fresh");
                driveBoth(&raw2, nullptr);
                const OnlineEvent* cl =
                    FindKind(raw2.ev, OnlineEventKind::Closed);
                jdDrive(10);
                CheckTrue("T-HOST-15 second-fresh-joiner site records HostSlotBusy exactly once",
                    cl && cl->byeReason == OB_REJECTED &&
                    gOnline.hostAttemptClass == HC::HostSlotBusy &&
                    gOnline.hostAttemptsRecorded == counterBefore + 1);
                raw2.Drop(); OnlineShutdown();
            }
            {
                // T-HOST-8f counter semantics: local crypto
                // +0 and silent-death +1 in isolated sessions
                // (cap/rate exactly-once asserted in
                // T-HOST-5/T-HOST-7 themselves)
                int deltas = 0;
                {   // local crypto +0 (T-HOST-2 fixture shape)
                    OnlineShutdown(); Restart(); tick(1000);
                    OnlineTestFailGameRngAfter(2);
                    OnlineHostBegin(0, 1, jdPort++, false, "");
                    OnlineSock c = OnlineConnect(
                        "127.0.0.1", uint16_t(gOnline.port), 3000);
                    jdDrive(10);
                    deltas += gOnline.hostAttemptsRecorded;
                    OnlineCloseSock(c); OnlineShutdown();
                }
                {   // died +1
                    uint8_t secret[32]; hostBeginJD(secret);
                    OnlineSock s = OnlineConnect(
                        "127.0.0.1", uint16_t(gOnline.port), 3000);
                    jdPoll(); tick(10001); jdDrive(5);
                    deltas += gOnline.hostAttemptsRecorded;
                    OnlineCloseSock(s); OnlineShutdown();
                }
                CheckTrue("T-HOST-8f counter excludes local crypto, counts died (cap/rate deltas in T-HOST-5/7)",
                    deltas == 1);
            }
            {
                // X6 gated host: LAN attempt recorded while
                // gated; right code promotes defensively.
                // (UPnP disabled earlier in the suite: public
                // hosting gates as NoGateway, listener live.)
                OnlineShutdown(); Restart(); tick(1000);
                bool ok = OnlineHostBegin(0, 1, jdPort++, true, "");
                bool gated = ok && !gOnline.codeReady &&
                             gOnline.status == OnlineStatus::HostGate;
                uint8_t secret[32];
                // secret is not shared while gated; a wrong-code
                // LAN joiner still classifies from its proof
                uint8_t wrong[32] = {};
                RawPeer bad; rawConnect(bad, wrong);
                driveBoth(&bad, nullptr);
                bool recorded =
                    gOnline.hostAttemptClass == HC::HostProofRejected &&
                    !gOnline.codeReady;
                bad.Drop();
                // right code: choose LAN exit to learn the code,
                // then a valid joiner promotes (defensive path
                // itself is covered by existing gate tests)
                OnlineHostChooseLan();
                b64dec(gOnline.connectCode.substr(
                           gOnline.connectCode.rfind('#') + 1), secret);
                RawPeer raw; rawConnect(raw, secret);
                driveBoth(&raw, nullptr);
                CheckTrue("X6 gated host records attempt; valid joiner then promotes",
                    gated && recorded &&
                    gOnline.phase == OnlinePhase::PeerWaiting &&
                    gOnline.hostAttemptClass == HC::HostProofRejected);
                raw.Drop(); OnlineShutdown();
            }
            {
                // X7 scanner: 20 rapid garbage connections
                uint8_t secret[32];
                hostBeginJD(secret);
                for (int i = 0; i < 20; i++) {
                    OnlineSock s = OnlineConnect(
                        "127.0.0.1", uint16_t(gOnline.port), 3000);
                    jdPoll();
                    auto junk = frameOf(std::vector<uint8_t>{0x55, 1});
                    send(s, (const char*)junk.data(),
                         int(junk.size()), 0);
                    jdDrive(3);
                    OnlineCloseSock(s);
                    jdDrive(2);
                }
                bool scanned = gOnline.phase == OnlinePhase::Hosting &&
                               gOnline.hostAttemptsRecorded == 20;
                tick(61000); jdDrive(3);
                RawPeer raw; rawConnect(raw, secret);
                driveBoth(&raw, nullptr);
                CheckTrue("X7 scanner x20: counter per connection, host Hosting, valid joiner promotes",
                    scanned &&
                    gOnline.phase == OnlinePhase::PeerWaiting);
                raw.Drop(); OnlineShutdown();
            }

            // ---------- T-LOC: Stage 0 + local failures ----------
            {
                std::string sec43(43, 'A');
                struct { std::string code; OnlineStatus want;
                         const char* name; } cases[] = {
                    {"127.0.0.1:51820#" + std::string(42, 'A'),
                     OnlineStatus::BadCodeShort,
                     "T-LOC-1 truncated secret: BadCodeShort"},
                    {"127.0.0.1:51820#" + std::string(44, 'A'),
                     OnlineStatus::BadCodeSecret,
                     "T-LOC-1 44-char valid-char secret: BadCodeSecret"},
                    {"127.0.0.1:51820#" + std::string(42, 'A') + "!",
                     OnlineStatus::BadCodeSecret,
                     "T-LOC-1 invalid secret char: BadCodeSecret"},
                    {"999.1.1.1:51820#" + sec43,
                     OnlineStatus::BadCodeAddr,
                     "T-LOC-1 bad octet: BadCodeAddr"},
                    {"127.0.0.1:52199x#" + sec43,
                     OnlineStatus::BadCodeAddr,
                     "T-LOC-1 junk port: BadCodeAddr"},
                    {"127.0.0.1:80#" + sec43,
                     OnlineStatus::BadCodeAddr,
                     "T-LOC-1 port 80: BadCodeAddr"},
                    {"127.0.0.1:99999#" + sec43,
                     OnlineStatus::BadCodeAddr,
                     "T-LOC-1 port 99999: BadCodeAddr"},
                    {"127.0.0.1:51820" + sec43,
                     OnlineStatus::BadCodeShort,
                     "T-LOC-1 missing #: BadCodeShort"},
                    {"127.0.0.151820#" + sec43,
                     OnlineStatus::BadCodeAddr,
                     "T-LOC-1 missing colon: BadCodeAddr"},
                };
                for (auto& c : cases) {
                    OnlineShutdown(); Restart(); tick(1000);
                    bool began = OnlineJoinBegin(c.code, "Youssef");
                    CheckTrue(c.name, !began && gOnline.status == c.want);
                }
                OnlineShutdown(); Restart(); tick(1000);
                OnlineTestSetConnectScript({{CR::Refused, 0},
                                            {CR::Refused, 0},
                                            {CR::Refused, 0}});
                bool padded = OnlineJoinBegin(
                    " 127.0.0.1 : 51820 # " + sec43 + "\n", "Youssef");
                CheckTrue("T-LOC-1 whitespace-padded valid code parses, attempt starts",
                          padded &&
                          gOnline.phase == OnlinePhase::Connecting);
                OnlineShutdown();
                OnlineTestClearConnectScript();
            }
            {
                // T-LOC-2/3/4 net-init failure surface (S2)
                OnlineShutdown(); Restart(); tick(1000);
                tcIndex = 2; aiEnabled = true;
                OnlineTestSetNetInitResult(false);
                bool began = OnlineJoinBegin(jdCode(jdPort), "Youssef");
                CheckTrue("T-LOC-2 net-init fail join: false, NetUnavailable, Idle, prefs untouched",
                    !began &&
                    gOnline.status == OnlineStatus::NetUnavailable &&
                    gOnline.phase == OnlinePhase::Idle &&
                    tcIndex == 2 && aiEnabled);
                int calls = OnlineTestNetInitCallCount();
                bool began2 = OnlineJoinBegin("junk", "Youssef");
                CheckTrue("T-LOC-3 damaged code beats net check, init not run",
                    !began2 &&
                    gOnline.status == OnlineStatus::BadCodeShort &&
                    OnlineTestNetInitCallCount() == calls);
                bool hostBegan =
                    OnlineHostBegin(0, 1, jdPort++, false, "");
                CheckTrue("T-LOC-4 net-init fail host: false, NetUnavailable, no session, prefs untouched",
                    !hostBegan &&
                    gOnline.status == OnlineStatus::NetUnavailable &&
                    !OnlineSessionActive() &&
                    tcIndex == 2 && aiEnabled);
                OnlineTestClearNetInitResult();
                OnlineInit();  // restore real readiness
                OnlineShutdown();
            }

            // ---------- T-PROV: provenance + wire ----------
            {
                // T-PROV-2 mapping totality
                bool ok = true;
                for (int reason = 0; reason <= 5; reason++) {
                    OnlineEvent e; e.kind = OnlineEventKind::Closed;
                    e.diagOrigin = OnlineDiagOrigin::PeerBye;
                    e.byeReason = uint8_t(reason);
                    e.proofSentAtClose = false;
                    ok = ok && OnlineJoinerDiagStatus(e) ==
                                   OnlineStatus::PreProofClosed;
                    e.proofSentAtClose = true;
                    OnlineStatus want = reason == OB_AUTH
                        ? OnlineStatus::ProofRefused
                        : OnlineStatus::HelloStalled;
                    ok = ok && OnlineJoinerDiagStatus(e) == want;
                    HC hwant = reason == OB_VERSION ? HC::HostVersion
                                                     : HC::HostAttemptDied;
                    ok = ok && OnlineHostDiagClass(e) == hwant;
                }
                for (int reason : {6, 200, 255}) {
                    OnlineEvent e; e.kind = OnlineEventKind::Closed;
                    e.diagOrigin = OnlineDiagOrigin::PeerBye;
                    e.byeReason = uint8_t(reason);
                    ok = ok && OnlineHostDiagClass(e) ==
                                   HC::HostInvalidData;
                    e.proofSentAtClose = false;
                    ok = ok && OnlineJoinerDiagStatus(e) ==
                                   OnlineStatus::PreProofClosed;
                }
                {
                    OnlineEvent e; e.kind = OnlineEventKind::Closed;
                    e.diagOrigin = OnlineDiagOrigin::PeerBye;
                    e.diagStage = OnlineDiagStage::FinishAdmission;
                    e.byeReason = OB_REJECTED;
                    ok = ok && OnlineJoinerDiagStatus(e) ==
                                   OnlineStatus::SlotBusy;
                    e.diagOrigin = OnlineDiagOrigin::InvalidData;
                    e.diagStage = OnlineDiagStage::FrameParse;
                    ok = ok && OnlineJoinerDiagStatus(e) ==
                                   OnlineStatus::InvalidGreeting;
                    e.diagStage = OnlineDiagStage::AwaitFinish;
                    ok = ok && OnlineJoinerDiagStatus(e) ==
                                   OnlineStatus::InvalidHandshakeData;
                    e.diagStage = OnlineDiagStage::FinishVerify;
                    ok = ok && OnlineJoinerDiagStatus(e) ==
                                   OnlineStatus::InvalidHandshakeData;
                    OnlineEvent a; a.kind = OnlineEventKind::AuthFailed;
                    a.diagOrigin = OnlineDiagOrigin::VersionMismatch;
                    ok = ok && OnlineJoinerDiagStatus(a) ==
                                   OnlineStatus::VersionMismatch;
                    a.diagOrigin = OnlineDiagOrigin::LocalCrypto;
                    ok = ok && OnlineJoinerDiagStatus(a) ==
                                   OnlineStatus::LocalSignInError;
                    a.diagOrigin = OnlineDiagOrigin::HostProofRejected;
                    ok = ok && OnlineJoinerDiagStatus(a) ==
                                   OnlineStatus::HostProofInvalid;
                    a.diagOrigin = OnlineDiagOrigin::ProofRejected;
                    ok = ok && OnlineHostDiagClass(a) ==
                                   HC::HostProofRejected;
                }
                CheckTrue("T-PROV-2 mapping totality: PeerBye/invalid/auth rows, SlotBusy only FinishAdmission",
                          ok);
            }
            {
                // T-PROV-1 producer rows (session level) +
                // T-PROV-3 wire preservation
                uint8_t sid[16] = {};
                OnlineSession hostRng(true, jdSec, sid, TestRngFail, "Host");
                hostRng.BeginHost();
                auto ev1 = hostRng.DrainEvents();
                const OnlineEvent* a1 =
                    FindKind(ev1, OnlineEventKind::AuthFailed);
                bool rngRow = a1 &&
                    a1->diagStage == OnlineDiagStage::ChallengeGen &&
                    a1->diagOrigin == OnlineDiagOrigin::LocalCrypto &&
                    hostRng.TakeOutbox().empty();
                // bad proof: exact BYE frame on the wire
                uint8_t wrong[32]; memcpy(wrong, jdSec, 32); wrong[0] ^= 1;
                Pair p(jdSec, "Mallory");
                OnlineSession badJoiner(false, wrong, Pair::DummySid(jdSec),
                                        TestRng, "Mallory");
                p.host.BeginHost(); badJoiner.BeginJoin();
                uint64_t now = 1000;
                auto ch = p.host.TakeOutbox();
                bool challengeShape = ch.size() == 4 + 52 &&
                                      ch[4] == OM_HELLO &&
                                      ch[5] == OH_CHALLENGE;
                badJoiner.Feed(ch, now);
                auto proof = badJoiner.TakeOutbox();
                p.host.Feed(proof, now);
                auto hev = p.host.DrainEvents();
                const OnlineEvent* a2 =
                    FindKind(hev, OnlineEventKind::AuthFailed);
                auto bye = p.host.TakeOutbox();
                CheckTrue("T-PROV-1/T-PROV-3 producer rows + BYE/OB_AUTH frame byte-identical",
                    rngRow && challengeShape && a2 &&
                    a2->diagStage == OnlineDiagStage::ProofVerify &&
                    a2->diagOrigin == OnlineDiagOrigin::ProofRejected &&
                    bye == byeFrame(OB_AUTH));
                // invalid joiner name at host: FrameParse/InvalidData
                OnlineSession host2(true, jdSec, Pair::DummySid(jdSec),
                                    TestRng, "Host");
                host2.BeginHost();
                host2.TakeOutbox();
                std::vector<uint8_t> pl{OM_HELLO, OH_PROOF};
                for (int i = 0; i < 32; i++) pl.push_back(0x11);
                pl.push_back(1); pl.push_back(0x01);  // control char name
                for (int i = 0; i < 4 + 32; i++) pl.push_back(0x22);
                host2.Feed(frameOf(pl), now);
                auto ev2 = host2.DrainEvents();
                const OnlineEvent* cl2 =
                    FindKind(ev2, OnlineEventKind::Closed);
                CheckTrue("T-PROV-1 host invalid name: FrameParse/InvalidData, BYE sent",
                    cl2 && cl2->diagStage == OnlineDiagStage::FrameParse &&
                    cl2->diagOrigin == OnlineDiagOrigin::InvalidData &&
                    host2.TakeOutbox() == byeFrame(OB_PROTOCOL));
            }
            {
                // T-PROV-4a host verify HMAC failure: suppression
                Pair p(jdSec, "Youssef");
                p.host.BeginHost(); p.joiner.BeginJoin();
                uint64_t now = 1000;
                p.joiner.Feed(p.host.TakeOutbox(), now);
                auto proof = p.joiner.TakeOutbox();
                OnlineTestFailNextHmac();
                p.host.Feed(proof, now);
                auto hev = p.host.DrainEvents();
                const OnlineEvent* a =
                    FindKind(hev, OnlineEventKind::AuthFailed);
                CheckTrue("T-PROV-4a host verify HMAC fail: ProofVerify/LocalCrypto, NO BYE emitted",
                    a && a->diagStage == OnlineDiagStage::ProofVerify &&
                    a->diagOrigin == OnlineDiagOrigin::LocalCrypto &&
                    p.host.TakeOutbox().empty());
                // manager host arm: line + counter
                uint8_t secret[32];
                hostBeginJD(secret);
                RawPeer raw; rawConnect(raw, secret);
                jdPoll();              // accept + challenge
                raw.PumpRaw(tNow);     // raw queues proof
                OnlineTestFailNextHmac();
                raw.PumpRaw(tNow);     // raw sends proof
                jdDrive(10);           // host verify HMAC fails
                CheckTrue("T-PROV-4a manager host: HostLocalCrypto, counter unchanged (joiner HelloStalled per T-JOIN-8)",
                    gOnline.hostAttemptClass == HC::HostLocalCrypto &&
                    gOnline.hostAttemptsRecorded == 0);
                raw.Drop(); OnlineShutdown();
            }
            {
                // T-PROV-4b host proof-gen failure
                Pair p(jdSec, "Youssef");
                p.host.BeginHost(); p.joiner.BeginJoin();
                uint64_t now = 1000;
                p.joiner.Feed(p.host.TakeOutbox(), now);
                auto proof = p.joiner.TakeOutbox();
                OnlineTestFailHmacAfter(1);  // verify ok, gen fails
                p.host.Feed(proof, now);
                auto hev = p.host.DrainEvents();
                const OnlineEvent* a =
                    FindKind(hev, OnlineEventKind::AuthFailed);
                CheckTrue("T-PROV-4b host proof-gen fail: HostProofGen/LocalCrypto",
                    a && a->diagStage == OnlineDiagStage::HostProofGen &&
                    a->diagOrigin == OnlineDiagOrigin::LocalCrypto &&
                    OnlineHostDiagClass(*a) == HC::HostLocalCrypto);
                // T-PROV-4c host derive failure
                Pair q(jdSec, "Youssef");
                q.host.BeginHost(); q.joiner.BeginJoin();
                q.joiner.Feed(q.host.TakeOutbox(), now);
                auto proof2 = q.joiner.TakeOutbox();
                OnlineTestFailNextDerive();
                q.host.Feed(proof2, now);
                auto hev2 = q.host.DrainEvents();
                const OnlineEvent* a2 =
                    FindKind(hev2, OnlineEventKind::AuthFailed);
                CheckTrue("T-PROV-4c host derive fail: KeyDerive/LocalCrypto",
                    a2 && a2->diagStage == OnlineDiagStage::KeyDerive &&
                    a2->diagOrigin == OnlineDiagOrigin::LocalCrypto);
                // manager joiner arm for 4b/4c observation:
                // RawHost session fails proof-gen; joiner stalls
                RawHost rh;
                OnlineShutdown(); Restart(); tick(1000);
                rh.Listen(jdPort++, jdSec);
                OnlineJoinBegin(jdCode(rh.port), "Youssef");
                rh.Accept();
                jdPoll();
                rh.peer.PumpRaw(tNow);
                jdPoll(); jdPoll();
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
                OnlineTestFailHmacAfter(1);
                rh.peer.PumpRaw(tNow);  // host proof-gen fails
                rh.peer.Drop();         // transport ends
                jdDrive(10);
                CheckTrue("T-PROV-4b manager joiner: HelloStalled",
                    gOnline.status == OnlineStatus::HelloStalled);
                rh.CloseAll(); OnlineShutdown();
            }
            {
                // T-PROV-4d joiner proof-gen failure (manager)
                FakeHost fh;
                joinFake(fh);
                OnlineTestFailNextHmac();
                fh.Send(challengeBytes(jdSec));
                jdDrive(10);
                fh.Recv();
                CheckTrue("T-PROV-4d joiner proof-gen fail: LocalSignInError, no PROOF emitted",
                    gOnline.status == OnlineStatus::LocalSignInError &&
                    fh.got.empty());
                fh.CloseAll(); OnlineShutdown();
            }
            {
                // T-PROV-4e FINISH mismatch origin (session;
                // manager landing T-JOIN-10)
                Pair p(jdSec, "Youssef");
                p.host.BeginHost(); p.joiner.BeginJoin();
                uint64_t now = 1000;
                p.joiner.Feed(p.host.TakeOutbox(), now);
                p.host.Feed(p.joiner.TakeOutbox(), now);
                auto fin = p.host.TakeOutbox();
                fin[10] ^= 0xFF;  // corrupt host proof
                p.joiner.Feed(fin, now);
                auto jev = p.joiner.DrainEvents();
                const OnlineEvent* a =
                    FindKind(jev, OnlineEventKind::AuthFailed);
                CheckTrue("T-PROV-4e FINISH mismatch: FinishVerify/HostProofRejected",
                    a && a->diagStage == OnlineDiagStage::FinishVerify &&
                    a->diagOrigin == OnlineDiagOrigin::HostProofRejected);
            }
            {
                // T-PROV-4f joiner FINISH local HMAC + derive
                for (int arm = 0; arm < 2; arm++) {
                    RawHost rh;
                    OnlineShutdown(); Restart(); tick(1000);
                    rh.Listen(jdPort++, jdSec);
                    OnlineJoinBegin(jdCode(rh.port), "Youssef");
                    rh.Accept();
                    jdPoll();
                    rh.peer.PumpRaw(tNow);
                    jdPoll(); jdPoll();
                    std::this_thread::sleep_for(
                        std::chrono::milliseconds(2));
                    rh.peer.PumpRaw(tNow);  // FINISH queued
                    if (arm == 0) OnlineTestFailNextHmac();
                    else OnlineTestFailNextDerive();
                    rh.peer.PumpRaw(tNow);  // FINISH sent
                    jdDrive(10);
                    CheckTrue(arm == 0
                        ? "T-PROV-4f joiner FINISH HMAC fail: LocalSignInError, never HostProofInvalid"
                        : "T-PROV-4f joiner derive fail: LocalSignInError, never HostProofInvalid",
                        gOnline.status ==
                            OnlineStatus::LocalSignInError);
                    rh.CloseAll(); OnlineShutdown();
                }
                // session provenance for both arms
                for (int arm = 0; arm < 2; arm++) {
                    Pair p(jdSec, "Youssef");
                    p.host.BeginHost(); p.joiner.BeginJoin();
                    uint64_t now = 1000;
                    p.joiner.Feed(p.host.TakeOutbox(), now);
                    p.host.Feed(p.joiner.TakeOutbox(), now);
                    auto fin = p.host.TakeOutbox();
                    if (arm == 0) OnlineTestFailNextHmac();
                    else OnlineTestFailNextDerive();
                    p.joiner.Feed(fin, now);
                    auto jev = p.joiner.DrainEvents();
                    const OnlineEvent* a =
                        FindKind(jev, OnlineEventKind::AuthFailed);
                    CheckTrue(arm == 0
                        ? "T-PROV-4f session FinishVerify/LocalCrypto"
                        : "T-PROV-4f session KeyDerive/LocalCrypto",
                        a && a->diagOrigin ==
                                 OnlineDiagOrigin::LocalCrypto &&
                        a->diagStage == (arm == 0
                            ? OnlineDiagStage::FinishVerify
                            : OnlineDiagStage::KeyDerive));
                }
            }
            {
                // T-PROV-5 post-auth crypto failure: no diagnostic
                Pair p(jdSec, "Youssef");
                p.Handshake();
                OnlineTestFailNextHmac();
                p.host.SendPing(42);
                auto hev = p.host.DrainEvents();
                const OnlineEvent* cl =
                    FindKind(hev, OnlineEventKind::Closed);
                bool sessionArm = cl &&
                    cl->diagStage == OnlineDiagStage::NoStage &&
                    cl->diagOrigin == OnlineDiagOrigin::LocalCrypto;
                uint8_t secret[32];
                hostBeginJD(secret);
                RawPeer raw; rawConnect(raw, secret);
                driveBoth(&raw, nullptr);
                OnlineTestFailNextHmac();
                tick(3000); jdDrive(10);  // host PING emit fails
                CheckTrue("T-PROV-5 post-auth FailCrypto: no host attempt diagnostic recorded",
                    sessionArm &&
                    gOnline.hostAttemptClass == HC::NoAttempt &&
                    gOnline.hostAttemptsRecorded == 0);
                raw.Drop(); OnlineShutdown();
            }
            {
                // T-PROV-6 proof accounting at unit level
                uint16_t lp = 0;
                OnlineSock listener = OnlineListen(0, &lp);
                OnlineSock cs = OnlineConnect("127.0.0.1", lp, 3000);
                OnlineSock hs = OnlineAccept(listener, 3000);
                setNonBlock(hs);
                uint8_t sid[16] = {};
                OnlineSession js(false, jdSec, sid, TestRng, "Youssef");
                OnlineChannel chan{cs, &js, {}};
                js.BeginJoin();
                js.Feed(challengeBytes(jdSec), 1000);
                bool queuedNotSent = js.ProofQueued() && !js.ProofSent();
                OnlineTestLimitSendBytes(10);
                chan.Pump(1000, 0);  // collects + partial send
                bool partialNotSent = !js.ProofSent();
                OnlineTestLimitSendBytes(0);
                for (int i = 0; i < 20 && !js.ProofSent(); i++) {
                    chan.Pump(1000, 0);
                    std::this_thread::sleep_for(
                        std::chrono::milliseconds(1));
                }
                CheckTrue("T-PROV-6 queued!=sent, partial!=sent, complete frame handed over == sent",
                    queuedNotSent && partialNotSent && js.ProofSent());
                OnlineCloseSock(cs); OnlineCloseSock(hs);
                OnlineCloseSock(listener);
                // one-span CHALLENGE+BYE latch
                uint16_t lp2 = 0;
                OnlineSock lis2 = OnlineListen(0, &lp2);
                OnlineSock cs2 = OnlineConnect("127.0.0.1", lp2, 3000);
                OnlineSock hs2 = OnlineAccept(lis2, 3000);
                OnlineSession js2(false, jdSec, sid, TestRng, "Youssef");
                OnlineChannel chan2{cs2, &js2, {}};
                js2.BeginJoin();
                auto span = challengeBytes(jdSec);
                auto bye = byeFrame(OB_AUTH);
                span.insert(span.end(), bye.begin(), bye.end());
                // Seam S7: span is Pump's receive input after
                // the send phase; the one shared Feed() +
                // fatal-Feed/tail-flush path runs (queued
                // proof transmits in the tail, snapshot must
                // stay false).
                OnlineTestInjectChannelRecv(span);
                chan2.Pump(1000, 0);
                int feeds6 = OnlineTestInjectedFeedCount();
                int tail6 = OnlineTestTailFlushBytes();
                auto ev = js2.DrainEvents();
                const OnlineEvent* cl =
                    FindKind(ev, OnlineEventKind::Closed);
                CheckTrue("T-PROV-6 one injected Feed latch: proofSentAtClose false after tail flush+drain",
                    feeds6 == 1 && tail6 > 0 && js2.IsClosed() &&
                    cl && !cl->proofSentAtClose &&
                    cl->diagOrigin == OnlineDiagOrigin::PeerBye);
                OnlineCloseSock(cs2); OnlineCloseSock(hs2);
                OnlineCloseSock(lis2);
            }
            {
                // X1 Leave during handshake; X3 teardown route
                // during TcpAttempt closes the connect socket
                FakeHost fh;
                joinFake(fh);
                fh.Send(challengeBytes(jdSec));
                jdPoll();  // proof queued, handshake in flight
                OnlineJoinCancel();
                tick(20000); jdDrive(5);
                CheckTrue("X1 Leave during handshake: teardown clean, no landing overwrites",
                    gOnline.role == OnlineRole::Off &&
                    gOnline.phase == OnlinePhase::Idle);
                fh.CloseAll(); OnlineShutdown();
                // host side of X1: silent pending dies classified
                uint8_t secret[32];
                hostBeginJD(secret);
                OnlineSock s = OnlineConnect("127.0.0.1",
                                             uint16_t(gOnline.port), 3000);
                jdPoll();
                OnlineCloseSock(s);
                jdDrive(10);
                CheckTrue("X1 host sees HostAttemptDied for mid-handshake leave",
                    gOnline.hostAttemptClass == HC::HostAttemptDied);
                OnlineShutdown();
                // X3 real socket teardown
                FakeHost fh3;
                OnlineShutdown(); Restart(); tick(1000);
                fh3.Listen(jdPort++);
                OnlineJoinBegin(jdCode(fh3.port), "Youssef");
                fh3.Accept();
                OnlineShutdown();  // window-close route
                jdDrive(5);
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
                CheckTrue("X3 teardown during TcpAttempt: socket closed, machine Idle",
                    !OnlineTestConnectMachineActive() &&
                    fh3.PeerClosed());
                fh3.CloseAll(); OnlineShutdown();
            }
        }

        OnlineShutdown();
        Restart();
    }

    // ---- auditfix-A: FD_SETSIZE regression (audit
    // 2026-12-22). With inherited/open fds past 1024, the
    // select-era transport aborted inside glibc's checked
    // FD_SET before any check ran. Open filler fds past
    // 1100, then run accept / connect-poll / blocking
    // connect / pump cycles whose sockets necessarily land
    // past FD_SETSIZE; all must complete, none may abort.
    // POSIX only: Winsock fd_sets are count-based and the
    // SOCKET value is irrelevant there.
#ifndef _WIN32
    {
        struct rlimit rl {};
        if (getrlimit(RLIMIT_NOFILE, &rl) == 0 && rl.rlim_cur < 1200) {
            rlim_t want = rl.rlim_max < 4096 ? rl.rlim_max : 4096;
            if (want > rl.rlim_cur) {
                rl.rlim_cur = want;
                setrlimit(RLIMIT_NOFILE, &rl);
            }
        }
        std::vector<int> filler;
        int highest = -1;
        while (highest < 1100) {
            int fd = open("/dev/null", O_RDONLY);
            if (fd < 0) break;
            filler.push_back(fd);
            if (fd > highest) highest = fd;
        }
        if (highest < 1024) {
            printf("note: fd-pressure regression skipped, "
                   "RLIMIT_NOFILE prevents reaching fd 1024 "
                   "(highest %d)\n", highest);
        } else {
            OnlineNetInit();
            uint16_t port = 0;
            OnlineSock listener = OnlineListen(0, &port);
            CheckTrue("auditfix-A fd-pressure: listener fd past FD_SETSIZE",
                      listener >= 1024 && port != 0);
            OnlineConnectResult cr = OnlineConnectResult::LocalError;
            OnlineSock cs = OnlineConnectStart("127.0.0.1", port, &cr);
            CheckTrue("auditfix-A fd-pressure: connect-start fd past FD_SETSIZE",
                      cs >= 1024);
            for (int i = 0; i < 200 &&
                            cr == OnlineConnectResult::Pending; i++) {
                cr = OnlineConnectPollOnce(cs);
                if (cr == OnlineConnectResult::Pending)
                    std::this_thread::sleep_for(
                        std::chrono::milliseconds(1));
            }
            CheckTrue("auditfix-A fd-pressure: connect-poll completes",
                      cr == OnlineConnectResult::Connected);
            OnlineSock hs = OnlineAccept(listener, 3000);
            CheckTrue("auditfix-A fd-pressure: accept fd past FD_SETSIZE",
                      hs >= 1024);
            uint8_t secret[32];
            for (int i = 0; i < 32; i++) secret[i] = uint8_t(0xC0 + i);
            uint8_t sid[16] = {};
            OnlineSession hostS(true, secret, sid, TestRng, "Host");
            OnlineSession joinS(false, secret, sid, TestRng, "Join");
            OnlineChannel hChan{hs, &hostS, {}}, jChan{cs, &joinS, {}};
            hostS.BeginHost();
            joinS.BeginJoin();
            for (int i = 0; i < 60; i++) {
                hChan.Pump(1000, 0);
                jChan.Pump(1000, 0);
                std::this_thread::sleep_for(
                    std::chrono::milliseconds(1));
            }
            CheckTrue("auditfix-A fd-pressure: pump cycle moves bytes, channels alive",
                      hChan.totalSent > 0 && jChan.totalSent > 0 &&
                      !hChan.dead && !jChan.dead);
            // Blocking wrapper (its internal wait loop) too.
            OnlineSock cs2 = OnlineConnect("127.0.0.1", port, 3000);
            OnlineSock hs2 = OnlineAccept(listener, 3000);
            CheckTrue("auditfix-A fd-pressure: blocking connect+accept past FD_SETSIZE",
                      cs2 >= 1024 && hs2 >= 1024);
            // Refused classification past FD_SETSIZE: the
            // POLLERR readiness must still reach SO_ERROR.
            uint16_t deadPort = 0;
            OnlineSock deadListener = OnlineListen(0, &deadPort);
            OnlineCloseSock(deadListener);
            OnlineConnectResult rr = OnlineConnectResult::LocalError;
            OnlineSock rs = OnlineConnectStart("127.0.0.1",
                                               deadPort, &rr);
            for (int i = 0; i < 200 &&
                            rr == OnlineConnectResult::Pending; i++) {
                rr = OnlineConnectPollOnce(rs);
                if (rr == OnlineConnectResult::Pending)
                    std::this_thread::sleep_for(
                        std::chrono::milliseconds(1));
            }
            CheckTrue("auditfix-A fd-pressure: refused connect classifies Refused",
                      rr == OnlineConnectResult::Refused);
            if (rs != OnlineInvalidSock()) OnlineCloseSock(rs);
            OnlineCloseSock(cs2);
            OnlineCloseSock(hs2);
            OnlineCloseSock(cs);
            OnlineCloseSock(hs);
            OnlineCloseSock(listener);
        }
        for (int fd : filler) close(fd);
    }
#endif

    printf("online: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed;
}
