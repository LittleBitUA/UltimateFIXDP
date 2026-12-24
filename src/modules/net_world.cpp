// Multiplayer: one day for both players. The server's clock and weather are sent with its state; the game that joined follows
// them. Nothing is set by force: the client's own clock is only pushed or held through the accumulator the game itself advances
// (CTimer+18h, 60.0 = one game second), so every second, minute and hour still passes through the game's own handlers (timed
// story events, shop hours, the parts of the day, the new day) in order. The weather follows by copying the server's "profile
// of the day": with the same clock the game's own table then gives the same weather. Read from the game's code, not yet run.
//
// In a co-op story the look of the sky itself is brought together too, wherever both players are in one place (NetSkyFollow): the
// parts of the story outside the town have weather of their own, set once by a script or by the hour, and it can differ.
//
// Never while the game is not in free play, a cutscene runs, the clock is stopped by the game (interiors, events, a script
// running the clock), or the client's own story forces its weather.
#include "../base.h"
#include "../sites.h"

namespace ufx {
namespace {

constexpr u32 kTimerPtrVa = 0xBE1EA0, kWeatherPtrVa = 0xBDA0F4;
constexpr u32 kClockGateFn = 0x470B10;     // thiscall(timer): 1 when the clock may run now (reads only)
constexpr u32 kWeatherApplyFn = 0x472D00;  // thiscall(weather, slot, instant), ret 8; slot -1 = the part of the day by the hour
typedef int(__thiscall* ClockGateFn)(void*);
typedef void(__thiscall* WeatherApplyFn)(void*, int, int);
constexpr u32 kSkySetFn = 0x471E30;        // thiscall(weather, thirteen dwords), ret 4: fades to a row of the game's own table
typedef void(__thiscall* SkySetFn)(void*, const u32*);

bool FnsOk() {
    static const u8 kGate[8] = {0xA1, 0x88, 0x76, 0xBD, 0x00, 0x56, 0x57, 0x33}, kApply[8] = {0x8B, 0x44, 0x24, 0x04, 0x83, 0xEC, 0x34, 0x53};
    static int ok = -1;
    if (ok < 0) {
        ok = BytesMatch(kClockGateFn, kGate, 8) && BytesMatch(kWeatherApplyFn, kApply, 8);
        if (!ok) Log("multiplayer: the game's clock and weather functions differ from DP.exe 1.01b: no shared time");
    }
    return ok == 1;
}

bool FreePlay() {
    return *(volatile u32*)(uintptr_t)kGameplayModeVa == 3 && *(volatile int*)(uintptr_t)kEventModeVa >= 0 &&
           (*(volatile u32*)(uintptr_t)kActionGateVa & 0x268u) == 0;
}

u8* Object(u32 ptrVa, u32 size) {
    u8* o = *(u8* volatile*)(uintptr_t)ptrVa;
    return o && (uintptr_t)o >= 0x10000 && !IsBadReadPtr(o, size) ? o : nullptr;
}

// The clock as seconds of the day, or false while it does not run.
bool ClockNow(u8* timer, u32* seconds) {
    if (!timer || (*(volatile u32*)(timer + 4) & 0x10u)) return false;  // a script is running the clock to a target
    if (((ClockGateFn)(uintptr_t)kClockGateFn)(timer) != 1) return false;
    const int h = *(volatile int*)(timer + 0xC), m = *(volatile int*)(timer + 0x10), s = *(volatile int*)(timer + 0x14);
    if (h < 0 || h > 23 || m < 0 || m > 59 || s < 0 || s > 59) return false;
    *seconds = (u32)(h * 3600 + m * 60 + s);
    return true;
}

// The sky's look as the game numbers it (CWeather+1275h, the row its last change went to). Two games in one place whose rows differ
// for four seconds: this one fades to the server's, by the game's own function, the way its scripts and its hours do it.
void NetSkyFollow(const NetPeerState& host) {
    static DWORD since = 0, changed = 0;
    static bool ours = false;  // the sky here is held because the server's is, not by a script of this game
    static const u8 kBytes[8] = {0xD9, 0x05, 0xD0, 0x32, 0x77, 0x00, 0x53, 0xD9};
    u8* weather = Object(kWeatherPtrVa, 0x1460);
    const u8* game = *(const u8* volatile*)(uintptr_t)kGameManagerPtrVa;
    const DWORD now = GetTickCount();
    const int mine = weather ? *(volatile u8*)(weather + 0x1275) : 0;
    const bool held = weather && (*(volatile u32*)(weather + 4) & 2u);
    if (!held) ours = false;
    u32 zone[3] = {0, 0, 0};
    for (int i = 0; game && i < 3; ++i) zone[i] = *(const volatile u32*)(game + 0x834FE0 + 4 * i);
    if (!weather || !game || host.paused || host.sky < 1 || host.sky > 4 || (mine == host.sky && held == host.skyForced) || (held && !ours) || !net::SamePlace(host.zone, zone) ||
        (changed && now - changed < 15000)) {
        since = 0;
        return;
    }
    if (!since) since = StampNow();
    if (now - since < 4000 || (int)(now - since) < 0 || !BytesMatch(kSkySetFn, kBytes, 8)) return;
    since = 0;
    changed = StampNow();
    u32 row[13] = {};
    row[6] = (u32)host.sky;
    row[7] = 240;                        // four seconds, as the game's own hours take
    row[8] = host.skyForced ? 1u : 0u;   // held by the story
    row[11] = host.skyForced ? 0u : 1u;
    ((SkySetFn)(uintptr_t)kSkySetFn)(weather, row);
    ours = host.skyForced;
    *(volatile u8*)(weather + 0x1270) = host.sky == 3;  // what the residents' timetables ask: does it rain
    Log("story: the sky follows the server's (%d -> %d%s)", mine, host.sky, host.skyForced ? ", held by the story" : "");
}

// ---- what an administrator chose, until York is in free play
int g_dayAsk = -1, g_skyAsk = 0;
bool g_skyOurs = false, g_stopOurs = false;
DWORD g_daySetAt = 0;  // the server's states still carry the old time for a moment after it was set

void ChosenDay() {
    if ((g_dayAsk < 0 && !g_skyAsk) || !FreePlay()) return;
    if (g_dayAsk >= 0) {
        CheatSetTime(g_dayAsk / 60, g_dayAsk % 60);
        g_daySetAt = StampNow();
        g_dayAsk = -1;
        return;  // (the weather one update later: setting the time puts the hour's own weather in place)
    }
    CheatWeather(g_skyAsk);
    g_skyAsk = 0;
}

}  // namespace

void NetDaySet(int minute) {
    if (minute < 0 || minute > 1439) return;
    NetSaveMoved("the time is set");
    g_dayAsk = minute;
    g_daySetAt = StampNow();
}
void NetDayStop(bool stop) {
    if (stop == (g_cfg.cheatClockStop != 0)) return;
    if (!stop && !g_stopOurs) return;  // (the player stopped it himself, in the cheats)
    g_cfg.cheatClockStop = stop ? 1 : 0;
    g_stopOurs = stop;
}
void NetSkySet(int weather) {
    if (weather < 1 || weather > 4 || (weather == 4 && !g_skyOurs)) return;
    g_skyAsk = weather;
    g_skyOurs = weather != 4;
}
void NetDayRelease() {
    g_dayAsk = -1;
    g_skyAsk = 0;
    if (g_skyOurs) CheatWeather(4);
    g_skyOurs = false;
    NetDayStop(false);
}

// What this game's day is, for the state that goes out.
void NetWorldMine(NetPeerState* me) {
    me->clock = 0xFFFFFFFFu;
    me->weather = 0xFF;
    ChosenDay();
    if (!FnsOk() || !FreePlay()) return;
    u32 seconds = 0;
    if (ClockNow(Object(kTimerPtrVa, 0x24), &seconds)) me->clock = seconds;
    if (const u8* weather = Object(kWeatherPtrVa, 0x1320)) {
        const u8 profile = *(volatile u8*)(weather + 0x1271);
        const int sky = *(volatile u8*)(weather + 0x1275);
        if (sky >= 1 && sky <= 4) {
            me->sky = sky;
            me->skyForced = (*(volatile u32*)(weather + 4) & 2u) != 0;
        }
        if (profile < 16) me->weather = (u8)(profile | ((*(volatile u32*)(weather + 4) & 2u) ? 0x80 : 0));  // bit 7: forced by his story
    }
}

// The game that joined follows the server's day. Every update of the game thread.
void NetWorldFollow(const NetPeerState& host) {
    if (!g_cfg.netWorldSync || NetMode() != kNetClient || !FnsOk() || !FreePlay()) return;
    if (NetStoryLive()) NetSkyFollow(host);
    static DWORD said = 0;
    static bool saidAhead = false;
    const DWORD now = GetTickCount();
    if (g_daySetAt && now - g_daySetAt < 4000) return;
    // ---- the clock
    u8* timer = Object(kTimerPtrVa, 0x24);
    u32 mine = 0;
    if (ClockNow(timer, &mine)) {
        volatile float* acc = (volatile float*)(timer + 0x18);
        const float rate = *(volatile float*)(timer + 0x1C);
        float delta = *(volatile float*)(uintptr_t)kFrameDeltaVa;
        if (!(delta > 0.f && delta < 8.f)) delta = 0.f;
        const float a = *acc;
        const bool chain = a >= -120.f && a < 60.f && delta > 0.f && rate > 0.f && rate < 1000.f;  // the game took last frame's seconds
        const bool hostRuns = !host.paused && host.clock < 86400u;
        if (!hostRuns) {
            // The server's clock stands (its pause, an interior, a scene): this one stands with it, so no lead builds up that
            // would have to be made good afterwards.
            if (chain) *acc = a - delta * 3.f * rate;
        } else {
            int err = (int)host.clock - (int)mine;  // seconds this game is behind
            if (err > 43200) err -= 86400;
            if (err < -43200) err += 86400;
            // Behind: run forward (never more than twelve hours, so never through a whole day). Ahead by up to two hours: stand
            // until the server's clock arrives. Ahead by more: left alone and said once; a day is not skipped on its own.
            if (chain && err > 3) {
                const float k = err > 7200 ? 300.f : 60.f;  // the game's own fast-forward adds 300 x delta a frame
                float push = (float)err * 60.f;
                if (push > k * delta) push = k * delta;
                *acc = a + push;
            } else if (chain && err < -3 && err >= -7200) {
                *acc = a - delta * 3.f * rate;  // what the game is about to add: the clock stands
            } else if (err < -7200 && !saidAhead) {
                saidAhead = true;
                Log("multiplayer: this game's clock (%02u:%02u) is more than two hours ahead of the server's (%02u:%02u): not followed", mine / 3600,
                    mine / 60 % 60, host.clock / 3600, host.clock / 60 % 60);
                ShowNotice(L"Годинники не зведено", L"The clocks are not brought together",
                           L"Ваш день пішов далі за серверний більш ніж на дві години. Час зрівняється, коли сервер наздожене (сон у грі).",
                           L"Your day is more than two hours ahead of the server's. They meet once the server catches up (sleeping in the game).", 8);
            }
            if (err >= -7200) saidAhead = false;
            if ((err > 60 || (err < -60 && err >= -7200)) && (int)(now - said) > 15000) {
                said = now;
                Log("multiplayer: this game's clock is %02u:%02u, the server's %02u:%02u: %s", mine / 3600, mine / 60 % 60, host.clock / 3600,
                    host.clock / 60 % 60, err > 0 ? "running fast to catch up" : "standing until the server's catches up");
            }
        }
    }
    if (host.paused) return;
    // ---- the weather: the server's profile of the day, unless either story forces its own
    static DWORD lastWeather = 0;
    u8* weather = Object(kWeatherPtrVa, 0x1320);
    u8* game = *(u8* volatile*)(uintptr_t)kGameManagerPtrVa;
    // Only where the game itself changes the weather (the open town: game mode 7 at CGame+834FFCh, zone 0), and never over a
    // weather override a script has set (CGame+CFF3Ch >= 0).
    if (weather && game && host.weather < 16 && (int)(now - lastWeather) > 10000 && !(*(volatile u32*)(weather + 4) & 2u) &&
        *(volatile u32*)(game + 0x834FFC) == 7 && *(volatile u32*)(game + 0x834FE0) == 0 && *(volatile signed char*)(game + 0xCFF3C) < 0 &&
        *(volatile u8*)(weather + 0x1271) != host.weather) {
        lastWeather = now;
        const u8* table = *(const u8* volatile*)(weather + 0x1310);
        if (table && !IsBadReadPtr(table, 16 * 8)) {
            Log("multiplayer: the weather of the day follows the server's (profile %d -> %d)", (int)*(volatile u8*)(weather + 0x1271), (int)host.weather);
            *(volatile u8*)(weather + 0x1271) = host.weather;
            *(volatile u8*)(game + 0xCDD69) = host.weather;
            volatile u32* flags = (volatile u32*)(weather + 4);
            *flags = table[host.weather * 8 + 4] ? (*flags | 0x100u) : (*flags & ~0x100u);
            *(volatile signed char*)(game + 0xCFF3C) = -1;
            ((WeatherApplyFn)(uintptr_t)kWeatherApplyFn)(weather, -1, 0);
        }
    }
}

}  // namespace ufx
