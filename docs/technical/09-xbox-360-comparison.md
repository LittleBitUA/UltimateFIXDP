# 09. The Xbox 360 comparison of 2026-11-29

**Summary.** On 2026-11-29 the code of the PC port of *Deadly Premonition: The Director's Cut* (`DP.exe` 1.01b, Steam, 32-bit, image base 0x400000) was compared, function by function, with the code of the Xbox 360 build for a list of open player reports. This document records what the comparison found, what UltimateFIXDP changes as a result (releases 0.8.1 and 0.8.2), and what was found but deliberately left alone. For every finding it gives what the PC code does, what the console code does, the addresses, the exact mechanism of the mod's change, the setting with its default, and the verification status.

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
14. [Why DLSS, FSR 3 and RTX Remix are not feasible](#14-why-dlss-fsr-3-and-rtx-remix-are-not-feasible)
15. [Sources in the code](#15-sources-in-the-code)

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
| Final composite shader (grading, no night tone) | — | `[Graphics] XboxLook`, `XboxNightTint` | 0, 0 | the mod's copy of the shader | formula read from a console frame capture; the result not run in the game |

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

Two other explanations were checked and ruled out: the examine flow (the place on the forest path is an ordinary examine spot of the stage's script) and the scripted camera request of the game manager are the same on both platforms.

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

**PC.** The sun's shadow ends at a distance the shadow code keeps as the z component of its cascade vector: **1000** units. Beyond it the pixels of the shadow receivers are discarded and the ground there counts as shadowed, so a far object changes brightness as it crosses the line. The line moves with the camera. The mod's own draw distance makes it more visible: with `[World] FarClass5=3000` objects are drawn well beyond 1000 units that the unmodified port did not draw there. The light buffer itself reaches much farther (10000 units, at `0x6DC973` and in a shader constant).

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

**Setting.** `[Experimental] ItemTimersByTime=0`; needs a restart (a stub).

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

**Setting.** `[Experimental] EventSoundFade=1`, seconds, 1..10; going from 1 to more needs a restart. The setting lengthens the fade of every event's sounds, not only of that jingle.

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

**Setting.** `[Experimental] MoreTickCounters=0`; needs a restart.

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

The mod's Xbox 360 look was changed accordingly in 0.8.7 ([05, 13](05-fixes-graphics.md)). Limits: one capture, one shader variant; whether the console's other variants have a night tone is not known, and the capture does not show which side the PC's 0.85 exposure factor is on.

### 13.8 Steering at speed (issue #38)

Not a difference from the console but found the same way, by reading the code. The player's car (`FUN_00555B50`) works out the largest wheel angle for the current speed in degrees, between car+4DCh at rest and car+4E8h at the top speed car+4BCh, turns it into radians with `fmul qword [0x76F6D0]` at 0x557333 and clamps the steering input car+4E0h to it. `[Experimental] SteerEase` (0.8.13) points that operand at a number of the mod: pi / 180 scaled by `1 - ease * speed / top speed`, set for each car right before its control runs (`SteerEaseForCar`, called from `CarDriveHook`). Where the keyboard moves the steering input itself was not found; the option does not slow that movement. Not run in the game.

### 13.9 Wheel torques and the frame rate (issue #38)

A player reported that the car spins far more easily with the frame limit at 30 than at 60, and that reversing at 30 is faster and matches console footage. The cause is in `FUN_00555B50` (the player drives): every torque it hands a wheel is `torque * [014AFFE0h]`, the frame delta in steps of 1/60 s. Eleven places: `fld dword [014AFFE0h]`, a multiply, then the wheel's call at vtable +D8h (drive torque: 00555D6B, 00556A58, 00556CAF, 00556EAE, 005570F0) or +DCh (brake torque: 00555D90, 00556989, 00556A7B, 00556CC6, 00556ED1, 00557115). That the two slots are the drive and the brake torque is read from how they are used (the +DCh call alone gets a value when the car is held, +E0h next to them takes the steering angle), not from the PhysX headers. The physics takes two steps in a frame of two delta units and the torque stays set for both, so at 30 frames/s the car has twice the pull and twice the brakes it has at 60; the console runs at 30. Above 60 frames/s the mod's whole-step plan gives the control a delta of exactly one step, the same as at 60.

`[Experimental] CarEngine` and `CarBrakes` (0.8.16; 25 to 300 %, default 100) point those operands at two floats of the mod, `frame delta * percent / 100`, written right before each call of the car's control (`CarTorqueForCall`, from `CarDriveHook`, after the delta of that call is in place). 100 leaves the game's numbers; 200 at 60 frames/s gives the console's torques. The tick counters in the same function still read the game's delta. Not run in the game; nothing here says which setting makes the car pleasant to drive.

**Tyre grip (0.8.18).** The reporter saw little change from the two torques and sent a recording: the car slides sideways and spins on a straight road at moderate speed. An earlier note here said the tyre curve blend at 005567D6..0055694F advances per call; that was wrong: it is a plain blend between two sets of curve values by the hand brake amount (car+4ACh), computed afresh every call. The function hands each wheel two tyre force curves through the wheel's vtable slots +B4h and +B8h: an 18h-byte record by value (the game's vtable 00773EA8h, extremum slip and value, asymptote slip and value, an overall force scale). `[Experimental] CarGrip` (50 to 300 %, default 100) multiplies that last number. The two slots of the physics library's wheel class are hooked the first time the option is not 100 and a car with wheels is driven (`CarGripForCar`, `TyreHook0/1` in `experimental.cpp`); the hook changes a record only when the call comes from inside `FUN_00555B50` and the record carries the game's vtable, so other cars and other callers are untouched. Which slot is the lengthwise curve and which the sideways one was not established; both are scaled. Not run in the game.

## 14. Why DLSS, FSR 3 and RTX Remix are not feasible

Players ask for these by name. The answer follows from what the game is:

- **A 32-bit Direct3D 9 program.** `DP.exe` is a 32-bit process that renders through Direct3D 9. The DLSS and XeSS runtimes are 64-bit only and expect a Direct3D 11 or 12 (or Vulkan) device; a 64-bit library cannot be loaded into a 32-bit process at all. The mod itself is a 32-bit DLL inside that process and cannot change this.
- **No motion vectors.** DLSS, DLAA, XeSS, FSR 2 and FSR 3 are temporal: they need, per pixel, how far the surface moved since the last frame. The game's renderer produces no such buffer. Camera-only motion could be rebuilt from depth, but moving characters, cars and animated surfaces would smear. FSR 3's frame generation needs the same vectors and is likewise built for newer Direct3D versions.
- **Programmable shaders.** RTX Remix replaces the fixed-function pipeline of old Direct3D 8 and 9 games, where the runtime can see positions, materials and lights as data. This game draws everything with its own vertex and pixel shaders into a deferred renderer (a G-buffer, a light buffer, composite passes). Remix cannot extract a scene from that.

API translation layers do not change the picture: they convert the calls, not the missing data.

What is possible inside these limits, and partly exists: supersampling, SMAA and an FXAA-like pass, and FSR 1's sharpening stage (RCAS) are in the mod ([05](05-fixes-graphics.md)); a spatial upscaler such as FSR 1's first stage, or a temporal antialiasing of the mod's own, would be new work; an external tool that scales the finished window works without the mod's help.

**Status.** Research only; nothing to build.

---

## 15. Sources in the code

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
