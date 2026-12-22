// Staunton online - transport implementation. See online_net.h.
#include "online_net.h"
#include <cstring>

#ifdef _WIN32
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

bool OnlineNetInit() {
#ifdef _WIN32
    WSADATA wsa;
    return WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
#else
    return true;
#endif
}

OnlineSock OnlineInvalidSock() {
#ifdef _WIN32
    return INVALID_SOCKET;
#else
    return -1;
#endif
}

static bool SockValid(OnlineSock s) { return s != OnlineInvalidSock(); }

// Checked nonblocking setup (brief 4.3.1, A16): the syscall
// results are verified, never discarded. Seam S4 can force a
// failure of the enable direction.
#ifdef STAUNTON_ONLINE_TESTING
static OnlineTestConnectFaultMode gTestFault =
    OnlineTestConnectFaultMode::NoFault;
static int gTestFaultErr = 0;
static int gTestConnectCalls = 0;
static int gTestStartClosed = 0;
static int gTestSendCap = 0;

void OnlineTestConnectFault(OnlineTestConnectFaultMode mode, int err) {
    gTestFault = mode;
    gTestFaultErr = err;
    gTestConnectCalls = 0;
    gTestStartClosed = 0;
}
int OnlineTestConnectCallCount() { return gTestConnectCalls; }
int OnlineTestConnectStartClosedCount() { return gTestStartClosed; }
void OnlineTestLimitSendBytes(int n) { gTestSendCap = n; }

// Seam S7 state: armed receive-injection span + counters.
static std::vector<uint8_t> gTestInjectSpan;
static bool gTestInjectArmed = false;
static int gTestInjectedFeeds = 0;
static int gTestTailFlushBytes = 0;
void OnlineTestInjectChannelRecv(const std::vector<uint8_t>& span) {
    gTestInjectSpan = span;
    gTestInjectArmed = true;
    gTestInjectedFeeds = 0;
    gTestTailFlushBytes = 0;
}
int OnlineTestInjectedFeedCount() { return gTestInjectedFeeds; }
int OnlineTestTailFlushBytes() { return gTestTailFlushBytes; }
#endif  // STAUNTON_ONLINE_TESTING

#ifdef STAUNTON_ONLINE_TESTING
static bool ConsumeFault(OnlineTestConnectFaultMode mode) {
    if (gTestFault != mode) return false;
    gTestFault = OnlineTestConnectFaultMode::NoFault;
    return true;
}
#endif  // STAUNTON_ONLINE_TESTING

static bool SetNonBlockingChecked(OnlineSock s, bool on) {
#ifdef STAUNTON_ONLINE_TESTING
    if (on && ConsumeFault(OnlineTestConnectFaultMode::SetNonBlockingFail))
        return false;
#endif
#ifdef _WIN32
    u_long mode = on ? 1 : 0;
    return ioctlsocket(s, FIONBIO, &mode) == 0;
#else
    int flags = fcntl(s, F_GETFL, 0);
    if (flags == -1) return false;
    return fcntl(s, F_SETFL,
                 on ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK)) != -1;
#endif
}

OnlineConnectResult OnlineClassifyConnectError(int err, bool windowsCodes) {
    if (windowsCodes) {
        // Documented Winsock numeric values (A10), spelled out
        // so the Windows table is testable on the Linux harness.
        switch (err) {
            case 10061: return OnlineConnectResult::Refused;      // WSAECONNREFUSED
            case 10054: return OnlineConnectResult::Reset;        // WSAECONNRESET
            case 10060: return OnlineConnectResult::Timeout;      // WSAETIMEDOUT
            case 10065: return OnlineConnectResult::Unreachable;  // WSAEHOSTUNREACH
            case 10051: return OnlineConnectResult::Unreachable;  // WSAENETUNREACH
            default:    return OnlineConnectResult::LocalError;
        }
    }
#ifdef _WIN32
    (void)err;  // POSIX table is the Linux harness's; Winsock
                // codes take the windowsCodes branch above
    return OnlineConnectResult::LocalError;
#else
    switch (err) {
        case ECONNREFUSED: return OnlineConnectResult::Refused;
        case ECONNRESET:   return OnlineConnectResult::Reset;
        case ETIMEDOUT:    return OnlineConnectResult::Timeout;
        case EHOSTUNREACH: return OnlineConnectResult::Unreachable;
        case ENETUNREACH:  return OnlineConnectResult::Unreachable;
        default:           return OnlineConnectResult::LocalError;
    }
#endif
}

