// Staunton online - game integration manager (Phase B). Owns the
// listener/connection state machine, the UPnP mapping, the
// connect code, and the bridge between OnlineSession events and
// the live game (DoMove, clocks, position history). ui.cpp talks
// to this header only; the protocol/transport layers stay below.
#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>
#include "online_net.h"  // OnlineConnectResult + OnlineEvent (diagnostics)

// Online time controls (protocol START carries this index):
//   0 = None, 1 = 10+0, 2 = 15+10, 3 = 30+0
// Batch 4B (D6): identities are named; the numeric values are
// wire-visible and must never reorder. ONLINE_TC_COUNT is the
// shared compile-time extent the name/definition tables in
// online_game.cpp are checked against.
enum OnlineTcId { ONLINE_TC_NONE = 0, ONLINE_TC_10_0 = 1, ONLINE_TC_15_10 = 2, ONLINE_TC_30_0 = 3, ONLINE_TC_ID_COUNT = 4 };
constexpr int ONLINE_TC_COUNT = ONLINE_TC_ID_COUNT;
extern const char* const kOnlineTcNames[ONLINE_TC_COUNT];

enum class OnlineRole { Off, Host, Joiner };
enum class OnlinePhase {
    Idle, Hosting, PeerWaiting, Connecting, WaitingStart,
    InGame, PeerGone, Failed,
    Finished, // Batch 1D: terminal game; connection state is
              // the orthogonal OnlinePeerState axis, so
              // Finished+Live / +Gone / +Syncing all exist
              // and a reconnect never revives the game
    Count     // Batch 4C (L18): enumeration sentinel
};
// UI-facing status, mapped to bilingual strings by ui.cpp.
enum class OnlineStatus {
    Clear, HostingWait, UpnpFailed, CgnatWarning, PeerWaiting,
    Connecting, WaitingStart, Connected, PeerGone, Reconnecting,
    BadCode, ConnectFailed, AuthFailed, Rejected, Desync, HostEnded,
    ManualForward, AddrMismatch,
    Syncing,        // reconnect authenticated, SYNC/ACK outstanding (1C)
    LegacySession,  // peer's SYNC terminal semantics predate 1C (1C)
    PeerLeft,       // joiner intentionally left: final (1D D4b)
    GameFinished,   // terminal, connected: Leave when ready (1D)
    HostGate,       // public hosting attempted, no usable code yet: the
                    // host screen explains and offers manual/LAN (fix round)
    // Join diagnostics (brief rev6): observation-accurate
    // stage landings, appended before Count. AuthFailed and
    // ConnectFailed above are retained as deprecated fallbacks
    // (Q4 ruling: no renumbering); no classified landing uses
    // them any more.
    NetUnavailable, // local networking initialisation failed
    BadCodeShort,   // code cut off (Stage 0)
    BadCodeSecret,  // secret part malformed (Stage 0)
    BadCodeAddr,    // address part malformed (Stage 0)
    TcpRefused, TcpReset, TcpTimeout, TcpUnreachable, TcpLocalError,
    NoHello,            // TCP made, no valid greeting arrived
    InvalidGreeting,    // greeting arrived but was not valid
    VersionMismatch,    // own CHALLENGE version comparison
    PreProofClosed,     // BYE before proof transmission
    ProofRefused,       // BYE/OB_AUTH after proof transmission
    SlotBusy,           // authenticated OB_REJECTED (Stage 4)
    InvalidHandshakeData, // invalid sign-in data after greeting
    HelloStalled,       // sign-in did not finish
    HostProofInvalid,   // host's FINISH proof did not verify
    LocalSignInError,   // local RNG/HMAC/HKDF/name failure
    Count           // Batch 4C (L18): enumeration sentinel - not a status
};

// Host last-attempt classification (brief 4.4.4): the class of
// the most recent classified attempt outcome, shown on the
// Hosting/PeerWaiting attempt row. None = no classified
// outcome yet this hosting session (the row is absent;
// brief's "None").
enum class OnlineHostAttemptClass {
    NoAttempt,  // not "None": X11 defines that macro
    HostProofRejected,
    HostVersion,
    HostInvalidData,
    HostAttemptDied,
    HostRateLimited,
    HostPendingCap,
    HostSlotBusy,
    HostLocalCrypto,
    Count
};

