// Going to a building of the town without the way there: York alone (/go) or everybody whom an administrator calls (/all). It is the
// game's own door: the player's update calls 005DF190 with the area, the variant and the entry of a door he walked through
// (00502BF8..00502C0F), and the game does the rest, the loading screen included. So what happens in a building happens as if York had
// come by its door. The places and their entries: netplace.h.
//
// The call is made in the player's update, where the door's is, and only when the door's would be: in free play, with no other change
// under way, York on foot. Until then the wish waits, half a minute at most.
#include "../base.h"
#include "../sites.h"

namespace ufx {
bool WorldActive();

namespace {

// thiscall(level task, area, variant, entry, mode, force), ret 14h. force 1 = loaded anew although the level is the same.
constexpr u32 kGoToFn = 0x5DF190, kLevelTaskVa = 0x13936F0, kAreaOff = 0x834FE0;
constexpr u32 kYorkVtable = 0x7767FC;
const u8 kGoToBytes[8] = {0x53, 0x55, 0x56, 0x33, 0xDB, 0x83, 0x3D, 0xD0};
typedef void(__attribute__((thiscall)) * GoToFn)(void* task, u32 area, u32 variant, u32 entry, u32 mode, u32 force);
constexpr DWORD kPatienceMs = 30000;

volatile int g_want = 0;
volatile DWORD g_wantAt = 0;
bool g_told = false;

void Tell(const wchar_t* uk, const wchar_t* en) { ChatTell(g_cfg.language == 1 ? en : uk); }

// The weapons' part of a place: the scripts can forbid York his weapons (00000AD; bits of these masks). Written down two seconds
// after he came somewhere, so that a log says whether a building lets him shoot.
void WatchPlace(const u8* game) {
    static u32 zone[2] = {0xFFFFFFFFu, 0xFFFFFFFFu};
    static DWORD since = 0;
    static int said = 0;
    const u32 a = *(const volatile u32*)(game + kAreaOff), b = *(const volatile u32*)(game + kAreaOff + 4);
    const DWORD now = GetTickCount();
    if (a != zone[0] || (a && b != zone[1])) {
        zone[0] = a;
        zone[1] = b;
        since = (now ? now : 1u);
    } else if (since && now - since > 2000 && said < 30) {
        ++said;
        since = 0;
        Log("multiplayer: in area %u %u the action masks are %08X %08X %08X (a weapon is refused by 20000h, 80000h, 200000h)", a, b, *(const volatile u32*)(game + 0x8C5D0),
            *(const volatile u32*)(game + 0x8C5D4), *(const volatile u32*)(game + 0x8C5D8));
    }
}

}  // namespace

void NetPlaceText(wchar_t* to, int value) {
    const bool en = g_cfg.language == 1, outside = value > (int)net::kOutside;
    const net::Place& p = net::PlaceOf((u32)value);
    wsprintfW(to, outside ? (en ? L"%s, outside" : L"%s, біля входу") : L"%s", en ? p.en : p.uk);
}

void NetGoPlace(int value) {
    if (!net::PlaceOk((u32)value)) return;
    g_wantAt = GetTickCount();
    g_told = false;
    g_want = value;
}

void NetPlaceStep(u8* player) {
    const u8* game = *(const u8* volatile*)(uintptr_t)kGameManagerPtrVa;
    if (!game || *(volatile u32*)player != kYorkVtable) return;
    if (NetCoopOn()) WatchPlace(game);
    const int value = g_want;
    if (!value) return;
    if (!NetCoopOn()) {
        g_want = 0;
        return;
    }
    static int known = -1;
    if (known < 0) known = BytesMatch(kGoToFn, kGoToBytes, 8) ? 1 : 0;
    const u32 area = *(const volatile u32*)(game + kAreaOff), variant = *(const volatile u32*)(game + kAreaOff + 4);
    // Out of the town and the ordinary buildings lies the story: nobody is taken from there.
    if (!known || (area && (variant || !net::PlaceByArea(area)))) {
        g_want = 0;
        Log("places: not from here (area %u %u, function %s)", area, variant, known ? "known" : "differs from DP.exe 1.01b");
        Tell(L"* звідси перейти не можна", L"* there is no way from here");
        return;
    }
    const u32 state = *(volatile u32*)(player + 0x654);
    const bool seated = state == 0x87 || state == 0x88 || state == 0x38;
    if (GetTickCount() - g_wantAt > kPatienceMs) {
        g_want = 0;
        Log("places: given up (step %u, gate %X, York's state %X)", *(volatile u32*)(uintptr_t)kGameplayModeVa, *(volatile u32*)(uintptr_t)kActionGateVa, state);
        Tell(L"* перехід скасовано: гра зайнята або Йорк у машині", L"* not gone: the game is busy or York sits in a car");
        return;
    }
    if (seated && !g_told) {
        g_told = true;
        Tell(L"* щоб перейти, вийдіть із машини (пів хвилини)", L"* to go there, get out of the car (half a minute)");
    }
    const bool still = *(volatile u32*)(uintptr_t)kGameplayModeVa == 3 && !(*(volatile u32*)(uintptr_t)kActionGateVa & 0x268u);
    if (seated || state == 0x40 || !still || !WorldActive() || !NetFreePlay()) return;
    g_want = 0;
    const net::Place& p = net::PlaceOf((u32)value);
    const bool outside = value > (int)net::kOutside;
    const u32 to = outside ? 0u : p.area, entry = outside ? p.outside : p.inside;
    NetSaveMoved("York goes to a place");
    Log("places: York goes from area %u to area %u, entry %u", area, to, entry);
    NetLevelGoes("York goes to another place");  // (the hook at the level change does it too; this does not depend on it)
    // From one end of the town to the other the ground has to be loaded, which the game only does for a new level.
    ((GoToFn)(uintptr_t)kGoToFn)((void*)(uintptr_t)kLevelTaskVa, to, 0, entry, *(const volatile u32*)(game + kAreaOff + 0x18), !area && !to ? 1u : 0u);
}

}  // namespace ufx