static int LastSockError() {
#ifdef _WIN32
    return WSAGetLastError();
#else
    return errno;
#endif
}
static bool PlatformWindowsCodes() {
#ifdef _WIN32
    return true;
#else
    return false;
#endif
}

// Single-socket readiness wait (completeness audit 2026-12-22,
// FD_SETSIZE abort): poll()/WSAPoll replace select() at every
// site below, so a socket fd >= FD_SETSIZE (1024) under
// external fd pressure cannot abort the process inside
// glibc's checked FD_SET. The select-era semantics each
// caller classified on are preserved exactly:
//  - timeout is the exact millisecond budget (0 = probe);
//  - an error return leaves LastSockError() meaningful,
//    EINTR/WSAEINTR included (join diagnostics depend on
//    interrupted waits staying Pending, never LocalError);
//  - POLLERR/POLLHUP count as BOTH readable and writable,
//    as select reported error/EOF sockets in readfds,
//    writefds and exceptfds, so the following accept /
//    recv / send / SO_ERROR read decides the outcome -
//    notably a failed nonblocking connect (POLLERR) still
//    reaches the SO_ERROR classification, never Pending;
//  - POLLNVAL (fd not open) maps back to an error return,
//    as select's EBADF did, instead of a ready report;
//  - a negative timeout is an error, as select's negative
//    timeval was EINVAL; poll would otherwise wait forever.
static int PollOne(OnlineSock s, bool wantRead, bool wantWrite,
                   int timeoutMs, bool* readable, bool* writable) {
    *readable = false;
    *writable = false;
    if (timeoutMs < 0) {
#ifdef _WIN32
        WSASetLastError(WSAEINVAL);
#else
        errno = EINVAL;
#endif
        return -1;
    }
#ifdef _WIN32
    WSAPOLLFD pfd{};
    pfd.fd = s;
    pfd.events = short((wantRead ? POLLIN : 0) |
                       (wantWrite ? POLLOUT : 0));
    int n = WSAPoll(&pfd, 1, timeoutMs);
#else
    pollfd pfd{};
    pfd.fd = s;
    pfd.events = short((wantRead ? POLLIN : 0) |
                       (wantWrite ? POLLOUT : 0));
    int n = poll(&pfd, 1, timeoutMs);
#endif
    if (n <= 0) return n;
    if (pfd.revents & POLLNVAL) {
#ifdef _WIN32
        WSASetLastError(WSAENOTSOCK);
#else
        errno = EBADF;
#endif
        return -1;
    }
    *readable = (pfd.revents & (POLLIN | POLLHUP | POLLERR)) != 0;
    *writable = (pfd.revents & (POLLOUT | POLLHUP | POLLERR)) != 0;
    return n;
}

OnlineSock OnlineListen(uint16_t port, uint16_t* boundPort) {
    OnlineSock s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (!SockValid(s)) return OnlineInvalidSock();
#ifdef _WIN32
    // Exclusive bind (Batch 1A review): stale-mapping adoption
    // infers "no live Staunton host owns this port" from a
    // successful bind, so the bind must actually exclude
    // another socket - including one asking for SO_REUSEADDR.
    {
        BOOL excl = TRUE;
        if (setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE,
                       (const char*)&excl, sizeof excl) != 0) {
            // Exclusivity not established: the stale-adoption
            // inference would be unsound, so do not listen.
            OnlineCloseSock(s);
            return OnlineInvalidSock();
        }
    }
