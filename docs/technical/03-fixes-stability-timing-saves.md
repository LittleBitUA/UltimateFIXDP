# 03. Fixes: stability, timing, loading and saves

This document lists every fix of UltimateFIXDP that deals with time (the game clock, frame pacing, physics at a high frame rate), with hangs and crashes, with the game's worker threads, with loading times, with memory and with the save file. Each fix says what a player saw, what the code of `DP.exe` 1.01b (Steam, 32-bit, image base 0x400000) does wrong, what the mod changes, where the mod's code is, and whether the fix was seen working in the game. The author of the mod cannot run the game: the causes come from static reverse engineering and from comparing the PC port with the Xbox 360 original, and a tester plays the builds. So "confirmed in the game by the tester" means the tester said so, "not confirmed in the game" means the fix shipped on the strength of the analysis and of host tests only, and "cannot be reproduced on purpose" means the fix answers a crash known from a player's dump that nobody can trigger at will. The mod's own mistakes are part of the record and are described as such.

Conventions: addresses are virtual addresses in `DP.exe` 1.01b, written `0x5E19E0`; a function is named by its address, `FUN_005E19E0`. An ini key is written `[Section] Key=default` and lives in `UltimateFix.ini`. Every patch is applied only when the bytes at the place are exactly the expected ones (`src/sites.h`); otherwise the fix is skipped and the log says so.

## Contents

