<div align="center">

<img src="docs/logo-wide.png" width="560" alt="Deadly Premonition UltimateFix"/>

# UltimateFIXDP

**The all-in-one fix for _Deadly Premonition: The Director's Cut_**
<br>
_Універсальний фікс для_ **Deadly Premonition: The Director's Cut**

[![GitHub release](https://img.shields.io/github/v/release/LittleBitUA/UltimateFIXDP?include_prereleases&style=for-the-badge&color=c4192b)](https://github.com/LittleBitUA/UltimateFIXDP/releases)
[![Downloads](https://img.shields.io/github/downloads/LittleBitUA/UltimateFIXDP/total?style=for-the-badge&color=c4192b&label=downloads)](https://github.com/LittleBitUA/UltimateFIXDP/releases)
[![Website](https://img.shields.io/badge/website-ultimatefixdp.github.io-c4192b?style=for-the-badge)](https://ultimatefixdp.github.io/)
[![License](https://img.shields.io/badge/license-MIT-c4192b?style=for-the-badge)](LICENSE)
[![Steam | GOG 1.01b](https://img.shields.io/badge/Steam%20%7C%20GOG-1.01b-c4192b?style=for-the-badge&logo=steam)](https://store.steampowered.com/app/247660/)
[![Made by Little Bit](https://img.shields.io/badge/by-%C2%ABLittle%20Bit%C2%BB-c4192b?style=for-the-badge)](https://t.me/LittleBitUA)

<img src="docs/screenshots/menu-graphics.jpg" width="92%" alt="UltimateFIXDP settings menu in game"/>

<img src="docs/screenshots/photo-emily.jpg" width="92%" alt="A picture made in the mod's photo mode"/>

</div>

---

## 🇬🇧 In English

One DLL in the game folder instead of DPfix, a stability fix, a map fix and a crash fix.
No installer: press **F10** in game and everything is there. The mod also gives the game 4 GB of memory by itself (from the second start).

> **Version 0.8.29.** Most features are tested in game, the rest are marked _experimental_; the Experimental tab holds what is unchecked and off by default. Back up `savedata\dp.sav` first.
> <br>Newest: a new settings panel, interface languages, a mod library and DPQuest Studio — see [What's new](#whats-new-in-080). Earlier versions: [CHANGELOG.md](CHANGELOG.md).

### Features

#### Stability and speed

- 🛡️ **Stability** — the crash after cutscenes, the zero-frame-time freeze, the Alt+Tab hang and the hang after the video device is lost are fixed; a crash handler and a freeze watchdog write a dump if anything still goes wrong
- 🚀 **Low FPS fixed** — on some PCs the game sat at ~45 FPS with an idle GPU; **45 → 180 FPS** in our test
- ⏱️ **60 FPS limit at any refresh rate** — at 144 / 180 Hz the game used to run too fast
- 🏎️ **High FPS physics** — 120–180 FPS with the car, doors, animations and timers at their normal speed; the FPS is unlocked by default
- ⏳ **Shorter loading screens** — the mod builds the missing mipmaps of the game's textures itself in memory; loading screens are several times shorter and the pause map fills in at once
- 💾 **Safe saves** — atomic writes, 60 backups named by episode, chapter and play time, automatic restore of a damaged `dp.sav`

#### Picture

- 🖥️ **Real output resolution** — the picture and the HUD at your monitor's resolution instead of 1280×720, borderless window, no DPI blur
- ✨ **Graphics** — supersampling 1×–3×, horizon-based ambient occlusion (HBAO), SMAA and FXAA, adaptive sharpening (AMD RCAS), wet reflections, 16× anisotropic filtering, sharper shadows, longer draw distance (doors of buildings no longer missing from across the street)
- 📺 **Xbox 360 look** — the console's colour grading and TV gamma on top of the PC picture, and (experimental) the console's depth of field and soft focus
- 🌫️ **No more flickering far textures** — the game's camera wasted depth precision; far roads, roofs and decals no longer fight each other
- 💨 **The prologue's smoke is smoke again** — a dark smoke with grey wisps as on the console instead of a solid black blob (with a texture found by Darkanioid1997)
- 🌊 **The river has water again** — ripples, glints and reflection as on the Xbox 360 instead of a flat blue strip (in its scene by default, everywhere if you choose)

#### Controls and camera

- 🎮 **DualSense** — USB and Bluetooth without Steam Input, **adaptive triggers per weapon and for the car** (gas on R2, brake on L2, each trigger tuned on its own), haptics for driving and shooting, PlayStation button icons
- 📳 **Rumble that works** — the PC port calculated vibration and never sent it to the gamepad
- 🔫 **Aim on L2, shoot on R2** — like a modern shooter, on Xbox pads too; prompts switch between keyboard and gamepad by themselves
- 🖱️ **Camera** — field of view in play, Xbox 360 quick turn, mouse sensitivity and inversion per axis

#### Map, story and residents

- 🗺️ **Full pause map** — all 64 tiles, proper zoom, north up
- 📍 **Waypoints** — F7 sets a mark; the distance in the game's own font and the game's own arrows on the minimap (_arrows are experimental_)
- 📖 **Story and residents** — where the story stands and where to go next, side quests, and the timetable of every resident of Greenvale

#### Photo mode

- 📷 **Camera and picture** — free camera, frozen time, 13 filters with grain, sepia, aberration and letterbox, your own presets, FOV and roll, PNG screenshots with or without the HUD
- 🧍 **A character next to York** — any of Greenvale's 49 residents put into the scene as a still figure: moved and turned by hand, with its own body motion and facial expression; never in a save
- 🎭 **York as you want him** — moved, raised and turned from where he stood; any body motion held on a frame or played; the face composed from named parts (emotion, brows, lids, mouth); all 30 suits in one row, worn as you scroll

#### Cheats, spawner and a partner

- 🧰 **Cheats** — money, time of day, weather, ammunition, god mode, York flies (F3)
- 👥 **Play as** another of the game's own playable characters, with its model and motions, in free play
- 🚗 **Spawner** — any of the game's 16 cars by name in front of York; any item by number and name
- 🌐 **Multiplayer for two** (_experimental_) — your own server or joining by address; the other player is a second York with his name, weapon, shots and car; chat on T
- 🎮 **A partner on the gamepad** (_experimental_) — a first try at local co-op: a second character walks by the gamepad while York keeps the keyboard and mouse

#### Mission editor

- 📝 **Quest editor** (_experimental_) — quests of your own, built in a browser page beside the running game: up to 16 steps (talks with a choice, lines, places to reach, hours to wait), rewards, branches, a map and a flow graph. The texts live in a plain file you can share; the talk runs in the game's own dialogue mode with your text in the game's own font.

#### Mods, updates and tools

- 🧩 **Mod manager** — `UltimateFix\mods\<mod>\`: translations (SWERY Localization Tool files), texture packs, or any game file by its name (`fontwide.xpc`, `mes_all.mes`); order and on/off in F10, each mod with its picture and description — see [Making a mod](#making-a-mod)
- 🖼️ **The texture mod "Fix" by Darkanioid1997 comes with the mod** — the prologue's smoke texture and Greenvale signs from the Xbox 360 version, switched on by itself
- 🔄 **Updates itself** — a new version is offered on the start card; F9 downloads it, replaces the files and restarts the game
- 📊 **Tools** — an FPS panel in the corner you choose, frame statistics panel, built-in profiler, crash dumps and a readable log for support
- 🇺🇦🇬🇧 **Two languages** — Ukrainian and English, switched in the menu

### Engine fixes (RE-based)

Every fix below comes from reverse engineering the game and comparing the PC
port with the Xbox 360 original:

- 🕒 **The "only a reboot helps" slowdown** — the game counted time from
  the Windows uptime counter in single-precision x87 floats, so after days
  without a reboot the frame time lost precision. The mod hands the game a
  counter that starts with the game.
- 🎯 **The 45 FPS mystery** — the game asks Windows about a WinMM gamepad on
  every frame, even with none connected, and on some systems that call takes
  milliseconds. Found with the mod's own profiler; a missing pad is now asked
  about on a background thread, so the game never waits for that answer.
- 🌗 **Day and night inside buildings** — the port reads the building list
  (`HOUSE_LIST`) with a wrong byte-order key: 64 of its 81 entries were misread, so
  interiors had the wrong lighting.
- 💥 **The crash after cutscenes** — an NPC told to walk to waypoint `-1`
  read the navigation table out of bounds. Guarded at the lookup.
- ➗ **The zero-delta freeze** — a frame with zero time divided by zero and
  spun forever. Guarded.
- 🎚️ **Difficulty** — the PC port skips the difficulty screen and stays on
  Easy forever. Normal is the default again, and the choice is yours.
- 📳 **Vibration** — the same event-to-rumble table as on Xbox 360, but the
  PC port never sends it to the device. Restored.
- 🚧 **Draw distance** — booths and vending machines vanished 500 units
  away because of a far plane the Xbox version does not have.
- 🌫️ **Flickering far away** — the play camera's near plane sits at 1.0, so
  the 24-bit depth buffer had almost no precision left in the distance. The
  mod moves it to 20.0: far surfaces stop fighting each other.
- ⚙️ **Above 120 FPS** — 80 timers of the game turned the frame time into
  whole ticks, so above 120 FPS they stood still or ran double. They now share
  whole steps.
- 🧮 **Angles that are not a number** — the angle normalisation hangs the game
  for good on a NaN (`jmp $`). It now returns 0 and logs the caller.
- 🧵 **Why "Windows 98 compatibility mode" helped** — two worker threads of the
  game share data with the main thread without any lock: the world builder
  works while the next frame already updates, and a level change clears the
  residents while the route thread still writes a path into one of them (memory
  damage, or a resident who waits for a route forever). One CPU core hid both.
  The mod makes them wait for each other instead, at full speed.
- 🕹️ **The QTE at high FPS** — the stick-waggle QTE multiplied the stick travel
  by the frame time, so at 180 FPS every A↔D swap counted a third and the QTE
  ran out of time. A swap now counts as at 60 FPS.
- 🧠 **2 GB of memory** — the game is 32-bit and sees only 2 GB; a big render
  scale runs it out. The mod gives `DP.exe` the 4 GB flag by itself (from the
  next start, the original kept as `DP.exe.bak`).
- 🧍 **Residents walking into nowhere** — a failed route lookup moved the
  resident to (0, 0, 0); now the resident stays where it stood.
- 🧰 **"Cannot take items from the toolbox" and the frozen side missions
  list** — a panel that opens starts at zero opacity, and a frame of zero
  length (days of Windows uptime, hundreds of FPS) left it there: the game
  took it for closed. The toolbox fell back to the WEAPONS/ITEMS choice, the
  side missions list and the map's mission view hung on an empty screen. The
  panel now waits for the next frame (`[Fixes] ZeroFrameMenus`; not yet checked
  in the game, `[Debug] ForceZeroFrame` reproduces the bug).
- 🌊 **The river that was a flat blue strip** (0.7.10) —
  on the Xbox 360 the river is grey-teal, covered with moving ripples and
  glints. On PC it is a smooth blue ribbon, as if the water were missing.
  The water itself is there, two things are lost on the way to the screen:
  - **The river's own settings are never applied.** The game's water table
    has an entry named `_river`: reflection 100 %, weight 100 %. The PC port
    draws the river with the values of an object that has no entry at all:
    reflection 0. The game's water shader multiplies the reflection, the
    lighting of the waves and the glints by that number, so all three come
    out as zero and only the river's 4×4 one-colour texture is left. The mod
    hands the river's draws the values of the `_river` entry. Why the port
    does not find the entry by itself is not known yet.
  - **The waves are smaller than a pixel.** The Xbox 360 renders a wave
    texture for each water object; the PC port replaced that with one wave
    map shared by all water, and on the river it repeats so often that the
    waves turn into white noise. The mod draws it 16 times larger. That
    number was picked by eye against Xbox 360 footage, the console's own
    value has not been measured.

  `[Fixes] RiverWater`: on or off, and only in the scene by the river (the
  "always" mode is gone since 0.8.10); switched in the F10 menu at once.
  Checked in the game at the river; other water (the lake, puddles,
  interiors) has not been compared yet.

- 💨 **The black blob in the prologue** (0.7.17) — on the console the smoke by
  the door is a sheet multiplied by a mask, so it is wispy with soft edges. The
  PC port draws the sheet and the mask as two separate black sheets, and they
  add up to a solid blob with the sheet's straight rim showing; a solid black
  shape behind the door, hidden in the console's dense smoke, sticks out too.
  The mod makes the smoke sheet again from the game's own (thinner, with a soft
  rim), hides that shape while the prologue is loaded, and the bundled Fix mod
  brings the grey smoke texture of the Xbox 360 version. Checked in the game.
- ⏳ **Loading screens** (0.7.18) — the game stores most world textures
  without mipmaps, which makes far surfaces shimmer, so the mod makes them at
  load. Done through the system's D3DX library that went level by level through
  the video card, and each step waited for the frame on screen: most of a
  loading screen at 60 Hz. The mod now builds the levels itself in memory and
  hands the texture over once.
- 🔁 **The endless device reset** (0.7.19) — when the video device is lost the
  game resets it and, if the reset is refused, tries again every 50 ms forever.
  Anything left on the device makes it refuse; the mod left its timing queries
  there. They are released before every reset now.
- 🧭 **A second navigation lookup without bounds** (0.7.19) — besides the one
  CrashFix found, another function of the navigation table reads a node by
  its number unchecked, and the game's character code asks it for node FFFFh
  ("none"). Guarded the same way; found from a player's crash dump.

### What's new in 0.8.29

- **Grip on two wheels** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)), a new row on the Experimental tab (Mild, Medium, Strong). The player who reports on the car's handling drove with the record of 0.8.28 on and sent ten spins, step by step. They guessed right: before nine of the ten the car is not on its wheels. It rides on the outer pair or on a single wheel, or is in the air, and the wheel that still touches the road passes on a sideways force far beyond its load, up to about 240 times it. In one record a wheel carrying a twelfth of the car's weight and then more of it turned the whole car's direction of travel by 24 degrees in a twentieth of a second. On four wheels that same grip is simply the game's handling, so the new row leaves it alone there: only while fewer than three wheels carry the car does it lower the sideways force of the tyres (to 10, 3 or 1 % of the game's), and it brings the force back over a third of a second once the car is down again, so a wheel does not grab the moment it lands. The force is only ever lowered. Not checked in the game yet; by the record's numbers Medium and Strong are the ones that should be felt.
- With that row or the car record on, the log's ten-second line about the car also counts in how many physics steps four, three, two, one and no wheels carried it.
- 0.8.28: **A record of the car around a spin** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)), the row "Car record in the log" on the Experimental tab: the sixteen physics steps around a sudden spin go into the log with every wheel's contact, load and slip. It changes nothing in the game. Run by a player; its ten records are what the new row is built on.
- 0.8.28: With the record on, the log also notes once what the game gives the car's body and wheels (mass, damping, the limit of the turn rate, the suspension), and with a tyre grip row in use the tyre curves as the game hands them to the library.
- 0.8.28: The "Sideways tyre grip" row's description no longer says the two tyre curves might be the wrong way round: the physics library names its own functions, and the one this row scales is the sideways one.
- 0.8.27: **The car stability aid of 0.8.26 had a fault** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)): when the car's path turned faster than its body, the rule sped the body up to follow, so it could spin the car instead of holding it. The player who tried it found the car worse, and their log shows why. Now the rule can only take rotation off the body. If you turned "Car stability aid" on in 0.8.26, update.
- 0.8.27: **Sideways tyre grip**, a new row on the Experimental tab. The same log is the first measurement of this car, and it shows a car that does not slide at all: its path turns as fast as its body or faster, so it pivots like a toy. The port multiplies the tyre force by 15 against the console's number; the new row lowers the sideways force alone (try 50, 25, 15), so the pull and the brakes keep their grip. Not checked in the game yet.
- 0.8.26: **A stability aid for your car** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)), a new row on the Experimental tab, "Car stability aid" (Off, Mild, Strong). The player who reported the handling tried the Xbox 360 car setup of 0.8.23 and found it worse, so carrying the console's numbers over is a dead end. The new option leaves steering, engine, tyres and suspension as the game has them and watches the car itself instead: before every physics step it compares how fast the body turns with how fast the car's path turns. While the two agree, nothing is done; when the body starts to come round much faster than the path (a spin on a bump or in a sharp move), the extra turn is taken off and the slide is held near 30 degrees (Mild) or 15 (Strong). Off at low speed. The rule is tested on a car model; it has not been driven in the game yet.
- 0.8.25: **Console blur, after the first try**: the author ran it and the blur shows, so the row's description in the menu no longer says "not checked" (it still has not been compared with the console side by side, and stays on the Experimental tab). Nothing else changes in the game. The research behind it is now written up: [the Xbox 360 comparison, section 14](docs/technical/09-xbox-360-comparison.md#14-the-consoles-own-files-2026-12-19).
- 0.8.24: **The console's blur: depth of field and soft focus** (asked for by players): the game mixes the sharp picture with a blurred copy of it, more far away and up close and a little everywhere. Comparing the Xbox 360's shaders and a frame of it with the PC game showed why the blur is nearly gone on PC: the copy is soft only because it is small, 256x144 on the console at any resolution, while on PC it grows with the 3D resolution (448x252 at 1280x720, 1344x756 at 4K). A new row on the Experimental tab, "Console blur", makes a copy of the console's size and mixes it by the console's formula; it works with or without the Xbox 360 look. Tried by the author (the blur shows); not yet compared with the console side by side. The whole comparison is written up in [the Xbox 360 comparison, section 14](docs/technical/09-xbox-360-comparison.md#14-the-consoles-own-files-2026-12-19).
- 0.8.23: **The car you drive, set up as on the Xbox 360** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)): comparing the car code of the two versions showed that the port multiplies the suspension spring by 0.9, the damper by 12 and the tyre force by 15, while the car's numbers in the game files are still the console's. A new row on the Experimental tab, "Car setup", takes those factors out: the suspension alone, or the suspension and the tyres (the second is a test). Not checked in the game yet.
- 0.8.22: **The right stick turned by 90 degrees after an update** (a player's report): since 0.8.18 the mod corrects the right stick of an Xbox pad when Windows describes its axes wrongly, which mostly happens with the game started through Steam. Players who had already corrected the stick with a Steam Input layout got it turned twice. There is a switch for it now, "Correct the right stick's axes" (F10, Controls): turn it off to keep your Steam layout, or leave it on and put the default layout back in Steam. Not checked in the game yet.
- 0.8.21: **A crash in the collision code** ([#45](https://github.com/LittleBitUA/UltimateFIXDP/issues/45)): the same fault as in 0.8.18's fix, in a second place that reads the same list: a collision hit named a polygon its model does not have. That place is guarded too now. In the same player's session the first guard had already caught such hits ten times, so it does its job. Built from the crash dump; not checked in the game yet.
- 0.8.21: **Steering speed of your car** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)), a new option on the Experimental tab: the game swings the wheels from straight to full lock in about 0.2 seconds, which on a keyboard makes the car jerk and slide at speed. A lower number turns the wheel more gently (try 40 to 60). Not checked in the game yet.
- 0.8.20: **A far hillside that turns dark and bright as the camera turns** ([#21](https://github.com/LittleBitUA/UltimateFIXDP/issues/21)): the game gives the sun's light only to objects within 1000 units along the view; beyond that an object is drawn with ambient light alone. A new option on the Experimental tab, "Sun light distance", moves that limit (try 5000). Off by default; worked out from the code, not checked in the game yet.
- 0.8.19: **Holes in walls beside the camera, outdoors** ([#4](https://github.com/LittleBitUA/UltimateFIXDP/issues/4)): on foot the camera's near plane now has a value of its own (2.5), so a wall York walks along is no longer cut open; behind the wheel the far value stays. New row "Near plane on foot". The price is a little more far flicker on foot. Not checked in the game yet.
- 0.8.19: **A diagonal line from the ambient occlusion** ([#34](https://github.com/LittleBitUA/UltimateFIXDP/issues/34)): the occlusion shaders left it to rounding which depth pixel they read, and on a road seen at a low angle they shaded the road itself. Both repaired from reading the shader; not checked in the game yet.
- 0.8.19: **Brightness of the objective's light pillar** ([#28](https://github.com/LittleBitUA/UltimateFIXDP/issues/28)): a new row under "Objective light pillar". At night the game burns the pillar to white; lower the number until it is green again. Not checked in the game yet.
- 0.8.19: **A talk stuck on a line whose voice never ends** ([#24](https://github.com/LittleBitUA/UltimateFIXDP/issues/24), York's mumbling in the third storeroom job): the wait is now written to the log, and a new option on the Experimental tab stops such a voice after a number of seconds. Off by default; not checked in the game yet.
- 0.8.19: **The shadows' black spray** ([#41](https://github.com/LittleBitUA/UltimateFIXDP/issues/41)): on the console it is purple. A likely cause from the code: effects that take light away push the PC picture below zero, where the console stops at zero. A new option on the Experimental tab, "Dark particles as on the console", stops it at zero too. Off by default; not checked in the game yet.
- 0.8.19: **A check for the bridge without an underside** ([#19](https://github.com/LittleBitUA/UltimateFIXDP/issues/19)): an option on the Experimental tab draws every model from both sides, to tell whether the underside is there. For testing only.
- 0.8.18: **a crash after leaving a house** ([#43](https://github.com/LittleBitUA/UltimateFIXDP/issues/43)): the game looked up a ground polygon that the collision model does not have and read outside it. Such a hit is now passed over. Built from a player's crash dump; not checked in the game yet.
- 0.8.18: **York cut open while fishing**: the mod moves the camera's near plane away for a steadier far picture, and where the camera stands right beside York and looks past him, his face was sliced. The plane now also stays close whenever York is close to the camera. Not checked in the game yet.
- 0.8.18: **tyre grip of your car** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)), a third option on the Experimental tab next to engine pull and brake force: more grip, and the car slides and spins less. Not checked in the game yet.
- 0.8.18: **Xbox button names in the settings** ([#44](https://github.com/LittleBitUA/UltimateFIXDP/issues/44)): the texts said L1, L2, R1, R2 whatever the pad. They now say LB, RB, LT, RT on an Xbox pad and the PlayStation names on a Sony one.
- 0.8.18: **right stick with the axes exchanged** when the game is started through Steam ([#42](https://github.com/LittleBitUA/UltimateFIXDP/issues/42)): the stick is checked against XInput and read from it when Windows describes its axes wrongly. Not checked in the game yet.
- 0.8.17: **a gamepad that Windows also lists as a device without sticks** ([#42](https://github.com/LittleBitUA/UltimateFIXDP/issues/42)). Some pads in the Xbox mode (an 8BitDo Ultimate 2C in the report) appear in the old Windows joystick list as a device with no axes at all. The game took that device for the gamepad: the button prompts showed, no button worked and the menu scrolled on its own. Such a device is no longer taken for a gamepad, and the pad is read through XInput instead. Not checked in the game yet.
- The light blue patches ([#33](https://github.com/LittleBitUA/UltimateFIXDP/issues/33)) are gone since 0.8.15, confirmed by two players.
- 0.8.16: **engine pull and brake force of your car** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)), two new options on the Experimental tab. The game multiplies the pull and the brake force of the wheels by the frame time, so at 60 frames a second the car has half the pull and half the brakes it has at 30, the console's rate (a player measured it: reversing at a 30 frame limit matches the console, at 60 it is slower). Both can now be set in percent of what the game gives: 100 is the game, 200 at 60 frames is the console's car. Not checked in the game yet.
- 0.8.15: **light blue patches, another attempt** ([#33](https://github.com/LittleBitUA/UltimateFIXDP/issues/33)). 0.8.14 did not cure them. Every log with the patches has one thing in common: the mod's fix for the objective's light pillar had redrawn a pillar in that frame. After that redraw the shader constants are now written back one by one, and the log records whether anything had been left changed. Not checked in the game yet. Until it is confirmed: switching "Objective light pillar" off (F10 → Graphics → Light and shadows, `[Fixes] MarkerLightFix=0`) should remove the patches.
- 0.8.14: a first attempt at the light blue patches ([#33](https://github.com/LittleBitUA/UltimateFIXDP/issues/33)) that did not cure them. With the picture drawn at the screen's own size (render scale 100 %), a correction meant for the 2D interface also overwrote a number of the 3D scene's shaders, and some surfaces came out as flat fog colour. The correction now touches only what really is the interface's value. Not checked in the game yet.
- **A freeze where the game reloads textures** ([#35](https://github.com/LittleBitUA/UltimateFIXDP/issues/35)): the smaller copies of textures were built again every time the game reloaded the same textures (438 of them every few seconds at one corner of the police station). They are now kept and reused. Not checked in the game yet.
- 0.8.13: **steering that eases off with speed** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)), a new option on the Experimental tab, off by default: the faster the car goes, the less the wheels may turn, so the car is less twitchy at speed, most of all from the keyboard. Not checked in the game yet.
- 0.8.12: **the objective's light pillar, closer to the console** ([#28](https://github.com/LittleBitUA/UltimateFIXDP/issues/28)): where the game adds the pillar to the picture, its light bands burnt out to white. It is now drawn by its own transparency, as a frame from a player's console video shows it. The log also records how the game blends the pillar. Not checked in the game yet.
- 0.8.11: **the map's edges at once** ([#36](https://github.com/LittleBitUA/UltimateFIXDP/issues/36)): a map that opens zoomed out did not let the cursor reach the edges until the zoom was changed. Found in the mod's own code; not checked in the game yet.
- 0.8.10: **river water: the "Always" mode is gone.** The setting is now a plain switch and works only in the scene by the river, where the fix is needed. "Always" was what turned puddles, road markings and hair light blue ([#33](https://github.com/LittleBitUA/UltimateFIXDP/issues/33)); an ini that had it now gets the river's scene only.
- 0.8.9: **light blue patches on roads, light blue hair** ([#33](https://github.com/LittleBitUA/UltimateFIXDP/issues/33)), the real cause. With "River water as on the Xbox 360" set to "Always", the mod gave the river's look to everything the game draws with the same family of shaders: puddles and wet patches on the asphalt, road markings, hair. Found from a player's log. The river's look now goes only to the river itself. Not checked in the game yet.
- 0.8.8: generated smaller copies of textures take their colour only from the visible parts of a texture. This was thought to be the cause of #33 and was not; it stays as a correction of its own.
- 0.8.7: **Xbox 360 look, corrected against the console.** The console's final shader was read from a captured frame of the console version: the PC shader's bluish-grey night tone, which the console lacks, is dropped with the look on, and the TV gamma is off by default. Not checked in the game yet.
- 0.8.6: **fire on R2 while aiming with L2** ([#32](https://github.com/LittleBitUA/UltimateFIXDP/issues/32)) on gamepads of other makers that work in the Xbox mode (Logitech, 8BitDo, PowerA, Razer and others). Not checked in the game yet.
- 0.8.5: **the objective's light pillar** ([#28](https://github.com/LittleBitUA/UltimateFIXDP/issues/28)): the fix of 0.8.3 did nothing on the reporter's computer and his log did not say why. The pillar's texture is now recognised more loosely, and the log records what the fix sees (lines starting with `marker:`). Still not confirmed.
- 0.8.4: **lamp light from farther away** ([#26](https://github.com/LittleBitUA/UltimateFIXDP/issues/26)) is out of the Experimental tab: a player confirmed it in the game. The light of street lamps now reaches twice as far by default; the setting is in F10 → Graphics → Light and shadows.
- 0.8.3: **the objective's light pillar, second try** ([#28](https://github.com/LittleBitUA/UltimateFIXDP/issues/28)). The fix of 0.8.0 blended the wrong part of the model. The mod now takes the pillar out of the solid objects and draws it half transparent. Not checked in the game yet.

### What's new in 0.8.2

![The Xbox 360 scene camera on PC](docs/screenshots/scene-camera-prologue.jpg)

- **The Xbox 360 scene cameras are on for everyone.** In some places of the stages (the first one is on the forest path of the prologue) the camera becomes a fixed view of York from above or from the side, as on the Xbox 360. Confirmed in the game. Walking now turns with the view ("stick up" walks up the screen); that part is not checked yet. To turn the cameras off: `[World] SceneCameras=0` in `UltimateFix.ini`.
- **Milk Barn storeroom seen from above** ([#25](https://github.com/LittleBitUA/UltimateFIXDP/issues/25)) is on by default too (`[World] WarehouseTopView=0` turns it off). Not checked in the game yet.
- **The frame statistics panel names your computer:** processor, video card, memory, and temperatures where they can be read (the video card on NVIDIA; the processor only while the Core Temp program runs, since Windows does not give it to ordinary programs).
- The quality presets are on the home page only; the Screen tab no longer repeats them.

### Screenshots

<table>
<tr>
<td><img src="docs/screenshots/menu-controls.jpg" alt="Controls page"/></td>
<td><img src="docs/screenshots/menu-world.jpg" alt="Game and world page"/></td>
</tr>
<tr>
<td><img src="docs/screenshots/menu-fixes.jpg" alt="Fixes page"/></td>
<td><img src="docs/screenshots/menu-about.jpg" alt="About page"/></td>
</tr>
</table>

### Standing on the shoulders of

The code is our own (MIT). The ideas, facts and addresses came from earlier community work:

| Project | Author | What we learned from it |
|---|---|---|
| **[ZachFix](https://github.com/h714je/ZachFix)** | h714je | Research of the port, many ideas |
| **[DPfix](https://github.com/PeterTh/dpfix)** | Peter "Durante" Thoman | Resolution, shadows, texture replacement |
| **[DPStabilityFix](https://github.com/Cesario67/DeadlyPremonitionFix)** | Cesario67 | Saves, timing, DualSense layout |
| **[CrashFix](https://github.com/Behelit09/DeadlyPremonition-CrashFix)** · **[MapFix](https://github.com/Behelit09/Deadly-Premonition-The-Director-s-Cut-MapFix)** · **[FreeCam](https://github.com/Behelit09/DeadlyPremonition-FreeCam)** | Behelit09 | Navigation crash, the full map, free camera |
| **[DPRecomp](https://github.com/LittleBitUA/DPRecomp)** | «Little Bit» | Our Xbox 360 recompilation: the reference the PC port is compared with |
| **[Kenney Input Prompts](https://kenney.nl/assets/input-prompts)** | Kenney | Gamepad button icons (CC0) |
| **Fix** (texture mod, shipped with the mod) | Darkanioid1997 | The smoke texture of the prologue and the Greenvale signs, from the Xbox 360 version; the finding that the PC port uses a black texture for the smoke |
| **[AMD FidelityFX FSR 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR)** | AMD | The RCAS formula of the adaptive sharpening, written in our own HLSL (MIT) |

🧪 **Testers:** **Gold flin**, **Tree Fan** and **EliParker**. Thank you for playing the unfinished builds and reporting everything that broke.

### 🤖 Who did what: Claude and Dmytro

Someone wrote to us: *"Claude, fix Deadly Premonition, make no mistakes."* So here it is, honestly.

**Claude** (Anthropic's AI model, working in Claude Code):
- wrote the mod's code: the patches and assembly stubs, the F10 menu, the updater, the checks that compare every patch with the real `DP.exe`. Every commit in this repository is co-authored by Claude;
- read the decompiled game code and the bytes of `DP.exe`, looked for the causes of the bugs and the addresses to fix them at, and carried ideas from the projects above over into our own code;
- wrote the README, the release notes and the website, and packed the test builds and the releases;
- **cannot run the game.** Claude has never seen a frame of it live: everything was written blind, from code, logs and screenshots;
- **made mistakes.** A test build with the wrong DLL inside, a key that clashed with another feature, fixes that took several tries. A person caught each of them in game.

**Dmytro Bidlov** («Little Bit»):
- came up with the project and decides what it is: what gets fixed first, what goes in and what is cut, the MIT license, the rule "our own code only", how the menu and the site look;
- played every test build on Windows and sent back logs, screenshots, saves and shader dumps. Without that, nobody would know that any of this works;
- made [DPRecomp](https://github.com/LittleBitUA/DPRecomp), the Xbox 360 recompilation the PC port is compared with, and the SWERY Localization Tool, and is making the Ukrainian translation this mod was built to carry;
- decides on every release; nothing is published without a check.

What we hold to: *"tested in game"* in this README means a person tested it in game. Everything else is marked _experimental_.

### Installation

1. Back up `savedata\dp.sav`
2. Download the latest version from [Releases](https://github.com/LittleBitUA/UltimateFIXDP/releases)
3. Copy `X3DAudio1_7.dll` and the `UltimateFix` folder into the game folder (next to `DP.exe`)
4. Start the game and press **F10**

> **Requirements:** version 1.01b of the game from Steam or GOG. Other builds are detected and the mod stays inactive. On GOG see [GOG version](#gog-version).
> <br>**DualSense:** turn off Steam Input for the game (Properties → Controller).
> <br>**Do not combine** with DPfix, ZachFix or DPStabilityFix: UltimateFIXDP replaces them.
> <br>**Coming from DP1 Launcher?** This is its successor: remove DPfix (`d3d9.dll`, `DPfix.ini`) first.
> <br>**Linux / Steam Deck (Proton):** players report it works, the F10 menu included. Use **GE-Proton**: with Valve's Proton the game's videos do not play (a matter of the game under Proton, not of the mod). If F10 does nothing, add to the game's launch options: `WINEDLLOVERRIDES="x3daudio1_7=n,b" %command%`.

The release archive holds only the mod: `X3DAudio1_7.dll`, the `UltimateFix` folder and a short `README_UA.txt`. The source code is this repository. Newer versions: the mod asks GitHub at the start and offers **F9** to update itself (`[Menu] CheckUpdates=0` turns that off).

To uninstall, delete `X3DAudio1_7.dll` (and, for the 4 GB flag, put `DP.exe.bak` back as `DP.exe` or let Steam or GOG Galaxy verify the files).

### GOG version

Supported since **0.7.22**. It is the same download as for Steam: the mod looks at `DP.exe` and picks what fits it.

> **New and not played through yet.** Every place the mod changes has been checked against GOG's `DP.exe` on a computer, but the mod has not been tested in the game on GOG. Back up `savedata\dp.sav` first.

- **Install** as above: the files go into the GOG game folder, next to `DP.exe`. Then press **F10**.
- **It worked** when `UltimateFix\ufx.log` says `DP.exe 1.01b (GOG) recognised` and ends the start with `startup finished`.
- **Launcher:** as on Steam, the mod puts a quick start in place of `DPLauncher.exe` and keeps the original as `DPLauncher_original.exe`. Hold **Shift** while starting to open it; `[General] ReplaceLauncher=0` in `UltimateFix.ini` leaves it alone.
- **Repairing the game** in GOG Galaxy restores the original files; the mod does its 4 GB flag and quick start again at the next start.
- **Something fails?** Open an [issue](https://github.com/LittleBitUA/UltimateFIXDP/issues), say that it is the GOG version, and attach `UltimateFix\ufx.log` (and a `.dmp` file if there is one).

### Keys

| Key | Action |
|---|---|
| **F10** | Settings menu |
| **View + Menu** (DualSense: **Create + Options**) | Settings menu on a gamepad: the D-pad or left stick moves, A / Cross picks, B / Circle closes, LB / RB the section, LT / RT a screen of rows, Y / Triangle the default, R3 the whole description, X / Square a mod's folder on the Mods page, elsewhere the restart while settings wait for one, L3 held on the photo mode page the picture without the menu (`[Menu] PadControl`) |
| **F7** | Set a waypoint (on the pause map or in the world) · **Shift+F7** removes it · **Ctrl+F7** to the game's objective |
| **Shift+S** | Quick turn (on a pad: the Xbox 360 combination) |
| **F6** | Photo mode |
| **F5** / **F4** | Free camera only / hide the HUD in photo mode |
| **F11** | Screenshot (PNG, without the menu) |
| **F9** | Profiler (writes a profile to the log) |

### Making a mod

A mod is a folder in `UltimateFix\mods\` (next to `DP.exe`). F10 → Mods lists every mod with its picture, name, version and author; the selected one gets a card with the picture at 350×350 (at 1080p), what the mod brings and its whole description. What a mod folder can hold:

| File or folder | What it is |
|---|---|
| `text\` | a translation: `mes_all.json` and `glyphmap.json` of the SWERY Localization Tool, `*.txt` corrections |
| `textures\` | texture replacements `<hash>.dds` or `.png` (the hashes come from `[Debug] DumpTextures=1`) |
| game files | right in the folder by their name (`fontwide.xpc`, `mes_all.mes`, `FONTWIDE.DDS` for the picture inside an XPC) or by the game's path (`UPDATA\...`) |
| `mod.txt` | `Name: …`, `Author: …`, `Version: …`, `Description: …` (or `mod.ini`, `info.txt`; the Ukrainian keys work too); `\n` in the description starts a new line |
| `description.txt` | a longer description: the whole text of the file with its line breaks, up to 1023 characters (or `опис.txt`; UTF-8, UTF-16 or ANSI); it wins over `Description:` |
| `cover.png` | the mod's picture: a square, **350×350** recommended, PNG or JPG (`cover.jpg`, `preview.png`, `preview.jpg`, `image.png` work too); a picture that is not square is cropped to its middle |

**A picture and a description, step by step:**
1. Make a square picture, **350×350 pixels** (bigger works too: the mod scales it down; a picture that is not square is cropped to its middle, never stretched). PNG or JPG; a PNG may have transparency. The corners are rounded by the menu, so draw the picture with square corners.
2. Name it `cover.png` (or `cover.jpg`) and put it right in the mod's folder, next to `mod.txt`, not in `textures\`.
3. Write `mod.txt` (UTF-8):
   ```
   Name: Ukrainian translation
   Author: Little Bit
   Version: 1.2
   Description: The whole game in Ukrainian.\nMenus, letters and subtitles included.
   ```
   For a longer text with paragraphs, put it in `description.txt` instead (it wins over `Description:`; up to 1023 characters).
4. Restart the game: the mods are read at start. F10 → Mods shows the picture in the list and at 350×350 in the card (at 1080p; smaller on a smaller window). The log says `mods: <folder>: cover cover.png found`.

None of these files is ever taken for a game file. For example:

```
UltimateFix\mods\Ukrainian\
  mod.txt            Name: Ukrainian translation / Author: Little Bit / Version: 1.0
  description.txt
  cover.png          350×350
  text\mes_all.json
  text\glyphmap.json
```

### If something goes wrong

- `UltimateFix\ufx.log` says for every fix whether it is active or skipped, and why
- Every feature can be switched off in F10 or in `UltimateFix.ini`; `[Debug] SafeMode=1` starts with fewer hooks
- Report problems with `ufx.log` and the `crash_*.dmp` / `hang_*.dmp` file, if there is one
- After an update, an old `UltimateFix.ini` keeps old values (a few old defaults are updated by the mod itself): delete it to get all the new defaults

### Development

Technical documentation: [docs/technical/](docs/technical/). The newest one is [the comparison with the Xbox 360 build](docs/technical/09-xbox-360-comparison.md): what differs from the console, what the mod changes, and what is still unchecked. Its section 14 (December 2026) compares the console's own data files with the PC ones: the picture table (the same on both, read by `tools/screenpea.py`), the scripts (the same but for three bytes), the console's final shader in full, and why the console picture is blurrier. The same story for players is on the site: [How it was fixed](https://ultimatefixdp.github.io/analysis.html).

```bash
make                                  # build/X3DAudio1_7.dll
make test DPEXE=/path/to/DP.exe       # checks every patch site against a real DP.exe
```

Stack: **freestanding C++17** (mingw-w64 i686, no C runtime; imports only `kernel32`, `user32`, `gdi32`),
a proxy `X3DAudio1_7.dll` that passes audio calls on to the real library and patches the game in memory.
Every patch checks the game's bytes first: if they differ, only that patch switches itself off.

---

## 🇺🇦 Українською

Одна DLL у теці гри замість DPfix, фіксу стабільності, фіксу мапи й фіксу вильотів.
Без інсталятора: натисніть **F10** у грі, і все там. Мод також сам дає грі 4 ГБ пам'яті (з другого запуску).

> **Версія 0.8.29.** Більшість функцій перевірено в грі, решту позначено як _експериментальні_; у вкладці «Експериментальне» зібрано неперевірене, типово вимкнене. Спершу зробіть копію `savedata\dp.sav`.
> <br>Найновіше: нова панель налаштувань, мови інтерфейсу, бібліотека модів і DPQuest Studio — див. [Що нового](#що-нового-в-080). Попередні версії: [CHANGELOG_UA.md](CHANGELOG_UA.md).

### Можливості

#### Стабільність і швидкість

- 🛡️ **Стабільність** — виправлено виліт після катсцен, зависання на нульовому кадрі, зависання після Alt+Tab і після втрати відеопристрою; обробник вильотів і сторож зависань пишуть дамп, якщо щось усе ж трапиться
- 🚀 **Виправлено низький FPS** — на деяких ПК гра трималась на ~45 FPS при вільній відеокарті; у нашому тесті **45 → 180 FPS**
- ⏱️ **Ліміт 60 FPS на будь-якій частоті екрана** — на 144 / 180 Гц гра раніше бігла надто швидко
- 🏎️ **Фізика на високому FPS** — 120–180 FPS, а машина, двері, анімації й таймери йдуть з нормальною швидкістю; FPS типово розблоковано
- ⏳ **Коротші екрани завантаження** — мод сам будує в пам'яті міпмапи, яких бракує текстурам гри; екрани завантаження в кілька разів коротші, а мапа паузи з'являється одразу
- 💾 **Надійні збереження** — атомарний запис, 60 резервних копій із підписом (епізод, розділ, час гри), автоматичне відновлення пошкодженого `dp.sav`

#### Картинка

- 🖥️ **Справжня вихідна роздільність** — картинка й HUD у роздільності монітора, а не 1280×720, вікно без рамки, без розмиття від масштабування Windows
- ✨ **Графіка** — суперсемплінг 1×–3×, затінення по горизонту (HBAO), SMAA і FXAA, адаптивна різкість (AMD RCAS), мокрі відбиття, анізотропна фільтрація 16×, чіткіші тіні, більша дальність промальовування (двері будівель більше не зникають через дорогу), більша дальність промальовки
- 📺 **Вигляд Xbox 360** — кольорокорекція й гамма телевізора консолі поверх картинки PC, а також (експериментально) консольні глибина різкості й м'який фокус
- 🌫️ **Далекі текстури більше не блимають** — камера гри марнувала точність глибини; далекі дороги, дахи й написи більше не «перебивають» одне одного
- 💨 **Дим у пролозі знову дим** — темний дим із сірими пасмами, як на консолі, замість суцільної чорної плями (з текстурою, яку знайшов Darkanioid1997)
- 🌊 **У річці знову є вода** — брижі, відблиски й відбиття, як на Xbox 360, замість пласкої синьої смуги (типово у своїй сцені, за бажанням усюди)

#### Керування й камера

- 🎮 **DualSense** — USB і Bluetooth без Steam Input, **адаптивні триґери під кожну зброю й для машини** (газ на R2, гальмо на L2, кожен триґер налаштовується окремо), відгук у машині й при пострілах, іконки кнопок PlayStation
- 📳 **Вібрація, яка працює** — PC-порт рахував її, але не надсилав на ґеймпад
- 🔫 **Приціл на L2, постріл на R2** — як у сучасних шутерах, і на Xbox-падах; підказки самі перемикаються між клавіатурою й ґеймпадом
- 🖱️ **Камера** — кут огляду в грі, швидкий розворот як на Xbox 360, чутливість миші й інверсія по кожній осі

#### Мапа, сюжет і жителі

- 🗺️ **Повна мапа паузи** — усі 64 плитки, нормальний масштаб, північ угорі
- 📍 **Мітки** — F7 ставить мітку; відстань ігровим шрифтом і рідні стрілки гри на мінімапі (_стрілки експериментальні_)
- 📖 **Сюжет і жителі** — де ви в сюжеті й куди йти далі, побічні завдання і розклад кожного жителя Ґрінвейла

#### Фоторежим

- 📷 **Камера і картинка** — вільна камера, заморожений час, 13 фільтрів із зерном, сепією, аберацією та кінорамкою, власні пресети, кут огляду й нахил, знімки PNG з інтерфейсом або без
- 🧍 **Персонаж поруч із Йорком** — будь-хто з 49 жителів Грінвейла у сцені як нерухома фігура: пересувається й повертається вручну, має власну анімацію тіла й міміку; у збереження не потрапляє
- 🎭 **Йорк, яким ви його хочете** — зсунутий, піднятий і повернутий від місця, де стояв; будь-яка анімація тіла на вибраному кадрі або в русі; обличчя з названих частин (емоція, брови, повіки, рот); усі 30 костюмів в одному рядку, одягаються під час гортання

#### Читкоди, спавнер і напарник

- 🧰 **Читкоди** — гроші, час доби, погода, набої, невразливість, політ Йорка (F3)
- 👥 **Грати за** іншого персонажа, за якого гра сама дає грати, з його моделлю й анімаціями, у вільній грі
- 🚗 **Спавнер** — будь-яка з 16 машин гри за назвою перед Йорком; будь-який предмет за номером і назвою
- 🌐 **Мультиплеєр на двох** (_експериментально_) — свій сервер або підключення за адресою; інший гравець — другий Йорк з ім'ям, зброєю, пострілами й машиною; чат на T
- 🎮 **Напарник із ґеймпада** (_експериментально_) — перша проба локального кооперативу: другий персонаж ходить за ґеймпадом, а Йорк лишається на клавіатурі й миші

#### Редактор місій

- 📝 **Редактор квестів** (_експериментально_) — власні квести, які складаються на сторінці в браузері поруч із запущеною грою: до 16 кроків (розмови з вибором, репліки, місця, куди треба дійти, години, яких треба дочекатися), нагороди, розгалуження, мапа і граф ходу. Тексти лежать у звичайному файлі, яким можна ділитися; розмова йде у власному режимі діалогу гри, вашим текстом і шрифтом гри.

#### Моди, оновлення й інструменти

- 🧩 **Менеджер модів** — `UltimateFix\mods\<мод>\`: переклади (файли SWERY Localization Tool), текстурні паки або будь-який файл гри за іменем (`fontwide.xpc`, `mes_all.mes`); порядок і вмикання в F10, кожен мод зі своєю картинкою й описом — див. [Як зробити мод](#як-зробити-мод)
- 🖼️ **Текстурний мод «Fix» від Darkanioid1997 іде разом із модом** — текстура диму прологу й вивіски Greenvale з версії для Xbox 360, вмикається сам
- 🔄 **Оновлюється сам** — нову версію мод пропонує на стартовій плашці; F9 завантажує її, замінює файли й перезапускає гру
- 📊 **Інструменти** — панель FPS у вибраному куті, панель статистики кадрів, вбудований профайлер, дампи крашів і зрозумілий журнал для підтримки
- 🇺🇦🇬🇧 **Дві мови** — українська та англійська, перемикаються в меню

### Виправлення рушія (на основі reverse engineering)

Кожне виправлення нижче — результат розбору коду гри й порівняння PC-порту
з оригіналом для Xbox 360:

- 🕒 **Гальмування, яке лікувалось лише перезавантаженням ПК** — гра
  рахувала час від лічильника роботи Windows у x87 float одинарної точності,
  тож після кількох днів без перезавантаження час кадру втрачав точність.
  Мод дає грі лічильник, який починається разом із нею.
- 🎯 **Загадка 45 FPS** — гра щокадру питає Windows про ґеймпад WinMM,
  навіть коли його немає, а на деяких системах цей виклик триває мілісекунди.
  Знайдено вбудованим профайлером мода; тепер про відсутній ґеймпад питає
  фоновий потік, і гра на цю відповідь не чекає.
- 🌗 **День і ніч у будівлях** — порт читає список будівель (`HOUSE_LIST`)
  з неправильним ключем порядку байтів: 64 з 81 записів читались хибно, тож
  у приміщеннях було не те освітлення.
- 💥 **Виліт після катсцен** — NPC, якого відправили до точки `-1`, читав
  таблицю навігації поза її межами. Тепер там стоїть перевірка.
- ➗ **Зависання на нульовому кадрі** — кадр із нульовим часом ділив на нуль
  і крутився вічно. Тепер там стоїть перевірка.
- 🎚️ **Складність** — PC-порт пропускає екран вибору складності й назавжди
  лишає легку. Звичайна знову типова, і вибір за вами.
- 📳 **Вібрація** — та сама таблиця «подія → вібрація», що й на Xbox 360,
  але PC-порт не надсилає її на пристрій. Відновлено.
- 🚧 **Дальність промальовки** — будки й автомати зникали за 500 одиниць
  через дальню площину, якої у версії для Xbox немає.
- 🌫️ **Блимання вдалині** — ближня площина камери гри стоїть на 1.0, тож
  24-бітному буферу глибини вдалині майже не лишалось точності. Мод ставить
  20.0: далекі поверхні більше не «перебивають» одна одну.
- ⚙️ **Понад 120 FPS** — 80 таймерів гри перетворювали час кадру на цілі такти,
  тож понад 120 FPS вони стояли або бігли вдвічі швидше. Тепер вони ділять
  цілі кроки.
- 🧮 **Кут, що не є числом** — нормалізація кута назавжди вішала гру на NaN
  (`jmp $`). Тепер вона повертає 0 і пише в журнал, звідки прийшло число.
- 🧵 **Чому допомагав «режим сумісності з Windows 98»** — два фонові потоки гри
  працюють зі спільними даними без жодного замка: будівник світу працює, поки
  оновлюється наступний кадр, а зміна локації прибирає жителів, поки потік
  маршрутів ще дописує шлях одному з них (псування пам'яті або житель, що вічно
  «чекає маршрут»). Одне ядро ховало обидві вади. Мод змушує їх чекати одне
  одного, без втрати швидкості.
- 🕹️ **QTE на високому FPS** — QTE «розхитування» множило рух стіка на час
  кадру, тож на 180 FPS кожне перемикання A↔D рахувалось на третину і час
  вичерпувався. Тепер перемикання рахується, як на 60 FPS.
- 🧠 **2 ГБ пам'яті** — гра 32-бітна і бачить лише 2 ГБ; великий масштаб
  рендеру їх вичерпує. Мод сам ставить `DP.exe` прапор 4 ГБ (з наступного
  запуску, оригінал лишається як `DP.exe.bak`).
- 🧍 **Жителі, що йдуть «в нікуди»** — невдалий пошук маршруту переносив жителя
  в (0, 0, 0); тепер він лишається там, де стояв.
- 🧰 **«Не беруться речі з ящика» і зависле меню побічних завдань** — панель,
  що відкривається, починає з нульової непрозорості, а кадр нульової
  тривалості (дні роботи Windows без перезавантаження, сотні FPS) лишав її
  там: гра вважала панель закритою. Ящик повертав до вибору WEAPONS/ITEMS,
  а список побічних завдань і перегляд «mission» на карті зависали на
  порожньому екрані. Тепер панель чекає наступного кадру (`[Fixes]
  ZeroFrameMenus`; у грі ще не перевірено, `[Debug] ForceZeroFrame` відтворює
  ваду).
- 🌊 **Річка, що була пласкою синьою смугою** (0.7.10) —
  на Xbox 360 річка сіро-бірюзова, вкрита рухомими брижами й відблисками.
  На ПК це гладка синя стрічка, наче води немає. Сама вода на місці, дорогою
  до екрана губляться дві речі:
  - **Власні налаштування річки не застосовуються.** У таблиці води гри є
    запис `_river`: відбиття 100 %, вага 100 %. PC-порт малює річку зі
    значеннями об'єкта, який не має запису взагалі: відбиття 0. Шейдер води
    множить на це число відбиття, освітлення хвиль і відблиски, тож усі три
    дають нуль і лишається тільки однотонна текстура річки 4×4. Мод дає
    малюванню річки значення із запису `_river`. Чому порт сам не знаходить
    цей запис, поки не з'ясовано.
  - **Хвилі дрібніші за піксель.** Xbox 360 малює текстуру хвиль окремо для
    кожного водного об'єкта; PC-порт замінив це однією картою хвиль на всю
    воду, і на річці вона повторюється так густо, що хвилі перетворюються
    на білий шум. Мод малює її у 16 разів більшою. Це число підібрано на
    око за записами з Xbox 360, значення самої консолі не виміряно.

  `[Fixes] RiverWater`: увімкнено або вимкнено, і лише в сцені біля річки (режиму
  «завжди» немає від 0.8.10); перемикається в меню F10 одразу.
  Перевірено у грі біля річки; іншу воду (озеро, калюжі, приміщення) ще не
  порівнювали.

- 💨 **Чорна пляма в пролозі** (0.7.17) — на консолі дим біля дверей це аркуш,
  помножений на маску, тому він пасмами і з м'якими краями. PC-порт малює
  аркуш і маску як два окремі чорні аркуші, і разом вони дають суцільну пляму
  з рівним краєм; до того ж стирчить суцільна чорна фігура за дверима, яку на
  консолі ховає густий дим. Мод робить аркуш диму наново з рідного аркуша гри
  (рідший, з м'яким краєм), ховає ту фігуру, поки завантажено пролог, а мод
  Fix із комплекту дає сіру текстуру диму з версії для Xbox 360. Перевірено в грі.
- ⏳ **Екрани завантаження** (0.7.18) — більшість текстур світу гра зберігає
  без міпмапів, через що далекі поверхні мерехтять, тому мод робить їх під час
  завантаження. Це робила системна бібліотека D3DX, рівень за рівнем через
  відеокарту, і кожен крок чекав на кадр, що показується: більша частина екрана
  завантаження на 60 Гц. Тепер мод будує рівні сам у пам'яті й віддає текстуру
  за один раз.
- 🔁 **Нескінченне скидання відеопристрою** (0.7.19) — коли відеопристрій
  втрачено, гра скидає його і, якщо скидання відхилено, пробує знову кожні
  50 мс без кінця. Відхиляє його будь-що, лишене на пристрої; мод лишав там
  свої запити вимірювання часу. Тепер він звільняє їх перед кожним скиданням.
- 🧭 **Ще один пошук у навігації без перевірки меж** (0.7.19) — крім того, що
  знайшов CrashFix, ще одна функція таблиці навігації читає вузол за номером
  без перевірки, а код персонажів гри питає в неї вузол FFFFh («немає»).
  Захищено так само; знайдено з дампа вильоту гравця.

### Що нового в 0.8.29

- **Зчеплення на двох колесах** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)), новий рядок у вкладці «Експериментальне» («М'яко», «Середньо», «Сильно»). Гравець, який повідомляє про керування машиною, проїхався з увімкненим записом із 0.8.28 і надіслав десять розворотів, крок за кроком. Його здогад справдився: перед дев'ятьма з десяти машина не стоїть на колесах. Вона їде на зовнішній парі коліс чи на одному колесі або летить, а колесо, яке ще торкається дороги, передає бічну силу, набагато більшу за своє навантаження, приблизно до 240 разів. В одному записі колесо, на якому лежала дванадцята частина ваги машини, а далі більше, повернуло напрямок її руху на 24 градуси за двадцяту частку секунди. На чотирьох колесах це саме зчеплення і є керуванням гри, тож там новий рядок нічого не чіпає: лише поки машину тримають менш ніж три колеса, він зменшує бічну силу шин (до 10, 3 або 1 % від ігрової), а коли машина знову стоїть на колесах, повертає силу за третину секунди, щоб колесо не «хапало» одразу після приземлення. Сила лише зменшується. У грі ще не перевірено; за числами запису помітно діяти мають «Середньо» й «Сильно».
- Із цим рядком або із записом машини десятисекундний рядок логу про машину також рахує, у скількох кроках фізики її тримали чотири, три, два, одне колесо чи жодне.
- 0.8.28: **Запис машини довкола розвороту** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)), рядок «Запис машини в лог» у вкладці «Експериментальне»: шістнадцять кроків фізики довкола раптового розвороту йдуть у лог із контактом, навантаженням і ковзанням кожного колеса. У грі нічого не змінює. Гравець його запустив; на його десяти записах побудовано новий рядок.
- 0.8.28: Із записом лог також один раз записує, що гра дає кузову й колесам машини (маса, гасіння, межа швидкості обертання, підвіска), а з рядком зчеплення шин — криві шин, як гра передає їх бібліотеці.
- 0.8.28: Опис рядка «Бокове зчеплення шин» більше не каже, що дві криві шин могли бути переплутані: фізична бібліотека сама називає свої функції, і цей рядок масштабує саме бокову.
- 0.8.27: **Стабілізація машини з 0.8.26 мала ваду** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)): коли траєкторія машини повертала швидше за кузов, правило розкручувало кузов услід, тож могло саме розвернути машину, а не втримати. Гравцеві, який її спробував, стало гірше, і його лог показує чому. Тепер правило може лише забирати обертання кузова. Якщо ви вмикали «Стабілізацію машини» в 0.8.26, оновіться.
- 0.8.27: **Бокове зчеплення шин**, новий рядок у вкладці «Експериментальне». Той самий лог — перший вимір цієї машини, і він показує машину, яка взагалі не ковзає: траєкторія повертає так само швидко, як кузов, або й швидше, тож машина крутиться на місці, як іграшкова. Порт множить силу шин на 15 проти консольного числа; новий рядок зменшує лише бокову силу (спробуйте 50, 25, 15), а розгін і гальмування зберігають зчеплення. У грі ще не перевірено.
- 0.8.26: **Стабілізація машини** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)), новий рядок у вкладці «Експериментальне», «Стабілізація машини» («Вимкнено», «М'яка», «Сильна»). Гравець, який повідомив про керування, спробував консольне налаштування машини з 0.8.23, і стало гірше, тож переносити консольні числа — глухий кут. Новий параметр лишає кермо, двигун, шини й підвіску такими, як у грі, і стежить за самою машиною: перед кожним кроком фізики порівнює, як швидко обертається кузов і як швидко повертає траєкторія машини. Доки вони збігаються, мод нічого не робить; коли кузов починає розвертатися значно швидше за траєкторію (зрив на нерівності чи в різкому маневрі), зайве обертання гаситься, і занос тримається біля 30° («М'яка») або 15° («Сильна»). На малій швидкості вимкнено. Правило перевірено на моделі машини; у грі на ньому ще не їздили.
- 0.8.25: **Консольне розмиття після першої спроби**: автор запустив його, розмиття є, тож опис рядка в меню більше не каже «не перевірено» (пліч-о-пліч із консоллю його ще не порівнювали, і він лишається у вкладці «Експериментальне»). Більше в грі нічого не змінюється. Дослідження, що за ним стоїть, тепер записано: [порівняння з Xbox 360, розділ 14](docs/technical/09-xbox-360-comparison.md#14-the-consoles-own-files-2026-12-19).
- 0.8.24: **Консольне розмиття: глибина різкості й м'який фокус** (просили гравці): гра змішує різку картинку з її розмитою копією, удалині та зблизька сильніше, а потроху всюди. Порівняння шейдерів Xbox 360 і його кадру з грою на ПК показало, чому на ПК розмиття майже зникло: копія розмита лише тому, що мала, на консолі 256x144 за будь-якої роздільності, а на ПК вона росте разом із роздільністю 3D (448x252 при 1280x720, 1344x756 при 4K). Новий рядок у вкладці «Експериментальне», «Консольне розмиття», робить копію консольного розміру і змішує її за консольною формулою; працює і з «Виглядом Xbox 360», і без нього. Автор спробував (розмиття є); пліч-о-пліч із консоллю ще не порівнювали. Увесь розбір — у [порівнянні з Xbox 360, розділ 14](docs/technical/09-xbox-360-comparison.md#14-the-consoles-own-files-2026-12-19).
- 0.8.23: **Машина, налаштована як на Xbox 360** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)): порівняння коду машини у двох версіях показало, що порт множить пружини підвіски на 0.9, амортизатори на 12, а силу шин на 15, хоча числа самої машини у файлах гри лишилися консольні. Новий рядок у вкладці «Експериментальне», «Налаштування машини», прибирає ці множники: лише підвіску або підвіску й шини (друге — перевірка). У грі ще не перевірено.
- 0.8.22: **Правий стік, повернутий на 90 градусів після оновлення** (звіт гравця): від 0.8.18 мод виправляє правий стік ґеймпада Xbox, коли Windows описує його осі неправильно, що найчастіше буває, коли гру запущено через Steam. У гравців, які вже виправили стік розкладкою Steam Input, він повертався двічі. Тепер для цього є перемикач «Виправляти осі правого стіка» (F10, Керування): вимкніть його, щоб лишити свою розкладку Steam, або лишіть увімкненим і поверніть у Steam типову розкладку. У грі ще не перевірено.
- 0.8.21: **Виліт у коді зіткнень** ([#45](https://github.com/LittleBitUA/UltimateFIXDP/issues/45)): та сама вада, що й у виправленні з 0.8.18, у другому місці, яке читає той самий список: зіткнення називало полігон, якого в моделі немає. Тепер захищено й це місце. У тій самій сесії гравця перший захист уже десять разів спіймав такі зіткнення, тож він працює. Зроблено з дампа вильоту; у грі ще не перевірено.
- 0.8.21: **Швидкість керма вашої машини** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)) — нова опція у вкладці «Експериментальне»: гра повертає колеса від прямого положення до упору приблизно за 0.2 секунди, через що з клавіатури машина смикається й на швидкості зривається в занос. Менше число — кермо повертається плавніше (спробуйте 40–60). У грі ще не перевірено.
- 0.8.20: **Далекий схил, що темнішає і світлішає, коли повертаєш камеру** ([#21](https://github.com/LittleBitUA/UltimateFIXDP/issues/21)): гра дає сонячне світло лише об'єктам до 1000 одиниць уздовж погляду; далі об'єкт малюється тільки з розсіяним світлом. Нова опція у вкладці «Експериментальне», «Дальність світла сонця», відсуває цю межу (спробуйте 5000). Типово вимкнено; причину виведено з коду, у грі ще не перевірено.
- 0.8.19: **Дірки в стінах поряд із камерою надворі** ([#4](https://github.com/LittleBitUA/UltimateFIXDP/issues/4)): пішки ближня площина камери тепер має власне значення (2.5), тож стіну, уздовж якої йде Йорк, більше не прорізає; за кермом лишається далеке значення. Новий рядок «Ближня площина пішки». Ціна — трохи більше блимання вдалині пішки. У грі ще не перевірено.
- 0.8.19: **Діагональна лінія від затінення в кутках** ([#34](https://github.com/LittleBitUA/UltimateFIXDP/issues/34)): шейдери затінення залишали на округлення, який саме піксель глибини читати, а на дорозі під гострим кутом затінювали саму дорогу. Обидві вади виправлено за читанням шейдера; у грі ще не перевірено.
- 0.8.19: **Яскравість світлового стовпа цілі** ([#28](https://github.com/LittleBitUA/UltimateFIXDP/issues/28)): новий рядок під «Світловий стовп цілі». Уночі гра випалює стовп до білого; зменшуйте число, доки він знову не стане зеленим. У грі ще не перевірено.
- 0.8.19: **Розмова, що застрягла на репліці, голос якої не закінчується** ([#24](https://github.com/LittleBitUA/UltimateFIXDP/issues/24), бурмотіння Йорка в третьому завданні з коморою): очікування тепер записується в журнал, а нова опція у вкладці «Експериментальне» зупиняє такий голос через задану кількість секунд. Типово вимкнено; у грі ще не перевірено.
- 0.8.19: **Чорні бризки з тіней** ([#41](https://github.com/LittleBitUA/UltimateFIXDP/issues/41)): на консолі вони пурпурові. Імовірна причина з коду: ефекти, що забирають світло, заганяють картинку на ПК нижче нуля, а консоль зупиняється на нулі. Нова опція у вкладці «Експериментальне», «Темні частинки, як на консолі», теж зупиняє на нулі. Типово вимкнено; у грі ще не перевірено.
- 0.8.19: **Перевірка для мосту без низу** ([#19](https://github.com/LittleBitUA/UltimateFIXDP/issues/19)): опція у вкладці «Експериментальне» малює всі моделі з обох боків, щоб з'ясувати, чи є в мосту низ. Лише для перевірки.
- 0.8.18: **виліт після виходу з будинку** ([#43](https://github.com/LittleBitUA/UltimateFIXDP/issues/43)): гра шукала полігон землі, якого в моделі зіткнень немає, і читала за її межами. Тепер таке зіткнення пропускається. Зроблено з дампа вильоту гравця; у грі ще не перевірено.
- 0.8.18: **Йорк «розрізаний» під час риболовлі**: мод відсуває ближню площину камери заради стабільнішої картинки вдалині, і там, де камера стоїть упритул до Йорка й дивиться повз нього, його обличчя зрізалось. Тепер площина лишається близькою щоразу, коли Йорк близько до камери. У грі ще не перевірено.
- 0.8.18: **зчеплення шин вашої машини** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)) — третя опція у вкладці «Експериментальне» поруч із тягою двигуна й силою гальм: більше зчеплення — машину менше заносить і розвертає. У грі ще не перевірено.
- 0.8.18: **назви кнопок Xbox у налаштуваннях** ([#44](https://github.com/LittleBitUA/UltimateFIXDP/issues/44)): тексти казали L1, L2, R1, R2 незалежно від ґеймпада. Тепер на ґеймпаді Xbox це LB, RB, LT, RT, а на Sony — назви PlayStation.
- 0.8.18: **правий стік із переставленими осями** під час запуску через Steam ([#42](https://github.com/LittleBitUA/UltimateFIXDP/issues/42)): стік звіряється з XInput і читається звідти, якщо Windows описує його осі неправильно. У грі ще не перевірено.
- 0.8.17: **ґеймпад, який Windows показує ще й як пристрій без стіків** ([#42](https://github.com/LittleBitUA/UltimateFIXDP/issues/42)). Деякі ґеймпади в режимі Xbox (у звіті — 8BitDo Ultimate 2C) з'являються у старому списку джойстиків Windows як пристрій без жодної осі. Гра вважала його ґеймпадом: підказки кнопок були, кнопки не працювали, а меню горталось саме. Тепер такий пристрій ґеймпадом не вважається, і ґеймпад читається через XInput. У грі ще не перевірено.
- Блакитні плями ([#33](https://github.com/LittleBitUA/UltimateFIXDP/issues/33)) зникли з 0.8.15, підтвердили двоє гравців.
- 0.8.16: **тяга двигуна й сила гальм вашої машини** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)) — дві нові опції у вкладці «Експериментальне». Гра множить тягу й силу гальм коліс на тривалість кадру, тому на 60 кадрах за секунду машина має половину тяги й половину гальм порівняно з 30 кадрами, як на консолі (гравець це виміряв: задній хід з обмеженням 30 кадрів збігається з консоллю, на 60 він повільніший). Тепер обидві величини можна задати у відсотках від того, що дає гра: 100 — як у грі, 200 на 60 кадрах — машина з консолі. У грі ще не перевірено.
- 0.8.15: **блакитні плями, ще одна спроба** ([#33](https://github.com/LittleBitUA/UltimateFIXDP/issues/33)). 0.8.14 їх не прибрала. У всіх журналах із плямами є спільне: у тому кадрі виправлення світлового стовпа цілі перемальовувало стовп. Тепер після цього перемальовування константи шейдерів записуються назад по одній, а журнал фіксує, чи лишалось щось зміненим. У грі ще не перевірено. Доки не підтверджено: вимкнення «Світловий стовп цілі» (F10 → Графіка → Світло й тіні, `[Fixes] MarkerLightFix=0`) має прибрати плями.
- 0.8.14: перша спроба прибрати блакитні плями ([#33](https://github.com/LittleBitUA/UltimateFIXDP/issues/33)), яка їх не прибрала. Коли картинка малюється у власній роздільності екрана (масштаб рендеру 100 %), виправлення, призначене для 2D-інтерфейсу, перезаписувало ще й число в шейдерах 3D-сцени, і деякі поверхні виходили суцільним кольором туману. Тепер виправлення чіпає лише те, що справді є значенням інтерфейсу. У грі ще не перевірено.
- **Зависання там, де гра перезавантажує текстури** ([#35](https://github.com/LittleBitUA/UltimateFIXDP/issues/35)): зменшені копії текстур будувалися заново щоразу, коли гра перезавантажувала ті самі текстури (438 штук кожні кілька секунд біля одного кута поліцейської дільниці). Тепер вони зберігаються й використовуються повторно. У грі ще не перевірено.
- 0.8.13: **кермо, що м'якшає зі швидкістю** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)) — нова опція у вкладці «Експериментальне», типово вимкнена: що швидше їде машина, то менше можуть повертатися колеса, тож на швидкості вона менш різка, особливо з клавіатури. У грі ще не перевірено.
- 0.8.12: **світловий стовп цілі, ближче до консолі** ([#28](https://github.com/LittleBitUA/UltimateFIXDP/issues/28)): там, де гра додає стовп до картинки, його світлі смуги вигоряли до білого. Тепер він малюється за власною прозорістю, як на кадрі з консольного відео гравця. Журнал також записує, як гра змішує стовп. У грі ще не перевірено.
- 0.8.11: **краї мапи одразу** ([#36](https://github.com/LittleBitUA/UltimateFIXDP/issues/36)): мапа, що відкривається віддаленою, не давала довести курсор до країв, доки не змінити масштаб. Знайдено в коді самого мода; у грі ще не перевірено.
- 0.8.10: **вода річки: режиму «Завжди» більше немає.** Налаштування стало звичайним перемикачем і діє лише в сцені біля річки, де виправлення й потрібне. Саме «Завжди» робило калюжі, розмітку й волосся блакитними ([#33](https://github.com/LittleBitUA/UltimateFIXDP/issues/33)); якщо воно стояло у вашому ini, тепер це лише сцена біля річки.
- 0.8.9: **блакитні плями на дорогах, блакитне волосся** ([#33](https://github.com/LittleBitUA/UltimateFIXDP/issues/33)), справжня причина. Коли «Вода річки, як на Xbox 360» стояла в режимі «Завжди», мод надавав вигляду річки всьому, що гра малює тією самою родиною шейдерів: калюжам і мокрим плямам на асфальті, дорожній розмітці, волоссю. Знайдено з журналу гравця. Тепер вигляд річки дістається лише самій річці. У грі ще не перевірено.
- 0.8.8: зменшені копії текстур, які будує мод, беруть колір лише з видимих частин текстури. Це вважалося причиною #33 і нею не було; лишається як окреме виправлення.
- 0.8.7: **Вигляд Xbox 360, звірений із консоллю.** Фінальний шейдер консолі прочитано із захопленого кадру консольної версії: синювато-сірий нічний відтінок версії для PC, якого на консолі немає, з увімкненим виглядом прибрано, а гаму телевізора типово вимкнено. У грі ще не перевірено.
- 0.8.6: **постріл на R2 під час прицілювання на L2** ([#32](https://github.com/LittleBitUA/UltimateFIXDP/issues/32)) на геймпадах інших виробників, що працюють у режимі Xbox (Logitech, 8BitDo, PowerA, Razer та інші). У грі ще не перевірено.
- 0.8.5: **світловий стовп цілі** ([#28](https://github.com/LittleBitUA/UltimateFIXDP/issues/28)): фікс із 0.8.3 на комп'ютері автора звіту нічого не зробив, а з журналу не було видно чому. Тепер текстура стовпа розпізнається вільніше, а журнал записує, що бачить фікс (рядки, що починаються з `marker:`). Досі не підтверджено.
- 0.8.4: **світло ліхтарів видно здалеку** ([#26](https://github.com/LittleBitUA/UltimateFIXDP/issues/26)) — винесено з «Експериментального»: гравець підтвердив у грі. Світло вуличних ліхтарів тепер типово сягає вдвічі далі; параметр у F10 → Графіка → Світло й тіні.
- 0.8.3: **світловий стовп цілі, друга спроба** ([#28](https://github.com/LittleBitUA/UltimateFIXDP/issues/28)). Фікс із 0.8.0 змішував не ту частину моделі. Тепер мод забирає стовп із суцільних об'єктів і малює його напівпрозорим. У грі ще не перевірено.

### Що нового в 0.8.2

![Камера сцени з Xbox 360 на PC](docs/screenshots/scene-camera-prologue.jpg)

- **Камери сцен з Xbox 360 увімкнені для всіх.** У деяких місцях рівнів (перше — на лісовій стежці прологу) камера стає нерухомою й дивиться на Йорка згори чи збоку, як на Xbox 360. Підтверджено в грі. Хода тепер повертається разом із видом («стік угору» веде вгору по екрану); цю частину ще не перевірено. Вимкнути камери: `[World] SceneCameras=0` в `UltimateFix.ini`.
- **Склад «Мілк-Барн» із видом зверху** ([#25](https://github.com/LittleBitUA/UltimateFIXDP/issues/25)) теж увімкнено типово (`[World] WarehouseTopView=0` вимикає). У грі ще не перевірено.
- **Панель статистики кадру показує ваш комп'ютер:** процесор, відеокарту, пам'ять і температури, де їх можна прочитати (відеокарта — на NVIDIA; процесор — лише коли запущена програма Core Temp, бо Windows звичайним програмам її не дає).
- Пресети якості лишилися тільки на головній сторінці; вкладка «Екран» їх більше не повторює.

### На чиїх плечах стоїмо

Код наш власний (MIT). Ідеї, факти й адреси взято з попередніх робіт спільноти:

| Проєкт | Автор | Чого ми з нього навчились |
|---|---|---|
| **[ZachFix](https://github.com/h714je/ZachFix)** | h714je | Дослідження порту, багато ідей |
| **[DPfix](https://github.com/PeterTh/dpfix)** | Peter «Durante» Thoman | Роздільність, тіні, підміна текстур |
| **[DPStabilityFix](https://github.com/Cesario67/DeadlyPremonitionFix)** | Cesario67 | Збереження, час, розкладка DualSense |
| **[CrashFix](https://github.com/Behelit09/DeadlyPremonition-CrashFix)** · **[MapFix](https://github.com/Behelit09/Deadly-Premonition-The-Director-s-Cut-MapFix)** · **[FreeCam](https://github.com/Behelit09/DeadlyPremonition-FreeCam)** | Behelit09 | Виліт навігації, повна мапа, вільна камера |
| **[DPRecomp](https://github.com/LittleBitUA/DPRecomp)** | «Little Bit» | Наша рекомпіляція версії для Xbox 360: еталон, з яким порівнюємо PC-порт |
| **[Kenney Input Prompts](https://kenney.nl/assets/input-prompts)** | Kenney | Іконки кнопок ґеймпада (CC0) |
| **Fix** (текстурний мод, іде разом із модом) | Darkanioid1997 | Текстура диму прологу й вивіски Greenvale з версії для Xbox 360; знахідка, що комп'ютерна версія малює дим чорною текстурою |
| **[AMD FidelityFX FSR 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR)** | AMD | Формула RCAS для адаптивної різкості, переписана нашим власним HLSL (MIT) |

🧪 **Тестувальники:** **Gold flin**, **Tree Fan** і **EliParker**. Дякуємо, що грали в недороблені збірки й повідомляли про все, що ламалось.

### 🤖 Хто що робив: Claude і Dmytro

Нам написали: *«Claude, fix Deadly Premonition, make no mistakes»*. Тож чесно.

**Claude** (ШІ-модель Anthropic, працює в Claude Code):
- написав код мода: правки й асемблерні вставки, меню F10, оновлювач, перевірки, які звіряють кожну правку зі справжнім `DP.exe`. Кожен коміт у цьому репозиторії має Claude як співавтора;
- читав декомпільований код гри й байти `DP.exe`, шукав причини багів і адреси, де їх виправити, переносив ідеї з проєктів вище у власний код;
- написав README, описи релізів і сайт, пакував тестові збірки й релізи;
- **не може запустити гру.** Claude жодного разу не бачив її наживо: усе написано наосліп, з коду, логів і скриншотів;
- **помилявся.** Тестова збірка з не тим DLL усередині, клавіша, що заважала іншій функції, виправлення, які вдавалися не з першого разу. Кожну таку помилку в грі знайшла людина.

**Dmytro Bidlov** («Little Bit»):
- придумав проєкт і вирішує, яким він буде: що виправляти першим, що додати, а що прибрати, ліцензія MIT, правило «лише власний код», вигляд меню й сайту;
- пройшов кожну тестову збірку на Windows і надсилав логи, скриншоти, збереження й дампи шейдерів. Без цього ніхто б не знав, що хоч щось тут працює;
- зробив [DPRecomp](https://github.com/LittleBitUA/DPRecomp), рекомпіляцію версії для Xbox 360, з якою порівнюємо PC-порт, і SWERY Localization Tool, і робить український переклад, заради якого цей мод і з'явився;
- вирішує щодо кожного релізу: без перевірки нічого не виходить.

Чого ми тримаємось: *«перевірено в грі»* у цьому README означає, що це перевірила в грі людина. Решту позначено як _експериментальне_.

### Встановлення

1. Зробіть копію `savedata\dp.sav`
2. Завантажте останню версію з [Releases](https://github.com/LittleBitUA/UltimateFIXDP/releases)
3. Скопіюйте `X3DAudio1_7.dll` і теку `UltimateFix` у теку гри (поруч із `DP.exe`)
4. Запустіть гру й натисніть **F10**

> **Вимоги:** гра версії 1.01b зі Steam або GOG. Інші збірки мод розпізнає і не вмикається. Про GOG див. [Версія з GOG](#версія-з-gog).
> <br>**DualSense:** вимкніть Steam Input для гри (Властивості → Контролер).
> <br>**Не поєднуйте** з DPfix, ZachFix і DPStabilityFix: UltimateFIXDP їх замінює.
> <br>**Користувались DP1 Launcher?** Це його наступник: спершу приберіть DPfix (`d3d9.dll`, `DPfix.ini`).
> <br>**Linux / Steam Deck (Proton):** за словами гравців, працює, разом із меню F10. Беріть **GE-Proton**: зі звичайним Proton від Valve не відтворюються ролики гри (це справа гри під Proton, не мода). Якщо F10 нічого не відкриває, додайте в параметри запуску гри: `WINEDLLOVERRIDES="x3daudio1_7=n,b" %command%`.

В архіві релізу лише мод: `X3DAudio1_7.dll`, тека `UltimateFix` і коротка `README_UA.txt`. Вихідний код — у цьому репозиторії. Нові версії: на старті мод питає GitHub і пропонує **F9**, щоб оновитися самому (`[Menu] CheckUpdates=0` вимикає це).

Щоб видалити мод, видаліть `X3DAudio1_7.dll` (а щоб прибрати прапор 4 ГБ, поверніть `DP.exe.bak` як `DP.exe` або перевірте файли в Steam чи GOG Galaxy).

### Версія з GOG

Підтримується з **0.7.22**. Архів той самий, що й для Steam: мод дивиться на `DP.exe` і вмикає те, що йому підходить.

> **Нове і в грі ще не пройдене.** Кожне місце, яке мод змінює, звірене на комп'ютері з `DP.exe` від GOG, але в самій грі з GOG мод ще не тестували. Спершу зробіть копію `savedata\dp.sav`.

- **Встановлення** як вище: файли кладуться в теку гри з GOG, поруч із `DP.exe`. Далі натисніть **F10**.
- **Усе гаразд**, коли в `UltimateFix\ufx.log` є `DP.exe 1.01b (GOG) recognised`, а запуск завершується рядком `startup finished`.
- **Лаунчер:** як і в Steam, мод ставить швидкий запуск замість `DPLauncher.exe`, а оригінал лишає як `DPLauncher_original.exe`. Затисніть **Shift** під час запуску, щоб відкрити його; `[General] ReplaceLauncher=0` в `UltimateFix.ini` взагалі його не чіпає.
- **Відновлення файлів** у GOG Galaxy повертає оригінали; прапор 4 ГБ і швидкий запуск мод зробить знову з наступного запуску.
- **Щось не працює?** Відкрийте [issue](https://github.com/LittleBitUA/UltimateFIXDP/issues), напишіть, що це GOG-версія, і додайте `UltimateFix\ufx.log` (та файл `.dmp`, якщо він є).

### Клавіші

| Клавіша | Дія |
|---|---|
| **F10** | Меню налаштувань |
| **View + Menu** (DualSense: **Create + Options**) | Меню налаштувань на ґеймпаді: хрестовина або лівий стік ходять, A / хрестик вибирає, B / коло закриває, LB / RB розділ, LT / RT на екран рядків, Y / трикутник типове, R3 увесь опис, X / квадрат теку мода на сторінці «Моди», затиснутий L3 на сторінці фоторежиму кадр без меню (`[Menu] PadControl`) |
| **F7** | Поставити мітку (на мапі паузи або у світі) · **Shift+F7** прибирає · **Ctrl+F7** на ціль гри |
| **Shift+S** | Швидкий розворот (на ґеймпаді: комбінація Xbox 360) |
| **F6** | Фоторежим |
| **F5** / **F4** | Лише вільна камера / сховати HUD у фоторежимі |
| **F11** | Знімок екрана (PNG, без меню) |
| **F9** | Профайлер (пише профіль у журнал) |

### Як зробити мод

Мод — це тека в `UltimateFix\mods\` (поруч із `DP.exe`). F10 → Моди показує кожен мод із картинкою, назвою, версією й автором; вибраний мод отримує картку з картинкою 350×350 (на 1080p), тим, що він несе, і повним описом. Що може лежати в теці мода:

| Файл або тека | Що це |
|---|---|
| `text\` | переклад: `mes_all.json` і `glyphmap.json` із SWERY Localization Tool, виправлення `*.txt` |
| `textures\` | заміни текстур `<хеш>.dds` або `.png` (хеші дає `[Debug] DumpTextures=1`) |
| файли гри | просто в теці за іменем (`fontwide.xpc`, `mes_all.mes`, `FONTWIDE.DDS` для картинки всередині XPC) або за шляхом гри (`UPDATA\...`) |
| `mod.txt` | `Назва: …`, `Автор: …`, `Версія: …`, `Опис: …` (або `mod.ini`, `info.txt`; англійські ключі теж працюють); `\n` в описі починає новий рядок |
| `description.txt` | довший опис: увесь текст файлу з його рядками, до 1023 символів (або `опис.txt`; UTF-8, UTF-16 чи ANSI); він важливіший за `Опис:` |
| `cover.png` | картинка мода: квадрат, рекомендовано **350×350**, PNG або JPG (підходять і `cover.jpg`, `preview.png`, `preview.jpg`, `image.png`); неквадратну картинку обрізано до середини |

**Картинка й опис, крок за кроком:**
1. Зробіть квадратну картинку **350×350 пікселів** (більша теж підійде: мод її зменшить; неквадратну мод обріже до середини, а не розтягне). PNG або JPG; PNG може мати прозорість. Кути меню заокруглює саме, тож малюйте з прямими кутами.
2. Назвіть її `cover.png` (або `cover.jpg`) і покладіть просто в теку мода, поруч із `mod.txt`, а не в `textures\`.
3. Напишіть `mod.txt` (UTF-8):
   ```
   Назва: Українська локалізація
   Автор: Little Bit
   Версія: 1.2
   Опис: Уся гра українською.\nМеню, листи й субтитри теж.
   ```
   Довший текст з абзацами покладіть в `опис.txt` або `description.txt` (він важливіший за `Опис:`; до 1023 символів).
4. Перезапустіть гру: моди читаються на старті. F10 → Моди покаже картинку в списку і 350×350 у картці (на 1080p; на меншому вікні менше). У журналі буде `mods: <тека>: cover cover.png found`.

Жоден із цих файлів не вважається файлом гри. Наприклад:

```
UltimateFix\mods\Ukrainian\
  mod.txt            Назва: Українська локалізація / Автор: Little Bit / Версія: 1.0
  опис.txt
  cover.png          350×350
  text\mes_all.json
  text\glyphmap.json
```

### Якщо щось не так

- `UltimateFix\ufx.log` пише про кожне виправлення, чи воно ввімкнене, чи пропущене, і чому
- Будь-яку функцію можна вимкнути в F10 або в `UltimateFix.ini`; `[Debug] SafeMode=1` запускає мод із меншою кількістю хуків
- Про проблеми пишіть із файлом `ufx.log` і файлом `crash_*.dmp` / `hang_*.dmp`, якщо він є
- Після оновлення старий `UltimateFix.ini` зберігає старі значення (кілька старих типових мод оновлює сам): видаліть його, щоб отримати всі нові типові

### Розробка

Технічна документація (англійською): [docs/technical/](docs/technical/). Найновіший документ — [порівняння з версією для Xbox 360](docs/technical/09-xbox-360-comparison.md): що відрізняється від консолі, що змінює мод і що ще не перевірено. Його розділ 14 (грудень 2026) порівнює власні файли даних консолі з файлами ПК: таблицю картинки (однакова на обох, читає її `tools/screenpea.py`), скрипти (однакові, крім трьох байтів), фінальний шейдер консолі повністю і те, чому картинка на консолі розмитіша. Те саме простішою мовою — на сайті: [Як це виправлялося](https://ultimatefixdp.github.io/analysis.html).

```bash
make                                  # build/X3DAudio1_7.dll
make test DPEXE=/шлях/до/DP.exe       # звіряє кожне місце правки зі справжнім DP.exe
```

Стек: **C++17 без C runtime** (mingw-w64 i686; імпорти лише `kernel32`, `user32`, `gdi32`),
підмінний `X3DAudio1_7.dll`, який передає звукові виклики справжній бібліотеці й виправляє гру в пам'яті.
Кожна правка спершу звіряє байти гри: якщо вони інші, вимикається лише ця правка.

---

## ⚖️ Disclaimer

Цей проєкт не афілійований із Access Games / Rising Star Games / Toybox Inc.
Усі права на гру належать правовласникам. Проєкт не містить файлів гри.
Це фанатська ініціатива, безкоштовно і з відкритою душею.

This project is not affiliated with Access Games / Rising Star Games / Toybox Inc.
All rights to the game belong to their respective owners. The project ships no game files.
This is a fan-made, free, open initiative.

---

<div align="center">

Створено **Dmytro Bidlov** з любов'ю від [«Little Bit»](https://t.me/LittleBitUA) 🇺🇦
&nbsp;·&nbsp;
Made by **Dmytro Bidlov** with love from [«Little Bit»](https://t.me/LittleBitUA) 🇺🇦

Спасибі Swery (Hidetaka Suehiro) за безсмертну, абсурдну й щемливу гру. ✦

</div>
