// Host test of src/netstory.h: the co-op story's channel over a bad network, and the shared state of one server and three callers.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include "../src/netstory.h"

using namespace ufx::net;

static int g_failed = 0;
#define CHECK(x) do { if (!(x)) { ++g_failed; printf("line %d: %s\n", __LINE__, #x); } } while (0)

static unsigned g_rng = 7;
static unsigned Rnd(unsigned n) {
    g_rng = g_rng * 1664525u + 1013904223u;
    return (g_rng >> 8) % n;
}

// A line between two links that loses, doubles and delays.
struct Wire {
    struct Item { unsigned at; WireStory p; };
    std::vector<Item> air;
    int loss = 0, far = 40;
    void Send(const WireStory& p, unsigned now) {
        for (int k = 0; k < (Rnd(50) == 0 ? 2 : 1); ++k)
            if ((int)Rnd(100) >= loss) air.push_back({now + (unsigned)far + Rnd(30), p});
    }
    bool Take(unsigned now, WireStory* p) {
        for (size_t i = 0; i < air.size(); ++i)
            if ((int)(now - air[i].at) >= 0) { *p = air[i].p; air.erase(air.begin() + (long)i); return true; }
        return false;
    }
};
static void Carry(StoryLink& a, StoryLink& b, Wire& ab, Wire& ba, unsigned now) {
    WireStory p;
    while (a.Due(now, &p)) ab.Send(p, now);
    while (b.Due(now, &p)) ba.Send(p, now);
    while (ab.Take(now, &p)) b.Take(p);
    while (ba.Take(now, &p)) a.Take(p);
}

static void LinkTests() {
    static StoryLink a, b;
    for (int loss : {0, 10, 35}) {
        Wire ab, ba;
        ab.loss = ba.loss = loss;
        a.Reset(11u + (unsigned)loss);
        b.Reset(500u + (unsigned)loss);
        unsigned toldA = 0, toldB = 0, gotA = 0, gotB = 0, now = 1000;
        for (int k = 0; k < 30000 && (gotB < 6000 || gotA < 900); ++k, now += 10) {
            for (int i = 0; i < 30 && toldA < 6000; ++i) { StoryMsg m = {}; m.kind = 20; m.b = toldA; if (a.Tell(m)) ++toldA; else break; }
            if (toldB < 900) { StoryMsg m = {}; m.kind = 21; m.b = toldB; if (b.Tell(m)) ++toldB; }
            Carry(a, b, ab, ba, now);
            StoryMsg m;
            while (b.Next(&m)) { if (m.b != gotB || m.kind != 20) { CHECK(!"order"); return; } ++gotB; }
            while (a.Next(&m)) { if (m.b != gotA || m.kind != 21) { CHECK(!"order back"); return; } ++gotA; }
        }
        CHECK(gotB == 6000 && gotA == 900 && a.Heard() && b.Heard());
        printf("link: loss %d %%, %u records there and %u back in %.1f s\n", loss, gotB, gotA, (now - 1000) / 1000.0);
        CHECK(!a.TakeRestart() && !b.TakeRestart());
        // b's game is started again: a notices, and the two go on from the beginning
        b.Reset(777u + (unsigned)loss);
        for (int k = 0; k < 400; ++k, now += 10) Carry(a, b, ab, ba, now);
        CHECK(a.TakeRestart());
        a.Reset(12u + (unsigned)loss);
        StoryMsg m = {};
        m.kind = 30;
        CHECK(a.Tell(m));
        for (int k = 0; k < 600; ++k, now += 10) Carry(a, b, ab, ba, now);
        CHECK(b.Next(&m) && m.kind == 30 && !b.Next(&m) && !a.Waiting());
    }
    // a queue nobody listens to is full in the end, and nothing is written past it
    a.Reset(3);
    StoryMsg m = {};
    int n = 0;
    while (a.Tell(m)) ++n;
    CHECK(n == StoryLink::kQueue);
    // nonsense
    WireStory p = {};
    p.count = 60000; p.epoch = 5; p.first = 1;
    b.Take(p);
    p.count = 1; p.epoch = 0;
    b.Take(p);
    CHECK(!b.Next(&m));
}

// ---- the state
static const StoryField kTable[] = {
    {0, 4, kFieldBits, 20, 0, 0, 0},
    {100, 4, kFieldSet, 30, -1000000, 1000000, 0},
    {300, 1, kFieldSet, 8, 0, 25, 0},
    {320, 2, kFieldAdd, 20, 0, 99, 4},
    {500, 4, kFieldAddFloat, 1, 0, 9999999, 0},
    {600, 1, kFieldSet, 4, -1, 5, 0},
};
struct Game {
    uint8_t mem[1024];
    StoryState st;
    StoryLink link[4];  // a server: to each caller; a caller: [0]
    int me = 0, wrote = 0;
};
static Game g_game[4];
static Wire g_up[4], g_down[4];