#endif
#ifndef _WIN32
    // Linux harness: allow rebinding a port in TIME_WAIT. The
    // Windows build keeps SO_EXCLUSIVEADDRUSE above; the
    // stale-mapping inference is a Windows-host concern.
    { int reuse = 1;
      setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof reuse); }
#endif
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port);
    if (bind(s, (sockaddr*)&addr, sizeof addr) != 0 || listen(s, 4) != 0) {
        OnlineCloseSock(s);
        return OnlineInvalidSock();
    }
    if (boundPort) {
        sockaddr_in got{};
#ifdef _WIN32
        int gl = sizeof got;
#else
        socklen_t gl = sizeof got;
#endif
        if (getsockname(s, (sockaddr*)&got, &gl) == 0)
            *boundPort = ntohs(got.sin_port);
    }
    return s;
}

OnlineSock OnlineAccept(OnlineSock listener, int timeoutMs) {
    // An invalid listener fails closed at once (the select
    // form FD_SET an invalid fd, which was undefined).
    if (!SockValid(listener)) return OnlineInvalidSock();
    bool readable, writable;
    if (PollOne(listener, true, false, timeoutMs,
                &readable, &writable) <= 0 || !readable)
        return OnlineInvalidSock();
    OnlineSock c = accept(listener, nullptr, nullptr);
    return c;
}

OnlineSock OnlineConnectStart(const char* ipv4, uint16_t port,
                              OnlineConnectResult* result) {
    auto fail = [&](OnlineSock s, OnlineConnectResult r) {
        if (SockValid(s)) { OnlineCloseSock(s);
#ifdef STAUNTON_ONLINE_TESTING
            gTestStartClosed++;
#endif
        }
        if (result) *result = r;
        return OnlineInvalidSock();
    };
    OnlineSock s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (!SockValid(s)) {
        if (result) *result = OnlineConnectResult::LocalError;
        return OnlineInvalidSock();
    }
    // Verified nonblocking setup FIRST: if it cannot be
    // established, connect() is never attempted (brief 4.3.1).
    if (!SetNonBlockingChecked(s, true))
        return fail(s, OnlineConnectResult::LocalError);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (inet_pton(AF_INET, ipv4, &addr.sin_addr) != 1)
        return fail(s, OnlineConnectResult::LocalError);
#ifdef STAUNTON_ONLINE_TESTING
    gTestConnectCalls++;
#endif
#ifdef STAUNTON_ONLINE_TESTING
    if (ConsumeFault(OnlineTestConnectFaultMode::ConnectEintrOnce)) {
        // Unexpected initial-connect interruption (A14/A15):
        // not an in-progress signal on a nonblocking socket.
        // The connection state is unknowable, so the socket is
        // closed and never polled - no later SO_ERROR == 0 can
        // be misread as Connected on an unconnected socket.
        return fail(s, OnlineConnectResult::LocalError);
    }
#endif  // STAUNTON_ONLINE_TESTING
    int rc = connect(s, (sockaddr*)&addr, sizeof addr);
    if (rc == 0) {
        // Immediate completion: restore blocking (checked)
        // before handing the socket to the channel layer.
        if (!SetNonBlockingChecked(s, false))
            return fail(s, OnlineConnectResult::LocalError);
        if (result) *result = OnlineConnectResult::Connected;
        return s;
    }
    int err = LastSockError();
#ifdef _WIN32
    bool pending = err == WSAEWOULDBLOCK;
#else
    bool pending = err == EINPROGRESS;
#endif
    if (pending) {
        if (result) *result = OnlineConnectResult::Pending;
        return s;
    }
    // Any other immediate failure - including unexpected
    // EINTR/WSAEINTR, which the mapper leaves unmapped -
    // closes the socket and lands its class (LocalError for
    // interruption: terminal, never retried, never Connected).
    return fail(s, OnlineClassifyConnectError(err, PlatformWindowsCodes()));
}

