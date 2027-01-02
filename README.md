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

<img src="docs/screenshots/photo-emily.jpg" width="92%" alt="A picture made in the mod's photo mode"/>

</div>

---

> ### 🆕 Deadly Premonition 2: UltimateFIXDP2
> The second game now has a fix of its own: **[UltimateFIXDP2](https://github.com/LittleBitUA/UltimateFIXDP2)** — keyboard and mouse, button pictures, DualSense, graphics and world fixes, photo mode, all in the game's own Settings menu. Version 0.12.1 is a **public test**: [download it](https://github.com/LittleBitUA/UltimateFIXDP2/releases/latest), play, and [send us the report file](https://github.com/LittleBitUA/UltimateFIXDP2#-how-to-help-test-and-send-a-log).
> <br>🇺🇦 Друга частина тепер має власний фікс: **[UltimateFIXDP2](https://github.com/LittleBitUA/UltimateFIXDP2)** — клавіатура й миша, зображення кнопок, DualSense, виправлення графіки та світу, фоторежим, усе в меню налаштувань самої гри. Версія 0.12.1 — **публічний тест**: [завантажте](https://github.com/LittleBitUA/UltimateFIXDP2/releases/latest), пограйте й [надішліть файл звіту](https://github.com/LittleBitUA/UltimateFIXDP2#-як-допомогти-тест-і-лог).

---

## 🇬🇧 In English

One DLL in the game folder instead of DPfix, a stability fix, a map fix and a crash fix, for the Steam and GOG versions of the game (1.01b) on Windows, Steam Deck and Linux.
No installer: press **F10** in game and everything is there. The mod also gives the game 4 GB of memory by itself (from the second start).

> **Version 1.0.7.** Most features are tested in game, the rest are marked _experimental_; the Experimental tab holds what is unchecked and off by default. Back up `savedata\dp.sav` first.
> <br>Newest: an option that keeps the driving camera behind the car in a bend. **Work on the fix is paused until new feedback, test results or reports of faults arrive** — see [What's new](#whats-new). Earlier versions: [CHANGELOG.md](CHANGELOG.md).

<img src="docs/screenshots/f10-home.jpg" alt="The new F10 menu"/>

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
- ✨ **Graphics** — supersampling 1×–4×, horizon-based ambient occlusion (HBAO), SMAA and FXAA, adaptive sharpening (AMD RCAS), wet reflections, 16× anisotropic filtering, sharper shadows, longer draw distance (doors of buildings no longer missing from across the street)
- 📺 **Xbox 360 look** — the console's colour grading and TV gamma on top of the PC picture, and (experimental) the console's depth of field and soft focus
- 🌫️ **No more flickering far textures** — the game's camera wasted depth precision; far roads, roofs and decals no longer fight each other
- 💨 **The prologue's smoke is smoke again** — a dark smoke with grey wisps as on the console instead of a solid black blob (with a texture found by Darkanioid1997)
- 🌊 **The river has water again** — ripples, glints and reflection as on the Xbox 360 instead of a flat blue strip (in the scene by the river)
- 💡 **Street lamps lit from farther away** — the port puts their light out close to the camera; it now reaches twice as far, and farther if you set it (confirmed by a player)
- ↔️ **Before / after** — V (or L3) shows the picture with and without the mod's graphics, with a line you drag

#### Controls and camera

- 🎮 **DualSense** — USB and Bluetooth without Steam Input, **adaptive triggers per weapon and for the car** (gas on R2, brake on L2, each trigger tuned on its own), haptics for driving and shooting, PlayStation button icons
- 📳 **Rumble that works** — the PC port calculated vibration and never sent it to the gamepad
- 🔫 **Aim on L2, shoot on R2** — like a modern shooter, on Xbox pads too; prompts switch between keyboard and gamepad by themselves
- 🖱️ **Camera** — field of view in play, Xbox 360 quick turn, mouse sensitivity and inversion per axis
- 🎥 **Xbox 360 scene cameras** — in some places of the stages the camera becomes a fixed view of York from above or from the side, as on the console
- 🚙 **The car you drive** (_experimental_) — rows built on players' logs ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)): steering that eases off with speed, steering speed, engine pull and brake force (the port gives half of both at 60 FPS), tyre grip, a stability aid, less sideways grip while the car rides on two wheels, and a step-by-step record of a spin for reports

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
- 🤝 **Co-op: the whole story together** (_experimental, off by default_) — common cutscenes, talks, quests, items and enemies, a save file of its own; how it works: [11-co-op-story.md](docs/technical/11-co-op-story.md)
- 🌐 **Multiplayer for up to four** (_experimental_) — your own server or joining by address; every other player is a York of their own with a name, weapon, shots and car; rides together, fights, races, chat and commands on T
- 🎮 **A partner on the gamepad** (_experimental_) — a first try at local co-op: a second character walks by the gamepad while York keeps the keyboard and mouse

#### Mission editor

- 📝 **Quest editor** (_experimental_) — quests of your own, built in a browser page beside the running game: up to 16 steps (talks with a choice, lines, scenes of camera shots, places to reach, hours to wait, goals such as a fish caught, a darts score, an item, money, a drive or enemies beaten), rewards, branches, a map and a flow graph. The texts live in a plain file you can share; the talk runs in the game's own dialogue mode with your text in the game's own font.
- 🧱 **DPQuest Studio** (_experimental_) — a separate program that comes in the archive: blocks on a canvas, the links between them, the game's own map and "Run in the game". Opened from the game, it also shows the game's picture with a free camera, lists the objects around and lets you drag them, and plays the game's own sounds for a quest; its window is made of panes you arrange yourself. Quests are `.dpquest` files (data only), and a mod can bring them

#### Mods, updates and tools

- 🧩 **Mod library** — `UltimateFix\mods\<mod>\`: translations (SWERY Localization Tool files), texture packs, or any game file by its name (`fontwide.xpc`, `mes_all.mes`); order and on/off in F10, each mod a tile with its picture and description; a new mod folder appears without a restart, and a mod can name its GitHub repository to have its updates offered — see [Making a mod](#making-a-mod)
- 🔒 **Only game files** — a mod archive is checked when it is opened and when it is installed; programs and scripts are refused
- 🖼️ **The texture mod "Fix" by Darkanioid1997 comes with the mod** — the prologue's smoke texture and Greenvale signs from the Xbox 360 version, switched on by itself
- 🔄 **Updates itself** — a new version is offered on the start card; F9 downloads it, replaces the files and restarts the game
- 🎛️ **Settings panel** — F10, over the whole screen: eight sections with tabs, "Basic / All / Changed", a search (Ctrl+F) and a description beside every setting; most graphics settings change at once; works from a gamepad too
- 🧪 **Experimental tab** — what came out of comparing the game's code with the Xbox 360 build or out of players' reports and nobody has checked in the game yet (tip time, sun shadow distance, item effects by time and more), off by default; the car rows have a tab of their own, **Game and world → Car**
- 📊 **Tools** — an FPS panel and a frame statistics panel, placed and sized as you like, built-in profiler, crash dumps and a readable log for support
- 🇺🇦🇬🇧 **Interface languages** — Ukrainian and English come with the mod and are switched in the menu; every text is in a file in `UltimateFix\lang`, so anyone can add a language ([how](lang/README.md))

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
- 🎯 **Darts fly straight** — the game took a flying dart's tilt from how far
  its tip moved in a frame, and the tilt moves the tip: from about 120 FPS the
  dart jerked its point up and down. It also spun by the frame, not by the time. Now it
  flies point first at any frame rate. _Seen in the game (Steam)._
- 🪰 **Flies at high FPS** — the flies round York in a dirty suit moved by the
  frame: at 200 FPS they were over three times as fast as at 60. Now they fly
  as at 60 FPS. _Seen in the game (Steam)._
- 🔥 **Poses hold still at high FPS** — above 60 FPS the game rocked the pose at
  the end of an animation back and forth: the lid of York's lighter shook. Now
  it stands still. _Seen in the game (Steam)._
- 🕰️ **Clocks at high FPS** — the pendulums swung by the frame, nearly seven
  times as fast at 200 FPS as at 30. Now a full swing takes two seconds at any
  frame rate. _Seen in the game (Steam)._
- 📺 **TV static at high FPS** — a broken TV changed its static in every frame,
  200 times a second at 200 FPS. Now it does so 30 times a second at any frame
  rate. _Seen in the game (Steam)._
- 📺 **Steady TV picture** (off by default) — a TV that shows a programme goes
  between a lighter and a darker picture 30 times a second; with this the
  lighter one stays. _Seen in the game (Steam)._
- 🚬 **York stands still in the pause menu** — his hands, eyes and hair trembled
  there, most of all while he smokes to pass the time: the game shows that
  scene where its numbers are too coarse. _Seen in the game (Steam)._
- 👣 **Footsteps at high FPS** — above 60 FPS the game started the sound of a
  step, a blow or another movement two or three times in a row, and they
  distorted on top of each other. Now each starts once. _Heard in the game
  (Steam)._
- 🚪 **Skip getting in and out of the car** (off by default) — York is at the
  wheel or beside the car at once. The game has this skip itself on Start or
  Esc, with a fade; the option uses it every time, without the fade. _Seen in
  the game (Steam)._
- 🎥 **Camera behind the car** (off by default) — in a bend the game swings the
  driving camera aside with the steering. With the option it stays behind the
  car, and a second row sets how far it hangs back. _Seen in the game (Steam)._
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

### What's new

**1.0.7**

- **Camera behind the car** ([#52](https://github.com/LittleBitUA/UltimateFIXDP/pull/52)), by [Hat-Skeleton](https://github.com/Hat-Skeleton), who also made the changes of 1.0.5 and 1.0.6. Thank you! In a bend the game swings the driving camera aside with the steering, by up to 25°. With this option it stays behind the car. **Off by default**: **F10 → Game and world → Car → "Camera stays behind the car"**, `[Gameplay] CarCameraBehind`.
- **How far it hangs back** is up to you: **"Car camera lag, °"** right below it, from 3 (straight behind the car) to 30 (very loose), 10 by default, `[Gameplay] CarCameraLag`. Both change at once, without a restart. The right stick still looks around, and the view from inside the car stays as it was.
- _Hat-Skeleton has it working in the Steam version. In the GOG version nobody has run it yet, only its places in that `DP.exe` were checked; multiplayer is untried too._
- **Something wrong?** Open an [issue](https://github.com/LittleBitUA/UltimateFIXDP/issues) with `UltimateFix\ufx.log`, for the co-op from every player, and the `.dmp` file if the game crashed.

**1.0.6**

- **Two more changes by [Hat-Skeleton](https://github.com/Hat-Skeleton)**, who also made the fixes of 1.0.5. Thank you! Both change at once, without a restart. _Hat-Skeleton has both working in the Steam version; in the GOG version nobody has run them yet, only their places in its `DP.exe` were checked._
- **Footsteps at a high frame rate** ([#50](https://github.com/LittleBitUA/UltimateFIXDP/pull/50)): above 60 FPS the game started the sound of the same step two or three times in a row, and it distorted. Now each step sounds once at any frame rate. The same goes for the other sounds, effects and item actions that a movement carries, of every character. On by default: **F10 → Game and world → "Footsteps at high FPS"**, `[Fixes] MotionSoundFix`.
- **Skip getting in and out of the car** ([#51](https://github.com/LittleBitUA/UltimateFIXDP/pull/51)): York is at the wheel or beside the car at once. The game can skip this animation itself with Start or Esc; the option does it every time and without the fade. Scenes are not touched. **Off by default**: **F10 → Game and world → "Skip getting in and out of the car"**, `[Gameplay] SkipCarAnimations`. _The sound of the door may be missing. Not tried in multiplayer yet._
- **Something wrong?** Open an [issue](https://github.com/LittleBitUA/UltimateFIXDP/issues) with `UltimateFix\ufx.log`, for the co-op from every player, and the `.dmp` file if the game crashed.

Earlier versions: [CHANGELOG.md](CHANGELOG.md). The Releases page keeps only the newest version.

### Screenshots

_The new F10 menu, section by section:_

<table>
<tr>
<td><img src="docs/screenshots/f10-graphics.jpg" alt="Graphics section"/><br>Graphics: the quality in one row</td>
<td><img src="docs/screenshots/f10-controls.jpg" alt="Controls section, DualSense tab"/><br>Controls: DualSense and its triggers</td>
</tr>
<tr>
<td><img src="docs/screenshots/f10-mods.jpg" alt="Mods section"/><br>Mods: order, pictures, switches</td>
<td><img src="docs/screenshots/f10-lobby.jpg" alt="Multiplayer section, the lobby"/><br>Multiplayer: the lobby for four</td>
</tr>
</table>

<img src="docs/screenshots/online.jpg" alt="Online: York and another player, Travis, on the road by Greenvale"/>

_Online: each player has a figure of their own with a name, a health bar and a weapon. At the right, the new frame statistics panel._

<img src="docs/screenshots/multiplayer.jpg" alt="Multiplayer: York and a second player's figure"/>

_Multiplayer, in testing: York with a revolver and a stand-in player with a name and a health bar._

<img src="docs/screenshots/multiplayer-diner.jpg" alt="Multiplayer: two players in the diner"/>

_The same inside a building: `/go` and `/all` bring the players to the diner._

### The second game: UltimateFIXDP2

**[UltimateFIXDP2](https://github.com/LittleBitUA/UltimateFIXDP2)** is the same idea for _Deadly Premonition 2: A Blessing in Disguise_: one archive extracted into the game's folder, every setting in the game's own menu.

<img src="https://raw.githubusercontent.com/LittleBitUA/UltimateFIXDP2/main/docs/screenshots/menu-hub.jpg" width="92%" alt="UltimateFIXDP2: its section inside the game's own Settings menu"/>

- ⌨️ Keyboard and mouse without a gamepad, key rebinding, the keys you press shown in the game's prompts
- 🎮 Gamepad vibration, stick tuning, DualSense with adaptive triggers
- ✨ Resolution and window mode, frame limit, anti-aliasing, shadows, reflections, detail distance, compare with the original on F8
- 🏙️ World fixes: building shadows, power lines, passers-by detail, lamp shadows, corrected terrain
- 📷 Photo mode, cheats (off by default), custom quests with an editor, data-only mods

> **It is a public test (0.12.1), and it needs testers.** Part of it has been seen working in the game; what is new in 0.12, Steam Deck and AMD cards have not. Its README lists which is which.
> <br>**How to help:** install it, play for 10–20 minutes, then in the game open Settings → UltimateFIX → Saves and updates → **Report for a bug** and attach the file it writes (`BepInEx\UltimateFIXDP2\reports\report_*.txt`, personal data already removed) to [an issue](https://github.com/LittleBitUA/UltimateFIXDP2/issues/new). If the game does not reach the menu, send `BepInEx\LogOutput.log`. "Everything works on my system" is a useful report too.

It began from [Sui's hack](https://github.com/SuiMachine/Deadly-Premonition-2---Sui-s-hack) by Sui and is built on [BepInEx](https://github.com/BepInEx/BepInEx); the full credits are in [its CREDITS.md](https://github.com/LittleBitUA/UltimateFIXDP2/blob/main/CREDITS.md).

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
| **[Fira Sans](https://github.com/mozilla/Fira)** | Mozilla, Carrois | The typeface of the F10 menu (SIL Open Font License) |
| **Fix** (texture mod, shipped with the mod) | Darkanioid1997 | The smoke texture of the prologue and the Greenvale signs, from the Xbox 360 version; the finding that the PC port uses a black texture for the smoke |
| **[AMD FidelityFX FSR 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR)** | AMD | The RCAS formula of the adaptive sharpening, written in our own HLSL (MIT) |

🛠️ **Contributors:** **[Hat-Skeleton](https://github.com/Hat-Skeleton)**: the darts and the flies at a high frame rate (1.0.5), the footsteps and the car without the door animation (1.0.6), the camera behind the car (1.0.7).

🧪 **Testers:** **Gold flin**, **Tree Fan** and **EliParker**. Thank you for playing the unfinished builds and reporting everything that broke.

### 🤖 Who did what: Claude and Dmytro

Someone wrote to us: *"Claude, fix Deadly Premonition, make no mistakes."* So here it is, honestly.

**Claude** (Anthropic's AI model, working in Claude Code):
- wrote the mod's code: the patches and assembly stubs, the F10 menu, the updater, the checks that compare every patch with the real `DP.exe`. Every commit in this repository is co-authored by Claude, except those sent by contributors;
- read the decompiled game code and the bytes of `DP.exe`, looked for the causes of the bugs and the addresses to fix them at, and carried ideas from the projects above over into our own code;
- wrote the README, the release notes and the website, packs the test builds and the releases, and since 0.8 publishes fixes for reported issues and answers in the issues, under the rules Dmytro set;
- **cannot run the game.** Claude has never seen a frame of it live: everything was written blind, from code, logs and screenshots;
- **made mistakes.** A test build with the wrong DLL inside, a key that clashed with another feature, fixes that took several tries, a stability aid for the car that made the car worse (0.8.26). A person caught each of them in game.

**Dmytro Bidlov** («Little Bit»):
- came up with the project and decides what it is: what gets fixed first, what goes in and what is cut, the MIT license, the rule "our own code only", how the menu and the site look;
- played the test builds on Windows and sent back logs, screenshots, saves and shader dumps; without that, nobody would know that any of this works. Since 0.8 most of the testing is done by the players who report issues, and their logs are what the fixes are built on;
- made [DPRecomp](https://github.com/LittleBitUA/DPRecomp), the Xbox 360 recompilation the PC port is compared with, and the SWERY Localization Tool, and is making the Ukrainian translation this mod was built to carry;
- sets the rules of every release: a fix for a reported issue goes out at once, and whatever no person has checked in the game says so and sits on the Experimental tab, off by default.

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
> <br>**Linux / Steam Deck:** see [Steam Deck and Linux](#steam-deck-and-linux).

The release archive holds only the mod: `X3DAudio1_7.dll`, the `UltimateFix` folder and a short `README_UA.txt`. The source code is this repository. Newer versions: the mod asks GitHub at the start and offers **F9** to update itself (`[Menu] CheckUpdates=0` turns that off).

To uninstall, delete `X3DAudio1_7.dll` (and, for the 4 GB flag, put `DP.exe.bak` back as `DP.exe` or let Steam or GOG Galaxy verify the files).

### GOG version

Supported since **0.7.22**. It is the same download as for Steam: the mod looks at `DP.exe` and picks what fits it.

> **Played far less than on Steam.** Every place the mod changes has been checked against GOG's `DP.exe` on a computer, and players have since run it on GOG (the mod loads, gamepads work, the game was played into chapter 3). The author does not have the GOG version, so reports are welcome. Back up `savedata\dp.sav` first.

- **Install** as above: the files go into the GOG game folder, next to `DP.exe`. Then press **F10**.
- **It worked** when `UltimateFix\ufx.log` says `DP.exe 1.01b (GOG) recognised` and ends the start with `startup finished`.
- **Launcher:** as on Steam, the mod puts a quick start in place of `DPLauncher.exe` and keeps the original as `DPLauncher_original.exe`. Hold **Shift** while starting to open it; `[General] ReplaceLauncher=0` in `UltimateFix.ini` leaves it alone.
- **Repairing the game** in GOG Galaxy restores the original files; the mod does its 4 GB flag and quick start again at the next start.
- **Something fails?** Open an [issue](https://github.com/LittleBitUA/UltimateFIXDP/issues), say that it is the GOG version, and attach `UltimateFix\ufx.log` (and a `.dmp` file if there is one).

### Steam Deck and Linux

Players report that the mod works under Proton, the F10 menu included. The author develops and tests on Windows only, so reports are welcome.

1. Switch to **Desktop Mode** (Steam button → Power → Switch to Desktop).
2. Download the latest `UltimateFIXDP-*.zip` from [Releases](https://github.com/LittleBitUA/UltimateFIXDP/releases/latest).
3. Open the game's folder: in Steam, right-click the game → Manage → Browse local files. It is the folder that holds `DP.exe`.
4. Copy what is **inside** the archive's `UltimateFIXDP` folder into it. `X3DAudio1_7.dll` and the `UltimateFix` folder must end up next to `DP.exe`.
5. Tell Proton to load the mod's file instead of its own: right-click the game → Properties → General → Launch Options, and paste

   ```
   WINEDLLOVERRIDES="x3daudio1_7=n,b" %command%
   ```

6. Pick **GE-Proton** for the game (Properties → Compatibility → Force the use of a specific Steam Play compatibility tool). With Valve's Proton the game's videos do not play; that is a matter of the game under Proton, not of the mod. GE-Proton is installed with the ProtonUp-Qt app from the Discover store.
7. Start the game. **F10** opens the mod's menu: on the Deck, bind a back button to F10 (Steam button → Controller settings → Edit layout), or bring up the on-screen keyboard with Steam + X.

If the menu does not open, `UltimateFix/ufx.log` in the game's folder says what the mod did; when that file does not exist, the mod was not loaded and step 5 is the place to look. To remove the mod, delete `X3DAudio1_7.dll` and the `UltimateFix` folder and clear the launch options.

### Keys

| Key | Action |
|---|---|
| **F10** | Settings menu |
| **In the menu** | **Q / E** the section, **Tab** the tab, arrows and **Enter** change a setting, **Del** its default, **Ctrl+F** search, **V** before / after, **F1** the whole description, **R** the restart while settings wait for one, **Esc** back to the game |
| **View + Menu** (DualSense: **Create + Options**) | Settings menu on a gamepad: the D-pad or left stick moves, A / Cross picks, B / Circle closes, LB / RB the section, LT / RT the tab, X / Square the default (on the Mods page the mod's folder), Y / Triangle search, R3 the whole description, L3 before / after (`[Menu] PadControl`) |
| **F7** | Set a waypoint (on the pause map or in the world) · **Shift+F7** removes it · **Ctrl+F7** to the game's objective |
| **Shift+S** | Quick turn (on a pad: the Xbox 360 combination) |
| **F6** | Photo mode |
| **F5** / **F4** | Free camera only / hide the HUD in photo mode |
| **F11** | Screenshot (PNG, without the menu) |
| **F9** | Profiler (writes a profile to the log) |

### Making a mod

A mod is a folder in `UltimateFix\mods\` (next to `DP.exe`). F10 → Mods lists every mod with its picture, name, version and author; the selected one gets a card with its picture as a band across the top and its description. What a mod folder can hold:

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
4. Restart the game: the mods are read at start. F10 → Mods shows the picture as a square in the list and its middle as a band in the card. The log says `mods: <folder>: cover cover.png found`.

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

Technical documentation: [docs/technical/](docs/technical/). A map of the executable (every function, its class, what is known about it; tables of names, no game code): [15-executable-map.md](docs/technical/15-executable-map.md). The save file is mapped field by field in [10-save-format.md](docs/technical/10-save-format.md), with a reader in `tools/dpsave.py`. How the game keeps its story, runs its scenes and enemies, and how the co-op shares them: [11-co-op-story.md](docs/technical/11-co-op-story.md). The language of the game's event scripts, all commands and a decompiler: [12-event-scripts.md](docs/technical/12-event-scripts.md). The format of the 3D models, and a tool that turns a model into a file for Blender and back: [14-models.md](docs/technical/14-models.md) (a changed model has not run in the game yet). Another one is [the comparison with the Xbox 360 build](docs/technical/09-xbox-360-comparison.md): what differs from the console, what the mod changes, and what is still unchecked. Its section 14 (December 2026) compares the console's own data files with the PC ones: the picture table (the same on both, read by `tools/screenpea.py`), the scripts (the same but for three bytes), the console's final shader in full, and why the console picture is blurrier. The scripts that read the game's formats (archives, event scripts, text, parameter tables, object placement, 3D models, saves, the shaders of both versions, the console's packages) and the ones that took the measurements are in [tools/](tools/README.md); they hold no game data. The same story for players is on the site: [How it was fixed](https://ultimatefixdp.github.io/analysis.html).

```bash
make                                  # build/X3DAudio1_7.dll
make test DPEXE=/path/to/DP.exe       # checks every patch site against a real DP.exe
```

Stack: **freestanding C++17** (mingw-w64 i686, no C runtime; imports only `kernel32`, `user32`, `gdi32`),
a proxy `X3DAudio1_7.dll` that passes audio calls on to the real library and patches the game in memory.
Every patch checks the game's bytes first: if they differ, only that patch switches itself off.

---

## 🇺🇦 Українською

Одна DLL у теці гри замість DPfix, фіксу стабільності, фіксу мапи й фіксу вильотів, для версій гри зі Steam і GOG (1.01b) на Windows, Steam Deck і Linux.
Без інсталятора: натисніть **F10** у грі, і все там. Мод також сам дає грі 4 ГБ пам'яті (з другого запуску).

> **Версія 1.0.7.** Більшість функцій перевірено в грі, решту позначено як _експериментальні_; у вкладці «Експериментальне» зібрано неперевірене, типово вимкнене. Спершу зробіть копію `savedata\dp.sav`.
> <br>Найновіше: параметр, із яким камера в поворотах лишається позаду машини. **Роботу над фіксом призупинено, доки не з'являться нові відгуки, результати тестів або повідомлення про помилки** — див. [Що нового](#що-нового). Попередні версії: [CHANGELOG_UA.md](CHANGELOG_UA.md).

<img src="docs/screenshots/f10-home.jpg" alt="Нове меню F10"/>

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
- ✨ **Графіка** — суперсемплінг 1×–4×, затінення по горизонту (HBAO), SMAA і FXAA, адаптивна різкість (AMD RCAS), мокрі відбиття, анізотропна фільтрація 16×, чіткіші тіні, більша дальність промальовування (двері будівель більше не зникають через дорогу)
- 📺 **Вигляд Xbox 360** — кольорокорекція й гамма телевізора консолі поверх картинки PC, а також (експериментально) консольні глибина різкості й м'який фокус
- 🌫️ **Далекі текстури більше не блимають** — камера гри марнувала точність глибини; далекі дороги, дахи й написи більше не «перебивають» одне одного
- 💨 **Дим у пролозі знову дим** — темний дим із сірими пасмами, як на консолі, замість суцільної чорної плями (з текстурою, яку знайшов Darkanioid1997)
- 🌊 **У річці знову є вода** — брижі, відблиски й відбиття, як на Xbox 360, замість пласкої синьої смуги (у сцені біля річки)
- 💡 **Ліхтарі світять здалеку** — порт гасить їхнє світло близько від камери; тепер воно сягає вдвічі далі, а за бажанням і ще далі (підтвердив гравець)
- ↔️ **До / після** — V (або L3) показує картинку з графікою мода і без неї, з лінією, яку можна тягнути

#### Керування й камера

- 🎮 **DualSense** — USB і Bluetooth без Steam Input, **адаптивні триґери під кожну зброю й для машини** (газ на R2, гальмо на L2, кожен триґер налаштовується окремо), відгук у машині й при пострілах, іконки кнопок PlayStation
- 📳 **Вібрація, яка працює** — PC-порт рахував її, але не надсилав на ґеймпад
- 🔫 **Приціл на L2, постріл на R2** — як у сучасних шутерах, і на Xbox-падах; підказки самі перемикаються між клавіатурою й ґеймпадом
- 🖱️ **Камера** — кут огляду в грі, швидкий розворот як на Xbox 360, чутливість миші й інверсія по кожній осі
- 🎥 **Камери сцен з Xbox 360** — у деяких місцях рівнів камера стає нерухомим видом на Йорка згори або збоку, як на консолі
- 🚙 **Машина, якою ви керуєте** (_експериментально_) — рядки, побудовані на логах гравців ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)): кермо, що слабшає зі швидкістю, швидкість керма, тяга двигуна й сила гальм (порт дає половину обох на 60 FPS), зчеплення шин, стабілізація, менше бічне зчеплення, поки машина їде на двох колесах, і покроковий запис розвороту для звітів

#### Мапа, сюжет і жителі

- 🗺️ **Повна мапа паузи** — усі 64 плитки, нормальний масштаб, північ угорі
- 📍 **Мітки** — F7 ставить мітку; відстань ігровим шрифтом і рідні стрілки гри на мінімапі (_стрілки експериментальні_)
- 📖 **Сюжет і жителі** — де ви в сюжеті й куди йти далі, побічні завдання і розклад кожного жителя Ґрінвейла

#### Фоторежим

- 📷 **Камера і картинка** — вільна камера, заморожений час, 13 фільтрів із зерном, сепією, аберацією та кінорамкою, власні пресети, кут огляду й нахил, знімки PNG з інтерфейсом або без
- 🧍 **Персонаж поруч із Йорком** — будь-хто з 49 жителів Ґрінвейла у сцені як нерухома фігура: пересувається й повертається вручну, має власну анімацію тіла й міміку; у збереження не потрапляє
- 🎭 **Йорк, яким ви його хочете** — зсунутий, піднятий і повернутий від місця, де стояв; будь-яка анімація тіла на вибраному кадрі або в русі; обличчя з названих частин (емоція, брови, повіки, рот); усі 30 костюмів в одному рядку, одягаються під час гортання

#### Читкоди, спавнер і напарник

- 🧰 **Читкоди** — гроші, час доби, погода, набої, невразливість, політ Йорка (F3)
- 👥 **Грати за** іншого персонажа, за якого гра сама дає грати, з його моделлю й анімаціями, у вільній грі
- 🚗 **Спавнер** — будь-яка з 16 машин гри за назвою перед Йорком; будь-який предмет за номером і назвою
- 🤝 **Кооператив: уся історія разом** (_експериментально, типово вимкнено_) — спільні заставки, розмови, завдання, предмети й вороги, окремий файл збереження; як це працює: [11-co-op-story.md](docs/technical/11-co-op-story.md)
- 🌐 **Мультиплеєр до чотирьох гравців** (_експериментально_) — свій сервер або підключення за адресою; кожен інший гравець — окремий Йорк з ім'ям, зброєю, пострілами й машиною; спільні поїздки, бої, перегони, чат і команди на T
- 🎮 **Напарник із ґеймпада** (_експериментально_) — перша проба локального кооперативу: другий персонаж ходить за ґеймпадом, а Йорк лишається на клавіатурі й миші

#### Редактор місій

- 📝 **Редактор квестів** (_експериментально_) — власні квести, які складаються на сторінці в браузері поруч із запущеною грою: до 16 кроків (розмови з вибором, репліки, заставки з кадрів камери, місця, куди треба дійти, години, яких треба дочекатися, цілі на кшталт спійманої риби, очок у дартсі, предмета, грошей, поїздки чи здоланих ворогів), нагороди, розгалуження, мапа і граф ходу. Тексти лежать у звичайному файлі, яким можна ділитися; розмова йде у власному режимі діалогу гри, вашим текстом і шрифтом гри.
- 🧱 **DPQuest Studio** (_експериментально_) — окрема програма, що йде в архіві: блоки на полотні, зв'язки між ними, власна мапа гри і «Запустити в грі». Відкрита з гри, вона ще й показує кадр гри з вільною камерою, список об'єктів довкола, які можна тягати, і грає звуки самої гри для квесту; її вікно складається з панелей, які ви розставляєте самі. Квести — це файли `.dpquest` (лише дані), і мод може приносити їх із собою

#### Моди, оновлення й інструменти

- 🧩 **Бібліотека модів** — `UltimateFix\mods\<мод>\`: переклади (файли SWERY Localization Tool), текстурні паки або будь-який файл гри за іменем (`fontwide.xpc`, `mes_all.mes`); порядок і вмикання в F10, кожен мод — плитка зі своєю картинкою й описом; нова тека мода з'являється без перезапуску, а мод може вказати свій репозиторій на GitHub, і тоді сторінка пропонує його оновлення — див. [Як зробити мод](#як-зробити-мод)
- 🔒 **Лише файли гри** — архів мода перевіряється під час відкриття і під час встановлення; програми й скрипти відхиляються
- 🖼️ **Текстурний мод «Fix» від Darkanioid1997 іде разом із модом** — текстура диму прологу й вивіски Greenvale з версії для Xbox 360, вмикається сам
- 🔄 **Оновлюється сам** — нову версію мод пропонує на стартовій плашці; F9 завантажує її, замінює файли й перезапускає гру
- 🎛️ **Панель налаштувань** — F10, на весь екран: вісім розділів із вкладками, «Основне / Усе / Змінені», пошук (Ctrl+F) й опис поруч із кожним налаштуванням; більшість налаштувань графіки діє одразу; працює і з ґеймпада
- 🧪 **Вкладка «Експериментальне»** — те, що дало порівняння коду гри з версією для Xbox 360 або звіти гравців і чого в грі ще ніхто не перевірив (час підказок, дальність тіней сонця, дія предметів за часом та інше), типово вимкнене; рядки машини мають свою вкладку, **Гра і світ → Машина**
- 📊 **Інструменти** — панель FPS і панель статистики кадру з власним місцем і розміром, вбудований профайлер, дампи крашів і зрозумілий журнал для підтримки
- 🇺🇦🇬🇧 **Мови інтерфейсу** — українська та англійська йдуть із модом і перемикаються в меню; кожен текст лежить у файлі в `UltimateFix\lang`, тож мову може додати будь-хто ([як](lang/README.md))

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
- 🎯 **Дротики летять рівно** — гра рахувала нахил дротика за рухом його вістря
  від кадру до кадру, а нахил рухає вістря: приблизно від 120 FPS дротик
  смикався в польоті. Тепер він летить вістрям уперед на будь-якому FPS.
  _Бачили в грі (Steam)._
- 🪰 **Мухи на високому FPS** — мухи довкола Йорка в брудному костюмі рухалися
  за кадрами: на 200 FPS утричі швидше, ніж на 60. Тепер вони літають як на
  60 FPS. _Бачили в грі (Steam)._
- 👣 **Звуки кроків на високому FPS** — вище 60 FPS гра запускала звук кроку,
  удару чи іншого руху два-три рази поспіль, і вони спотворювалися. Тепер
  кожен звучить один раз. _Чули в грі (Steam)._
- 🚪 **Без анімації посадки в машину** (типово вимкнено) — Йорк одразу за кермом
  або біля машини. Гра й сама вміє пропускати анімацію (Start або Esc, із
  затемненням); параметр робить це щоразу й без затемнення. _Бачили в грі
  (Steam)._
- 🎥 **Камера позаду машини** (типово вимкнено) — у поворотах гра відводить
  камеру вбік разом із кермом. З цим параметром вона лишається позаду машини,
  а другий пункт задає, наскільки вона відстає. _Бачили в грі (Steam)._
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

### Що нового

**1.0.7**

- **Камера позаду машини** ([#52](https://github.com/LittleBitUA/UltimateFIXDP/pull/52)), автор — [Hat-Skeleton](https://github.com/Hat-Skeleton), чиї зміни були й у 1.0.5 та 1.0.6. Дякуємо! У поворотах гра відводить камеру машини вбік разом із кермом, до 25°. З цим параметром вона лишається позаду машини. **Типово вимкнено**: **F10 → Гра і світ → Машина → «Камера тримається за машиною»**, `[Gameplay] CarCameraBehind`.
- **Наскільки камера відстає**, вирішуєте ви: пункт **«Відставання камери машини, °»** одразу нижче, від 3 (рівно позаду машини) до 30 (дуже вільно), типово 10, `[Gameplay] CarCameraLag`. Обидва пункти діють одразу, без перезапуску. Правим стіком, як і раніше, можна озирнутися, а вид із салону не змінився.
- _Hat-Skeleton підтверджує, що у версії Steam це працює. У версії GOG цього ще ніхто не запускав, перевірено лише місця в її `DP.exe`; у мультиплеєрі теж не перевірено._
- **Щось не так?** Напишіть у [звернення](https://github.com/LittleBitUA/UltimateFIXDP/issues) і додайте `UltimateFix\ufx.log`, для кооперативу від кожного гравця, та файл `.dmp`, якщо гра вилетіла.

**1.0.6**

- **Ще дві зміни від [Hat-Skeleton](https://github.com/Hat-Skeleton)**, чиї виправлення були й у 1.0.5. Дякуємо! Обидві вмикаються й вимикаються одразу, без перезапуску. _Hat-Skeleton підтверджує, що обидві працюють у версії Steam; у версії GOG їх ще ніхто не запускав, перевірено лише їхні місця в її `DP.exe`._
- **Звуки кроків на високому FPS** ([#50](https://github.com/LittleBitUA/UltimateFIXDP/pull/50)): вище 60 FPS гра запускала звук того самого кроку два-три рази поспіль, і він спотворювався. Тепер кожен крок звучить один раз на будь-якому FPS. Те саме стосується інших звуків, ефектів і дій із предметами, прив'язаних до рухів усіх персонажів. Типово ввімкнено: **F10 → Гра і світ → «Звуки кроків на високому FPS»**, `[Fixes] MotionSoundFix`.
- **Без анімації посадки в машину** ([#51](https://github.com/LittleBitUA/UltimateFIXDP/pull/51)): Йорк одразу опиняється за кермом або біля машини. Гра й сама вміє пропускати цю анімацію кнопкою Start або Esc; параметр робить це щоразу й без затемнення. Сюжетних сцен не змінює. **Типово вимкнено**: **F10 → Гра і світ → «Без анімації посадки в машину»**, `[Gameplay] SkipCarAnimations`. _Звуку дверей може не бути. У мультиплеєрі ще не перевірено._
- **Щось не так?** Напишіть у [звернення](https://github.com/LittleBitUA/UltimateFIXDP/issues) і додайте `UltimateFix\ufx.log`, для кооперативу від кожного гравця, та файл `.dmp`, якщо гра вилетіла.

Попередні версії: [CHANGELOG_UA.md](CHANGELOG_UA.md). На сторінці Releases лежить лише найновіша версія.

### Знімки

_Нове меню F10 за розділами:_

<table>
<tr>
<td><img src="docs/screenshots/f10-graphics.jpg" alt="Розділ «Графіка»"/><br>Графіка: якість одним рядком</td>
<td><img src="docs/screenshots/f10-controls.jpg" alt="Розділ «Керування», вкладка DualSense"/><br>Керування: DualSense і його триґери</td>
</tr>
<tr>
<td><img src="docs/screenshots/f10-mods.jpg" alt="Розділ «Моди»"/><br>Моди: порядок, картинки, перемикачі</td>
<td><img src="docs/screenshots/f10-lobby.jpg" alt="Розділ «Мультиплеєр», лобі"/><br>Мультиплеєр: лобі на чотирьох</td>
</tr>
</table>

<img src="docs/screenshots/online.jpg" alt="Онлайн: Йорк та інший гравець, Travis, на дорозі біля Ґрінвейла"/>

_Онлайн: у кожного гравця своя постать з ім'ям, смужкою здоров'я та зброєю. Праворуч нова панель статистики кадру._

<img src="docs/screenshots/multiplayer.jpg" alt="Мультиплеєр: Йорк і фігура другого гравця"/>

_Мультиплеєр, тестуємо: Йорк із револьвером і бот замість другого гравця, з ім'ям і смужкою здоров'я._

<img src="docs/screenshots/multiplayer-diner.jpg" alt="Мультиплеєр: двоє гравців у закусочній"/>

_Те саме в приміщенні: `/go` і `/all` приводять гравців до закусочної._

### Друга частина: UltimateFIXDP2

**[UltimateFIXDP2](https://github.com/LittleBitUA/UltimateFIXDP2)** — та сама ідея для _Deadly Premonition 2: A Blessing in Disguise_: один архів, розпакований у теку гри, і всі налаштування у власному меню гри.

<img src="https://raw.githubusercontent.com/LittleBitUA/UltimateFIXDP2/main/docs/screenshots/menu-hub.jpg" width="92%" alt="UltimateFIXDP2: розділ фіксу в меню налаштувань самої гри"/>

- ⌨️ Клавіатура й миша без ґеймпада, перепризначення клавіш, у підказках гри — клавіші, які ви справді тиснете
- 🎮 Вібрація ґеймпада, налаштування стіків, DualSense з адаптивними тригерами
- ✨ Роздільність і режим вікна, ліміт кадрів, згладжування, тіні, відбиття, дальність деталей, порівняння з оригіналом на F8
- 🏙️ Виправлення світу: тіні будівель, дроти, деталізація перехожих, тіні ламп, виправлений рельєф
- 📷 Фоторежим, чити (типово вимкнені), власні завдання з редактором, моди лише з даних

> **Це публічний тест (0.12.1), і йому потрібні тестувальники.** Частину бачено у грі; нове у 0.12, Steam Deck і карти AMD — ні. У його README сказано, що є що.
> <br>**Як допомогти:** встановіть, пограйте 10–20 хвилин, потім у грі відкрийте Налаштування → UltimateFIX → Збереження та оновлення → **Звіт про помилку** й додайте файл, який він запише (`BepInEx\UltimateFIXDP2\reports\report_*.txt`, особисті дані вже прибрано), до [звернення](https://github.com/LittleBitUA/UltimateFIXDP2/issues/new). Якщо гра не доходить до меню — надішліть `BepInEx\LogOutput.log`. «У мене все працює» — теж корисний звіт.

Він почався з [Sui's hack](https://github.com/SuiMachine/Deadly-Premonition-2---Sui-s-hack) від Sui й збудований на [BepInEx](https://github.com/BepInEx/BepInEx); усі автори — у [його CREDITS.md](https://github.com/LittleBitUA/UltimateFIXDP2/blob/main/CREDITS.md).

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
| **[Fira Sans](https://github.com/mozilla/Fira)** | Mozilla, Carrois | Шрифт меню F10 (ліцензія SIL Open Font License) |
| **Fix** (текстурний мод, іде разом із модом) | Darkanioid1997 | Текстура диму прологу й вивіски Greenvale з версії для Xbox 360; знахідка, що комп'ютерна версія малює дим чорною текстурою |
| **[AMD FidelityFX FSR 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR)** | AMD | Формула RCAS для адаптивної різкості, переписана нашим власним HLSL (MIT) |

🛠️ **Учасники:** **[Hat-Skeleton](https://github.com/Hat-Skeleton)**: дротики й мухи на високому FPS (1.0.5), звуки кроків і посадка в машину без анімації (1.0.6), камера позаду машини (1.0.7).

🧪 **Тестувальники:** **Gold flin**, **Tree Fan** і **EliParker**. Дякуємо, що грали в недороблені збірки й повідомляли про все, що ламалось.

### 🤖 Хто що робив: Claude і Dmytro

Нам написали: *«Claude, fix Deadly Premonition, make no mistakes»*. Тож чесно.

**Claude** (ШІ-модель Anthropic, працює в Claude Code):
- написав код мода: правки й асемблерні вставки, меню F10, оновлювач, перевірки, які звіряють кожну правку зі справжнім `DP.exe`. Кожен коміт у цьому репозиторії, крім надісланих учасниками, має Claude як співавтора;
- читав декомпільований код гри й байти `DP.exe`, шукав причини багів і адреси, де їх виправити, переносив ідеї з проєктів вище у власний код;
- написав README, описи релізів і сайт, пакує тестові збірки й релізи, а від 0.8 сам публікує виправлення за зверненнями гравців і відповідає в issues, за правилами, які встановив Dmytro;
- **не може запустити гру.** Claude жодного разу не бачив її наживо: усе написано наосліп, з коду, логів і скриншотів;
- **помилявся.** Тестова збірка з не тим DLL усередині, клавіша, що заважала іншій функції, виправлення, які вдавалися не з першого разу, стабілізація машини, від якої машина стала гіршою (0.8.26). Кожну таку помилку в грі знайшла людина.

**Dmytro Bidlov** («Little Bit»):
- придумав проєкт і вирішує, яким він буде: що виправляти першим, що додати, а що прибрати, ліцензія MIT, правило «лише власний код», вигляд меню й сайту;
- проходив тестові збірки на Windows і надсилав логи, скриншоти, збереження й дампи шейдерів; без цього ніхто б не знав, що хоч щось тут працює. Від 0.8 більшість перевірок роблять гравці, які повідомляють про проблеми, і саме на їхніх логах побудовано виправлення;
- зробив [DPRecomp](https://github.com/LittleBitUA/DPRecomp), рекомпіляцію версії для Xbox 360, з якою порівнюємо PC-порт, і SWERY Localization Tool, і робить український переклад, заради якого цей мод і з'явився;
- встановлює правила кожного релізу: виправлення за зверненням гравця виходить одразу, а все, чого в грі не перевірила людина, так і позначено й лежить у вкладці «Експериментальне», типово вимкнене.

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
> <br>**Linux / Steam Deck:** див. [Steam Deck і Linux](#steam-deck-і-linux).

В архіві релізу лише мод: `X3DAudio1_7.dll`, тека `UltimateFix` і коротка `README_UA.txt`. Вихідний код — у цьому репозиторії. Нові версії: на старті мод питає GitHub і пропонує **F9**, щоб оновитися самому (`[Menu] CheckUpdates=0` вимикає це).

Щоб видалити мод, видаліть `X3DAudio1_7.dll` (а щоб прибрати прапор 4 ГБ, поверніть `DP.exe.bak` як `DP.exe` або перевірте файли в Steam чи GOG Galaxy).

### Версія з GOG

Підтримується з **0.7.22**. Архів той самий, що й для Steam: мод дивиться на `DP.exe` і вмикає те, що йому підходить.

> **Зіграно значно менше, ніж на Steam.** Кожне місце, яке мод змінює, звірене на комп'ютері з `DP.exe` від GOG, і відтоді гравці запускали мод на GOG (мод завантажується, ґеймпади працюють, гру пройдено до третього розділу). Автор версії з GOG не має, тож звіти вітаються. Спершу зробіть копію `savedata\dp.sav`.

- **Встановлення** як вище: файли кладуться в теку гри з GOG, поруч із `DP.exe`. Далі натисніть **F10**.
- **Усе гаразд**, коли в `UltimateFix\ufx.log` є `DP.exe 1.01b (GOG) recognised`, а запуск завершується рядком `startup finished`.
- **Лаунчер:** як і в Steam, мод ставить швидкий запуск замість `DPLauncher.exe`, а оригінал лишає як `DPLauncher_original.exe`. Затисніть **Shift** під час запуску, щоб відкрити його; `[General] ReplaceLauncher=0` в `UltimateFix.ini` взагалі його не чіпає.
- **Відновлення файлів** у GOG Galaxy повертає оригінали; прапор 4 ГБ і швидкий запуск мод зробить знову з наступного запуску.
- **Щось не працює?** Відкрийте [issue](https://github.com/LittleBitUA/UltimateFIXDP/issues), напишіть, що це GOG-версія, і додайте `UltimateFix\ufx.log` (та файл `.dmp`, якщо він є).

### Steam Deck і Linux

За словами гравців, мод працює під Proton, разом із меню F10. Автор розробляє й перевіряє мод лише на Windows, тож звіти дуже доречні.

1. Перейдіть у **режим робочого стола** (кнопка Steam → Живлення → Перейти до робочого стола).
2. Завантажте останній `UltimateFIXDP-*.zip` з [Releases](https://github.com/LittleBitUA/UltimateFIXDP/releases/latest).
3. Відкрийте теку гри: у Steam клацніть гру правою кнопкою → Керування → Переглянути локальні файли. Це тека, де лежить `DP.exe`.
4. Скопіюйте туди те, що лежить **усередині** теки `UltimateFIXDP` з архіву. `X3DAudio1_7.dll` і тека `UltimateFix` мають опинитися поруч із `DP.exe`.
5. Скажіть Proton брати файл мода замість власного: клацніть гру правою кнопкою → Властивості → Загальні → Параметри запуску і вставте

   ```
   WINEDLLOVERRIDES="x3daudio1_7=n,b" %command%
   ```

6. Виберіть для гри **GE-Proton** (Властивості → Сумісність → Примусово використовувати певний інструмент сумісності Steam Play). Зі звичайним Proton від Valve не відтворюються ролики гри; це справа гри під Proton, не мода. GE-Proton встановлюється програмою ProtonUp-Qt з магазину Discover.
7. Запустіть гру. **F10** відкриває меню мода: на Deck призначте F10 на задню кнопку (кнопка Steam → Налаштування контролера → Редагувати розкладку) або викличте екранну клавіатуру через Steam + X.

Якщо меню не відкривається, у файлі `UltimateFix/ufx.log` у теці гри записано, що зробив мод; якщо цього файла немає, мод не завантажився, і шукати треба в кроці 5. Щоб прибрати мод, видаліть `X3DAudio1_7.dll` і теку `UltimateFix` та очистіть параметри запуску.

### Клавіші

| Клавіша | Дія |
|---|---|
| **F10** | Меню налаштувань |
| **У меню** | **Q / E** розділ, **Tab** вкладка, стрілки й **Enter** міняють налаштування, **Del** типове значення, **Ctrl+F** пошук, **V** до / після, **F1** увесь опис, **R** перезапуск, коли на нього чекають налаштування, **Esc** назад у гру |
| **View + Menu** (DualSense: **Create + Options**) | Меню налаштувань на ґеймпаді: хрестовина або лівий стік ходять, A / хрестик вибирає, B / коло закриває, LB / RB розділ, LT / RT вкладка, X / квадрат типове значення (на сторінці «Моди» тека мода), Y / трикутник пошук, R3 увесь опис, L3 до / після (`[Menu] PadControl`) |
| **F7** | Поставити мітку (на мапі паузи або у світі) · **Shift+F7** прибирає · **Ctrl+F7** на ціль гри |
| **Shift+S** | Швидкий розворот (на ґеймпаді: комбінація Xbox 360) |
| **F6** | Фоторежим |
| **F5** / **F4** | Лише вільна камера / сховати HUD у фоторежимі |
| **F11** | Знімок екрана (PNG, без меню) |
| **F9** | Профайлер (пише профіль у журнал) |

### Як зробити мод

Мод — це тека в `UltimateFix\mods\` (поруч із `DP.exe`). F10 → Моди показує кожен мод із картинкою, назвою, версією й автором; вибраний мод отримує картку з картинкою смугою вгорі й описом. Що може лежати в теці мода:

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
4. Перезапустіть гру: моди читаються на старті. F10 → Моди покаже картинку квадратом у списку, а її середину смугою в картці. У журналі буде `mods: <тека>: cover cover.png found`.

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

Технічна документація (англійською): [docs/technical/](docs/technical/). Мапа виконуваного файлу (кожна функція, її клас і що про неї відомо; таблиці назв, без коду гри): [15-executable-map.md](docs/technical/15-executable-map.md). Файл збереження розписано по полях у [10-save-format.md](docs/technical/10-save-format.md), читає його `tools/dpsave.py`. Як гра тримає історію, веде сцени й ворогів і як кооператив робить їх спільними: [11-co-op-story.md](docs/technical/11-co-op-story.md). Мова сценаріїв подій гри, усі команди й декомпілятор: [12-event-scripts.md](docs/technical/12-event-scripts.md). Формат 3D-моделей і скрипт, що перетворює модель на файл для Blender і назад: [14-models.md](docs/technical/14-models.md) (змінену модель у грі ще не запускали). Ще один документ — [порівняння з версією для Xbox 360](docs/technical/09-xbox-360-comparison.md): що відрізняється від консолі, що змінює мод і що ще не перевірено. Його розділ 14 (грудень 2026) порівнює власні файли даних консолі з файлами ПК: таблицю картинки (однакова на обох, читає її `tools/screenpea.py`), скрипти (однакові, крім трьох байтів), фінальний шейдер консолі повністю і те, чому картинка на консолі розмитіша. Скрипти, що читають формати гри (архіви, сценарії подій, текст, таблиці параметрів, розстановку об'єктів, 3D-моделі, збереження, шейдери обох версій, пакети консолі), і ті, якими робили виміри, лежать у [tools/](tools/README.md); ігрових даних у них немає. Те саме простішою мовою — на сайті: [Як це виправлялося](https://ultimatefixdp.github.io/analysis.html).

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
