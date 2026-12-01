// Staunton - shared header: platform, types, globals, prototypes.
// Split from the single-file build in v1.23; see DEVLOG.
#pragma once

// =====================================================================
#ifdef _WIN32
#include <windows.h>
#endif
#include <GL/glut.h>
#ifndef _WIN32
#include <GL/glx.h> // glXGetProcAddress for the Rich renderer (v1.20)
#endif
#ifndef GL_MULTISAMPLE
#define GL_MULTISAMPLE 0x809D // ARB multisample token; the 1.1-era headers omit it
#endif
// GL 2.0 tokens for the Rich renderer (v1.20.1): the same 1.1-era
// headers omit these too; the values are the spec constants, so
// defining them when absent is exact on every implementation.
#ifndef GL_TEXTURE0
#define GL_TEXTURE0 0x84C0
#endif
#ifndef GL_TEXTURE1
#define GL_TEXTURE1 0x84C1
#endif
#ifndef GL_TEXTURE2
#define GL_TEXTURE2 0x84C2
#endif
#ifndef GL_TEXTURE3
#define GL_TEXTURE3 0x84C3
#endif
#ifndef GL_TEXTURE4
#define GL_TEXTURE4 0x84C4
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#ifndef GL_VERTEX_SHADER
#define GL_VERTEX_SHADER 0x8B31
#endif
#ifndef GL_FRAGMENT_SHADER
#define GL_FRAGMENT_SHADER 0x8B30
#endif
#ifndef GL_COMPILE_STATUS
#define GL_COMPILE_STATUS 0x8B81
#endif
#ifndef GL_LINK_STATUS
#define GL_LINK_STATUS 0x8B82
#endif

#include <math.h>
#include <string>
#include <map>
#include <vector>
#include <array>
#include <fstream>
#include <sstream>
#include <atomic>
#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <sys/stat.h>
using namespace std;

#define STAUNTON_VERSION "v1.91"
const int PAWN = 1, KNIGHT = 2, BISHOP = 3, ROOK = 4, QUEEN = 5, KING = 6;


