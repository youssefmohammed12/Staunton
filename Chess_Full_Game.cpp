// =====================================================================
//  CHESS — a complete game in one file (built by helpy for Youssef)
//  v1.17 "Light, not paint": the board markers change language
//  from flat web overlays to the way a 3D game (Chess Ultra)
//  draws them - warm gold light pooled on the squares. The
//  selection is a feathered radial glow, quiet moves are small
//  soft discs of light, captures are a feathered ring of light
//  around the enemy piece's base, the last move is a faint
//  feathered wash, hover merely lifts the light on a square,
//  and check keeps its red glow. The HUD strips back to two
//  slim corner plates (name + clock; the AI's level rides in
//  its plate), one side plate carrying eval, material and the
//  last moves, and a single bottom-centre status line that
//  appears only when there is news. The eval bar, the footer
//  strip and the scattered corner chips are gone.
//  v1.18 "Phase 2 - the camera option": a cinematic camera
//  in the Chess Ultra mood - low (24 degrees), close (10.2),
//  near table level - as an option only, never the default:
//  a Graphics-tab row or the V key eases the camera to the
//  preset, orbiting stays capped low while it is on, and the
//  choice persists (cine=). The scene work from the original
//  phase-2 sketch is deferred to a later full scene rebuild
//  with ready-made assets.
//  v1.19 "The new Study": that rebuild, first room. The Study
//  is furnished with real models (Poly Haven, CC0) through a
//  new multi-material OBJ loader: the board rests on a dining
//  table whose top meets the board base, two armchairs, a
//  side table and vase, bookshelves, a grandfather clock, a
//  framed picture, and a stack of encyclopedias on the table.
//  The room floor drops to real furniture depth. One visible
//  light source: an industrial pendant whose bulb sits exactly
//  at the scene light point, so the shading, the projected
//  piece shadows and the soft contact shadows under the
//  furniture all agree on where the light is. The other
//  scenes are untouched.
//  v1.20 "Rich renderer, phase 1": an opt-in shader path for
//  the 3D world (Graphics tab: Renderer Classic / Rich, rich=).
//  Per-pixel lighting replaces per-vertex: the room models
//  finally use the normal and ARM (occlusion / roughness /
//  metalness) maps they ship with, lit by a Blinn-Phong core
//  with a small analytic environment for reflections. Geometry
//  and draw order are unchanged; unlit overlays (glow markers,
//  shadow quads, contact shadows) pass through flat. Classic
//  remains the default, and any shader failure falls back to
//  it silently. Phase 2 will tune the board and pieces.
//  v1.22 "Rich renderer, phase 2 - real light": the analytic
//  environment is replaced by a real one - a CC0 HDRI of a
//  wood-panelled interior (Poly Haven, cayley_interior),
//  stored as two equirect BMPs in textures/ (env_map for
//  reflections, mipmapped so roughness blurs it; env_irr,
//  pre-blurred, for ambient irradiance). The lit path now
//  works in linear colour: textures decode from sRGB, fog
//  blends in linear, and the frame ends with ACES filmic
//  tone mapping and gamma. The flat overlay path is
//  unchanged. If the env files are missing, the shader
//  falls back to the v1.20 analytic environment.
//  v1.17.1: the side plate collapses with Tab to its minimal
//  lines (eval, material) and expands back; expanded, it is
//  only as tall as its rows. The choice persists (panel=).
//  v1.16 "Copied from the best": the markers now use
//  Chessground's own published values (Lichess's board) -
//  move dots rgba(20,85,30,0.5) at 21% with the dark rim,
//  capture rings from 80% out, selected rgba(20,85,30,0.5),
//  last move rgba(155,199,0,0.41), check as their radial red
//  gradient in four layers, hover as their destination fill.
//  Hue carries these on light and dark squares alike; greys
//  and whites did not. The HUD text is light everywhere now -
//  it all sits on dark chips (status pill, corner panels), so
//  it reads on every scene including the Garden. And a
//  captured piece no longer vanishes: it holds for the
//  impact, then arcs to its tray slot, shrinking to tray
//  size, landing exactly where the tray will draw it.
//  v1.15 "Usability pass": coordinates shrink to print size;
//  the board markers adopt the proportions the big chess sites
//  converged on (Chessground measurements) - move dots at 32%
//  of the square in neutral dark layers, capture rings at 94%
//  under the piece, check as a layered red glow, yellow-green
//  last move - plus a hover frame on movable pieces and legal
//  targets. The HUD gains clock panels (gold edge on the side
//  to move, red under 30 s), a status pill and a single quiet
//  footer line; the eval bar gets a border and a centre tick.
//  Fullscreen arrives: F11 anywhere, a Graphics-tab row, and
//  the choice persists in settings.txt.
//  v1.14 "Printed coordinates + pro markers": coordinates are
//  stroke glyphs printed flat on all four rails, one set per
//  player, each reading from its own side (the old bitmap text
//  billboarded above the surface and only served White). The
//  selection / last-move / check / hint markers are now flat
//  translucent overlays on the tiles - a bordered gold selection,
//  soft discs for moves, clean rings for captures - and the
//  Settings screen gains a Board theme row, so the board can be
//  changed mid-game from the pause menu.
//  v1.13 "Board + scenes rework": the squares carry a neutral
//  wood grain under every theme (lacquer sheen on High) and the
//  frame is built up like a real board - inset plinth, plank
//  rails, a maple inlay line, a raised outer lip. The scenes
//  grew up too: Study gets a plank floor, a bordered rug,
//  wainscot walls, books and a hanging lamp that sways with the
//  light; the Garden gets a mottled lawn, stone slab, hedges,
//  fuller trees and flowers; Midnight gets a plank floor,
//  cypress silhouettes and a visible moon riding the light path.
//  v1.12.2 "Startup + think budget": models load through a fast
//  parser with a binary cache (king.obj.bin beside each .obj -
//  later launches skip the text parse), only the tiers the
//  current settings use are loaded (others top up on demand),
//  and the AI thinks under a hard budget (0.3/0.8/1.5 s by level)
//  via iterative deepening, so Hard can never stall on a position.
//  v1.12.1 "Lean shadows": shadow casters project the LOW-POLY
//  lists (silhouette-identical, ~13x cheaper) and skip material
//  and texture state - on High, shadows were two of the three
//  full-detail draws every frame.
//  v1.12 "New pieces + board rework": the Polyy.AI CC0 Staunton
//  set (full detail ~55k tris/piece on High, its low-poly twins
//  on Medium, the original Grab3D set stays as Low), baked to
//  game scale with measured base radii; the pack's own textures
//  were rejected (AI-generated blotches baked in) - the set runs
//  on the game's procedural maple/walnut instead. The board
//  frame wears Poly Haven's CC0 dark planks (textures/planks.bmp).
//  The king finally has his cross.
//  v1.11.2 "Smooth camera": input moves a camera TARGET and the
//  camera eases to it every frame, so dragging the camera glides
//  instead of stepping with bursty mouse events.
//  v1.11.1 "Performance": a measurement overlay (Graphics tab) -
//  FPS, worst frame gap, AI think time - plus a cheaper soft-
//  shadow fringe pass. Pairs with the project file now building
//  the Debug target with -O2 (an unoptimized build was the main
//  source of the game's lag on the developer's laptop).
//  v1.11 "Graphics": a Graphics tab (Shadows, Piece animation,
//  Quality) split out of Settings. Quality Low = the game as it
//  was; Medium adds anti-aliasing and generated wood grain on the
//  pieces and frame; High adds bevelled inlaid board tiles, a
//  polished lacquer specular and soft-edged projected shadows.
//  v1.10 "Moving light": the light lives - the Garden's sun arcs
//  across the sky in 180 s (warming as it lowers, sky tinting
//  with it), Midnight's moon circles in 240 s, the Study's lamp
//  sways gently. Shadows trace the same live light every frame.
//  v1.9 "Real shadows": Shadows = High now draws true projected
//  shadows - each piece's silhouette cast from the scene's light
//  onto the board (stencil-buffered, darkened once, stretching
//  as a piece hops). Low keeps the classic blobs. The main menu
//  also gains the Scene row next to Theme.
//  v1.8 "Scenes": the board sits in a place - Classic (the
//  original white void), The Study (warm dark room, wooden table,
//  lamplight), The Garden (lawn, stone slab, trees, daylight) and
//  Midnight (dark floor, slate, stars, moonlight). Each scene sets
//  its own light and fog. Chosen in Settings, cycled in game with
//  B, remembered between runs.
//  v1.7.2 fixes: only the on-screen arrows (or just around them)
//  change a setting now, and the arrows move - a gentle breathing
//  on the selected row and a pop when pressed. A Windows SetTimer
//  heartbeat restarts the game loop if it ever stalls in the
//  background (the Alt-Tab freeze, attacked at the OS level).
//  v1.7.1 fixes: the AI no longer waits for an animation that
//  never runs when animation is off; the timer chain revives from
//  any window event (the Alt-Tab freeze); clicks on the on-screen
//  < > arrows in menus/settings now go back/forward by side.
//  v1.7 "Settings": a settings screen (from the menu and from
//  pause) - music volume and effects volume separately, shadow
//  quality Off/Low/High, piece animation on/off, camera speed -
//  saved to settings.txt and reloaded at startup. Effects now
//  play through waveOut too, so their volume is real.
//  v1.6.1: music playback rebuilt on the waveOut API (see below).
//  v1.6 "The Menu": the game opens on a start menu (the board
//  slowly orbiting behind it) - choose Play vs AI / Two Players /
//  Load PGN and set difficulty, your colour, time control and theme
//  right there. A Controls screen presents every key properly, Esc
//  pauses with its own menu, and quiet composed music loops from
//  sounds/music.wav (M toggles it).
//  v1.5 "Finish the match": resign (X, press twice), draw offers
//  (D - the AI judges by the evaluation, a second player accepts
//  with D), a game-over result panel with N for a new game, real
//  sound effects from the sounds/ folder (MessageBeep fallback),
//  and a fix for the window freezing after Alt-Tab away and back.
//  v1.4 "Real app": save/load games as PGN (P / L), step through the
//  game move by move with the Left/Right arrow keys, four board
//  themes (T), and time controls with increment (K): 10+0, 5+0,
//  3+2, 5+3, 15+10 or no clock.
//  v1.3 "Real pieces": the pieces are now true 3D models (Staunton
//  set by Grab3D, CC0 1.0 public domain) loaded from the models/
//  folder beside the game. If a model file is missing, the game
//  falls back to the built-in lathe pieces, so it always runs.
//  v1.2 "Brain": a stronger engine (piece-square tables, move-ordered
//  alpha-beta with quiescence, an opening book), three difficulty
//  levels, the AI can play either colour, a hint key (H) and a live
//  evaluation bar. The knight is now a true extruded horse-head
//  profile and the bishop is slimmer, per Youssef's eye.
//  v1.1 "Feel": gliding pieces, clickable promotion picker, captured
//  pieces on 3D trays, Staunton profiles, glossy materials.
//  Full rules: legal moves, check, checkmate, stalemate, castling,
//  en passant, promotion (your choice), chess clocks, draws by the
//  fifty-move rule, threefold repetition and insufficient material.
//  Board: row 0 = rank 8 (black side), row 7 = rank 1 (white side).
//  Piece codes: 1 pawn, 2 knight, 3 bishop, 4 rook, 5 queen, 6 king.
//  Positive = white, negative = black, 0 = empty.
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
#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <sys/stat.h>
using namespace std;

const int PAWN = 1, KNIGHT = 2, BISHOP = 3, ROOK = 4, QUEEN = 5, KING = 6;

// ----------------------------- settings (v1.7) -----------------------------
// Player-tweakable, saved to settings.txt beside the game and
// reloaded at startup: music/effects volume, shadow quality,
// piece animation, camera speed.
// performance measurement state (v1.11.1; functions near DisplayAll)
int perfFrames = 0, perfWindowStart = 0, perfLastFrameMs = 0;
int perfWorstMs = 0, perfWorstShown = 0;
float perfFps = 0.0f;
int aiThinkMs = -1;

struct Settings {
    int musicVol = 35;
    int sfxVol = 100;
    int shadows = 1;  // 0 off, 1 low, 2 high
    bool anim = true;
    int camSpeed = 1; // 0 slow, 1 normal, 2 fast
    int scene = 0;    // index into SCENES (rendering section)
    int quality = 2;  // 0 Low, 1 Medium, 2 High (Graphics tab)
    bool perf = false; // performance overlay (Graphics tab)
    bool fullscreen = false; // start fullscreen (Graphics tab / F11)
    bool panel = true; // info side plate expanded (Tab toggles, v1.17.1)
    bool cine = false; // cinematic camera (Graphics tab / V, v1.18)
    bool rich = false; // Rich renderer: per-pixel PBR-ish lighting (Graphics tab, v1.20)
};
Settings settings;

void SaveSettings() {
    FILE* f = fopen("settings.txt", "w");
    if (!f) return;
    fprintf(f, "music=%d\nsfx=%d\nshadows=%d\nanim=%d\ncam=%d\nscene=%d\nquality=%d\nperf=%d\nfullscreen=%d\npanel=%d\ncine=%d\nrich=%d\n",
            settings.musicVol, settings.sfxVol, settings.shadows,
            settings.anim ? 1 : 0, settings.camSpeed, settings.scene, settings.quality,
            settings.perf ? 1 : 0, settings.fullscreen ? 1 : 0, settings.panel ? 1 : 0,
            settings.cine ? 1 : 0, settings.rich ? 1 : 0);
    fclose(f);
}

void LoadSettings() {
    FILE* f = fopen("settings.txt", "r");
    if (!f) return;
    char line[64];
    while (fgets(line, sizeof(line), f)) {
        int v;
        if (sscanf(line, "music=%d", &v) == 1) settings.musicVol = max(0, min(100, v));
        else if (sscanf(line, "sfx=%d", &v) == 1) settings.sfxVol = max(0, min(100, v));
        else if (sscanf(line, "shadows=%d", &v) == 1) settings.shadows = max(0, min(2, v));
        else if (sscanf(line, "anim=%d", &v) == 1) settings.anim = (v != 0);
        else if (sscanf(line, "cam=%d", &v) == 1) settings.camSpeed = max(0, min(2, v));
        else if (sscanf(line, "scene=%d", &v) == 1) settings.scene = max(0, min(3, v));
        else if (sscanf(line, "quality=%d", &v) == 1) settings.quality = max(0, min(2, v));
        else if (sscanf(line, "perf=%d", &v) == 1) settings.perf = (v != 0);
        else if (sscanf(line, "fullscreen=%d", &v) == 1) settings.fullscreen = (v != 0);
        else if (sscanf(line, "panel=%d", &v) == 1) settings.panel = (v != 0);
        else if (sscanf(line, "cine=%d", &v) == 1) settings.cine = (v != 0);
        else if (sscanf(line, "rich=%d", &v) == 1) settings.rich = (v != 0);
    }
    fclose(f);
}

float CamFactor() { return settings.camSpeed == 0 ? 0.6f : settings.camSpeed == 2 ? 1.7f : 1.0f; }

// ----------------------------- fullscreen (v1.15) -----------------------------
bool fullscreenOn = false;
int savedWinX = 80, savedWinY = 80, savedWinW = 700, savedWinH = 700;

void ToggleFullscreen() {
    if (!fullscreenOn) {
        savedWinX = glutGet(GLUT_WINDOW_X);
        savedWinY = glutGet(GLUT_WINDOW_Y);
        savedWinW = glutGet(GLUT_WINDOW_WIDTH);
        savedWinH = glutGet(GLUT_WINDOW_HEIGHT);
        fullscreenOn = true;
        glutFullScreen();
    } else {
        fullscreenOn = false;
        glutReshapeWindow(savedWinW, savedWinH);
        glutPositionWindow(savedWinX, savedWinY);
    }
    settings.fullscreen = fullscreenOn;
    SaveSettings();
    glutPostRedisplay();
}

// Sound kinds: 0 move, 1 capture, 2 game end, 3 check.
#ifdef _WIN32
typedef BOOL (WINAPI *PlaySoundFn)(const char*, void*, unsigned long);
static PlaySoundFn g_PlaySound = nullptr;
static bool g_SoundTried = false;
static bool PlayWav(const char* file) {
    if (!g_SoundTried) {
        g_SoundTried = true;
        HMODULE h = LoadLibraryA("winmm.dll");
        if (h) g_PlaySound = (PlaySoundFn)GetProcAddress(h, "PlaySoundA");
    }
    if (!g_PlaySound) return false;
    if (GetFileAttributesA(file) == INVALID_FILE_ATTRIBUTES) return false;
    return g_PlaySound(file, nullptr, 0x00020000 | 0x0001) != 0; // SND_FILENAME | SND_ASYNC
}
#endif

// ----------------------------- audio engine (waveOut) -----------------------------
// Music and effects both play through waveOut on separate streams:
// the music is one looping buffer, effects are volume-scaled copies
// played through a small pool of voices. PlaySound above remains as
// the fallback when a WAV file is missing.
bool musicOn = true;
#ifdef _WIN32
struct MusWfx {
    unsigned short wFormatTag, nChannels;
    unsigned long nSamplesPerSec, nAvgBytesPerSec;
    unsigned short nBlockAlign, wBitsPerSample, cbSize;
};
struct MusHdr {
    char* lpData;
    unsigned long dwBufferLength, dwBytesRecorded;
    void* dwUser;
    unsigned long dwFlags, dwLoops;
    void* lpNext;
    void* reserved;
};
typedef unsigned int (WINAPI *WoOpenFn)(void**, unsigned int, const MusWfx*, void*, void*, unsigned long);
typedef unsigned int (WINAPI *WoHdrFn)(void*, MusHdr*, unsigned int);
typedef unsigned int (WINAPI *WoSimpleFn)(void*);
typedef unsigned int (WINAPI *WoVolFn)(void*, unsigned long);
static WoOpenFn g_WoOpen = nullptr;
static WoHdrFn g_WoPrepare = nullptr, g_WoWrite = nullptr, g_WoUnprepare = nullptr;
static WoSimpleFn g_WoPause = nullptr, g_WoRestart = nullptr, g_WoReset = nullptr;
static WoVolFn g_WoSetVol = nullptr;
static bool g_AudioTried = false, g_AudioOk = false;

static bool AudioInitFns() {
    if (g_AudioTried) return g_AudioOk;
    g_AudioTried = true;
    HMODULE h = LoadLibraryA("winmm.dll");
    if (!h) return false;
    g_WoOpen = (WoOpenFn)GetProcAddress(h, "waveOutOpen");
    g_WoPrepare = (WoHdrFn)GetProcAddress(h, "waveOutPrepareHeader");
    g_WoWrite = (WoHdrFn)GetProcAddress(h, "waveOutWrite");
    g_WoUnprepare = (WoHdrFn)GetProcAddress(h, "waveOutUnprepareHeader");
    g_WoPause = (WoSimpleFn)GetProcAddress(h, "waveOutPause");
    g_WoRestart = (WoSimpleFn)GetProcAddress(h, "waveOutRestart");
    g_WoReset = (WoSimpleFn)GetProcAddress(h, "waveOutReset");
    g_WoSetVol = (WoVolFn)GetProcAddress(h, "waveOutSetVolume");
    g_AudioOk = (g_WoOpen && g_WoPrepare && g_WoWrite);
    return g_AudioOk;
}

static bool ParseWavFile(const char* path, MusWfx& wfx, char*& data, unsigned long& len) {
    data = nullptr; len = 0;
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < 44) { fclose(f); return false; }
    char* raw = new char[size];
    if (fread(raw, 1, size, f) != (size_t)size) { fclose(f); delete[] raw; return false; }
    fclose(f);
    if (memcmp(raw, "RIFF", 4) != 0 || memcmp(raw + 8, "WAVE", 4) != 0) { delete[] raw; return false; }
    memset(&wfx, 0, sizeof(wfx));
    char* dataPtr = nullptr;
    unsigned long dataLen = 0;
    bool haveFmt = false;
    long pos = 12;
    while (pos + 8 <= size) {
        unsigned long chunkSize = (unsigned long)(unsigned char)raw[pos + 4]
            | ((unsigned long)(unsigned char)raw[pos + 5] << 8)
            | ((unsigned long)(unsigned char)raw[pos + 6] << 16)
            | ((unsigned long)(unsigned char)raw[pos + 7] << 24);
        if (memcmp(raw + pos, "fmt ", 4) == 0 && chunkSize >= 16) {
            memcpy(&wfx, raw + pos + 8, 16);
            wfx.cbSize = 0;
            haveFmt = true;
        } else if (memcmp(raw + pos, "data", 4) == 0) {
            dataPtr = raw + pos + 8;
            dataLen = chunkSize;
            if (pos + 8 + (long)dataLen > size) dataLen = (unsigned long)(size - (pos + 8));
        }
        pos += 8 + (long)chunkSize + (long)(chunkSize & 1);
    }
    if (!haveFmt || !dataPtr || dataLen == 0) { delete[] raw; return false; }
    data = new char[dataLen];
    memcpy(data, dataPtr, dataLen);
    len = dataLen;
    delete[] raw;
    return true;
}

// --- music: one looping buffer ---
static void* g_WoHandle = nullptr;
static MusHdr g_WoHdr;
static char* g_MusData = nullptr;
static bool g_MusReady = false;

static unsigned long MusicVolPacked() {
    unsigned long v = (unsigned long)(settings.musicVol * 65535 / 100);
    return (v << 16) | v;
}

static bool MusicLoadWin32() {
    MusWfx wfx;
    unsigned long len = 0;
    if (!ParseWavFile("sounds/music.wav", wfx, g_MusData, len)) return false;
    if (!AudioInitFns()) return false;
    void* handle = nullptr;
    if (g_WoOpen(&handle, 0xFFFFFFFFu, &wfx, nullptr, nullptr, 0) != 0) return false;
    g_WoHandle = handle;
    if (g_WoSetVol) g_WoSetVol(g_WoHandle, MusicVolPacked());
    memset(&g_WoHdr, 0, sizeof(g_WoHdr));
    g_WoHdr.lpData = g_MusData;
    g_WoHdr.dwBufferLength = len;
    g_WoHdr.dwFlags = 0x00000004ul | 0x00000008ul; // WHDR_BEGINLOOP | WHDR_ENDLOOP
    g_WoHdr.dwLoops = 0xFFFFFFFFul;
    if (g_WoPrepare(g_WoHandle, &g_WoHdr, sizeof(g_WoHdr)) != 0) return false;
    if (g_WoWrite(g_WoHandle, &g_WoHdr, sizeof(g_WoHdr)) != 0) return false;
    g_MusReady = true;
    return true;
}

// --- effects: clips + a pool of voices, samples scaled by volume ---
struct WavClip { MusWfx fmt; char* data = nullptr; unsigned long len = 0; bool ok = false; };
static WavClip g_Clips[4];
static bool g_ClipsTried = false;
struct SfxVoice { void* handle = nullptr; MusHdr hdr; char* buf = nullptr; bool started = false; };
static SfxVoice g_Voices[6];
static int g_VoiceNext = 0;

static void SfxLoadClips() {
    if (g_ClipsTried) return;
    g_ClipsTried = true;
    const char* files[4] = {"sounds/move.wav", "sounds/capture.wav", "sounds/end.wav", "sounds/check.wav"};
    for (int i = 0; i < 4; i++) {
        g_Clips[i].ok = ParseWavFile(files[i], g_Clips[i].fmt, g_Clips[i].data, g_Clips[i].len)
                        && g_Clips[i].fmt.wBitsPerSample == 16;
    }
}

static bool PlaySfxWaveOut(int kind) {
    if (kind < 0 || kind > 3) return false;
    if (!AudioInitFns()) return false;
    SfxLoadClips();
    WavClip& c = g_Clips[kind];
    if (!c.ok) return false;
    SfxVoice& v = g_Voices[g_VoiceNext];
    g_VoiceNext = (g_VoiceNext + 1) % 6;
    if (!v.handle) {
        if (g_WoOpen(&v.handle, 0xFFFFFFFFu, &c.fmt, nullptr, nullptr, 0) != 0 || !v.handle) return false;
    } else if (v.started) {
        if (g_WoReset) g_WoReset(v.handle);
        if (g_WoUnprepare) g_WoUnprepare(v.handle, &v.hdr, sizeof(v.hdr));
    }
    delete[] v.buf;
    v.buf = new char[c.len];
    float vol = settings.sfxVol / 100.0f;
    const short* in = (const short*)c.data;
    short* out = (short*)v.buf;
    unsigned long n = c.len / 2;
    for (unsigned long i = 0; i < n; i++) {
        int s = (int)(in[i] * vol);
        if (s > 32767) s = 32767; else if (s < -32768) s = -32768;
        out[i] = (short)s;
    }
    memset(&v.hdr, 0, sizeof(v.hdr));
    v.hdr.lpData = v.buf;
    v.hdr.dwBufferLength = c.len;
    if (g_WoPrepare(v.handle, &v.hdr, sizeof(v.hdr)) != 0) return false;
    if (g_WoWrite(v.handle, &v.hdr, sizeof(v.hdr)) != 0) return false;
    v.started = true;
    return true;
}
#endif

void MusicStart() {
#ifdef _WIN32
    if (MusicLoadWin32() && !musicOn && g_WoPause) g_WoPause(g_WoHandle);
#endif
}
void MusicToggle() {
    musicOn = !musicOn;
#ifdef _WIN32
    if (g_MusReady) {
        if (musicOn) { if (g_WoRestart) g_WoRestart(g_WoHandle); }
        else if (g_WoPause) g_WoPause(g_WoHandle);
    }
#endif
    glutPostRedisplay();
}
void MusicApplyVolume() {
#ifdef _WIN32
    if (g_MusReady && g_WoSetVol) g_WoSetVol(g_WoHandle, MusicVolPacked());
#endif
}
void Snd(int kind) {
#ifdef _WIN32
    if (PlaySfxWaveOut(kind)) return;
    const char* files[4] = {"sounds/move.wav", "sounds/capture.wav", "sounds/end.wav", "sounds/check.wav"};
    if (kind >= 0 && kind < 4 && PlayWav(files[kind])) return;
    if (kind == 2) MessageBeep(MB_ICONEXCLAMATION);
    else if (kind == 1) MessageBeep(MB_ICONASTERISK);
    else MessageBeep(MB_OK);
#else
    (void)kind;
#endif
}

// ----------------------------- game state -----------------------------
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

Move Mk(int from, int to, int promo = 0, bool ep = false, bool ck = false, bool cq = false) {
    Move m; m.from = from; m.to = to; m.promo = promo;
    m.isEP = ep; m.isCastleK = ck; m.isCastleQ = cq;
    return m;
}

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

GameState state;
vector<GameState> undoStack;
vector<string> positionHistory;
vector<string> moveLog;
vector<string> coordHistory;
vector<Move> currentLegal;
bool gameOver = false;
bool started = false;
string statusText = "White to move";
int selectedFrom = -1;
int hoverSq = -1; // square under the mouse (v1.15 hover frame)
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
// a captured piece's flight to its tray slot (v1.16): it holds on
// its square for the impact, then arcs to the tray, shrinking to
// tray size, and the tray starts drawing it the frame it lands
struct CapFlight {
    bool active = false;
    int code = 0;
    float sx = 0, sz = 0, tx = 0, tz = 0;
    float t = 0.0f, dur = 0.6f;
};
CapFlight capFlight;
float promoSpin = 0.0f;
int lastTickMs = 0;
void OnTimer(int);
void KickTimer();
int hintFrom = -1, hintTo = -1;
int hintUntilMs = 0;
string hintText;