static void TellCaller(void* ctx, const StoryMsg& m) {
    Game* g = (Game*)ctx;
    StoryMsg x = m;
    x.who = (uint8_t)g->me;
    CHECK(g->link[0].Tell(x));
}
static void TellEverybody(void* ctx, const StoryMsg& m) {
    Game* g = (Game*)ctx;
    for (int n = 1; n < 4; ++n) CHECK(g->link[n].Tell(m));
}
struct One { Game* g; int n; };
static void TellOne(void* ctx, const StoryMsg& m) { CHECK(((One*)ctx)->g->link[((One*)ctx)->n].Tell(m)); }
static void Wrote(void* ctx, int, uint32_t, uint32_t) { ++((Game*)ctx)->wrote; }

static void Start(int loss) {
    for (int n = 0; n < 4; ++n) {
        Game& g = g_game[n];
        memset(g.mem, n ? 0xAA : 0, sizeof g.mem);
        for (int i = 0; i < 8; ++i) g.mem[300 + i] = 3;
        g.me = n;
        g.wrote = 0;
        for (int k = 0; k < 4; ++k) g.link[k].Reset(100u * (unsigned)n + (unsigned)k + 1u);
        CHECK(g.st.Bind(kTable, 6, g.mem, n == 0, n ? TellCaller : TellEverybody, Wrote, &g));
        g_up[n].air.clear();
        g_down[n].air.clear();
        g_up[n].loss = g_down[n].loss = loss;
        g_up[n].far = g_down[n].far = 10 + 40 * n;
    }
    for (int n = 1; n < 4; ++n) { One o = {&g_game[0], n}; g_game[0].st.TellAll(TellOne, &o); }
}
static void Step(unsigned now, bool look) {
    if (look)
        for (Game& g : g_game) g.st.Look();
    for (int n = 1; n < 4; ++n) Carry(g_game[0].link[n], g_game[n].link[0], g_down[n], g_up[n], now);
    StoryMsg m;
    bool pass;
    for (int n = 1; n < 4; ++n) {
        while (g_game[0].link[n].Next(&m)) {
            m.who = (uint8_t)n;
            CHECK(g_game[0].st.Take(m, false, &pass));
            if (pass) TellEverybody(&g_game[0], m);
            if (g_game[0].st.TakeWantsFull()) { One o = {&g_game[0], n}; g_game[0].st.TellAll(TellOne, &o); }
        }
        while (g_game[n].link[0].Next(&m)) CHECK(g_game[n].st.Take(m, m.who == n && m.kind <= kStAdd, &pass) && !pass);
    }
}
static uint32_t* U(Game& g, int off) { return (uint32_t*)(g.mem + off); }
static void Change(Game& g) {
    switch (Rnd(5)) {
        case 0: *U(g, 4 * (int)Rnd(20)) ^= 1u << Rnd(32); break;
        case 1: *U(g, 100 + 4 * (int)Rnd(30)) = Rnd(500000); break;
        case 2: g.mem[300 + Rnd(8)] = (uint8_t)Rnd(26); break;
        case 3: { uint16_t* v = (uint16_t*)(g.mem + 320 + 4 * Rnd(20)); if (Rnd(3)) { if (*v < 90) *v = (uint16_t)(*v + 1 + Rnd(3)); } else if (*v) --*v; break; }
        default: { float* f = (float*)(g.mem + 500); *f += (float)Rnd(300); break; }
    }
}
static bool Same(int a, int b) {
    for (int c = 0; c < g_game[a].st.Cells(); ++c)
        if (g_game[a].st.Value(c) != g_game[b].st.Value(c)) return false;
    // and what the games hold, field by field
    for (const StoryField& f : kTable)
        for (int i = 0; i < f.count; ++i) {
            const uint32_t at = f.offset + (uint32_t)i * (f.stride ? f.stride : f.size);
            if (memcmp(g_game[a].mem + at, g_game[b].mem + at, f.size)) return false;
        }
    return true;
}
static void Settle(unsigned* now, int steps) {
    for (int k = 0; k < steps; ++k, *now += 10) {
        Step(*now, k % 10 == 0);
        if (k % 300 == 299) g_game[0].st.TellAudit();
    }
}