// ------------------------------ types ------------------------------
struct Settings {
    int musicVol = 35;
    int musicTrack = 0; // v1.91: the menu music switcher's track index (the audio.cpp track table); clamped to [0, MusicTrackCount()-1] at load; written only after a successful switch
    bool musicAuto = true; // v1.91: auto-play rotation (owner's ask, on by default) - advance to the next track every 3 minutes; toggled from the switcher's caption / the A key
    int sfxVol = 100;
    int shadows = 1;  // 0 off, 1 low, 2 high
    bool anim = true;
    int camSpeed = 1; // 0 slow, 1 normal, 2 fast
    int scene = 0;    // index into SCENES (rendering section)
    int quality = 2;  // 0 Low, 1 Medium, 2 High (Graphics tab)
    bool perf = false; // performance overlay (Graphics tab)
    bool fullscreen = false; // start fullscreen (Graphics tab / F11)
    bool panel = true; // info side plate expanded (Tab toggles, v1.17.1)
    bool uianim = true; // v1.89 (UI remake Phase 4): UI animations - entrance fades, arrow nudge/pop, promotion spin/hover ease, menu camera drift. Default On so settings files written before v1.89 keep animations
    bool cine = false; // cinematic camera (Graphics tab / V, v1.18)
    bool rich = false; // Rich renderer: per-pixel PBR-ish lighting (Graphics tab, v1.20)
    int sceneshadow = 1; // scene shadow map on/off, its own switch (Graphics tab, v1.33)
    int mapsize = 2048;  // shadow map resolution: 512 / 1024 / 2048 / 4096 (Graphics tab, v1.33; 4096 added v1.73)
    int studymap = 1;    // v1.44 (S2): in Rich, the Study's furniture shadows come from the shadow map (1) or the v1.42.3 stencil pass (0) - an A/B switch kept until the map passes the owner's motion gate
    int snapmode = -1;   // v1.44 (S2): texel-snap investigation key: -1 = the config table's policy, 0 = unsnapped, 1 = snapped, 2 = snapped + sub-texel sampling correction
    int perftiming = 0;  // v1.48.1: per-pass GPU profiler gate (settings.txt only, no menu row): 0 = off - every profiler entry point returns on this one test and no timer query is ever issued
    int bench = 0;       // v1.66: deterministic benchmark request (settings.txt only, no menu row): one-shot - a 1 is latched at startup, immediately consumed back to 0 on disk and verified, and that one launch runs the fixed benchmark (all four scenes, fixed camera, frozen scene-animation clock, uncapped) and writes benchlog.csv. 0 = the game starts exactly as before
    int benchmatrix = 0; // v1.77: settings-audit matrix request (settings.txt only, alongside bench=1): one-shot like bench - the run cycles the audit's graphics configurations itself (see BenchMatrix in main.cpp) instead of measuring only the launched configuration. Consumed and cleared with the bench flag
    char benchlabel[64] = ""; // v1.66.1: the benchmark's build label (settings.txt only): written into benchlog.csv so two builds of the same version (e.g. an A/B pair) can be told apart - set benchlabel=v1.66.1-gate before a run batch. Empty = the CSV falls back to the version string. Persists like any other setting
    int fpscap = 0;      // v1.63: frame-rate cap: 0 = 60, 1 = 120, 2 = unlimited (Graphics tab). The render gate lives in DisplayAll; the 16 ms logic timer is not the only redisplay source (mouse motion posts its own), so without a gate the rate runs away while the camera moves
    int post = 1;        // v1.64: HDR post processing (Graphics tab): 1 = the Rich world renders into a float target and is finished by one composite (bloom, the same ACES curve, gamma, vignette) plus an FXAA pass; 0 = Rich draws straight to the screen exactly as v1.63 did. Rich-only; Classic never engages it, and any init failure falls back to the direct Rich path silently
    int hdrmsaa = 4;     // v1.69: HDR MSAA sample count (0/2/4) - the world renders into a multisample HDR target and resolves into the post texture before the composite. 4 is the PROVISIONAL default for the review build; the shipped default is decided at the acceptance gate. Rich + Post only; persisted
    int fxaa = 1;        // v1.69.1: the FXAA pass switch (Graphics row) - the owner's ask: comparing MSAA with and without FXAA must not need an environment variable. The STAUNTON_FXAA=0 diagnostic kill still overrides it. Rich + Post only; persisted
    int aniso = 8;       // v1.70: anisotropic filtering REQUESTED value (1 = off, 2/4/8) - the hardware may honour less; the effective value is computed from capability and never written back over the request. Both renderers (shared texture loaders); persisted
    int boarddetail = 1; // v1.71 (Stage 3): the generated wood detail normal on the board (Rich only; v1.71.1: board only - on the frame it moired; the ARM grain roughness covers both and is NOT toggled by this); persisted
    int autopreset = 0;  // v1.81: 1 = the active preset state is Recommended (picked on the Preset row, or applied by the first run); cleared the moment a bundled option's value actually changes by hand - never by the game itself after that first application
    int rectier = 0;     // v1.81: the tier RecommendTier() last resolved to (0 Low .. 3 Very High) - meaningful only while autopreset is 1; persisted so the Recommended label survives restarts without re-guessing the hardware
    int resw = 0;        // v1.82: the resolution preference - (0,0) = Native; validated at load as an exact ladder pair (RES_LADDER), anything else resolves to Native for the session. A preference is NOT an applied mode and NOT a confirmation (the plan's three distinct concepts)
    int resh = 0;        // v1.82: see resw
    int confw = 0;       // v1.82: the fullscreen confirmation record - the mode the user accepted: dimensions...
    int confh = 0;       // v1.82: ...height
    int confbpp = 0;     // v1.82: ...bit depth
    int confrate = 0;    // v1.82: ...and rate identity: >0 = that many Hz, -1 = the hardware-default option was the accepted one, 0 = no record
    string confmon;      // v1.82: ...on this physical monitor (its device-interface name, from the two-level EnumDisplayDevicesA); empty = no record. Compared complete and exact - a truncated or missing identity means confirmation required
    int culltight = 0;   // v1.49: tight-cascade caster culling (a Graphics option since v1.50.1, unlabelled in v1.55): 0 = off (the default) - the tight map receives every caster, exactly as before; 1 = casters certainly outside the tight frustum are skipped in the tight passes only. Pixel-identical either way; it only avoids drawing what the tight map cannot see
    // v1.55: the scene-0 shadow-map cache (v1.50) is no longer a setting - it is simply how scene 0 renders, so its field is gone; the v1.54 quantised shadow camera was rejected at its motion gate and is removed entirely
};
struct GameState {
    int b[64];
    bool wt;
    int castling;     // bits: 1 WK, 2 WQ, 4 BK, 8 BQ
    int ep;
    int half;
    float wc, bc;
};
struct Move {
    int from, to;
    int promo;
    bool isEP;
    bool isCastleK, isCastleQ;
};
struct AnimState {
    bool active = false;
    int code = 0;
    int from = -1, to = -1;
    int capturedCode = 0;
    int capturedSq = -1;
    bool castle = false;
    int rookFrom = -1, rookTo = -1, rookCode = 0;
    float t = 0.0f, dur = 0.3f, hop = 0.2f;
};
struct CapFlight {
    bool active = false;
    int code = 0;
    float sx = 0, sz = 0, tx = 0, tz = 0;
    float t = 0.0f, dur = 0.6f;
};
struct TimeControl { const char* name; float base; float inc; };
struct Theme { const char* name; float light[3]; float dark[3]; float frame[3]; float coord[3]; };
enum UiState { UI_MENU, UI_CONTROLS, UI_GAME, UI_SETTINGS, UI_GRAPHICS, UI_TESTS }; // v1.51: UI_TESTS added
typedef GLuint (*PFNCREATESHADER)(GLenum);
typedef void (*PFNSHADERSOURCE)(GLuint, GLsizei, const char* const*, const GLint*);
typedef void (*PFNCOMPILESHADER)(GLuint);
typedef void (*PFNGETSHADERIV)(GLuint, GLenum, GLint*);
typedef void (*PFNGETSHADERINFOLOG)(GLuint, GLsizei, GLsizei*, char*);
typedef GLuint (*PFNCREATEPROGRAM)(void);
typedef void (*PFNATTACHSHADER)(GLuint, GLuint);
typedef void (*PFNLINKPROGRAM)(GLuint);
typedef void (*PFNGETPROGRAMIV)(GLuint, GLenum, GLint*);
typedef void (*PFNUSEPROGRAM)(GLuint);
typedef GLint (*PFNGETUNIFORMLOC)(GLuint, const char*);
typedef void (*PFNUNIFORM1I)(GLint, GLint);
typedef void (*PFNUNIFORM1F)(GLint, GLfloat);
typedef void (*PFNUNIFORM2F)(GLint, GLfloat, GLfloat);
typedef void (*PFNUNIFORM3F)(GLint, GLfloat, GLfloat, GLfloat);
typedef void (*PFNUNIFORMMATRIX3FV)(GLint, GLsizei, GLboolean, const GLfloat*);
typedef void (*PFNUNIFORMMATRIX4FV)(GLint, GLsizei, GLboolean, const GLfloat*);
typedef void (*PFNACTIVETEX)(GLenum);
typedef void (*PFNDELETESHADER)(GLuint);   // v1.61: init-failure cleanup
typedef void (*PFNDELETEPROGRAM)(GLuint);  // v1.61
struct ObjCorner { float px, py, pz, nx, ny, nz, tu, tv; };
struct ObjCacheHdr { char magic[4]; unsigned ver; long long objSize; long long objMtime; unsigned corners; unsigned recSize; }; // v1.61 (audit): recSize = sizeof(ObjCorner) at write time, so a cache written by a build with a different record layout is rejected instead of silently misread; ver bumped to 2 for the new field
struct RoomGroup { GLuint list; GLuint tex; GLuint texNor; GLuint texArm; float kd[3]; };
struct RoomModel { vector<RoomGroup> groups; bool ok; float h; float minY; float cx; float cz; float bc[3]; float br; vector<float> hullPts; }; // v1.49: bc/br = the local bounding sphere (centre + radius) from the parsed extents, for tight-cascade caster culling; v1.90.3: hullPts = marker-pass support points (model space), filled by LoadRoomModel
struct SceneDef {
    const char* name;
    float bg[3];
    float lightPos[3];
    float lightCol[3];
    float amb[3];
    float fogCol[3];
    float fogDensity; // 0 = no fog
    int kind;         // 0 none, 1 study, 2 garden, 3 midnight
};
struct LiveScene {
    float lightPos[3], lightCol[3], amb[3], bg[3], fogCol[3];
};