// ----------------------------- v1.4: time controls, themes, review -----------------------------
struct TimeControl { const char* name; float base; float inc; };
const TimeControl TC_LIST[6] = {
    {"10+0", 600.0f, 0.0f}, {"5+0", 300.0f, 0.0f}, {"3+2", 180.0f, 2.0f},
    {"5+3", 300.0f, 3.0f}, {"15+10", 900.0f, 10.0f}, {"No clock", 0.0f, 0.0f}
};
int tcIndex = 0;        // chosen preset (applies at Restart)
int activeTc = 0;       // preset the current game's clocks came from
bool clocksOn = true;

struct Theme { const char* name; float light[3]; float dark[3]; float frame[3]; float coord[3]; };
const Theme THEMES[4] = {
    {"Classic",    {1.00f, 1.00f, 1.00f}, {0.00f, 0.00f, 0.00f}, {0.45f, 0.30f, 0.16f}, {0.87f, 0.79f, 0.63f}},
    {"Walnut",     {0.93f, 0.85f, 0.71f}, {0.52f, 0.35f, 0.19f}, {0.30f, 0.19f, 0.10f}, {0.85f, 0.75f, 0.58f}},
    {"Tournament", {0.95f, 0.93f, 0.82f}, {0.24f, 0.44f, 0.29f}, {0.16f, 0.26f, 0.18f}, {0.80f, 0.85f, 0.75f}},
    {"Slate",      {0.78f, 0.83f, 0.88f}, {0.33f, 0.40f, 0.51f}, {0.20f, 0.22f, 0.26f}, {0.75f, 0.79f, 0.84f}}
};
int themeIndex = 0;

bool reviewing = false;
int reviewPly = -1;
GameState liveBackup;
void ExitReview();
int EvalBoard(const GameState& s);

// v1.5: resign + draw-offer state
bool resignArmed = false;
int resignArmUntilMs = 0;
bool drawOfferPending = false;
bool drawOfferByWhite = false;
int lastDrawDeclinePly = -1;

// v1.6: UI states, menu, music
enum UiState { UI_MENU, UI_CONTROLS, UI_GAME, UI_SETTINGS, UI_GRAPHICS };
UiState ui = UI_MENU;
bool paused = false;
int menuSel = 0;
int pauseSel = 0;
int controlsReturn = 0; // 0 = main menu, 1 = pause
int settingsSel = 0;
int settingsReturn = 0; // 0 = main menu, 1 = pause
int graphicsSel = 0;    // graphics tab state (functions live below)
int graphicsReturn = 0; // 0 = main menu, 1 = pause
int arrowPopRow = -1, arrowPopDir = 0, arrowPopStartMs = 0;
bool playAsBlack = false;
string menuStatus;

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
    k += to_string(s.ep);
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
    if (currentLegal.empty()) {
        gameOver = true;
        statusText = inChk ? (state.wt ? "Checkmate - Black wins!" : "Checkmate - White wins!")
                           : "Stalemate - Draw";
    }
    else if (state.half >= 100) { gameOver = true; statusText = "Draw - fifty-move rule"; }
    else if (InsufficientMaterial(state)) { gameOver = true; statusText = "Draw - insufficient material"; }
    else {
        string key = PositionKey(state);
        int count = 0;
        for (size_t i = 0; i < positionHistory.size(); i++) if (positionHistory[i] == key) count++;
        if (count >= 3) { gameOver = true; statusText = "Draw - threefold repetition"; }
        else statusText = string(state.wt ? "White" : "Black") + " to move" + (inChk ? " - Check!" : "");
    }
}

void DoMove(const Move& m, bool instant = false) {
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
    hintText.clear();
    EvaluateEnd();
    if (InCheck(state, state.wt)) note += (currentLegal.empty() ? "#" : "+");
    moveLog.push_back(note);
    if (!instant) Snd(gameOver ? 2 : InCheck(state, state.wt) ? 3 : capture ? 1 : 0);
    if (!instant && aiEnabled && !gameOver && state.wt == aiPlaysWhite) aiAfterAnim = true;
    glutPostRedisplay();
}

void Undo() {
    if (reviewing) { ExitReview(); glutPostRedisplay(); return; }
    if (undoStack.empty()) return;
    int n = (aiEnabled && undoStack.size() >= 2) ? 2 : 1;
    while (n-- > 0 && !undoStack.empty()) {
        state = undoStack.back(); undoStack.pop_back();
        if (!positionHistory.empty()) positionHistory.pop_back();
        if (!moveLog.empty()) moveLog.pop_back();
        if (!coordHistory.empty()) coordHistory.pop_back();
    }
    selectedFrom = -1;
    promoPending = false;
    aiPending = false;
    aiAfterAnim = false;
    anim.active = false;
    capFlight.active = false;
    hintFrom = hintTo = -1;
    hintText.clear();
    lastMoveFrom = lastMoveTo = -1;
    EvaluateEnd();
    glutPostRedisplay();
}

void Restart() {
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
    hintText.clear();
    started = false;
    lastMoveFrom = lastMoveTo = -1;
    EvaluateEnd();
    if (aiEnabled && !gameOver && state.wt == aiPlaysWhite) { aiPending = true; aiWait = 0.0f; }
    glutPostRedisplay();
}

// ----------------------------- PGN save / load -----------------------------
string GameResult() {
    if (!gameOver) return "*";
    if (statusText.find("White wins") != string::npos) return "1-0";
    if (statusText.find("Black wins") != string::npos) return "0-1";
    return "1/2-1/2";
}

string BuildPGN() {
    char dateBuf[16];
    time_t nowT = time(0);
    tm* lt = localtime(&nowT);
    strftime(dateBuf, sizeof(dateBuf), "%Y.%m.%d", lt);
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

void SavePGN() {
    ofstream out("game.pgn");
    if (!out) { statusText = "Could not write game.pgn"; return; }
    out << BuildPGN();
    out.close();
    statusText = "Saved to game.pgn";
    glutPostRedisplay();
}

bool ParsePGN(const string& text) {
    // strip tag pairs [ ... ] and { ... } comments, then tokenise
    string body;
    bool inTag = false, inBrace = false;
    for (size_t i = 0; i < text.size(); i++) {
        char ch = text[i];
        if (inTag) { if (ch == ']') inTag = false; continue; }
        if (inBrace) { if (ch == '}') inBrace = false; continue; }
        if (ch == '[') { inTag = true; continue; }
        if (ch == '{') { inBrace = true; continue; }
        if (ch == ';') { while (i < text.size() && text[i] != '\n') i++; continue; }
        body += ch;
    }
    Restart();
    stringstream ss(body);
    string tok;
    int applied = 0;
    while (ss >> tok) {
        // skip move numbers like "1." or "3..."
        bool isNum = true;
        for (size_t i = 0; i < tok.size(); i++) {
            char ch = tok[i];
            if ((ch >= '0' && ch <= '9') || ch == '.') continue;
            isNum = false; break;
        }
        if (isNum) continue;
        if (tok == "1-0" || tok == "0-1" || tok == "1/2-1/2" || tok == "*") break;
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
            char buf[128];
            snprintf(buf, sizeof(buf), "PGN load stopped at '%s' after %d moves", san.c_str(), applied);
            statusText = buf;
            glutPostRedisplay();
            return false;
        }
    }
    aiPending = aiEnabled && !gameOver && state.wt == aiPlaysWhite;
    aiWait = 0.0f;
    char buf[96];
    snprintf(buf, sizeof(buf), "Loaded %d moves from PGN - %s", applied,
             gameOver ? statusText.c_str() : (state.wt ? "White to move" : "Black to move"));
    if (!gameOver) statusText = buf;
    else { string s = buf; statusText = s; }
    glutPostRedisplay();
    return true;
}

bool LoadPGN() {
    ifstream in("game.pgn");
    if (!in) { statusText = "game.pgn not found next to the game"; glutPostRedisplay(); return false; }
    stringstream ss;
    ss << in.rdbuf();
    return ParsePGN(ss.str());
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
    char buf[128];
    snprintf(buf, sizeof(buf), "Reviewing move %d of %d - U for live",
             ply, (int)moveLog.size());
    statusText = buf;
}

void EnterReview() {
    if (reviewing || moveLog.empty() || promoPending || anim.active) return;
    liveBackup = state;
    reviewing = true;
    hintFrom = hintTo = -1;
    hintText.clear();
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
    EvaluateEnd();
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

// ----------------------------- v1.5: resign & draw offers -----------------------------
void Resign() {
    if (gameOver || reviewing || promoPending) return;
    int now = glutGet(GLUT_ELAPSED_TIME);
    if (!resignArmed || now > resignArmUntilMs) {
        resignArmed = true;
        resignArmUntilMs = now + 4000;
        statusText = string(state.wt ? "White" : "Black") + " - press X again to resign";
        glutPostRedisplay();
        return;
    }
    resignArmed = false;
    gameOver = true;
    aiPending = false;
    aiAfterAnim = false;
    statusText = state.wt ? "White resigned - Black wins!" : "Black resigned - White wins!";
    Snd(2);
    glutPostRedisplay();
}

void OfferDraw() {
    if (gameOver || reviewing || promoPending || anim.active) return;
    if (aiEnabled) {
        if (state.wt == aiPlaysWhite) return; // offers only on the human's turn
        if ((int)moveLog.size() == lastDrawDeclinePly) {
            statusText = "The AI already declined - play a move first";
            glutPostRedisplay();
            return;
        }
        int eval = EvalBoard(state);
        int aiEval = aiPlaysWhite ? eval : -eval;
        if (aiEval <= 50) {
            gameOver = true;
            statusText = "Draw - agreed with the AI";
            Snd(2);
        } else {
            lastDrawDeclinePly = (int)moveLog.size();
            statusText = "The AI declines the draw";
        }
        glutPostRedisplay();
        return;
    }
    // two-player: the other side accepts with D on their turn
    if (drawOfferPending && drawOfferByWhite != state.wt) {
        drawOfferPending = false;
        gameOver = true;
        statusText = "Draw - agreed";
        Snd(2);
    } else if (drawOfferPending) {
        statusText = "Draw already offered - waiting for the reply";
    } else {
        drawOfferPending = true;
        drawOfferByWhite = state.wt;
        statusText = string("Draw offered - ") + (state.wt ? "Black" : "White") + ": D accepts, a move declines";
    }
    glutPostRedisplay();
}

void GameOverParts(string& title, string& sub) {
    bool whiteWins = statusText.find("White wins") != string::npos;
    if (statusText.rfind("Checkmate", 0) == 0) { title = whiteWins ? "White wins" : "Black wins"; sub = "by checkmate"; }
    else if (statusText.rfind("Stalemate", 0) == 0) { title = "Draw"; sub = "by stalemate"; }
    else if (statusText.rfind("Time", 0) == 0) { title = whiteWins ? "White wins" : "Black wins"; sub = "on time"; }
    else if (statusText.find("resigned") != string::npos) { title = whiteWins ? "White wins" : "Black wins"; sub = "by resignation"; }
    else if (statusText.rfind("Draw", 0) == 0 && statusText.size() > 7) { title = "Draw"; sub = statusText.substr(7); }
    else { title = "Game over"; sub = statusText; }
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
    sort(mv.begin(), mv.end(), [&](const Move& a, const Move& b) {
        return MoveScore(s, a) > MoveScore(s, b);
    });
}

// think-time budget (v1.12.2): iterative deepening under a hard
// deadline - the search unwinds when the budget is spent and the
// best move of the last COMPLETED depth is played.
int searchDeadlineMs = 2000000000;
bool searchAborted = false;
long searchNodes = 0;
inline void SearchTick() {
    if ((++searchNodes & 1023) == 0 && glutGet(GLUT_ELAPSED_TIME) > searchDeadlineMs)
        searchAborted = true;
}

int Quiescence(GameState& s, int alpha, int beta) {
    if (searchAborted) return 0;
    SearchTick();
    bool inChk = InCheck(s, s.wt);
    int stand = EvalSide(s);
    if (!inChk) {
        if (stand >= beta) return beta;
        if (stand > alpha) alpha = stand;
    }
    vector<Move> mv = LegalMoves(s, s.wt);
    if (mv.empty()) {
        if (inChk) return -100000;
        return stand;
    }
    OrderMoves(s, mv);
    for (size_t i = 0; i < mv.size(); i++) {
        const Move& m = mv[i];
        if (!inChk && s.b[m.to] == 0 && !m.isEP && m.promo == 0) continue;
        GameState child = s;
        Apply(child, m);
        int sc = -Quiescence(child, -beta, -alpha);
        if (sc >= beta) return beta;
        if (sc > alpha) alpha = sc;
    }
    return alpha;
}

int Search(GameState& s, int depth, int alpha, int beta) {
    if (searchAborted) return 0;
    SearchTick();
    if (depth == 0) return Quiescence(s, alpha, beta);
    vector<Move> mv = LegalMoves(s, s.wt);
    if (mv.empty()) {
        if (InCheck(s, s.wt)) return -100000 - depth;
        return 0;
    }
    if (s.half >= 100) return 0;
    OrderMoves(s, mv);
    int best = -2000000;
    for (size_t i = 0; i < mv.size(); i++) {
        GameState child = s;
        Apply(child, mv[i]);
        int sc = -Search(child, depth - 1, -beta, -alpha);
        if (sc > best) best = sc;
        if (best > alpha) alpha = best;
        if (alpha >= beta) break;
    }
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

bool TryBookMove(Move& out) {
    string hist;
    for (size_t i = 0; i < coordHistory.size(); i++) {
        if (i) hist += ' ';
        hist += coordHistory[i];
    }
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
    string pick = nextMoves[rand() % nextMoves.size()];
    int from = (pick[1] - '1' >= 0) ? (7 - (pick[1] - '1')) * 8 + (pick[0] - 'a') : -1;
    int to = (7 - (pick[3] - '1')) * 8 + (pick[2] - 'a');
    if (from < 0) return false;
    vector<Move> legal = LegalMoves(state, state.wt);
    for (size_t i = 0; i < legal.size(); i++) {
        if (legal[i].from == from && legal[i].to == to && legal[i].promo == 0) {
            out = legal[i];
            return true;
        }
    }
    return false;
}

// ----------------------------- AI & hint -----------------------------
bool RootIteration(int depth, int tolerance, Move& out, int& outScore) {
    searchAborted = false;
    vector<Move> mv = LegalMoves(state, state.wt);
    if (mv.empty()) return false;
    OrderMoves(state, mv);
    int bestScore = -2000000;
    vector<Move> best;
    for (size_t i = 0; i < mv.size(); i++) {
        GameState child = state;
        Apply(child, mv[i]);
        int sc = -Search(child, depth - 1, -2000000, 2000000);
        if (searchAborted) return false; // partial iteration - discard it whole
        if (sc > bestScore + tolerance) { bestScore = sc; best.clear(); best.push_back(mv[i]); }
        else if (sc >= bestScore - tolerance) { if (sc > bestScore) bestScore = sc; best.push_back(mv[i]); }
    }
    if (best.empty()) return false;
    outScore = bestScore;
    out = best[rand() % best.size()];
    return true;
}

void AIMove() {
    Move bookMove;
    if (TryBookMove(bookMove)) { DoMove(bookMove); return; }
    vector<Move> mv = LegalMoves(state, state.wt);
    if (mv.empty()) return;
    if (aiLevel == 0 && mv.size() > 1 && rand() % 8 == 0) {
        DoMove(mv[rand() % mv.size()]);
        return;
    }
    int maxDepth = (aiLevel == 0) ? 2 : (aiLevel == 1) ? 3 : 4;
    int tolerance = (aiLevel == 0) ? 120 : 15;
    int budgetMs = (aiLevel == 0) ? 300 : (aiLevel == 1) ? 800 : 1500;
    searchNodes = 0;
    searchDeadlineMs = glutGet(GLUT_ELAPSED_TIME) + budgetMs;
    Move chosen = mv[0];
    bool have = false;
    for (int d = 1; d <= maxDepth; d++) {
        Move cand; int candScore = 0;
        if (RootIteration(d, tolerance, cand, candScore)) {
            chosen = cand;
            have = true;
            if (candScore > 90000) break; // forced mate - stop thinking
        }
        if (searchAborted) break;
    }
    searchDeadlineMs = 2000000000;
    if (have) { DoMove(chosen); return; }
    OrderMoves(state, mv);
    DoMove(mv[0]);
}

void ShowHint() {
    if (gameOver || anim.active || promoPending) return;
    if (aiEnabled && state.wt == aiPlaysWhite) return;
    vector<Move> mv = LegalMoves(state, state.wt);
    if (mv.empty()) return;
    OrderMoves(state, mv);
    int bestScore = -2000000;
    Move best = mv[0];
    searchAborted = false;
    searchNodes = 0;
    searchDeadlineMs = glutGet(GLUT_ELAPSED_TIME) + 600;
    for (size_t i = 0; i < mv.size(); i++) {
        GameState child = state;
        Apply(child, mv[i]);
        int sc = -Search(child, 2, -2000000, 2000000);
        if (searchAborted) break;
        if (sc > bestScore) { bestScore = sc; best = mv[i]; }
    }
    searchDeadlineMs = 2000000000;
    hintFrom = best.from;
    hintTo = best.to;
    hintText = "Hint: " + Notation(state, best, mv);
    hintUntilMs = glutGet(GLUT_ELAPSED_TIME) + 4000;
    glutPostRedisplay();
}

// ----------------------------- rendering -----------------------------
float camTheta = 0.0f;
float camPhi = 39.0f;
float camDist = 12.8f;
// camera targets (v1.11.2): input moves the TARGET, the camera
// eases toward it every frame - bursty mouse events become a glide
float camThetaT = 0.0f;
float camPhiT = 39.0f;
float camDistT = 12.8f;
// cinematic camera (v1.18): an OPTION, never the default — a low,
// close, table-level framing in the Chess Ultra mood. Toggling
// eases the camera to the preset; orbiting stays capped low
// while it is on
void ApplyCinematic() {
    if (settings.cine) { camPhiT = 24.0f; camDistT = 10.2f; }
    else { camPhiT = 39.0f; camDistT = 12.8f; }
}
bool leftDown = false;
bool dragging = false;
int pressX = 0, pressY = 0, lastX = 0, lastY = 0;
int winW = 700, winH = 700;
GLUquadric* gQuad;

void SetTransformations() {
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(45.0, (double)winW / (double)winH, 0.1, 100.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    float phi = camPhi * 3.14159f / 180.0f;
    float theta = camTheta * 3.14159f / 180.0f;
    float ex = camDist * cos(phi) * sin(theta);
    float ey = camDist * sin(phi);
    float ez = camDist * cos(phi) * cos(theta);
    gluLookAt(ex, ey, ez, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0);
}

void Lathe(float pts[][2], int n) {
    for (int i = 0; i < n - 1; i++) {
        float r1 = pts[i][0], y1 = pts[i][1];
        float r2 = pts[i + 1][0], y2 = pts[i + 1][1];
        float h = y2 - y1;
        if (h <= 0.0001f) continue;
        glPushMatrix();
            glTranslatef(0, y1, 0);
            glRotatef(-90.0f, 1, 0, 0);
            gluCylinder(gQuad, r1, r2, h, 36, 1);
        glPopMatrix();
    }
}

void PieceColor(int code) {
    if (code > 0) glColor3f(0.96f, 0.94f, 0.90f);
    else          glColor3f(0.09f, 0.08f, 0.085f);
}

void SetPieceMaterial(int code) {
    PieceColor(code);
    bool hi = (settings.quality == 2); // High: a polished lacquer specular
    if (code > 0) {
        float s = hi ? 0.55f : 0.25f;
        float sp[4] = {s, s, s, 1.0f};
        glMaterialfv(GL_FRONT, GL_SPECULAR, sp);
        glMaterialf(GL_FRONT, GL_SHININESS, hi ? 70.0f : 35.0f);
    } else {
        float s = hi ? 0.95f : 0.65f;
        float sp[4] = {s, s, s, 1.0f};
        glMaterialfv(GL_FRONT, GL_SPECULAR, sp);
        glMaterialf(GL_FRONT, GL_SHININESS, hi ? 100.0f : 60.0f);
    }
}

void PawnShape() {
    float profile[][2] = {
        {0.315f, 0.00f}, {0.315f, 0.025f}, {0.29f, 0.045f}, {0.25f, 0.07f},
        {0.205f, 0.11f}, {0.165f, 0.20f}, {0.155f, 0.28f}, {0.175f, 0.315f},
        {0.20f, 0.34f}, {0.20f, 0.375f}, {0.16f, 0.40f}, {0.125f, 0.42f}
    };
    Lathe(profile, 12);
    glPushMatrix();
        glTranslatef(0, 0.505f, 0);
        glutSolidSphere(0.16, 28, 20);
    glPopMatrix();
}

void RookShape() {
    float profile[][2] = {
        {0.335f, 0.00f}, {0.335f, 0.03f}, {0.305f, 0.055f}, {0.26f, 0.085f},
        {0.215f, 0.14f}, {0.20f, 0.24f}, {0.205f, 0.36f}, {0.235f, 0.42f},
        {0.25f, 0.46f}, {0.25f, 0.58f}, {0.235f, 0.60f}, {0.10f, 0.615f}, {0.0f, 0.62f}
    };
    Lathe(profile, 13);
    for (int i = 0; i < 4; i++) {
        float sx = (i % 2 == 0) ? -0.155f : 0.155f;
        float sz = (i < 2) ? -0.155f : 0.155f;
        glPushMatrix();
            glTranslatef(sx, 0.65f, sz);
            glScalef(0.12f, 0.10f, 0.12f);
            glutSolidCube(1.0);
        glPopMatrix();
    }
}

// The knight's head: a horse-head silhouette in the (forward, up) plane,
// extruded sideways — the flat carved look of a real wooden knight.
void KnightHead() {
    static const float prof[8][2] = {   // (z forward, y up)
        {-0.20f, 0.00f}, {-0.21f, 0.30f}, {-0.14f, 0.47f}, {0.02f, 0.47f},
        {0.14f, 0.33f}, {0.21f, 0.15f}, {0.18f, 0.05f}, {0.05f, 0.00f}
    };
    const float hx = 0.105f;
    glNormal3f(1, 0, 0);
    glBegin(GL_POLYGON);
    for (int i = 0; i < 8; i++) glVertex3f(hx, prof[i][1], prof[i][0]);
    glEnd();
    glNormal3f(-1, 0, 0);
    glBegin(GL_POLYGON);
    for (int i = 7; i >= 0; i--) glVertex3f(-hx, prof[i][1], prof[i][0]);
    glEnd();
    float cz = 0.0f, cy = 0.235f;
    for (int i = 0; i < 8; i++) {
        int j = (i + 1) % 8;
        float z1 = prof[i][0], y1 = prof[i][1], z2 = prof[j][0], y2 = prof[j][1];
        float ez = z2 - z1, ey = y2 - y1;
        float nz = ey, ny = -ez;
        float mz = (z1 + z2) / 2 - cz, my = (y1 + y2) / 2 - cy;
        if (nz * mz + ny * my < 0) { nz = -nz; ny = -ny; }
        float len = sqrt(nz * nz + ny * ny);
        if (len < 1e-6f) continue;
        glNormal3f(0, ny / len, nz / len);
        glBegin(GL_QUADS);
            glVertex3f(-hx, y1, z1);
            glVertex3f(hx, y1, z1);
            glVertex3f(hx, y2, z2);
            glVertex3f(-hx, y2, z2);
        glEnd();
    }
}

void KnightShape(bool white) {
    float profile[][2] = {
        {0.325f, 0.00f}, {0.325f, 0.03f}, {0.295f, 0.055f}, {0.25f, 0.085f},
        {0.205f, 0.14f}, {0.21f, 0.24f}, {0.235f, 0.30f}, {0.225f, 0.33f},
        {0.10f, 0.345f}, {0.0f, 0.35f}
    };
    Lathe(profile, 10);
    glPushMatrix();
        glTranslatef(0, 0.30f, 0);
        if (white) glRotatef(180.0f, 0, 1, 0);   // profile faces +z; white faces -z
        glScalef(0.9f, 0.9f, 0.9f);
        KnightHead();
        // muzzle: a rounded snout so the head also reads from the front
        glPushMatrix();
            glTranslatef(0, 0.10f, 0.16f);
            glScalef(0.075f, 0.065f, 0.13f);
            glutSolidSphere(1.0, 16, 12);
        glPopMatrix();
        // ears
        glPushMatrix();
            glTranslatef(-0.045f, 0.46f, -0.10f);
            glRotatef(-15.0f, 1, 0, 0);
            glutSolidCone(0.032, 0.10, 10, 3);
        glPopMatrix();
        glPushMatrix();
            glTranslatef(0.045f, 0.46f, -0.10f);
            glRotatef(-15.0f, 1, 0, 0);
            glutSolidCone(0.032, 0.10, 10, 3);
        glPopMatrix();
        // eyes
        glColor3f(0.04f, 0.04f, 0.04f);
        glPushMatrix();
            glTranslatef(-0.108f, 0.36f, 0.04f);
            glutSolidSphere(0.018, 10, 8);
        glPopMatrix();
        glPushMatrix();
            glTranslatef(0.108f, 0.36f, 0.04f);
            glutSolidSphere(0.018, 10, 8);
        glPopMatrix();
        PieceColor(white ? 1 : -1);
    glPopMatrix();
}

void BishopShape(bool white) {
    float dir = white ? -1.0f : 1.0f;
    float profile[][2] = {
        {0.325f, 0.00f}, {0.325f, 0.03f}, {0.295f, 0.055f}, {0.25f, 0.085f},
        {0.20f, 0.15f}, {0.175f, 0.24f}, {0.165f, 0.30f}, {0.195f, 0.335f},
        {0.21f, 0.36f}, {0.205f, 0.385f}, {0.19f, 0.41f}, {0.215f, 0.445f},
        {0.22f, 0.47f}, {0.15f, 0.52f}
    };
    Lathe(profile, 14);
    glPushMatrix();
        glTranslatef(0, 0.585f, 0);
        glScalef(0.88f, 1.32f, 0.88f);
        glutSolidSphere(0.15, 28, 20);
    glPopMatrix();
    if (white) glColor3f(0.78f, 0.75f, 0.68f);
    else       glColor3f(0.24f, 0.22f, 0.22f);
    glPushMatrix();
        glTranslatef(0, 0.585f, dir * 0.082f);
        glRotatef(-32.0f, 0, 0, 1);
        glScalef(0.26f, 0.05f, 0.12f);
        glutSolidCube(1.0);
    glPopMatrix();
    PieceColor(white ? 1 : -1);
    glPushMatrix();
        glTranslatef(0, 0.775f, 0);
        glutSolidCone(0.045, 0.07, 14, 3);
    glPopMatrix();
    glPushMatrix();
        glTranslatef(0, 0.855f, 0);
        glutSolidSphere(0.038, 14, 10);
    glPopMatrix();
}

void QueenShape() {
    float profile[][2] = {
        {0.335f, 0.00f}, {0.335f, 0.03f}, {0.305f, 0.055f}, {0.26f, 0.085f},
        {0.21f, 0.15f}, {0.175f, 0.28f}, {0.17f, 0.38f}, {0.215f, 0.45f},
        {0.23f, 0.49f}, {0.225f, 0.53f}, {0.165f, 0.59f}, {0.175f, 0.66f},
        {0.205f, 0.72f}, {0.215f, 0.78f}, {0.14f, 0.795f}, {0.0f, 0.80f}
    };
    Lathe(profile, 16);
    for (int i = 0; i < 8; i++) {
        float a = i * 45.0f * 3.14159f / 180.0f;
        glPushMatrix();
            glTranslatef(0.185f * cos(a), 0.815f, 0.185f * sin(a));
            glutSolidSphere(0.035, 10, 8);
        glPopMatrix();
    }
    glPushMatrix();
        glTranslatef(0, 0.845f, 0);
        glutSolidSphere(0.058, 14, 10);
    glPopMatrix();
}

void KingShape() {
    float profile[][2] = {
        {0.345f, 0.00f}, {0.345f, 0.03f}, {0.315f, 0.055f}, {0.27f, 0.085f},
        {0.22f, 0.15f}, {0.185f, 0.30f}, {0.18f, 0.42f}, {0.225f, 0.49f},
        {0.24f, 0.53f}, {0.235f, 0.57f}, {0.175f, 0.63f}, {0.19f, 0.70f},
        {0.215f, 0.76f}, {0.22f, 0.80f}, {0.12f, 0.815f}, {0.0f, 0.82f}
    };
    Lathe(profile, 16);
    glPushMatrix();
        glTranslatef(0, 0.925f, 0);
        glScalef(0.075f, 0.25f, 0.075f);
        glutSolidCube(1.0);
    glPopMatrix();
    glPushMatrix();
        glTranslatef(0, 0.955f, 0);
        glScalef(0.20f, 0.075f, 0.075f);
        glutSolidCube(1.0);
    glPopMatrix();
}

// ----------------------------- 3D models -----------------------------
// Real Staunton meshes (Grab3D "Chess Pieces", CC0), one OBJ per piece
// in models/. Loaded once into display lists. Any missing file leaves
// that piece on the built-in lathe fallback below.
GLuint pieceLists[7] = {0, 0, 0, 0, 0, 0, 0};
const float MODEL_ROT[7] = {0, 0, 0, 0, 0, 0, 0};   // per-piece facing fix, degrees
// Blob-shadow radius per piece type, matched to each model's measured
// base (the old fixed 0.36 disc was sized for the wider lathe pieces
// and ringed the slimmer models). Lathe fallback keeps 0.36.
const float MODEL_SHADOW_R[7] = {0, 0.21f, 0.27f, 0.24f, 0.24f, 0.26f, 0.27f};

// -------------------- procedural wood (v1.11) --------------------
// No texture files: the grain is generated at startup - vertical
// streaks like lathe-turned wood. Maple for White, walnut for Black
// (and the board frame).
GLuint woodLightTex = 0, woodDarkTex = 0;
GLuint grainTex = 0, grassTex = 0; // v1.13: neutral grain for squares/stone, mottled grass

float WoodHash(float x, float y) {
    float v = sinf(x * 12.9898f + y * 78.233f) * 43758.5453f;
    return v - floorf(v);
}

void MakeWoodTexture(GLuint& tex, float baseR, float baseG, float baseB, float darkR, float darkG, float darkB) {
    const int S = 256;
    static unsigned char img[256 * 256 * 3];
    for (int y = 0; y < S; y++) {
        for (int x = 0; x < S; x++) {
            float u = x / (float)S, v = y / (float)S;
            float warp = 0.5f * WoodHash(u * 6, v * 6) + 0.25f * WoodHash(u * 24, v * 24);
            float rings = sinf(6.28318f * (u * 14.0f + warp * 1.2f + 0.3f * sinf(v * 18.8496f)));
            float g = powf(0.5f + 0.5f * rings, 1.6f);
            float fine = 0.92f + 0.08f * WoodHash(u * 90, v * 90);
            int idx = (y * S + x) * 3;
            img[idx + 0] = (unsigned char)(255 * (darkR + (baseR - darkR) * g) * fine);
            img[idx + 1] = (unsigned char)(255 * (darkG + (baseG - darkG) * g) * fine);
            img[idx + 2] = (unsigned char)(255 * (darkB + (baseB - darkB) * g) * fine);
        }
    }
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, S, S, 0, GL_RGB, GL_UNSIGNED_BYTE, img);
}

// minimal 24-bit BMP reader (textures ship as .bmp - no decoder needed)
void MakeGrassTexture() {
    const int S = 256;
    static unsigned char img[256 * 256 * 3];
    for (int y = 0; y < S; y++) {
        for (int x = 0; x < S; x++) {
            float u = x / (float)S, v = y / (float)S;
            float mottle = 0.55f * WoodHash(u * 10, v * 10) + 0.45f * WoodHash(u * 40, v * 40);
            float blade = 0.90f + 0.10f * WoodHash(u * 160, v * 160);
            int idx = (y * S + x) * 3;
            img[idx + 0] = (unsigned char)(255 * (0.30f + 0.15f * mottle) * blade);
            img[idx + 1] = (unsigned char)(255 * (0.52f + 0.03f * mottle) * blade);
            img[idx + 2] = (unsigned char)(255 * (0.26f + 0.02f * mottle) * blade);
        }
    }
    glGenTextures(1, &grassTex);
    glBindTexture(GL_TEXTURE_2D, grassTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, S, S, 0, GL_RGB, GL_UNSIGNED_BYTE, img);
}

GLuint LoadBmpTexture(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    unsigned char hdr[54];
    if (fread(hdr, 1, 54, f) != 54) { fclose(f); return 0; }
    int dataOff = *(int*)(hdr + 10);
    int w = *(int*)(hdr + 18);
    int h = *(int*)(hdr + 22);
    short bpp = *(short*)(hdr + 28);
    if (bpp != 24 || w <= 0 || h == 0) { fclose(f); return 0; }
    bool flip = h > 0;
    if (h < 0) h = -h;
    int rowSize = ((w * 3 + 3) / 4) * 4;
    vector<unsigned char> data((size_t)rowSize * h);
    fseek(f, dataOff, SEEK_SET);
    if (fread(data.data(), 1, data.size(), f) != data.size()) { fclose(f); return 0; }
    fclose(f);
    vector<unsigned char> rgb((size_t)w * h * 3);
    for (int y = 0; y < h; y++) {
        int sy = flip ? (h - 1 - y) : y;
        for (int x = 0; x < w; x++) {
            const unsigned char* px = &data[(size_t)sy * rowSize + x * 3];
            unsigned char* dst = &rgb[((size_t)y * w + x) * 3];
            dst[0] = px[2]; dst[1] = px[1]; dst[2] = px[0];
        }
    }
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
    return tex;
}

// -------------------- Rich renderer (v1.20) --------------------
// An opt-in GLSL path for the 3D world: per-pixel lighting, normal
// mapping (derivative cotangent frame - no tangents needed), and
// AO / roughness / metalness from the ARM maps Poly Haven ships.
// Geometry, display lists and draw order are untouched; the shader
// only changes how light is computed. Classic stays the default and
// the fallback: if the program fails to build, Rich silently does
// nothing. Colour semantics mirror the fixed pipeline (glColor is
// the material colour, COLOR_MATERIAL style; texture modulates).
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
typedef void (*PFNUNIFORM3F)(GLint, GLfloat, GLfloat, GLfloat);
typedef void (*PFNACTIVETEX)(GLenum);
static PFNCREATESHADER pCreateShader = 0;
static PFNSHADERSOURCE pShaderSource = 0;
static PFNCOMPILESHADER pCompileShader = 0;
static PFNGETSHADERIV pGetShaderiv = 0;
static PFNGETSHADERINFOLOG pGetShaderInfoLog = 0;
static PFNCREATEPROGRAM pCreateProgram = 0;
static PFNATTACHSHADER pAttachShader = 0;
static PFNLINKPROGRAM pLinkProgram = 0;
static PFNGETPROGRAMIV pGetProgramiv = 0;
static PFNUSEPROGRAM pUseProgram = 0;
static PFNGETUNIFORMLOC pGetUniformLocation = 0;
static PFNUNIFORM1I pUniform1i = 0;
static PFNUNIFORM1F pUniform1f = 0;
static PFNUNIFORM3F pUniform3f = 0;
static PFNACTIVETEX pActiveTexture = 0;

static GLuint richProg = 0;
static bool richOK = false;
static GLint uLocTex = -1, uLocNor = -1, uLocArm = -1, uLocFlat = -1,
             uLocFog = -1, uLocUp = -1, uLocLampDir = -1, uLocNorStr = -1,
             uLocEnvMap = -1, uLocEnvIrr = -1, uLocEnvOK = -1, uLocLampW = -1;
static GLuint richWhiteTex = 0, richFlatNorTex = 0, richDefArmTex = 0;
static GLuint richEnvTex = 0, richEnvIrrTex = 0;

static const char* RICH_VS =
    "varying vec3 vN; varying vec3 vEyePos; varying vec2 vUv;\n"
    "varying vec4 vColor; varying float vFogDepth;\n"
    "varying vec3 vWorldN; varying vec3 vWorldPos;\n"
    "void main() {\n"
    "    vec4 mv = gl_ModelViewMatrix * gl_Vertex;\n"
    "    vEyePos = mv.xyz; vFogDepth = -mv.z;\n"
    "    vN = gl_NormalMatrix * gl_Normal;\n"
    "    mat3 Rt = transpose(mat3(gl_ModelViewMatrix));\n"
    "    vWorldN = Rt * vN;\n"
    "    vWorldPos = Rt * mv.xyz - Rt * vec3(gl_ModelViewMatrix[3]);\n"
    "    vUv = gl_MultiTexCoord0.xy;\n"
    "    vColor = gl_Color;\n"
    "    gl_Position = gl_ProjectionMatrix * mv;\n"
    "}\n";

static const char* RICH_FS =
    "uniform sampler2D uTex; uniform sampler2D uNor; uniform sampler2D uArm;\n"
    "uniform sampler2D uEnvMap; uniform sampler2D uEnvIrr;\n"
    "uniform float uFlat; uniform float uFogOn; uniform float uNorStrength;\n"
    "uniform float uEnvOK;\n"
    "uniform vec3 uUpEye; uniform vec3 uLampDirEye; uniform vec3 uLampDirW;\n"
    "varying vec3 vN; varying vec3 vEyePos; varying vec2 vUv;\n"
    "varying vec4 vColor; varying float vFogDepth;\n"
    "varying vec3 vWorldN; varying vec3 vWorldPos;\n"
    "vec3 PerturbNormal(vec3 N, vec3 p, vec2 uv, vec3 mapN) {\n"
    "    vec3 q0 = dFdx(p); vec3 q1 = dFdy(p);\n"
    "    vec2 st0 = dFdx(uv); vec2 st1 = dFdy(uv);\n"
    "    if (dot(st0, st0) + dot(st1, st1) < 1e-10) return N;\n"
    "    vec3 S = normalize(q0 * st1.t - q1 * st0.t);\n"
    "    vec3 T = normalize(-q0 * st1.s + q1 * st0.s);\n"
    "    return normalize(mat3(S, T, N) * mapN);\n"
    "}\n"
    "vec3 EnvColor(vec3 R) {\n"
    "    float up = dot(R, uUpEye) * 0.5 + 0.5;\n"
    "    vec3 c = mix(vec3(0.10, 0.075, 0.055), vec3(0.40, 0.35, 0.28), pow(clamp(up, 0.0, 1.0), 1.4));\n"
    "    float lobe = pow(max(dot(R, uLampDirEye), 0.0), 18.0);\n"
    "    return c + vec3(1.0, 0.85, 0.60) * lobe * 0.9;\n"
    "}\n"
    "vec2 EnvUV(vec3 d) {\n"
    "    return vec2(atan(d.z, d.x) * 0.15915494 + 0.5,\n"
    "                acos(clamp(d.y, -1.0, 1.0)) * 0.31830989);\n"
    "}\n"
    "vec3 EnvIrradiance(vec3 wN) {\n"
    "    if (uEnvOK < 0.5) return vec3(0.30, 0.26, 0.20);\n"
    "    vec3 c = texture2D(uEnvIrr, EnvUV(normalize(wN))).rgb;\n"
    "    return pow(c, vec3(2.2)) * 2.6;\n"
    "}\n"
    "vec3 EnvReflect(vec3 wR, vec3 Reye, float rough) {\n"
    "    if (uEnvOK < 0.5) return EnvColor(Reye);\n"
    "    float er = rough * 0.7 + 0.3;\n"
    "    vec3 c = texture2D(uEnvMap, EnvUV(normalize(wR)), er * er * 6.0).rgb;\n"
    "    vec3 e = pow(c, vec3(2.2)) * 3.0;\n"
    "    float lobe = pow(max(dot(normalize(wR), uLampDirW), 0.0), 24.0);\n"
    "    return e + vec3(1.0, 0.85, 0.60) * lobe * 1.2;\n"
    "}\n"
    "vec3 ACES(vec3 x) {\n"
    "    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);\n"
    "}\n"
    "void main() {\n"
    "    vec4 outCol;\n"
    "    if (uFlat > 0.5) {\n"
    "        outCol = vColor;\n"
    "        if (uFogOn > 0.5) {\n"
    "            float f = 1.0 - exp(-gl_Fog.density * gl_Fog.density * vFogDepth * vFogDepth);\n"
    "            outCol.rgb = mix(outCol.rgb, gl_Fog.color.rgb, clamp(f, 0.0, 1.0));\n"
    "        }\n"
    "    } else {\n"
    "        vec3 N = normalize(vN);\n"
    "        vec3 mapN = texture2D(uNor, vUv).rgb * 2.0 - 1.0;\n"
    "        mapN.xy *= uNorStrength;\n"
    "        if (dot(mapN, mapN) > 0.001) N = PerturbNormal(N, vEyePos, vUv, normalize(mapN));\n"
    "        vec4 arm = texture2D(uArm, vUv);\n"
    "        float ao = mix(0.35, 1.0, arm.r);\n"
    "        float rough = clamp(arm.g, 0.05, 1.0);\n"
    "        float metal = arm.b;\n"
    "        vec3 alb = pow(texture2D(uTex, vUv).rgb * vColor.rgb, vec3(2.2));\n"
    "        vec3 V = normalize(-vEyePos);\n"
    "        vec3 Lp = gl_LightSource[0].position.xyz;\n"
    "        vec3 L = normalize(Lp - vEyePos);\n"
    "        vec3 H = normalize(L + V);\n"
    "        float ndl = max(dot(N, L), 0.0);\n"
    "        vec3 wN = normalize(vWorldN);\n"
    "        vec3 wV = normalize(-vWorldPos);\n"
    "        vec3 wR = reflect(-wV, wN);\n"
    "        vec3 irr = EnvIrradiance(wN);\n"
    "        vec3 col = alb * (gl_LightSource[0].ambient.rgb * 0.30 + irr * 0.65 + vec3(0.10)) * ao;\n"
    "        col += alb * gl_LightSource[0].diffuse.rgb * ndl * (0.45 + 0.55 * ao) * 1.25;\n"
    "        float shin = mix(120.0, 8.0, rough);\n"
    "        float spec = pow(max(dot(N, H), 0.0), shin) * step(0.0, ndl);\n"
    "        vec3 specCol = mix(vec3(1.0), alb, metal) * mix(0.30, 1.0, metal);\n"
    "        col += gl_LightSource[0].diffuse.rgb * spec * specCol * (1.0 - rough * 0.55);\n"
    "        vec3 R = reflect(-V, N);\n"
    "        float fres = 0.04 + 0.96 * pow(1.0 - max(dot(N, V), 0.0), 5.0);\n"
    "        col += EnvReflect(wR, R, rough) * mix(fres, 1.0, metal) * mix(vec3(1.0), alb, metal)\n"
    "             * (1.0 - rough * rough) * ao;\n"
    "        if (uFogOn > 0.5) {\n"
    "            float f = 1.0 - exp(-gl_Fog.density * gl_Fog.density * vFogDepth * vFogDepth);\n"
    "            col = mix(col, pow(gl_Fog.color.rgb, vec3(2.2)), clamp(f, 0.0, 1.0));\n"
    "        }\n"
    "        col = ACES(col * 1.6);\n"
    "        col = pow(col, vec3(1.0 / 2.2));\n"
    "        outCol = vec4(col, vColor.a);\n"
    "    }\n"
    "    gl_FragColor = outCol;\n"
    "}\n";

// the environment pair (v1.22): a 24-bit BMP equirect, the sharp
// one mipmapped so roughness can blur it in the shader
static GLuint RichLoadEnvTex(const char* path, bool mip) {
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    unsigned char hdr[54];
    if (fread(hdr, 1, 54, f) != 54) { fclose(f); return 0; }
    int dataOff = *(int*)(hdr + 10);
    int w = *(int*)(hdr + 18);
    int h = *(int*)(hdr + 22);
    short bpp = *(short*)(hdr + 28);
    if (bpp != 24 || w <= 0 || h == 0) { fclose(f); return 0; }
    bool flip = h > 0;
    if (h < 0) h = -h;
    int rowSize = ((w * 3 + 3) / 4) * 4;
    vector<unsigned char> data((size_t)rowSize * h);
    fseek(f, dataOff, SEEK_SET);
    if (fread(data.data(), 1, data.size(), f) != data.size()) { fclose(f); return 0; }
    fclose(f);
    vector<unsigned char> rgb((size_t)w * h * 3);
    for (int y = 0; y < h; y++) {
        int sy = flip ? (h - 1 - y) : y;
        for (int x = 0; x < w; x++) {
            const unsigned char* px = &data[(size_t)sy * rowSize + x * 3];
            unsigned char* dst = &rgb[((size_t)y * w + x) * 3];
            dst[0] = px[2]; dst[1] = px[1]; dst[2] = px[0];
        }
    }
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (mip) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGB, w, h, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
    } else {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
    }
    return tex;
}

static GLuint RichSolidTex(unsigned char r, unsigned char g, unsigned char b) {
    unsigned char px[3] = {r, g, b};
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 1, 1, 0, GL_RGB, GL_UNSIGNED_BYTE, px);
    return t;
}

