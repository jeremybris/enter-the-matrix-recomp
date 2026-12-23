# Patch notes

Newest first. Each version has its own page on the [Releases page](https://github.com/TheRealAfsan/Enter-the-Matrix-Remastered/releases).

## v1.0.5

### Fixed
- **Esc did nothing on the title screen (#19).** "Press Esc to Begin" now starts the game. Checked with a real Esc key press.
- The launcher and window title said 0.1.0; they now show the real version.

## v1.0.4

### Fixed
- **Esc did nothing on the title screen (#19).** "Press Esc to Begin" now works; Esc was treated as Back there. Not yet confirmed by a real key press on my side.

### Added
- `.recomp.json`, so the recomp.board list shows the project's release, disc, launcher file and status (#20).

## v1.0.3

### Fixed
- **Achievements counted as Casual (#11).** The game wrongly told Recomp Launcher a savegame had been loaded at every level start, so the Niobe and Ghost character achievements came up as Casual. Old Casual marks stay unless you delete `achievements.json`.

### New (experimental)
- **Mouse smoothing (#12):** Off / Low / Original on the Game page. Shortens the camera's ease after you stop moving the mouse. Original is unchanged; the gamepad is not affected. Not measured, feedback wanted.

## v1.0.2

### Fixed
- **Mouse pointer stayed visible in Fullscreen (#10).** The game now hides it as soon as the mouse takes over. Tested at 3440x1440: Fullscreen kept the pointer on screen in v1.0.1, and hides it after a click or any keyboard/mouse input now. Borderless was already fine. Windowed mode with the title bar is not tested.

## v1.0.1

### New
- **LOOK switch in the launcher:** Original, Remastered or Ultra at the top of the left column (shows CUSTOM if your settings match none). Keyboard, D-pad, mouse, Y/Triangle and F6 all work on it. The settings list now has room for 10 rows.
- **LOOK warning text:** a line under the switch says a look changes the settings on the right, and that they are kept when you press Save or Play. The tooltip lists what changed since you opened the launcher.
- **Low latency option** (Graphics page, Direct3D 12 only, off by default): stops the graphics card queuing frames ahead. It applies when the game starts. It mainly helps when the graphics card is maxed out; it has not been measured in milliseconds.
- **Stats overlay line:** at the Full level the overlay shows whether Low latency is on and how long the game waited on the frame queue.
- **Achievements for Recomp Launcher (#11):** 48 achievements report when the game is started from Recomp Launcher. Tested with a test file, not yet with the real app.
- **Recomp Launcher settings screen:** 22 game options (display, graphics, effects, audio, controls) can be changed from Recomp Launcher's own settings screen.
- **HD Pack Fix 1** (optional, 694 MB): cleaned versions of 1,947 HD textures, mainly menu fonts, HUD and small icons, with the noise and torn edges removed (#6). Unzip over your HD pack.
- **Mouse sensitivity slider** goes up to 400 (was 300).
- **Ultra look:** ambient occlusion default is 25% (was 50%).

### Fixed
- **Launcher changed values when you scrolled (#4).** Down on keyboard, D-pad or stick also counted as Left. Down only moves down now.
- **Settings that did not save (#9).** Shadow casters, aim assist, aim smoothing and reticle style were never written to the settings file. They are saved now, and show on the launcher pages.
- **F1 did nothing in game (#5).** The second launcher program crashed straight away. F1 opens the launcher over the game now, and the launcher window comes to the front.
- **Films on a 16:9 screen with Ultrawide off (#7).** The black bars baked into the films are removed.
- **Discs with the disc's own default.xbe are accepted** (pull request #3, thanks to jeremybris).
- **Mouse pointer handling in game (#10), first attempt.** The game now gets the cursor message before the launcher's own handler. This was only enough for Borderless; Fullscreen is fixed in v1.0.2.
- **Setup wording:** the README, release pages and Recomp Launcher listing say the disc must be an xiso image of the USA Rev 1 disc, with its exact size and SHA-1.

### Changed, aimed at a problem, not yet proven
- **Dark ring around ankles:** the ambient occlusion cut-off is tighter and its slope scales with the render height.
- **Shimmering lights above 150% render scale:** bloom takes samples across more of the source image at high render scales.
- **Loading screen twice, controls inverting after a couple of minutes:** extra logging added to find the cause. No fix yet.

### Developer switches (off by default, for testing the Post Office flicker, #8)
- `ETM_MIPLOG=1` logs which textures are drawn without mip filtering, and `ETM_MIPFIX=1` forces linear mip filtering. Not a fix yet.

## v1.0

First public release. Native PC port of the original Xbox game: ultrawide, frame generation up to 360 fps, a full camera, optional HD textures, new shadows and lighting, controller and keyboard/mouse support, quick save, 48 achievements and a launcher that sets the game up from your own disc image. See the [README](README.md) for the full list.