// ------------------------------ globals ------------------------------
extern int perfFrames;
extern int perfWindowStart;
extern int perfLastFrameMs;
extern int perfWorstMs;
extern int perfWorstShown;
extern float perfFps;
extern int aiThinkMs;
extern Settings settings;
extern bool fullscreenOn;
extern int savedWinX;
extern int savedWinY;
extern int savedWinW;
extern int savedWinH;
extern bool musicOn;
extern GameState state;
extern vector<GameState> undoStack;
extern vector<string> positionHistory;
extern vector<string> moveLog;
extern vector<string> coordHistory;
extern vector<Move> currentLegal;
extern bool gameOver;
extern string gameResult;
extern bool started;
extern string statusText;
extern int selectedFrom;
extern int hoverSq;
extern int lastMoveFrom;
extern int lastMoveTo;
extern bool promoPending;
extern int promoFrom;
extern int promoTo;
extern bool aiEnabled;
extern bool aiPlaysWhite;
extern int aiLevel;
extern bool aiPending;
extern bool aiAfterAnim;
extern float aiWait;
extern AnimState anim;
extern CapFlight capFlight;
extern unsigned long long g_c0HitsTotal, g_c0MissTotal; // v1.50.1: scene-0 cache session totals (scenes.cpp), read by the perf overlay
extern int g_c0LastMiss; // v1.50.1: the latest cache-miss reason code, -1 = none yet
extern unsigned long long g_c0MissWhy[6]; // v1.51: cumulative per-reason cache misses (scenes.cpp) - the self-test driver's evidence
extern unsigned long long g_cullTestedTotal, g_cullSkippedTotal; // v1.51: culling session totals (scenes.cpp), read by the Tests screen
extern unsigned long long g_smWritesTotal; // v1.51: total renders into the shared shadow textures (scenes.cpp) - the test driver's proof another scene overwrote them
extern unsigned long long g_c0FlightHitViolations; // v1.52: cache hits served mid-flight, counted at the decision - the self-test asserts it never moves
extern float promoSpin;
extern int lastTickMs;
extern void OnTimer(int);
extern void KickTimer();
extern int hintFrom;
extern int hintTo;
extern int hintUntilMs;
extern string hintText;
extern const TimeControl TC_LIST[6];
extern int tcIndex;
extern int activeTc;
extern bool clocksOn;
extern const Theme THEMES[4];
extern int themeIndex;
extern bool reviewing;
extern int reviewPly;
extern GameState liveBackup;
extern void ExitReview();
extern int EvalBoard(const GameState& s);
extern bool resignArmed;
extern int resignArmUntilMs;
extern bool drawOfferPending;
extern bool drawOfferByWhite;
extern int lastDrawDeclinePly;
extern UiState ui;
extern bool paused;
// v1.86 (UI remake Phase 1): the main menu is two pages inside
// UI_MENU, each with its own remembered selection. mainMenuSel
// starts on New Game (brief 9.6).
enum class MenuPage { Main, NewGame };
extern MenuPage menuPage;
extern int mainMenuSel;
extern int newGameSel;
extern int pauseSel;
extern int controlsReturn;
extern int settingsSel;
extern int settingsReturn;
extern int graphicsSel;
extern int graphicsReturn;
extern int testsSel;    // v1.51
extern int testsReturn; // v1.51
extern int arrowPopRow;
extern int arrowPopDir;
extern int arrowPopStartMs;
extern bool playAsBlack;
extern string menuStatus;
extern const int PST_PAWN[64];
extern const int PST_KNIGHT[64];
extern const int PST_BISHOP[64];
extern const int PST_ROOK[64];
extern const int PST_QUEEN[64];
extern const int PST_KING[64];
extern long long searchDeadlineMs;
extern std::atomic<bool> searchAborted;
extern long searchNodes;
extern const char* BOOK_LINES[];
extern float camTheta;
extern float camPhi;
extern float camDist;
extern float camThetaT;
extern float camPhiT;
extern float camDistT;
extern bool leftDown;
extern bool dragging;
extern int pressX;
extern int pressY;
extern int lastX;
extern int lastY;
extern int winW;
extern int winH;
extern GLUquadric* gQuad;
extern GLuint pieceLists[7];
extern const float MODEL_ROT[7];
extern const float MODEL_SHADOW_R[7];
extern GLuint woodLightTex;
extern GLuint woodDarkTex;
extern GLuint grainTex;
extern GLuint boardArmTex, frameArmTex, boardNorTex; // v1.71 (Stage 3): generated grain ARM maps + the shared detail normal
extern GLuint grassTex;
extern GLuint pieceListsHi[7];
extern GLuint pieceListsLo[7];
extern float MODEL_SHADOW_R_HI[7];
extern float MODEL_SHADOW_R_LO[7];
extern GLuint pieceTexLight[7];
extern GLuint pieceTexDark[7];
extern GLuint boardTex;
extern RoomModel rmTable;
extern RoomModel rmArmchair;
extern RoomModel rmShelf;
extern RoomModel rmLamp;
extern RoomModel rmBooks;
extern RoomModel rmFrame;
extern RoomModel rmClock;
extern RoomModel rmSideTable;
extern RoomModel rmVase;
extern RoomModel rmChairMid;
extern RoomModel rmChairCn;
extern RoomModel rmChairMod;
extern RoomModel rmLampMod;
extern RoomModel rmShelf01;
extern RoomModel rmKLounge;
extern RoomModel rmKChair;
extern RoomModel rmKShelf;
extern RoomModel rmKTable;
extern RoomModel rmKLamp;
extern bool roomLoaded;
extern bool baseLoaded;
extern bool hiLoaded;
extern bool loLoaded;
extern const SceneDef SCENES[4];
extern const int SCENE_COUNT;
extern float liveLightPos[3];
extern int soloIdx;
extern const int PAUSE_ROWS;
extern const int SETTINGS_ROWS;
extern const int GRAPHICS_ROWS;

