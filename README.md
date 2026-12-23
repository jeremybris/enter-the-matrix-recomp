A fork of https://github.com/TheRealAfsan/Enter-the-Matrix-Remastered . Includes all the same features, but also includes experimental graphical and gameplay features, like higher framerate, that are turned off by default, that the original author did not want to accept. Also, includes support for alternative versions of the game.

# Enter the Matrix (Xbox) — static recompilation for Windows and Linux

A native PC port of the original Xbox release of *Enter the Matrix*. The
game's own code is translated to C++ and compiled for your PC, so this is not
an emulator.

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

**No game content is in this repository or in the downloads.** You need your
own copy of the game. Its code is built from that copy, on your PC, the first
time you start.

## What you need

- Your own copy of *Enter the Matrix* for the original Xbox, **USA version**,
  as an Xbox disc image (`.iso`) or as the folder extracted from it. Both USA
  releases work: the first release and Rev 1. The game finds out which one you
  have.
- **Windows:** 64-bit Windows and a graphics card with Direct3D 12. Direct3D 11
  and Vulkan work too, without frame generation and the newer effects.
- **Linux:** a 64-bit (x86-64) system with glibc 2.35 or newer (Ubuntu 22.04 or
  newer, for example), a graphics driver with Vulkan 1.3, and the packages
  `clang` and `lld`.

## Playing on Windows

1. Download the Windows zip from the
   [Releases page](https://github.com/jeremybris/enter-the-matrix-recomp/releases/latest)
   and extract it to a folder you can write to.
2. Put your `.iso` in that folder, under any name.
3. Start `EnterTheMatrix.exe`. The first start builds the game code, then the
   game starts by itself.

## Playing on Linux

1. Install the compiler that the first start needs:

   ```bash
   sudo apt install clang lld       # Debian, Ubuntu, Mint
   sudo dnf install clang lld       # Fedora
   sudo pacman -S clang lld         # Arch
   ```

2. Download the Linux `.tar.gz` from the
   [Releases page](https://github.com/jeremybris/enter-the-matrix-recomp/releases/latest)
   and extract it to a folder you can write to.
3. Put your `.iso` in that folder, under any name.
4. Start `./EnterTheMatrix`. The first start builds the game code, then the
   game starts by itself.

It draws with Vulkan and runs on X11 and Wayland. Frame generation and the
newer effects need Direct3D 12, so they are Windows only.

**The Linux version is new.** It has been tested on Ubuntu under WSL2 with
software graphics, not yet on a real Linux PC with a graphics card, a physical
controller or speakers. Reports are welcome on the
[Issues page](https://github.com/jeremybris/enter-the-matrix-recomp/issues).

## Settings

All settings are in the game, under **Options > Recomp**, in the pause menu, or
with F1: resolution, frame rate, ultrawide, effects, controls, sound and more.
They are kept in `settings.toml` beside the program.

## Saves

Saved games are in the `hdd` folder beside the program, so copying the
program's folder takes them with it. On Windows, saves from v0.10.0 and earlier
are copied over on the first start and the originals are left alone.

## Controls

### Controller

**Recomp > Controls > Control scheme** has three choices:

| Scheme | What it does |
|---|---|
| Original | The console's controls |
| Modern 1 (default) | Right trigger fires, left stick sidesteps, right stick turns and looks |
| Modern 2 | Free camera, and movement in the direction you push the stick |

### Keyboard and mouse, on foot

| Key | Action |
|---|---|
| W A S D | Move |
| Ctrl | Walk |
| Mouse | Look (turns the camera in Modern 2) |
| Left / right click | Fire / hold target |
| Shift | Focus |
| Space | Jump |
| Q, E, middle click | Punch, kick, throw |
| F | Action |
| G | Secondary weapon |
| Mouse wheel | Change weapon |
| Tab | Weapons menu |
| V | First person |
| Esc | Pause |

In menus, use the arrow keys or W A S D, Enter to accept and Backspace to go
back.

### Shortcuts

| Key | Action |
|---|---|
| H | List of all shortcuts |
| F1 | Recomp settings |
| F4 | Frame rate and statistics |
| F5 / F9 | Quick save / quick load, from the game's own checkpoints |
| F8 | Free camera on or off (Modern 2) |
| F11 or Alt+Enter | Fullscreen or windowed |

## Setting up without a window

```
EnterTheMatrix --prepare --game "path to your .iso or folder"
```

checks your copy and builds the game code, printing its progress, then exits.
On Windows the program is `EnterTheMatrix.exe`.
[RecompLauncher](https://recomplauncher.com) uses this through
`recomplauncher.json`.

## Building from source

Put the files of your extracted Rev 1 disc in `game/assets`, with
`default.xbe` in small letters. To build the first release's program too, put
that release's `default.xbe` in `game/assets/rev0`.

- **Windows:** Visual Studio with "Desktop development with C++", its Clang and
  CMake components, and Git. Run `game\build.bat`.
- **Linux:** clang, lld, CMake, Ninja, Git and the development packages listed
  at the top of `game/build.sh`. Run `game/build.sh`.

Libraries the build needs are downloaded by CMake the first time.

| Path | What it is |
|---|---|
| `game/src` | This port's own code for the game: camera, controls, menus, fixes |
| `game/sdk/runtime` | The runtime: kernel, graphics, sound, input |
| `game/sdk/runtime/linux` | The parts of the runtime that are only for Linux |
| `game/sdk/tools/recomp` | The tool that translates the game's code to C++ |
| `game/config` | Settings for the translation, and the address map for the first release |
| `recomplauncher.json` | How RecompLauncher sets up and starts the game |
| `scripts` | Test and research helpers |

## Credits and licence

This is a fork of
[Enter the Matrix Remastered](https://github.com/TheRealAfsan/Enter-the-Matrix-Remastered)
by TheRealAfsan (Twilight Orchard), under the MIT licence: see `LICENSE`. It is
built on the Xbox XBE Recomp tool by TGP482: see `game/sdk/LICENSE` and
`game/sdk/THIRD_PARTY.txt`. This is a fan project, not connected to the game's
owners.