static GLuint RichCompile(GLenum type, const char* src) {
    GLuint sh = pCreateShader(type);
    pShaderSource(sh, 1, &src, 0);
    pCompileShader(sh);
    GLint ok = 0;
    pGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        pGetShaderInfoLog(sh, sizeof(log), 0, log);
        fprintf(stderr, "Rich shader compile failed: %s\n", log);
        return 0;
    }
    return sh;
}

static void* RichGetProc(const char* name) {
#ifdef _WIN32
    return (void*)wglGetProcAddress(name);
#else
    return (void*)glXGetProcAddress((const GLubyte*)name);
#endif
}

void InitRichRenderer() {
    if (richOK) return;
    pCreateShader = (PFNCREATESHADER)RichGetProc("glCreateShader");
    pShaderSource = (PFNSHADERSOURCE)RichGetProc("glShaderSource");
    pCompileShader = (PFNCOMPILESHADER)RichGetProc("glCompileShader");
    pGetShaderiv = (PFNGETSHADERIV)RichGetProc("glGetShaderiv");
    pGetShaderInfoLog = (PFNGETSHADERINFOLOG)RichGetProc("glGetShaderInfoLog");
    pCreateProgram = (PFNCREATEPROGRAM)RichGetProc("glCreateProgram");
    pAttachShader = (PFNATTACHSHADER)RichGetProc("glAttachShader");
    pLinkProgram = (PFNLINKPROGRAM)RichGetProc("glLinkProgram");
    pGetProgramiv = (PFNGETPROGRAMIV)RichGetProc("glGetProgramiv");
    pUseProgram = (PFNUSEPROGRAM)RichGetProc("glUseProgram");
    pGetUniformLocation = (PFNGETUNIFORMLOC)RichGetProc("glGetUniformLocation");
    pUniform1i = (PFNUNIFORM1I)RichGetProc("glUniform1i");
    pUniform1f = (PFNUNIFORM1F)RichGetProc("glUniform1f");
    pUniform3f = (PFNUNIFORM3F)RichGetProc("glUniform3f");
    pActiveTexture = (PFNACTIVETEX)RichGetProc("glActiveTexture");
    if (!pCreateShader || !pUseProgram || !pActiveTexture) return;
    GLuint vs = RichCompile(GL_VERTEX_SHADER, RICH_VS);
    GLuint fs = RichCompile(GL_FRAGMENT_SHADER, RICH_FS);
    if (!vs || !fs) return;
    richProg = pCreateProgram();
    pAttachShader(richProg, vs);
    pAttachShader(richProg, fs);
    pLinkProgram(richProg);
    GLint ok = 0;
    pGetProgramiv(richProg, GL_LINK_STATUS, &ok);
    if (!ok) { richProg = 0; return; }
    uLocTex = pGetUniformLocation(richProg, "uTex");
    uLocNor = pGetUniformLocation(richProg, "uNor");
    uLocArm = pGetUniformLocation(richProg, "uArm");
    uLocFlat = pGetUniformLocation(richProg, "uFlat");
    uLocFog = pGetUniformLocation(richProg, "uFogOn");
    uLocUp = pGetUniformLocation(richProg, "uUpEye");
    uLocLampDir = pGetUniformLocation(richProg, "uLampDirEye");
    uLocNorStr = pGetUniformLocation(richProg, "uNorStrength");
    uLocEnvMap = pGetUniformLocation(richProg, "uEnvMap");
    uLocEnvIrr = pGetUniformLocation(richProg, "uEnvIrr");
    uLocEnvOK = pGetUniformLocation(richProg, "uEnvOK");
    uLocLampW = pGetUniformLocation(richProg, "uLampDirW");
    richWhiteTex = RichSolidTex(255, 255, 255);
    richFlatNorTex = RichSolidTex(128, 128, 255);
    richDefArmTex = RichSolidTex(255, 128, 0); // AO 1, roughness 0.5, no metal
    richEnvTex = RichLoadEnvTex("textures/env_map.bmp", true);
    richEnvIrrTex = RichLoadEnvTex("textures/env_irr.bmp", false);
    richOK = true;
}

bool RichActive() { return settings.rich && richOK; }

// binds the three default maps; textured draws rebind unit 0 (and
// the room models units 1/2) with their own maps as they go
void RichBegin(bool fogOn, float lampX, float lampY, float lampZ) {
    if (!RichActive()) return;
    pUseProgram(richProg);
    pUniform1i(uLocTex, 0);
    pUniform1i(uLocNor, 1);
    pUniform1i(uLocArm, 2);
    pUniform1i(uLocEnvMap, 3);
    pUniform1i(uLocEnvIrr, 4);
    pUniform1f(uLocEnvOK, (richEnvTex && richEnvIrrTex) ? 1.0f : 0.0f);
    {
        float ll = sqrtf(lampX * lampX + lampY * lampY + lampZ * lampZ);
        if (ll > 0.001f) pUniform3f(uLocLampW, lampX / ll, lampY / ll, lampZ / ll);
    }
    pUniform1f(uLocFlat, 0.0f);
    pUniform1f(uLocFog, fogOn ? 1.0f : 0.0f);
    pUniform1f(uLocNorStr, 1.0f);
    float mv[16];
    glGetFloatv(GL_MODELVIEW_MATRIX, mv);
    // world up and the lamp direction, carried into eye space
    float ux = mv[1], uy = mv[5], uz = mv[9];
    float ul = sqrtf(ux * ux + uy * uy + uz * uz);
    if (ul > 0.001f) pUniform3f(uLocUp, ux / ul, uy / ul, uz / ul);
    float ex = mv[0] * lampX + mv[4] * lampY + mv[8] * lampZ + mv[12];
    float ey = mv[1] * lampX + mv[5] * lampY + mv[9] * lampZ + mv[13];
    float ez = mv[2] * lampX + mv[6] * lampY + mv[10] * lampZ + mv[14];
    float el = sqrtf(ex * ex + ey * ey + ez * ez);
    if (el > 0.001f) pUniform3f(uLocLampDir, ex / el, ey / el, ez / el);
    pActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, richEnvIrrTex);
    pActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, richEnvTex);
    pActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, richDefArmTex);
    pActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, richFlatNorTex);
    pActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, richWhiteTex);
}

void RichEnd() {
    if (!RichActive()) return;
    pUseProgram(0);
    pActiveTexture(GL_TEXTURE0);
}

// flat-colour mode for the unlit overlay draws inside the 3D pass
// (glow markers, shadow quads, contact shadows, the bulb): the
// shader outputs glColor untouched, exactly like the fixed path
void ShaderFlat() { if (RichActive()) pUniform1f(uLocFlat, 1.0f); }
void ShaderLit() { if (RichActive()) pUniform1f(uLocFlat, 0.0f); }

// unit-0 white: for draws that are plain colour in the fixed path
void RichBindWhite() {
    if (RichActive()) glBindTexture(GL_TEXTURE_2D, richWhiteTex);
}

// quality-tier model sets (v1.12): Hi = full-detail set, Lo = its
// low-poly twins; the original models/ set stays as the Low tier.
GLuint pieceListsHi[7] = {0, 0, 0, 0, 0, 0, 0};
GLuint pieceListsLo[7] = {0, 0, 0, 0, 0, 0, 0};
float MODEL_SHADOW_R_HI[7] = {0, 0.227f, 0.249f, 0.206f, 0.269f, 0.264f, 0.273f}; // Polyy.AI bake, 25 Nov 2026
float MODEL_SHADOW_R_LO[7] = {0, 0.227f, 0.248f, 0.206f, 0.269f, 0.264f, 0.273f}; // Polyy.AI low-poly bake
GLuint pieceTexLight[7] = {0, 0, 0, 0, 0, 0, 0};
GLuint pieceTexDark[7] = {0, 0, 0, 0, 0, 0, 0};
GLuint boardTex = 0;

// ---------------- OBJ loading: fast parse + binary cache (v1.12.2) ----------
struct ObjCorner { float px, py, pz, nx, ny, nz, tu, tv; };

static const char* ScanFloat(const char* p, float& out) {
    while (*p == ' ' || *p == '\t') p++;
    out = strtof(p, (char**)&p);
    return p;
}
static const char* ScanInt(const char* p, int& out) {
    while (*p == ' ' || *p == '\t') p++;
    out = (int)strtol(p, (char**)&p, 10);
    return p;
}