OnlineConnectResult OnlineConnectPollOnce(OnlineSock s) {
    if (!SockValid(s)) return OnlineConnectResult::LocalError;
#ifdef STAUNTON_ONLINE_TESTING
    if (ConsumeFault(OnlineTestConnectFaultMode::SelectEintrOnce))
        return OnlineConnectResult::Pending;  // interrupted: re-poll
    if (ConsumeFault(OnlineTestConnectFaultMode::SelectFail))
        return OnlineConnectResult::LocalError;
#endif
    bool readable, writable;
    // Writable-or-error readiness (A1): a failed connect
    // reports POLLERR/POLLHUP, PollOne counts it ready, and
    // the SO_ERROR read below classifies it.
    int n = PollOne(s, false, true, 0, &readable, &writable);
    if (n == 0) return OnlineConnectResult::Pending;  // never timeout:
    // timeout is the state machine's deadline decision.
    if (n < 0) {
        int err = LastSockError();
#ifdef _WIN32
        if (err == WSAEINTR) return OnlineConnectResult::Pending;
#else
        if (err == EINTR) return OnlineConnectResult::Pending;
#endif
        return OnlineConnectResult::LocalError;
    }
    int err = 0;
#ifdef STAUNTON_ONLINE_TESTING
    if (gTestFault == OnlineTestConnectFaultMode::SoErrorValue) {
        err = gTestFaultErr;
        gTestFault = OnlineTestConnectFaultMode::NoFault;
    } else if (ConsumeFault(OnlineTestConnectFaultMode::GetsockoptFail)) {
        return OnlineConnectResult::LocalError;
    } else
#endif
    {
#ifdef _WIN32
        int el = sizeof err;
#else
        socklen_t el = sizeof err;
#endif
        if (getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&err, &el) != 0)
            return OnlineConnectResult::LocalError;
    }
    if (err == 0) {
        // Promotion-time restore to blocking, checked: failure
        // lands LocalError rather than handing Pump a socket
        // whose mode is unknown (the caller closes it).
        if (!SetNonBlockingChecked(s, false))
            return OnlineConnectResult::LocalError;
        return OnlineConnectResult::Connected;
    }
    return OnlineClassifyConnectError(err, PlatformWindowsCodes());
}

OnlineSock OnlineConnect(const char* ipv4, uint16_t port, int timeoutMs) {
    // Blocking wrapper over the classifier (UPnP probe + tests):
    // same observable contract as before, with the
    // error-readiness correction benefiting this path too.
    OnlineConnectResult r = OnlineConnectResult::LocalError;
    OnlineSock s = OnlineConnectStart(ipv4, port, &r);
    if (!SockValid(s)) return OnlineInvalidSock();
    if (r == OnlineConnectResult::Connected) return s;
    int waited = 0;
    while (waited < timeoutMs) {
        r = OnlineConnectPollOnce(s);
        if (r == OnlineConnectResult::Connected) return s;
        if (r != OnlineConnectResult::Pending) break;
        int step = timeoutMs - waited;
        if (step > 100) step = 100;
        bool readable, writable;
        int n = PollOne(s, false, true, step, &readable, &writable);
        if (n < 0) {
            int err = LastSockError();
#ifdef _WIN32
            if (err != WSAEINTR) break;
#else
            if (err != EINTR) break;
#endif
        }
        waited += step;
    }
    OnlineCloseSock(s);
    return OnlineInvalidSock();
}

void OnlineCloseSock(OnlineSock s) {
    if (!SockValid(s)) return;
#ifdef _WIN32
    closesocket(s);
#else
    close(s);
#endif
}

bool OnlineChannel::Flush(uint64_t nowMs, int budgetMs) {
    const int step = 10;
    for (int waited = 0;; waited += step) {
        if (pendingOut.empty() && session->OutboxEmpty()) return true;
        if (waited >= budgetMs) return false;
        if (!Pump(nowMs, step))  // session closed mid-drain
            return pendingOut.empty() && session->OutboxEmpty();
    }
}

