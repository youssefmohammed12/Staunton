# Staunton — 3D Chess

A complete 3D chess game built from scratch in **C++17 and OpenGL** — no
game engine, no chess library. Full rules, a built-in engine opponent,
two-player local play, host-and-join online play, an English/Arabic
interface, and real Staunton piece models in four lit scenes. Every
system, from move legality to shadow mapping, was written by hand and
verified with a tiered automated test harness (2,800+ checks across the
engine, UI, settings, audio, pawn and online suites).

![Staunton — The Study, Rich renderer, Very High graphics](screenshots/study-rich.png)

*The Study — Rich renderer at the Very High preset (1920×1080). All
screenshots in this README are from the current v3.1 build at the
highest graphics settings.*

## Highlights

- **Full chess engine** — legal move generation for every piece,
  castling, en passant, promotion, check/checkmate/stalemate, draw
  rules, game clocks, move review, PGN save/load, and a built-in AI
  opponent with three difficulty levels.
- **Real-time 3D rendering** — two renderers (Classic fixed-function
  and Rich GLSL with GGX-prefiltered environment lighting and cascaded
  soft shadow maps), PBR piece materials, MSAA/FXAA, and graphics
  presets from Low to Very High.
- **Living scenes** — Classic, a lamplit Study, a Garden and Midnight,
  with animated light (a swaying lamp, an arcing sun, a circling moon,
  flickering braziers, drifting dust) and shadows that follow it.
- **Online play** — host-and-join between two players, no server or
  accounts; authenticated join codes, reconnect/resync, and clocks
  that can pause while either player is in a menu.
- **The Guider** — a pawn character who teaches the interface through
  staged, interruptible dialogue that reacts to what the player
  actually does, including out-of-order actions.
- **Arabic localization** — full right-to-left UI with shaped Arabic
  text rendering, switchable with English at any time.
- **Engineering discipline** — content-addressed incremental builds,
  pixel-truth visual validation (rendered silhouettes checked against
  the framebuffer itself), measured legibility gates for piece
  contrast, and structured code review of every change before release.

![Staunton — The Garden, Rich renderer, Very High graphics](screenshots/garden-rich.png)

*The Garden.*

![Staunton — Midnight, Rich renderer, Very High graphics](screenshots/midnight-rich.png)

*Midnight.*

![Staunton — Classic scene, Rich renderer, Very High graphics](screenshots/classic-rich.png)

*Classic.*

## Technology

| Area | Implementation |
|---|---|
| Language | C++17 (MinGW-w64 / GCC) |
| Graphics | OpenGL via FreeGLUT, custom shaders, shadow mapping, PBR materials |
| Engine | Hand-written move generation, evaluation, and AI search |
| Testing | Custom harness: engine suites, geometry/pixel validation, capture-based visual gates |
| Platforms | Windows (primary), Linux (development/testing) |

## About

Staunton is a personal project by **Youssef Mohamed Hassan El-Soufy**,
an IT student and software developer from Fayoum, Egypt. It began as a
way to learn real-time graphics deeply — by building the whole stack,
measuring everything, and refusing to ship what the measurements
didn't support.

- Portfolio: https://youssefmohammed12.github.io/my-portfolio-website/
- GitHub: https://github.com/youssefmohammed12
- LinkedIn: https://www.linkedin.com/in/youssef1g-mohamed

Personal project by Youssef Mohammed. The game's own code (the
owner-authored C/C++ sources and test suites) is licensed under the
MIT License — see [LICENSE](LICENSE) for the exact scope, which
excludes third-party and vendored components, fonts, assets and
documentation. Third-party material keeps its own terms — see
[ASSETS.md](ASSETS.md) and
[THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt).