// Diagnostic classification mappings (brief 4.2/4.4.4), exposed
// so the suite can table-drive every provenance row. The
// manager classifies from provenance, never byeReason alone.
OnlineStatus OnlineJoinerDiagStatus(const OnlineEvent& e);
OnlineHostAttemptClass OnlineHostDiagClass(const OnlineEvent& e);

// Explicit peer-connection states (Batch 1C, D4): replacement
// decisions read THIS, never sessionLive alone - a syncing
// candidate must not be displaced for not being live yet.
enum class OnlinePeerState {
    NoPeer,         // no peer connection (hosting / idle)
    Authenticating, // connection exists, handshake incomplete
    Syncing,        // authenticated, SYNC/ACK cycle outstanding
    Live,           // acknowledged: gameplay may flow
    Gone,           // peer declared gone; reconnectable
    Failed          // desync/legacy/timeout poisoned this generation
};

namespace upnp {
// Why an automatic mapping attempt failed, in terms the
// host screen can explain plainly (fix round, 17 Dec 2026:
// the old surface could only say "the router did not open
// the port", whatever had actually happened). The distinct
// reason rides in OnlineGameState for the gate message and
// the stderr diagnostic; the player wording stays plain.
enum class UpnpFailReason {
    NoFailure,                   // no failure (or not attempted); not named None - X11 defines that macro
    NoGateway,                   // no device answered SSDP discovery
    NoService,                   // a gateway answered but offers no WAN connection service
    ServiceUnusable,             // the service answered but could not be used (description/probe failures)
    ExternalIpUnavailable,       // the router shared no usable public address
    SharedAddress,               // mapped, but the external address is private/shared (CGNAT, double NAT)
    PortOccupied,                // the port is already forwarded to another device
    PortStateUnknown,            // the router's answers could not establish the port's state
    MappingRefused,              // AddPortMapping refused (see fault code)
    MappingRefusedPermanentOnly, // fault 725: permanent leases only - refused by owner policy
    MappingConflict,             // fault 718 with no entry to adopt or use
    RecordUnresolved             // an earlier session's ownership record could not be resolved
};
} // namespace upnp

struct OnlineGameState {
    OnlineRole role = OnlineRole::Off;
    OnlinePhase phase = OnlinePhase::Idle;
    OnlineStatus status = OnlineStatus::Clear;
    bool localIsWhite = true;
    bool peerGone = false;
    bool upnpOk = false;
    bool cgnat = false;
    bool publicMode = true;    // host: the code targets internet
                               // play (false = same-network only)
    std::string peerName;
    std::string connectCode;   // host: the code to share (empty while gated)
    std::string externalIp;    // host: as encoded in the code (the router's
                               // address while gated, for the manual-entry judge)
    // Host gate (fix round): a connect code that cannot work
    // is never presented as ready. codeReady is false from a
    // failed public attempt until the player chooses the
    // manual-IP or same-network path; connectCode stays
    // empty and the host screen explains instead (HostGate).
    bool codeReady = false;
    upnp::UpnpFailReason upnpReason = upnp::UpnpFailReason::NoFailure;
    int upnpFaultCode = 0;     // the SOAP fault behind upnpReason, when one exists
    int port = 51820;
    int tcIndex = ONLINE_TC_10_0; // online TC identity (OnlineTcId)
    int colourChoice = 0;      // host: 0 white, 1 black, 2 random
    bool pauseClocksInMenus = true; // host's rule, governs the
                               // match both sides: true = clocks
                               // freeze while EITHER player is in
                               // Pause/Settings/Graphics/Controls
                               // (menu state is synced over
                               // OM_MENU_STATE), false = they run
                               // through menus. Joiner learns the
                               // rule from START.
    bool peerInMenu = false;   // peer's last OM_MENU_STATE report;
                               // reset whenever the peer connection
                               // generation changes or the peer is
                               // gone (clocks freeze then anyway)
    bool proposalPending = false;  // joiner: a proposal awaits its commit
    bool sessionLive = false;  // host: the peer has confirmed the
                               // state it plays from (START_ACK on a
                               // fresh game, SYNC_ACK on a reconnect);
                               // the host must not move before it
    bool fwdLost = false;      // automatic forwarding was
                               // verified, then lost mid-session:
                               // reconnect may fail (1A round 3)
    bool desynced = false;     // generation-scoped (1C): latched
                               // when a committed move or a SYNC
                               // snapshot fails to apply or verify;
                               // poisons that connection only and
                               // clears when a new generation
                               // authenticates
    OnlinePeerState peerState = OnlinePeerState::NoPeer;
    bool reconnecting = false; // joiner: a reconnect attempt (incl.
                               // its SYNC cycle) is in progress;
                               // duplicate Reconnect is refused
    uint64_t peerGoneSinceMs = 0; // poll clock when PeerGone began
                                  // (0 = not gone); HUD elapsed (D6)
    int connectAttempt = 0;    // join diagnostics: TCP attempt
                               // in progress (1..3), 0 = not in
                               // the TCP stage (handshake/idle)
    int connectAttempts = 0;   // total attempts the machine runs (3)
    OnlineHostAttemptClass hostAttemptClass =
        OnlineHostAttemptClass::NoAttempt;  // last classified attempt
    int hostAttemptsRecorded = 0;      // recorded attempts counter
                                       // (local crypto excluded)
    bool remoteRetired = false; // 1D fix: intentional remote
                                  // Leave retired reconnectability
                                  // but local ownership/presentation
                                  // remain until own Leave. This
                                  // distinguishes a remotely retired
                                  // Failed game (board still owned,
                                  // HUD/pause show HostEnded/PeerLeft)
                                  // from a failed initial connection
                                  // that never owned the game.
};
extern OnlineGameState gOnline;

