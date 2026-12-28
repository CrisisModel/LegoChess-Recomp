# LEGO Chess 64-bit (Native Windows 11 Engine)

A clean-room, native 64-bit C++20 / Win32 / Direct3D 11 reimplementation of the 1998 *LEGO Chess* engine (originally developed by Krisalis Software) built to run smoothly on modern Windows 10/11 at high resolutions (1080p / 1440p / 4K) without SafeDisc DRM issues, legacy DirectDraw wrappers, or CD-ROM checks.

> **Legal Notice:** This repository contains **engine source code only**. It does **not** include any copyrighted 1998 *LEGO Chess* art, 3D models, animations, audio, or `.res` archives. You must supply the game files from your own legally owned copy of *LEGO Chess* (1998).

---

## Features

- **Native 64-bit Direct3D 11 Renderer** with hardware 4x MSAA, high-DPI awareness, soft piece contact shadows, and resizable window / 4K support.
- **Authentic Startup & Menu Flow**
  - **Multi-Profile Registration ("Who's Playing?")** with profile creation, deletion, and per-player progress tracking.
  - **Interactive 3D King's Study** featuring the animated LEGO King (`Wave`, `Talk`, `Stood`, `Hooray` `.ani` clips) and all 8 clickable study objects.
  - **Quick Start Match Setup** (Theme, Board/Backdrop, vs Computer / 2-Player, Blue/White vs Red/Black side selection, and 4-tier AI difficulty).
  - **Pirates & Western Story Campaigns**, **3D King's Library Bookroom** (12 interactive chess tutorial puzzles with voiceovers from `tutorial.res`), **Scrapbook** (60 unlockable capture animation thumbnails + Victory Certificates), **Options**, **Save/Load Game**, and **Resign / Exit Confirmation** dialogs.
