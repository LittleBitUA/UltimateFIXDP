// Multiplayer: friendly fire. Off until the server's player or an administrator allows it (/ff, or the switch of the page).
//
// How a hit works in the game (read in its code, docs/technical/06): a bullet and a blow alike are a ray; the object it meets
// is given event 1Ch with a record of the hit (place, direction, who, weapon, damage) through the handler at +44h of the
// object. An object with bit 10h of +DCh is left out of the ray, which is how the others' figures let every shot pass.
//
// Whoever hits: while fire is on, the figures of the players on foot lose that bit, and their handler is wrapped by one that
// notes "York hit this player with that weapon" and keeps the event to itself. The note goes to the server (net::Session::
// Strike), which checks it and passes it on: a weapon's number and a count, never a strength.
//
// Whoever is hit: his own game works out what it takes from him (net::HitPercent) and hands York the game's own event 1Ch, so
// the flinch, the sound, the shaking and the health are the game's. It waits until the game takes a hit (York is untouchable
// for a moment after each) and is dropped after two seconds. A player's hit never ends his game: the one that would is turned
// into being knocked down, his health comes back full and nothing touches him for five seconds; the server counts the fight.
#include "../base.h"
#include "../sites.h"

namespace ufx {
namespace {

typedef void(__cdecl* EventFn)(void* object, int event, void* data);
constexpr int kHitEvent = 0x1C;
constexpr DWORD kKeepMs = 2000, kSafeMs = 5000, kBlowGapMs = 350, kCalmMs = 10000;

struct HitRecord {  // 50h bytes, as the game's ray fills it
    float pos[4], dir[4];
    void* source;
    u32 z24, z28, z2C, z30;
    float angle;    // of the direction, atan2(x, z)
    u32 z38, z3C;
    int item;
    short damage;
    u8 reaction;    // 8..0Eh a flinch, 0 knocked down
    u8 z47;
    u32 z48, z4C;
};
static_assert(sizeof(HitRecord) == 0x50, "the game's hit record");

struct Target {
    u8* doll;
    EventFn theirs;  // the handler the game gave the figure (none for a plain character, as far as was seen)
    int item, rays;
    DWORD blowAt;
    bool said;
} g_target[net::kMaxPlayers];
u8* g_me = nullptr;

bool Code(u32 va) { return va >= 0x10000 && !IsBadReadPtr((const void*)(uintptr_t)va, 1); }
inline float Atan2f(float y, float x) { float r; __asm__("fpatan" : "=t"(r) : "0"(x), "u"(y) : "st(1)"); return r; }

void __cdecl FigureEvent(void* object, int event, void* data) {
    Target* t = nullptr;
    for (Target& k : g_target)
        if (k.doll == object) t = &k;
    if (event == kHitEvent) {
        const HitRecord* h = (const HitRecord*)data;
        if (!t || !h || !g_me || h->source != g_me) return;  // an enemy's shot, or a scene's: a figure takes no harm
        int item = h->item;
        if (!net::WeaponItem(item)) {
            const u8* gm = *(const u8* volatile*)(uintptr_t)kGameManagerPtrVa;
            item = gm ? *(volatile int*)(gm + 0x98E48) : 0;
            if (!net::WeaponItem(item)) item = 0;
        }
        const int plain = item >= 34 ? item - 33 : item;
        if (plain < net::kFirstGun) {  // the ray of a blow is cast in every update of the swing: one hit
            const DWORD now = GetTickCount();
            if (t->blowAt && now - t->blowAt < kBlowGapMs) return;
            t->blowAt = (now ? now : 1u);
        }
        if (t->rays && t->item != item) return;  // (one weapon an update)
        t->item = item;
        const int most = plain == net::kShotgun ? net::kMaxRays : 2;
        if (t->rays < most) ++t->rays;
        return;
    }
    if (t && t->theirs) t->theirs(object, event, data);
}

// ---- York is hit
int g_pain = 0, g_painBy = -1;  // percent that waits, and who gave it
DWORD g_painAt = 0, g_safeFrom = 0;
bool g_safe = false;
DWORD g_hurtAt = 0;  // when another player last hurt York
volatile bool g_healAsked = false;

bool TakesHits(const u8* player) {
    const u32 st = *(volatile u32*)(player + 0x654);
    return *(volatile u32*)(uintptr_t)kGameplayModeVa == 3 && !(*(volatile u32*)(uintptr_t)kEventModeVa & 0x80000000u) && st != 0x85 && st != 0x87 && st != 0x88 &&
           st != 0x38 && st != 0x7B && st != 0x7F && st != 0x82 && !(*(volatile float*)(player + 0x898) > 0.f);
}

// Gives York the game's own hit. False: the game did not take it now.
bool HurtYork(u8* player, int damage, bool down, const float from[3]) {
    const u32 handler = *(volatile u32*)(player + 0x44);
    if (!Code(handler)) return false;
    HitRecord h = {};
    for (int i = 0; i < 3; ++i) h.pos[i] = *(volatile float*)(player + 0x58 + 4 * i);
    h.pos[1] += 12.f;
    h.pos[3] = 1.f;
    h.dir[0] = *(volatile float*)(player + 0x58) - from[0];
    h.dir[2] = *(volatile float*)(player + 0x60) - from[2];
    h.angle = h.dir[0] * h.dir[0] + h.dir[2] * h.dir[2] > 0.01f ? Atan2f(h.dir[0], h.dir[2]) : *(volatile float*)(player + 0x7C) + 3.14159265f;
    h.source = player;  // (nothing of York's own code reads it; an object that is certain to exist)
    h.damage = (short)damage;
    h.reaction = down ? 0 : 8;
    ((EventFn)(uintptr_t)handler)(player, kHitEvent, &h);
    return (*(volatile u32*)(player + 0x638) & 0x20000000u) != 0;
}

void HurtStep(u8* player) {
    const DWORD now = GetTickCount();
    if (g_safe && now - g_safeFrom >= kSafeMs) g_safe = false;
    int by = -1, item = 0, rays = 0;
    while (NetTakeHit(&by, &item, &rays)) {
        const int pct = net::HitPercent(item, rays);
        if (g_safe || !NetFire() || pct <= 0) continue;
        if (!g_pain) g_painAt = now;
        g_pain += pct;
        if (g_pain > net::kHitCap) g_pain = net::kHitCap;
        g_painBy = by;
    }
    if (!g_pain) return;
    if (!NetFire() || g_safe || now - g_painAt > kKeepMs) {
        g_pain = 0;
        return;
    }
    u8* gm = *(u8* volatile*)(uintptr_t)kGameManagerPtrVa;
    if (!gm || !TakesHits(player)) return;
    const int kind = *(volatile signed char*)(gm + 0x8CA12);
    if (kind < 0 || kind > 4) return;
    volatile float* health = (volatile float*)(gm + 0xCEB88 + kind * 4);
    const float full = *(volatile float*)(gm + 0xCEB74 + kind * 4), have = *health;
    if (!(full >= 1.f && full < 30000.f) || !(have > 0.f)) return;
    int damage = (int)(full * (float)g_pain * 0.01f);
    if (damage < 1) damage = 1;
    float from[3] = {*(volatile float*)(player + 0x58), 0.f, *(volatile float*)(player + 0x60)};
    NetPeerState s;
    if (NetCoopPlayer(g_painBy, &s))
        for (int i = 0; i < 3; ++i) from[i] = s.pos[i];
    const bool beaten = have - (float)damage < 1.f;
    static int said = 0;
    static DWORD waited = 0;  // (a hit that waits is asked again every update and written down once)
    const bool taken = HurtYork(player, beaten ? 1 : damage, beaten, from);
    if (said < 60 && (taken || waited != g_painAt)) {
        ++said;
        if (!taken) waited = g_painAt;
        Log("friendly fire: player %d takes %d %% from York (%d of %d, he had %d)%s%s", g_painBy, g_pain, damage, (int)full, (int)have, beaten ? ", York is beaten" : "",
            taken ? "" : ": the game does not take it now, asked again for two seconds");
    }
    if (!taken) return;  // asked again in the next update, for two seconds
    g_pain = 0;
    g_hurtAt = (now ? now : 1u);
    if (beaten) {
        *health = full;  // (never a Game Over by a player's hand)
        g_safe = true;
        g_safeFrom = now;
        NetDowned(g_painBy);
    }
}

// ---- the co-op story: a blow that would end York's game knocks him down instead, and he gets up with a third of his health
constexpr DWORD kRiseMs = 3000;
u8* g_guarded = nullptr;
EventFn g_yorks = nullptr;
DWORD g_fellAt = 0;
void __cdecl YorkEvent(void* object, int event, void* data) {
    const EventFn game = g_yorks;
    if (!game) return;
    u8* gm = *(u8* volatile*)(uintptr_t)kGameManagerPtrVa;
    // (the session may be over while York still has this handler: then every blow is the game's own again)
    if (event != kHitEvent || !data || !gm || object != g_guarded || !NetStoryLive() || !NetPeerHeard()) return game(object, event, data);
    const int kind = *(volatile signed char*)(gm + 0x8CA12);
    if (kind < 0 || kind > 4) return game(object, event, data);
    if (g_fellAt && GetTickCount() - g_fellAt < kRiseMs) return;  // nothing touches him while he gets up
    g_fellAt = 0;
    volatile float* health = (volatile float*)(gm + 0xCEB88 + kind * 4);
    const float have = *health, full = *(volatile float*)(gm + 0xCEB74 + kind * 4);
    HitRecord h = *(const HitRecord*)data;
    // (533294: the damage of the items 1Dh and 3Eh is multiplied; of every other hit it is taken as it is, 5332E5)
    const float weight = h.item == 0x1D || h.item == 0x3E ? 4.f : 1.f;
    if (!(have > 0.f) || !(full >= 1.f) || have - (float)h.damage * weight >= 1.f) return game(object, event, data);
    h.damage = 1;
    h.item = 0;
    h.reaction = 0;
    if (have < 2.f) *health = 2.f;
    game(object, event, &h);
    if (!(*(volatile u32*)((u8*)object + 0x638) & 0x20000000u)) {  // (the game did not take it)
        *health = have;
        return;
    }
    *health = full * 0.35f;
    g_fellAt = StampNow();
    static int said = 0;
    if (said < 40 && ++said) Log("story: York falls (%d of %d, a blow of %d) and gets up", (int)have, (int)full, (int)((const HitRecord*)data)->damage);
}

}  // namespace

// Every update of a shared story: York's own handler of events goes through YorkEvent while others play with him.
void NetFightGuard(u8* york, bool on) {
    volatile u32* slot = york ? (volatile u32*)(york + 0x44) : nullptr;
    const u32 ours = (u32)(uintptr_t)&YorkEvent;
    if (!slot) return;
    if (on && *slot != ours && Code(*slot)) {
        g_yorks = (EventFn)(uintptr_t)*slot;
        g_guarded = york;
        *slot = ours;
    } else if (!on && *slot == ours && g_yorks) {
        *slot = (u32)(uintptr_t)g_yorks;
        g_guarded = nullptr;
    }
}

// From the figures' step, every update: the figure `doll` shows player `who`; `on` = he is on foot and to be seen.
void NetFightFigure(u8* doll, int who, bool on) {
    if (who < 0 || who >= net::kMaxPlayers) on = false;
    volatile u32* bits = (volatile u32*)(doll + 0xDC);
    if (!on || !NetFire()) {
        *bits |= 0x10u;  // shots pass
        return;
    }
    for (int n = 0; n < net::kMaxPlayers; ++n)  // (the figure showed somebody else before)
        if (n != who && g_target[n].doll == doll) {
            g_target[n].doll = nullptr;
            g_target[who].theirs = g_target[n].theirs;
        }
    Target& t = g_target[who];
    volatile u32* slot = (volatile u32*)(doll + 0x44);
    const u32 ours = (u32)(uintptr_t)&FigureEvent;
    if (*slot != ours) {
        const u32 was = *slot;
        if (was && !Code(was)) {  // nothing known: left alone, and no shot stops on it
            *bits |= 0x10u;
            return;
        }
        t.theirs = (EventFn)(uintptr_t)was;
        *slot = ours;
    }
    if (t.doll != doll) {
        t.doll = doll;
        t.rays = 0;
        t.said = false;
    }
    *bits &= ~0x10u;
    if (!t.said) {
        t.said = true;
        Log("friendly fire: player %d can be hit (figure %08X, its handler was %08X, bytes %d %d, model %08X)", who, (u32)(uintptr_t)doll, (u32)(uintptr_t)t.theirs,
            (int)*(volatile u8*)(doll + 0x28), (int)*(volatile u8*)(doll + 0x29), *(volatile u32*)(doll + 0x160));
    }
}

// /heal: York's health made full. Not within ten seconds of another player's hit, or no fight would ever end.
void NetHeal() { g_healAsked = true; }
void NetHealStep(u8*) {
    if (!g_healAsked) return;
    g_healAsked = false;
    const bool en = g_cfg.language == 1;
    if (NetFire() && g_hurtAt && GetTickCount() - g_hurtAt < kCalmMs) {
        ChatTell(en ? L"* not in a fight: ten seconds after the last hit" : L"* не під час бою: за десять секунд після останнього влучання");
        return;
    }
    u8* gm = *(u8* volatile*)(uintptr_t)kGameManagerPtrVa;
    const int kind = gm ? *(volatile signed char*)(gm + 0x8CA12) : -1;
    if (kind < 0 || kind > 4) return;
    volatile float* health = (volatile float*)(gm + 0xCEB88 + kind * 4);
    const float full = *(volatile float*)(gm + 0xCEB74 + kind * 4), have = *health;
    if (!(full >= 1.f && full < 30000.f) || !(have > 0.f)) {
        ChatTell(en ? L"* not now" : L"* зараз не можна");
        return;
    }
    if (have < full) *health = full;
    Log("multiplayer: /heal, York had %d of %d", (int)have, (int)full);
    ChatTell(en ? L"* York's health is full" : L"* здоров'я відновлено");
}

// Once an update of the player, while a session runs: what York hit goes out, what hit him is taken.
void NetFightStep(u8* player) {
    g_me = player;
    static int said = 0;
    for (int n = 0; n < net::kMaxPlayers; ++n) {
        Target& t = g_target[n];
        if (!t.rays) continue;
        const bool sent = NetStrike(n, t.item, t.rays);
        if (said < 40) {
            ++said;
            Log("friendly fire: York hit player %d with item %d, %d ray(s)%s", n, t.item, t.rays, sent ? "" : ": not counted (out of reach, or fire is off)");
        }
        t.rays = 0;
    }
    HurtStep(player);
}

}  // namespace ufx