// Lifecycle (OnlineInit is idempotent). OnlineShutdown is the
// one teardown for every exit route - Leave, Cancel, mode
// switch, window close, process shutdown: idempotent and
// role-independent, it sends BYE, destroys peer/pending/
// listener, removes the UPnP mapping, burns the session secret
// and resets the manager state, whatever role (if any) was
// live. OnlineSessionActive is true from Begin until that
// teardown; the session owns the game for exactly that span
// (Batch 1A contract, audit 10 Dec 2026).
void OnlineInit();
void OnlineShutdown();
bool OnlineSessionActive();

// Batch 1B mutation firewall. While a session owns the game,
// no local-only operation may mutate its board, history,
// clocks or result. The gate sits at the mutation boundary
// (engine.cpp: DoMove/Undo/Restart/ParsePGN/EnterReview),
// not at each shortcut. The session's own mutations - setup,
// commits, SYNC reconstruction - run inside an
// an internal-mutation scope, which is the only allowance.
// That scope type is implementation-private to online_game.cpp
// (1B fix round): no other translation unit can construct the
// allowance, only query the gate.
bool OnlineLocalMutationBlocked();

// Strict dotted-quad IPv4 validation for the manual public-IP
// field (four decimal octets 0-255, nothing else).
bool OnlineValidIpv4(const std::string& s);

// The status shown for a hosting session whose code carries a
// manually entered address (Round 5 review): the address IN THE
// CODE is judged, not the router's - a private/shared manual
// address warns, a UPnP mapping for a DIFFERENT address warns
// differently, an agreeing mapping is ordinary readiness, and
// no mapping means the user forwards the port by hand.
OnlineStatus OnlineManualAddrStatus(bool addrPrivate, bool mapped,
                                    bool addrMatches);

