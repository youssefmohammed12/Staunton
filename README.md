# Staunton

A complete 3D chess game in C++ with OpenGL/GLUT — full rules, a built-in
engine opponent, two-player local play, host-and-join online play, an
English/Arabic interface, and real Staunton piece models in four lit scenes.

Personal project by Youssef Mohamed. The game's own code (the
owner-authored C/C++ sources and test suites) is licensed under the
MIT License — see [LICENSE](LICENSE) for the exact scope, which
excludes third-party and vendored components, fonts, assets and
documentation. Third-party material keeps its own terms — see
[ASSETS.md](ASSETS.md) and
[THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt).

Current version string: `v1.99.1` (a pre-release audit has since landed in
batches; the version bump is the owner's release act and has not happened).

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
  Online time controls: no clock, 10+0, 15+10, 30+0. Online play is
  implemented and exercised on one machine; two-machine play over the
  real internet is still in the owner's verification queue, so treat it
  as new.
- **English and Arabic** — the whole interface, including the Guider's
  dialogue, switches between English and Arabic with proper right-to-left
  layout (SheenBidi shaping, Cairo fonts).
- **The Guider** — a pawn who comments on the game and offers guided
  tours of the game, the Settings page and the Graphics page. He can be
  turned off completely; his progress is remembered.
- **Sound** — five quiet looping music tracks with a switcher (M toggles
  music) and real sound effects from `sounds/` (Windows beeps if the
  files are missing).
- **Settings** — music/effects volume, shadows, animation, camera speed,
  language, Guider options and the full Graphics page, saved to
  `settings.txt` in the working directory and reloaded at startup.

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
  together with `freeglut.dll`, and launch the executable with its
  working directory set to that same folder. For a shortcut, set its
  **Start in** field to that folder. `settings.txt` and `game.pgn` will
  be written there.
- Without `fonts/` the game still runs on its built-in GLUT text
  fallback (Arabic then degrades, since it needs the Cairo faces).

### Repository completeness (read before cloning)

The asset folders in this repository are not yet the whole shipped set:
59 Study room textures (`textures/room_*.bmp`, 103.03 MB / 98.25 MiB)
currently exist only in the owner's staging tree and are not in the
repository. A fresh clone builds and plays, but the Study's room models
will lack their surface textures until the owner decides how the full
asset set is published (a release-step decision, still open). Everything
else in the game's asset inventory is present in the repository; the
freeglut runtime DLL is not part of that inventory — it is a separately
installed or bundled runtime dependency (see the standalone layout
above). See [ASSETS.md](ASSETS.md) for the full inventory.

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
  of the game build.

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