bool ParseObjFast(const char* path, vector<ObjCorner>& out) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    vector<char> buf((size_t)sz + 1);
    if (sz > 0 && fread(buf.data(), 1, (size_t)sz, f) != (size_t)sz) { fclose(f); return false; }
    fclose(f);
    buf[(size_t)sz] = '\0';
    vector<array<float, 3> > vs, ns;
    vector<array<float, 2> > ts;
    struct Idx { int v, t, n; };
    vector<array<Idx, 3> > tris;
    vs.reserve(60000); ns.reserve(60000); tris.reserve(60000);
    const char* p = buf.data();
    const char* end = p + sz;
    while (p < end) {
        if (p[0] == 'v' && p + 1 < end && p[1] == ' ') {
            array<float, 3> a; p += 2;
            p = ScanFloat(p, a[0]); p = ScanFloat(p, a[1]); p = ScanFloat(p, a[2]);
            vs.push_back(a);
        } else if (p[0] == 'v' && p + 2 < end && p[1] == 't' && p[2] == ' ') {
            array<float, 2> a; p += 3;
            p = ScanFloat(p, a[0]); p = ScanFloat(p, a[1]);
            ts.push_back(a);
        } else if (p[0] == 'v' && p + 2 < end && p[1] == 'n' && p[2] == ' ') {
            array<float, 3> a; p += 3;
            p = ScanFloat(p, a[0]); p = ScanFloat(p, a[1]); p = ScanFloat(p, a[2]);
            ns.push_back(a);
        } else if (p[0] == 'f' && p + 1 < end && p[1] == ' ') {
            p += 2;
            Idx cs[16]; int nc = 0;
            while (p < end && *p != '\n' && nc < 16) {
                while (p < end && (*p == ' ' || *p == '\t')) p++;
                if (p >= end || *p == '\n' || *p == '\r') break;
                Idx c; c.t = -1; c.n = -1;
                p = ScanInt(p, c.v); c.v--;
                if (p < end && *p == '/') {
                    p++;
                    if (p < end && *p != '/') { p = ScanInt(p, c.t); c.t--; }
                    if (p < end && *p == '/') { p++; p = ScanInt(p, c.n); c.n--; }
                }
                cs[nc++] = c;
            }
            for (int i = 1; i + 1 < nc; i++) {
                array<Idx, 3> tri = {cs[0], cs[i], cs[i + 1]};
                tris.push_back(tri);
            }
        }
        while (p < end && *p != '\n') p++;
        if (p < end) p++;
    }
    if (vs.empty() || tris.empty()) return false;
    float maxY = 0.001f;
    for (size_t i = 0; i < vs.size(); i++) if (vs[i][1] > maxY) maxY = vs[i][1];
    out.reserve(tris.size() * 3);
    for (size_t i = 0; i < tris.size(); i++) {
        for (int k = 0; k < 3; k++) {
            const Idx& c = tris[i][k];
            if (c.v < 0 || c.v >= (int)vs.size()) continue;
            ObjCorner oc;
            oc.px = vs[c.v][0]; oc.py = vs[c.v][1]; oc.pz = vs[c.v][2];
            if (c.n >= 0 && c.n < (int)ns.size()) { oc.nx = ns[c.n][0]; oc.ny = ns[c.n][1]; oc.nz = ns[c.n][2]; }
            else { oc.nx = 0; oc.ny = 1; oc.nz = 0; }
            if (c.t >= 0 && c.t < (int)ts.size()) { oc.tu = ts[c.t][0]; oc.tv = ts[c.t][1]; }
            else { oc.tu = (atan2f(oc.pz, oc.px) / 6.28318f + 0.5f) * 3.0f; oc.tv = (oc.py / maxY) * 1.5f; }
            out.push_back(oc);
        }
    }
    return !out.empty();
}

struct ObjCacheHdr { char magic[4]; unsigned ver; long long objSize; long long objMtime; unsigned corners; };

bool LoadObjCache(const char* path, vector<ObjCorner>& out) {
    struct stat st;
    if (stat(path, &st) != 0) return false;
    string cp = string(path) + ".bin";
    FILE* f = fopen(cp.c_str(), "rb");
    if (!f) return false;
    ObjCacheHdr h;
    bool ok = fread(&h, sizeof(h), 1, f) == 1 && memcmp(h.magic, "STNC", 4) == 0 && h.ver == 1
              && h.objSize == (long long)st.st_size && h.objMtime == (long long)st.st_mtime && h.corners > 0;
    if (ok) {
        out.resize(h.corners);
        ok = fread(out.data(), sizeof(ObjCorner), h.corners, f) == h.corners;
    }
    fclose(f);
    return ok;
}

void SaveObjCache(const char* path, const vector<ObjCorner>& corners) {
    struct stat st;
    if (stat(path, &st) != 0 || corners.empty()) return;
    string cp = string(path) + ".bin";
    FILE* f = fopen(cp.c_str(), "wb");
    if (!f) return;
    ObjCacheHdr h;
    memcpy(h.magic, "STNC", 4); h.ver = 1;
    h.objSize = (long long)st.st_size; h.objMtime = (long long)st.st_mtime;
    h.corners = (unsigned)corners.size();
    fwrite(&h, sizeof(h), 1, f);
    fwrite(corners.data(), sizeof(ObjCorner), corners.size(), f);
    fclose(f);
}

bool LoadObjAsList(const char* path, GLuint list) {
    vector<ObjCorner> corners;
    if (!LoadObjCache(path, corners)) {
        if (!ParseObjFast(path, corners)) return false;
        SaveObjCache(path, corners);
    }
    glNewList(list, GL_COMPILE);
    glBegin(GL_TRIANGLES);
    for (size_t i = 0; i < corners.size(); i++) {
        const ObjCorner& c = corners[i];
        glNormal3f(c.nx, c.ny, c.nz);
        glTexCoord2f(c.tu, c.tv);
        glVertex3f(c.px, c.py, c.pz);
    }
    glEnd();
    glEndList();
    return true;
}

// -------------------- room models (v1.19) --------------------
// Poly Haven furniture (CC0) ships as multi-material OBJ: every
// usemtl group owns a diffuse BMP named in the sibling .mtl, so a
// model is a set of display lists, one per material, each with its
// own texture. The piece loader above stays single-material.
struct RoomGroup { GLuint list; GLuint tex; GLuint texNor; GLuint texArm; float kd[3]; };
struct RoomModel { vector<RoomGroup> groups; bool ok; float h; float minY; };

static bool ParseMtl(const string& path, map<string, RoomGroup>& mats) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    vector<char> buf((size_t)sz + 1);
    if (sz > 0 && fread(buf.data(), 1, (size_t)sz, f) != (size_t)sz) { fclose(f); return false; }
    fclose(f); buf[(size_t)sz] = '\0';
    string cur;
    const char* p = buf.data(); const char* end = p + sz;
    while (p < end) {
        const char* nl = p; while (nl < end && *nl != '\n') nl++;
        string line(p, nl);
        if (line.rfind("newmtl ", 0) == 0) {
            cur = line.substr(7);
            while (!cur.empty() && (cur.back() == '\r' || cur.back() == ' ')) cur.pop_back();
            RoomGroup g; g.list = 0; g.tex = 0; g.texNor = 0; g.texArm = 0; g.kd[0] = g.kd[1] = g.kd[2] = 1.0f;
            mats[cur] = g;
        } else if (!cur.empty() && line.rfind("map_Kd ", 0) == 0) {
            string tp = line.substr(7);
            while (!tp.empty() && (tp.back() == '\r' || tp.back() == ' ')) tp.pop_back();
            mats[cur].tex = LoadBmpTexture(tp.c_str());
        } else if (!cur.empty() && line.rfind("map_nor ", 0) == 0) {
            string tp = line.substr(8);
            while (!tp.empty() && (tp.back() == '\r' || tp.back() == ' ')) tp.pop_back();
            mats[cur].texNor = LoadBmpTexture(tp.c_str());
        } else if (!cur.empty() && line.rfind("map_arm ", 0) == 0) {
            string tp = line.substr(8);
            while (!tp.empty() && (tp.back() == '\r' || tp.back() == ' ')) tp.pop_back();
            mats[cur].texArm = LoadBmpTexture(tp.c_str());
        } else if (!cur.empty() && line.rfind("Kd ", 0) == 0) {
            float r = 1, g = 1, b = 1;
            if (sscanf(line.c_str(), "Kd %f %f %f", &r, &g, &b) == 3) {
                mats[cur].kd[0] = r; mats[cur].kd[1] = g; mats[cur].kd[2] = b;
            }
        }
        p = (nl < end) ? nl + 1 : end;
    }
    return true;
}

static bool LoadRoomModel(const char* objPath, RoomModel& out) {
    out.ok = false;
    string mtlPath(objPath);
    if (mtlPath.size() > 4) mtlPath.replace(mtlPath.size() - 4, 4, ".mtl");
    map<string, RoomGroup> mats;
    ParseMtl(mtlPath, mats);
    FILE* f = fopen(objPath, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    vector<char> buf((size_t)sz + 1);
    if (sz > 0 && fread(buf.data(), 1, (size_t)sz, f) != (size_t)sz) { fclose(f); return false; }
    fclose(f); buf[(size_t)sz] = '\0';
    vector<array<float, 3> > vs, ns;
    vector<array<float, 2> > ts;
    struct Idx { int v, t, n; };
    map<string, vector<array<Idx, 3> > > groupTris;
    string curMat;
    vs.reserve(60000); ns.reserve(60000);
    const char* p = buf.data(); const char* end = p + sz;
    while (p < end) {
        if (p[0] == 'v' && p + 1 < end && p[1] == ' ') {
            array<float, 3> a; p += 2;
            p = ScanFloat(p, a[0]); p = ScanFloat(p, a[1]); p = ScanFloat(p, a[2]);
            vs.push_back(a);
        } else if (p[0] == 'v' && p + 2 < end && p[1] == 't' && p[2] == ' ') {
            array<float, 2> a; p += 3;
            p = ScanFloat(p, a[0]); p = ScanFloat(p, a[1]);
            ts.push_back(a);
        } else if (p[0] == 'v' && p + 2 < end && p[1] == 'n' && p[2] == ' ') {
            array<float, 3> a; p += 3;
            p = ScanFloat(p, a[0]); p = ScanFloat(p, a[1]); p = ScanFloat(p, a[2]);
            ns.push_back(a);
        } else if (p[0] == 'u' && p + 6 < end && strncmp(p, "usemtl ", 7) == 0) {
            p += 7;
            const char* s = p;
            while (p < end && *p != '\n' && *p != '\r' && *p != ' ') p++;
            curMat = string(s, p);
        } else if (p[0] == 'f' && p + 1 < end && p[1] == ' ') {
            p += 2;
            Idx cs[16]; int nc = 0;
            while (p < end && *p != '\n' && nc < 16) {
                while (p < end && (*p == ' ' || *p == '\t')) p++;
                if (p >= end || *p == '\n' || *p == '\r') break;
                Idx c; c.t = -1; c.n = -1;
                p = ScanInt(p, c.v); c.v--;
                if (p < end && *p == '/') {
                    p++;
                    if (p < end && *p != '/') { p = ScanInt(p, c.t); c.t--; }
                    if (p < end && *p == '/') { p++; p = ScanInt(p, c.n); c.n--; }
                }
                cs[nc++] = c;
            }
            for (int i = 1; i + 1 < nc; i++) {
                array<Idx, 3> tri = {cs[0], cs[i], cs[i + 1]};
                groupTris[curMat].push_back(tri);
            }
        }
        while (p < end && *p != '\n') p++;
        if (p < end) p++;
    }
    if (vs.empty() || groupTris.empty()) return false;
    float maxY = 0.001f, minY = 1e9f;
    for (size_t i = 0; i < vs.size(); i++) {
        if (vs[i][1] > maxY) maxY = vs[i][1];
        if (vs[i][1] < minY) minY = vs[i][1];
    }
    out.h = maxY - minY;
    out.minY = minY;
    for (map<string, vector<array<Idx, 3> > >::iterator it = groupTris.begin(); it != groupTris.end(); ++it) {
        RoomGroup g; g.list = 0; g.tex = 0; g.texNor = 0; g.texArm = 0; g.kd[0] = g.kd[1] = g.kd[2] = 1.0f;
        map<string, RoomGroup>::iterator mi = mats.find(it->first);
        if (mi != mats.end()) g = mi->second;
        GLuint list = glGenLists(1);
        glNewList(list, GL_COMPILE);
        glBegin(GL_TRIANGLES);
        const vector<array<Idx, 3> >& tris = it->second;
        for (size_t i = 0; i < tris.size(); i++) {
            for (int k = 0; k < 3; k++) {
                const Idx& c = tris[i][k];
                if (c.v < 0 || c.v >= (int)vs.size()) continue;
                float px = vs[c.v][0], py = vs[c.v][1], pz = vs[c.v][2];
                float nx = 0, ny = 1, nz = 0;
                if (c.n >= 0 && c.n < (int)ns.size()) { nx = ns[c.n][0]; ny = ns[c.n][1]; nz = ns[c.n][2]; }
                float tu = 0, tv = 0;
                if (c.t >= 0 && c.t < (int)ts.size()) { tu = ts[c.t][0]; tv = ts[c.t][1]; }
                else { tu = (atan2f(pz, px) / 6.28318f + 0.5f) * 3.0f; tv = (py / maxY) * 1.5f; }
                glNormal3f(nx, ny, nz);
                glTexCoord2f(tu, tv);
                glVertex3f(px, py, pz);
            }
        }
        glEnd();
        glEndList();
        g.list = list;
        out.groups.push_back(g);
    }
    out.ok = !out.groups.empty();
    return out.ok;
}

RoomModel rmTable, rmArmchair, rmShelf, rmLamp, rmBooks, rmFrame, rmClock, rmSideTable, rmVase;
RoomModel rmChairMid, rmChairCn, rmChairMod, rmLampMod, rmShelf01; // Phase 0 candidates (v1.21)
bool roomLoaded = false;

void LoadRoomModels() {
    if (roomLoaded) return;
    roomLoaded = true;
    LoadRoomModel("models-room/diningtable.obj", rmTable);
    LoadRoomModel("models-room/armchair.obj", rmArmchair);
    LoadRoomModel("models-room/bookshelf.obj", rmShelf);
    LoadRoomModel("models-room/lamp.obj", rmLamp);
    LoadRoomModel("models-room/books.obj", rmBooks);
    LoadRoomModel("models-room/frame.obj", rmFrame);
    LoadRoomModel("models-room/clock.obj", rmClock);
    LoadRoomModel("models-room/sidetable.obj", rmSideTable);
    LoadRoomModel("models-room/vase.obj", rmVase);
    LoadRoomModel("models-room/chairmid.obj", rmChairMid);
    LoadRoomModel("models-room/chaircn.obj", rmChairCn);
    LoadRoomModel("models-room/chairmod.obj", rmChairMod);
    LoadRoomModel("models-room/lampmod.obj", rmLampMod);
    LoadRoomModel("models-room/shelf01.obj", rmShelf01);
}

// draws a room model with its per-material textures; the caller sets
// the transform (translate/rotate/scale) before calling
void DrawRoomModel(const RoomModel& m) {
    if (!m.ok) return;
    bool rich = RichActive();
    for (size_t i = 0; i < m.groups.size(); i++) {
        const RoomGroup& g = m.groups[i];
        if (rich) {
            // unit 0 diffuse (white when the group has none), unit 1
            // normal map, unit 2 ARM - defaults stand in for any map
            // the material does not ship
            pActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, g.texNor != 0 ? g.texNor : richFlatNorTex);
            pActiveTexture(GL_TEXTURE2);
            glBindTexture(GL_TEXTURE_2D, g.texArm != 0 ? g.texArm : richDefArmTex);
            pActiveTexture(GL_TEXTURE0);
            if (g.tex != 0) {
                glEnable(GL_TEXTURE_2D);
                glBindTexture(GL_TEXTURE_2D, g.tex);
                glColor3f(1.0f, 1.0f, 1.0f);
            } else {
                glBindTexture(GL_TEXTURE_2D, richWhiteTex);
                glColor3f(g.kd[0], g.kd[1], g.kd[2]);
            }
            glCallList(g.list);
            continue;
        }
        if (g.tex != 0) {
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, g.tex);
            glColor3f(1.0f, 1.0f, 1.0f);
        } else {
            glDisable(GL_TEXTURE_2D);
            glColor3f(g.kd[0], g.kd[1], g.kd[2]);
        }
        glCallList(g.list);
    }
    glDisable(GL_TEXTURE_2D);
}

bool baseLoaded = false, hiLoaded = false, loLoaded = false;

void LoadTierBase() {
    const char* paths[7] = {"", "models/pawn.obj", "models/knight.obj", "models/bishop.obj",
                            "models/rook.obj", "models/queen.obj", "models/king.obj"};
    for (int t = 1; t <= 6; t++) {
        GLuint list = glGenLists(1);
        if (LoadObjAsList(paths[t], list)) pieceLists[t] = list;
    }
    baseLoaded = true;
}

void LoadTierHi() {
    const char* pathsHi[7] = {"", "models-hi/pawn.obj", "models-hi/knight.obj", "models-hi/bishop.obj",
                              "models-hi/rook.obj", "models-hi/queen.obj", "models-hi/king.obj"};
    for (int t = 1; t <= 6; t++) {
        GLuint list = glGenLists(1);
        if (LoadObjAsList(pathsHi[t], list)) pieceListsHi[t] = list;
    }
    hiLoaded = true;
}

void LoadTierLo() {
    const char* pathsLo[7] = {"", "models-lo/pawn.obj", "models-lo/knight.obj", "models-lo/bishop.obj",
                              "models-lo/rook.obj", "models-lo/queen.obj", "models-lo/king.obj"};
    for (int t = 1; t <= 6; t++) {
        GLuint list = glGenLists(1);
        if (LoadObjAsList(pathsLo[t], list)) pieceListsLo[t] = list;
    }
    loLoaded = true;
}

// v1.12.2: only load the tiers the current settings can actually
// use; EnsureTiersForSettings tops up on demand when the player
// raises quality or shadow detail mid-session.
void EnsureTiersForSettings() {
    if (settings.quality == 2 && !hiLoaded) LoadTierHi();
    if ((settings.quality >= 1 || settings.shadows == 2) && !loLoaded) LoadTierLo();
}

void LoadModels() {
    LoadTierBase();
    EnsureTiersForSettings();
}

GLuint ActivePieceList(int t) {
    if (settings.quality == 2 && pieceListsHi[t] != 0) return pieceListsHi[t];
    if (settings.quality == 1 && pieceListsLo[t] != 0) return pieceListsLo[t];
    return pieceLists[t];
}

bool UsingNewSet(int t) {
    GLuint a = ActivePieceList(t);
    return a != 0 && (a == pieceListsHi[t] || a == pieceListsLo[t]);
}

void DrawShapeOnly(int code) {
    SetPieceMaterial(code);
    int t = abs(code);
    GLuint lst = ActivePieceList(t);
    if (settings.quality >= 1 && lst != 0) {
        glEnable(GL_TEXTURE_2D);
        GLuint realTex = code > 0 ? pieceTexLight[t] : pieceTexDark[t];
        if (UsingNewSet(t) && realTex != 0) {
            glBindTexture(GL_TEXTURE_2D, realTex); // the new set's own wood finish
            glColor3f(1.0f, 1.0f, 1.0f);
        } else {
            glBindTexture(GL_TEXTURE_2D, code > 0 ? woodLightTex : woodDarkTex);
            if (code > 0) glColor3f(1.0f, 0.98f, 0.94f);
            else glColor3f(0.62f, 0.58f, 0.55f);
        }
    }
    if (lst != 0) {
        // models are baked facing +Z (Black's direction); White turns around
        glRotatef(MODEL_ROT[t] + (code > 0 ? 180.0f : 0.0f), 0, 1, 0);
        glCallList(lst);
        return;
    }
    switch (t) {
        case PAWN:   PawnShape();           break;
        case ROOK:   RookShape();           break;
        case KNIGHT: KnightShape(code > 0); break;
        case BISHOP: BishopShape(code > 0); break;
        case QUEEN:  QueenShape();          break;
        case KING:   KingShape();           break;
    }
}

void DrawPieceWorld(int code, float wx, float wz, float scale, float yOff) {
    glPushMatrix();
        glTranslatef(wx, 0, wz);
        if (settings.shadows == 1) { // Low: the classic blob (High draws real shadows in OnDisplay)
            glDisable(GL_LIGHTING);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            ShaderFlat();
            int st = abs(code);
            float sr = 0.36f;
            if (settings.quality == 2 && pieceListsHi[st] != 0) sr = MODEL_SHADOW_R_HI[st];
            else if (settings.quality == 1 && pieceListsLo[st] != 0) sr = MODEL_SHADOW_R_LO[st];
            else if (pieceLists[st] != 0) sr = MODEL_SHADOW_R[st];
            float soff = 0.33f * sr * scale;
            glPushMatrix();
                glTranslatef(-soff, 0.02f, -soff);
                glScalef(scale, 0.02f, scale);
                glColor4f(0.0f, 0.0f, 0.0f, 0.35f);
                glutSolidSphere(sr, 20, 12);
            glPopMatrix();
            ShaderLit();
            glDisable(GL_BLEND);
            glEnable(GL_LIGHTING);
        }
        glPushMatrix();
            glTranslatef(0, yOff, 0);
            glScalef(scale, scale, scale);
            DrawShapeOnly(code);
        glPopMatrix();
    glPopMatrix();
}

void DrawPieceAt(int code, int row, int col) {
    DrawPieceWorld(code, col - 4 + 0.5f, row - 4 + 0.5f, 1.0f, 0.0f);
}

// ----------------------------- scenes (v1.8) -----------------------------
// The board sits in a place now. Each scene brings its own light,
// air (fog) and set dressing; Classic is the original empty white.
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
const SceneDef SCENES[4] = {
    {"Classic",   {1.00f, 1.00f, 1.00f}, {5.0f, 10.0f, 5.0f},  {1.00f, 1.00f, 1.00f}, {0.00f, 0.00f, 0.00f}, {1.00f, 1.00f, 1.00f}, 0.0f,   0},
    {"The Study", {0.10f, 0.07f, 0.05f}, {3.5f, 6.5f, 2.5f},   {1.00f, 0.85f, 0.62f}, {0.22f, 0.16f, 0.10f}, {0.10f, 0.07f, 0.05f}, 0.016f, 1},
    {"The Garden",{0.62f, 0.78f, 0.92f}, {8.0f, 14.0f, 4.0f},  {1.00f, 1.00f, 0.97f}, {0.32f, 0.36f, 0.38f}, {0.62f, 0.78f, 0.92f}, 0.010f, 2},
    {"Midnight",  {0.03f, 0.04f, 0.08f}, {-6.0f, 9.0f, -3.0f}, {0.65f, 0.75f, 1.00f}, {0.10f, 0.12f, 0.20f}, {0.03f, 0.04f, 0.08f}, 0.020f, 3},
};
const int SCENE_COUNT = 4;

void SceneBox(float cx, float cy, float cz, float sx, float sy, float sz, float r, float g, float b) {
    RichBindWhite();
    glColor3f(r, g, b);
    glPushMatrix();
        glTranslatef(cx, cy, cz);
        glScalef(sx, sy, sz);
        glutSolidCube(1.0);
    glPopMatrix();
}

void SceneBall(float x, float y, float z, float rad, float r, float g, float b) {
    RichBindWhite();
    glColor3f(r, g, b);
    glPushMatrix();
        glTranslatef(x, y, z);
        glutSolidSphere(rad, 14, 10);
    glPopMatrix();
}

void SceneRect(float x0, float z0, float x1, float z1, float y, float r, float g, float b) {
    glColor3f(r, g, b);
    glBegin(GL_QUADS);
        glNormal3f(0, 1, 0);
        glVertex3f(x0, y, z0); glVertex3f(x0, y, z1);
        glVertex3f(x1, y, z1); glVertex3f(x1, y, z0);
    glEnd();
}

void SceneFloor(float y, float half, float r, float g, float b) {
    glColor3f(r, g, b);
    glBegin(GL_QUADS);
        glNormal3f(0, 1, 0);
        glVertex3f(-half, y, -half); glVertex3f(-half, y, half);
        glVertex3f(half, y, half); glVertex3f(half, y, -half);
    glEnd();
}

void SceneWall(float cx, float cz, float rotDeg, float w, float h, float r, float g, float b) {
    glColor3f(r, g, b);
    glPushMatrix();
        glTranslatef(cx, -0.87f, cz);
        glRotatef(rotDeg, 0, 1, 0);
        glBegin(GL_QUADS);
            glNormal3f(0, 0, 1);
            glVertex3f(-w / 2, 0, 0); glVertex3f(w / 2, 0, 0);
            glVertex3f(w / 2, h, 0); glVertex3f(-w / 2, h, 0);
        glEnd();
    glPopMatrix();
}

// a wall whose base sits at a given height (the Study floor dropped
// in v1.19; the other scenes keep SceneWall's original base)
void SceneWallAt(float cx, float cz, float rotDeg, float w, float h, float baseY, float r, float g, float b) {
    glColor3f(r, g, b);
    glPushMatrix();
        glTranslatef(cx, baseY, cz);
        glRotatef(rotDeg, 0, 1, 0);
        glBegin(GL_QUADS);
            glNormal3f(0, 0, 1);
            glVertex3f(-w / 2, 0, 0); glVertex3f(w / 2, 0, 0);
            glVertex3f(w / 2, h, 0); glVertex3f(-w / 2, h, 0);
        glEnd();
    glPopMatrix();
}

// a soft contact shadow on a horizontal surface, stretched away from
// the light so the furniture agrees with the piece shadows (v1.19)
void ContactShadow(float x, float z, float y, float sx, float sz, float lx, float lz, float strength) {
    float dx = x - lx, dz = z - lz;
    float dl = sqrtf(dx * dx + dz * dz);
    if (dl > 0.001f) { dx /= dl; dz /= dl; }
    float ox = dx * 0.55f, oz = dz * 0.55f;
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    ShaderFlat();
    glColor4f(0.0f, 0.0f, 0.0f, strength);
    glBegin(GL_QUADS);
        glVertex3f(x - sx / 2 + ox, y, z - sz / 2 + oz); glVertex3f(x - sx / 2 + ox, y, z + sz / 2 + oz);
        glVertex3f(x + sx / 2 + ox, y, z + sz / 2 + oz); glVertex3f(x + sx / 2 + ox, y, z - sz / 2 + oz);
    glEnd();
    ShaderLit();
    glDisable(GL_BLEND);
    glEnable(GL_LIGHTING);
}

// place a room model: position at its floor point, yaw, per-axis scale
void PlaceRoomModel(const RoomModel& m, float x, float y, float z, float yawDeg, float sx, float sy, float sz) {
    if (!m.ok) return;
    glPushMatrix();
        glTranslatef(x, y, z);
        glRotatef(yawDeg, 0, 1, 0);
        glScalef(sx, sy, sz);
        DrawRoomModel(m);
    glPopMatrix();
}

// book rows for the Study shelves (v1.19): the Poly Haven shelf
// unit ships empty, so its shelves are filled with simple spines -
// at reading distance they carry the library read, and the muted
// palette stays inside the room's colours. Drawn in the shelf
// unit's local units (the caller matches the unit's placement).
void ShelfBookRows(float x, float y, float z, float yawDeg, unsigned seed) {
    static const float floors[5] = {0.09f, 0.50f, 0.91f, 1.32f, 1.73f};
    static const float pal[8][3] = {
        {0.45f, 0.16f, 0.14f}, {0.16f, 0.28f, 0.20f}, {0.18f, 0.22f, 0.40f}, {0.55f, 0.42f, 0.25f},
        {0.40f, 0.26f, 0.16f}, {0.25f, 0.30f, 0.33f}, {0.58f, 0.50f, 0.38f}, {0.14f, 0.24f, 0.28f}};
    unsigned st = seed ? seed : 1;
    glPushMatrix();
        glTranslatef(x, y, z);
        glRotatef(yawDeg, 0, 1, 0);
        glScalef(4.2f, 4.2f, 4.2f);
        for (int s = 0; s < 5; s++) {
            float cx = -0.52f;
            int n = 0;
            while (cx < 0.48f && n < 40) {
                st = st * 1103515245u + 12345u;
                float r1 = ((st >> 16) & 0x7fff) / 32767.0f;
                st = st * 1103515245u + 12345u;
                float r2 = ((st >> 16) & 0x7fff) / 32767.0f;
                if (r1 < 0.10f) { cx += 0.06f; continue; } // a gap on the shelf
                float t = 0.028f + 0.022f * r1;
                float h = 0.24f + 0.08f * r2;
                const float* c = pal[(int)((st >> 8) % 8)];
                float b = 0.85f + 0.30f * r2;
                SceneBox(cx + t / 2, floors[s] + h / 2, 0.03f, t, h, 0.17f, c[0] * b, c[1] * b, c[2] * b);
                cx += t + 0.002f;
                n++;
            }
        }
    glPopMatrix();
}

