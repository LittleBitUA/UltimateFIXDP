// Multiplayer: the enemies of the shared story. The rules (who leads which one, what is told) are portable and tested: netfoe.h.
//
//   which one    an enemy that stands in the files of his place has a number there (node +2Ah, the game's own key for its save).
//                The ones the game makes by itself, at night in the open, have none: the game that made one gives it a number and
//                tells what it is (kStFoeMade), and the others make the same one where it stands. The game's own limit (three at a
//                time) counts those too, so two players do not meet twice as many.
//   the leader   his game runs the enemy as ever: he sees, chases, grips and hurts that game's York only.
//   the others   call the game's step with the enemy paused (+1Ch bit 4, the way its scripts hold one still: the ground, the shadow
//                and the fade go on, the thinking does not), then put him where the leader's stands, in his motion.
//   in wait      many lie hidden until a York walks into their zone (the zone's message 277Eh, 49F090). Each game asks its own York
//                alone, so whoever's comes first tells the others (kStFoeUp), and theirs come out too, the way the message does it.
//   a hit        works at once in the game of who shot; the health it took is told as a number and taken off everywhere. A reeling
//                or dying enemy plays that out by the game's own states, in every game.
//   a boss       has one health for all, and ends in the game of whoever ends it: the event that follows is shared by the story. His
//                place and what he does are led by one game like any enemy's (BossStep), but nobody holds his head still: a boss's
//                blows, sparks and helpers are made by it. The others put him in the leader's place and begin the leader's states.
//   a resident   is led by nobody: he lives by the common timetable in every game, and only the small differences go (ManStep).
//
// Read in the code of DP.exe 1.01b; NOT yet run in a game with two players.
#include "../base.h"
#include "../sites.h"