static void StateTests() {
    unsigned now = 5000;
    for (int loss : {0, 20}) {
        Start(loss);
        Settle(&now, 400);
        for (int n = 1; n < 4; ++n) CHECK(g_game[n].st.Ready() && Same(0, n));
        CHECK(g_game[1].mem[326] == 0xAA);  // between the elements of a field nothing is written
        for (int k = 0; k < 6000; ++k, now += 10) {
            if (Rnd(3) == 0) Change(g_game[Rnd(4)]);
            Step(now, k % 10 == 0);
            if (k % 300 == 0) g_game[0].st.TellAudit();
        }
        Settle(&now, 1500);
        for (int n = 1; n < 4; ++n) CHECK(Same(0, n));
        printf("state: loss %d %%, healed %u %u %u times, refused %u\n", loss, g_game[1].st.Healed(), g_game[2].st.Healed(), g_game[3].st.Healed(), g_game[0].st.Refused());
        CHECK(g_game[0].st.Refused() == 0);
    }
    // two add to one count at once: both count
    Start(0);
    Settle(&now, 400);
    uint16_t* item[4];
    for (int n = 0; n < 4; ++n) item[n] = (uint16_t*)(g_game[n].mem + 320);
    *item[1] = 5; *item[2] = 3; *item[0] = 1;
    Settle(&now, 400);
    for (int n = 0; n < 4; ++n) CHECK(*item[n] == 9);
    CHECK(g_game[3].wrote > 0);

    // An event: caller 1 owns it, the server and the others play it too. Each run gives the item and sets the flag; caller 1's
    // player chose another answer than the mirrors' runs did.
    for (int n : {0, 2, 3}) g_game[n].st.MirrorBegins();
    uint16_t* const other = (uint16_t*)(g_game[2].mem + 324);
    const uint16_t had = *other;
    for (int n = 0; n < 4; ++n) { *item[n] = (uint16_t)(*item[n] + 1); *U(g_game[n], 0) |= 4; *U(g_game[n], 100) = n == 1 ? 77 : 11; }
    g_game[3].mem[301] = 9;  // something only a mirror's run did
    for (int n : {0, 2, 3}) g_game[n].st.Swallow();
    *other = (uint16_t)(had + 7);  // and what a mirror's player does himself meanwhile is the story's
    Settle(&now, 100);
    CHECK(*(uint16_t*)(g_game[1].mem + 324) == had + 7);
    CHECK(*item[2] == 10 && *U(g_game[2], 100) == 11);   // the mirror still runs: its own picture stands
    for (int n : {0, 2, 3}) g_game[n].st.MirrorEnds();
    Settle(&now, 400);
    for (int n = 0; n < 4; ++n) CHECK(*item[n] == 10 && (*U(g_game[n], 0) & 4) && *U(g_game[n], 100) == 77 && g_game[n].mem[301] == g_game[0].mem[301]);
    CHECK(g_game[3].mem[301] != 9);
    for (int n = 0; n < 4; ++n) CHECK(*(uint16_t*)(g_game[n].mem + 324) == had + 7 && Same(0, n));
    {   // the state moves into a game started anew
        static uint8_t fresh[1024];
        memset(fresh, 0x55, sizeof fresh);
        g_game[1].st.MoveTo(fresh);
        CHECK(!memcmp(fresh, g_game[1].mem, 80) && fresh[326] == 0x55 && *(uint16_t*)(fresh + 324) == had + 7 && !g_game[1].st.Look());
        g_game[1].st.MoveTo(g_game[1].mem);
    }

    // What a hostile caller can say.
    static Game& s = g_game[0];
    uint8_t before[1024];
    memcpy(before, s.mem, sizeof before);
    bool pass;
    const uint32_t refused = s.st.Refused();
    StoryMsg m = {};
    m.kind = kStSet; m.a = 60000; m.b = 1;
    CHECK(s.st.Take(m, false, &pass) && !pass);
    m.a = 50; m.b = 26;                      // the chapter-like field: 0..25 (cells 50..57)
    CHECK(s.st.FieldOf(50).offset == 300);
    s.st.Take(m, false, &pass);
    m.b = 0x100; s.st.Take(m, false, &pass);
    m.kind = kStAdd; m.b = 1; s.st.Take(m, false, &pass);       // an addition to what is not a count
    m.a = 58; m.b = 100000; s.st.Take(m, false, &pass);         // more than there can be
    m.a = 78; m.b = 0x7FC00000u; s.st.Take(m, false, &pass);    // not a number
    m.b = 0x7F800000u; s.st.Take(m, false, &pass);              // endless
    m.kind = kStFull; m.a = 50; m.b = 1; s.st.Take(m, false, &pass);  // only the server may say this
    CHECK(!pass);
    m.kind = kStFullEnd; s.st.Take(m, false, &pass);
    CHECK(!memcmp(before, s.mem, sizeof before) && s.st.Refused() == refused + 7);
    m.kind = kStSet; m.a = 79; m.b = 0xFF;                      // a signed byte that may be -1
    CHECK(s.st.FieldOf(79).offset == 600);
    s.st.Take(m, false, &pass);
    CHECK(s.mem[600] == 0xFF);
    m.b = 0xFE; s.st.Take(m, false, &pass);
    CHECK(s.mem[600] == 0xFF);
    // everybody comes back to one state after it
    Settle(&now, 900);
    for (int n = 1; n < 4; ++n) CHECK(Same(0, n));
}