extern float liveLightPos[3]; // defined with the scene lighting below

// a box with real UVs on every face (v1.13) - glutSolidCube only
// knows 0..1 per face, which stretches textures on long parts
void TexBox(float cx, float cy, float cz, float sx, float sy, float sz, float urep, float vrep) {
    float x0 = cx - sx / 2, x1 = cx + sx / 2, y0 = cy - sy / 2, y1 = cy + sy / 2, z0 = cz - sz / 2, z1 = cz + sz / 2;
    glBegin(GL_QUADS);
        glNormal3f(0, 1, 0);
        glTexCoord2f(0, 0); glVertex3f(x0, y1, z0);
        glTexCoord2f(urep, 0); glVertex3f(x1, y1, z0);
        glTexCoord2f(urep, vrep); glVertex3f(x1, y1, z1);
        glTexCoord2f(0, vrep); glVertex3f(x0, y1, z1);
        glNormal3f(0, -1, 0);
        glTexCoord2f(0, 0); glVertex3f(x0, y0, z1);
        glTexCoord2f(urep, 0); glVertex3f(x1, y0, z1);
        glTexCoord2f(urep, vrep); glVertex3f(x1, y0, z0);
        glTexCoord2f(0, vrep); glVertex3f(x0, y0, z0);
        glNormal3f(0, 0, 1);
        glTexCoord2f(0, 0); glVertex3f(x0, y0, z1);
        glTexCoord2f(urep, 0); glVertex3f(x1, y0, z1);
        glTexCoord2f(urep, vrep); glVertex3f(x1, y1, z1);
        glTexCoord2f(0, vrep); glVertex3f(x0, y1, z1);
        glNormal3f(0, 0, -1);
        glTexCoord2f(0, 0); glVertex3f(x1, y0, z0);
        glTexCoord2f(urep, 0); glVertex3f(x0, y0, z0);
        glTexCoord2f(urep, vrep); glVertex3f(x0, y1, z0);
        glTexCoord2f(0, vrep); glVertex3f(x1, y1, z0);
        glNormal3f(1, 0, 0);
        glTexCoord2f(0, 0); glVertex3f(x1, y0, z1);
        glTexCoord2f(urep, 0); glVertex3f(x1, y0, z0);
        glTexCoord2f(urep, vrep); glVertex3f(x1, y1, z0);
        glTexCoord2f(0, vrep); glVertex3f(x1, y1, z1);
        glNormal3f(-1, 0, 0);
        glTexCoord2f(0, 0); glVertex3f(x0, y0, z0);
        glTexCoord2f(urep, 0); glVertex3f(x0, y0, z1);
        glTexCoord2f(urep, vrep); glVertex3f(x0, y1, z1);
        glTexCoord2f(0, vrep); glVertex3f(x0, y1, z0);
    glEnd();
}

// a textured ground plane; rep = world units per texture tile
void SceneFloorTex(float x0, float z0, float x1, float z1, float y, GLuint tex, float rep, float r, float g, float b) {
    if (tex == 0) { SceneRect(x0, z0, x1, z1, y, r, g, b); return; }
    glColor3f(r, g, b);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, tex);
    glBegin(GL_QUADS);
        glNormal3f(0, 1, 0);
        float u = (x1 - x0) / rep, v = (z1 - z0) / rep;
        glTexCoord2f(0, 0); glVertex3f(x0, y, z0);
        glTexCoord2f(0, v); glVertex3f(x0, y, z1);
        glTexCoord2f(u, v); glVertex3f(x1, y, z1);
        glTexCoord2f(u, 0); glVertex3f(x1, y, z0);
    glEnd();
    glDisable(GL_TEXTURE_2D);
}

// ---------------- solo stage (Phase 0 judging, v1.21) ----------------
// STAUNTON_SOLO=<n> shows one room model alone under the Study's
// light in Rich, at a fixed framing, so a piece of furniture is
// approved from this engine's own render before it enters a room.
int soloIdx = -1;

void DrawSoloStage() {
    float lx = liveLightPos[0], lz = liveLightPos[2];
    GLuint floorTex = (boardTex != 0) ? boardTex : woodDarkTex;
    SceneFloorTex(-30, -30, 30, 30, 0.0f, floorTex, 6.0f, 0.50f, 0.42f, 0.36f);
    SceneWallAt(0, -9, 0, 40, 14, 0.0f, 0.16f, 0.11f, 0.07f);
    const RoomModel* m = 0;
    float targetH = 4.47f;
    bool lamp = false;
    switch (soloIdx) {
        case 0: m = &rmArmchair; break;
        case 1: m = &rmChairMid; break;
        case 2: m = &rmChairCn; break;
        case 3: m = &rmChairMod; break;
        case 4: m = &rmLamp; lamp = true; targetH = 2.6f; break;
        case 5: m = &rmLampMod; lamp = true; targetH = 2.6f; break;
        case 6: m = &rmShelf; targetH = 8.8f; break;
        case 7: m = &rmShelf01; targetH = 8.8f; break;
    }
    if (!m || !m->ok || m->h <= 0.0f) return;
    float s = targetH / m->h;
    if (lamp) {
        float topY = 2.8f;
        float y = topY - (m->minY + m->h) * s;
        PlaceRoomModel(*m, 0, y, 0, 0, s, s, s);
        glDisable(GL_LIGHTING);
        ShaderFlat();
        glColor3f(1.0f, 0.92f, 0.70f);
        glPushMatrix();
            glTranslatef(0, y + m->minY * s + 0.10f * s, 0);
            glutSolidSphere(0.16f * s, 12, 10);
        glPopMatrix();
        ShaderLit();
        glEnable(GL_LIGHTING);
    } else {
        glColor3f(0.40f, 0.10f, 0.12f);
        TexBox(0, 0.013f, 0, 7.5f, 0.026f, 6.0f, 1, 1);
        PlaceRoomModel(*m, 0, -m->minY * s, 0, 38.0f, s, s, s);
        ContactShadow(0, 0, 0.045f, targetH * 0.95f, targetH * 0.8f, lx, lz, 0.35f);
    }
}

void DrawScene() {
    const SceneDef& sc = SCENES[settings.scene];
    if (sc.kind == 0) return;
    if (sc.kind == 1) { // The Study (v1.19): a real room - Poly Haven furniture, the board on a dining table
        if (soloIdx >= 0) { DrawSoloStage(); return; }
        const float FY = -4.2f;          // the room floor
        const float TT = -0.516f;        // the table top the board rests on
        float lx = liveLightPos[0], ly = liveLightPos[1], lz = liveLightPos[2];
        GLuint floorTex = (boardTex != 0) ? boardTex : woodDarkTex;
        SceneFloorTex(-50, -50, 50, 50, FY, floorTex, 6.0f, 0.60f, 0.52f, 0.45f);
        glColor3f(0.40f, 0.10f, 0.12f);
        TexBox(0, FY + 0.013f, 0, 27, 0.026f, 21, 1, 1);
        glColor3f(0.52f, 0.17f, 0.19f);
        TexBox(0, FY + 0.02f, 0, 25.4f, 0.026f, 19.4f, 1, 1);
        SceneWallAt(0, -34, 0, 72, 18, FY, 0.16f, 0.11f, 0.07f);
        SceneWallAt(0, 34, 180, 72, 18, FY, 0.13f, 0.09f, 0.06f);
        SceneWallAt(-34, 0, 90, 72, 18, FY, 0.15f, 0.10f, 0.065f);
        SceneWallAt(34, 0, -90, 72, 18, FY, 0.15f, 0.10f, 0.065f);
        glColor3f(0.28f, 0.18f, 0.10f); // wainscot panelling along the walls
        TexBox(0, FY + 1.1f, -33.85f, 68, 2.2f, 0.3f, 8, 1);
        TexBox(0, FY + 1.1f, 33.85f, 68, 2.2f, 0.3f, 8, 1);
        TexBox(-33.85f, FY + 1.1f, 0, 0.3f, 2.2f, 68, 8, 1);
        TexBox(33.85f, FY + 1.1f, 0, 0.3f, 2.2f, 68, 8, 1);
        // the board's table: a real dining table, top exactly at TT
        if (rmTable.ok) {
            PlaceRoomModel(rmTable, 0, FY, 0, 0, 7.8f, 6.7f, 15.9f);
        } else if (boardTex != 0) {
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, boardTex);
            glColor3f(0.55f, 0.50f, 0.46f);
            TexBox(0, -0.69f, 0, 15, 0.36f, 11, 5, 2);
            glDisable(GL_TEXTURE_2D);
        } else {
            SceneBox(0, -0.69f, 0, 15, 0.36f, 11, 0.23f, 0.14f, 0.07f);
        }
        ContactShadow(0, 0, FY + 0.045f, 16.5f, 12.0f, lx, lz, 0.30f);
        // two armchairs angled toward the table, a side table and vase
        // v1.21 judgement build: the two Phase 0 finalists sit in the
        // room, one per side, so the pick is made on the player's own
        // screen - mid-century (left), modern black leather (right)
        if (rmChairMid.ok) PlaceRoomModel(rmChairMid, -10.8f, FY, 5.2f, 116.0f, 3.82f, 3.82f, 3.82f);
        else PlaceRoomModel(rmArmchair, -10.8f, FY, 5.2f, 116.0f, 4.2f, 4.2f, 4.2f);
        if (rmChairMod.ok) PlaceRoomModel(rmChairMod, 10.8f, FY, -5.2f, -64.0f, 4.37f, 4.37f, 4.37f);
        else PlaceRoomModel(rmArmchair, 10.8f, FY, -5.2f, -64.0f, 4.2f, 4.2f, 4.2f);
        ContactShadow(-10.8f, 5.2f, FY + 0.045f, 4.6f, 4.2f, lx, lz, 0.35f);
        ContactShadow(10.8f, -5.2f, FY + 0.045f, 4.6f, 4.2f, lx, lz, 0.35f);
        PlaceRoomModel(rmSideTable, -13.4f, FY, 0.6f, 0, 4.2f, 4.2f, 4.2f);
        PlaceRoomModel(rmVase, -13.4f, FY + 2.31f, 0.6f, 0, 3.0f, 3.0f, 3.0f);
        // bookshelves along the back wall, the clock on the right wall
        PlaceRoomModel(rmShelf, -4.6f, FY, -32.6f, 0, 4.2f, 4.2f, 4.2f);
        PlaceRoomModel(rmShelf, 2.6f, FY, -32.6f, 0, 4.2f, 4.2f, 4.2f);
        ShelfBookRows(-4.6f, FY, -32.6f, 0, 1234567u);
        ShelfBookRows(2.6f, FY, -32.6f, 0, 7654321u);
        ContactShadow(-1.0f, -32.6f, FY + 0.045f, 15.5f, 3.0f, lx, lz, 0.30f);
        PlaceRoomModel(rmClock, 32.9f, FY, -6.0f, -90.0f, 4.2f, 4.2f, 4.2f);
        PlaceRoomModel(rmFrame, -33.8f, 2.2f, 3.0f, 90.0f, 4.2f, 4.2f, 4.2f);
        // a stack of encyclopedias on the table, left of the board
        PlaceRoomModel(rmBooks, -6.3f, TT, -3.6f, 18.0f, 3.0f, 3.0f, 3.0f);
        // THE light source: the industrial lamp hangs so its bulb sits
        // exactly at liveLightPos - the same point the lighting and the
        // projected piece shadows are computed from - and sways with it
        if (rmLamp.ok) {
            glColor3f(0.10f, 0.10f, 0.10f);
            TexBox(lx, (ly + 3.2f + 13.8f) / 2, lz, 0.05f, 13.8f - (ly + 3.2f), 0.05f, 1, 1);
            PlaceRoomModel(rmLamp, lx, ly + 3.2f, lz, 0, 2.3f, 2.3f, 2.3f);
        } else {
            glColor3f(0.10f, 0.10f, 0.10f);
            TexBox(lx, (ly + 1.0f + 12.0f) / 2, lz, 0.05f, 12.0f - (ly + 1.0f), 0.05f, 1, 1);
            glColor3f(0.13f, 0.25f, 0.18f);
            glPushMatrix();
                glTranslatef(lx, ly + 0.25f, lz);
                glRotatef(-90.0f, 1, 0, 0);
                glutSolidCone(0.95, 0.75, 20, 3);
            glPopMatrix();
        }
        glDisable(GL_LIGHTING);
        ShaderFlat();
        glColor3f(1.0f, 0.92f, 0.70f);
        glPushMatrix();
            glTranslatef(lx, ly, lz);
            glutSolidSphere(0.30, 14, 10);
        glPopMatrix();
        ShaderLit();
        glEnable(GL_LIGHTING);
    } else if (sc.kind == 2) { // The Garden: real lawn, a stone slab, hedges, fuller trees, flowers
        SceneFloorTex(-70, -70, 70, 70, -0.51f, grassTex, 5.0f, 1.0f, 1.0f, 1.0f);
        if (grainTex != 0) {
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, grainTex);
            SceneBox(0, -0.61f, 0, 13, 0.24f, 10.5f, 0.66f, 0.66f, 0.63f);
            glDisable(GL_TEXTURE_2D);
        } else {
            SceneBox(0, -0.61f, 0, 13, 0.24f, 10.5f, 0.62f, 0.62f, 0.60f);
        }
        SceneBox(0, -0.06f, -11.8f, 27, 0.9f, 0.8f, 0.14f, 0.29f, 0.12f);
        SceneBox(0, -0.06f, 11.8f, 27, 0.9f, 0.8f, 0.15f, 0.30f, 0.13f);
        SceneBox(-13.9f, -0.06f, 0, 0.8f, 0.9f, 22.8f, 0.14f, 0.29f, 0.12f);
        SceneBox(13.9f, -0.06f, 0, 0.8f, 0.9f, 22.8f, 0.15f, 0.30f, 0.13f);
        SceneBall(-8.5f, -0.05f, -6.5f, 1.3f, 0.16f, 0.32f, 0.14f);
        SceneBall(-7.5f, 0.30f, -6.1f, 0.85f, 0.20f, 0.38f, 0.17f);
        SceneBall(8.5f, -0.12f, -6.0f, 1.15f, 0.18f, 0.35f, 0.15f);
        SceneBall(9.4f, 0.22f, -5.6f, 0.8f, 0.21f, 0.39f, 0.18f);
        SceneBall(-8.0f, -0.08f, 6.5f, 1.25f, 0.15f, 0.30f, 0.13f);
        SceneBall(-7.1f, 0.26f, 6.9f, 0.82f, 0.19f, 0.36f, 0.16f);
        SceneBall(9.0f, -0.02f, 6.5f, 1.4f, 0.17f, 0.33f, 0.14f);
        SceneBall(10.0f, 0.34f, 6.9f, 0.9f, 0.20f, 0.38f, 0.17f);
        SceneBox(-10.5f, 0.99f, -8.5f, 0.6f, 3.0f, 0.6f, 0.35f, 0.22f, 0.12f);
        SceneBall(-10.5f, 3.4f, -8.5f, 2.4f, 0.13f, 0.28f, 0.12f);
        SceneBall(-9.3f, 2.7f, -8.1f, 1.6f, 0.16f, 0.32f, 0.14f);
        SceneBall(-11.7f, 2.8f, -8.9f, 1.5f, 0.15f, 0.30f, 0.13f);
        SceneBox(10.5f, 0.99f, -8.5f, 0.6f, 3.0f, 0.6f, 0.35f, 0.22f, 0.12f);
        SceneBall(10.5f, 3.4f, -8.5f, 2.5f, 0.14f, 0.29f, 0.12f);
        SceneBall(11.8f, 2.7f, -8.1f, 1.7f, 0.17f, 0.33f, 0.15f);
        SceneBall(9.3f, 2.9f, -9.0f, 1.5f, 0.15f, 0.31f, 0.13f);
        SceneBox(-11, 0.99f, 11, 0.6f, 3.0f, 0.6f, 0.35f, 0.22f, 0.12f);
        SceneBall(-11, 3.4f, 11, 2.1f, 0.13f, 0.28f, 0.12f);
        SceneBall(-9.9f, 2.8f, 11.4f, 1.4f, 0.16f, 0.32f, 0.14f);
        SceneBall(-12.1f, 2.9f, 10.6f, 1.3f, 0.15f, 0.30f, 0.13f);
        const float fc[4][3] = {{0.92f, 0.35f, 0.38f}, {0.96f, 0.80f, 0.30f}, {0.85f, 0.55f, 0.85f}, {0.95f, 0.95f, 0.95f}};
        for (int i = 0; i < 70; i++) {
            float a = i * 2.39996f;
            float rad = 7.5f + (i % 13) * 0.55f;
            float fx = cosf(a) * rad * 1.25f, fz = sinf(a) * rad * 0.95f;
            if (fabsf(fx) < 7.2f && fabsf(fz) < 5.9f) continue;
            if (fabsf(fx) > 13.2f || fabsf(fz) > 11.2f) continue;
            SceneBall(fx, -0.40f, fz, 0.09f, fc[i % 4][0], fc[i % 4][1], fc[i % 4][2]);
        }
    } else if (sc.kind == 3) { // Midnight: plank floor in the dark, cypresses, stars and the moon itself
        GLuint floorTex = (boardTex != 0) ? boardTex : woodDarkTex;
        SceneFloorTex(-70, -70, 70, 70, -0.51f, floorTex, 6.0f, 0.15f, 0.16f, 0.21f);
        if (grainTex != 0) {
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, grainTex);
            SceneBox(0, -0.61f, 0, 13, 0.24f, 10.5f, 0.36f, 0.39f, 0.46f);
            glDisable(GL_TEXTURE_2D);
        } else {
            SceneBox(0, -0.61f, 0, 13, 0.24f, 10.5f, 0.10f, 0.11f, 0.14f);
        }
        const float cp[5][3] = {{-11, -9, 5.2f}, {12, -8, 6.0f}, {-13, 7, 4.4f}, {10, 10, 5.4f}, {0, -14, 4.8f}};
        for (int i = 0; i < 5; i++) {
            glColor3f(0.035f, 0.06f, 0.05f);
            glPushMatrix();
                glTranslatef(cp[i][0], -0.51f, cp[i][1]);
                glRotatef(-90.0f, 1, 0, 0);
                glutSolidCone(0.85, cp[i][2], 12, 4);
            glPopMatrix();
        }
        glDisable(GL_LIGHTING);
        glColor3f(0.90f, 0.93f, 1.0f);
        glPointSize(1.6f);
        glBegin(GL_POINTS);
            for (int i = 0; i < 160; i++) {
                float a = (i * 137.5f) * 0.0174533f;
                float e = 0.15f + 0.75f * ((i * 61) % 100) / 100.0f;
                float r = 55.0f;
                glVertex3f(r * cosf(e) * cosf(a), r * sinf(e), r * cosf(e) * sinf(a));
            }
        glEnd();
        float ml = sqrtf(liveLightPos[0] * liveLightPos[0] + liveLightPos[1] * liveLightPos[1] + liveLightPos[2] * liveLightPos[2]);
        glColor3f(0.90f, 0.94f, 1.0f);
        glPushMatrix();
            glTranslatef(liveLightPos[0] / ml * 52, liveLightPos[1] / ml * 52, liveLightPos[2] / ml * 52);
            glutSolidSphere(2.3, 20, 14);
        glPopMatrix();
        glEnable(GL_LIGHTING);
    }
}

void DrawFrame() {
    RichBindWhite();
    const Theme& th = THEMES[themeIndex];
    bool tex = (settings.quality >= 1);
    GLuint wood = (boardTex != 0) ? boardTex : woodDarkTex;
    // the board's body: an inset plinth, darker than the top
    if (tex) { glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, wood); glColor3f(0.52f, 0.50f, 0.48f); }
    else glColor3f(th.frame[0] * 0.7f, th.frame[1] * 0.7f, th.frame[2] * 0.7f);
    TexBox(0, -0.285f, 0, 10.3f, 0.45f, 8.9f, 4, 1);
    // rails: the apron the trays and coordinates live on (top at -0.01)
    if (tex) glColor3f(0.92f, 0.90f, 0.88f);
    else glColor3f(th.frame[0], th.frame[1], th.frame[2]);
    TexBox(-4.68f, -0.035f, 0, 1.24f, 0.05f, 9.2f, 4, 1);
    TexBox(4.68f, -0.035f, 0, 1.24f, 0.05f, 9.2f, 4, 1);
    TexBox(0, -0.035f, -4.3f, 8.12f, 0.05f, 0.6f, 4, 1);
    TexBox(0, -0.035f, 4.3f, 8.12f, 0.05f, 0.6f, 4, 1);
    // a maple inlay line between the squares and the rails
    if (tex) { glBindTexture(GL_TEXTURE_2D, woodLightTex); glColor3f(1.0f, 0.97f, 0.90f); }
    else glColor3f(th.frame[0] * 1.5f, th.frame[1] * 1.5f, th.frame[2] * 1.5f);
    TexBox(-4.045f, -0.031f, 0, 0.07f, 0.058f, 8.16f, 3, 1);
    TexBox(4.045f, -0.031f, 0, 0.07f, 0.058f, 8.16f, 3, 1);
    TexBox(0, -0.031f, -4.045f, 8.16f, 0.058f, 0.07f, 3, 1);
    TexBox(0, -0.031f, 4.045f, 8.16f, 0.058f, 0.07f, 3, 1);
    // a raised lip around the outer edge
    if (tex) { glBindTexture(GL_TEXTURE_2D, wood); glColor3f(1.0f, 0.98f, 0.95f); }
    else glColor3f(th.frame[0] * 1.2f, th.frame[1] * 1.2f, th.frame[2] * 1.2f);
    TexBox(-5.24f, -0.017f, 0, 0.12f, 0.048f, 9.2f, 4, 1);
    TexBox(5.24f, -0.017f, 0, 0.12f, 0.048f, 9.2f, 4, 1);
    TexBox(0, -0.017f, -4.54f, 10.36f, 0.048f, 0.12f, 4, 1);
    TexBox(0, -0.017f, 4.54f, 10.36f, 0.048f, 0.12f, 4, 1);
    if (tex) glDisable(GL_TEXTURE_2D);
}

// flat board overlays (v1.14): translucent markers lying on the
// tiles themselves, the way modern chess UIs draw them
void MarkerQuad(float cx, float cz, float half, float y, float r, float g, float b, float a) {
    glColor4f(r, g, b, a);
    glBegin(GL_QUADS);
        glVertex3f(cx - half, y, cz - half);
        glVertex3f(cx + half, y, cz - half);
        glVertex3f(cx + half, y, cz + half);
        glVertex3f(cx - half, y, cz + half);
    glEnd();
}

void MarkerDisc(float cx, float cz, float rad, float y, float r, float g, float b, float a) {
    glColor4f(r, g, b, a);
    glBegin(GL_TRIANGLE_FAN);
        glVertex3f(cx, y, cz);
        for (int i = 0; i <= 20; i++) {
            float t = i * 0.3141593f;
            glVertex3f(cx + rad * cosf(t), y, cz + rad * sinf(t));
        }
    glEnd();
}

void MarkerRing(float cx, float cz, float rIn, float rOut, float y, float r, float g, float b, float a) {
    glColor4f(r, g, b, a);
    glBegin(GL_TRIANGLE_STRIP);
        for (int i = 0; i <= 28; i++) {
            float t = i * 0.2243995f;
            float c = cosf(t), s = sinf(t);
            glVertex3f(cx + rIn * c, y, cz + rIn * s);
            glVertex3f(cx + rOut * c, y, cz + rOut * s);
        }
    glEnd();
}

// soft radial glow (v1.17, Chess Ultra language): concentric discs,
// faint at the rim and hot in the centre, so a marker reads as light
// pooled on the board instead of a shape pasted onto it
void GlowDisc(float cx, float cz, float rad, float y, float r, float g, float b, float a) {
    static const float LAYERS[5][2] = {
        {1.00f, 0.16f}, {0.80f, 0.30f}, {0.60f, 0.48f}, {0.42f, 0.70f}, {0.26f, 0.95f}
    };
    for (int i = 0; i < 5; i++)
        MarkerDisc(cx, cz, rad * LAYERS[i][0], y, r, g, b, a * LAYERS[i][1]);
}

// a ring of light with feathered edges (capture targets)
void GlowRing(float cx, float cz, float y, float r, float g, float b, float a) {
    MarkerRing(cx, cz, 0.34f, 0.54f, y, r, g, b, a * 0.30f);
    MarkerRing(cx, cz, 0.38f, 0.50f, y, r, g, b, a * 0.55f);
    MarkerRing(cx, cz, 0.41f, 0.47f, y, r, g, b, a * 0.80f);
}

// a square wash with feathered edges (last move): nested quads whose
// alphas stack toward the middle
void GlowSquare(float cx, float cz, float y, float r, float g, float b, float a) {
    MarkerQuad(cx, cz, 0.50f, y, r, g, b, a * 0.38f);
    MarkerQuad(cx, cz, 0.42f, y, r, g, b, a * 0.34f);
    MarkerQuad(cx, cz, 0.34f, y, r, g, b, a * 0.30f);
}

void MarkerBorder(float cx, float cz, float y, float r, float g, float b, float a) {
    glColor4f(r, g, b, a);
    float o = 0.462f, w = 0.05f;
    glBegin(GL_QUADS);
        glVertex3f(cx - o, y, cz - o); glVertex3f(cx + o, y, cz - o); glVertex3f(cx + o, y, cz - o + w); glVertex3f(cx - o, y, cz - o + w);
        glVertex3f(cx - o, y, cz + o - w); glVertex3f(cx + o, y, cz + o - w); glVertex3f(cx + o, y, cz + o); glVertex3f(cx - o, y, cz + o);
        glVertex3f(cx - o, y, cz - o + w); glVertex3f(cx - o + w, y, cz - o + w); glVertex3f(cx - o + w, y, cz + o - w); glVertex3f(cx - o, y, cz + o - w);
        glVertex3f(cx + o - w, y, cz - o + w); glVertex3f(cx + o, y, cz - o + w); glVertex3f(cx + o, y, cz + o - w); glVertex3f(cx + o - w, y, cz + o - w);
    glEnd();
}