namespace upnp {
// True when the address is NOT globally routable (private,
// loopback, CGNAT shared space, link-local, documentation,
// benchmarking, multicast, reserved). Exposed for the suite.
bool IpIsPrivateOrShared(const std::string& ip);

// Strict dotted-quad parser: exactly four decimal octets,
// each 0-255, no trailing characters. Exposed for the suite.
bool ParseIpv4Strict(const std::string& ip, unsigned octets[4]);

// The three outcomes of asking the router about one exact
// mapping (Round 6 review). NotFound is claimed only for the
// recognised UPnP fault 714 (NoSuchEntryInArray); everything
// else that is not a parseable entry is Unknown, and Unknown
// never authorises adding or deleting anything.
enum class MappingQuery { Found, NotFound, Unknown };

// Parses a GetSpecificPortMappingEntry response body into the
// internal client/port/description it names. Exposed for the
// test suite, together with the classifier below.
bool ParseSpecificMappingEntry(const std::string& body,
                               std::string& clientOut, int& portOut,
                               std::string& descOut,
                               bool* enabledOut = nullptr);
MappingQuery ClassifySpecificEntry(bool answered, bool ok, int faultCode,
                                   const std::string& body,
                                   std::string& clientOut, int& portOut,
                                   std::string& descOut,
                                   bool* enabledOut = nullptr);

// One discovered WAN connection service.
// connectionDeviceId is the mapping-table identity. It
// is non-empty ONLY when the service sits in the
// serviceList of a device whose deviceType is the
// canonical urn:schemas-upnp-org:device:
// WANConnectionDevice:<n> (numeric version, delta-4)
// and that device has a determinable UDN - then it is
// that UDN. A port mapping configures forwarding on the
// external interface of its particular
// WANConnectionDevice (WANIPConnection spec), so two
// candidates share a mapping table ONLY when their
// non-empty connectionDeviceIds are equal. The root
// gateway UDN (rootDeviceId, diagnostics only) proves
// nothing: one root can host several WANConnectionDevice
// instances (two ISPs, two DSL PVCs), each with its own
// table. The distinction is load-bearing for
// ownership-record resolution (ChatGPT delta-2/delta-3
// rounds): a NotFound from another connection device's
// endpoint proves nothing about a mapping this device
// may have created. An empty connectionDeviceId -
// service under the root or a WANDevice, outside any
// serviceList, deviceType missing or different, UDN
// undeterminable - never proves a shared table.
// Entity references (delta-5 round): captured text is
// decoded only where no DTD is needed - the five
// predefined entities and numeric character references.
// A DTD-declared named entity, a bare '&', or an invalid
// numeric reference leaves its field unresolved: an
// unresolved UDN or deviceType yields an empty identity
// (two descriptions could spell the same "&connection;"
// for different UUIDs), an unresolved serviceType is
// not a recognised WAN service, and an unresolved
// controlURL (controlUrlUnresolved) keeps an empty
// identity and never reaches the mapping/claim path.
// CDATA is literal character data and is never
// reference-decoded.
struct UpnpCandidate {
    std::string controlUrl;
    std::string serviceType;
    std::string connectionDeviceId;
    std::string rootDeviceId; // diagnostics only; never a table proof
    bool controlUrlUnresolved = false; // controlURL (or its
                                       // URLBase) carried an
                                       // unresolved reference:
                                       // probe-only, never claimed
};

// The mapping-creation core against a discovered control URL,
// and whether an ownership record (confirmed or provisional)
// is currently held. Exposed for the suite's fake-router
// regression test of the lost-creation-response path.
bool AddMappingAt(const std::string& controlUrl, const std::string& serviceType,
                  int port, bool& ownedOut, const std::string& marker);
// The same core with the failure reason and SOAP fault code
// reported (fix round): the host gate explains from these.
// connectionDeviceId is the mapping-table identity of
// the WANConnectionDevice this endpoint belongs to; an
// outstanding ownership record is resolved against its
// RECORDED endpoint first, and against this endpoint only
// when it is that endpoint or shares the record's
// connectionDeviceId (same mapping table).
bool AddMappingAtEx(const std::string& controlUrl, const std::string& serviceType,
                    const std::string& connectionDeviceId,
                    int port, bool& ownedOut, const std::string& marker,
                    UpnpFailReason& reasonOut, int& faultOut);
// Candidate iteration over an already-discovered candidate
// list (AddMappingEx is discovery + this). Exposed so the
// suite can drive two fake gateways through the real loop.
// If a candidate attempt fails while an ownership record
// remains active (an ambiguous creation the router may have
// applied), iteration STOPS: the record is preserved for
// verified cleanup against its own endpoint, and no
// replacement Add is attempted on another candidate.
bool AddMappingCandidatesEx(const std::vector<UpnpCandidate>& candidates,
                            int port, std::string& externalIp,
                            bool& ownedOut, const std::string& marker,
                            UpnpFailReason& reasonOut, int& faultOut);
// Discovery + candidate iteration + mapping, with the
// failure reason reported. AddMapping is the reason-free
// wrapper kept for older callers.
bool AddMappingEx(int port, std::string& externalIp, bool& ownedOut,
                  const std::string& marker,
                  UpnpFailReason& reasonOut, int& faultOut);
bool AddMapping(int port, std::string& externalIp, bool& ownedOut,
                const std::string& marker);
// A stable diagnostic name for a failure reason (stderr logs).
const char* UpnpReasonName(UpnpFailReason r);
// Description-parsing seams, exposed for the suite: extract
// every WAN connection service a gateway description
// offers, resolving relative control URLs against the
// description's URLBase or its own URL. The description
// is read by a bounded XML tokenizer (comments, CDATA,
// processing instructions and DOCTYPEs are lexed as
// what they are, never as markup), nesting is strict
// (a close must match the innermost open element; a
// mismatch or malformed close stops the walk, delta-4
// round), and a service earns
// a non-empty mapping-table identity only inside the
// serviceList of a verified WANConnectionDevice with a
// determinable UDN (delta-3 round). Captured text
// decodes only DTD-free references (the five predefined
// entities and numeric character references); any other
// reference leaves its field unresolved and fails
// closed (delta-5 round). CDATA stays literal. And
// pull the LOCATION out of one SSDP response.
bool ParseDescriptionServices(const std::string& desc, const std::string& location,
                              std::vector<UpnpCandidate>& out);
// The ROOT gateway device's UDN from its description:
// the UDN of the first <device> element, read through
// the same tokenizer (a commented-out UDN names
// nothing). Diagnostics only: a root UDN never proves
// two endpoints share a mapping table. Empty when the
// root device carries none.
std::string ParseDescriptionDeviceId(const std::string& desc);
bool ExtractSsdpLocation(const std::string& resp, std::string& locationOut);
bool RemoveMapping();
bool MappingRecordActive();
void MarkPendingCleanup();
bool ConsumeMappingLost();
bool ConsumeMappingRestored(); // a lost mapping verified again (1B carry-forward)
// Finite-lease renewal, driven from OnlinePoll's clock
// (Batch 1A). Renewal happens only while entitled - an
// active host session holding its listener - and only after
// the entry is re-verified as still ours. A mapping whose
// teardown removal failed is pending cleanup: it is retried
// for removal with backoff, never renewed, so the finite
// lease can actually expire it.
void RenewMappingIfDue(uint64_t nowMs, bool entitled);
void RetryPendingRemoval(uint64_t nowMs);
} // namespace upnp