// ---- fields of the newer kinds, and the lists of keys
static StoryMsg g_told[64];
static int g_toldCount = 0, g_added = 0;
static void Note(void*, const StoryMsg& m) { if (g_toldCount < 64) g_told[g_toldCount++] = m; }
static void Added(void*, int, uint32_t, uint32_t) { ++g_added; }
static void KindTests() {
    static const StoryField table[] = {{0, 1, kFieldBits, 1, 0x0F, 0, 0}, {4, 4, kFieldFloat, 2, 0, 100, 0}, {16, 4, kFieldBytes, 2, 0, 59, 0}, {40, 4, kFieldAdd, 4, 0, 999, 0}};
    static uint8_t mem[256];
    static StoryState st;
    CHECK(st.Bind(table, 4, mem, true, Note, nullptr, nullptr));
    bool pass;
    mem[0] = 0xF3;  // only the lower half is the story's
    g_toldCount = 0;
    CHECK(st.Look() == 1 && g_told[0].b == 3 && g_told[0].c == 3);
    StoryMsg m = {};
    m.kind = kStSet; m.b = 0x10; m.c = 0x10;
    st.Take(m, false, &pass);
    CHECK(mem[0] == 0xF3 && st.Refused() == 1);
    m.b = 0x0F; m.c = 0x08;
    st.Take(m, false, &pass);
    CHECK(mem[0] == 0xF8 && pass);
    m.a = 1; m.b = StoryBits(55.5f); m.c = 0;
    st.Take(m, false, &pass);
    CHECK(*(float*)(mem + 4) == 55.5f);
    for (uint32_t bad : {0x7FC00000u, 0xFF800000u, StoryBits(100.5f), StoryBits(-1.f)}) { m.b = bad; st.Take(m, false, &pass); }
    CHECK(*(float*)(mem + 4) == 55.5f && st.Refused() == 5);
    m.a = 3; m.b = 0x3B171E08; st.Take(m, false, &pass);
    CHECK(*(uint32_t*)(mem + 16) == 0x3B171E08);
    m.b = 0x3C171E08; st.Take(m, false, &pass);
    CHECK(*(uint32_t*)(mem + 16) == 0x3B171E08 && st.Refused() == 6);
    // a list of counts that is kept elsewhere for a while
    *(int*)(mem + 40) = 5;
    st.Look();
    memcpy(mem + 100, mem + 40, 16);
    memset(mem + 40, 0, 16);
    st.Shift(40, 60);
    CHECK(st.Look() == 0);
    m.kind = kStAdd; m.a = 5; m.b = 2;
    st.Take(m, false, &pass);
    CHECK(*(int*)(mem + 100) == 7 && *(int*)(mem + 40) == 0);
    st.Shift(40, 0);
    *(int*)(mem + 40) = 7;
    CHECK(st.Look() == 0);

    static const StoryList lists[] = {{0, 4, 8, 2, 0}, {64, 6, 4, 0, 0}, {96, 8, 2, 0, 0xFFFF}};
    static uint8_t a[256], b[256];
    static StoryLists la, lb;
    memset(a, 0xFF, 32); memset(b, 0xFF, 32); memset(a + 64, 0, 24); memset(b + 64, 0, 24); memset(a + 96, 0xFF, 16); memset(b + 96, 0xFF, 16);
    CHECK(la.Bind(lists, 3, a, Note, Added, nullptr) && lb.Bind(lists, 3, b, Note, Added, nullptr));
    *(uint32_t*)(a + 8) = 0x00120304; *(uint32_t*)(a + 12) = 9;  // a door
    *(uint32_t*)(a + 64) = 0x00050001;                           // an event that has been
    *(uint16_t*)(a + 98) = 77;
    g_toldCount = 0;
    CHECK(la.Look() == 3 && la.Look() == 0 && g_toldCount == 3);
    for (int i = 0; i < 3; ++i) CHECK(lb.Take(g_told[i]) && !lb.Take(g_told[i]));
    CHECK(*(uint32_t*)(b + 0) == 0x00120304 && *(uint32_t*)(b + 4) == 9 && *(uint32_t*)(b + 64) == 0x00050001 && *(uint16_t*)(b + 96) == 77 && g_added == 3);
    CHECK(lb.Look() == 0);
    *(uint32_t*)(b + 4) = 10;  // the door again, from the other side
    g_toldCount = 0;
    CHECK(lb.Look() == 1 && la.Take(g_told[0]) && *(uint32_t*)(a + 12) == 10);
    memset(a, 0xFF, 32);       // the place was left: the game clears its doors, and that is nobody else's
    g_toldCount = 0;
    CHECK(la.Look() == 0 && *(uint32_t*)(b + 0) == 0x00120304);
    // nonsense: a list there is none of, a free key, more than there is room for
    m = {};
    m.kind = kStKey; m.a = 3; m.b = 5;
    CHECK(!la.Take(m));
    m.a = 0; m.b = 0xFFFF0000u;
    CHECK(!la.Take(m));
    m.a = 2; m.b = 0x10005;
    CHECK(!la.Take(m));
    uint8_t guard[128];
    memcpy(guard, a + 128, 128);
    for (uint32_t k = 0; k < 40; ++k) { m.a = (uint16_t)(k % 3); m.b = k + 200; la.Take(m); }
    CHECK(!memcmp(guard, a + 128, 128) && la.Refused() > 3);
}

