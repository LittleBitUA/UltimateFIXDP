// Options that are a few changed bytes of the game's code, switched while the game runs.
//
// At the start such an option is put in by its module when its setting is on, as before. Later, between two frames (the call
// from live_buffers.cpp), a setting that was switched on puts it in the same way, one that was switched off gets the game's own
// bytes back, and the changed ones are kept for the next time. Only places the main thread runs are listed (or single bytes).
#include "../base.h"
#include "../sites.h"

namespace ufx {

bool InstallItemTimers();    // experimental.cpp
bool InstallEventFade();     // experimental.cpp
bool InstallMoreTicks();     // phys_freeze.cpp
bool InstallQteFix();        // stability.cpp
bool InstallDartSpinFix();   // stability.cpp
bool InstallSuitFliesFix();  // stability.cpp
bool InstallMotionMarkFix();  // stability.cpp
bool InstallMotionEndFix();  // stability.cpp
bool InstallClockFix();      // stability.cpp
bool InstallTvStaticFix();   // stability.cpp
bool InstallSteadyTv();      // stability.cpp
bool InstallMenuStageFix();  // stability.cpp
bool InstallFasterLoading(); // stability.cpp
bool InstallAimTolerance();  // gameplay.cpp
bool InstallLockOnAim();     // gameplay.cpp

namespace {

constexpr int kMostBytes = 32, kOptions = 15;

struct Option {
    const int* value;
    int from;                // on from this value
    bool (*install)();
    const SiteDef* sites;
    int count;
    const SiteDef* second;   // one more place, or null
    const char* name;
};

const Option kOption[kOptions] = {
    {&g_cfg.expItemTimers, 1, InstallItemTimers, kSiteItemTimers, 2, nullptr, "ItemTimersByTime"},
    {&g_cfg.expEventFade, 2, InstallEventFade, kSiteEventSoundFade, 2, nullptr, "EventSoundFade"},
    {&g_cfg.expMoreTicks, 1, InstallMoreTicks, kSiteMoreTicks, (int)(sizeof(kSiteMoreTicks) / sizeof(kSiteMoreTicks[0])), nullptr, "MoreTickCounters"},
    {&g_cfg.qteFix, 1, InstallQteFix, &kSiteQteGauge, 1, nullptr, "QteFix"},
    {&g_cfg.dartSpinFix, 1, InstallDartSpinFix, kSiteDartSpin, (int)(sizeof(kSiteDartSpin) / sizeof(kSiteDartSpin[0])), nullptr, "DartSpinFix"},
    {&g_cfg.suitFliesFix, 1, InstallSuitFliesFix, kSiteSuitFlies, 2, nullptr, "SuitFliesFix"},
    {&g_cfg.motionMarkFix, 1, InstallMotionMarkFix, &kSiteMotionMark, 1, nullptr, "MotionSoundFix"},
    {&g_cfg.motionEndFix, 1, InstallMotionEndFix, kSiteMotionEnd, 2, nullptr, "MotionEndFix"},
    {&g_cfg.clockFix, 1, InstallClockFix, &kSiteClockStep, 1, nullptr, "ClockFix"},
    {&g_cfg.tvStaticFix, 1, InstallTvStaticFix, &kSiteTvStatic, 1, nullptr, "TvStaticFix"},
    {&g_cfg.steadyTv, 1, InstallSteadyTv, &kSiteTvPicture, 1, nullptr, "SteadyTvPicture"},
    {&g_cfg.menuStageFix, 1, InstallMenuStageFix, &kSiteMenuStage, 1, nullptr, "MenuStageFix"},
    {&g_cfg.fasterLoading, 1, InstallFasterLoading, &kSiteLoaderSleep, 1, nullptr, "FasterLoading"},
    {&g_cfg.aimTolerance, 1, InstallAimTolerance, &kSiteAimH, 1, &kSiteAimV, "AimTolerance"},
    {&g_cfg.lockOnAim, 1, InstallLockOnAim, &kSiteLockOnDrop, 1, &kSiteLockOnHeight, "LockOnAim"},
};
constexpr int kMostPlaces = 13;
static_assert(sizeof(kSiteMoreTicks) / sizeof(kSiteMoreTicks[0]) <= kMostPlaces, "room for every place");

struct State {
    bool in, kept, broken;
    u8 mine[kMostPlaces][kMostBytes];
};
State g_state[kOptions];
bool g_ready = false;

struct Place {
    u32 va;
    const u8* bytes;
    size_t len;
};
Place PlaceOf(const Option& o, int i) {
    const SiteDef& s = i < o.count ? o.sites[i] : *o.second;
    if (s.va == kSiteAimH.va) return {s.va, kAimHFull, sizeof(kAimHFull)};  // the jump covers more than the site's own bytes
    return {s.va, s.bytes, s.len};
}
int Places(const Option& o) { return o.count + (o.second ? 1 : 0); }

bool AnyChanged(const Option& o) {
    for (int i = 0; i < Places(o); ++i) {
        const Place p = PlaceOf(o, i);
        if (!BytesMatch(p.va, p.bytes, p.len)) return true;
    }
    return false;
}

void Switch(const Option& o, State& s, bool on) {
    bool ok = true;
    if (!on) {
        for (int i = 0; i < Places(o); ++i) {
            const Place p = PlaceOf(o, i);
            for (size_t k = 0; k < p.len; ++k) s.mine[i][k] = ((const volatile u8*)(uintptr_t)p.va)[k];
            ok = WriteCode(p.va, p.bytes, p.len) && ok;
        }
        s.kept = true;
    } else if (s.kept) {
        for (int i = 0; i < Places(o); ++i) {
            const Place p = PlaceOf(o, i);
            ok = WriteCode(p.va, s.mine[i], p.len) && ok;
        }
    } else {
        ok = o.install();
    }
    s.in = on && ok;
    if (!ok) s.broken = true;
    Log("live options: %s %s%s", o.name, on ? "on" : "off", ok ? "" : ": the game's code could not be changed, a restart is needed");
}

int IndexOf(const int* value) {
    for (int i = 0; i < kOptions; ++i)
        if (kOption[i].value == value) return i;
    return -1;
}

}  // namespace

// After every module of the start: what is in now.
void InitLiveOptions() {
    for (int i = 0; i < kOptions; ++i) {
        const Option& o = kOption[i];
        State& s = g_state[i];
        s.in = AnyChanged(o);
        // Changed with the setting off is another mod's work, not changed with it on is a place that did not fit: left alone.
        s.broken = s.in != (*o.value >= o.from);
    }
    g_ready = true;
}

void TickLiveOptions() {
    if (!g_ready) return;
    for (int i = 0; i < kOptions; ++i) {
        const bool want = *kOption[i].value >= kOption[i].from;
        if (want != g_state[i].in && !g_state[i].broken) Switch(kOption[i], g_state[i], want);
    }
}

bool LiveOption(const int* value) {
    const int i = g_ready ? IndexOf(value) : -1;
    return i >= 0 && !g_state[i].broken;
}

}  // namespace ufx
