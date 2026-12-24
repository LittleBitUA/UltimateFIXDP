# Engine analysis: Deadly Premonition: The Director's Cut (PC)

This document describes how the engine of the PC game "Deadly Premonition: The Director's Cut" works, as far as it is known from static reverse engineering of `DP.exe` 1.01b (Steam, 32-bit, image base `0x400000`) and from a comparison with the Xbox 360 original. It covers the main loop and timing, threads, resources and file formats, the renderer, the player, the world, the script and text systems, the map, vehicles and the save file, and it ends with a table of key addresses and a list of open questions. It is the reference behind the UltimateFIXDP mod: it describes the game, not the mod, and mentions a defect of the port only where the defect explains how the engine behaves.

## Contents

1. [Overview](#1-overview)
2. [Main loop, time and frame pacing](#2-main-loop-time-and-frame-pacing)
3. [Threads](#3-threads)
4. [Resources and file formats](#4-resources-and-file-formats)
5. [Rendering](#5-rendering)
6. [The player](#6-the-player)
7. [The world](#7-the-world)
8. [Events and scripts](#8-events-and-scripts)
9. [Map and objectives](#9-map-and-objectives)
10. [Vehicles](#10-vehicles)
11. [Saves](#11-saves)
12. [Key addresses](#12-key-addresses)
13. [Open questions](#13-open-questions)
14. [Sources](#sources)

## Conventions

- Every address, offset and byte count is for the Steam `DP.exe` 1.01b only. The GOG release is the same game built the same day without `steam_api`: its data (`.data` and above) lies at the same addresses, its code and constants at others (document 01 describes how the mod translates them). Addresses are written `0x5E19E0`, functions `FUN_005E19E0` (the function that starts at that address), offsets inside an object `+0x654`, globals `DAT_008A6074` or "the dword at `0x8A6074`".
- "Confirmed" means the fact was read in the code or data of the executable. "Guess" means an interpretation that was not verified. "Not stated" means the notes give no confidence. The game was analysed statically; a fact seen in the running game is said to be so.
- Class names such as `CGame` or `CRdSceneDraw` are the game's own: they survive in the executable as RTTI (run-time type information). Names of functions and fields are the analyst's.
- The frame delta is the time of one frame in units of 1/60 s (1.0 = 16.67 ms); many formulas below use it as `dt`.
- A singleton is an object that exists once; "pointer at" gives the global that holds its address.
- Scripts, scenes and residents are described without story detail: by number, not by name.

## 1. Overview

### What kind of engine this is

DP.exe is one 32-bit executable holding an in-house engine: its own renderer classes (`CRd*`), a resource loader, a script machine and about 510 C++ classes whose names survive as RTTI (run-time type information) (confirmed). Everything in the world is an object with a virtual table, kept in lists by one manager and updated in fixed phases every frame.

### Build

All confirmed unless marked.

| Part | Fact |
|---|---|
| Compiler | Visual Studio 2008 (linker version 9), C runtime linked statically |
| Graphics | Direct3D 9 plus `d3dx9_43.dll` (no shader compiler). Device flags `0x44`: hardware vertex processing and multithreaded, without `FPU_PRESERVE` |
| Physics | PhysX 2.8.1 through `PhysXLoader.dll` (`NxCreatePhysicsSDK(0x02080100, ...)`); the game's PhysX error stream is empty, so PhysX errors are discarded |
| Audio | XACT 3 created through COM (`xactengine3_7.dll`, `XAudio2_7.dll`), with X3DAudio |
| Input | WinMM `joyGetPosEx` only; no XInput or DirectInput, so there is no rumble output |
| Steam | `SteamAPI_Init` at start; on failure a message box and exit |
| Timers | `QueryPerformanceCounter` only; `timeGetTime` and `timeBeginPeriod` are not imported |

### Relation to the console versions

The notes compare the port with the Xbox 360 original. The PC resource table still lists PlayStation 3 system files and motion-controller layouts, so the PC package was most probably made from the PS3 Director's Cut data (guess). The Xbox ran game, physics, map and render threads; on PC all four run on the main thread (confirmed). The Xbox counted frame time in whole vertical blanks, never less than 1, at 30 frames per second; the fractional frame time, its rounding and the NaN trap of section 2 exist only in the port (confirmed).

A function-by-function comparison of 2026-11-29 added further differences, all read from the code of both builds and none observed in a running game except the first. They are described with their addresses in [document 09](09-xbox-360-comparison.md):

- The console's player tick moves the camera to the eye point of a stage's *camera area*; the PC twin `FUN_005026B0` only sets a player flag at `0x5036F4`. The stage data still has the areas (seen in the game at one place). See "Camera" in section 6.
- The lamp light fade `FUN_007217C0` has a second pair of distances (140 and 35 units, outside the town zones) that the console function lacks, and reads a margin of 0.0 where the console reads 80.
- The timers of item effects on the hunger and sleep rates lose 1.0 per rendered frame on both; at 60 frames a second the port's run out in half the console's time.
- In a chapter replay the console reads the balance table by the chapter of the real save and applies the difficulty chosen in the replay menu; the port uses the live chapter (`0x4538D9`) and clears the difficulty (`0x4549C2`).
- Text appears three glyphs per rendered frame in the port, one glyph per six frame-delta units on the console.
- The scene depth buffer is 24-bit fixed point with stencil in the port and a 24-bit floating-point format on the console.
- The same on both: the 2-second life of a tip window (`0x45B4E3`), the 60-unit sound fade when an event is left (`0x46DE82`, `0x46DE92`), and the table by which the toolbox refuses two items (`0x64D7D0`).

### Start-up order

Confirmed. `WinMain` (`FUN_00700650`) reads the command line (no argument: a 1280x720 window; any argument: full screen), initialises Steam, creates the window of class `winapp`, reads the counter frequency and calls `FUN_004017C0`:

1. `CRdCore`, then `FUN_006CC290`: the Direct3D device and, inside the same call, the PhysX SDK, the controller manager and scene 0.
2. Render and resource singletons, including the loader thread.
3. `SetupLoadingThread` draws the logo while the main thread continues.
4. `SetThread`, `RouteThread`, the first object.
5. Preload loops that wait for the loader queue to empty.

`FUN_00401310` shuts down in reverse order.

### Main singletons

Each is created on first use by a getter that returns the pointer. All confirmed.

| Class | Pointer at | Getter | Role |
|---|---|---|---|
| `CGame` | `0xBDA004` | `FUN_0040A320` | game state, at least 0x835100 bytes; the saved record is `+0x8C568..+0xD2228` |
| `CRdSceneDraw` | `0xBD9E68`, copy at `0xBD7670` | `FUN_00406F70` | the 3D scene and the object manager |
| `CRdCore` | `0xBD9E40` | `FUN_004069A0` | render-target stack |
| `CPhysicsCore` | `0xBDA0C8` | `FUN_0040E470` | PhysX SDK, up to 20 scenes, 2500 actor slots |
| `CTimer` | `0xBE1EA0` | `FUN_00449480` | game clock |
| `CEvent` | `0xBD9E58` | `FUN_00405360` | script machine |
| `CNpcMain` | `0x138A760` | `FUN_004B76D0` | NPC registry (128 slots) |
| streaming manager | `0x143C078` | none | world cells and level objects |

### How objects are addressed

Confirmed. Code keeps handles, not pointers. A handle is `(generation << 16) | index`. The handle table (`CRdHandleUtil` at `0x1481358`) has 0xA00 (2560) slots. `FUN_006C5FD0` (867 calls) turns a handle into a pointer and returns 0 when the slot is empty or `obj+0x3C` differs from the handle. The player's handle is at `0x8A9BA4`. When the table is full, the allocator `FUN_006C7650` loops for ever.

The factory `FUN_005E7620(type, spawn)` knows about 170 type ids (1 `CPlayer`, 3 `CNpcEnemy`, 0x53 `CObjectCar`); the id is stored at `obj+0x30`. `FUN_006C5AE0` registers an object in one of 256 list groups and gives it a handle. `FUN_006C5DA0` deletes it; during the update phase the deletion is only flagged and carried out at the end of the frame.

Objects also receive messages: `FUN_00402870(obj, msg, arg)` calls the per-type handler stored at `obj+0x44` (table `0x8BF660`, 8 bytes per type). Known ids: 0 creation, 1 once per frame, 2 destruction, 0xF draw, 0x12 after the scene is rendered.

The manager's `FUN_006C5FF0` runs the update phases; the current phase code is at `manager+0x18E0`. In order of execution (all confirmed):

| Code | Action |
|---|---|
| 0, 1 | collect the objects, select the active ones by flags and camera distance |
| 2 | virtual slot `+0x0C`: main update with the frame delta |
| 3 | slot `+0x30`: destroy objects flagged for deletion |
| 4 | slot `+0x10` (the base class sends message 3; effects advance here) |
| 5 | player camera |
| 6, 0xA | slots `+0x14` and `+0x18` |
| 0xE, 7 | physics: queue and simulate, then fetch results |
| 8 | slot `+0x1C` |
| 0xB | copy actor poses back to objects (budget 3.5 ms) |
| 0xC, 9 | class-1 pass; physics clean-up |
| 0xD | slot `+0x48`: prepare drawing |

### Audio

Sound runs on XACT3 (version 3.7, created through COM) with X3DAudio 1.7 for 3D positioning; XAudio2 is loaded by XACT, not by the game (confirmed). The game imports only two X3DAudio functions, `X3DAudioInitialize` and `X3DAudioCalculate`.

There are three layers (confirmed). `CSdCore` (constructor `FUN_0072BA00`) owns the XACT engine and the banks in `UPDATA\SOUNDEX`: one in-memory wave bank, 12 streaming wave banks and 13 sound banks. `CSdMain` (pointer at `0xBDBCC0`) holds 128 voices of `0x50` bytes. `CSound` (pointer at `0x138A6E0`) is the game-facing layer with 256 slots, the sound effect table and the current music voice at `+0x6664`. `FUN_0046F360` updates all of it once per frame on the main thread.

The `CSdCore` constructor runs twice, once as a static initialiser and once before the title screen; the first engine is abandoned and never shut down (confirmed).

A leftover PS3 layer, `CAudio` and `CAudio_Data`, still runs because XACT takes cue names from it. It has 32 streams and a pool of 64 load requests. The function that hands out a slot does not check for an empty pool, but each stream holds at most one request, so at most 32 of 64 slots are ever used (confirmed).

Car sounds are 3D voices started when the player gets in and stopped only on getting out; between those moments only their volume changes. There is no radio: music in the car is the current background track (confirmed).

The table volume of a sound effect is the second 16-bit value of its 12-byte record in `SND_SE.PRM` (resource 0x3A0B), in hundredths. `FUN_00720050(handle, gain)` sets a multiplier on a playing voice. The darts game (`FUN_00603F80`) plays its calls as effects 0x100..0x105 through `FUN_006039F0`, without a place in the world, all with table volume 80 (read in code and data).

Surround quirk: the mix uses the real channel count of the output device, but every per-frame update sends a 2×2 volume matrix. On 5.1 or 7.1 XACT most likely rejects it (guess), and the game ignores the error (confirmed), so volumes freeze at their starting values and the tyre squeal never falls silent.

## 2. Main loop, time and frame pacing

### The clock

Confirmed. `FUN_00701040(0)` returns seconds as `QueryPerformanceCounter / frequency`, one x87 division. The counter runs from Windows boot. `FUN_00401F50` returns microseconds for input polling. Every consumer uses differences only.

### The x87 precision problem

The C runtime starts with 53-bit precision control and the game never changes it (confirmed). A Direct3D 9 device created without `FPU_PRESERVE` switches the creating thread to 24 bits (guess, external behaviour; one crash dump shows control word `0x007F` on the main thread, confirmed). Worker threads keep 53 bits (guess).

At 24 bits the division is rounded to 24 significant bits, so time is quantised in steps of `2^(floor(log2 T) - 23)` seconds, where T is the uptime of Windows: 244 microseconds after one hour, 7.8 ms after one day (confirmed arithmetic). Once the step exceeds the frame time, consecutive readings are equal: from 18.2 hours of uptime at 144 frames/s, 36.4 hours at 120, 72.8 hours at 60. This is the "slow until the PC is rebooted" defect. The aim-limit code, in turn, needs 24 bits: it compares a float32 with an x87 register for equality (confirmed).

### Frame delta

All confirmed. The delta is a float at `0x14AFFE0` in units of 1/60 s (1.0 = 16.67 ms), written only by the main loop and read at 1107 places. A copy is stored at `0xBD766C` at the start of the tick.

1. `delta = (float)(now - previous) * 60.0`.
2. If `delta >= 8.0` or NaN, `delta = 8.0`. There is no lower limit.
3. Normal mode: if the fractional part is 0.5 or more, the delta is rounded up.
4. Scene mode (bit 31 of the dword at `0x8A6074`, set only while an engine-rendered story scene runs): the delta is rounded down and the remainder is accumulated; each whole unit of remainder adds 1.0.

The delta is exactly zero in three cases: the first frame (always); scene mode whenever the raw delta is below 1 with too little remainder (about 0.4% of frames at 60 frames/s, every second frame at 120); and clock quantisation after long uptime, also in normal play.

### Physics stepping

Confirmed unless marked. Physics has no thread and no clock of its own. Phase 0xE calls `FUN_006EB3C0` -> `FUN_006EAB60` -> `FUN_006EACE0`, which picks 1, 2, 3 or 4 substeps at delta thresholds 1.5, 2.5 and 3.5, calls `NxScene::setTiming(1/60, substeps, fixed)` and queues the scene. `FUN_0040B850` then calls `simulate(min(delta, 1/15))` and phase 7 calls a blocking `fetchResults`. The result is 1 to 4 steps of 1/60 s per frame whatever the frame rate (the meaning of the timing method inside PhysX is a guess).

Native pause: `FUN_006EAB60` skips the step when the time scale at `core+0x67CC8` is 0, or when `FUN_005D0880` returns 1 (not in scene mode and the dword at `0x1393700` is 0, 1, 2 or 0xC; meaning of these values is a guess). With a zero delta `simulate(0.0)` is still called.

### Frame in order

Confirmed; the loop has no `Sleep`, so only `Present` paces it.

```
main loop (FUN_00700650)
  PeekMessageA: a message is dispatched and the iteration ends
  FUN_006CCEF0: device lost -> Sleep(50), no tick
  FUN_00701040(0), delta computed                       0x700A1A
  tick FUN_00401A70                                     0x700C1D
    tick counter (0x8A971C) + 1; input, save utility, key repeat
    camera callback and world update FUN_006C5FF0 (reverse order in scene mode)
    deferred callbacks FUN_006C75F0
    camera matrices; render FUN_00401440 (message 0xF pass, post-processing, message 0x12, UI)
    wait for SetThread            FUN_0040CC60
    destroy flagged objects       FUN_006C7070
    wake SetThread                FUN_0040CC90
    Present                       FUN_006CC8D0
    frame counters; wake RouteThread FUN_0040BE50
  ShowCursor (called every frame)
```

### What goes wrong above 60 frames per second

| System | Mechanism | Status |
|---|---|---|
| Everything scaled by the delta | between 61 and 119 frames/s the rounding makes the delta 1.0, so the game runs at FPS/60 of real time | confirmed |
| Integer timers | 92 places truncate the delta to an integer; above 120 frames/s they add 0 and stand still | confirmed |
| Physics | at least one 1/60 s step per frame: twice as fast at 120 frames/s | confirmed code |
| Tick counters | `0x8A971C`, `0x1480960` and a three-frame ring advance per tick | confirmed |
| Flagged effects (`obj+0x1C0` bit 1: muzzle flashes, effect types 0x1E, 0x2A..0x2E) | step 1.0 per tick instead of the delta | confirmed |
| Lens flare | alpha toggles between 1.0 and 0.8 on every message 0x12 | confirmed |
| Car sound and tyre effects | parameters set per tick without the delta; sound fades counted in frames | confirmed / guess |
| Scene mode | zero deltas | confirmed |
| World building | `SetThread` gets 1 ms per frame (section 3) | confirmed |

### The NaN trap

Confirmed. `FUN_00409E90` normalises an angle to [-pi, pi] and has 323 call sites. If its argument is NaN it enters `jmp $` at `0x409EA6`: the main thread spins for ever while the audio threads keep playing. Infinity passes the check, comes back as NaN and hangs the next call. The Xbox has no such trap.

The only division by the delta is at `0x58CB0D` in `FUN_0058C6F0`, a method of item objects: for three wheeled item types carried by residents, speed = distance / delta. A zero delta gives NaN or infinity, the wheel code multiplies it into an angle, and the trap fires. Six other places divide by `10.0 / delta` and are safe. The allocator `FUN_00404390` hangs the same silent way when memory runs out.

## 3. Threads

All threads are created by one wrapper, `FUN_00712A20` (two manual-reset events, a mutex), entered through `FUN_00712D30`. The game sets no priorities or affinities (confirmed).

| Thread | Body | Owns | Status |
|---|---|---|---|
| Main / window | `FUN_00700650` | messages, logic, physics, rendering, `Present`, saving, video playback | confirmed |
| `LoadThread` | `FUN_006B4DE0` | reads and unpacks resources, creates textures and buffers; sleeps 16 ms when idle | confirmed |
| `SetThread` | `FUN_0040D2A0` | builds open-world objects from a queue of 4096 requests, 1 ms of wall time per frame | confirmed |
| `RouteThread` | `FUN_0040C630` | NPC route search; woken at the end of each tick | confirmed |
| `DrawLoadingThread` | `FUN_0040A860` | draws the loading screen and presents, then `Sleep(16)` | confirmed |
| `SetupLoadingThread` | `FUN_0040A1C0` | start-up only: draws the logo and presents | confirmed |
| Callback threads (three) | `FUN_00702750`, `FUN_00705660`, `FUN_00709840` | XACT bank loading, sound stream updates, input polling | confirmed |
| Save callback thread, `CPhysicsThread` | | never started: dead code | confirmed |

PhysX may create internal threads of its own (guess).

### Known races and stalls

- `SetThread` runs beside the next frame. It is woken just before `Present`, and the main thread waits for it only after the next frame's update and rendering, so an object can be under construction while the world updates, with no common lock (confirmed order; which data collide was not traced).
- Route queue flush. `FUN_0040BE10` only sets a flag; nobody waits for the search in progress. The thread can write into a resident that has been freed (guess about the consequence), and a new request can be erased uncounted, leaving a resident waiting for a route for ever (confirmed logic).
- One mailbox for synchronous resource requests (`FUN_006B3C00`), not checked for being busy: two threads asking at once lose one request (guess that it happens).
- A synchronous request for a resource not yet in memory costs at least one 16 ms sleep (confirmed).
- If a compressed model fails to unpack, `FUN_006B0000` retries for ever while the loading screen keeps animating (confirmed).
- Only the main loop pumps messages. During start-up, level preparation (`FUN_005DA8E0`) and every waiting loop the window does not respond (confirmed).
- `LoadThread` and the loading-screen thread share the multithreaded device with the main thread; whether a waiting `Present` blocks the loader's Direct3D calls is unproven (guess).
- Saving runs on the main thread and blocks rendering (confirmed).

## 4. Resources and file formats

Facts in this section were read in the code and, for file contents, checked against the real archives (all 14,328 indexed files were read without error). Everything is confirmed unless marked as a guess.

### Layers

A resource is any game file addressed by a numeric id. Every load passes through one chain:

1. Public API: `FUN_0040B4C0(id, flags, async)`, `FUN_0040B330(id, flags)` (synchronous, by id), `FUN_0040B310(name, flags)` (synchronous, by full path).
2. Dispatcher `FUN_006B1310`: a directory id is expanded into its children; an asynchronous request goes to a queue; a synchronous one goes to a one-entry "mailbox".
3. The loader thread ("LoadThread", body `FUN_006B4DE0`) calls `FUN_006B4F20` -> `FUN_006B2780` -> `FUN_006B33F0`.
4. `FUN_006B33F0` is the single funnel. It applies the language redirection (`FUN_006B0240`), looks the id up in the add-on table, reads the bytes from an archive (`FUN_006B0000`) or from a loose file (`FUN_006AF370`), then calls the type callback `FUN_00408310` and publishes the slot.

The manager object is `CRdData` (singleton accessor `FUN_004051F0`, 0x38C bytes, vtable 0x76E684): `+4` slot count, `+8` loaded count, `+0xC` slot array, `+0x10` type callback, `+0x14` "something to free" flag, `+0x18` embedded index object, `+0x384` language, `+0x388` a Win32 mutex taken with an infinite wait around every slot operation. `FUN_006B2570` initialises it with 0x4BD8 (19,416) slots.

### Archives and the index

The data lives in `UPDATA/_FLINK/DPSERIAL.001`, `.002`, `.003`, opened once with CRT `fopen("rb")` and kept open for the life of the process (`FUN_006AFD60`). The archives hold no directory. The index is a static table inside DP.exe at 0x8D8D78: 18,340 entries of 0x20 bytes; the entry number is the resource id (highest id 0x47A3).

| Offset | Type | Meaning | Status |
|---|---|---|---|
| +0x00 | u32 | Offset of the record in the archive; 0 for a directory or empty file, 0xFFFFFFFF if absent | confirmed |
| +0x04 | u32 | Packed payload size; 0 = stored raw (non-zero only for 3,026 XMD files) | confirmed |
| +0x08 | u32 | Record size in the archive; 0xFFFFFFFF = absent (37 entries) | confirmed |
| +0x0C | u32 | Archive number 0..2 (7,535 / 3,019 / 3,774 files) | confirmed |
| +0x10 | u32 | Directory: offset, in int16 units, into the child lists at 0x8CFE50 (each list ends with -1); file: 0 | confirmed |
| +0x14 | i32 | Language group 0..145, -1 = none, above 0x7FFFFFE = overridden by an add-on | confirmed |
| +0x18 | u32 | Own id | confirmed |
| +0x1C | u32 | Pointer to the full path (upper case, `/` separators, at most 47 characters) | confirmed |

A record in an archive is: 0x100 bytes of a build-machine file name (ignored by the game), a u32 size equal to index `+0x08`, the data, then zero padding to 16 bytes (16 bytes when already aligned). Data therefore starts at offset `+0x104`.

Two hash tables of 2,048 buckets serve name lookups (hash function `FUN_006B0350`, names upper-cased first): 0x98FE88 by full path (path to id) and 0x9B9748 by base name (finding an already loaded resource). The language table at 0x9BB748 has 146 rows of seven int16 ids, one per language (JP, EN, FR, GE, IT, SP, US). When the redirected id differs from the requested one, the game reads that file from disk by its indexed name (`UPDATA_EU/_US/...`), not from the archive, although the archive also contains it.

The `UPDATA/_FLINK/*.FLB` packs (pointer table at 0x887124, loader `FUN_006B3760`) are dead code: `FUN_006B2810` has no callers and the files are not in the index.

### Id ranges

Ids follow the directory tree, not the type; a model occupies consecutive ids (directory, XMD, optional XNV, XPC, optional XPM). All rows are confirmed from the index.

| Ids | Content |
|---|---|
| 0x000E..0x0A2C | `BG`: locations (`LEVELnnn.XMD/XPC`), map tiles from 0x937 |
| 0x0A30..0x0DB2 | `CHARA`: player costumes, NPCs, enemies, animals |
| 0x0DB6..0x1581 | Items and weapons |
| 0x1788..0x19F1 | `EFFECT` |
| 0x19F2..0x1D2F | `EVENT` (DSB scripts) |
| 0x1D30..0x22E7 | `FACIAL` |
| 0x22F7..0x2400 | `MENU`, `MESSAGE` (`BTNWIDE` 0x23F9, `FONTWIDE` 0x23FA, `MES_ALL` 0x2400) |
| 0x2411..0x2DE0 | `MOTION` (animations) |
| 0x2E0F..0x3992 | `OBJECT` (buildings 0x3394..0x34CB, cars 0x34CD..0x3572, doors) |
| 0x3993..0x3A2E | `PRM` tables, `PROFILE` |
| 0x3A35..0x3FF9 | `SCENE` (cutscenes) |
| 0x44D1..0x4737 | Language copies `UPDATA_EU/_xx` |
| 0x473C..0x47A3 | `SYSDATA` leftovers and PC additions, including the add-on placeholder ids |

Audio banks and movies have no ids; they are opened by path outside the index.

### The resource slot

`FUN_006B33F0` builds a slot on its stack and copies it to `slots[id]` after the callback succeeds.

| Offset | Meaning | Status |
|---|---|---|
| +0x00 | Base name in upper case, up to 23 characters plus NUL (copied without a length check); the callback derives the type from it | confirmed |
| +0x18 | Pointer to the data (`operator new`) | confirmed |
| +0x1C | Object built from the data (`CRdMesh` for XMD, `CRdPicture` for XPC) | confirmed |
| +0x20 | Data size | confirmed |
| +0x28 | Auxiliary parser output | confirmed |
| +0x2C | u16 reference count | confirmed |
| +0x2E | Group tag byte (`FUN_006B29E0` releases all slots with a tag) | confirmed |
| +0x2F | State: 0 none, 1 requested, 2 loaded | confirmed |

`FUN_006B2830` decrements the count and sets the flag at `CRdData+0x14`; the collector `FUN_006B2A40`, run from the main tick, then calls `FUN_006B3AA0`, which invokes the callback in destroy mode, frees the data and zeroes the slot. A loaded slot is returned with a new reference and is not read again. The callback `FUN_00408310(mode, slot, id)` creates a `CRdMesh` for XMD, a `CRdPicture` for XPC, registers DSB scripts, and byte-swaps the big-endian tables; other extensions get no processing.

### Loader thread and queue

The thread is created in `FUN_006B3BA0` (stack 0x40000). Its loop pops one queued `{s16 id, s8 flags}` element, services the mailbox, then calls `FUN_006B3CB0`, which sleeps `pause/1000` ms (the pause is 500 or 100 microseconds, so always `Sleep(0)`) and, if the queue is empty, `Sleep(16)`. A synchronous caller writes the mailbox (`+0x3E` id, `+0x40` flags, `+0x3C` flag) and waits in the same `FUN_006B3CB0` until the flag clears, so one synchronous load can cost a timer tick. The mailbox is single and is not checked for being occupied. Direct3D objects are created on this thread; the device is created multithreaded.

Failure behaviour matters here. A record that fails to inflate is re-read forever (`FUN_006B0000` jumps back to 0x6B0053; the loose reader does the same). A missing or empty file creates no slot, and callers that poll `FUN_006B2BE0(id)` wait forever. Allocation failure in `operator new` throws an unhandled `bad_alloc`. The game uses one CRT heap, has no resource pools, and needs contiguous blocks of about 8 to 10 MB while loading (largest indexed file 9.95 MB).

### Add-on overrides

`CAddon` (singleton `FUN_0042A4A0`) holds 128 entries of 0x88 bytes: `{int root; int id; char path[0x80]}`. Registration (`FUN_00429D90`) stores the entry and sets index `+0x14` to 0x7FFFFFF; the funnel then loads the registered loose path instead of the archive record. `ADDON/*.DLC` files register cars (ids 0x479B/0x479C), houses (0x4797/0x4798) and costumes this way. Separately, for 11 character texture ids the funnel unconditionally substitutes ids 0x477C..0x4786 (`UPDATA/CHARA/FIXED/*.XPC`).

### File formats

Only XMD files are packed at file level; all other resources are stored raw.

- **XZP1** (wrapper, physically present in the archive): `'XZP1'`, u32 next = align16(16 + packed), u32 packed size, u32 unpacked size, zlib stream. `FUN_006AF5B0` inflates with zlib 1.2.1 in 0x10000-byte input blocks, giving 0x20000 bytes of output room without knowing the buffer size.
- **XPC2** (texture pack, parser `FUN_006B5190`): header `'XPC2'`, `+4` file size, `+8` u16 texture count, `+0xA` u16 B, `+0xC` u8 A (A*B descriptor slots), `+0x20` table offset (0x40), `+0x24` data start. A descriptor is 0x20 bytes: `+0` name[16] (not always NUL-terminated), `+0x10` stream offset, `+0x14` packed size (0 = empty slot), `+0x1C` flag byte, `+0x1D` u24 unpacked size. Each stream is zlib and inflates to a complete DDS file (DXT1/DXT3/DXT5). The buffer is sized from the u24 field with no check against the DDS. `XPC1` files are rejected.
- **XMD3** (model, parser `FUN_0070BD20`): `'XMD3'`, `+4` total size; `+0x2A` u16 count of 0x90-byte matrices at `+0x50`; field meanings are a guess and the full layout was not analysed.
- **XNV** (node tree, 64,280 bytes each): name, counts, then nodes of 0x34 bytes with a 20-character name, parent and index; a snapshot of in-memory structures (meaning is a guess).
- **XAM2, XCA1** (animations and animation lists): magic, u32 size; not analysed further.
- **MES** (`MES_ALL.MES`): `'.MES'`, u32 version 1, u32 id count (20,003), u32 offsets[count] (0 = no text, not monotonic). A record is four 16-bit words (window style, line count, flags, a width-like value) followed by counted runs of 16-bit codes. A code is a font atlas cell; ASCII is stored as `ASCII - 0x20`. Control words: 0xFFFE end of line, 0xFFF2 new page, 0xFFFF end.
- **DSB**: event scripts, magic `'6BSD'`, version 11 required; see section 8. Reader and writer: `tools/dsb.py`.
- **PRM** (parameter tables, little-endian): u32 column count, a schema string of digits 1/2/4 (column widths in bytes), padding to 4, u32 row count, then the rows. In 326 of the 410 files (language copies counted) the first count is 0 and a second u32 holds the real one; what the zero means is not known. Reader: `tools/prm.py`.
- **XOP** (object placement of an area): u32 count, records of 0x3C bytes (category, number, position, rotation, scale, offset of the attributes), three blocks each led by its size, then strings. A record's attributes describe themselves with the same digit string as PRM. The boxes that start script events are records with the attribute set `1111222211221111114444` and class 0 (251 boxes, each naming an existing script and event). The rest is only partly understood. Reader: `tools/xop.py`.
- **Big-endian tables**: `HOUSE_LIST.NOD` (81 records of 0x50 bytes keyed by a building model id), `ITM_LIST.SRL` (791 records of three i32: XMD, XPC, XNV id), `NPC_LIST.SRL`, `LOADPOS.ROA`, `PLACE.ROA`, `PARKING.ROA`, `SCREEN.PEA`. They are stored big-endian and swapped by the callback after reading.
- Others identified by magic only: XPM (cooked PhysX mesh), XWP, XLY (UI layouts), DPB.

### Texture creation

`FUN_006B58D0` calls `D3DXCreateTextureFromFileInMemoryEx` with width, height and mip count taken from the DDS header (`FUN_00732C20`), usage 0, format 0, pool 1 (managed), filters 1. The game never asks D3DX to generate mip levels: a texture has the levels its DDS contains. The HRESULT is discarded; a failed texture leaves a null pointer that the binding code checks. While a pack loads, the pack file, the inflated DDS and the D3D copy exist at once; afterwards only the texture remains.

### Other file I/O

Files outside the index (`config*.cnf`, `save.dds`, `ADDON/*`, audio banks, movies) go through the path helper `FUN_006AF0C0` and CRT `fopen`. The helper copies paths into 268-byte caller buffers without a length limit. The three `.cnf` files are read once, as lines of `key = integer` that must end with a newline; `config.cnf` needs at least 15 values (13 key bindings, one ignored, language) and is never written by the game.

## 5. Rendering

The renderer is Direct3D 9 with Shader Model 3.0 shaders. It is a "light pre-pass" design: a depth pass, a full-screen light buffer, then a forward colour pass that reads that buffer. Unless marked otherwise, the facts below are confirmed in code.

### Classes and singletons

Class names come from RTTI data in the executable. All are confirmed.

| Class | Pointer | Size | Getter | Role |
|---|---|---|---|---|
| CRdCore | `0xBD9E40` | 0x13C | `FUN_004069A0` | render-target stack (push `FUN_006CCA80`, pop `FUN_006CCB20`) |
| CRdMovie | `0xBD9E48` | 0xC | `FUN_004069D0` | video layer |
| CRdPrim | `0xBD9E5C` | 0x24C | `FUN_00406E70` | 2D and quad renderer |
| CRdModel | `0xBD9E60` | 0x368 | `FUN_00406EF0` | model constant and state cache |
| CRdInstance | `0xBD9E64` | 0xBC | `FUN_00407090` | instancing (particles) |
| CRdSceneDraw | `0xBD9E68`, copy in `DAT_00BD7670` | 0x6778 | `FUN_00406F70` | the whole 3D scene |
| CRdPost | `0xBD9E6C` | 0x250 | `FUN_00406FF0` | bloom, depth of field, exposure, composite |

A render target is a 0x20-byte CRdTexture object: `+4` magic 0xA00D, `+8` usage index, `+0xC`/`+0xE` width and height (u16), `+0x10` cached surface, `+0x14` texture, `+0x18` cube, `+0x1C` volume.

### Device and window

`FUN_006CC290` creates the device once (pointer at `0x1480984`, IDirect3D9 at `0x1480988`). It requires vertex and pixel shader 3.0, uses hardware vertex processing with the multithreaded flag (0x44), two back buffers, swap effect COPY, no automatic depth buffer and the default presentation interval (vsync on). The HRESULT of CreateDevice is not checked. Without a command line the game is windowed with a back buffer the size of the client area; any argument makes it fullscreen 1280x720, and `-full1280` selects 1280x1024, where the frame goes to an intermediate 1280x720 target (`DAT_0148BBC8`) that `FUN_006CC8D0` draws into the back buffer as a letterboxed quad.

The game never calls CreateRenderTarget, CreateDepthStencilSurface or StretchRect. Every target and depth buffer is a texture made by the wrapper `FUN_006B5AD0` (default pool, one level), which records width, height, usage and format in a registry at `0x148BBD8` (cube, volume and vertex-buffer registries follow).

The main loop calls `FUN_006CCEF0` before each tick. It tests the cooperative level; on a lost device it sleeps 50 ms and skips the whole tick. On "not reset" it releases the registered resources (`FUN_006CC030`), calls Reset with the parameter block at `0x148BB70` and recreates the resources from the registry (`FUN_006CBD00`). A failed Reset is retried every 50 ms without limit. The result of Present (`0x6CC9F5`, the only Present call) is ignored. During loading a second thread draws and presents on the same device while the main thread pumps no messages.

### Frame order

`FUN_00401A70` (tick) calls `FUN_006CC6D0` (BeginScene, state-cache reset), `FUN_00401440` (render frame) and `FUN_006CC8D0` (EndScene, Present). The render frame copies the camera, runs the scene pass `FUN_006D32E0` unless the byte at scene `+0x6711` is non-zero, then the post pass `FUN_006E9460`, the fade quad and video, binds the depth at `+0x6208` (`0x40172E`), dispatches render event 0x12 (HUD and menus, `FUN_006C7420`) and draws an overlay model (`FUN_006D54F0`).

Steps of `FUN_006D32E0`, in order:

| Step | Function | What it does |
|---|---|---|
| Cull, LOD, bucket | `FUN_006DD3C0`, `FUN_006D57B0` | visible objects, model parts into 8 draw lists (scene `+0x63B0..+0x63CC`) |
| Rebase | `FUN_006D6210` | subtracts the camera position from model matrices and lights (camera-relative rendering) |
| G-buffer | `FUN_006D69E0` | target `+0x60C8` (packed linear depth) plus `+0x5F44` (normals), depth `+0x61E8`, cleared to white |
| Light buffer | `FUN_006DC930` | full-screen quads into `+0x5F64`, 16 lights per quad |
| Shadows | `FUN_006D9480`, `FUN_006D9CD0`, `FUN_006DA560` | sun cascades, object shadows, spot shadows |
| Shadow-mask blur | `FUN_006EA5B0` | blurs the alpha of `+0x60C8` through `+0x5F44`, sigma 5.0 |
| Reflections | `FUN_006D8B50` | planar reflection, called twice |
| Colour | `FUN_006D7C40`, `FUN_006D6E70` | HDR target `+0x60A8`: background objects, then layers 0-1 and 2-4 |
| Translucent | same draw functions | alpha-fade objects (depth pre-pass and 5 layers); a pass that copies the HDR image to a half-size target and draws 5 layers reading it (purpose is a guess: refraction); an 8-bit layer in `+0x60E8` composited back (content is a guess) |
| Particles | `FUN_006E82B0`, `FUN_006D88C0`, `FUN_006E8300` | instanced batches |

In the colour pass sampler 7 is `+0x60C8` (depth and shadow mask), sampler 8 the light buffer, samplers 5 and 6 the reflection.

Post-processing (`FUN_006E9460`) runs downsample (`FUN_006E9790`), an 8-step luminance chain ending in a 1x1 ping-pong pair for automatic exposure (`FUN_006E9D10`), a second downsample (`FUN_006E9830`), a 5-tap gaussian bloom with sigma 7.0 (`FUN_006E98F0`), a 3-tap gaussian for depth of field with sigma 0.5 from the float at `0xBCE25C` (`FUN_006E9AD0`), and the composite and tone-map quad (`FUN_006E9F60`) drawn into the back buffer. The order is confirmed; the roles of the individual passes are guesses.

### Render targets

The scene sizes come from two float globals, the logical width and height (`0x1480974`, `0x1480970`, both 1280x720), read once at start-up by `FUN_006D1610` (scene) and `FUN_006E8930` (post). This is the fixed internal resolution: W and H below are always 1280 and 720. All rows are confirmed.

| Target | Size | Format | Role |
|---|---|---|---|
| scene `+0x60A8` | W x H | A16B16G16R16F | HDR scene colour |
| `+0x60C8` | W x H | A8R8G8B8 | depth in rgb, shadow mask in alpha |
| `+0x5F44` | W x H | A8R8G8B8 | normals; blur scratch |
| `+0x5F64` | W x H | A8R8G8B8 | light buffer |
| `+0x60E8` | W x H | A8R8G8B8 | 8-bit translucent layer |
| `+0x61E8` | W x H | D24S8 | scene depth |
| `+0x6208` | 1280x720 literal | D24S8 | depth for the HUD phase |
| `+0x6228`, `+0x6248`, `+0x6268` | W/2 x H/2 | A8R8G8B8 x2, D24S8 | reflection; HDR copy |
| `+0x6288`, `+0x62A8`, `+0x62C8` | W/4 x H/4 | A8R8G8B8 x2, D24S8 | quarter-size reflection |
| `+0x6108`, `+0x6128` | 128x128 | A16B16G16R16F | water ripple |
| `+0x6148` | 128x128 | A8R8G8B8 | wet-surface texture |
| `+0x62E8`, `+0x6308` | 512x512 | A8R8G8B8, D16 | object shadow |
| `+0x6328` | 1024x1024 | A8R8G8B8 | sun shadow colour |
| `+0x6348`, `+0x6368`, `+0x6388` | 1024x1024 | D16 | three sun cascades |
| post `+0x114`, `+0x134` | 896x504, 448x252 literals | A8R8G8B8 | post buffers |
| post `+0x154`, `+0x174` | 1x1 | A16B16G16R16F | exposure |
| post `+0x1C4..+0x1CC` | 0.35W x 0.35H | A16B16G16R16F | bloom and depth-of-field source |
| post `+0x1D0`, `+0x1D4` | half of that | A8R8G8B8 | bloom |
| post `+0x1D8..+0x1F4` | power-of-two chain | A16B16G16R16F | luminance |

Binding a target (`FUN_006B5DE0`) sets the viewport and the logical rectangle to the size stored in the target object, and pixel-size shader constants are computed from that stored size on each use. `FUN_006D2290` can rebuild 12 scene targets for a new size, but its only caller is a dead branch in the PC build.

### Scene-draw structure

Offsets in CRdSceneDraw, confirmed unless marked.

| Offset | Meaning | Status |
|---|---|---|
| `+0x5DDC..+0x5E9C` | six embedded DDS textures | confirmed |
| `+0x5F84` | flag of the colour pass's multiple-target mode | confirmed |
| `+0x63AC` | first-frame flag | confirmed |
| `+0x63B0..+0x63CC` | 8 draw lists (u16 indices, end 0xFFFF) | confirmed |
| `+0x63DC`, `+0x63EC` | alpha multipliers | guess |
| `+0x63F8` | sun light record | confirmed |
| `+0x6418`, `+0x6428` | sun direction; sun colour (active when a channel is at least 0.001) | confirmed |
| `+0x643C`, `+0x6440` | overlay object; current reflection source | confirmed |
| `+0x65E0` | wetness | confirmed |
| `+0x65FC`, `+0x663C`, `+0x667C` | view, view-projection, camera translation | confirmed |
| `+0x6708` | zone flag: selects cascade distances, bias method and a far plane of 1000 or 3000; meaning inside/outside | confirmed; meaning is a guess |
| `+0x670C` | wet gate | confirmed |
| `+0x6710` | far-group class 0..3 | confirmed |
| `+0x6711` | non-zero: scene is not rendered | confirmed |

### Shaders

Shaders are precompiled bytecode in the writable `.data` section; nothing is compiled at run time. A blob is `{type (0 vertex, 1 pixel), count, offsets[count], bytecode}` and `FUN_006E20A0` creates one shader per offset. There are 1082 pixel and 320 vertex shaders: G-buffer and light blobs loaded by `FUN_006D1610`, 2D by `FUN_006E2640`, models by `FUN_006E5A70` (1289 shaders), particles by `FUN_006E7FA0`, post by `FUN_006E8930`. A variant is chosen by an index built from feature bits and `FUN_006E22A0` binds it through a cache. Constants are set with `FUN_006E2360`.

Register names are known from tables in the executable. Common vertex registers: c23..c94 `g_mWorld[72]` (the skinning palette), c239 `g_mLightProj`, c243 `g_vScrlParam`, c244 `g_vEyeVsh`, c245 `g_mViewProj`, c252 `g_vFogParam`, c254 `g_vOffset2D`. Common pixel registers: c62 `g_vEyePsh`, c63 `g_vFogColor`. The forward colour shader takes three lights (c0..c8); the light-buffer shader takes sixteen (c0..c47); the composite uses c9 `g_fBloomForce`, c10 `g_fExposure`, c15 `g_vDofprm`, c16 `g_fFocus`, c17 `g_vAlias`.

### Lights and shadows

Lights are collected without a count limit; the sun is added first. `FUN_006DC930` draws one full-screen quad per 16 lights, additively after the first, choosing one of 32 pixel-shader variants by the number of point lights and the presence of the sun. Forward lighting picks three lights per model part (`FUN_006D8790`).

The sun has three 1024x1024 cascades. `FUN_007334C0` holds the split distances: 1-50, 50-200, 200-1000 when scene `+0x6708` is 0, otherwise 1-100, 100-300, 300-1000. Depth bias comes from the table at `0xA00148`. Objects cast into the sun cascades when `obj+0x1BB` has bit 1. Object shadows (512x512, bits 8, 0x10, 0x20) fade with distance and are drawn only while the fade value is below 1.0. Spot shadows exist only for lights that own a target at `light+0x18C` (bit 4 marks casters).

The shadow samplers (s4 to s6) use the BORDER address mode, and no border colour is set. The lists of model parts are arrays on the stack: 1536 entries for casters and for receivers, 2048 for the depth and normal pass; when one is full, later objects get an empty list (read in code; whether it happens in play is not known).

**How far the sun reaches.** The frustum `FUN_006D32E0` builds with a far plane of 1000 (`0x6D3440`; 3000 at `0x6D344E` by the zone flag) is also the test (`0x6D59C2`, skip at `0x6D5CAF`) for the depth and normal pass, the sun casters and the receivers. The opaque shaders take all sun light from that pass, so an object beyond the plane gets ambient light only. A receiver pixel beyond the shadow's reach counts as lit: its mask is set to 1 first (by reading).

### Far planes, culling, LOD

The D3D projection has a far plane of 200000 and a near plane taken from the camera. Separately, the camera (`FUN_006B62E0`) builds six CPU frusta, one per visibility class; `FUN_006BB4F0` picks the class from bits at `obj+0x138`. All confirmed.

| Class | Bit | Far |
|---|---|---|
| 0 | `0x40000` | 200000 |
| 1 | `0x80000` | 80000 |
| 2 | `0x100000` | 20000 |
| 3 | `0x200000` | 5000 |
| 4 | `0x400000` | 1000 |
| 5 | none | 500 |

Inside the scene pass two more plane sets use near 1.0 and far 5000, and far 1000 or 3000 by the zone flag. Occluders are hand-placed oriented boxes, 68 in total and only for area 0 (`FUN_006D1440`); a model whose box lies wholly inside an occluder volume is dropped (`FUN_006DBE40`).

LOD: `obj+0x20 = distance / (model[+0x54] * 25.0)`; the integer part, capped at 1, 2 or 3 by part flags, selects the level. The exact meaning of `model[+0x54]` is a guess. The console uses other thresholds: `S*r*7.5 + 100` and `S*r*15 + 100`, or fixed distances of 80, 130 and 180 for models with flag 0x2000 (by reading). The 25.0 is the double at `0x772A50`, which 35 places share, so patch the operand (`0x6DD42F`) and not the number.

Culling of a model part is chosen in `FUN_006E7F00`: part flag 0x20000000 draws both sides (`0x478540`), mirrored passes cull the other way round (`0x5B4A30`), and everything else goes through the call at `0x6E7F2B` to `0x5B49E0` (clockwise). The console has the same rule (confirmed in the code).

### Object flags and special materials

At `obj+0x30` (use confirmed, names guessed): `0x1000` not drawn, `0x2000` parts excluded from shadows, `0x80000` not in the G-buffer, `0x10000000` overlay model, `0x44000` reflection source (`0x40000` water), `0x400000` excluded from reflections, `0x800000` reflection only, `0x80000000` always visible. A model part's class is `flags & 0xF`.

`FUN_006E10F0` gives a draw a "special material" slot from the table at `0xA000A0`; the slots carry a normal map, a mask and specular data. `FUN_006D85F0` fills the material block for each draw and always clears the wet gate, so the branch that binds the wet texture `+0x6148` is never taken.

### Reflections, sky, water, terrain, skinning, particles

The planar reflection uses a mirrored camera and a user clip plane (`FUN_006D93D0`). The byte at `0x148BC48` selects half or quarter size per frame. Sky and clouds are ordinary models; no dedicated sky pass was found (guess). Terrain has no renderer of its own either. Water uses the scroll register c243, ripple constants in the pixel shader and the reflection in samplers 5 and 6. The game keeps 16 water records; the river's draws arrive with the defaults of an object without a record, so its reflection and lit waves do not show. Skinning is done on the GPU with the palette c23..c94.

Particles are instanced. The smoke in the opening scene is a skinned model of sheets drawn from `0x6D7B53` with the lit particle shader (bytecode `0xABD8D0` forward, `0xAD75D0` deferred).

`FUN_006D88C0` takes the blend mode of an emitter from its field +0xFC (`0x6D8AC6`..`0x6D8B27`): 0 alpha, 1 additive, 2 subtractive (REVSUBTRACT, one and one, set by `FUN_00547BE0`). The particles go into the float scene, which can fall below zero. The PC's particle shaders also multiply by a fog factor, which the console's do not. One slip of the port: at `0x678E92` it has `and byte [ebp+39h], 2` where the console clears the bit (`& 0xFD`), so the thinning of particle emission with distance never switches as meant (read in code, effect not looked at).

### 2D renderer and quality flags

The 2D layer works in logical 1280x720 pixels. `FUN_0044AD00` stores the logical rectangle and writes c254 = {x+w/2, y+h/2, w/2, h/2}; the 2D vertex shader converts pixels to clip space with it, so 2D fills whatever viewport is set. `FUN_006E3360` draws a quad (`FUN_006E2840` begin, `FUN_006E28B0` flush). Render and sampler states pass through a change cache (`FUN_00403250`) that is reset each frame. 3D samplers are anisotropic with a maximum of 8.

Per-frame flags: the byte at `0x9D9F04` enables G-buffer normals and the light buffer (cleared in some cutscene states and two sub-areas); `0x148BC48` is the reflection size; the dword at `0x148BC44` holds frame bits (`0x100` = a mirror nearer than 2.0).

### Differences from the Xbox 360

- Three sun cascades instead of five (confirmed).
- The tone-map blob has 32 variants; variants 14 and 30, and 15 and 31, are identical. Variant 31 adds a 4-tap filter using c17. The port never selects it but still sets c17 every frame. No variant reads the contrast, pitch, chroma and colour offset the game sets in c11..c14 (confirmed).
- The composite multiplies exposure by 0.85, and by a further 0.75 in one cutscene state; the console does neither (confirmed).
- The Xbox renders an animated 128x128 water texture per water object; the port cut it. The Xbox pixel-shader formula is unknown.
- The Xbox multiplies the smoke sheet's alpha by a mask read at a second UV in one draw; the port draws sheet and mask as separate draws, and a grey sheet used by the Xbox is absent from the PC data.
- The wet-surface branch and the target rebuild `FUN_006D2290` are dead code in the port (confirmed).
- The sun shadow ends 1000 units from the camera (the z of the cascade vector; seven loads of that constant, among them `0x6D9A4A`, `0x6D3440` and `0x733616`); receivers beyond it count as lit, and objects beyond the same plane get no sun light at all (see "Lights and shadows"; read in code, not looked at in the game).
- The lamp fade and the depth format differences are listed in section 1 and in document 09.

## 6. The player

### Class, handle and update

The player is one object of class `CPlayer` (size 0xD50, vtable `0x7767FC`), derived from `CCharacter` (size 0x618, vtable `0x770224`) : `CRdObjectModelGame` : `CRdObjectModel` : `CRdObject`. It does not derive from `CNpc`. The two vtables have 34 slots and differ only in the destructor (confirmed). The player's behaviour is therefore not in virtual methods but in the event callback of object type 1: the type table at `0x8BF660` (8 bytes per type) gives `0x5348D0`, a jump to `FUN_0052EBC0` (confirmed).

The object factory `FUN_005E7620(type, spawn)` (thiscall on `0x143C078`) creates the player with type 1. Event 0 of the callback stores the player's handle in `DAT_008A9BA4`; a handle is resolved to a pointer by `FUN_006C5FD0(handle)` with `ecx = [0xBD7670]` (0xA00 slots, generation check). About 8390 instructions read this global, and the callback ignores its own object argument except in events 0 and 0x12, so the engine supports exactly one player (confirmed). A level change frees the object and a full reload sets the handle to -1, so a pointer must be resolved again on every update (confirmed).

Event 1 is the per-frame update. It runs only in gameplay (`DAT_013936F8 & 0x268 == 0`, `DAT_01393700 == 3`) and when bit 0x20000 of `CGame+0x8C5CC` is clear; the `CPlayer` constructor `FUN_0052DF70` sets that bit, so any newly constructed `CPlayer` freezes the player until it is cleared (confirmed). The order is: `FUN_00503C60` (input to state transitions), the state handler `call [0x8A9758 + 4*state]`, `FUN_004FEF40` (apply the requested motion), `FUN_00504510` (stamina and breath), the player's physics `FUN_004E3280` (ground, fall, collisions, two PhysX shapes; called at `0x52F55D`), then the camera (confirmed).

### Player object offsets

| Offset | Meaning | Status |
|---|---|---|
| +0x1C | flags: bit 0x8 busy, bit 0x2000000 a costume change is pending | guess (bit 8), confirmed (costume) |
| +0x2C / +0x2E | category (0xB) / actor id for scripts (0x7F64) | confirmed |
| +0x44 | event callback | confirmed |
| +0x58..+0x64 | position x, y, z, w | confirmed |
| +0x6C / +0x7C | target heading / current heading (radians) | confirmed |
| +0xDC | object flags: 0x20 hidden, bit 4 attached to a parent | confirmed |
| +0x178 | main animator: motion at +0x18C, time in frames at +0x194 | confirmed |
| +0x1E4 | pointer to node records, 0xA0 bytes each | confirmed |
| +0x1F8 / +0x1FC | animation speed multiplier (0 stops, 1.0 runs) / animation status (bit 0x10: motion ended) | confirmed |
| +0x21C | handle of the attach parent (the car, when at the wheel) | confirmed |
| +0x280 | animator of layer 0; bit 0 of the word at +0x288: layer on | confirmed |
| +0x2F0 | movement scale | guess (name) |
| +0x3B0, +0x7E8 | previous-frame position, frame delta | confirmed |
| +0x5FE | index of the node `PM_WAIST` | confirmed |
| +0x628 / +0x630 | current motion handle / motion mode | confirmed / guess |
| +0x638 | flags: 0x2 X action asked, 0x10 lock-on (guess), 0x200 action running, 0x1000 cutscene mode, 0x20000000 hit reaction pending | confirmed use |
| +0x644 / +0x648 | blend length / next blend length | confirmed |
| +0x650 | fatigue class 0, 1, 2 (shifts the row in the movement table) | confirmed |
| +0x654 / +0x658 | state / previous state | confirmed |
| +0x694 | pointer to the movement table, 0x14 per row: +8 turn speed, +0xC blend | confirmed |
| +0x80C | embedded `CMustachesAdmin` | confirmed |
| +0x864 | handle of the carried object (states 0x10, 0x11) | confirmed |
| +0x878 | pointer to the lock-on target of camera mode 1 | confirmed |
| +0x94C, +0x950 | slots of the player's two character controllers: a box and a capsule (see "The player's collision shapes") | confirmed |
| +0x954, +0x958 | vertical offsets of the two: the capsule's centre is +0x958 (7.4 or 8.1) above the feet, the box's centre +0x954 (2.0) above that | confirmed |
| +0xA11 | state to return to after a quick turn | confirmed |
| +0xA14 | queued hit record, 0x50 bytes, one slot | confirmed |
| +0xAB0, +0xD30 | 8 action candidates of 0x50 bytes; their count | confirmed |

### CGame fields the player uses

`CGame` is the game-state singleton (`FUN_0040A320`, pointer at `0xBDA004`). All rows are confirmed unless marked.

| Offset | Meaning |
|---|---|
| +0x82EB0E / +0x82EB0F | camera inversion bits, walking / aiming |
| +0x82EB14..+0x82EB30 | bindings of the eight logical actions |
| +0x835000 | pointer to the item array, 0xDC per item; weapon class (0..11) at +0x6D |
| +0x8C57C | packet of the current action, 0x48 bytes |
| +0x8C5C8 / +0x8C5CC | 64-bit action flags (`FUN_004FD820` set, `FUN_004FD840` clear, `FUN_004FD860` test) |
| +0x8C5D0 | mask of actions the scenario forbids |
| +0x8C5E4 / +0x8C5E5 | current suit digit / variant 1..10 |
| +0x8C5EC | flags; bit 1 selects camera mode 0 or 1 |
| +0x8C60B | difficulty |
| +0x8CA12 / +0x8CA13 | playable-character kind loaded / wanted |
| +0x98E48 + 4*slot | equipped item (slot 0 is in the hands) |
| +0x98E50 + 4*item | rounds in the clip |
| +0xCEB54, +0xCEB5C, +0xCEB24 | scripted camera request: flag, kind, position |
| +0xCEB88 [kind] and neighbours | health and stamina values (names are a guess) |
| +0xCED48 | suit row |

`FUN_004FEE60(mask)` answers whether an action is allowed. While the player has control (`FUN_0042D010() != 0`) it returns the bits of `mask` not present in +0x8C5D0; during an event it returns `mask & [+0x8C5D0]` (confirmed).

### State machine

A state is an integer at `player+0x654`. `FUN_00528F40(player, new)` changes it: it returns the carried weapon if needed, refuses weapon states the scenario forbids, stops vibration and effects (except for 9, 0xA, 0xE, 0x2B), stores the old state, selects the camera mode from the table at `0x8A9980[new]` through `FUN_00534C60`, and sets the animation speed to 1.0 (confirmed). The handler table at `0x8A9758` has 137 entries (0x00..0x88). Entries 0x2D and 0x69..0x79 are null (confirmed). `FUN_005091D0` maps action events 0x2D..0x7C to states 0x2E..0x75 with a capability check, and it can return some of the null states; whether control reaches them is unknown.

Handler addresses and camera modes are confirmed from the tables; the meanings carry the confidence shown.

| State | Handler | Camera | Meaning | Confidence |
|---|---|---|---|---|
| 0x00 | 0x522D50 | 0 or 1 | idle, walk, run | high |
| 0x01 | 0x525120 | 2 | look-aim without a weapon; a ray from the camera | low |
| 0x02 | 0x5254D0 | 10 | first-person look | low |
| 0x03 | 0x528470 | 3 | aim hold, breath | low |
| 0x04..0x08 | 0x524470, 0x5245C0, 0x524710, 0x528E40, 0x524850 | 0 (3 for 0x07) | one-shot motions that return to 0; 0x06 raises the aim | low |
| 0x09 / 0x0A | 0x524910 | 2 | sidestep left / right, exits to 0x0E | high |
| 0x0B | 0x524BF0 | 0 | quick turn: heading +0x7C goes to +0x6C, then state +0xA11 | high |
| 0x0C | 0x524DA0 | 2 | aim without a weapon, turn on the spot | medium |
| 0x0D | 0x526620 | 13 | movement during an event | low |
| 0x0E | 0x4E0180 | 0 | after a sidestep; weapon lowered | low |
| 0x0F | 0x4E0680 | 0 | weapon change | low |
| 0x10 / 0x11 | 0x50CCE0 / 0x50D140 | 0 | carrying an object | medium |
| 0x12 | 0x52A740 | 0 | short action | low |
| 0x13 | 0x4F92A0 | 0 | empty handler | high |
| 0x14..0x2B | 0x50D5B0 .. 0x51CE50 | 2 / 0 | weapon held, by class (see "Weapons, items, suits, kinds, damage" below); even id aims, odd id is its pair | medium |
| 0x2C | 0x51F630 | 0 | weapon pose with a separate motion group | low |
| 0x2E..0x31 | 0x4EC120 | 0 | pick-up, four heights | low |
| 0x32..0x37, 0x39..0x3F, 0x41, 0x42, 0x47..0x56, 0x58, 0x59, 0x64, 0x67 | several | 0 (12 for 0x4C, 15 for 0x4D) | object actions that need an event packet | low |
| 0x38 | 0x4DE5D0 | 0 | taking the car seat | medium |
| 0x40 | 0x4F3FF0 | 6 | looking through a window | medium |
| 0x43, 0x44, 0x5A..0x63, 0x66, 0x68 | 0x4F5620 | 0 | shared scripted action: plays the packet's motion | medium |
| 0x45 / 0x46 | 0x4F5B80 / 0x4F5CC0 | 0 / 11 | result of a look / viewing a found object | low |
| 0x57 | 0x4F8700 | 13 | action that exits to 0x0D | low |
| 0x65 | 0x4F8F60 | 16 | action with camera 16 (telescope: guess) | low |
| 0x7A | 0x5296E0 | 0 | viewing | low |
| 0x7B / 0x7C | 0x529A20 / 0x52A2F0 | 0 | death / ending scene | low |
| 0x7D | 0x4EA6C0 | 4 | stick-waggle quick-time event, scripted pose | medium |
| 0x7E | 0x4E46A0 | 0 | hit reaction, a random motion of four | medium |
| 0x7F..0x86 | 0x4E4A00 .. 0x4EBCB0 | 0, 7, 8 | knocked down, lying, crawling, rising | low |
| 0x87 | 0x4DD160 | 9 | at the wheel | high |
| 0x88 | 0x4DCFE0 | 9 | leaving the car (door) | medium |

### The player's collision shapes

The player does not walk on a rigid body. York is moved by his state code and animation, and afterwards two PhysX character controllers decide how much of that movement the world allows (confirmed). A character controller is a shape that is swept through the static world and slides along what it meets; it lives in `NxCharacter.dll` 2.8.1.21, which ships in the game folder. That library carries run-time type information but no function names, so its method slots were named by reading each method.

| Slot | `NxController` method (thiscall) |
|---|---|
| +0x04 | `move(disp, activeGroups, minDist, &collisionFlags, sharpness, groupsMask)`, six arguments |
| +0x08 | `setPosition(const NxExtendedVec3&)`, three doubles |
| +0x0C, +0x10 | `getPosition`, `getFilteredPosition` (both return the copy that `updateControllers` refreshes) |
| +0x14 | `getDebugPosition` |
| +0x18 | `getActor`, the kinematic body that follows the controller |
| +0x1C | `setStepOffset(float)` |
| +0x20 | `setCollision(bool)` |
| +0x24, +0x28 | `setInteraction`, `getInteraction` |
| +0x2C | `reportSceneChanged`, drops the cached surroundings |
| +0x30, +0x34 | `getUserData`, `getType` (0 box, 1 capsule) |
| +0x38, +0x3C, +0x40, +0x48 | capsule only: `getRadius`, `setRadius`, `getHeight`, `setHeight` |
| +0x44, +0x4C | capsule only: `getClimbingMode`, `setClimbingMode` |

The manager (`NxControllerManager`): +0x08 `createController(scene, desc)`, +0x0C `releaseController`, +0x10 `purgeControllers`, +0x14 `updateControllers`. The descriptor the library reads: +0x0C type, +0x10 position (three doubles), +0x28 up axis, +0x2C slope limit (a cosine), +0x30 skin width, +0x34 step offset, +0x38 hit callback, +0x3C interaction flag, +0x40 user data, then +0x48 radius and +0x4C height for a capsule or +0x48 three half extents for a box (confirmed in the library's constructors). The body that follows a capsule controller has 0.8 of its radius and height.

The game keeps the manager in the physics world object (`FUN_0040E470` returns it): the scene at +0x50, the manager's wrapper at +0x67CD4, and a table of 128 controller pointers from +0x67CD8; game code names a controller by its slot number in that table (confirmed).

| Function | What it does |
|---|---|
| `FUN_006F98C0(desc)` | creates a controller from the game's own record {+0 type, +4 position, +0x14 slope limit, +0x18 step offset, +0x1C skin width, +0x20.. radius and height, or three half extents} and returns its slot or -1; right after creation it switches the body's collision off (`setCollision(false)`) and gives the body to `FUN_00561D20` with 0x2000 |
| `FUN_006F9CE0(slot, vec)` | `setPosition` |
| `FUN_006F9D70(slot, on)` | `setCollision` |
| `FUN_006F9DC0(slot, disp, out, minDist)` | `move` with active groups 1, sharpness 1.0 (no smoothing of steps) and a groups mask of 0x70F in its third word, then `reportSceneChanged`, then the manager's `updateControllers`, then the new position into `out`; returns the collision flags (1 sides, 2 above, 4 below) |
| `FUN_006FA1F0(slot, out)` | `getPosition` |
| `FUN_006F97B0(slot)` | releases the controller |

The player gets two controllers in his set-up code at `0x5083DE..0x50859B` (confirmed):

| | Slot kept at | Shape | Step offset | Skin width | Centre |
|---|---|---|---|---|---|
| Capsule | +0x950 | radius 4, height 4 | 2.2 | 1.5 | feet + 7.4 (+0x958) |
| Box | +0x94C | half extents 3.2 x 2.0 x 3.2 | 2.0 | 0.004 | capsule's centre + 2.0 (+0x954), so feet + 9.4 |

With about 10 units to a metre the capsule is 0.8 m wide and reaches from 0.14 m to 1.34 m above the ground (its lower end is about its skin width above the feet), and the box is a 0.64 m square between 0.74 m and 1.14 m: nothing covers York's head. The box is created at feet + 2.0 and `FUN_004E3110` also leaves it there; the per-frame function and `FUN_004E31F0` put it at feet + 9.4. Both take the slope limit from the float at `0x88EF98` (0.695271, the cosine of 46 degrees), which only these two places read. One branch of the set-up (`FUN_004508D0` not zero) uses 8.1 and a skin of 2.2 for the capsule, and one case (`FUN_004508D0` zero and the dword at `FUN_0040A320() + 0x834FE0` equal to 0x12) uses 8.1, radius 5, height 5 and a skin of 0.5.

Every frame `FUN_004E3280` (called from the player event) takes the movement of this frame as the difference between York's position (+0x58) and his position of the frame before (+0x3B0), and resolves it in two sweeps (confirmed):

1. The capsule is put 10000 units up, out of the way, and the box is moved by the displacement with a smallest distance of 0.001. Only the x and z of the result are kept.
2. The displacement is taken again from the corrected x and z, the box is put out of the way and the capsule back, and the capsule is moved by it. Its result becomes York's position, and the height +0x958 is subtracted to get the feet.
3. The collision flags of both sweeps are used: value 1 (sides) from the capsule's sets flag 0x2000 through `FUN_004FD820`, value 4 (below) from either clears value 2 of +0xDC. The shapes the capsule touched arrive through the hit callback (the world object +0x40) in a per-thread list, which the function then walks.

While bit 0 of +0x638 is set, 1.6 units are subtracted from the vertical displacement of both sweeps, which would keep York on the ground on the way down a slope or a stair (the purpose is a guess). That number is a constant per call and is not multiplied by the frame delta (confirmed), so it amounts to 48 units a second at 30 frames a second and 320 at 200. Whether this is visible anywhere was not looked at. `FUN_004E3110` (after a teleport) lifts the capsule 9.9 units and sweeps it 12 down with a smallest distance of 0; `FUN_004E31F0(dy)` only puts both shapes where York is.

A third caller of the move, `FUN_00481C60`, sweeps another object's controller (slot at +0x6D4 of that object) with a smallest distance of 0 and uses the result as a hit test (confirmed call, purpose a guess). The second creator of controllers is at `0x4D56DA` (not read).

### Animation

An actor keeps its animators inside itself (confirmed). The main animator plays the body motion; `vtbl+0x54` (`FUN_004174C0`) starts a motion, `FUN_006B2BE0(resources, id, 1)` gives a resident motion by resource id (0 if not loaded), and `FUN_006C0480` plays a motion given by pointer. Aiming, firing and reloading play on layer 0 over the upper body: `vtbl+0x58(layer, motion, 0, 0, 1)`, then `vtbl+0x5C(layer, "N_BODY1", blend)`; a negative blend removes the layer. Aim pitch is a quaternion written into the `PM_WAIST` node record. The face is 50 weights per frame, passed to virtual slot +0x68 (`FUN_00410210`) before the blink and eye movement are added. The idle state replaces a held motion every frame (confirmed); the photo mode therefore wraps the two play slots of the player's own table, `0x77684C` (by number) and `0x776850` (by pointer), while it holds one.

**How a motion plays** (read in code). Walking and running are one looping motion with optional layers over it; there is no blend tree. The walk handler `FUN_00522D50` leaves the wanted motion in +0x628, and `FUN_004FEF40` starts it with `Play(obj, motion, startFrame, blendFrames, keepIfSame, mode)`, `ret 14h`. With `keepIfSame` set, the same motion again does nothing. A motion with another number of tracks (the word at motion+8) is refused unless bit 0x40 of obj+0x24 is set; with that bit `FUN_006C0480` builds the map of tracks to nodes again, by node name (`FUN_006BEF30`).

The mode decides what happens during the fade. Mode 0 holds the motion at its start frame until the fade is over. Any other mode (the player uses 0x800) runs the motion from the start frame during the fade.

| Field | Meaning |
|---|---|
| obj+0x18C / +0x194 | motion / frame (float) |
| obj+0x19C / +0x1A4 | start frame / length of the fade; in state 1 the field of the frame counts the fade |
| obj+0x1A8 | state: 0 plays, 1 fades on a held start frame, 2 plays while fading |
| obj+0x1AC / +0x1B0 | play mode / advance on |
| obj+0x1F8 / +0x1FC | rate / flags of the last tick (0x20: stopped at the end) |
| motion+0xA / motion+0xC | length in frames / bit 0x8000: the motion loops |

`FUN_006BF550(obj, dt)` moves the frame on by `dt * rate`, for type 0x13 as for the player. The player's rate is written again every update from the movement table at +0x694. With bit 1 of obj+0xDC the root track moves the object and is zeroed in the pose. Far objects work out the full pose only every 2nd to 11th tick.

The player's motion numbers (kind 0, in the order of the three stances; the first ones of standing, walking and running were also seen in logs):

| | Motions |
|---|---|
| standing | 0x2413, small movements 0x2417..0x241C |
| walking | 0x241E, 0x241F, 0x2420 |
| running | 0x2421, 0x241F, 0x2423 |
| sidestep left / right | from 0x2429 / from 0x2426 |
| aiming, standing / walking | 0x251B, 0x251C / 0x251F, 0x2521 |
| at the wheel, steering | 0x2590; 0x2591, 0x2592 |
| getting into a car / out | 0x258B, 0x258D / 0x258C, 0x258E (the car's door: 0x29D3, 0x29D4) |
| kind 1: walk, run | 0x25BD, 0x25BE |
| kind 3: walk, run | 0x2862, 0x2864 |

0x2A65 is the residents' sitting loop.

### The second character object ("doll", type 0x13)

Type 0x13 is a bare `CCharacter` with no callback and no AI; the game uses it for extra character figures in story scenes (confirmed). It is made by `FUN_005E7620(0x13, 0)`, given a model by `FUN_006BE6E0(obj, model, textures, nodes, 0)` and deleted by `FUN_006C5DA0(manager, obj)`. Resident models are listed at `*(CNpcMain + 0xD84)`, 0xC0 bytes per id, and loaded by `FUN_0040B330(CGame, id, 0xB, 1)`. Type 0x13 objects are deleted at the end of a scene and at a full reload, but not at a level change (`FUN_005E0F50`). The object is only 0x618 bytes, so code that reads player fields such as +0x654 must never be given a doll (confirmed).

There is no pool and no limit of its own on such objects: the model is shared, the skeleton belongs to the object, and the only bound is the handle table. What the common character code does for type 0x13 (read in code; what the mod uses of it is in [06](06-multiplayer-and-quest-editor.md)):

| Part | How it works |
|---|---|
| Sounds | the common update leaves out events, voices and footsteps for type 0x13 (`0x4761B8`). Bit 0x10000000 of +0x5D0 brings the motion's sounds, voices and effects back (the game's own clone in the smoking scene sets it), but not the footsteps; `FUN_004608C0(obj, sound, 9)` plays one by hand |
| Mouth | `FUN_00411560` runs for 0x13 too: the opening is the float at `*(obj+0x27C) + 8`; while no voice plays it falls from the value at +0x5B4 |
| Expressions | +0x504 / +0x508 and +0x510 / +0x514, with bit 0x20 of +0x5D0 |
| Things in the hands | five slots of 8 bytes from +0x460, at the nodes `PN_HANDL`, `PN_HANDR`, `PN_CIGAR`, `N_HEAD`, `M_ROOT`; `FUN_00414E50(obj, -1, slot, item, -1, flags)` attaches, `FUN_00412040(obj, slot, 0, -1, 0)` takes off |
| Shadow | the byte +0x2E3; the player rewrites his own every update, a plain character keeps the constructor's |
| Collision | no character controller. With bit 0x100000 of +0xDC `FUN_006BCF10` builds bodies tied to its bones at +0x264 (hair, clothes); `FUN_00718F00` frees them |
| Shots | the ray stops on it unless bit 0x10 of +0xDC is set |

**Animals.** The models of animals are resources 0xD79..0xDB2 (`UPDATA/CHARA/07_AN`); only the three dogs (`CAN011`, `CAN071`, `CAN081`) have a node file. Their motions are in `UPDATA/MOTION/07_ANI`, in sets with their own number of tracks: AB 33, AD 47 (the dogs, 0x2A3E..0x2A75), AF 16, AH 33, AS 40. A person's motion has 71 tracks, so the residents' standing motion 0x25AA bends an animal into a person's pose. The game's dog stands in 0x2A3E (`0x4C4642`, through `FUN_00478880(obj, id, blend, keep)`, virtual slot +0x50, which plays by number); the enemy dog (type 6, constructor `0x48A140`, model `CEA011`) uses 0x2A47 and others of that set. The two counts in a node file (40 and 48 for a dog) are not the motion's number of tracks (confirmed in the files).

### Camera

`CCamera` is a singleton at `[0xBE1EA4]` (0x1AC bytes): eye +0x0C, focus +0x1C, pitch +0x6C, yaw +0x70, flags +0x11C, field of view +0x124, mode +0x154, previous mode +0x158 (confirmed). `FUN_005354D0` calls the mode handler from the table at `0x8A9BC8`; `FUN_00537270` copies the result to the render camera at `0xBD9648` (eye +4, target +0x14, up +0x24, field of view +0x54), and `FUN_006B62E0`, called at `0x401BD1`, builds the matrices. `FUN_00537270` returns early in a cutscene (bit 31 of `DAT_008A6074`).

| Mode | Handler | Use | Status |
|---|---|---|---|
| 0, 1 | 0x538980, 0x53AFE0 | walking; mode 1 adds the scripted fixed camera and lock-on | confirmed |
| 2 | 0x53B8B0 | aiming, right stick, pitch -35..+55 degrees | confirmed |
| 3, 6, 7, 13, 14 | 0x53A110, 0x539A30, 0x537930, 0x538C50, 0x5394B0 | stick cameras of single states | medium; 14 guess |
| 4 | null | state 0x7D, camera set by script | confirmed |
| 9 | 0x537F10 | car; called from the car code `FUN_005577D0`, not from `FUN_005354D0` | confirmed |
| 10, 11 | 0x53C530 | look modes, fixed steps without frame time | confirmed |
| 5, 8, 12, 15, 16 | stubs or short handlers | | confirmed |

The aiming handler compares a 32-bit float from memory with an unrounded x87 value for exact equality at three places; when the compare fails the camera stops following at the edge of its range (confirmed).

**Walking steers by the camera's yaw, not by the picture.** The walk state reads `CCamera`+0x70 at `0x523D6A` and `0x524270` (confirmed in the code). Anything that moves only the render camera leaves "stick up" pointing where the game's own camera looks.

**Stage camera areas.** The player object keeps the areas it stands in: a count at +0x3DC and their ids from +0x3F4. `FUN_005026B0` walks them; for the kind of area that is a fixed camera on the console (record byte 0 equal to 1, byte 1 not 5) its case at `0x5036F4`..`0x50374E` sets a player flag and nothing else, and `FUN_00534C60` (`0x534DEE`) tests the flag and discards the result. The camera part of the console's code is absent (confirmed in the code). The areas are nodes of the stage's map object (a static array from `0x1437A20`, 0x232C bytes per map, index at player+0x18): a node is 0x3C bytes in the table at map+0x18, with its position at +4, its child list index at +0x30 and its record in a pool at map+0x20; an area's eye point, focus point and field of view are child nodes. The full layout, as the mod reads it, is in [09, section 4](09-xbox-360-comparison.md#the-stage-node-data-as-the-mod-reads-it). That the PC data still holds an eye point was seen in the running game for one area; rails and the other areas were not looked at.

**The storeroom job's top view** is set by the job's own script (`EVENT/SUBEVENT/0_0086.DSB`, event 32, camera opcodes 2Ah eye, 2Bh target, 2Ch angle) and shown by the port only during one choice; the puzzle's manager object is pointed to by `0x01472254` while the job's room is set up (confirmed in the code). The manager is `CSoukobanMng_Mlk` (vtable `0x78110C`, update `FUN_006372F0`, pushing at `0x6356A0`), made by script command 8Fh with 0x192; the callback `0x637460` zeroes the pointer. In the script, events 24 to 26 start a level, 35 sets the player flag 0x20000000 (command 8Fh with 0x25F), 11 is the "stop or reset" question and 34 ends the job (by reading).

### Input

The port reads pads only through WinMM. `FUN_00709C40` builds a record of 0x6C bytes per slot: with `USEJOY` (`DAT_014810F0`) set it calls `joyGetPosEx` for ids 0..6, otherwise it reads `GetAsyncKeyState` and turns mouse movement into the right stick. Only slot 0 is ever used: the pad index byte `DAT_00BD77B4` is read 652 times and never written (confirmed). The expected layout is X/Y left stick, U/R right stick, Z both triggers, POV the D-pad; a device whose U or R rests at 0 turns the camera constantly.

Settings come from three text files read by `FUN_006B1D80`: `config.cnf` (13 key codes and mouse sensitivity), `configJ.cnf` (8 bindings and `USEJOY`) and `configJex.cnf` (16 bindings). `FUN_006B1780` evaluates one binding code: 0..31 a button, 0x29..0x2C the hat, 0x2D..0x38 an axis half, alive only outside 30..70 % of travel. Sticks then get a dead zone of ±16 and a slew of 0.5 per poll (`FUN_00709400`, `FUN_0070A370`). `FUN_00708B00` polls once per tick into a one-deep mailbox, and `FUN_00708350` commits it before the poll, so input is one frame late (confirmed).

Consumers call `FUN_00708910(pad, kind, mask)` (held, press, press with repeat, previous) and `FUN_00708A30(pad, stick, axis)`. Gameplay uses `FUN_00454770` / `FUN_004547B0`, which map logical bits through `FUN_004546F0`.

| Bit | Meaning | Status |
|---|---|---|
| 0..13 | buttons of the record | confirmed |
| 0x4000 / 0x8000 | left stick up / down | confirmed |
| 0x10000 / 0x20000 | left stick left / right | confirmed |
| bits 18..21 | right stick directions | confirmed |
| 0x400000 / 0x800000 | left / right trigger: aim / fire | confirmed |
| 0x1000, 0x800, 0x2000, 0x400 | logical A, B, X, Y (rebindable) | confirmed remap, guess names |
| 0x80, 0x40 | logical RB, LB (rebindable) | same |
| 0x100 | L3, camera reset | confirmed |

What the port lacks (confirmed): there is no XInput or DirectInput import; vibration values are computed and stored in `CInput_Actuator` (`[0x148CA34]`, +0x28 and +0x2C) but nothing reads them; triggers are reduced to 0 or 0xFF and driving reads two button bits; and no code enters the sidestep states 9 and 0xA, though their handler and consumers remain. The quick turn from idle waits for a flag the PC idle code never sets.

### Weapons, items, suits, kinds, damage

`FUN_0044D520` maps the weapon class of the held item to a state: 1→0x14, 2→0x16, 3→0x18, 4→0x1A, 5→0x1E, 6→0x20, 7→0x24, 8→0x28, 9→0x2A, 10→0x2B, 11→0x26 (confirmed). The weapon itself is an object of type 0x14 made by `FUN_004DEDA0(owner, item, hand, 1)`; it holds a bare pointer to its owner. A shot lowers the clip counter; flash and sound are `FUN_0044D710` at the node `PN_MUZZLE`. `FUN_005019B0(CGame, id, count, 1, 0, 0)` gives an item and answers -2 when refused; limits come from `ITEM.PRM`. `FUN_004FD8A0` sets an equipment slot.

Suit resources are in three tables of 41 rows (`0x8C3380`, `0x8C3428`, `0x8C34D0`). The row is the byte-sized suit row, +10 if kind is 4, +20 if the byte at `CGame+0x8C5E4` is not 1, and 40 when kind is 4 and that byte is 3 (confirmed). `FUN_0044E730` changes the suit. There are five playable-character kinds, 0..4, each with its own model and motions; `FUN_0044F360(CGame, kind)` switches, and the kind is saved (confirmed).

Damage is event 0x1C sent to any object. `FUN_0041A2E0` and its wrapper `FUN_0041A510` cast a ray, fill a hit record of 0x50 bytes (damage as a 16-bit value at +0x44, source at +0x20) and deliver it through `FUN_00402870`. The player's handler queues the record at +0xA14, later sends itself event 0x81 and subtracts the damage from health. Enemies take it in `FUN_00491DF0` (health at `npc+0x66E`). The player's own attack is `FUN_0052B210` (confirmed).

## 7. The world

Everything below is confirmed in the code or data of DP.exe 1.01b unless marked "(guess)". The main sources are `05_world_objects_ai_systems.md`, `10_npc_time_weather.md` and `05_world_visibility.md`.

### World fields of CGame

`CGame` is the central singleton (pointer at `0xBDA004`, getter `FUN_0040A320`, at least 0x835100 bytes). The saved block is `+0x8C568..+0xD2228`.

| Offset | Type | Meaning | Status |
|---|---|---|---|
| `+0x834FE0` | int | zone (area) id; 0 is the open town; a timetable place names the same number | confirmed |
| `+0x834FE4` | int | interior mark (1 = interior); the clock stands while it is not 0 | confirmed |
| `+0x834FE8` | int | third member of the zone triple, a sub-zone | guess |
| `+0x834FFC` | int | game mode: 7 field, 6 options, 1/5/0xF title | confirmed |
| `+0x8C5EC` | u32 | game flags; bit 1 = "open field of the town", bit 0x80 = night (0:00 to 6:00) | confirmed (names guess) |
| `+0x8C5F8..+0x8C604` | int x4 | saved day, hour, minute, second | confirmed |
| `+0x8C608` / `+0x8C609` / `+0x8C60A` | u8 / i8 / u8 | episode, chapter, timetable variant of the day | confirmed |
| `+0x8C610` | i16[0x200] | list of "seen" ids, wiped by every `SetTimeOfDay` | confirmed |
| `+0x99078 + id*0x78` | 0x78 | saved record of resident `id` (costume, travel state, timetable slot and entry) | confirmed |
| `+0xCDD68..+0xCDD70` | bytes | saved weather (rain, profile, type, preset row) | confirmed |
| `+0xCFF34` / `+0xCFF38` / `+0xCFF3C` | int, int, i8 | weather override: day, part of day, value (-1 none) | confirmed |

### Zones and level changes

A level is one zone. The field task `FUN_005D26B0` (the root task of game mode 7) changes level through its substate at `0x1393700`: it waits for the loaders to go idle, requests the level's resources, calls `FUN_005F0C70` (which zeroes the first 0x28000 bytes of the streaming manager, its table of object pointers, and queues every object of the level), runs ordinary frames until the loader is empty, then `FUN_005DA8E0` starts the loading-screen thread and loops over the 25-step preparation `FUN_005D4DE0` (objects, physics, light).

A level change frees the player object, so its pointer must be resolved again from the handle at `0x8A9BA4`. It also clears the residents and flushes the route queue (`FUN_004B6A10`, call at `0x4B6A6D`) without waiting for the route thread, destroys the weed pool (`FUN_00455BF0`, called from `0x5D4500`) and swaps the navigation table globals. At every zone load `FUN_004B1C30` creates an object for each resident id 1..49, whether or not the resident is present. Objects of type 0x13 survive a door and die at a scene end or a full reload.

**Asking for a level change** (read in code). The level task object is at `0x13936F0`: `+8` flags, `+0Ch` the entry, `+10h` the substate (3 = ordinary play), `+14h` area, `+18h` variant, `+20h` mode. `FUN_005DF190(this, area, variant, entry, mode, force)` (thiscall, `ret 14h`) is what a door calls from the player's update (`0x502C0F`, after `FUN_0042D010` said "free play") and what a script opcode calls (`0x437A55`). With the current area and variant and force 0 it raises flag `20h`: York is only moved to the entry. Otherwise it raises flag 8, a full change of level. A level is area and variant alone (table at `0x8BF3D0`, index `area * 2 + variant`; the files are `UPDATA/XOP/<area>_<variant>.XOP`); the third number of the zone triple is a room of the same coordinates.

The entries are XOP records of category 0, sub 3; the key is the first dword of their data in block 3. A door is a record of category 0, sub 2: a box with the target's area, variant and entry in its fields 8, 9 and 10. `src/netplace.h` has the entries of twenty buildings, inside and before the door, each checked to exist once.

### Streaming and the build queue

The streaming manager (`CLevel` data at `0x143C078`) keeps object pointers by node number in its first 0xA000 dword slots. The notes describe two grids, each read in code; how the two relate was not traced. Resource cells form a 32x32 grid of 2500-unit cells: 16 are active (`+0x2815C`), 4 are the core (`+0x2819C`). Core cells load six resource kinds, the others two (table at `0x77A3D4`); the cell state machine is `FUN_005EBFC0` (states 1..4). Objects are placed on a 64x64 grid, `cell = trunc((coordinate + 40000) * 0.0008)`: an object inside the 4x4 near block (`+0x2801C`) gets its full model, one outside it a low-detail "alternate" package. The residency state machine `FUN_005F19B0` compares old and new lists and calls `FUN_005F1790(manager, index, target)`, target 0 = full.

`FUN_005F2430` runs this every frame around the camera's look-at point, so a long teleport is picked up by itself, with pop-in. `FUN_005EBB20` and `FUN_005EBB90` warm an area up at once (the meaning of the latter's second argument is a guess).

Objects of the open world are built by the worker thread `SetThread` (`FUN_0040D2A0`). It serves a cell queue (0x80 entries, `FUN_0040CFE0`) and an object queue of 4096 entries of 0x10 bytes (count at `0x8A4578`, `FUN_0040D0D0`, which calls `FUN_005F0A50`). The main tick wakes it once per frame at `0x401C9D` and waits for it only in the next tick; its budget is 1 ms of wall time per frame, and only the first queue entry is tried. Script waits for a zone change poll these queues, so such waits last a number of frames, not a time. A full handle table (below) or a full queue makes the main thread spin for ever.

Building data comes from `HOUSE_LIST.NOD` (resource 0x39DF, 81 records of 0x50 bytes: a u16 key, then single bytes, among them an 8x8 matrix stored at `level+0x458` for the day and night state of the house). The port's byte-swap format string for this file covers 0x20 bytes instead of 0x50, so only 17 of the 81 keys are read correctly. Other lists pass through the same preprocessor `FUN_00408310` (`ITM_LIST.SRL`, `NPC_LIST.SRL`, `PLACE.ROA`, `LOADPOS.ROA`, `PARKING.ROA`, `SCREEN.PEA`).

### Objects, types and activation

The factory `FUN_005E7620(type, spawn)` (thiscall on `0x143C078`) knows about 170 types. The type id is the u16 at `obj+0x30`; the table at `0x8BF660` (8 bytes per type) gives the event handler and the default list group.

| Type | Class | Type | Class |
|---|---|---|---|
| 0x01 | CPlayer | 0x14 | CItem |
| 0x02 | CNpcNormal (resident) | 0x28 | CLevel |
| 0x03 | CNpcEnemy | 0x33 | CHouse |
| 0x04 | CNpcMob (crowd) | 0x47 | CObjectDoor |
| 0x05 / 0x06 / 0x07 | CNpcAnimal / CNpcDog / CNpcBird | 0x53 | CObjectCar |
| 0x08 | CNpcKiller | 0x9A / 0x9C | CObjectHut / CObjectVendor |
| 0x09 | CNpcCar | 0xA6 | CObjectWeed |
| 0x13 | CCharacter | 0xB7 | streamed cell instance |

Objects live in the manager at `[0xBD7670]` in up to 256 list groups and are named by handles, `(generation << 16) | index`, from a table of 0xA00 slots at `0x1481358`. The allocator `FUN_006C7650` loops for ever when all slots are taken. The frame runs fixed phases (`FUN_006C5FF0`): update `vtbl+0xC`, deferred destruction `vtbl+0x30`, later phases, draw `vtbl+0x48`. A deletion requested during the update phase is only flagged and carried out afterwards.

Activation: at the start of the frame an object carrying flag 0x08, 0x40 or 0x2000000 in `obj+0x138` is left out of the update list when its squared distance to the camera eye exceeds 1,000,000 (1000 units; one operand at `0x6C6298`). Objects without these flags always update.

### Visibility volumes and doors

Indoors, occluder boxes come from static tables (`0x9FF8B0`, `0x9FFD30`, `0x9FFE68`, `0x9FFF30` for areas 0, 1, 6 and 0xB; seven floats per record). `FUN_006DBF70` builds a volume of up to nine planes behind each box as seen from the eye, and `FUN_006DBE40` rejects a draw item whose bounding box lies wholly inside one (two call sites, `0x6D396F` and `0x6D3D34`). The geometry was found correct; three records have a zero half-size, and a volume is endless behind its box, which is the likely cause of props vanishing near walls and mirrors (guess).

Doors are objects of their own types (0x47 and the variants 0x58, 0x59, 0x5F, 0x6C, 0x77, 0x87) with a small `CDoorManager` singleton (`0xBE1EA8`, 8 bytes). Opening hours come from `DOPN_PATTERN.PRM`: when a place opens or closes with the player inside, the game fades out and calls `SetTimeOfDay` for the current time to rebuild the NPCs.

### The navigation table

Per-world tables lie at `0x1437A20 + world * 0x232C`: `+4` a "loaded" byte, `+8` the node count, `+0x10`/`+0x14` first and last object index, `+0x18` the nodes (0x3C bytes each, name at `node+8`), `+0x1C` adjacency. Paths are computed by `RouteThread` (`FUN_0040C180`). `FUN_005E1ED0` and `FUN_005E19E0` read `node[index]` without a bounds check, while NPC code passes 0xFFFF for "no node" (the place lookup `FUN_004D8CA0` returns -1 for a place absent from the current table); the crash is at `0x5E1F3D`, and a NULL node is dereferenced at `0x47F1CB`.

### NPCs

`CNpcMain` (pointer at `0x138A760`) holds the registry of live NPCs (`+0x114`, 128 slots; `FUN_004ABF90` silently returns -1 when full), the residents by list index (`+0x4C`, 50), twelve loaded timetables (`+0xD1C`), `NPC_LIST.PRM` (`+0xD4C`, 50 records of 0xA8, index = resident id) and `NPC_LIST.SRL` (`+0xD84`), which holds the resident models: 12 costume sub-records per id, with a second set (`id + 50`) for the open town.

Timetables are data: `UPDATA/EVENT/TABLE/<episode>/TB_*.PRM`, 108 files, `F` for fair weather and `R` for rain. Slots 0/1 hold the base table of the episode, 2/3 the chapter's, 4..11 the variants `_A`..`_D`. A record is 0x54 bytes:

| Offset | Meaning |
|---|---|
| `+0x00` | 1 = entry, 0 = end of a resident's block, negative = end of table |
| `+0x02` / `+0x03` | start hour, minute |
| `+0x04` | place, char[32]: zone, room and node, for example `13_01counter` |
| `+0x24` | action, char[32]: `sleep`, `idling`, `cooking`, `work`, ... |

`FUN_004C75A0` picks the table: a forced slot from the saved record (byte `+6`, if 4 or more); otherwise `FUN_004C0930` takes the day variant, or the `R` table when it rains. `FUN_004DBB20` returns the entry whose interval contains the time (wrapping at midnight; NULL for an empty block). A resident is present when the entry's zone equals the player's, or, for rooms seen from outside, when the player is in the open field. The check runs every frame by game time; a change of rain broadcasts event 0x27 and most residents replan (ids 0x0E, 0x1D and 0x29 do not).

AI: the kind (`vtbl+0xA4`) is 1 resident, 2 crowd, 3 enemy, 4 dog, 5 bird, 6 animal, 7 killer. The state at `npc+0x618` (0..31, step at `+0x619`) is dispatched by `FUN_0047FDA0` through `vtbl[0x13C + 4*state]`; residents add a schedule mode at `+0x622`. NPCs do not update in a story scene. Enemies are made only by the factory, from level nodes or scripts (the source data is not decoded); their health comes from `FUN_004538D0` by chapter and difficulty. The crowd is spawned from `MOB_GEN.PRM` with episode, rain and hour filters.

### Clock, day and night, weather

`CTimer` (pointer at `0xBE1EA0`, 0x24 bytes): `+4` flags (0xF = running, 0x10 = fast-forward to a target), `+8` day, `+0xC`/`+0x10`/`+0x14` hour, minute, second, `+0x18` accumulator, `+0x1C` rate. Each field frame `FUN_00470C20` adds `frameDelta * 0.5 * 6.0 * rate` and carries at 60: three game seconds per real second, a game day in eight real hours. The clock stands in interiors, in story scenes, when the player is dead and in a list of player states. `SetTimeOfDay` (`FUN_00470950(h, m, flag)`) sets the time, applies the weather at once, refreshes the NPCs and wipes `CGame+0x8C610`. Sleeping (`FUN_004F2D40`) adds `hours * 3600` with `FUN_00470B80`, cut short by a story appointment, then calls `SetTimeOfDay(-1, -1, 1)`; flag 1 also runs the day/night events 0x3F and 0x40 in the open field. The sun angle is the second of the day over 86400.

Inside `FUN_00470C20` (read in code) the accumulator is spent second by second, and every step runs its handlers in order:

| When | Called |
|---|---|
| new minute | `FUN_0043B220` (timed story events), `FUN_004B09C0` (residents, shops), the end of a fast-forward (+0x20 / +0x21 hold its hour and minute) |
| new hour | `FUN_004734B0` (weather), `FUN_0046C8E0`, `FUN_004B0940` |
| new day | `FUN_004709F0` (weather profile, residents) |

`FUN_00470B10` is the test whether the clock may run; it only reads. The rate must never be 0: `FUN_004703F0` divides by it. Timed events are records of 0x1C bytes from `CEvent` (`[0xBD9E58]`) + 0x10A4, hour at +0x18 and minute at +0x19, their count at +0x1424; they fire only on their exact minute, so a jump over it loses the event for that day. `FUN_00470B80(seconds)` carries into the day and runs the new-day function once, but no minute or hour handlers. `SetTimeOfDay` with an hour earlier than the present one adds a day without the new-day function.

So the safe way to move the clock by a little is to add to the accumulator and let the game's own steps follow, and by a lot `FUN_00470B80` and then `SetTimeOfDay(-1, -1, 1)`, as sleeping does. The mod's multiplayer uses the first ([06, section 25](06-multiplayer-and-quest-editor.md#25-the-multiplayer-since-0838)).

`CWeather` (pointer at `0xBDA0F4`) has three types: 0 clear, 1 cloudy, 2 rain (`+0x1272`; rain flag `+0x1270`). On each new day `FUN_00472C70` picks a profile at random from the chapter's 16 candidates in `WEATHER_RATE.PRM`; `WEATHER_TABLE.PRM` gives the profile's type for the four parts of the day (hours 4..8, 9..14, 15..21, the rest). `FUN_00472D00` applies it with a 4-second transition; the override at `CGame+0xCFF3C` replaces the value while its day and part match.

| `CWeather` | Meaning |
|---|---|
| +4 | flags: 1 a transition runs, 2 the weather is forced by a script, 0x20000000 forced until the next day (`FUN_004709F0` then clears both) |
| +0x1271 | profile of the day, 0..15 |
| +0x1275 | row of the look, 1..4 |
| +0x1310 | table of the profiles, 8 bytes each; bytes 0..3 are the types of the four parts of the day |

`FUN_00472D00(part, instant)` is a thiscall with `ret 8`; part -1 means "by the hour". Rain changes the timetables and who is about, so weather is not only a picture. A new day and a change of chapter pick the profile again (read in code).

### Frame rate

These systems scale by `frameDelta` (`0x14AFFE0`, unit 1/60 s) and are correct when it is. The port rounds it up when its fraction is 0.5 or more, so between about 61 and 119 frames per second the clock, weather and motion run up to twice too fast. Truly per-frame are the counter `CNpcMain+0x3C` (a 10-frame pause read by enemies and dogs), the frame-skip counter `obj+0x140`, and the `SetThread` budget.

### What the cheat menu shows

The world is driven by a few fields and calls, all from the main thread and best outside story scenes: clock pause through `CTimer+4`, rate through `+0x1C`, a jump through `SetTimeOfDay`; weather through the override triple and `FUN_00472D00`; teleport by writing `player+0x58..+0x60`, after which streaming follows; removing an NPC through `vtbl+0x30` outside the update phase. There is no global enemy counter, only a walk of the registry.

### UI state machines

Briefly: the title screen is `FUN_00642640`, the pause menu `FUN_006516E0` (`CMenu`, six pages) and the HUD `FUN_005FB8C0`.

## 8. Events and scripts

Scenes, dialogues, objectives and side missions are driven by a bytecode interpreter that runs event scripts from DSB files. The facts come from static reading of the code, checked against the game's data (617 DSB files of version 11 with 8,919 events and 203,905 commands, `PROJECT.DPB`, several `MES_ALL.MES`); the game was not run unless stated.

### Architecture and objects

One started event is a *process*; its bytecode is executed by one or more *threads* (script threads, not OS threads). All objects are singletons or static arrays (confirmed).

| Object | Where | Size | Role | Status |
|---|---|---|---|---|
| `CEvent` (game-side event manager) | pointer at `0xBD9E58`, getter `FUN_00405360`, vtable `0x7721CC` | 0x3B9C | event mode, skipping, escort missions, start of events | confirmed |
| `CEvCore` (interpreter core) | pointer at `0xBD9FE8`, getter `FUN_00408960`, vtable `0x8276A4` | 0x13EC | flags and variables, processes, threads, request queue | confirmed |
| `CEvChain`, `CEvTimer`, `CEvCamera`, `CEvRender` | `CEvCore+0x44`, `+0x424`, `+0x528`, `+0x7B4` | | list of running threads; timer; scripted camera; fades and colour overlays | confirmed (the timer's link to sound is a guess) |
| `CEvProcessEx[32]` | `0xBDBEE0`, step 0x54, vtable `0x7721D4` | 0x54 | one running event | confirmed |
| `CEvThreadEx[80]` | `0xBDC960`, step 0xC4, vtable `0x7721DC` | 0xC4 | bytecode execution | confirmed |
| `CEvDataEx[384]` | `0xBE06A0`, step 0x10 | 0x10 | slots of loaded DSB files | confirmed |
| `CDemo` | static, `0x8A6070` | | real-time scenes (`UPDATA/SCENE/NN`) | confirmed |
| `CDemoMovie` | static, `0x8A7218` | | video files | confirmed |

`FUN_00446890` initialises the system: it loads `PROJECT.DPB`, gives the core the flag and variable storage inside `CGame`, and loads `SUBEVENT.PRM` (confirmed).

Each gameplay frame `CEvent::Update` (`FUN_004474F0`, called at `0x5D33D7`) plays a pending video, reads the skip input, calls `CEvCore::Update` (`FUN_0070D9D0`) and runs the escort monitor. For every live thread the core loops `FUN_00722B70` (run) and `FUN_0070FC00` (serve the thread's request to the core) until the thread waits. The run loop copies the 8-byte command header to the stack, executes it (vtable slot `+0x10` = `FUN_00447B50`) and stops when the wait mask is non-zero (confirmed).

Thread fields: `+0x14` the DSB event record, `+0x18` the bytecode cursor (0 = free), `+0x20` process id, `+0x50` wait timer in frames, `+0x70` the condition register, `+0x78` the wait mask. Process fields: `+4` flags (2 = may be skipped, the default; 0x200 = skipping forbidden; 0x10 = being scanned), `+8` id, `+0x10` state (0 running, 1/2 skipping, 3 paused, 4 delete), `+0x38` local variables (negative ids in a script), `+0x4C` age in frames (confirmed).

*Scanning* (`FUN_0042BB00`) walks a script without executing it and only collects resources. *Skipping* (`FUN_007237C0`) is a fast-forward: every waiting command gets a zero duration, so the script still runs to its end (confirmed).

### DSB file format

Layout confirmed on all 617 files. Numbers are little-endian.

| Offset | Field | Status |
|---|---|---|
| `+0x00` | magic `6BSD` | confirmed |
| `+0x08` | u32 version (11; 39 files have versions 4..10) | confirmed |
| `+0x10` | u32 file size | confirmed |
| `+0x14` | u32 offset of the section table (0x80) | confirmed |
| `+0x18` | u32 offset of the event records (0xA0) | confirmed |
| `+0x1C` | u32 start of code | confirmed |
| `+0x20` | u32 section count (always 1) | confirmed |
| `+0x28`, `+0x30`, `+0x50` | date; file name; group name (`common`, `field`, ...) | confirmed |
| Section (0x20 bytes) | `+0` u32 id = the file number (`0_0345` → 0x159), `+8` u32 event count, `+0xC` offset of event records, `+0x10/+0x14` names (relocated at load by `FUN_0072A5A0`) | confirmed |
| Event record (0x20 bytes) | `+0` u16 file number, `+2` u16 event id, `+0xC` u32 code offset, `+0x10` name (relocated, cp932), `+0x14` i32 | confirmed; `+0x14` being a MES message id or -1 is a guess |
| Code | commands, up to the string table (which starts with the file name) | confirmed |

A command is an 8-byte header followed by its parameters (confirmed):

| Bytes | Field | Note |
|---|---|---|
| `+0` u16 | `blockLen` | length of an embedded block; used only when `flags & 1` (in the data: opcodes 0x1C, 0x27, 0x41) |
| `+2` u16 | `paramLen` | an unknown opcode just skips this many bytes |
| `+4` u8 | opcode | |
| `+5` u8 | editor group | not read by the dispatchers (guess: editor only) |
| `+6` u8 | `flags` | bit 0 = an embedded block follows |
| `+7` u8 | 0 | |

An embedded block is the body of a parallel thread: it ends with opcode 0x01 and the main thread jumps over it. Event ids 30000..30002 are an area's `setup`, `enter` and `exit`. Actor id `0x7F65` is the thread's own actor; a condition word is 0 = always, 1 = if the condition register is set, 2 = if clear (confirmed).

`PROJECT.DPB` (magic `6BPD`) defines the flag space: 101 records of 0x20 bytes at `+0x60`, each `u32 firstFlag, u32 flagCount, u32 firstVar, u32 varCount, char name[16]` (confirmed).

### Dispatcher tables

The game dispatcher `FUN_00447B50` (opcodes 0x02..0xCD, byte index `0x448120`, address table `0x447FBC`) runs first. If its handler sets `thread+0x68`, or there is none, the command goes to the base dispatcher `FUN_00722C60` (opcodes 1..0x42, table `0x722F50`). `thread+0x6C` repeats the command next frame. Opcodes 0x43..0x7F, 0x88, 0x8B, 0x8E, 0x91..0x94, 0x99 and 0xC3 have no handler at all (confirmed).

### Opcodes

"G" is a game handler, "B" a base handler; "G → B" means the game layer runs first and then passes the command on.

| Opcode | Arguments | Meaning | Status |
|---|---|---|---|
| 01 | none | End of a thread or block (B `0x724EE0`) | confirmed |
| 02 | u16 flag, u8 value | SetFlag; the game layer first calls `FUN_0043D270` when the value is non-zero (G `0x43E850` → B `0x724FF0`) | confirmed |
| 03 | u16 flag | ToggleFlag | confirmed |
| 04 | u16 var, u32 value | SetVar | confirmed |
| 05 | u16 flag | Once: end the thread if the flag is set, otherwise set it (G `0x43E7B0` → B) | confirmed |
| 06 | u16 flag | TestFlag → condition register | confirmed |
| 07, 08 | two flag/value pairs | AND / OR of two flag tests | confirmed |
| 09 | u16 var, u16 op, u32 value | CmpVar: 0 `==`, 1 `!=`, 2 `>=`, 3 `<=`, 4 `>`, 5 `<`, 6 `&`, 7 `\|`, 8 `^` | confirmed |
| 0B | u16 cond, 4×u16 target | Call another event (G `0x4353C0` → B `0x725760`); target `(0, 3, N, -1)` = event N of the shared file `0_0003` | structure confirmed; "call with return" is a guess |
| 0C | u16 cond, u16 code | Exit the event | structure confirmed |
| 0D | u16 cond, u16 x | core request 4 | guess |
| 0E | 2 bytes | stores the position of this command in the process | writes confirmed; purpose a guess |
| 0F, 33 | u32 frames | Wait | confirmed |
| 10 | 10 bytes | calls `FUN_00700620` (input or vibration) | guess |
| 11 | u16 kind, u16 actor | Wait for: 0 all threads, 1/2 an actor's thread, 3 timer, 4/5 render; game kinds 100, 0x65 (fade), 0x66, 0x67 | confirmed |
| 12 | u8 | SetSkippable (process flag 2) | confirmed |
| 13, 14 | 10 / 14 bytes | render fade; colour fade (frames, direction, RGB) | 13 guess; 14 structure confirmed |
| 18, 19 | 20 / 2 bytes | start / stop through `CEvTimer` (sound) | guess |
| 1A | 10 bytes | start or stop another event | calls confirmed |
| 1C, 41 | u16 actor, 2 bytes | Fork: the embedded block becomes an actor's thread (two variants) | confirmed |
| 1D | 16..25 bytes | puts an actor somewhere; for a car see [Creation and placement](#creation-and-placement) (`FUN_0042E280`) | confirmed for cars |
| 1E..21 | 17..25 bytes | actor position and rotation | details a guess |
| 22, 23, 24 | 11 / 26 / 13 bytes | actor motion (animation) and actions | guess |
| 25 | 4 bytes | send object event 0x16 to the actor | confirmed |
| 27 | 2 bytes | Fork of a plain block | confirmed |
| 28..2F, 32 | 8..28 bytes | scripted camera and render rectangle (0x2D) | subsystem confirmed; details a guess |
| 34 | 2 bytes | wait for the camera | confirmed |
| 38 | u16 length + text | editor comment, skipped | confirmed |
| 3A | u32 mask | test buttons → condition register | confirmed |
| 3B, 3C | 14..22 bytes | actor motion by name with a duration | structure confirmed |
| 3D, 3E | 9 bytes | AND / OR of three flags | confirmed |
| 3F, 40 | 4 / 8 bytes | CopyVar; VarOp: 0 `+`, 1 `-`, 2 `*`, 3 `/`, 4 `%` | confirmed |
| 42 | 9 bytes | base only reads the parameters; the game layer works with the actor | base confirmed |
| 80 | u32 message id, u16 actor, u16 mode | ShowMessage: a line of MES text (G `0x43E8D0`) | confirmed |
| 81 | 18 bytes | message with a vector | guess |
| 82, 83 | 22 / 18 bytes | answer choice; 0x83 takes up to 4 message ids, sets `CEvent+4 \|= 2` | 0x83 confirmed |
| 84 | sub, id, count, x | Item: 0 give (with the "obtained" window), 1 take, 4 count → process variable | confirmed |
| 85 | u16 mode, u16 sub | SetEventMode: `CEvent+0x34`, `+0x38`, broadcast to all objects (G `0x441470`) | confirmed |
| 87, 8D, 95..98, 9C, AB | various | actor actions, movement, turning | guess |
| 8A | 56..64 bytes | movement path (`%s.XWP`) | guess |
| 8C | 36 bytes | vector, sets `CEvent+0x44 \|= 0x20000` (player position) | guess |
| 8F | u16 cmd, u16 actor, u16 a, u16 b | SystemCommand (G `0x443060`): 500..0x1F8 escort missions, 1001 play movie or scene `a`, 1002 open profile `a`, 2000 create an object; others not analysed | listed ones confirmed |
| 90 | u32 frames, u16 direction, ... | Fade | confirmed |
| 9A, 9B, 9E | 17..22 bytes | work only with `CEvent` (UI) | guess |
| A7 | 3 bytes | test a group flag | call confirmed |
| A6, AA | 10 / 6 bytes | player weapon or car; player health and gauges | guess |
| AC | s16 index, u8 on, u8 h1, m1, h2, m2, 2 bytes | SetDestination: a flag in the current area's destination group plus a time window | confirmed |
| AE, B0 | 8 / 4 bytes | weather; time of day | confirmed |
| B1 | i8 chapter, i8 sub-step, 1 byte | SetChapter (G `0x42F3C0`) | confirmed |
| B3, B5, BC, BE | | NPC routes and schedules | guess |
| C2 | u16 mode | opens the save screen and notes the resume point: current event to `CGame+0xCED54/+0xCED56` (G `0x439160`); passed over in a chapter's replay; mode 0 works once per event | writes confirmed |
| C4 | 36 bytes | voice `omvo%03d` | guess |
| CD | 2 bytes | once per event: resume point and the snapshot of the chapter's start ([10](10-save-format.md); G `0x430660`), without the save screen; passed over in a replay | confirmed |
| 86 | | does nothing | confirmed |
| others in 0x89..0xCC | | have handlers, not analysed | not stated |

### Flags, variables, chapters

All story state lives in `CGame` and is copied into the save record (`rec = CGame - 0x8C568`); everything in the table is confirmed.

| What | CGame | Save record |
|---|---|---|
| flag bit array, 6,190 bits (0x306 bytes); bit = byte `id>>3`, bit `id&7` | `+0x8CDF8` | `+0x890` |
| 199 variables (i32) | `+0x8CADC` | `+0x574` |
| episode / chapter (0..0x19) / sub-step | `+0x8C608` / `+0x8C609` / `+0x8C60A` | `+0xA0` / `+0xA1` / `+0xA2` |
| side-mission counters, 4 × u8[50] (the last two: chapter when taken, chapter when done) | `+0x8CA14`, `+0x8CA46`, `+0x8CA78`, `+0x8CAAA` | `+0x4AC`.. |
| "game completed", bit 7 (low 7 bits = difficulty) | `+0x8C60B` | `+0xA3` |
| time windows of destinations: town (128 × 4 bytes), other areas (13 × 32 × 4) | `+0xCD368`, `+0xCD568` | `+0x40E00`, `+0x41000` |
| resume event (u16 DSB, u16 id) | `+0xCED54` | `+0x427EC` |

The 101 named groups split the flag space: 0 `field`, 1..39 one per location or resident (64 flags each), 40 `subevent` (0xB00..0xB7F), 68 `common` (1,024 flags), 72 `sys_destination`, 75 `sys_subevent`, and others. Native code addresses a flag as group plus local number: `FUN_0070E0B0` / `FUN_0070E0E0` / `FUN_0070E110` test, set and clear (confirmed).

In group `subevent`, flag i (i < 50) means "side mission i taken" and 50+i "done". `FUN_0043D270` reacts to these (it stores the chapter and unlocks a Steam achievement) and to `common` flag 0x3C (game completed), but only when a script sets the flag with opcode 0x02 or 0x05 (confirmed).

During play the chapter changes only through opcode 0xB1 → `FUN_004526D0`; the new-game reset and slot loading write it directly. `FUN_0044F830` derives the episode: chapters 0..6 → 1, 7..9 → 2, 10..12 → 3, 13..19 → 4, 20..21 → 5, 22..23 → 6, 24 → 7, 25 → 8, 26 → 9 (confirmed).

### How events start

- `FUN_0043C140` = `CEvent::RunEvent(u16 grp = 0, u16 dsbNo, u16 eventId, int a, u16 b, int flags)`, thiscall, `ret 0x18`; 95 call sites. It calls `FUN_004323F0`, which returns -1 if the event does not exist, and otherwise starts it only if `CEvent+0x44 & 0x1000`, or if `DAT_01470F24 == 0` and the player's health is above 0 (confirmed).
- Areas: `FUN_004406A0` runs event `30000 + kind` of the `LOCAL` section and of the area's section (confirmed).
- Native triggers: player code, NPC code, shops, death and respawn call `RunEvent` with fixed numbers; NPC talk goes through `FUN_00432380`, which finds the event by names (confirmed).
- Scripts: opcodes 0x0B, 0x1A and the fork opcodes.
- Escort and chase missions: `FUN_0042D080` stores the type (500, 0x1F5..0x1F8) at `CEvent+0x3012` with a failure distance and event; `FUN_004409B0` checks the distance each frame (confirmed).

### Cutscenes

There are three unrelated mechanisms (confirmed).

| Kind | Flag | Start | Data |
|---|---|---|---|
| Scripted scene in the live world ("P-demo", 912 events) | `CEvent+0x34 != 0` (opcode 0x85), `CEvent+0x44 & 0x40000`; `DAT_008A6074` does not change | a DSB event, usually through shared events of `0_0003` | DSB |
| Separate real-time scene ("SCENE demo") | `CDemo`, bit 31 of `DAT_008A6074` | `FUN_00427A90`, task callback `FUN_004213D0` | `UPDATA/SCENE/NN`, subtitles `SCND%02d.PRM` |
| Video | `CDemoMovie`, bit 31 of the dword at `0x8A721C`; id at `0x8A7220` | `FUN_00428870`, callback `FUN_00427AF0` | `UPDATA/MOVIE/*.PAM` |

`FUN_00428870` redirects most movie ids to real-time scenes (table `0x428968`). The game's "no event" test `FUN_0042D010` checks the first two kinds only, not videos (confirmed).

All three kinds are skipped with raw button bit 0x10 (Start on a gamepad, Esc in keyboard mode); scripted scenes and videos also accept Enter when `USEJOY` (`0x14810F0`) is 0. For a scripted scene `FUN_00440780` asks `FUN_004332C0` (about 15 conditions, among them process flag 2, which opcode 0x12 controls) and then `FUN_0070F640`, which sets process state 1 only if the process is at least 10 frames old (confirmed).

### Text: the CMessage singleton

Almost all visible text comes from one file, `MES_ALL.MES`, drawn by one function. The owner is the lazily created `CMessage` singleton (pointer at `0xBDA000`, size 0x124D0, constructor `FUN_0040A270`). `FUN_0045F610` binds its resources once: `+0x34` the font atlas `FONTWIDE.XPC`, `+0x38` the button icons `BTNWIDE.XPC`, `+0x3C`/`+0x40` window backgrounds, `+0x44` the MES data; all 18 reads of MES data go through that pointer. Other fields: `+0x60` glyph size (32.0), `+0x70` the quad batch and `+0x12070` its count, `+0x120A8` the id of the open message (-1 = none), `+0x120AC` the first line of the current page (confirmed). The voice's handle is at `+0x120C0`; the voice of a line is the cue `VO_<text id>`.

`CMessage` knows nothing about languages: it asks for base resource ids (0x2400 MES, 0x23FA font) and the resource loader redirects them. The language is the global at `0xBE58E4` (2 FR, 3 GE, 4 IT, 5 SP, 6 US, the default), set only from `config.cnf` by `FUN_006B1D80` (confirmed).

### MES_ALL.MES format

| Offset | Field | Status |
|---|---|---|
| `+0x00` | magic `.MES` | confirmed |
| `+0x04` | u32 1 | confirmed |
| `+0x08` | u32 count = 0x4E23 (not read by the code: guess) | confirmed on data |
| `+0x0C` | u32 `offset[count]`, from the file start; 0 = no record | confirmed |
| records | streams of u16 words, contiguous, not in id order | confirmed on data |

Lookup is `rec = base + offset[id]` with no bounds check and no check for a zero offset (confirmed). A record:

| Word | Meaning | Status |
|---|---|---|
| `w0` | speaker / window style (`FUN_0045A590`: most values are a dialogue window, 0x0B and unknown values → -1 plain text, 0x3E/0x3F → -2 and 0x38 → -3 system windows) | confirmed |
| `w1` | number of lines in the whole record | confirmed |
| `w2` | flags: 0x8000 = pages advance by timer (voiced lines); other bit fields unknown | confirmed |
| `w3` | duration of the first page in frames (1/60 s); 0 → 180 | confirmed |
| lines | each starts with `N`, the line width in half cells (narrow glyph 1, wide glyph or icon 2), then glyph codes and control codes | confirmed on data |

Control codes (confirmed): `FFFF` end of record; `FFFE` new line; `FFF2 t` end of line, `t` is the duration of the page that starts with the next line; `FFF1 s` glyph size in pixels; `FFF0` reset size; `FFFA r g b` colour; `FFF9` reset colour; `FFF4 i` button icon `i`; `FFF5` marks an empty record; `FFF6` base text with small text above it (furigana: guess). The pair of codes `0x000A 0x000A` is a placeholder for a number or a nested message. A window page is always 2 lines (3 in system windows). Several message ids have side effects inside the draw function, so ids cannot be renumbered (confirmed).

`FUN_0045A700` (used only by NPC conversations, `FUN_0062F630`) finds "the n-th record physically after id" and then searches the offset table without a limit, so the physical order of records matters (confirmed).

### How text is drawn

`Mes_Draw` = `FUN_0045C9F0` (357 call sites) draws all 16-bit text:

`bool __thiscall (CMessage*, float x, float y, uint flags, const float* rgba, int msgId, int plain, int firstLine, int lineCount, float scale, int iconOverride)`, `ret 0x28` (confirmed).

The executable has no Shift-JIS, UTF-16 or character table: a 16-bit MES word is the number of a cell in the atlas (64 columns of 32-pixel cells). The font is monospaced with two classes: codes below 0xE2 are narrow (half a cell), the rest wide. UV: `u0 = (c & 63) * 32 / 2048`, `v0 = (c >> 6) * 32 / 1216`. A code is never checked against the atlas size or for an empty cell. A non-black glyph is drawn twice (a shadow shifted by 2 pixels) (confirmed).

Every glyph goes through `FUN_0045A760` (position, colour, UV), which adds a quad to the batch and silently drops it once 0x300 quads are queued (about 384 visible glyphs per call). `FUN_0045ABF0` flushes the batch and binds only `FONTWIDE` (confirmed).

The *byte path* draws C strings (numbers, money, time, a few English words in `.rdata`): printf-style wrappers (`0x45C540`, `0x45C680`, `0x45C720` and others) call `vsprintf` into a 260-byte stack buffer without a limit and then `FUN_0045B820`, where the cell is the byte minus 0x20. The byte is sign-extended, so bytes of 0x80 and above give a negative cell, a defect. The byte path has no wide glyphs; `@cRRRGGGBBB` colours one character (confirmed).

Atlases (from data, cell contents not re-checked): the base `FONTWIDE.XPC` is the full Japanese font, DXT1 2048×1216; the US and FR atlases are identical, 2048×1184 with 236 filled cells, although the code divides by 1216. `BTNWIDE` is an 8×11 grid of icons (confirmed).

### Dialogues, subtitles and talk mode

A script line is opcode 0x80 → `Mes_Open` = `FUN_0045B370(id, a2, a3, a4, a5, a6)` (thiscall, `ret 0x18`). It stores the id, sets the first page timer (`FUN_0045A940`), resolves the speaker's actor from the window style (`FUN_00430B20`) and starts the voice (`FUN_004113B0`), which is chosen by the text id (confirmed). The per-frame task at `0x45F170` turns pages by timer or button and closes the window (structure confirmed, buttons a guess). Without a voice a page lasts 6 frames per glyph, or 300 frames for windowless styles (confirmed).

Subtitles of videos and real-time scenes are ordinary MES records: `FUN_00427AF0` follows the schedule in `UPDATA/MOVIE/PRM/SCND%02d.PRM` / `REND%02d.PRM` and calls `FUN_0045B640(id, time)` and `Mes_Draw` (confirmed). No subtitle on/off switch was found (guess).

The framed talk mode is entered and left through wrapper events of the shared script `COMMON/0_0003`: event 6 (event mode 1, sub-mode 1; the player character turns to the partner) and event 74. The wrapper takes the talk partner from the process's actor (the fifth argument of `RunEvent`). Actor id `0x7F64` resolves to the object pointer stored at `CGame+0x8C57C` (code at `0x439A00`), a field inside the save record; a wrapper run without a valid partner crashes. This was confirmed in the running game with the mod's own script (DSB 900, texts in MES ids 0x4413..0x4426).

### Side missions menu

The side missions list is substate 4 of the pause menu's map page (update `0x6584D0`, draw `0x659B40`; substate at `this+0x48`: 0 map, 3 mission view, 4 list). It has 50 entries, five per page, with titles in MES ids 0x393F..0x3970. `FUN_0042B350(n)` finds the giver of mission n in `SUBEVENT.PRM` (57 rows of 0x30 bytes, the row whose byte `+4` equals n). When a script opens the menu, the mission number comes from `CEvent+0x2E`. The panels fade by `alpha += speed * dt`; a first frame with `dt == 0` leaves substates 3 and 4 at alpha 0 and speed 0 forever, a soft lock of the port (all confirmed in code).

## 9. Map and objectives

In this section `G` is the `CGame` object (pointer at `0xBDA004`), `M` is the streaming manager (the level data) at `0x143C078`, and `N` is the navigation table at `0x1437A20` (the table of placed scene nodes, `0x3C` bytes per node).

### The map point list

Every icon on the HUD minimap and on the pause map comes from one list inside `M` (confirmed).

| Address | Type | Meaning | Status |
|---|---|---|---|
| `M+0x2E838` (`0x146A8B0`) | int | number of points | confirmed |
| `M+0x2E83C` (`0x146A8B4`) | 4-byte entries, room for `0x1000` | the points | confirmed |
| `M+0x3283C` | u8 | "list built" flag; no reader found | confirmed |

| Entry offset | Type | Meaning | Status |
|---|---|---|---|
| `+0` | u16 | id of the node in `N` | confirmed |
| `+2` | s8 | point type (0..`0x31`) | confirmed |
| `+3` | s8 | floor number, low byte of the floor volume that contains the node | confirmed |

Only `FUN_005EFF20` writes the list. It clears the count, walks the nodes of `N`, and turns each node's model number into a type: service points, items (types 4 to 6), characters, objectives (8, 9, 10, `0x11`, `0x2E`, `0x2F`, all from the target model `0x4A7`) and town facilities (11 to 41; the model-to-facility mapping is a guess). It has no capacity check. It runs from three places: on scene load, when the pause map opens, and in the `CMap` frame when bit `0x800` of the dword at `0x13936F8` is set. `FUN_005E71A0` sets that bit; targets, cars, item pickup and scripts call it.

Readers go through `FUN_005E71B0` (position and type of entry *i*; `0xFF` past the end) and `FUN_005E6DE0` (pointer to the entry). Exactly four functions read the list: the minimap handler, the pause map draw `FUN_00659B40`, the pause map update `FUN_006584D0`, and the in-car billboard `FUN_0056F9A0` (confirmed by a full search of the code). The list is not part of the save.

### Pause map

The pause map is page 2 of the pause menu object at `0x1476978`. All offsets below are confirmed.

| Offset | Type | Meaning |
|---|---|---|
| `+0x48`, `+0x4C` | int | map sub-state and next sub-state (0 normal, 3 and 4 fades) |
| `+0x8ED0`, `+0x8ED8` | float | centre of the view, world x and z |
| `+0x8EE0` | float | zoom, 1.0 to 3.5; 1.0 means one texture pixel per screen pixel |
| `+0x9510` | float | fade timer, used as the icon alpha |

The world spans ±40000 units on x and z and is cut into 8×8 tiles of 10000 units. Tile `n` sits in column `n & 7`, row `n >> 3`; z grows down the screen. A tile is drawn `zoom * 1024` pixels wide. The draw function shows only the 3×3 tiles around the centre, which is enough because the zoom never goes below 1.0.

Tiles are resources `0x937 + n` (`SMAP00_00_0NN.XPC`), each an XPC2 container with one zlib-packed 1024×1024 DXT1 DDS, stored in the `DPSERIAL` archives. The tile streamer `FUN_005EDB20` keeps at most four tiles loaded around the centre and releases the rest; the draw code only looks a tile up by name and skips it when it is not held.

`FUN_006584D0` handles zoom (step `dt * 0.05`), pan (clamped so the window stays inside the world) and cursor jumps to objective points.

### HUD minimap

The minimap is a task whose handler at `0x5F5DF0` is not a function in Ghidra; it was read by hand (confirmed). Message 0 loads the layout `CARNAVI.XLY`, message `0x12` draws. It draws only in area 0 (the open world, `G+0x834FE0 == 0`), outside events, with the HUD allowed. There is no minimap indoors.

The draw pass centres on the player, or on the car when the player drives, draws 3×3 map tiles, then icons clipped to the minimap rectangle, then objectives. Objective points (types 8, 9, 10, 46) are drawn last and pushed to the rectangle edge along the ray from the centre when they lie outside it. They are drawn as a column of 1 to 4 chevrons by distance: under 20, 50, 200 yards, or more. Yards are `trunc(distance * 0.1 * 1.0936)` on the full 3D distance.

### Fixed-size stack copies

Both maps copy the whole list into a local stack array before sorting it, and neither checks the count (confirmed).

| Function | Array | What overflows |
|---|---|---|
| minimap handler `0x5F5DF0` | 256 entries at `[esp+0x280]` | entry 257 overwrites the stack cookie; the process ends on leaving the handler |
| pause map `FUN_00659B40`, objective loop | 257 entries at `[esp+0x930]` | entry 258 overwrites the cookie |
| pause map legend | 64 rows | no check |

The game's own data stays below these limits. Anything that appends points to the list must keep the total at 256 or less.

### Objectives

An objective is a `CObjectTarget` scene object (model `0x4A7`, vtable `0x77D854`, confirmed). It is active while a script flag is set: bank `0x48` in area 0, banks `0x54..0x5F` and `0x64` elsewhere, bit = the target id at `+0x494`. A target may have a time window of four bytes (start and end hour and minute) kept in the save block at `G+0xCD368 + id*4`. When its state changes it asks for a list rebuild. Whether it shows itself is answered by `FUN_005B1BD0`, which ends in a tail jump at `0x5B1CA3` to the flag test `FUN_005B1A00`; the mod's races borrow one through that jump to light the next marker.

Each target embeds a `CObjectTargetIcon` at `+0x458`, the beacon seen in the world. `FUN_005B1120` draws it: it projects the position, skips points behind the near plane, and draws 1 to 4 arrows from the texture `GOAL.XPC` (resource `0x32`) with the same distance thresholds, plus "%d Yards" for icon type 0. It dereferences the player without a null check (confirmed).

A second, small system, `CTargetManager` at `0x14375F4`, holds up to four extra beacons filled from scene nodes of class `0x18`; the fill does not check the limit of four (confirmed).

`FUN_00452270` returns the first active target of bank `0x48`, which is the current story destination in the town. The meanings below come from event names and dialogue text in the scripts (`14_destinations.md`), not from target positions, so treat them as confirmed by text only.

| Id | Place | Time window |
|---|---|---|
| 1 | sheriff's department | 09:00-17:00 |
| 2 | hospital | 09:00-21:00 |
| 3 | forest park | 10:00-18:00 |
| 4 | lumber mill | none |
| 5 | community centre (theatre) | 15:00-17:00 |
| 6 | hotel | none |
| 7 | art gallery | 10:00-17:00 |
| 8 | diner | 09:00-21:00 |
| 10 | bar with a stage | 22:00-23:00 |
| 11 | farm | 09:00-19:00 |
| 12 | darts bar | 09:00-19:00 |
| 13 | mansion | 08:00-21:00 |
| 15 | graveyard | none |
| 17 | forest park, a second point | 09:00-19:00 |
| 20 | a resident's house | none |
| 31 | a resident's house | 22:00-23:30 |
| 33 | a resident's house by the lake | 22:00-23:30 |
| 67 | community centre, the square in front | 09:00-19:00 |
| 71 | diner, back yard | 21:00-22:00 |

Ids 14, 16, 18, 19, 21 to 24 and 26 to 30 are allowed by the code but no script sets them. Area 49 writes to the same bank with different meanings, so the table holds for area 0 only.

## 10. Vehicles

### The car object

The player's cars and all physics-driven cars are `CObjectCar` (vtable `0x773F74`, `0x2008` bytes, constructor `FUN_00541AA0`, factory type `0x53`). Traffic uses `CNpcCar` (vtable `0x774024`, `0x2088` bytes). Both are confirmed by RTTI.

| Offset | Type | Meaning | Status |
|---|---|---|---|
| `+0x2E` | u16 | car number (may be 0) | confirmed |
| `+0x58..+0x64` | float[4] | position, copied from the physics actor | confirmed |
| `+0x78`, `+0x7C`, `+0x80` | float | pitch, heading, roll | confirmed |
| `+0x26C` | pointer | PhysX actor | confirmed |
| `+0x434` | u32 | flags, see below | confirmed |
| `+0x474` | s8 | car subtype, index into the parameter resource `0x39B3` | confirmed |
| `+0x4E0` | float | steering | confirmed |
| `+0x6A0..+0x6A5` | u8 | wheel ground contact; `+0x6A5` = any wheel touches | confirmed |
| `+0x127C..+0x1288` | float[4] | movement during the last frame | confirmed |
| `+0x12F0`, `+0x12F1` | u8 | car active; engine running | confirmed |
| `+0x13E4` | float | speed | confirmed |
| `+0x11D4`, `+0x11D8` | float | tank size, fuel | confirmed |
| `+0x11F0`, `+0x11F4` | float | maximum and current durability | confirmed |

Flag bits in `+0x434` (writes confirmed, some names are guesses): `0x8000` the player drives, `0x10000` and `0x20000` two other control modes, `0x200000` out of fuel, `0x400000` a hit is waiting to be turned into damage, `0x1000000` wrecked, `0x20000000` a pending internal transition.

The low bits are the lamps and small sounds (read in code): `1` wipers (phase at +0x13E0), `2` and `4` winkers, `0x10` headlights, `0x20` a one-shot sound (the horn: guess), `0x40` reversing lamp and sound, `0x80` brake lamp, `0x100` ticking, `0x800` hand brake, `0x40000` siren (needs the nodes `PM_PLAMP`; the driving code clears it every frame), `0x2000000` a window.

**The parts of a car nobody simulates.** For a car without a physics actor, message 3 of `FUN_00544AB0` turns the parts itself (`0x5461D6`..`0x5462C0`): the wheels' angle +0x13E8 grows by `speed(+0x13E4) * 0.02 / [+0x13EC] * dt`, the wheel nodes are listed at +0x146C..+0x146F, and the front wheels and `N_STEERING` turn by +0x4E0. It is left out in an event, with +0x18C not zero or with +0x1FD4 not zero. Engine voices: `FUN_0054E480` starts them when the voice handle at +0x145C is 0 (it has no test for a full voice table), `FUN_0054BFC0(car, 0)` sets gear, revs and pitch from the speed, `FUN_00541990` stops them.

### Creation and placement

The player's cars are numbered objects of the open world. `FUN_005F1840` (thiscall on `M`: number, place node or -1, reveal) loads and shows car N, as scripts do for reward cars (confirmed). `FUN_00541760` (thiscall on the car: position, rotation) writes the position and the three angles and rebuilds the model pose. It touches no physics and sets flag `0x20000000`, which the car's own update answers by tearing its actors down (confirmed).

Script opcode 1Dh (`FUN_0042E280`) puts an actor somewhere; for a car it also clears bits 0x38 of +0x20, raises `0x20000400` of +0x434 and sets the byte +0x12F0 to 0. The car's update `FUN_005502C0` then frees its physics, lays it level on the ground (`0x5443B0`) and leaves it idle: it answers no key. Bit `0x8000000`, raised when the player sits down at the wheel (`FUN_004DCED0`), runs `FUN_005501F0`, which sets +0x12F0 to 1 and lets `FUN_00554900` build the physics again (read in code).

**Which model a car has.** `FUN_0054DDB0` answers with the resource number of the car's model, from a table of 53 at `0x8A9CA0` that ends with -1. The numbered cars of the open world are 32 handles at `M+0x2834C`. Making a car from a bare model number through the factory was worked out on paper only and never tried.

Fuel and durability are loaded from resource `0x39B3` when the player gets in, and mirrored in the save block at `G+0xCEB70` and `G+0xCFE14`; -100 there means empty or wrecked.

### Physics and the parked state

A driven car is a real PhysX 2.8 vehicle: one actor and four raycast wheel shapes (confirmed; the method names come from the library itself, see below). Wheel order is rear right, rear left, front right, front left. Only wheels 2 and 3 receive motor torque and steering, so the car is front-wheel drive.

Per frame the car is updated in this order (confirmed): message 1, `FUN_00558820`, input, effects and engine sound; message 5, `FUN_00555B50`, wheel torques, fuel and damage; the PhysX step; message 6, `FUN_005577D0`, which copies the pose back from the actor and computes speed and the car camera.

With the engine off, every wheel gets zero motor torque and a brake torque of `dt * 1e15`.

A parked car has no moving collision. When the player comes within 100 units, `FUN_0054F000` builds a set of static boxes once and never moves them. The creation flag byte at `0x54F2A8` is `0x44` for static; `0x42` makes the boxes kinematic, and `FUN_00719990(car, -1, 1)` ties them to the car's bones. `FUN_00718F00` frees them (confirmed).

**The library's method slots.** The library is `PhysXCore.dll` 2.8.1 from the system's PhysX folder, picked by the version number `0x02080100` the game passes to `PhysXLoader.dll`. Every checked setter carries its own name as text, so a table of slots can be read out. Builds differ from machine to machine: rely on the slots, never on an address inside the library.

| Slot | Actor (`NxActor`, at `*[car+0x26C]`) | Slot | Wheel (`NxWheelShape`) |
|---|---|---|---|
| +0x14, +0x1C | set global pose / orientation | +0xA0, +0xA4 | set radius / suspension travel |
| +0x28, +0x30 | get global position / quaternion (x, y, z, w) | +0xA8, +0xAC | get radius / suspension travel |
| +0x34..+0x40 | move global pose and its parts (kinematic bodies) | +0xB0, +0xC4 | set / get suspension (spring, damper, target) |
| +0x4C, +0x50 | number of shapes / shapes | +0xB4, +0xB8 | set lengthwise / sideways tyre function |
| +0x7C, +0xA0 | set / get the mass centre in the body | +0xBC, +0xD0 | set / get inverse wheel mass |
| +0xB4, +0xB8, +0xC0 | set mass / get mass / get inertia | +0xC0, +0xD4 | set / get wheel flags |
| +0xD0, +0xD4, +0xD8, +0xDC | set, get linear damping; set, get angular damping | +0xC8, +0xCC | get the two tyre functions |
| +0xE0, +0xE4 | set linear / angular velocity | +0xD8, +0xDC, +0xE0 | set motor torque / brake torque / steering angle |
| +0xE8, +0xEC | get linear / angular velocity | +0xE4, +0xE8, +0xEC | get the same three |
| +0xF0, +0xF4 | set / get the largest angular velocity | +0xF0, +0xF4 | set / get axle speed |
| +0x110..+0x11C | the four "force at a place" calls | +0xF8 | get contact: fills the record, returns the shape or 0 |
| +0x120, +0x124, +0x128 | add force / local force / torque | | |
| +0x140, +0x15C, +0x160 | is sleeping / wake up / put to sleep | | |
| +0x164, +0x168, +0x174, +0x178 | raise, clear body flag; set, get solver iterations | | |

Getters that return a vector take the address of the result as their one argument. A shape is a wheel when its slot +0x5C answers 4. The unnamed getters were placed by the order of the library's header; those the mod calls were read or seen to give sane numbers in a player's log.

The contact record of a wheel is 0x4C bytes: +0 point, +0xC normal, +0x18 lengthwise and +0x24 sideways direction, +0x30 load, +0x34 and +0x38 lengthwise and sideways slip, +0x3C and +0x40 the two impulses, +0x44 material (u16), +0x48 position of the suspension. What the numbers mean, and the law of the car's vertical motion, are in [09, section 13.11](09-xbox-360-comparison.md#1311-a-stability-aid-for-the-car-issue-38).

### Seats and the driver

The driver is attached to the car as a child object: bit 4 of `player+0xDC` is set and the car's handle is at `player+0x21C` (confirmed). `FUN_006C2880` attaches a character to a named node of the car model; the driver's node is `PM_SEAT_ML`, and the other seat nodes are `PM_SEAT_FL`, `MR`, `FR`, `MB`, `FB`. `FUN_006C2B70` updates the attachment. The player state is `0x87` at the wheel and `0x88` while getting out. The seat is 3.3 units below the car's own height.

`FUN_00410780(character, car, seat)` gives the seat's node: 0 driver, 1 beside him, 2 and 3 behind. The letter M or F in the node's name goes by the body of the character, and both 2 and 3 answer with the same rear node (confirmed). An attached object is deleted with its parent unless bit 0x8000 of its +0x24 is set.

**The player is never a passenger** in the game, only residents are, and there is no neutral state to put him in. What state `0x87` depends on (read in code):

- its handler takes the car from `FUN_00433B10(CEvent)`: the handle at `CEvent+0xC`, else the car numbered `CGame+0x9906C`, and nothing outside areas 0, 0x42, 0x43, 0x44, 0x4F, 0x55 and 0x5C. It does not test the answer: without a car it crashes at `0x4DD1A7`;
- bit 0x10000000 of `CGame+0x8C5D0` makes it return early (no steering, no fuel, no getting out), but only in free play, because `FUN_004FEE60` turns the mask round during an event;
- the state dispatcher (`0x52F4D7`) calls the handler table without a null test, so an unused state number is a crash;
- the game's get-out `FUN_004DE1D0` frees the car's physics. The places to stand beside a car come from `FUN_00540EA0(car, out, n)`;
- the car camera `FUN_00537F10` is called by the driven car's own code only, and reads the node `PM_SEAT_ML` without a check.

### Input

Three car functions (`FUN_0054BFC0`, `FUN_00555B50`, `FUN_00558820`) read throttle and brake. With a controller the PC port reduces the two shoulder inputs to 0 or 1; with the keyboard it tests the sign of the left-stick Y axis (confirmed). The drive torque is then `car+0x4A4 * throttle`, so the code downstream would accept an analog value. Steering is written to `+0x4E0` by player state `0x87`, in steps of `dt * 0.045378558` (`0x4DDBF1`, the double at `0x775A80`; 156 degrees a second, so full lock takes about 0.2 s) towards the cube of the stick's value times the largest angle (confirmed). The other writers of the field are drivers that are not the player (`0x47A4E0`, `FUN_00550F00`, `FUN_00551570`, `FUN_0055AC30`), and `FUN_0054F000` pulls it 10 degrees towards zero.

### Frame-rate dependence

Here `dt` is the frame time in units of 1/60 s. PhysX is stepped once per frame with a fixed step of 1/60 s while `dt <= 1.5` (`FUN_006EACE0`, confirmed). Between 60 and 120 FPS the engine rounds `dt` to 1.0 and the whole game runs fast. Above about 120 FPS `dt` is no longer rounded: the world runs in real time while car physics runs `FPS/60` times too fast. The resulting factor of about 3 at 180 FPS is a guess.

| What | Mechanism | Effect above 60 FPS | Status |
|---|---|---|---|
| Wheel torques | set as `torque * dt` once per frame | less torque per physics step | confirmed |
| Fuel | at least 0.1 per frame while moving | burns up to `FPS/60` times faster | confirmed |
| Tick counters | `(int)dt`, which is 0 when `dt < 1` | no-fuel sputter, auto-sleep, stuck detector and respawn timer freeze | confirmed |
| Engine and tyre sound ramps | constant step per frame | rise and fall faster | confirmed |
| Drift blend, air time | `+= dt` | correct | confirmed |

### Speed

`FUN_005577D0` writes `+0x13E4`. The loop over the shapes always reads shape 0, so the value is the axle speed of wheel 0 times the shape count times 0.125 (confirmed). Its unit is not known; the engine sound thresholds at 30, 60, 80, 100 and 125 suggest roughly km/h (guess). The minimap gauges read the same field.

## 11. Saves

### File layout

The game writes one file, `savedata/dp.sav`, always `0x7A2620` bytes: a header of `0x120` bytes and 28 records of `0x45CC0` bytes (confirmed in code and on a real save).

| File offset | Size | Content | Status |
|---|---|---|---|
| `0x000` | `0x120` | header | confirmed |
| `0x120` | `0x45CC0` | record 0, the current game (`G+0x8C568`) | confirmed |
| `0x120 + i*0x45CC0`, i = 1..27 | `0x45CC0` | chapter snapshots (`G+0xD2228` onward): record 1 + n is taken at the start of chapter n, they are not free save slots | confirmed |

| Header offset | Type | Content | Status |
|---|---|---|---|
| `+0x00` | string | name, copied from record `+4` | confirmed |
| `+0x20` | float | money, copy of record `+0x88` | confirmed |
| `+0x24..+0x2C` | 3 × u32 | year, month, day of the save | confirmed |
| `+0x30..+0x38` | 3 × u32 | play time as hours, minutes, seconds | confirmed |
| `+0x3C..+0x3F` | 4 bytes | mirror of record `+0xA0..+0xA3` | confirmed |
| `+0x40`, `+0x74` | 13 and 39 dwords | global progress kept outside the records | confirmed |

| Record offset | Type | Content | Status |
|---|---|---|---|
| `+0x7C`, `+0x7D` | u8 | suit and suit variant | confirmed |
| `+0x84` | u32 | story flags | confirmed |
| `+0x88` | float | money (`G+0x8C5F0`) | confirmed |
| `+0xA0` | u8 | episode, 0..8 in the verified save (the save note calls it the chapter) | confirmed |
| `+0xA1` | u8 | chapter, 0..`0x19` (the save note calls it the story step); the sub-step follows at `+0xA2` | confirmed |
| `+0x4AA` | s8 | player type; 0 is the player character, 4 is the second playable character (player type 4) | confirmed |
| `+0x42800` | u32 | play time in seconds | confirmed |

The full field map of a record is in [10-save-format.md](10-save-format.md). A record is a straight copy of the block `G+0x8C568..G+0xD2228`, so everything in that block is saved: money, health, items, the clock, weather, target time windows, car fuel and durability. Runtime state outside it is not: the map point list and the player's current floor (`G+0x834FF4`).

### How saving and loading run

The save image is built in a static 8 MB buffer at `0xBE5EF0` when the save screen opens. The request is queued on `CSaveData` and executed from the main loop, not from a worker: the code that would start the `CSysutil` thread is jumped over (confirmed). Writing therefore blocks rendering.

The write opens the file with `CREATE_ALWAYS`, which empties it at once, then issues one `WriteFile` for the whole buffer with no flush. A failure shows a message box, yet the menu still receives "success". The game never creates the `savedata` folder.

Loading has no integrity check: no checksum, magic number or version (confirmed). The expected size is a constant. For a shorter file the loader copies what is there and then zeroes one byte in every four from `size - 4` up, so the tail keeps stale data from the buffer. A larger file is copied in full and overflows the buffer into the globals after it.

### Config files

`config.cnf`, `configJ.cnf` and `configJex.cnf` are plain text read from the working directory: lines of `name=value`, parsed with `atol`, each line ending in a newline. `config.cnf` needs at least 15 values (13 key codes and sensitivities, one ignored, the language); the other two hold controller bindings (confirmed). There are no volume settings.

## 12. Key addresses

The table collects the singletons, functions, globals, tables and code places that the sections above rely on, sorted by address. "Kind" is `function` (entry point), `global`, `singleton` (the global that holds the object's pointer, or the static object itself), `vtable`, `table`, or `code` (a place inside a function). Before calling a function from a mod, check its first bytes: the table is valid for `DP.exe` 1.01b only.

| Address | Kind | Meaning | Status |
|---|---|---|---|
| `0x401440` | function | Render of a frame: camera matrices, main scene pass, post-processing, message 0x12, UI | confirmed |
| `0x4017C0` | function | Engine start-up: Direct3D and PhysX, singletons, worker threads, preload | confirmed |
| `0x401A70` | function | One tick: input, world update, render, Present | confirmed |
| `0x401F50` | function | Clock in microseconds for input polling and key repeat | confirmed |
| `0x402870` | function | Sends a message (object, id, argument) to the handler at obj+0x44 | confirmed |
| `0x4051F0` | singleton | CRdData accessor (resource manager, 0x38C bytes, 0x4BD8 slots of 0x30 bytes) | confirmed |
| `0x408310` | function | Type callback (create/destroy, slot, id): builds XMD/XPC/DSB objects, byte-swaps big-endian tables | confirmed |
| `0x408BD0` | function | Writes dp.sav (CREATE_ALWAYS, one WriteFile, no flush) | confirmed |
| `0x408C80` | function | Reads dp.sav; no integrity check, pads a short file, overflows on a long one | confirmed |
| `0x4094C0` | function | Queues a save or load request on CSaveData | confirmed |
| `0x409E90` | function | Angle normalisation with the NaN trap (jmp $ at 0x409EA6), 323 call sites | confirmed |
| `0x40B310` | function | Resource API: synchronous load by full path name | confirmed |
| `0x40B330` | function | Resource API: synchronous load by id | confirmed |
| `0x40B4C0` | function | Resource API: load by id (id, flags, async); marks slot state 1 or adds a reference | confirmed |
| `0x40B850` | function | Calls NxScene::simulate(min(delta, 1/15)) for queued scenes | confirmed |
| `0x40C630` | function | RouteThread body: NPC route search | confirmed |
| `0x40D2A0` | function | SetThread worker: cell queue and object queue, 1 ms per frame | confirmed |
| `0x410780` | function | Seat number to the seat node of a car model | confirmed |
| `0x411560` | function | Mouth of a character from its voice | confirmed |
| `0x414E50` | function | Puts a thing into one of a character's five slots | confirmed |
| `0x41A2E0` | function | Attack ray; fills the hit record and sends event 0x1C to the target | confirmed |
| `0x428870` | function | CDemoMovie::Play(id, ...), ret 0x14; redirects most ids to real-time scenes (table 0x428968) | confirmed |
| `0x42A4A0` | singleton | CAddon accessor: 128 override entries {root, id, path[0x80]} | confirmed |
| `0x42D010` | function | "No event is running" test: CEvent+0x44 & 0x40000, CEvent+0x34, bit 31 of 0x8A6074 | confirmed |
| `0x42E280` | function | Opcode 1Dh: puts an actor or a car somewhere | confirmed |
| `0x4323F0` | function | CEvent::RequestEvent: existence check and the "may an event start now" test | confirmed |
| `0x4332C0` | function | CEvent::CanSkip: all conditions for skipping a scripted scene | confirmed |
| `0x433B10` | function | The car of the event object, or the numbered one; may answer 0 | confirmed |
| `0x43B220` | function | Timed story events of the present minute | confirmed |
| `0x43C140` | function | CEvent::RunEvent(grp, dsbNo, eventId, a, b, flags), thiscall, ret 0x18; 95 call sites | confirmed |
| `0x43D270` | function | Reaction to a flag set by a script: side mission taken or done, game completed | confirmed |
| `0x4406A0` | function | Runs an area's setup / enter / exit event (ids 30000..30002) | confirmed |
| `0x440780` | function | Skip input for scripted scenes (button bit 0x10, or Enter in keyboard mode) | confirmed |
| `0x446890` | function | Event system init: PROJECT.DPB, flag and variable storage in CGame, SUBEVENT.PRM | confirmed |
| `0x4474F0` | function | CEvent::Update, once per gameplay frame (called at 0x5D33D7) | confirmed |
| `0x447B50` | function | Game opcode dispatcher (opcodes 0x02..0xCD, index 0x448120, table 0x447FBC) | confirmed |
| `0x44AD00` | function | Stores the logical rectangle and writes vertex constant c254 (g_vOffset2D) | confirmed |
| `0x44D520` | function | Weapon class of the held item to the weapon-ready state | confirmed |
| `0x452270` | function | First active target of flag bank 0x48 (current town destination) | confirmed |
| `0x4526D0` | function | CGame::SetChapter: chapter byte CGame+0x8C609 and derived episode +0x8C608 | confirmed |
| `0x4546F0` | function | Logical action bit to physical bit through CGame+0x82EB14..0x82EB30 | confirmed |
| `0x45A760` | function | Pushes one glyph quad into the batch (limit 0x300 quads); every glyph passes through it | confirmed |
| `0x45B370` | function | Mes_Open: opens a dialogue message (page timer, window style, speaker, voice), ret 0x18 | confirmed |
| `0x45B820` | function | Byte-string drawer behind the printf-style wrappers (cell = byte - 0x20) | confirmed |
| `0x45C9F0` | function | Mes_Draw: draws all 16-bit MES text, thiscall with 10 arguments, ret 0x28; 357 call sites | confirmed |
| `0x45F610` | function | Binds the text resources once (font atlas, icons, backgrounds, MES_ALL.MES) | confirmed |
| `0x4608C0` | function | Plays a sound at an object (sound, flags), ret 8 | confirmed |
| `0x46F360` | function | CSound per-frame update: fades, XACT DoWork, voices, listener | confirmed |
| `0x4703F0` | function | Game time to frames; divides by the clock's rate | confirmed |
| `0x470950` | function | SetTimeOfDay(h, m, flag): sets time, instant weather, NPC refresh, wipes CGame+0x8C610 | confirmed |
| `0x4709F0` | function | New day: weather profile, residents | confirmed |
| `0x470B10` | function | May the clock run now (reads only) | confirmed |
| `0x470B80` | function | Adds seconds to the clock; new day at most once | confirmed |
| `0x470C20` | function | Advances the clock once per field frame: accumulator += frameDelta * 3 * rate | confirmed |
| `0x472D00` | function | Applies the weather of a part of the day (slot 0..3, instant) with the override | confirmed |
| `0x47FDA0` | function | AI state dispatcher: state at npc+0x618 through vtbl[0x13C + 4*state] | confirmed |
| `0x4ABF90` | function | Registers an NPC in the 128-slot registry; returns -1 silently when full | confirmed |
| `0x4C75A0` | function | Picks a resident's active timetable slot (forced slot, day variant, rain) | confirmed |
| `0x4DBB20` | function | Timetable entry for a time of day; NULL for an empty block | confirmed |
| `0x4FEE60` | function | Is an action allowed (mask against CGame+0x8C5D0) | confirmed |
| `0x4FEF40` | function | Applies the requested motion of the player | confirmed |
| `0x503C60` | function | Reads input and starts player state transitions before the state handler | confirmed |
| `0x5091D0` | function | Action event 0x2D..0x7C to player state, with capability check | confirmed |
| `0x528F40` | function | Player state change: stores states, selects the camera mode, resets vibration | confirmed |
| `0x52DF70` | function | CPlayer constructor; sets bit 0x20000 of CGame+0x8C5CC | confirmed |
| `0x52EBC0` | function | Player event handler: 0 create, 1 per-frame update, 0x1C hit, 0x81 apply damage | confirmed |
| `0x537270` | function | Copies CCamera to the render camera; returns early in a cutscene | confirmed |
| `0x53B8B0` | function | Camera mode 2 (aiming); exact float compares at 0x53C192, 0x53C1A1, 0x53C3BC | confirmed |
| `0x541760` | function | Places a car: position and angles, no physics | confirmed |
| `0x544AB0` | function | CObjectCar message handler (5 = control, 6 = after physics) | confirmed |
| `0x54BFC0` | function | Car engine and tyre sound model | confirmed |
| `0x54DDB0` | function | Model number of a car (table 0x8A9CA0) | confirmed |
| `0x54E2E0` | function | Loads car parameters, fuel and durability from resource 0x39B3 | confirmed |
| `0x54F000` | function | Builds the collision boxes of a parked car | confirmed |
| `0x554900` | function | Builds the physics of the car the player takes | confirmed |
| `0x555B50` | function | Player car control: wheel torques times dt, fuel, damage | confirmed |
| `0x5577D0` | function | Car after the physics step: pose from the actor, speed +0x13E4, camera | confirmed |
| `0x558820` | function | Player car per-frame update: input, effects, engine sound, counters | confirmed |
| `0x58CB0D` | code | The only division by the frame delta (speed of wheeled items) | confirmed |
| `0x5B1120` | function | Draws an objective beacon (arrows from GOAL.XPC, "%d Yards") | confirmed |
| `0x5B1A00` | function | CObjectTarget: is the target's script flag set | confirmed |
| `0x5CA820` | function | List of collision hits of the calling thread (records of 0x28 bytes, polygon at +0, model at +0x24) | confirmed |
| `0x5CB640` | function | Reader of HOUSE_LIST.NOD (81 records of 0x50 bytes) for a building | confirmed |
| `0x5D26B0` | function | Field task of game mode 7: level change substates, per-frame clock, weather, NPC and streaming calls | confirmed |
| `0x5D4DE0` | function | 25-step level preparation run under the loading screen | confirmed |
| `0x5E1ED0` | function | Navigation node lookup with no bounds check (crash at 0x5E1F3D); FUN_005E19E0 is its twin | confirmed |
| `0x5E71A0` | function | Requests a map point list rebuild (sets bit 0x800 at 0x13936F8) | confirmed |
| `0x5E71B0` | function | Map point accessor: position and type of entry i | confirmed |
| `0x5E7620` | function | Object factory (type, spawn), thiscall on 0x143C078; type 1 player, 0x13 doll | confirmed |
| `0x5EBFC0` | function | State machine of a streamed resource cell, states 1..4 | confirmed |
| `0x5EDB20` | function | Map tile streamer, keeps at most four tiles loaded | confirmed |
| `0x5EFF20` | function | Rebuilds the map point list from the navigation table nodes | confirmed |
| `0x5F0A50` | function | Builds the object of one level node and stores its pointer by node number | confirmed |
| `0x5F1840` | function | Loads and shows numbered car N (thiscall on 0x143C078) | confirmed |
| `0x5F19B0` | function | Residency state machine: full model or low-detail package per object | confirmed |
| `0x5F2430` | function | Per-frame streaming tick around the camera's look-at point | confirmed |
| `0x5F5DF0` | code | HUD minimap task handler (not a function in Ghidra); 256-entry stack copy of the list | confirmed |
| `0x6584D0` | function | Pause map update: zoom, pan, cursor jump to objectives | confirmed |
| `0x659B40` | function | Pause map draw; 257-entry stack copy of the list | confirmed |
| `0x6ACAB0` | function | Builds the save image and header when the save screen opens | confirmed |
| `0x6AF0C0` | function | Path helper used before every fopen; unbounded copy into 268-byte buffers | confirmed |
| `0x6AF370` | function | Reads a loose file whole by path (path, size out, root), inflates if XZP1 | confirmed |
| `0x6AF5B0` | function | Zlib 1.2.1 inflate from a file in 0x10000-byte blocks, 0x20000 output room | confirmed |
| `0x6B0000` | function | Reads one archive record: seek to offset+0x104, XZP1 detect and inflate or raw read | confirmed |
| `0x6B0240` | function | Language redirect: id to the id for the current language | confirmed |
| `0x6B1310` | function | Resource dispatcher: directory to children, async to queue, sync to mailbox | confirmed |
| `0x6B2570` | function | CRdData init: allocates slots, sets callback, starts LoadThread, loads config, sets index tables | confirmed |
| `0x6B2A40` | function | Resource collector: frees slots whose reference count is zero | confirmed |
| `0x6B2BE0` | function | Motion by resource id (0 when not loaded) | confirmed |
| `0x6B33F0` | function | Single loader funnel: language redirect, add-on lookup, archive or loose read, type callback, slot publish | confirmed |
| `0x6B3C00` | function | Synchronous request: writes the mailbox and waits for the loader thread | confirmed |
| `0x6B3CB0` | function | Loader wait step: Sleep(pause/1000), then Sleep(16) if the queue is empty | confirmed |
| `0x6B4DE0` | function | LoadThread body: reads, unpacks and creates resources | confirmed |
| `0x6B5190` | function | XPC2 parser: descriptors, inflate to DDS, creates the textures | confirmed |
| `0x6B58D0` | function | Texture creation: D3DXCreateTextureFromFileInMemoryEx, size and mip count from the DDS header, managed pool | confirmed |
| `0x6B5AD0` | function | Render-target wrapper over CreateTexture, records size in the Reset registry | confirmed |
| `0x6B5DE0` | function | Binds a target or depth texture, sets viewport and logical rectangle to its size | confirmed |
| `0x6B62E0` | function | Camera: D3D projection and six CPU far-plane frusta by visibility class | confirmed |
| `0x6BE6E0` | function | Sets an object's model (model, textures, nodes, 0) | confirmed |
| `0x6BF550` | function | Advances an animator by the frame delta times its rate | confirmed |
| `0x6C0480` | function | Plays a motion given by pointer | confirmed |
| `0x6C2880` | function | Attaches a character to a model node (driver seat PM_SEAT_ML) | confirmed |
| `0x6C5AE0` | function | Registers an object in a list group and gives it a handle | confirmed |
| `0x6C5DA0` | function | Delete an object; deferred when called during the update phase | confirmed |
| `0x6C5FD0` | function | Handle to object pointer, thiscall on [0xBD7670], generation check | confirmed |
| `0x6C5FF0` | function | Per-frame object phases; builds the update list with the activation distance test | confirmed |
| `0x6C6298` | code | Operand of the activation threshold, 1000000.0 = 1000 units squared | confirmed |
| `0x6C7650` | function | Handle allocation; loops for ever when all 0xA00 slots are taken | confirmed |
| `0x6CC290` | function | Creates the Direct3D 9 device and sets the logical resolution | confirmed |
| `0x6CC569` | code | CreateDevice flags 0x44 (multithreaded, no FPU_PRESERVE) | confirmed |
| `0x6CC6D0` | function | Begin frame: BeginScene, state-cache reset, anisotropy 8 | confirmed |
| `0x6CC8D0` | function | End frame: EndScene and the only Present call (0x006CC9F5) | confirmed |
| `0x6CCEF0` | function | Device-lost loop: TestCooperativeLevel, release, Reset, recreate | confirmed |
| `0x6D1610` | function | Creates scene targets and loads G-buffer and light shader blobs | confirmed |
| `0x6D32E0` | function | Scene pass: culling, G-buffer, lights, shadows, reflections, colour, particles | confirmed |
| `0x6D57B0` | function | Sorts model parts into the 8 draw lists by class and LOD | confirmed |
| `0x6D69E0` | function | Depth, G-buffer, caster and receiver draw of a model | confirmed |
| `0x6D6E70` | function | Main colour draw of a model, layers 0..4 | confirmed |
| `0x6D8B50` | function | Planar reflection (mirror and water) | confirmed |
| `0x6D9480` | function | Three sun shadow cascades, 1024x1024 D16 | confirmed |
| `0x6DBE40` | function | Visibility-volume test of a draw item's box against an occluder volume | confirmed |
| `0x6DC930` | function | Light buffer: full-screen quad per 16 lights into scene+0x5F64 | confirmed |
| `0x6DD3C0` | function | LOD metric: distance / (model[+0x54] * 25.0) | confirmed |
| `0x6E20A0` | function | Shader blob loader {type, count, offsets[], bytecode} | confirmed |
| `0x6E3360` | function | CRdPrim quad draw in logical 1280x720 pixels | confirmed |
| `0x6E7F00` | function | Cull mode of a model part | confirmed |
| `0x6E8930` | function | Creates post-processing targets and loads post shader blobs | confirmed |
| `0x6E9460` | function | Post-processing pass order: downsample, luminance, bloom, depth of field, composite | confirmed |
| `0x6E9F60` | function | Final composite and tone-map quad | confirmed |
| `0x6EAB60` | function | Physics step of all scenes with the native pause gate | confirmed |
| `0x6EACE0` | function | Picks 1 to 4 substeps from the delta, sets scene timing, queues the scene | confirmed |
| `0x6F98C0` | function | Creates a character controller from the game's record, returns its slot (128 slots at world+0x67CD8) | confirmed |
| `0x6F9CE0` | function | Character controller: set position (slot, vector) | confirmed |
| `0x6F9D70` | function | Character controller: collision of its body on or off | confirmed |
| `0x6F9DC0` | function | Character controller: sweep by a displacement (slot, displacement, result, smallest distance), returns collision flags | confirmed |
| `0x6FE760` | function | Creates the controller manager (`NxCreateControllerManager`) | confirmed |
| `0x700650` | function | WinMain: Steam init, window, message loop, frame delta, calls the tick | confirmed |
| `0x700A1A` | code | Call of the clock in the main loop; the frame delta is computed after it | confirmed |
| `0x700B92` | code | Compare of the delta's fractional part with 0.5 before rounding up | confirmed |
| `0x701040` | function | Clock in seconds: QueryPerformanceCounter / frequency (x87 division) | confirmed |
| `0x709C40` | function | Builds the gameplay input record from joyGetPosEx or keyboard and mouse | confirmed |
| `0x70D9D0` | function | CEvCore::Update: timer, render overlay, all threads, process ages | confirmed |
| `0x70E0B0` | function | CEvCore test of a group flag (group, local number); set is 0x70E0E0, clear 0x70E110 | confirmed |
| `0x712A20` | function | CThread wrapper: the only CreateThread in the executable | confirmed |
| `0x720050` | function | Volume multiplier of a voice (handle, gain) | confirmed |
| `0x722B70` | function | Thread run loop: fetch a command header, execute, stop when the wait mask is set | confirmed |
| `0x722C60` | function | Base opcode dispatcher (opcodes 1..0x42, table 0x722F50) | confirmed |
| `0x72BA00` | function | CSdCore constructor: XACT3 engine, banks, X3DAudio set-up | confirmed |
| `0x72CB00` | function | Per-voice update; sends the 2x2 volume matrix every frame | confirmed |
| `0x770224` | vtable | CCharacter | confirmed |
| `0x7721EC` | vtable | Slot +0x10 of the CEvThreadEx vtable 0x7721DC, points to the game dispatcher | confirmed |
| `0x773F74` | vtable | CObjectCar, the physics-driven car (0x2008 bytes) | confirmed |
| `0x7767FC` | vtable | CPlayer (differs from CCharacter only in the destructor slot) | confirmed |
| `0x77D854` | vtable | CObjectTarget, the objective object (model 0x4A7) | confirmed |
| `0x88EF98` | global | Slope limit of the player's two character controllers, 0.695271 (cosine of 46 degrees) | confirmed |
| `0x8A4578` | global | Number of requests waiting in the SetThread object queue (4096 entries) | confirmed |
| `0x8A6070` | global | CDemo, the real-time scene player; bit 31 of the dword at +4 (0x8A6074) = active | confirmed |
| `0x8A6074` | global | Bit 31 = an engine-rendered story scene is running (delta rounded down) | confirmed |
| `0x8A7218` | global | CDemoMovie, the video player; bit 31 of +4 (0x8A721C) = active, +8 = movie id | confirmed |
| `0x8A971C` | global | Tick counter, +1 per tick | confirmed |
| `0x8A9758` | table | Player state handlers, 137 entries; 0x2D and 0x69..0x79 are null | confirmed |
| `0x8A9980` | table | Player state to camera mode | confirmed |
| `0x8A9BA4` | global | Handle of the player object (-1 after a full reload) | confirmed |
| `0x8A9BC8` | table | Camera mode handlers | confirmed |
| `0x8BF660` | table | Per-type table, 8 bytes per type: message handler and default list group | confirmed |
| `0x8CFE50` | table | Directory child lists (int16 ids, each list ends with -1) | confirmed |
| `0x8D8D78` | table | Resource index: 18,340 entries of 0x20 bytes, entry number = resource id | confirmed |
| `0x98FE88` | table | Hash table by full path (2,048 buckets), path to id | confirmed |
| `0x9B9748` | table | Hash table by base name (2,048 buckets), finds loaded resources by name | confirmed |
| `0x9BB748` | table | Language redirection table: 146 rows of 7 int16 ids (JP, EN, FR, GE, IT, SP, US) | confirmed |
| `0xBCEE68` | table | Tone-map pixel-shader blob, 32 variants | confirmed |
| `0xBD766C` | global | Copy of the frame delta taken at the start of the tick | confirmed |
| `0xBD7670` | singleton | CRdSceneDraw pointer (copy of 0x00BD9E68): the 3D scene and the object manager; phase code at +0x18E0 | confirmed |
| `0xBD9648` | global | Render camera: eye +4, target +0x14, up +0x24, field of view +0x54 | confirmed |
| `0xBD9E10` | singleton | CInput pointer (0xBD0 bytes, 7 slots of 0xCC) | confirmed |
| `0xBD9E58` | singleton | Pointer to CEvent, the game-side event manager (size 0x3B9C, getter FUN_00405360) | confirmed |
| `0xBD9E5C` | singleton | CRdPrim pointer (2D and quad renderer), size 0x24C | confirmed |
| `0xBD9E6C` | singleton | CRdPost pointer, size 0x250 | confirmed |
| `0xBD9FE8` | singleton | Pointer to CEvCore, the script interpreter core (size 0x13EC, getter FUN_00408960) | confirmed |
| `0xBDA000` | singleton | Pointer to CMessage, the text system (size 0x124D0); MES data pointer at +0x44 | confirmed |
| `0xBDA004` | singleton | CGame pointer (getter FUN_0040A320); zone triple at +0x834FE0/E4/E8, saved block +0x8C568..+0xD2228 | confirmed |
| `0xBDA0C8` | singleton | CPhysicsCore pointer (getter FUN_0040E470), time scale at +0x67CC8 | confirmed |
| `0xBDA0F4` | singleton | CWeather pointer: +0x1270 rain flag, +0x1271 day profile, +0x1272 type 0/1/2 | confirmed |
| `0xBDBCC0` | singleton | CSdMain, 128 voices of 0x50 bytes at +0x30 | confirmed |
| `0xBDBEE0` | table | CEvProcessEx[32], step 0x54: one running event each | confirmed |
| `0xBDC960` | table | CEvThreadEx[80], step 0xC4: script threads (cursor at +0x18, wait mask at +0x78) | confirmed |
| `0xBE06A0` | table | CEvDataEx[384], step 0x10: slots of loaded DSB files | confirmed |
| `0xBE1EA0` | singleton | CTimer pointer: +4 flags, +8 day, +0xC/+0x10/+0x14 time, +0x18 accumulator, +0x1C rate | confirmed |
| `0xBE1EA4` | singleton | CCamera pointer (0x1AC bytes; mode at +0x154) | confirmed |
| `0xBE1EA8` | singleton | CDoorManager pointer (8 bytes, getter FUN_004494F0) | confirmed |
| `0xBE5EF0` | global | Static save image buffer, 0x7A2620 bytes | confirmed |
| `0x138A760` | singleton | CNpcMain pointer: +0x114 registry of 128 NPCs, +0xD1C twelve timetables, +0xD4C NPC_LIST.PRM | confirmed |
| `0x14375F4` | singleton | CTargetManager, up to four extra beacons from scene nodes | confirmed |
| `0x1437A20` | table | Navigation table, one per world every 0x232C bytes: +8 node count, +0x18 nodes of 0x3C bytes | confirmed |
| `0x143C078` | singleton | Streaming manager (static, level data): object pointers by node number, cell lists at +0x2801C onward, map point count at +0x2E838 and entries at +0x2E83C; `this` of the object factory | confirmed |
| `0x1476978` | singleton | Pause menu object; map centre +0x8ED0/+0x8ED8, zoom +0x8EE0 | confirmed |
| `0x1480974` | global | Logical width (float, 1280); logical height is at 0x01480970 | confirmed |
| `0x1480984` | global | IDirect3DDevice9 pointer of the game | confirmed |
| `0x14811B8` | global | Renderer's camera block: view, +0x40 projection, +0x80 product, +0x100 eye, +0x110 direction | confirmed |
| `0x1481358` | table | Object handle table (CRdHandleUtil), 0xA00 slots, handle = generation << 16 or index | confirmed |
| `0x148BB70` | global | D3DPRESENT_PARAMETERS block (14 dwords) passed to Reset | confirmed |
| `0x148CA34` | singleton | CInput_Actuator pointer: vibration motor values that nothing reads | confirmed |
| `0x1493FA8` | global | The library object NxPhysicsSDK | confirmed |
| `0x14AFFE0` | global | Frame delta, float in units of 1/60 s, clamped to 8.0 | confirmed |

## 13. Open questions

These are the points the notes themselves leave unanswered. Nothing here was verified.

### Main loop, time, threads

- Does PhysX 2.8 advance its fixed step when `simulate(0.0)` is called? Not known statically.
- What the dword at `0x1393700` means (values 0, 1, 2, 0xC pause physics) and who writes the time scale `core+0x67CC8` in `FUN_0066F510`.
- The real meaning of the timing method passed to `setTiming` (assumed fixed) and whether `maxIter` limits the steps as described.
- What exactly sets the x87 precision of the main thread under DXVK or Windows compatibility modes; the 24-bit state is confirmed by one dump with the system d3d9.dll only.
- Whether `PhysXLoader.dll` creates worker threads of its own and how many.
- Which data actually collide when `SetThread` builds an object while the next frame updates the world; whether any object type built by `SetThread` issues a synchronous resource request (the shared mailbox race).
- Whether a `Present` waiting inside Direct3D blocks the loader thread's Direct3D calls (the cause of minute-long loads with DXVK plus a driver frame limit was not established).
- Whether animation events are re-triggered each tick on PC, and which sound cue is the brake sound that depends on ticks.

### Resources and formats

- Whether the Steam install has the `UPDATA_EU\_xx\...` folders on disk: the redirected-id branch reads only loose files, yet the same files are also physically inside DPSERIAL.001.
- Meaning of the fourth word of a MES record (width or metric), of the control words 0xFFEF..0xFFFD, and of the u16 at `+0x18` of an XPC descriptor (11 in costume packs, 0 in UI packs).
- Field semantics of XMD3, XAM2 and XCA1; the full XMD3 layout was not analysed.
- Format of the `UPDATA/SOUND` XSB/XWB banks (read by the game's own code in 0x98-byte records) and of PAM movies: no sample files were available.
- Whether the 39 DSB files with a version other than 11 are really never executed, and which events they are.
- The extra u32 present in 146 PRM files (zero in all samples).
- Whether changing the loader's `Sleep(16)` to `Sleep(1)` affects loading stability (the effect is a guess).
- `FUN_0045C9F0` (MES text drawing) does not decompile; its behaviour is known from assembly only.

### Rendering

- Where the bloom threshold comes from (`g_vBrightLim` c2, `g_fBrightPass` c3): the CPU does not set it in the downsample passes; probably fixed inside the pixel-shader bytecode.
- The exact meaning of the zone flag at scene `+0x6708` and why it switches the far plane between 1000 and 3000.
- Who creates the spot-shadow target at `light+0x18C`.
- The content of the 8-bit layer target `+0x60E8` and the purpose of the half-size "refraction" pass.
- Whether the capacities of the 8 draw lists (about 1023 to 2047 parts each; overflow is skipped silently) are reached in heavy scenes.
- What the overlay model drawn by `FUN_006D54F0` (scene `+0x643C`) is, and the order and meaning of the 5 colour layers of `FUN_006D6E70`.
- The Xbox 360 pixel-shader formula for the animated water texture that the port cut.
- Behaviour on drivers that cannot create depth formats as textures, and what happens when a target fails to recreate after Reset (the error is only logged).

### Player, input, camera

- What distinguishes weapon state X (camera 2) from X+1 (camera 0), and the roles of state 0x2C and of the variants 0x1C and 0x22, which the class table never produces.
- The names of weapon classes 1..11 (the item array has no name field found).
- The meaning of bit 1 of CGame+0x8C5EC (camera mode 0 or 1) and where it is set.
- Whether control can reach the null states 0x69..0x79 that FUN_005091D0 can return, and whether anything guards the null call.
- The original entry condition and direction rule of the sidestep states 9 and 0xA; the lock-on flag (+0x638 bit 0x10) and capability 0x2000 used for it are a guess taken from another mod.
- The layout of camera resource 0x39FD, and the unread tail of FUN_00537270 (mirror mode).
- Which stages have fixed camera areas, which of them use rails instead of an eye point, and how the console's rail camera moves.
- The exact meaning of the hit record fields +0x3C, +0x40, +0x46, +0x48, and whether a type 0x13 object stops the attack ray or collides with the world.
- Which motor of CInput_Actuator (+0x28, +0x2C) is the left and which the right.
- What sets bit 0 of player +0x638 (the 1.6 units of downward pull per frame), and whether that pull, being per frame, shows at high frame rates.
- Whether the console sets the player's two character controllers up with the same sizes (its PhysX is 2.6.0 and linked into the executable; not compared).

### World, NPCs, time, weather

- Where enemies in the "other world" scenes come from: the level data with their positions (`*.XNV`, `ROADWAY/*.LDP`) is not decoded; `ENCOUNT.PRM`, `ENM_AID.PRM` and `NPC_MOB.PRM` have no reference in the code.
- What sets bit 0 of `DAT_01476988`, the only case in which the per-minute NPC event 0x2B {3, hour, minute} is broadcast.
- Who writes the forced timetable slot (`CGame+0x9907E + id*0x78`) and the weather override triple `CGame+0xCFF34/38/3C` in the unmodified game; whether preset row 4 (snow?) is ever used.
- The table of zone names (the place prefix equals `CGame+0x834FE0`), its link to `HOUSE_LIST.NOD`, and the meaning of the third zone field `+0x834FE8`.
- How the 8x8 matrix of `HOUSE_LIST.NOD` is turned into the day or night look of a building; the consumers of `NPC_LIST.SRL` block formats, `PLACE.ROA`, `LOADPOS.ROA`, `SCREEN.PEA`, `PARKING.ROA` and of `FOG_TABLE.PRM`.
- Which objects carry the activation flags and the far-plane class bits in `obj+0x138`; which objects carry flag 4 for the frame-skip counter `obj+0x140`.
- Whether mirrors and water reflections reuse the main camera's visibility list (the suspected cause of props vanishing near mirrors).
- The meaning of the second argument of `FUN_005EBB90`, and whether `FUN_005EBB20` alone gives a teleport without pop-in. Door objects and `CDoorManager` were not analysed beyond their type ids.

### Events, scripts, text

- Who sets process state 2 in normal play (only the uncalled `FUN_0070FAD0` does), and how states 1 and 2 differ in `FUN_0070FC00`.
- The exact meaning of opcodes 0x0B / 0x0C / 0x0D (call with return or jump), of most game opcodes 0x87..0xCD, and of the sub-commands of 0x8F outside 1, 300, 500..0x1F8, 1001..1003 and 2000.
- Whether the DSB event record field `+0x14` really is a MES message id (not checked against `MES_ALL.MES`).
- The meaning of the columns of `SUBEVENT.PRM` and its link to the `sys_subevent` flags.
- Whether anything refers to the 39 DSB files of versions 4..10 (such an event would silently not start).
- Whether the state of running events is saved, or after a load only the area's setup/enter events and the resume event at `CGame+0xCED54` run (the notes guess the second).
- Text: the meaning of `w2 & 0x1F` and `(w2 >> 8) & 0x3F` in a MES record, of the counter at `0xBDBCD0`, and of the global at `0x885890` added to the x of text; the exact behaviour of the window task `0x45F170` (which buttons, auto page turn).
- How empty atlas cells and codes of 0x980 and above look on screen, and whether the 1184-pixel US atlas is really created at that height in Direct3D (the row offset it would cause is computed, not seen).

### Map, vehicles, saves, audio

- The size of the minimap rectangle (points 0 and 1 of `CARNAVI.XLY`), and so the distance at which an objective moves to its edge.
- The meaning of bits 1 and 2 of `G+0x8C5EC` (bit 1 multiplies the yard thresholds by ten and disables floors and `CTargetManager`; bit 2 preloads `GOAL.XPC`).
- The roles of map point types 0 to 3, 7, 42, 43 and 48, and the model-to-facility mapping of types 11 to 41, are not checked in the game.
- The positions of the story targets were never compared with the buildings; the destinations table rests on script text only, and ids 9 and 54 have no named place.
- The unit of the car speed `+0x13E4` and the world scale; whether shape 0 is a wheel in every car model.
- Whether PhysX 2.8 with a fixed step and one iteration really makes exactly one step per call, and what it does with the remaining time.
- Whether XACT3 rejects the 2×2 matrix on a 6- or 8-channel mix, and whether reverb presets reach XACT at all on PC.
- Which game events start an autosave (request mode 6), and what the save modes 0 to 5 of `FUN_004524C0` mean.

## Sources

Engine notes (Ukrainian, `docs/engine/`), each with its `NN_names.tsv` table of addresses where one exists:

- `01_main_loop_time_physics.md`
- `02_resources_formats.md`
- `03_rendering.md`
- `04_player_input_camera.md`
- `05_world_objects_ai_systems.md`
- `06_save_format_verified.md`
- `07_text_localization.md`
- `08_minimap_objectives.md`
- `09_events_scripts.md`
- `10_npc_time_weather.md`
- `11_vehicles_audio.md`
- `12_coop_second_player.md`
- `13_coop_online_sync.md`
- `14_destinations.md`

Analysis of the PC port's defects (`docs/pc_analysis/`):

- `00_summary.md`, `01_timing.md`, `02_saves_io_crashes.md`, `03_input_player.md`, `04_rendering.md`, `05_world_visibility.md`, `06_map_title_audio.md`, `07_localization.md`, `08_internal_resolution.md`, `09_output_resolution_cp3.md`, `10_hot_apply.md`

Crash and hang studies (`docs/crashes/`):

- `00_REPORT.md`, `01_timing_smoking.md`, `02_audio_pool.md`, `03_nan_spin_loops.md`, `04_loading_stalls.md`, `05_memory_oom.md`, `08_sidequest20_mumbling.md`, `09_brake_sound_surround.md`, `10_startup_audio_runtime.md`, `11_compat_mode_shims.md`, `12_partner_interior_crash.md`, `13_side_missions_menu_toolbox.md`

Newer condensed notes, which take precedence where they correct the older ones:

- `reference-ufx-engine-characters-missions.md`, `reference-ufx-engine-coop.md`, `reference-ufx-engine-graphics.md`

The mod's source comments:

- `sites.h` (every patched place with its expected bytes) and the header comments of the files in `mod/src/modules/`