// The lists told again to a game that runs with them: nothing is empty on the way, what the server does not know goes, what this
// game told over the same link stays.
static void RetellTests() {
    static const StoryList lists[] = {{0, 6, 8, 2, 0}, {64, 6, 4, 0, 0}};
    static uint8_t a[128], b[128];
    static StoryLists la, lb;
    memset(a, 0xFF, 48); memset(b, 0xFF, 48); memset(a + 64, 0, 24); memset(b + 64, 0, 24);
    const auto put = [](uint8_t* t, int off, uint32_t v) { memcpy(t + off, &v, 4); };
    const auto has = [](const uint8_t* t, uint32_t key) { for (int i = 0; i < 6; ++i) if (!memcmp(t + 64 + 4 * i, &key, 4)) return true; return false; };
    put(a, 0, 0x00120304); put(a, 4, 9); put(a, 64, 0x11);
    put(b, 0, 0x00120304); put(b, 4, 8); put(b, 64, 0x22);  // (a story that went another way while the link was down)
    CHECK(la.Bind(lists, 2, a, Note, nullptr, nullptr) && lb.Bind(lists, 2, b, Note, nullptr, nullptr));
    put(b, 68, 0x33);
    g_toldCount = 0;
    CHECK(lb.Look() == 1);  // told over this link, still on its way when the server tells its own
    lb.Retell();
    CHECK(has(b, 0x22) && has(b, 0x33));
    g_toldCount = 0;
    la.TellAll(Note, nullptr);
    const int n = g_toldCount;
    for (int i = 0; i < n; ++i) lb.Take(g_told[i]);
    CHECK(has(b, 0x22));
    g_toldCount = 0;
    CHECK(lb.Retold() == 1 && g_toldCount == 0 && !has(b, 0x22) && has(b, 0x33) && has(b, 0x11) && b[4] == 9);
    CHECK(lb.Retold() == 0 && has(b, 0x33));  // (once)
    lb.Unsent();  // the link broke: the server may never have had it
    lb.Retell();
    for (int i = 0; i < n; ++i) lb.Take(g_told[i]);
    g_toldCount = 0;
    la.TellAll(Note, nullptr);
    for (int i = 0; i < g_toldCount; ++i) lb.Take(g_told[i]);
    CHECK(lb.Retold() == 1 && !has(b, 0x33) && has(b, 0x11) && !memcmp(a, b, 48));
}