// ------------------------------ functions ------------------------------
bool SaveSettings(); // v1.81: reports the checked save's end-to-end success (temp write + close + replace) - most callers ignore it; the first-run path checks it
void ApplyPreset(int p); // v1.81: the nine-option preset bundles (ui.cpp) - non-static so the first run in LoadSettings can apply Recommended before LoadModels
int RecommendTier(); // v1.81: the hardware guess for the Recommended preset (ui.cpp): renderer string + GLUT-reported display size

// v1.82: the resolution machinery (main.cpp; the Win32 display-mode core is
// Windows-only). The preference lives in Settings (resw/resh); applied modes,
// the confirmation transaction and restoration live behind these calls so
// ui.cpp never touches a display mode directly.
extern const int RES_LADDER[7][2]; // the Resolution row's cycle: {0,0} Native first, then ascending
extern int gNativeDispW, gNativeDispH; // the display size captured at startup BEFORE any mode application - RecommendTier's stable input for the whole session (0 = not captured yet)
void ResApplyChoice(int w, int h); // the Resolution row's entry point: windowed apply+save, Native handling, or the fullscreen confirmation transaction
bool ResConfirmActive(); // a fullscreen mode change is verifying or awaiting the user's answer - input is modal while true
void ResConfirmAnswer(bool keep); // Enter / Esc during the confirmation
int ResConfirmPhase(); // 0 none, 1 verifying, 2 awaiting the answer (the countdown runs once the overlay has been presented)
void ResConfirmPendingSize(int& w, int& h);
int ResConfirmSecondsLeft();
void ResConfirmFramePresented(); // DisplayAll reports the swap of a frame that drew the overlay - the countdown starts at presentation, not at the draw call
void ResConfirmTick(); // DisplayAll drives the verification deadline and the countdown timeout here
const char* ResStatusText(); // the last resolution problem, for the row's description ("" when none)
bool ResNoticeActive();
const char* ResNoticeText();
void ResNoticeDismiss();
bool ResIsConfirmed(int w, int h); // v1.83: the stored confirmation record matches this size on the current monitor (the one rule, shared by the row text and the apply paths)
bool ResModeOffered(int w, int h); // v1.83: the current display enumerates a usable mode at this size
bool ResAboveCeiling(int w, int h, int& ceilW, int& ceilH); // v1.83: the size exceeds the monitor's preferred physical mode (or its fallback ceiling) - refused in fullscreen, by name
bool ResWindowedCapped(); // the stored windowed size does not fit the current monitor's work area
float UiScale();
void UpdateUiScale(bool startup = false);
void ShutdownGame(); // display restoration, then AIThinkShutdown - every exit path and the window close go through it
void DrawResConfirmOverlay(); // ui.cpp: the modal confirmation prompt, drawn over everything
void MapSizeOverrideClear(); // v1.72: an explicit mapsize change (Graphics row / preset) ends the STAUNTON_MAPSIZE session override
bool FileReplace(const char* tmpPath, const char* finalPath); // v1.61.1: checked atomic replace (MoveFileEx on Windows, rename on POSIX); the old file survives a failed replace
void LoadSettings();
extern bool benchActive; // v1.66: defined in main.cpp - latched at startup from the one-shot bench=1 (see BenchConsume there)
extern bool gAnimFreeze; // v1.90 diagnostic (STAUNTON_AB_DUMP): while set, the scene-animation clock holds at gAnimFreezeT so an A/B capture pair differs only by the marker pass (brief v4 section 6.1, frozen state)
extern float gAnimFreezeT;
inline float SceneAnimSeconds() { // v1.66: the scene-visual animation clock (the Study lamp sway, the Midnight moon and braziers, tree sway, motes). Normal play: the live elapsed seconds, exactly what each consumer read before. Benchmark mode: frozen at phase 0 so every run renders the identical pose. Nothing else reads time through this - the game timer, clocks, AI and frame cap keep the raw elapsed clock. v1.66.1: inline in the header (review) so the normal path carries no cross-unit call
    if (benchActive) return 0.0f;
    if (gAnimFreeze) return gAnimFreezeT;
    return glutGet(GLUT_ELAPSED_TIME) / 1000.0f;
}
float CamFactor();
void ToggleFullscreen();
void MusicStart();
bool MusicToggle(); // false = the device refused the transport change; musicOn is unchanged
bool MusicApplyVolume(); // false = the device refused the new volume (live Settings adjustments report it; track commits check it as part of the load)
void MusicAutoPoll(int nowMs); // v1.91: the auto-play rotation tick (OnTimer feeds it the elapsed clock; a no-op while muted or switched off)
void MusicAutoRearm(); // v1.91: restart the rotation interval (called by the state-changing actions themselves: a successful MusicToggle, the auto-play toggle)
void AudioShutdown();
// v1.91: the Main-menu music switcher. The track table in audio.cpp
// is the single source of truth for (file, display name). A switch
// is transactional: the new file is parsed and format-validated
// before the playing stream is touched, the old stream is released
// through a checked release, and the new stream is committed in
// the order open -> (pause, if muted) -> volume -> prepare ->
// write. The result says exactly which of those stages decided
// the outcome; on every failure the displayed index stays the old
// track's.
enum class MusSwitchResult { Switched, AbortedParse, AbortedBlocked, FailedRestored, FailedSilent, Deferred };
int MusicTrackCount();
const char* MusicTrackName(int i);
int MusicActiveTrack();
int MusicPendingTrack(); // v1.91: a deferred switch's target (the stream-age guard), or -1
MusSwitchResult MusicSwitchTrack(int i);
void Snd(int kind);
Move Mk(int from, int to, int promo = 0, bool ep = false, bool ck = false, bool cq = false);
string SquareName(int sq);
GameState InitialState();
string PositionKey(const GameState& s);
int FindKing(const GameState& s, bool white);
bool IsAttacked(const GameState& s, int sq, bool byWhite);
bool InCheck(const GameState& s, bool white);
void Apply(GameState& s, const Move& m);
void GenPseudo(const GameState& s, bool white, vector<Move>& out);
vector<Move> LegalMoves(const GameState& s, bool white);
bool InsufficientMaterial(const GameState& s);
string Notation(const GameState& s, const Move& m, const vector<Move>& legal);
void EvaluateEnd();
void DoMove(const Move& m, bool instant = false);
void GameSnapshotSave();    // v1.51: full game snapshot/restore for the self-test driver - the field set mirrors ParsePGN's, plus liveBackup since v1.53
bool GameSnapshotRestore(); // v1.51
void Undo();
void Restart();
string GameResult();
string BuildPGN();
void SavePGN();
bool ParsePGN(const string& text);
bool LoadPGN();
int SquareFromName(const string& s, size_t off);
void ShowPly(int ply);
void EnterReview();
void ExitReview();
void ReviewStep(int d);
void Resign();
void OfferDraw();
void GameOverParts(string& title, string& sub);
const int* PSTFor(int t);
int EvalBoard(const GameState& s);
int EvalSide(const GameState& s);
int MoveScore(const GameState& s, const Move& m);
void OrderMoves(const GameState& s, vector<Move>& mv);
void SearchTick();
int Quiescence(GameState& s, int alpha, int beta, int ply); // v1.61.1: the header still declared the pre-v1.61 signatures - the ply parameters existed only in engine.cpp, so any other TU calling these would have failed to link
int Search(GameState& s, int depth, int alpha, int beta, int ply);
bool TryBookMove(const GameState& pos, const string& hist, Move& out);
bool RootIteration(const GameState& root, int depth, int tolerance, Move& out, int& outScore);
// AI worker thread (v1.42): the search runs off the main thread on a
// snapshot; the main thread starts it, services it and applies the move
void AIThinkStart();
bool AIThinkBusy();
bool AISearching(); // v1.84.2: true while the AI worker holds searchMutex in its computation - the deterministic contention tests assert on it
bool HintSearching(); // v1.84.2: true while the hint worker holds searchMutex in its search
// v1.84.3: latch-based test synchronization - engine_tests.cpp arms
// and releases these; nothing in the game ever does.
void TestHookArmAIHold(); void TestHookArmHintHold();
bool TestHookAIHeld(); bool TestHookHintHeld(); bool TestHookHintWaiting();
void TestHookReleaseAI(); void TestHookReleaseHint(); void TestHookReleaseAll();
void TestClockSet(long long ms); void TestClockClear();
void AIThinkService();
bool AIPendingMove(Move& out, int& msOut);
void AIPendingConsume();
void AIInvalidate();
void AIThinkShutdown();
void ShowHint();
void HintService(); // v1.84 (E3): applies a finished hint worker's result on the main thread - called from the frame tick beside AIThinkService
void HintInvalidate();
void ApplyCinematic();
void SetTransformations();
void Lathe(float pts[][2], int n);
void PieceColor(int code);
void SetPieceMaterial(int code);
void PawnShape();
void RookShape();
void KnightHead();
void KnightShape(bool white);
void BishopShape(bool white);
void QueenShape();
void KingShape();
float WoodHash(float x, float y);
// v1.70 (graphics-ceiling Stage 2): every surface texture is uploaded
// with a CPU-built mip chain generated in floating point, and the
// averaging rule depends on what the texture MEANS - colour is
// averaged in linear light, normals as vectors (renormalized, flat
// fallback), ARM/data as raw values. One loader serves all three
// kinds (the room material loader sends Kd, nor and arm through it),
// so the semantic is explicit at every call site.
enum TexSemantic { TEX_COLOUR, TEX_NORMAL, TEX_DATA };
void MakeWoodTexture(GLuint& tex, int S, float baseR, float baseG, float baseB, float darkR, float darkG, float darkB);
void MakeGrainArmTexture(GLuint& tex, float base, float amp, bool boardMap); // v1.71 (Stage 3)
void MakeGrainNormalTexture(GLuint& tex, float strength);                    // v1.71 (Stage 3)
void RoughSelfTest();                                                        // v1.71 diagnostic (STAUNTON_ROUGH_TEST)
void TexturedCube();                                                         // v1.71 (Stage 3): unit cube with per-face normals + UVs
void MakeGrassTexture();
GLuint LoadBmpTexture(const char* path, TexSemantic sem = TEX_COLOUR);
// v1.70: anisotropy state for the Graphics row - capability-checked
// (GL 4.6 core or ARB/EXT extension), requested vs effective split.
// Detection is LAZY (first texture-helper call): main creates surface
// textures on both sides of InitRichRenderer, so no single init site
// sees the whole set.
int AnisoEffective();
bool AnisoSupported();
void AnisoApplyAll();
bool MipSelfTest();    // STAUNTON_MIP_TEST diagnostic: the numeric chain tests
void MipRenderParityProbe(); // STAUNTON_MIP_TEST diagnostic: magnified-texture render hash (mips on vs STAUNTON_MIPS_OFF)
void AnisoAuditRun();  // STAUNTON_ANISO_AUDIT diagnostic: every registered texture's driver-side value
void InitRichRenderer();
bool RichActive();
bool RichReady();
void RichBegin(bool fogOn, float lampX, float lampY, float lampZ);
void RichEnd();
// v1.64: the HDR post pipeline (rich.cpp). PostBeginWorld is called at
// the top of OnDisplay, before the clear: it binds the float world
// target and returns true, or binds nothing and returns false (setting
// off, Classic, solo mode, or resources unavailable - the direct Rich
// path then runs exactly as before). PostComposite runs after the
// coordinates draw: bloom, tone map, vignette, FXAA to the screen.
bool PostBeginWorld();
void PostComposite();
bool PostTargetActive(); // the world is rendering into the HDR target this frame (the coordinates draw converts its colours on this)
bool PostReady();        // the post resources initialised (the Graphics label's honest state)
// v1.69 (graphics-ceiling Stage 1): the HDR MSAA satellite state, for
// the Graphics row, the benchmark's schema-3 columns and main.cpp's
// GL_MULTISAMPLE handling. Effective = the sample count actually in
// use (0 when the request could not be honoured); Fallback = an
// eligible request was honoured at a lower count or not at all;
// Active = MSAA is eligible and in use under the current renderer /
// post / solo state; FxaaActive likewise for the FXAA pass (the
// STAUNTON_FXAA=0 diagnostic kill included); MsaaBound = the world
// is rendering into the multisample target this frame;
// SkipPresentation consumes the one-frame presentation skip a failed
// resolve raises - DisplayAll must then skip its UI draw and swap.
int PostHdrMsaaEffective();
bool PostHdrMsaaFallback();
bool PostHdrMsaaActive();
bool PostFxaaActive();
bool PostMsaaBound();
bool PostSkipPresentation();
void ShaderFlat();
void ShaderLit();
void RichBindWhite();
bool ParseObjFast(const char* path, vector<ObjCorner>& out);
bool LoadObjCache(const char* path, vector<ObjCorner>& out);
void SaveObjCache(const char* path, const vector<ObjCorner>& corners);
bool LoadObjAsList(const char* path, GLuint list);
bool LoadObjListAndHull(const char* path, GLuint list, vector<float>& hullOut, vector<float>* fullOut);
bool MarkersGetCapturedMatrices(GLdouble mv[16], GLdouble proj[16], GLint vp[4]);
void LoadRoomModels();
void DrawRoomModel(const RoomModel& m);
void LoadTierBase();
void LoadTierHi();
void LoadTierLo();
void EnsureTiersForSettings();
void LoadModels();
GLuint ActivePieceList(int t);
bool UsingNewSet(int t);
// -------------------- v1.90: Phase 5 selection & highlights (Option A, brief v4) --------------------
// Display-space marker pass (render.cpp). While the recorder is armed
// (the visible colour pass only - set around DrawVisiblePieceSet in
// OnDisplay), every piece instance records its final modelview at the
// DrawShapeOnly emission point; the pass then draws every marker in
// screen space and clips whole primitives against the recorded pieces'
// 3 px-inflated screen hulls, so no marker paint can cross a piece
// silhouette - board, tray, flight and animation instances alike.
enum { GEO_BASE = 0, GEO_LO = 1, GEO_HI = 2, GEO_FALLBACK = 3 };
extern vector<float> gHullModel[3][7];    // compact local hull point sets (xyz triples): model tier [GEO_BASE/LO/HI] x piece type
extern vector<float> gHullFallback[7][2]; // the same for the procedural shapes: type x colour (knight/bishop are colour-specific)
extern bool gMarkersArm;                  // recording armed (visible colour pass only)
extern bool gFurnArm;                     // v1.90.3: furniture recording armed (around DrawScene only; its own flag because DrawScene's shadow casters re-run the piece draw)
void MarkersRecordFurniture(const RoomModel& m); // v1.90.3: reads the CURRENT modelview - called by PlaceRoomModel at the draw point, visible pass only (never under g_roomShadowPass)
extern bool gMarkersSuppress;             // diagnostics: STAUNTON_NO_MARKERS, and the A/B pair's second render
void MarkersRecordInstance(int code, int geoKind); // reads the CURRENT modelview - call at the emission point only
void MarkersCaptureWorld();               // capture this frame's base modelview/projection/viewport (called after SetTransformations)
void DrawMarkersPass();                   // the display-space pass (called at the end of OnDisplay, after PostComposite)
bool LoadObjHull(const char* path, vector<float>& out, vector<float>* fullOut); // support-point hull set from an OBJ's vertices (render.cpp); fullOut (optional) receives every unique vertex position for the v1.90.1 hull validation
extern vector<float> gHullFull[3][7];              // [geo][type] complete vertex positions, filled alongside gHullModel (render.cpp)
void BuildFallbackHulls();                // one-time construction of gHullFallback from the shape profiles (render.cpp)
double MarkersPassAvgUs();                // measured mean CPU cost of the pass (report/diagnostics)
void MarkersPhaseAvgs(double& hullUs, double& emitUs, double& primsTested, double& primsEmitted); // cost-diagnosis split: hull build vs emission, prims per frame
void MarkersDumpHulls(const char* path);  // A/B diagnostic: write the last pass's protected hulls (image coordinates)
void MarkersDumpPlan(const char* path);   // capture diagnostic: write the last pass's per-square marker plan + projected square centres (image coordinates)

