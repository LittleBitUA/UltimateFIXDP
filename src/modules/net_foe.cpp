// Multiplayer: the enemies of the shared story. The rules (who leads which one, what is told) are portable and tested: netfoe.h.
//
//   which one    an enemy that stands in the files of his place has a number there (node +2Ah, the game's own key for its save).
//                The ones the game makes by itself, at night in the open, have none and stay each game's own.
//   the leader   his game runs the enemy as ever: he sees, chases, grips and hurts that game's York only.
//   the others   call the game's step with the enemy paused (+1Ch bit 4, the way its scripts hold one still: the ground, the shadow
//                and the fade go on, the thinking does not), then put him where the leader's stands, in his motion.
//   a hit        works at once in the game of who shot; the health it took is told as a number and taken off everywhere. A reeling
//                or dying enemy plays that out by the game's own states, in every game.
//   a boss       is fought by every game for itself; only the health is common, and it ends in the game of whoever ends it: the
//                event that follows is shared by the story.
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

enum : u8 { kStFoeHit = 48, kStFoeDead = 49, kStBossHit = 50 };
constexpr u32 kAreaOff = 0x834FE0;
constexpr int kNear = 64;

struct Known {
    u8* npc;
    u16 key;
    bool used, dead;
    int health;
    int state;
    DWORD first, seen;
} g_known[kNear];
FoeBook g_book;
struct Led { u16 key; FoeWire w; DWORD at; } g_led[kNear];
int g_ledCount = 0;
u32 g_seq = 0;
void* g_stepWas = nullptr;
bool g_ready = false;
int g_said = 0;
u8* g_boss = nullptr;
float g_bossHealth = 0;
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
void Kill(u8* npc) {
    *(volatile short*)(npc + 0x66E) = 0;
    if (*(volatile u8*)(npc + 0x621) == 5) SetState(npc, 0xF, 0x32);  // (the one on the walls falls first)
    else SetState(npc, 0x13, 0);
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
        if (k.used && k.npc == npc && k.key == key) return &k;
        if (!k.used || now - k.seen > 3000) spare = &k;
    }
    if (!spare) return nullptr;
    *spare = {};
    spare->used = true;
    spare->npc = npc;
    spare->key = key;
    spare->health = -1;
    spare->first = now;
    return spare;
}

void Tell(u8 kind, u16 key, u32 flags, u32 c) {
    StoryMsg m = {};
    m.kind = kind;
    m.who = (u8)(NetMyNumber() < 0 ? 0 : NetMyNumber());
    m.a = key;
    m.b = (u32)Area() | (u32)Variant() << 8 | flags << 16;
    m.c = c;
    if (NetMode() == kNetHost)
        for (int n = 1; n < net::kMaxPlayers; ++n) NetStoryTell(n, m);
    else NetStoryTell(0, m);
}

bool Reels(int state) { return state >= 0xF && state <= 0x13; }
bool Grips(int state) { return state == 0xC || state == 0xD; }

void Follow(u8* npc, u16 key, DWORD now) {
    const FoeBook::Foe* f = g_book.At(key);
    float at[4], yaw;
    if (!f || !g_book.Where(key, now, at, &yaw)) return;
    at[3] = 1.f;
    ((void(THISCALL*)(void*, const float*))(uintptr_t)0x480210)(npc, at);
    ((void(THISCALL*)(void*, float))(uintptr_t)0x47A160)(npc, yaw);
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
}

bool Active() { return g_cfg.netFoes && NetStoryLive() && Game() && *(volatile int*)(uintptr_t)kGameplayModeVa == 3; }