namespace ufx {
namespace {
#define THISCALL __attribute__((thiscall))
using net::FoeBook;
using net::FoeWire;
using net::StoryMsg;

enum : u8 { kStFoeHit = 48, kStFoeDead = 49, kStBossHit = 50, kStFoeMade = 51, kStFoeUp = 54, kStBossHas = 56 };
constexpr u32 kAreaOff = 0x834FE0;
constexpr int kNear = 64;

struct Known {
    u8* npc;
    u32 handle;       // (an object made later may lie at the same address)
    u16 key;
    bool used, dead, waits, theirs;  // theirs = he fell by another player's hand
    int health;
    int state;
    DWORD first, seen, upTold;
} g_known[kNear];
FoeBook g_book;
struct MadeFoe {
    u8* npc;          // null: he does not stand here (not yet, or this game took him away: York was far)
    u32 handle;
    u16 key;
    u8 subtype, group, model, weapon, bits;
    u16 place;
    DWORD at;         // when he came to be known, or went
    DWORD told;       // (told again now and then: who was between two places did not take it)
    bool used;
} g_made[32];
u32 g_madeSerial = 0;
struct Man {          // a resident, by his number
    u8* npc;
    u32 handle;
    DWORD first, seen;
    net::ManFollow follow;
} g_men[64];
struct Led { u16 key; FoeWire w; DWORD at; } g_led[kNear];
int g_ledCount = 0;
u32 g_seq = 0;
void* g_stepWas = nullptr;
void* g_hitWas = nullptr;
bool g_ready = false;
int g_said = 0;
u8* g_boss = nullptr;
u32 g_bossHandle = 0;  // (another one may be made at the same address)
float g_bossHealth = 0;
net::BossShare g_share;
net::BossFollow g_bossFollow;
u8 g_others = 0;
float g_place[4][3];

bool Say() { return g_said < 200 && ++g_said; }
u8* Game() { return *(u8* volatile*)(uintptr_t)kGameManagerPtrVa; }
u8 Area() { return (u8)*(volatile u32*)(Game() + kAreaOff); }
u8 Variant() { return (u8)*(volatile u32*)(Game() + kAreaOff + 4); }
u8* York() {
    void* table = *(void* volatile*)(uintptr_t)0xBD7670;
    const u32 handle = *(volatile u32*)(uintptr_t)0x8A9BA4;
    return !table || handle == 0xFFFFFFFFu ? nullptr : ((u8*(THISCALL*)(void*, u32))(uintptr_t)0x6C5FD0)(table, handle);
}
void* Resources() { return ((void*(__cdecl*)())(uintptr_t)0x4051F0)(); }
float Root(float v) { __asm__("fsqrt" : "+t"(v)); return v; }

int Kind(u8* npc) { return (signed char)((char(THISCALL*)(void*))(uintptr_t)(*(u32**)npc)[0xA4 / 4])(npc); }
void SetState(u8* npc, int state, int step) { ((void(THISCALL*)(void*, int, int))(uintptr_t)(*(u32**)npc)[0xF4 / 4])(npc, state, step); }
// `how` = the state and the step the other game began with (net::FoeFall), 0 = not known.
void Kill(u8* npc, u16 how = 0) {  // by another player's hand
    NetHoldDrops(true);
    *(volatile short*)(npc + 0x66E) = 0;
    if (*(volatile u8*)(npc + 0x621) == 5) SetState(npc, 0xF, 0x32);  // (the one on the walls falls first)
    else if (how) SetState(npc, how & 0xFF, how >> 8);
    else SetState(npc, 0x13, 0);
    NetHoldDrops(false);
}

// Two ways to lie in wait: +6A4h says how he comes out (80h, 100h, 200h) while +6A0h bit 40000000h stands, or +698h bit 4000h.
bool Rises(const u8* npc) { return (*(volatile const u32*)(npc + 0x6A4) & 0x380u) && (*(volatile const u32*)(npc + 0x6A0) & 0x40000000u); }
bool Waits(const u8* npc) { return Rises(npc) || (*(volatile const u32*)(npc + 0x698) & 0x4000u); }
void ComeOut(u8* npc) {  // as the zone's message does it (49F090), and with its own refusals
    if ((*(volatile u32*)(npc + 0xD8) & 0x4000000u) || *(volatile u8*)(npc + 0x38)) return;
    if (Rises(npc)) {
        const u32 how = *(volatile u32*)(npc + 0x6A4);
        *(volatile u32*)(npc + 0x6A0) |= 0x10000000u;
        SetState(npc, 0x15, how & 0x80u ? 0x14 : how & 0x100u ? 0x1E : 0x28);
        return;
    }
    ((void(THISCALL*)(void*))(uintptr_t)0x47C320)(npc);
}

// The number of an enemy in the files of his place, FFFFh = he has none.
u16 KeyOf(u8* npc) {
    if (!*(volatile u8*)(uintptr_t)0x1437A24) return 0xFFFF;
    const int node = ((int(THISCALL*)(void*))(uintptr_t)0x4607A0)(npc);
    const u8* nodes = *(const u8* volatile*)(uintptr_t)0x1437A38;
    if (node < 0 || node > 4000 || !nodes) return 0xFFFF;
    return *(const volatile u16*)(nodes + node * 0x3C + 0x2A);
}
Known* Find(u8* npc, u16 key, DWORD now) {
    Known* spare = nullptr;
    for (Known& k : g_known) {
        if (k.used && k.npc == npc && k.key == key && k.handle == *(volatile u32*)(npc + 0x3C)) return &k;
        if (!k.used || now - k.seen > 3000) spare = &k;
    }
    if (!spare) return nullptr;
    *spare = {};
    spare->used = true;
    spare->npc = npc;
    spare->handle = *(volatile u32*)(npc + 0x3C);
    spare->key = key;
    spare->health = -1;
    spare->first = now;
    return spare;
}

void Tell(u8 kind, u16 key, u32 flags, u32 c, u16 angle = 0) {
    StoryMsg m = {};
    m.kind = kind;
    m.who = (u8)(NetMyNumber() < 0 ? 0 : NetMyNumber());
    m.a = key;
    m.b = (u32)Area() | (u32)Variant() << 8 | flags << 16;
    m.c = c;
    m.d = (u32)NetStoryRun() << 16 | angle;
    if (NetMode() == kNetHost)
        for (int n = 1; n < net::kMaxPlayers; ++n) NetStoryTell(n, m);
    else NetStoryTell(0, m);
}

u8* Object(u32 handle) {
    void* table = *(void* volatile*)(uintptr_t)0xBD7670;
    return !table || handle == 0xFFFFFFFFu ? nullptr : ((u8*(THISCALL*)(void*, u32))(uintptr_t)0x6C5FD0)(table, handle);
}
MadeFoe* MadeSlot(u16 key) {
    MadeFoe* free = nullptr;
    for (MadeFoe& m : g_made) {
        if (m.used && m.key == key) return nullptr;
        if (!m.used && !free) free = &m;
    }
    return free;
}
void TellMade(const MadeFoe& f) {
    StoryMsg m = {};
    m.kind = kStFoeMade;
    m.who = (u8)(NetMyNumber() < 0 ? 0 : NetMyNumber());
    m.a = f.key;
    m.b = (u32)Area() | (u32)Variant() << 8 | (u32)f.subtype << 16 | (u32)f.group << 24;
    m.c = (u32)f.model | (u32)f.weapon << 8 | (u32)f.bits << 16;
    m.d = (u32)f.place | (u32)NetStoryRun() << 16;
    if (NetMode() == kNetHost)
        for (int n = 1; n < net::kMaxPlayers; ++n) NetStoryTell(n, m);
    else NetStoryTell(0, m);
}
int NodeOf(u16 place) {  // the node of the files a made one belongs to, -1 = there is none such here
    if (!*(volatile u8*)(uintptr_t)0x1437A24) return -1;
    const int node = *(volatile u16*)(uintptr_t)0x1438B9E + (int)place, count = *(volatile int*)(uintptr_t)0x1437A28;
    return place < 0x4000 && node < count && *(const void* volatile*)(uintptr_t)0x1437A38 ? node : -1;
}
// Another game's made enemy is made here too, where he is now.
void MakeHere(MadeFoe& f, const float at[3], DWORD now) {
    f.at = now;
    const int node = NodeOf(f.place);
    void* main = *(void* volatile*)(uintptr_t)0x138A760;
    if (node < 0 || !main) {
        f.used = false;
        return;
    }
    alignas(16) u8 rec[0x40] = {};
    for (int i = 0; i < 3; ++i) *(float*)(rec + 4 * i) = at[i];
    *(float*)(rec + 0xC) = 1.f;
    *(u32*)(rec + 0x28) = 0x40000000u | (f.bits & 1 ? 0x80u : 0u) | (f.bits & 2 ? 0x100u : 0u);
    *(u32*)(rec + 0x2C) = *(const volatile u32*)(*(const u8* volatile*)(uintptr_t)0x1437A38 + node * 0x3C + 0x2C);
    rec[0x30] = 3;
    rec[0x31] = f.subtype;
    rec[0x32] = f.model;
    rec[0x33] = f.weapon;
    rec[0x34] = f.group;
    *(u16*)(rec + 0x3C) = f.place;
    u8* npc = ((u8*(THISCALL*)(void*, void*, int))(uintptr_t)0x4AB200)(main, rec, -1);
    if (!npc) return;  // (tried again in a while)
    f.npc = npc;
    f.handle = *(volatile u32*)(npc + 0x3C);
    if (Say()) Log("enemies: number %04X of another player's night stands here too", f.key);
}
u16 KeyOfMade(u8* npc) {
    for (const MadeFoe& m : g_made)
        if (m.used && m.npc == npc && m.handle == *(volatile u32*)(npc + 0x3C)) return m.key;
    return 0xFFFF;
}
void MadeStep(u8 before, DWORD now) {
    const u8* york = York();
    for (MadeFoe& m : g_made) {
        if (!m.used) continue;
        const FoeBook::Foe* f = g_book.At(m.key);
        if (m.npc && Object(m.handle) != m.npc) {  // gone from here
            m.npc = nullptr;
            m.at = now;
        }
        if (m.npc) {
            if (g_others && f && f->leader == g_book.Me() && !f->dead && ((g_others & ~before) || now - m.told > 4000)) {
                m.told = (now ? now : 1u);
                TellMade(m);
            }
            continue;
        }
        if ((f && f->dead) || now - m.at > 12000 || (f && f->heard && now - f->heardAt > 10000)) {
            m.used = false;
            continue;
        }
        if (!f || !f->heard || !york || f->leader == g_book.Me() || now - f->heardAt > 1000 || now - m.at < 100) continue;
        const float x = f->at[0] - *(const volatile float*)(york + 0x58), z = f->at[2] - *(const volatile float*)(york + 0x60);
        if (x * x + z * z < 500.f * 500.f) MakeHere(m, f->at, now);
        else m.at = now;  // (he waits for York to come nearer)
    }
}

bool Reels(int state) { return state >= 0xF && state <= 0x13; }
bool Grips(int state) { return net::FoeGrips(state); }

// The game's own step. One who falls dead takes the motion his number says: the game would throw dice for it (499170, step 0).
void RunStep(u8* npc, u16 key) {
    const bool falls = g_others && *(volatile u8*)(npc + 0x618) == 0x13 && *(volatile u8*)(npc + 0x619) == 0;
    ((void(THISCALL*)(void*))g_stepWas)(npc);
    const int lies = *(volatile u8*)(npc + 0x619), want = net::FoeLies(key);
    if (!falls || *(volatile u8*)(npc + 0x618) != 0x13 || (lies != 1 && lies != 2) || lies == want) return;
    if (*(volatile u8*)(npc + 0x621) == 2 && (*(volatile u32*)(npc + 0x6A0) & 0x40000u)) return;  // (that one has a single way)
    ((void(THISCALL*)(void*, int, float, int))(uintptr_t)0x478880)(npc, want == 1 ? 0x2800 : 0x2801, 0.f, 1);
    *(volatile u8*)(npc + 0x619) = (u8)want;
}

// Another place, or this game's first: everything known of the last one is let go, whoever notices it first.
void EnterPlace() {
    if (!g_book.Enter(Area(), Variant())) return;
    for (Known& k : g_known) k = {};
    for (MadeFoe& f : g_made) f = {};
    for (Man& m : g_men) m = {};
    g_ledCount = 0;
    g_boss = nullptr;
}

void Follow(u8* npc, u16 key, DWORD now) {
    const FoeBook::Foe* f = g_book.At(key);
    float at[4], yaw;
    if (!f || !g_book.Where(key, now, at, &yaw)) return;
    at[3] = 1.f;
    ((void(THISCALL*)(void*, const float*))(uintptr_t)0x480210)(npc, at);
    ((void(THISCALL*)(void*, float))(uintptr_t)0x47A160)(npc, yaw);
    // +DCh bit 80h: he is turned by a quaternion (on walls and ceilings), and the call above only notes his yaw at +748h. Told by the
    // yaw alone he stood askew.
    float turn[4];
    if ((*(volatile u32*)(npc + 0xDC) & 0x80u) && g_book.Turned(key, now, turn)) ((void(THISCALL*)(void*, const float*))(uintptr_t)0x478940)(npc, turn);
    const int motion = f->last.motion;
    if (!motion) return;
    const void* want = ((void*(THISCALL*)(void*, u32, u32))(uintptr_t)0x6B2BE0)(Resources(), (u32)motion, 1);
    if (!want) return;  // (not loaded here)
    if (*(const void* volatile*)(npc + 0x18C) != want)
        ((void(THISCALL*)(void*, int, float, float, int, int))(uintptr_t)(*(u32**)npc)[0x50 / 4])(npc, motion, (float)f->last.frame / 16.f, 6.f, 1, 0);
    *(volatile float*)(npc + 0x1F8) = (float)f->last.rate / 32.f;
}

void Lead(u8* npc, u16 key, DWORD now) {
    u8* york = York();
    const float* at = (const float*)(npc + 0x58);
    if (york) {
        float dist[4] = {-1.f, -1.f, -1.f, -1.f};
        const float x = *(volatile float*)(york + 0x58) - at[0], z = *(volatile float*)(york + 0x60) - at[2];
        for (int n = 0; n < 4; ++n) {
            if (!(g_others & (1u << n))) continue;
            const float dx = g_place[n][0] - at[0], dz = g_place[n][2] - at[2];
            dist[n] = Root(dx * dx + dz * dz);
        }
        const int state = *(volatile signed char*)(npc + 0x618);
        g_book.Offer(key, Root(x * x + z * z), dist, Reels(state) || Grips(state), now);
    }
    int slot = g_ledCount;
    for (int i = 0; i < g_ledCount; ++i)
        if (g_led[i].key == key) slot = i;
    if (slot >= kNear) return;
    if (slot == g_ledCount) ++g_ledCount;
    Led& l = g_led[slot];
    l = {};
    l.key = key;
    l.at = now;
    FoeWire& w = l.w;
    for (int i = 0; i < 3; ++i) w.pos[i] = at[i];
    const float yaw = ((float(THISCALL*)(void*))(uintptr_t)0x484A80)(npc);
    w.yaw = (u16)(int)(yaw * (65536.f / 6.28318531f));
    const void* playing = *(const void* volatile*)(npc + 0x18C);
    static struct { const void* motion; int id; } known[32];  // (the search goes through the whole list of files)
    static int next = 0;
    int id = 0;
    for (const auto& k : known)
        if (playing && k.motion == playing) id = k.id;
    if (playing && id && ((void*(THISCALL*)(void*, u32, u32))(uintptr_t)0x6B2BE0)(Resources(), (u32)id, 1) != playing) id = 0;
    if (playing && !id) {
        id = ((int(THISCALL*)(void*, const void*))(uintptr_t)0x6B2D50)(Resources(), playing);
        if (id > 0 && id < 0x5000) known[next++ % 32] = {playing, id};
    }
    w.motion = (u16)(id > 0 && id < 0x5000 ? id : 0);
    const float frame = *(volatile float*)(npc + 0x194), rate = *(volatile float*)(npc + 0x1F8);
    w.frame = (u16)(frame >= 0.f && frame < 4000.f ? (int)(frame * 16.f) : 0);
    w.rate = (u8)(rate > 0.f && rate < 7.9f ? (int)(rate * 32.f) : 32);
    const int health = *(volatile short*)(npc + 0x66E);
    w.health = (short)(health < 0 ? 0 : health > 29999 ? 29999 : health);
    w.state = (u8)(*(volatile u8*)(npc + 0x618) & 0x3F);
    w.flags = Kind(npc) == 3 && Waits(npc) ? net::kFoeWaits : 0;
    if ((*(volatile u32*)(npc + 0xDC) & 0x80u) && net::FoeTurn((const float*)(npc + 0x78), w.turn)) w.flags |= net::kFoeTurned;
}

// ---- the residents
constexpr float kManNear = 400.f;
Man* FindMan(int id, u8* npc, DWORD now) {
    if (id < 0 || id >= 64) return nullptr;
    Man& m = g_men[id];
    if (m.npc != npc || m.handle != *(volatile u32*)(npc + 0x3C) || now - m.seen > 3000) {
        m = {};
        m.npc = npc;
        m.handle = *(volatile u32*)(npc + 0x3C);
        m.first = now;
    }
    m.seen = now;
    return &m;
}
u16 MotionOf(const u8* npc) {
    const void* playing = *(const void* volatile*)(npc + 0x18C);
    static struct { const void* motion; int id; } known[32];
    static int next = 0;
    if (!playing) return 0;
    for (const auto& k : known)
        if (k.motion == playing && ((void*(THISCALL*)(void*, u32, u32))(uintptr_t)0x6B2BE0)(Resources(), (u32)k.id, 1) == playing) return (u16)k.id;
    const int id = ((int(THISCALL*)(void*, const void*))(uintptr_t)0x6B2D50)(Resources(), playing);
    if (id <= 0 || id >= 0x5000) return 0;
    known[next++ % 32] = {playing, id};
    return (u16)id;
}
// After the game's own step of a resident (his timetable, his way and his actions are always his game's own).
void ManStep(u8* npc, DWORD now) {
    const u8* york = York();
    const int id = *(volatile signed char*)(npc + 0xD54);
    const u8 mode = *(volatile u8*)(npc + 0x622);
    // not ready, led by a script, busy with a thing, in his car, or turned by a quaternion
    if (!york || !g_others || *(volatile u8*)(npc + 0x38) || *(volatile u8*)(npc + 0x61C) != 3 || (*(volatile u32*)(npc + 0x1C) & 6) || (*(volatile u32*)(npc + 0x6A4) & 1) || mode < 3 || mode > 5 ||
        *(volatile u8*)(npc + 0x627) == 1 || (*(volatile u32*)(npc + 0xDC) & 0x80u))
        return;
    const float* here = (const float*)(npc + 0x58);
    const float yx = *(const volatile float*)(york + 0x58) - here[0], yz = *(const volatile float*)(york + 0x60) - here[2];
    const float york2 = yx * yx + yz * yz;
    if (!(york2 < kManNear * kManNear)) return;
    Man* m = FindMan(id, npc, now);
    if (!m) return;
    const u16 key = net::ManKey(id);
    const u8 state = *(volatile u8*)(npc + 0x618) & 0x3F;
    const short what = net::ManWhat(state, *(volatile short*)(npc + 0x634), *(volatile signed char*)(npc + 0xD58), *(volatile u8*)(npc + 0x619));
    const FoeBook::Role role = g_book.Ask(key, g_others, now);
    if (role == FoeBook::kLead) {
        Lead(npc, key, now);
        for (int i = 0; i < g_ledCount; ++i)
            if (g_led[i].key == key) {
                g_led[i].w.health = what > 0 ? what : (short)1;
                g_led[i].w.flags = 0;
                if (!what) g_led[i].w.state = 0x3F;  // (on his way to nowhere: nothing to follow)
            }
        return;
    }
    const FoeBook::Foe* f = g_book.At(key);
    float to[4], yaw;
    if (role != FoeBook::kFollow || !f || now - f->heardAt > 600 || !g_book.Where(key, now, to, &yaw)) return;
    const float dx = to[0] - here[0], dz = to[2] - here[2], dist = Root(dx * dx + dz * dz);
    const float tx = *(const volatile float*)(york + 0x58) - to[0], tz = *(const volatile float*)(york + 0x60) - to[2], there2 = tx * tx + tz * tz;
    // the leader's next node on the way he has here (+984h how many, +986h where he is, +988h the nodes)
    const int count = *(volatile short*)(npc + 0x984), node = f->last.health - 1;
    int leg = -1;
    if (state == net::kManWalks && count > 1 && count <= 448)
        for (int i = 0; i + 1 < count && leg < 0; ++i)
            if (*(volatile short*)(npc + 0x98A + 2 * i) == node) leg = i;
    const net::ManFollow::Do todo = m->follow.Look(state, what, f->last.state, f->last.health, dist, Root(there2 < york2 ? there2 : york2), leg >= 0, now - m->first < 1500, now);
    if (todo == net::ManFollow::kOwn) return;
    if (todo == net::ManFollow::kJump) {
        if (leg < 0) return;
        *(volatile short*)(npc + 0x986) = (short)leg;
        ((void(THISCALL*)(void*))(uintptr_t)0x479B20)(npc);  // (the nodes behind, ahead and after next, from the list)
        to[3] = 1.f;
        ((void(THISCALL*)(void*, const float*))(uintptr_t)0x480210)(npc, to);
        ((void(THISCALL*)(void*, float))(uintptr_t)0x47A160)(npc, yaw);
        SetState(npc, net::kManWalks, 0);
        static int said = 0;
        if (said < 40 && ++said) Log("residents: number %d is put %d units on, where player %u's game has him", id, (int)dist, f->leader);
        return;
    }
    const float seconds = *(volatile float*)(uintptr_t)0x14AFFE0 / 60.f;
    if (dist > 0.05f && seconds > 0.f && seconds < 0.2f) {
        const float part = net::ManFollow::Step(dist, seconds) / dist;
        const float at[4] = {here[0] + dx * part, here[1], here[2] + dz * part, 1.f};
        ((void(THISCALL*)(void*, const float*))(uintptr_t)0x480210)(npc, at);
    }
    if (todo != net::ManFollow::kCopy) return;
    const u16 is = MotionOf(npc), want = f->last.motion;
    if (want && is == want) {
        const void* playing = *(const void* volatile*)(npc + 0x18C);
        const int length = *(const u16*)((const u8*)playing + 0xA);
        const float ahead = net::FrameAhead((float)f->last.frame / 16.f, *(volatile float*)(npc + 0x194), length, (*(const u16*)((const u8*)playing + 0xC) & 0x8000) != 0);
        const float rate = (float)f->last.rate / 32.f;
        *(volatile float*)(npc + 0x1F8) = ahead > 4.f ? rate * 1.1f : ahead < -4.f ? rate * 0.9f : rate;
        return;
    }
    if (!want || !((void*(THISCALL*)(void*, u32, u32))(uintptr_t)0x6B2BE0)(Resources(), want, 1)) return;
    if (m->follow.Play(want, is, now))
        ((void(THISCALL*)(void*, int, float, float, int, int))(uintptr_t)(*(u32**)npc)[0x50 / 4])(npc, want, (float)f->last.frame / 16.f, 10.f, 1, 0);
}

bool Active() { return g_cfg.netFoes && NetStoryLive() && Game() && *(volatile int*)(uintptr_t)kGameplayModeVa == 3; }

u8* THISCALL MakeHook(void* main, u8* rec, int parent) {
    u8* npc = ((u8*(THISCALL*)(void*, void*, int))(uintptr_t)0x4AB200)(main, rec, parent);
    if (!npc || !Active() || rec[0x30] != 3) return npc;
    const u16 key = net::MadeKey(NetMyNumber(), ++g_madeSerial);
    MadeFoe* m = MadeSlot(key);
    if (!m) return npc;
    const u32 flags = *(u32*)(rec + 0x28);
    *m = {npc, *(volatile u32*)(npc + 0x3C), key, rec[0x31], rec[0x34], rec[0x32], rec[0x33], (u8)((flags & 0x80 ? 1 : 0) | (flags & 0x100 ? 2 : 0)), *(u16*)(rec + 0x3C), GetTickCount(), StampNow(), true};
    if (g_others) TellMade(*m);
    return npc;
}

void THISCALL StepHook(u8* npc) {
    typedef void(THISCALL * Fn)(void*);
    const Fn original = (Fn)g_stepWas;
    if (!Active()) return original(npc);
    const int kind = Kind(npc);
    if (kind == 1) {
        const u32 handle = *(volatile u32*)(npc + 0x3C);
        original(npc);
        if (Object(handle) != npc) return;  // (his timetable took him away in this step)
        EnterPlace();
        return ManStep(npc, GetTickCount());
    }
    if (kind != 3 && kind != 4) return original(npc);
    u16 key = KeyOf(npc);
    if (key == 0xFFFF && kind == 3) key = KeyOfMade(npc);
    if (key == 0xFFFF) return original(npc);
    const DWORD now = GetTickCount();
    EnterPlace();
    Known* k = Find(npc, key, now);
    if (!k) return original(npc);
    const bool fresh = k->health < 0;
    k->seen = now;
    // He leaves what he carried while he falls, in this same step (4A0C10, 49C640). Items are common, so it lies in one game alone.
    struct Hold {
        bool on;
        ~Hold() { if (on) NetHoldDrops(false); }
        // (the second: another player's blow was told as the last one, and this York's own took the rest in the same moment. When the
        // word comes only after he has begun to fall here, he leaves his things twice: neither game can know then.)
    } hold = {(k->dead && k->theirs) || (g_book.Dead(key) && *(volatile short*)(npc + 0x66E) <= 0 && !k->dead && !fresh)};
    if (hold.on) NetHoldDrops(true);
    volatile short* health = (volatile short*)(npc + 0x66E);

    const int state = *(volatile signed char*)(npc + 0x618);
    // What a hit since the last step began, before its first step runs (it is another number after that).
    const u16 began = !fresh && *health < k->health ? net::FoeFall(state, *(volatile u8*)(npc + 0x619)) : (u16)0;
    // (one that holds York falls when the grip is over: only the grip's own end lets York and the game's lock go, 498587)
    if (g_book.Dead(key) && *health > 0 && !k->dead && !Grips(state)) {
        k->dead = k->theirs = true;
        if (now - k->first < 4000) {  // he fell before this York came: he is not here at all (the game's own way, 49FAC0)
            if (Say()) Log("enemies: number %u is dead in the shared story, he does not come", key);
            ((void(THISCALL*)(void*, void*, u32))(uintptr_t)0x4B1060)(nullptr, npc, 1);
            ((void(THISCALL*)(void*))(uintptr_t)0x4792F0)(npc);
            return;
        }
        k->health = 0;
        Kill(npc);
        return RunStep(npc, key);
    }

    const bool held = (*(volatile u32*)(npc + 0x1C) & 6) != 0;  // a script has him
    const FoeBook::Role role = g_book.Ask(key, g_others, now);
    bool waits = kind == 3 && *health > 0 && Waits(npc);
    if (waits && !held && g_book.IsUp(key)) {
        float at[4], yaw;
        if (role == FoeBook::kFollow && g_book.Where(key, now, at, &yaw)) {
            at[3] = 1.f;
            ((void(THISCALL*)(void*, const float*))(uintptr_t)0x480210)(npc, at);
        }
        ComeOut(npc);
        waits = Waits(npc);
        if (!waits && Say()) Log("enemies: number %u has come out in another game, here too", key);
    }
    const FoeBook::Foe* told = g_book.At(key);
    const bool theirWaits = !waits && told && told->heard && (told->last.flags & net::kFoeWaits);  // (he does not know yet that this one is out)
    // +698h bit 10000h: he cannot be hit now (rising out of the ground, 4A0A68). Only his own states take it away again.
    const bool busy = (*(volatile u32*)(npc + 0x698) & 0x10000u) != 0;
    if (held || role != FoeBook::kFollow || *health <= 0 || Reels(state) || Grips(state) || busy || waits || theirWaits) {
        RunStep(npc, key);
    } else {
        volatile u32* bits = (volatile u32*)(npc + 0x69C);
        const u32 thinks = *bits & 0x40u;  // (he would think in spite of the pause, 483081)
        *bits &= ~0x40u;
        *(volatile u32*)(npc + 0x1C) |= 4u;
        original(npc);
        *(volatile u32*)(npc + 0x1C) &= ~4u;
        *bits |= thinks;
        Follow(npc, key, now);
        const int common = g_book.Health(key, *health, now);
        if (common != *health && common > 0) {
            *health = (short)common;
            k->health = common;
        }
    }
    // (what a barrel lit in another game takes from him is told from there)
    if (!fresh && *health > 0 && *health < k->health && NetBlastNear((const float*)(npc + 0x58))) *health = (short)k->health;
    if (!fresh && k->health > 0 && *health < k->health && g_book.HoldsAnother(key, now)) *health = (short)k->health;  // (HitHook refuses the rest)
    // what he lost since the last look, by whatever hand of this game
    const int has = *health < 0 ? 0 : *health;
    const int after = *(volatile signed char*)(npc + 0x618);
    const bool waitsNow = kind == 3 && Waits(npc);
    const bool out = !fresh && k->waits && !waitsNow && !g_book.IsUp(key);
    if (has > 0 && (out || (theirWaits && now - k->upTold > 2000))) {
        k->upTold = now;
        Tell(kStFoeUp, key, 0, 0);
        if (out && Say()) Log("enemies: number %u comes out here, the others are told", key);
    }
    if (kind == 3 && !waitsNow) g_book.Up(key, now);
    k->waits = waitsNow;
    if (!fresh && has < k->health) {
        g_book.Loss(key, now);
        const float turn = *(volatile float*)(npc + 0x744) * (65536.f / 6.28318531f);  // the way the blow went
        Tell(kStFoeHit, key, (Reels(after) && !Reels(k->state) ? 1u : 0u) | (has <= 0 ? 2u : 0u), (u32)(k->health - has) | (u32)began << 16,
             turn > -1.0e6f && turn < 1.0e6f ? (u16)(int)turn : (u16)0);
    }
    if (has <= 0 && !k->dead && !fresh && g_book.Dead(key)) k->dead = k->theirs = true;  // (another player was first: what he leaves lies there)
    if (has <= 0 && !k->dead && !fresh) {
        k->dead = true;
        g_book.Died(key, now);
        Tell(kStFoeDead, key, 0, 0);
        if (Say()) Log("enemies: number %u is down", key);
    }
    k->health = has;
    k->state = after;
    if (role == FoeBook::kLead && has > 0 && !held) Lead(npc, key, now);
}

// May he be hit? (48DCF0, asked at the head of every hit before anything of it is done.)
int THISCALL HitHook(u8* npc, const u8* hit) {
    if (Active() && g_others) {
        const DWORD now = GetTickCount();
        for (const Known& k : g_known)
            if (k.used && k.npc == npc && k.handle == *(volatile u32*)(npc + 0x3C) && now - k.seen < 500 && g_book.HoldsAnother(k.key, now)) {
                static u16 told = 0xFFFF;
                if (told != k.key && Say()) Log("enemies: number %u holds another player's York, he cannot be hit now", k.key);
                told = k.key;
                return 0;
            }
    }
    return ((int(THISCALL*)(void*, const void*))g_hitWas)(npc, hit);
}

void Bosses() {
    u8* game = Game();
    u8* boss = *(u8* volatile*)(game + 0xCEB20);
    if (!boss || IsBadReadPtr(boss + 0x624, 4)) {
        g_boss = nullptr;
        return;
    }
    u8* block = *(u8* volatile*)(boss + 0x624);
    volatile float* common = (volatile float*)(game + 0xCEB60);
    if (!block || IsBadReadPtr(block, 0x38)) return;
    const float has = *(volatile float*)(block + 0x34);
    if (boss != g_boss || *(volatile u32*)(boss + 0x3C) != g_bossHandle) {
        const float d = has - *common;
        if (!(has > 0.f && has < 1.0e6f) || !(d > -1.f && d < 1.f)) return;  // (another kind of block: left alone)
        g_boss = boss;
        g_bossHandle = *(volatile u32*)(boss + 0x3C);
        g_bossHealth = has;
        g_share.Begin(GetTickCount());
        if (Say()) Log("enemies: a big one, health %d of %d", (int)has, (int)*(volatile float*)(game + 0xCEB64));
        return;
    }
    if (has < g_bossHealth - 0.01f) {
        const float loss = g_bossHealth - has;
        u32 bits;
        __builtin_memcpy(&bits, &loss, 4);
        Tell(kStBossHit, 0, 0, bits);
        g_share.Struck(GetTickCount());
    }
    g_bossHealth = has;
    const DWORD now = GetTickCount();
    const float whole = *(volatile float*)(game + 0xCEB64);
    if (g_others && has > 1.f && whole > 1.f && g_share.Due(now)) Tell(kStBossHas, net::BossShare::Of(has, whole), *(volatile u32*)(game + 0xCEB5C) & 0xFFu, g_share.Age(now));
}

// His place, his turn and his state (+698h, its step +6A0h). The same fields in all six classes; how a state begins is each one's own.
bool g_bossReady = false;
net::BossTier g_bossTier;
// The one on the tiers: which he stands on, +1; 0 while he leaps, or when the numbers are none of his (+9ECh, +98Ch, +A4Ch).
u32 TierOf(const u8* boss) {
    const u32 tier = *(const volatile u32*)(boss + 0x9EC);
    return !*(const volatile u32*)(boss + 0x98C) && !*(const volatile u32*)(boss + 0xA4C) && tier < 4 ? tier + 1 : 0;
}
void BossStep(DWORD now) {
    static u32 handle = 0xFFFFFFFFu;
    static u16 before = 0xFFFF;
    static int role = -1;
    u8* boss = g_boss;
    u8* york = York();
    if (!g_bossReady || !boss || !york || !g_others) return;
    int kind = -1;
    for (int i = 0; i < net::kBossKindCount; ++i)
        if (*(volatile u32*)boss == net::kBossKinds[i].vtable) kind = i;
    if (kind < 0) return;
    const net::BossKind& k = net::kBossKinds[kind];
    // The part of the fight is in the key: two games in different parts leave each other alone until the health brings them together.
    const u16 key = net::BossKey(kind, *(volatile u32*)(Game() + 0xCEB5C));
    if (handle != g_bossHandle || before != key) {
        handle = g_bossHandle;
        before = key;
        role = -1;
        g_bossFollow.Clear();
        g_bossTier.apart = 0;
    }
    const FoeBook::Role is = g_book.Ask(key, g_others, now);
    if (is != role && Say()) Log("enemies: the big one (kind %d) is %s", kind, is == FoeBook::kLead ? "led by this game" : is == FoeBook::kFollow ? "led by another game" : "not led yet");
    role = is;
    volatile float* at = (volatile float*)(boss + 0x58);
    const u32 state = *(volatile u32*)(boss + 0x698), step = *(volatile u32*)(boss + 0x6A0);
    // Is this York in his hands? (The states the game itself does not let him be hit in, 52E780.)
    const u32 doing = *(volatile u32*)(york + 0x654);
    const bool held = doing == 0x7E || (doing >= 0x80 && doing <= 0x84) || (*(volatile u32*)(york + 0x638) & 0x20000000u);
    const bool own = held || !net::BossBegins(k, state);
    if (is == FoeBook::kLead) {
        float dist[4] = {-1.f, -1.f, -1.f, -1.f};
        const float x = *(volatile float*)(york + 0x58) - at[0], z = *(volatile float*)(york + 0x60) - at[2];
        for (int n = 0; n < 4; ++n) {
            if (!(g_others & (1u << n))) continue;
            const float dx = g_place[n][0] - at[0], dz = g_place[n][2] - at[2];
            dist[n] = Root(dx * dx + dz * dz);
        }
        g_book.Offer(key, Root(x * x + z * z), dist, own, now);
        int slot = g_ledCount;
        for (int i = 0; i < g_ledCount; ++i)
            if (g_led[i].key == key) slot = i;
        if (slot >= kNear) return;
        if (slot == g_ledCount) ++g_ledCount;
        Led& l = g_led[slot];
        l = {};
        l.key = key;
        l.at = now;
        for (int i = 0; i < 3; ++i) l.w.pos[i] = at[i];
        const float yaw = *(volatile float*)(boss + 0x6C);
        l.w.yaw = yaw > -100.f && yaw < 100.f ? (u16)(int)(yaw * (65536.f / 6.28318531f)) : (u16)0;
        l.w.health = 1;  // (his health goes its own way: kStBossHit, kStBossHas)
        l.w.state = (u8)(state & 0x3F);
        l.w.step = (u8)(step < 255 ? step : 255);
        l.w.rate = 32;
        if (kind == net::kBossTiers) l.w.frame = (u16)TierOf(boss);
        return;
    }
    const FoeBook::Foe* f = g_book.At(key);
    float to[3], yaw;
    if (is != FoeBook::kFollow || own || g_bossHealth <= 1.f || !f || now - f->heardAt > 600 || !g_book.Where(key, now, to, &yaw)) return;
    net::BossTier::Do stand = net::BossTier::kPlace;
    if (kind == net::kBossTiers) {
        const u32 mine = TierOf(boss);
        stand = g_bossTier.Look(mine, f->last.frame, now);
        if (stand == net::BossTier::kMove) {
            *(volatile u32*)(boss + 0x9E8) = mine - 1;  // (as 6A02F0 does it)
            *(volatile u32*)(boss + 0x9EC) = f->last.frame - 1u;
            *(volatile float*)(boss + 0x9F4) = 0.f;
            if (Say()) Log("enemies: the big one is put from tier %u on tier %u, where player %u's game has him", mine - 1, f->last.frame - 1u, f->leader);
        }
    }
    if (stand != net::BossTier::kLeave) {
        for (int i = 0; i < 3; ++i) at[i] = to[i];
        *(volatile float*)(boss + 0x6C) = yaw;
        *(volatile float*)(boss + 0x7C) = yaw;
    }
    u32 want = 0;
    const net::BossFollow::Do todo = g_bossFollow.Look(k, state, step, f->last.state, f->last.step, f->heardAt, now, &want);
    if (todo == net::BossFollow::kForward) {
        *(volatile u32*)(boss + 0x6A0) = step + 1;
        *(volatile float*)(boss + 0x6A4) = 0.f;
    } else if (todo == net::BossFollow::kBegin) {
        if (k.motion) ((int(THISCALL*)(void*, u32, int))(uintptr_t)k.begin)(boss, want, -1);
        else ((int(THISCALL*)(void*, u32))(uintptr_t)k.begin)(boss, want);
        if (Say()) Log("enemies: the big one goes from %u to %u as in player %u's game", state, want, f->leader);
    }
}

// For the log alone: an enemy another game tells of who should be beside this York and is not here at all.
void AbsentStep(DWORD now) {
    static DWORD last = 0;
    static u16 said[16];
    static int at = 0;
    const u8* york = York();
    if (!york || now - last < 2000) return;
    last = now;
    for (int i = 0; i < net::kFoesMax; ++i) {
        const FoeBook::Foe& f = g_book.Nth(i);
        if (!f.used || !f.heard || f.dead || net::Made(f.key) || net::IsBossKey(f.key) || net::IsManKey(f.key) || f.leader == g_book.Me() || now - f.heardAt > 500 || now - f.since < 3000) continue;
        const float x = f.at[0] - *(const volatile float*)(york + 0x58), z = f.at[2] - *(const volatile float*)(york + 0x60);
        bool known = x * x + z * z > 100.f * 100.f;
        for (const Known& k : g_known) known = known || (k.used && k.key == f.key && now - k.seen < 1000);
        for (u16 s : said) known = known || s == f.key;
        if (known) continue;
        said[at++ % 16] = f.key;
        if (Say()) Log("enemies: number %u of player %u's game stands near, and this game has none such", f.key, f.leader);
    }
}

}  // namespace

// From the story's channel (net_story.cpp), on the game's thread between two updates. False: not a record of this module.
bool NetFoeTake(const StoryMsg& m) {
    if ((m.kind < kStFoeHit || m.kind > kStFoeMade) && m.kind != kStFoeUp && m.kind != kStBossHas) return false;
    if (!Active() || (m.b & 0xFFFF) != ((u32)Area() | (u32)Variant() << 8) || m.d >> 16 != NetStoryRun()) return true;
    const DWORD now = GetTickCount();
    EnterPlace();
    if (m.kind == kStFoeMade) {
        const u8 subtype = (u8)(m.b >> 16), model = (u8)m.c, weapon = (u8)(m.c >> 8), bits = (u8)(m.c >> 16);
        // only what the game's own maker (4B3570) can put together
        if (!net::Made(m.a) || (m.a >> 12 & 3) == (u32)g_book.Me() || subtype > 5 || model < 1 || model > 6 || weapon < 2 || weapon > 8 || bits > 2 || NodeOf((u16)m.d) < 0) return true;
        if (MadeFoe* f = MadeSlot(m.a)) *f = {nullptr, 0xFFFFFFFFu, m.a, subtype, (u8)(m.b >> 24), model, weapon, bits, (u16)m.d, now, 0, true};
        return true;
    }
    if (m.kind == kStFoeDead) {
        g_book.Died(m.a, now);
        return true;
    }
    if (m.kind == kStFoeUp) {
        g_book.Up(m.a, now);
        return true;
    }
    if (m.kind == kStBossHit) {
        float loss;
        __builtin_memcpy(&loss, &m.c, 4);
        u8* boss = *(u8* volatile*)(Game() + 0xCEB20);
        if (!g_boss || boss != g_boss || *(volatile u32*)(boss + 0x3C) != g_bossHandle || !(loss > 0.f && loss < 100000.f)) return true;
        volatile float* has = (volatile float*)(*(u8* volatile*)(boss + 0x624) + 0x34);
        float left = *has - loss;
        if (left < 1.f) left = *has < 1.f ? *has : 1.f;  // the last blow is the game's own
        *has = left;
        *(volatile float*)(Game() + 0xCEB60) = left;
        g_bossHealth = left;
        g_share.Struck(now);
        return true;
    }
    if (m.kind == kStBossHas) {
        u8* game = Game();
        u8* boss = *(u8* volatile*)(game + 0xCEB20);
        if (!g_boss || boss != g_boss || *(volatile u32*)(boss + 0x3C) != g_bossHandle || (m.b >> 16) != (*(volatile u32*)(game + 0xCEB5C) & 0xFFu)) return true;
        volatile float* has = (volatile float*)(*(u8* volatile*)(boss + 0x624) + 0x34);
        const float whole = *(volatile float*)(game + 0xCEB64);
        if (!(whole > 1.f && whole < 1.0e6f) || !(*has > 1.f)) return true;  // (he is at his end here: the game's own last blow)
        if (!g_share.Take(m.who, m.c, m.a, g_book.Me(), net::BossShare::Of(*has, whole), now)) return true;
        float left = whole * (float)m.a / 65535.f;
        if (left < 1.f) left = 1.f;
        if (Say()) Log("enemies: the big one has %d here and %d in player %u's game, taken over", (int)*has, (int)left, m.who);
        *has = left;
        *(volatile float*)(game + 0xCEB60) = left;
        g_bossHealth = left;
        return true;
    }
    const int loss = (int)(m.c & 0x7FFF);
    if (!loss) return true;
    const bool fell = (m.b >> 16 & 2) != 0;
    const u16 how = net::FoeFall((int)(m.c >> 16 & 0xFF), (int)(m.c >> 24));
    g_book.Loss(m.a, now);
    for (Known& k : g_known) {
        if (!k.used || k.key != m.a || now - k.seen > 500 || k.health <= 0 || Object(k.handle) != k.npc) continue;
        volatile short* health = (volatile short*)(k.npc + 0x66E);
        const int left = fell ? 0 : *health - loss;
        const int state = *(volatile signed char*)(k.npc + 0x618);
        if (Grips(state) && !fell) continue;  // (shot before that game knew that he holds this York: it does not count)
        const bool plays = how && *(volatile u8*)(k.npc + 0x621) != 5 && !Grips(state);
        if (plays) *(volatile float*)(k.npc + 0x744) = (float)(short)(u16)m.d * (6.28318531f / 65536.f);
        if (left <= 0 && Grips(state)) {
            *health = 1;
            k.health = 1;
            g_book.Died(m.a, now);  // (StepHook sees to him when the grip is over)
        } else if (left <= 0) {
            k.health = 0;
            k.dead = k.theirs = true;
            g_book.Died(m.a, now);
            Kill(k.npc, plays ? how : (u16)0);
            if (Say()) Log("enemies: number %u falls by another player's hand", m.a);
        } else {
            *health = (short)left;
            k.health = left;
            if (plays && (how & 0xFF) != 0x13) SetState(k.npc, how & 0xFF, how >> 8);
            else if ((m.b >> 16 & 1) && !Reels(state) && !Grips(state)) SetState(k.npc, 0xF, 0);
        }
    }
    return true;
}

// Once an update of the event module while the story runs here.
void NetFoeStep() {
    if (!g_ready || !Active()) return;
    const DWORD now = GetTickCount();
    if (NetMyNumber() >= 0) g_book.SetMe(NetMyNumber());
    EnterPlace();
    const u8 before = g_others;
    g_others = 0;
    for (int n = 0; n < net::kMaxPlayers; ++n) {
        NetPeerState s;
        if (n == NetMyNumber() || !NetCoopPlayer(n, &s) || s.zone[0] != Area() || s.zone[1] != Variant()) continue;
        g_others |= (u8)(1u << n);
        for (int i = 0; i < 3; ++i) g_place[n][i] = s.inCar ? s.carPos[i] : s.pos[i];
    }
    net::WireFoes p;
    while (NetFoesNext(&p))
        if (p.run == NetStoryRun()) g_book.Take(p, now);
    MadeStep(before, now);
    AbsentStep(now);
    Bosses();
    BossStep(now);
    for (int i = 0; i < g_ledCount;) {  // the ones that are gone, or led by somebody else now
        if (now - g_led[i].at > 200) g_led[i] = g_led[--g_ledCount];
        else ++i;
    }
    if (!g_others || !g_book.Due(now)) return;
    g_book.Sent(now);
    p = {};
    p.area = Area();
    p.variant = Variant();
    p.run = NetStoryRun();
    p.seq = ++g_seq;
    const int first = g_book.First(g_ledCount);
    for (int i = 0; i < g_ledCount && p.count < net::kFoesPerPacket - 2; ++i) {
        const Led& l = g_led[(i + first) % g_ledCount];
        FoeWire w = l.w;
        g_book.Fill(l.key, &w);
        if (net::FoeOk(w)) p.foe[p.count++] = w;
    }
    p.count = (u8)(p.count + g_book.FillDead(p.foe + p.count, net::kFoesPerPacket - p.count));
    if (p.count) NetFoesSend(p);
}
void NetFoeAnew() { g_boss = nullptr; }
void NetFoeForget() {
    g_book.Clear();
    for (Known& k : g_known) k = {};
    for (MadeFoe& f : g_made) f = {};
    for (Man& m : g_men) m = {};
    g_ledCount = 0;
    g_boss = nullptr;
    g_others = 0;
}

void InstallNetFoe() {
    if (!g_cfg.netStory) return;
    NetFoeForget();
    static const struct { u32 va; u8 bytes[8]; } calls[] = {
        {0x480210, {0x80, 0xB9, 0x27, 0x06, 0x00, 0x00, 0x01, 0x75}}, {0x47A160, {0xD9, 0x44, 0x24, 0x04, 0x56, 0x51, 0xD9, 0x1C}}, {0x4A0740, {0x56, 0x8B, 0xF1, 0x66, 0x83, 0xBE, 0x6E, 0x06}},
        {0x478880, {0x8B, 0x54, 0x24, 0x0C, 0xD9, 0x44, 0x24, 0x08}}, {0x4AB200, {0x51, 0x8B, 0x4C, 0x24, 0x08, 0x0F, 0xBE, 0x41}}, {0x47C320, {0x56, 0x8B, 0xF1, 0x80, 0x7E, 0x38, 0x00, 0x75}},
        {0x479B20, {0x0F, 0xBF, 0x81, 0x86, 0x09, 0x00, 0x00, 0x0F}}};
    bool ok = BytesMatch(kSiteFoeStep.va, kSiteFoeStep.bytes, kSiteFoeStep.len) && BytesMatch(kSiteFoeMade.va, kSiteFoeMade.bytes, kSiteFoeMade.len) &&
              BytesMatch(kSiteFoeHit.va, kSiteFoeHit.bytes, kSiteFoeHit.len);
    for (const auto& c : calls) ok = ok && BytesMatch(c.va, c.bytes, 8);
    static const u8 george[8] = {0x83, 0xEC, 0x08, 0x56, 0x8B, 0xF1, 0x57, 0x8D}, kaysen[8] = {0x56, 0x8B, 0xF1, 0x8B, 0x86, 0x98, 0x06, 0x00}, second[8] = {0x51, 0x56, 0x8B, 0xF1, 0x8B, 0x86, 0x98, 0x06};
    g_bossReady = BytesMatch(0x67B750, george, 8) && BytesMatch(0x681210, george, 8) && BytesMatch(0x687200, george, 8) && BytesMatch(0x68D1B0, kaysen, 8) && BytesMatch(0x6980B0, kaysen, 8) &&
                  BytesMatch(0x6934D0, second, 8) && BytesMatch(0x6A0170, kaysen, 8);
    const auto keep = [](const SiteDef& s) -> u8* {  // the bytes a jump takes the place of, and the way back behind them
        u8* stub = AllocStub(16);
        if (!stub) return nullptr;
        for (int i = 0; i < s.len; ++i) stub[i] = s.bytes[i];
        stub[s.len] = 0xE9;
        PutRel32(stub + s.len + 1, (u32)(uintptr_t)stub + s.len + 5, s.va + s.len);
        return stub;
    };
    u8* stub = ok ? keep(kSiteFoeStep) : nullptr;
    u8* hit = stub ? keep(kSiteFoeHit) : nullptr;
    if (stub && hit) {
        const SiteDef& s = kSiteFoeStep;
        g_stepWas = stub;
        g_hitWas = hit;
        g_ready = PatchJump(s.va, s.bytes, s.len, (const void*)StepHook) && PatchCall(kSiteFoeMade.va, kSiteFoeMade.bytes, kSiteFoeMade.len, (const void*)MakeHook) &&
                  PatchJump(kSiteFoeHit.va, kSiteFoeHit.bytes, kSiteFoeHit.len, (const void*)HitHook);
    }
    Log("enemies: the shared story's enemies are %s%s", g_ready ? "ready" : "not ready, the game's code differs", g_ready && !g_cfg.netFoes ? " (switched off)" : "");
}

}  // namespace ufx