void DrawShapeOnly(int code);
void DrawPieceWorld(int code, float wx, float wz, float scale, float yOff);
void DrawPieceAt(int code, int row, int col);
void SceneBox(float cx, float cy, float cz, float sx, float sy, float sz, float r, float g, float b);
void SceneBall(float x, float y, float z, float rad, float r, float g, float b);
void SceneRect(float x0, float z0, float x1, float z1, float y, float r, float g, float b);
void SceneFloor(float y, float half, float r, float g, float b);
void SceneWall(float cx, float cz, float rotDeg, float w, float h, float r, float g, float b);
void SceneWallAt(float cx, float cz, float rotDeg, float w, float h, float baseY, float r, float g, float b);
void ContactShadow(float x, float z, float y, float sx, float sz, float lx, float lz, float strength);
void PlaceRoomModel(const RoomModel& m, float x, float y, float z, float yawDeg, float sx, float sy, float sz);
void ShelfBookRows(float x, float y, float z, float yawDeg, unsigned seed);
void TexBox(float cx, float cy, float cz, float sx, float sy, float sz, float urep, float vrep);
void SceneFloorTex(float x0, float z0, float x1, float z1, float y, GLuint tex, float rep, float r, float g, float b);
void DrawSoloStage();
void DrawScene();
void ApplyBoardShadowMap();
void DrawFrame();
void DrawBoard();
void DrawCapturedTrays();
void CoordGlyph(char ch, float cx, float cz, bool forBlack, float ox, float oy);
void DrawCoordinates();
void ComputeLiveScene(LiveScene& L);
void BuildShadowMatrix(float m[16], float lx, float ly, float lz);
void CastOneShadow(const float m[16], int code, float wx, float wz, float scale, float yOff);
void DrawShadowCasters(const float m[16], bool includeTrays);
void DrawVisiblePieceSet(); // v1.45.1: the one shared piece-placement sequence - called by OnDisplay for the visible pieces and by the Rich shadow-map casters, so placement can never drift between a piece and its shadow
bool PiecesCastIntoMap(); // v1.45 (S3): Rich + Projected piece shadows + a working map - the pieces cast into the map and the stencil piece pass stands down
void DrawProjectedShadows();
void OnDisplay();
void Text(float x, float y, const string& s, void* font, float r, float g, float b);
int TextWidth(const string& s, void* font);
void TextCentered(float cx, float y, const string& s, void* font, float r, float g, float b);
string ClockText(float seconds);
void DrawHUD();
void DrawPromoPicker();
bool MenuRowIsSetting(int i);
string MenuRowLabel(int i);
void MenuAdjust(int dir);
void StartGame(bool vsAI);
void MenuActivate();
string PauseRowLabel(int i);
void PauseActivate();
string SettingsRowLabel(int i);
void SettingsAdjust(int dir);
void SettingsBack();
string GraphicsRowLabel(int i);
void GraphicsBack();
void GraphicsAdjust(int dir);
void GraphicsActivate();
void SettingsActivate();
void BeginOverlay();
void EndOverlay();
void Veil(float a);
void RowBar(float cx, float baselineY);
void StrokeTextCentered(float cx, float y, const char* s, float scale, float r, float g, float b, float width);
// v1.85 (UI remake Phase 0): the text backend lives in ui_text.cpp -
// SDF atlas + shader where the context allows, baked bitmap atlases
// below that, GLUT as the floor. Init reports the selected backend;
// shutdown is idempotent and safe after partial init.
enum UITextBackend { UI_TEXT_GLUT = 0, UI_TEXT_BITMAP = 1, UI_TEXT_SDF = 2 };
UITextBackend UITextInit();
void UITextShutdown();
UITextBackend UITextActiveBackend();
void UITextDraw(float x, float baselineY, float sizePx, int weight, float r, float g, float b, float a, const char* text);
void UITextSetAlphaMul(float m); // v1.89: scoped fade multiplier - UITextDraw multiplies the caller's alpha by it (never replaces it); callers push/restore around a surface pass
void UITextDrawCentered(float cx, float baselineY, float sizePx, int weight, float r, float g, float b, float a, const char* text);
float UITextWidth(const char* text, float sizePx, int weight);
float UITextWidthAtHeight(const char* text, float sizePx, int weight, int h); // v1.87: measure as if the window were h px tall
void DrawMenu();
void DrawControls();
void DrawSettings();
void DrawGraphics();
void DrawTests(); // v1.51
void DrawPause();
int SquareAtPixel(int x, int y);
void PickSquare(int x, int y);
void OnMouse(int button, int state_, int x, int y);
void OnPassiveMotion(int x, int y);
void OnMotion(int x, int y);
void OnKeyboard(unsigned char key, int, int);
void OnSpecial(int key, int, int);
void OnWindowStatus(int status);
void OnEntry(int state_);
void KickTimer();
void OnIdle();
void OnTimer(int);
void OnReshape(int w, int h);
void PerfFrameTick();
void DisplayAll();
void InitGraphics(int argc, char** argv);
int main(int argc, char** argv);

