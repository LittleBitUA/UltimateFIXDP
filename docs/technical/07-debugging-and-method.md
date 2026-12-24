# 07. Debugging and method

The author of UltimateFIXDP cannot run the game: development happens on macOS, and the game ("Deadly Premonition: The Director's Cut", `DP.exe` 1.01b, 32-bit, image base 0x400000) runs only on players' Windows machines. Every problem is therefore solved from two kinds of material: the static picture (the disassembly of `DP.exe` and the mod's own source) and what a player sends back (a log, a minidump, a screenshot, a folder written by one of the mod's diagnostic tools). This document describes each tool the mod carries for that purpose, what its output looks like and how it is read, and then walks through six real problems from first report to fix. For each it says plainly whether the fix was confirmed in the game by the author's tester or not.

## Contents

1. [The working loop](#1-the-working-loop)
2. [The log](#2-the-log)
3. [The crash handler and minidumps](#3-the-crash-handler-and-minidumps)
4. [The hang watchdog](#4-the-hang-watchdog)
5. [The sampling profiler](#5-the-sampling-profiler)
6. [SafeMode and Bisect](#6-safemode-and-bisect)
7. [The traces: TraceResources, TraceCamera, TraceWater](#7-the-traces-traceresources-tracecamera-tracewater)
8. [DumpTextures](#8-dumptextures)
9. [FrameCapture (Numpad 0)](#9-framecapture-numpad-0)
10. [The draw scan (Numpad 3)](#10-the-draw-scan-numpad-3)
11. [Reading a minidump by hand](#11-reading-a-minidump-by-hand)
12. [Mapping a crash address in the stripped DLL to a function](#12-mapping-a-crash-address-in-the-stripped-dll-to-a-function)
13. [Case studies](#13-case-studies)
14. [What the cases have in common](#14-what-the-cases-have-in-common)
15. [Lessons since these cases](#15-lessons-since-these-cases)
16. [Sources in the code](#sources-in-the-code)

All files named below are written to the `UltimateFix\` folder next to `DP.exe`. All switches are keys of `UltimateFix.ini`; diagnostic ones are in the `[Debug]` section and are off by default unless stated.

## 1. The working loop

1. A player reports a problem and sends `ufx.log`, and a dump or screenshots if there are any.
2. The evidence is read against the disassembly of the game and the source of the mod.
3. If the evidence does not tell two possible causes apart, the next build gets a log line or a diagnostic tool that will. The project's lessons list says it directly: do not guess from screenshots, ask for the log; and add a log line that tells the cases apart before shipping a fix that cannot be tested on the development machine.
4. A numbered test build goes to a tester, who plays to the place and returns the new evidence.
5. A fix is called confirmed only when the tester says so. Anything else ships marked as unconfirmed.

Two rules from the same list shape step 2. First, check the version on the first line of the log: logs from older builds were sent twice. Second, suspect the mod first when a player reports something a clean game does not do. Two of the six cases below were caused by the mod's own earlier "fixes".

## 2. The log

`ufx.log` is written by `src/log.cpp`: one line per event, a local time stamp `[hh:mm:ss.mmm]`, one synchronous write per line, no levels. The log of the previous run is kept as `ufx-prev.log`, so a player who restarted after a crash still has the crashed run.

Every line starts with the name of the module that wrote it. The lines that matter most when reading a report:

| Line (beginning) | What it tells |
|---|---|
| `UltimateFIXDP <version> \| Steam \| <date> \| Windows … build …` | The first line (this form since 0.8.0). Which build really ran, on which edition of the game (`Steam`, `GOG` or `unsupported DP.exe`), when, and on which Windows; `(Wine or Proton)` is added when it is one. |
| `DP.exe 1.01b (Steam) recognised; large address aware: yes/no` | The game build is a supported one (`(GOG)` for the GOG release: the second copy of the mod runs); whether the process has 4 GB of address space. |
| `DP.exe is not a 1.01b build this version supports (Steam or GOG)…` | Every fix is off; nothing else in the log applies. |
| `DPfix found next to the game…` | The window and resolution features are left to DPfix for this run. |
| `config: SafeMode…`, `bisect: mask N…` | The run had fewer hooks than usual (section 6). |
| `…differs from DP.exe 1.01b…` | One patch found unexpected bytes and was skipped. Another mod may have patched the place. |
| `patch: the stub arena is full…` | Fixes installed after this point were skipped. |
| `experimental: lamp light distance … (ready), …` | The state of the `[Experimental]` section: each value, and whether its sites were `ready` (operands redirected), `hooked` (a stub written) or `not available` (document 09). |
| `scene camera: area node N …` | The player entered one of the stage's camera areas; the lines after it list the area's child nodes and what the mod did (document 09, section 4). |
| `text: corrections (textfix): N used, …` | How many guarded text corrections applied and why the others did not. |
| `mod update: <repo>: …`, `mods: … holds a file that is no game data…` | The mod library: release checks, refused archive entries, foreign files in a mod folder. |
| `lang: <code>.json in use, N lines` | A community translation of the interface is loaded. |
| `startup finished: N fixes active` | Start-up reached its end. A log without it stopped inside start-up. |
| `d3d: CreateDevice FAILED with …` | The game could not create its Direct3D device. |
| `memory: X MB of Y MB address space free, largest block Z MB` | Once a minute. Shows whether a crash late in a session was address space. `memory: running low` follows below 300 MB free or a largest block under 64 MB. |
| `session: N h; sound load requests in use…` | Once an hour: session length and a pool the game never checks for exhaustion. |
| `world build: N of 4096 object requests wait for SetThread…` | The thread that builds world objects is falling behind (case f). |
| `textures: …` | Texture loads summed per run of loads: how many of each kind, how long, the worst one and on which thread (case b). Also every applied override. |
| `display: the device is being reset, try N…` | The game is inside its device recovery loop; includes the reference count left on the back buffer (case c). |
| `stability: an angle was not a number (NaN) in the call from XXXXXXXX…` | The NaN trap guard caught what would have been a silent freeze, and names the caller. |
| `resource guard: … did not unpack…` | A packed game resource failed to read. |
| `crash guards: …` | A guard refused a lookup that would have crashed. |
| `crash: …`, `hang: …`, `profile: …` | Sections 3, 4 and 5. |

A module that could flood the log limits itself: once, or the first few times and then every Nth, or a fixed budget per run.

The F10 menu has two buttons for the player (`modules/diagnostics.cpp`): one opens the folder, the other writes `ufx_report.txt`. The report holds the version, the environment (Windows version, Wine if present, which Direct3D 9 library is in use, which known wrapper files lie next to the game, output size, session length), every patch site of `sites.h` marked `patched` or `original` by comparing memory with the expected bytes, every hooked import, and the ini without comments. It names no user, computer or folder. The log does contain the game folder path.

## 3. The crash handler and minidumps

`modules/crash_handler.cpp`, on with `[Debug] CrashDump=1` (the default). It installs an unhandled-exception filter: a function Windows calls when an exception reaches the top of a thread with nobody handling it. The game or its runtime may install a filter of its own later; the mod hooks the import of `SetUnhandledExceptionFilter` so that its filter stays first and the game's is remembered and called afterwards. The handler changes no game behaviour: after reporting, the exception goes on to the game's filter or to Windows.

A crash writes these lines:

```
crash: access violation (C0000005) at 005E1A3C (DP.exe+1E1A3C), thread 1234
crash: read of address 0FFF0010
crash: eax … ebx … ecx … edx … esi … edi … ebp … esp …
crash: stack <the first 16 words at esp>
crash: minidump written: …\UltimateFix\crash_YYYYMMDD_HHMMSS.dmp
```

(The numbers in this example are illustrative, except the address, which is the one of case d.)

How to read them:

- **Module and offset.** `DP.exe+1E1A3C` is the faulting instruction as an offset from the start of the module. For the game the virtual address is 0x400000 plus the offset. An address inside `X3DAudio1_7.dll` means the crash is in the mod's own code (section 12). Any other module (a video driver, PhysX, a system DLL) means the game or the mod handed it something bad, and the stack tells who called.
- **Read, write or execute, and the address.** A read of a small address is a NULL pointer plus a field offset. A read far outside any table is an index out of bounds. An execute at a data address is a call through a freed object.
- **Registers and stack.** Together with the disassembly at the faulting address they give the values of the function's arguments.
- **Known addresses.** Two addresses known from another project (CrashFix) for the navigation table crash class, 0x5E1F3D and 0x47F1CB, are labelled in the log.

The minidump is written with `MiniDumpWriteDump` from `dbghelp.dll`, with three flags: data segments of all modules, memory indirectly referenced from the stacks, and thread information. Data segments matter here because the game keeps its state in global variables, and with them in the dump a global can be read at its known address.

A stack overflow leaves the faulting thread too little stack to write a report. For that exception code the filter hands the exception pointers to the watchdog thread, which writes the report and the dump while the faulting thread waits. `dbghelp.dll` is loaded when the watchdog thread starts, not at the moment of a crash.

## 4. The hang watchdog

A frozen game writes no crash report. The watchdog thread in the same file detects a freeze by a heartbeat: the Present hook calls `HangBeat()` on every presented frame, which stores the time.

Every 500 ms the watchdog compares the time with the last beat. A report is made when:

- no picture was presented for more than 8 seconds,
- the game window is the foreground window (Alt+Tab or a minimised game is not a freeze),
- the watchdog is "armed": after a report it arms again only once frames have come less than 2 seconds apart,
- fewer than three reports were made in this run.

The report suspends the thread that owns the game window only long enough to copy its registers and up to 512 words of its stack, and resumes it before anything is written. While the thread stands, the watchdog makes no call that could wait for a lock the frozen thread may hold, so a long but passing stall can never be turned into a lasting one. Then:

```
hang: no picture for 8 s; the picture thread N stands at XXXXXXXX (module+offset)
hang: eax … esp …
hang: game addresses on the stack XXXXXXXX XXXXXXXX …
hang: other modules on the stack d3d9.dll+… …
hang: minidump written: …\hang_YYYYMMDD_HHMMSS.dmp (thread N)
```

"Game addresses on the stack" are stack words that look like return addresses: they point into the code section of `DP.exe` (0x401000 to 0x76DF83) directly after a call instruction. Up to 24 are listed, most recent first. This is a heuristic, not a real stack walk: a stale word left on the stack by an earlier call can appear in the list. Read with the disassembly, the list still names the function that is looping and its callers. "Other modules on the stack" tells what the game is waiting for: a driver, PhysX, Windows.

## 5. The sampling profiler

Also in `crash_handler.cpp`. A sampling profiler stops a thread at regular moments and notes where it stands; places that show up often are where the time goes.

- **Start by hand:** Ctrl+F9 with the game in front.
- **Start by itself:** with `[Debug] AutoProfile=1` (the default), after 300 slow frames in a row. Slow means over 20 ms (over 40 ms in the 30 frames/s pacing mode) and under 120 ms. At most twice per run.

For 10 seconds the picture thread is suspended about every 2 ms and its instruction pointer is recorded (up to 6000 samples). For a sample outside the game's code, the first game return address found on the stack is recorded as the caller. The log then gets:

- `profile: module <name> NN.N%`: the share per module, largest first;
- `profile: game code where the time is spent`: the 20 busiest blocks of 128 bytes of `DP.exe`, as address ranges with their share;
- `profile: game code that called into other modules (driver, PhysX, Windows)`: the same for the callers of time spent elsewhere;
- a closing line with the number of samples and the share inside the game code.

The address ranges are looked up in the disassembly. The README credits this tool with one finding: the game asks Windows about a WinMM gamepad on every frame even when none is connected, and on some systems that call takes milliseconds. The resulting fix (the missing pad is polled on a worker thread) was confirmed in the game by the author's tester.

## 6. SafeMode and Bisect

Both answer the question "is it the mod, and which part?" without a new build.

**`[Debug] SafeMode=1`** starts the game with fewer hooks: no free camera, physics hooks, player bridge, alternate 3D, waypoint, residents map, icon index fix, effect fix, ambient occlusion, blur look or resource guard, and with the frame limit, filters and FPS panels off. Everything else stays, including the watchdog and the profiler. The ini file is not changed. Its comment gives the use: turn it on after an update that crashes, and if the crash is gone, turn features back one by one.

**`[Debug] Bisect=<mask>`** leaves whole hook groups out for one run. The value is a sum of bits:

| Bit | Group left out |
|---|---|
| 1 | Stability fixes |
| 2 | World distance and world extras |
| 4 | Building list fix |
| 8 | Game files, textures and mods |
| 16 | Alternate 3D |
| 32 | Crash guards and resource guard |
| 64 | Physics hooks |
| 128 | Save guard |
| 256 | Map |
| 512 | The player bridge |

The log line `bisect: mask N…` confirms what was applied. A tester halves the mask until the problem follows one bit. The key is not in the default ini template; it is added by hand. Bisect was introduced in 0.7.14, after case f.

## 7. The traces: TraceResources, TraceCamera, TraceWater

A trace changes nothing in the game and writes what it sees to the log.

**`TraceResources=1`** (`d3d/trace.cpp`). Logs the device creation parameters and every render target, depth surface and non-ordinary texture the game creates, every distinct viewport and every distinct `StretchRect`, each with the address in `DP.exe` the call came from. Ordinary textures are only counted. The budget is 900 lines. This trace is how the scene buffers and their creators were mapped; the caller addresses are the way from "a 512x512 depth texture" to the function that makes it.

**`TraceCamera=1`** (`modules/camera_trace.cpp`). Logs changes of the camera mode, changes of the player state with the player position, scripted camera requests, sudden jumps of the render camera within one frame, the cutscene flag with each of these, and once a second while driving what the game sees from the pad. Numpad 2 writes a "camera mark" line with the whole camera at that moment, so the tester can mark the instant something goes wrong. The budget is 600 lines; every line is a synchronous write on the game thread, which is why it is off by default. It only reads memory; its one game call is an object lookup the camera code itself makes every frame. A related key, `TraceStates=1`, logs every change of the player state (`modules/combat_strafe.cpp`).

With the trace on, the scene camera code also reports every camera area the player enters (`scene camera:` lines with the area's node, its child nodes with kind, type, position and record bytes), whether or not `[World] SceneCameras` is on. That is the log to ask for when a place is suspected of having a console camera the mod does not show, or shows wrongly.

**`CharacterWatch`** (`modules/char_watch.cpp`, a `[Debug]` key, read-only). Labels every character near the camera with its name or number, kind and position, writes a full list to the log when switched on and on Numpad 5, and logs a line whenever a character moves in a way people do not: far in one frame, or steadily upwards while hardly moving over the ground. Made for reports of residents that float or sink. Shipped in 0.8.0 without a check in the game.

**`TraceWater=1`** (`d3d/trace.cpp`). The name is historical: it began as the water diagnostic and grew into the switch for the draw-level tools. With it on:

- each distinct water draw goes to the log once (bound textures, shader constants in thousandths, the shader's bytecode address), as do the game's water records and which reflection passes a frame runs;
- draws that belong to the prologue smoke are explained once each in their own text files;
- Numpad 3 starts the draw scan (section 10);
- Numpad 1 switches the `WaterTest` experiment so the same view can be compared.

The key is not in the default template. The river fix that came out of the water part was confirmed in the game by the author's tester.

## 8. DumpTextures

`[Debug] DumpTextures=1` (`modules/texture_override.cpp`). The game creates every texture through one D3DX function, which the mod hooks. With the switch on, the original data of every texture the game loads is written to `UltimateFix\textures\dump\<hash>.dds`, once each, up to 100000 files. Cube maps are dumped too, though they cannot be replaced.

The file name is the 8-digit hexadecimal SuperFastHash of the data, the same hash a replacement is looked up by (compatible with packs made for DPfix and ZachFix). So the tool answers two questions at once: "what does the texture I see look like as a file" and "under what name must a replacement be saved". The folder should be deleted afterwards.

One lesson is attached to it. A hash that looks unique to one scene may belong to a generic texture used all over the game: look at where else it loads before replacing it everywhere. The log's `textures: override <hash> applied` lines show that (case e).

## 9. FrameCapture (Numpad 0)

`[Debug] FrameCapture=1` (`d3d/trace.cpp`). The ini comment calls it "a tool like RenderDoc for this Direct3D 9 game": the player cannot be asked to install and drive a graphics debugger, but can press one key.

Numpad 0 (with the game in front and the F10 menu closed) arms the capture. The frame from the next Present to the one after it is written, draw by draw, into `UltimateFix\capture_<date>_<time>\`. A capture takes some seconds. The folder holds:

| File | Content |
|---|---|
| `frame.txt` | One line per draw call, in order (up to 4000). |
| `vs_<pointer>.txt`, `ps_<pointer>.txt` | The disassembly of every vertex and pixel shader used, once each (through `D3DXDisassembleShader`). |
| `tex_<pointer>.png` | Every 2D texture bound to a draw, up to 1024 pixels on a side, once each (up to 400). |
| `frame.png` | The finished back buffer of the captured frame. |

One line of `frame.txt` holds: the draw's number; its kind; **the address in `DP.exe` the draw call came from**; primitive type and count; the vertex and pixel shader objects and the address of the pixel shader's bytecode; the render target with its size and format; the render states for depth test, depth write, blending with source and destination factors, alpha test and its reference, colour write mask and culling; and the textures of stages s0 to s7 with a short description of each.

The pointers in the line are the file names of the shader and texture files, so a draw can be followed to its shader text and its pictures. The caller address is the bridge back to the disassembly: it names the function of the game that issued the draw. The bytecode address does the same for shaders that are stored inside the executable.

The notes record that the tester used the tool successfully on 2026-11-23, and that the comparison of such a capture with captures of the Xbox 360 build is what the smoke work was read from. As a shipped feature it is listed as not separately confirmed.

## 10. The draw scan (Numpad 3)

Needs `[Debug] TraceWater=1`. The scan answers a question a capture cannot: "which of the thousand draws of this frame makes that black shape?" It does so by experiment.

**How it works.**

1. The tester stands still with the suspect thing in the middle of the screen and presses Numpad 3. Standing still keeps the picture the same from frame to frame.
2. The first frame is a survey: the game's draws are sorted into groups. A group is all draws with the same caller address in `DP.exe`, the same pixel shader and the same textures in stages 0 and 1. A smoke made of many particles is one group. The mod's own drawing is not counted. Up to 4096 groups.
3. From then on each frame leaves out one whole group. At Present, before the mod's own filters, the middle 64x64 pixels of the back buffer are read back and their brightness is computed: the average of R+G+B per pixel, 0 to 765.
4. Every eighth frame leaves out nothing and feeds a running baseline.
5. For each group the scan stores its gain: brightness without the group minus the baseline.
6. Numpad 3 again stops the scan early. A notice box shows the progress.

**What it writes.**

- `hunt: scan started: N draws of the game in the frame, M groups…`
- `hunt: middle brightness B (0..765) with every draw`, and the picture as measured is saved as `hunt_frame.png`.
- During the scan, a line for every group whose absence brightens the middle by 12 or more.
- At the end, `hunt: scan done over M groups…`, then two ranked lists.
- For the three strongest groups of the first list, one frame each is spent on an explanation: `hunt_<caller>_<shader>.txt` (the draw's shaders, constants, vertex layout, first vertices) and `hunt_<caller>_<shader>_s0.png` to `_s3.png` (its textures).

**How to read the "brighter" and "darker" lists.** Each line has the form:

```
hunt: brighter 1: 85 without 19 draws from 006D7B53, shader …, s0 … s1 … (first: 19 primitives): s0 <description> | s1 … | s2 … | s3 …
```

(The numbers are illustrative.) The number after the rank is the gain.

- **"brighter N"** lists the ten groups whose removal makes the middle brightest, whatever the size of the effect. A group high on this list is something that darkens the middle when it is drawn. When hunting a black shape, these are the suspects. Look at the caller address, at the number of draws and primitives, and at the saved textures: a handful of triangles with a tiny plain texture is a very different suspect from a full-screen pass.
- **"darker N"** lists the five groups whose removal makes the middle darkest. These are the things that light the middle: the scenery itself, the composite pass. The source comment gives their purpose: they show that the measuring works. If removing the pass that puts the scene on the screen did not darken the middle, the brightness read-back failed or the tester was not looking at what was assumed.
- A gain near zero for every group means the dark thing is not a single draw group. It may be several groups that each hide the same background, or a post-processing step.
- If the brightness could not be read at all, the log says so and the end notice asks for the log.

As with FrameCapture: used successfully by the tester (case e), not separately confirmed as a shipped feature.

## 11. Reading a minidump by hand

The development machine has no Windows debugger attached to a running game, so dumps are read as files, with the disassembly of `DP.exe` beside them. A minidump is a container of streams: the list of threads with their saved registers and the location of their stack memory, the list of loaded modules with their base addresses, an exception stream for a crash dump, and a list of memory ranges with their bytes.

What is taken from a dump, in the order it is usually needed:

1. **The faulting thread's registers.** The same values as in the `crash:` lines; for a hang dump, the thread named in the `hang:` line.
2. **The module list.** Base addresses turn an absolute address into module plus offset, for the mod's DLL as well as for drivers.
3. **The stack memory of that thread.** Walked by hand: words that point just after a call instruction in the game's code are return addresses; the words between them are arguments and locals of the frames. Which word is which follows from the disassembly of each function (how much stack it reserves, what it pushes). In case c this is how a function's result, an HRESULT, was read from a local variable of the looping function.
4. **Global variables.** The dumps include the data segments of the modules, so a game global can be read at its fixed address. In case f the count of a request queue and a flag were read this way.
5. **Memory referenced from the stack.** Objects that registers and stack words point to are often included as well, which lets a pointer be followed one step.

One practical trick is recorded in the notes: when the stream offsets of a dump look wrong, a thread's stack can still be found by searching the file for a return address that is known to be on it.

Before trusting a dump, check that it belongs to the build in question: the log of the same run names the version, and the dump's file name carries the time.

## 12. Mapping a crash address in the stripped DLL to a function

The released DLL is linked with `-s`: it has no symbols. A crash inside the mod's own code is therefore logged only as `X3DAudio1_7.dll+<offset>`. The offset is an RVA (relative virtual address): the distance from the start of the module, independent of where Windows loaded it.

The method, from the build notes:

1. Take the same objects the release was built from (the version the player ran is on the first line of the log).
2. Link them again without `-s`, into another file. The release file is not replaced.
3. In the unstripped file, find the function whose range contains the RVA.

One pitfall is noted: the image base of the two files differs with the output name, so absolute addresses must not be compared. Only the RVA carries over.

The notes give the method in those words and no more; they do not name a particular tool for step 3. The Makefile compiles and links all sources in one command, so in practice "the same objects" means the same sources and flags.

## 13. Case studies

Each case follows the same outline: what the player saw, what the evidence showed, the cause, the fix, and how it was or was not confirmed.

### (a) Issue #3: crash on leaving the hotel window peek

**What the player saw.** With version 0.7.17 the game crashed when the player left the scene in which the character looks through a window of the hotel.

**What the evidence showed.** The crash address was inside the mod's own DLL, not in `DP.exe`. The DLL was relinked with symbols (section 12) and the RVA of the crash fell into `WaypointFrame`, the function the Present hook calls once per frame to draw the waypoint. That function reads the player's position from the player object.

**The cause.** A stale pointer. The mod remembers the player object from the game's last player update and considers the world "active" if that update happened within the last 300 ms. Leaving the peek reloads the level, which frees the player object, while its last update was still "a moment ago". The next Present read the position from freed memory.

**The fix.** `PlayerObjectNow()` in `modules/combat_strafe.cpp` is the one place that hands the pointer to code running between the game's updates. It now looks at the memory before giving the pointer out: the address must be mapped, committed and readable over all the fields the mod reads (checked with `VirtualQuery`), and the object must still begin with a pointer to a virtual table inside the read-only data of `DP.exe`. Otherwise it returns 0 and the callers do nothing for that frame.

**Confirmation.** Released in 0.7.18. Confirmed in the game by the author's tester on the reporter's save: no crash after the window peek.

### (b) Issue #3: loading screens several times longer

**What the player saw.** In the same report: loading screens took much longer with the mod than without it.

**What the evidence showed.** The `textures:` lines of the player's log, which sum up each run of texture loads by kind and time. On a 60 Hz screen, 11.3 of the 13 seconds of one loading screen were spent in loads of the kind "mipmaps made by D3DX": about three frames per texture.

**The cause.** The mod's own `GenerateMips` feature. Mipmaps are the chain of smaller copies of a texture used at a distance; world textures the game stores without them shimmer far away, so the mod asked D3DX to build "all levels" at load. D3DX did that level by level through the Direct3D device. The game's device is shared between threads, and the loader thread's calls waited each time the picture thread sat in Present waiting for the screen's refresh.

**The fix.** `src/mipgen.h` builds the whole chain in memory, without the video card: it decodes the top level, averages 2x2 blocks, and packs each level again (DXT1, DXT3, DXT5 and plain 32-bit). The texture is then handed to D3DX once, as if the file had come with its levels. For other formats the old way remains, and the log says so. The header has no Windows or runtime dependencies, so `tests/mipgen_test.cpp` runs it on the host against real game textures: it rebuilds a chain and compares level 1 with the 2x2 average of the decoded top level. That test is not part of `make test`, because it needs game files.

**Confirmation.** Released in 0.7.18. Confirmed in the game by the author's tester: 244 textures in 1.7 s instead of 11.3 s on the reporter's save, and the pause map showed all its tiles in the first frame.

### (c) Issue #7: hang after the device was lost

**What the player saw.** After the Direct3D device was lost (locking the Windows session is one way to cause that), the game never came back. The FPS panel of the mod was on.

**What the evidence showed.** A hang dump. The picture thread stood inside the game's device recovery routine, FUN_006CCEF0. That routine tests whether the device can be reset, calls `Reset`, and when `Reset` fails, tries again every 50 ms for ever, without a word to the player. The result of `Reset` was read from the thread's stack in the minidump: 0x8876086C, which is D3DERR_INVALIDCALL.

**The cause.** A Direct3D 9 device refuses `Reset` while any object created on it in the default pool, or any query, is still alive. The mod's `PreResetHook` (`modules/display.cpp`) exists to release everything of the mod's before the game calls `Reset`. An audit of everything the mod creates on the device found one thing the hook left alone: the GPU timing queries of the FPS panels in `ui/overlay.cpp`. They were never released. The project notes mark this as the likely cause, not a proven one: it is the only leftover the audit found, and it matches the report that the panel was on.

**The fix.** The queries are released in `ui::ReleasePostResources()` with everything else and made again at the next measurement. `PreResetHook` now also counts the tries and logs the first, the twentieth and every two-hundredth, with the number of references left on the back buffer after the game and the mod let go of theirs. A number above zero means somebody still holds one and the `Reset` will be refused, so the next such hang would name itself in the log.

**Confirmation.** Released in 0.7.19. The author's tester confirmed in the game that the device comes back after Win+L with the FPS panel on. Whether that was the reporter's exact situation is not known.

### (d) Issue #11: crash at DP.exe+1E1A3C after a long session

**What the player saw.** A crash after a long play session.

**What the evidence showed.** The crash line: an access violation at `DP.exe+1E1A3C`, virtual address 0x5E1A3C. That is inside FUN_005E19E0, a navigation table function: given a node index it writes the node's position to an output buffer (a `thiscall` with two stack arguments, 53 callers). The dump showed the caller, NPC code in FUN_004D89C0, and the index it asked for: FFFFh. The function reads the node at that index with no bounds check and so read far outside the table.

**The cause.** A bug of the game. The same class was already known: a sibling function, FUN_005E1ED0, crashes at 0x5E1F3D when an NPC is sent to a node that does not exist, and the mod had guarded it since earlier versions. FUN_005E19E0 is the same lookup without a result value and had been left unguarded. The notes call the cause certain from the dump.

**The fix.** `kSiteNavPosLookup` in `src/sites.h` describes the first six bytes of the function (`cmp byte [ecx+4],0 / je …`). `BuildNavPosGuard` in `src/stubs.h` builds a stub that repeats that test, then compares the index with the table's count at `[ecx+8]`. An index in range goes on into the original function, as do the two sentinel values the function itself knows (7FFFFEh and 7FFFF7h). Any other index zeroes the four output values and returns with the function's own `ret 8`. `InstallCrashGuards()` in `modules/crash_guards.cpp` installs it with `PatchJump` and logs `crash guards: navigation position lookup guarded`. The site is in `kAllSites` and the stub is checked by the host test.

**Confirmation.** Released in 0.7.19. Not confirmed in the game: the crash came after a long session and was not reproduced, so the guard is verified only by the byte check and the stub test.

### (e) The prologue smoke and the black shape behind the door

**What the player saw.** In the prologue the PC version shows a solid black blob in a doorway where the Xbox 360 version shows dark, wispy, see-through smoke.

**What the evidence showed.** This took several rounds, and the dead ends are recorded in the notes because they cost the most time. Skipping the G-buffer draw of the smoke volume changed nothing visible. A special-material slot table turned out to be for something else. A manual bisection by halving the frame's draws failed, because no half removed the dark area fully. Frame captures then showed what the smoke is: a skinned model of sheets, drawn blended from 0x6D7B53 with the lit particle shader, with a 256x128 DXT3 texture whose colour is entirely black and whose alpha holds the cloud. The console multiplies the sheet by a mask at a second set of texture coordinates; the PC port draws them separately, so the sheets add up to solid black with the sheet's straight rim showing.

With the sheet repaired, a black wedge remained. The draw scan found it. With the tester standing still in front of the door, the "brighter" list named a group of 19 triangles: a mesh with a plain black 8x8 DXT1 texture, drawn blended after the smoke. On the console the dense smoke hides it; with thinner smoke it stands out.

**The cause.** A defect of the port in two parts: the mask multiplication is missing, and a black helper mesh behind the door is no longer hidden.

**The fix.** All in `modules/texture_override.cpp`, at the texture load.

- When the game loads the smoke sheet (hash d7a18744), the mod hands it a 32-bit texture of its own instead, built from the game's alpha and four settings: density, curve, edge fade and grey level. The values shipped as defaults were picked by the tester by eye in the game.
- Every plain black 8x8 DXT1 texture is made again with an adjustable opacity, but only while the game holds the prologue's smoke sheet. The mod keeps one reference to each sheet it made; a reference count above that means the game still holds it. The check runs twice a second and logs `the game holds / let go of the prologue's smoke sheet`.
- A community texture by Darkanioid1997 (hash c8c48237), shipped in the bundled "Fix" mod with his permission, adds the grey wisps. It later turned out that the game loads this small black texture in many levels: one reporter's log showed the override applied 13 times around the town, and two later issues about wrong textures are suspected results. That link is a guess. Since 0.7.19 the override for that hash is applied only while the smoke sheet is held.

An earlier attempt at a shader-level fix (`[Debug] SmokeFix`) remains in `d3d/trace.cpp`, off and marked unfinished.

**Confirmation.** The smoke fix and its prologue-only limit were confirmed in the game by the author's tester in 0.7.17; the tester's log showed "holds" on entering the prologue and "let go" on leaving. Two points are not confirmed: the prologue was not checked again after the 0.7.19 change to the c8c48237 rule, and that rule relies on the game loading the smoke sheet shortly before the other texture, an order seen in two players' logs. If the order ever differs, the wisps are lost and the log line `override c8c48237 (the prologue's smoke) left out here` tells.

### (f) "All buildings gone" (fixed in 0.7.14)

**What the player saw.** With version 0.7.13 the open-world town had no buildings. Related reports described a freeze while driving. The tester found that a clean game showed the buildings with the same save, and no version of the mod did.

**What the evidence showed.** The first theory was built by comparing the reporter's save with a good one at the same point of the game: a field holding world streaming bits differed. A fix was built on that theory in a local test build. It was wrong and was removed.

The evidence that settled it was a player's hang dump. The game has a thread, SetThread, that builds the objects of the open world (buildings among them) from a queue of 4096 requests at 0x894570, whose count is at 0x8A4578. It builds only while a "go" flag at 0x894560 is set. In the dump the count read 4096 of 4096 and the flag read 0. The main thread was spinning for ever looking for a free cell in a full queue.

**The cause.** The mod itself. Since 0.7.1 the `SerialSetThread` fix replaced the call at 0x401C9D, where the main thread wakes SetThread, with a stub that wakes the thread and then waits until it has finished its turn, so that world objects are never built while the next frame is updating the world. To wait, the stub called the game's own wait function, FUN_0040CC60. That function clears the "go" flag before it waits. Called right after the wake, it cleared the flag before the thread had looked at it. So nothing was built unless the thread happened to run first; the queue grew; the town stayed empty; and at 4096 entries the main thread hung.

**The fix.** `SetThreadSerialStub` in `modules/stability.cpp` now leaves the flag set while it waits for the thread's "done" event and clears it only afterwards. Two diagnostics came with the fix: `modules/world_stream.cpp` reads the queue count every frame and logs `world build: N of 4096 object requests wait for SetThread…` when 256 or more wait, and `[Debug] Bisect` was added so that a tester can leave hook groups out without a new build.

**Confirmation.** Released in 0.7.14. Confirmed in the game by the author's tester on the reporter's save.

## 14. What the cases have in common

- **The evidence that settled each case was specific.** A number read from a dump (c, d, f), a timing line in the log (b), a symbolised address (a), a ranked list from an experiment run on the player's machine (e). The wrong turns, the streaming-bits theory in f and the early smoke theories in e, were built on indirect comparison.
- **Two of six were the mod's own doing** (b and f), a third was a leftover of the mod's (c), and a fourth a crash in the mod's code (a). "Suspect the mod first" is a statistical observation here.
- **Every fix left a diagnostic behind.** The reset counter, the queue line, the load summary, the validated pointer, the "left out here" line. The next report of the same kind should be answerable from the log alone.
- **Confirmation is stated, not assumed.** Four of the six fixes were confirmed in the game by the author's tester. Case d was not. Case e was, with two later points that were not.

## 15. Lessons since these cases

The six cases end with 0.7.19. What later work taught, mostly by getting it wrong first; the details are in the documents named.

### Finding the cause

- **Lay all logs of an issue side by side before any theory.** Look for the line that is in every affected session and in no clean one. Issue #33 took four releases on guesses from screenshots, and that comparison then found the cause (the saved state block, [05, section 1](05-fixes-graphics.md)). For a drawing fault the first log does not explain, ask for a frame capture at once.
- **Ask for the off-switch test with the fix, not after it.** `Feature=0` costs the reporter a minute and decides whether the mod is involved. When something breaks only with the mod, halve the options before reading code: the black videos were found that way in minutes.
- **A branch taken for the right one must be shown to run.** The first steady shadows hooked one of two calls and it was the wrong one ([05, section 8.6](05-fixes-graphics.md)). Hook every branch, or log which one runs.
- **A refusal must say why.** The next version of the same option turned every real call down because the game's projection is mirrored. A guard should log a reason and the raw numbers, so that "never called", "always refused" and "ran" can be told apart in one log. Before believing a "no change", look for the option's own line.
- **Compare the files before explaining.** When both versions' data exist, a byte comparison comes first. The list of readings that were refuted that way is in [09, section 14.8](09-xbox-360-comparison.md#148-readings-that-were-wrong-on-the-way).
- **After two single guesses miss, record everything.** Six rounds of one option and one more log field could not say which side of the car lifts; one full trace could ([09, section 13.11](09-xbox-360-comparison.md#1311-a-stability-aid-for-the-car-issue-38)).
- **Look for the game's own lever first.** The game itself sets the car's mass centre in every call; that was found after four releases of rules built from outside.

### Numbers

- **A number per step is a rate only when the step's length is known.** Check it against the distance covered.
- **A balance that is off by a round factor.** Fit it with a free slope and a free constant, separately for each state of contact, before assuming other units. That gave the law of the car's vertical motion at once.
- **Cross-check what a library reports with the motion.** The wheel record's load is a true force; its "impulse" is not what the body received.
- **Count how often a rule's condition holds in ordinary play** before advising how strong to set it. The two-wheel grip rule was active in a third of all steps.
- **Compute every published number with a script**, also those that seem plain from a table.
- **Before a signed change, name the quantity its sign depends on**, and before a new rule, hold it against every negative result already measured. A small model that reproduces the old tests is worth writing first.
- **Anything that writes into the simulation must be bounded by construction**, with a test on random input. A test on a model shows that a rule agrees with itself, not that it fits the game.

### Traps of this program

- **Floating point has 24 bits inside the game.** Direct3D 9 lowers the precision of the x87 unit. An absolute time worked out as a `double` moves in steps of 64 or 128 ms after one or two weeks of uptime. Subtract whole numbers first and convert afterwards. A program outside the game does not show it.
- **Reading a byte of the game as four bytes gives a wrong value silently.**
- **Check that the mod does not patch the function whose bytes it checks.** Such a check always fails; one cost five test builds. A line that says "functions differ" must name the function.
- **An argument of a hook may be a copy on the caller's stack.** The script interpreter copies every command header to one spot, so its address says nothing about which command it is. Read the caller.
- **A hook over a call must take exactly what the callee removes from the stack** (`ret N`). `tools/check_calls.py` compares both; function pointers behind a `typedef` have to be checked by hand.
- **No constructor of a global object runs in the DLL.** A global class must be valid as zero bytes or be reset before use.
- **A time mark where 0 means "never"** must not be made by setting the lowest bit of the present time: that can lie a millisecond ahead, and "how long ago" underflows.
- **A state block does not restore the upper shader constants**, and everything created on the device has to go before `Reset`, queries included.
- **A value recognised by its form** (`{x, y, 0, 0}`) needs a check of its range too, or another pass that shares the form is hit.
- **A texture hash that looks unique may be a plain texture used all over the game.** See where else it loads.
- **When the mod blanks an input, list everything still bound to it.** And a fix for a fault that players already cure outside the game needs its own switch, because the two corrections add up.
- **A joystick that answers is not always a gamepad.** `joyGetPosEx(0)` can succeed for a device with no axes; ask `joyGetDevCaps`.
- **Crash addresses of the GOG build are its own.** Translate them with `tools/gog_map.json` before opening the Steam listing.

### Working without the game

- **Arithmetic functions of the game can be run outside it.** A processor emulator (the `unicorn` package) with the sections of `DP.exe` mapped, a page at address 0 and the few imported calls done by the script settled in minutes what thousands of bytes of x87 code would not.
- **Ask for a third-party library's file at once.** Method slots of the physics library deduced from memory were off by three; the file names its own functions. Claim only what was read: "the number is multiplied by 15" is not "15 times the force".
- **Method slots are called through a register**: search for the load of the slot followed by `call reg`, not for `call [reg+slot]`, and read the context, since other classes use the same offsets.
- **Check the key address of any analysis yourself**, whoever or whatever made it, and rerun its numbers.
- **Weaken a guard once to see its test fail.** The first full set of hostile network tests passed with 13 of 54 guards switched off. Tests prove the rules, not the wiring to the game: for that, walk whole scenarios with the values of the state variables.
- **A stand-in has faults of its own.** The stand-in player's timing errors looked like a shaking figure. Check what the tool does to time before judging the game by it.
- **A build script must hand on the compiler's exit code**, or the tests run beside a stale DLL. And compilers write build paths into their output, so a finished archive has to be searched as a whole.

---

## Sources in the code

- `src/log.cpp`, `src/main.cpp`, `src/config.cpp` (the `[Debug]` keys and their comments, SafeMode, Bisect).
- `src/modules/crash_handler.cpp`: crash report, minidumps, hang watchdog, sampling profiler.
- `src/modules/diagnostics.cpp`: the notice box, the session hint, `ufx_report.txt`.
- `src/modules/stability.cpp`: the memory line, the NaN trap guard, `SetThreadSerialStub` (case f).
- `src/modules/world_stream.cpp`: the build queue watch (case f).
- `src/modules/crash_guards.cpp`, `src/sites.h` (`kSiteNavLookup`, `kSiteNavPosLookup`), `src/stubs.h` (`BuildNavPosGuard`) (case d).
- `src/modules/resource_guard.cpp`: its log lines.
- `src/modules/camera_trace.cpp`: TraceCamera; `src/modules/freecam.cpp`: the `scene camera:` lines; `src/modules/char_watch.cpp`: CharacterWatch.
- `src/modules/experimental.cpp`: the `experimental:` line.
- `src/d3d/trace.cpp`: TraceResources, TraceWater, FrameCapture, the draw scan.
- `src/modules/texture_override.cpp`: DumpTextures, load timing lines, in-memory mipmaps, the smoke sheet and the black 8x8 textures (cases b and e).
- `src/mipgen.h`, `tests/mipgen_test.cpp` (case b).
- `src/modules/combat_strafe.cpp`: `PlayerObjectNow()` (case a); `src/modules/waypoint.cpp`: `WaypointFrame`.
- `src/modules/display.cpp`: `PreResetHook`; `src/ui/overlay.cpp`: the GPU timing queries and `ReleasePostResources` (case c).
- `Makefile`: the `-s` link flag (section 12).
- `README.md`: "Engine fixes (RE-based)", "If something goes wrong".
- The project's notes kept outside the repository: build and release, lessons, graphics facts and debug tools, the list of what was verified in the game, and the running archive up to 2026-11-26.
