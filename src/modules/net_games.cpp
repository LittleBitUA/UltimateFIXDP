// Multiplayer: the small games of another player as they are seen here (the catch and the line of an angler are with the figure,
// combat_strafe.cpp).
//
//   a dart       is told when it has stuck, with its place and its two angles; the other games make one of the game's own (type
//                A0h, as 568F80 does it) that is stuck already. It flies nowhere and hits nothing, fades after five seconds and
//                goes after seven by the game's own step (569360). One stuck in a person is not told: he may stand elsewhere here.
//   the board    (type A1h) lights the part that was hit and plays its lights after a round. Its state is told by who plays, and
//                put into the nearest board here. The game's own step (568980) does the rest.
//
// The score is on the screen of who plays, and is his. Read in the code of DP.exe 1.01b; NOT yet run in a game with two players.
#include "../base.h"
#include "../netgames.h"
#include "../sites.h"

namespace ufx {
namespace {
#define THISCALL __attribute__((thiscall))
using net::StoryMsg;

constexpr u32 kDartGame = 0x1470668, kDartHands = 0x138A738;  // the game of darts; the darts in hand (+14h = the last one thrown)

bool g_ready = false;
int g_said = 0;
struct Obj { u8* p; u32 handle; };
struct Thrown { Obj o; bool done; } g_thrown[4];                // this York's, on their way
struct Stuck { Obj o; DWORD at; } g_stuck[net::kDarts];         // the others', made here
struct Board { Obj o; DWORD seen; } g_boards[4];
net::BoardWatch g_watch;
struct Lit { Obj o; int who; DWORD at; } g_lit;                 // the board that shows another player's game
DWORD g_asked = 0;

bool Say() { return g_said < 60 && ++g_said; }
u8* Object(u32 handle) {
    void* table = *(void* volatile*)(uintptr_t)0xBD7670;
    return !table || !handle || handle == 0xFFFFFFFFu ? nullptr : ((u8*(THISCALL*)(void*, u32))(uintptr_t)0x6C5FD0)(table, handle);
}
bool Alive(const Obj& o) { return o.p && Object(o.handle) == o.p; }
u8* York() { return Object(*(volatile u32*)(uintptr_t)0x8A9BA4); }
bool Zone(u32 zone[3]) {
    const u8* game = *(const u8* volatile*)(uintptr_t)kGameManagerPtrVa;
    for (int i = 0; i < 3; ++i) zone[i] = game ? *(const volatile u32*)(game + 0x834FE0 + 4 * i) : 0;
    return game != nullptr;
}
bool Plays(const u8* york) { return york && *(const volatile u8*)(york + 0x673); }
void Tell(StoryMsg m) {
    m.who = (u8)(NetMyNumber() < 0 ? 0 : NetMyNumber());
    NetStoryTell(-1, m);
}

// The game's step of a board, from the callback of its things.
void THISCALL BoardHook(u8* board) {
    const DWORD now = GetTickCount();
    Board* to = nullptr;
    for (Board& b : g_boards)
        if (b.o.p == board) to = &b;
    for (Board& b : g_boards)
        if (!to && (!b.o.p || now - b.seen > 1000)) to = &b;
    if (to) {
        to->o.p = board;
        to->o.handle = *(volatile u32*)(board + 0x3C);
        to->seen = now;
    }
    ((void(THISCALL*)(void*))(uintptr_t)0x568980)(board);
}

// ---- this York's own
void ThrownStep() {
    const u8* hands = *(const u8* volatile*)(uintptr_t)kDartHands;
    u8* last = hands ? *(u8* const volatile*)(hands + 0x14) : nullptr;
    if (last && *(volatile u8*)(last + 0x30) == 0xA0) {
        const u32 handle = *(volatile u32*)(last + 0x3C);
        bool known = false;
        Thrown* spare = nullptr;
        for (Thrown& t : g_thrown) {
            known = known || (t.o.p == last && t.o.handle == handle);
            if (t.done || !Alive(t.o)) spare = &t;
        }
        if (!known && spare && *(volatile u32*)(last + 0x458)) *spare = {{last, handle}, false};
    }
    for (Thrown& t : g_thrown) {
        if (t.done || !Alive(t.o)) continue;
        const u8* d = t.o.p;
        if (!*(const volatile u32*)(d + 0x45C)) continue;
        t.done = true;
        const u8* in = *(const u8* const volatile*)(d + 0x4D4);
        if (in && *(const volatile u16*)(in + 0x30) != 0xA1) continue;
        net::DartAt at;
        for (int i = 0; i < 3; ++i) at.pos[i] = *(const volatile float*)(d + 0x58 + 4 * i);
        at.yaw = *(const volatile float*)(d + 0x7C);
        at.pitch = *(const volatile float*)(d + 0x474) - *(const volatile float*)(d + 0x78);
        Tell(net::DartMsg(at));
        if (Say()) Log("darts: one of this York's has stuck%s: told", in ? " in the board" : "");
    }
}
void BoardTell(const u8* york) {
    const u8* game = *(const u8* volatile*)(uintptr_t)kDartGame;
    const u8* board = Plays(york) && game && *(const volatile u32*)(game + 0xD0) == 2 ? *(const u8* const volatile*)(game + 0x110) : nullptr;
    bool here = false;
    for (const Board& b : g_boards) here = here || (b.o.p == board && Alive(b.o));
    if (!board || !here) {
        g_watch = {};
        return;
    }
    const u32 state = *(const volatile u8*)(board + 0x458), part = *(const volatile u32*)(board + 0x474);
    u32 zone[3];
    if (!g_watch.Look(state, part, *(const volatile u8*)(board + 0x459)) || !net::BoardOk(state, state == 3 ? part : 0) || !Zone(zone)) return;
    Tell(net::BoardMsg(state, state == 3 ? part : 0, zone));
}

// ---- the others'
bool DartFiles() {
    void* res = ((void*(__cdecl*)())(uintptr_t)0x4051F0)();
    u8* game = *(u8* volatile*)(uintptr_t)kGameManagerPtrVa;
    if (!res || !game) return false;
    const auto have = [res](u32 id) { return ((void*(THISCALL*)(void*, u32, u32))(uintptr_t)0x6B2C70)(res, id, 1) != nullptr; };
    if (have(0x14DE) && have(0x14DF)) return true;
    const DWORD now = GetTickCount();
    if (g_asked && now - g_asked < 5000) return false;
    g_asked = StampNow();
    for (u32 id = 0x14DE; id <= 0x14DF; ++id)
        if (!have(id)) ((void(THISCALL*)(void*, u32, u32, u32))(uintptr_t)0x40B330)(game, id, 0xA, 1);
    const bool ok = have(0x14DE) && have(0x14DF);
    if (Say()) Log("darts: the files of a dart were not in memory: %s", ok ? "read" : "not to be had");
    return ok;
}
void DartMake(const net::DartAt& at) {
    Stuck* s = nullptr;
    for (Stuck& x : g_stuck)
        if (!Alive(x.o)) s = &x;
    if (!s || !DartFiles()) return;
    u8* d = ((u8*(THISCALL*)(void*, u32, u32))(uintptr_t)0x5E7620)((void*)(uintptr_t)0x143C078, 0xA0, 0);
    if (!d) return;
    ((void(THISCALL*)(void*, u32, u32))(uintptr_t)0x6BAB80)(d, 0x5C92C0, 0);
    ((void(THISCALL*)(void*))(uintptr_t)0x567150)(d);  // it is seen
    *(volatile u32*)(d + 0xDC) &= ~0x84u;              // it hangs on nothing (as a thrown one, 5685C0)
    *(volatile u32*)(d + 0x460) = 0;
    for (int i = 0; i < 3; ++i) *(volatile float*)(d + 0x58 + 4 * i) = *(volatile float*)(d + 0x4A0 + 4 * i) = *(volatile float*)(d + 0x4B0 + 4 * i) = at.pos[i];
    for (int i = 0; i < 4; ++i) *(volatile float*)(d + 0x68 + 4 * i) = *(volatile float*)(d + 0x78 + 4 * i) = i == 1 ? at.yaw : 0.f;
    *(volatile float*)(d + 0x474) = at.pitch;
    *(volatile float*)(d + 0x478) = *(volatile float*)(d + 0x47C) = 0.f;
    *(volatile u32*)(d + 0x458) = 1;  // (the turn is only taken by one that flies)
    ((void(THISCALL*)(void*))(uintptr_t)0x567050)(d);
    *(volatile u32*)(d + 0x458) = 0;
    *(volatile u32*)(d + 0x45C) = 1;
    *(volatile float*)(d + 0x488) = 0.f;
    *(volatile float*)(d + 0x48C) = 1.f;
    *(volatile u32*)(d + 0x4D0) = 0;
    *(volatile u32*)(d + 0x4D4) = 0;
    *(volatile u32*)(d + 0x4D8) = 0xFFFFFFFFu;
    *s = {{d, *(volatile u32*)(d + 0x3C)}, GetTickCount()};
    float where[4] = {at.pos[0], at.pos[1], at.pos[2], 1.f};
    void* sounds = ((void*(__cdecl*)())(uintptr_t)0x4183D0)();
    ((int(THISCALL*)(void*, u32, const float*, u32))(uintptr_t)0x46BB80)(sounds, 0xFF, where, 0);
}
void BoardPut(u8* board, u32 state, u32 part) {
    *(volatile u32*)(board + 0x470) = 0;
    *(volatile u32*)(board + 0x474) = part;
    *(volatile u32*)(board + 0x478) = 0;
    *(volatile float*)(board + 0x45C) = 0.f;
    *(volatile u8*)(board + 0x459) = 0;
    *(volatile u8*)(board + 0x458) = (u8)state;
}
bool SameRoom(const NetPeerState& s) {
    u32 zone[3];
    return Zone(zone) && net::SamePlace(s.zone, zone);
}

}  // namespace

// From the story's channel, on the game's thread between two updates. False: not a record of this module.
bool NetGamesTake(const StoryMsg& m) {
    if (m.kind != net::kStDart && m.kind != net::kStBoard) return false;
    NetPeerState his;
    u8* york = York();
    if (!g_ready || !york || !NetStoryLive() || m.who >= net::kMaxPlayers || m.who == NetMyNumber() || !NetCoopPlayer(m.who, &his) || !SameRoom(his)) return true;
    if (m.kind == net::kStDart) {
        net::DartAt at;
        if (net::DartFrom(m, his.pos, &at)) DartMake(at);
        return true;
    }
    u32 state, part;
    if (Plays(york) || !net::BoardFrom(m, his.zone, &state, &part)) return true;
    Board* best = nullptr;
    float near2 = 200.f * 200.f;
    const DWORD now = GetTickCount();
    for (Board& b : g_boards) {
        if (!Alive(b.o) || now - b.seen > 1000) continue;
        const float x = *(volatile float*)(b.o.p + 0x58) - his.pos[0], z = *(volatile float*)(b.o.p + 0x60) - his.pos[2];
        if (x * x + z * z >= near2) continue;
        near2 = x * x + z * z;
        best = &b;
    }
    if (!best) return true;
    if (g_lit.who != m.who || g_lit.o.p != best->o.p)
        if (Say()) Log("darts: the board shows player %d's game", m.who);
    BoardPut(best->o.p, state, part);
    g_lit = {best->o, m.who, now};
    return true;
}
// Once an update of the event module while the story runs here.
void NetGamesStep() {
    if (!g_ready || !NetStoryLive()) return;
    const u8* york = York();
    const DWORD now = GetTickCount();
    for (Stuck& s : g_stuck) {
        if (!s.o.p) continue;
        if (!Alive(s.o)) s = {};
        else if (now - s.at > 12000) {  // (the game's own step has let it go long before, unless its time stands)
            ((void(THISCALL*)(void*))(uintptr_t)(*(u32* volatile*)s.o.p)[0x30 / 4])(s.o.p);
            s = {};
        }
    }
    if (g_lit.o.p) {
        NetPeerState his;
        const bool plays = NetCoopPlayer(g_lit.who, &his) && his.busy == net::kBusyDarts && SameRoom(his);
        if (plays) g_lit.at = now;
        if (!Alive(g_lit.o) || Plays(york)) g_lit = {};
        else if (now - g_lit.at > 3000) {
            BoardPut(g_lit.o.p, 1, 0);
            g_lit = {};
        }
    }
    if (!york) return;
    ThrownStep();
    BoardTell(york);
}
void NetGamesForget() {
    for (Thrown& t : g_thrown) t = {};
    for (Board& b : g_boards) b = {};
    g_watch = {};
    g_lit = {};  // (the darts go by themselves)
}

void InstallNetGames() {
    if (!g_cfg.netStory) return;
    static const struct { u32 va; u8 bytes[8]; } calls[] = {
        {0x5E7620, {0x6A, 0xFF, 0x68, 0x64, 0x78, 0x76, 0x00, 0x64}}, {0x6BAB80, {0x55, 0x8B, 0xEC, 0x51, 0x89, 0x4D, 0xFC, 0x8B}}, {0x5C92C0, {0x53, 0x8B, 0x5C, 0x24, 0x0C, 0x55, 0x8B, 0x6C}},
        {0x567150, {0x8B, 0x81, 0xD8, 0x00, 0x00, 0x00, 0x81, 0x89}}, {0x567050, {0x83, 0xEC, 0x40, 0x83, 0xB9, 0x58, 0x04, 0x00}}, {0x568980, {0x0F, 0xB6, 0x81, 0x58, 0x04, 0x00, 0x00, 0x33}},
        {0x46BB80, {0x8B, 0x44, 0x24, 0x04, 0x3D, 0x06, 0x04, 0x00}}, {0x6B2C70, {0x55, 0x8B, 0xEC, 0x51, 0x89, 0x4D, 0xFC, 0x8B}}, {0x40B330, {0x8B, 0x44, 0x24, 0x08, 0x8B, 0x4C, 0x24, 0x04}}};
    bool ok = true;
    for (const auto& c : calls) ok = ok && BytesMatch(c.va, c.bytes, 8);
    g_ready = ok && PatchCall(kSiteDartBoard.va, kSiteDartBoard.bytes, kSiteDartBoard.len, (const void*)BoardHook);
    Log("darts: the other players' darts are %s", g_ready ? "ready" : "not ready, the game's code differs");
}

}  // namespace ufx
