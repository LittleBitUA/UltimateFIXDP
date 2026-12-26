// Multiplayer: the races (/race 1, 2, 3 and /race stop, or the buttons of the page). The game has three circuits in the town;
// here the server runs them for everybody. Who passed what is the server's judgement (netrace.h); this file is what a race does
// to this York: his car is put on the grid and held there until the start, the next point is his waypoint, the count, his place
// and the time are drawn.
//
// How the game puts a driven car somewhere (read in its code): the command of its own race scripts (0042E280) writes the place,
// raises bits 20000400h of car+434h and clears the byte car+12F0h. The car's update (005502C0) answers by freeing the car's
// physics, laying it level on the ground (005443B0) and leaving it idle: it stands and answers no key. Bit 8000000h, which York
// raises when he sits down at the wheel (004DCED0), makes the same function build the physics again and hand him the car. So the
// grid is the first half and "go" the second: nobody starts early, and nobody falls while the road there is still being loaded.
//
// The game's race scripts are never started: no flag, reward or time of a race gets into the save.
#include "../base.h"
#include "../sites.h"
#include "../ui/ui.h"

namespace ufx {
bool WorldActive();

namespace {

constexpr u32 kCarMoveFn = 0x541760, kCarStepFn = 0x5502C0, kCarDriveFn = 0x5501F0, kAreaOff = 0x834FE0;
constexpr u32 kCarFlags = 0x434, kCarActive = 0x12F0;
typedef void(__attribute__((thiscall)) * CarMoveFn)(void* car, const float* pos, const float* rot);

u8* g_held = nullptr;   // the car that stands on the grid
u8 g_placed = 0;        // the race it was put there for
u8* g_lookAt = nullptr; // a car just let go: what became of it is written to the log
DWORD g_lookWhen = 0;

// The light pillar and the arrows at the next point are the game's: every point of its circuits is a CObjectTarget that stands in the
// town all the time and shows itself while a script flag is set. The flags are part of the save and wake the race scripts, so they
// are left alone: only the object's own question "do I show" gets a yes for the point York drives to. The byte +49Ch keeps the
// object from telling York that he arrived (005B1F14); it sets that byte itself after each arrival and clears it when he is away.
volatile int g_wanted = -1;           // the destination York drives to
u8* volatile g_light = nullptr;       // its object
volatile DWORD g_lightAt = 0;
typedef bool(__attribute__((thiscall)) * TargetFlagFn)(void* target);
bool __attribute__((thiscall)) H_TargetShown(u8* target) {
    const int want = g_wanted;
    if (want >= 0 && *(volatile int*)(target + 0x494) == want) {
        const u32 game = *(volatile u32*)(uintptr_t)kGameManagerPtrVa;
        if (game && *(volatile u32*)(uintptr_t)(game + kAreaOff) == 0) {
            *(volatile u8*)(target + 0x49C) = 1;
            g_light = target;
            g_lightAt = GetTickCount();
            return true;
        }
    }
    return ((TargetFlagFn)(uintptr_t)kTargetFlagFn)(target);
}

float Sine(float x) { float r; __asm__("fsin" : "=t"(r) : "0"(x)); return r; }
float Cosine(float x) { float r; __asm__("fcos" : "=t"(r) : "0"(x)); return r; }
float Root(float x) { float r; __asm__("fsqrt" : "=t"(r) : "0"(x)); return r; }
bool En() { return g_cfg.language == 1; }

bool CodeOk() {
    static int ok = -1;
    if (ok < 0) {
        static const u8 kMove[8] = {0x8B, 0x44, 0x24, 0x04, 0x56, 0x8B, 0xF1, 0x81}, kStep[8] = {0x56, 0x8B, 0xF1, 0xF7, 0x86, 0x34, 0x04, 0x00},
                        kDrive[4] = {0x56, 0x8B, 0xF1, 0xE8};
        ok = BytesMatch(kCarMoveFn, kMove, 8) && BytesMatch(kCarStepFn, kStep, 8) && BytesMatch(kCarDriveFn, kDrive, 4) ? 1 : 0;
        if (!ok) Log("race: the car's functions differ from DP.exe 1.01b, the cars are not put on the grid");
    }
    return ok == 1;
}
u32& Flags(u8* car) { return *(u32*)(car + kCarFlags); }

void Say(const char* what, u8* car) {
    Log("race: %s (car %08X at %d %d %d, flags %08X, active %d, body %08X, speed %d)", what, (u32)(uintptr_t)car, (int)*(volatile float*)(car + 0x58),
        (int)*(volatile float*)(car + 0x5C), (int)*(volatile float*)(car + 0x60), Flags(car), (int)*(volatile u8*)(car + kCarActive), *(volatile u32*)(car + 0x26C),
        (int)*(volatile float*)(car + 0x13E4));
}

void Hold(u8* car, int course, int slot) {
    const net::RaceCourse& c = net::CourseOf(course);
    float at[3];
    net::RaceGrid(course, slot, Sine(c.yaw), Cosine(c.yaw), at);
    const float pos[4] = {at[0], at[1], at[2], 1.f}, rot[4] = {0.f, c.yaw, 0.f, 0.f};
    Say("York's car goes to the grid", car);
    ((CarMoveFn)(uintptr_t)kCarMoveFn)(car, pos, rot);
    *(volatile u32*)(car + 0x20) &= ~0x38u;
    Flags(car) |= 0x20000400u;
    *(volatile u8*)(car + kCarActive) = 0;
    g_held = car;
}
// The car is laid on the ground once more (the road may have come only now) and becomes York's again, in one update.
void Release(u8* car, const char* why) {
    Say(why, car);
    Flags(car) |= 0x28000400u;
    g_held = nullptr;
    g_lookAt = car;
    g_lookWhen = GetTickCount() + 700;
}

void Clock(wchar_t* to, u32 ms) { wsprintfW(to, L"%d:%02d.%d", (int)(ms / 60000u), (int)(ms / 1000u % 60u), (int)(ms / 100u % 10u)); }
const wchar_t* Name(int n, int me) {
    const wchar_t* s = n == me ? g_cfg.netNick : NetNickOf(n);
    return s[0] ? s : L"?";
}
bool AtTheWheel() {
    const u32 york = PlayerObjectNow();
    return york && *(volatile u32*)(uintptr_t)(york + 0x654) == 0x87;
}
void Centred(const wchar_t* text, float y, u32 colour, int px, int weight) {
    const float x = ui::SnapWhole(640.f - ui::PlainWidth(text, px, weight) * 0.5f);
    ui::DrawPlain(text, x + 1, y + 1, 0xFF000000, px, weight);
    ui::DrawPlain(text, x, y, colour, px, weight);
}

}  // namespace

void InstallNetRace() {
    if (!PatchJump(kSiteTargetShown.va, kSiteTargetShown.bytes, kSiteTargetShown.len, (const void*)H_TargetShown))
        Log("race: the objective code differs from DP.exe 1.01b: no light pillars at the points of a race, the waypoint's arrows only");
}

// Once an update of the player, in a session or not (a car on the grid is let go when the session ends). `car` = the car he drives, null otherwise.
void NetRaceStep(u8* car) {
    NetRaceNow r;
    const bool on = NetCoopOn() && NetRace(&r);
    const bool mine = on && net::RaceIn(r.v, r.me) && !((r.v.gone >> r.me) & 1);
    if (!on) g_placed = 0;  // (the next session counts its races from one again)
    if (g_lookAt && (int)(GetTickCount() - g_lookWhen) >= 0) {
        if (g_lookAt == car) Say("0.7 s after the start", car);
        g_lookAt = nullptr;
    }
    if (g_held && g_held != car) g_held = nullptr;  // he got out: a car without a driver stands idle anyway
    if (g_held && (!mine || r.v.phase != net::kRaceGrid || r.clock >= 0)) Release(g_held, mine && r.v.phase != net::kRaceNone ? "go" : "the race is off, the car is let go");
    if (!mine) return;
    if (r.v.phase == net::kRaceGrid && r.clock < -500 && car && !g_held && g_placed != r.v.id && CodeOk()) {
        g_placed = r.v.id;
        const u32 game = *(volatile u32*)(uintptr_t)kGameManagerPtrVa;
        if (!game || *(volatile u32*)(uintptr_t)(game + kAreaOff) != 0 || !WorldActive() || (*(volatile u32*)(car + 0xDC) & 0x60)) {
            Log("race: York's car is not put on the grid (not free play in the town)");
            return;
        }
        NetSaveMoved("the car is put on the grid");
        Hold(car, r.v.course, net::RaceSlot(r.v.entrants, r.me));
    }
}

// Once a frame from the Present hook, in a session or not: the next point is the waypoint while York races. True: there is
// something to draw.
bool NetRaceFrame() {
    static bool g_lent = false;
    NetRaceNow r;
    const bool on = NetCoopOn() && NetRace(&r);
    const bool drives = on && net::RaceIn(r.v, r.me) && (r.v.phase == net::kRaceGrid || r.v.phase == net::kRaceRun) && r.v.passed[r.me] < net::kRacePoints;
    if (drives) {
        const net::RaceCourse::Point& p = net::CourseOf(r.v.course).point[r.v.passed[r.me]];
        // (many of the game's markers lie at height 0 under a road that is higher: those stand at York's own height)
        const float place[3] = {(float)p.x, (float)p.y, (float)p.z};
        const int want = net::RaceTarget(r.v.course, r.v.passed[r.me]);
        static int told = -1;
        g_wanted = want;
        u8* light = g_light;
        const bool lit = light && GetTickCount() - g_lightAt < 300 && *(volatile int*)(light + 0x494) == want;
        if (lit && told != want) {
            told = want;
            Log("race: point %d is destination %d of the game: its light stands at %d %d %d, York at height %d, shown %d, icon %d, radius %d", r.v.passed[r.me] + 1, want,
                (int)*(volatile float*)(light + 0x58), (int)*(volatile float*)(light + 0x5C), (int)*(volatile float*)(light + 0x60),
                PlayerObjectNow() ? (int)*(volatile float*)(uintptr_t)(PlayerObjectNow() + 0x5C) : 0, *(volatile u8*)(light + 0x3B), *(volatile int*)(light + 0x460),
                (int)*(volatile float*)(light + 0x498));
        }
        WaypointLend(place, lit ? *(volatile int*)(light + 0x14) : -1);
        g_lent = true;
    } else {
        g_wanted = -1;
        g_light = nullptr;
        if (g_lent) WaypointLend(nullptr);  // (a shared story borrows it as well: net_story.cpp)
        g_lent = false;
    }
    return on && WorldActive() && !ui::IsOpen();
}

// Inside the overlay of net_chat.cpp.
void NetRaceDraw() {
    NetRaceNow r;
    if (!NetRace(&r)) return;
    const u32 text = 0xFFFFFFFF, muted = 0xFFB8C0CC, gold = 0xFFE0B040;
    const bool in = net::RaceIn(r.v, r.me);
    wchar_t t[128], time[24];
    if (r.v.phase == net::kRaceGather || r.v.phase == net::kRaceGrid) {
        const int left = r.clock < 0 ? (999 - r.clock) / 1000 : 0;
        wsprintfW(t, En() ? L"Race: circuit %d" : L"Перегони: траса %d", r.v.course);
        Centred(t, 22, muted, 16, ui::kSemibold);
        if (r.v.phase == net::kRaceGather) {
            wsprintfW(t, En() ? L"Start in %d s" : L"Старт за %d с", left);
            Centred(t, 42, text, 24, ui::kSemibold);
            const bool ready = AtTheWheel();
            Centred(ready ? (En() ? L"You take part" : L"Ви берете участь") : (En() ? L"To take part, be at the wheel in the town" : L"Щоб узяти участь, сядьте за кермо в місті"), 74,
                    ready ? 0xFF3CC46A : gold, 16, ui::kRegular);
        } else {
            wsprintfW(t, L"%d", left);
            Centred(t, 40, left <= 3 ? gold : text, left <= 3 ? 64 : 40, ui::kSemibold);
        }
        return;
    }
    if (r.v.phase == net::kRaceRun) {
        if (in && r.clock < 1500) Centred(En() ? L"GO!" : L"ВПЕРЕД!", 40, 0xFF3CC46A, 56, ui::kSemibold);
        const u32 ms = r.clock > 0 ? (u32)r.clock : 0u;
        if (in && !r.v.took[r.me]) {
            if (r.clock < 1500) return;
            int place = 0;
            for (int i = 0; i < r.count; ++i)
                if (r.order[i] == r.me) place = i + 1;
            wsprintfW(t, En() ? L"Place %d of %d" : L"%d місце з %d", place, r.count);
            Centred(t, 20, place == 1 ? gold : text, 26, ui::kSemibold);
            Clock(time, ms);
            int metres = -1;
            if (const u32 york = PlayerObjectNow()) {
                const net::RaceCourse::Point& p = net::CourseOf(r.v.course).point[r.v.passed[r.me] < net::kRacePoints ? r.v.passed[r.me] : net::kRacePoints - 1];
                const float dx = (float)p.x - *(volatile float*)(uintptr_t)(york + 0x58), dz = (float)p.z - *(volatile float*)(uintptr_t)(york + 0x60);
                metres = (int)(Root(dx * dx + dz * dz) * 0.1f);
            }
            if (r.v.passed[r.me] + 1 < net::kRacePoints)
                wsprintfW(t, En() ? L"%s    point %d of %d    %d m" : L"%s    точка %d з %d    %d м", time, r.v.passed[r.me] + 1, net::kRacePoints, metres);
            else
                wsprintfW(t, En() ? L"%s    the finish    %d m" : L"%s    фініш    %d м", time, metres);
            Centred(t, 52, text, 17, ui::kSemibold);
            return;
        }
    }
    // the table: for those who finished or only watch, and for everybody when it is over
    Centred(r.v.phase == net::kRaceOver ? (En() ? L"The race is over" : L"Перегони завершено") : (En() ? L"The race" : L"Перегони"), 20, text, 20, ui::kSemibold);
    for (int i = 0; i < r.count; ++i) {
        const int n = r.order[i];
        if (r.v.took[n]) {
            Clock(time, r.v.took[n]);
            wsprintfW(t, L"%d.  %s    %s", i + 1, Name(n, r.me), time);
        } else if ((r.v.gone >> n) & 1) {
            wsprintfW(t, En() ? L"%d.  left the game" : L"%d.  вихід із гри", i + 1);
        } else {
            wsprintfW(t, En() ? L"%d.  %s    point %d of %d" : L"%d.  %s    точка %d з %d", i + 1, Name(n, r.me), r.v.passed[n], net::kRacePoints);
        }
        Centred(t, 48.f + 22.f * (float)i, i == 0 && r.v.took[n] ? gold : muted, 16, ui::kSemibold);
    }
}

}  // namespace ufx