Current version: `v3.1` (Dec 2026). The repository has been public
since 16 Dec 2026. The 69 tracked pre-release audit findings closed
at v3.0; since then the waiting-for-start heartbeat, the 17-18 Dec
fix round (`92424370`), the join diagnostics (`a0e94db4`), the
completeness audit-fix (`ffb74790`) and the clock/settings-merge
round (`9d731d9e`) have landed. Windows acceptance of the current tree and release packaging remain open — see ROADMAP.md for the open gates. See [DEVLOG.md](DEVLOG.md) for the
batch history.

## Features

- **Full rules engine** — castling, en passant, promotion, checkmate and
  stalemate, fifty-move rule, threefold repetition, insufficient material.
  Move generation is verified with perft tests (20 / 400 / 8902).
- **Engine opponent** — alpha-beta search with quiescence and move
  ordering, piece-square-table evaluation, an opening book, three
  difficulty levels (Easy / Medium / Hard), a hint key and a live
  evaluation readout. The AI thinks on a worker thread.
- **Real 3D Staunton pieces** — three model tiers (High and Medium from
  the Polyy.AI set, Low from the Grab3D set) loaded from `models-hi/`,
  `models-lo/` and `models/`; if a model file is missing, the game falls
  back to built-in lathe-turned pieces.
- **Feel** — pieces glide (knights hop), a clickable spinning 3D promotion
  picker, captured pieces arc through the air to mini 3D trays at the
  sides, orbit camera with zoom, legal moves shown as pools of warm light
  on the squares, last-move and check glows, and selection/highlight
  markers that sit in the world with correct depth.
- **Two renderers** — Classic (fixed-function) and Rich (GLSL pipeline
  with GGX-prefiltered environment lighting and cascaded soft shadow
  maps). Four scenes (Classic, The Study, The Garden, Midnight) set the
  room, light and mood; the light moves (the Garden's sun arcs, Midnight's
  moon circles, the Study's lamp sways) and projected shadows follow it.
- **Graphics options** — presets Low / Medium / High / Very High, a
  hardware-guessed Recommended state, and individual options (renderer,
  scene detail, shadows, shadow-map size, MSAA/FXAA, anisotropy and more),
  each with a plain description and visual-impact / performance-cost
  meters. The interface scales with both window width and height.
- **Match furniture** — chess clocks (10+0, 5+0, 3+2, 5+3, 15+10, or no
  clock), move list in algebraic notation, material count, undo, restart,
  board flip, resign (two presses), draw offers, and a game-over panel.
- **PGN** — save and load `game.pgn` (in the working directory), including
  FEN-tagged starting positions; step through a game move by move in
  review mode. Saving preserves the previous file as `game.pgn.bak`.
- **Online play** — host-and-join between two players, no server,
  accounts or matchmaking. The host shares a join code
  (`public-IP:port#secret`); the connection is authenticated with a fresh
  per-session secret (HMAC/HKDF) but not encrypted, so share the code only
  with your opponent. The host is authoritative for legality and clocks;
  a dropped connection can reconnect and resynchronise, and clocks pause
  while a peer is gone. UPnP port mapping is attempted automatically,
  with manual forwarding as the fallback (default port 51820, editable).
  Online time controls: no clock, 10+0, 15+10, 30+0. The host
  also chooses **Pause clocks in menus** (on by default): on,
  both clocks freeze while either player is in Pause,
  Settings, Graphics or Controls - menu state is reported to
  the other side, so the host's clock stops for the joiner's
  menus and vice versa, and no flag can fall while frozen;
  off, they keep running through menus on both sides. The
  joiner sees the rule on the online page once the game
  starts. (Against an older build, which does not report
  menu state, only your own menus freeze your side.) If automatic
  port mapping cannot produce an honest public code, hosting stops
  at a gate that explains why in plain words and offers manual
  forwarding or same-network play instead - a LAN code is never
  dressed as an internet code. A failed join names the stage that
  failed (bad code, connection refused/timed out, handshake,
  version, slot busy), and the host sees a line for each join
  attempt. While a joiner waits for the host to start, a heartbeat
  guards the wait, so a vanished host is reported rather than
  waited on forever. Online play is implemented and exercised on
  one machine; two-machine play over the real internet is still in
  the owner's verification queue, so treat it as new.
- **English and Arabic** — the whole interface, including the Guider's
  dialogue, scene and board-theme names, and failure messages such as
  a clipboard copy/paste that did not work, switches between English
  and Arabic with proper right-to-left layout (SheenBidi shaping,
  Cairo fonts). Letter shortcuts follow physical key position, so
  they work on an Arabic keyboard layout too. A game in progress can
  be left for the main menu or Settings and resumed with the
  **Continue** row, exactly as it was left.
- **The Guider** — a pawn who comments on the game and offers guided
  tours of the game, the Settings page and the Graphics page. He can be
  turned off completely; his progress is remembered.
- **Sound** — five quiet looping music tracks with a switcher (M toggles
  music) and real sound effects from `sounds/` (Windows beeps if the
  files are missing).
- **Settings** — music/effects volume, shadows, animation, camera speed,
  language, Guider options and the full Graphics page, saved to
  `settings.txt` in the working directory and reloaded at startup.
  Two copies of the game sharing one `settings.txt` merge on
  save instead of overwriting each other: a setting only one
  copy changed survives either copy's save (pawn progress
  included); if both changed the same setting, the copy that
  saves last wins that one.

