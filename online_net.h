// Staunton online - transport layer (Phase A). Thin cross-platform
// socket wrapper feeding an OnlineSession: Winsock2 on Windows,
// BSD sockets elsewhere (the harness loopback test runs the same
// code on Linux). The listener lifecycle follows Brief v3: bind
// once, keep the socket, report the actual bound port.
#pragma once
#include <cstdint>
#include <vector>
#include "online_proto.h"

#ifdef _WIN32
// WSAPoll (used by online_net.cpp) is declared for
// _WIN32_WINNT >= 0x0600 (Vista) and exported by ws2_32.dll
// since Vista; raise the floor before winsock2.h sees it.
// Assumption: the game already requires Vista-or-later
// Windows (Winsock2 + CNG crypto); no XP target exists.
#if !defined(_WIN32_WINNT) || _WIN32_WINNT < 0x0600
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#include <winsock2.h>
typedef SOCKET OnlineSock;
#else
typedef int OnlineSock;
#endif

bool OnlineNetInit();          // WSAStartup on Windows; no-op else
OnlineSock OnlineInvalidSock();

// Bind + listen on an IPv4 port (0 = ephemeral). Returns the
// listening socket or the invalid value; boundPort receives the
// actual port.
OnlineSock OnlineListen(uint16_t port, uint16_t* boundPort);

// Accept one connection, waiting up to timeoutMs.
OnlineSock OnlineAccept(OnlineSock listener, int timeoutMs);

// Connect to an IPv4 address ("127.0.0.1" form) and port.
// Blocking wrapper over the classifier below (UPnP probe and
// tests); its observable contract is unchanged.
OnlineSock OnlineConnect(const char* ipv4, uint16_t port, int timeoutMs);

// ---- join-diagnostics transport classifier (brief 4.3.1) ----
// Every connect outcome is a named result class; a local
// failure (socket creation, poll error, getsockopt failure)
// is never dressed up as a remote condition.
enum class OnlineConnectResult {
    Pending,       // still in progress (poll again)
    Connected,
    Refused,       // actively refused (ECONNREFUSED/WSAECONNREFUSED)
    Reset,         // connection reset during connect
                   // (ECONNRESET/WSAECONNRESET) - a different
                   // observation from an active refusal
    Timeout,       // deadline expired with no completion
    Unreachable,   // host/network unreachable reported by the stack
    LocalError     // local failure, not a remote condition
};

// Pure error-code -> class mapping (unit-testable on any
// platform: windowsCodes selects the Winsock numeric table).
OnlineConnectResult OnlineClassifyConnectError(int err, bool windowsCodes);

// Start a nonblocking connect. Returns the socket (caller owns
// it; *result Pending or Connected) or OnlineInvalidSock()
// with *result set to a terminal class (socket already closed
// in that case). Nonblocking setup is verified before
// connect() is attempted; an unverified-blocking socket would
// void the no-blocking-UI guarantee.
OnlineSock OnlineConnectStart(const char* ipv4, uint16_t port,
                              OnlineConnectResult* result);
// Poll completion once (zero-timeout poll/WSAPoll for
// writability; a failed nonblocking connect reports
// POLLERR/POLLHUP, which counts as ready so the SO_ERROR
// read below classifies it). Terminal classes are final; the caller
// closes the socket on any terminal non-Connected. On
// Connected the socket has been restored to blocking mode
// (checked); restore failure is LocalError.
OnlineConnectResult OnlineConnectPollOnce(OnlineSock s);

#ifdef STAUNTON_ONLINE_TESTING
// Test seam S4 (brief section 6): wrapper-layer fault
// injection for syscall-path failures, which are not error
// codes and so cannot be fed to the pure mapper. Each armed
// fault is consumed by the next wrapper call it applies to.
enum class OnlineTestConnectFaultMode {
    NoFault, SelectFail, SelectEintrOnce, GetsockoptFail,
    SoErrorValue, ConnectEintrOnce, SetNonBlockingFail
};
void OnlineTestConnectFault(OnlineTestConnectFaultMode mode, int err = 0);
// Seam counters, reset by every OnlineTestConnectFault call:
// connect() calls made by OnlineConnectStart, and sockets it
// closed on a terminal start outcome.
int OnlineTestConnectCallCount();
int OnlineTestConnectStartClosedCount();

// Test seam S5: cap the bytes each send() in Pump's send phase
// may accept (0 = unlimited, the production behaviour), making
// partial proof-frame transmission deterministic on loopback.
// The tail flush is not capped (it carries no proof bytes in
// the fixture that needs this; brief T-JOIN-23).
void OnlineTestLimitSendBytes(int n);

// Test seam S7 (delta-1; shared path delta-2): deterministic
// channel-level receive injection. The armed span becomes
// Pump's receive input AFTER the send phase, in place of a
// socket read, and funnels through the same single Feed()
// call and fatal-Feed/tail-flush handling as socket-received
// bytes - no socket race, no TCP batching luck, no duplicate
// handler. Arming resets the counters below.
void OnlineTestInjectChannelRecv(const std::vector<uint8_t>& span);
int OnlineTestInjectedFeedCount();   // Feed() calls from injection
int OnlineTestTailFlushBytes();      // bytes sent by tail flush
#endif  // STAUNTON_ONLINE_TESTING

void OnlineCloseSock(OnlineSock s);

// A channel binds a connected socket to a session and moves bytes
// both ways with partial-write/partial-read handling.
struct OnlineChannel {
    OnlineSock sock;
    OnlineSession* session;
    std::vector<uint8_t> pendingOut;
    bool dead = false;
    // Cumulative bytes handed to the socket in Pump's send
    // phase only (brief 4.4.1.1) - never the tail flush. Feeds
    // OnlineSession::NoteSent for proof-transmission accounting.
    uint64_t totalSent = 0;

    // Service the channel for up to timeoutMs. Returns false when
    // the channel is finished (session closed or socket error).
    bool Pump(uint64_t nowMs, int timeoutMs);

    // Defined drain for shutdown: keep servicing sends until the
    // session's outbox and the pending buffer are both empty, or
    // the budget runs out. Returns true iff everything queued was
    // handed to the socket. A caller closing a channel with an
    // authoritative message queued Flushes first, so a commit is
    // never silently dropped by shutdown.
    bool Flush(uint64_t nowMs, int budgetMs);
};