- **All 3 Themes & 7 3D Backdrops**
  - **Classic Staunton** (King's Study table)
  - **Pirates** (Garrison Town, Sea Battle raft, Treasure Island)
  - **Western** (Silver City, Rattlesnake Camp, Fort Legoredo)
- **Authentic Character Animations & Cutscenes**
  - Full skeletal `.ani` walk/gallop/wheel animations and idle `<piece>bored.ani` fidgets for all 24 Pirates & Western pieces.
  - Tile-by-tile movement pathing (including L-shaped Knight paths with smooth corner turns and obstacle leaps over occupied squares) and a cinematic follow-camera.
  - All **60 real-time 3D capture cutscenes** (30 Pirates + 30 Western) loaded directly from `pirates.res` and `western.res` with synchronized sound effects and automatic MIDI music pause/resume.
- **Dual Reactive Advisors, Pole Flags & Native MIDI Music**
  - In-window 64-bit `vfw32` decoding of all 6 Advisor `.avi` videos with gameplay reactions (`Bored`, `Sad`, `Shocked`, `Happy`) and 10-frame animated waving turn flags on their poles.
  - Native Windows MIDI sequencer (`midiOutOpen`) for all original `.mid` soundtracks.
- **100% Portable**
  - Zero Windows Registry writes and zero `%AppData%` files. All settings, player profiles, and saved games live in a `userdata\` folder right next to `LegoChess64.exe`.

---

## How to Prepare the Game

### 1. Obtain Your Original 1998 *LEGO Chess* Game Files

Copy the game data folder from your original *LEGO Chess* CD-ROM or existing installation. You do **not** need `Lego Chess.exe`, `Lego Chess.icd`, or any SafeDisc DRM files — only the asset folders and `.res` archives:

```text
LEGO Chess/
├── Advisors/        # admiral.avi, baddude.avi, blueking.avi, pirate.avi, redking.avi, sherriff.avi
├── Graphics/        # 2dpieces/, boardicon/, camera/, menubits/, option/, pointers/, ...
├── menus/           # bookroom/, QuickStart/, register/, room/, scrapbook/, sounds/, Tick.tga, Cross.tga, ...
├── sounds/          # footstep.wav, clipclop.wav, hb/, dw/, ...
├── staunton/        # blue/, red/, boardsquares/, scene0/, streams/, *.mid, Win.wav, Lose.wav
├── tutorial/        # puzzles2.cdf, KingAnim/, ...
├── pirates.res      # Pirates pieces, backdrops, flags, and 30 capture cutscenes
├── western.res      # Western pieces, backdrops, flags, and 30 capture cutscenes
└── tutorial.res     # Tutorial voiceover WAV archive
```

> **Tip:** If installing from an original 1998 CD-ROM on Windows 11, you can copy these folders/archives directly off the disc (or extract them from the CD's data directory) without running the 16-bit/32-bit SafeDisc installer.

### 2. Arrange Your Portable Folder

Place `LegoChess64.exe` and your original assets in **any** of the following portable layouts (auto-detected on startup):

**Option A — Side-by-side portable folder (recommended):**
```text
MyLegoChess/
├── LegoChess64.exe
├── LEGO Chess/      # (or rename to "data/")
└── userdata/        # Created automatically next to LegoChess64.exe
    ├── settings.ini
    ├── profiles.ini
    └── saves/
```

**Option B — Drop directly into an existing *LEGO Chess* install folder:**
```text
LEGO Chess/
├── LegoChess64.exe
├── userdata/        # Created automatically next to LegoChess64.exe
├── Advisors/
├── Graphics/
├── ...
```

**Option C — Custom asset path via command line:**
```powershell
.\LegoChess64.exe --data "D:\Games\LEGO Chess"
```

When running from the build directory inside this repo (`build\LegoChess64.exe`), the executable also checks `..\LEGO Chess\` and `..\data\` automatically while still writing all user data to `build\userdata\`.

---

## Building from Source (Windows 10/11 x64)

### Prerequisites

- **LLVM-MinGW UCRT x86_64 (`g++`)** — install easily via `winget`:
  ```powershell
  winget install MartinStorsjo.LLVM-MinGW.UCRT
  ```
- No external C++ libraries or CMake required — uses only standard C++20 and built-in Windows 11 system libraries (`d3d11`, `dxgi`, `d3dcompiler`, `gdi32`, `user32`, `shell32`, `winmm`, `vfw32`).

### Build & Verify

```powershell
# Compile build\LegoChess64.exe
.\build.ps1

# Compile and run the automated smoke test (requires original assets in .\LEGO Chess\ or .\data\)
.\build.ps1 -SmokeTest
```

Launch the game:
```powershell
.\build\LegoChess64.exe
```

---

## Controls & Shortcuts

| Input | Action |
|---|---|
| **Left Click** | Select piece / move / click HUD buttons, dialogs, and King's Study objects |
| **Right / Middle Drag** | Orbit 3D camera around the board |
| **Mouse Wheel** | Zoom camera in / out |
| **Esc** | Open In-Game Options Menu / close active dialog / go back |
| **Space / Click** | Skip active 3D capture cutscene |
| **`1` – `4`** | Switch 3D camera angle presets |
| **`T` / `B`** | Cycle Theme / Cycle Backdrop scene |
| **`F`** | Toggle cinematic follow-camera during piece moves |
| **`M` / `S` / `V`** | Toggle Music / Sound FX / Animated Advisors |
| **`K` / `H` / `E`** | Toggle Capture Cutscenes / Possible Move Hints / 3D Scenery |
| **`U`** | Undo last move |
| **`P` / `L` / `G`** | Tutorial Puzzles / 3D Bookroom / Story Campaign |

---

## Repository Structure

```text
├── build.ps1                 # Single-command PowerShell build & smoke-test script
├── README.md                 # Setup, build, and portable usage guide
├── .gitignore                # Excludes original copyrighted assets, build/, and userdata/
└── src/
    ├── game_main.cpp         # Win32 + Direct3D 11 engine, 3D scenes, pathing, follow-cam, main loop
    ├── ui_modals.hpp         # 9-slice dialogs: Registration, Quick Start, Story, Scrapbook, Options, Save/Load, Confirmations
    ├── profiles.hpp          # Portable multi-player profile & .lcsave game persistence (userdata/)
    ├── chess_engine.hpp      # Full chess rules engine + negamax alpha-beta AI
    ├── krisalis_mesh.hpp     # .msh / .fmp / .loc / .bmp / .tga loaders & per-subrect chroma-keying
    ├── krisalis_ani.hpp      # Legacy .ani header parser
    ├── skeletal_anim.hpp     # Smoothly interpolated hierarchical SceneNode skeletal .ani player
    ├── cutscene_player.hpp   # Real-time 3D capture cutscene & SFX.Pal / cut.sfx audio engine
    ├── res_archive.hpp       # Zero-extraction .res archive reader (pirates.res, western.res, tutorial.res)
    ├── avi_player.hpp        # 64-bit vfw32 Advisor AVI decoder with border flood-fill keying & reactions
    ├── midi_player.hpp       # Multi-threaded native Windows MIDI sequencer with pause/resume
    ├── tutorial_puzzles.hpp  # .cdf board decoder, 12 progressive puzzles, and in-memory WAV voiceovers
    ├── gdi_text.hpp          # High-DPI GDI-to-D3D11 dynamic text & modal canvas renderer
    ├── app.rc                # Windows executable icon & version metadata resource
    └── app_icon.ico          # Multi-resolution (16px–256px) application icon
```
