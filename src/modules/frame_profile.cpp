// Where the time of a frame goes, written to the log every ten seconds ([Debug] FrameProfile, F10 -> System -> Diagnostics).
//
// The frame statistics panel shows three numbers on the screen (the game's work, the physics, the Present). This is the same
// question asked more finely and answered in ufx.log, so a player's log tells what holds their frame rate back without anyone
// reading a panel aloud. A frame runs from one return of the Present to the next, on the thread that presents:
//
//   before the update   from the Present's return to the first call of the game's world update (messages, input, sound)
//   world update        the game's own update of its objects; the PhysX step is a part of it
//   drawing             from the end of the world update to the Present: the game walks its scene and sends it to Direct3D.
//                       The part spent inside the draw calls themselves (Direct3D and the driver, with what the mod does to a
//                       draw) is given apart, with the number of calls
//   the mod at Present  the mod's menu, filters and panels, drawn right before the picture is shown
//   frame limit wait    the mod's own 60 frames/s limit holding the frame back (this is idle time, not work)
//   Present             the call itself: the driver, the wait for the video card and for the screen's refresh
//
// Nothing here changes the game: the marks are clock reads. With the option off each hook pays one comparison.
#include "../base.h"

namespace ufx {
bool WorldActive();  // combat_strafe.cpp

u32 g_profThread = 0;
bool g_profInWorld = false;
ProfCounts g_prof = {};

namespace {

enum { kBefore, kWorld, kPhysics, kDrawing, kDrawCalls, kMod, kLimit, kPresent, kParts };

struct Sums {
    u64 part[kParts];
    u64 total;
    u64 draws, primitives, textures, constants, targets;
};

u64 g_freq = 1;
u64 g_prevReturn = 0;
bool g_running = false;

// the frame being gathered
u64 g_worldTicks = 0, g_physTicks = 0, g_worldFirst = 0, g_worldLast = 0;
u32 g_worldCalls = 0;

// the interval being gathered
Sums g_sum = {};
Sums g_worst = {};  // the longest frame of the interval, part by part
u32 g_frames = 0, g_worldFrames = 0, g_over25 = 0, g_over50 = 0, g_pauses = 0, g_drawsInUpdate = 0;
u64 g_longestPause = 0;
u64 g_intervalStart = 0;
u64 g_threadBusy0 = 0, g_processBusy0 = 0;  // in 100 ns units, as Windows counts them

u64 Span(u64 from, u64 to) { return to > from ? to - from : 0; }

u64 FileTime(const FILETIME& f) { return ((u64)f.dwHighDateTime << 32) | f.dwLowDateTime; }

u64 ThreadBusy() {
    FILETIME c, e, k, u;
    return GetThreadTimes(GetCurrentThread(), &c, &e, &k, &u) ? FileTime(k) + FileTime(u) : 0;
}

u64 ProcessBusy() {
    FILETIME c, e, k, u;
    return GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u) ? FileTime(k) + FileTime(u) : 0;
}

// Ticks of the whole interval -> microseconds of one frame.
u32 PerFrame(u64 ticks, u32 frames) {
    if (!frames) return 0;
    const u64 us = ticks * 1000000 / g_freq / frames;
    return us > 0xFFFFFFFFull ? 0xFFFFFFFFu : (u32)us;
}

void ResetInterval(u64 now) {
    g_sum = {};
    g_worst = {};
    g_frames = g_worldFrames = g_over25 = g_over50 = g_pauses = g_drawsInUpdate = 0;
    g_longestPause = 0;
    g_intervalStart = now;
    g_threadBusy0 = ThreadBusy();
    g_processBusy0 = ProcessBusy();
}

void ResetFrame() {
    g_worldTicks = g_physTicks = g_worldFirst = g_worldLast = 0;
    g_worldCalls = 0;
    g_prof = {};
}

void LogParts(const char* which, const Sums& s, u32 frames) {
    u32 v[kParts];
    for (int i = 0; i < kParts; ++i) v[i] = PerFrame(s.part[i], frames);
    Log("profile:   %s, ms: before the update %u.%u | world update %u.%u (physics %u.%u) | drawing %u.%u (%u.%u inside %u draw calls) | "
        "the mod at Present %u.%u | frame limit wait %u.%u | Present %u.%u",
        which, MsWhole(v[kBefore]), MsTenth(v[kBefore]), MsWhole(v[kWorld]), MsTenth(v[kWorld]), MsWhole(v[kPhysics]),
        MsTenth(v[kPhysics]), MsWhole(v[kDrawing]), MsTenth(v[kDrawing]), MsWhole(v[kDrawCalls]), MsTenth(v[kDrawCalls]),
        (u32)(s.draws / frames), MsWhole(v[kMod]), MsTenth(v[kMod]), MsWhole(v[kLimit]), MsTenth(v[kLimit]), MsWhole(v[kPresent]),
        MsTenth(v[kPresent]));
}

void WriteInterval(u64 now) {
    const u64 wallTicks = Span(g_intervalStart, now);
    const u32 wallMs = (u32)(wallTicks * 1000 / g_freq);
    const u32 fps10 = wallMs ? (u32)((u64)g_frames * 10000 / wallMs) : 0;
    const u32 avg = PerFrame(g_sum.total, g_frames), worst = PerFrame(g_worst.total, 1);
    // Windows counts a thread's and the process's work in 100 ns units
    const u64 wall100ns = wallTicks * 10000000 / g_freq;
    const u64 threadBusy = Span(g_threadBusy0, ThreadBusy()), processBusy = Span(g_processBusy0, ProcessBusy());
    const u32 threadPct = wall100ns ? (u32)(threadBusy * 100 / wall100ns) : 0;
    const u32 cores100 = wall100ns ? (u32)(processBusy * 100 / wall100ns) : 0;
    Log("profile: %u frames in %u.%u s (%u.%u a second), the world on screen in %u of them; a frame took %u.%u ms on average and %u.%u "
        "at worst; %u over 25 ms, %u over 50 ms; the game's thread worked %u %% of the time, the whole process used %u.%02u "
        "processor cores",
        g_frames, wallMs / 1000, wallMs / 100 % 10, fps10 / 10, fps10 % 10, g_worldFrames, MsWhole(avg), MsTenth(avg), MsWhole(worst),
        MsTenth(worst), g_over25, g_over50, threadPct, cores100 / 100, cores100 % 100);
    LogParts("an average frame", g_sum, g_frames);
    LogParts("the worst frame", g_worst, 1);
    Log("profile:   an average frame, calls: %u draws with %u primitives, %u textures set, %u shader constant writes, %u target "
        "changes",
        (u32)(g_sum.draws / g_frames), (u32)(g_sum.primitives / g_frames), (u32)(g_sum.textures / g_frames),
        (u32)(g_sum.constants / g_frames), (u32)(g_sum.targets / g_frames));
    if (g_pauses) {
        const u32 longest = (u32)(g_longestPause * 1000 / g_freq);
        Log("profile:   %u frame(s) longer than a second (loading), the longest %u ms: left out of the numbers above", g_pauses, longest);
    }
    if (g_drawsInUpdate)
        Log("profile:   %u draw call(s) came from inside the world update: their time is counted in the update, not in the drawing",
            g_drawsInUpdate);
}

}  // namespace