// ---------------- split fixups: helpers shared across modules ----------------
const char* ScanFloat(const char* p, float& out);
const char* ScanInt(const char* p, int& out);
extern PFNACTIVETEX pActiveTexture;
extern GLuint richWhiteTex;
extern GLuint richFlatNorTex;
extern GLuint richDefArmTex;
bool PlayWav(const char* file);
void BuildShadowMatrixY(float m[16], float lx, float ly, float lz, float planeY);
void DrawSceneShadows();
void RichSetSurface(float matte, float hasNor, float expo);
void RichSetMaterial(float rough, float envAmt);
// v1.43 (unified shadow system, S1): per-scene shadow configuration.
// Every shadow constant that used to be hard-coded at its call site -
// frustums, the tight cascade, the blend band, the penumbra growth,
// the receiving slope gate - lives in one table in scenes.cpp, so the
// stages that follow tune a system instead of hunting literals.
// Classic's legacy parameters are NOT in this table and never move.
struct ShadowMapConfig { float half, nearP, farP; bool snap; };
struct ShadowConfig {
    ShadowMapConfig wide, tight;   // the scene map; the Rich-only board cascade
    float blendStart, blendEnd;    // cascade blend band (world units from centre)
    float lightRadius;             // finite light (the lamp): world-units source radius - read by true PCSS from S2
    float lightAngle;              // distant light (sun, moon): angular radius, radians - read by true PCSS from S2
    float penScale;                // penumbra growth per unit of blocker gap
    float gateLo, gateHi;          // receiving slope-gate band on |N.y|
};
const ShadowConfig& CurrentShadowCfg();