// The things of a place: a's changes reach b, a push is told once it is over, nothing goes to and fro.
static void ObjectTests() {
    constexpr int kSize = StoryObjects::kCount * 40;
    static uint8_t a[kSize + 64], b[kSize + 64];
    static StoryObjects oa, ob;
    memset(a, 0, sizeof a); memset(b, 0, sizeof b);
    for (int i = 0; i < StoryObjects::kCount; ++i) memset(a + i * 40, 0xFF, 4), memset(b + i * 40, 0xFF, 4);
    oa.Bind(a, Note, nullptr); ob.Bind(b, Note, nullptr);
    const auto put = [](uint8_t* t, int i, uint32_t key, uint32_t flags) { memcpy(t + i * 40, &key, 4); memcpy(t + i * 40 + 4, &flags, 4); };
    const auto num = [](uint8_t* t, int i, int off, float v) { memcpy(t + i * 40 + off, &v, 4); };
    const auto send = [](StoryObjects& to) { int n = 0; for (int i = 0; i < g_toldCount; ++i) n += to.Take(g_told[i]); g_toldCount = 0; return n; };
    g_toldCount = 0;
    put(a, 3, 0x00120304, 0);                          // only asked for
    CHECK(oa.Look(1000) == 0 && oa.Look(2000) == 0);
    put(a, 3, 0x00120304, 2);                          // a cupboard is opened: at once, one message
    CHECK(oa.Look(2100) == 1 && g_toldCount == 1 && send(ob) == 1 && ob.Look(2100) == 0);
    CHECK(!memcmp(b, a + 3 * 40, 40));
    CHECK(ob.Broke() == 0x00120304 && ob.Broke() == 0);        // it breaks there now, once
    CHECK(ob.Told() == 0x00120304 && ob.Told() == 0);
    { StoryMsg again = g_told[0]; again.who = 1; CHECK(ob.Take(again) && ob.Broke() == 0 && ob.Told() == 0 && ob.Marked() == 0); }  // told again: it is broken already
    // a thing without a flag of its own turns: its word alone is news, and the record says which flags are new (none)
    put(a, 7, 0x00140304, 0);
    num(a, 7, 8, 1.5f);
    oa.Look(2200); oa.Look(2700); send(ob);
    CHECK(ob.Told() == 0x00140304 && ob.Marked() == 0 && ob.Moved() == 0 && ob.Broke() == 0);
    { float v; memcpy(&v, b + 40 + 8, 4); CHECK(v == 1.5f); }
    memset(a + 7 * 40, 0, 40); memset(a + 7 * 40, 0xFF, 4); memset(b + 40, 0, 40); memset(b + 40, 0xFF, 4);
    oa.Look(2800); oa.Look(2900); ob.Look(2800); ob.Look(2900); g_toldCount = 0;
    // a crate is pushed for two seconds: nothing until it rests, then once
    put(a, 5, 0x00130304, 0x4000000);
    CHECK(oa.Look(3000) == 1); send(ob);
    CHECK(ob.Broke() == 0 && ob.Moved() == 0x00130304 && ob.Moved() == 0 && ob.Marked() == 0x4000000);
    int told = 0;
    for (int t = 0; t < 20; ++t) { num(a, 5, 8, 100.f + (float)t * 3.f); num(a, 5, 0x24, 0.7f); told += oa.Look(3100 + (uint32_t)t * 100); send(ob); }
    CHECK(told >= 5 && told <= 9 && ob.Moved() == 0x00130304);
    float seen;
    memcpy(&seen, b + 40 + 8, 4);
    CHECK(seen > 140.f);
    num(a, 5, 8, seen + 1.5f);                         // and where it comes to rest, to the hair
    for (int t = 0; t < 10; ++t) told += oa.Look(5100 + (uint32_t)t * 100);
    CHECK(send(ob) == 5 && !memcmp(b + 40, a + 5 * 40, 40));
    for (int t = 0; t < 10; ++t) CHECK(oa.Look(6100 + (uint32_t)t * 100) == 0);
    CHECK(ob.Moved() == 0x00130304);                   // that last word counts too, though it is nearly the same place
    {   // the crate there is on its way to the told place, and its own update writes where it stands: said to nobody, and not forgotten
        static bool held;
        held = true;
        ob.HeldBy([](uint32_t key) { return held && key == 0x00130304; });
        uint32_t w[StoryObjects::kWords];
        g_toldCount = 0;
        for (int t = 0; t < 12; ++t) { num(b, 1, 8, 20.f + (float)t * 9.f); CHECK(ob.Look(6200 + (uint32_t)t * 50) == 0); }
        CHECK(ob.Said(0x00130304, w, false) && !memcmp(w, a + 5 * 40 + 4, 36) && memcmp(b + 40, a + 5 * 40, 40));
        CHECK(ob.Said(0x00130304, w, true) && !memcmp(b + 40, a + 5 * 40, 40));
        CHECK(!ob.Said(0x00770304, w, true) && !ob.Said(0xFFFFFFFFu, w, true));
        num(b, 1, 8, 20.f);
        put(b, 1, 0x00130304, 0x4000002);              // but that it is gone is said, on its way or not
        CHECK(ob.Look(6900) == 1);
        g_toldCount = 0;
        memcpy(b + 40, a + 5 * 40, 40);
        ob.Look(6910); ob.Look(6990); g_toldCount = 0;
        held = false;
    }
    // there it settles by a hair and writes its own: no answer; moved in earnest: an answer
    num(b, 1, 8, seen + 3.f);
    for (int t = 0; t < 10; ++t) CHECK(ob.Look(7000 + (uint32_t)t * 100) == 0);
    num(b, 1, 8, 190.f);
    told = 0;
    for (int t = 0; t < 10; ++t) told += ob.Look(8000 + (uint32_t)t * 100);
    CHECK(told >= 1 && told <= 2); send(oa);
    { float v; memcpy(&v, a + 5 * 40 + 8, 4); CHECK(v == 190.f); }
    // a thing with a body of its own in both games: each writes its place at every update. One is shoved: the other game's body stays
    // where it is, and the two do not go on contradicting each other
    {
        const auto body = [&](uint8_t* t, int i, float x) { num(t, i, 8, x); };
        int all = 0;
        body(a, 5, 400.f);
        for (int t = 0; t < 60; ++t) {
            const uint32_t now = 8900 + (uint32_t)t * 100;
            body(a, 5, 400.f);
            all += oa.Look(now); send(ob);
            body(b, 1, 190.f);
            all += ob.Look(now + 50); send(oa);
        }
        CHECK(all >= 1 && all <= 3);
        body(b, 1, 400.f);                             // (the mod puts it there now)
        all = 0;
        for (int t = 0; t < 20; ++t) { all += ob.Look(15000 + (uint32_t)t * 100); send(oa); all += oa.Look(15050 + (uint32_t)t * 100); send(ob); }
        CHECK(all <= 2 && !memcmp(b + 40, a + 5 * 40, 40));
    }
    // a small whole number in place of a float
    put(a, 7, 0x00140304, 1);
    { const uint32_t whole = 3; memcpy(a + 7 * 40 + 8, &whole, 4); }
    CHECK(oa.Look(9000) == 1 && send(ob) == 1 && !memcmp(b + 2 * 40, a + 7 * 40, 40));
    // a mirrored scene's changes and a place that is cleared are not told
    put(a, 3, 0x00120304, 6);
    CHECK(oa.Look(9100, true) == 0 && oa.Look(9900) == 0);
    memset(a + 3 * 40, 0xFF, 4); memset(a + 3 * 40 + 4, 0, 36);
    CHECK(oa.Look(9950) == 0 && oa.Look(12000) == 0 && g_toldCount == 0);
    // all of it to one who comes: his place first, no more than there is room for
    static uint8_t c[kSize + 64];
    static StoryObjects oc;
    for (int i = 0; i < StoryObjects::kCount; ++i) memset(c + i * 40, 0xFF, 4);
    oc.Bind(c, Note, nullptr);
    put(a, 9, 0x00150107, 1);
    CHECK(oa.Look(13000) == 1);
    g_toldCount = 0;
    CHECK(oa.TellAll(13000, 0x0107, 100, Note, nullptr) == 0 && g_toldCount == 7 && g_told[0].b == 0x00150107 && send(oc) == 7);
    CHECK(oa.TellAll(13000, 0x0107, 3, Note, nullptr) == 1 && g_toldCount == 2);
    g_toldCount = 0;
    // what makes no sense
    StoryMsg m = {};
    m.kind = kStObject; m.a = 0x100; m.b = 0xFFFF0304u;
    CHECK(!ob.Take(m));
    m.b = 0x00120370; CHECK(!ob.Take(m));                    // no such area
    m.b = 0x00120804; m.a = 0x100; CHECK(!ob.Take(m));       // a variant the game does not have
    m.b = 0x00120304; m.a = 0x600; CHECK(!ob.Take(m));       // more parts than a record has
    m.a = 0x201; CHECK(!ob.Take(m));                         // the second without the first
    m.a = 0x100; m.d = 0x7FC00000; CHECK(!ob.Take(m));       // not a number
    m.a = 0x100; m.d = 0; m.who = 9; CHECK(!ob.Take(m));
    m.who = 1; m.a = 0x200; CHECK(ob.Take(m)); m.b = 0x00190304; m.a = 0x201; CHECK(!ob.Take(m));  // half of one, half of another
    const uint32_t before = ob.Refused();
    memset(b + kSize, 0x55, 64);
    m.a = 0x100; m.c = 1;
    for (uint32_t k = 0; k < 5000; ++k) { m.b = (k + 100) << 16 | 0x0204; ob.Take(m); }
    for (int i = 0; i < 64; ++i) CHECK(b[kSize + i] == 0x55);
    CHECK(ob.Refused() > before);  // full
    oa.Empty();
    for (int i = 0; i < StoryObjects::kCount; ++i) CHECK(a[i * 40 + 3] == 0xFF);
}
// ---- who said the last word; what lies about
struct Heard { int item; bool gone; float at[3]; } g_heard[64];
int g_heardCount = 0;
void Hear(void*, int item, bool gone, const float* at) { g_heard[g_heardCount++ % 64] = {item, gone, {at[0], at[1], at[2]}}; }
void LastWordTests() {
    static StoryLastWord w;
    CHECK(!w.Spoke(7, 0, 1000) && !w.Spoke(7, 0, 1100) && !w.Spoke(8, 1, 1100));
    CHECK(w.Spoke(7, 1, 1200) && w.Spoke(7, 1, 1300) && w.Spoke(7, 0, 1400));  // both, until it is quiet
    CHECK(!w.Spoke(7, 1, 1400 + StoryLastWord::kMs + 1));
    for (uint32_t k = 100; k < 163; ++k) CHECK(!w.Spoke(k, 0, 5000 + k));  // the oldest makes room, not the newest
    CHECK(w.Spoke(162, 1, 5200) && w.Spoke(120, 2, 5200));
    // Two change one record at once, by way of a server that answers so: all three end with the same.
    for (int order = 0; order < 2; ++order) {
        static StoryLastWord sw;
        sw.Clear();
        int value[3] = {0, 11, 22};
        const int first = order ? 2 : 1, second = 3 - first;
        for (int who : {first, second}) {
            const int said = who * 11;
            const bool clash = sw.Spoke(5, who, 100);
            value[0] = said;
            for (int n = 1; n < 3; ++n) if (n != who || clash) value[n] = said;
        }
        CHECK(value[0] == value[1] && value[1] == value[2]);
    }
}
void DropTests() {
    StoryDrop d = {0x2A, true, 3, 4, 0x1234, {-1234.5f, -77.25f, 50000.125f}}, r;
    StoryMsg m;
    CHECK(PackDrop(d, 57, &m) && m.kind == 57 && UnpackDrop(m, &r));
    CHECK(r.item == 0x2A && r.gone && r.area == 3 && r.variant == 4 && r.run == 0x234 && r.at[0] == -1234.5f && r.at[1] == -77.25f && r.at[2] == 50000.125f);
    d.item = 0x306; d.gone = false; CHECK(PackDrop(d, 57, &m) && UnpackDrop(m, &r) && r.item == 0x306 && !r.gone);
    for (int bad : {0, -3, 0x307, 0x1E4, 0x3FF}) { d.item = bad; CHECK(!PackDrop(d, 57, &m)); m = {}; m.a = (uint16_t)(bad & 0x3FF); CHECK(!UnpackDrop(m, &r) || bad == -3); }
    d.item = 5; d.at[0] = 70000.f; CHECK(!PackDrop(d, 57, &m));
    d.at[0] = __builtin_nanf(""); CHECK(!PackDrop(d, 57, &m));
    m = {}; m.a = 5 | 0x800; CHECK(!UnpackDrop(m, &r));
    m.a = 5; m.d = 1; CHECK(!UnpackDrop(m, &r));

    static StoryDrops::Lies a[128], b[128];
    for (auto& t : a) t = {{0, 0, 0}, -1};
    for (auto& t : b) t = {{0, 0, 0}, -1};
    a[0] = {{5, 0, 5}, 9};
    static StoryDrops sa, sb;
    sa.Begin(a); sb.Begin(b);
    const float york[3] = {0, 0, 0}, far[3] = {500, 0, 0};
    g_heardCount = 0;
    sa.Look(a, york, 1000, Hear, nullptr);
    CHECK(g_heardCount == 0);                 // it lay there before
    a[1] = {{10, 1, 10}, 7};
    sa.Look(a, york, 1010, Hear, nullptr); sa.Look(a, york, 1020, Hear, nullptr);
    CHECK(g_heardCount == 1 && g_heard[0].item == 7 && !g_heard[0].gone);
    // the other game lays it down, a little off, and does not answer; told twice it lies there once
    CHECK(sb.Wanted(7, g_heard[0].at, 1050));
    b[0] = {{10.1f, 1, 10}, 7};
    sb.Laid(b);
    sb.Look(b, york, 1060, Hear, nullptr);
    CHECK(g_heardCount == 1 && !sb.Wanted(7, g_heard[0].at, 1070) && sb.Wanted(8, g_heard[0].at, 1070));
    // picked up there, York beside it: told once it is sure
    b[0].item = -1;
    sb.Look(b, york, 1100, Hear, nullptr);
    CHECK(g_heardCount == 1 && !sb.Wanted(7, g_heard[0].at, 1110) && sb.Wanted(7, g_heard[0].at, 4200));
    sb.Look(b, york, 1200, Hear, nullptr);
    CHECK(g_heardCount == 1);
    sb.Look(b, york, 1100 + StoryDrops::kSureMs, Hear, nullptr); sb.Look(b, york, 2000, Hear, nullptr);
    CHECK(g_heardCount == 2 && g_heard[1].gone && g_heard[1].item == 7);
    const int at = sa.Find(7, g_heard[1].at);
    CHECK(at == 1);
    sa.Taken(at, 2100);
    CHECK(sa.Find(7, g_heard[1].at) == -1);
    sa.Look(a, york, 2110, Hear, nullptr);
    a[1].item = -1;                           // the game clears it a little later
    sa.Look(a, york, 2120, Hear, nullptr); sa.Look(a, york, 3000, Hear, nullptr);
    CHECK(g_heardCount == 2);
    // gone with York far away, or with the whole place: nobody took it
    a[0].item = -1;
    sa.Look(a, far, 3010, Hear, nullptr); sa.Look(a, far, 4000, Hear, nullptr);
    CHECK(g_heardCount == 2);
    a[0] = {{5, 0, 5}, 9}; sa.Look(a, york, 4010, Hear, nullptr); a[0].item = -1; sa.Look(a, york, 4020, Hear, nullptr); sa.Begin(a); sa.Look(a, york, 5000, Hear, nullptr);
    CHECK(g_heardCount == 3 && !g_heard[2].gone);
    // a place in the table that is taken anew at once: both are told
    a[3] = {{1, 0, 1}, 4}; sa.Look(a, york, 5010, Hear, nullptr); a[3] = {{2, 0, 2}, 6}; sa.Look(a, york, 5020, Hear, nullptr); sa.Look(a, york, 6000, Hear, nullptr);
    CHECK(g_heardCount == 6 && g_heard[4].item == 6 && g_heard[5].item == 4 && g_heard[5].gone);
    g_heardCount = 0; sa.TellAll(Hear, nullptr); CHECK(g_heardCount == 1 && g_heard[0].item == 6);
    // room is left for what falls here
    for (int i = 0; i < 112; ++i) b[i] = {{(float)(i * 10), 0, 300}, 3};
    sb.Laid(b);
    const float spot[3] = {-50, 0, -50};
    CHECK(!sb.Wanted(3, spot, 9000));
}
// A thing on its way to a told place that this player moves meanwhile: his word goes out once it is let go.
bool g_holds = false;
void LetGoTests() {
    static uint8_t a[StoryObjects::kCount * 40];
    for (int i = 0; i < StoryObjects::kCount; ++i) memset(a + i * 40, 0xFF, 4);
    static StoryObjects o;
    o.Bind(a, Note, nullptr);
    o.HeldBy([](uint32_t) { return g_holds; });
    StoryMsg m = {};
    m.kind = kStObject; m.who = 1; m.a = 0x300; m.b = 0x00120304; m.c = StoryObjects::kPlaced; m.d = 0x42C80000;  // 100
    CHECK(o.Take(m)); m.a = 0x301; m.c = 0; m.d = 0x42C80000; CHECK(o.Take(m)); m.a = 0x302; m.c = m.d = 0; CHECK(o.Take(m));
    g_holds = true;
    g_toldCount = 0;
    const float x = 160.f;
    memcpy(a + 8, &x, 4);
    CHECK(o.Look(1000) == 0 && o.Look(3000) == 0);
    g_holds = false;
    CHECK(o.Look(3100) == 0 && o.Look(5000) == 0);  // nobody moved it any more: it would stay unsaid
    o.LetGo(m.b, 5000);
    CHECK(o.Look(5010) + o.Look(5000 + StoryObjects::kRestMs + 10) == 1 && g_toldCount > 0);
    CHECK(o.Look(9000) == 0);
}

int main() {
    KindTests();
    RetellTests();
    ObjectTests();
    LastWordTests();
    DropTests();
    LetGoTests();
    LinkTests();
    StateTests();
    if (g_failed) { printf("netstory: %d checks failed\n", g_failed); return 1; }
    printf("netstory: all checks passed\n");
    return 0;
}