void THISCALL StepHook(u8* npc) {
    typedef void(THISCALL * Fn)(void*);
    const Fn original = (Fn)g_stepWas;
    if (!Active()) return original(npc);
    const int kind = Kind(npc);
    if (kind != 3 && kind != 4) return original(npc);
    const u16 key = KeyOf(npc);
    if (key == 0xFFFF) return original(npc);
    const DWORD now = GetTickCount();
    g_book.Enter(Area(), Variant());
    Known* k = Find(npc, key, now);
    if (!k) return original(npc);
    const bool fresh = k->health < 0;
    k->seen = now;
    volatile short* health = (volatile short*)(npc + 0x66E);

    if (g_book.Dead(key) && *health > 0 && !k->dead) {
        k->dead = true;
        if (now - k->first < 4000) {  // he fell before this York came: he is not here at all (the game's own way, 49FAC0)
            if (Say()) Log("enemies: number %u is dead in the shared story, he does not come", key);
            ((void(THISCALL*)(void*, void*, u32))(uintptr_t)0x4B1060)(nullptr, npc, 1);
            ((void(THISCALL*)(void*))(uintptr_t)0x4792F0)(npc);
            return;
        }
        k->health = 0;
        Kill(npc);
        return original(npc);
    }

    const bool held = (*(volatile u32*)(npc + 0x1C) & 6) != 0;  // a script has him
    const int state = *(volatile signed char*)(npc + 0x618);
    const FoeBook::Role role = g_book.Ask(key, g_others, now);
    if (held || role != FoeBook::kFollow || *health <= 0 || Reels(state) || Grips(state)) {
        original(npc);
    } else {
        *(volatile u32*)(npc + 0x1C) |= 4u;
        original(npc);
        *(volatile u32*)(npc + 0x1C) &= ~4u;
        Follow(npc, key, now);
        const int common = g_book.Health(key, *health, now);
        if (common != *health && common > 0) {
            *health = (short)common;
            k->health = common;
        }
    }
    // what he lost since the last look, by whatever hand of this game
    const int has = *health < 0 ? 0 : *health;
    const int after = *(volatile signed char*)(npc + 0x618);
    if (!fresh && has < k->health) {
        g_book.Loss(key, now);
        Tell(kStFoeHit, key, Reels(after) && !Reels(k->state) ? 1u : 0u, (u32)(k->health - has));
    }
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
    if (boss != g_boss) {
        const float d = has - *common;
        if (!(has > 0.f && has < 1.0e6f) || !(d > -1.f && d < 1.f)) return;  // (another kind of block: left alone)
        g_boss = boss;
        g_bossHealth = has;
        if (Say()) Log("enemies: a big one, health %d of %d", (int)has, (int)*(volatile float*)(game + 0xCEB64));
        return;
    }
    if (has < g_bossHealth - 0.01f) {
        const float loss = g_bossHealth - has;
        u32 bits;
        __builtin_memcpy(&bits, &loss, 4);
        Tell(kStBossHit, 0, 0, bits);
    }
    g_bossHealth = has;
}

}  // namespace

// From the story's channel (net_story.cpp), on the game's thread between two updates. False: not a record of this module.
bool NetFoeTake(const StoryMsg& m) {
    if (m.kind < kStFoeHit || m.kind > kStBossHit) return false;
    if (!Active() || (m.b & 0xFFFF) != ((u32)Area() | (u32)Variant() << 8)) return true;
    const DWORD now = GetTickCount();
    g_book.Enter(Area(), Variant());
    if (m.kind == kStFoeDead) {
        g_book.Died(m.a, now);
        return true;
    }
    if (m.kind == kStBossHit) {
        float loss;
        __builtin_memcpy(&loss, &m.c, 4);
        u8* boss = *(u8* volatile*)(Game() + 0xCEB20);
        if (!g_boss || boss != g_boss || !(loss > 0.f && loss < 100000.f)) return true;
        volatile float* has = (volatile float*)(*(u8* volatile*)(boss + 0x624) + 0x34);
        float left = *has - loss;
        if (left < 1.f) left = *has < 1.f ? *has : 1.f;  // the last blow is the game's own
        *has = left;
        *(volatile float*)(Game() + 0xCEB60) = left;
        g_bossHealth = left;
        return true;
    }
    const int loss = (int)(m.c & 0x7FFF);
    if (!loss) return true;
    g_book.Loss(m.a, now);
    for (Known& k : g_known) {
        if (!k.used || k.key != m.a || now - k.seen > 500 || k.health <= 0) continue;
        volatile short* health = (volatile short*)(k.npc + 0x66E);
        const int left = *health - loss;
        const int state = *(volatile signed char*)(k.npc + 0x618);
        if (left <= 0) {
            k.health = 0;
            k.dead = true;
            g_book.Died(m.a, now);
            Kill(k.npc);
            if (Say()) Log("enemies: number %u falls by another player's hand", m.a);
        } else {
            *health = (short)left;
            k.health = left;
            if ((m.b >> 16 & 1) && !Reels(state) && !Grips(state)) SetState(k.npc, 0xF, 0);
        }
    }
    return true;
}