1. [Time and frame pacing](#1-time-and-frame-pacing)
   - [1.1 The "only a reboot helps" slowdown](#11-the-only-a-reboot-helps-slowdown)
   - [1.2 Timer resolution](#12-timer-resolution)
   - [1.3 Frame pacing and the frame-time rounding](#13-frame-pacing-and-the-frame-time-rounding)
   - [1.3a Game speed without a limit at 61..139 frames a second (0.8.0)](#13a-game-speed-without-a-limit-at-61139-frames-a-second-080)
   - [1.4 The game clock and the mode switch](#14-the-game-clock-and-the-mode-switch)
   - [1.5 Time stands still in the F10 menu and the photo mode](#15-time-stands-still-in-the-f10-menu-and-the-photo-mode)
   - [1.6 High-FPS physics: whole steps](#16-high-fps-physics-whole-steps)
   - [1.7 Tick counters above 120 FPS](#17-tick-counters-above-120-fps)
   - [1.8 Physics step cap (PhysicsSteps)](#18-physics-step-cap-physicssteps)
   - [1.9 AutoRecover (experiment)](#19-autorecover-experiment)
   - [1.10 Zero frame delta](#110-zero-frame-delta)
   - [1.11 Zero-frame menus](#111-zero-frame-menus)
   - [1.12 The waggle QTE gauge](#112-the-waggle-qte-gauge)
   - [1.13 x87 precision kept at 24 bits (PinFpu)](#113-x87-precision-kept-at-24-bits-pinfpu)
   - [1.14 The tumbling dart](#114-the-tumbling-dart)
   - [1.15 The flies round a dirty suit](#115-the-flies-round-a-dirty-suit)
   - [1.16 Steps that sound several times](#116-steps-that-sound-several-times)
   - [1.17 Poses that tremble at the end of a motion](#117-poses-that-tremble-at-the-end-of-a-motion)
   - [1.18 The pendulum of a clock](#118-the-pendulum-of-a-clock)
2. [The 45 FPS problem: the missing-pad poll](#2-the-45-fps-problem-the-missing-pad-poll)
   - [2.1 ThrottleMissingPad](#21-throttlemissingpad)
   - [2.2 PadPollThread](#22-padpollthread)
   - [2.3 OnlyFirstPad](#23-onlyfirstpad)
   - [2.4 RemoveExtraJoyPoll](#24-removeextrajoypoll)
3. [Crashes and hangs in the game's code](#3-crashes-and-hangs-in-the-games-code)
   - [3.1 Crash after cutscenes: the navigation node lookup](#31-crash-after-cutscenes-the-navigation-node-lookup)
   - [3.2 The NULL navigation node](#32-the-null-navigation-node)
   - [3.3 The second navigation lookup (0.7.19)](#33-the-second-navigation-lookup-0719)
   - [3.4 Residents moved to (0, 0, 0): the route-keep stubs](#34-residents-moved-to-0-0-0-the-route-keep-stubs)
   - [3.5 The weed pool crash at a level change](#35-the-weed-pool-crash-at-a-level-change)
   - [3.6 The NaN trap](#36-the-nan-trap)
   - [3.7 Resource read guards](#37-resource-read-guards)
   - [3.8 The stale player pointer (0.7.18)](#38-the-stale-player-pointer-0718)
4. [Threads](#4-threads)
   - [4.1 The loader wait (FasterLoading)](#41-the-loader-wait-fasterloading)
   - [4.2 SerialSetThread, the bug it caused in 0.7.1–0.7.13, and its repair in 0.7.14](#42-serialsetthread-the-bug-it-caused-in-0710713-and-its-repair-in-0714)
   - [4.3 The world-building queue watch](#43-the-world-building-queue-watch)
   - [4.4 RouteFlushWait](#44-routeflushwait)
   - [4.5 No "not responding" ghost window](#45-no-not-responding-ghost-window)
5. [Sound](#5-sound)
   - [5.1 Sound libraries pinned (PinAudio)](#51-sound-libraries-pinned-pinaudio)
   - [5.2 The X3DAudio guard](#52-the-x3daudio-guard)
   - [5.3 Surround on more than two channels](#53-surround-on-more-than-two-channels)
6. [Alt+Tab and device reset](#6-alttab-and-device-reset)
   - [6.1 ResetRefreshFix](#61-resetrefreshfix)
   - [6.2 The device-reset hang of 0.7.19](#62-the-device-reset-hang-of-0719)
7. [Memory and the processor](#7-memory-and-the-processor)
   - [7.1 4 GB of address space (AutoLargeAddress)](#71-4-gb-of-address-space-autolargeaddress)
   - [7.2 The memory line and the low-memory notice](#72-the-memory-line-and-the-low-memory-notice)
   - [7.3 CPU scheduling](#73-cpu-scheduling)
8. [Start-up and loading times](#8-start-up-and-loading-times)
   - [8.1 Mipmaps built in memory (0.7.18)](#81-mipmaps-built-in-memory-0718)
   - [8.2 SkipIntro](#82-skipintro)
9. [Save protection](#9-save-protection)
   - [9.1 Atomic write of dp.sav](#91-atomic-write-of-dpsav)
   - [9.2 Dated, named, compressed backups](#92-dated-named-compressed-backups)
   - [9.3 Restore of a damaged dp.sav and the content check](#93-restore-of-a-damaged-dpsav-and-the-content-check)
10. [Diagnostics](#10-diagnostics)
    - [10.1 Crash handler](#101-crash-handler)
    - [10.2 Hang watchdog](#102-hang-watchdog)
    - [10.3 Sampling profiler](#103-sampling-profiler)
    - [10.4 Long-session hint and the sound request pool](#104-long-session-hint-and-the-sound-request-pool)
    - [10.5 Failed CreateDevice, SafeMode and Bisect](#105-failed-createdevice-safemode-and-bisect)
    - [10.6 The FPS panel and the frame statistics panel](#106-the-fps-panel-and-the-frame-statistics-panel)
    - [10.7 The frame time breakdown in the log](#107-the-frame-time-breakdown-in-the-log)
11. [Summary table](#11-summary-table)

---

## 1. Time and frame pacing

Background for the whole section. The game measures a frame with `QueryPerformanceCounter`, turns the counter into seconds as a `double` in `FUN_00701040`, and derives the frame delta `dt` as a `float` at `0x014AFFE0`, counted in steps of 1/60 s (`dt` = 1.0 at 60 frames per second). `WinMain` (`FUN_00700650`) rounds a delta whose fraction is 0.5 or more up to the next whole number (`0x700B92`). The x87 unit runs in 24-bit precision because the game creates its Direct3D 9 device without `D3DCREATE_FPU_PRESERVE`. The console never sees a delta below 1: its delta is a whole number of screen refreshes.

### 1.1 The "only a reboot helps" slowdown

- **Symptom** — after days of Windows uptime the game stutters and slows down, and only a reboot of the PC cures it.
- **Cause** — `DP.exe` converts the raw performance counter to seconds with x87 arithmetic in 24-bit precision. The raw counter counts from Windows boot, so after days of uptime a 24-bit mantissa can no longer resolve one frame. Every consumer in `DP.exe` uses the counter only as a difference (or as entropy for the stack cookie).
- **Fix** — the import slot of `QueryPerformanceCounter` (`KERNEL32.dll`, slot at `0x76E080`) is replaced by a hook that returns the counter relative to the start of the game, starting at one second so that no consumer ever sees zero. The C runtime's `___security_init_cookie` (`0x75C4DE`..`0x75C560`) is recognised by its return address and keeps the raw value. `[Time] RelativeQpc=1`.
- **Code** — `src/modules/qpc_time.cpp`.
- **Status** — confirmed in the game by the tester.

### 1.2 Timer resolution

- **Symptom** — uneven frame pacing; every `Sleep` in the game or the mod lasts up to a whole default timer quantum (about 15.6 ms).
- **Cause** — the game never asks Windows for a finer timer.
- **Fix** — `timeBeginPeriod(1)` at start-up. The frame limiter (1.3) and the 1 ms loader wait (4.1) rely on it. `[Time] TimerResolution=1`.
- **Code** — `src/main.cpp` (`Startup`).
- **Status** — not confirmed in the game (not listed among the items the tester confirmed on their own).

### 1.3 Frame pacing and the frame-time rounding

- **Symptom** — on a 75–144 Hz screen the whole game (physics, cars, animations) runs faster than real time: 1.25 times at 75 Hz, twice at 120 Hz.
- **Cause** — `WinMain` (`FUN_00700650`, `0x700B92`) rounds a frame delta of 0.5..0.99 steps up to a whole step. A frame of 8.3 ms (120 Hz) is 0.5 steps and is counted as a whole one. From about 140 Hz up the frames are shorter than half a step and are not rounded (those are handled by 1.6 and 1.7).
- **Fix** — the game's frame-time call at `0x700A1A` (`push 0 / call FUN_00701040`) is replaced by a call of the mod's `FrameClock`. `[Time] FramePacing` selects the mode:
  - **0 (default), no limit.** The game gets real time. On a screen of 61..139 Hz, where the rounding would speed the game up, the mod keeps the limit of mode 1 by itself and writes that to the log.
  - **1, frame limit.** 60 frames per second on average at any refresh rate. The wait sits in front of the one `Present` call of the game (`0x6CC9F5`). Without vsync the Presents follow a fixed grid of 1/60 s; when the Present is seen to wait for the screen refresh, each frame is held for a whole number of refreshes (hz/60 on average, for example 2,2,3,2,3 at 144 Hz), and the mod falls back to the grid when the Present turns out not to wait. The game keeps real time, but a short frame is handed over already rounded to the whole number of steps nearest to the time passed (at least one), and the next delta is measured from the value handed out, so the game's own rounding never accumulates. The clock is computed from the counter in 53-bit arithmetic (`Seconds53`), since the game's own division runs in 24 bits and keeps only about half a millisecond after an hour of play.
  - **2 and 3, virtual clock.** The game sees a clock that advances in whole steps of 1/60 s: 30 frames per second like the console (mode 2) or up to 60 (mode 3). Long stalls are cut out of that clock. Both hitch when the game cannot hold 60.
  The wait uses a high-resolution waitable timer when Windows has one and spins only the last 0.7 ms (1.5 ms without one). The refresh rate is that of the monitor the game window is on.
- **Code** — `src/modules/frame_pacer.cpp`, `src/pacer.h` (the arithmetic, tested on the host by `tests/test_pacer.cpp`).
- **Status** — not confirmed in the game for the limit itself; the unlocked default together with HighFpsPhysics was confirmed by the tester at 180 FPS. History: the default was 1 in the 0.5.x builds (an old ini was migrated once) and became 0 again in 0.7.0, when the automatic limit for 61..139 Hz made "no limit" safe. An earlier rule of mode 1 handed out real time below a fraction of 0.49; on a 75 Hz screen a third of the frames then got a fractional step and the game's whole-tick counters ran at 0.88 of real time. That was the mod's own shortcoming and is the reason every frame now gets a whole number of steps.

### 1.3a Game speed without a limit at 61..139 frames a second (0.8.0)

- **Symptom** — with no frame limit on a 144 or 180 Hz screen, the game runs too fast whenever a heavy picture pulls the frame rate down into 61..139 frames a second: up to twice at 120, and less the nearer the rate is to 60 or 140.
- **Cause** — the same rounding as in 1.3. The automatic limit of mode 0 looks at the screen's refresh rate, so on a screen of 140 Hz or more it leaves the game unlimited; but the game rounds by the length of each frame, not by the screen. A frame of 0.5..0.99 steps is counted as a whole step whatever the screen is, and one of 1.5..1.99 as two.
- **Fix** — in mode 0 `FrameClock` looks at the delta it is about to hand out. A delta the game would round up (a fraction of half a step or more, below seven steps) is handed out already as that whole number of steps, and the next delta is measured from the value handed out, so the time the game was given too early is taken off the frames that follow instead of being added again. When the game is ahead of the real clock by a whole frame, it gets a sliver (0.02 of a step) until the clock catches up. A delta the game does not round is left alone, so above 140 frames a second and at 60 and below nothing changes. No setting; part of the unlimited mode.
- **Code** — `FrameClock` in `src/modules/frame_pacer.cpp`.
- **Status** — not confirmed in the game (0.8.0).

### 1.4 The game clock and the mode switch

- **Symptom** — after changing the pacing mode in the menu the game could spin for seconds ("not responding").
- **Cause** — the mod's own design: the whole-step clock of modes 2 and 3 cuts loading stalls out of its time, so it runs behind real time by seconds or minutes. Switching to real time would hand the game that whole difference as one frame.
- **Fix** — at a mode change the value last handed to the game becomes the new starting point; the clock never goes backwards and never jumps (`FrameClockOut`). The log notes a difference above 50 ms.
- **Code** — `src/modules/frame_pacer.cpp`.
- **Status** — not confirmed in the game.

### 1.5 Time stands still in the F10 menu and the photo mode

- **Symptom** — with the mod's menu open or in the photo mode the world should stop; freezing the clock alone left a car rolling.
- **Cause** — the game steps its PhysX scene from the main thread (`FUN_006EB3C0`, called at `0x6C6CA7` from the world update `FUN_006C5FF0`) whatever the clock says, and `NxScene::simulate(0)` is not a pause.
- **Fix** — the seconds spent in the pause are cut out of the clock the game sees, so nothing moves and nothing jumps afterwards, and the call at `0x6C6CA7` goes through `PhysicsStepHook`, which skips the step while frozen (no actor moves and the scene is not fetched, as in the game's own pause). The photo mode can "thaw" a few frames when a costume or pose request needs the loaders to run. `[Time] PauseInMenu=0` (the photo mode freezes by its own switch, `[FreeCam] FreezeGame=1`). These pauses produce frames of zero length, which is why 1.10 is always installed.
- **Code** — `src/modules/frame_pacer.cpp`, `src/modules/phys_freeze.cpp`.
- **Status** — not confirmed in the game as a separate item.

### 1.6 High-FPS physics: whole steps

- **Symptom** — above 120 FPS a car drives frames/60 times too fast (three times at 180 FPS), burns fuel faster, and its inner timers stand still.
- **Cause** — `FUN_006EACE0` picks the number of fixed PhysX steps of 1/60 s from the frame delta: one for a delta up to 1.5, two up to 2.5, three up to 3.5, else four. A frame never gets less than one step, so a frame shorter than half a step (not rounded by `WinMain`) still moves the physics by a whole step, while everything that moves by `speed * dt` keeps real time. The car's control function (`FUN_0054AAE0`, called at `0x546B53`) works per call: wheel torques are `torque * dt`, a push down is added, at least 0.1 fuel is burnt, tick counters take `(int)dt`.
- **Fix** — a per-frame plan (`StepPlan` in `stepplan.h`): the time of short frames (0 < dt < 1) is gathered, and a frame gets a physics step only when a whole step has passed. The plan is made where the tick `FUN_00401A70` calls the world update (`0x401B6E` and `0x401B9F`, both hooked) and is the same for everything in that update:
  - in a frame without a step the physics call (`0x6C6CA7`) and the car's control (`0x546B53`) are skipped;
  - in a frame with a step both run with a delta of exactly one step, as at 60 FPS (the global frame delta is set for the call and put back);
  - the car's update after the step (`FUN_005502C0`, called at `0x547220`) stores `position - previous position` at car+0x127C; in a frame without a step that would be zero and the odometer, the fuel and the "car moves" test would see a standing car, so the movement of the last step is kept;
  - the physics warm-up request (byte at `0x1481340`, cleared by the game in the same frame) is carried to the next frame that has a step;
  - the car's sound ramps (tyre squeal at `0x54C877`, engine volume rise at `0x54C35B`, idle volume fall at `0x54C336`), which the game moves by a constant per frame, have their operand pointed at a double of the mod: the game's constant times the frame's share of a step.
  A frame of a whole step or more (60 FPS and below, the frame limit, the whole-step clocks) gets no plan and every hook passes straight through. Nothing is patched unless every site matches. `[Time] HighFpsPhysics=1`, switched at once.
- **Code** — `src/modules/phys_freeze.cpp`, `src/stepplan.h` (host-tested), `BuildCarTicksStub` in `src/stubs.h`.
- **Status** — confirmed in the game by the tester at 180 FPS (0.7.0). The comment in the default ini still says "not tested in the game yet"; the tester's confirmation is later than that text.

### 1.7 Tick counters above 120 FPS

- **Symptom** — above 120 FPS timers of NPCs, enemies, effects, doors and menus stand still; car timers too.
- **Cause** — 92 places in the game do `fld dword [frameDelta] / call _ftol2` (`0x74ED60`), that is `(int)dt`. For a frame shorter than half a step the result is 0 and the counter fed by it never advances.
- **Fix** — in 88 of them the 6-byte `fld` becomes a call of one stub that loads the ticks of the frame's plan (1.6) while a plan is in force and the frame delta itself otherwise: 10 in the car code outside its control function (`kSiteCarTicks`, for example `0x558F11`, `0x559067`, `0x557F9D`) and 78 in the rest of the game (`kSiteGameTicks`). The remaining four are inside the car control functions (`0x556638`, `0x5571A1`, `0x5571D8`, `0x551380`), which already run with a delta of exactly one step under the plan. Each of the 78 is patched on its own, so one that another mod changed is simply left out. Nothing changes at 60 FPS and below. Part of `[Time] HighFpsPhysics=1`.
- **Code** — `src/modules/phys_freeze.cpp`, `src/sites.h` (`kSiteCarTicks`, `kSiteGameTicks`), `src/stubs.h` (`BuildCarTicksStub`).
- **Status** — confirmed in the game by the tester together with 1.6 (the car, doors, animations and timers at their normal speed at 180 FPS); the 78 sites were not checked one by one.
- **Thirteen more (0.8.1, experimental)** — a later search found the same load where `_ftol2` follows a few instructions further on, which the first search had missed: 13 sites (`kSiteMoreTicks`), the play time counter among them by the release notes. With `[Experimental] MoreTickCounters=1` (default 0, restart needed) each gets the same stub, checked on eleven bytes and patched on its own; the log line is `physics steps: N of 13 more tick counters (experimental)`. A fourteenth candidate at `0x4DDCB5` uses `fadd` and is left out. Not confirmed in the game. The list of sites is in [09, section 12](09-xbox-360-comparison.md#12-thirteen-more-tick-counters).

### 1.8 Physics step cap (PhysicsSteps)

- **Symptom** — a suspected spiral at low frame rates that ends near 20 FPS.
- **Cause** — hypothesis only: each extra fixed physics step of a slow frame makes the frame longer, which asks for still more steps next frame. The ini text itself says "a guess, the real cause of the lag was found elsewhere" (section 2).
- **Fix** — the delta given to the physics step is capped so that at most 1, 2 or 3 steps run per frame. With 1 the physics runs slower than real time below 60 FPS. `[Time] PhysicsSteps=0` (off, the game's own behaviour).
- **Code** — `src/modules/phys_freeze.cpp` (`PhysicsStepHook`).
- **Status** — not confirmed in the game; kept as an option, off by default.

### 1.9 AutoRecover (experiment)

- **Symptom** — a low frame rate that came back to normal after opening and closing the F10 menu.
- **Cause** — the mod's own earlier misreading. The recovery with the F10 menu was traced to the pad poll, which is skipped while the menu is open (section 2), not to the clock or the physics.
- **Fix** — when 60 frames in a row are slow (over 30 ms, or over 60 ms in the 30 FPS mode), the game clock and the PhysX step are held for 4 frames, at most once per 20 seconds. Marked in the source as "not proven to help". `[Time] AutoRecover=0`.
- **Code** — `src/modules/frame_pacer.cpp` (`RecoverTick`).
- **Status** — not confirmed in the game; off by default, kept as an experiment.

### 1.10 Zero frame delta

- **Symptom** — the game freezes for good.
- **Cause** — `FUN_0058C6F0` computes a movement speed as `distance / frameDelta` at `0x58CB09` (`fld [esp+10h] / fdiv [0x014AFFE0] / fstp [esi+4E4h]`). With a delta of exactly zero the result is NaN or INF; later movement code multiplies it into angles, and the angle normalisation `FUN_00409E90` answers a NaN with an endless loop (3.6). The analysis notes list three ways a zero delta appears in the unmodified game: the very first frame, the event mode at 60 FPS and above, and the 24-bit quantisation after a long uptime. The mod's own pauses (1.5) produce them as well.
- **Fix** — the three instructions are replaced by a jump to a stub that divides by 1.0 (keeps the distance) when the delta is +0 or -0; registers and flags are left as the original leaves them. `[Fixes] ZeroDeltaGuard=1`; the guard is installed even with 0, because the mod's own pause hands the game frames of zero length (the log says so).
- **Code** — `src/modules/zero_delta.cpp`, `BuildZeroDeltaStub` in `src/stubs.h`.
- **Status** — not confirmed in the game.

### 1.11 Zero-frame menus

- **Symptom** — "cannot take items out of the toolbox": the toolbox drops back to the WEAPONS/ITEMS choice; the side missions list or the map's mission view hang on an empty screen whose buttons do nothing. Seen after days of Windows uptime and at hundreds of frames per second.
- **Cause** — the panels of the pause menu and of the toolbox fade with `alpha += speed * dt`, clamped to 0..1, and take `alpha == 0` as "this panel has closed". Opening a panel sets alpha 0 and speed +0.1, so a first frame with `dt == 0` leaves alpha at 0 and the panel counts as closed before it was shown. Four places:
  - V1 / V1b: the fade helpers `FUN_006474B0` (toolbox) and `FUN_0064F130` (pause menu) hold a channel during the start delay while `speed * dt > 0` (`fmul st,st(1)` at `0x6474F7` and `0x64F177`, then `fcomp` with 0.0). At `dt == 0` the hold lets go and the helper answers "faded".
  - V2: `FUN_006584D0` (map page), substate 4, the side missions list: the "alpha == 0" branch at `0x658588` sets the list speed [esi+0x9524] to 0 and keeps the substate, so alpha stays 0 for good.
  - V3: substate 3, the mission view of the map: the `jnp` at `0x65897C` takes the "closed" branch at `0x658B38`, which stores 0.0 as the panel speed [esi+0x951C].
- **Fix** — V1 / V1b: the two-byte `fmul` is replaced by NOPs, so the sign of the speed alone decides, which is the same answer for every `dt > 0`. V2: the branch jumps to a stub; a panel at alpha 0 with a positive speed waits for the next frame through the function's common exit (`0x659B1B`), otherwise the game's branch runs. V3: only the 4 offset bytes of the `jnp` change, to a stub with the same test. Each place is checked and patched on its own. `[Fixes] ZeroFrameMenus=1`. `[Debug] ForceZeroFrame=N` makes every Nth frame a zero-length one to reproduce the bug.
- **Code** — `src/modules/small_fixes.cpp` (`InstallZeroFrameMenus`), `BuildSideListHold` and `BuildMissionViewHold` in `src/stubs.h`, `ForcedZeroFrame` in `src/modules/frame_pacer.cpp`.
- **Status** — not confirmed in the game.

### 1.12 The waggle QTE gauge

- **Symptom** — at a high frame rate the stick-waggle QTE (alternate A/D or the left stick) cannot be won: it runs out of time.
- **Cause** — in player state 0x7D the gauge at +0x8C4 grows by the stick travel of the frame times the frame delta (`fmul dword [0x014AFFE0]` at `0x4EB60E`). The travel of one A-to-D swap does not depend on the frame rate, so at 180 FPS a swap counts a third.
- **Fix** — the multiply becomes a call of a stub that multiplies by `max(dt, 1)`: as the game at 60 FPS and below. `[Fixes] QteFix=1` (0.7.1; the switch since 0.7.2).
- **Code** — `src/modules/stability.cpp`, `BuildQteGaugeStub` in `src/stubs.h`.
- **Status** — not confirmed in the game. The tester once felt the game "faster after the QTE"; the stub only reads the delta, and nothing was found.

### 1.13 x87 precision kept at 24 bits (PinFpu)

- **Symptom** — with another Direct3D implementation (DXVK) or a Windows compatibility mode, the aim stops following at its limit.
- **Cause** — code of the port compares float32 values with x87 registers for exact equality (the aim limit, `0x53C18C` and `0x53C3B6`), which holds only at the 24-bit precision a plain Direct3D 9 device sets. Other environments can leave 53 or 64 bits.
- **Fix** — once per frame the control word of the main thread is read and its precision bits are set back to 24 when they differ; the first correction is logged. The mod's own clock does its arithmetic in a 53-bit block of its own and is not affected. `[Fixes] PinFpu=1` (0.7.0). A separate, older option replaces the exact compares by compares with a tolerance (`[Gameplay] AimTolerance=0`, described in document 04).
- **Code** — `src/modules/stability.cpp` (`StabilityFrame`).
- **Status** — not confirmed in the game.

---

### 1.14 The tumbling dart

- **Symptom** — at a high frame rate a dart of the dart gun flips end over end in the air (a player's recording at 150 to 200 FPS: point up, point down, up and down again within half a second).
- **Cause** — in the step of a dart (`FUN_00569360`), two things:
  - the pitch (+0x474) of a dart at full speed is `-atan2` of how far its tip (node 4) moved since the last frame (`0x569764`). The pitch turns the node the tip hangs on, so it moves the tip itself. At 60 FPS the flight of a frame is longer than that; at 150 to 200 FPS it is not, the pitch feeds on itself and the dart flips. The formula divides by the whole length of the way, so the pitch itself never passes 45 degrees: the point swings up and down between those limits. The game's own bytes run in an emulator with a model of the tip show it: steady at 30 FPS, swings from frame to frame at 120 to 200 FPS, none with the fix. The ray that looks for the hit goes from the old tip to the new one, so it swings with it. The flight in slow motion (the last dart of a round, flag +0xD8 of the mini game, `FUN_00603A60`) takes the pitch from the velocity and is steady;
  - the turn about its own axis (+0x47C) grows by pi/10 every frame, with no delta (`fadd qword [0x777460]` at `0x5697F9`, in slow motion `0x569751`): 3 turns a second at 60 FPS, 10 at 200.
- **Fix** — the 48 bytes at `0x569764` that take the tip's movement load the velocity instead (+0x464, +0x468 plus the fall +0x484, +0x46C) into the same places; both adds of the turn are taken out. `[Fixes] DartSpinFix=1`, switched at once. Taking out the turn alone is not enough: the dart still tumbles.
- **Code** — `src/modules/stability.cpp` (`InstallDartSpinFix`), `kSiteDartSpin` and `kDartStraight` in `src/sites.h`.
- **Status** — confirmed in the game by a player (Steam version, 150 to 200 FPS). Not run on the GOG version; its addresses in `tools/gog_map.json` were checked against the GOG `DP.exe` by `tools/gog_map.py`. Contributed by Hat-Skeleton (pull request 48, 1.0.5).

### 1.15 The flies round a dirty suit

- **Symptom** — the flies that come when the suit's dirtiness is at 100 rush at a high frame rate.
- **Cause** — `FUN_004550A0` makes them (up to 20, one more every hour of the game), and the step of each, `FUN_004FC970`, has no frame delta: every frame a fly turns to York by 4 to 8 degrees (`0x4FC9D6`) and goes 0.5 to 1.5 units on (`0x4FCADF`). That is 60 units a second at 60 FPS and 200 at 200 FPS.
- **Fix** — both are multiplied by the frame delta, the turn and the step alike, so a fly's circle stays as wide as it was. In a model of the step the speed is 60 units a second and the median distance from York 11 units at 30, 60, 120 and 200 FPS. `[Fixes] SuitFliesFix=1`, switched at once.
- **Code** — `src/modules/stability.cpp` (`InstallSuitFliesFix`), `BuildThenTimesDelta` in `src/stubs.h`, `kSiteSuitFlies` in `src/sites.h`.
- **Status** — confirmed in the game by a player (Steam version). Not run on the GOG version; its addresses were checked against the GOG `DP.exe` by `tools/gog_map.py`. Contributed by Hat-Skeleton (pull request 49, 1.0.5).

### 1.16 Steps that sound several times

- **Symptom** — at a high frame rate footsteps distort, as if several played at the same time.
- **Cause** — a motion carries marks (34h bytes each: first frame +0Ah, last frame +0Ch, kind +0Eh) for steps, blows, rustling and effects. `FUN_006C31E0` collects those of this frame from the motion's frame before and now, both rounded down. Its last test, `first <= frame <= last` (`0x6C3447`), does not ask whether the rounded frame has changed. The marks of steps and sounds are one frame long, so at 60 FPS each is taken once, and at 120 to 200 FPS the same one is taken in 2 to 3 frames in a row (more when the motion is played slowly), each time with a new sound. York's walk `P001G101` has its steps at 27 and 65, his run `P001G201` at 1 and 23.
- **Fix** — the last test becomes `first <= frame < last`: one byte, the mask of `test ah`. The tests before it already take a mark when the motion passes its first or last frame. In a model of the function a step comes once in a round of the motion at 30 to 200 FPS, and a mark of several frames still lasts as long as it did. It holds for every sound and effect a motion carries, of every character. `[Fixes] MotionSoundFix=1`, switched at once.
- **Code** — `src/modules/stability.cpp` (`InstallMotionMarkFix`), `kSiteMotionMark` and `kMotionMarkOnce` in `src/sites.h`.
- **Status** — confirmed in the game by a player (Steam version, 150 to 200 FPS): footsteps. The rule was also run on all 6,590 marks of `XAM_TIME.PRM` and `XAM_TIME2.PRM` (2,091 motions): at 60 FPS no mark is lost; the one difference is a mark on the last frame of a motion, which the game repeated for as long as the pose was held and which now comes once. Not run on the GOG version; its address was checked against the GOG `DP.exe` by `tools/gog_map.py`. Contributed by Hat-Skeleton (pull request 50, 1.0.6).

### 1.17 Poses that tremble at the end of a motion

- **Symptom** — above 60 FPS the lid of York's lighter shakes while he holds it.
- **Cause** — the step of the animator (`FUN_006B8080`) takes a motion that does not repeat for over when its frame reaches the last one, sets it to the last frame - 1 (`0x6B8332`, and `0x6B8B19` for a motion started in play mode 0) and goes on adding the frame's time. At 60 FPS and below the next step is at least a whole frame, so every frame ends on the same pose. Above 60 it takes several frames to the end again: the pose creeps forward by up to a frame and jumps back. The lighter (item 1CBh, `OIT10031.XMD`) opens with a motion of 7 frames, `OLT1G001.XAM`, that turns the node `N_CAP` by 174 degrees and is still turning at its end: worked out from its keys the lid rocks by 26 degrees at 200 FPS, 24 at 144, 14.5 at 120 and not at all at 60.
- **Fix** — in place of the comparison with the last frame (`0x6B82F1`, and `0x6B8AD7` in play mode 0, which `FUN_00412290` uses for the lighter) a motion that does not repeat and goes forward by less than a frame is over as soon as it is past the last frame - 1. It then stands there, and says in every frame that it is over, as at 60 FPS (before only in every second to fourth). The same holds for every motion of every figure and thing that is played once. It is over up to 1/60 s earlier. Steps of a frame and more and motions that repeat are the game's own. `[Fixes] MotionEndFix=1`, switched at once.
- **Code** — `src/fpsmotion.h` (`MotionEndLimit`), `src/modules/stability.cpp` (`InstallMotionEndFix`), `BuildMotionEndStub` in `src/stubs.h`, `kSiteMotionEnd` in `src/sites.h`.
- **Status** — confirmed in the game by a player (Steam version): the lighter's lid stands still, and small things in general look steadier. Not run on the GOG version; its address is worked out from the code around it.

### 1.18 The pendulum of a clock

- **Symptom** — the pendulums of clocks swing too fast at a high frame rate.
- **Cause** — the step of a clock (`FUN_005611B0`) adds 0.04 degrees to the pendulum's speed (+47Ch) and the speed to its angle (+480h) once per frame, without the frame delta: one swing takes 60 frames. That is 2 seconds at the 30 FPS of the console, as in a real pendulum clock, 1 second at 60 and 0.3 at 200. The hands of a clock that runs wild turn by 2 and 4.9 degrees a frame in the same way.
- **Fix** — the same swing by time: 2 seconds at any frame rate. Simply multiplying by the frame delta would let the swing grow or shrink with the frame rate, so the way between two passes of the middle is worked out as a whole. The wild hands turn as at 30 FPS. The time on the clock is the game's. `[Fixes] ClockFix=1`, switched at once.
- **Code** — `src/fpsmotion.h` (`ClockSwing`), `src/modules/stability.cpp` (`InstallClockFix`), `kSiteClockStep` in `src/sites.h`.
- **Status** — confirmed in the game by a player (Steam version): the pendulum. The wild hands were not looked at. Not run on the GOG version; its addresses are worked out from the code around them.

### 1.19 The screens of TVs

- **Symptom** — the static on the screen of a broken TV flickers too fast at a high frame rate.
- **Cause** — the step of a broken TV (`CObjectBrokenTV`, `FUN_005B5680`) moves its picture to a random place in every frame, without the frame delta: 30 times a second on the console, 200 times at 200 FPS.
- **Fix** — it takes a new place 30 times a second at any frame rate, and in every frame below that. `[Fixes] TvStaticFix=1`, switched at once.
- **A TV that shows a programme** (`CObjectTVScreen`, `FUN_005B5590`) shimmers by design. Its texture holds the picture twice, the second a little darker, and the game goes from one to the other every 2 units of the frame delta: 30 times a second at any frame rate. `[Gameplay] SteadyTvPicture=1` (0 by default, switched at once) multiplies the number of the picture by 0 in place of 0.5 (`0x5B55FE`), so the lighter one stays; the programmes still change with the hour. The monitors (`FUN_005B5540`, `FUN_005B5AA0`) move by time too.
- **Code** — `src/fpsmotion.h` (`TimeAgain`), `src/modules/stability.cpp` (`InstallTvStaticFix`, `InstallSteadyTv`), `BuildTvStaticStub` in `src/stubs.h`, `kSiteTvStatic` and `kSiteTvPicture` in `src/sites.h`.
- **Status** — both confirmed in the game by a player (Steam version). Not run on the GOG version; its addresses are worked out from the code around it.

### 1.20 York trembles in the pause menu and while he smokes

- **Symptom** — while York smokes to pass the time his hands, eyes and hair shake, at any frame rate.
- **Cause** — the scene is a page of the pause menu (`FUN_00662130`, called by `FUN_006516E0`), and the menu builds its stage at 0, -100000, 0 (`0x65218E`). A float goes there in steps of 1/128 of a unit, about a millimetre on York, and the camera is some nine units away. Recorded from a running game: the heights of his bones change only in such steps while the other two axes move smoothly; the motion itself runs evenly.
- **Fix** — the stage stands at -16000, where the steps are 1/1024. The figures, the curtain and the camera take their places from it. It stays under -10000, where the game takes things for fallen out of the world (`0x52ED11`, `0x57BBD0`), and far enough from the world not to have it in view. `[Fixes] MenuStageFix=1`, from the next opening of the menu on.
- **Code** — `kMenuStageHeight` in `src/fpsmotion.h`, `src/modules/stability.cpp` (`InstallMenuStageFix`), `kSiteMenuStage` in `src/sites.h`.
- **Status** — confirmed in the game by a player (Steam version). Not run on the GOG version; its addresses are worked out from the code around them.

## 2. The 45 FPS problem: the missing-pad poll

On some PCs the game sat at about 45 FPS with an idle video card. The mod's own sampling profiler (10.3) found 80% of the frame in `ntdll`: with no gamepad connected, Windows answers `joyGetPosEx(0)` only after looking through the device list (cfgmgr32, kernel calls), and the game asks every frame. The frame rate came back while the F10 menu was open because the pad poll is skipped there. All of the fixes below sit in the mod's hook of the `joyGetPosEx` import (`WINMM.dll`, slot at `0x76E250`).

### 2.1 ThrottleMissingPad

- **Symptom** — about 45 FPS without a gamepad, on some systems.
- **Cause** — the game calls `joyGetPosEx(0)` every frame, and a failed call costs most of the frame.
- **Fix** — a failed answer for pad 0 is reused for half a second, so the slow question is asked on the game thread twice a second. A pad plugged in is noticed within half a second. `[Input] ThrottleMissingPad=1`; used when `PadPollThread=0`.
- **Code** — `src/ui/menu.cpp` (`AskWinmm` and the hook).
- **Status** — confirmed in the game by the tester (45 → 180 FPS in the test).

### 2.2 PadPollThread

- **Symptom** — with the throttle on, a hitch twice a second remained: 18–62 ms per question on some systems.
- **Cause** — the same slow call, now twice a second, still on the game thread.
- **Fix** — a slot whose direct call just failed is handed to a worker thread that asks Windows twice a second; the hook answers at once from the worker's last result. As soon as the worker sees a pad, the game reads it itself every frame again. The time the poll costs on the game thread is logged. `[Input] PadPollThread=1`, switched at once (0.7.9).
- **Code** — `src/ui/menu.cpp`.
- **Status** — not confirmed in the game as a separate item.

### 2.3 OnlyFirstPad

- **Symptom** — a stall of about 60 ms every 20 seconds.
- **Cause** — the game polls joystick slots 0..6 every tick but only ever uses slot 0; polling the empty ones can stall.
- **Fix** — the hook answers `JOYERR_UNPLUGGED` for every slot but 0. `[Input] OnlyFirstPad=1`.
- **Code** — `src/ui/menu.cpp`.
- **Status** — not confirmed in the game.

### 2.4 RemoveExtraJoyPoll

- **Symptom** — none of its own; one more slow call per frame.
- **Cause** — the tick `FUN_00401A70` ends every frame with `joyGetPosEx(0, &<uninitialised stack struct>)` at `0x401CA2`; the result is never read.
- **Fix** — the 13 bytes (`lea / push / push / call`) are replaced by NOPs; the call is stdcall, so the stack stays balanced. `[Fixes] RemoveExtraJoyPoll=1`.
- **Code** — `src/modules/small_fixes.cpp` (`InstallJoyPoll`).
- **Status** — not confirmed in the game.

---

## 3. Crashes and hangs in the game's code

### 3.1 Crash after cutscenes: the navigation node lookup

- **Symptom** — a crash shortly after a cutscene (the crash class the CrashFix mod by Behelit09 addresses).
- **Cause** — `FUN_005E1ED0` (thiscall: navigation table, out, index) reads `node[index]` with no bounds check. An NPC sent to "no waypoint" (-1) after a cutscene reads outside the table and crashes at `0x5E1F3D`. Sibling accessors reject an index above [this+8].
- **Fix** — the first 6 bytes of the function jump to a guard: an index beyond [ecx+8] (unsigned, so negative ones too), other than the two sentinel values the function knows, zeroes `out` and returns 0. `[Debug] CrashGuards=1`.
- **Code** — `src/modules/crash_guards.cpp`, `BuildNavLookupGuard` in `src/stubs.h`.
- **Status** — not confirmed in the game (the idea and the address come from CrashFix; the mod's guard was not triggered on purpose).

### 3.2 The NULL navigation node

- **Symptom** — a second crash of the same class.
- **Cause** — at `0x47F1CB` the code does `cmp word [edi+4],0` with a NULL node pointer in EDI.
- **Fix** — a stub tests EDI first; a NULL pointer takes the path of "zero" with the flags the following `jne` expects. Installed together with 3.1; `[Debug] CrashGuards=1`.
- **Code** — `src/modules/crash_guards.cpp`, `BuildNavNullGuard` in `src/stubs.h`.
- **Status** — not confirmed in the game.

### 3.3 The second navigation lookup (0.7.19)

- **Symptom** — a crash after a long session at `DP.exe+1E1A3C` (`0x5E1A3C`), from a player's dump.
- **Cause** — `FUN_005E19E0` is the same lookup without a result (thiscall, out, index, `ret 8`; 53 callers) and has no bounds check either. The NPC code (`FUN_004D89C0`) asked it for node 0xFFFF ("none").
- **Fix** — its first 6 bytes (`cmp byte [ecx+4],0 / je return`) jump to a guard that zeroes `out` and returns for an index beyond [ecx+8], other than the sentinels. Part of `[Debug] CrashGuards=1`.
- **Code** — `src/modules/crash_guards.cpp`, `BuildNavPosGuard` in `src/stubs.h`, `kSiteNavPosLookup` in `src/sites.h`.
- **Status** — cannot be reproduced on purpose (0.7.19; the cause was read from the dump).

### 3.4 Residents moved to (0, 0, 0): the route-keep stubs

- **Symptom** — a resident vanishes "into nowhere".
- **Cause** — two callers of the resident route lookup `FUN_004D8980` (at `0x4CCD50`, the rider case, and `0x4D1363`) copy its result into the resident's position without looking at its answer. When the lookup fails (the table is not active, or the guard of 3.1 found the index out of range) `out` holds zeros or stack garbage, and the resident jumps to (0, 0, 0).
- **Fix** — each call goes through a stub that copies the resident's own position into `out` when the lookup failed (for the rider case the position of the ridden object when the game would write there). A third caller (`0x47D804`, the walking target) changes the AI and is left alone. Installed with `[Debug] CrashGuards=1` (0.7.1).
- **Code** — `src/modules/crash_guards.cpp`, `BuildRouteKeepStub` in `src/stubs.h`.
- **Status** — not confirmed in the game.

### 3.4a A collision hit that names a polygon its model does not have (0.8.18)

- **Symptom** — a crash right after leaving a house ([#43](https://github.com/LittleBitUA/UltimateFIXDP/issues/43), GOG build): access violation at `0x6CA00F` in the GOG executable, which is `0x6CA50F` in the Steam one.
- **Cause** — `FUN_006CA310` sums up what a body stands on from the list of its collision hits (0x28 bytes each: the polygon number as a 16-bit value at +0, the model's handle at +0x24). The number indexes the model's table 8 (6 bytes a polygon) and table 9 (10 bytes) with no check. In the crash dump the number was 328 and the model had about 32 polygons (table 8 was 192 bytes long), so the read went past the model's data into unmapped memory. Where the stale number comes from is not known; it happened just after the area changed.
- **Fix** — `mov [ebp-1B4h],edx` at `0x6CA4EB`, which stores the number, goes through a stub. Table 8 lies right before table 9 in the model's data, so `number * 6` must be below `table 9 - table 8`; a number that is not is logged (`crash guards: a collision hit names polygon N ...`, ten times at most) and the loop goes on to the next hit at `0x6CA36F`. When table 9 is not after table 8 nothing is checked. No ini key.
- **Code** — `BuildHitPolygonGuard` in `src/stubs.h`, `kSiteHitPolygon` in `src/sites.h`, installed in `src/modules/crash_guards.cpp`.
- **Status** — not confirmed in the game: built from one crash dump.

### 3.5 The weed pool crash at a level change

- **Symptom** — a crash on entering a building, at `DP.exe+55C49` (`0x455C49`), from a player's dump.
- **Cause** — the pool of weed objects (`CObjectWeed`, type 0xA6; manager at [`0x1393354`], made by `FUN_00455AE0`) keeps three list heads at +0x338. "Stop all" (`FUN_00455BA0`) and the destructor (`FUN_00455BF0`, called at a level change from `FUN_005D4500`) call the head's virtual function +0x30 without a check. In the dump the head pointed at memory that was no longer mapped.
- **Fix** — both calls (`0x455BC5`, `0x455C47`) go through a stub that uses the head only while it is still a weed object in mapped, readable memory (its first dword is the vtable `0x77E564`); a stale head is dropped from the list and logged. Part of `[Debug] CrashGuards=1` (0.7.16).
- **Code** — `src/modules/crash_guards.cpp` (`WeedHeadCall`).
- **Status** — cannot be reproduced on purpose; built from one crash dump and not confirmed by the tester. A player (EliParker) reported that he could enter the building afterwards.

### 3.6 The NaN trap

- **Symptom** — a silent, permanent freeze.
- **Cause** — the angle normalisation `FUN_00409E90` (323 calls in 158 functions) contains a deliberate endless loop: after `call __isnan` the code at `0x409EA2` is `test eax,eax / jz 0x409EA8 / jmp $`.
- **Fix** — those 6 bytes jump to a guard: a number goes on at `0x409EA8` as before; a NaN is reported to a worker with the caller's return address, and the function returns 0.0. The log names the caller for the first 20 cases and then every thousandth, so the source of the bad value can be found. `[Fixes] NanTrapGuard=1` (0.7.0).
- **Code** — `src/modules/stability.cpp` (`NanTrapWorker`), `BuildNanTrapGuard` in `src/stubs.h`.
- **Status** — not confirmed in the game.

### 3.7 Resource read guards

- **Symptom** — a silent hang on a loading screen when a packed game file is damaged or the disk cannot read it; in the worst case memory damage.
- **Cause** — two readers unpack an "XZP1" record (16-byte header, then a zlib stream): `FUN_006B0000` for the `DPSERIAL` archives and `FUN_006AF370` for loose files. Both call `FUN_006AF5B0`, and when it returns 0 they free the buffer and jump back to read the same record again with no limit (`0x6B0162`, `0x6AF45A`). Inside `FUN_006AF5B0` the output room of inflate is set to 0x20000 before the loop and again whenever it reaches 0 (`0x6AF61D`, `0x6AF6D9`), while the output pointer keeps advancing: a stream may write any amount into a buffer of the declared unpacked size.
- **Fix** — two guards, both running on the game's loading thread only:
  - **Retry limit.** The retry jump is led through a counter: at most 5 reads of one record, 15 ms apart; then the reader leaves through its own exit for a missing resource (`*sizeOut = 0`, return 0), the log names the resource with its archive and file name and the free address space (the unpack also fails when zlib gets no memory), and the player gets a notice. A record already given up on fails at once the next time.
  - **Room limit.** Both stores of 0x20000 are replaced by a call that gives `min(0x20000, bytes left in the caller's buffer)`; the caller is told by the return address and its buffer size is read from its frame. For a stream that unpacks to no more than its buffer the result is identical to the game's.
  `[Fixes] ResourceReadGuard=1`; not installed with `[Debug] SafeMode=1`.
- **Code** — `src/modules/resource_guard.cpp`, `src/resguard.h` (the decisions, host-tested by `tests/test_resguard.cpp`), `BuildRetryGuard` and `BuildInflateRoomStub` in `src/stubs.h`.
- **Status** — not confirmed in the game; verified on the host against zlib and in an emulator run of the game's readers.

### 3.8 The stale player pointer (0.7.18)

- **Symptom** — a crash on leaving the window peek of the hotel (mod version 0.7.17).
- **Cause** — the mod's own bug. Leaving the peek reloads the level and frees the player object. The mod's waypoint code runs between the game's updates (from the Present hook) and still read the player's position through the pointer of the last update.
- **Fix** — `PlayerObjectNow()` looks at the memory before it gives the pointer out: mapped and readable over the fields the mod reads, and still beginning with a virtual table of `DP.exe`. The same check protects four more places that took the object the same way. No ini key.
- **Code** — `src/modules/combat_strafe.cpp` (`PlayerObjectNow`), used by `src/modules/waypoint.cpp` and others.
- **Status** — confirmed in the game by the tester on the reporting player's save (the peek entered and left twice without a crash), 0.7.18.

---

## 4. Threads

The game has worker threads that share data with the main thread without locks. One CPU core hides the races, which is why the "Windows 98 compatibility mode" was known to help.

### 4.1 The loader wait (FasterLoading)

- **Symptom** — hitches while the world streams in.
- **Cause** — the loader thread (`FUN_006B3CB0`) sleeps 16 ms at a time while its queue is empty (`0x6B3CDD`), and every synchronous load waits on it, so each one can cost a timer quantum.
- **Fix** — the immediate of that sleep is changed from 16 to 1 ms (one byte; relies on the 1 ms timer of 1.2). `[Fixes] FasterLoading=1` (0.7.1).
- **Code** — `src/modules/stability.cpp`.
- **Status** — not confirmed in the game.

### 4.2 SerialSetThread, the bug it caused in 0.7.1–0.7.13, and its repair in 0.7.14

- **Symptom** — (the game's bug) crashes and hangs on entering buildings. (The mod's bug, 0.7.1 to 0.7.13) on some PCs the town had no buildings at all, or the game froze for good while driving through it.
- **Cause** — the game's: SetThread builds the objects of the open world while the main thread already updates the next frame. The call at `0x401C9D` (`FUN_0040CC90`) wakes it, and only the next tick (`0x401C7D`, `FUN_0040CC60`) waits for it. The mod's: the first version of the fix called the game's wait right after the wake. But the flag at `0x894560` is also SetThread's "go on" sign: the game's wait clears it before waiting, and SetThread builds queued objects (`FUN_0040D0D0`, 4096 requests at `0x894570`, count at `0x8A4578`) only while it is set. So the flag was cleared before the thread had looked at it; nothing was built unless the thread happened to run first, which depends on the processor and the load. The queue filled up, and with all 4096 cells taken the main thread span for ever looking for a free one (a player's hang dump: 4096 of 4096 requests waiting, flag 0).
- **Fix** — the call at `0x401C9D` goes to a stub that calls the game's wake, and, when the flag is set, waits without a time limit for SetThread's "turn finished" event (`FUN_00712B40` on the object at `0x894540`) and clears the flag only afterwards. The thread works for the game's own 1 ms; objects are built in that turn, not during the update. `[Fixes] SerialSetThread=1`.
- **Code** — `src/modules/stability.cpp` (`SetThreadSerialStub`).
- **Status** — the repair of 0.7.14 is confirmed in the game by the tester on the save a player sent (the buildings are back, the queue stays empty, the frame rate is the same). That the fix removes the original crashes is not confirmed in the game. The fault was narrowed down with `[Debug] Bisect`; an earlier theory about streaming flags was wrong and was removed.

### 4.3 The world-building queue watch

- **Symptom** — none; a diagnostic for the fault of 4.2.
- **Cause** — a build queue that only grows means SetThread is starved.
- **Fix** — once per frame the count at `0x8A4578` is read; when 256 or more requests wait, a line `world build: …` goes to the log (at most 20 lines, 5 seconds apart) with the worst count so far and the go flag. Nothing is patched. No ini key.
- **Code** — `src/modules/world_stream.cpp`.
- **Status** — not confirmed in the game (the queue stayed empty in the tester's check of 0.7.14).

### 4.4 RouteFlushWait

- **Symptom** — crashes on entering buildings with company, or a resident who waits for a route for ever.
- **Cause** — RouteThread works out a resident's path while a level change clears the queue (`FUN_0040BE10`, called at `0x4B1B2F` and `0x4B6A6D`) without waiting: the thread can write a path into a resident that is being cleared, or a new request is lost behind the flush flag (`0x8880DC`).
- **Fix** — both calls go to a stub: it takes the queue mutex (`0x8880B4`) to see whether requests are pending, sets the flush flag as the game does, wakes the thread (`FUN_0040BE50`) and waits until the thread has cleared the flag, at most 250 ms. The first five waits are logged. `[Fixes] RouteFlushWait=1` (0.7.1).
- **Code** — `src/modules/stability.cpp` (`RouteFlushWorker`).
- **Status** — not confirmed in the game.

### 4.5 No "not responding" ghost window

- **Symptom** — during a long load the window turns into a white "not responding" ghost.
- **Cause** — the game thread does not pump messages while it loads.
- **Fix** — `DisableProcessWindowsGhosting()` at start-up (0.7.1). No ini key.
- **Code** — `src/modules/stability.cpp` (`InstallStability`).
- **Status** — not confirmed in the game.

---

## 5. Sound

### 5.1 Sound libraries pinned (PinAudio)

- **Symptom** — a crash with "XAudio2_7.dll unloaded" in the Windows event log.
- **Cause** — the game creates its XACT engine twice and closes COM after every video once more than it opened it; Windows may then unload XAudio2 under a sound thread that still runs.
- **Fix** — `XAudio2_7.dll` and `xactengine3_7.dll` are pinned (`GetModuleHandleEx` with the pin flag) once they are loaded; a pinned library is never unloaded. Done from the first frames (up to ten seconds of tries), not from `DllMain`, where the loader lock is held. `[Fixes] PinAudio=1` (0.7.0).
- **Code** — `src/modules/stability.cpp` (`StabilityFrame`).
- **Status** — not confirmed in the game.

### 5.2 The X3DAudio guard

- **Symptom** — possible silence, sound at a wrong volume, or memory damage on an output with many channels.
- **Cause** — `X3DAudioCalculate` gets the game's static listener and emitter unchecked (`FUN_0072CB00`, `FUN_0072DB80`): a position that is not a number comes back as a distance and a matrix that are not numbers, and the game multiplies the distance into the volume of the cue. The matrix buffer the game passes (`0x14B03B8`) holds 16 floats and ends 8 bytes before the static `CSdCore` object at `0x14B0400`: on a mix of more than 9 channels the matrix would run over that object's vtable pointer.
- **Fix** — the mod is the proxy of `X3DAudio1_7.dll`, so both imported functions pass through it. A listener that is not finite is replaced by the last good one; an emitter that is not finite is muted; a matrix larger than the game's buffer is calculated outside it and only the part that fits is handed over; a result that is not finite is replaced by silence. Each case is logged once. Always on in `DP.exe` 1.01b, no ini key; when the two compared sites differ, calls are forwarded without the guard.
- **Code** — `src/proxy.cpp` (`InstallAudioGuard`, `UfxCalculate`).
- **Status** — not confirmed in the game (it only acts on values that would break the sound).

### 5.3 Surround on more than two channels

- **Symptom** — on a 5.1 / 7.1 device a sound keeps the place and volume it started with; players report a brake sound that never stops.
- **Cause** — every tick `FUN_0072CB00` gives each playing cue `SetMatrixCoefficients(2, 2, …)` (`0x72CCCE` for a 3D voice, `0x72CD57` for a 2D one), which has the shape of a stereo mix only. That XACT refuses it on a wider mix is expected but was not checked on such a device. The Xbox 360 code in the same place sends the whole X3DAudio matrix.
- **Fix** — only when the mix has more than two channels, the two 28-byte runs are rewritten to call helpers that send the full matrix for a 3D voice and the console's stereo pan (rear speakers at 0.8) or one channel per speaker for other sounds; a refusal ends in the game's own call. `[Audio] Surround=1` (2 = left and right the other way round, 0 = off). On stereo nothing is changed.
- **Code** — `src/proxy.cpp`, `src/surround.h`, `BuildCueMatrixCall` in `src/stubs.h`.
- **Status** — not confirmed in the game ("nothing here has run in the game yet", as the source says).

---

## 6. Alt+Tab and device reset

### 6.1 ResetRefreshFix

- **Symptom** — the game freezes after Alt+Tab in windowed mode.
- **Cause** — right after `CreateDevice` the game copies the desktop refresh rate into the parameter block it later passes to `Reset()` (`mov [0x148BBA0], edx` at `0x6CC5BB`). In windowed mode `Reset` must get 0 there, or it fails with `D3DERR_INVALIDCALL`. The analysis notes list this as one of three candidate causes of the Alt+Tab hang.
- **Fix** — the 6-byte store is replaced by NOPs, so the block keeps the value `CreateDevice` was given (0 windowed, 59/60 fullscreen). `[Fixes] ResetRefreshFix=1`.
- **Code** — `src/modules/small_fixes.cpp` (`InstallResetRefreshFix`).
- **Status** — not confirmed in the game.

### 6.2 The device-reset hang of 0.7.19

- **Symptom** — a hang after the video device was lost (locking Windows, a driver restart, sometimes Alt+Tab) with the mod's FPS panel on.
- **Cause** — the game's part: its recovery routine (`FUN_006CCEF0`; it calls `FUN_006CC030` at `0x6CCF4A` to release every default-pool resource, then `Reset()`) tries again every 50 ms for as long as the reset fails, with no word to anybody. The mod's part: anything left on the device makes `Reset` refuse with `D3DERR_INVALIDCALL`, and the mod's GPU timing queries (the FPS panels) were the one thing its hook before a reset never released.
- **Fix** — the queries are released before every reset with the mod's other device resources and made again at the next measurement. The hook before the reset now also logs the tries (the first, the twentieth, then every two hundredth within a minute) and how many references the back buffer still has after the game and the mod let go of theirs. No ini key.
- **Code** — `src/ui/overlay.cpp` (`ReleaseTimer`, `ReleasePostResources`), `src/modules/display.cpp` (`PreResetHook`).
- **Status** — confirmed in the game by the tester (the device reset after Win+L with the FPS panel on), 0.7.19. Before that test the notes called it the likely cause, not a proven one.

---

## 7. Memory and the processor

### 7.1 4 GB of address space (AutoLargeAddress)

- **Symptom** — crashes or silent loops late in a session or at a high render scale: the game runs out of address space long before RAM.
- **Cause** — `DP.exe` is a 32-bit program without the "large address aware" flag, so it gets 2 GB. Windows reads the flag when it starts the program, so a running game cannot change its own limit.
- **Fix** — the mod prepares the next start, on its own thread 15 seconds after the start: a copy of `DP.exe` gets the flag (bit 0x20 of the PE header's characteristics, 2 bytes), the running `DP.exe` is renamed to `DP.exe.bak` (or `DP.exe.old` when a backup exists; deleted at the next start), and the copy takes the name `DP.exe`. Any failure puts the original name back. After Steam restores the file it is done again. One notice tells the result. `[Fixes] AutoLargeAddress=1` (0.7.1; replaces the separate `ufx_laa.exe`).
- **Code** — `src/modules/laa_self.cpp`.
- **Status** — confirmed in the game by the tester.

### 7.2 The memory line and the low-memory notice

- **Symptom** — a crash late in a session with no way to tell whether memory was the reason.
- **Cause** — the game does not report a failed allocation; it crashes or loops.
- **Fix** — once a minute the log gets the free address space and its largest free block. Below 300 MB free or a largest block under 64 MB the player is asked to save and restart (0.7.1). No ini key.
- **Code** — `src/modules/stability.cpp` (`MemoryLine`).
- **Status** — not confirmed in the game.

### 7.3 CPU scheduling

- **Symptom** — a halved frame rate on processors with performance and efficiency cores, or on Windows 11.
- **Cause** — `DP.exe` is a 2013 program with one heavy main thread. Windows may put a program it does not know into "efficiency mode" (EcoQoS: slow cores, low clocks), or the main thread may land on an efficiency core.
- **Fix** — the log describes the processor (efficiency classes of its logical processors). `[General] NoPowerThrottling=1`: the process and the main thread are exempt from power throttling (`SetProcessInformation` / `SetThreadInformation`). `[General] PerformanceCoresOnly=0`: on a hybrid CPU the process is limited to the cores of the highest efficiency class (`SetProcessDefaultCpuSets`).
- **Code** — `src/modules/cpu_tweaks.cpp`.
- **Status** — not confirmed in the game.

---

## 8. Start-up and loading times

The 1 ms loader wait is described in 4.1.

### 8.1 Mipmaps built in memory (0.7.18)

- **Symptom** — (the game's bug) far textures shimmer and flicker as the camera moves. (The mod's bug, 0.7.0 to 0.7.17) loading screens several times longer: 11.3 of the 13 seconds of a loading screen in a player's log, and a pause map that filled in slowly.
- **Cause** — the game's: most world textures are stored with one level only, so a far surface is drawn from its full-size picture. The mod's: `GenerateMips` asked D3DX (`D3DXCreateTextureFromFileInMemoryEx`, import slot at `0x76E2BC`) for "all levels"; D3DX then decodes, filters and packs every level and talks to the device for each. The game's device is shared between threads, and every such call from the loader thread waited while the picture's thread sat in `Present`: about three frames per texture on a 60 Hz screen.
- **Fix** — the chain of smaller levels is built in memory by the mod's own code (2x2 box average; DXT1 with its one-bit transparency, DXT3, DXT5 and plain 32-bit) and the texture goes to D3DX once, exactly like a file that came with its levels. Only plain DDS textures of 128 or more on each side, with power-of-two sizes and one level; render targets, cube maps and interface atlases are left alone. A format the mod does not pack falls back to the old way, and the log says which. `[Graphics] GenerateMips=1`.
- **Code** — `src/mipgen.h` (host test `tests/mipgen_test.cpp`), `src/modules/texture_override.cpp`.
- **Status** — confirmed in the game by the tester on the reporting player's save: 244 textures in 1.7 s instead of 11.3 s, and all 64 tiles of the pause map in its first frame (0.7.18).

### 8.2 SkipIntro

- **Symptom** — the publisher logos play at every start.
- **Cause** — the title code starts in the logo state (`mov dword [0x014736D8], 0xB3` at `0x643F2D`).
- **Fix** — the immediate is set to 0. A value that is already 0 (a launcher or another patch did the same) is accepted. `[Fixes] SkipIntro=1`.
- **Code** — `src/modules/small_fixes.cpp` (`InstallSkipIntro`).
- **Status** — not confirmed in the game as a separate item.

---

## 9. Save protection

All of it uses only three import slots of `DP.exe`: `CreateFileA` (`0x76E034`), `WriteFile` (`0x76E038`) and `CloseHandle` (`0x76E01C`). The save file `savedata\dp.sav` has exactly 0x7A2620 bytes (a header of 0x120 and 28 records of 0x45CC0).

### 9.1 Atomic write of dp.sav

- **Symptom** — an empty or truncated `dp.sav` after a crash or a power loss while saving.
- **Cause** — the game opens `dp.sav` with `CREATE_ALWAYS`, which empties it at once, then writes the whole 8 MB in one `WriteFile` without a flush.
- **Fix** — the game's handle really points at `dp.sav.tmp`. On `CloseHandle` the temporary file is flushed and checked, the current `dp.sav` is backed up, and the temporary file replaces it atomically. An incomplete write leaves `dp.sav` untouched; so does a file of another size while `RestoreDamaged` is on (the read side would take it for damaged anyway), and the new data is kept in the backup folder. An interrupted `dp.sav.tmp` of an earlier session is moved into the backup folder at start. The menu's "Restart the game" is refused while a save is being written. `[Save] Guard=1`, `[Save] Warnings=1`.
- **Code** — `src/modules/saves.cpp`.
- **Status** — confirmed in the game by the tester.

### 9.2 Dated, named, compressed backups

- **Symptom** — one save file and no way back.
- **Cause** — the game keeps no copies.
- **Fix** — before every commit the previous `dp.sav` is copied into `UltimateFix\savebackups`, named by the date and by where the story stood (episode, chapter and play time, read from record 0). `[Save] Backups=60` (1..200; an untouched old default of 20 was migrated once). The folder is marked compressed on NTFS, so 60 copies of 8 MB take a fraction of 480 MB (`[Save] CompressBackups=1`, 0.7.1).
- **Code** — `src/modules/saves.cpp`.
- **Status** — confirmed in the game by the tester (the backups); the NTFS compression is not confirmed as a separate item.

The co-op story writes a file of its own, `dp_coop.sav`, through the same guard, with backups named `coop_*.sav` (see document 11, section 1).

### 9.3 Restore of a damaged dp.sav and the content check

- **Symptom** — a damaged save crashes the game or loads garbage.
- **Cause** — the loader has no integrity check at all (no checksum, magic or version): a file of the wrong size is "padded", and a bigger one overflows the buffer.
- **Fix** — when the game opens `dp.sav` for reading and its size is wrong, the newest good backup is restored first (`[Save] RestoreDamaged=1`). A file of the right size is also checked for content: the game keeps a few values twice, in the header and in record 0 (the money, the story word, 16 bytes, the play time), and they must agree (the rules are those of ZachFix's save diagnostics, checked on a real `dp.sav`). A mismatch is reported; nothing is refused for it, since the previous file is in the backups anyway (0.7.1).
- **Code** — `src/modules/saves.cpp`.
- **Status** — the guard as a whole is confirmed in the game by the tester; the restore path and the content warning were not triggered on purpose.

---

## 10. Diagnostics

These change no game behaviour. They are listed because they are how several fixes above were found.

### 10.1 Crash handler

- **Symptom** — a crash leaves nothing to analyse.
- **Cause** — the game writes no report.
- **Fix** — an unhandled-exception filter (the import slot of `SetUnhandledExceptionFilter`, `0x76E180`, is hooked so the mod's filter stays first and the game's is chained) writes the module and offset of the faulting instruction, the registers and the return addresses on the stack to `ufx.log`, labels the crash addresses known from CrashFix, and writes a minidump `UltimateFix\crash_*.dmp`. For a stack overflow the report is made by the watchdog thread, since the faulting thread has no stack left. `[Debug] CrashDump=1`.
- **Code** — `src/modules/crash_handler.cpp`.
- **Status** — not confirmed in the game as a feature by the tester; players' crash dumps were the source of the fixes of 0.7.16, 0.7.18 and 0.7.19.

### 10.2 Hang watchdog

- **Symptom** — a frozen game writes no crash report.
- **Cause** — an endless loop is not an exception.
- **Fix** — when the game window is in front and no picture has been shown for 8 seconds, the thread that shows the pictures is stopped only while its registers and the top of its stack are copied; then where it stood goes to the log and a minidump is written. At most three reports per run. Runs from the Present hook, always.
- **Code** — `src/modules/crash_handler.cpp`.
- **Status** — not confirmed in the game as a feature by the tester; a player's hang dump showed the full build queue of 4.2.

### 10.3 Sampling profiler

- **Symptom** — a low frame rate with no visible reason.
- **Cause** — unknown until measured.
- **Fix** — Ctrl+F9: for 10 seconds the picture thread is sampled about every 2 ms; the log gets the share per module and the busiest 128-byte blocks of the game code. `[Debug] AutoProfile=1` starts it by itself after 300 slow frames in a row, twice at most per run.
- **Code** — `src/modules/crash_handler.cpp`.
- **Status** — used in practice: it found the missing-pad poll of section 2.

### 10.4 Long-session hint and the sound request pool

- **Symptom** — long sessions of the game are reported to become unstable.
- **Cause** — not confirmed. The game's pool of sound load requests has 64 entries and taking one does not check that any is left (`FUN_007039F0`), but no path that loses a request was found in the PC code, so the reported leak is not confirmed.
- **Fix** — nothing is patched. The number of requests in use is read once a second and logged every hour; after `[General] SessionReminderHours=3` hours, or at once when 48 of the 64 requests are in use, a short hint asks to save and restart when convenient.
- **Code** — `src/modules/diagnostics.cpp`.
- **Status** — not confirmed in the game.

### 10.5 Failed CreateDevice, SafeMode and Bisect

- **Symptom** — a crash at start when the graphics device cannot be created; or a crash after an update of the mod with no hint which hook is to blame.
- **Cause** — the game does not check the result of `CreateDevice`.
- **Fix** — the mod's Direct3D layer always watches `CreateDevice` and reports a failure with its parameters instead of the game's crash (0.7.0). `[Debug] SafeMode=1` runs with fewer hooks; `[Debug] Bisect=<mask>` leaves named groups of hooks out for one run (the bits are listed in `src/main.cpp`).
- **Code** — `src/d3d/trace.cpp`, `src/config.cpp`, `src/main.cpp`.
- **Status** — not confirmed in the game for the CreateDevice message; Bisect was used to find the fault of 4.2.

### 10.6 The FPS panel and the frame statistics panel

- **Symptom** — no way to see in the game where the frame time goes, or to tell a slow processor from a slow video card in a player's report.
- **Cause** — an addition.
- **Fix** — two optional panels drawn on the finished frame. The FPS panel (`[Debug] PerfOverlay=0`) shows frames per second, the frame time and the GPU time of the mod's own passes, in a corner of the player's choice (`PerfOverlayCorner`, 0.7.19) or as one line (`PerfOverlayCompact`). The frame statistics panel (`[Debug] FrameStats=0`) splits the frame: total (one Present to the next), game (the CPU work between two Presents), physics (the PhysX step inside it), Present (the call itself: driver, waiting for the video card and the screen refresh), the worst frame, a graph, and the CPU time the game thread really used, which tells "the processor is the limit" from "the thread waits". Since 0.7.20 either panel can be dragged with the mouse while the F10 menu is open (a double click puts it back), and both have a size (`PerfOverlayScale`, 70..200 %) and a background opacity (`PerfOverlayOpacity`).
  Since 0.8.2 the statistics panel also names the computer, so that a screenshot of it is a usable report:
  - the processor, from CPUID (the brand string, shortened), with the number of logical processors;
  - the video card, from Direct3D's adapter name;
  - the memory installed and the share in use, from `GlobalMemoryStatusEx`;
  - the video card's temperature, on NVIDIA only: `nvapi.dll` is loaded if the driver has put it on the system, and its thermal query is asked for the first card. The log says once whether that interface was found (`statistics panel: video card temperature …`);
  - the processor's temperature, only while the Core Temp program runs: Windows gives no processor temperature to an ordinary program, so the mod reads the block Core Temp shares (the named mapping `CoreTempMappingObject`) and shows the hottest core, converting from Fahrenheit or from "distance to the maximum" when the block says so.
  A value that cannot be read is simply not shown. The mod only reads: it installs nothing and writes nothing for this.
- **Code** — `src/ui/overlay.cpp` (`FrameStatsPanel`, `ReadMachine`, `NvidiaTemperature`, `CoreTempTemperature`).
- **Status** — the FPS panel and its corners were confirmed in the game by the tester (0.7.19). Dragging, size and opacity (0.7.20) and the computer's names and temperatures (0.8.2) are not confirmed in the game.

### 10.7 The frame time breakdown in the log

- **Symptom** — a player's report of a low frame rate says nothing about where the time goes, and the statistics panel (10.6) has to be photographed while it changes.
- **Cause** — an addition.
- **Fix** — `[Debug] FrameProfile=1` writes four `profile:` lines to `ufx.log` every ten seconds (after at least 30 frames). The frame of the game's main thread is cut into parts that add up to the whole: before the world update, the world update (with the physics step inside it given separately), drawing (the time spent inside the device's draw calls, counted in the mod's hooks of them), the mod's own work at Present, the wait of the frame limit, and Present itself. Next to the times: draw calls, primitives, textures set, shader constant writes and target changes per frame; the frames over 25 and over 50 ms; how busy the main thread was (`GetThreadTimes`) and how many processor cores the whole process used (`GetProcessTimes`). A frame longer than a second is counted as a loading pause and left out. The first line explains the parts, so that the log can be read without this document.
- **What the numbers can and cannot say.** A large "drawing" share with many draw calls points at the processor's cost of the calls (the driver), not at the video card: the video card's own time hides in Present. A large world update with a small physics share points at the game's scripts and objects. The split is by wall clock on one thread; work on other threads shows only in the process's core count.
- **Code** — `src/modules/frame_profile.cpp`; the counters in `src/d3d/trace.cpp` (`ProfDraw` in the draw hooks), `src/modules/phys_freeze.cpp` (the world update and the physics step), `src/modules/display.cpp` (Present).
- **Status** — ran on the project owner's machine on 2026-12-22 (0.8.34): at a 3D resolution of 5760x3240 a frame took 8.3 ms, of which the world update 1.1, drawing 4.9 (0.6 of it inside about 1650 draw calls), the mod 0.2 to 0.7 and Present 1.1 to 2.2; the two longest frames were the mod's own shader compiles at the moment an option was first switched on. Nothing on that machine asks for an optimisation; the option waits for logs of players with a low frame rate.

---

## 11. Summary table

"Confirmed" = confirmed in the game by the tester; "not confirmed" = not confirmed in the game; "not reproducible" = cannot be reproduced on purpose.

| Fix | Ini key | Default | Status |
|---|---|---|---|
| 1.1 Relative performance counter | `[Time] RelativeQpc` | 1 | confirmed |
| 1.2 Timer resolution 1 ms | `[Time] TimerResolution` | 1 | not confirmed |
| 1.3 Frame pacing, frame-time rounding | `[Time] FramePacing` | 0 (limit kept at 61..139 Hz) | not confirmed (limit); unlocked with 1.6 confirmed |
| 1.3a Game speed without a limit, 61..139 frames/s (0.8.0) | none (mode 0) | on | not confirmed |
| 1.4 Clock continuity at a mode change | none | on | not confirmed |
| 1.5 Pause in the F10 menu, physics freeze | `[Time] PauseInMenu` | 0 | not confirmed |
| 1.6 High-FPS physics, whole steps | `[Time] HighFpsPhysics` | 1 | confirmed (180 FPS) |
| 1.7 Tick counters above 120 FPS | `[Time] HighFpsPhysics` | 1 | confirmed with 1.6 |
| 1.7 Thirteen more tick counters (0.8.1) | `[Experimental] MoreTickCounters` | 0 | not confirmed (experimental) |
| 1.8 Physics step cap | `[Time] PhysicsSteps` | 0 | not confirmed (hypothesis) |
| 1.9 AutoRecover | `[Time] AutoRecover` | 0 | not confirmed (experiment) |
| 1.10 Zero frame delta | `[Fixes] ZeroDeltaGuard` | 1 (always installed) | not confirmed |
| 1.11 Zero-frame menus | `[Fixes] ZeroFrameMenus` | 1 | not confirmed |
| 1.12 Waggle QTE gauge | `[Fixes] QteFix` | 1 | not confirmed |
| 1.13 x87 precision at 24 bits | `[Fixes] PinFpu` | 1 | not confirmed |
| 1.14 The tumbling dart | `[Fixes] DartSpinFix` | 1 | confirmed (Steam) |
| 1.15 Flies round a dirty suit | `[Fixes] SuitFliesFix` | 1 | confirmed (Steam) |
| 1.16 Steps that sound several times | `[Fixes] MotionSoundFix` | 1 | confirmed (Steam) |
| 1.17 Poses that tremble at the end of a motion | `[Fixes] MotionEndFix` | 1 | confirmed (Steam) |
| 1.18 The pendulum of a clock | `[Fixes] ClockFix` | 1 | confirmed (Steam) |
| 1.19 The static of a broken TV | `[Fixes] TvStaticFix` | 1 | confirmed (Steam) |
| 1.19 A steady picture on TVs | `[Gameplay] SteadyTvPicture` | 0 | confirmed (Steam) |
| 1.20 York trembles in the pause menu | `[Fixes] MenuStageFix` | 1 | confirmed (Steam) |
| 2.1 Missing-pad throttle | `[Input] ThrottleMissingPad` | 1 | confirmed |
| 2.2 Missing-pad worker thread | `[Input] PadPollThread` | 1 | not confirmed |
| 2.3 Only pad slot 0 | `[Input] OnlyFirstPad` | 1 | not confirmed |
| 2.4 Stray joyGetPosEx removed | `[Fixes] RemoveExtraJoyPoll` | 1 | not confirmed |
| 3.1 Navigation node lookup | `[Debug] CrashGuards` | 1 | not confirmed |
| 3.2 NULL navigation node | `[Debug] CrashGuards` | 1 | not confirmed |
| 3.3 Second navigation lookup (0.7.19) | `[Debug] CrashGuards` | 1 | not reproducible |
| 3.4 Route-keep stubs | `[Debug] CrashGuards` | 1 | not confirmed |
| 3.5 Weed pool at a level change (0.7.16) | `[Debug] CrashGuards` | 1 | not reproducible (one player reports it helped) |
| 3.6 NaN trap | `[Fixes] NanTrapGuard` | 1 | not confirmed |
| 3.7 Resource read guards | `[Fixes] ResourceReadGuard` | 1 | not confirmed (host-tested) |
| 3.8 Stale player pointer (0.7.18, mod's bug) | none | on | confirmed |
| 4.1 Loader wait 1 ms | `[Fixes] FasterLoading` | 1 | not confirmed |
| 4.2 SerialSetThread (repaired in 0.7.14) | `[Fixes] SerialSetThread` | 1 | repair confirmed; original aim not confirmed |
| 4.3 World-building queue watch | none | on | not confirmed |
| 4.4 RouteFlushWait | `[Fixes] RouteFlushWait` | 1 | not confirmed |
| 4.5 No ghost window | none | on | not confirmed |
| 5.1 Sound libraries pinned | `[Fixes] PinAudio` | 1 | not confirmed |
| 5.2 X3DAudio guard | none | on | not confirmed |
| 5.3 Surround | `[Audio] Surround` | 1 | not confirmed |
| 6.1 Reset refresh rate | `[Fixes] ResetRefreshFix` | 1 | not confirmed |
| 6.2 Device-reset hang (0.7.19, mod's bug) | none | on | confirmed |
| 7.1 4 GB address space | `[Fixes] AutoLargeAddress` | 1 | confirmed |
| 7.2 Memory line, low-memory notice | none | on | not confirmed |
| 7.3 No power throttling | `[General] NoPowerThrottling` | 1 | not confirmed |
| 7.3 Performance cores only | `[General] PerformanceCoresOnly` | 0 | not confirmed |
| 8.1 Mipmaps built in memory (0.7.18) | `[Graphics] GenerateMips` | 1 | confirmed |
| 8.2 Skip intro | `[Fixes] SkipIntro` | 1 | not confirmed |
| 9.1 Atomic save write | `[Save] Guard`, `[Save] Warnings` | 1, 1 | confirmed |
| 9.2 Backups | `[Save] Backups`, `[Save] CompressBackups` | 60, 1 | confirmed (backups) |
| 9.3 Restore, content check | `[Save] RestoreDamaged` | 1 | guard confirmed; restore path not triggered |
| 10.1 Crash handler | `[Debug] CrashDump` | 1 | not confirmed as a feature |
| 10.2 Hang watchdog | none | on | not confirmed as a feature |
| 10.3 Sampling profiler | `[Debug] AutoProfile` | 1 | used in practice |
| 10.4 Long-session hint | `[General] SessionReminderHours` | 3 | not confirmed |
| 10.5 CreateDevice report, SafeMode, Bisect | `[Debug] SafeMode`, `[Debug] Bisect` | 0, 0 | not confirmed |
| 10.6 FPS panel, frame statistics panel | `[Debug] PerfOverlay`, `[Debug] FrameStats` | 0, 0 | panels confirmed (0.7.19 corners); names and temperatures of 0.8.2 not confirmed |
| 10.7 Frame time breakdown in the log | `[Debug] FrameProfile` | 0 | not confirmed |
