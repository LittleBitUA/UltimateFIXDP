# 04. Fixes: input, world, gameplay, map and tools

This document lists every fix and restored feature of UltimateFIXDP that deals with the controller and the mouse, with what the world shows and how far, with gameplay rules the PC port lost, with the pause map and waypoints, and with the tools built on the same hooks (free camera, cheats, text tools, mod manager, launcher replacement, updater). Each entry says what a player saw, what the code of `DP.exe` 1.01b (Steam, 32-bit, image base 0x400000) does, what the mod changes, where the mod's code is, and whether it was seen working in the game. The author cannot run the game; a tester plays the builds. "Confirmed in the game by the tester" means the tester said so, "not confirmed in the game" means the entry shipped on the strength of static analysis and host tests. The mod's own mistakes are described as such. Tools are written in the same form: their "symptom" is what the port lacks.

Conventions: addresses are virtual addresses in `DP.exe` 1.01b, written `0x503FA7`; a function is named by its address, `FUN_00503C60`. An ini key is written `[Section] Key=default` and lives in `UltimateFix.ini`. Every patch is applied only when the bytes at the place are the expected ones (`src/sites.h`); otherwise it is skipped and the log says so.

## Contents

1. [The pad input path](#1-the-pad-input-path)
   - [1.1 How the game reads a pad, and the mod's one hook](#11-how-the-game-reads-a-pad-and-the-mods-one-hook)
   - [1.2 The default bindings problem](#12-the-default-bindings-problem)
   - [1.3 Automatic keyboard / pad switching](#13-automatic-keyboard--pad-switching)
   - [1.4 XInput fallback](#14-xinput-fallback)
   - [1.5 Sony layout](#15-sony-layout)
   - [1.6 Native DualSense input](#16-native-dualsense-input)
   - [1.7 DualSense output](#17-dualsense-output)
   - [1.8 Vibration the port never sent](#18-vibration-the-port-never-sent)
   - [1.9 Synthetic haptics](#19-synthetic-haptics)
   - [1.10 Adaptive triggers](#110-adaptive-triggers)
   - [1.11 Stick profile](#111-stick-profile)
   - [1.12 Low-latency polling](#112-low-latency-polling)
   - [1.13 Mouse speed and inversion](#113-mouse-speed-and-inversion)
   - [1.14 Button icons](#114-button-icons)
   - [1.15 Keys while the game is not in front (0.7.20)](#115-keys-while-the-game-is-not-in-front-0720)
   - [1.16 Snap to the nearest enemy with R3](#116-snap-to-the-nearest-enemy-with-r3)
2. [Trigger layouts](#2-trigger-layouts)
   - [2.1 Aim and fire on the triggers (TriggerFire)](#21-aim-and-fire-on-the-triggers-triggerfire)
   - [2.2 Gas and brake on the triggers (TriggerDrive)](#22-gas-and-brake-on-the-triggers-triggerdrive)
   - [2.3 Siren / boost lost with trigger driving](#23-siren--boost-lost-with-trigger-driving)
   - [2.4 Analog gas and brake (AnalogTriggers)](#24-analog-gas-and-brake-analogtriggers)
   - [2.5 SwapTriggers](#25-swaptriggers)
3. [Gameplay restored or corrected](#3-gameplay-restored-or-corrected)
   - [3.1 Combat strafe](#31-combat-strafe)
   - [3.2 Quick turn](#32-quick-turn)
   - [3.3 Lock-on aim height](#33-lock-on-aim-height)
   - [3.4 Aim limit tolerance](#34-aim-limit-tolerance)
   - [3.5 Difficulty](#35-difficulty)
   - [3.6 Flash effects at console speed](#36-flash-effects-at-console-speed)
   - [3.7 Car doors without the animation](#37-car-doors-without-the-animation)
   - [3.8 The driving camera stays behind the car](#38-the-driving-camera-stays-behind-the-car)
4. [World](#4-world)
   - [4.1 Wet reflections gate](#41-wet-reflections-gate)
   - [4.2 HOUSE_LIST byte order](#42-house_list-byte-order)
   - [4.3 Culling distances, doors included](#43-culling-distances-doors-included)
   - [4.4 Activation radius](#44-activation-radius)
   - [4.5 LOD distance](#45-lod-distance)
   - [4.6 High detail in the outer cells](#46-high-detail-in-the-outer-cells)
   - [4.7 Interior visibility](#47-interior-visibility)
   - [4.8 Far full models (Alternate3D)](#48-far-full-models-alternate3d)
5. [Map, waypoints and residents](#5-map-waypoints-and-residents)
   - [5.1 The full pause map](#51-the-full-pause-map)
   - [5.2 The zoom gauge (0.7.19)](#52-the-zoom-gauge-0719)
   - [5.3 Waypoints](#53-waypoints)
   - [5.4 The map point list and its limits](#54-the-map-point-list-and-its-limits)
   - [5.5 The objective beacon and the orange colour](#55-the-objective-beacon-and-the-orange-colour)
   - [5.6 Residents on the map and the schedule viewer](#56-residents-on-the-map-and-the-schedule-viewer)
6. [Camera, photo mode and cheats](#6-camera-photo-mode-and-cheats)
   - [6.1 Free camera](#61-free-camera)
   - [6.2 Photo mode](#62-photo-mode)
   - [6.3 Cheats](#63-cheats)
   - [6.4 Spawner](#64-spawner)
   - [6.5 Play as](#65-play-as)
   - [6.6 Scene cameras of the stages (0.8.1, 0.8.2)](#66-scene-cameras-of-the-stages-081-082)
   - [6.7 The storeroom seen from above (0.7.22)](#67-the-storeroom-seen-from-above-0722)
7. [Text, mods and game files](#7-text-mods-and-game-files)
   - [7.1 The Cyrillic byte-text fix](#71-the-cyrillic-byte-text-fix)
   - [7.2 Text overlay and translator tools](#72-text-overlay-and-translator-tools)
   - [7.3 Mod manager](#73-mod-manager)
   - [7.4 Game files by name](#74-game-files-by-name)
   - [7.5 What a mod may hold, and updates from GitHub (0.8.0)](#75-what-a-mod-may-hold-and-updates-from-github-080)
8. [Launcher and updater](#8-launcher-and-updater)
   - [8.1 Launcher replacement](#81-launcher-replacement)
   - [8.2 Updater](#82-updater)
9. [Summary table](#9-summary-table)

---

## 1. The pad input path

### 1.1 How the game reads a pad, and the mod's one hook

- **Symptom** — many pads do nothing at all, or behave wrongly, depending on how Windows presents them.
- **Cause** — `DP.exe` reads controllers only through the old WinMM joystick interface, `joyGetPosEx`, and expects the layout of an Xbox 360 pad on WinMM: X/Y the left stick, U/R the right stick, Z both triggers on one axis (LT above the centre, RT below), buttons A B X Y LB RB Back Start LS RS as 0..9. It polls slots 0..6 every tick and uses only slot 0 (the byte at `0xBD77B4` is always 0). There is no XInput, no DirectInput and no HID code in the game.
- **Fix** — the import slot of `joyGetPosEx` (`WINMM.dll`, `0x76E250`) is replaced by one hook, always installed. For slot 0 it tries the sources in this order: the DualSense read directly (1.6), WinMM itself (with the missing-pad worker and throttle of document 03), a Sony pad converted to the Xbox layout (1.5), XInput (1.4). What the game is about to receive then passes through the trigger layout (section 2), the stick profile (1.11) and the automatic mode switch (1.3). While the F10 menu or the free camera is open the game gets a pad at rest. No ini key of its own.
- **Code** — `src/ui/menu.cpp` (the hook), `src/modules/xinput_input.cpp`, `sony_layout.cpp`, `dualsense.cpp`, `stick_profile.cpp`, `input_auto.cpp`.
- **Status** — confirmed in the game by a credited tester (EliParker) for an Xbox pad and a DualSense Edge (0.7.7); individual parts as stated below.

### 1.2 The default bindings problem

- **Symptom** — with a pad, every action sits on button A: Select, cars and more do not work.
- **Cause** — in controller mode every action reads its binding code from globals (`0xBE58E8`..`0xBE5904` and the table of `configJex.cnf`), filled at start from `configJ.cnf` and `configJex.cnf`. Without the files all are 0, and code 0 is button A (codes of `FUN_006B1780`: 0..31 button numbers, 0x29..0x38 hat and axis directions). The analysis notes add that the readers do not check how many values a file holds; missing ones are taken from stack garbage.
- **Fix** — the start-up call of the configuration reader (`call FUN_006B1D80` at `0x6B25FD`) goes through a hook. After the game's function has run, a table whose globals are all still 0 gets the Xbox 360 layout shipped with DPfix (A interact, B reload, X light, Y observe, LB aim, RB attack, Z- hold breath, Z+ run; Back, Start, the hat and both sticks for the second file). Files that exist are never overridden. `[Input] DefaultPadBindings=1`.
- **Code** — `src/modules/small_fixes.cpp` (`LanguageSetupHook`, `ApplyPadBindings`), tables `kPadBindingsJ` and `kPadBindingsJex` in `src/sites.h`.
- **Status** — not confirmed in the game as a separate item.

### 1.3 Automatic keyboard / pad switching

- **Symptom** — without `configJ.cnf` a connected pad is dead for the game.
- **Cause** — the game uses the controller only when the flag USEJOY (byte at `0x014810F0`) is set, which happens only if the ninth value of `configJ.cnf` is not zero.
- **Fix** — inside the `joyGetPosEx` hook, once per input poll on the game's own thread: the flag is set when the pad is used and cleared when the keyboard is used. A stick or trigger held at the first poll is not taken as use (the rest position is taken again after 2 seconds of stillness); axes that do not rest at the centre count only when they move; modifiers, the Windows keys, screenshot keys and the mod's own hotkeys do not count as "the keyboard". `[Input] AutoSwitch=1`.
- **Code** — `src/modules/input_auto.cpp`.
- **Status** — not confirmed in the game as a separate item (prompts switching between keyboard and pad are part of what the tester plays with daily).

### 1.4 XInput fallback

- **Symptom** — an Xbox pad without Steam Input does nothing.
- **Cause** — some pads are visible to XInput but not to WinMM (an Xbox pad with Steam Input off; the virtual Xbox pad of Steam Input or DS4Windows may not be listed either).
- **Fix** — when WinMM has no pad 0 and XInput does, the `JOYINFOEX` the game asked for is filled from the XInput state in the WinMM Xbox layout. The XInput slots are searched at most once a second, because an empty slot is slow to ask. The log says why a pad is not seen: the fallback off, no XInput library, or what each of the four slots answers. `[Input] XInputFallback=1`.
- **Code** — `src/modules/xinput_input.cpp`.
- **Status** — confirmed in the game by a credited tester (EliParker), 0.7.7.
- **A WinMM device without sticks (0.8.17, [#42](https://github.com/LittleBitUA/UltimateFIXDP/issues/42))** — an 8BitDo Ultimate 2C in the XInput mode (vendor `2DC8`, product `310A`) was listed by WinMM in slot 0 with 0 axes and 32 buttons. `joyGetPosEx` succeeds for it, so the fallback never ran; the game read every axis at its lowest value (menus scrolling on their own) and none of the pad's buttons. Now a slot-0 device whose `joyGetDevCaps` reports fewer than two axes is not taken for the gamepad when XInput has a pad: the record is filled from XInput (`PadHasNoSticks` in `sony_layout.cpp`, used by the game's hook and by the menu's own pad reader). With no XInput pad the WinMM answer is passed on as before. Log lines: `input: the WinMM device in slot 0 reports N axes, which is not a gamepad; ...`. Not confirmed in the game. The same reporter saw the right stick's axes swapped when the game was started through Steam; not explained yet.
- **The right stick checked against XInput (0.8.18, [#42](https://github.com/LittleBitUA/UltimateFIXDP/issues/42))** — the same reporter's pad started working without Steam once Windows listed it properly (5 axes, 10 buttons; the 0.8.17 rule above was not what did it). Through Steam the virtual Xbox pad (`045E:028E`, 5 axes) came with the right stick's axes exchanged and the vertical one turned over. Which WinMM axis is U and which is R comes from what Windows has recorded for the device. `XInputRightStick` (`xinput_input.cpp`) therefore compares a WinMM pad in the Xbox layout with the XInput pad the first time the right stick is pushed far along one axis: after a sideways and an up-down push that both agree, WinMM is trusted for good; if the values agree only with the axes exchanged or turned over, U and R are written from XInput from then on, while the left stick of both still agrees (so a second, idle XInput pad never takes over). Log line: `input: the right stick of WinMM pad 0 does not agree with XInput ...`. Not confirmed in the game.
- **Both triggers at once (0.8.6, [#32](https://github.com/LittleBitUA/UltimateFIXDP/issues/32))** — a WinMM pad in the Xbox layout reports L2 and R2 on one shared axis (Z: L2 above the centre, R2 below), so both pressed together read as the centre, and with aim on L2 and fire on R2 the fire never arrived. `TriggerButtonsFromAxis` in `src/modules/stick_profile.cpp` therefore takes the two separate trigger values from XInput whenever they agree with Z. Up to 0.8.5 it asked XInput only for a pad with Microsoft's vendor number (`045E`); pads of other makers in the Xbox mode carry their own number and were left with Z alone. Since 0.8.6 every pad with the shared axis is asked. The log line `input: L2 / R2 of pad 0 (...) come from ...` says which source is in use. Not confirmed in the game: the reporter did not answer, and the issue was closed by the owner.

### 1.5 Sony layout

- **Symptom** — with a DualSense or DualShock 4 read through Windows the camera turns on its own and the buttons are in the wrong order.
- **Cause** — a Sony pad reports the right stick on Z/R and its triggers as two separate axes U and V that rest at zero. The game expects the right stick on U/R, so it reads R2 at rest as a right stick pushed to the end.
- **Fix** — a Sony pad (recognised by its vendor id, asked once per connection) is converted to the Xbox layout before the game sees it: axes rescaled and moved, buttons reordered, L2 and R2 also given as buttons 10 and 11 so both can be held at once. `[Input] SonyLayout=1`. With 0 the pad stays in its own layout and the trigger layout of section 2 is not used on it.
- **Code** — `src/modules/sony_layout.cpp`.
- **Status** — not confirmed in the game as a separate item (the layout was measured on a DualSense; the idea comes from DPStabilityFix by Cesario67).

### 1.6 Native DualSense input

- **Symptom** — a DualSense works only through Steam Input, and over Bluetooth has no rumble or trigger effects.
- **Cause** — the game knows only WinMM (1.1).
- **Fix** — a reader thread looks for a DualSense every 2 seconds (Sony 0x054C, product 0x0CE6 or 0x0DF2, the Edge), reads its HID input reports over USB (64 bytes) or Bluetooth (78 bytes, after a request for the full mode) and keeps the latest state; the hook hands it to the game in the Xbox layout. The touchpad click sets the waypoint. The log says why a Sony device was passed over (another program holds or hides it, another model). `[Input] NativeDualSense=1` (an old ini that said 0 only because that was the former default is migrated once). When Windows lets the mod open the device with Steam Input on, Steam Input's mapping does not reach the game; 0 gives it back.
- **Code** — `src/modules/dualsense.cpp`, `src/dsreport.h`.
- **Status** — confirmed in the game by a credited tester (EliParker) on a DualSense Edge, 0.7.4–0.7.7.

### 1.7 DualSense output

- **Symptom** — no rumble and no trigger effects on a DualSense.
- **Cause** — the game sends nothing to any pad (1.8).
- **Fix** — a background thread keeps the device open and sends an output report whenever what is wanted changes, and once a second anyway; the game thread only stores what it wants. Over Bluetooth output needs the pad's full mode, in which WinMM no longer understands its reports, so a Bluetooth pad is left alone unless `NativeDualSense=1`. On close the motors and effects are switched off and the writer is given time to send that.
- **Code** — `src/modules/dualsense_out.cpp`, `src/dsreport.h`.
- **Status** — confirmed in the game by the tester for the car effects (0.7.15); other outputs as in 1.8–1.10.

### 1.8 Vibration the port never sent

- **Symptom** — no vibration on PC at all, although the options menu has a "Vibration" switch.
- **Cause** — the game computes rumble (hits, cars, the menu test) with the same event table as on the Xbox 360 and keeps the two motor values in a singleton (`CInput_Actuator`, pointer at `0x0148CA34`: +0x28 strong, +0x2C weak), but nothing in the port sends them to a device. The gate `CRdInput` (pointer at `0x00BD7660`): +4 is the player's option, +0xC the remaining time in frames. An earlier community claim that vibration was "switched off by a cut gate" is wrong: +4 is the user option and is 1 by default; the output simply does not exist.
- **Fix** — once per frame the two values are read and sent: to a DualSense over HID when the mod has one open, otherwise through XInput. A timer of exactly 0 means "motors off", as on the console. `[Input] Vibration=1`, `[Input] VibrationStrength=100`.
- **Code** — `src/modules/vibration.cpp`.
- **Status** — not confirmed in the game as a separate item.

### 1.9 Synthetic haptics

- **Symptom** — driving and shooting give no feedback on a DualSense.
- **Cause** — not a bug of the port: the console had no such feedback either. This is an addition.
- **Fix** — rumble made from the game state on the pad's two motors, added to the game's own: a light engine hum that follows the gas trigger, a kick for every shot of a ranged weapon (heavier weapons harder and longer), a buzz for automatic fire. Only while the game is in front, in pad mode and without the menu. It is not the DualSense's fine haptics, which need an audio stream. `[Input] SynthHaptics=1`.
- **Code** — `src/modules/vibration.cpp`.
- **Status** — confirmed in the game by the tester for driving (0.7.15); the shot kicks are not listed separately.

### 1.10 Adaptive triggers

- **Symptom** — the DualSense triggers are plain springs.
- **Cause** — an addition; the game has no such output.
- **Fix** — on foot the fire trigger gets an effect by the class of the weapon in hand (read from the player state while aiming: pistol click, machine gun vibration, shotgun and so on) and the aim trigger a light resistance while a weapon is drawn; only with the trigger layout of 2.1. Behind the wheel each trigger has its own effect, strength and start point, and the effect stays while the F10 menu is open so it can be tuned on the road. `[Input] AdaptiveTriggers=1`, `AdaptiveStrength=100`, `AdaptiveAim=1`; `CarGasEffect=1`, `CarGasStrength=30`, `CarGasStart=2`, `CarBrakeEffect=1`, `CarBrakeStrength=60`, `CarBrakeStart=3` (effect: 0 off, 1 resistance, 2 click, 3 vibration).
- **Code** — `src/modules/adaptive_triggers.cpp`, `src/modules/dualsense_out.cpp`.
- **Status** — confirmed in the game by the tester for the car triggers (0.7.15); the per-weapon effects are not listed separately.

### 1.11 Stick profile

- **Symptom** — a stick does nothing until it is pushed almost halfway, then the movement jumps; camera smoothing depends on the frame rate.
- **Cause** — the port reads a stick in two stages: an axis counts only beyond about 40% of its travel and then jumps to about 0.32 (`FUN_006B1780`), and the result is slewed by 0.5 per poll (`FUN_00709400`), which depends on the frame rate. The console used a smooth 24% dead zone without slew, and its camera code added a 0.25 dead zone with a 4/3 rescale on the right stick.
- **Fix** — the entry of the stick evaluator `FUN_00709400` (`0x709400`) is hooked: after it has run, the four final axis floats (at this + 0x9B8 + slot * 0x4C) are overwritten from the raw pad values with the console's normalisation (dead zone 7864 of 32768). The four right-stick reads of the aiming camera `FUN_0053B8B0` (`0x53C00B`, `0x53C03E`, `0x53C263`, `0x53C296`) go through thunks that apply the 0.25 / 4/3 shaping. Only in controller mode; in keyboard mode the same floats carry the mouse. `[Input] StickProfile=1`.
- **Code** — `src/modules/stick_profile.cpp`, stubs in `src/stubs.h`.
- **Status** — not confirmed in the game as a separate item.

### 1.12 Low-latency polling

- **Symptom** — input reaches the game one tick late.
- **Cause** — the frame tick commits the input snapshot (`call 0x708350` at `0x401AB0`) before it polls the devices (`call 0x7099D0` at `0x401AF0`).
- **Fix** — the two call targets are swapped (both calls take the same object in ECX), so the poll comes first. `[Input] LowLatencyInput=0` (off), switchable in the menu.
- **Code** — `src/modules/input_extras.cpp`.
- **Status** — not confirmed in the game; off by default.

### 1.13 Mouse speed and inversion

- **Symptom** — the mouse look has one fixed speed and no inversion.
- **Cause** — the two readers of the mouse movement, `FUN_0070AF50` (x) and `FUN_0070B000` (y), do `fild sens / fmul dword [movement] / call _ftol2`; the game then clamps the stick-like value to ±2 and slews it, so a factor applied before the clamp only reaches the clamp sooner.
- **Fix** — the `fmul` at `0x70AFE8` and `0x70B098` becomes a call of a stub that also multiplies by the mod's direction (inversion). The speed is applied after the game's clamp, in the stick evaluator hook of 1.11, and the unscaled value is given back before each run of the evaluator. `[Input] MouseSensitivity=100` (25..400), `InvertMouseX=0`, `InvertMouseY=0`; at once. The first version (0.7.0) scaled before the clamp and did not really turn faster; that was corrected in 0.7.1.
- **Code** — `src/modules/input_extras.cpp`, `src/modules/stick_profile.cpp` (`MouseLookSpeed`).
- **Status** — confirmed in the game by the tester.

### 1.14 Button icons

- **Symptom** — after switching between keyboard and pad in the middle of the game the prompts show pieces of the wrong icons; L2/R2 show a D-pad arrow; a DualSense shows Xbox icons.
- **Cause** — the game loads one icon atlas at start and only switches the coordinates between keyboard and pad. `FUN_00459F70` maps a binding to an icon cell and knows only buttons 0..5 and the two trigger axis codes 0x31 / 0x32; any other code, buttons 10 and 11 included, comes back as cell 8.
- **Fix** — the texture hook swaps the atlas with the mode, using the mod's pad icon pictures (`UltimateFix\glyphs\gamepad\xbox.png`, `playstation.png`); `[Graphics] GlyphTheme=1` (automatic: PlayStation icons for a DualSense). The one call of `FUN_00459F70` (`0x45E568`) is redirected so that buttons 10 and 11 show the LT and RT cells (0x13, 0x14). In 0.7.6 three faults of the mod's own automatic choice were fixed: it looked only for the keyboard atlas, a texture pack could hide the atlas from it, and the icon set was chosen once before a Bluetooth pad was found.
- **Code** — `src/modules/small_fixes.cpp` (`GlyphIndexHook`), `src/modules/texture_override.cpp`.
- **Status** — confirmed in the game by the tester (DualSense icons) and by a credited tester (EliParker, automatic icons on both pads).

- **Button names in the menu's texts (0.8.18, [#44](https://github.com/LittleBitUA/UltimateFIXDP/issues/44))** — the settings named the shoulder buttons and triggers the PlayStation way (L1, L2, R1, R2) whatever pad was in use. `padnames::For` in `src/ui/menu.cpp`, called by `Tx`, rewrites them after the pad: LB, RB, LT, RT on an Xbox pad (and with no pad), L1, R1, L2, R2 on a Sony one, following the same rule as the icons (`PadSony`). A text that already names both families is left alone. Not confirmed in the game.

### 1.15 Keys while the game is not in front (0.7.20)

- **Symptom** — with another window in front (after Alt+Tab) the game still acts on keys: Enter pressed elsewhere confirms things in the game ([#23](https://github.com/LittleBitUA/UltimateFIXDP/issues/23)).
- **Cause** — the game asks Windows for the state of the keys with `GetAsyncKeyState`, which answers for the whole system, and does not look whether its window is in front.
- **Fix** — the mod already replaces that import for its menu. Its hook now answers "nothing is pressed" while the foreground window does not belong to the game's process; the foreground window is looked up at most once per millisecond tick. No setting.
- **Code** — `GameInFront` and `H_GetAsyncKeyState` in `src/ui/menu.cpp`.
- **Status** — not confirmed in the game by the tester; the issue was closed after the release.

### 1.16 Snap to the nearest enemy with R3

- **Symptom** — no quick way to bring the aim onto an enemy with a gamepad: the game's lock-on holds the aim, and only while the hold breath button is held.
- **Cause** — `FUN_004FF460`, run with every update of the player, asks for the hold breath action (logical `400000h`) or the right mouse button. While either is held it takes the nearest enemy in the weapon's range, within 30 degrees of York's front (`0x4FF7AA`) and in sight, keeps the handle at player+0x808 and sets action flag `100h`, which the update clears at its start. With the flag the aiming camera (mode 2) takes its angles (camera+0x6C pitch, +0x70 yaw) from the target; the view (+0x2C, +0x30) eases towards them, the pitch by a twentieth of the way per sixtieth of a second. The free aim goes on from the same angles, so the view stays where the lock-on left it. R3 itself never reaches the game: its button bit `200h` is bound to code 31, nothing (`configJex.cnf`).
- **Fix** — R3 is read from the pad record. A press in the aiming camera answers the question for the action (`0x4FF4AC`) with yes until the view is on the target, for half a second at most; meanwhile the cone is 60 degrees and the view goes a quarter of the way per sixtieth of a second. It ends at once with nobody found in 0.12 s, the target dead or out of sight, or the end of aiming. Breath is not held by it. Gamepad only. `[Input] LockOnR3=0`, at once.
- **Code** — `src/locksnap.h` (host-tested), `src/modules/gameplay.cpp` (`InstallLockSnap`), `kSiteLockHeld` and `kSiteLockCone` in `src/sites.h`.
- **Status** — confirmed in the game by a player (Steam version). The GOG addresses were worked out from the shift of the code around them (+D0h), not read from a GOG `DP.exe`.

---

## 2. Trigger layouts

### 2.1 Aim and fire on the triggers (TriggerFire)

- **Symptom** — the port aims with L1 and fires with R1; the triggers hold run and hold breath.
- **Cause** — the port's layout. A further obstacle: both triggers share the Z axis in the WinMM Xbox layout, so L2 and R2 pressed together read as the centre, which would drop the aim the moment the player fires.
- **Fix** — `LayoutTick` rewrites four binding globals: aim (`0xBE5904`) to button 10, attack (`0xBE58FC`) to button 11, run (`0xBE5900`) to L1, hold breath and lock-on (`0xBE58F8`) to R1. L2 and R2 are given to the game as buttons 10 and 11: the DualSense, XInput and Sony sources make them themselves; for a WinMM pad in the Xbox layout they are made from the two separate XInput trigger values when those agree with Z (asked only for a Microsoft pad, since empty XInput slots are slow), otherwise from Z. While the layout is on, the shared trigger axis is pinned at rest, because the game also reads it as its own LT and RT (the first-person view would open while firing). Not on an unconverted Sony pad, whose buttons 10 and 11 are L3 and R3, nor on 4-axis DirectInput pads. `[Input] TriggerFire=1`, at once; off with `[Debug] SafeMode=1`.
- **Code** — `src/modules/combat_strafe.cpp` (`LayoutTick`), `src/modules/stick_profile.cpp` (trigger buttons, Z pinned).
- **Status** — not confirmed in the game as a separate item.

### 2.2 Gas and brake on the triggers (TriggerDrive)

- **Symptom** — behind the wheel the port brakes with L1 and accelerates with R1; the console used the triggers.
- **Cause** — the car reads the same two actions as on foot: "aim" (held bit 0x40) is its brake and reverse, "attack" (bit 0x80) its gas (`FUN_0054BFC0` and its two sisters, through the bindings `0xBE5904` and `0xBE58FC`).
- **Fix** — with TriggerDrive all four bindings move in the car: aim (brake) to L2, attack (gas) to R2, run to L1, hold breath to R1. With 0 the game's whole layout is used behind the wheel. `[Input] TriggerDrive=1`, at once (0.7.15; run and hold breath since 0.7.21, see 2.3).
- **Code** — `src/modules/combat_strafe.cpp` (`LayoutTick`).
- **Status** — gas and brake confirmed in the game by the tester (0.7.15).

### 2.3 Siren / boost lost with trigger driving

- **Symptom** — a player reported that with gas and brake on the triggers the siren / boost is gone (issue #2).
- **Cause** — the mod's own side effect. In the game's pad configuration run (`0xBE5900`, code `32h`) and hold breath (`0xBE58F8`, code `31h`) are bound to the two directions of the trigger axis. While the trigger layout is on, the mod pins that axis at rest, and from 0.7.15 to 0.7.20 these two actions were left bound to it behind the wheel, where nothing could press them.
- **Fix** — in the car run moves to L1 and hold breath to R1, as on foot. By the console control table the siren / boost is on the left trigger there, which is the run action, so it is on L1; hold breath, on R1, turned out to be the emergency brake. 0.7.20 had instead copied brake and gas onto L1/R1, a wrong guess at the report; that is removed.
- **Code** — `src/modules/combat_strafe.cpp` (`LayoutTick`).
- **Status** — confirmed in the game by the reporter (0.7.21): siren / boost on L1, emergency brake on R1. The car's own code reading these actions was not traced.

### 2.4 Analog gas and brake (AnalogTriggers)

- **Symptom** — gas and brake are on/off.
- **Cause** — three car functions reduce the controller's two inputs to 0/1 (`neg / sbb / neg / fild`): `FUN_0054BFC0` (`0x54C13B`), `FUN_00555B50` (`0x555F2F`) and `FUN_00558820` (`0x559444`). The console used analog values. An earlier mod patched only one of the three.
- **Fix** — each controller branch (it starts with `cmp byte [USEJOY], 0`) jumps to a stub that hands in the trigger values 0..1 taken from the Z axis the game is given, with a dead zone. The stubs are always installed and follow the setting. Because the Director's Cut puts the brake and the gas on the shoulder buttons, this is off by default: `[Input] AnalogTriggers=0`, `[Input] TriggerDeadzone=30` (of 255; the console used 30).
- **Code** — `src/modules/vehicle_triggers.cpp`, three stubs in `src/stubs.h`. Idea from ZachFix.
- **Status** — not confirmed in the game; off by default.

### 2.5 SwapTriggers

- **Symptom** — some players want L2 and R2 the other way round.
- **Cause** — a preference, not a bug.
- **Fix** — the two trigger buttons, the trigger axis and the DualSense effects change sides. Not on an unconverted Sony pad nor on 4-axis DirectInput pads. `[Input] SwapTriggers=0`.
- **Code** — `src/modules/stick_profile.cpp`, `src/modules/adaptive_triggers.cpp`.
- **Status** — not confirmed in the game.

---

## 3. Gameplay restored or corrected

### 3.1 Combat strafe

- **Symptom** — on the console a shoulder button during lock-on makes the player sidestep; on PC nothing does.
- **Cause** — the PC code still has the consumers of player states 9 (strafe left) and 0xA (right), but nothing in it produces them.
- **Fix** — a bridge at the tail of the player update (`0x504497`, 7 bytes) runs a worker with the player object. On a new press of LB or RB, while the lock-on flag (player+0x638 bit 0x10) and the capability 0x2000 (`FUN_004FEE60`) allow it, it asks the state machine (`FUN_00528F40`) for the strafe state the way the game sets a state (blend, state change, default motion, apply). Known conflict, stated in the source and in the menu: both shoulder buttons are bound in both layouts, so pressing either while locked on also sidesteps. The exact console conditions were not available. `[Input] CombatStrafe=0`; the bridge is not installed with `[Debug] SafeMode=1`.
- **Code** — `src/modules/combat_strafe.cpp`. Idea and addresses from the ZachFix analysis.
- **Status** — not confirmed in the game; off by default.

### 3.2 Quick turn

- **Symptom** — the 180-degree turn on the spot of the Xbox 360 version does not exist on PC on foot.
- **Cause** — the PC code kept the turn (player state 0xB, `FUN_00524BF0`) and the call that enters it from the idle state in `FUN_00503C60`, but the idle branch at `0x503FA7` waits for flag 4 of the game manager, which the PC idle code never sets (there the flag means "walk backwards"), and for L3 instead of the console's X.
- **Fix** — the 11 bytes of the flag test are replaced by a gate that asks a worker first. The console rule is kept in the player character's own terms, because the PC moves him relative to the camera and turns him towards the stick by itself: the stick is pulled back, the direction it asks for lies more than 150 degrees from his heading, and the logical run button is pressed, together with the stick or within about 0.2 s. The turn goes to the opposite of the heading he had at that moment. The worker first checks that the movement table has a usable turn speed, since the state ends only when the heading has reached the target. Only the idle state; the weapon states keep the PC code. On the keyboard: S with the run key. `[Input] QuickTurn=1`, at once; not installed with `[Debug] SafeMode=1`.
- **Code** — `src/modules/quick_turn.cpp`, the gate builder in `src/stubs.h`.
- **Status** — confirmed in the game by the tester (0.7.0).

### 3.3 Lock-on aim height

- **Symptom** — the lock-on aims at the hips, and a few metres away at the knees.
- **Cause** — in `FUN_0053A5C0` the camera pitch goes to the target's waist bone, and the height of that point is lowered by 0.1 times the horizontal distance (`fld qword [0x76F6F8]` = 0.1 at `0x53A9AC`): 3 units below the waist at 30 units, 6 at 60.
- **Fix** — the drop is removed, and the height computation at `0x53A95F` (`target y - eye y`) jumps to a stub that adds a height of the mod's. `[Fixes] LockOnAim=1`, `[Fixes] LockOnHeight=40` (tenths of a unit above the waist); restart needed (0.7.4).
- **Code** — `src/modules/gameplay.cpp`, stub in `src/stubs.h`.
- **Status** — not confirmed in the game.

### 3.4 Aim limit tolerance

- **Symptom** — the aim stops following at the edge of its range.
- **Cause** — the camera clamps pitch and yaw with exact float comparisons against an x87 register (`0x53C18C`, 30 bytes, and `0x53C3B6`), which fail by one unit in the last place whenever the x87 precision differs from the 24 bits Direct3D sets.
- **Fix** — both compares are replaced by compares with a tolerance (10e-6 rad). Only needed under wrappers that change the precision; the mod's default answer to the same cause is to keep the precision at 24 bits (`[Fixes] PinFpu`, document 03). `[Gameplay] AimTolerance=0`.
- **Code** — `src/modules/gameplay.cpp`, stubs in `src/stubs.h`.
- **Status** — not confirmed in the game; off by default.

### 3.5 Difficulty

- **Symptom** — every new game on PC is on Easy, and there is no difficulty screen.
- **Cause** — the difficulty byte lives at game manager (pointer at `0x00BDA004`) + 0x8C60B (low 7 bits: 0 Easy, 1 Normal, 2 Hard; bit 7 "finished"). The port starts every new game with `mov [eax+8C60Bh], bl` with BL = 0 (`0x643AB7`) and zeroes the byte again after loading a slot (`0x4549C2`). The title code has the selection screen (state 3) but sets state 6, "skip it", at `0x64328F` and `0x6435C4`. The console defaults to Normal.
- **Fix** — the store of a new game goes through a stub that writes the chosen difficulty; the clear after loading a slot is removed, so a saved difficulty survives; both title places jump to the selection screen with the cursor on the chosen difficulty. The menu changes the difficulty at once, also in a running game, and keeps bit 7. `[Gameplay] DifficultyControl=1`, `[Gameplay] Difficulty=1`.
- **Code** — `src/modules/gameplay.cpp`, stubs in `src/stubs.h`.
- **Status** — confirmed in the game by the tester.
- **Chapter replay (0.8.1, experimental)** — with `[Experimental] ReplayBalance=1` the place of the removed clear gets a stub that, in a chapter replay, writes the difficulty chosen in the replay menu, as the console does, and the balance table is read by the chapter of the real save. Off by default, not confirmed in the game; see [09, section 10](09-xbox-360-comparison.md#10-chapter-replay-balance-and-difficulty).

### 3.6 Flash effects at console speed

- **Symptom** — muzzle flashes, splashes and hits play twice as fast as on the console.
- **Cause** — effects with bit 2 of effect+0x1C0 take a constant step of 1.0 instead of the frame step: half speed at the console's 30 FPS (step 2), full speed at the PC's 60. `FUN_0071C190` (`0x71C211`) and its twin `FUN_00674F40` (`0x674F72`, tyre effects).
- **Fix** — both places are rewritten to use 0.5. `[Fixes] HalveFlashEffects=1`; restart needed; off with `[Debug] SafeMode=1`.
- **Code** — `src/modules/small_fixes.cpp` (`InstallEffectStep`).
- **Status** — not confirmed in the game.

### 3.7 Car doors without the animation

- **Symptom** — every time York gets into or out of a car, the door animation has to be waited for.
- **Cause** — player state `38h` (`FUN_004DE5D0`) plays motion `258Bh`/`258Dh` (in) or `258Ch`/`258Eh` (out) and goes on when it has ended. The game has its own skip: while the player action flag `4000000h` (high word, manager+8C5CCh) is set, the field function `FUN_004533C0` asks for button `10h` (Start, Esc), freezes the scene, fades out and then calls get-in `FUN_004DDDB0` or get-out `FUN_004DE1D0` itself (`0x453600`), with the car's door put to its end.
- **Fix** — a gate on `mov ebx,3` (`0x45352C`), right behind the question for the button, sends the game straight to `0x453600` in the second update in which the skip is allowed: the same way, without the button, the freeze and the fade. York's place beside the car comes from a node of the car, not from the motion. Scenes never come here (`FUN_0042D010`). A press of the button while the option is off works as before. The calls are the ones multiplayer wraps, so the seat beside the other player's driver is taken the same way. `[Gameplay] SkipCarAnimations=0`, switched at once.
- **Code** — `src/modules/gameplay.cpp` (`InstallCarSkip`), `BuildCarSkipGate` in `src/stubs.h`, `kSiteCarSkip` in `src/sites.h`.
- **Status** — confirmed in the game by a player (Steam version). Not tried in multiplayer or on the GOG version; the GOG addresses were checked against the GOG `DP.exe` by `tools/gog_map.py`. Contributed by Hat-Skeleton (pull request 51, 1.0.6).

### 3.8 The driving camera stays behind the car

- **Symptom** — in a bend the driving camera swings to the side of the car and trails behind its turn.
- **Cause** — the car camera `FUN_00537F10` (the two views from outside) wants the car's heading plus the steering's part: the left stick gathered frame by frame at `0x1392D08`, at most 25 degrees, a tenth of it taken off in each frame without steering. The camera's own angle (CCamera+30h) closes `10 / fps` of the gap to the wanted one (+70h) in a frame, so in a steady turn of 90 degrees a second it stays about 9 degrees behind.
- **Fix** — the load of the steering's part (`0x53825C`) goes through a worker. It keeps a heading of its own, which follows the car's through two equal stages and hangs back in a steady bend of 90 degrees a second by `CarCameraLag` degrees (3 to 30), turns the camera's own angle along with it, and gives the game the difference to the car's heading in place of the steering's part. The game's easing is then left with the right stick, which still looks around as before. The two stages also even out the car's turn, which comes in whole physics steps, 60 a second. The view from inside the car and looking back are the game's own. Off, the worker gives the game's value back. Switched at once.
- **Code** — `src/carcam.h` (host-tested at 30 to 200 frames a second), `src/modules/gameplay.cpp` (`InstallCarCam`), `BuildCarCamStub` in `src/stubs.h`, `kSiteCarCamSwing` in `src/sites.h`.
- **Status** — confirmed in the game by a player (Steam version, lag 10 to 30). Not tried in multiplayer or on the GOG version; the GOG addresses were checked against the GOG `DP.exe` by `tools/gog_map.py`. Contributed by Hat-Skeleton (pull request 52, 1.0.7).

---

## 4. World

### 4.1 Wet reflections gate

- **Symptom** — wet surfaces do not reflect.
- **Cause** — the renderer stores 0 into a gate (`mov dword [eax+670Ch], 0` at `0x6D86E9`).
- **Fix** — the immediate (the byte at +6) is written as 1 or 0, live from the menu. `[Gameplay] WetReflections=1`.
- **Code** — `src/modules/gameplay.cpp`. Idea from ZachFix.
- **Status** — confirmed in the game by the tester.

### 4.2 HOUSE_LIST byte order

- **Symptom** — interiors have the wrong day or night lighting.
- **Cause** — `HOUSE_LIST.NOD` is 81 records of 0x50 bytes; only the first 16-bit field (the key) is multi-byte. The port converts the byte order with a format string that describes 0x20 bytes per record (`push <format>` at `0x408272`, then `FUN_0070BBE0`), so 64 of the 81 records end up with a wrong key and the building's day/night state is never found.
- **Fix** — the operand of the `push` is pointed at a format string of the mod that steps 0x50 bytes per record: one 16-bit swap followed by 78 untouched bytes. `[Fixes] HouseListFix=1`.
- **Code** — `src/modules/small_fixes.cpp` (`InstallHouseList`).
- **Status** — not confirmed in the game.

### 4.3 Culling distances, doors included

- **Symptom** — booths and vending machines vanish 500 units away; a building across the street shows an empty doorway.
- **Cause** — the camera function builds six far planes, one per visibility class, by loading six constants (200000, 80000, 20000, 5000, 1000, 500; `fld dword [abs]` at `0x6B654E`..`0x6B658A`). Objects that carry no class bit fall into the last class, 500 units. The Xbox 360 version does not cull them there. (That those objects really carry no class bit was a hypothesis of the analysis; the result in the game agrees with it.)
- **Fix** — each load is redirected to a float slot of the mod (the constants are shared with other code and stay). The slots hold the original values except for the classes the player changes; the function runs every frame, so a change applies at once. `[World] FarClass3=5000`, `FarClass4=1000`, `FarClass5=3000`. The default of the last class was the game's 500, then 2000, and is 3000 since 0.7.19; an old ini that still says 500 or 2000 is moved once.
- **Code** — `src/modules/world_distance.cpp`.
- **Status** — confirmed in the game by the tester (doors drawn from afar, 0.7.19).

### 4.4 Activation radius

- **Symptom** — objects beyond 1000 units are not updated (AI, animation).
- **Cause** — the active-list builder compares with 1000000.0 (1000 squared; `fld dword [0x773EB4]` at `0x6C6296`).
- **Fix** — the operand is redirected to a slot of the mod, so the 7 other users of the constant keep theirs. `[World] ActivationScale=1` (1..3).
- **Code** — `src/modules/world_extra.cpp`.
- **Status** — not confirmed in the game.

### 4.5 LOD distance

- **Symptom** — detailed models switch to simple ones close to the camera.
- **Cause** — the mesh LOD metric at `0x6DD42A` is `distance / (model+0x54 * 25.0)`; a larger factor keeps the detailed model farther away.
- **Fix** — the operand of the `fmul` (`0x6DD42F`) is redirected to a slot of the mod. `[World] LodScale=1` (1..4).
- **Code** — `src/modules/world_extra.cpp`.
- **Status** — not confirmed in the game.

### 4.6 High detail in the outer cells

- **Symptom** — the outer cells of the streamed world use a reduced resource set.
- **Cause** — three immediates of 1 select the reduced set (`0x5E6D7F`, `0x5E6DA0`, `0x5EC37F`).
- **Fix** — the immediates are rewritten. Needs a lot of memory (the 4 GB flag). `[World] HighDetail=0`.
- **Code** — `src/modules/world_extra.cpp`.
- **Status** — not confirmed in the game; off by default.

### 4.7 Interior visibility

- **Symptom** — props vanish near walls and mirrors indoors.
- **Cause** — the interior visibility-volume test `FUN_006DBE40` rejects visible props; it is called from two places (`0x6D396F`, `0x6D3D34`). The analysis found no sign or axis error in the test itself, only three degenerate records in the occluder tables, so the root cause is not established.
- **Fix** — both calls go through a bridge that answers "visible" without running the test when the flag for that call is set. `[World] InteriorVisibility=1`: 0 as the game, 1 the first call (what ZachFix does), 2 both.
- **Code** — `src/modules/world_extra.cpp`, the bridge in `src/stubs.h`.
- **Status** — not confirmed in the game. An open player report (a hole in a hotel corridor wall) may be related; its cause is unknown.

### 4.8 Far full models (Alternate3D)

- **Symptom** — objects pop in front of the player.
- **Cause** — the streaming manager's residency state machine `FUN_005F19B0` shows objects outside a 4x4 block of cells around the view (about 5000 units wide) by a low detail "alternate" package and swaps in the full model only inside the block.
- **Fix** — a hook after each of its three calls (`0x5F23AD`, `0x5F2413`, `0x5F24DC`) looks at the objects in a wider ring of cells and asks the engine, through its own `FUN_005F1790`, for their full model. It follows the engine's own exceptions (some resources and object types, the player's car, the other grid mode) and touches nothing it cannot validate. `[World] Alternate3DScale=1` (1 as the game, 2 one more ring, 3 the whole streamed area); costs memory; not installed with `[Debug] SafeMode=1`.
- **Code** — `src/modules/world_alt3d.cpp`. Idea from ZachFix; the algorithm and checks are the mod's own.
- **Status** — not confirmed in the game.

---

## 5. Map, waypoints and residents

### 5.1 The full pause map

- **Symptom** — the pause map shows a small window of the town, cannot zoom out, and turns with the player.
- **Cause** — the map draws a 3x3 window of the 64 overworld tiles, floors the zoom at 1.0 (`0x65919F`, `0x6591F0`), keeps the view locked to the tiles around the cursor, releases tiles it no longer needs, and rotates with the player's heading (seven reads, `0x659499`..`0x65D6B3`, and the arrow at `0x65C27B`).
- **Pan limit when the map opens (0.8.11, [#36](https://github.com/LittleBitUA/UltimateFIXDP/issues/36))** — how far the cursor may go depends on the zoom (`g_mapLimit` in `src/modules/map_fix.cpp`), and it was worked out only in the zoom clamp, which runs when the zoom changes. A map that opened zoomed out kept the limit of the last zoom, on a fresh start the one for a close view, so the edges were out of reach until the zoom was touched. `MapZoomInitWorker` now sets the limit too. Not confirmed in the game.
- **Fix** — all 64 tiles are drawn and the zoom goes down to a chosen minimum; the tiles (resource ids 0x937..0x976) are never deleted or released (entries of `0x6B3AA0` and `0x6B2830` are hooked) and a missing one is requested when the draw looks it up (`0x65A32A`); the orientation is fixed north or south up with a counter-rotated player arrow; the pan is clamped inside the town (`0x659534`, `0x659574`). Every site is checked first, and a failure in the middle reverts what was written. Each opening logs how long the tiles took. `[Map] Enabled=1`, `Orientation=1` (0 turns with the player, 1 north up, 2 south up), `MinZoom=20`, `DefaultZoom=20` (percent).
- **Code** — `src/modules/map_fix.cpp`. Ideas and addresses from MapFix by Behelit09; two of that mod's function identifications were corrected by the analysis (`0x700620` clears the mouse wheel delta, `0x6C5FD0` looks an object up by its handle).
- **Status** — confirmed in the game by the tester.

### 5.2 The zoom gauge (0.7.19)

- **Symptom** — the marker of the zoom gauge leaves its track to the left at small zooms.
- **Cause** — a side effect of 5.1: the game places the marker at `(zoom - 1.0) / 2.5` of the track (`0x65DBC1`..`0x65DBD7`), its own range of 1.0..3.5, and the mod lets the zoom go below 1.0.
- **Fix** — the two operands are pointed at the mod's minimum and its whole range.
- **Code** — `src/modules/map_fix.cpp`.
- **Status** — confirmed in the game by the tester (0.7.19).

### 5.3 Waypoints

- **Symptom** — the game has no player-set waypoint.
- **Cause** — an addition.
- **Fix** — F7 (or the DualSense touchpad) on the pause map sets a waypoint at the map centre, in the world at the player or the free camera; Shift+F7 removes it; Ctrl+F7 puts it on the game's current objective. In the world the distance is drawn like the game's own "%d Yards" label: projected with the game's view-projection matrix and printed through the game's text function in the game's font, with the game's own factor for yards. Since 0.7.20 F7 in the world takes a set waypoint away instead of moving it to the player's feet ([#12](https://github.com/LittleBitUA/UltimateFIXDP/issues/12)), and off the screen or behind the camera nothing is drawn, like the game's own marks ([#18](https://github.com/LittleBitUA/UltimateFIXDP/issues/18)); `[Waypoint] EdgeLabel=1` brings back the label on the screen edge with an arrow. It is drawn from the entry of the game's 2D sprite draw (`0x459520`; the text draw `0x45B820` is only a fallback), at most once a frame, only into the back buffer, not in cutscenes, and only in the area the waypoint belongs to. On the pause map (draw call at `0x6541FC`) a + marks the centre and an X the waypoint; the X needs a fixed map orientation. `[Waypoint] Enabled=1`, `Key=118`, `ObjectiveKey=118`.
- **Code** — `src/modules/waypoint.cpp`.
- **Status** — confirmed in the game by the tester (the label and the beacon); a known issue of 0.7.1 was that the X drifts while the map pans. The two changes of 0.7.20 are not confirmed in the game.

### 5.4 The map point list and its limits

- **Symptom** — the minimap gives no direction to a player-set waypoint.
- **Cause** — the minimap and the pause map draw the points of the stage-object manager (`0x0143C078`: count at +0x2E838, 4-byte entries at +0x2E83C), read through the accessor `FUN_005E71B0` and rebuilt by `FUN_005EFF20`. Both copy the whole list into fixed stack arrays without checking the count: the minimap into 256 entries right below its stack cookie (`0x5F7A91`..`0x5F7ABD`), the pause map into 257 (`0x65D490`).
- **Fix** — the waypoint is one more entry of that list (id 0xFFFF, which no game point has; type 10, an objective), so the minimap draws its chevrons on its edge towards it and the pause map its icon. The first 10 bytes of the accessor are replaced: for the waypoint's entry it returns the waypoint position, any other entry goes on in the game's code. The three rebuild calls (`0x5D3677`, `0x5D58CB`, `0x652B75`) are followed by putting the entry back. Because of the unchecked copies the entry is appended only while the list is well below 256. `[Waypoint] Minimap=1`; restart needed.
- **Code** — `src/modules/waypoint.cpp`.
- **Status** — not confirmed in the game as a separate item; the README marks the minimap arrows experimental.

### 5.5 The objective beacon and the orange colour

- **Symptom** — a bare text label looked unlike the game's own objective marks; and (issue of 0.7.18) the player's own waypoint was red like the story's objective while its minimap chevrons were orange.
- **Cause** — the first is a design choice; the second the mod's own inconsistency.
- **Fix** — while the place is on the screen, the game's own objective beacon stands over it: the arrows of `GOAL.XPC` with the yards under them, drawn by the game's `FUN_005B1120` from the pass of its own target icons (the call at `0x5D4A6F`), with an icon object the mod keeps for itself. Everything the function reads without a check is checked first (the managers exist, the player object exists, the picture is held by the game). Over one of the game's own objectives the mod draws nothing or keeps to the label. Since 0.7.19 the player's own waypoint is orange in the world and on the map; red stays for the story's objective. `[Waypoint] Beacon=1`.
- **Code** — `src/modules/waypoint.cpp`.
- **Status** — confirmed in the game by the tester (the beacon; the orange colour in 0.7.19).

### 5.6 Residents on the map and the schedule viewer

- **Symptom** — the game does not show where the residents are or what their timetable is.
- **Cause** — an addition.
- **Fix** — read-only: nothing in the game's memory is written and none of its functions is called, because its getters create their singletons on first use. The same lookups the game does (NPC registry, resident kind, area, timetable block and entry for the time) are done again over the same data, every pointer is checked with `VirtualQuery`, and 38 instruction sites that prove the offsets (`kNpcFacts` in `src/sites.h`) must match or the module stays off. It gives named marks on the pause map and the Residents page of the F10 menu. Not installed with `[Debug] SafeMode=1`.
- **Code** — `src/modules/npc_map.cpp`, `src/schedule.h` (host-tested), `src/ui/residents.cpp`.
- **Status** — confirmed in the game by the tester (the Residents page); the marks on the map are not listed separately.

---

## 6. Camera, photo mode and cheats

### 6.1 Free camera

- **Symptom** — no way to look around freely or to hide the interface for a screenshot.
- **Cause** — an addition.
- **Fix** — the main tick builds the view matrices of the render camera (context at `0xBD9648`: eye +4, target +0x14, up +0x24, field of view +0x54) with `FUN_006B62E0`; the call at `0x401BD1` goes through a bridge that lets the mod change the camera data first. Nothing else of the camera logic is touched, so switching off puts everything back at once. While it flies the game receives no keyboard, mouse or pad input. The HUD key also clears the minimap's own "on" byte (`0x8C29F8`), since the minimap does not look at the HUD flag. `[FreeCam] Enabled=1`, `Key=116` (F5), `HudKey=115` (F4), `Speed=20`, `FreezeGame=1`, `Fov=0`. The same bridge carries the in-play field of view and near plane, which belong to the graphics fixes. An early version turned the camera the wrong way with the mouse; that was the mod's own sign error and was fixed.
- **Code** — `src/modules/freecam.cpp`. Idea from FreeCam by Behelit09.
- **Status** — not confirmed in the game as a separate item (the field of view in play is confirmed).

### 6.2 Photo mode

- **Symptom** — the game has no photo mode.
- **Cause** — an addition.
- **Fix** — F6 opens a window of its own (since 0.7.14) with the free camera, frozen time (clock and physics, see document 03), filters, and control of the scene: the player character moved and turned by hand from where he stood (held by the fly cheat's means and landed by the game's own teleport sync), any suit through the engine's own costume function `FUN_0044E730`, any body motion held on a frame or played (`FUN_006C0480`; the game's own "play" requests are left out meanwhile, because the idle state put its motion back every frame), the face composed from weights through the actor's virtual slot +0x68, and one resident placed as a still figure, made the way the game itself makes plain characters (object type 0x13: no AI, no schedule, nothing in the save).
- **Code** — `src/modules/freecam.cpp`, `src/modules/combat_strafe.cpp` (motions, face, the figure, costume), `src/ui/menu.cpp`.
- **Status** — confirmed in the game by the tester for the face and the placed figure; the window of 0.7.14 and the body motions (marked experimental) are not confirmed. Since 0.8.0 the photo mode works from a gamepad, and York and the placed character can be dragged with the mouse, by the body or by axis handles over the head, with "Hide York" and "Hide the others" rows: dragging a character is confirmed in the game by the project owner; the axis handles, the gamepad control and the two hide rows are not.

### 6.3 Cheats

- **Symptom** — no test or convenience controls.
- **Cause** — an addition.
- **Fix** — requests come from the F10 menu and are carried out from the player update, once per frame on the game thread: money, health kept at the maximum, the clock stopped or sped up (the game's own enabling bits are remembered and given back), time of day through the game's `SetTimeOfDay` (`0x470950`) with the day/night switch, weather (re-applied when the engine drops the override), ammunition, and flying on F3 (`[Cheats] FlyKey=114`, `FlySpeed=120`). While flying, the call of the player's physics (`FUN_004E3280` at `0x52F55D`) is replaced by a sync of his two PhysX shapes, and landing uses the game's own teleport sync. One lesson recorded in the source: raising the money by 80000 in one jump hung the game, so it rises by 10000 a frame.
- **Code** — `src/modules/cheats.cpp`, `src/modules/freecam.cpp` (fly).
- **Status** — not confirmed in the game as a whole.

### 6.4 Spawner

- **Symptom** — no way to get a car or an item on demand.
- **Cause** — an addition.
- **Fix** — any of the game's 16 cars by name, loaded and shown with the call the scripts use for reward cars (`FUN_005F1840`) and moved in front of the player with `FUN_00541760`; any item by number and name through the game's give call `FUN_005019B0`. The menu says so when the game refuses an item (0.7.17).
- **Code** — `src/modules/cheats.cpp`, `src/item_names.h`.
- **Status** — confirmed in the game by the tester (cars and items, 0.7.12).

### 6.5 Play as

- **Symptom** — the other playable characters cannot be chosen in free play.
- **Cause** — the game has five player kinds with their own models and motion sets and switches between them itself with `FUN_0044F360` (game manager +0x8CA13 the kind wanted, +0x8CA12 the kind loaded).
- **Fix** — the menu row asks that function once and then shows whoever the game plays, so a switch the story makes is never undone. The kind is part of the save: the player's own character should be put back before saving. The characters past the first two are not named in the menu, to avoid spoilers.
- **Code** — `src/modules/combat_strafe.cpp`.
- **Status** — confirmed in the game by the tester (0.7.12).

### 6.6 Scene cameras of the stages (0.8.1, 0.8.2)

- **Symptom** — in some places of the stages the Xbox 360 shows a fixed view of York from above or from the side while play goes on (the first is on the forest path of the prologue); on PC the camera stays behind him.
- **Cause** — the stages define camera areas with an eye point, an optional focus point and a field of view as child nodes. The console's player tick reads them and moves the camera; the PC twin (`FUN_005026B0`, the case at `0x5036F4`) only sets a player flag. The stage data is still there.
- **Fix** — once per frame, on the bridge in front of the render camera's matrix build (6.1), the mod reads the player's current areas from the stage's node table and, for an area with an eye point, writes eye, target, up and field of view into the render camera (`0xBD9648`). The game's camera object is left alone except for one float: the yaw at `CCamera`+0x70, which the walk state steers by, is turned to the fixed view (0.8.2), so "stick up" walks up the screen. Not while aiming, in cutscenes or in the free camera. Rails are not followed. Nothing in `DP.exe` is patched. `[World] SceneCameras=1` (0 in 0.8.1, where it was a row of the Experimental tab; on for everyone and without a menu row since 0.8.2). The data layout, the yaw measurement and the log lines are in [09, section 4](09-xbox-360-comparison.md#4-fixed-scene-camera-areas).
- **Code** — `SceneCamera`, `MeasureYawOffset` in `src/modules/freecam.cpp`.
- **Status** — the picture at the first area is confirmed in the game by the project owner. Walking turned with the view is not confirmed in the game, nor is any other area.

### 6.7 The storeroom seen from above (0.7.22)

- **Symptom** — the box job in the Milk Barn's storeroom is played from above on the Xbox 360 and from behind York on PC ([#25](https://github.com/LittleBitUA/UltimateFIXDP/issues/25)).
- **Cause** — the port shows the top view of the job's own script (`EVENT/SUBEVENT/0_0086.DSB`, event 32) only while the "stop or reset" choice is up.
- **Fix** — while the puzzle's manager object exists (pointer at `0x01472254`) and the script's flag for the job is set (bit 0x20000000 at CGame+0x8C5C8), the mod writes that script's eye, target and angle into the render camera every frame and sets the walking yaw to the view, as in 6.6. `[World] WarehouseTopView=1` (0 and a menu row from 0.7.22 to 0.8.1). Details in [09, section 5](09-xbox-360-comparison.md#5-the-storeroom-seen-from-above).
- **Code** — `JobCamera` in `src/modules/freecam.cpp`.
- **Status** — not confirmed in the game.

---

## 7. Text, mods and game files

### 7.1 The Cyrillic byte-text fix

- **Symptom** — in a translation that puts Cyrillic into a single-byte code page, the credits and a few formatted texts show wrong or missing glyphs.
- **Cause** — the byte-string text draw `FUN_0045B820` reads each character with `movsx` and compares it with 0xA9 as a signed value (`0x45BB0D`), so every byte of 0x80 or more lands above the font atlas.
- **Fix** — the 7 bytes are rewritten to `movzx` plus a byte compare, so those characters index the atlas rows like any other. `[Fixes] ByteTextCyrillic=0`; restart needed.
- **Code** — `src/modules/small_fixes.cpp` (`InstallByteTextFix`).
- **Status** — not confirmed in the game; off by default.

### 7.2 Text overlay and translator tools

- **Symptom** — translating the game means rebuilding `MES_ALL.MES` for every change, with no way to see which record is on the screen.
- **Cause** — all of the game's text is one file drawn by one function (`FUN_0045C9F0`) with one font atlas.
- **Fix** — four tools in `[Language]`, each with its own key:
  - `TextOverlay=1`: `UltimateFix\text\mes_all.json` and `glyphmap.json` (the files of the SWERY Localization Tool) and `*.txt` corrections are merged into a copy of the loaded file, handed over at the one place the game binds it (`call FUN_006B2BE0` at `0x45F679`). The game's files are not written. Refused texts go to `UltimateFix\loc.log` with the reason. Without those files nothing is hooked.
  - `TextDump=0`: writes the loaded file as JSON.
  - `ShowMessageId=0`: the drawer's entry is wrapped and the id of each record is printed over it.
  - `GlyphLog=0`: the function every glyph quad goes through (`FUN_0045A760`) is watched for cells that are empty in the atlas and for draws that overflow the batch of 768 quads. Its worker is integer-only code, because the callers keep values on the x87 stack across the call.
- **Guarded corrections of the game's own text (`textfix`, 0.8.0)** — a mod may hold `textfix\*.txt`. A correction is two lines:
  ```
  0x1234 ? the text the record has in the original game
  0x1234 = the corrected text
  ```
  `ReadTextFixes` applies the second line only when the loaded record says **exactly** the first one: the expected text is encoded with the same encoder and compared with the record. A record a translation has already replaced is skipped, a record that says something else (a translated file, another edition of the text) is skipped, and a `=` line without its `?` line is never used. So a correction of an English typo cannot land in a translated game, whatever order the mods are in. Unlike a `text\` folder, `textfix` does not make its mod the source of the translation. The files of all enabled mods together may be 4 MB. The log reports `text: corrections (textfix): N used, N left out because a translation has the record, N because the loaded text is not the one they correct`. The bundled Fix mod carries the first corrections (`textfix\english.txt`) for two reported typos and one mismatched set of titles ([#27](https://github.com/LittleBitUA/UltimateFIXDP/issues/27), [#22](https://github.com/LittleBitUA/UltimateFIXDP/issues/22)). They were checked on the build host against the game's real message file: each expected line matches its record and each corrected line encodes. They have not been seen in the game.
- **Code** — `src/modules/text_overlay.cpp`, `src/mes.h`. The guide is `docs/TEXT_OVERLAY.md`.
- **Status** — not confirmed in the game for the overlay path; the tester's own translation is loaded as game files by name (7.4).

### 7.3 Mod manager

- **Symptom** — every kind of replacement (text, textures, game files) needed its own folder and tool.
- **Cause** — an addition.
- **Fix** — each folder in `UltimateFix\mods\` is a mod: `text\` (a translation), `textures\` (`<hash>.dds` or `.png`), `textfix\` (guarded corrections, 7.2), `quests\` (`.dpquest` files, document 06), and any other file as a game file by name. `mod.txt`, `info.txt` or `mod.ini` describe it (English or Ukrainian keys, any encoding Notepad saves), with an optional long description file and a cover picture. `mods.txt`, written by the F10 page, keeps the order and the switches; the first mod wins. Everything is read once at start. Since 0.8.0 the F10 page is a library: tiles with the mod's cover and a green dot while it is on (grey while off), and a view of one mod with its cover, what it brings, its whole description and its buttons. The mods folder is read again while the page is shown, so a new folder appears without a restart (switched on); what the game has already loaded stays, and the page says that a restart is needed. A mod may give its description per language (`Description_uk=`, `Description_en=`). Two bugs of the mod's own are on record: until 0.7.5 a texture in a mod folder was found but looked for in the wrong folder and never loaded, and with such a mod present the own override folders failed the same way; and until 0.7.19 a small texture of the bundled Fix mod was replaced everywhere in the town because the game uses it in many places, so it is now applied only in the prologue.
- **Code** — `src/modules/mods.cpp`, `src/ui/mods_page.cpp`, `src/modules/texture_override.cpp`.
- **Status** — confirmed in the game by the tester (game files by name and textures by hash; the library's tiles, the view of a mod, and new mods appearing, 0.8.0). That the 0.7.19 limit of the smoke texture explains a player's wrong-texture report is a guess and is not confirmed.

### 7.4 Game files by name

- **Symptom** — replacing a file of the game means repacking an archive.
- **Cause** — the loader `FUN_006B33F0` (loading thread only) reads from the `DPSERIAL` archives or the language folders, with one branch for DLC (CAddon) files (`cmp [ebp-40h],0 / je` at `0x6B34E0`).
- **Fix** — that branch is replaced by one jump to a stub: with no DLC path the mod's worker may hand over the data of a file from a mod, stored where both readers store theirs. The data is read whole into memory from the game's own `malloc` (`0x73A8DC`), because the game frees it with its `free`. A file right in the mod folder is found by its name alone when that name is unique among the game's 18340 resources; otherwise it needs the game's path. A `.dds` or `.png` named like an `.XPC` replaces the texture inside it. Not taken: an XZP1-packed file and empty files.
- **A model is looked over first** — the game trusts every count and offset of a model file, so a mod's `*.XMD` passes `src/xmdcheck.h` before it is handed over; a model that fails is left out with a line in the log and the game reads its own ([14, section 11](14-models.md#11-what-the-mod-checks-before-the-game-sees-a-model)). The physics file beside a model (`*.XNV`) is looked over in the same way ([14, section 12.5](14-models.md#125-changing-a-file-and-what-the-mod-checks)). Tested on the host (`tests/test_xmdcheck.cpp`), not seen in the game.
- **Code** — `src/modules/game_files.cpp`, the stub in `src/stubs.h`.
- **Status** — confirmed in the game by the tester (a font container and the text file loaded from a mod folder).

### 7.5 What a mod may hold, and updates from GitHub (0.8.0)

- **Symptom** — a mod had to be updated by hand, and nothing said what a mod folder is allowed to contain.
- **Cause** — an addition.
- **The rule** — a mod is **game data only**. The mod itself never runs anything from a mod folder; the rules below keep other programs from arriving on the disk through it. They are one header, `src/modcheck.h`, without Windows headers, used both for an archive about to be installed and for a folder that is already there, and tested on the host (`tests/test_modcheck.cpp`):
  - **Paths.** Relative, at most 200 characters and 10 parts, each part at most 100 characters; no drive letters, no `..`, no backslash, no control characters, no trailing dot or space (Windows would drop them: two names for one file), no device names (`con`, `nul`, `com1`…).
  - **Kinds.** A list of what is allowed; anything else is refused: `mod.ini`; pictures (`dds`, `png`, `jpg`, `jpeg`, `bmp`); the game's own formats (`xpc`, `xmd`, `xam`, `xca`, `xnv`, `dsb`, `mes`, `nod`, `pkg`); sound and video (`xwb`, `xsb`, `xgs`, `wav`, `ogg`, `wmv`); texts (`json`, `txt`, `md`, `dpquest`).
  - **Content.** The first bytes are looked at whatever the name is: a Windows program or library (`MZ`), a Linux program, a script that starts with `#!`, an archive (zip, rar, 7z, cabinet) or an installer package is refused.
  A folder that is already installed is only reported: files that are no game data are counted, named in the log (`mods: <folder> holds a file that is no game data and is not used`) and shown on the mod's view as "Foreign files".
- **Updates** — a mod names its repository in `mod.ini` (`GitHub=owner/repository`; the name is checked against the characters GitHub allows). While the Mods page is shown, once per run, a worker thread asks `api.github.com` for the latest release of each such mod. A release counts as newer when its tag differs from the installed version and, where both are dotted numbers, is the larger one (a leading `v` is ignored); it must have a `.zip` attached under that repository's own download address. The page then says so, and the player decides.
- **Install** — on the player's word the archive is downloaded into memory (at most 256 MB) and read with the mod's own zip reader. Two passes: the first judges **every** entry by path, kind, size (at most 128 MB per file, 600 MB in all), a checksum-verified unpack and its first bytes; one refused entry refuses the whole archive, and each is named in the log (`mod update: <repo>: refused "<name>": <why>`). Only then the second pass writes the files into a new folder under `UltimateFix\mods_incoming\`. A single top folder of the archive is left out; a folder the mod manager knows (`text`, `textures`, `files`, `updata`, `quests`, `textfix`) is kept. The old mod folder is moved to `UltimateFix\mods_backup\` (nothing is deleted) and the new one takes its place; if that fails the old one is moved back. The new files are used from the next start.
- **Where updates come from** — `ufx_release.txt` in the mod's folder records the repository and tag it was installed from, so an archive whose `mod.ini` names another repository cannot move the mod's updates somewhere else.
- **Code** — `src/modcheck.h`, `src/modules/mod_update.cpp`, `src/modules/mods.cpp` (`CountForeign`), `src/ui/mods_page.cpp`. The guide for mod authors is `docs/MODS.md`.
- **Status** — the rules are host-tested. The check against GitHub and the download and install of a release are not confirmed in the game.

---

## 8. Launcher and updater

### 8.1 Launcher replacement

- **Symptom** — every start goes through the stock launcher window (PLAY / Setting / Exit).
- **Cause** — Steam starts `DPLauncher.exe`. The screen mode comes only from the command line: without arguments the game is windowed, and any argument sets the fullscreen flag at `0x0148BBC0` (the exact argument `-full1280` also sets the 1280x1024 flag at `0x0148BBC4`).
- **Fix** — when the game starts, the mod puts a small quick-start program (embedded in the DLL) in place of `DPLauncher.exe`; it starts `DP.exe` at once, and Shift opens the original, kept as `DPLauncher_original.exe`. The first start after installing still shows the stock launcher. If Steam restores the file, the next start puts the stub back; a stub of another release is replaced and never kept as "the original". With `[Display] Borderless=0` or with DPfix next to the game the stock launcher stays, because real fullscreen comes only from its Full Screen box. With the borderless window on, the three stores of 1 at `0x7006CE`, `0x7006E4` and `0x7006D8` are cleared, so every argument gives the windowed path. `[General] ReplaceLauncher=1`; 0 puts the original back.
- **Code** — `src/modules/launcher_install.cpp`, `src/launcher_stub.h`, `src/modules/display.cpp` (the argument stores).
- **Status** — not confirmed in the game as a separate item.

### 8.2 Updater

- **Symptom** — a new version had to be downloaded and unpacked by hand.
- **Cause** — an addition.
- **Fix** — some seconds after the start, on its own thread, one anonymous request asks the project's GitHub page for the latest stable release. A newer one shows on the start card and the About page; F9 downloads the release zip into memory, checks every entry (CRC), writes the new DLL next to the loaded one, renames the loaded one aside and gives the new one its name, writes the files of the archive's `UltimateFix\` folder, and restarts the game. `UltimateFix.ini`, mods, save backups and logs are not in the archive and stay. Any failure before the swap leaves everything as it was. The restart is refused while a save is being written. `[Menu] CheckUpdates=1` (0.7.2).
- **Code** — `src/modules/updater.cpp`, `src/inflate.h`.
- **Status** — confirmed in the game by the tester (self-update by F9). Whether the updater unpacks the bundled `mods\Fix` folder from the zip is an open question in the project notes.

---

## 9. Summary table

"Confirmed" = confirmed in the game by the tester; "confirmed (player)" = confirmed by a credited tester other than the main one; "not confirmed" = not confirmed in the game.

| Fix | Ini key | Default | Status |
|---|---|---|---|
| 1.1 Pad hook | none | on | confirmed (player), 0.7.7 |
| 1.2 Default bindings | `[Input] DefaultPadBindings` | 1 | not confirmed |
| 1.3 Keyboard / pad switching | `[Input] AutoSwitch` | 1 | not confirmed |
| 1.4 XInput fallback | `[Input] XInputFallback` | 1 | confirmed (player), 0.7.7 |
| 1.4 Right stick check | `[Input] RightStickCheck` | 1 | not confirmed; off for a Steam Input layout that already corrects the stick (0.8.22) |
| 1.5 Sony layout | `[Input] SonyLayout` | 1 | not confirmed |
| 1.6 Native DualSense input | `[Input] NativeDualSense` | 1 | confirmed (player) |
| 1.7 DualSense output | follows 1.8–1.10 | on | confirmed (car effects) |
| 1.8 Vibration | `[Input] Vibration`, `VibrationStrength` | 1, 100 | not confirmed |
| 1.9 Synthetic haptics | `[Input] SynthHaptics` | 1 | confirmed (driving) |
| 1.10 Adaptive triggers | `[Input] AdaptiveTriggers`, `AdaptiveAim`, `Car*` | 1, 1, see text | confirmed (car); weapons not confirmed |
| 1.11 Stick profile | `[Input] StickProfile` | 1 | not confirmed |
| 1.12 Low-latency polling | `[Input] LowLatencyInput` | 0 | not confirmed |
| 1.13 Mouse speed and inversion | `[Input] MouseSensitivity`, `InvertMouseX/Y` | 100, 0, 0 | confirmed |
| 1.14 Button icons | `[Graphics] GlyphTheme` | 1 | confirmed |
| 1.15 Keys while the game is not in front (0.7.20) | none | on | not confirmed |
| 1.16 Snap to the nearest enemy with R3 | `[Input] LockOnR3` | 0 | confirmed (Steam) |
| 2.1 Aim and fire on the triggers | `[Input] TriggerFire` | 1 | not confirmed |
| 2.2 Gas and brake on the triggers | `[Input] TriggerDrive` | 1 | confirmed (0.7.15) |
| 2.3 Siren / boost on L1, emergency brake on R1 (0.7.21) | with `TriggerDrive` | on | confirmed by the reporter |
| 2.4 Analog gas and brake | `[Input] AnalogTriggers`, `TriggerDeadzone` | 0, 30 | not confirmed |
| 2.5 Swap triggers | `[Input] SwapTriggers` | 0 | not confirmed |
| 3.1 Combat strafe | `[Input] CombatStrafe` | 0 | not confirmed |
| 3.2 Quick turn | `[Input] QuickTurn` | 1 | confirmed |
| 3.3 Lock-on aim height | `[Fixes] LockOnAim`, `LockOnHeight` | 1, 40 | not confirmed |
| 3.4 Aim limit tolerance | `[Gameplay] AimTolerance` | 0 | not confirmed |
| 3.5 Difficulty | `[Gameplay] DifficultyControl`, `Difficulty` | 1, 1 | confirmed |
| 3.6 Flash effects at console speed | `[Fixes] HalveFlashEffects` | 1 | not confirmed |
| 3.7 Car doors without the animation | `[Gameplay] SkipCarAnimations` | 0 | confirmed (Steam) |
| 3.8 The driving camera stays behind the car | `[Gameplay] CarCameraBehind`, `CarCameraLag` | 0, 10 | confirmed (Steam) |
| 4.1 Wet reflections | `[Gameplay] WetReflections` | 1 | confirmed |
| 4.2 HOUSE_LIST byte order | `[Fixes] HouseListFix` | 1 | not confirmed |
| 4.3 Culling distances | `[World] FarClass3/4/5` | 5000, 1000, 3000 | confirmed (doors, 0.7.19) |
| 4.4 Activation radius | `[World] ActivationScale` | 1 | not confirmed |
| 4.5 LOD distance | `[World] LodScale` | 1 | not confirmed |
| 4.6 High detail | `[World] HighDetail` | 0 | not confirmed |
| 4.7 Interior visibility | `[World] InteriorVisibility` | 1 | not confirmed |
| 4.8 Far full models | `[World] Alternate3DScale` | 1 | not confirmed |
| 5.1 Full pause map | `[Map] Enabled`, `Orientation`, `MinZoom`, `DefaultZoom` | 1, 1, 20, 20 | confirmed |
| 5.2 Zoom gauge (0.7.19) | with `[Map] Enabled` | on | confirmed |
| 5.3 Waypoints | `[Waypoint] Enabled`, `Key`, `ObjectiveKey`, `EdgeLabel` | 1, 118, 118, 0 | confirmed (0.7.20 changes not confirmed) |
| 5.4 Map point list entry | `[Waypoint] Minimap` | 1 | not confirmed (experimental) |
| 5.5 Objective beacon, orange colour | `[Waypoint] Beacon` | 1 | confirmed |
| 5.6 Residents | none | on | confirmed (Residents page) |
| 6.1 Free camera | `[FreeCam] Enabled`, `Key`, `HudKey`, `Speed`, `FreezeGame`, `Fov` | 1, 116, 115, 20, 1, 0 | not confirmed |
| 6.2 Photo mode | menu only | — | confirmed (face, figure); rest not confirmed |
| 6.3 Cheats | `[Cheats] FlyKey`, `FlySpeed` | 114, 120 | not confirmed |
| 6.4 Spawner | menu only | — | confirmed |
| 6.5 Play as | menu only | — | confirmed |
| 6.6 Scene cameras (0.8.1, 0.8.2) | `[World] SceneCameras` | 1 | picture confirmed (one area); walking turn not confirmed |
| 6.7 Storeroom seen from above (0.7.22) | `[World] WarehouseTopView` | 1 | not confirmed |
| 7.1 Cyrillic byte text | `[Fixes] ByteTextCyrillic` | 0 | not confirmed |
| 7.2 Text overlay and tools | `[Language] TextOverlay`, `ShowMessageId`, `GlyphLog`, `TextDump` | 1, 0, 0, 0 | not confirmed |
| 7.2 Text corrections (`textfix`, 0.8.0) | with `TextOverlay` | on | not confirmed (checked against the message file on the host) |
| 7.3 Mod manager and library | `UltimateFix\mods\mods.txt` | on | confirmed |
| 7.4 Game files by name | none | on | confirmed |
| 7.5 Mod rules, updates from GitHub (0.8.0) | `GitHub=` in a mod's `mod.ini` | — | host-tested; update path not confirmed |
| 8.1 Launcher replacement | `[General] ReplaceLauncher` | 1 | not confirmed |
| 8.2 Updater | `[Menu] CheckUpdates` | 1 | confirmed |