void DrawBoard() {
    int checkSq = -1;
    if (InCheck(state, state.wt)) checkSq = FindKing(state, state.wt);
    bool hintActive = (hintTo >= 0 && glutGet(GLUT_ELAPSED_TIME) < hintUntilMs);
    bool grain = (settings.quality >= 1 && grainTex != 0);
    if (grain) { glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, grainTex); }
    else RichBindWhite();
    if (settings.quality == 2) { // lacquered tiles catch the light
        float spec[4] = {0.35f, 0.35f, 0.35f, 1.0f};
        glMaterialfv(GL_FRONT, GL_SPECULAR, spec);
        glMaterialf(GL_FRONT, GL_SHININESS, 42.0f);
    }
    glNormal3f(0.0f, 1.0f, 0.0f);
    for (int row = 0; row < 8; row++) {
        for (int col = 0; col < 8; col++) {
            bool lightSq = ((row + col) % 2 == 0);
            if (lightSq) { const Theme& th = THEMES[themeIndex]; glColor3f(th.light[0], th.light[1], th.light[2]); }
            else { const Theme& th = THEMES[themeIndex]; glColor3f(th.dark[0], th.dark[1], th.dark[2]); }
            float x = col - 4.0f;
            float z = row - 4.0f;
            if (settings.quality == 2) { // an inlaid tile, not a flat plane
                glPushMatrix();
                    glTranslatef(x + 0.5f, -0.013f, z + 0.5f);
                    glScalef(0.97f, 0.05f, 0.97f);
                    glutSolidCube(1.0);
                glPopMatrix();
            } else {
                glBegin(GL_QUADS);
                    glTexCoord2f(0, 0); glVertex3f(x,     0, z);
                    glTexCoord2f(1, 0); glVertex3f(x + 1, 0, z);
                    glTexCoord2f(1, 1); glVertex3f(x + 1, 0, z + 1);
                    glTexCoord2f(0, 1); glVertex3f(x,     0, z + 1);
                glEnd();
            }
        }
    }
    if (grain) glDisable(GL_TEXTURE_2D);
    if (settings.quality == 2) {
        float spec0[4] = {0, 0, 0, 1};
        glMaterialfv(GL_FRONT, GL_SPECULAR, spec0);
        glMaterialf(GL_FRONT, GL_SHININESS, 0.0f);
    }
    // ---- flat overlays: last move, check, selection, move hints ----
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    ShaderFlat();
    glDepthMask(GL_FALSE);
    float my = (settings.quality == 2) ? 0.016f : 0.004f;
    // v1.17: every marker is light, not paint — warm gold glows pooled
    // on the squares (Chess Ultra language), feathered at the edges
    if (lastMoveFrom >= 0) {
        GlowSquare(lastMoveFrom % 8 - 4 + 0.5f, lastMoveFrom / 8 - 4 + 0.5f, my, 1.0f, 0.80f, 0.42f, 0.34f);
        GlowSquare(lastMoveTo % 8 - 4 + 0.5f, lastMoveTo / 8 - 4 + 0.5f, my, 1.0f, 0.80f, 0.42f, 0.34f);
    }
    if (checkSq >= 0) { // the red glow stays: it was already light, not paint
        float kx = checkSq % 8 - 4 + 0.5f, kz = checkSq / 8 - 4 + 0.5f;
        GlowDisc(kx, kz, 0.56f, my, 0.92f, 0.10f, 0.05f, 0.95f);
    }
    if (selectedFrom >= 0) {
        float sx = selectedFrom % 8 - 4 + 0.5f, sz = selectedFrom / 8 - 4 + 0.5f;
        GlowDisc(sx, sz, 0.64f, my, 1.0f, 0.78f, 0.36f, 0.90f);
    }
    if (hoverSq >= 0 && ui == UI_GAME && !paused && !gameOver && !anim.active && !(aiEnabled && state.wt == aiPlaysWhite)) {
        float hx = hoverSq % 8 - 4 + 0.5f, hz = hoverSq / 8 - 4 + 0.5f;
        if (selectedFrom >= 0) {
            for (size_t i = 0; i < currentLegal.size(); i++)
                if (currentLegal[i].from == selectedFrom && currentLegal[i].to == hoverSq) { MarkerQuad(hx, hz, 0.5f, my + 0.001f, 1.0f, 0.95f, 0.85f, 0.10f); break; }
        } else if (state.b[hoverSq] != 0 && (state.b[hoverSq] > 0) == state.wt) {
            for (size_t i = 0; i < currentLegal.size(); i++)
                if (currentLegal[i].from == hoverSq) { MarkerQuad(hx, hz, 0.5f, my + 0.001f, 1.0f, 0.95f, 0.85f, 0.07f); break; }
        }
    }
    if (selectedFrom >= 0 && !gameOver && !anim.active) {
        for (size_t i = 0; i < currentLegal.size(); i++) {
            const Move& m = currentLegal[i];
            if (m.from != selectedFrom) continue;
            float cx = m.to % 8 - 4 + 0.5f, cz = m.to / 8 - 4 + 0.5f;
            bool capture = state.b[m.to] != 0 || m.isEP;
            if (capture) GlowRing(cx, cz, my, 1.0f, 0.72f, 0.32f, 0.85f);
            else GlowDisc(cx, cz, 0.30f, my, 1.0f, 0.82f, 0.45f, 0.60f);
        }
    }
    if (hintActive) { // the hint keeps its own cool tint: a suggestion, not a move
        float hx = hintTo % 8 - 4 + 0.5f, hz = hintTo / 8 - 4 + 0.5f;
        GlowRing(hx, hz, my, 0.62f, 0.85f, 0.90f, 0.80f);
        float fx = hintFrom % 8 - 4 + 0.5f, fz = hintFrom / 8 - 4 + 0.5f;
        GlowDisc(fx, fz, 0.26f, my, 0.62f, 0.85f, 0.90f, 0.55f);
    }
    ShaderLit();
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_LIGHTING);
}

void DrawCapturedTrays() {
    const int initCount[7] = {0, 8, 2, 2, 2, 1, 1};
    int curW[7] = {0}, curB[7] = {0};
    for (int i = 0; i < 64; i++) {
        int p = state.b[i];
        if (p > 0) curW[p]++; else if (p < 0) curB[-p]++;
    }
    int missW[7], missB[7];
    for (int t = 1; t < 7; t++) { missW[t] = initCount[t] - curW[t]; missB[t] = initCount[t] - curB[t]; }
    if (capFlight.active) {
        if (capFlight.code > 0) { if (missW[capFlight.code] > 0) missW[capFlight.code]--; }
        else { int tc = -capFlight.code; if (missB[tc] > 0) missB[tc]--; }
    }
    int totalB = 0, totalW = 0;
    for (int t = 1; t <= 5; t++) { totalB += missB[t]; totalW += missW[t]; }
    int idx = 0;
    for (int t = QUEEN; t >= PAWN; t--) {
        for (int k = 0; k < missB[t]; k++) {
            float z = (idx - (totalB - 1) / 2.0f) * 0.52f;
            DrawPieceWorld(-t, 4.85f, z, 0.6f, 0.0f);
            idx++;
        }
    }
    idx = 0;
    for (int t = QUEEN; t >= PAWN; t--) {
        for (int k = 0; k < missW[t]; k++) {
            float z = (idx - (totalW - 1) / 2.0f) * 0.52f;
            DrawPieceWorld(t, -4.85f, z, 0.6f, 0.0f);
            idx++;
        }
    }
}

// coordinates are PRINTED on the rails (v1.14): stroke glyphs
// lying flat on the wood, one set per player, each reading
// correctly from its own side - not billboard text floating
// above the surface the way bitmap characters did.
void CoordGlyph(char ch, float cx, float cz, bool forBlack, float ox, float oy) {
    float scale = 0.21f / 119.05f;
    float w = glutStrokeWidth(GLUT_STROKE_ROMAN, ch) * scale;
    glPushMatrix();
        glTranslatef(cx, -0.006f, cz);
        if (forBlack) glRotatef(180.0f, 0, 1, 0);
        glRotatef(-90.0f, 1, 0, 0);
        glTranslatef(-w / 2 + ox, -0.105f + oy, 0);
        glScalef(scale, scale, scale);
        glutStrokeCharacter(GLUT_STROKE_ROMAN, ch);
    glPopMatrix();
}

void DrawCoordinates() {
    glDisable(GL_LIGHTING);
    const Theme& th = THEMES[themeIndex];
    glLineWidth(1.6f);
    // two passes: a dark underlay offset a hair down-right (in each
    // reader's own frame) carves the edge, the theme colour prints on top
    for (int pass = 0; pass < 2; pass++) {
        if (pass == 0) glColor3f(0.08f, 0.05f, 0.03f);
        else glColor3f(th.coord[0], th.coord[1], th.coord[2]);
        float ox = (pass == 0) ? 0.012f : 0.0f;
        float oy = (pass == 0) ? -0.012f : 0.0f;
        for (int c = 0; c < 8; c++) {
            CoordGlyph('a' + c, c - 4 + 0.5f, 4.3f, false, ox, oy);
            CoordGlyph('a' + c, c - 4 + 0.5f, -4.3f, true, ox, oy);
        }
        for (int r = 0; r < 8; r++) {
            CoordGlyph('8' - r, -4.68f, r - 4 + 0.5f, false, ox, oy);
            CoordGlyph('8' - r, 4.68f, r - 4 + 0.5f, true, ox, oy);
        }
    }
    glLineWidth(1.0f);
    glEnable(GL_LIGHTING);
}

// -------------------- moving light (v1.10) --------------------
// The scene's light is alive: the Garden's sun arcs across the sky
// (a full arc in 180 s, warming as it gets low, sky and fog tint
// with it), Midnight's moon circles slowly (240 s), the Study's
// lamp sways gently. Lighting and shadow projection both read the
// SAME live position every frame, so they can never disagree.
float liveLightPos[3] = {5.0f, 10.0f, 5.0f};

struct LiveScene {
    float lightPos[3], lightCol[3], amb[3], bg[3], fogCol[3];
};

void ComputeLiveScene(LiveScene& L) {
    const SceneDef& sc = SCENES[settings.scene];
    for (int i = 0; i < 3; i++) {
        L.lightPos[i] = sc.lightPos[i];
        L.lightCol[i] = sc.lightCol[i];
        L.amb[i] = sc.amb[i];
        L.bg[i] = sc.bg[i];
        L.fogCol[i] = sc.fogCol[i];
    }
    float t = glutGet(GLUT_ELAPSED_TIME) / 1000.0f;
    if (sc.kind == 1) { // The Study: a hanging lamp's gentle sway
        L.lightPos[0] += 0.45f * sinf(t * 0.8976f);
        L.lightPos[2] += 0.30f * sinf(t * 0.8976f + 1.3f);
    } else if (sc.kind == 2) { // The Garden: the sun's arc
        float p = fmodf(t, 180.0f) / 180.0f;
        float th = 3.14159f * (0.15f + 0.70f * p);
        L.lightPos[0] = cosf(th) * 13.0f;
        L.lightPos[1] = sinf(th) * 13.0f;
        L.lightPos[2] = 4.0f;
        float w = 1.0f - sinf(th); // 0 at noon, ~0.55 low
        L.lightCol[0] = 1.0f;
        L.lightCol[1] = 1.0f - 0.38f * w;
        L.lightCol[2] = 0.97f - 0.63f * w;
        const float noonSky[3] = {0.62f, 0.78f, 0.92f};
        const float lowSky[3] = {0.98f, 0.62f, 0.38f};
        for (int i = 0; i < 3; i++) {
            L.bg[i] = noonSky[i] + (lowSky[i] - noonSky[i]) * w * 0.8f;
            L.fogCol[i] = L.bg[i];
        }
    } else if (sc.kind == 3) { // Midnight: the moon's slow circle
        float a = t * 0.02618f; // 2pi / 240 s
        L.lightPos[0] = 9.0f * sinf(a);
        L.lightPos[1] = 9.5f;
        L.lightPos[2] = -6.0f * cosf(a);
    }
    liveLightPos[0] = L.lightPos[0];
    liveLightPos[1] = L.lightPos[1];
    liveLightPos[2] = L.lightPos[2];
}

// -------------------- projected shadows (v1.9) --------------------
// Shadows = High: every piece's real silhouette is projected from
// the scene's light onto the board plane into the stencil buffer,
// then the marked area is darkened exactly once - true shapes that
// lean away from the light and stretch as a piece hops, with no
// double-dark overlaps. Low keeps the classic blob shadows.
void BuildShadowMatrix(float m[16], float lx, float ly, float lz) {
    float L[4] = {lx, ly, lz, 1.0f};       // positional light
    float P[4] = {0.0f, 1.0f, 0.0f, 0.0f}; // plane y = 0
    float dot = ly;                        // P . L
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < 4; i++)
            m[j * 4 + i] = (i == j ? dot : 0.0f) - L[i] * P[j];
}

void CastOneShadow(const float m[16], int code, float wx, float wz, float scale, float yOff) {
    glPushMatrix();
        glMultMatrixf(m);
        glTranslatef(wx, 0, wz);
        glTranslatef(0, yOff, 0);
        glScalef(scale, scale, scale);
        // lean caster (v1.12.1): a shadow needs only the silhouette -
        // use the low-poly list when it exists (~13x cheaper than the
        // full-detail one) and skip material/texture state entirely
        int t = abs(code);
        GLuint lst = pieceListsLo[t] != 0 ? pieceListsLo[t] : ActivePieceList(t);
        if (lst != 0) {
            glRotatef(MODEL_ROT[t] + (code > 0 ? 180.0f : 0.0f), 0, 1, 0);
            glCallList(lst);
        } else {
            DrawShapeOnly(code); // lathe fallback has no list to call
        }
    glPopMatrix();
}

void DrawShadowCasters(const float m[16], bool includeTrays) {
    for (int sq = 0; sq < 64; sq++) {
        if (state.b[sq] == 0) continue;
        if (anim.active && sq == anim.to) continue;
        if (anim.active && anim.castle && sq == anim.rookTo) continue;
        CastOneShadow(m, state.b[sq], sq % 8 - 4 + 0.5f, sq / 8 - 4 + 0.5f, 1.0f, 0.0f);
    }
    if (anim.active) {
        float t = anim.t > 1.0f ? 1.0f : anim.t;
        float e = t * t * (3.0f - 2.0f * t);
        if (anim.capturedCode != 0 && anim.capturedSq != anim.to && t < 0.8f)
            CastOneShadow(m, anim.capturedCode, anim.capturedSq % 8 - 4 + 0.5f, anim.capturedSq / 8 - 4 + 0.5f, 1.0f, 0.0f);
        float fx = anim.from % 8 - 4 + 0.5f, fz = anim.from / 8 - 4 + 0.5f;
        float tx = anim.to % 8 - 4 + 0.5f, tz = anim.to / 8 - 4 + 0.5f;
        float y = sin(3.14159f * t) * anim.hop;
        CastOneShadow(m, anim.code, fx + (tx - fx) * e, fz + (tz - fz) * e, 1.0f, y);
        if (anim.castle) {
            float rfx = anim.rookFrom % 8 - 4 + 0.5f, rz = anim.rookFrom / 8 - 4 + 0.5f;
            float rtx = anim.rookTo % 8 - 4 + 0.5f;
            CastOneShadow(m, anim.rookCode, rfx + (rtx - rfx) * e, rz, 1.0f, sin(3.14159f * t) * 0.15f);
        }
    }
    if (includeTrays) {   // captured trays - same layout as DrawCapturedTrays
        const int initCount[7] = {0, 8, 2, 2, 2, 1, 1};
        int curW[7] = {0}, curB[7] = {0};
        for (int i = 0; i < 64; i++) {
            int p = state.b[i];
            if (p > 0) curW[p]++; else if (p < 0) curB[-p]++;
        }
        int missW[7], missB[7];
        for (int t = 1; t < 7; t++) { missW[t] = initCount[t] - curW[t]; missB[t] = initCount[t] - curB[t]; }
        if (anim.active && anim.capturedCode != 0) {
            if (anim.capturedCode > 0) { if (missW[anim.capturedCode] > 0) missW[anim.capturedCode]--; }
            else { int tc = -anim.capturedCode; if (missB[tc] > 0) missB[tc]--; }
        }
        int totalB = 0, totalW = 0;
        for (int t = 1; t <= 5; t++) { totalB += missB[t]; totalW += missW[t]; }
        int idx = 0;
        for (int t = QUEEN; t >= PAWN; t--)
            for (int k = 0; k < missB[t]; k++) {
                CastOneShadow(m, -t, 4.85f, (idx - (totalB - 1) / 2.0f) * 0.52f, 0.6f, 0.0f);
                idx++;
            }
        idx = 0;
        for (int t = QUEEN; t >= PAWN; t--)
            for (int k = 0; k < missW[t]; k++) {
                CastOneShadow(m, t, -4.85f, (idx - (totalW - 1) / 2.0f) * 0.52f, 0.6f, 0.0f);
                idx++;
            }
    }
}

void DrawProjectedShadows() {
    float m[16];
    BuildShadowMatrix(m, liveLightPos[0], liveLightPos[1], liveLightPos[2]);

    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_ENABLE_BIT | GL_STENCIL_BUFFER_BIT);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glDepthMask(GL_FALSE);
    glDisable(GL_DEPTH_TEST); // the stencil only needs the 2D footprint - depth would punch holes in it
    glDisable(GL_LIGHTING);
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(GL_ALWAYS, 1, 0xff);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    DrawShadowCasters(m, true);

    bool soft = (settings.quality == 2);
    if (soft) { // a second, jittered projection feathers the edge (marked 2)
        float lx = liveLightPos[0], ly = liveLightPos[1], lz = liveLightPos[2];
        float gl2 = sqrtf(lx * lx + lz * lz);
        if (gl2 < 0.001f) gl2 = 1.0f;
        float m2[16];
        BuildShadowMatrix(m2, lx - lz / gl2 * 0.6f, ly, lz + lx / gl2 * 0.6f);
        glStencilFunc(GL_NOTEQUAL, 1, 0xff);
        glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
        DrawShadowCasters(m2, false);
    }

    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    float shY = (settings.quality == 2) ? 0.016f : 0.004f; // ride on top of the bevelled tiles
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    glStencilFunc(GL_EQUAL, 1, 0xff);
    ShaderFlat();
    glColor4f(0.0f, 0.0f, 0.0f, 0.34f);
    glBegin(GL_QUADS);
        glNormal3f(0, 1, 0);
        glVertex3f(-5.3f, shY, -4.6f); glVertex3f(-5.3f, shY, 4.6f);
        glVertex3f(5.3f, shY, 4.6f); glVertex3f(5.3f, shY, -4.6f);
    glEnd();
    if (soft) {
        glStencilFunc(GL_EQUAL, 2, 0xff);
        glColor4f(0.0f, 0.0f, 0.0f, 0.17f);
        glBegin(GL_QUADS);
            glNormal3f(0, 1, 0);
            glVertex3f(-5.3f, shY, -4.6f); glVertex3f(-5.3f, shY, 4.6f);
            glVertex3f(5.3f, shY, 4.6f); glVertex3f(5.3f, shY, -4.6f);
        glEnd();
    }
    ShaderLit();
    glPopAttrib();
}

void OnDisplay() {
    KickTimer();
    glDisable(GL_TEXTURE_2D);
    if (settings.quality >= 1) glEnable(GL_MULTISAMPLE); else glDisable(GL_MULTISAMPLE);
    const SceneDef& sc = SCENES[settings.scene];
    LiveScene LS;
    ComputeLiveScene(LS);
    glClearColor(LS.bg[0], LS.bg[1], LS.bg[2], 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    SetTransformations();

    float lightPos[4] = {LS.lightPos[0], LS.lightPos[1], LS.lightPos[2], 1.0f};
    glLightfv(GL_LIGHT0, GL_POSITION, lightPos);
    float lightCol[4] = {LS.lightCol[0], LS.lightCol[1], LS.lightCol[2], 1.0f};
    glLightfv(GL_LIGHT0, GL_DIFFUSE, lightCol);
    float lightAmb[4] = {LS.amb[0], LS.amb[1], LS.amb[2], 1.0f};
    glLightfv(GL_LIGHT0, GL_AMBIENT, lightAmb);
    if (sc.fogDensity > 0.0f) {
        float fogCol[4] = {LS.fogCol[0], LS.fogCol[1], LS.fogCol[2], 1.0f};
        glEnable(GL_FOG);
        glFogi(GL_FOG_MODE, GL_EXP2);
        glFogfv(GL_FOG_COLOR, fogCol);
        glFogf(GL_FOG_DENSITY, sc.fogDensity);
    } else {
        glDisable(GL_FOG);
    }

    RichBegin(sc.fogDensity > 0.0f, LS.lightPos[0], LS.lightPos[1], LS.lightPos[2]);
    DrawScene();
    if (soloIdx >= 0) { RichEnd(); return; } // solo stage: no board, no pieces
    float defSpec[4] = {0.4f, 0.4f, 0.4f, 1.0f};
    glMaterialfv(GL_FRONT, GL_SPECULAR, defSpec);
    glMaterialf(GL_FRONT, GL_SHININESS, 25.0f);

    DrawFrame();
    DrawBoard();
    if (settings.shadows == 2) DrawProjectedShadows();

    for (int sq = 0; sq < 64; sq++) {
        if (state.b[sq] == 0) continue;
        if (anim.active && sq == anim.to) continue;
        if (anim.active && anim.castle && sq == anim.rookTo) continue;
        DrawPieceAt(state.b[sq], sq / 8, sq % 8);
    }
    if (anim.active) {
        float t = anim.t > 1.0f ? 1.0f : anim.t;
        float e = t * t * (3.0f - 2.0f * t);
        float fx = anim.from % 8 - 4 + 0.5f, fz = anim.from / 8 - 4 + 0.5f;
        float tx = anim.to % 8 - 4 + 0.5f, tz = anim.to / 8 - 4 + 0.5f;
        float y = sin(3.14159f * t) * anim.hop;
        DrawPieceWorld(anim.code, fx + (tx - fx) * e, fz + (tz - fz) * e, 1.0f, y);
        if (anim.castle) {
            float rfx = anim.rookFrom % 8 - 4 + 0.5f, rz = anim.rookFrom / 8 - 4 + 0.5f;
            float rtx = anim.rookTo % 8 - 4 + 0.5f;
            DrawPieceWorld(anim.rookCode, rfx + (rtx - rfx) * e, rz, 1.0f, sin(3.14159f * t) * 0.15f);
        }
    }

    if (capFlight.active) {
        float ft = capFlight.t > 1.0f ? 1.0f : capFlight.t;
        float fe = ft < 0.18f ? 0.0f : (ft - 0.18f) / 0.82f;
        fe = fe * fe * (3.0f - 2.0f * fe);
        float fy = sinf(fe * 3.14159f) * 0.85f;
        float fs = 1.0f - 0.4f * fe;
        DrawPieceWorld(capFlight.code, capFlight.sx + (capFlight.tx - capFlight.sx) * fe,
                       capFlight.sz + (capFlight.tz - capFlight.sz) * fe, fs, fy);
    }

    DrawCapturedTrays();
    RichEnd();
    glDisable(GL_TEXTURE_2D);
    DrawCoordinates();
}

// ----------------------------- HUD -----------------------------
void Text(float x, float y, const string& s, void* font, float r, float g, float b) {
    glColor3f(r, g, b);
    glRasterPos2f(x, y);
    for (size_t i = 0; i < s.size(); i++) glutBitmapCharacter(font, s[i]);
}

int TextWidth(const string& s, void* font) {
    int w = 0;
    for (size_t i = 0; i < s.size(); i++) w += glutBitmapWidth(font, s[i]);
    return w;
}

void TextCentered(float cx, float y, const string& s, void* font, float r, float g, float b) {
    Text(cx - TextWidth(s, font) / 2.0f, y, s, font, r, g, b);
}

string ClockText(float seconds) {
    if (seconds < 0) seconds = 0;
    int t = (int)seconds;
    string s = to_string(t / 60) + ":";
    if (t % 60 < 10) s += "0";
    s += to_string(t % 60);
    return s;
}

int PromoX0() { return (winW - (4 * 64 + 3 * 8)) / 2; }

void DrawHUD() {
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    gluOrtho2D(0, winW, 0, winH);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glDisable(GL_LIGHTING);
    glDisable(GL_DEPTH_TEST);

    void* big = GLUT_BITMAP_HELVETICA_18;
    void* small = GLUT_BITMAP_HELVETICA_12;

    // v1.17 HUD (Chess Ultra arrangement): two slim plates in the top
    // corners carry name + clock; the game record lives in one side
    // plate; a single status line speaks only when there is news.
    // The board is the interface.
    int eval = EvalBoard(state);

    auto plateRect = [&](float x0, float y0, float x1, float y1, bool active) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(0.05f, 0.06f, 0.05f, 0.72f);
        glBegin(GL_QUADS);
            glVertex2f(x0, y0); glVertex2f(x1, y0); glVertex2f(x1, y1); glVertex2f(x0, y1);
        glEnd();
        glDisable(GL_BLEND);
        if (active) glColor3f(1.0f, 0.78f, 0.30f); else glColor3f(0.45f, 0.45f, 0.45f);
        glBegin(GL_LINE_LOOP);
            glVertex2f(x0, y0); glVertex2f(x1, y0); glVertex2f(x1, y1); glVertex2f(x0, y1);
        glEnd();
    };
    auto sideName = [&](bool whiteSide) -> string {
        if (aiEnabled) {
            if (whiteSide == aiPlaysWhite) {
                const char* l = (aiLevel == 0) ? "Easy" : (aiLevel == 1) ? "Medium" : "Hard";
                return string("COMPUTER - ") + l;
            }
            return "YOU";
        }
        return whiteSide ? "WHITE" : "BLACK";
    };
    auto clockPlate = [&](bool leftSide, bool whiteSide) {
        string name = sideName(whiteSide);
        string clk = clocksOn ? ClockText(whiteSide ? state.wc : state.bc) : string("--:--");
        float nw = (float)TextWidth(name, small), cw2 = (float)TextWidth(clk, big);
        float pw = nw + cw2 + 46; if (pw < 176) pw = 176;
        float x0 = leftSide ? 10 : winW - 10 - pw;
        float y1 = winH - 12, y0 = y1 - 38;
        bool active = (state.wt == whiteSide) && !gameOver;
        plateRect(x0, y0, x0 + pw, y1, active);
        double secs = whiteSide ? state.wc : state.bc;
        bool low = clocksOn && secs < 30.0 && !gameOver;
        float r = low ? 1.0f : (active ? 0.98f : 0.72f);
        float g = low ? 0.35f : (active ? 0.95f : 0.72f);
        float b = low ? 0.30f : (active ? 0.88f : 0.72f);
        Text(x0 + 14, y0 + 15, name, small, 0.82f, 0.82f, 0.78f);
        Text(x0 + pw - 14 - cw2, y0 + 11, clk, big, r, g, b);
    };
    clockPlate(true, true);
    clockPlate(false, false);

    if (promoPending) { // dark backdrop behind the promotion picker pieces
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(0.10f, 0.12f, 0.10f, 0.88f);
        float x0 = PromoX0() - 12, x1 = PromoX0() + 292;
        float y0 = winH - 124, y1 = winH - 36;
        glBegin(GL_QUADS);
            glVertex2f(x0, y0); glVertex2f(x1, y0); glVertex2f(x1, y1); glVertex2f(x0, y1);
        glEnd();
        glDisable(GL_BLEND);
    }
    // one status line, bottom centre, only when there is something to
    // say — a bare "White to move" stays silent (v1.17)
    {
        string line;
        if (promoPending) line = "Choose your promotion piece";
        else if (!hintText.empty() && glutGet(GLUT_ELAPSED_TIME) < hintUntilMs) line = hintText;
        else if (!gameOver && statusText != "White to move" && statusText != "Black to move") line = statusText;
        if (!line.empty()) {
            float tw = (float)TextWidth(line, big);
            plateRect(winW / 2.0f - tw / 2 - 16, 26, winW / 2.0f + tw / 2 + 16, 58, false);
            TextCentered(winW / 2.0f, 37, line, big, 0.95f, 0.93f, 0.88f);
        }
    }

    // one side plate on the right edge carries the record of the game —
    // eval, material, clock/theme, and the last moves — as a single
    // designed object instead of loose chips in the corners (v1.17).
    // Tab collapses it to the minimal lines (eval + material) and back;
    // expanded, the plate is only as tall as its rows (v1.17.1)
    {
        const int initCount[7] = {0, 8, 2, 2, 2, 1, 1};
        const int val[7] = {0, 100, 320, 330, 500, 900, 0};
        int curW[7] = {0}, curB[7] = {0};
        for (int i = 0; i < 64; i++) {
            int p = state.b[i];
            if (p > 0) curW[p]++; else if (p < 0) curB[-p]++;
        }
        int matDiff = 0;
        for (int t = PAWN; t <= QUEEN; t++)
            matDiff += ((initCount[t] - curB[t]) - (initCount[t] - curW[t])) * val[t];
        char eb[40];
        snprintf(eb, sizeof(eb), "Eval  %+.1f", eval / 100.0);
        string matLine;
        if (matDiff != 0) {
            char mb[48];
            snprintf(mb, sizeof(mb), "Material  %s %+.1f", matDiff > 0 ? "White" : "Black", matDiff / 100.0);
            matLine = mb;
        }
        float px1 = winW - 10, px0 = px1 - 236;
        float py1 = winH - 62;
        float tx = px0 + 14;
        if (!settings.panel) { // collapsed: the minimal lines only
            float ph = matLine.empty() ? 34 : 52;
            plateRect(px0, py1 - ph, px1, py1, false);
            Text(tx, py1 - 22, eb, small, 0.88f, 0.88f, 0.84f);
            Text(px1 - 14 - TextWidth("Tab", small), py1 - 22, "Tab", small, 0.55f, 0.57f, 0.52f);
            if (!matLine.empty()) Text(tx, py1 - 40, matLine, small, 0.78f, 0.78f, 0.74f);
        } else { // expanded: full record, height fitted to the rows
            vector<string> rows;
            rows.push_back(eb);
            if (!matLine.empty()) rows.push_back(matLine);
            rows.push_back(string("Clock  ") + TC_LIST[activeTc].name + "    Theme  " + THEMES[themeIndex].name);
            size_t total = moveLog.size();
            size_t full = (total + 1) / 2;
            size_t firstFull = full > 8 ? full - 8 : 0; // the last 8 full moves
            int moveRows = 0;
            for (size_t f = firstFull; f * 2 < total; f++) {
                string row = to_string(f + 1) + ".  " + moveLog[f * 2];
                if (f * 2 + 1 < total) row += "    " + moveLog[f * 2 + 1];
                rows.push_back(row);
                moveRows++;
            }
            float ph = 16 + (float)rows.size() * 18 + (moveRows > 0 ? 8 : 0) + 20;
            float py0 = py1 - ph; if (py0 < 8) py0 = 8;
            plateRect(px0, py0, px1, py1, false);
            float ty = py1 - 24;
            for (size_t i = 0; i < rows.size(); i++) {
                bool dim = rows[i].rfind("Clock", 0) == 0 || rows[i].rfind("Material", 0) == 0;
                if (dim) Text(tx, ty, rows[i], small, 0.78f, 0.78f, 0.74f);
                else Text(tx, ty, rows[i], small, 0.88f, 0.88f, 0.84f);
                ty -= 18;
                if (rows[i].rfind("Clock", 0) == 0) ty -= 8; // gap before the moves
            }
            Text(tx, py0 + 8, "Tab - collapse", small, 0.55f, 0.57f, 0.52f);
        }
    }

    if (settings.perf && !reviewing) {
        char pb[96];
        if (aiThinkMs >= 0) snprintf(pb, sizeof(pb), "FPS %.0f - worst frame %d ms - AI think %.2f s", perfFps, perfWorstShown, aiThinkMs / 1000.0f);
        else snprintf(pb, sizeof(pb), "FPS %.0f - worst frame %d ms", perfFps, perfWorstShown);
        int tw = (int)glutBitmapLength(small, (const unsigned char*)pb);
        Text(winW - tw - 12, 46, pb, small, 0.35f, 0.85f, 0.45f);
    }
    if (gameOver && !reviewing) {
        string title, sub;
        GameOverParts(title, sub);
        float x0 = winW / 2.0f - 230, x1 = winW / 2.0f + 230;
        float y0 = winH / 2.0f - 64, y1 = winH / 2.0f + 64;
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(0.08f, 0.10f, 0.08f, 0.90f);
        glBegin(GL_QUADS);
            glVertex2f(x0, y0); glVertex2f(x1, y0); glVertex2f(x1, y1); glVertex2f(x0, y1);
        glEnd();
        glDisable(GL_BLEND);
        TextCentered(winW / 2.0f, winH / 2.0f + 24, title, big, 0.98f, 0.95f, 0.85f);
        TextCentered(winW / 2.0f, winH / 2.0f - 4, sub, small, 0.85f, 0.85f, 0.80f);
        TextCentered(winW / 2.0f, winH / 2.0f - 34, "N: new game   -   arrows: review   -   P: save PGN", small, 0.65f, 0.70f, 0.65f);
    }

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_LIGHTING);
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
}

