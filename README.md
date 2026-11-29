# Staunton

A complete 3D chess game in C++ (eight C++ source files around a shared header) — full rules, a built-in
engine opponent, and real Staunton piece models rendered with OpenGL/GLUT.

Personal project by Youssef Mohamed. Private for now.

## Features

- **Full rules engine** — castling, en passant, promotion, checkmate and
  stalemate, fifty-move rule, threefold repetition, insufficient material.
  Move generation verified with perft tests (20 / 400 / 8902).
- **Real 3D Staunton pieces** — loaded from the `models/` folder; if the
  folder is missing, the game falls back to built-in lathe-turned pieces.
- **Feel** — pieces glide (knights hop), a clickable spinning 3D promotion
  picker, captured pieces arc through the air to mini 3D trays at the sides,
  orbit camera with zoom, legal moves shown as pools of warm light on the
  squares, last-move and check glows.
- **Brain** — alpha-beta search with quiescence and move ordering,
  piece-square-table evaluation, an opening book, three difficulty levels,
  hint key and a live evaluation readout.
- **Match furniture** — chess clocks, move list in algebraic notation,
  material count, undo, restart, board flip.
- **Real app (v1.4)** — save/load games as PGN (`game.pgn` beside the
  game), step through a game move by move with the arrow keys, four
  board themes, and time controls with increment (10+0, 5+0, 3+2, 5+3,
  15+10, or no clock).
- **Finish the match (v1.5)** — resign, draw offers judged by the AI,
  a game-over result panel, and real sound effects (WAV files in a
  `sounds/` folder beside the game; Windows beeps if they are missing).
- **The Menu (v1.6)** — the game opens on a start menu over the slowly
  orbiting board: pick the mode, difficulty, your colour, time control
  and theme there; a Controls screen presents every key; Esc pauses;
  quiet composed music loops in the background (M toggles it).
- **Settings (v1.7)** — music and effects volume separately,
  piece shadows (Off/Blob/Projected) and scene shadows on/off,
  piece animation on/off and camera speed,
  from a Settings screen in the menu and the pause menu. Saved to
  `settings.txt` beside the game and reloaded at startup.

On Projected, the pieces cast real projected shadows from the scene's light — and the light moves: the Garden's sun arcs across the sky, Midnight's moon circles, the Study's lamp sways. Four scenes (Classic, The Study, The Garden, Midnight) set the room, light and mood around the board — pick one in Settings (B also cycles the scene while reviewing a game).

## Controls

| Input | Action |
|---|---|
| Click | Select a piece / move it |
| Drag | Orbit the camera |
| Mouse wheel | Zoom |
| U | Undo |
| R | Restart |
| F | Flip the board |
| A | Toggle the AI opponent |
| C | Switch which colour the AI plays |
| 1 / 2 / 3 | Difficulty: Easy / Medium / Hard |
| H | Hint |
| K | Cycle the time control (applies at once before a game, or to the next game) |
| T | Cycle the board theme: Classic / Walnut / Tournament / Slate |
| P | Save the game to game.pgn |
| L | Load game.pgn |
| Left / Right arrows | Step through the game (review mode); U returns to live |
| D | Offer a draw (vs the AI it decides by the evaluation; in two-player the opponent presses D to accept) |
| X | Resign — press twice to confirm |
| N | New game (after the game has ended) |
| M | Music on / off |
| Esc | Pause menu (in menus: back) |
| F11 | Fullscreen on / off (also a row in the Graphics tab) |
| Tab | Collapse / expand the info panel (eval, material, moves) |
| V | Cinematic camera on / off (also a row in the Graphics tab) |

## Build (Windows, Code::Blocks)

1. Install freeglut once: copy the **x64** files from the freeglut package
   into Code::Blocks' MinGW — `include\GL` into `MinGW\include\GL`,
   `lib\x64\freeglut.lib` into `MinGW\lib`, `bin\x64\freeglut.dll` into
   `MinGW\bin`.
2. Open the included Code::Blocks project, `Staunton.cbp`. (To build
   without it: create an **Empty project** — not the GLUT wizard — and add
   the eight source files `main.cpp`, `engine.cpp`, `render.cpp`,
   `scenes.cpp`, `rich.cpp`, `ui.cpp`, `ui_text.cpp`, `audio.cpp` and the shared header
   `Staunton.h`. (`ui_text.cpp` also needs the vendored `stb_truetype.h`
   beside it.)
3. Project → Build options → (project name) → Linker settings → add, in
   this order: `freeglut`, `opengl32`, `glu32`. Also add `-pthread` to
   both the compiler and linker options (the included project already
   sets it) — the AI thinks on a worker thread since v1.42.
4. Keep the asset folders next to the project (they are the working
   directory when running from the IDE; for a standalone .exe they sit
   beside the executable, together with `freeglut.dll`): `models/`,
   `models-hi/`, `models-lo/`, `models-room/`, `textures/`, `sounds/`,
   `fonts/` (the Manrope text fonts; without them the game still runs
   on its built-in GLUT text fallback).
5. Build & run (F9).

## Credits

Piece models: "Chess Pieces" from Grab3D, released under **CC0 1.0**
(public domain) — no attribution required, given anyway. Note: this set's
king carries a ball finial instead of a cross, as modelled by its author.

Development history lives in [DEVLOG.md](DEVLOG.md); the plan forward is
in [ROADMAP.md](ROADMAP.md).

## Asset credits

- Current piece set (High/Medium): "3D Chess Pieces Pack" by
  Polyy.AI, CC0 1.0 - see PolyyAI-LICENSE.txt in the assets zip.
- Original piece set (Low): Grab3D "Chess Pieces", CC0.
- Board frame texture: Poly Haven "Dark Wooden Planks", CC0.
