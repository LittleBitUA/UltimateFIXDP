# 09. The Xbox 360 comparison

**Summary.** On 2026-11-29 the code of the PC port of *Deadly Premonition: The Director's Cut* (`DP.exe` 1.01b, Steam, 32-bit, image base 0x400000) was compared, function by function, with the code of the Xbox 360 build for a list of open player reports. This document records what the comparison found, what UltimateFIXDP changes as a result (releases 0.8.1 and 0.8.2), and what was found but deliberately left alone. For every finding it gives what the PC code does, what the console code does, the addresses, the exact mechanism of the mod's change, the setting with its default, and the verification status.

A second round on 2026-12-19 compared the console's own data files (the picture table, the game scripts, the compiled shaders) with the PC ones; it is [section 14](#14-the-consoles-own-files-2026-12-19) and led to release 0.8.24.

**Every finding in this document is static analysis: it was read from the code of the two builds, not observed in a running game.** One result was afterwards seen in the game by the project owner: the picture of the fixed scene camera on the forest path of the prologue. Nothing else here has been run in the game. Each section says so again in its status line, in one of three wordings:

- **confirmed in the game by the project owner**
- **not run in the game**
- **no fix built**

Conventions: addresses are virtual addresses in the Steam `DP.exe` 1.01b, written `0x7217CC` (the GOG copy of the mod uses the translated addresses, see [01, section 1](01-how-the-mod-works.md#two-copies-in-one-dll-steam-and-gog)); a PC function is named by its address, `FUN_007217C0`; an Xbox 360 function is named as the console listing names it, `Function_823039B0`. *CGame* is the game's main state object (the "manager"). The *frame delta* is the float at `0x014AFFE0`; its unit is one step of 1/60 s, so 60 delta units are one second. An ini key is written `[Section] Key=default` and lives in `UltimateFix.ini`.

## Contents

1. [Method and limits](#1-method-and-limits)
2. [How the changes are installed](#2-how-the-changes-are-installed)
3. [Overview table](#3-overview-table)
4. [Fixed scene camera areas](#4-fixed-scene-camera-areas)
5. [The storeroom seen from above](#5-the-storeroom-seen-from-above)
6. [Lamp light fade](#6-lamp-light-fade)
7. [Tip window life](#7-tip-window-life)
8. [The far end of the sun shadow](#8-the-far-end-of-the-sun-shadow)
9. [Item effect timers](#9-item-effect-timers)
10. [Chapter replay: balance and difficulty](#10-chapter-replay-balance-and-difficulty)
11. [Event sound fade](#11-event-sound-fade)
12. [Thirteen more tick counters](#12-thirteen-more-tick-counters)
13. [Findings without a fix](#13-findings-without-a-fix)
    - [13.1 The near plane and depth precision](#131-the-near-plane-and-depth-precision)
    - [13.2 Typewriter speed of text](#132-typewriter-speed-of-text)
    - [13.3 The toolbox refuses two items (issue #30)](#133-the-toolbox-refuses-two-items-issue-30)
    - [13.4 Garbled speech in a storeroom job (issue #24)](#134-garbled-speech-in-a-storeroom-job-issue-24)
    - [13.5 A side mission's markers stay after it is cleared (issue #17)](#135-a-side-missions-markers-stay-after-it-is-cleared-issue-17)
    - [13.6 Cut items](#136-cut-items)
    - [13.7 The final composite shader](#137-the-final-composite-shader)
    - [13.8 Steering at speed (issue #38)](#138-steering-at-speed-issue-38)
    - [13.9 Wheel torques and the frame rate (issue #38)](#139-wheel-torques-and-the-frame-rate-issue-38)
    - [13.10 The car's setup factors (issue #38)](#1310-the-cars-setup-factors-issue-38)
    - [13.11 A stability aid for the car (issue #38)](#1311-a-stability-aid-for-the-car-issue-38)
14. [The console's own files (2026-12-19)](#14-the-consoles-own-files-2026-12-19)
    - [14.1 What was compared](#141-what-was-compared)
    - [14.2 The picture table SCREEN.PEA](#142-the-picture-table-screenpea)
    - [14.3 The composite shader, in full](#143-the-composite-shader-in-full)
    - [14.4 Why the console is blurrier](#144-why-the-console-is-blurrier)
    - [14.5 Game scripts](#145-game-scripts)
    - [14.6 Effects and light textures](#146-effects-and-light-textures)
    - [14.7 Colour of the reference pictures](#147-colour-of-the-reference-pictures)
    - [14.8 Readings that were wrong on the way](#148-readings-that-were-wrong-on-the-way)
15. [Why DLSS, FSR 3 and RTX Remix are not feasible](#15-why-dlss-fsr-3-and-rtx-remix-are-not-feasible)
16. [Sources in the code](#16-sources-in-the-code)

---

## 1. Method and limits

The reference is the project's own Xbox 360 recompilation of the game ([DPRecomp](https://github.com/LittleBitUA/DPRecomp)) and its listing of the console executable. For each report the PC function that owns the behaviour was located in the decompiled `DP.exe`, its console twin was found by structure (the same loops, the same constants, the same neighbours), and the two were read side by side. Game scripts (`.DSB` files of `UPDATA/EVENT`) were read where a report pointed at a scripted moment.

What this method can and cannot show:

- It shows that two builds read different constants, take different branches, or that one build lacks a piece of code the other has.
- It does not show what a player sees. A constant that differs may be compensated elsewhere; a branch that "looks PC-only" may be unreachable on the console for a reason outside the function read.
- Several findings turned out to be **the same on both platforms** (the tip window's life, the event sound fade, the toolbox rule). They are still listed: the report was real, and the mod offers a setting where the owner wanted one.
- The author of the code cannot run the game. A change built from such a finding ships switched off, in the *Experimental* tab of the F10 panel, until someone has tried it.

---

## 2. How the changes are installed

All changes of this document except the two cameras live in `src/modules/experimental.cpp` and in the ini section `[Experimental]`; in the F10 panel they are the tab *Game and world → Experimental*. The rule for that section is:

> **Stub-based fixes go in only when asked for at start; operand redirects are always in place with the game's own values.**

The two mechanisms:

- **Operand redirect.** A six-byte x87 instruction such as `fld dword [addr]` or `fcomp qword [addr]` reads a constant that the game shares with unrelated code, so the constant itself must not be changed. `Point()` rewrites bytes 2..5 of the instruction (the address operand) to the address of a variable of the mod that starts with the game's own value. `ApplyExperimental()` then writes the player's setting into the variable, so these settings change at once from the menu, and a setting left at its default leaves the game reading the same number as before. Used for the lamp light, the tip life and the sun shadow's far end. A group is redirected only when **every** site of the group has the expected bytes ("all six or none", "all seven or none").
- **Stub.** The instruction is replaced by a `call` to a small piece of machine code built by a function of `src/stubs.h` in the stub arena (see [01, section 4](01-how-the-mod-works.md#4-stubs-and-the-stub-arena)). Because that puts foreign code on a path the game runs, a stub is written **only when its setting is on when the game starts**: with the setting off, the game's bytes at that place are untouched. These settings need a restart. Used for the item timers, the replay balance and difficulty, the event sound fade and the extra tick counters.

At the end of the install the log gets one line that tells what happened:

```
experimental: lamp light distance 100 % (ready), tip time 100 % (ready), sun shadow reach 1000 (ready), event sound fade 1 s (the game's own), item timers 0, replay balance 0, more tick counters 0
```

`ready` means the operands of that group were redirected; `not available` means a site's bytes differed and the group was left alone; `hooked` means a stub was written. A site whose bytes differ also gets its own line, `experimental: <name> at <address> differs from DP.exe 1.01b, skipped`.

The two cameras (sections 4 and 5) use neither mechanism: they patch nothing and write camera values once per frame from the mod's existing camera bridge.

Every site named below is listed in `kAllSites` and is therefore checked against a real `DP.exe` by `make test`, and against the GOG executable by `make test GOGEXE=...`; the stub builders are checked by `tests/dump_stub.cpp`. That verifies the bytes and the jumps, not the behaviour.

---

## 3. Overview table

| Finding | Issue | Setting | Default | Mechanism | Status |
|---|---|---|---|---|---|
| Fixed scene camera areas | — | `[World] SceneCameras` | 1 (0 in 0.8.1) | camera values written per frame | picture confirmed in the game by the project owner (one place); walking turn not run in the game |
| Storeroom seen from above | [#25](https://github.com/LittleBitUA/UltimateFIXDP/issues/25) | `[World] WarehouseTopView` | 1 (0 in 0.7.22–0.8.1) | camera values written per frame | not run in the game |
| Lamp light fade | [#26](https://github.com/LittleBitUA/UltimateFIXDP/issues/26) | `[Graphics] LampLightDistance` | 200 (%) | operand redirect, 6 sites | confirmed by the reporter (0.8.4) |
| Tip window life | [#16](https://github.com/LittleBitUA/UltimateFIXDP/issues/16) | `[Experimental] TipTime` | 100 (%) | operand redirect, 1 site | not run in the game |
| Sun shadow far end | [#21](https://github.com/LittleBitUA/UltimateFIXDP/issues/21) | `[Experimental] SunShadowDistance` | 1000 | operand redirect, 7 sites | not run in the game |
| Item effect timers | — | `[Experimental] ItemTimersByTime` | 0 | stub, 2 sites | not run in the game |
| Chapter replay balance and difficulty | — | `[Experimental] ReplayBalance` | 0 | two stubs | not run in the game |
| Event sound fade | [#29](https://github.com/LittleBitUA/UltimateFIXDP/issues/29) | `[Experimental] EventSoundFade` | 1 (s) | stub, 2 sites | not run in the game |
| 13 more tick counters | — | `[Experimental] MoreTickCounters` | 0 | the tick stub, 13 sites | not run in the game |
| Depth-based near plane | [#4](https://github.com/LittleBitUA/UltimateFIXDP/issues/4) | — | — | — | no fix built (an adaptive near plane of another kind exists) |
| Typewriter speed | — | — | — | — | no fix built |
| Toolbox refuses two items | [#30](https://github.com/LittleBitUA/UltimateFIXDP/issues/30) | — | — | — | no fix built, by the owner's decision |
| Garbled speech in a storeroom job | [#24](https://github.com/LittleBitUA/UltimateFIXDP/issues/24) | — | — | — | no fix built; cause not found |
| Markers of a cleared side mission | [#17](https://github.com/LittleBitUA/UltimateFIXDP/issues/17) | — | — | — | no fix built; probably by design |
| Cut items | — | — | — | — | no fix built |
| Final composite shader (grading, no night tone) | — | `[Graphics] XboxLook`, `XboxNightTint` | 0, 0 | the mod's copy of the shader | formula read from a console frame capture and, since 2026-12-19, from the console's shader file; the result not compared with the console in the game |
| The console's blur (depth of field, soft focus) | — | `[Experimental] ConsoleBlur`, `ConsoleBlurRows` | 0, 144 | a pass in front of the composite and one line of the mod's copy of the shader | tried by the project owner on 2026-12-19 ("seems to work"); not compared with the console side by side |
| The car's setup factors | [#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38) | `[Experimental] CarSetup` | 0 | operand redirect, 5 sites; the tyre hook | tried by the reporter: worse than the port's own setup |
| A stability aid for the car (not a console difference) | [#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38) | `[Experimental] CarStability`, `CarSideGrip`, `CarTwoWheelGrip`, `CarMassCentre`, `CarDownforce`, `PhysicsFullWeight` | 0, 100, 0, 0, 0, 0 | calls of the physics body from the car control hook; the tyre hook | 0.8.26's rule was faulty and made the car worse for the reporter; the sideways grip of 0.8.27 makes the car slide but the spins stay; the two-wheel grip of 0.8.29 was a slight improvement for the reporter at its mildest level only; the lower mass centre and the downforce of 0.8.30 were measured by his next drives as worse and as no gain; his full trace gave the cause (four wheels carry a quarter of the weight) and the downforce of 0.8.36 is built from it, not run in the game; 0.8.37 adds the switch that takes the library's division away for every body, not run in the game |
| The shadows' spray: one dark effect on PC, five bright ones on the console | [#41](https://github.com/LittleBitUA/UltimateFIXDP/issues/41) | `[Experimental] ConsoleShadowSpray` | 0 | five effect descriptions and two pictures rebuilt from the game's own files and handed to its loader | the rebuilt files equal the console's (descriptions byte for byte, pictures within the packing's error); not run in the game |

---

## 4. Fixed scene camera areas

### What the Xbox 360 does

Stages carry *camera areas*: regions in which the camera leaves its place behind the player and becomes a fixed view from a point the stage data gives, while play goes on (the HUD stays, the player keeps walking). The first one a player meets is on the forest path of the prologue, where the view becomes a high one from above and to the side.

The console's player tick, `Function_823039B0`, walks the list of areas the player currently stands in. For an area whose record starts with the byte 1 and whose second byte is not 5 it:

- sets a flag on the player (0x08000000 in the high flag word);
- reads the area's child nodes: a point node whose record starts with 1 is the **eye**, with the field of view in whole degrees as a signed byte in the record's second byte; a point node whose record starts with 2 is the **focus**; a node of another type gives **rails** the camera travels along;
- without a focus node, looks at the player's position raised by 9 units; without a field of view, uses 25 degrees;
- sets bits in the camera's flag word and writes eye, focus and field of view into the camera.

The area is skipped while the camera is in mode 2 (aiming), and while the player examines something, except in two player states.

### What the PC port does

The PC twin is `FUN_005026B0`. It has the same loop (the count of areas at player+0x3DC, their ids from player+0x3F4), and its case for this kind of area, at `0x5036F4`..`0x50374E`, **only sets the player flag**. The part that reads the child nodes and moves the camera is not there. Another function (`FUN_00534C60`, at `0x534DEE`) tests the flag and discards the result. The camera therefore stays behind the player.

Two other explanations were checked and ruled out: the examine flow (the place on the forest path is an ordinary examine spot of the stage's script) and the scripted camera request of the game manager are the same on both platforms. The examine spot is filled in by script command 9Eh (event 30000 of `EVENT/01/0_0005.DSB`) into the table at `CEvent`+0x17AC, whose reader `FUN_00439C60` answers with a message number only. The camera request (CGame+0xCEB54 the flag, +0xCEB5C the kind, 5 to 8) is raised from five places (`0x4B5615`, `0x68EC60`, `0x694778`, `0x699810`, `0x6A2D24`) that look like boss fights.

What the comparison could not tell in advance was whether the PC stage data still holds the eye and focus child nodes. The run in the game answered that for the first area: it does.

### The stage node data, as the mod reads it

The mod reads the same data the game's own accessors read (`FUN_00460540` for the map, `FUN_005E2150` for a node's type, `FUN_005E1AE0` for its record, `FUN_00448F20` for a child id), without calling them.

**The map.** A static array of map objects starts at `0x1437A20`, 0x232C bytes each; the player's map index is the 32-bit value at player+0x18 (the mod accepts 0..8).

| Offset in the map | Content |
|---|---|
| +0x04 | a byte that is non-zero while the map is in use (the mod does nothing when it is 0) |
| +0x08 | the number of nodes |
| +0x18 | pointer to the node table, 0x3C bytes per node |
| +0x1C | pointer to an array of 16-bit values holding the child lists |
| +0x20 | pointer to the pool that holds the nodes' names and records |
| +0x1182 | a 16-bit base: area id + this value = the area's node number |

**A node** (0x3C bytes):

| Offset in the node | Content |
|---|---|
| +0x00 | low four bits: the node's kind (0..5) |
| +0x02 | a 16-bit index within the kind |
| +0x04, +0x08, +0x0C | position x, y, z (floats) |
| +0x30 | index of the node's child list in the 16-bit array: the value there is the number of children, the values after it are their node numbers |
| +0x34 | offset of the node's entry in the pool |

A node's **type** is `base[kind] + index + 1`, with the bases 0, 6, 9, 0x3E1, 0x758, 0x767 for kinds 0..5. A pool entry is one length byte, that many bytes of name, and then the node's **record**; the record is what the area and child tests above look at.

**What the mod takes from it**, per frame, going through the player's areas (a count above four is taken as invalid and nothing is done):

1. the area's node number is the area id plus the base at map+0x1182; its record must start with 1 and its second byte must not be 5;
2. the children are walked (at most 16): a child of type 4 whose record starts with 1 gives the eye position and the field of view (`(signed char)record[1]` degrees); a child of type 4 whose record starts with 2 gives the focus; a child of type 2 marks the area as using rails;
3. the default focus is the player's position (player+0x58, +0x5C, +0x60) with 9.0 added to y;
4. a field of view outside 0.087..2.0 radians (none given, or nonsense) becomes 0.43633 radians, the console's 25 degrees.

Every pointer is checked for readability before it is followed. Only the first area whose record matches is looked at.

### How the mod changes the camera, and why only the render camera

`SceneCamera()` in `src/modules/freecam.cpp` runs once per frame on the game thread from `CameraWorker`, the bridge in front of the render camera's matrix build (the call at `0x401BD1` to `FUN_006B62E0`; the same bridge carries the free camera, the field of view and the near plane). It writes into the **render camera** context at `0xBD9648`:

| Field | Offset | Value |
|---|---|---|
| eye | +0x04 | the area's eye point |
| target | +0x14 | the focus |
| up | +0x24 | (0, 1, 0) |
| field of view | +0x54 | from the eye node, in radians |

The field of view and the up vector the game had are saved, and `JobCameraRestore()` puts them back before the next frame's work if the game has not written the field since (the game eases its field of view from the value it finds there, so a foreign value must not stay).

The mod does **not** hook `0x5036F4` and does not write the game's camera object (the `CCamera` singleton, pointer at `0xBE1EA4`: eye +0x0C, focus +0x1C, field of view +0x124, flags +0x11C), which is where the console code puts its values. It only overrides the finished picture, at the last point before the matrices are built, the way the free camera and the storeroom view do. What follows from that: the game's own camera logic keeps running untouched, nothing in `DP.exe` is patched for this feature, and with the option off the port's camera is simply not overridden. The override is skipped:

- while the camera mode (`CCamera`+0x154) is 2, so aiming keeps the game's camera, as on the console;
- in cutscenes, in the mod's free camera and photo mode, with `[Debug] SafeMode=1`, and while the storeroom view of section 5 is active;
- when the eye and the focus are less than one unit apart.

The console's second exception (examining) is not reproduced. **Rails are not followed**: an area that has rails and no eye point is logged and left to the port's camera.

### The yaw write that turns walking

Overriding only the picture has a cost. The walk state does not steer by the picture: it reads the camera's yaw, the float at `CCamera`+0x70 (read at `0x523D6A` and `0x524270`). With the picture moved and the yaw left alone, "stick up" walks where the port's hidden camera looks, not up the screen. The project owner noticed exactly that in the first run in the game.

Since 0.8.2 the mod sets that yaw as well:

- `MeasureYawOffset()` runs in ordinary play (camera mode 0 or 1, the game's own picture). It compares the yaw at `CCamera`+0x70 with the direction the render camera looks along, `atan2(dx, dz)` of target minus eye, and keeps the difference rounded to one of two values, 0 or π. This is how the yaw's convention relative to the picture is found without knowing it in advance.
- While a camera area is active, the yaw is written every frame as `atan2(dx, dz)` of the fixed view plus that offset, normalised to −π..π.

Only the yaw is written; nothing else of the camera object changes.

### Logging

When the player enters or leaves an area, lines beginning `scene camera:` go to `ufx.log`: the area's node number and the first record bytes, every child with its kind, type, position and record bytes, the camera mode and player state, whether an eye point was found, and the yaw written. They are written with `SceneCameras=1` or with `[Debug] TraceCamera=1`; with the trace alone the areas are reported and the camera is left as it is. This is the evidence to ask a player for when an area misbehaves.

### Setting and history

`[World] SceneCameras=1`. In 0.8.1 the option was off by default and had a row in the Experimental tab. After the picture was confirmed, 0.8.2 turned it on for everyone and removed the row; the ini key stays. An ini written by 0.8.1 holds a 0 that was only the old default, so `config.cpp` turns it on once and writes the marker `[World] SceneCamerasDefaultOn=1`; a 0 set after that is kept.

### Status

- The picture at the first area (the forest path of the prologue): **confirmed in the game by the project owner** (0.8.1 and 0.8.2).
- Walking turned with the view (the yaw write of 0.8.2): **not run in the game**.
- Any other area of the game: **not run in the game**. Which stages have such areas, and how many use rails, is not known; the log lines above will tell.

---

## 5. The storeroom seen from above

**Report.** [#25](https://github.com/LittleBitUA/UltimateFIXDP/issues/25): on the console the box-moving part-time job in the Milk Barn's storeroom is played looking straight down; on PC the camera stays behind York.

**PC and Xbox 360.** The top view exists on PC: the game's own script for the job (`EVENT/SUBEVENT/0_0086.DSB`, event 32) sets it with the camera opcodes 2Ah (eye), 2Bh (target) and 2Ch (angle). The port shows that view only while the "stop or reset the boxes" choice is on screen; the console keeps it for the whole job. This is a separate mechanism from the camera areas of section 4.

**What the mod does.** `JobCamera()` in `src/modules/freecam.cpp`, from the same per-frame bridge, recognises the job by two facts:

- the puzzle's manager object exists: the pointer at `0x01472254` is valid and the object's vtable is `0x0078110C`;
- the script's "being worked" flag is set: bit 0x20000000 of the 32-bit value at CGame+0x8C5C8.

While both hold it writes the script's own view into the render camera (`0xBD9648`): eye (260.2, 155.9, −47.2), target (266.3, 83.9, −47.2), up (0, 1, 0), field of view 0.5236 radians (30 degrees), with the same save and restore as in section 4. It also sets the walking yaw at `CCamera`+0x70 to π/2 plus the measured offset (the picture looks along +x), so "stick up" walks up the screen. Outside the job it only measures the yaw offset. The log gets `camera: storeroom job on: view from above` and `…over: the game's camera`.

Nothing in `DP.exe` is patched.

**Setting.** `[World] WarehouseTopView=1`. Added in 0.7.22 as a menu row, off by default; on by default and without a menu row since 0.8.2 (moved once together with `SceneCameras`).

**Status.** **not run in the game.** Neither the view nor the walking direction under it has been reported on.

---

## 6. Lamp light fade

**Report.** [#26](https://github.com/LittleBitUA/UltimateFIXDP/issues/26): the light a street lamp throws on the pavement only appears when the player is almost next to it.

**PC.** Lamps are light objects drawn into the light buffer. `FUN_007217C0` fades each one out towards a largest camera distance and drops it beyond that distance. The distance depends on the zone: in the town zones (a bit of the 32-bit value at CGame+0x8C5EC) the largest distance is the smaller of the fog's end and **200** units and the fade band is **50** units; everywhere else the numbers are **140** and **35**. The function also has margin terms (operands at `0x721871`, `0x721897`, `0x720F5B`, `0x720F7E`) that read 0.0.

**Xbox 360.** The console function reads only 200 and 50, and a margin of 80 where the PC reads 0.0. The 140 / 35 branch has no counterpart there: it looks like an addition of the port.

**What the mod does.** Six instructions read the four numbers (each number as a double for the compare or subtract and, for the two distances, as a float for the load). Their operands are redirected to six variables of the mod:

| Site | Instruction | Game's value | Mod's variable |
|---|---|---|---|
| `0x7217CC` | `fcomp qword` | 200 (town) | double |
| `0x7217E1` | `fld dword` | 200 (town) | float |
| `0x7217F3` | `fsub qword` | 50 (town band) | double |
| `0x721817` | `fcomp qword` | 140 | double |
| `0x72182C` | `fld dword` | 140 | float |
| `0x72183E` | `fsub qword` | 35 (band) | double |

All six are redirected or none. The variables hold the game's numbers times `LampLightDistance / 100`, so distance and fade band grow together and the fade keeps its shape. The fog's end still limits the town distance. The console's margin of 80 is not reproduced, and the 140 / 35 branch is scaled, not removed.

**Setting.** `[Graphics] LampLightDistance=200`, per cent of the game's distance, 100..400 (100 is the game's own); changes at once. In 0.8.1 to 0.8.3 the key was `[Experimental] LampLightDistance` with a default of 100; a value above 100 set there is kept. The row is in the panel under Graphics → Light and shadows.

**Status.** **confirmed in the game by the reporter of #26** ("the setting has improved their draw distance"), after which it left the Experimental tab in 0.8.4. The default of 200 was chosen without knowing which value the reporter used.

---

## 7. Tip window life

**Report.** [#16](https://github.com/LittleBitUA/UltimateFIXDP/issues/16): the tips of one minigame leave the screen before they can be read.

**PC and Xbox 360.** A tip window (window style 38h) gets its life from one instruction: `fld dword [120.0]` at `0x45B4E3`, stored into the window at +0x120A4 and counted down by the frame delta (at `0x45F36E`). 120 delta units are **2 seconds**, whatever the length of the text. The console uses the same constants: this is the game's design, not a port defect.

**What the mod does.** The operand of the `fld` is redirected to a float of the mod that holds `120 × TipTime / 100`.

**Setting.** `[Experimental] TipTime=100`, per cent of the game's 2 seconds, 100..400 (up to 8 seconds); changes at once and applies to windows opened afterwards.

**Not built.** A life that grows with the length of the text was considered and left out in favour of the plain multiplier.

**Status.** **not run in the game.**

---

## 8. The far end of the sun shadow

**Report.** [#21](https://github.com/LittleBitUA/UltimateFIXDP/issues/21): a large far area gets brighter or darker as the camera moves.

**PC.** The sun's shadow ends at a distance the shadow code keeps as the z component of its cascade vector: **1000** units. Beyond it the pixels of the shadow receivers are discarded, and what is left there counts as **lit** (the mask is set to 1 first; an earlier version of this section said "shadowed", which was the wrong way round). The change of brightness comes from the same plane in another place: the frustum built with it also decides which objects enter the depth and normal pass, and the opaque shaders take all sun light from that pass, so an object beyond it gets ambient light only. The plane is measured along the view, so the line moves with the camera, and a far object flips as the camera turns. `[Experimental] SunLightDistance` (0.8.20) gives that second use a distance of its own. The mod's own draw distance makes it more visible: with `[World] FarClass5=3000` objects are drawn well beyond 1000 units that the unmodified port did not draw there. The light buffer itself reaches much farther (10000 units, at `0x6DC973` and in a shader constant).

**Xbox 360.** The console splits the sun shadow into five cascades, the port into three. The cascade count is the difference that was found; the setting below is an adjustment, not a restored console value.

**What the mod does.** Seven `fld dword [1000.0]` instructions take that distance: two that feed the receivers' cut-off constant (`0x6D9A4A`, `0x6D9A76`), the receiver frustum's far side (`0x6D3440`), the far split in each of the three cascade modes (`0x7334F4`, `0x733526`, `0x733558`) and the range the casters are collected in (`0x733616`). All seven operands are redirected to one float of the mod, or none is. Moving the far end stretches the same shadow map over more ground, so far shadows become softer.

**Setting.** `[Experimental] SunShadowDistance=1000`, game units, 1000..3000; changes at once.

**Status.** **not run in the game.** Whether the line that the report shows is this cut-off is itself a reading of the code.

---

## 9. Item effect timers

**PC.** Food and drink change the rate at which hunger and sleepiness grow for a time. In `FUN_00504510` the two timers of that effect are counted down with `fsub qword [1.0]` at `0x505504` (hunger rate) and `0x5064BE` (sleep rate): **1.0 per rendered frame**, not per unit of time.

**Xbox 360.** The same count per frame, on a game that runs at 30 frames a second. At 60 frames a second the port therefore ends the effect in half the console's time, and faster still at a higher frame rate.

**What the mod does.** Each `fsub` is replaced by a call to a stub (`BuildItemTimerStub`) that subtracts time instead of a frame:

```
fld  dword [frameDelta]
fmul dword [scale]        ; 0.5
fadd dword [step]         ; 0.0
fsubp st(1), st
ret
```

The frame delta counts 1/60 s, and the console loses 1.0 every 1/30 s, so the scale is 0.5 delta units: 30 a second at any frame rate.

**Setting.** `[Experimental] ItemTimersByTime=0`; changes at once.

**Status.** **not run in the game.**

---

## 10. Chapter replay: balance and difficulty

Two differences in the chapter replay mode, under one switch.

**The balance table.** Enemy strength comes from the table `UPDATA/PRM/BC_PRM.PRM`, indexed by `chapter × 3 + difficulty`.

- **PC.** `FUN_004538D0` takes the chapter at `0x4538D9` with `movsx eax, byte [ebx+8C609h]`: always the chapter of the game being played, which in a replay is the replayed chapter.
- **Xbox 360.** In a chapter replay the console takes the chapter of the player's **real save**, so a replay of an early chapter with a late save meets enemies of the late chapter.
- **The mod.** The instruction is replaced by a call to `BuildBalanceChapterStub`: it executes the original load, and when the switch is on and the replay bit is set (bit 3 of the flags at manager+0x83500C) it loads the saved chapter instead, from manager+0x46949 (the same field one save record, 0x45CC0 bytes, lower).

**The difficulty.**

- **PC.** After a save slot is loaded the port clears the difficulty: `mov byte [ebp+8C60Bh], 0` at `0x4549C2`. The difficulty picked in the replay menu is stored at CGame+0x835021 and never read.
- **Xbox 360.** The console applies the difficulty chosen in the replay menu.
- **The mod.** The clear is replaced by a call to `BuildReplayDifficultyStub`: in a chapter replay with the switch on, the menu's value (0..2) is written to the difficulty byte; otherwise the byte is left as loaded, which is what the mod's difficulty module does at this place anyway (since the difficulty fix a loaded slot keeps its difficulty). The stub is not installed with `[Debug] SafeMode=1`.

**Setting.** `[Experimental] ReplayBalance=0`; needs a restart (stubs). The log says `experimental: in a chapter replay the balance follows the chapter of the real save` and `difficulty: a chapter replay takes the difficulty of the replay menu (experimental)`.

**Unknown.** Whether the replay bit is already set at the moment the slot is loaded has not been established; if it is set later, the difficulty half does nothing.

**Status.** **not run in the game.**

---

## 11. Event sound fade

**Report.** [#29](https://github.com/LittleBitUA/UltimateFIXDP/issues/29): the jingle that plays for an unlocked item after a racing minigame is cut off.

**PC and Xbox 360.** When a script leaves an event, `FUN_0046DE00` fades every sound of the event over 60 delta units, **one second**: `push 400h / push 3Ch` in front of two calls, at `0x46DE82` and `0x46DE92`. The racing minigame's script (`UPDATA/EVENT/00/0_0689.DSB`, events 17 to 20) leaves its event this way (script opcode 85 in mode 0, the call at `0x442E2C`), and the jingle goes with the other sounds. The console code has the same 60: the cut is in the original game too.

**What the mod does.** Each seven-byte pair of pushes is replaced by a call to `BuildEventFadeStub`:

```
pop  eax                 ; the return address
push 400h
push dword [units]       ; seconds x 60
jmp  eax
```

`eax` holds nothing the game still needs at either place. The stub is installed only when the setting is above 1 at start; after that the length changes at once.

**Setting.** `[Experimental] EventSoundFade=1`, seconds, 1..10; changes at once. The setting lengthens the fade of every event's sounds, not only of that jingle.

**Status.** **not run in the game.**

---

## 12. Thirteen more tick counters

**Background.** Many counters of the game advance by `(int)frameDelta`: `fld dword [frameDelta]` followed by a call of the float-to-integer helper. Above 120 frames a second the delta is below half a step, the integer is 0 and the counter stands still. The mod replaces the plain form of this pattern at 88 places ([03, section 1.7](03-fixes-stability-timing-saves.md#17-tick-counters-above-120-fps)).

**The finding.** A second search found the same load where the conversion follows a few instructions later rather than immediately, so the first search had missed them. Thirteen such sites are in `kSiteMoreTicks`:

| Site | Where |
|---|---|
| `0x6A9261` | `FUN_006A9260` |
| `0x6AB150` | `FUN_006AB150` |
| `0x52AF43` | `FUN_0052AF40` |
| `0x5ADB10` | `FUN_005ADB10` |
| `0x5AAFE0` | `FUN_005AAFE0` |
| `0x690B9E`, `0x690D84` | two loops |
| `0x5ACEC0` | a scaled counter |
| `0x5AE822`, `0x5AE933` | two byte counters |
| `0x455013`, `0x643DB0`, `0x40A90A` | three places that feed the counter at manager+0x834FDC |

According to the release notes the play time counter is among them. A fourteenth candidate, at `0x4DDCB5`, uses `fadd` instead of a load and was left out.

**What the mod does.** With the option on, `InstallHighFpsPhysics()` replaces the six-byte load at each site with a call to the stub the other counters use (`BuildCarTicksStub`): it loads the whole ticks of the frame's step plan while a plan is in force and the frame delta itself otherwise. Each site is checked on eleven bytes and patched on its own, so one that differs is simply left out; the log says `physics steps: N of 13 more tick counters (experimental)`. Nothing changes at 60 frames a second and below. It needs the hooks of `[Time] HighFpsPhysics`.

**Setting.** `[Experimental] MoreTickCounters=0`; changes at once.

**Status.** **not run in the game.** What each of the thirteen counters drives was not traced one by one.

---

## 13. Findings without a fix

### 13.1 The near plane and depth precision

**Report.** [#4](https://github.com/LittleBitUA/UltimateFIXDP/issues/4), and the far-texture flicker the mod's raised near plane was made for.

**Finding.** The projection is built by `FUN_006B62E0` from the near distance at camera+0x64 (the play camera is forced to 1.0 every frame at `0x5D361A`) and a fixed far distance of 200000. The scene's depth buffer is 24-bit fixed point with stencil on PC; the console uses a 24-bit floating-point depth format. Neither the console's far value nor a plain floating-point depth buffer would remove the flicker on PC by itself; what would is either a near plane that follows the nearest geometry, or reversed depth with a 32-bit float buffer, which was judged a high-risk change.

**What exists already.** The mod's `[Graphics] NearPlane` is adaptive in two simpler ways ([05, section 7](05-fixes-graphics.md#7-near-plane-and-far-texture-flicker)): indoors the game's own plane is used, and anywhere the plane is never farther than 30 % of the distance to the point the camera looks at.

**Status.** **no fix built** for the depth-based variant.

### 13.2 Typewriter speed of text

**Finding.** Text that appears letter by letter shows **three glyphs per rendered frame** on PC (`0x45EDA7`..`0x45EE02`; the timer loses the frame delta times 1000 per frame), against one glyph per six delta units on the console. On PC the speed therefore also depends on the frame rate.

**Status.** **no fix built**; nobody has reported it.

### 13.3 The toolbox refuses two items (issue #30)

**Report.** [#30](https://github.com/LittleBitUA/UltimateFIXDP/issues/30): a request to be able to store the infinite handgun in the toolbox.

**Finding.** The toolbox decides per item from a byte table at `0x64D7D0`, indexed by item id minus 0x16; the refusing branch is at `0x64C6C0`. The table refuses items 22 and 55. **The console has the same table and the same rule.** Allowing both would be a two-byte data change (the value 02 at `0x64D7D0` and `0x64D7F1`), but the item is assumed to be owned elsewhere: the fallback when a melee weapon breaks (`0x50CCBF`) and four scripts equip item 22 without checking that the player has it.

**Status.** **no fix built, by the project owner's decision**: it is the game's own rule on both platforms, and the risk above is real.

### 13.4 Garbled speech in a storeroom job (issue #24)

**Report.** [#24](https://github.com/LittleBitUA/UltimateFIXDP/issues/24): part way through the third storeroom job York starts to speak gibberish, and only skipping gets past it.

**Finding.** The job's script has no voiced line and no bad message id, so the script is not the cause. What remains are the action voices that play by themselves during the job (effort sounds when pushing, hunger, yawning, panting) or the port's known lip-sync defect. The reporter recalls seeing the same on the PC version before the mod existed.

**Second pass (0.8.19).** The reporter added that it also happens when the job is handed out, where every line is voiced, so the first finding looked at the wrong place: the lines of the hand-out and of the completion talk are voiced, and they are the ones whose lip data is flat. The message window (its update at 0045F170, Xbox Function_8224CC20) will not close the last page of a voiced line while the line's voice still plays: at 0045F5A4 it asks 0046B160 for the voice's state and stays on the line while the answer is "playing". There is no time limit, on either platform (Xbox: Function_8225C528). "Playing" on PC means the XACT cue is not in the stopped state. A cue that never reports its end therefore holds the talk on that line with the sound going on, and only skipping the scene gets out, which is the report. No code loops a voice; why the cue would not end is not known (the sound banks were not available; the console uses another sound driver).

**What the mod does (0.8.19).** The call at 0045F5A4 goes through the mod: the game's answer is passed on, a wait of more than two seconds is written to the log (`voice wait: ...`), and with `[Experimental] VoiceWaitLimit` above 0 the voice is stopped (0046B0E0 with 0, the game's own immediate stop) and the window let go after that many seconds. The wait begins only when the page is due to close, so the limit is time on top of the text's own. `VoiceWait` in `src/modules/experimental.cpp`, site `kSiteVoiceWait`.

**Status.** **experimental, not confirmed in the game.** If the log shows no `voice wait` line when it happens, the hang is elsewhere.

### 13.5 A side mission's markers stay after it is cleared (issue #17)

**Report.** [#17](https://github.com/LittleBitUA/UltimateFIXDP/issues/17): the destination markers of one side mission stay on the map after the mission is done.

**Finding.** The events that run when the mission is cleared (event 30001 of the scripts `0_0085`, `0_0656` and `0_0014`) never switch the mission's destination spots off. Nothing in the PC code differs here; it reads as the game's design.

**Status.** **no fix built; probably by design.** Not compared in a game without the mod by the reporter.

### 13.6 Cut items

**Finding.** Of the items sometimes listed as cut, only 86 and 87 cannot be obtained in the game; 91, 92, 144 and 145 can. An item whose pocket limit is 0 can never be given by the game's give call.

**Status.** **no fix built**; restoring cut content is outside the current scope.

---

### 13.7 The final composite shader

Found on 2026-11-30, after this document was first written, and the one finding here that comes from a frame capture and not from the executable.

The console loads its shaders from the disc (`UPDATA/COMPILED/*.XFX`), so they are not in the executable, and the listing the project has lacks the data section altogether. A frame capture of the console version run in an emulator holds the composite as the emulator translated it, one microcode instruction at a time, together with its constants:

```
c = scene * (key / lum) + bloom * force
c = saturate((c - k) * (1 - 2k))
c = lerp(c, dot(c, (0.30, 0.59, 0.11)), chroma)
c += offset
```

In the captured frame: force 0.8, k 0.05, chroma 0.5, offset (0.04, 0, 0.02), key 0.24, the same numbers the PC game hands to its shader, which no longer reads the last four.

What the console's shader lacks against the PC one: the bluish night tone (`lerp(col, luma * (1.05, 0.97, 1.27), night)`), the `+ 0.001` in the gain, and a clamp after the offset. Its depth of field factor comes from a 256x32 curve texture and not from the PC arithmetic. The target is plain 8-bit and the capture carries an identity gamma ramp.

The mod's Xbox 360 look was changed accordingly in 0.8.7 ([05, 13](05-fixes-graphics.md)). Limits at the time: one capture, one shader variant. The first of the two open points is closed since 2026-12-19: the console's shader file holds exactly one composite and no night tone in any shader ([14.3](#143-the-composite-shader-in-full)). The second stays open: nothing read so far shows which side the PC's 0.85 exposure factor is on.

### 13.8 Steering at speed (issue #38)

Not a difference from the console but found the same way, by reading the code. The player's car (`FUN_00555B50`) works out the largest wheel angle for the current speed in degrees, between car+4DCh at rest and car+4E8h at the top speed car+4BCh, turns it into radians with `fmul qword [0x76F6D0]` at 0x557333 and clamps the steering input car+4E0h to it. `[Experimental] SteerEase` (0.8.13) points that operand at a number of the mod: pi / 180 scaled by `1 - ease * speed / top speed`, set for each car right before its control runs (`SteerEaseForCar`, called from `CarDriveHook`). The option does not slow the movement of the steering input itself. That was found later, in the player's driving state: `fmul qword [0x775A80]` at `0x4DDBF1` moves car+4E0h towards its target by 0.045378558 rad per 1/60 s (156 degrees a second, full lock in about 0.2 s), and `[Experimental] SteerRate` points that operand at a number of the mod. Neither was confirmed in the game.

### 13.9 Wheel torques and the frame rate (issue #38)

A player reported that the car spins far more easily with the frame limit at 30 than at 60, and that reversing at 30 is faster and matches console footage. The cause is in `FUN_00555B50` (the player drives): every torque it hands a wheel is `torque * [014AFFE0h]`, the frame delta in steps of 1/60 s. Eleven places: `fld dword [014AFFE0h]`, a multiply, then the wheel's call at vtable +D8h (drive torque: 00555D6B, 00556A58, 00556CAF, 00556EAE, 005570F0) or +DCh (brake torque: 00555D90, 00556989, 00556A7B, 00556CC6, 00556ED1, 00557115). That the two slots are the drive and the brake torque is read from how they are used (the +DCh call alone gets a value when the car is held, +E0h next to them takes the steering angle), not from the PhysX headers. The physics takes two steps in a frame of two delta units and the torque stays set for both, so at 30 frames/s the car has twice the pull and twice the brakes it has at 60; the console runs at 30. Above 60 frames/s the mod's whole-step plan gives the control a delta of exactly one step, the same as at 60.

`[Experimental] CarEngine` and `CarBrakes` (0.8.16; 25 to 300 %, default 100) point those operands at two floats of the mod, `frame delta * percent / 100`, written right before each call of the car's control (`CarTorqueForCall`, from `CarDriveHook`, after the delta of that call is in place). 100 leaves the game's numbers; 200 at 60 frames/s gives the console's torques. The tick counters in the same function still read the game's delta. Not run in the game; nothing here says which setting makes the car pleasant to drive.

**Tyre grip (0.8.18).** The reporter saw little change from the two torques and sent a recording: the car slides sideways and spins on a straight road at moderate speed. An earlier note here said the tyre curve blend at 005567D6..0055694F advances per call; that was wrong: it is a plain blend between two sets of curve values by the hand brake amount (car+4ACh), computed afresh every call. The function hands each wheel two tyre force curves through the wheel's vtable slots +B4h and +B8h: an 18h-byte record by value (the game's vtable 00773EA8h, extremum slip and value, asymptote slip and value, an overall force scale; the values lie in the car from +84Ch, D0h bytes a wheel, sideways record first and the lengthwise one 18h after it, with the default scales at +D3Ch and +D40h). `[Experimental] CarGrip` (50 to 300 %, default 100) multiplies that last number. The two slots of the physics library's wheel class are hooked the first time the option is not 100 and a car with wheels is driven (`CarGripForCar`, `TyreHook0/1` in `experimental.cpp`); the hook changes a record only when the call comes from inside `FUN_00555B50` and the record carries the game's vtable, so other cars and other callers are untouched. Both curves are scaled; which slot is which was settled later by the library's own names (+B4h lengthwise, +B8h sideways, [13.11](#1311-a-stability-aid-for-the-car-issue-38)). Not run in the game.

### 13.10 The car's setup factors (issue #38)

After the options of 13.8 and 13.9 the reporter still found the car far twitchier than on the console, so the two versions' car code was compared as a whole (2026-12-19). Most of it is the same: the tyre curve values, the engine tables, the steering limits, gravity and the wheel descriptor do not differ. What differs is one function and the physics library.

The setup of the car the player gets into (`FUN_00554900`; console `Function_82352AC8`) copies the car's record from `UPDATA/PRM/CARSPEC.PRM` into the physics objects, and the port multiplies some of the numbers on the way:

| Value | Record field | Port | Console |
|---|---|---|---|
| Suspension spring | +78h | x 0.5 x `[0x776F18]` = 1.8, together 0.9 | x 1 |
| Suspension damper | +7Ch | x 3.0 x `[0x776F1C]` = 4.0, together 12 | x 1 |
| Mass centre with the hand brake | +74h | x `[0x776F24]` = 1.1 | x 1 |
| Both tyre force scales | — | x `[0x776F10]`, `[0x776F14]` = 15 | 6000 and 9500 as they are |

The record file itself was not retuned: it is resource 39B3h (a u32 count of 42, then records of A8h bytes from offset 52; +18h suspension travel, +40h mass, +70h mass centre, +74h the hand brake's, +78h spring, +7Ch damper), and its springs and dampers are still the console's 9000 / 400 and 7000 / 500. So the port's car has slightly softer springs, twelve times the damping and fifteen times the tyre force of the console's, on the console's own numbers. The six floats at 0x776F10..0x776F24 (15, 15, 1.8, 4.0, 1.0, 1.1) close a block of car tuning constants that starts at 0x776EDC; the block has 40 code references, all in car functions.

Two more differences that the mod does not touch: the console links PhysX 2.6.0 and the port 2.8.1, and the console runs the drive function once per frame with a delta of 2.0 at 30 frames/s and a digital steering target, where the port has a cubic analog steering path (chosen by the byte CGame+82EB0Ah). The console's drive function (`Function_82354198`) could not be decompiled, so it was not compared line by line.

`[Experimental] CarSetup` (0.8.23): `1` points the five reads of the suspension factors in `FUN_00554900` (0x554E32, 0x554E4C, 0x554E66, 0x554E7E, 0x554EA0) at floats of the mod holding 2.0, 1/3 and 1.0, so the products are 1 as on the console; `2` also divides the scale of the tyre curves by 15 in the wheel hook of `CarGrip`. The suspension is applied when the player gets into a car. The other readers of the same constants (`FUN_00552CB0`, `FUN_0055CA70`) are left alone. Mode 2 is a test: with the console's tyre force but the newer physics library and the port's torques the car may be worse, not better.

**Status.** tried by the reporter of issue #38 on 0.8.23: "way worse, not better". With the console's suspension the body is "like a jello"; with the console's tyre force as well the car "won't accelerate well", least of all in reverse. So the port's factors are compensation for the newer physics library, and the console's numbers cannot be carried over one by one. The option stays for anyone who wants to see it; it is not a fix.

### 13.11 A stability aid for the car (issue #38)

This is not a difference between the two versions but what was built once the comparisons were exhausted. Everything tried before acts on what goes into the car (the steering limit and rate, the torques, the tyre force, the suspension), and the reporter's verdict on all of it was that the numbers change and the fault stays: on a bump or in a quick move at speed the car comes round by 90 or 180 degrees. The aid of 0.8.26 acts on the result instead.

**The rule.** A car spins when its body turns faster than its path does; the difference of the two rates is how fast the slide angle (between where the car points and where it goes) grows. Before every physics step the mod reads two things from the body of the car the player drives: its turn rate about the vertical, and its horizontal velocity. The turn of the path is the angle between the velocity now and the velocity at the previous call, over the time between them. The difference of the rates, summed over time, is the slide angle; the sum fades with a time constant of 8 s, so an error cannot stay in it, and it starts again when the car is slow or the velocity jumps (a hit). The slide may grow at up to 1.2 rad/s (mild) or 0.7 (strong) while it is small; that allowance shrinks to nothing as the angle nears 30 degrees (mild) or 15 (strong). When the body's turn rate is over what is allowed, the mod writes a lower one, always between the body's own rate and zero: the rule takes rotation off and never adds any. Below 15 % of the car's top speed (`|car+13E4h| / car+4BCh`, the ratio the game's own steering limit uses) nothing is done, and up to 35 % the limits are looser. Lengths cancel out of all of it, so the world's unit does not matter. The rule lives in `src/carstab.h` without any dependency.

**The fault of 0.8.26.** As first released, the rule limited the growth of the slide angle in both directions by writing "the path's rate plus what is allowed". When the path turned faster than the body, that sum was above the body's rate, and the mod sped the body up to follow its path. The reporter's log shows it: nine of the eighteen logged corrections were of that kind, the first one sending a body that turned at 1.233 rad/s to 5.274 because its path turned at 6.305. The reporter's verdict was "only made it worse". 0.8.27 bounds what is written to the range between the body's rate and zero; the logged case is a test now, and a random run checks the bound.

**Reaching the body.** The car's body is the physics library's actor at `*[car+26Ch]`. The game reads its velocity through slot +E8h of the actor's table and sets it through +E0h (0x557F1D..0x557F6C: with no wheel on the ground it takes 70 % off an upward speed above 5), with the address of three floats as the one argument. The game never asks for the turn rate. In the library's interface (version 2.8.1) the four calls stand in the order set velocity, set turn rate, get velocity, get turn rate, so the turn rate is at +E4h (set) and +ECh (get). That order agrees with every slot the game does use around them (+4Ch and +50h the shapes, +120h and +128h force and torque, +140h asleep, +15Ch and +160h wake and sleep). The two slots were a deduction when 0.8.26 went out. They are confirmed twice since: the reporter's log of that version (Steam) shows the rates of a car (up to 2.8 rad/s), and the library names its own functions (`PhysXCore.dll` 2.8.1.58 from the system's PhysX folder, which is where the game's loader takes it from: slot +E0h of the actor's table holds `NpActor::setLinearVelocity`, +E4h `NpActor::setAngularVelocity`, and the functions at +E8h and +ECh report themselves as `Actor::getLinearVelocity` and `Actor::getAngularVelocity`). If the body answers with numbers that cannot be a speed, the mod writes that to the log and leaves the option off until the game restarts.

**Which car.** The control function `FUN_0054AAE0` runs a car only while the byte car+12F0h is set and sends it to the player's driving function when flag 8000h of car+434h is on; the mod's hook of that call (`CarDriveHook`, phys_freeze.cpp) uses the same two tests. The GOG build has the same code at both places.

**What the first log measured.** With the port's own setup, at 27 to 71 % of the top speed and 60 physics steps a second: the body turned at 0.2 to 2.8 rad/s when a correction began; the path turned at up to 6.3 rad/s, in half of the cases faster than the body; the summed slide was between 0.004 and 0.144 rad. The reporter describes the same thing in words: the car never slides, it spins "on a dime", like a toy car. So this car's fault is not a slide that grows: its tyres hold so hard that the path follows the wheels at once, and the whole car pivots. A rule that holds slides has little to hold here. (The numbers are taken at the first step of each correction, so they are not the largest values of the drive; 0.8.27 logs the largest ones of every ten seconds.)

**Sideways tyre grip (0.8.27).** That measurement fits the one difference of [13.10](#1310-the-cars-setup-factors-issue-38) that was only ever tried together with something else: the port gives both tyre curves 15 times the console's force. `CarGrip` at 50 % changed little for the reporter and `CarSetup=2` (one fifteenth of both, with the console's suspension) left the car pulling away badly, which is what a tyre force far above what the car can use would do at 50 % and far below it at 7 %. `[Experimental] CarSideGrip` (5 to 100 %, default 100) scales one of the two curves alone, so the pull and the brakes keep theirs. The player's drive function hands each wheel its first record through slot +B8h and the second through +B4h (0x555DBF..0x555DEE). The library names the two itself: +B4h is `NpWheelShape::setLongitudalTireForceFunction` and +B8h `NpWheelShape::setLateralTireForceFunction`, so the option scales the sideways one.

**What the library does with a tyre curve (read in `PhysXCore.dll` 2.8.1.58, the wheel's update around 0x10104380..0x10105050 at its preferred base).** The record is five numbers: the slip and the value of the curve's peak, the slip and the value of its far end, and a scale (the library calls it stiffness). For each direction the library takes the slip, reads the curve (a smooth rise to the peak, a smooth fall to the far end, flat beyond), and when the two results together exceed their peaks it shrinks both (a friction ellipse). Tyre friction is then not a force that is added but a constraint that removes the slip, with a limit on how hard it may push: the curve's value times the scale, times a factor of the wheel and of the step. So the scale sets the most a tyre can ever push, and the port's fifteen-fold scale raises that ceiling fifteen-fold in this library; if the ceiling is far above what turning the car needs, the tyre removes all sideways slip in every step and the car cannot slide, which is what the log shows. Whether the console's library (2.6.0) turns the same numbers into the same force was not compared, so "15 times the console's force" is a statement about the number only. Wheel flag 40h switches the library to another way of limiting the force and flags 2 and 4 change what counts as slip; which flags the game's wheels carry is not read yet (0.8.28 writes them to the log, with the curves the game hands over).

**The test.** `tests/test_carstab.cpp` drives a single-track car model with tyres that saturate (not the game's car: only the same kind of behaviour). A steady turn and a quick lane change within the grip are left alone; when the rear tyres lose three quarters of their grip for 0.4 s in a turn, the model without the aid comes round, and with it the slide stays at 0.72 rad in the mild mode and 0.25 in the strong one with nobody correcting at the wheel; the same to both sides and at frame deltas of 0.5, 1 and 2. The model is a car that slides, which the game's car turned out not to be, so the test shows that the rule is sound and not that it helps this car.

**Log.** `experimental: car stability: watching the car you drive ...` when an option first sees a car; `... held a spin at N % of the top speed: the body turned at A mrad/s, the path at B, now C (slide D mrad of E)` at the start of a correction (not more often than every two seconds, 40 lines at most); and, with either option on, `experimental: car: N physics steps at speed in the last T s ...: the body turned at up to A mrad/s, its path at up to B, the slide reached C mrad; ...` for every ten seconds of driving above 15 % of the top speed (60 lines at most). With `CarLog`: `experimental: car record: the body: ...`, `... wheel N: ...` once for a car, and `experimental: car record K of 10: ...` followed by one `... step N: ...` line for each of the sixteen steps (step 0 is the jump); numbers there are written as digits and a power of ten (`1234e-2` is 12.34), because the mod has no floating-point formatting.

**What the second log measured (0.8.27, the reporter's slalom at sideways grip 50, 25 and 15 %, everything else the game's).** The reporter: at 15 % the car "finally sort of felt like sliding", as if on ice and easy to bring back to a straight line, but "the absolute hard spins on a dime aren't going anywhere"; their guess is that the car loses contact with every tyre at some point and does something wrong when it regains it. The ten-second sums of the log agree with both halves. In the calm stretches the largest summed slide grew from about 0.15 rad at 50 % to 0.2 to 0.5 rad at 15 %, with the body turning at 2 to 4 rad/s. And at every setting some stretches hold a burst: the body turning at 6 to 10 rad/s (at 15 % up to 9.8 rad/s at 97 % of the top speed), the path at up to 12 to 15 rad/s, the summed slide at its cap of 1.5 rad. So lowering the sideways force lets the car slide but does not touch the bursts: they are not the tyre's sideways ceiling at work.

**What the game does with a wheel's contact (read in `FUN_005577D0`, 0x557DA0..0x557F6C).** After every step the game asks each wheel for its contact record (the wheel's slot +F8h, `getContact`: 4Ch bytes with the contact point, the load, both slips, both impulses, the material of the ground and the suspension's position). It does not look at what the call returns, and the library leaves the record untouched when the wheel stands on nothing, so a wheel in the air is judged by the record of the wheel before it (all four share one place on the stack). From the record the game counts the wheels with a load above 0.1, and marks a wheel as on the ground (the byte car+6A0h+i) when the ground's material is 11 and the contact point is within 2 units of the wheel's node. Those marks go to functions that were read only as far as their sounds (`FUN_0054B220`, `FUN_0054B990`, `FUN_0054BFC0`); with no wheel marked, a timer of air time (car+6A8h) runs and an upward speed above 5 is cut to 30 %, which is the only physics here. Nothing in the game's own code acts on a wheel touching down again, so if touching down throws the car round, it happens inside the library.

**The record (0.8.28, `[Experimental] CarLog`).** To see one such burst step by step, the mod keeps the last sixteen physics steps of the player's car: velocity, turn rate (all three axes), the share of the top speed, the steering angle (car+4E0h), the car's flags, and for each wheel whether `getContact` returned a shape, the load, sideways and lengthwise slip, sideways and lengthwise impulse, the suspension's position, the axle speed (+F4h) and the material. When the body's turn rate about the vertical changes by 1 rad/s or more in one step, or first passes 5 rad/s (above 15 % of the top speed), five more steps are taken and the sixteen go into the log; ten records a session, none in the two seconds after one. When the option first sees a car it also writes what the game gave the body (mass, both dampings, the limit of the turn rate, inertia, mass centre, solver iterations) and each wheel (radius, suspension travel, spring, damper, target, inverse wheel mass, flags). Every slot used is named by the library (`src/sites.h`). The option reads only.

**What the record showed (the reporter's third log: 0.8.28 on Steam, ten records, every car option at the game's value, 60 steps a second).** The record works on a player's machine: the body line, four wheel lines and ten records of sixteen steps came back. What the game gave this car: mass 1100, no damping of motion, 0.05 of turning, turn rate limit 7 rad/s, inertia 332800 / 345900 / 80490, mass centre (0, 0.4071, 19.47) in the body's own axes, 4 solver iterations; every wheel: radius 3.843, suspension travel 4, spring 12600, damper 1600, target 0.4, inverse wheel mass 0.1, flags 6 (slip velocity is the input of both tyre curves; the "clamped friction" flag 40h is not set). The tyre curves the game hands over each frame: for two wheels sideways (slip 6: 0.06, slip 8: 0.08) and lengthwise (slip 10: 0.04, slip 4: 0.01), for the other two sideways (slip 10: 0.2, slip 10: 0.1) and lengthwise (slip 10: 0.07, slip 11: 0.01); scales 90000 sideways and 142500 lengthwise. Read from the steps themselves:

- With every wheel unloaded the body's downward speed grows by 0.83 units/s a step, so gravity is 49.8 units/s^2, the car weighs about 54,800 force units and a wheel's share at rest is about 13,700 (**wrong, corrected in 0.8.36:** in those steps two wheels touched the road without load, and the library halves gravity then; gravity is 100, the weight 110,000, see "What the full trace showed" below). In those steps the horizontal velocity does not change at all and the turn rate only loses 0.08 % a step (the damping of 0.05): nothing acts on a car in the air, so a turn rate it left the ground with stays. The game's cut of an upward speed to 30 % ([above](#1311-a-stability-aid-for-the-car-issue-38)) is seen twice (32.7 to 9.3; 121.7 to 36.0 to 10.3).
- The wheels leave the ground in pairs: 0 and 2 are one side, 1 and 3 the other, and the pair in the air is the inner one for the direction the body is turning. Wheels 0 and 1 share one sideways curve, 2 and 3 the other. Of the 160 recorded steps, four wheels carried load in 2, three in 10, two in 35, one in 78 and none in 35 (a wheel counted above a load of 550).
- The "sideways impulse" of the library's record is the curve value times the load times the step (0.0555 x load / 60 for wheels 0 and 1, about 0.1 x load / 60 for wheels 2 and 3, at a large slip), not what the body received. What the body received follows from its change of velocity times its mass. In five steps of record 9 where one wheel of the first pair carried the car alone or nearly alone at a sideways slip of 166 to 227 units/s, that is 228 to 276 times the wheel's load times the step (228, 242 and 264 in the three steps where no other wheel carried anything): the ceiling of the sideways force is about 240 times the load for those wheels (and by the ratio of the curve values about 430 for the other pair). It fits the library's formula (limit = curve value x scale x load, divided by a step-dependent number) with a divisor of about 21. Below the ceiling the tyre takes most of the slip away within the step whatever the load.
- So a wheel that barely touches moves the whole car. In record 9 a wheel carrying a twelfth of the car's weight changed the car's velocity by 16 units/s in one step, and as its load rose to a third and then most of the weight, by 40, 52 and 37 units/s in three steps: the direction of travel turned by 24 degrees in 0.05 s and the turn rate went from +1.4 to -1.3 rad/s. In record 1 (59 to 66 % of the top speed, full lock) the inner pair is in the air, one outer wheel unloads to nothing and the other carries a third to a half of the weight; the velocity changes by 4.5 to 8.9 units/s a step (5 to 11 times gravity), the turn rate climbs from 1.6 to 5.2 rad/s in ten steps, then the last wheel lets go and the car flies on turning at 5.2 rad/s. Record 7 is the same at 72 to 77 %. In records 2, 4 and 5 a wheel touches down at a sideways slip of 200 to 270 units/s and the velocity changes by 36 to 61 units/s in a step.
- The suspension reaches its end: in record 10 one wheel carries 117,000 to 156,000 (two to three times the car's weight) for six steps with its suspension position at 3.8, the wheel's radius (an unloaded wheel that still touches shows up to 7.8, radius plus travel), while the car climbs at 119 to 124 units/s. Landings in records 3 and 8 have single steps of 298,000 and 561,000. In records 3 and 10 all four wheels are in the air with the body rolling at 4 to 7 rad/s (the car is tumbling); record 6 is a hit against something (131 units/s in one step).

In nine of the ten records at least two wheels are in the air in the steps before the jump, which is what the reporter guessed. Not established by the record: why the car gets onto two wheels in the first place (the steps before are not kept, the body's lean is not recorded, and the height of the mass centre above the road is not known), and how many wheels carry the car in ordinary cornering.

**Grip on two wheels (0.8.29, `[Experimental] CarTwoWheelGrip`).** With four wheels on the ground the grip per load measured above is what the game's handling is made of; what the record shows going wrong is the same grip on one wheel. Before every step of the player's car the mod asks each wheel for its contact and counts the wheels whose load is above the car's mass times 0.5 (about 4 % of a wheel's share at rest). While fewer than three carry load, the share of the game's sideways force scale goes down to a floor in three steps; when three or more carry load again it comes back by a constant factor a step over twenty steps (a third of a second), so a landing wheel does not get the full force at once. Levels 1, 2, 3: floors of 10, 3 and 1 % (ceilings of about 24 / 43, 7 / 13 and 2.4 / 4.3 times the load for the two pairs). The share multiplies the scale of the sideways curve in the tyre hook, for the calls from the player's driving function only; it is between the floor and 1 by construction (`CarGroundStep` in `src/carstab.h`), so the force is never raised, and a share older than half a second is not used. The lengthwise curve, steering, suspension and the body are not touched. Replayed over the ten records (the rule alone, not the car's answer to it), the share is at its floor from the third step of every record. With the option or the record on, the ten-second line of the log also says in how many steps four, three, two, one and no wheels carried load, and in how many the force was lowered; `experimental: car two-wheel grip: N of 4 wheels carry the car ...` marks the start of a lowering; a record's steps carry the share as `sg`.

**What the reporter's drive with 0.8.29 showed.** The rule works on his machine (forty `car two-wheel grip:` lines). His words: a slight improvement at Mild only; the car is still "too eager to not stick to the road", and behaves oddly whenever not all four wheels are planted. The ten-second lines count the wheels that carry load in every step at speed, and they explain both halves of that:

| Setting during the stretch | four wheels | three | two | one | none | force lowered |
|---|---|---|---|---|---|---|
| two-wheel grip 1 % | 71 % | 12 % | 9 % | 2 % | 3 % | in 33 % of the steps |
| two-wheel grip 3 % | 72 % | 14 % | 9 % | 0 % | 2 % | 33 % |
| two-wheel grip 10 % | 68 % | 15 % | 9 % | 2 % | 2 % | 29 % |
| 10 % and stability 1 | 63 % | 14 % | 14 % | 5 % | 1 % | 48 % |
| 10 % and stability 2 | 68 % | 10 % | 12 % | 4 % | 4 % | 36 % |

So in ordinary driving all four wheels carry the car in only about two thirds of the steps, and the rule of 0.8.29, with its return over twenty steps, held the sideways force down in about a third of all steps: at 3 and 1 % that is a car with almost no cornering grip a third of the time, which is why only Mild felt better. The ten records of this drive (taken at 53 to 82 % of the top speed, several with the steering at its limit): in six the car is on two wheels or fewer before the turn rate jumps (in one of them all four are in the air and the body already turns at 4.6 rad/s), and in three (records 2, 7 and 10) the jump itself is a hit: the velocity changes by 128 to 426 units/s within one step, where the wheels of the step before, at the measured ceiling and with the rule's share, could have given 3 to 18. In three others (1, 8, 9) three or four wheels carry load, the share is 0.63 to 1, and the change of 95 to 168 units/s in one step is within what the tyres' ceiling allows: the same burst as in the first ten records, this time on nearly all wheels. Wheels at the end of their suspension (position below 4.2, loads from 1.5 to 60 times a wheel's share of the weight at rest) appear in four records (5, 7, 8, 9), which fits the reporter's "wheel half clipped into ground".

**What the game does about it itself (read in `FUN_00555B50`).** The player's driving function sets the height of the body's mass centre in every call: it reads the place (`+A0h`) and sets it again (`+7Ch`, `NpActor::setCMassOffsetLocalPosition`) with a new height. In ordinary driving (00556F9D) the height is `car+D54h + car+D4Ch + car+D5Ch + car+D50h - 0.006 x speed`, where `car+D50h` is the model's height minus `car+D54h`: the model's own height, lowered by 0.006 units for each unit/s, so by 3.3 units at the top speed of 550. With the hand brake (flag 800h, and 1000h while it lets go; 00556B63, 00556DB7) it is `car+D58h + car+D50h` with no speed term (`car+D58h` is the hand-brake height that `CarSetup` already changes by its factor 1.1). In the same two hand-brake branches the game pushes the body down with `10000 x (1 - car+84Ch)` through `addForce` (00556BCB, 00556E1F), a fifth of the measured weight; in ordinary driving there is no push down, except a single push now and then: at `0x5565CD`, on a call picked by a remainder of a number at car+11DCh, a force from the constant at `0x7771E8` (100,000 downwards), under a condition that was not read. The body's mass centre in the record's first line (0, 0.4071, 19.47) is read when the car is first seen, at rest.

**Mass centre and downforce (0.8.30, `[Experimental] CarMassCentre` and `CarDownforce`).** Two constants of the same kind as the game's own, both for the player's car only, both applied right after the game's control of the car returns and before the physics step (`CarPlantForCar` in `src/modules/experimental.cpp`, the rules in `src/carstab.h`):

- `CarMassCentre` 1, 2, 3: the mass centre goes 1, 2 or 3 units below the height the game has just set (0.8.30 only; from 0.8.31 above it, see below), through the same `+7Ch` call, with the other two coordinates as read. The mod remembers the height the body reports after its own set: a height that still is that one means the game did not set its own in this call, and nothing is done, so the drop is never taken twice; a change of level or switching off starts from the game's last height (off gives it back). If the body does not report the height it was given, the option says so in the log and stays off until the restart.
- `CarDownforce` 1, 2, 3: a force straight down in world coordinates through `addForce` in the game's own mode, `share x mass x 49.8 x min(1, speed / top speed)^2` with a share of 0.25, 0.5 or 1: nothing at rest, a quarter of the full value at half the top speed (0.8.30 to 0.8.35; the 49.8 was half the real gravity and the push reaches the wheels divided by four, see "What the full trace showed" below, where the law of 0.8.36 is). It acts in the air too, so a car that has left the road comes down sooner. On a slope it has a small component along the road (5 % of the weight on a 10 % slope at full strength and top speed).

Neither feeds anything back from the car's motion. With either on, or with the record on, the wheels are counted as above, the ten-second line adds the range of heights the game set and the largest push, and the record's first lines give each wheel's place in the body (`at x y z`), which together with the suspension position gives the height of the mass centre above the road, the number missing so far.

**What the reporter's drive with 0.8.30 showed.** His words: the mass centre "only worsened it", with the downforce he "didn't observe much improvement". The ten-second lines of his log count the loaded wheels in every step at speed (two-wheel grip at Mild throughout), and they say the same, with a size:

| Setting | Steps counted | four wheels | three | two | one | none | two-wheel rule held the force down |
|---|---|---|---|---|---|---|---|
| mass centre 1 unit lower | 1462 (24 s) | 49 % | 19 % | 24 % | 7 % | 2 % | in 50 % of the steps |
| mass centre 3 units lower | 1582 (26 s) | 14 % | 20 % | 48 % | 15 % | 2 % | 87 % |
| downforce 25 % | 6432 (107 s) | 73 % | 15 % | 9 % | 2 % | 2 % | 30 % |
| downforce 50 % | 7000 (117 s) | 62 % | 15 % | 16 % | 4 % | 3 % | 46 % |
| the game's (his drive before, Mild) | | 68 % | 15 % | 9 % | 2 % | 2 % | 29 % |

So a lower mass centre takes the car off its wheels, the more the lower, and the push down does nothing for it. The stretches with the mass centre are short and were driven on other roads than the comparison, but the effect is far larger than the spread between the other rows.

The same log gives the wheels' places for the first time: the four wheel shapes sit at (-11.5, 7, 2.5), (11.5, 7, 2.5), (-11.5, 7, 38.5) and (11.5, 7, 38.5) in the body, so the track is 23 units and the wheelbase 36, and the mass centre (0, 0.41, 19.47) lies between the axles. At rest a wheel's contact is 6.75 below its shape (the suspension position of the earlier records), which puts the road at a height of about 0.25 in the body: the mass centre the game sets at rest is level with the road under the wheels, within a fifth of a unit, and the game's own lowering with the speed takes it up to 3.3 units below the road (the log has the game's heights between -3.36 and 0.86). A tyre's sideways force acts at the road, so with the mass centre below the road it would lean the car into the turn and unload the outer wheels, the more the lower the centre: that would fit the table, and it would fit the downforce changing nothing (a tyre here can pass on far more sideways force than its load, so more load does not change the ratio that tips the car). It is not measured. The record holds no orientation of the body, so it cannot say which side of the car lifts; a rough test with the velocities alone (does the side nearer the centre of the curve go down or up before the jump) says "down" in all nine records of this drive and in ten of the twenty before, and that test is disturbed by the body's pitch whenever the car turns fast.

**The mass centre the other way (0.8.31).** `CarMassCentre` 1, 2, 3 now puts the mass centre 1, 2 or 3 units above the height the game has just set (`CarCentreLift`, `CarCentreStep` in `src/carstab.h`; the same reads, the same `+7Ch` call, the same checks as before). At the highest level and at rest it is about 3 units above the road, which is still low for a car of this size. A value left in the ini from 0.8.30 now means the opposite direction.

**The full trace (0.8.31, `[Experimental] CarTrace`).** The reporter asked for everything about the car to be logged at once instead of one more number at a time. With the option on, every call of the control of the player's car, while the car moves, becomes one line of `UltimateFix\car_trace.csv` (written after the game's control and the mod's own rules, before the physics step; `TraceCar` in `src/modules/experimental.cpp`): microseconds, the step's length, the share of the top speed, the car's flags, the steering angle, the number of loaded wheels, what the mod's rules did (the two-wheel share, whether the stability rule wrote a turn rate, the push down), the mass centre's height as the game set it; the body's place and orientation (`getGlobalPosition` +28h and `getGlobalOrientationQuat` +30h of the actor, read in the library: each fills the three or four floats at the address given), velocity, turn rate, the mass centre in the body as it stands, the five numbers at car+D4Ch..+D5Ch the game's height is made of and the share at car+84Ch; and for each wheel whether it has a contact, the whole contact record (point, normal, lengthwise and sideways direction in the world, load, both slips, both impulses, material, suspension position), the axle speed, the steer angle, the motor and the brake torque (+ECh, +E4h, +E8h of the wheel: the three getters between `setSteerAngle` and `setAxleSpeed`, each a jump to the inner wheel with no argument, as `getAxleSpeed` is). 128 columns, about 4 MB a minute; the file starts anew with every start of the game and closes at 48 MB. Numbers are written with seven significant digits as a whole number and a power of ten (`CarTraceNum`, tested to read back). With the trace on, the body and wheel lines of the record go to `ufx.log` as well. It reads only.

With the orientation and the contact points the lean of the body, the side that lifts, the height of the mass centre above the road in motion and the point where the tyre forces act can be computed for every step, which the record could not give.

**What the full trace showed (read for 0.8.36).** The reporter drove 0.8.31 with the trace on: 20,715 lines, 358 s at 60 frames a second, one physics step of 1/60 s a line (the distance covered in a line over the speed is 0.01667 s). His settings can be read from the columns: downforce Medium for the first 131 s, the mass centre 3 units higher from 135 to 207 s, then the game's own and 1 unit higher.

*The wheels counted again*, in the steps above 15 % of the top speed:

| Setting | Time | four wheels | three | two | one | none | lean of the body: median, nine tenths below, largest |
|---|---|---|---|---|---|---|---|
| the game's | 73 s | 74 % | 14 % | 8 % | 3 % | 2 % | 0.6, 3.7, 22 degrees |
| downforce Medium (0.8.30 law) | 104 s | 72 % | 12 % | 10 % | 4 % | 2 % | |
| mass centre 1 unit higher | 50 s | 39 % | 27 % | 26 % | 6 % | 3 % | 2.6, 8, 20 |
| mass centre 3 units higher | 53 s | 20 % | 15 % | 33 % | 15 % | 17 % | 7.2, 33, 89 (the car lay on its side in 584 steps) |

With the table of the drive before, the mass centre is worse both lower and higher than the game's height: it is not the lever.

*The law of the vertical motion.* In free fall the vertical speed changes by 1.667 units/s a step, so gravity is 100 units/s^2 and the car (mass 1100) weighs 110,000. Over 11,600 steps with a level body, the vertical acceleration is

`(sum of the wheels' reported loads) / mass - 100 / n`, n = the number of wheels with a contact in that step,

with the slope against the load equal to 1 / mass in every group: -100.0 with no wheel touching, -50.0 with two that carry nothing, about -33 with three, and balance on four wheels at a summed load of 27,500. Fitted for each set of wheels separately, the share of gravity that is left is 0.26 for all four, 0.29 to 0.36 for the four sets of three, 0.39 to 0.54 for the pairs, 0.74 to 1.0 for a single wheel. On a level road, driving straight, the four loads sum to 27,500 at any speed. So the reported load is a true force, and the car on four wheels weighs a quarter of its weight on its springs. This also explains the 0.83 units/s a step of the earlier records: they were steps with two wheels touching.

*The cause, read in the library* (`PhysXCore.dll` 2.8.1, the body's force update at 10033C70h of the copy we have, called for every body in every step): when the body touches more than one shape and the library's parameter number 68 is not zero, the linear acceleration it hands to the solver, gravity and every force added to the body, is multiplied by 1 / n, where n is the body's count of touching shape pairs; the angular acceleration is not. The parameter's default is 1 (set in the library's start-up), and it is the one the library's interface calls "adaptive force". For the car the touching pairs are its wheels on the road (a wheel over two pieces of ground, or the body scraping something, adds to the count, which fits the spread of the fitted shares above). Not read: whether the console's older library (2.6.0) does the same; the port's own factors for the spring, the damper and the tyres (above) may be its answer to exactly this difference.

*The suspension, read in the same library:* an ordinary spring and damper as a solver row with the game's numbers unscaled; nothing in the wheel code uses a share of the mass, and the wheel flag 8 ("unscaled spring") is tested nowhere. The force is `0.7 x spring x (compression + target - skins) + (damper + spring x step) x closing speed`, never negative. With spring 12600, target 0.4 and the 0.05 of skins that gives 8820 a unit: the measured fit over 62,000 wheel samples is `8840 x compression + 1600 x speed + 3078`, and at rest 0.7 x 12600 x (0.433 + 0.4 - 0.05) = 6906 against the 6875 that a sixteenth of the weight is. The spring is set when the wheel's contact is made and not re-sent while the contact lasts.

*What that does to the car.* At rest a wheel carries 6875 and its suspension is 0.43 units from full extension, out of a travel of 4. In a typical event (full steering lock in a quarter of a second at 70 % of the top speed, sideways acceleration about 750 units/s^2) the body leans outwards at about 0.19 rad/s, and at 1.5 to 2.5 degrees the inner front wheel is at full extension with no load, while the outer wheels carry about 14,000 and 11,000. Counted over the drive at the game's settings (48 runs of a wheel leaving the road): the inner front wheel in a turn first in 48 %, a crest or bump while driving straight 29 %, the outer rear 8 %, the outer front 8 %, the inner rear 6 %. After a turn the body comes back slowly (0.02 to 0.04 rad/s), so the next turn often starts from a lean of a degree. The mass centre stands 0.1 to 0.25 units above the road in those steps (its place against the wheels' contact points), so the tyres' sideways force, which the library applies at the contact points, has next to no arm; and still, with a roll stiffness of 4 x 8820 x 11.5^2 = 4.7 million a radian, an acceleration of 750 with an arm of 0.2 leans the body by 2.0 degrees, and at 2.1 degrees the rising side has used its 0.43 units and lets go of the road while its spring still pushes with 3,000. The car is at the edge in every hard turn because its wheels carry a quarter of its weight. The mass centre tests fit the same picture: one unit lower or higher gives the force an arm four to six times longer, in either direction.

*Why the downforce of 0.8.30 did nothing.* A force added to the body is divided like gravity. Its Medium level was 0.5 x 1100 x 49.8 x (share of the top speed)^2: 13,400 at 70 % of the top speed, of which a quarter reaches the wheels, 12 % on top of their 27,500 (in the trace the push was between 3,000 and 19,000, 7,000 in the middle).

**The downforce by the measured law (0.8.36, `[Experimental] CarDownforce`).** `CarPressForce` and `CarPressSink` in `src/carstab.h`, applied in `CarPlantForCar` as before (right after the game's control of the car, for the player's car only). The push, a force straight down through `addForce`, is

`(factor - 1) x mass x 100 x (n / 4)^2 x ramp`,

with a factor of 1.5, 2 or 3 for the three levels, n the number of wheels that have a contact (read from the wheels right before, so it is the last step's), and a ramp that is 0 below 5 % of the top speed and 1 from 30 %. Divided by n by the library and shared by n wheels, that gives every touching wheel `(factor - 1)` times its standing load on top of what it has, whatever the number touching: one weight of the car on four wheels at the Medium level, a quarter of that on two, nothing in the air (a car that has left the road falls as in the game). It is bounded by twice the weight, and it does nothing for a body that has not four wheels.

The push alone would not do. It presses the body down on its springs by `(factor - 1) x mass x 100 / 16 / (0.7 x spring) x ramp` (0.39, 0.78 and 1.56 units at the three levels, out of the 3.6 units of travel left), and the mass centre goes below the road with it, which is the "mass centre lower" test again. So in the same call the mass centre is raised by that distance, on top of what `CarMassCentre` asks for and through the same `+7Ch` call and checks: against the road it stays where the game put it. The spring is read from the first wheel (`getSuspension`); without a sane spring there is neither rise nor push. Nothing is fed back from the car's motion.

A model of roll and heave on the laws above (two sides, the wheel force and the division by n as measured, the sideways force at the road, the acceleration reached in a quarter of a second and held; `tests/test_carstab.cpp`, section 12) gives the largest sideways acceleration with every wheel still on the road:

| | units/s^2 |
|---|---|
| the game (mass centre 0.2 over the road) | 802 |
| the push alone, x1.5 / x2 / x3 | 1568 / 759 / 531 |
| the push with the mass centre raised, x1.5 / x2 / x3 | 1506 / 2208 / 3614 |
| the game with the mass centre 1 lower / 1 higher / 3 lower / 3 higher | 199 / 132 / 57 / 50 |

The game's row is where the trace's hard turns are (about 750), and the last row is in the order of the reporter's drives (49, 39, 14 and 20 % of the steps on four wheels). It is a model, not the game: no pitch, no tyres, no bumps.

**The full weight (0.8.37, `[Experimental] PhysicsFullWeight`).** The other way to the same end is to switch the library's division off. The game keeps the object that `NxCreatePhysicsSDK` returned at 01493FA8h (stored at 006EC4A4; data, the same address in both builds) and sets a parameter through slot +8 of its table right after (006EC4FF to 006EC518). In the library, slot +8 is the setter (it refuses while a scene is locked) and +0Ch the getter. With the option on, `PhysicsWeightStep` (`src/modules/experimental.cpp`), called with every car's control, reads parameter 68, remembers the game's value, writes 0 and reads it back; when the read does not give what was written, or the first read is no value of a parameter, the option stands aside until the game is restarted and says so in the log. Switching it off writes the remembered value back. Nothing is touched before the option is switched on for the first time.

With the parameter at zero every wheel of a standing car carries a quarter of the weight instead of a sixteenth, so the body sinks on its springs by `mass x 100 x (1/4 - 1/16) / (0.7 x spring)` (`CarWeightSink` in `src/carstab.h`): 2.34 units for the player's car, out of the 3.6 of travel left. As with the push, the mass centre is raised by that distance (never by more than 3 units), for the player's car through the same path as `CarDownforce` and for every other car that is being driven through a table of up to sixteen cars (`CarWeightForOther`); when the option goes off, the game's heights are put back. The push of `CarDownforce` is not applied while the full weight is on: its law holds only while the library divides.

The same model gives 2260 units/s^2 with every wheel on the road, against 802 for the game and 2208 for the push at its Medium level: the two ways are equal in the model, as they should be, since the Medium push was made to give each wheel what the undivided weight gives it. They differ in what else they touch. The push acts on the player's car, only above 5 % of the top speed, and gives nothing to a car in the air. The switch acts on every body of the game that touches more than one shape: cars standing in the street sit 2.3 units lower on their springs, a body resting on several shapes is pressed four or more times harder against them, and whatever the game's makers tuned with the division in force (boxes, doors, the figure's ragdoll, if they are bodies of this library) is changed with it. None of that was looked at, and none of it was run.

**Why the inner front wheel leaves first.** In the trace's steps with a level body and four wheels on the road, the front pair carries 0.44 to 0.48 of the load, and a front suspension stands 0.35 to 0.39 units from full extension against 0.46 to 0.53 at the rear. A lean of the body takes the same distance from the inner front and the inner rear wheel, so the front one reaches full extension first, at about three quarters of the lean the rear one needs. That is the 48 % of the count above. Both ways of raising the load raise that room in proportion (to 0.7 to 0.8 units at the front with twice the load), which is why the model's limit goes up; neither changes the share between front and rear. A push placed in front of the mass centre would, and is not built: it would add a pitching moment that the model does not have, and the two options above have to be driven first.

**Not known.** Whether the wheels stay on the road with it: nobody has driven it. Whether the front wheel that lifts first (a matter of pitch, which the model leaves out) is helped as much as the model's side is. What the higher load does where the suspension reaches its stop on a bump (the library has a second row for that, not read). How the tyres answer: their force follows the load, and the load is now higher. Whether switching the library's adaptive force off altogether (`PhysicsFullWeight`) is better or worse than this push, and what it does to the other bodies of the game. Whether the console's library has the same division. Whether the lone bottomed wheel that turns the car in some records does it through its lengthwise force, which no option here touches. Whether the corrected stability rule is of any use on this car.

**Status.** 0.8.26: run by the reporter, worse (the fault above). 0.8.27: sideways grip run by the reporter: the car slides at 15 %, the bursts stay. 0.8.28: the record run by the reporter, ten records read (above). 0.8.29: the two-wheel grip run by the reporter: a slight improvement at Mild, the other two levels cut grip in a third of ordinary driving. 0.8.30: run by the reporter: the lower mass centre is clearly worse, the downforce no gain. 0.8.31: the trace and the higher mass centre run by the reporter: the trace read in full (above), the higher mass centre clearly worse. 0.8.36: the downforce by the measured law with its rise of the mass centre was not run in the game. 0.8.37: the full weight was not run in the game either; that the library takes the parameter while the game runs is read from its code, not seen.

---

## 14. The console's own files (2026-12-19)

The first comparison read code against code. This one reads data against data: the files of the Xbox 360 disc that decide how the picture looks and what the scripts do. It was started by players asking for the console's colour and depth of field, which the PC version lacks.

### 14.1 What was compared

The project owner dumped five package files from their own Xbox 360 copy of the game. They are not in the repository and are not distributed; only what was read from them is written here.

| Console file | What it holds | PC counterpart | Result |
|---|---|---|---|
| `screen.pkg` | the picture table by area, set and hour | `UPDATA/SCREEN/SCREEN.PEA` (resource 3FFBh) | byte for byte the same (669,536 bytes, the same MD5) |
| `event.pkg` | `PROJECT.DPB` and all 656 scripts in one file | `UPDATA/EVENT/**/*.DSB` | 655 scripts the same, one differs in three bytes ([14.5](#145-game-scripts)) |
| `compiled.pkg` | 762 pixel and 230 vertex shaders in the console's microcode, with constant names | the shader blobs inside `DP.exe` | one composite shader; decoded in full ([14.3](#143-the-composite-shader-in-full)) |
| `effect.pkg` | 152 packed pictures, 9 effect models, 221 effect descriptions | `UPDATA/EFFECT` | 149 of 153 pictures and 214 of 221 descriptions are the PC's; the shadows' spray is among the rest ([14.6](#146-effects-and-light-textures)) |
| `light.pkg` | five packed pictures, one model | `UPDATA/LIGHT` | four of the five pictures are the PC's |

The PC side was read from the game's own archives with `tools/dpserial.py`; the packages were taken apart and compared with `tools/x360pkg.py`. All the scripts of this section are in the repository and listed in [tools/README.md](../../tools/README.md). A third source is the console frame capture already used in [13.7](#137-the-final-composite-shader): it holds the textures of one frame, among them the sharp scene, the blurred copy and the bloom, which is what made a measurement possible in [14.4](#144-why-the-console-is-blurrier).

Limits, as before: no file here was seen at work in a running console. The capture comes from an emulator that renders at twice the console's resolution.

### 14.2 The picture table SCREEN.PEA

The two versions read the same table, so **no colour difference between them comes from data**. The differences are in what each composite shader does with the numbers.

The format, big-endian:

| Offset | Content |
|---|---|
| 0x000 | 128 pairs of s16: the first set of an area and its number of sets |
| 0x200 | records of 0x5C bytes (46 s16), 24 per set: one for each hour. 303 sets, 7272 records |

The game copies the table once (`FUN_005D86B0`) and each frame fills the ENV block of the post-processing object (CRdPost+1F8h and on) from the record of the current set and hour (`FUN_0066DBA0`). The fields whose use is known, by the index of the s16; all are hundredths except the four distances:

| Field | Meaning | Composite constant (console name, PC register) |
|---|---|---|
| 0 | bloom force | `g_fBloom`, c9 |
| 1 | exposure key | `g_fLumPrm.w`, c10 |
| 2 | adaptation speed (not in hundredths; 34 in most places) | — (`g_fElapsed`, c1 of the luminance pass on PC) |
| 3, 4 | luminance limits | — (`g_vBrightLim`, c2 of the same pass) |
| 5 | soft focus: the share of the blurred scene everywhere | `g_fSoftFocus`, c16 |
| 6 | contrast k | `g_fContrast`, c11 (and `g_fPitch` = 1 - 2k, c12) |
| 7 | chroma | `g_fChroma`, c13 |
| 8 | not known | — |
| 9..12 | depth of field distances a, b, c, d (whole numbers) | `g_fDofPrm`, c15 on PC after a conversion |
| 13..15 | colour offset, red green blue | `g_fAddsub`, c14 |

`tools/screenpea.py SCREEN.PEA --set N` prints these for the 24 hours of a set. Set 0, which a player's log shows in use in the town by day:

| Hour | Bloom | Key | Soft focus | Contrast | Chroma | Depth of field | Colour offset |
|---|---|---|---|---|---|---|---|
| 0..5 | 0.60 | 0.28 | 0.24 | 0.00 | 0.64 | -10, 16, 120, 300 | +0.08, +0.04, +0.08 |
| 8 | 0.40 | 0.28 | 0.24 | 0.00 | 0.64 | -10, 24, 160, 320 | -0.02, +0.05, +0.07 |
| 10..16 | 0.60 to 0.70 | 0.28 | 0.24 | 0.00 | 0.64 | -10, 24, 160, 320 | +0.04, -0.04, +0.12 |
| 18..20 | 0.70 to 0.50 | 0.28 to 0.27 | 0.24 | 0.00 | 0.64 | -10, 24, 160, 320 | +0.08, -0.04, +0.08 |
| 21..23 | 0.30 | 0.26 | 0.24 | 0.00 | 0.64 | -10, 24, 160, 320 | 0.00, +0.04, +0.04 |

The colour offset by day, +0.04 / -0.04 / +0.12, puts green 0.12 (30 levels of 255) below the mean of red and blue. That is the purple of the console's town by day. The PC game hands the same three numbers to its composite in c14 (an `ufx.log` of a player shows `colour offset 40 -40 120` there), and the PC shader never reads c11 to c14. The mod's Xbox 360 look reads them ([05, 13.1](05-fixes-graphics.md#131-scene-grading-the-tone-map-tail-the-port-lost)).

The soft focus of 0.24 at every hour of this set means that on the console about a quarter of every pixel of the town comes from the blurred copy of the frame, whatever its distance.

### 14.3 The composite shader, in full

`compiled.pkg` holds the console's shaders with their constant tables, so names and registers are known and nothing has to be guessed from an emulator's translation. A small disassembler for the console's microcode was written for this, `tools/xenosdis.py`; `--list` prints the package's 9 sets and 992 shaders with their constant names. There is **exactly one composite** (the shader at 0x7E40, pixel shader 5 of the second set), and no shader in the package has anything like the PC's night tone.

```
dof   = tex(g_tDof,  uv).rgb                    // the blurred scene, 256x144
scene = tex(g_tHdr,  uv)                        // the sharp scene
bloom = tex(g_tBlur, uv).rgb                    // the bloom, 256x144
lum   = tex(g_tLum,  ...).r                     // the average luminance
depth = tex(g_tMask, uv).g                      // 8-bit depth
curve = tex(g_tDepth, (depth, 0)).a             // 256x32: how blurred this depth is

t   = curve + (1 - curve) * g_fSoftFocus
mix = lerp(scene.rgb, dof, t)
c   = mix * (g_fLumPrm.w / lum) + bloom * g_fBloom - g_fContrast
c   = saturate(c * g_fPitch)                    // g_fPitch = 1 - 2k
c   = lerp(c, dot(c, (0.30, 0.59, 0.11)), g_fChroma)
out = c + g_fAddsub                             // alpha = scene.a
```

Evaluated over the whole captured frame on the capture's own textures (key 0.24, bloom 0.8, k 0.05, chroma 0.5, offset 0.04 / 0 / 0.02, soft focus 0.3, average luminance 0.2 from the frame's luminance texture), the formula differs from the frame's final picture by a median of 1.2 levels of 255 and a mean of 3.8; in flat areas, away from edges, by a median of 0.5. The larger errors sit on edges, where the emulator's doubled resolution and the stretch to the output size show. With the soft focus term left out the median is 2.3 and the mean 5.7; with the blurred scene and the bloom exchanged, 16 and 19. The frame does not pin the soft focus value itself: the error keeps falling slowly up to about 0.5.

The curve texture is drawn by its own shader (0x8C2C) from the four distances: 1 nearer than `a`, falling to 0 at `b`, 0 up to `c`, rising to 1 at `d`. A slope whose two ends coincide is guarded by `max(length, 1)`.

Against the PC composite (variant 30 of the blob at 0xBCEE68, [05, 13.1](05-fixes-graphics.md#131-scene-grading-the-tone-map-tail-the-port-lost)):

| | Console | PC |
|---|---|---|
| Share of the blurred scene | `curve + (1 - curve) * soft` | `max(curve, soft)` |
| Depth curve | a 256x32 texture read at the 8-bit depth | worked out per pixel from c15 and the packed depth; the same shape, slope guard 0.1 |
| Blurred scene and bloom | 256x144 each | 0.35 and 0.175 of the scene |
| Night tone | none | `lerp(col, luma * (1.05, 0.97, 1.27), night)` |
| Gain | `key / lum` | `key / (lum + 0.001)` |
| Contrast, chroma, colour offset | applied | handed over in c11..c14 and never read |

This closes the question left open in 13.7: the console has no other composite variant and no night tone.

### 14.4 Why the console is blurrier

Players describe the console picture as soft, with a clear depth of field, and the PC one as sharp throughout. Both versions mix in a blurred copy of the frame by the same table values, so the difference had to be in the copy.

It is not in the filter. The PC blurs its copy with 3 taps of sigma 0.5 (`FUN_006E9AD0`), which is next to nothing. The console's blur shaders (0x7388, 0x75B4, 0x77E0) loop over up to eight weights whose values are set by code, so the file does not give them; the capture does. Fitting kernels to the pair of textures in it (the sharp scene and the blurred copy), the best fit is a box reduction to 256x144 followed by 3 taps of about 0.19 / 0.62 / 0.19 on each axis, 2.8 levels of 255 off; every wider kernel fits worse. The console's filter is as weak as the PC's.

It is in the size:

| | Blurred scene | Bloom |
|---|---|---|
| Xbox 360 (scene 1024x576) | 256x144 | 256x144 |
| PC, the game's own 1280x720 | 448x252 | 224x126 |
| PC with the mod, scene 1920 wide | 672x378 | 336x189 |
| PC with the mod, scene 2560 wide | 896x504 | 448x252 |
| PC with the mod, scene 3840 wide | 1344x756 | 672x378 |

The rows for 2560 and 3840 are read from three players' logs (the mod logs the sizes of the two textures the composite is drawn with), the other PC rows follow from the same shares. On PC both buffers are a fixed share of the scene (0.35 and 0.175), whether or not the mod's `ScalePostBuffers` enlarges the storage buffers, so they grow with the 3D resolution the mod makes possible. Stretched over the screen, one texel of the PC's blurred copy covers 1.75 times less than the console's at 720p and more than 5 times less at 4K. The softness of the console picture is the softness of a 256x144 image magnified to the screen, and a raised resolution removes it. The mod itself therefore made the blur weaker than in the unmodded PC game.

`[Experimental] ConsoleBlur` (0.8.24) makes a copy with the console's 144 rows from the game's one and mixes it by the console's formula; mechanism and checks are in [05, 13.7](05-fixes-graphics.md#137-the-consoles-blur-depth-of-field-and-soft-focus). The bloom's size is left as it is.

**Status.** tried by the project owner on 2026-12-19 ("seems to work": the shaders build and the blur shows); not compared side by side with the console.

### 14.5 Game scripts

`event.pkg` is `PROJECT.DPB` followed by every script of the game, 656 files of the `6BSD` format, version 11. Split at the signatures and matched with the PC's `UPDATA/EVENT` tree, 655 are identical to the last byte, build stamps included (the newest is of 2009-11-10). So the Director's Cut on PC runs the scripts of the original console release, and no scripted behaviour differs between the versions, with one exception:

`EVENT/00/0_0696.DSB`, the "Circuit 2" race, event 25 (its name in the script is "time limit event"). Three parameter bytes differ:

| Offset | Opcode | Console | PC |
|---|---|---|---|
| 0x1AE0 | 82h | 4 | 1 |
| 0x1B0E | 10h | 8 | 1 |
| 0x1B20 | 3Ah | 8 | 1 |

All three commands deal with a button. 3Ah is the button test (a confirmed opcode: a mask into the condition register), 10h stands in front of it with the same number, and 82h shows message 3FF7h with a choice. The console's script waits for mask 8, the PC's for mask 1, which is the mask most button tests of the other scripts use (56 of the 103 uses of 3Ah on PC). So the likely meaning is **which button answers this prompt**, changed for the PC's controls, and not a changed timing, as this section first guessed from the event's name. Which buttons the masks 1 and 8 are was not decoded; nothing was built from it. (`tools/x360pkg.py cmp-scripts` finds the script, `tools/dsb.py diff` shows the three commands.)

### 14.6 Effects and light textures

*(Rewritten on 2026-12-24. The first version of this section said that 152 of the blobs differ from every PC resource and were not decoded. They differ only as containers; what is inside was compared since.)*

**What the file holds.** `effect.pkg` has 152 packed pictures, 9 packed effect models and two stretches stored without packing. The pictures are in the same container as on PC (a name, then an ordinary DDS, here without byte swapping), so they can be compared picture by picture and not blob by blob. The two stretches are effect descriptions, the files that PC keeps as `UPDATA/EFFECT/.../NAME.XWP`: 4 records of 0C20h bytes and 217 records of 11A0h bytes, with no names; in the package they lie at 4380h and 1C5FA0h.

| | console | the same bytes on PC | not the same |
|---|---|---|---|
| Pictures (the DDS inside) | 153 read | 149 | `BLOOD_SP07`, `BLOOD_SP08`, `BAKU02` (same size and format, other content), `RAIN01` (DXT5 on the console, DXT1 on PC) |
| Descriptions of 0C20h | 4 | 4 | |
| Descriptions of 11A0h | 217 | 210 | two that are nearest to `S0DST012` (642 bytes apart) and `F1BAR003` (62 bytes), and the five of the next paragraph |
| Pictures of `light.pkg` | 5 | 4 | `PEACE_MARK` (same size and format, other content) |

So the effects of the two versions are the same data almost everywhere, which fits what the code comparison had said. `BAKU02`, `RAIN01`, `PEACE_MARK` and the two descriptions were not looked at further.

**The description format, as far as it was needed.** An 11A0h record is a header of 20h bytes and 16 slots of 118h. In a slot, the picture's resource number is at +0C8h and the name of its pack file at +108h (16 characters, with no terminator when all are used). The game's loader (around 00678700h) asks for the picture by number first (0067896Fh, through 006B2C70h) and by name when the number is not in the index (through 006B2C30h). For 15 effect names the loader takes the description from a `RED` or `GREEN` folder according to the region's blood colour (FUN_00674D00, the tables at 008C7372h and 008C7374h); the five below are not among them.

**The shadows' spray (issue [#41](https://github.com/LittleBitUA/UltimateFIXDP/issues/41)).** `EFF_LIST.PRM` numbers `W0SPL008` to `W0SPL012` as effects 146 to 150. On PC the five files `UPDATA/EFFECT/XWP/W0SPL008..012` are one and the same file: the same bytes under five names, with picture numbers that are not in the index (so the names decide) and the pictures `BLOOD_SP08`, `BLOOD_SP07`, `BLOOD_SP08`, `BLOOD01`. PC's `BLOOD_SP08.XPC` and `BLOOD_SP07.XPC` hold pictures called `PURPLE02.DDS` and `PURPLE01.DDS`, dark: the first averages (33, 19, 34) of 255.

The console has five different descriptions there, and they are the ones PC keeps, unused for this, in `XWP/GREEN/W0SPL008..012`, with one change: where the green set names the pictures `BLOOD_GANI01`, `BLOOD_GANI05`, `BLOOD_GSP08`, `BLOOD_GSP09` and `DROP_GB03`, the console names the plain ones (`BLOOD_ANI01`, `BLOOD_ANI05`, `BLOOD_SP08`, `BLOOD_SP09`, `DROP_B03`) with their numbers (6082, 6086, 6100, 6101, 16611). Rewritten that way (4, 4, 4, 12 and 13 slots), the five PC files equal the console's records at 291C40h, 292DE0h, 293F80h, 295120h and 2962C0h of the unpacked file: 0 bytes differ.

The console's `BLOOD_SP08` (256x256) and `BLOOD_SP07` (64x64) are bright magenta drops, mean colour (154, 12, 152). They are PC's green pictures `BLOOD_GSP08` and `BLOOD_GSP07` with the channels moved: red and blue take the green, green takes the red. Made that way from the PC files, the pictures differ from the console's by at most 13 of 255 in a texel (the console's are packed as DXT3, PC's as DXT5; 95 % of the texels of the larger one are identical).

So the Director's Cut replaced the console's five bright spray effects by one dark one and gave it dark pictures. Whether on purpose is not known. That effects 146 and 147 are what a hit on a shadow spawns is inferred from the two damage handlers that pass those numbers to the spawn function (0068F3D4h and 00699F85h call 00678FD0h), not seen in the game.

**The option (`[Experimental] ConsoleShadowSpray`, 0.8.37, off by default, needs a restart).** `ConsoleSpray` in `src/modules/game_files.cpp`, with the format's arithmetic in `src/spray.h`. At the start of the game it reads the five green descriptions and the two green pictures from the game's archives through the resource index, rewrites the names and numbers, moves the channels of the two pictures (in the packed blocks: the two colours of every DXT block are recoloured, the alpha is left), writes the seven files into `UltimateFix\cache\spray` and hands them to the mod's replacement of game files ([04, section 7.4](04-fixes-input-world-gameplay.md#74-game-files-by-name)) under the resource paths of the plain ones. Only when all seven are made is anything handed over; a mod that replaces the same files wins. The log line starts with `console spray:`. Nothing of the console's files is in the mod: everything is made from the files of the player's own game.

Checked on the Mac: the arithmetic (`tests/test_spray.cpp`), and the rebuilt files against the console's as said above. Not checked anywhere: the reading of the archives inside the game, the loader taking the files, and the picture on the screen.

**Not found.** The second half of the issue, a dark cloud when a shadow dies, which the reporter sees on the console and not on PC: no description or picture that differs accounts for it. The earlier answer to this issue (`SceneFloor`, the scene kept at zero and above) was tried by the reporter and changed nothing; with the finding above it had no reason to.

**The film strip of the profile screen (issue [#40](https://github.com/LittleBitUA/UltimateFIXDP/issues/40)).** On PC it is `UPDATA/PROFILE/IMG/PRO_FILM.XPC` (resource 17114, `PRO_FILM.DDS`, 1024x128, DXT5). None of the five console files at hand holds that picture, so the two versions could not be compared; the console's `UPDATA/PROFILE/IMG` or a clean console screenshot of that screen is needed.

### 14.7 Colour of the reference pictures

To have a number for "the console is purple", the green deficit (the mean of red and blue minus green, in levels of 255) was measured on grey surfaces in published pictures of the town by day: five Xbox 360 against PlayStation 3 pairs of a 2013 review and frames of a side-by-side video of the Xbox 360 and the Switch versions.

| Source | Green deficit |
|---|---|
| Xbox 360, all pictures of both sources | 17 to 25 |
| PlayStation 3 (Director's Cut), Switch | about 0 |
| the colour offset of set 0 by day, before clipping ([14.2](#142-the-picture-table-screenpea)) | 30 |

The pictures are compressed and the points were picked by hand, so this is a rough figure; it agrees with the table's offset being the cause. One PC screenshot with the mod, taken from an issue, measured 5 to 9; its settings are not known, so it shows nothing either way.

### 14.8 Readings that were wrong on the way

Several conclusions were stated during this work and then refuted by the next file. They are listed because some of them reached replies to players:

- "The Director's Cut changed the colour table." The tables are identical.
- "The PC's night tone is what replaces the console's purple." The console has no night tone, and the purple is the colour offset of the table.
- "The colour offset is fields 8 to 10." It is fields 13 to 15; the first map of the record was wrong.
- "The console's blurred copy is strongly blurred and the PC's is not." Both filters are weak; the copies differ in size.
- "The mod's look gives a third of the console's tint", from one screenshot with unknown settings. Unexplained, and not evidence.

- "Effect choice, particle data and blend modes of the shadows' spray are the same in both versions" (issue #41, from the code alone), and the option built on it, the scene kept at zero and above. The code is the same; the five effect files and two pictures are not ([14.6](#146-effects-and-light-textures)).
- "152 of the effect blobs differ from every PC resource." The containers differ; 149 of 153 pictures inside are the same.

Each was a deduction made before the file or the measurement that decides it had been looked at.

---

## 15. Why DLSS, FSR 3 and RTX Remix are not feasible

Players ask for these by name. The answer follows from what the game is:

- **A 32-bit Direct3D 9 program.** `DP.exe` is a 32-bit process that renders through Direct3D 9. The DLSS and XeSS runtimes are 64-bit only and expect a Direct3D 11 or 12 (or Vulkan) device; a 64-bit library cannot be loaded into a 32-bit process at all. The mod itself is a 32-bit DLL inside that process and cannot change this.
- **No motion vectors.** DLSS, DLAA, XeSS, FSR 2 and FSR 3 are temporal: they need, per pixel, how far the surface moved since the last frame. The game's renderer produces no such buffer. Camera-only motion could be rebuilt from depth, but moving characters, cars and animated surfaces would smear. FSR 3's frame generation needs the same vectors and is likewise built for newer Direct3D versions.
- **Programmable shaders.** RTX Remix replaces the fixed-function pipeline of old Direct3D 8 and 9 games, where the runtime can see positions, materials and lights as data. This game draws everything with its own vertex and pixel shaders into a deferred renderer (a G-buffer, a light buffer, composite passes). Remix cannot extract a scene from that.

API translation layers do not change the picture: they convert the calls, not the missing data.

**Tools that work on the finished picture (2026-12).** Players have since started to put a neural filter over old games through ReShade add-ons, sometimes with a wrapper that turns Direct3D 9 into Direct3D 11 ([#47](https://github.com/LittleBitUA/UltimateFIXDP/issues/47)). That is outside the game's renderer and outside the mod: such a tool takes the frame after the game has finished it. The mod neither helps nor hinders it by design. The one log seen so far shows the mod running normally under such a wrapper (scene, composite target and back buffer all at the chosen resolution, no errors), so a blurry or dark result there is produced after the game hands the frame over. The mod's own screenshot key saves the frame before the wrapper, which separates the two sides.

What is possible inside these limits, and partly exists: supersampling, SMAA and an FXAA-like pass, and FSR 1's sharpening stage (RCAS) are in the mod ([05](05-fixes-graphics.md)); a spatial upscaler such as FSR 1's first stage, or a temporal antialiasing of the mod's own, would be new work; an external tool that scales the finished window works without the mod's help.

**Status.** Research only; nothing to build.

---

## 16. Sources in the code

| Topic | Files |
|---|---|
| The sites of this document with their expected bytes and comments (`kSiteLampLight`, `kSiteTipLife`, `kSiteItemTimers`, `kSiteSunShadowFar`, `kSiteBalanceChapter`, `kSiteEventSoundFade`, `kSiteMoreTicks`, the replay offsets) | `src/sites.h`, under "Experimental (0.8.1)" |
| Operand redirects, install rule, the `experimental:` log line, `ApplyExperimental`, `ReplayDifficultyStub` | `src/modules/experimental.cpp` |
| `BuildItemTimerStub`, `BuildBalanceChapterStub`, `BuildReplayDifficultyStub`, `BuildEventFadeStub`, `BuildCarTicksStub` | `src/stubs.h` |
| Where the replay difficulty stub is put over the clear after loading a slot | `src/modules/gameplay.cpp` |
| Where the thirteen tick sites are patched | `src/modules/phys_freeze.cpp` (`InstallHighFpsPhysics`) |
| `SceneCamera`, `SceneNodeType`, `SceneNodeRecord`, `JobCamera`, `JobCameraRestore`, `MeasureYawOffset`, the near plane (`GameNearBeforeBuild`), `CameraWorker` | `src/modules/freecam.cpp` |
| The camera trace used together with the `scene camera:` lines | `src/modules/camera_trace.cpp` |
| The `[Experimental]` and `[World]` keys with their comments, the `SceneCamerasDefaultOn` migration | `src/config.cpp` |
| The Experimental tab and its rows | `src/ui/menu.cpp`, `src/ui/menu_layout.h` (`kWorldExperimental`) |
| Site and stub checks on the host | `tests/verify_sites.cpp`, `tests/dump_stub.cpp` |
| The car setup sites (`kSiteCarSuspension`), the three floats and the tyre scale of mode 2 | `src/sites.h`, `src/modules/experimental.cpp` |
| `ConsoleBlurPass` (the console-sized copy of the blurred scene) | `src/ui/overlay.cpp` |
| `ConsoleBlurBegin`, `ConsoleBlurEnd`, the `c22` line of the composite copy, point 7 of the file header | `src/ui/xbox_look.cpp` |
| The reader of `SCREEN.PEA` | `tools/screenpea.py` |
| The console package tool, the shader disassemblers, the script and table readers | `tools/x360pkg.py`, `tools/xenosdis.py`, `tools/d3d9dis.py`, `tools/dsb.py`, `tools/prm.py` ([tools/README.md](../../tools/README.md)) |
| The measurements on the captured frame | `tools/capture/composite_check.py`, `blur_fit.py`, `blur_sim.py`, `rdc_lz4.c` |