## Controls

This table follows the in-game Controls page (menu → Controls); the
detail in brackets is behaviour verified against the handlers.

| Input | Action |
|---|---|
| Click | Select a piece / move it |
| Drag | Orbit the camera |
| Mouse wheel | Zoom |
| Left / Right arrows | Review the game (step through the moves) |
| U | Undo (in review: back to live) |
| F | Flip the board |
| H | Hint |
| Tab | Info panel on / off (eval, material, moves) |
| V | Cinematic camera on / off (also a row in the Graphics tab) |
| Esc | Pause / back |
| A | AI on / off |
| C | AI plays the other colour |
| 1 / 2 / 3 | Difficulty: Easy / Medium / Hard |
| K | Time control (applies at once before a game, or to the next game) |
| T | Theme: Classic / Walnut / Tournament / Slate |
| D | Offer a draw (vs the AI it decides by the evaluation; in two-player the opponent presses D to accept) |
| X | Resign — press twice to confirm |
| P / L | Save / load PGN (`game.pgn`) |
| M | Music on / off |
| N / R | New game / restart (N after the game has ended) |
| B | Scene (cycles Classic / The Study / The Garden / Midnight) |
| F11 | Fullscreen on / off (also a row in the Graphics tab) |

The Controls page itself closes with Esc, Enter, Space, or a click.

## Build (Windows, Code::Blocks)

The included project `Staunton.cbp` is the reference build; the manual
route below reproduces it exactly.

1. Install freeglut once: copy the **x64** files from the freeglut package
   into Code::Blocks' MinGW — `include\GL` into `MinGW\include\GL`,
   `lib\x64\freeglut.lib` into `MinGW\lib`, `bin\x64\freeglut.dll` into
   `MinGW\bin`.
2. **Primary route:** open `Staunton.cbp` and Build & run (F9).
3. **Manual route** (to build without the included project): create an
   **Empty project** — not the GLUT wizard — and add these units:
   `main.cpp`, `audio.cpp`, `engine.cpp`, `render.cpp`, `rich.cpp`,
   `scenes.cpp`, `ui.cpp`, `ui_text.cpp`, `pawn.cpp`,
   `online_crypto_cng.cpp`, `online_proto.cpp`, `online_net.cpp`,
   `online_engine.cpp`, `online_game.cpp`, and the C unit
   `sheenbidi/Source/SheenBidi.c`. The headers `Staunton.h`,
   `online_crypto.h`, `online_proto.h`, `online_net.h`,
   `online_engine.h`, `online_game.h`, `arabic_pipeline.h` and
   `stb_truetype.h` sit in the project root and are picked up from there.
   Do **not** add `online_crypto.cpp`: it is the reference crypto backend
   for the cross-platform test harness, and exactly one backend links
   into any binary (Windows ships the CNG backend,
   `online_crypto_cng.cpp`).