// Host flow. OnlineHostBegin creates the session secret, opens
// the listener and, for public play, attempts the UPnP mapping
// (short timeouts; a failure never blocks hosting). The address
// encoded in the connect code follows Brief v3: LAN mode uses
// the local address and skips UPnP entirely; public mode uses a
// manually entered public IP when one is given, else the UPnP
// external address. Fix round (17 Dec 2026): when public mode
// has neither a manual address nor a confirmed mapping with a
// globally routable external address, NO code is presented -
// the session sits in the host gate (codeReady false, status
// HostGate, upnpReason saying why) until the player picks
// OnlineHostSetManualIp or OnlineHostChooseLan. The listener
// stays open while gated; the code (and its secret) is simply
// never shown, so no peer can authenticate against a code
// that was never shared. Address choice is independent of
// forwarding method: the forward-it-yourself status is shown
// only when a manual address is used AND no UPnP mapping was
// created. Invalid arguments (port outside 1024-65535, bad
// colour/time-control index, an invalid nonempty manual
// address) are rejected. Returns false on invalid arguments
// or when the listener itself cannot be opened.
bool OnlineHostBegin(int colourChoice, int tcIndex, int port,
                     bool publicMode, const std::string& manualIp,
                     bool pauseClocksInMenus = true);
// The gate's two exits (fix round). Both require a hosting
// session still gated (role Host, phase Hosting, !codeReady)
// and return false otherwise. ChooseLan builds the
// same-network code (publicMode false; the UI labels it
// same-network only). SetManualIp validates the address and
// builds the code from it, judged by OnlineManualAddrStatus
// exactly as a manual address at Begin is.
bool OnlineHostChooseLan();
bool OnlineHostSetManualIp(const std::string& ip);
void OnlineHostCancel();              // stop hosting / end the session
void OnlineHostStartGame();           // the Start button (PeerWaiting)
void OnlineHostRejectPeer();          // the Reject button (PeerWaiting)

// Joiner flow. The code is "IP:PORT#SECRET" (IPv4). The name is
// the display name sent in HELLO_PROOF.
bool OnlineJoinBegin(const std::string& code, const std::string& name);
void OnlineJoinCancel();
void OnlineReconnect();               // PeerGone -> rejoin with lastKnownPly

// Per-frame service: accepts, pumps channels, enforces the
// pending-connection limits, and applies session events to the
// game. Call from the game's tick with a monotonic millisecond
// clock.
void OnlinePoll(uint64_t nowMs);