void DrawPromoPicker() {
    if (!promoPending) return;
    int codes[4] = {QUEEN, ROOK, BISHOP, KNIGHT};
    glEnable(GL_SCISSOR_TEST);
    for (int i = 0; i < 4; i++) {
        int vx = PromoX0() + i * 72;
        int vy = winH - 112;
        glViewport(vx, vy, 64, 64);
        glScissor(vx, vy, 64, 64);
        glClear(GL_DEPTH_BUFFER_BIT);
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        gluPerspective(38.0, 1.0, 0.1, 20.0);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        gluLookAt(0.0, 0.80, 2.05, 0.0, 0.38, 0.0, 0.0, 1.0, 0.0);
        float lightPos[4] = {5.0f, 10.0f, 5.0f, 1.0f};
        glLightfv(GL_LIGHT0, GL_POSITION, lightPos);
        float amb[4] = {0.25f, 0.25f, 0.25f, 1.0f};
        glLightfv(GL_LIGHT0, GL_AMBIENT, amb);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_LIGHTING);
        glPushMatrix();
            glRotatef(promoSpin + i * 15.0f, 0, 1, 0);
            DrawShapeOnly(state.wt ? codes[i] : -codes[i]);
        glPopMatrix();
    }
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, winW, winH);
    glDisable(GL_TEXTURE_2D);
}

// ----------------------------- v1.6: menu, controls, pause -----------------------------
const int MENU_ROWS = 12;
const int PAUSE_ROWS = 7;

bool MenuRowIsSetting(int i) { return i >= 3 && i <= 7; }

string MenuRowLabel(int i) {
    switch (i) {
        case 0: return "Play vs AI";
        case 1: return "Two Players";
        case 2: return "Load PGN";
        case 3: return string("Difficulty: ") + (aiLevel == 0 ? "Easy" : aiLevel == 1 ? "Medium" : "Hard");
        case 4: return string("Play as: ") + (playAsBlack ? "Black" : "White");
        case 5: return string("Time control: ") + TC_LIST[tcIndex].name;
        case 6: return string("Theme: ") + THEMES[themeIndex].name;
        case 7: return string("Scene: ") + SCENES[settings.scene].name;
        case 8: return "Settings";
        case 9: return "Graphics";
        case 10: return "Controls";
        case 11: return "Quit";
    }
    return "";
}

void MenuAdjust(int dir) {
    arrowPopRow = menuSel; arrowPopDir = dir; arrowPopStartMs = glutGet(GLUT_ELAPSED_TIME);
    switch (menuSel) {
        case 3: aiLevel = (aiLevel + dir + 3) % 3; break;
        case 4: playAsBlack = !playAsBlack; break;
        case 5: tcIndex = (tcIndex + dir + 6) % 6; break;
        case 6: themeIndex = (themeIndex + dir + 4) % 4; break;
        case 7: settings.scene = (settings.scene + dir + SCENE_COUNT) % SCENE_COUNT; SaveSettings(); break;
    }
    glutPostRedisplay();
}

void StartGame(bool vsAI) {
    aiEnabled = vsAI;
    if (vsAI) aiPlaysWhite = playAsBlack;
    paused = false;
    menuStatus.clear();
    Restart();
    ui = UI_GAME;
    glutPostRedisplay();
}

void MenuActivate() {
    switch (menuSel) {
        case 0: StartGame(true); break;
        case 1: StartGame(false); break;
        case 2:
            aiEnabled = false;
            if (LoadPGN()) { paused = false; menuStatus.clear(); ui = UI_GAME; }
            else menuStatus = "game.pgn not found next to the game";
            break;
        case 3: case 4: case 5: case 6: case 7: MenuAdjust(1); break;
        case 8: settingsReturn = 0; settingsSel = 0; ui = UI_SETTINGS; break;
        case 9: graphicsReturn = 0; graphicsSel = 0; ui = UI_GRAPHICS; break;
        case 10: controlsReturn = 0; ui = UI_CONTROLS; break;
        case 11: exit(0); break;
    }
    glutPostRedisplay();
}

string PauseRowLabel(int i) {
    const char* L[PAUSE_ROWS] = {"Resume", "Settings", "Graphics", "Controls", "Restart game", "Main menu", "Quit"};
    return L[i];
}

void PauseActivate() {
    switch (pauseSel) {
        case 0: paused = false; break;
        case 1: settingsReturn = 1; settingsSel = 0; ui = UI_SETTINGS; break;
        case 2: graphicsReturn = 1; graphicsSel = 0; ui = UI_GRAPHICS; break;
        case 3: controlsReturn = 1; ui = UI_CONTROLS; break;
        case 4: Restart(); paused = false; break;
        case 5: paused = false; ui = UI_MENU; break;
        case 6: exit(0); break;
    }
    glutPostRedisplay();
}

const int SETTINGS_ROWS = 6;

string SettingsRowLabel(int i) {
    char buf[64];
    switch (i) {
        case 0: snprintf(buf, sizeof(buf), "Music volume: %d%%", settings.musicVol); return buf;
        case 1: snprintf(buf, sizeof(buf), "Effects volume: %d%%", settings.sfxVol); return buf;
        case 2: return string("Camera speed: ") + (settings.camSpeed == 0 ? "Slow" : settings.camSpeed == 1 ? "Normal" : "Fast");
        case 3: return string("Scene: ") + SCENES[settings.scene].name;
        case 4: return string("Board theme: ") + THEMES[themeIndex].name;
        case 5: return "Back";
    }
    return "";
}

void SettingsAdjust(int dir) {
    arrowPopRow = settingsSel; arrowPopDir = dir; arrowPopStartMs = glutGet(GLUT_ELAPSED_TIME);
    switch (settingsSel) {
        case 0: settings.musicVol = max(0, min(100, settings.musicVol + dir * 5)); MusicApplyVolume(); break;
        case 1: settings.sfxVol = max(0, min(100, settings.sfxVol + dir * 5)); break;
        case 2: settings.camSpeed = (settings.camSpeed + dir + 3) % 3; break;
        case 3: settings.scene = (settings.scene + dir + SCENE_COUNT) % SCENE_COUNT; break;
        case 4: themeIndex = (themeIndex + dir + 4) % 4; break;
    }
    SaveSettings();
    glutPostRedisplay();
}

void SettingsBack() {
    ui = (settingsReturn == 1) ? UI_GAME : UI_MENU;
    glutPostRedisplay();
}

// ----------------------------- graphics tab (v1.11) -----------------------------
const int GRAPHICS_ROWS = 8;

string GraphicsRowLabel(int i) {
    switch (i) {
        case 0: return string("Shadows: ") + (settings.shadows == 0 ? "Off" : settings.shadows == 1 ? "Low" : "High");
        case 1: return string("Piece animation: ") + (settings.anim ? "On" : "Off");
        case 2: return string("Quality: ") + (settings.quality == 0 ? "Low" : settings.quality == 1 ? "Medium" : "High");
        case 3: return string("Performance overlay: ") + (settings.perf ? "On" : "Off");
        case 4: return string("Fullscreen: ") + (fullscreenOn ? "On" : "Off");
        case 5: return string("Cinematic camera: ") + (settings.cine ? "On" : "Off");
        case 6: return string("Renderer: ") + (settings.rich ? "Rich" : "Classic");
        case 7: return "Back";
    }
    return "";
}

void GraphicsBack() {
    ui = (graphicsReturn == 1) ? UI_GAME : UI_MENU;
    glutPostRedisplay();
}

void GraphicsAdjust(int dir) {
    arrowPopRow = graphicsSel; arrowPopDir = dir; arrowPopStartMs = glutGet(GLUT_ELAPSED_TIME);
    switch (graphicsSel) {
        case 0: settings.shadows = (settings.shadows + dir + 3) % 3; break;
        case 1: if (dir != 0) settings.anim = !settings.anim; break;
        case 2: settings.quality = (settings.quality + dir + 3) % 3; break;
        case 3: if (dir != 0) settings.perf = !settings.perf; break;
        case 4: if (dir != 0) ToggleFullscreen(); break;
        case 5: if (dir != 0) { settings.cine = !settings.cine; ApplyCinematic(); } break;
        case 6: if (dir != 0) settings.rich = !settings.rich; break;
    }
    SaveSettings();
    EnsureTiersForSettings();
    glutPostRedisplay();
}

void GraphicsActivate() {
    if (graphicsSel == GRAPHICS_ROWS - 1) GraphicsBack();
    else GraphicsAdjust(1);
}

void SettingsActivate() {
    if (settingsSel == SETTINGS_ROWS - 1) SettingsBack();
    else SettingsAdjust(1);
}

float SettingsTopY() { return winH * 0.62f; }
float MenuTopY() { return winH * 0.56f; }
float PauseTopY() { return winH / 2.0f + 55; }

bool RowAt(int mx, int my, float topY, int rows, int& row) {
    int hy = winH - my;
    for (int i = 0; i < rows; i++) {
        float y = topY - i * 34;
        if (hy >= y - 9 && hy <= y + 24 && mx >= winW / 2 - 190 && mx <= winW / 2 + 190) { row = i; return true; }
    }
    return false;
}

void BeginOverlay() {
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    gluOrtho2D(0, winW, 0, winH);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glDisable(GL_LIGHTING);
    glDisable(GL_DEPTH_TEST);
}

void EndOverlay() {
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_LIGHTING);
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
}

void Veil(float a) {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0.04f, 0.05f, 0.04f, a);
    glBegin(GL_QUADS);
        glVertex2f(0, 0); glVertex2f((float)winW, 0); glVertex2f((float)winW, (float)winH); glVertex2f(0, (float)winH);
    glEnd();
    glDisable(GL_BLEND);
}

void RowBar(float cx, float baselineY) {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0.72f, 0.55f, 0.25f, 0.38f);
    glBegin(GL_QUADS);
        glVertex2f(cx - 185, baselineY - 8); glVertex2f(cx + 185, baselineY - 8);
        glVertex2f(cx + 185, baselineY + 23); glVertex2f(cx - 185, baselineY + 23);
    glEnd();
    glDisable(GL_BLEND);
}

void StrokeTextCentered(float cx, float y, const char* s, float scale, float r, float g, float b, float width) {
    float w = 0;
    for (const char* p = s; *p; p++) w += (float)glutStrokeWidth(GLUT_STROKE_ROMAN, *p);
    w *= scale;
    glColor3f(r, g, b);
    glLineWidth(width);
    glPushMatrix();
    glTranslatef(cx - w / 2, y, 0);
    glScalef(scale, scale, 1);
    for (const char* p = s; *p; p++) glutStrokeCharacter(GLUT_STROKE_ROMAN, *p);
    glPopMatrix();
    glLineWidth(1);
}

void SettingArrowCentres(float cx, const string& label, void* font, float& leftCx, float& rightCx) {
    float wLabel = (float)TextWidth(label, font);
    float wL = (float)TextWidth("<", font), wR = (float)TextWidth(">", font);
    float gap = (float)TextWidth("  ", font);
    float x0 = cx - (wL + gap + wLabel + gap + wR) / 2;
    leftCx = x0 + wL / 2;
    rightCx = x0 + wL + gap + wLabel + gap + wR / 2;
}

// A setting row: the label centred, the < > arrows drawn separately
// so they can move - on the selected row they breathe gently, and
// the pressed arrow pops in its direction (v1.7.2).
void DrawSettingRow(float cx, float y, const string& label, bool selected, int rowIdx, void* font) {
    float leftCx, rightCx;
    SettingArrowCentres(cx, label, font, leftCx, rightCx);
    float wL = (float)TextWidth("<", font);
    int now = glutGet(GLUT_ELAPSED_TIME);
    float nudge = 0, popL = 0, popR = 0;
    if (selected) {
        nudge = sinf(now * 0.006f) * 1.6f;
        if (rowIdx == arrowPopRow && now - arrowPopStartMs < 220) {
            float k = 1.0f - (now - arrowPopStartMs) / 220.0f;
            if (arrowPopDir < 0) popL = -5.0f * k;
            else if (arrowPopDir > 0) popR = 5.0f * k;
        }
        RowBar(cx, y);
    }
    float tr = selected ? 1.0f : 0.72f, tg = selected ? 0.98f : 0.74f, tb = selected ? 0.92f : 0.70f;
    float ar = selected ? 0.92f : 0.72f, ag = selected ? 0.74f : 0.74f, ab = selected ? 0.42f : 0.70f;
    Text(leftCx - wL / 2 - nudge + popL, y, "<", font, ar, ag, ab);
    TextCentered(cx, y, label, font, tr, tg, tb);
    Text(rightCx - wL / 2 + nudge + popR, y, ">", font, ar, ag, ab);
}

void DrawMenu() {
    void* big = GLUT_BITMAP_HELVETICA_18;
    void* small = GLUT_BITMAP_HELVETICA_12;
    BeginOverlay();
    Veil(0.55f);
    StrokeTextCentered(winW / 2.0f, winH * 0.70f, "STAUNTON", 0.55f, 0.98f, 0.95f, 0.85f, 2.5f);
    TextCentered(winW / 2.0f, winH * 0.70f - 30, "a game of chess", small, 0.78f, 0.80f, 0.74f);
    float topY = MenuTopY();
    for (int i = 0; i < MENU_ROWS; i++) {
        float y = topY - i * 34;
        string label = MenuRowLabel(i);
        if (MenuRowIsSetting(i)) {
            DrawSettingRow(winW / 2.0f, y, label, i == menuSel, i, big);
        } else if (i == menuSel) {
            RowBar(winW / 2.0f, y);
            TextCentered(winW / 2.0f, y, label, big, 1.0f, 0.98f, 0.92f);
        } else {
            TextCentered(winW / 2.0f, y, label, big, 0.72f, 0.74f, 0.70f);
        }
    }
    if (!menuStatus.empty())
        TextCentered(winW / 2.0f, topY - MENU_ROWS * 34 - 12, menuStatus, small, 0.95f, 0.55f, 0.45f);
    TextCentered(winW / 2.0f, 28, "Arrows + Enter, or the mouse  -  M: music on/off", small, 0.55f, 0.57f, 0.53f);
    TextCentered(winW / 2.0f, 10, "Staunton v1.18", small, 0.40f, 0.42f, 0.38f);
    EndOverlay();
}

void DrawControls() {
    void* small = GLUT_BITMAP_HELVETICA_12;
    struct Row { const char* key; const char* act; };
    const Row left[10] = {
        {"Click", "Select a piece / move it"}, {"Drag", "Orbit the camera"},
        {"Wheel", "Zoom"}, {"Left / Right", "Review the game"},
        {"U", "Undo (in review: back to live)"}, {"F", "Flip the board"},
        {"H", "Hint"}, {"Tab", "Info panel on / off"},
        {"V", "Cinematic camera on / off"}, {"Esc", "Pause / back"}
    };
    const Row right[12] = {
        {"A", "AI on / off"}, {"C", "AI plays the other colour"},
        {"1 / 2 / 3", "Difficulty"}, {"K", "Time control"}, {"T", "Theme"},
        {"D", "Offer a draw"}, {"X", "Resign (press twice)"},
        {"P / L", "Save / load PGN"}, {"M", "Music on / off"}, {"N / R", "New game / restart"},
        {"B", "Scene"}, {"F11", "Fullscreen"}
    };
    BeginOverlay();
    Veil(0.72f);
    StrokeTextCentered(winW / 2.0f, winH * 0.80f, "CONTROLS", 0.30f, 0.98f, 0.95f, 0.85f, 2.0f);
    float y0 = winH * 0.70f;
    for (int c = 0; c < 2; c++) {
        const Row* rows = (c == 0) ? left : right;
        int n = (c == 0) ? 10 : 12;
        float kx = winW / 2.0f + (c == 0 ? -320 : 15);
        for (int i = 0; i < n; i++) {
            float y = y0 - i * 27;
            Text(kx, y, rows[i].key, small, 0.88f, 0.72f, 0.42f);
            Text(kx + 105, y, rows[i].act, small, 0.92f, 0.92f, 0.88f);
        }
    }
    TextCentered(winW / 2.0f, winH * 0.10f, "Esc or click to go back", small, 0.60f, 0.62f, 0.58f);
    EndOverlay();
}

void DrawSettings() {
    void* big = GLUT_BITMAP_HELVETICA_18;
    void* small = GLUT_BITMAP_HELVETICA_12;
    BeginOverlay();
    Veil(0.62f);
    StrokeTextCentered(winW / 2.0f, winH * 0.76f, "SETTINGS", 0.34f, 0.98f, 0.95f, 0.85f, 2.0f);
    float topY = SettingsTopY();
    for (int i = 0; i < SETTINGS_ROWS; i++) {
        float y = topY - i * 34;
        string label = SettingsRowLabel(i);
        if (i < SETTINGS_ROWS - 1) {
            DrawSettingRow(winW / 2.0f, y, label, i == settingsSel, i, big);
        } else if (i == settingsSel) {
            RowBar(winW / 2.0f, y);
            TextCentered(winW / 2.0f, y, label, big, 1.0f, 0.98f, 0.92f);
        } else {
            TextCentered(winW / 2.0f, y, label, big, 0.72f, 0.74f, 0.70f);
        }
    }
    TextCentered(winW / 2.0f, 28, "Left / Right to change a setting - saved automatically", small, 0.55f, 0.57f, 0.53f);
    TextCentered(winW / 2.0f, 10, "Esc to go back", small, 0.40f, 0.42f, 0.38f);
    EndOverlay();
}

void DrawGraphics() {
    void* big = GLUT_BITMAP_HELVETICA_18;
    void* small = GLUT_BITMAP_HELVETICA_12;
    BeginOverlay();
    Veil(0.62f);
    StrokeTextCentered(winW / 2.0f, winH * 0.76f, "GRAPHICS", 0.34f, 0.98f, 0.95f, 0.85f, 2.0f);
    float topY = SettingsTopY();
    for (int i = 0; i < GRAPHICS_ROWS; i++) {
        float y = topY - i * 34;
        string label = GraphicsRowLabel(i);
        if (i < GRAPHICS_ROWS - 1) {
            DrawSettingRow(winW / 2.0f, y, label, i == graphicsSel, i, big);
        } else if (i == graphicsSel) {
            RowBar(winW / 2.0f, y);
            TextCentered(winW / 2.0f, y, label, big, 1.0f, 0.98f, 0.92f);
        } else {
            TextCentered(winW / 2.0f, y, label, big, 0.72f, 0.74f, 0.70f);
        }
    }
    TextCentered(winW / 2.0f, 28, "Left / Right to change a setting - saved automatically", small, 0.55f, 0.57f, 0.53f);
    TextCentered(winW / 2.0f, 10, "Esc to go back", small, 0.40f, 0.42f, 0.38f);
    EndOverlay();
}

void DrawPause() {
    void* big = GLUT_BITMAP_HELVETICA_18;
    BeginOverlay();
    Veil(0.45f);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0.08f, 0.10f, 0.08f, 0.88f);
    float x0 = winW / 2.0f - 210, x1 = winW / 2.0f + 210;
    float y0 = winH / 2.0f - 172, y1 = winH / 2.0f + 138;
    glBegin(GL_QUADS);
        glVertex2f(x0, y0); glVertex2f(x1, y0); glVertex2f(x1, y1); glVertex2f(x0, y1);
    glEnd();
    glDisable(GL_BLEND);
    StrokeTextCentered(winW / 2.0f, winH / 2.0f + 92, "PAUSED", 0.30f, 0.98f, 0.95f, 0.85f, 2.0f);
    float topY = PauseTopY();
    for (int i = 0; i < PAUSE_ROWS; i++) {
        float y = topY - i * 34;
        if (i == pauseSel) {
            RowBar(winW / 2.0f, y);
            TextCentered(winW / 2.0f, y, PauseRowLabel(i), big, 1.0f, 0.98f, 0.92f);
        } else {
            TextCentered(winW / 2.0f, y, PauseRowLabel(i), big, 0.72f, 0.74f, 0.70f);
        }
    }
    EndOverlay();
}

// ----------------------------- input -----------------------------
// the board square under a pixel, or -1 (shared by clicks and hover)
int SquareAtPixel(int x, int y) {
    double modelview[16], projection[16];
    int viewport[4];
    glGetDoublev(GL_MODELVIEW_MATRIX, modelview);
    glGetDoublev(GL_PROJECTION_MATRIX, projection);
    glGetIntegerv(GL_VIEWPORT, viewport);
    double winY = viewport[3] - y;
    double x0, y0, z0, x1, y1, z1;
    gluUnProject(x, winY, 0.0, modelview, projection, viewport, &x0, &y0, &z0);
    gluUnProject(x, winY, 1.0, modelview, projection, viewport, &x1, &y1, &z1);
    if (y1 == y0) return -1;
    double t = -y0 / (y1 - y0);
    double hx = x0 + t * (x1 - x0);
    double hz = z0 + t * (z1 - z0);
    int col = (int)floor(hx + 4.0);
    int row = (int)floor(hz + 4.0);
    if (row < 0 || row > 7 || col < 0 || col > 7) return -1;
    return row * 8 + col;
}