// Once an update of the event module while the story runs here.
void NetFoeStep() {
    if (!g_ready || !Active()) return;
    const DWORD now = GetTickCount();
    if (NetMyNumber() >= 0) g_book.SetMe(NetMyNumber());
    if (g_book.Enter(Area(), Variant())) {
        for (Known& k : g_known) k = {};
        g_ledCount = 0;
        g_boss = nullptr;
    }
    g_others = 0;
    for (int n = 0; n < net::kMaxPlayers; ++n) {
        NetPeerState s;
        if (n == NetMyNumber() || !NetCoopPlayer(n, &s) || s.zone[0] != Area() || s.zone[1] != Variant()) continue;
        g_others |= (u8)(1u << n);
        for (int i = 0; i < 3; ++i) g_place[n][i] = s.inCar ? s.carPos[i] : s.pos[i];
    }
    net::WireFoes p;
    while (NetFoesNext(&p)) g_book.Take(p, now);
    Bosses();
    for (int i = 0; i < g_ledCount;) {  // the ones that are gone, or led by somebody else now
        if (now - g_led[i].at > 200) g_led[i] = g_led[--g_ledCount];
        else ++i;
    }
    if (!g_others || !g_book.Due(now)) return;
    g_book.Sent(now);
    p = {};
    p.area = Area();
    p.variant = Variant();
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
void NetFoeForget() {
    g_book.Clear();
    for (Known& k : g_known) k = {};
    g_ledCount = 0;
    g_boss = nullptr;
    g_others = 0;
}

void InstallNetFoe() {
    if (!g_cfg.netStory) return;
    NetFoeForget();
    static const struct { u32 va; u8 bytes[8]; } calls[] = {
        {0x480210, {0x80, 0xB9, 0x27, 0x06, 0x00, 0x00, 0x01, 0x75}}, {0x47A160, {0xD9, 0x44, 0x24, 0x04, 0x56, 0x51, 0xD9, 0x1C}}, {0x4A0740, {0x56, 0x8B, 0xF1, 0x66, 0x83, 0xBE, 0x6E, 0x06}}};
    bool ok = BytesMatch(kSiteFoeStep.va, kSiteFoeStep.bytes, kSiteFoeStep.len);
    for (const auto& c : calls) ok = ok && BytesMatch(c.va, c.bytes, 8);
    u8* stub = ok ? AllocStub(16) : nullptr;
    if (stub) {
        const SiteDef& s = kSiteFoeStep;
        for (int i = 0; i < s.len; ++i) stub[i] = s.bytes[i];
        stub[s.len] = 0xE9;
        PutRel32(stub + s.len + 1, (u32)(uintptr_t)stub + s.len + 5, s.va + s.len);
        g_stepWas = stub;
        g_ready = PatchJump(s.va, s.bytes, s.len, (const void*)StepHook);
    }
    Log("enemies: the shared story's enemies are %s%s", g_ready ? "ready" : "not ready, the game's code differs", g_ready && !g_cfg.netFoes ? " (switched off)" : "");
}

}  // namespace ufx