void RichShadowUpdate(unsigned int tex, const float* mat, int size, float halfWorld, unsigned int tex2, const float* mat2, float halfWorld2, unsigned int rawTex, unsigned int rawTex2, float corrU, float corrV, float corrU2, float corrV2, float lightDist);
void ShadowResourceState(int* wideOk, int* tightOk, int* rawWideOk, int* rawTightOk, int* pcssActive); // v1.78: the shadow resources' effective state for the benchmark's CSV - allocation verdicts, not requests (a failed twin costs PCSS only, a failed tight map costs the cascade only, and the CSV must be able to say so)
// v1.48.1: per-pass GPU profiler (core in scenes.cpp; markers in the shadow
// passes there and around the visible-draw segments in OnDisplay)
enum { PT_WIDE_CMP = 0, PT_WIDE_RAW, PT_TIGHT_CMP, PT_TIGHT_RAW, PT_SCENE, PT_POST, PT_COMP, PT_COUNT }; // v1.68: PT_COMP = PostComposite (graphics-ceiling Stage 0)
void PerfTimerFrameBegin();
void PerfTimerBegin(int pass);
void PerfTimerEnd(int pass);
void PerfTimerFrameEnd(); // v1.44: raw-depth twins + snap corrections for true PCSS; v1.44.1: the true light distance, so PCSS distances are measured from the actual light, not the doubled shadow camera // v1.37: hand the frame's shadow maps to the Rich shader (v1.39: wide + tight)