4. Compiler options (project level): `-Wall -std=c++17 -pthread
   -DSB_CONFIG_UNITY`, with include directories `sheenbidi/Headers` and
   `sheenbidi/Source`. Debug adds `-g -O2`; Release adds `-O2` and the
   linker option `-s`.
5. Linker settings: add `-pthread`, then these libraries in this order:
   `freeglut`, `opengl32`, `glu32`, `bcrypt`, `ws2_32`. (`bcrypt` is the
   Windows CNG crypto backend; `ws2_32` is Winsock for online play.)
6. Build & run (F9).

### Where the game looks for its files

The game resolves every asset, `settings.txt` and `game.pgn` **relative
to its working directory** — it does not look beside the executable. So:

- Running from Code::Blocks (working directory = project root) works as
  cloned: `models/`, `models-hi/`, `models-lo/`, `models-room/`,
  `textures/`, `sounds/` and `fonts/` are already there.
- For a standalone `.exe`, copy those folders next to the executable,
  together with all four runtime DLLs a MinGW build needs -
  `freeglut.dll`, `libstdc++-6.dll`, `libgcc_s_seh-1.dll` and
  `libwinpthread-1.dll` - and launch the executable with its
  working directory set to that same folder. For a shortcut, set its
  **Start in** field to that folder. `settings.txt` and `game.pgn` will
  be written there. (On a machine with Code::Blocks' MinGW installed
  the three GCC runtime DLLs may already be on the path; a clean PC
  needs all four beside the exe.)
- Without `fonts/` the game still runs on its built-in GLUT text
  fallback (Arabic then degrades, since it needs the Cairo faces).

### Repository completeness

The repository carries the game's complete asset set: every model
folder (`models/`, `models-hi/`, `models-lo/` and `models-room/` —
including the 14 Study room models and their materials) and every
texture (including the 59 Study room textures, `textures/room_*.bmp`)
is present, so a fresh clone builds and renders the Study room fully
textured. The only runtime pieces not in the repository are the
four DLLs named above (freeglut plus the three MinGW runtimes) -
separately installed or bundled runtime dependencies, not part of
the game's asset inventory. See
[ASSETS.md](ASSETS.md) for the full inventory.

## Developer notes

- `STAUNTON_GGXGEN=<path>` regenerates the Rich renderer's prefiltered
  environment asset to the named path (for example
  `STAUNTON_GGXGEN=textures/env_prefiltered.bmp`). The value is the
  output path; there is no enable-flag form and no implicit overwrite of
  the shipped asset.
- `STAUNTON_DUMP=<file.ppm>` writes a frame capture (the path must end
  in `.ppm`); `STAUNTON_AB_DUMP=<directory>` writes an A/B capture pair.
  Diagnostic writes are checked and published atomically; a failure is
  reported instead of claimed as success.
- The test suites live in `tests/` and run headlessly; they are not part
  of the game build. Current counts: pawn 1932, ui 576, settings 50,
  engine 230, audio 13, online 745 checks, 0 failed. (The in-game
  Tests screen is dormant: its menu entries were removed and the
  screen code remains compiled but unreachable - the headless suites
  are the test surface.)