void ProfWorld(u64 from, u64 to) {
    if (!ProfHere()) return;
    if (!g_worldCalls++) g_worldFirst = from;
    g_worldLast = to;
    g_worldTicks += Span(from, to);
}

void ProfPhysics(u64 from, u64 to) {
    if (ProfHere()) g_physTicks += Span(from, to);
}

// The end of a frame, on the thread that presents: `entered` is when the mod's Present hook began, `limitFrom` when the frame
// limit began to wait, `presentFrom` and `returned` are around the Present itself.
void ProfPresent(u64 entered, u64 limitFrom, u64 presentFrom, u64 returned) {
    if (!g_cfg.frameProfile) {
        g_profThread = 0;
        g_running = false;
        return;
    }
    if (!g_running) {  // switched on: this frame only starts the clocks
        g_running = true;
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        g_freq = f.QuadPart > 0 ? (u64)f.QuadPart : 1;
        g_profThread = GetCurrentThreadId();
        g_profInWorld = false;
        g_prevReturn = returned;
        ResetFrame();
        ResetInterval(returned);
        Log("profile: on. Every ten seconds: what an average frame and the worst frame were spent on. 'Before the update' is messages "
            "and input, 'drawing' is the game sending its scene to Direct3D, 'frame limit wait' is idle time. Play a few minutes "
            "where the game feels slow, then send UltimateFix\\ufx.log");
        return;
    }
    Sums f = {};
    f.total = Span(g_prevReturn, returned);
    if (g_worldCalls) {
        f.part[kBefore] = Span(g_prevReturn, g_worldFirst);
        f.part[kDrawing] = Span(g_worldLast, entered);
    } else {
        f.part[kDrawing] = Span(g_prevReturn, entered);
    }
    f.part[kWorld] = g_worldTicks;
    f.part[kPhysics] = g_physTicks;
    f.part[kDrawCalls] = g_prof.drawTicks;
    f.part[kMod] = Span(entered, limitFrom);
    f.part[kLimit] = Span(limitFrom, presentFrom);
    f.part[kPresent] = Span(presentFrom, returned);
    f.draws = g_prof.draws;
    f.primitives = g_prof.primitives;
    f.textures = g_prof.textures;
    f.constants = g_prof.constants;
    f.targets = g_prof.targets;
    g_drawsInUpdate += g_prof.drawsInUpdate;
    g_prevReturn = returned;
    ResetFrame();

    if (f.total > g_freq) {  // a loading pause: counted, kept out of the averages
        ++g_pauses;
        if (f.total > g_longestPause) g_longestPause = f.total;
    } else {
        ++g_frames;
        if (WorldActive()) ++g_worldFrames;
        if (f.total * 1000 > g_freq * 25) ++g_over25;
        if (f.total * 1000 > g_freq * 50) ++g_over50;
        if (f.total > g_worst.total) g_worst = f;
        for (int i = 0; i < kParts; ++i) g_sum.part[i] += f.part[i];
        g_sum.total += f.total;
        g_sum.draws += f.draws;
        g_sum.primitives += f.primitives;
        g_sum.textures += f.textures;
        g_sum.constants += f.constants;
        g_sum.targets += f.targets;
    }
    if (Span(g_intervalStart, returned) >= g_freq * 10) {
        if (g_frames >= 30) WriteInterval(returned);
        else if (g_pauses) Log("profile: ten seconds of loading (%u long frame(s)), nothing to average", g_pauses);
        ResetInterval(returned);
    }
}

}  // namespace ufx
