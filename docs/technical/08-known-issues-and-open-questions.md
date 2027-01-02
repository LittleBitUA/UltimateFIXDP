# 08. Known issues and open questions

**Summary.** This document lists everything in UltimateFIXDP (a fix mod for *Deadly Premonition: The Director's Cut*, `DP.exe` 1.01b) that is still broken, unverified or unknown, as of 2026-11-29, with release 0.8.2 current. It is grouped into: defects of the game the mod does not fix; mod features that shipped without anyone confirming them in the running game; open reports from players; research dead ends; and ideas the project owner rejected, with the reason. Each entry says what is known, what evidence is missing, and what the next step would be. The author of the code cannot run the game, so "confirmed" always means that a tester said so, and a large part of this list exists only because nobody has yet looked.

## Contents

1. [How to read this list](#1-how-to-read-this-list)
2. [Game defects not fixed](#2-game-defects-not-fixed)
3. [Mod features shipped without confirmation](#3-mod-features-shipped-without-confirmation)
4. [Open player reports](#4-open-player-reports)
5. [Research dead ends](#5-research-dead-ends)
6. [Ideas rejected by the project owner](#6-ideas-rejected-by-the-project-owner)
7. [Open questions about the engine](#7-open-questions-about-the-engine)
8. [Sources in the code](#8-sources-in-the-code)

---

## 1. How to read this list

- **Known** is what the sources establish: the game's code, a log, a dump, or a tester's word.
- **Missing** is the evidence without which the item cannot move.
- **Next step** is the smallest action that would produce that evidence or close the item.
- A *hypothesis* is marked as one.

Two rules of the project shape many entries. First: do not guess from screenshots; ask for `ufx.log`, check its first line for the version, and add a log line that tells the possible causes apart before shipping a fix that cannot be tested on the development machine. Second: suspect the mod first when a player reports something a clean game does not do. The mod's own fixes have caused bugs before (missing buildings from 0.7.1 to 0.7.13, loading screens several times longer until 0.7.18, a texture replaced all over the town until 0.7.19).

---

## 2. Game defects not fixed

### 2.1 Water other than the river

- **Known.** The river fix (`[Fixes] RiverWater`) gives record-less water draws the values of the game's `_river` water record and a wave map 16 times larger. It is confirmed at the river. The lake, puddles and water in interiors were never compared with the console. By default the fix is limited to the river's own scene, so other water is the port's.
- **Missing.** Xbox 360 reference pictures of other water at known places; the Xbox water pixel shader formula (it is not in the decompiled Xbox code); the console's own wave scale (1/16 was picked by eye).
- **Next step.** A shader and constant dump of a water draw from an Xbox 360 emulator capture. The project's own Xbox recompilation cannot serve: it draws the water wrongly too.

### 2.2 Why the port does not apply the `_river` record

- **Known.** The record exists (mix 100, weight 100), and the river's draws arrive with the defaults of an object that has no record. Records are matched to objects by name.
- **Missing.** The reason the match fails for the river object.
- **Next step.** Read the name the river object carries at the call of the water callback FUN_00474F70 and compare it with the record's name. The mod works around the cause without knowing it.

### 2.3 The river's mesh is absent outside its scene

- **Known.** A tester who flew to the river before its scene saw no river mesh.
- **Missing.** Whether the mesh is cut by level of detail or bound to the scene.
- **Next step.** A `[Debug] TraceWater` log at the place, in free play.

### 2.4 Smoke and fog outside the prologue

- **Known.** The smoke fix touches only the prologue's doorway. Both textures it changes are deliberately limited to the time the prologue's level is loaded. The same sheet technique may be used elsewhere in the game with the same defect.
- **Missing.** Any survey of other smoke in the game against the console.
- **Next step.** Player reports with a place and a screenshot; a `[Debug] FrameCapture` of such a place.

### 2.5 The prologue smoke is a match by eye, not a restoration

- **Known.** On the console each smoke model is one draw: the sheet multiplied by a mask at a second UV, lit by the light buffer. The PC vertex data has no such second UV, and the grey cloud texture of the console's second model is absent from the PC data (the bundled Fix mod supplies it). The mod thins the game's sheet with four values the tester tuned in the game.
- **Missing.** The second UV data. The console's values for it were seen in a capture (most vertices near 0, the lowest ones near 1: the mask only fades the smoke out towards the ground), but they cannot be rebuilt from PC data.
- **Next step.** None planned; the owner accepted the current picture. The old shader experiment (`[Debug] SmokeFix` in `src/d3d/trace.cpp`) is redundant and can be removed.

### 2.6 Xbox 360 post-processing: other tone-map variants and the real formula

- **Known.** The game has 32 tone-map shader variants; the mod's Xbox look supports only variant 30, the one the PC draws in play. Other variants met in a scene are saved as `UltimateFix\composite_<fnv>.bin`. The structure of the console's post shader is known from one capture; its constants are not. The contrast and chroma formulas in the mod are a choice between readings, taken from ZachFix's description.
- **Missing.** The saved `composite_*.bin` files from players, and the console's post-processing constants (a capture dump the project owner has not yet produced).
- **Next step.** Port further variants as their files arrive; run the dump script on the existing capture.

### 2.7 Whether the console used the game's own 4-tap edge filter

- **Known.** The filter exists in the PC executable (tone-map variant 31), its offset constant is still set every frame, and the port never selects it. The mod offers it as `GameAliasFilter`, off by default.
- **Missing.** A check of the console capture for that shader.
- **Next step.** Look for the four diagonal taps in the console's final shader.

### 2.8 The slow walk-up door animation

- **Known.** Players see a slow animation when walking up to a door. Nothing more is established.
- **Missing.** A log with `[Debug] TraceStates=1`, which lists every change of the player state with its number.
- **Next step.** The tester records that log at a door. This has been waiting on the tester for several releases.

### 2.9 A missing camera mode in scripted events

- **Known.** In some scripted events the PC camera behaves differently from the Xbox 360's. One whole class of such places is now explained and restored: the stages' fixed camera areas (2.11). Whether that class covers every place players have in mind is not known.
- **Missing.** Which scenes, and what the camera does there: marks made with `[Debug] TraceCamera=1` and Numpad 2 at the moment in question, together with the `scene camera:` lines the same trace writes.
- **Next step.** Marks from a player in one named scene.

### 2.10 The waypoint X drifts on the pause map

- **Known.** The mod's own X on the pause map drifts while the map pans. On the stock map, which turns with the player, the mod draws no X at all rather than one in the wrong place (the turn is not reproduced).
- **Missing.** The exact pan mapping of the map object beyond its centre and zoom.
- **Next step.** Static reading of the map's draw function for the pan terms.

### 2.11 The camera at an examine spot was the stage's scene camera (restored)

- **Known.** The old backlog entry about a camera at one examine spot on the forest path of the prologue is resolved. On the Xbox 360 the camera there becomes a high fixed view while play goes on. It is not part of the examine flow at all: the stage defines a *camera area* with an eye point, and the console's player tick moves the camera to it; the PC twin of that code only sets a flag. The mod reads the area from the stage data and sets the render camera (`[World] SceneCameras`, 0.8.1; on by default since 0.8.2). The picture at that spot is confirmed in the game by the project owner. The whole account is in [09, section 4](09-xbox-360-comparison.md#4-fixed-scene-camera-areas).
- **Still open.**
  - Walking under the fixed view. In the first build only the picture moved and the controls stayed turned to the port's hidden camera; 0.8.2 sets the yaw the walk state reads. That has not been run in the game.
  - Areas that use rails instead of an eye point are not followed; they are logged and left to the port's camera.
  - Which other places of the game are such areas is not known. Nobody has surveyed them.
  - The console's exception for the examine state is not reproduced; only aiming keeps the game's camera.
- **Next step.** `ufx.log` from any place where the fixed view appears or should appear (the `scene camera:` lines tell which case it is), and a word on how walking feels under it.

### 2.12 Older items never researched

Listed in the backlog with no analysis behind them: COM handling around videos (the mod only pins the audio libraries in memory), a watchdog during loading, SDL3 gamepads. **Next step** for each is a reason to do it: a player report.

### 2.13 The local gamepad partner

- **Known.** An experimental second character driven by a gamepad. Control works per the tester. The camera does not follow it, it walks through walls and doors, the game finds no ground for it (it keeps the player's height), and enemies ignore it. These are limits of a plain character object, not bugs that a small patch removes.
- **Missing.** A design for collision and ground for a type 13h object.
- **Next step.** None scheduled; multiplayer took priority.

### 2.14 Interior visibility is bypassed, not repaired

- **Known.** The port's visibility-volume test FUN_006DBE40 wrongly rejects visible props near walls and mirrors. The mod skips the test at one or both of its call sites (`[World] InteriorVisibility` 0, 1, 2); it does not correct the test.
- **Missing.** The reason the test is wrong.
- **Next step.** Compare the test with the Xbox code.

---

## 3. Mod features shipped without confirmation

None of these is known to be broken. Each was released without a tester reporting that it works. For all of them the next step is the same unless noted: a tester tries it and says what happened, with `ufx.log`.

### 3.1 Multiplayer

| Item | Known | Missing |
|---|---|---|
| A session between two computers | Never run. Only one tester alone against a delayed copy of himself (the mirror) | A two-computer session; two Steam accounts with the game are needed |
| The UDP protocol, host and client, validation | Static only; the mirror does not open a socket | The same session |
| F10 "Multiplayer" page, LAN server list | Shipped untested | The same session |
| The other player's mark on the pause map | Shipped untested | A look at the pause map during a mirror or real session |
| The jacket fix (suit row read as bytes) | The fault was seen; the fix was not reported on | One mirror run |
| The driver on the seat of the other car, the kinematic collision boxes | Not itemised in the tester's confirmation (only "car at the right height") | One mirror run with a look at the driver and a bump into the car |
| Behaviour when a motion, suit or weapon model is not loaded on the receiving side | Cannot occur in the mirror | A real session |

### 3.2 Quest editor

| Item | Known | Missing |
|---|---|---|
| The browser editor as a workflow (Nodes view, quest check, marker dragging, car placement) | The tester saw the page open, a legacy mission read as one step, the player's arrow live and correctly placed on the map | A quest built and run from the page |
| Multi-step quests: reach and wait steps, branches, world changes, saved progress | Static only | The same |
| The item for the first answer | The script's own give command gave nothing; the mod now gives the item natively when it sees the answer's branch | A talk with a reward, and the `give:` line of the log |
| The wait while the player drives | Static only | A talk step started at the wheel |
| The player drawn translucent in the mod's talk | Seen by the tester. Hypothesis: the game's own fade when the camera is close | The same view in one of the game's own talks |

### 3.3 Graphics

| Item | Setting | Note |
|---|---|---|
| Filters under the interface | `FiltersUnderHud` | 0.7.8 |
| Far shadow filter | `FarShadowFilter` | 0.7.8; checked offline against all 24 shaders |
| Smooth bloom and depth of field | `SmoothBloom` | 0.7.8 |
| Dither | `Dither` | 0.7.8 |
| The game's own 4-tap filter | `GameAliasFilter` | 0.7.8; off by default |
| Adaptive sharpening (RCAS) | `SharpenMode=1` | 0.7.9; its HLSL was never compiled on the development machine |
| Smoke texture `c8c48237` only in the prologue | none | 0.7.19; the prologue was not re-checked after the change. Risk: if the game ever loads the mask before the sheet, the prologue loses its grey wisps; the log line `override c8c48237 (the prologue's smoke) left out here` tells |
| The Greenvale signs of the bundled Fix mod | mod "Fix" | Three textures by Darkanioid1997; not looked at in the game |
| HBAO: no light strip along wall corners | `AoMode=1` | The repair is in the shader; nobody reported on it |
| Reflection bias matrix | `ReflectionBiasFix` | Off by default until checked |
| Exposure factors removed | `XboxExposure` | Off by default |
| Blur size kept, post buffers enlarged | `KeepBlurLook`, `ScalePostBuffers` | Off by default |
| Shadow precision, size, cascade bias; anisotropy; half-pixel offset; fullscreen edge fix; FXAA-like pass | several | On by default since early versions; no explicit confirmation on record for any of them |

### 3.4 Stability and input

- **Weed pool crash guard (0.7.16).** Built from one player's crash dump (`DP.exe+55C49` at a level change: an already freed object of the grass pool). Never reproduced. A player, EliParker, wrote that he could enter the building afterwards; the project's own tester did not confirm it. *Missing:* a second case, or the guard's line in a log.
- **Second navigation lookup guard (0.7.19, issue #11).** FUN_005E19E0 read a navigation node by number without a bounds check and was asked for node FFFFh. The cause is certain from the dump; the crash cannot be produced on purpose. *Missing:* the guard's log line from a long session.
- **`ZeroFrameMenus` (0.7.9).** A panel that opens in a frame of zero length stayed at zero opacity and the game took it for closed (the toolbox, the side missions list). Not checked in the game. *Next step:* `[Debug] ForceZeroFrame` reproduces the fault on purpose; try with the fix on and off.

### 3.5 Tools and pages

- **The photo mode in its own window (0.7.14).** Not checked in the game.
- **Photo mode body motions, and motion rows of the placed character.** The tester said body motions work but something looked odd, without detail.
- **Partner fixes of 0.7.13** (motions learnt once, following the player across locations). Untested.
- **`FrameCapture` and the draw scan as shipped.** Both were used successfully by the tester during the smoke investigation, in test builds; the released versions were not re-checked.
- **Smoothed models (`tools/xmd.py smooth`, 1.0.4).** A figure with four or sixteen times the triangles and 32-bit positions ([14, section 10](14-models.md#10-changing-a-model)) passes every check outside the game. On 2026-12-27 the game (Steam, 1.0.3) loaded the hero's model refined at two levels from a mod (log line `game files: UPDATA/CHARA/01_PL/CPL011/CPL0111.XMD from ... (5405600 bytes)`) and drew it: a screenshot of the head in profile shows the rounded ear, no fault visible. In the open world the log gives 111 to 142 frames a second with the 3D scene at 7680x4320 on that machine, 1.7 to 2.0 million triangles a frame; the same place without the mod was not measured. Not known: what it costs against the game's own model (214,896 triangles instead of 13,431), how it looks in motion, with the coat's physics and in scenes, and the other ten files of the suit, which that log does not show loaded. *Next step:* the same place with the mod off and on, and a walk through a scene.
- **`SoftShadows` (1.0.4).** A wider filter of the sun shadow, 16 or 36 taps a cascade in copies of the game's 24 receiver shaders ([05, section 8.7](05-fixes-graphics.md#87-experimental-soft-sun-shadows-104)). Outside the game the copies are proved to read the shadow maps where the description says and to hand each result to the right cascade. The first build (one texel a step) ran once: the device took all copies and the game's shadow maps are read with filtering between texels, but with maps of 4096 its edge was about 0.2 units near the camera, hardly wider than the game's. Since then `SoftShadowWidth` 1 to 3 gives a width that does not follow the map's size (a grid turned from pixel to pixel, its taps laid along the pixel's own surface). Not known: how any of it looks; whether the device takes the wide copies (a 36-tap one is past the 512 instruction slots every device must take; width 0 is the fallback); whether the surface's slope taken from neighbouring pixels is exact enough right at the camera at very high 3D resolutions (speckles of shadow on lit surfaces would be the sign); what the 57 or 117 readings a pixel cost. *Next step:* a look at widths 1 to 3 in daylight, on flat ground and on slopes, and the log's `soft shadows:` lines.
- **The remaster tool (`tools/remaster.py`, 1.0.4).** A script for a Windows PC with an NVIDIA card: all of the game's textures enlarged by a neural network and the characters' models refined, written as mods by part (the hero, the other characters, weapons, items, cars, objects, the open world, the other places; [tools/README](../../tools/README.md#the-remaster-all-textures-and-the-characters-models-remasterpy-remasterbat)). It has run on one card (2026-12-28, an RTX 5070): `remaster.bat` set everything up on Windows, the trial's 34 textures took 7 min 42 s, the measured speed is 0.11 megapixels a second, which makes about 12 hours for all the textures in the balanced profile; with `--fast` the tool took 16-bit numbers there and measured 0.15 (1.37 times the speed, the picture off by 0.33 of 255 on average). The hero's textures were seen drawn in the game. Not known, above all: how much the game's memory holds. The game is a 32-bit program, a texture four times larger takes sixteen times the memory, and nobody has loaded several parts' packs in the game at once. *Next step:* the parts one at a time in the game, the smallest first, with the log's memory lines from the open world.
- **`ClothTiming` (1.0.3).** In free play the physics of a figure's coat tails, tie and hair takes one step of 1/30 s for every frame shown, so above 30 frames a second it runs faster than the figure; the option gives it the frame's real length ([14, section 13](14-models.md#13-the-step-of-the-cloth-physics-and-clothtiming)). The cause is read from the code and is arithmetic, not a measurement; the option has not run in the game. *Next step:* a comparison of the coat at 60 or more frames a second with the option off and on, and a log with lines `cloth timing: scene …`.
- **A mod's physics file (`*.XNV`, 1.0.3).** The file is decoded and can be changed with `tools/xnv.py`, and the mod looks a mod's file over before the game gets it ([14, section 12](14-models.md#12-the-physics-file-xnv)). No changed file has run in the game. *Next step:* a mod with one changed value (a coat tail's density) and what it looks like.
- **`RoutineNames` (1.0.3).** Thirteen misspelt action names of the residents' timetables are looked up under the name meant ([12, section 14](12-event-scripts.md#14-a-cross-check-of-all-scripts-and-the-slips-it-found)). Not seen in the game. *Next step:* a log with lines `routines: … started instead`.
- **`ScriptFixes` (1.0.3).** Four slips of the game's own scripts corrected in memory ([12, section 14](12-event-scripts.md#14-a-cross-check-of-all-scripts-and-the-slips-it-found)). Found by reading; none was seen in the game, with or without the correction. *Next step:* a log with `script fixes: script N: … corrected`, and side mission 2 ended on the sofa.
- **A changed 3D model in the game.** `tools/xmd.py` rebuilds all 3026 models of the game to the same bytes and puts an edited shape back into a model ([14](14-models.md)); the mod looks a mod's model over before the game gets it. No changed model has been loaded by the game yet, and the check has not refused or passed a file in a real run. *Next step:* a model with a visible change in a mod folder, and the log line `game files: … from …`.
- **Whether the F9 self-updater unpacks the `mods\Fix` folder from a release archive.** Unknown; waiting on the tester.
- **A mod description file with Ukrainian keys.** On an older build it showed only part of the text; not re-checked after the fix.

### 3.6 Releases 0.7.20 to 0.8.13

These releases came within a few days, and most of what they contain went out without a run in the game. What **was** confirmed:

- **0.7.21:** the siren / boost on L1 and the emergency brake on R1 with trigger driving, by the reporter.
- **0.8.0:** the new F10 panel (home page, tabs, tools, the language list), interface languages, the mod library's tiles and the view of a mod with new mods appearing, the before / after view, and dragging a character with the mouse; by the project owner.
- **0.8.1 / 0.8.2:** the picture of the scene camera on the forest path of the prologue; by the project owner.
- **0.8.6:** fire on R2 while L2 is held, by the reporter on a real controller ([#32](https://github.com/LittleBitUA/UltimateFIXDP/issues/32)).
- **0.8.10:** the objective's light pillar is blended, by the reporter's log and screenshot ([#28](https://github.com/LittleBitUA/UltimateFIXDP/issues/28)); its look against the console is still open.
- **0.8.4:** the lamp light distance ([#26](https://github.com/LittleBitUA/UltimateFIXDP/issues/26)); by the reporter, after which the setting left the Experimental tab.

Everything else, by release:

| Release | Shipped without confirmation |
|---|---|
| 0.7.20 | The game's own near plane indoors ([#4](https://github.com/LittleBitUA/UltimateFIXDP/issues/4)); F7 removing a waypoint ([#12](https://github.com/LittleBitUA/UltimateFIXDP/issues/12)); no label off the screen ([#18](https://github.com/LittleBitUA/UltimateFIXDP/issues/18)); the map pan limit that follows the zoom ([#20](https://github.com/LittleBitUA/UltimateFIXDP/issues/20)); keys ignored while the game is not in front ([#23](https://github.com/LittleBitUA/UltimateFIXDP/issues/23)); dragging, size and opacity of the two performance panels ([#14](https://github.com/LittleBitUA/UltimateFIXDP/issues/14); the owner saw the new sliders, not more) |
| 0.7.22 | The GOG copy of the mod in play: every site is verified against GOG's executable on the build host, and nobody has reported a session on GOG. The DLL with its two copies was not re-checked on Steam either as a separate item. The storeroom view from above ([#25](https://github.com/LittleBitUA/UltimateFIXDP/issues/25)) |
| 0.8.0 | The speed fix for 61..139 frames a second without a limit; quest texts without the lab switch; quests from `.dpquest` files and from mods; DPQuest Studio's map, its "Run in the game", and the program on a second machine; the axis handles for dragging; `MarkerLightFix` ([#28](https://github.com/LittleBitUA/UltimateFIXDP/issues/28)); the `textfix` corrections in the game ([#27](https://github.com/LittleBitUA/UltimateFIXDP/issues/27), [#22](https://github.com/LittleBitUA/UltimateFIXDP/issues/22); they were checked against the real message file on the build host); the settings search; `CharacterWatch`; "Hide York" and "Hide the others"; the download and install path of mod updates from GitHub; the F9 self-update writing the new `lang` and `studio` folders |
| 0.8.1 | Every option of the Experimental tab: lamp light distance, tip time, sun shadow distance, item timers by time, chapter replay balance, event sound fade, thirteen more tick counters. All are off or at the game's value by default |
| 0.8.2 | Walking turned with the fixed scene view; the storeroom view now on by default; the computer's names and temperatures in the frame statistics panel |
| 0.8.5 | The looser recognition of the pillar's texture and its log lines ([#28](https://github.com/LittleBitUA/UltimateFIXDP/issues/28)): the reporter's log shows the texture is still not recognised |
| 0.8.6 | Fire on R2 while L2 is held on Xbox-mode pads of other makers ([#32](https://github.com/LittleBitUA/UltimateFIXDP/issues/32); [04, 1.4](04-fixes-input-world-gameplay.md#14-xinput-fallback)) |
| 0.8.7 | The Xbox 360 look without the PC night tone and with the TV gamma off by default ([05, 13](05-fixes-graphics.md)) |
| 0.8.8 | Generated mipmaps that take the colour from visible pixels only ([#33](https://github.com/LittleBitUA/UltimateFIXDP/issues/33); [05, 18](05-fixes-graphics.md#18-mipmaps-for-textures-without-them)) |
| 0.8.9, 0.8.10 | River water only for the river's own draw, then only in the river's scene, the "always" mode removed ([05, 15](05-fixes-graphics.md#15-river-water)). Neither cured [#33](https://github.com/LittleBitUA/UltimateFIXDP/issues/33) |
| 0.8.11 | The map's pan limit set when the map opens ([#36](https://github.com/LittleBitUA/UltimateFIXDP/issues/36)) |
| 0.8.12 | The pillar drawn by its alpha where the game adds it to the picture ([#28](https://github.com/LittleBitUA/UltimateFIXDP/issues/28)) |
| 0.8.13 | `[Experimental] SteerEase`: the steering limit of the player's car shrinks with speed ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)) |
| 0.8.16 | `[Experimental] CarEngine`, `CarBrakes`: the wheel torques of the player's car, which the game multiplies by the frame delta ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38); [09, 13.9](09-xbox-360-comparison.md)) |
| 0.8.17 | A WinMM device without sticks in slot 0 is passed over for the XInput pad ([#42](https://github.com/LittleBitUA/UltimateFIXDP/issues/42); [04, 1.4](04-fixes-input-world-gameplay.md#14-xinput-fallback)) |
| 0.8.18 | A guard for a collision hit outside its model ([#43](https://github.com/LittleBitUA/UltimateFIXDP/issues/43); [03, 3.4a](03-fixes-stability-timing-saves.md)); the right stick checked against XInput ([#42](https://github.com/LittleBitUA/UltimateFIXDP/issues/42)); `[Experimental] CarGrip` ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)); button names in the menu after the pad ([#44](https://github.com/LittleBitUA/UltimateFIXDP/issues/44)) |
| 0.8.19 | A near plane of its own on foot ([#4](https://github.com/LittleBitUA/UltimateFIXDP/issues/4)); the occlusion shaders read named depth texels ([#34](https://github.com/LittleBitUA/UltimateFIXDP/issues/34)); `[Fixes] MarkerBrightness` ([#28](https://github.com/LittleBitUA/UltimateFIXDP/issues/28)); the message window's wait for a voice logged and `[Experimental] VoiceWaitLimit` ([#24](https://github.com/LittleBitUA/UltimateFIXDP/issues/24)); `[Experimental] TwoSidedModels`, a check ([#19](https://github.com/LittleBitUA/UltimateFIXDP/issues/19)); `[Experimental] SceneFloor` ([#41](https://github.com/LittleBitUA/UltimateFIXDP/issues/41)) |
| 0.8.20 | `[Experimental] SunLightDistance`: the depth pass frustum gets a far value of its own ([#21](https://github.com/LittleBitUA/UltimateFIXDP/issues/21)) |
| 0.8.21 | A guard for the second reader of the collision hit list, FUN_006C88A0 at 006C9463 ([#45](https://github.com/LittleBitUA/UltimateFIXDP/issues/45): polygon 29 of a model with 21; the first guard fired ten times in the same session, on Steam); `[Experimental] SteerRate`: the rate at which the player's steering follows its target, `fmul qword [00775A80h]` at 004DDBF1 ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)). `SceneFloor` ran on the reporter's machine and did not change the spray of #41: that guess is refuted |
| 0.8.22 | `[Input] RightStickCheck`: a switch for the right stick check of 0.8.18 ([04, 1.4](04-fixes-input-world-gameplay.md#14-xinput-fallback)). A player whose Steam Input layout already exchanged the stick's axes got the stick turned by 90 degrees after the update: XInput carried the layout's exchange, WinMM carried it undone by the wrong description, and the mod took XInput. The two cases cannot be told apart from the data.. Not checked in the game |
| 0.8.23 | `[Experimental] CarSetup` ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)): the setup of the boarded car, FUN_00554900, multiplies the record's spring by 0.5 x 1.8, its damper by 3.0 x 4.0 and the hand brake's mass centre offset by 1.1 (floats at 00776F18h, 00776F1Ch, 00776F24h), and both tyre force scales by 15 (00776F10h, 00776F14h); the console (Function_82352AC8) uses 9000 / 400 and 6000 / 9500 as they are, and CARSPEC.PRM on PC still holds 9000 / 400. Mode 1 points the five suspension reads at the mod's floats (2.0, 1/3, 1.0), mode 2 also divides the tyre curve scale by 15 in the wheel hook of `CarGrip`. The console links PhysX 2.6.0 and the port 2.8.1, so the factors may be compensation. Not checked in the game |
| 0.8.24 | `[Experimental] ConsoleBlur` ([05, 13.7](05-fixes-graphics.md#137-the-consoles-blur-depth-of-field-and-soft-focus)): the blurred scene of the composite made as small as the console's (144 rows instead of 0.35 of the scene) and mixed by the console's formula, both read from the console's shaders and a frame capture. The pass was checked as arithmetic against the capture (2.3 to 2.8 levels of 255); the HLSL was not compiled before release. The project owner tried it the same day ("seems to work"). Not confirmed: that the game's s3 is linear-filterable on every card in its float format; how the blur looks in motion (a 144-row copy of a moving scene); cutscenes with their own depth-of-field distances. The bloom's size differs in the same way and is not changed. |
| 0.8.25 | No change of behaviour: the description of the `ConsoleBlur` row says it was tried by the project owner (the blur shows; not compared with the console side by side); the documents of the console comparison ([09, section 14](09-xbox-360-comparison.md#14-the-consoles-own-files-2026-12-19)) went in with it. |
| 0.8.26 | `[Experimental] CarStability` ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38); [09, 13.11](09-xbox-360-comparison.md#1311-a-stability-aid-for-the-car-issue-38)). The reporter tried `CarSetup` of 0.8.23 and found it worse, not better (a body like jelly; with the console's tyre force the car hardly pulls, least of all in reverse), which closes the road of carrying console numbers over: the port's factors do compensate for the newer physics library. The new option leaves the car's numbers alone and acts on the body: before every physics step it compares the body's turn rate with the turn rate of its path and takes off the excess once the slide angle nears 30 degrees (mild) or 15 (strong). The body is reached through the physics library's interface (the turn rate's two slots are deduced from the order of that interface, the game never calls them); the rule is host-tested on a car model. Not checked in the game |
| 0.8.27 | The rule of `CarStability` had a fault ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38); [09, 13.11](09-xbox-360-comparison.md#1311-a-stability-aid-for-the-car-issue-38)): it limited the slide angle's growth in both directions by writing the allowed turn rate, so when the car's path turned faster than its body the rule sped the body up to follow (the reporter's log of 0.8.26: a body turning at 1.2 rad/s sent to 5.3 because its path turned at 6.3; nine of the eighteen logged corrections were of that kind). The reporter found the car worse. Now the rate written always lies between the body's own and zero. The same log is the first measurement of the car: at half its top speed the body turns at up to 2.8 rad/s and the path at 1 to 6 rad/s, with the summed slide under 0.15 rad, so the car does not slide, it pivots. `[Experimental] CarSideGrip` (5 to 100 %) scales the second of the wheel's two tyre curves alone, the sideways one by the interface's order; a line in the log sums up every ten seconds of driving. The body's two turn-rate slots, deduced in 0.8.26, are confirmed by that log (sane rates, no fault). Neither change was run in the game |
| 0.8.28 | The reporter of [#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38) drove a slalom with `CarSideGrip` at 50, 25 and 15 %: at 15 % the car slides, the sudden spins stay at every value (their log: the body's turn rate jumps to 6 to 10 rad/s, the path's to 12 to 15). `[Experimental] CarLog` records the sixteen physics steps around every such jump with each wheel's contact, load, slip and impulses, read through slots the physics library names itself, and once what the game gave the body and wheels ([09, 13.11](09-xbox-360-comparison.md#1311-a-stability-aid-for-the-car-issue-38)). It reads only. The texts of `CarSideGrip` no longer doubt which tyre curve is the sideways one (the library names it), and the tyre hook logs the curves the game hands over. Not run in the game |
| 0.8.29 | The reporter of [#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38) ran the record of 0.8.28 and sent ten spins. In nine of them at least two wheels are in the air before the turn rate jumps (the car rides on its outer pair or on one wheel, or tumbles), and the wheel still touching passes on a sideways force of up to about 240 times its load: a wheel with a twelfth of the car's weight changes the whole car's velocity by 16 units/s in one step ([09, 13.11](09-xbox-360-comparison.md#1311-a-stability-aid-for-the-car-issue-38)). `[Experimental] CarTwoWheelGrip` (levels 1 to 3) lowers the sideways tyre force to 10, 3 or 1 % of the game's while fewer than three wheels carry the car and brings it back over a third of a second; on four wheels nothing changes, and the force is only ever lowered. The ten-second log line now counts the steps by loaded wheels. Not run in the game |
| 0.8.30 | The reporter of [#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38) drove 0.8.29 and sent the log. The two-wheel grip is a slight improvement at its mildest level only, and the ten-second lines say why: in ordinary driving all four wheels carry the car in only 63 to 72 % of the steps, so the rule held the sideways force down in about a third of all steps. Six of his ten new records have the car on two wheels or fewer before the jump, three are hits against something. The game's own driving function lowers the mass centre with the speed (0.006 units per unit/s) and pushes the car down only with the hand brake on ([09, 13.11](09-xbox-360-comparison.md#1311-a-stability-aid-for-the-car-issue-38)). `[Experimental] CarMassCentre` (1 to 3 units below the height the game sets) and `CarDownforce` (a push down of 25, 50 or 100 % of the weight at the top speed, growing with the square of the speed) use the same two library calls. The record now gives each wheel's place in the body and the log the heights the game set. Not run in the game |
| 0.8.31 | The reporter of [#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38) drove 0.8.30 and sent the log. With the mass centre 1 unit lower all four wheels carried the car in 49 % of the steps at speed and with 3 units lower in 14 %, against about 70 % at the game's height; the downforce changed nothing (73 and 62 %). The wheels' places, logged for the first time, put the game's mass centre level with the road at rest and below it at speed ([09, 13.11](09-xbox-360-comparison.md#1311-a-stability-aid-for-the-car-issue-38)). `[Experimental] CarMassCentre` now raises the mass centre by 1 to 3 units instead of lowering it (a value kept from 0.8.30 means the opposite direction now). New `[Experimental] CarTrace`, asked for by the reporter: every call of the car's control as one line of `UltimateFix\car_trace.csv` with the body's place, orientation, velocity and turn rate, every wheel's whole contact record, torques and steer angle, and what the mod's rules did. Not run in the game |
| 0.8.32 | With `[Experimental] SceneFloor` on, every video of the game was black (0.8.19 to 0.8.31; found by the author). The pass now waits for the world as the occlusion does, the option is switched off once in every file that had it on, and its description warns about videos. The mechanism is not found: the fix is the switch-off, the world-only rule is unconfirmed |
| 0.8.33 | The cause of the black videos: a state block does not put the upper shader constants back, and the video's quad needs c254; every pass of the mod now writes vertex and pixel constants back by hand and logs what the block left changed. A replacement texture is loaded with its own smaller levels. `[Graphics] LiveTextures`: a mod's textures follow its switch while the game runs; the author saw it work with a texture pack on 2026-12-22, and it is on by default with its switch on the Mods page. The author also reports the videos fine with SceneFloor on (which build was not noted); the levels of a replacement were not looked at separately |
| 0.8.34 | A smoothing over time was tried and removed the same day (heavy ghosting in the game; [05, section 11](05-fixes-graphics.md#11-antialiasing-fxaa-like-and-smaa)). Three additions, all off by default, released for players to test: `[Debug] FrameProfile` ([03, 10.7](03-fixes-stability-timing-saves.md#107-the-frame-time-breakdown-in-the-log); ran on the project owner's machine); `[Experimental] ConsoleBloom` ([05, 13.8](05-fixes-graphics.md#138-the-consoles-bloom-size); ran on his machine, not compared with the console); `[Experimental] StableShadows` ([#39](https://github.com/LittleBitUA/UltimateFIXDP/issues/39); [05, 8.6](05-fixes-graphics.md#86-experimental-steady-cascades-issue-39); its first version did nothing in the open world, the released one has not been seen in the game) |
| 0.8.35 | "Steady sun shadows" of 0.8.34 did nothing in play: the game's camera has a negative horizontal scale (the picture is a mirror of the world), and the mod's fit refused every such projection, so the game's own fit always ran ([05, section 8.6](05-fixes-graphics.md#86-experimental-steady-cascades-issue-39)). Found statically after the reporter of [#39](https://github.com/LittleBitUA/UltimateFIXDP/issues/39) wrote that nothing changed. The fit now uses the size of the scale, and the log tells apart "no sun shadows drawn", "refused, with the reason and the matrices" and "fitted, with where the game's map and the mod's put the slice". Not seen in the game |
| 0.8.36 | The reporter of [#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38) sent the full trace of 0.8.31 (20,715 steps). Measured: gravity is 100 units/s^2, not 49.8; the body's vertical acceleration is the wheels' summed load over the mass minus gravity over the number of wheels touching, so four wheels carry a quarter of the weight. Read in the physics library: its "adaptive force" divides gravity and added forces by the number of shapes the body touches. `CarDownforce` is rebuilt from that law (each touching wheel carries 1.5, 2 or 3 times its standing load, and the mass centre is raised by the distance the push presses the body down); moving the mass centre alone is ruled out in both directions ([09, the car](09-xbox-360-comparison.md)). Not run in the game |
| 0.8.37 | Two things found without the game. For [#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38): `[Experimental] PhysicsFullWeight` switches the physics library's division of gravity off (its parameter 68, through the library's own object that the game keeps), with the mass centre of every driven car raised by the distance the springs give way; the roll model puts it level with the Medium downforce; why the inner front wheel leaves the road first is read from the trace (the front suspension has less room). For [#41](https://github.com/LittleBitUA/UltimateFIXDP/issues/41): the Director's Cut has one dark effect file under the five names of the shadows' spray and dark pictures for it, where the console has five effects and bright magenta pictures; `[Experimental] ConsoleShadowSpray` rebuilds the console's set from the game's own files ([09, section 14.6](09-xbox-360-comparison.md#146-effects-and-light-textures)). Neither was run in the game |
| 0.8.38 | Multiplayer protocol 9: up to four players through the server, a figure and a car for each, a guarded connection (keys, checks, budgets; not encrypted); the passenger's own camera ([06, section 25](06-multiplayer-and-quest-editor.md#25-the-multiplayer-since-0838)) |
| 0.8.39 | Multiplayer: friendly fire, health bars, races, places, time and weather, administrators; the figures are removed before a level change (a crash at `00718859` / `00718888`) ([06, section 25](06-multiplayer-and-quest-editor.md#25-the-multiplayer-since-0838)) |
| 0.8.40 | Multiplayer: no saving during a session, nor after one that moved the player until a save is loaded ([06, section 25](06-multiplayer-and-quest-editor.md#25-the-multiplayer-since-0838)) |
| 0.8.41 | A test version, not offered as an update. The co-op story, off by default: common scenes, state, places and enemies ([11](11-co-op-story.md)); in every session players stop each other, their torches and a mark for the open menu are shown; a second game window on one computer |
| 0.8.42 | The co-op story in an ordinary release, still off by default: doors, lifts, moved things, loot, barrels and cracks in every game, bosses for who comes late, two players changing one thing at once ([11](11-co-op-story.md)). Made by reading and tested outside the game |
| 1.0.3 | `[Experimental] ClothTiming`, `ScriptFixes`, `RoutineNames`, all off by default (documents 12 and 14); a mod's 3D model and physics file are looked over before the game gets them; `tools/xmd.py` and `tools/xnv.py`. None of it has run in the game. |
| 1.0.2 | DPQuest Studio opened from the game: the game's picture with a free camera, the objects around with the game's own shapes and dragging them (seen in the game, a car and the player's frame too), panes with five arrangements, the game's sounds for quests (a sound heard in the game; stopping it, the list in the properties and a sound inside a quest not yet), a building's floor plan in the Map pane (not seen in the game). Quests: scenes of camera shots and the game's own look (a quest with a scene was played to its end), new goals and time limits (not run). The F10 menu: a Car tab, pins, Ctrl+Z, pages in the search, the co-op switch in the lobby (seen only in preview pictures). Co-op: another player's darts score (not run). Documents 06, 12, 13 |
| 1.0.1 | In the co-op, off by default: another player's darts, fishing line and catch, the first boss led by one game, residents in step, single goods sold once (document 11). `[Experimental] BridgeUnderside` for issue #19, off by default. Nothing of it seen in the game yet. |
| 1.0.0 | The F10 menu drawn anew (seen in the game); 3D resolution, shadows, blur and seven fixes change without a restart; the panels are placed by the player. The co-op, still off by default: a save file of its own, events and skips that wait for everybody, bosses led by one game, the cures for what the first game of two players on two computers showed ([11](11-co-op-story.md)). The co-op part after that game is made by reading and tested outside the game |
| 0.8.3 | The rewritten objective light pillar ([#28](https://github.com/LittleBitUA/UltimateFIXDP/issues/28); [05, 21](05-fixes-graphics.md#21-smaller-items-draw-distance-reflection-bias-the-objectives-light-pillar)) |

All findings behind 0.8.1 are static analysis of the PC and Xbox 360 code ([09](09-xbox-360-comparison.md)). For the chapter replay option one fact is missing that only a run can give: whether the replay flag is already set when the save slot is loaded.

---

## 4. Open player reports

### 4.1 GitHub issue #4: holes in a hotel corridor wall

- **Status.** **Caused by the mod; a fix shipped in 0.7.20 and waits for the reporter's word.**
- **Known.** The reporter sees a hole in a wall of a hotel corridor. The first suspect was the mod's interior visibility bridge. The reporter then established two things: the holes do not appear in a game without the mod, and changing the indoor visibility setting (0, 1, 2) changes nothing. So the mod was the cause and the visibility bridge was not. The cause read from the code is the near plane the mod raises to 20 units (about two metres) against far-texture flicker: a wall beside the camera in a narrow corridor lies in front of that plane and is cut open. Since 0.7.20 the game's own plane is used indoors ([05, section 7](05-fixes-graphics.md#7-near-plane-and-far-texture-flicker)).
- **Missing.** The reporter's confirmation at that spot. Outdoors the plane is still raised, so a wall right beside the camera there could still be cut; no such report exists.
- **Next step.** If the hole is still there on 0.7.20 or later: `[Graphics] NearPlane=10` at that spot tells whether the plane is involved at all, and `[Debug] Bisect` narrows it down otherwise. A plane that follows the nearest geometry was considered and not built ([09, section 13.1](09-xbox-360-comparison.md#131-the-near-plane-and-depth-precision)).

### 4.2 GitHub issue #2: "lighting"

- **Known.** The report, from the tester EliParker, named four things: a DualSense Edge, the prologue fog, the river and "lighting". The first three are done (0.7.4 to 0.7.7, 0.7.17, 0.7.10) and the reply said so. For the lighting, the only material is a screenshot of a hotel room: a dark room and a mirror without the player in it.
- **Missing.** What exactly is wrong in the reporter's view: the darkness, the mirror, or something else; and whether a clean game looks the same there. One known engine fact may be related: the port reads its building list with a wrong byte-order key, which the mod corrects (`HouseListFix`), and that list controls day and night lighting of interiors. Whether it plays a part here is a hypothesis.
- **Next step.** The reporter's answer to the question posted on 2026-11-26. The issue has since been closed on GitHub, after the siren fix of 4.3; the lighting question itself is not settled by that.

### 4.3 Siren / boost with trigger driving (issue #2)

- **Known.** EliParker reported missing shoulder button functions in vehicles, and later named it: with gas and brake on the triggers the siren / boost is gone. The cause was the mod's own (run and hold breath left on the pinned trigger axis); 0.7.21 moves them to L1 and R1. The shoulder brake and gas of 0.7.20 are removed. See [04, section 2.3](04-fixes-input-world-gameplay.md#23-siren--boost-lost-with-trigger-driving).
- **Confirmed.** The reporter on 0.7.21: L1 is the siren / boost, R1 the emergency brake. Closed.

### 4.4 Reddit: a black screen after closing the menu on Windows 11

- **Known.** A Reddit user on 0.7.18 and Windows 11 reports a black screen forever after closing the F10 menu, or the game closing by itself seconds after start. No log was sent.
- **Missing.** `ufx.log` (and `ufx-prev.log`), the crash dump if one was written, and a try on 0.7.19 and with `SafeMode=1`. A reply asking for exactly these was drafted for the project owner to post.
- **Hypothesis, untested.** 0.7.19 fixed an endless device-reset loop that also presents as a picture that never returns (issue #7); whether this report is the same fault is not established, and the self-closing game is not explained by it.
- **Next step.** The log.

### 4.5 GitHub issues #12 to #38

Nineteen issues were opened on 2026-11-26, after the 0.7.19 release; one more followed. Their state with release 0.8.2, in the order of their numbers. "Open" means the issue is open on GitHub; where a change shipped, it stays open until the reporter says whether it helped. None of the changes named here was confirmed in the game by the project owner.

| Issue | What was reported | State |
|---|---|---|
| [#12](https://github.com/LittleBitUA/UltimateFIXDP/issues/12) | F7 in the world should take a set waypoint away instead of moving it | Changed in 0.7.20 ([04, 5.3](04-fixes-input-world-gameplay.md#53-waypoints)). Closed; not confirmed |
| [#13](https://github.com/LittleBitUA/UltimateFIXDP/issues/13) | A resident floating above the ground | Looks like the game's own; not proven. The reporter was asked to look at the same spot without the mod. `[Debug] CharacterWatch` (0.8.0) logs such movement. Open |
| [#14](https://github.com/LittleBitUA/UltimateFIXDP/issues/14) | The performance panel is too large and shows too much | Changed in 0.7.20: both panels can be dragged, sized, made more transparent, and the FPS panel can be one line ([03, 10.6](03-fixes-stability-timing-saves.md#106-the-fps-panel-and-the-frame-statistics-panel)). Closed |
| [#15](https://github.com/LittleBitUA/UltimateFIXDP/issues/15) | The map should default to south up | The setting exists (`[Map] Orientation=2`); the default stays north up by the owner's choice. Closed |
| [#16](https://github.com/LittleBitUA/UltimateFIXDP/issues/16) | Tips of a minigame leave before they can be read | The game's own 2 seconds, the same on the console. `[Experimental] TipTime` since 0.8.1 ([09, 7](09-xbox-360-comparison.md#7-tip-window-life)). Open; not run in the game |
| [#17](https://github.com/LittleBitUA/UltimateFIXDP/issues/17) | A side mission's markers stay after it is cleared | Read from the scripts: the clear events never switch them off; probably by design ([09, 13.5](09-xbox-360-comparison.md#135-a-side-missions-markers-stay-after-it-is-cleared-issue-17)). No change. Closed |
| [#18](https://github.com/LittleBitUA/UltimateFIXDP/issues/18) | The waypoint's distance shows even when it is off the screen | Changed in 0.7.20; `[Waypoint] EdgeLabel=1` brings the old label back. Closed; not confirmed |
| [#19](https://github.com/LittleBitUA/UltimateFIXDP/issues/19) | A bridge can be seen through from underneath | The reporter found console footage with an underside. The cull rule for model parts is the same in both versions (FUN_006E7F00 and Function_825177F8: flag 20000000h = two-sided, otherwise clockwise), and no pass ignores it, so the difference is in the model data. 0.8.19: `[Experimental] TwoSidedModels`, a check that draws every model part two-sided; it showed the road above the deck, not an underside. **Found (2026-12-26, in the game's files):** the bridge is `OFE50511.XMD` (at -19370, 130, -18824) and it has an underside, facing down, with the texture `BRIDGE02_1` (512x256 DXT5, hash 68cf7e2d, used by nothing else). The picture shows crossed girders with a rusty plate painted behind them, but its alpha is zero over a third of it, all of the plate, so the PC cuts it out. `[Experimental] BridgeUnderside` (`src/dxtsolid.h`) loads the picture with full alpha. Whether the console's file has the plate opaque is not known, only that its footage shows a closed deck. Not seen in the game. Open |
| [#20](https://github.com/LittleBitUA/UltimateFIXDP/issues/20) | With the new zoom the map cursor does not reach the edges | Changed in 0.7.20: the pan limit follows the zoom. Closed |
| [#21](https://github.com/LittleBitUA/UltimateFIXDP/issues/21) | A big distant area gets brighter as the camera moves | Second reading (0.8.20): the frustum whose far plane is the sun shadow reach (FUN_006D32E0, `fld [1000.0]` at 006D3440) also decides which objects enter the depth and normal pass (FUN_006D57B0, 006D5CAF), and the opaque shaders take all sun light from that pass. An object beyond the plane gets ambient light only; the plane is measured along the view, so a far hillside flips as the camera turns. Beyond the shadow reach a pixel counts as lit, not shadowed (the earlier note was the wrong way round). `[Experimental] SunLightDistance` gives that plane its own value. Risk: the per-frame part lists (1536 / 2048 entries) may fill up. Open; not confirmed |
| [#22](https://github.com/LittleBitUA/UltimateFIXDP/issues/22) | The titles in a memo do not match the plates they refer to | Corrected by a guarded text correction of the bundled Fix mod, 0.8.0 ([04, 7.2](04-fixes-input-world-gameplay.md#72-text-overlay-and-translator-tools)). Checked against the message file, not seen in the game. Closed |
| [#23](https://github.com/LittleBitUA/UltimateFIXDP/issues/23) | The game acts on Enter while another window is in front | Fixed in 0.7.20 ([04, 1.15](04-fixes-input-world-gameplay.md#115-keys-while-the-game-is-not-in-front-0720)). Closed |
| [#24](https://github.com/LittleBitUA/UltimateFIXDP/issues/24) | York speaks gibberish part way through the third storeroom job | The lines are voiced; their lip data is flat ([09, 13.4](09-xbox-360-comparison.md#134-garbled-speech-in-a-storeroom-job-issue-24)). The message window waits for a line's voice with no limit (0045F5A4), so a voice that never ends holds the talk until the scene is skipped. 0.8.19: the wait is logged, and `[Experimental] VoiceWaitLimit` stops such a voice after that many seconds. Why the voice would not end is unknown (the sound banks were not available). Open; not confirmed |
| [#25](https://github.com/LittleBitUA/UltimateFIXDP/issues/25) | An overhead camera for the part-time jobs, as on the console | The storeroom view from above: 0.7.22 as an option, on by default since 0.8.2 ([09, 5](09-xbox-360-comparison.md#5-the-storeroom-seen-from-above)). Open; not run in the game |
| [#26](https://github.com/LittleBitUA/UltimateFIXDP/issues/26) | The light of street lamps on the pavement shows only from very near | The game's fade distances (200 and 140 units). `LampLightDistance` since 0.8.1, confirmed by the reporter and a normal setting since 0.8.4 ([09, 6](09-xbox-360-comparison.md#6-lamp-light-fade)). Closed |
| [#27](https://github.com/LittleBitUA/UltimateFIXDP/issues/27) | Two typos in English lines | Corrected like #22, 0.8.0. Closed; not seen in the game |
| [#28](https://github.com/LittleBitUA/UltimateFIXDP/issues/28) | The objective's light pillar is one solid colour | `[Fixes] MarkerLightFix`: rewritten in 0.8.3, drawn by its alpha where the game adds it since 0.8.12; the reporter then saw it see-through but white at night, as the unmodded game is. 0.8.19: `[Fixes] MarkerBrightness` scales its colour ([05, 21](05-fixes-graphics.md#21-smaller-items-draw-distance-reflection-bias-the-objectives-light-pillar)). Open; the value that matches the console is not known |
| [#29](https://github.com/LittleBitUA/UltimateFIXDP/issues/29) | The jingle after a racing minigame is cut off | The game's own one-second fade, the same on the console. `[Experimental] EventSoundFade` since 0.8.1 ([09, 11](09-xbox-360-comparison.md#11-event-sound-fade)). Open; not run in the game |
| [#30](https://github.com/LittleBitUA/UltimateFIXDP/issues/30) | Let the infinite handgun be stored in the toolbox | The game's own rule, the same on the console; not patched by the owner's decision ([09, 13.3](09-xbox-360-comparison.md#133-the-toolbox-refuses-two-items-issue-30)). Closed |
| [#31](https://github.com/LittleBitUA/UltimateFIXDP/issues/31) | Two voice lines of a minigame are barely audible | Read from the code and the sound table: the calls for a double and a triple are played by the same function, with the same arguments and the same table volume (80) as the calls for a single and the bull, on PC and on the console alike. So the level is in the recording or its cue in the sound bank, which was not available. No change. Open |
| [#32](https://github.com/LittleBitUA/UltimateFIXDP/issues/32) | R2 does not fire while L2 is held; a black border around the picture | Fixed in 0.8.6 and confirmed by the reporter. The border was SteamOS Game Mode, not the mod. Closed |
| [#33](https://github.com/LittleBitUA/UltimateFIXDP/issues/33) | Light blue patches: road decals, bushes, hair | Closed, confirmed by two reporters on 0.8.16. Four fixes went out on wrong guesses first (mipmap colour 0.8.8, river water 0.8.9 and 0.8.10, a half-pixel constant 0.8.14). The cause was the mod's own pillar fix: after the put-aside pillar was drawn, applying the saved state block did not bring back the shader constants from about 128 up (a reporter's 0.8.16 log: first changed vertex constant 128, pixel constant 129), so the transparent pass lost its fog parameter c252 and drew plain fog colour. Since 0.8.15 `MarkerFlush` copies the constants before and writes them back after |
| [#34](https://github.com/LittleBitUA/UltimateFIXDP/issues/34) | A faint diagonal line across the road that follows the camera | The reporter found it: the mod's ambient occlusion. 0.8.19: the occlusion shaders name the depth texel they read and follow the surface to that texel ([05, 10](05-fixes-graphics.md#10-ambient-occlusion-ssao-and-hbao)). Open; not confirmed |
| [#35](https://github.com/LittleBitUA/UltimateFIXDP/issues/35) | A freeze at one spot of the police station, far worse with the mod | Suspected: textures loading there with mipmaps being built. Asked for the log and a run with `GenerateMips=0`. Open |
| [#36](https://github.com/LittleBitUA/UltimateFIXDP/issues/36) | The map's edges out of reach after a fresh start until the zoom is changed | The mod's own mistake, fixed in 0.8.11 ([04](04-fixes-input-world-gameplay.md)). Open until confirmed |
| [#37](https://github.com/LittleBitUA/UltimateFIXDP/issues/37) | A house whose bathroom mirror does not work, too bright inside | The original game's; not analysed. Open |
| [#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38) | Cars too sensitive at speed, from the keyboard | `[Experimental] SteerEase` since 0.8.13; the speed at which the wheel travels is not slowed yet. The reporter found the car worse at a 30 frame limit and reversing faster there: the wheel torques are multiplied by the frame delta, `CarEngine` / `CarBrakes` since 0.8.16. Open |
| [#41](https://github.com/LittleBitUA/UltimateFIXDP/issues/41) | The shadows bleed dark instead of purple; no dark cloud at death | Effect choice, particle data and blend modes are the same in both versions. Difference found: subtractive particles (REVSUBTRACT one/one, FUN_006D88C0 mode 2) go below zero in the PC's float scene and the composite turns such a pixel black; the console's target stops at 0. Whether these effects are subtractive is in the effect files, which were not available. 0.8.19: `[Experimental] SceneFloor` keeps the scene at zero and above in front of the composite (`SceneFloorPass`). With it on, the game's videos were a black screen in 0.8.19 to 0.8.31 (found by the author by switching options; a frame capture shows the video's quad drawn after the composite with ordinary states, and how the pass reaches its picture is not found). 0.8.32: the pass runs only while the world is active, and a file that has the option on gets it switched off once (`SceneFloorMigrated`); neither is confirmed in the game. Cause found after 0.8.32 (0.8.33): the pass's state block took the 2D rectangle c254 from the video's quad, see section 1 of [05](05-fixes-graphics.md); every pass now writes the shader constants back by hand. The reporter tried it: no change. 0.8.37: the cause is in the data, not in the blending: PC has one dark effect file under the five names `W0SPL008` to `W0SPL012` and dark pictures in `BLOOD_SP08` and `BLOOD_SP07`, the console five effects and bright magenta pictures; `[Experimental] ConsoleShadowSpray` rebuilds the console's seven files from the game's own ([09, section 14.6](09-xbox-360-comparison.md#146-effects-and-light-textures)); not run in the game. The missing death cloud is not explained. Open; not confirmed |
| [#45](https://github.com/LittleBitUA/UltimateFIXDP/issues/45) | A crash at 00417CE9 | A vertex read in FUN_006C88A0 through a hit whose polygon number is outside its collision model (the same stale-hit class as #43, another reader). Guarded in 0.8.21 (`BuildHitPolygonGuard2`). Open; not confirmed |

For the experimental options the project owner has said he will not test them himself: their confirmation has to come from players, and the reporter was asked in the issues to try them.

### 4.6 Closed, but not proven

- **Issue #10** (a wrong texture over the player while choosing a fishing rod): closed as "probably fixed, reopen if not". The explanation (the smoke texture replaced all over the town) is a guess; the reporter has not confirmed.
- **Issue #8** (neon green windows in a house interior): closed as not the mod's; the analysis reads it as the scene's background colour seen through glass. It was **not checked in a game without the mod**. Given issue #4, where the first reading was also "not the mod", that check is worth making.
- **Issue #7** (hang after the device was lost): the timing queries were the one thing the mod left on the device, and the tester confirmed that a reset after locking Windows with the FPS panel on now works. That it was the reporter's cause is likely, not proven. The log now counts reset tries and the references left on the back buffer, which will tell if it recurs.

---

## 5. Research dead ends

Recorded so that nobody walks them again.

### 5.1 Water

- **Forcing the planar reflection onto the river.** The frame's single reflection belongs to another surface; the river turned black.
- **`RiverReflections` / `RiverReflectionMix`.** The reflection pass ran for the river with no visible change. Removed.
- **The special-material slot table (0xA000A0) as the lost water material.** Wrong: the Xbox renderer has no such slots; the table is a Director's Cut addition and the river already uses slot 0.
- **An Xbox reference from the project's own recompilation.** Its water is broken too.

### 5.2 Prologue smoke

- **Skipping the G-buffer smoke volume (`FogFix`).** Nothing visible changes. The option still exists, off, and is not in the menu.
- **A grey copy of the black sheet.** Wrong direction: the console's smoke is dark.
- **Giving the cloud render target an alpha.** Nothing visible changes.
- **The special-material slot for the smoke.** The game then picks a shader that does not read the cloud; hard black edges.
- **An invented cloud overlay in the mod's own shader.** Rejected as not a restoration.
- **The game's own shader pair with a second UV.** Hard black blocks.
- **A shader restoration from the console capture.** Blocked by the missing second UV in the PC vertex data, by the distance sorting of translucent draws, and by the game choosing shader variants by nearby lights.
- **Manual bisection of draws by hand.** Did not converge; replaced by the automatic draw scan.

### 5.3 "All buildings gone" (0.7.13)

- **The theory.** A save from the affected player had the world-streaming bits clear, and the code that clears them during scenes was found. A fix (`SceneStreamFix`) and a manual "bring the buildings back" row were built on that.
- **The truth.** The mod's own `SerialSetThread` stub, present since 0.7.1, took away the world-builder thread's signal before the thread looked. Buildings were built only when that thread happened to run first; the queue filled and the game froze. Fixed in 0.7.14; the streaming-bits theory and its code were removed.
- **Lesson.** A plausible game-side explanation was built while the cause was the mod.

### 5.4 Loading time and the pause map

- **Suspects that were wrong or incomplete.** "All 64 map tiles are loaded on every open."
- **The truth.** The mod's mipmap generation went through D3DX level by level and waited on Present (issue #3). Fixed by building the levels in memory.

### 5.5 Upscalers

Real DLSS, DLAA or XeSS cannot be added: the game is a 32-bit Direct3D 9 program, the SDKs are 64-bit only, and there are no per-object motion vectors. FSR 3 needs the same vectors. RTX Remix needs a fixed-function game, and this one draws everything with its own shaders. API wrappers do not help. An own temporal antialiasing or an FSR 1 upscaler was noted as "later" and never started. The reasoning is in [09, section 14](09-xbox-360-comparison.md#15-why-dlss-fsr-3-and-rtx-remix-are-not-feasible).

### 5.5a Leads of the Xbox 360 comparison that were not built

Recorded in [09, section 13](09-xbox-360-comparison.md#13-findings-without-a-fix): a near plane that follows the depth buffer, the typewriter speed of text (three glyphs per rendered frame on PC), the console's 80-unit margin of the lamp fade, a tip life that grows with the text's length, the fourteenth tick counter site, and the cut items.

### 5.6 A shared story in multiplayer

The player's handle is referenced 8390 times, the simulation is not deterministic, the story is 8919 local script events, and world objects exist only around each machine's own camera. Not feasible; the design shows the other player instead.

### 5.7 Smaller ones

- **"The player moves faster after the QTE."** The QTE handler is one player state and only reads the frame time; a log showed about 60 physics steps a second. Not a cause; the tester later said it was fine.
- **A title-screen shader thought to need porting** turned out to be the game's plain copy shader.
- **A threaded physics loader.** Replacement `PhysXLoader.dll` files exist that run the library's fluids on several threads. On the version this game loads they do so for fluid collision only; rigid bodies, wheels and character controllers stay as they are, and nothing read so far shows the game using the library's fluids. So there is nothing to gain. What share of a frame the physics step takes was never measured.
- **The game's own Xbox pad icons as the default set.** Built, then reverted at the owner's request to the mod's own drawing; the game's atlas is only a fallback.

---

## 6. Ideas rejected by the project owner

| Idea | Why it was rejected |
|---|---|
| Half fixes and invented looks for water or smoke | The rule is "restore, do not add your own". A grey cloud drawn over the smoke looked plausible but was not what the console draws |
| Shipping guesses for the river | Same rule; the fix waited until the cause (the unapplied record) was read from a log |
| The `RiverReflections` experiments | No visible change in the game; removed rather than kept as options |
| A separate "facial expressions" section in the menu | It belongs inside the photo mode page; small features live inside their page |
| The quest editor as more F10 pages | The owner wanted a separate program beside the game in the style of a 3D tool, hence the browser page and, since 0.8.0, DPQuest Studio |
| A patch that lets the toolbox take the infinite handgun (issue #30) | It is the game's own rule, the same on the console, and other code assumes the item is owned |
| The quality presets repeated on the Screen tab | They live on the home page; the same row twice is clutter (removed in 0.8.2) |
| Presenting unchecked findings as working | What nobody has run in the game goes into the Experimental tab, off by default, with a note; it moves out only after a check |
| The red game palette as the editor's default theme | "Not my colour"; light by default, themes in settings |
| The "test for one" mirror button visible to everyone | A developer's test should not sit in a player's menu; it is behind `[Coop] NetTest=1` |
| An internet-wide server list now | It needs a master server somebody hosts; the owner chose "local network and direct address for now" |
| Bundling DXVK and separate helper tools in the release archive | Never tested; the archive holds only the mod |
| A "Wear" button for suits, and a "set" row for suits | Suits are worn as the list scrolls; one row of all suits |
| Dimming the game behind the F10 panel | The brightness jumped between pages, and a picture cannot be judged under a dim layer |
| Before/after comparisons and a themed "case file" look on the website | The owner wants a calm design without gimmicks |
| Many small test rounds | The owner asked for analysis first and one build |
| Naming spoiler characters in public texts | Menu, README and release notes name no character beyond the first two playable ones |

Not rejected, only parked: a "Chapters" page (a library of chapter saves from the backups), enemies in the spawner, ground snapping for dragged quest characters, cutscenes in the quest editor, shared time and weather and a passenger seat in multiplayer.

---

## 7. Open questions about the engine

Facts the project does not have, beyond those already named above.

- **The identity of one playable character kind.** The game has five player kinds; what one of them is in the game's own terms is not established.
- **Where the bloom threshold comes from.** The CPU does not set it; it is probably fixed in a shader blob (hypothesis).
- **The order and meaning of the five layers of the material pass** (FUN_006D6E70). It matters for any fix of translucent draws; it needs a frame capture read layer by layer.
- **Who creates the render target of spot-light shadows.** Not found; probably the flashlight or headlight code (hypothesis).
- **Whether `steam_api.dll` of this build exports the networking interface.** It would allow multiplayer over Steam instead of a raw UDP port; the file was never inspected.
- **Whether two copies of the game can run on one computer.** The game creates three named mutexes the copies would share, and Steam normally refuses a second copy; untested.
- **A passenger state for the player.** None was found in the game; attaching the figure to another seat node is possible, riding as a passenger is not designed.
- **Custom sounds and camera control from a quest step.** Not researched.
- **The pause map's sprite rectangles and the menu's word rectangles** matter for texture translations and are known only for a few words.
- **Which stages have fixed camera areas, and which of them use rails.** Only the first area was looked at in the game. The log lines of `SceneCameras` will tell as players meet them.
- **Whether the chapter replay flag is set when the save slot is loaded.** The difficulty half of `ReplayBalance` depends on it.
- **Why the game switches blending off for the objective's light pillar at close range.** The mod repairs the draw without knowing.
- **What each of the thirteen extra tick counters drives.** They were found by their code pattern, not traced.

---

## 8. Sources in the code

| Topic | Files |
|---|---|
| River water, old smoke shader experiment, `FogFix`, frame capture, draw scan, water diagnostics | `src/d3d/trace.cpp` |
| Smoke sheet, black shape, the `c8c48237` rule, mipmaps, texture replacement | `src/modules/texture_override.cpp`, `src/mipgen.h` |
| Xbox look, tone-map variants, 4-tap filter, smooth bloom, dither | `src/ui/xbox_look.cpp`, `src/modules/ssao.cpp` |
| Post passes, HBAO, RCAS, GPU timers, release before Reset | `src/ui/overlay.cpp`, `src/ui/smaa.cpp`, `src/modules/display.cpp` |
| Far shadow filter | `src/farshadow.h` |
| Soft sun shadows | `src/softshadow.h` |
| Interior visibility bridge, far planes | `src/modules/world_extra.cpp`, `src/modules/world_distance.cpp` |
| Hook groups for `Bisect`, `SafeMode` | `src/main.cpp`, `src/config.cpp` |
| World-builder thread turn (the 0.7.14 fix), navigation guards, weed pool guard | `src/modules/stability.cpp`, `src/modules/crash_guards.cpp` |
| Pad layout, `TriggerDrive`, the figure, the partner, the mission lab | `src/modules/combat_strafe.cpp` |
| Multiplayer | `src/modules/net_coop.cpp`, `src/modules/net_chat.cpp`, `src/ui/net_page.cpp`, `src/modules/cheats.cpp` |
| Quest editor | `src/modules/missions.cpp`, `src/modules/editor_server.cpp`, `src/lab_dsb.h`, `src/modules/text_overlay.cpp`, `editor/index.html` |
| Waypoint and pause map | `src/modules/waypoint.cpp`, `src/modules/map_fix.cpp` |
| Zero-frame menus | `src/modules/small_fixes.cpp`, `src/modules/frame_pacer.cpp`, `src/sites.h` |
| Scene cameras, storeroom view, near plane indoors | `src/modules/freecam.cpp` |
| The Experimental options | `src/modules/experimental.cpp`, `src/stubs.h`, `src/sites.h` |
| Text corrections, the objective's light pillar | `src/modules/text_overlay.cpp`, `src/d3d/trace.cpp` |
| Mod library and updates, quest files, DPQuest Studio | `src/modcheck.h`, `src/modules/mod_update.cpp`, `src/dpquest.h`, `src/modules/missions.cpp`, `studio/` |
| The GOG copy | `tools/gog_map.py`, `tools/gog_apply.py`, `tools/gog_common.py` |