bool OnlineChannel::Pump(uint64_t nowMs, int timeoutMs) {
    if (dead || !SockValid(sock)) { dead = true; return false; }
    // collect anything the session wants sent
    std::vector<uint8_t> out = session->TakeOutbox();
    pendingOut.insert(pendingOut.end(), out.begin(), out.end());

    bool readable, writable;
    int n = PollOne(sock, true, !pendingOut.empty(), timeoutMs,
                    &readable, &writable);
    if (n < 0) { dead = true; return false; }

    if (n > 0 && writable && !pendingOut.empty()) {
        size_t want = pendingOut.size();
#ifdef STAUNTON_ONLINE_TESTING
        if (gTestSendCap > 0 && want > size_t(gTestSendCap))
            want = size_t(gTestSendCap);  // seam S5 (send phase only)
#endif
        int sent = send(sock, (const char*)pendingOut.data(),
                        int(want), 0);
        if (sent < 0) {
#ifdef _WIN32
            if (WSAGetLastError() != WSAEWOULDBLOCK) { dead = true; return false; }
#else
            if (errno != EAGAIN && errno != EWOULDBLOCK) { dead = true; return false; }
#endif
        } else if (sent > 0) {
            totalSent += uint64_t(sent);
            pendingOut.erase(pendingOut.begin(), pendingOut.begin() + sent);
        }
        // Proof-transmission accounting (brief 4.4.1.1):
        // NoteSent is called ONLY here, immediately after the
        // send phase - never after Feed and never for the tail
        // flush below.
        session->NoteSent(totalSent);
    }
    // Receive input for the ONE shared Feed() below: bytes
    // recv()ed from the socket, or - test builds only, seam
    // S7 - the armed injected span, which becomes the receive
    // input in place of a socket read (after the send phase
    // above, so proof-transmission accounting is unchanged).
    // Both sources funnel through the same Feed() call and
    // the same fatal-Feed handling; there is no second copy.
    uint8_t buf[8192];
    const uint8_t* recvData = nullptr;
    size_t recvLen = 0;
    bool haveRecv = false;
#ifdef STAUNTON_ONLINE_TESTING
    std::vector<uint8_t> injected;
    bool fromInjection = false;
    if (gTestInjectArmed) {
        gTestInjectArmed = false;
        injected = gTestInjectSpan;
        recvData = injected.data();
        recvLen = injected.size();
        haveRecv = true;
        fromInjection = true;
    } else
#endif
    if (n > 0 && readable) {
        int got = recv(sock, (char*)buf, sizeof buf, 0);
        if (got == 0) { dead = true; return false; }  // peer closed
        if (got < 0) {
#ifdef _WIN32
            if (WSAGetLastError() != WSAEWOULDBLOCK) { dead = true; return false; }
#else
            if (errno != EAGAIN && errno != EWOULDBLOCK) { dead = true; return false; }
#endif
        } else {
            recvData = buf;
            recvLen = size_t(got);
            haveRecv = true;
        }
    }
    if (haveRecv) {
#ifdef STAUNTON_ONLINE_TESTING
        if (fromInjection) gTestInjectedFeeds++;
#endif
        if (!session->Feed(recvData, recvLen, nowMs)) {
            // Fatal Feed (either source): session closed;
            // still flush a queued BYE if any. The tail send
            // is never NoteSent-accounted (brief 4.4.1.1).
            std::vector<uint8_t> tail = session->TakeOutbox();
            if (!tail.empty()) {
                int sentTail = send(sock, (const char*)tail.data(),
                                    int(tail.size()), 0);
#ifdef STAUNTON_ONLINE_TESTING
                if (sentTail > 0) gTestTailFlushBytes += sentTail;
#else
                (void)sentTail;
#endif
            }
            dead = true;
            return false;
        }
    }
    return !session->IsClosed();
}
