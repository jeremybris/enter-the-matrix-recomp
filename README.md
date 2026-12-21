# Enter the Matrix Remastered 2003 v1.0.2 is out!

**Native PC: Ultrawide, 360 fps, full 360° camera, 7000+ HD textures, new shadow system, DualSense support, Quick Saves/Loads, 48 achievements, fixed the original game and much more!**

![The Chateau](docs/images/01_hero_chateau.jpg)

Hi,

I've been working so so hard on this one. I've learned a few lessons after my first build and I began to work on my childhood favs, Enter the matrix, and yes I fixed it even, well most of it for now. Make sure you read this allllllll the way down to the bottom, you are in for a treat Matrix fans.

I loved this game and it never got the version it deserved, so I've been rebuilding the original Xbox game as a native Windows program. It's not an emulator.

**Download:** [Releases page](https://github.com/TheRealAfsan/Enter-the-Matrix-Remastered/releases/tag/v1.0)

**Recomp Launcher:** Submitted, will update soon when approved.

**PLEASE READ: STEP-BY-STEP TUTORIAL AT THE BOTTOM**

*No game files are included. You need your own copy of the game.* By Twilight Orchard, made by TheRealAfsan.

# Features

## A camera you can actually move

The original mostly kept the camera behind you, and the right stick put you in first person. Now the right stick gives you a full 360° third-person camera, on foot, whenever you like.

It pulls in at walls and pillars, swings over the shoulder in tight spaces, and stays out of characters' bodies in fights. Sensitivity and invert are in the launcher. If you want the old camera, press F8 to switch back at any time.

*Yes I fixed the camera, full 360 movement, you can now see the front and back of your character, that tank camera was awful but you can get it back with a press of a button!*

## Modern movement

Push the stick and your character goes that way on screen. No more tank-style turning.

![Fight with Seraph](docs/images/13_combat_seraph.jpg)
*Fight with Seraph*

## Frame generation, up to 360 fps

Press F3. The game keeps running at its own speed and the port draws new pictures in between, up to your monitor's refresh rate. On my RTX 5080 at 3440x1440 it shows about 360 a second on a 360 Hz screen.

I built it for this game, so health, focus and text are kept out of it and stay sharp. It also spots camera cuts, so it doesn't smear one scene into the next. It's a big help in driving, which the game runs at 30 fps. It adds a little input delay, and it needs Direct3D 12.

![Statistics (F4): about 356 fps shown from a game running at 59](docs/images/02_statistics.jpg)
*Statistics (F4): about 356 fps shown from a game running at 59. Good frames*

## Real ultrawide, cutscenes and films included

On 21:9 you see more of the world, not a stretched picture. Health and focus move out to the edges, and text, icons and boss names keep their proper shape.

It doesn't stop at gameplay:

- **Cutscenes:** switch on Ultrawide cutscenes in the launcher and the in-game scenes fill the whole screen too.
- **Story films:** the live-action films had black bars baked into them. Those are gone, so they fill a 21:9 screen at the right shape.

Your resolution, refresh rate and screen shape are picked up automatically. There's a 32:9 setting as well, but I don't own one, so tell me how it looks.

## Rebuilt shadows

The original worked out shadows from the two nearest lamps, at a tiny 256x256. Walk down a corridor and yours could jump, double up or fade away. I rebuilt them:

- One steady shadow per character. No doubles, no jumping from lamp to lamp.
- You and up to eight other characters around you cast one at the same time.
- Six times the resolution, so you can make out arms and legs instead of a blob.
- They reach further, so people across the room have shadows too.
- They stay on the floor and no longer land on the wrong side of walls and pillars.

You choose how many characters cast one in the launcher. This is for playing on foot. Driving and cutscenes keep the original shadows.

![Same spot, ultrawide off and on](docs/images/09_ultrawide.jpg)
*Same spot, ultrawide off and on*

![Full ultrawide support for cutscenes too](docs/images/11_cutscene.jpg)
*Full ultrawide support for Cutscenes too!*

![A story film filling the 21:9 screen](docs/images/10_story_film_fills_screen.jpg)
*A cutscene, simple ultrawide support. I cannot change the pre rendered scenes though, those are out of my control*

## New lighting and effects

- **Ambient occlusion:** soft shading where walls, floors and objects meet, so things look like they're standing on the floor instead of floating (F7)
- Bloom, sharpening and anti-aliasing
- Motion blur (F2)
- 16x texture filtering, so floors stay clear into the distance
- Colour looks: Original, a green Matrix look, or higher contrast
- Render scale from 25% to 200%

F6 swaps between Original, Remastered and Ultra while you play, so you can compare on the spot. None of it touches the HUD or menus.

![Ambient occlusion off and on (F7)](docs/images/05_ambient_occlusion.jpg)
*Ambient occlusion off and on (F7)*

![The three looks (F6)](docs/images/06_looks_original_remastered_ultra.jpg)
*The three looks (Press F6). Lots of options for all fans!*

## Play it your way: three sets of controls

1. The Xbox layout, as the game had it.
2. The PlayStation 2 layout. If you grew up with that version, your thumbs will remember it:
   - L1 for Focus
   - R1 to fire
   - L2 and R2 to strafe, or both together to hold your target
   - Hold Triangle for your second weapon
3. Keyboard and mouse:
   - WASD to move, mouse to look
   - Left click to fire, hold right click to lock on
   - Shift for Focus, Space to jump, Q to punch, E to kick
   - Mouse wheel or Tab for weapons, V for first person

It covers the menus and driving as well.

## Full controller support

- DualSense, DualSense Edge and Xbox controllers, with the right button names and icons on screen
- The DualSense light bar shows your health, from green to red
- Rumble strength, and optional adaptive triggers
- Edge back paddles
- Dead zones for both sticks, if yours drift
- Steadier aiming and lock-on options

## Change every button

The launcher has a Controls page for controller and for keyboard and mouse. Pick an action, press the button you want, done. If that button is already taken, the two swap. It saves, and you can reset it.

![Controls page in the launcher](docs/images/14_launcher_gamepad.jpg)
*Controls page in the launcher, customise to your hearts content. Did I mention M&K support too?*

## A launcher that does the work for you

The whole thing works from the controller, with music and a little vibration as you move around. You get pages for display, graphics, controls, audio, game, language, saves and mods.

The part I'm most pleased with is loading the game. It tells you exactly which disc you need, checks all 2,140 files on it, then prepares the game, each with its own progress bar. If one file is damaged, it tells you which one. If you give it the PS2 version, it says so.

Press F1 while playing and the launcher opens over the game. Change what you want, close it and carry on.

![Launcher](docs/images/14_launcher_display.jpg)
*Pretty launcher with the right theme. Press F1 in game to access this.*

![Graphics page](docs/images/14_launcher_graphics.jpg)
*Graphics page, lots of settings that uplift your experience.*

![Mods page](docs/images/14_launcher_mods.jpg)
*Mods page to help better your gaming experience, I always struggled with vertigo as a kid. If you know, you know.*

![Load game file: preparing](docs/images/15_load_game_file_working.jpg)
*Load game file: preparing! Make sure you bring your own purchased disc to the party.*

## Quick save and quick load

F5 saves and F9 loads. On a controller, hold Create or Back and press L3 to save or R3 to load. You can even load back into an earlier level.

It uses the game's own checkpoints, so you return to the start of that section, not the exact spot where you pressed it.

![The quick save message](docs/images/04_quick_save.jpg)
*The quick save message, it's at the top kinda small.*

## 48 achievements

Missions, kills, accuracy, stealth, focus, driving, and playing as both Niobe and Ghost, all with pop-ups. "There Is No Spoon, Only Aim" wants 95% accuracy in a mission. Good luck.

## Cheats, if you fancy it

Infinite health (Ctrl+F2), focus (Ctrl+F4) and ammo (Ctrl+F6). There are also optional finished saves for Niobe and Ghost that open the level select without touching your own saves. The normal achievements don't unlock while you cheat.

![The shortcut menu (H)](docs/images/03_shortcuts_overlay.jpg)
*The same menu lists the cheats: Ctrl+F2 health, Ctrl+F4 focus, Ctrl+F6 ammo. The shortcut menu (H): every key and whether it is on*

## The small stuff

- H shows every shortcut and whether it's on
- F4 shows FPS, or full stats: frame time, 1% low, CPU, GPU and memory
- F11 or Alt+Enter for fullscreen and windowed
- Skip the start-up logos
- English, French, German, Italian, Spanish and Korean text (some is still rough)
- Direct3D 12, with Direct3D 11 and Vulkan as backups (the new effects and frame generation need 12)

# 🖼️ HD Texture Pack

Walls, floors, signs, faces, clothes, cars, menus and effects, all upscaled for this port. The numbers:

| | Original | HD pack |
|---|---|---|
| Textures upscaled | 0 | 7,667 |
| Upscaled to 4x the width and height | 0 | 7,662 (the other 5 are 2x) |
| Total pixels | 269 million | 4.3 billion, 16 times as many |
| Textures 1024 pixels or larger | 0 | 3,910 |
| Largest texture | 512 | 2048 |

It covers the whole game. I didn't just walk around collecting what I saw. I took the textures straight out of every level, character and effect file on the disc, so late-game levels get the same treatment as the first one.

Small text and icons had their own upscaling model, so they stay clean instead of going blotchy.

It keeps the look. It's the original art, made sharper. Nothing has been redrawn or swapped for something else.

It's optional. It's a separate download, so the main one stays small. Switch it on or off in the launcher.

You can make your own. The port can save out the game's textures. Change one, drop it in the replacement folder and it appears in the game without a restart.

![Original textures and the HD pack](docs/images/08_hd_textures.jpg)
*Yes I cooked up 7000+ textures in HD*

# 🔧 Fixes

- Enemies knocked into a wall now stop at it instead of going through.
- I've also put in fixes aimed at the game's well-known problems: getting stuck on corners, enemies freezing or endlessly jumping, your partner's driving speed, wild camera swings in fights and cutscenes that don't start.

I'll be honest about that second line. I wrote those from studying the game's code, and I haven't caught every one of those bugs happening since. If you hit one, tell me where and I'll go after it.

# ⚡ Performance

About 60 fps on foot before frame generation, on an RTX 5080. Driving, menus and films run at 30, as the game was made, and frame generation smooths those out.

Shaders are saved as you play, so there are fewer hitches the second time round.

![Driving, with frame generation](docs/images/12_driving.jpg)
*Driving, with frame generation (Expect some ghosting)*

# 📦 Downloads

Everything is on the [Releases page](https://github.com/TheRealAfsan/Enter-the-Matrix-Remastered/releases). The newest port is v1.0.2; the HD files are on the v1.0 and v1.0.1 pages. Patch notes for every version are in [CHANGELOG.md](CHANGELOG.md).

| File | What it is | Size |
|---|---|---|
| Enter the Matrix Remastered | The port and launcher. You need this one. | about 86 MB |
| HD Pack Fix 1 | Optional, needs the HD Texture Pack. Cleaned fonts, HUD and small icons. Unzip over the HD pack. | 694 MB |
| HD Texture Pack | Optional. 7,667 textures, about 5 GB once unpacked. Comes in 3 parts because GitHub limits each file to 2 GB. | about 1.6 GB per part, 3 parts |

# 🤔 There's another port on Recomp Launcher, so why this one?

There is, and fair play to them. Getting this game running at all is hard work. Both ports need the same disc, the USA Xbox version. Here's what each one offers, going by their own page for theirs:

| | This port | The other port |
|---|---|---|
| Widescreen and modern controls | Yes | Yes |
| Graphics | Direct3D 12, 11 and Vulkan | Direct3D 11 |
| Testing so far | Levels across the entire game tested | "Only the first level has had real testing" |
| HDR | No | Yes |
| Linux | No | Experimental |

On top of that, this one has the frame generation, new shadows, HD texture pack, quick saves, achievements, button remapping and disc check you've just read about. If you need HDR or Linux today, go with theirs. For everything else, give mine a go.

# Why did you title this a remaster? And what about the original 2003 game's problems and what did you do about them?

Well in short.

**I fixed them.**

The game came out in 2003 with a long list of complaints from reviews, forums and players. Here is what I found, and what became of each one. I've split them by how sure I am:

- **Fixed and seen:** I've watched it work.
- **Fix is in:** the cause is understood and the fix is in, but I haven't caught the bug happening in play to see it stop.
- **Not fixed:** still there.

| Problem in the original | What I did | Where it stands |
|---|---|---|
| Right stick only flicked to first person, no camera control | Full 360° third-person camera, with sensitivity and invert | Fixed and seen |
| Tank-style movement, turning on a pivot | Movement relative to the camera (the old way is an option) | Fixed and seen |
| Camera clipping through walls and into characters in fights | Camera collision, over-the-shoulder view in tight spots, stays out of bodies. In a test sweep the camera inside bodies went from 1.5-3.3% of frames to none | Fixed and seen |
| Enemies and dead guards pass through walls | Characters knocked into a wall are stopped by it | Fixed and seen (forced knock-back test) |
| Frame rate drops, and a choppy feel | Precise frame timing, plus frame generation up to your refresh rate. Driving, menus and films still run at 30 before frame generation | Fixed and seen |
| Long, slow level loads | Found the loading screen was making the game wait on itself. One measured load went from about 12 seconds to about 0.1 | Fixed and seen |
| Sound effects sounding far away | Fixed how far sound effects carry. The overall mix is unchanged | Fixed and seen |
| Bad enemy spawns (an enemy placed in a section that doesn't exist) | Guarded: the game carries on instead of breaking. The guard fired many times in the car level during testing, with no crash in that run | Fixed and seen |
| Player stuck in walls and tight corners | Found the cause: the game's corner check counted stepping out of a corner as a hit. Replaced it | Fix is in |
| Wrong hits: each person was tested as a single ball outside first person | Hit testing per body part | Fix is in |
| Partner's driving is poor: chases at double the road speed | Capped to a sensible speed | Fix is in |
| Cars stuck inside buildings or spinning in empty space | Rescue for the player's car | Fix is in |
| Camera swings wildly in hand-to-hand fights | Limit on the camera jumping side to side | Fix is in |
| SWAT officer bouncing between invisible walls | Stopped the AI from jumping every moment while touching a wall | Fix is in |
| AI frozen at a point and never moving on | Gives up waiting for an unreachable point | Fix is in |
| Cutscene never starts, or the loading screen never ends | A cutscene that fails to load is skipped after 3 tries. Airport lock-in guard | Fix is in |
| Flashlight can never be picked up with unlimited ammo | The pickup rule allows it | Fix is in |
| Low Gravity cheat never switches off | Fixed the toggle | Fix is in |
| Crash before the Mansion boss, random lock-ups | I could not make it crash. I played that part with no crash, and added a guard against bad level data | Unproven |
| Levels too dark | The remaster adds shading and effects, but it does not brighten the game | Not fixed |
| Scenery pops in while driving | A longer draw distance risks overflowing the game's own limits, so I left it | Not fixed |
| Freezes on some films, cutscene sound lagging after a pause | Nothing | Not fixed |
| Awkward fence-climbing animation, legs sinking into the floor, sword stuck in hand | Nothing | Not fixed |
| Clipping while flying the Logos | Nothing | Not fixed |
| Cheats freezing or blocking progress | Nothing yet. Turn them off if you get stuck | Not fixed |

This port is built from the Xbox version, not the PC release's code, so I can't say anything about the PC release's own crashes either way.

# 🐞 Still open / known issues

- One start point in the Post Office level can hang. I reached it by jumping straight there, not through normal play. I have never seen that happen again, it happened when a guard opened a locked door and I ran through it at the same time
- Cheats can freeze the game or block progress in a few places. Turn them off if you get stuck. I advise you activate your cheats before launching for now.
- The camera can lose sight of you for a few seconds when you're tight against a wall.
- Some letters are missing in some languages.
- Keyboard and mouse has had far less testing than controller.

Reporting a bug? Tell me the level, the character, what you were doing and your graphics card, and attach the newest file from the logs folder.

# Issues and future modes?

**Issues:**

1. The whole game.

**Modes:**

1. 4 Player online co op. Yes, 4 Player online co op. I can do it. Well...he can.

# 📀 What you need

- Windows 64-bit, and a graphics card with Direct3D 12 for the full experience
- **Your own copy of Enter the Matrix for the original Xbox, USA version (Rev 1)**, as an **xiso** disc image (a `.xiso.iso` file, about 5.2 GB). A regular .iso of a different size will not work.
  - To check yours: it should be **5,183,766,528 bytes** and have this SHA-1: `b0c5a9feebef7268e97ba7a32a2b3723785be690`. In PowerShell: `Get-FileHash "C:\path\to\your.xiso.iso" -Algorithm SHA1`

PS2, GameCube, PC and other Xbox regions won't work. No game files are included and I can't help you find them. This is a fan project, not connected to the game's owners.

Thanks to TGP482 for the Xbox XBE Recomp tool this is built on, and to the Real-ESRGAN team, whose upscaler made the HD textures possible.

Have fun, and let me know how you get on. And please throw your issues on Github!

Peace,
Afsan

---

# 📖 TUTORIAL: setting it up

1. Download the port and unzip it into its own folder. Don't run it from inside the zip.
2. Open `EnterTheMatrix.exe`. Windows may warn you because it's a new program.
3. Choose **LOAD GAME FILE**, then **CHOOSE ISO**, and pick your Xbox **xiso** (`.xiso.iso`, about 5.2 GB). If it is refused, check its size and SHA-1 against the ones in "What you need" above.
4. Wait for the three green ticks: game file, file integrity, prepare the game. This took about half a minute on my PC (9800X3D) and will be longer on slower ones. You only do it again after an update.
5. Pick a look: Original, Remastered or Ultra.
6. Press **PLAY**. In the game, H shows the shortcuts and F1 brings the launcher back.

Leave the .iso where it is afterwards, because the game reads from it. If you move it, just load it again.

# 📖 TUTORIAL: HD Texture Pack

1. Download all three parts of the HD Texture Pack from the Releases page (part 1 of 3, 2 of 3 and 3 of 3).
2. Unzip each part into the folder that has `EnterTheMatrix.exe` in it. Say yes if Windows asks to merge folders. The textures end up in `textures\replacement`.
3. In the launcher, open **MODS** and turn HD textures on.
4. Play.

---

## Community builds

These are made by other people. **We have not built or tested them**, so please report problems to their authors.

- **Linux:** a build by [LeFinnaBust](https://github.com/LeFinnaBust/Enter-the-Linux-Remastered/releases). Players also report that the Windows build runs on Steam Deck through Proton, but we haven't tested that ourselves.
- **iPhone, iPad and Mac:** a port by [AdamGoodApp](https://github.com/AdamGoodApp/Enter-the-Matrix-Remastered). It is build-it-yourself with Xcode. A copy of his work, with his name on every commit, is on the [`apple-community-port` branch](https://github.com/TheRealAfsan/Enter-the-Matrix-Remastered/tree/apple-community-port). It is separate from the Windows version.

Thanks to jeremybris for the fix that lets discs without the media patch work (pull request #3).

## Building from source

Needs Visual Studio 2022 (Desktop development with C++), CMake and the LLVM tools. Run `game\build.bat`. The game's code is translated from your own disc on your PC; none of it is stored here.

## Credits and licence

Built on the Xbox XBE Recomp tool by TGP482 (MIT), included under `game/sdk` with our changes: see `game/sdk/LICENSE` and `game/sdk/THIRD_PARTY.txt`. HD textures were upscaled with Real-ESRGAN. Our own code is MIT, see `LICENSE`. This is a fan project, not affiliated with the game's owners.

AI disclosure: Claude Code (by Anthropic) did much of the coding work on this project, with me directing and testing it.