- Settings-file-only keys (no menu row; edit `settings.txt` by hand):
  `studyshadows` (1 = the Study's furniture shadows come from the
  shadow map in Rich, 0 = stencil pass), `snapmode` (-1 = config
  policy, 0 = unsnapped, 1 = snapped, 2 = snapped with sub-texel
  correction), `perftiming` (1 = per-pass GPU profiler for that one
  launch; consumed back to 0 on disk), and the benchmark trio
  `bench` / `benchmatrix` / `benchlabel` (`bench=1` is a one-shot:
  the next launch runs the deterministic benchmark, writes
  `benchlog.csv`, and clears the flag; `benchmatrix=1` alongside it
  cycles the audit configurations; `benchlabel` names the build in
  the CSV).
- Diagnostic environment variables (all inert when unset; none is
  needed to play): `STAUNTON_AB_DUMP`, `STAUNTON_ANISO_AUDIT`,
  `STAUNTON_ANISO_FORCE_MAX4`, `STAUNTON_ANISO_FORCE_OFF`,
  `STAUNTON_BENCH_FAST`, `STAUNTON_BLOOM` (bloom amount override),
  `STAUNTON_CLASSIC` (with `STAUNTON_SOLO`), `STAUNTON_DIST`,
  `STAUNTON_DUMP`, `STAUNTON_FORCE_FALLBACK` (procedural pieces),
  `STAUNTON_FPS_WINDOW`, `STAUNTON_FURN_DEBUG`, `STAUNTON_FXAA`
  (`=0` overrides the FXAA Graphics row for the session),
  `STAUNTON_GEOM_ONLY`, `STAUNTON_GGXGEN`, `STAUNTON_MAPSIZE`
  (`=4096` raises shadow maps for the session only),
  `STAUNTON_MAPSIZE_TEST`, `STAUNTON_MIPS_OFF`, `STAUNTON_MIP_TEST`,
  `STAUNTON_NO_MARKERS`, `STAUNTON_PHI`, `STAUNTON_ROUGH_FLAT`,
  `STAUNTON_ROUGH_TEST`, `STAUNTON_SOLO` (single-piece diagnostic
  scene), `STAUNTON_THETA`, `STAUNTON_UI_TEXT_FORCE_BITMAP`,
  `STAUNTON_UI_TEXT_PROBE`, `STAUNTON_UV_CHECK`. They exist for the
  verification gates; a stray one (notably `STAUNTON_FXAA=0`) can
  make a Graphics row look broken, so unset them for normal play.

## Credits

Full provenance, licences and the asset inventory live in
[ASSETS.md](ASSETS.md). In short:

- Piece models, High/Medium: "3D Chess Pieces Pack" by Polyy.AI —
  declared CC0 1.0 in `PolyyAI-LICENSE.txt` in this repository; that
  file additionally asks that the pack not be resold unmodified, and
  both statements are recorded as written in ASSETS.md.
- Piece models, Low: "Chess Pieces" by Grab3D, CC0 1.0. (This set's king
  carries a ball finial instead of a cross, as modelled by its author.)
- Room and garden models: Kenney Furniture and Nature kits (CC0) and
  Poly Haven models with their PBR texture sets (CC0); board frame
  texture: Poly Haven "Dark Wooden Planks" (CC0); environment lighting
  derived from Poly Haven's `cayley_interior` HDRI (CC0).
- Music: five tracks documented in `sounds/CREDITS.txt` (tracks 2–5 are
  CC0 recordings; track 1 and the sound effects are project-generated —
  synthesised programmatically for Staunton, with no third-party samples,
  loops, recordings or sound libraries used).
- Fonts: Manrope and Cairo, SIL Open Font License 1.1 (licence files in
  `fonts/`).
- Vendored code: SheenBidi (Apache-2.0, `sheenbidi/LICENSE`) for Arabic
  text shaping, and stb_truetype (MIT/Unlicense dual licence, in-file)
  for font rasterisation. freeglut is a runtime dependency and is not
  shipped in this repository. Licence texts and notices for all of
  these are collected in `THIRD-PARTY-NOTICES.txt`.

Development history lives in [DEVLOG.md](DEVLOG.md); the plan forward is
in [ROADMAP.md](ROADMAP.md).
