A fork of https://github.com/TheRealAfsan/Enter-the-Matrix-Remastered . Includes all the same features, but also includes experimental graphical and gameplay features, like higher framerate, that are turned off by default, that the original author did not want to accept. Also, includes support for alternative versions of the game.

# Enter the Matrix (Xbox) — static recompilation for Windows and Linux

A PC port of the original Xbox release of *Enter the Matrix*, made by
statically recompiling the game's executable to C with
[xboxrecomp](https://github.com/sp00nznet/xboxrecomp) and running it on that
toolkit's runtime (kernel, NV2A graphics, audio, USB input).

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

**No game content is in this repository.** There is no game executable, no
game data, and none of the C code generated from the game. You need your own
copy of the game and generate the code from it yourself.

Both USA releases are supported, each with its own program because each has
its own executable on the disc: **Rev 1** (`Default.xbe` version 0x6708, built
25 April 2003) is `etm`, and the **first release** (version 0x6703, built
8 April 2003) is `etm_rev0`. They sit in one folder and you always start
`etm`: it looks at the game you give it and passes it to `etm_rev0` when that
is the one it needs. A copy with extract-xiso's "media patch" in its
`Default.xbe` is taken as well as an untouched one.

## What is here

| Path | What it is |
|---|---|
| `src/main.c` | Entry point: loads the XBE, sets the runtime options this game needs |
| `src/main_posix.c`, `src/launcher_support_posix.c`, `build-linux.sh` | The same for Linux: entry point, `--game`/`--data`/`--prepare`, and the build script |
| `src/etm_overrides.c` | Hand-written replacements for a few recompiled functions (D3D fence wait, disc check, Recomp menu row, intro videos, language, frame-rate cap) |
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
.\etm\analyze.ps1
.\etm\regen.ps1
```

`analyze.ps1` disassembles `game_files\Default.xbe` (once, and again whenever
`seeds.json` changes); `regen.ps1` generates `src\recomp\gen` from `game_files\Default.xbe` and
builds `build\etm.exe`. MSVC cannot write debug files under very long paths,
so use a short root (for example a `subst` drive).

That is Rev 1. For the first release, put its extracted disc in
`game_files_rev0\` beside the others and add `-Rev0`:

```powershell
.\etm\analyze.ps1 -Rev0
.\etm\regen.ps1 -Rev0
```

This writes the analysis to `analysis_rev0\`, the code to `src\recomp\gen_rev0`
and builds `build_rev0\etm_rev0.exe` (a copy goes beside `build\etm.exe`).
You can build either one alone; a release has both.

The hooks in `src\etm_overrides.c` are written against Rev 1.
`src\rev0_map.txt` lists where each function and variable they name is in
the first release, `tools\rev0_overrides.py` writes that release's copy of the
hooks from it during `regen.ps1 -Rev0`, and `tools\revmap.py` is what found
the addresses, by matching the code of one executable in the other.

`tools\xiso.py extract <iso> <outdir>` extracts a disc image you own.

### Linux

Requirements: x86-64 Linux, GCC or Clang, CMake, Ninja, Python 3 with the
`capstone` module, and the SDL2 and OpenSSL development packages
(Debian/Ubuntu:
`sudo apt install build-essential cmake ninja-build python3 python3-capstone libsdl2-dev libssl-dev`).

Same folder layout, then:

```bash
git clone --branch v0.19.0 https://github.com/sp00nznet/xboxrecomp.git
git clone https://github.com/jeremybris/enter-the-matrix-recomp.git etm
git -C xboxrecomp apply ../etm/patches/xboxrecomp-etm.patch
./etm/build-linux.sh
```

`build-linux.sh` analyses `game_files/Default.xbe` (the first time, or with
`--analyze`), generates `src/recomp/gen` from it and builds `build/etm`.
`--build-only` skips the regeneration and
`--package v1.2.3` also packs `dist/EnterTheMatrixRecomp-v1.2.3-Linux-x64.tar.gz`.
`--rev0` does the same for the first release, from `game_files_rev0/`, and
builds `build_rev0/etm_rev0`; put it beside `etm` (`--package` does).

## Running

Run `build\etm.exe` with the game files in a `game` folder beside the working
directory (`run.ps1` makes that link for you). Settings are kept in
`recomp.ini` next to the executable.

### Controller

**Modern Controls** in the Recomp menu (on by default; `modern_controls = 1` in
`recomp.ini`) changes the layout of a controller, and nothing on the keyboard or mouse:

- the right trigger and the left bumper change places (the left bumper is the
  console's Black button)
- the left stick's left/right sidesteps (strafes) instead of turning, in
  step with walking forwards or backwards on the same stick
- the right stick's left/right turns the character
- the right stick is the game's own right stick (the first-person look) only
  while it is pushed mostly up or down, and from then until it is let go

The sidestep is the game's own: the console game can strafe, but only while
the right trigger is held, and then it cannot turn. Where the game steers by
the direction of the stick instead of turning, the left stick works as it
always did.

It is off while the Recomp menu itself is open. In the game's own menus, use
the D-pad for left and right.

The controller also kicks when your gun fires: the port watches the number of
rounds in the weapon in your hands (the first number under its picture) and
runs the motors for a moment each time it goes down. `RECOMP_RUMBLE=0` turns
all vibration off.

### Language

On the console the game took its language from the dashboard's setting. Here
that setting is the **Language** row of the Recomp menu (Options > Recomp, or
F1), with the ten most spoken languages:

| Language | In this game |
|---|---|
| English, Chinese (Traditional), Spanish, French, Portuguese (Brazil) | Menus, text and subtitles |
| Hindi, Arabic, Bengali, Russian, Urdu | Placeholders: the disc has no text for them, so the game stays in English |

Voices and movies are English whatever the choice. The first time the game
starts it takes the language of your computer and writes it to `recomp.ini`
(`language = es`); after that only you change it. The game reads its text
when it starts, so a change shows the next time you start it. The codes are
`en zh hi es fr ar bn pt ru ur`; `RECOMP_LANGUAGE=fr` picks one for a single
run without saving it.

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
and the log in `<data>\logs\etm.log`.

Without `--data`, everything the game saves is in a `saves` folder beside the
program (`saves\UDATA\49470022` holds the saved games), so copying the
program's folder takes the saves with it. Earlier versions kept them in
`%LOCALAPPDATA%\xboxrecomp`; on Windows the saved games found there are copied
over on the first start and the originals are left alone. If the program's
folder cannot be written, the old place is still used.

On Linux the program is `build/etm` and takes the same three options
(`./etm --game ~/dumps/EnterTheMatrix`). File names in the game folder may be
in any letter case. There is no Recomp menu there; edit `recomp.ini` by hand
(`widescreen`, `fullscreen`, `skip_intro_videos`, `fps_cap`, `language`,
`modern_controls`). The
first start takes the language from `LC_ALL`, `LC_MESSAGES` or `LANG`.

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

On Linux the keyboard alone plays as the controller (there is no mouse look
yet), on top of any controller SDL2 finds:

| Key | Xbox button |
|---|---|
| W A S D | Left stick |
| I J K L | Right stick |
| Z, X, C, V | A, B, X, Y |
| Q, E | White, Black |
| 1, 3 | Left / right trigger |
| Arrow keys | D-pad |
| Enter | Start |
| Backspace | Back |
| Shift, Ctrl | Left / right stick click |

`RECOMP_KEYBOARD=0` turns it off.

## RecompLauncher

`recomplauncher.json` tells [RecompLauncher](https://recomplauncher.com) how
to set the game up from the player's own copy, where its saves and logs are,
and which settings it has. `package.ps1 -Version v1.2.3` packs a release zip
with that file at the top.

## Status

The game boots, plays its menus and the first level with sound and controller
input. Only the first level has had real testing.

The Linux build is new and has had far less testing: it has been run under
WSL2 only, through the menus, a new game, the story movie and the first two
areas, driven by scripted controller input. What it does not have yet:

- **No graphics-card renderer.** The Direct3D 11 renderer is Windows-only, so
  Linux draws with the toolkit's software rasteriser at the console's own
  resolution. That is correct but slow: single-digit frames per second in a
  level on the test machine. Resolution scale and HDR do not apply.
- No Recomp menu (edit `recomp.ini` by hand) and no keyboard-and-mouse layer
  with mouse look (the keyboard map above stands in).
- Not yet tried: a real desktop session, a sound device, a physical
  controller, `--prepare` with a disc image, RecompLauncher.
