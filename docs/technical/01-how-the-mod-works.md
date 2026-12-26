# 01. How the mod works

UltimateFIXDP is one 32-bit DLL that the game "Deadly Premonition: The Director's Cut" (`DP.exe` 1.01b of the Steam or the GOG release, image base 0x400000) loads in place of a system audio library. The DLL forwards the two audio functions the game needs to the real library and, before any game code runs, rewrites small pieces of the game's code in memory. Every rewrite first compares the bytes it is about to replace with the bytes it expects, and is skipped when they differ. The DLL is freestanding C++17: it links no C runtime and imports only `kernel32`, `user32` and `gdi32`. This document describes how the DLL gets loaded, in what order it starts, how a patch is made and tested, how settings and the log work, what runs every frame, which threads the mod owns, what every module file does, how the F10 panel is laid out and translated, and how the mod is built and released. The text describes release 0.8.2; addresses are those of the Steam executable unless the GOG one is named.

## Contents

1. [How the DLL gets loaded](#1-how-the-dll-gets-loaded)
2. [Start-up order](#2-start-up-order)
3. [The rule: verify bytes, then patch](#3-the-rule-verify-bytes-then-patch)
4. [Stubs and the stub arena](#4-stubs-and-the-stub-arena)
5. [Testing hooks on the host: `make test`](#5-testing-hooks-on-the-host-make-test)
6. [No C runtime, and what that forbids](#6-no-c-runtime-and-what-that-forbids)
7. [Configuration](#7-configuration)
8. [Logging](#8-logging)
9. [The per-frame layer at Present](#9-the-per-frame-layer-at-present)
10. [Threads the mod creates](#10-threads-the-mod-creates)
11. [Module map](#11-module-map)
12. [The self-updater](#12-the-self-updater)
13. [Large-address-aware self-patch](#13-large-address-aware-self-patch)
14. [Launcher replacement](#14-launcher-replacement)
15. [Build and release in brief](#15-build-and-release-in-brief)
16. [The F10 panel: layout table and interface languages](#16-the-f10-panel-layout-table-and-interface-languages)
17. [Sources in the code](#sources-in-the-code)

## 1. How the DLL gets loaded

`DP.exe` imports two functions from `X3DAudio1_7.dll`: `X3DAudioCalculate` and `X3DAudioInitialize`. Windows looks for an imported DLL in the program's own folder before the system folder, so a file with that name placed next to `DP.exe` is loaded instead of the system one. A DLL that takes another DLL's name and passes its calls on is called a proxy.

The export table (`src/proxy.def`) maps the two names to `ProxyCalculate` and `ProxyInitialize`. Both are naked functions (functions without a compiler-made prologue, written in assembly) in `src/proxy.cpp`. They do one of two things:

- **In any program other than the supported game**, they call `UfxResolve(index)`, which finds the real function, and jump to it. The stack is left exactly as the caller made it, so any calling convention works.
- **In `DP.exe` 1.01b**, once `InstallAudioGuard()` has set the flag `UfxAudioHost`, they jump to C functions (`UfxCalculate`, `UfxInitialize`) that have the cdecl shape the game calls them with (five and three arguments). These add a guard and the surround fix on the way to the real function.

`UfxResolve` loads the real library once and caches the two function addresses. It first looks for `X3DAudio1_7.next.dll` in the game folder, so that several mods can be chained under the same DLL name; that copy is expected to forward the calls in its turn. Otherwise it loads `X3DAudio1_7.dll` from the system directory (SysWOW64 for a 32-bit process). If neither gives the function, a message box asks for the DirectX June 2010 runtime and the process ends.

What the C path adds to the forwarded calls is described in the header comment of `proxy.cpp`:

- **The guard (always on in the game).** The game passes its listener and emitter to `X3DAudioCalculate` unchecked. A position that is not a finite number is replaced by silence for that voice, and so is a result that is not finite. The game's matrix buffer holds 16 floats; a mix that needs more is calculated in the mod's own buffer and the part that fits is copied back.
- **Surround (`[Audio] Surround`).** Only when the final mix has more than two channels. The comment in `proxy.cpp` states that nothing of this part had run in the game when it was written; it is not confirmed in the game.

The DLL entry point is `DllEntry` (`src/main.cpp`), named to the linker with `-e,_DllEntry@12`. On process attach it calls `DisableThreadLibraryCalls` and then `Startup()`.

### Two copies in one DLL: Steam and GOG

GOG's `DP.exe` is the same game built the same day without `steam_api`: `.data` lies at the same addresses, but code and constants moved, so none of the patch sites matches. Since 0.7.22 the DLL holds the mod twice. The first copy is the Steam one, compiled from the sources as they are. The second is compiled from the same sources after `tools/gog_apply.py` has put in the GOG addresses and expected bytes of `tools/gog_map.json`, into the namespace `ufxgog`, with its remaining global names prefixed `gog_`. `DllEntry` reads the time stamp of the exe (0x52970AF6 for GOG's `DP.exe`, 0x529721DC for Steam's) and runs one of the two; the two X3DAudio exports hand over the same way, by a flag (`UfxGogActive`) the entry sets.

**The address map.** `tools/gog_map.py` makes the table from both executables (it needs the capstone disassembler and is run by hand, not by the build):

- it aligns the instructions of the two `.text` sections and looks up every address the sources name in that alignment; `.data` and everything above it did not move, so only addresses of code and constants (from 0x401000, below the data) are translated;
- every run of expected bytes (each `SiteDef` and each byte array of the sources) is read from the GOG file at the translated place and compared with the Steam run: the two may differ only where an address or a relative branch target moved;
- anything that cannot be proven stops the run. Nothing is guessed.

**The second copy.** The build does not need the executables. The Makefile rule `build/gog.o` runs `tools/gog_apply.py`, which writes a copy of `src/` with the addresses and expected bytes of the table put in, and fails when the sources name an address the table does not have. That copy is compiled with `-Dufx=ufxgog -DUFX_GOG_COPY`, linked into one object, and every global name that is left outside the namespace gets the prefix `gog_` (`objcopy --redefine-syms`). `rt.cpp` is compiled once. A number in the address range that is not an address (an offset into the game's main object, a mask, a file size) is listed in `NOT_ADDRESSES` in `tools/gog_common.py`, so that it is left as written.

**What follows for a developer.** After adding a game address or an expected-byte array, the table has to be made again with both executables at hand; until then the build stops. `make test GOGEXE=/path/to/gog/DP.exe` then checks every patch site of the GOG copy against the GOG file, as `make test DPEXE=...` does for Steam.

**Status.** Every site is verified against GOG's executable on the build host. The GOG copy has not been played: no run of the mod in the GOG game is on record. The log's first line and the line `DP.exe 1.01b (GOG) recognised` tell which copy ran.

## 2. Start-up order

`Startup()` in `src/main.cpp` runs inside the DLL entry, before any game code. Its steps, in order:

1. **Host check.** In `DPLauncher.exe` the DLL stays a plain proxy. It also stays a plain proxy in any program that is neither named `DP.exe` nor recognised by `IsSupportedBuild()`.
2. **Paths.** `BuildPaths()` derives the game folder from the path of the executable, creates `UltimateFix\` (the mod's data folder), `UltimateFix\savebackups` and `savedata\`, and builds the path of `UltimateFix.ini`, which lies next to `DP.exe`. A game folder too deep for the longest file name the mod builds is refused, and the DLL stays a proxy.
3. **Log.** `ufx.log` of the previous run is renamed to `ufx-prev.log`, a new `ufx.log` is opened, and the first line names the version, the game's edition, the date and the Windows build (section 8). The log is opened before the settings are read so that what the settings loader reports reaches it.
4. **Settings.** `LoadConfig()` (section 7).
5. **Build identity.** `IsSupportedBuild()` (`src/pe.cpp`) checks the PE header of the running image: machine type i386, the link timestamp 0x529721DC (0x52970AF6 in the GOG copy), the image size 0x010B5000, and the load address 0x400000. If any differs, the log says that every fix is switched off and start-up ends. The mod then only forwards the audio calls.
6. **Launcher stub and CPU settings.** `EnsureLauncherStub()` (section 14) and `InstallCpuTweaks()`.
7. **DPfix detection.** If `DPfix.ini` lies next to the game, the window, output resolution, render scale, shadow size and post buffer size are left to DPfix for this run; everything else stays on.
8. **Timer resolution**, when asked: `timeBeginPeriod(1)` from `winmm.dll`, loaded at run time.
9. **The modules, one `Install…()` call each.** The order is fixed in the code: crash handler, audio guard, clock (relative performance counter), frame pacer, zero-delta guard, stability fixes, the large-address worker, the updater, save guard, small byte fixes, the display module with the Present hook, world distances, output resolution, render scale, shadows, graphics tweaks, gameplay, stick profile, crash guards, resource guard, map, the mod scanner, game files and textures, controllers, world extras, the experimental fixes, free camera, alternate 3D, physics, the player bridge, quick turn, waypoint, residents, text tools, effect fixes, ambient occlusion, blur, the Direct3D layer, and last the menu with its input hooks.
10. **Summary line.** `startup finished: N fixes active`, where N counts the `Install…()` calls that returned true.

Each `Install…()` function returns true when it installed something. Most are guarded by their setting. Three more gates decide whether a module is installed at all:

- **`[Debug] SafeMode=1`** leaves out the resource guard, the experimental fixes, free camera, alternate 3D, both physics hooks, the player bridge (`InstallCombatStrafe`), quick turn, waypoint, residents map, the icon index fix, the effect step fix, ambient occlusion and the blur look. `LoadConfig` additionally switches a list of settings off for the run (frame limit, filters, FPS panels and others). The ini file is not changed.
- **`[Debug] Bisect=<mask>`** leaves out whole groups by bit: 1 stability, 2 world distance and extras, 4 house list, 8 game files, textures and mods, 16 alternate 3D, 32 crash and resource guards, 64 physics, 128 save guard, 256 map, 512 the player bridge.
- **DPfix present** (step 7).

Two things are installed whatever the settings say, because other parts depend on them: the display module (its Present hook carries the whole per-frame layer) and the menu's input hooks (the `joyGetPosEx` hook carries the controller features).

## 3. The rule: verify bytes, then patch

The mod changes the game in two ways.

**Import table swaps.** An executable calls Windows functions through a table of pointers, the import address table. `FindImportSlot(module, dll, func)` (`src/pe.cpp`) walks the import directory of `DP.exe` and returns the address of one slot; `SwapImport()` (`src/patch.cpp`) makes the slot writable, stores the replacement and optionally returns the previous pointer. The imports the mod hooks this way are listed in `kImports` in `src/sites.h`: the performance counter pair, `CreateFileA` / `WriteFile` / `CloseHandle` (the save guard), `SetUnhandledExceptionFilter`, `joyGetPosEx`, six `USER32` functions for window messages, keys and the cursor, `Direct3DCreate9`, and `D3DXCreateTextureFromFileInMemoryEx`.

**Code patches.** A place in the game's code is described by a `SiteDef` in `src/sites.h`:

```cpp
struct SiteDef {
    const char* name;
    uint32_t va;        // virtual address in DP.exe 1.01b
    uint8_t len;        // how many bytes are expected and replaced
    uint8_t bytes[16];  // the exact bytes expected there
};
```

For example, the one place where the game calls `IDirect3DDevice9::Present`:

```cpp
constexpr SiteDef kSitePresentCall = {"Present call", 0x6CC9F5, 5, {0x8B, 0x4A, 0x44, 0xFF, 0xD1}};
```

Each site carries a comment that says what the instructions are and why they are changed. `sites.h` includes no Windows headers, so the same file compiles on the host for the tests.

The functions that write code are in `src/patch.cpp`:

| Function | What it does |
|---|---|
| `BytesMatch(va, expected, len)` | Compares memory at `va` with the expected bytes. |
| `WriteCode(va, bytes, len)` | Makes the page writable, copies the bytes, restores the protection, flushes the instruction cache. Does not check anything itself. |
| `PatchCall(va, expected, len, target)` | Calls `BytesMatch`; on a match writes `call target` (opcode E8 and a 32-bit relative offset) padded with NOPs to `len` bytes. `len` must be 5 to 32. |
| `PatchJump(va, expected, len, target)` | The same with `jmp target` (opcode E9). |
| `PutRel32(at, nextInstrVa, targetVa)` | Writes a relative offset. |
| `AllocStub(size)` | Gives memory for a stub (section 4). |

The rule the whole mod follows: **no byte of the game is written before the bytes already there were compared with the expected ones.** `PatchCall` and `PatchJump` do the comparison themselves. Code that uses `WriteCode` directly calls `BytesMatch` first, as in `InstallStability()`:

```cpp
if (BytesMatch(s.va, s.bytes, s.len) && WriteCode(s.va + 5, &one, 1)) { ... }
else Log("stability: the loader wait at %08X differs from DP.exe 1.01b, left as it is", s.va);
```

When the bytes differ, only that one fix is skipped and a log line says so. This protects against three things: another build of the game that slipped past the identity check, another mod that has already patched the same place, and a mistake in the author's own reading of the disassembly.

A module that needs more than 16 bytes of certainty lists the longer run as a `TailDef` in `kAllTails`. The project notes add one more habit that belongs here: read the function's prologue and its call sites before hooking it (calling convention, argument order, `ret N`).

## 4. Stubs and the stub arena

A five-byte `call` or `jmp` is rarely the whole fix. Usually the replaced instructions have to be executed somewhere else, with new logic around them. That piece of machine code is called a stub. The mod has two kinds.

**Built stubs.** `src/stubs.h` holds plain functions that write machine code into a buffer, byte by byte, with the assembly text in a comment on every line. `BuildZeroDeltaStub`, `BuildNavPosGuard`, `BuildNanTrapGuard` are examples. A builder receives the address the stub will live at and the addresses it must jump to, because relative jumps depend on both. Helpers `StubPut32`, `StubJmp` and `StubJcc` compute the offsets. The header includes no Windows headers: the host can build every stub and check it.

**Naked functions.** Where a stub only has to save registers and call a C function, it is written as a naked function with inline assembly inside a module, for example `SetThreadSerialStub` and `RouteFlushStub` in `modules/stability.cpp` or `WeedStopStub` in `modules/crash_guards.cpp`. These are compiled into the DLL and need no arena.

**The arena.** Built stubs need executable memory. `AllocStub(size)` hands out pieces of one block of 0x4000 bytes (four pages) allocated with `VirtualAlloc` as readable, writable and executable. Sizes are rounded up to 16 bytes; nothing is ever freed. When the arena is full, `AllocStub` returns null, every caller treats null as "this fix is not installed", and the log gets one line: `patch: the stub arena is full …`. The comment in `patch.cpp` records that one page was half full at version 0.6.8, which is why there are four.

A typical install, from `modules/crash_guards.cpp`:

```cpp
u8* c = AllocStub(128);
if (c && BytesMatch(pos.va, pos.bytes, pos.len)) {
    BuildNavPosGuard(c, (u32)(uintptr_t)c, kNavPosContinue, kNavPosReturn);
    ok3 = PatchJump(pos.va, pos.bytes, pos.len, c);
}
Log("crash guards: navigation position lookup %s", ok3 ? "guarded" : "FAILED");
```

## 5. Testing hooks on the host: `make test`

The author's development machine runs macOS and cannot start the game. What can be checked without the game is checked by host programs, built with the native compiler and run by `make test DPEXE=/path/to/DP.exe`. The test needs a real `DP.exe` 1.01b on disk.

`tests/verify_sites.cpp` reads the executable as a file, maps virtual addresses to file offsets through the section table, and checks:

- the build identity: machine type, timestamp, image size and image base are the ones `IsSupportedBuild()` expects;
- **every `SiteDef` listed in `kAllSites`**: the bytes in the file equal the expected bytes;
- every longer byte run in `kAllTails`;
- the two copies of the composite pixel shader the Xbox look recognises (size, FNV-1a hash, end token), and the two copies of its 4-tap variant;
- the twelve shadow-size literals in `kShadowSites`;
- every import in `kImports`: the function is found by name in the import directory and its slot is at the recorded address;
- the decoder of the menu's Story page (`src/story.h`) on made-up memory together with the destination table of the real executable.

The file's header comment states the limit: a site that a module checks with bytes of its own that are not in `sites.h` is not covered. `sites.h` carries a `static_assert` that reminds the author to list new facts in `kAllSites`.

`tests/dump_stub.cpp` builds every stub of `stubs.h` at a made-up address and checks, per builder, its size, every jump or call that leaves the stub (the relative or absolute operand is decoded and compared with the address it must reach), and the short jumps inside it. It can also write each stub as a raw binary for a disassembler; `make test` runs the checks only and does not disassemble. The project notes say new stubs are also verified with a disassembler (capstone) by hand.

The other programs run by `make test` check logic that lives in headers without Windows dependencies:

| Test | What it checks |
|---|---|
| `test_pacer` | The frame pacer (`pacer.h`) with synthetic frame times. |
| `test_stepplan` | Whole physics steps at high frame rates (`stepplan.h`). |
| `test_carstab` | The car stability rule (`carstab.h`) on a single-track car model: a car within its grip is left alone, a spin is held, both sides and three frame rates. Also the car record: when a jump of the turn rate makes a record due, and what it holds. Also the two-wheel grip rule: the game's force on three and four loaded wheels, the floor after three steps on two, the way back over twenty steps, its bounds. Also the mass-centre rule (the lift is added to the game's height once, a change of level and switching off start from the game's height) and the push down (its bounds and its growth with the speed). Also the trace's number format (what is written reads back as the same float). |
| `test_hash` | The texture hash (`hash.h`) against the reference SuperFastHash on random data. |
| `test_dsreport` | DualSense report layouts and CRC (`dsreport.h`). |
| `test_surround` | Speaker layouts and matrix arithmetic (`surround.h`). |
| `test_menupad` | The menu's gamepad reader (`menupad.h`). |
| `test_mes` | The text file reader and writer (`mes.h`); with `MES=` also a round trip of a real file. |
| `test_smaa` | The SMAA lookup tables and the shader texts, compiled as C++ through `tests/hlsl_host.h` and run on test pictures. |
| `test_resguard` | The resource read guard's decisions (`resguard.h`): the game's unpack loop run against the host's zlib with and without the guard. |
| `test_schedule` | The residents' timetable lookup (`schedule.h`). |
| `test_farshadow` | The shader token patch (`farshadow.h`) on the 24 sun shadow shaders of the given `DP.exe`. |
| `test_l10n` | The interface translation table (`l10n.h`): the JSON reader, template matching, line breaks. |
| `test_modcheck` | The rules for what a mod may hold (`modcheck.h`): paths, kinds of file, first bytes, repository names, release tags. |
| `test_recommend` | The preset suggestion from the video card's name (`recommend.h`). |
| `test_dpquest` | The `.dpquest` reader (`dpquest.h`), built with the address and undefined-behaviour sanitisers. |
| `tools/extract_lang.py --check` | `lang/en.json` and `lang/uk.json` still match the strings in the sources. |
| `tools/check_layout.py` | Every setting of the F10 menu has a line in `src/ui/menu_layout.h`, and every line names a setting. |

With `GOGEXE=` given, `verify_sites` is built a second time from the GOG copy of the sources and run against the GOG executable.

Not part of `make test`: `tests/mipgen_test.cpp` (it needs game textures as input), `tests/test_inflate.cpp` and `tests/test_zip.cpp` (they need a game file and a release archive). `make hlslcheck` is an optional syntax check of the SMAA shaders with another compiler.

What no host test can show is stated in the test files themselves: for example, that the HLSL compiler on the player's machine accepts a shader, or how a result looks in the game.

## 6. No C runtime, and what that forbids

The DLL is compiled with `-ffreestanding -fno-builtin -fno-exceptions -fno-rtti -fno-threadsafe-statics` and linked with `-nostdlib -nostartfiles`. The link line names only `kernel32`, `user32`, `gdi32` and the compiler's helper library `libgcc`. Everything else the mod uses is loaded at run time with `LoadLibrary` and `GetProcAddress`: `winmm`, `dbghelp`, `d3dx9_43`, `winhttp`, `ws2_32`, `shell32`, `hid`, `setupapi`. The source comments give no single statement of why the runtime is left out; what they do show is the result: a DLL that depends on nothing beyond the three system libraries every Windows process already has.

The consequences that shape the code:

- **No C library functions.** No `malloc`, `printf`, `strlen`, `wcsstr`, `qsort`. `src/rt.cpp` supplies the four functions the compiler may call on its own (`memcpy`, `memmove`, `memset`, `memcmp`), compiled with a flag that keeps the compiler from turning their loops back into calls to themselves. Strings go through `lstrcpyW`, `lstrcatW`, `wsprintf`. Sorting is written out (the profiler has its own shell sort). Memory comes from `VirtualAlloc`, static arrays, or the game's own allocator where the game will free it.
- **`wsprintf` is not `printf`.** It has no `%f` and no `%+d`. A float is logged as an integer in thousandths or as two integers ("`%u.%u ms`"). A `%+d` in a log call once shifted the arguments so that a `%s` read a number as a string pointer and the game crashed at the end of a draw scan; the comment at `NoteEffect` in `d3d/trace.cpp` records it. One call writes at most 1024 bytes.
- **No dynamic initialisers.** Nothing runs constructors of global objects before `DllEntry`, so static data must be constant-initialised. Function-local statics are not thread-safe (`-fno-threadsafe-statics`).
- **No exceptions and no RTTI.** Failure is a return value; a failed install returns false.
- **Windows macros bite.** `near` is a macro in the Windows headers and cannot be used as a name.
- **Game memory is read with its real width.** Reading a game byte as four bytes gives wrong results silently (listed in the project's lessons after a costume table was misread).

## 7. Configuration

Settings live in one text file, `UltimateFix.ini`, next to `DP.exe`. `LoadConfig()` in `src/config.cpp` reads it once at start-up into the global `Config g_cfg` (declared in `src/base.h`, one `int` per setting with a comment).

**Default template.** If the file does not exist, `WriteDefaultIniIfMissing()` creates it (with `CREATE_NEW`, so an existing file is never overwritten) from `kDefaultIni`, a string in `config.cpp` that holds every documented key with a comment above it. One line is filled in at that moment: `OutputWidth` becomes the widest 16:9 picture that fits the monitor.

**Reading.** Every key is read with `GetPrivateProfileIntW(section, key, default, file)`. The default in the call applies when the key is missing, so an ini from an older version keeps working when new keys are added. Most values are clamped to their valid range right after the read. Some `[Debug]` keys are read by the code but are not in the template (`Bisect`, `TraceWater`, `TraceStates`, `WaterTest`): they are added by hand when a diagnosis needs them.

**Writing.** The F10 menu writes a changed setting to the ini at once (a slider when the drag ends). Settings without an ini key, such as most of the photo mode, last for the session.

**One-time `*Migrated` keys.** A user's existing ini keeps the values it was written with. When a default changes, an old file would hold the old default for ever, and the mod cannot tell an old default from a deliberate choice. The pattern used for this:

```cpp
if (GetPrivateProfileIntW(L"World", L"FarClass5Migrated", 0, ini) == 0) {
    WritePrivateProfileStringW(L"World", L"FarClass5Migrated", L"1", ini);
    if (g_cfg.farClass5 == 500 || g_cfg.farClass5 == 2000) {   // values that were once defaults
        g_cfg.farClass5 = 3000;
        WritePrivateProfileStringW(L"World", L"FarClass5", L"3000", ini);
    }
}
```

The marker key is written first, so the migration runs once per file; only a value that equals a former default is moved. The markers present in the code are `[Time] PacingMigrated`, `[World] FarClass5Migrated`, `[Input] NativeDualSenseMigrated`, `[Input] CarEffectMigrated`, `[Graphics] NearPlaneMigrated`, `[Fixes] RiverWaterMigrated`, `[Debug] TraceCameraMigrated`, `[Save] BackupsMigrated` and `[World] SceneCamerasDefaultOn` (0.8.2: the scene cameras and the storeroom view, off by default in the versions before, are turned on once).

**Clean-up of dead keys.** `DropStaleWorldKeysFromGameplay()` and `DropUnreadKeys()` remove keys of old templates that nothing reads, and log how many were removed.

**Run-only overrides.** `SafeMode`, a detected DPfix, and an `OutputWidth` larger than the monitor allows change `g_cfg` for the run and log the fact; the file keeps the player's values.

### The `[Experimental]` section and its install rule

Since 0.8.1 a fix that nobody has run in the game goes into the section `[Experimental]` (in the F10 panel: Game and world → Experimental), switched off or set to the game's own value, and is released with the note "not checked". When someone has tried it and sent the log, it moves to its main section. The first to move was `SceneCameras` (0.8.2).

The keys of 0.8.2:

| Key | Default | Range | Takes effect |
|---|---|---|---|
| `TipTime` | 100 | 100..400 (% of the game's 2 seconds) | at once |
| `SunShadowDistance` | 1000 | 1000..3000 (game units) | at once |
| `ItemTimersByTime` | 0 | 0 or 1 | at once |
| `ReplayBalance` | 0 | 0 or 1 | after a restart |
| `EventSoundFade` | 1 | 1..10 (seconds) | at once |
| `MoreTickCounters` | 0 | 0 or 1 | at once |
| `SteerEase` | 0 | 0 to 80 (%) | at once |
| `CarEngine` | 100 | 25 to 300 (%) | at once |
| `CarBrakes` | 100 | 25 to 300 (%) | at once |
| `CarGrip` | 100 | 50 to 300 (%) | at once |
| `SteerRate` | 100 | 25 to 200 (%) | at once |
| `CarSetup` | 0 | 0 the port, 1 console suspension, 2 console suspension and tyre force | suspension on getting into a car, tyres at once |
| `CarStability` | 0 | 0 off, 1 mild, 2 strong | at once |
| `CarSideGrip` | 100 | 5 to 100 (%) | at once |
| `CarLog` | 0 | 0 or 1 | at once |
| `CarTrace` | 0 | 0 or 1 (writes `UltimateFix\car_trace.csv`) | at once |
| `CarTwoWheelGrip` | 0 | 0 to 3 | at once |
| `CarMassCentre` | 0 | 0 to 3 (units higher; lower in 0.8.30) | at once |
| `CarDownforce` | 0 | 0 to 3 (each wheel on the road carries 1.5, 2, 3 times its standing load; another law before 0.8.36) | at once |
| `PhysicsFullWeight` | 0 | 0 or 1 (the physics library stops dividing gravity by the number of shapes a body touches; every body is affected) | at once |
| `SunLightDistance` | 1000 | 1000 to 10000 | at once |
| `BridgeUnderside` | 0 | 0 or 1 (the rusty plate under June Bridge is drawn) | after a restart |
| `TwoSidedModels` | 0 | 0 or 1 (a check, in the file only) | at once |
| `SceneFloor` | 0 | 0 or 1 | at once |
| `ConsoleShadowSpray` | 0 | 0 or 1 (the shadows' spray effects and pictures rebuilt as on the console) | after a restart |
| `ConsoleBlur` | 0 | 0 or 1 | at once |
| `ConsoleBlurRows` | 144 | 72 to 720 (144 = the console's 256x144) | at once |
| `ConsoleBloom` | 0 | 0 or 1 | at once |
| `ConsoleBloomRows` | 144 | 72 to 720 | at once |
| `StableShadows` | 0 | 0 or 1 | at once |
| `StableShadowsPad` | 2000 | 200 to 5000 (units towards the sun) | at start |
| `VoiceWaitLimit` | 0 | 0 to 15 (s) | at once |

The install rule of `src/modules/experimental.cpp`: **stub-based fixes go in only when asked for at start; operand redirects are always in place with the game's own values.**

- An *operand redirect* rewrites the address operand of an instruction that loads a shared constant, so that it loads a variable of the mod instead. The variable starts with the game's number, so a redirect by itself changes nothing, and the menu can then change the number while the game runs. A group of sites is redirected only when every site of the group has the expected bytes.
- A *stub* replaces an instruction with a call into code of the mod. That is a real change of what the game executes, so it is written only when its key is on when the game starts; with the key off the game's bytes stay as they are.

One log line, `experimental: …`, reports each key's value and whether its sites were `ready`, `hooked` or `not available`. With `[Debug] SafeMode=1` nothing of the section is installed. What each key does, with addresses, is in [09](09-xbox-360-comparison.md).

## 8. Logging

`src/log.cpp` is the whole logger. `LogInit()` creates `UltimateFix\ufx.log` (replacing the file; other programs may read it while the game runs). `Log(fmt, …)` formats one line with a local time stamp `[hh:mm:ss.mmm]`, appends CR LF and writes it with one `WriteFile` call. There are no log levels and no buffering: a line is on disk when `Log` returns, which matters when the next thing that happens is a crash.

Because every line is a synchronous write, often on the game's own thread, modules limit themselves: a message that could repeat is written once, or for the first few occurrences and then every Nth, or up to a fixed number of lines per run (the camera trace stops at 600 lines, the resource trace at 900).

The log of the run before is kept as `ufx-prev.log`. A player who restarts the game after a crash therefore still has the log of the crashed run.

Conventions that make the log usable as evidence:

- The first line is `UltimateFIXDP <version> | Steam` (or `GOG`, or `unsupported DP.exe`) `| <date and time> | Windows <major>.<minor> build <n>`, with `(Wine or Proton)` at the end when the system is one of those (since 0.8.0). A log sent in a report says what it comes from without asking.
- Every line begins with the name of its module: `display:`, `stability:`, `crash guards:`, `textures:`, `hang:` and so on.
- A fix that is skipped says why, most often "…differs from DP.exe 1.01b…".
- Timing helpers (`TickNow`, `TickMicros`) use the real performance counter of `kernel32`, not the hooked one the game sees.

A second file, `UltimateFix\ufx_report.txt`, is written on request from the F10 menu (`WriteDiagnosticReport()` in `modules/diagnostics.cpp`). It lists the version, the environment, every site of `kAllSites` as `patched` or `original` (by comparing memory with the expected bytes), every import of `kImports` as `hooked` or `original`, and the ini without comments. It contains no user, computer or folder name. Document 07 describes how the log and this report are read.

## 9. The per-frame layer at Present

The game presents a finished frame from exactly one place: `mov ecx,[edx+44h] / call ecx` at 0x6CC9F5. `InstallDisplay()` (`modules/display.cpp`) replaces these five bytes with a call to `OurPresent`. This single hook is the mod's main loop. It is installed whatever the window settings are, because everything that must run once per frame runs from it.

The same call site is also reached from the game's loading screen thread. `OurPresent` therefore first determines whether it runs on the thread that owns the game window, and whether the call presents the whole picture (no source or destination rectangle). Almost everything below runs only when both are true. In order:

1. `HangBeat()`: the heartbeat of the hang watchdog (document 07). This is the one call made on every Present, from either thread.
2. `StabilityFrame()` (memory line once a minute, pinning the sound libraries, the x87 control word), `TextureLoadFrame()`, `UpdateFrame()`, `VibrationFrame()`, `AdaptiveTriggerFrame()`, `TraceCameraFrame()`, `WaterFrame()` (the keys of the diagnostic tools in `d3d/trace.cpp`).
3. The post filters on the finished picture: anti-aliasing, the colour look, sharpening, the display gamma of the Xbox look; then the screenshot key and the field-of-view restore.
4. Frame statistics for the two optional panels.
5. `WaypointFrame()`, `TextToolsFrame()`, `ui::OnFrame()` (the F10 menu), `WorldStreamFrame()`, `LabWatchFrame()`, `NetChatFrame()`, `SessionFrame()` (the notice box, drawn last so it lies on top).
6. `PacerBeforePresent()`: the frame limit waits here.
7. The Present itself: the game's own, or, with the borderless window and a back buffer that does not have the size of the window, a `StretchRect` into an extra swap chain on a child window, which is presented instead. If that chain fails three times the game's own Present is used.

A second hook belongs to this layer. Inside the game's device recovery routine, the call at 0x6CCF4A releases the game's default-pool resources just before `IDirect3DDevice9::Reset`. `PreResetHook` replaces that call: it first releases everything the mod itself created on the device (the extra swap chain, render targets, the cached state block, timing queries; `ui::ReleasePostResources()`), then calls the game's function. A Direct3D 9 device refuses to reset while any such object is alive, so anything new the mod creates on the device must be added to this release path. Document 07 has a case study of what happens when one object is forgotten.

Work that touches game objects is not done from Present but from hooks inside the game's own update. The comments in `modules/cheats.cpp` put it this way: requests come from the menu and are carried out from the player update, once per frame, so nothing is touched from the middle of a draw call.

## 10. Threads the mod creates

The game has its own threads (the main thread, a loader thread, SetThread for building world objects, RouteThread for paths). The mod adds these, each created with `CreateThread`:

| Thread | Where | When it exists | What it does |
|---|---|---|---|
| Watchdog | `modules/crash_handler.cpp` | With `[Debug] CrashDump=1` (default) | Hang detection, the sampling profiler, and crash reports for stack overflows. |
| Update check | `modules/updater.cpp` | With `[Menu] CheckUpdates=1` | One request to GitHub some seconds after start. |
| Update worker | `modules/updater.cpp` | After the player presses F9 | Downloads and installs a release. |
| Large-address worker | `modules/laa_self.cpp` | With `[Fixes] AutoLargeAddress=1` | Prepares a patched copy of `DP.exe` for the next start, 15 seconds after start. |
| DualSense reader | `modules/dualsense.cpp` | With `[Input] NativeDualSense=1` | Finds the pad and reads its HID input reports. |
| DualSense writer | `modules/dualsense_out.cpp` | When rumble, triggers, haptics or the menu need it | Sends HID output reports when the wanted state changes, and once a second. |
| Pad poll worker | `ui/menu.cpp` | With `[Input] PadPollThread=1`, after a pad poll first fails | Asks Windows about a missing pad so the game thread does not wait for that answer. |
| Backup compression | `modules/saves.cpp` | With `[Save] CompressBackups=1` | Marks existing backups as NTFS-compressed. |
| Editor server | `modules/editor_server.cpp` | After the quest editor or DPQuest Studio is opened from the menu | Serves the quest editor page and the Studio's interface on 127.0.0.1. |
| Mod update workers | `modules/mod_update.cpp` | While the Mods page asks GitHub about its mods, or installs one release | One worker at a time: the release check, or the download, check and install of an archive. |

Two rules recur in the comments. First, a worker thread never touches the game: it leaves a request that the game thread picks up, or it only reads. Second, nothing that could wait on the Windows loader lock is done in the DLL entry: pinning the sound libraries and the file work of the large-address patch are deferred for that reason.

## 11. Module map

Every source file under `src/modules`, `src/ui` and `src/d3d`, with what it does in one line. Each file starts with a longer comment; that comment is the reference.

### `src/modules`

| File | What it does |
|---|---|
| `adaptive_triggers.cpp` | DualSense adaptive trigger effects chosen by the class of the weapon in hand. |
| `blur_look.cpp` | Keeps the on-screen size of the game's blur, bloom and depth of field when the 3D scene is rendered larger. |
| `camera_trace.cpp` | Diagnostic (`TraceCamera`): logs camera mode, player state, scripted camera requests and camera jumps. |
| `char_watch.cpp` | Diagnostic (`CharacterWatch`): labels over nearby characters and log lines when one moves in a way people do not; read-only. |
| `cheats.cpp` | Cheats and world control (money, health, clock, weather, ammunition, spawning), carried out from the player update. |
| `combat_strafe.cpp` | The bridge at the tail of the player update: restored combat strafe, trigger layouts, costume and pose requests, the second figure, `PlayerObjectNow()`. |
| `cpu_tweaks.cpp` | Logs the CPU layout; exempts the game from Windows efficiency mode; optionally limits it to performance cores. |
| `crash_guards.cpp` | Guards for the NPC navigation table lookups, a NULL node, missing routes and the weed pool list. |
| `crash_handler.cpp` | Crash report and minidump, hang watchdog, sampling profiler. |
| `diagnostics.cpp` | The notice box, the long-session hint, the "open log folder" and "write report" buttons. |
| `display.cpp` | The Present and pre-Reset hooks, the borderless window and scaled presentation, the per-frame layer. |
| `dualsense.cpp` | Native DualSense input over HID on a reader thread, handed to the game in the Xbox 360 layout. |
| `dualsense_out.cpp` | DualSense output over HID: rumble and adaptive triggers on a writer thread. |
| `editor_server.cpp` | Local HTTP server (127.0.0.1 only) for the browser quest editor and DPQuest Studio, and its small API. |
| `experimental.cpp` | The `[Experimental]` section: operand redirects and stubs for the findings of the Xbox 360 comparison (document 09). |
| `frame_pacer.cpp` | Replaces the game's frame-time call: frame limit, a game clock that does not accumulate rounding, the right speed without a limit. |
| `freecam.cpp` | Free camera and photo mode camera through a bridge in front of the render camera's matrix build; field of view, near plane, the scene cameras and the storeroom view on the same bridge. |
| `game_files.cpp` | Lets mods replace game files by name through one jump in the game's loader. |
| `gameplay.cpp` | Difficulty control, the wet reflection gate, tolerance for exact x87 float compares in the camera limits. |
| `graphics_tweaks.cpp` | Small graphics settings that are plain byte changes, adjustable while the game runs. |
| `input_auto.cpp` | Switches the game between keyboard and gamepad mode by activity. |
| `input_extras.cpp` | Lower input latency (poll before commit); mouse look speed and inversion. |
| `laa_self.cpp` | Gives `DP.exe` the large-address-aware flag for the next start (section 13). |
| `launcher_install.cpp` | Puts the quick-start stub in place of `DPLauncher.exe` and back (section 14). |
| `map_fix.cpp` | The full pause map: all 64 tiles, lower zoom floor, fixed orientation. |
| `missions.cpp` | Reads quest files (`missionN.ini` and `.dpquest`) and runs their steps. |
| `mod_update.cpp` | Updates of mods from GitHub releases: check, download, archive check, install with a backup. |
| `mods.cpp` | The mod manager: scans `UltimateFix\mods\` (again while the game runs), order and switches, files that are no game data. |
| `net_chat.cpp` | Chat line, the other player's name over the figure and the mark on the pause map. |
| `net_coop.cpp` | Multiplayer for two over UDP: each game shows the other player's figure and car. |
| `npc_map.cpp` | Residents on the pause map and the data of the schedule viewer; read-only. |
| `output_resolution.cpp` | A back buffer of the real output size with a 2D layer that stays sharp. |
| `phys_freeze.cpp` | Skips the PhysX step while paused; whole physics steps at high frame rates. |
| `qpc_time.cpp` | `QueryPerformanceCounter` relative to the start of the game (the slowdown after long Windows uptime). |
| `quick_turn.cpp` | Restores the console's quick turn (player state 0Bh). |
| `render_scale.cpp` | Internal resolution of the 3D scene (supersampling) by enlarging the scene buffers at creation. |
| `resource_guard.cpp` | Limits re-reads of a resource that does not unpack; keeps unpacking inside its buffer. |
| `saves.cpp` | Save protection: atomic write of the save file, dated backups, restore of a damaged file. |
| `small_fixes.cpp` | Byte-level fixes: building list byte order, a stray pad poll, intro skip, menus that survive a zero-length frame. |
| `sony_layout.cpp` | Converts DualSense and DualShock 4 axes and buttons to the Xbox 360 layout the game expects. |
| `ssao.cpp` | Hook on the final composite draw: ambient occlusion, the Xbox look's shader swap, smooth bloom, dither. |
| `stability.cpp` | NaN trap guard, pinned sound libraries, x87 precision, loader wait, SetThread and RouteThread ordering, memory line. |
| `stick_profile.cpp` | Xbox 360 stick curve in place of the PC port's two-stage dead zone and slew. |
| `text_overlay.cpp` | Translator tools: text overlay from files, guarded text corrections (`textfix`), text dump, message ids, glyph log; the quests' text records. |
| `texture_override.cpp` | Texture replacement by content hash, texture dump, in-memory mipmaps, the prologue smoke sheet. |
| `updater.cpp` | Update check and in-place self-update from GitHub releases (section 12). |
| `vehicle_triggers.cpp` | Analog gas and brake in vehicles. |
| `vibration.cpp` | Sends the rumble values the game computes to the pad. |
| `waypoint.cpp` | A player-set waypoint drawn with the game's own text and HUD functions. |
| `world_alt3d.cpp` | Asks the engine for full models of far objects in a wider ring of streaming cells. |
| `world_distance.cpp` | Culling distances of the six visibility classes. |
| `world_extra.cpp` | Activation radius, LOD distance, outer-cell detail, the interior visibility bridge. |
| `world_stream.cpp` | Watches the queue of world objects waiting to be built and logs when it grows. |
| `xinput_input.cpp` | XInput as a fallback source when WinMM lists no pad. |
| `zero_delta.cpp` | A frame delta of exactly zero no longer becomes NaN or infinity in the movement speed. |

### `src/ui`

| File | What it does |
|---|---|
| `l10n.cpp` | Community translations of the interface: finds and loads `UltimateFix\lang\<code>.json`, translates at draw time. |
| `menu.cpp` | The F10 settings panel, its pages and tabs, search, the before / after view, the input hooks that block the game's input while it is open, the pad poll worker. |
| `menu_layout.h` | Where every setting stands: its tab, whether the "Basic" view shows it, its one-line description (section 16). |
| `mods_page.cpp` | The "Mods" page: a library of tiles, a mod's own view, order and switches, updates. |
| `net_page.cpp` | The "Multiplayer" page: name, own server, join by address, server list. |
| `overlay.cpp` | Drawing on the finished frame: rectangles, GDI-rendered text, post filters, FPS panels with GPU timing queries, the computer's names and temperatures. |
| `residents.cpp` | The "Residents" page: where each resident is by the game's own timetable. |
| `smaa.cpp` | SMAA 1x on the finished back buffer in three passes. |
| `xbox_look.cpp` | The Xbox 360 look: scene grading in the composite and display gamma. |
| `d3d9.h` | The slice of Direct3D 9 the overlay needs, called through the vtables of the game's device. |
| `smaa_shaders.h` | The three SMAA pixel shader texts, written so the host test can compile them as C++. |
| `theme.h` | The colours of everything the mod draws. |
| `ui.h` | Internal drawing interface of the ui module. |

### `src/d3d`

| File | What it does |
|---|---|
| `trace.cpp` | The Direct3D layer: hooks `Direct3DCreate9`, `CreateDevice` and device methods through vtables; resource trace, water and smoke diagnostics, the draw scan, frame capture, shadow precision, river water. |

The Direct3D layer deserves one more sentence. `Direct3DCreate9` is intercepted through the import table; the object it returns gets its `CreateDevice` slot replaced; once the device exists, selected device methods are replaced in its vtable (the table of function pointers of a COM object). With no feature that needs it, the layer only watches `CreateDevice` so that a failure is reported in the log instead of the game's crash.

## 12. The self-updater

`modules/updater.cpp`, enabled by `[Menu] CheckUpdates=1`.

- **Check.** Some seconds after start, on its own thread, one request for the latest stable release of the project's GitHub repository. The request is anonymous with the User-Agent `UltimateFIXDP`; nothing about the player is sent. WinHTTP is loaded at run time. A newer tag than `kVersion` is shown on the start card and on the About page.
- **Update.** When the player presses F9 there, the release zip is downloaded into memory and read with the zip reader of `src/inflate.h`; every entry is CRC-checked. The new `X3DAudio1_7.dll` is written next to the running one. A loaded DLL can be renamed but not overwritten, so the running one is renamed to `X3DAudio1_7.dll.old` and the new one takes its name. Files of the archive's `UltimateFix\` folder are written over. The ini, mods, save backups and logs are not in the archive and stay.
- **Restart.** The game is started again and the current process ends. The `.old` file is removed at a later start.

Any failure before the swap leaves everything as it was. The archive must have a top-level `UltimateFIXDP/X3DAudio1_7.dll` and be attached to the release under a name of the form `UltimateFIXDP-*.zip`. Self-update by F9 was confirmed in the game by the author's tester. Whether the updater unpacks a mod folder shipped inside the archive (`mods\Fix`) is listed in the notes as not yet confirmed.

## 13. Large-address-aware self-patch

A 32-bit Windows program gets 2 GB of address space unless its PE header carries the "large address aware" flag; with the flag it gets up to 4 GB on 64-bit Windows. The game runs out of address space long before the machine runs out of RAM. Windows reads the flag when it starts the program, so a running game cannot change its own limit. `modules/laa_self.cpp` (`[Fixes] AutoLargeAddress=1`) prepares the next start instead:

1. A copy of `DP.exe` gets the flag; only the two bytes of the header field change.
2. The running `DP.exe` is renamed to `DP.exe.bak` (Windows allows renaming a running program), or to `DP.exe.old` when a backup already exists.
3. The copy takes the name `DP.exe`.

Any failure puts the original name back. The work runs on its own thread 15 seconds after start. If Steam restores the original file, the same is done again at the next start. The build identity check in `IsSupportedBuild()` does not look at the flag, so the patched file is still recognised. `UserAddressEnd()` in `patch.cpp` reports the real end of the user address space, and code that walks memory uses it instead of assuming 2 GB. The log line `DP.exe 1.01b recognised; large address aware: yes/no` tells which case a run is in. The feature was confirmed in the game by the author's tester. A separate tool, `ufx_laa.exe` (`tools/laa_patch.cpp`), is still built and does the same by hand.

## 14. Launcher replacement

The stock `DPLauncher.exe` shows a window with PLAY, Setting and Exit. `modules/launcher_install.cpp` (`[General] ReplaceLauncher=1`) replaces it with a quick-start stub of a few kilobytes that starts `DP.exe` at once; holding Shift opens the original launcher.

- The stub is built from `tools/ufx_play.cpp` into `build/ufx_play.exe`, and the Makefile turns that file into the byte array `src/launcher_stub.h`, which is compiled into the DLL. The stub is linked without a timestamp so that the same source gives the same bytes.
- The swap happens when the game starts, so the first start after installing still shows the stock launcher. The original is kept as `DPLauncher_original.exe`.
- If Steam restores the original, the next game start puts the stub back. `ReplaceLauncher=0` puts the original back.
- The stub starts the game without arguments, and real fullscreen only comes from an argument the stock launcher passes. So with `Borderless=0`, or with DPfix present, the stock launcher is kept.

The DLL itself does nothing inside the launcher process: `Startup()` returns at once there.

## 15. Build and release in brief

**Build.** `make` in `mod/` cross-compiles with `i686-w64-mingw32-g++`. All sources are compiled and linked in one command into `build/X3DAudio1_7.dll`, with `--kill-at` (undecorated export names), `--dynamicbase`, `--nxcompat` and `-s` (symbols stripped). Two small programs are built beside it: `ufx_laa.exe` and `ufx_play.exe`. The DLL depends on every header and on the Makefile, so a flag change rebuilds it.

**Test.** `make test DPEXE=/path/to/DP.exe` (section 5).

**Version.** `kVersion` in `src/base.h`. A test build is stamped "X.Y.Z-testN" for the build and the release number is put back before committing.

**Test builds.** The author cannot run the game, so every change that needs the game goes to a tester as a numbered test archive: the previous release archive with the new DLL and a short note of what to check. The tester returns `ufx.log`, dumps and screenshots.

**Release archive.** The previous release archive plus the new DLL, the licence, the short read-me with its version line bumped, the quest editor page (`UltimateFix/editor/index.html`, from `mod/editor/`), the interface language files (`UltimateFix/lang`), DPQuest Studio (`UltimateFix/studio/DPQuestStudio.exe`, built from `mod/studio/`), the bundled texture mod `UltimateFix/mods/Fix` by Darkanioid1997 (shipped with his permission), and the pad icon files. Nothing else: no sources, documents, saves, ini or logs.

**Release routine.** Update the version lines and the "What's new" sections of the README in both languages (only the two newest versions stay there; older ones move to the changelog files). Commit, push first, and compare the pushed head with the remote before tagging; the notes record that a failed push once led to a tag on an older commit. Then create the GitHub release from that commit with notes in Ukrainian and English. The project site is updated by hand afterwards.

## 16. The F10 panel: layout table and interface languages

Release 0.8.0 replaced the flat list of pages with a panel of sections and tabs: a home page with ready presets, a "Basic / All" switch, a search (Ctrl+F), one line of description under every setting, and tools (photo mode, free camera, quest editor) that open as windows of their own. The new panel, the language list and the mod library were confirmed in the game by the project owner. Release 1.0.0 drew it anew over the whole screen: sections across the top, tabs under them, the list at the left and the description at the right, with the Fira fonts and pictures from `UltimateFix\fonts` and `UltimateFix\menu` (without those folders it falls back to a Windows font and plain tiles). Two pieces of its construction matter to anyone who adds a setting.

### The layout table

A setting is still one `Item` in one of the arrays of `src/ui/menu.cpp` (label in Ukrainian and English, the `Config` field, kind, range, ini section and key, long description). Where it appears is not decided there. `src/ui/menu_layout.h` holds one line per setting:

```cpp
struct Place {
    const wchar_t* label;  // the row's Ukrainian label
    PageId page;           // the tab it stands on
    int more;              // 1 = only in the "All" view
    Tr brief;              // the one line under its name, in both languages
};
```

`PageId` lists the tabs in screen order: the home page; four tabs of Graphics (screen, sharpness, light and shadows, colour and style); four of Controls; four of Game and world (gameplay, map and marker, distance, experimental); two of Mods; five of Multiplayer (lobby, servers, places, races, try it alone); Tools with the cheats and guide pages; and System (fixes, saves, diagnostics, panel, language, about). The order of the lines is the order of the rows on the screen.

`tools/check_layout.py`, run by `make test`, reads both files and fails on a setting without a line, a line that names no setting, a setting placed twice, or two settings with one label. Adding a setting therefore means adding its `Item` and its line; forgetting the second stops the tests.

The row "Graphics quality" suggests one of three graphics presets from the name of the video card and the width of the monitor (`src/recommend.h`, host-tested): integrated graphics get the light one, recent cards the quality one at up to 1920 pixels of width and the balanced one above, an unrecognised card gets no suggestion. Nothing changes until the player applies the choice.

### Interface languages

Ukrainian and English are built into the code: every text is written as a pair. Since 0.8.0 any further language is a file, `UltimateFix\lang\<code>.json`: a flat JSON object that maps the English text to its translation, with `"_name"` as the language's own name.

- **Where the lookup happens.** Not in the menu's code. When a language file is chosen, the code writes its English texts as always and the overlay translates the finished string at the moment it is drawn (`src/ui/l10n.cpp`, with a small cache). The texts in the code stay as they are.
- **Formatted texts.** A text made with a format ("Default: %s") is matched against the English template, and the values found are put into the translation by the mod's own code. A translator's string is never handed to `wsprintf`, so no language file can crash the game or write past a buffer. A line made of parts joined by a separator is translated part by part. A missing or unchanged line shows in English.
- **Loading.** `[Menu] LanguageFile=<code>` names the file in use (written by the language list of the panel). The folder is read again every time the menu opens, so a new or edited file is used without a restart. `en.json` and `uk.json` in that folder are the template and a reference; editing them does not change the built-in languages. The log line `lang: <code>.json in use, N lines` tells what was read, and a line the reader does not understand is reported by its number, with everything before it kept.
- **Limits.** A file of at most 1 MB, 3000 entries, 12 characters of language code, 16 files. Right-to-left scripts are not supported. Text is drawn with the fonts installed on the system; lines in Chinese, Japanese and Korean may break between any two characters.
- **Keeping the template current.** `tools/extract_lang.py` writes `lang/en.json` and `lang/uk.json` from every place in the sources where a Ukrainian and an English string stand side by side; with `--check` (part of `make test`) it fails when the files no longer match the sources.

The reader and the template matching are in `src/l10n.h`, which includes no Windows headers and is tested on the host (`tests/test_l10n.cpp`). The guide for translators is `lang/README.md`.

**Status.** The language list and Japanese glyphs were seen in the game by the project owner. No community translation has been played through; Chinese and Korean text has not been looked at in the game.

## Sources in the code

- `src/main.cpp`: entry point, host check, paths, start-up order, SafeMode and Bisect gates.
- `src/proxy.cpp`, `src/proxy.def`: the exports, forwarding, the audio guard and surround.
- `src/patch.cpp`: `BytesMatch`, `WriteCode`, `SwapImport`, `AllocStub`, `PatchCall`, `PatchJump`, `UserAddressEnd`.
- `src/pe.cpp`: `IsSupportedBuild`, `HasLargeAddressAware`, `FindImportSlot`.
- `src/sites.h`: `SiteDef`, `ImportDef`, `TailDef`, `kAllSites`, `kAllTails`, `kImports`.
- `src/stubs.h`: the stub builders.
- `src/rt.cpp`: the four C functions the compiler may call.
- `src/log.cpp`: the logger and timing helpers.
- `src/config.cpp`: default ini text, `LoadConfig`, migrations, SafeMode overrides.
- `src/base.h`: `Config`, `kVersion`, declarations of every module's interface.
- `src/hash.h`, `src/inflate.h`, `src/mipgen.h`: freestanding helpers shared with host tests.
- `src/modules/display.cpp`: the Present and pre-Reset hooks and the per-frame layer.
- `src/modules/crash_handler.cpp`, `diagnostics.cpp`, `stability.cpp`, `crash_guards.cpp`: examples used above and the watchdog thread.
- `src/modules/updater.cpp`, `laa_self.cpp`, `launcher_install.cpp`, `cpu_tweaks.cpp`.
- `src/modules/experimental.cpp`: the `[Experimental]` install rule.
- `src/ui/menu.cpp`, `src/ui/menu_layout.h`, `tools/check_layout.py`, `src/recommend.h`: the panel and its layout table.
- `src/l10n.h`, `src/ui/l10n.cpp`, `tools/extract_lang.py`, `lang/README.md`: interface languages.
- `tools/gog_map.py`, `tools/gog_apply.py`, `tools/gog_common.py`, `tools/gog_map.json`: the GOG copy.
- `src/d3d/trace.cpp`: the Direct3D layer.
- The header comment of every file under `src/modules`, `src/ui` and `src/d3d` (the module map).
- `tests/verify_sites.cpp`, `tests/dump_stub.cpp` and the other files under `tests/`.
- `Makefile`; `README.md` (sections "Installation", "If something goes wrong", "Development").
- The project's build and release notes and lessons list (kept outside the repository).
