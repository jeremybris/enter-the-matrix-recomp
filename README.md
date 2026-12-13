# Enter the Matrix (Xbox) — static recompilation for Windows

A PC port of the original Xbox release of *Enter the Matrix*, made by
statically recompiling the game's executable to C with
[xboxrecomp](https://github.com/sp00nznet/xboxrecomp) and running it on that
toolkit's runtime (kernel, NV2A graphics, audio, USB input).

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

**No game content is in this repository.** There is no game executable, no
game data, and none of the C code generated from the game. You need your own
copy of the game (USA, Rev 1) and generate the code from it yourself.

## What is here

| Path | What it is |
|---|---|
| `src/main.c` | Entry point: loads the XBE, sets the runtime options this game needs |
| `src/etm_overrides.c` | Hand-written replacements for a few recompiled functions (D3D fence wait, disc check, Recomp menu row, intro videos, frame-rate cap) |
| `src/launcher_support.c` | `--game`, `--data`, `--prepare`: finds or unpacks the player's copy and keeps saves, settings and logs in the data folder |
| `recomplauncher.json`, `package.ps1` | RecompLauncher manifest and the script that packs a release zip |
| `src/recomp_manual.c` | Functions the recompiler does not find on its own |
| `patches/xboxrecomp-etm.patch` | Changes to xboxrecomp v0.19.0 that this port needs |
| `seeds.json`, `missed_funcs.txt` | Extra function starts for the recompiler |
| `regen.ps1` | Regenerates the recompiled code and builds |
| `run.ps1`, `env.ps1`, other `*.ps1` | Run and test helpers |
| `tools/` | Small analysis helpers (disc image reader, XBE info, samplers) |

The patch adds, among other things: a Direct3D 11 renderer for the NV2A
pushbuffer with vertex programs run on the GPU, back-face culling, HDR output,
and an in-game **Recomp** settings menu (Options > Recomp, or F1) with
resolution scale, widescreen, fullscreen, HDR, frame-rate cap and
skip-intro-videos.

## Building

Requirements: Windows, Visual Studio 2022 Build Tools (MSVC), CMake, Ninja,
Python 3.

Lay the folders out side by side:

```
<root>\
  xboxrecomp\     the toolkit, v0.19.0, with the patch applied
  game_files\     your extracted disc: Default.xbe, Actors\, Levels\, ...
  etm\            this repository
```

```powershell
git clone --branch v0.19.0 https://github.com/sp00nznet/xboxrecomp.git
git clone https://github.com/jeremybris/enter-the-matrix-recomp.git etm
git -C xboxrecomp apply ..\etm\patches\xboxrecomp-etm.patch
.\etm\regen.ps1
```

`regen.ps1` generates `src\recomp\gen` from `game_files\Default.xbe` and
builds `build\etm.exe`. MSVC cannot write debug files under very long paths,
so use a short root (for example a `subst` drive).

`tools\xiso.py extract <iso> <outdir>` extracts a disc image you own.

## Running

Run `build\etm.exe` with the game files in a `game` folder beside the working
directory (`run.ps1` makes that link for you). Settings are kept in
`recomp.ini` next to the executable.

Or point it at your copy:

```powershell
# a folder extracted from the disc (it holds Default.xbe)
etm.exe --game "D:\dumps\Enter the Matrix"

# an Xbox disc image: unpack it once, then play
etm.exe --prepare --game "D:\dumps\Enter the Matrix.iso" --data "D:\etm-data"
etm.exe --data "D:\etm-data"
```

| Option | What it does |
|---|---|
| `--game <path>` | Your copy: an extracted folder, or with `--prepare` a disc image (`.iso`) |
| `--data <folder>` | One folder for everything the game writes: the unpacked game, saves, settings and logs |
| `--prepare` | Only check the copy and unpack a disc image into the data folder, printing progress, then exit. No window |

With `--data`, saves are in `<data>\saves`, settings in `<data>\recomp.ini`
and the log in `<data>\logs\etm.log`. Without it, everything stays where it
always was.

## Controls

Any XInput controller works (an Xbox pad, or another brand's through a tool
that presents it as one, such as Steam Input or DS4Windows). Every connected
controller drives player one, whichever number Windows gave it.

Keyboard and mouse work with nothing to set up:

| Key | Xbox button |
|---|---|
| W A S D | Left stick |
| Mouse | Right stick |
| Left / right mouse button | Right / left trigger |
| Space, E, R, C | A, B, X, Y |
| Mouse wheel or middle button | Y |
| Q, F | White, Black |
| Arrow keys | D-pad |
| Enter or Esc | Start |
| Tab | Back |
| Left Shift, Left Ctrl | Left / right stick click |

The mouse pointer is taken once you use one of these keys; F9 lets it go and
takes it back. F1 opens the Recomp menu and F11 switches fullscreen. Set the
environment variable `RECOMP_MKB=0` to turn keyboard and mouse off, and put
`sens`, `invert_y` and the like in an `mkb.ini` beside the executable to tune
the mouse.

## RecompLauncher

`recomplauncher.json` tells [RecompLauncher](https://recomplauncher.com) how
to set the game up from the player's own copy, where its saves and logs are,
and which settings it has. `package.ps1 -Version v1.2.3` packs a release zip
with that file at the top.

## Status

The game boots, plays its menus and the first level with sound and controller
input. Only the first level has had real testing.