// Move routing for the input path. OnlineActive() is true while
// an online game is playable/recoverable (InGame, PeerGone or
// Finished). It deliberately excludes Failed: a remotely retired
// unfinished game is Failed+remoteRetired - gameplay is over but
// local ownership (OnlineSessionActive, the 1B firewall, held
// preferences) persists until the local player's own Leave, while
// a failed initial connection is Failed without remoteRetired and
// never owned the board (1D fix round).
// OnlineHumanTurn()
// is true when the local player may move right now.
// OnlineLocalMove consumes a human move attempt: the host
// validates, commits and applies it; the joiner proposes it and
// applies it when the commit returns. Returns true when the
// online layer took the move (the caller must not apply it too).
bool OnlineActive();
bool OnlineHumanTurn();
bool OnlineLocalMove(int from, int to, int promo);

// Local player's game-ending actions, routed online when
// active. False = refused BEFORE any local state changed
// (Batch 1C, D7): a disconnected joiner's resign/draw, and
// draw actions with no live peer, never record locally. The
// one asymmetry: a disconnected HOST's resignation is an
// authoritative terminal action - recorded with the host's
// own colour, retained without a peer, and carried in the
// next terminal SYNC. It is an explicitly permitted Online
// operation; the 1B firewall is not weakened for it.
bool OnlineLocalResign();
bool OnlineLocalDrawOffer();
bool OnlineLocalDrawAnswer(bool accept);

// The host's authoritative clocks in milliseconds, for commits
// and PONG snapshots.
void OnlineClocksMs(uint32_t& whiteMs, uint32_t& blackMs);

// Clipboard (Windows implementation; a no-op pair elsewhere).
bool OnlineClipboardSet(const std::string& text);
bool OnlineClipboardGet(std::string& out);

#ifdef STAUNTON_ONLINE_TESTING
// Test hook: skip UPnP (headless match driver).
void OnlineTestDisableUpnp();

// Test hook (fix round): force the UPnP attempt's outcome
// at OnlineHostBegin - mapped with the given external
// address, or failed with the given reason/fault - so the
// host gate's branches are testable without a router.
// Pass mapped=false with reason None to clear the force.
void OnlineTestForceUpnp(bool mapped, const std::string& externalIp,
                         upnp::UpnpFailReason reason, int faultCode);

// Test hook: drop the peer connection abruptly (no BYE), as a
// crash or a pulled cable would. The local phase becomes
// PeerGone; OnlineReconnect() rejoins.
void OnlineTestDropConnection();

// Test hook (1C generation isolation): deliver a synthetic
// Closed event stamped with a stale generation, as an old
// worker's queued event would arrive after promotion. It must
// be discarded without touching board, clocks or status.
void OnlineTestInjectStaleEvent();

// Test hooks (1C fix round, retained tuple; 1D seam cleanup):
// retain the current (generation, Closed event) ONLY - no
// session pointer, dangling or otherwise - replace the peer,
// then deliver the retained pair; the generation guard itself
// must discard it whole.
void OnlineTestRetainPeerEvent();
void OnlineTestDeliverRetainedPeerEvent();

// Join-diagnostics test seams (brief section 6, S1/S2/S6).
// S1: script the connect machine's per-attempt outcomes
// (terminal class + completion delay in Poll time; a Pending
// entry never completes, so the attempt deadline decides).
// A scripted Connected materialises a real connection to the
// join target, so the handshake proceeds over a real socket.
// Clearing restores real sockets for every attempt.
struct OnlineTestConnectStep {
    OnlineConnectResult result;
    uint64_t delayMs = 0;
};
void OnlineTestSetConnectScript(const std::vector<OnlineTestConnectStep>& steps);
void OnlineTestClearConnectScript();
int OnlineTestConnectScriptStarts();   // scripted attempts started
bool OnlineTestConnectMachineActive();
// S2: force the OUTCOME of network initialisation - OnlineInit
// consults the override in place of OnlineNetInit's result,
// so gNetReady becomes false through the real init path.
void OnlineTestSetNetInitResult(bool ready);
void OnlineTestClearNetInitResult();
int OnlineTestNetInitCallCount();
// S6: feed one caller-supplied span to the manager's joiner
// session in exactly one Feed() call, then run the manager's
// actual event drain + closed-session cleanup. Returns the
// Feed call count (1, or 0 with no peer session).
int OnlineTestFeedJoinerSpan(const std::vector<uint8_t>& bytes);
// Extra seam (host/joiner RNG origins, T-HOST-2/T-JOIN-13):
// make the manager's GameRng fail once, after the given number
// of successful calls (host Begin consumes two for the session
// parameters before BeginHost's challenge RNG).
void OnlineTestFailGameRngAfter(int successes);
#endif  // STAUNTON_ONLINE_TESTING