void PickSquare(int x, int y) {
    if (ui != UI_GAME || paused) return;
    if (reviewing) return;
    if (gameOver || promoPending || anim.active) return;
    if (aiEnabled && state.wt == aiPlaysWhite) return;
    int sq = SquareAtPixel(x, y);
    if (sq < 0) return;

    if (selectedFrom == -1) {
        if (state.b[sq] != 0 && (state.b[sq] > 0) == state.wt) {
            for (size_t i = 0; i < currentLegal.size(); i++)
                if (currentLegal[i].from == sq) { selectedFrom = sq; break; }
        }
    } else if (sq == selectedFrom) {
        selectedFrom = -1;
    } else {
        bool has = false, isPromo = false;
        Move found = Mk(0, 0);
        for (size_t i = 0; i < currentLegal.size(); i++) {
            if (currentLegal[i].from == selectedFrom && currentLegal[i].to == sq) {
                has = true; found = currentLegal[i];
                if (currentLegal[i].promo != 0) isPromo = true;
                break;
            }
        }
        if (has) {
            if (isPromo) { promoPending = true; promoFrom = selectedFrom; promoTo = sq; }
            else DoMove(found);
        } else if (state.b[sq] != 0 && (state.b[sq] > 0) == state.wt) {
            for (size_t i = 0; i < currentLegal.size(); i++)
                if (currentLegal[i].from == sq) { selectedFrom = sq; break; }
        }
    }
    glutPostRedisplay();
}

void OnMouse(int button, int state_, int x, int y) {
    KickTimer();
    if (button == 3 && state_ == GLUT_DOWN) {
        camDistT -= 1.0f * CamFactor(); if (camDistT < 6.0f) camDistT = 6.0f;
        glutPostRedisplay(); return;
    }
    if (button == 4 && state_ == GLUT_DOWN) {
        camDistT += 1.0f * CamFactor(); if (camDistT > 25.0f) camDistT = 25.0f;
        glutPostRedisplay(); return;
    }
    if (button != GLUT_LEFT_BUTTON) return;
    if (state_ == GLUT_DOWN) {
        leftDown = true; dragging = false;
        pressX = x; pressY = y; lastX = x; lastY = y;
    } else if (state_ == GLUT_UP) {
        if (leftDown && !dragging) {
            if (ui == UI_MENU) {
                int r;
                if (RowAt(x, y, MenuTopY(), MENU_ROWS, r)) {
                    menuSel = r;
                    if (MenuRowIsSetting(r)) {
                        float lc, rc;
                        SettingArrowCentres(winW / 2.0f, MenuRowLabel(r), GLUT_BITMAP_HELVETICA_18, lc, rc);
                        if (fabsf((float)x - lc) <= 26) MenuAdjust(-1);
                        else if (fabsf((float)x - rc) <= 26) MenuAdjust(1);
                    } else MenuActivate();
                }
                leftDown = false; dragging = false;
                return;
            }
            if (ui == UI_CONTROLS) {
                ui = (controlsReturn == 1) ? UI_GAME : UI_MENU;
                glutPostRedisplay();
                leftDown = false; dragging = false;
                return;
            }
            if (ui == UI_SETTINGS) {
                int r;
                if (RowAt(x, y, SettingsTopY(), SETTINGS_ROWS, r)) {
                    settingsSel = r;
                    if (r == SETTINGS_ROWS - 1) SettingsBack();
                    else {
                        float lc, rc;
                        SettingArrowCentres(winW / 2.0f, SettingsRowLabel(r), GLUT_BITMAP_HELVETICA_18, lc, rc);
                        if (fabsf((float)x - lc) <= 26) SettingsAdjust(-1);
                        else if (fabsf((float)x - rc) <= 26) SettingsAdjust(1);
                    }
                }
                leftDown = false; dragging = false;
                return;
            }
            if (ui == UI_GRAPHICS) {
                int r;
                if (RowAt(x, y, SettingsTopY(), GRAPHICS_ROWS, r)) {
                    graphicsSel = r;
                    if (r == GRAPHICS_ROWS - 1) GraphicsBack();
                    else {
                        float lc, rc;
                        SettingArrowCentres(winW / 2.0f, GraphicsRowLabel(r), GLUT_BITMAP_HELVETICA_18, lc, rc);
                        if (fabsf((float)x - lc) <= 26) GraphicsAdjust(-1);
                        else if (fabsf((float)x - rc) <= 26) GraphicsAdjust(1);
                    }
                }
                leftDown = false; dragging = false;
                return;
            }
            if (paused) {
                int r;
                if (RowAt(x, y, PauseTopY(), PAUSE_ROWS, r)) { pauseSel = r; PauseActivate(); }
                leftDown = false; dragging = false;
                return;
            }
            if (promoPending) {
                int codes[4] = {QUEEN, ROOK, BISHOP, KNIGHT};
                for (int i = 0; i < 4; i++) {
                    int bx = PromoX0() + i * 72;
                    if (x >= bx && x < bx + 64 && y >= 48 && y < 112) {
                        for (size_t j = 0; j < currentLegal.size(); j++) {
                            if (currentLegal[j].from == promoFrom && currentLegal[j].to == promoTo
                                && currentLegal[j].promo == codes[i]) {
                                DoMove(currentLegal[j]);
                                break;
                            }
                        }
                        break;
                    }
                }
            } else {
                PickSquare(x, y);
            }
        }
        leftDown = false; dragging = false;
    }
}

void OnPassiveMotion(int x, int y) {
    KickTimer();
    int r;
    if (ui == UI_MENU && RowAt(x, y, MenuTopY(), MENU_ROWS, r)) {
        if (r != menuSel) { menuSel = r; glutPostRedisplay(); }
    } else if (ui == UI_GAME && paused && RowAt(x, y, PauseTopY(), PAUSE_ROWS, r)) {
        if (r != pauseSel) { pauseSel = r; glutPostRedisplay(); }
    } else if (ui == UI_SETTINGS && RowAt(x, y, SettingsTopY(), SETTINGS_ROWS, r)) {
        if (r != settingsSel) { settingsSel = r; glutPostRedisplay(); }
    } else if (ui == UI_GRAPHICS && RowAt(x, y, SettingsTopY(), GRAPHICS_ROWS, r)) {
        if (r != graphicsSel) { graphicsSel = r; glutPostRedisplay(); }
    }
    if (ui == UI_GAME && !paused) {
        int sq = SquareAtPixel(x, y);
        if (sq != hoverSq) { hoverSq = sq; glutPostRedisplay(); }
    }
}

void OnMotion(int x, int y) {
    KickTimer();
    if (!leftDown) return;
    if (!dragging && (abs(x - pressX) > 5 || abs(y - pressY) > 5)) dragging = true;
    if (dragging) {
        camThetaT -= (x - lastX) * 0.4f * CamFactor();
        camPhiT -= (y - lastY) * 0.4f * CamFactor();
        if (camPhiT < 10.0f) camPhiT = 10.0f;
        float phiMax = settings.cine ? 40.0f : 85.0f; // cinematic stays low (v1.18)
        if (camPhiT > phiMax) camPhiT = phiMax;
        glutPostRedisplay();
    }
    lastX = x; lastY = y;
}

void OnKeyboard(unsigned char key, int, int) {
    KickTimer();
    if (ui == UI_CONTROLS) {
        ui = (controlsReturn == 1) ? UI_GAME : UI_MENU;
        glutPostRedisplay();
        return;
    }
    if (ui == UI_MENU) {
        if (key == 13 || key == ' ') MenuActivate();
        else if (tolower(key) == 'm') MusicToggle();
        return;
    }
    if (ui == UI_SETTINGS) {
        if (key == 27) SettingsBack();
        else if (key == 13 || key == ' ') SettingsActivate();
        return;
    }
    if (ui == UI_GRAPHICS) {
        if (key == 27) GraphicsBack();
        else if (key == 13 || key == ' ') GraphicsActivate();
        return;
    }
    if (key == 27) {
        if (!promoPending) { paused = !paused; pauseSel = 0; }
        glutPostRedisplay();
        return;
    }
    if (paused) {
        if (key == 13 || key == ' ') PauseActivate();
        return;
    }
    if (tolower(key) == 'm') { MusicToggle(); return; }
    if (key == '\t') { settings.panel = !settings.panel; SaveSettings(); glutPostRedisplay(); return; }
    if (tolower(key) == 'v') { settings.cine = !settings.cine; ApplyCinematic(); SaveSettings(); glutPostRedisplay(); return; }
    if (promoPending) {
        int promo = 0;
        char k = tolower(key);
        if (k == 'q') promo = QUEEN;
        else if (k == 'r') promo = ROOK;
        else if (k == 'b') promo = BISHOP;
        else if (k == 'n') promo = KNIGHT;
        if (promo != 0) {
            for (size_t i = 0; i < currentLegal.size(); i++) {
                if (currentLegal[i].from == promoFrom && currentLegal[i].to == promoTo
                    && currentLegal[i].promo == promo) {
                    DoMove(currentLegal[i]);
                    break;
                }
            }
        }
        return;
    }
    char k = tolower(key);
    if (k != 'x') resignArmed = false;
    if (reviewing) {
        if (k == 'u') Undo();
        else if (k == 't') { themeIndex = (themeIndex + 1) % 4; glutPostRedisplay(); }
    else if (k == 'b') { settings.scene = (settings.scene + 1) % SCENE_COUNT; SaveSettings(); glutPostRedisplay(); }
        else if (k == 'b') { settings.scene = (settings.scene + 1) % SCENE_COUNT; SaveSettings(); glutPostRedisplay(); }
        else if (k == 'f') { camThetaT += 180.0f; glutPostRedisplay(); }
        else if (k == 'n' && gameOver) Restart();
        return;
    }
    if (k == 'u') Undo();
    else if (k == 'x') Resign();
    else if (k == 'd') OfferDraw();
    else if (k == 'n') { if (gameOver) Restart(); }
    else if (k == 'r') Restart();
    else if (k == 'f') { camThetaT += 180.0f; glutPostRedisplay(); }
    else if (k == 'h') ShowHint();
    else if (k == 'a') {
        aiEnabled = !aiEnabled;
        if (aiEnabled && !gameOver && state.wt == aiPlaysWhite) { aiPending = true; aiWait = 0.0f; }
        glutPostRedisplay();
    }
    else if (k == 'c') {
        aiPlaysWhite = !aiPlaysWhite;
        if (aiEnabled && !gameOver && state.wt == aiPlaysWhite) { aiPending = true; aiWait = 0.0f; }
        glutPostRedisplay();
    }
    else if (k == 't') { themeIndex = (themeIndex + 1) % 4; glutPostRedisplay(); }
    else if (k == 'k') {
        tcIndex = (tcIndex + 1) % 6;
        if (!started || gameOver) {
            Restart();
            statusText = string("Time control: ") + TC_LIST[tcIndex].name;
        } else {
            statusText = string("Next game: ") + TC_LIST[tcIndex].name + " - finish this one or press R";
        }
        glutPostRedisplay();
    }
    else if (k == 'p') SavePGN();
    else if (k == 'l') LoadPGN();
    else if (key == '1') { aiLevel = 0; glutPostRedisplay(); }
    else if (key == '2') { aiLevel = 1; glutPostRedisplay(); }
    else if (key == '3') { aiLevel = 2; glutPostRedisplay(); }
}

void OnSpecial(int key, int, int) {
    KickTimer();
    if (key == GLUT_KEY_F11) { ToggleFullscreen(); return; }
    if (ui == UI_MENU) {
        if (key == GLUT_KEY_UP) menuSel = (menuSel + MENU_ROWS - 1) % MENU_ROWS;
        else if (key == GLUT_KEY_DOWN) menuSel = (menuSel + 1) % MENU_ROWS;
        else if (key == GLUT_KEY_LEFT) { if (MenuRowIsSetting(menuSel)) MenuAdjust(-1); }
        else if (key == GLUT_KEY_RIGHT) { if (MenuRowIsSetting(menuSel)) MenuAdjust(1); }
        glutPostRedisplay();
        return;
    }
    if (ui == UI_GAME && paused) {
        if (key == GLUT_KEY_UP) pauseSel = (pauseSel + PAUSE_ROWS - 1) % PAUSE_ROWS;
        else if (key == GLUT_KEY_DOWN) pauseSel = (pauseSel + 1) % PAUSE_ROWS;
        glutPostRedisplay();
        return;
    }
    if (ui == UI_SETTINGS) {
        if (key == GLUT_KEY_UP) settingsSel = (settingsSel + SETTINGS_ROWS - 1) % SETTINGS_ROWS;
        else if (key == GLUT_KEY_DOWN) settingsSel = (settingsSel + 1) % SETTINGS_ROWS;
        else if (key == GLUT_KEY_LEFT) SettingsAdjust(-1);
        else if (key == GLUT_KEY_RIGHT) SettingsAdjust(1);
        glutPostRedisplay();
        return;
    }
    if (ui == UI_GRAPHICS) {
        if (key == GLUT_KEY_UP) graphicsSel = (graphicsSel + GRAPHICS_ROWS - 1) % GRAPHICS_ROWS;
        else if (key == GLUT_KEY_DOWN) graphicsSel = (graphicsSel + 1) % GRAPHICS_ROWS;
        else if (key == GLUT_KEY_LEFT) GraphicsAdjust(-1);
        else if (key == GLUT_KEY_RIGHT) GraphicsAdjust(1);
        glutPostRedisplay();
        return;
    }
    if (ui != UI_GAME) return;
    if (key == GLUT_KEY_LEFT) ReviewStep(-1);
    else if (key == GLUT_KEY_RIGHT) ReviewStep(1);
}

void OnTimer(int);
void OnWindowStatus(int status) {
    if (status == GLUT_FULLY_RETAINED || status == GLUT_PARTIALLY_RETAINED) {
        KickTimer();
        glutPostRedisplay();
    }
}

void OnEntry(int state_) {
    KickTimer();
    if (state_ == GLUT_ENTERED) glutPostRedisplay();
}

// If the one-shot timer chain ever dies (it can when the window
// loses focus to another app), any sign of life - a repaint, the
// mouse moving over the window, a key, regaining focus - restarts
// it. A healthy chain ticks every 16 ms, so this only fires when
// the chain is truly dead.
void KickTimer() {
    int now = glutGet(GLUT_ELAPSED_TIME);
    if (lastTickMs != 0 && now - lastTickMs > 150) OnTimer(0);
}

void OnIdle() {
    // Watchdog: if the timer chain ever stalls (the Alt-Tab freeze),
    // restart it. A healthy chain ticks every ~16 ms and never trips this.
    int now = glutGet(GLUT_ELAPSED_TIME);
    if (lastTickMs != 0 && now - lastTickMs > 150) OnTimer(0);
}

void OnTimer(int) {
    int now = glutGet(GLUT_ELAPSED_TIME);
    float dt = (lastTickMs == 0) ? 0.016f : (now - lastTickMs) / 1000.0f;
    if (dt > 0.1f) dt = 0.1f;
    lastTickMs = now;

    {   // camera easing: glide to the target (v1.11.2)
        float k = 1.0f - expf(-dt * 16.0f);
        camTheta += (camThetaT - camTheta) * k;
        camPhi += (camPhiT - camPhi) * k;
        camDist += (camDistT - camDist) * k;
    }
    if (anim.active) {
        anim.t += dt / anim.dur;
        if (anim.t >= 1.0f) {
            anim.active = false;
            if (aiAfterAnim) { aiAfterAnim = false; aiPending = true; aiWait = 0.0f; }
        }
    }
    // With piece animation off, anim.active never runs - hand over
    // to the AI directly, or it would wait forever (v1.7.1 fix).
    if (!anim.active && aiAfterAnim) { aiAfterAnim = false; aiPending = true; aiWait = 0.0f; }
    if (ui == UI_MENU) camThetaT += dt * 5.0f;
    if (capFlight.active) {
        capFlight.t += dt / capFlight.dur;
        if (capFlight.t >= 1.0f) capFlight.active = false;
        glutPostRedisplay();
    }
    promoSpin += dt * 50.0f;
    if (promoSpin > 360.0f) promoSpin -= 360.0f;

    if (started && !gameOver && !promoPending && !reviewing && clocksOn && ui == UI_GAME && !paused) {
        if (state.wt) state.wc -= dt; else state.bc -= dt;
        if (state.wc <= 0.0f) { gameOver = true; statusText = "Time - Black wins on time"; Snd(2); }
        if (state.bc <= 0.0f) { gameOver = true; statusText = "Time - White wins on time"; Snd(2); }
    }
    if (aiPending && !reviewing && ui == UI_GAME && !paused) {
        aiWait += dt;
        if (aiWait >= 0.5f) {
            aiPending = false;
            int t0 = glutGet(GLUT_ELAPSED_TIME);
            AIMove();
            aiThinkMs = glutGet(GLUT_ELAPSED_TIME) - t0;
        }
    }
    glutPostRedisplay();
    glutTimerFunc(16, OnTimer, 0);
}

void OnReshape(int w, int h) {
    winW = w; winH = h;
    glViewport(0, 0, w, h);
}

// -------------------- performance measurement (v1.11.1) --------------------
void PerfFrameTick() {
    int nowMs = glutGet(GLUT_ELAPSED_TIME);
    if (perfLastFrameMs != 0 && perfWindowStart != 0) {
        int gap = nowMs - perfLastFrameMs;
        if (gap > perfWorstMs) perfWorstMs = gap;
    }
    perfLastFrameMs = nowMs;
    if (perfWindowStart == 0) { perfWindowStart = nowMs; perfFrames = 0; return; }
    perfFrames++;
    if (nowMs - perfWindowStart >= 500) {
        perfFps = perfFrames * 1000.0f / (nowMs - perfWindowStart);
        perfWorstShown = perfWorstMs;
        perfFrames = 0;
        perfWindowStart = nowMs;
        perfWorstMs = 0;
    }
}

void DisplayAll() {
    PerfFrameTick();
    OnDisplay();
    if (ui == UI_MENU) DrawMenu();
    else if (ui == UI_CONTROLS) DrawControls();
    else if (ui == UI_SETTINGS) DrawSettings();
    else if (ui == UI_GRAPHICS) DrawGraphics();
    else {
        DrawHUD();
        DrawPromoPicker();
        if (paused) DrawPause();
    }
    glutSwapBuffers();
}

#ifdef _WIN32
// Windows SetTimer heartbeat (v1.7.2): the OS delivers this through
// the message queue GLUT pumps, independent of GLUT's own fragile
// timer delivery - if the game loop's heartbeat ever stalls (the
// Alt-Tab freeze), this restarts it within a tenth of a second.
static void CALLBACK HeartbeatProc(HWND, UINT, UINT_PTR, DWORD) { KickTimer(); }
#endif

void InitGraphics(int argc, char** argv) {
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB | GLUT_DEPTH | GLUT_STENCIL | GLUT_MULTISAMPLE);
    glutInitWindowSize(700, 700);
    glutInitWindowPosition(100, 100);
    glutCreateWindow("Chess - Staunton v1.18");
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glEnable(GL_COLOR_MATERIAL);
    glEnable(GL_NORMALIZE);

    gQuad = gluNewQuadric();
    gluQuadricNormals(gQuad, GLU_SMOOTH);
    LoadModels();
    MakeWoodTexture(woodLightTex, 0.98f, 0.93f, 0.82f, 0.90f, 0.80f, 0.62f);
    MakeWoodTexture(woodDarkTex, 0.30f, 0.20f, 0.12f, 0.11f, 0.07f, 0.04f);
    {
        const char* pn[7] = {"", "pawn", "knight", "bishop", "rook", "queen", "king"};
        for (int t = 1; t <= 6; t++) {
            char pathBuf[64];
            snprintf(pathBuf, sizeof(pathBuf), "textures/light_%s.bmp", pn[t]);
            pieceTexLight[t] = LoadBmpTexture(pathBuf);
            snprintf(pathBuf, sizeof(pathBuf), "textures/dark_%s.bmp", pn[t]);
            pieceTexDark[t] = LoadBmpTexture(pathBuf);
        }
    }
    boardTex = LoadBmpTexture("textures/planks.bmp");
    LoadRoomModels();
    InitRichRenderer();
    MakeWoodTexture(grainTex, 0.96f, 0.96f, 0.96f, 0.83f, 0.83f, 0.83f);
    MakeGrassTexture();

    float ambient[4] = {0.25f, 0.25f, 0.25f, 1.0f};
    glLightfv(GL_LIGHT0, GL_AMBIENT, ambient);
    float specular[4] = {0.4f, 0.4f, 0.4f, 1.0f};
    glMaterialfv(GL_FRONT, GL_SPECULAR, specular);
    glMaterialf(GL_FRONT, GL_SHININESS, 25.0f);

    LoadSettings();
    if (settings.fullscreen) { fullscreenOn = true; glutFullScreen(); }
    Restart();
    MusicStart();
#ifdef TESTPROMO
    for (int i = 0; i < 64; i++) state.b[i] = 0;
    state.b[60] = KING; state.b[4] = -KING;
    state.b[8] = PAWN;
    state.b[27] = -QUEEN; state.b[28] = -PAWN; state.b[35] = PAWN; state.b[36] = KNIGHT;
    state.b[20] = -ROOK; state.b[50] = BISHOP; state.b[45] = -BISHOP; state.b[52] = -KNIGHT;
    state.wt = true; state.castling = 0; state.ep = -1;
    EvaluateEnd();
    promoPending = true; promoFrom = 8; promoTo = 0;
#endif
#ifdef TESTV14
    ui = UI_GAME;
    {
        const char* mv[7] = {"e2e4","e7e5","f1c4","b8c6","d1h5","g8f6","h5f7"};
        for (int i = 0; i < 7; i++) {
            string c = mv[i];
            int from = (7 - (c[1] - '1')) * 8 + (c[0] - 'a');
            int to = (7 - (c[3] - '1')) * 8 + (c[2] - 'a');
            vector<Move> lg = LegalMoves(state, state.wt);
            for (size_t j = 0; j < lg.size(); j++)
                if (lg[j].from == from && lg[j].to == to) { DoMove(lg[j], true); break; }
        }
        SavePGN();
        themeIndex = 2;
        tcIndex = 3; activeTc = 3;
        EnterReview();
        ReviewStep(-1);
        ReviewStep(-1);
    }
#endif
#ifdef TESTV15
    ui = UI_GAME;
    {
        const char* mv[7] = {"e2e4","e7e5","f1c4","b8c6","d1h5","g8f6","h5f7"};
        for (int i = 0; i < 7; i++) {
            string c = mv[i];
            int from = (7 - (c[1] - '1')) * 8 + (c[0] - 'a');
            int to = (7 - (c[3] - '1')) * 8 + (c[2] - 'a');
            vector<Move> lg = LegalMoves(state, state.wt);
            for (size_t j = 0; j < lg.size(); j++)
                if (lg[j].from == from && lg[j].to == to) { DoMove(lg[j], true); break; }
        }
    }
#endif
#ifdef TESTV16
    ui = UI_CONTROLS;
    controlsReturn = 0;
#endif
#ifdef TESTV17
    ui = UI_SETTINGS;
    settingsReturn = 0;
#endif
#ifdef TESTV18
    settings.scene = TESTV18;
    ui = UI_GAME;
#endif
#ifdef TESTV19
    settings.shadows = 2;
    ui = UI_GAME;
#endif
#ifdef TESTV19L
    settings.shadows = 1;
    ui = UI_GAME;
#endif
#ifdef TESTV111
    settings.quality = TESTV111;
    settings.shadows = 2;
    ui = UI_GAME;
#endif
#ifdef TESTV117
    settings.scene = TESTV117;
    ui = UI_GAME;
    {
        const char* mv[6] = {"e2e4","e7e5","g1f3","b8c6","f1b5","a7a6"};
        for (int i = 0; i < 6; i++) {
            string c = mv[i];
            int from = (7 - (c[1] - '1')) * 8 + (c[0] - 'a');
            int to = (7 - (c[3] - '1')) * 8 + (c[2] - 'a');
            vector<Move> lg = LegalMoves(state, state.wt);
            for (size_t j = 0; j < lg.size(); j++)
                if (lg[j].from == from && lg[j].to == to) { DoMove(lg[j], true); break; }
        }
        selectedFrom = 51; // the d2 pawn, held selected: glow + move discs
        currentLegal = LegalMoves(state, state.wt);
        camPhi = 52.0f; camDist = 11.5f;
    }
#endif
#ifdef TESTV118
    settings.scene = TESTV118;
    ui = UI_GAME;
    {
        const char* mv[6] = {"e2e4","e7e5","g1f3","b8c6","f1b5","a7a6"};
        for (int i = 0; i < 6; i++) {
            string c = mv[i];
            int from = (7 - (c[1] - '1')) * 8 + (c[0] - 'a');
            int to = (7 - (c[3] - '1')) * 8 + (c[2] - 'a');
            vector<Move> lg = LegalMoves(state, state.wt);
            for (size_t j = 0; j < lg.size(); j++)
                if (lg[j].from == from && lg[j].to == to) { DoMove(lg[j], true); break; }
        }
        selectedFrom = 51;
        currentLegal = LegalMoves(state, state.wt);
        // no camera lines: the framing under test is the game's own
    }
#endif
    {
        const char* soloEnv = getenv("STAUNTON_SOLO");
        if (soloEnv) {
            soloIdx = atoi(soloEnv);
            settings.scene = 1; settings.rich = true; ui = UI_GAME;
            camTheta = 38.0f; camPhi = 46.0f; camDist = 11.5f;
            if (soloIdx >= 6) { camDist = 14.5f; camPhi = 48.0f; }
            if (soloIdx == 4 || soloIdx == 5) { camDist = 6.0f; camPhi = 58.0f; }
        }
    }
#ifdef TESTRICH
    settings.scene = 1; // The Study under the Rich renderer
    settings.rich = true;
    ui = UI_GAME;
    camTheta = -64.0f; camPhi = 35.0f; camDist = 15.0f; // just past the near armchair, looking in
#endif
#ifdef TESTV119
    settings.scene = 1; // The Study, rebuilt
    ui = UI_GAME;
    {
        const char* mv[6] = {"e2e4","e7e5","g1f3","b8c6","f1b5","a7a6"};
        for (int i = 0; i < 6; i++) {
            string c = mv[i];
            int from = (7 - (c[1] - '1')) * 8 + (c[0] - 'a');
            int to = (7 - (c[3] - '1')) * 8 + (c[2] - 'a');
            vector<Move> lg = LegalMoves(state, state.wt);
            for (size_t j = 0; j < lg.size(); j++)
                if (lg[j].from == from && lg[j].to == to) { DoMove(lg[j], true); break; }
        }
        selectedFrom = 51;
        currentLegal = LegalMoves(state, state.wt);
        camPhi = 46.0f; camDist = 15.5f; // wide enough to judge the room
    }
#endif
    if (settings.cine) { camPhi = 24.0f; camDist = 10.2f; } // cinematic start framing (v1.18)
    camThetaT = camTheta; camPhiT = camPhi; camDistT = camDist; // test hooks set the camera directly
    glutDisplayFunc(DisplayAll);
    glutMouseFunc(OnMouse);
    glutMotionFunc(OnMotion);
    glutPassiveMotionFunc(OnPassiveMotion);
    glutKeyboardFunc(OnKeyboard);
    glutSpecialFunc(OnSpecial);
    glutWindowStatusFunc(OnWindowStatus);
    glutEntryFunc(OnEntry);
    glutIdleFunc(OnIdle);
    glutReshapeFunc(OnReshape);
    glutTimerFunc(16, OnTimer, 0);
#ifdef _WIN32
    SetTimer(nullptr, 1, 100, (TIMERPROC)HeartbeatProc);
#endif
    glutMainLoop();
}

int main(int argc, char** argv) {
    srand((unsigned)time(0));
    InitGraphics(argc, argv);
    return 0;
}
