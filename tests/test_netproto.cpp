// Host test of src/netproto.h: the checks of what comes over the wire, the buffer that smooths the other player's movement, and
// the session itself: games that join, talk and leave over a pretend network, and what somebody hostile can send them.
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include "../tools/nettrail.h"
#include "netproto.h"

using namespace ufx;
using namespace ufx::net;

static int g_failed = 0;
#define CHECK(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); ++g_failed; } } while (0)
static bool Near(float a, float b, float eps = 0.01f) { return fabsf(a - b) <= eps; }

static NetPeerState At(float x, float z, float yaw = 0.f) {
    NetPeerState s = {};
    s.pos[0] = x;
    s.pos[2] = z;
    s.yaw = yaw;
    s.motion = -1;
    s.layerMotion = -1;
    s.clock = 0xFFFFFFFFu;
    s.weather = 0xFF;
    return s;
}

static uint32_t g_rng = 12345;
static uint32_t Rnd() { g_rng = g_rng * 1664525u + 1013904223u; return g_rng >> 8; }

// ---- helpers of the session tests -------------------------------------------------------------------------------------------------
static void U16(uint16_t* to, const char* from, int max) {
    int n = 0;
    for (; n < max - 1 && from[n]; ++n) to[n] = (unsigned char)from[n];
    to[n] = 0;
}
static bool Is(const uint16_t* text, const char* ascii) {
    int i = 0;
    for (; ascii[i]; ++i)
        if (text[i] != (unsigned char)ascii[i]) return false;
    return text[i] == 0;
}
// A text as a game may show it: ended within its room, and nothing in it that CleanText takes out.
static bool Shown(const uint16_t* text, int max) {
    int n = 0;
    while (n < max && text[n]) ++n;
    if (n >= max) return false;
    for (int i = 0; i < n; ++i)
        if (CleanChar(text[i]) != text[i]) return false;
    return n == 0 || (text[0] != ' ' && text[n - 1] != ' ');
}
// Every value of a state as the game's figure code gets it.
static void CheckState(const NetPeerState& s) {
    CHECK(s.suit >= 0 && s.suit < 41 && s.kind >= 0 && s.kind <= 3);
    CHECK(s.weapon == 0 || FigureItem(s.weapon));
    CHECK(s.motion == -1 || CharacterMotion(s.motion));
    CHECK(s.layerMotion == -1 || CharacterMotion(s.layerMotion));
    CHECK(s.layerMotion != -1 || !s.layerOn);
    CHECK(s.car >= 0 && s.car < 0x10000 && s.seat >= 0 && s.seat < kPassengerSeats && s.rideWith >= -1 && s.rideWith < kMaxPlayers);
    CHECK(s.passenger || (s.rideWith == -1 && s.seat == 0));
    for (int k = 0; k < 3; ++k) CHECK(fabsf(s.pos[k]) < 3.0e6f && fabsf(s.carPos[k]) < 3.0e6f && fabsf(s.carRot[k]) < 200.f);
    CHECK(fabsf(s.yaw) < 200.f && fabsf(s.carSpeed) <= 2000.f && fabsf(s.carSteer) <= 4.f);
    CHECK((s.carLamps & ~kCarLampBits) == 0);
    CHECK(s.clock == 0xFFFFFFFFu || s.clock < 86400u);
    CHECK(s.weather == 0xFF || (s.weather & 0x7F) < 16);
    CHECK(s.motionRate > 0.05f && s.motionRate < 5.f);
    CHECK(s.motionFrame == -1.f || (s.motionFrame >= 0.f && s.motionFrame < 65536.f));
    if (s.waistOn) {
        const float n2 = s.waist[0] * s.waist[0] + s.waist[1] * s.waist[1] + s.waist[2] * s.waist[2] + s.waist[3] * s.waist[3];
        CHECK(n2 > 0.8f && n2 < 1.25f);
    }
}

// A pretend network: what the sessions hand to their "sockets" waits here and is delivered in order.
struct Datagram {
    uint32_t fromIp, toIp;
    uint16_t fromPort, toPort;
    int size;
    unsigned char data[704];
};
static std::vector<Datagram> g_wire, g_sent;  // waiting; and every datagram ever sent (real ones for the hostile tests to bend)
static bool g_keep = true;                     // ... while this is set

struct Node {
    Session own{};
    Session* raw = nullptr;  // a session in memory that was only zeroed, as a global of the game's DLL is
    uint32_t ip = 0;
    uint16_t port = 0;
    bool on = false;
    NetPeerState mine = NetPeerState();
    uint16_t nick[16] = {0};
    std::vector<NetEvent> events;
    Session& S() { return raw ? *raw : own; }
    int Count(NetEvent::Kind kind, int who = -2) const {
        int n = 0;
        for (const NetEvent& e : events) n += e.kind == kind && (who == -2 || e.who == who) ? 1 : 0;
        return n;
    }
    const NetEvent* Last(NetEvent::Kind kind) const {
        for (size_t i = events.size(); i > 0; --i)
            if (events[i - 1].kind == kind) return &events[i - 1];
        return nullptr;
    }
};
static const int kNodes = 6;  // 0 = the server, 1..3 callers, 4 = a fourth caller, 5 = somebody who only asks for the list
static Node g_n[kNodes];
static uint32_t g_now = 100000;

static void NodeSend(void* ctx, const void* data, int size, uint32_t ip, uint16_t port) {
    const Node* n = (const Node*)ctx;
    Datagram d = {};
    d.fromIp = n->ip;
    d.fromPort = n->port;
    d.toIp = ip;
    d.toPort = port;
    CHECK(size > 0 && size <= (int)sizeof d.data);
    d.size = size <= (int)sizeof d.data ? size : (int)sizeof d.data;
    memcpy(d.data, data, (size_t)d.size);
    g_wire.push_back(d);
    if (g_keep) g_sent.push_back(d);
}
static void Drain(Node& n) {
    NetEvent e;
    while (n.S().Next(&e)) {
        // whatever a session tells its game is fit to be shown and to be used as an index
        CHECK(Shown(e.text, 96) && Shown(e.name, 24));
        if (e.kind != NetEvent::kInfo && e.kind != NetEvent::kOtherVersion && e.kind != NetEvent::kFull && e.kind != NetEvent::kClosed &&
            e.kind != NetEvent::kServerLost && e.kind != NetEvent::kNoAnswer && e.kind != NetEvent::kOut && e.kind != NetEvent::kRights &&
            e.kind != NetEvent::kFire && e.kind != NetEvent::kDaySet && e.kind != NetEvent::kSky && e.kind != NetEvent::kGather && (e.kind != NetEvent::kRace || e.a == NetEvent::kRaceDone))
            CHECK(e.who >= 0 && e.who < kMaxPlayers);
        n.events.push_back(e);
    }
}
static void Deliver() {
    for (int guard = 0; !g_wire.empty() && guard < 200000; ++guard) {
        const Datagram d = g_wire.front();
        g_wire.erase(g_wire.begin());
        for (Node& n : g_n)
            if (n.on && n.ip == d.toIp && n.port == d.toPort) {
                n.S().Receive(d.data, d.size, d.fromIp, d.fromPort, g_now, g_now);
                Drain(n);
            }
    }
    CHECK(g_wire.empty());
}
// One update of every game: its state goes out, time passes, everything on the wire arrives.
static void Round() {
    for (Node& n : g_n) {
        if (!n.on || n.S().mode() == Session::kIdle) continue;
        if (n.S().HaveTarget()) n.S().SendState(n.mine, n.nick, g_now, g_now);
        n.S().Tick(g_now);
        Drain(n);
    }
    Deliver();
}
static void Rounds(int count) {
    for (int r = 0; r < count; ++r, g_now += 50) {
        for (Node& n : g_n) n.mine.pos[0] += 1.f;
        Round();
    }
}
// A server and `callers` games that join it one after another; `zeroed`: the sessions live in memory that was only zeroed.
static void StartSession(int callers, bool zeroed = false) {
    g_wire.clear();
    g_sent.clear();
    g_keep = true;
    for (int i = 0; i < kNodes; ++i) {
        if (g_n[i].raw) free(g_n[i].raw);
        g_n[i] = Node();
        Node& n = g_n[i];
        if (zeroed) n.raw = (Session*)calloc(1, sizeof(Session));
        n.ip = 0x0A000001u + (uint32_t)i;
        n.port = (uint16_t)(47900 + i);
        n.on = true;
        n.mine = At(100.f * (float)i, 50.f);
        n.mine.zone[0] = 7;
        char name[16];
        if (i) snprintf(name, sizeof name, "Caller%d", i);
        else snprintf(name, sizeof name, "Host");
        U16(n.nick, name, 16);
        const uint32_t seed = 0xC0FFEE00u + (uint32_t)i;
        n.S().Seed(&seed, 4);
        n.S().Bind(NodeSend, &n);
    }
    uint16_t server[24];
    U16(server, "Greenvale", 24);
    g_n[0].S().Host(g_now);
    g_n[0].S().SetNames(server, g_n[0].nick);
    for (int r = 0; r < 30; ++r) {
        for (int c = 1; c <= callers; ++c)
            if (r == (c - 1) * 3) g_n[c].S().Join(g_n[0].ip, g_n[0].port, g_now);
        Rounds(1);
    }
}
// The newest datagram with that mark that one node sent to another (`who` given: the newest state of that player, since a
// server sends a caller its own states and those it passes on).
static Datagram LastSent(int from, int to, uint32_t mark, int who = -1) {
    for (size_t i = g_sent.size(); i > 0; --i) {
        const Datagram& d = g_sent[i - 1];
        uint32_t m;
        memcpy(&m, d.data, 4);
        if (m != mark || d.fromIp != g_n[from].ip || d.fromPort != g_n[from].port || d.toIp != g_n[to].ip || d.toPort != g_n[to].port) continue;
        if (who >= 0 && (d.size != (int)sizeof(WireState) || d.data[offsetof(WireState, who)] != who)) continue;
        return d;
    }
    CHECK(!"no such datagram was sent");
    return Datagram();
}
// A datagram put straight into a game's socket, whatever sender address it claims.
static void Inject(Node& to, const void* data, int size, uint32_t fromIp, uint16_t fromPort) {
    to.S().Receive(data, size, fromIp, fromPort, g_now, g_now);
    Drain(to);
    Deliver();
}
static int CountSent(size_t from, uint32_t mark) {
    int n = 0;
    for (size_t i = from; i < g_sent.size(); ++i) {
        uint32_t m;
        memcpy(&m, g_sent[i].data, 4);
        n += m == mark ? 1 : 0;
    }
    return n;
}

// ---- texts ------------------------------------------------------------------------------------------------------------------------
static void TextTests() {
    uint16_t t[32];
    U16(t, "York", 32);
    CHECK(CleanText(t, 32) == 4 && Is(t, "York"));
    // Ukrainian stays as it is
    const uint16_t uk[] = {0x0419, 0x043E, 0x0440, 0x043A, ' ', 0x0490, 0x0456, 0x0457, 0x0454, 0x02BC, 0};
    uint16_t copy[32];
    CHECK(CleanCopy(copy, uk, 32) == 10 && SameText(copy, uk));
    // a line break cannot get into a name (it would write a line of its own into every log)
    const uint16_t lines[] = {'A', '\n', 'B', '\r', '\t', 'C', 0x7F, 'D', 0x85, 'E', 0};
    CHECK(CleanCopy(t, lines, 32) == 9 && Is(t, "A B C D E"));
    // marks that turn a line round, and characters that draw nothing
    const uint16_t turned[] = {'a', 0x202E, 'b', 0x200B, 'c', 0x2066, 0x2069, 'd', 0xFEFF, 0x200F, 0};
    CHECK(CleanCopy(t, turned, 32) == 7 && Is(t, "a b c d"));
    // a name of nothing but blanks is no name
    const uint16_t blank[] = {' ', 0xA0, 0x3000, 0x2003, 0x3164, 0x115F, 0x200B, 0xAD, 0x2800, 0};
    CHECK(CleanCopy(t, blank, 32) == 0 && t[0] == 0);
    // halves of characters outside the font's reach, and the private range
    const uint16_t halves[] = {'x', 0xD83D, 0xDE00, 0xE000, 0xF8FF, 'y', 0xDC00, 0};
    CHECK(CleanCopy(t, halves, 32) == 7 && Is(t, "x????y?"));
    // marks on a letter: two deep, and none with nothing to sit on
    const uint16_t stacked[] = {'e', 0x301, 0x301, 0x301, 0x301, 0x301, 'f', 0x300, 0};
    const uint16_t stackedClean[] = {'e', 0x301, 0x301, 'f', 0x300, 0};
    CHECK(CleanCopy(t, stacked, 32) == 5 && SameText(t, stackedClean));
    const uint16_t alone[] = {0x301, 'a', ' ', 0x301, 'b', 0};
    CHECK(CleanCopy(t, alone, 32) == 3 && Is(t, "a b"));
    U16(t, "  a   b  ", 32);
    CHECK(CleanText(t, 32) == 3 && Is(t, "a b"));
    // not ended within its room: it is ended there
    uint16_t full[8];
    for (uint16_t& c : full) c = 'z';
    CHECK(CleanText(full, 8) == 7 && full[7] == 0);
    uint16_t guard[10];
    for (uint16_t& c : guard) c = 'z';
    CHECK(CleanCopy(guard, full, 4) == 3 && guard[3] == 0 && guard[4] == 'z');  // nothing past the room given
    uint16_t one[1] = {'q'};
    CHECK(CleanText(one, 1) == 0 && one[0] == 0 && CleanText(one, 0) == 0 && CleanCopy(one, full, 0) == 0);
    // every 16-bit value: what stays can be shown, and cleaning what is clean changes nothing
    for (uint32_t c = 1; c < 0x10000u; ++c) {
        uint16_t s[4] = {'a', (uint16_t)c, 'b', 0};
        const int n = CleanText(s, 4);
        CHECK(n >= 2 && n <= 3 && Shown(s, 4));
        const uint16_t k = CleanChar((uint16_t)c);
        CHECK(CleanChar(k) == k && k >= 0x20 && !(k >= 0x7F && k <= 0xA0) && !(k >= 0xD800 && k <= 0xF8FF));
    }
    for (int round = 0; round < 20000; ++round) {
        uint16_t s[24], again[24];
        for (uint16_t& c : s) c = (uint16_t)(Rnd() % 5 == 0 ? Rnd() : Rnd() % 4 == 0 ? ' ' : 0x300 + Rnd() % 0x180);
        CleanText(s, 24);
        CHECK(Shown(s, 24));
        memcpy(again, s, sizeof s);
        CleanText(again, 24);
        CHECK(SameText(s, again));
    }
}

// ---- keys, numbers nobody can guess, budgets ---------------------------------------------------------------------------------------
static void KeyTests() {
    // SipHash-2-4 against its reference vectors: the key 00..0f, the messages "", 00, 00 01, ... (the first sixteen are the
    // reference code's own table; all were computed again by an implementation written apart from this one)
    static const uint64_t kVectors[24] = {
        0x726FDB47DD0E0E31ull, 0x74F839C593DC67FDull, 0x0D6C8009D9A94F5Aull, 0x85676696D7FB7E2Dull, 0xCF2794E0277187B7ull, 0x18765564CD99A68Dull,
        0xCBC9466E58FEE3CEull, 0xAB0200F58B01D137ull, 0x93F5F5799A932462ull, 0x9E0082DF0BA9E4B0ull, 0x7A5DBBC594DDB9F3ull, 0xF4B32F46226BADA7ull,
        0x751E8FBC860EE5FBull, 0x14EA5627C0843D90ull, 0xF723CA908E7AF2EEull, 0xA129CA6149BE45E5ull, 0x3F2ACC7F57C29BDBull, 0x699AE9F52CBE4794ull,
        0x4BC1B3F0968DD39Cull, 0xBB6DC91DA77961BDull, 0xBED65CF21AA2EE98ull, 0xD0F2CBB02E3B67C7ull, 0x93536795E3A33E88ull, 0xA80C038CCD5CCEC8ull,
    };
    uint8_t key[16], message[24];
    for (int i = 0; i < 16; ++i) key[i] = (uint8_t)i;
    for (int i = 0; i < 24; ++i) message[i] = (uint8_t)i;
    for (int n = 0; n < 24; ++n) CHECK(SipHash(key, message, n) == kVectors[n]);
    key[3] ^= 1;  // another key, another hash
    CHECK(SipHash(key, message, 15) != kVectors[15]);

    // numbers from the mixer: no two alike, never the 0 that means "no key", and another seed gives other numbers
    Mixer a, b, c;
    CHECK(!a.Seeded());
    a.Add("one", 3);
    b.Add("one", 3);
    c.Add("two", 3);
    CHECK(a.Seeded());
    uint32_t seen[512];
    int same = 0, zero = 0, likeC = 0;
    for (int i = 0; i < 512; ++i) {
        seen[i] = a.NonZero();
        zero += seen[i] ? 0 : 1;
        CHECK(seen[i] == b.NonZero());  // the same seed: the same numbers (so the tests can be repeated)
        likeC += seen[i] == c.NonZero() ? 1 : 0;
        for (int k = 0; k < i; ++k) same += seen[k] == seen[i] ? 1 : 0;
    }
    CHECK(!same && !zero && !likeC);
    a.Add("more", 4);  // more bytes from the system change everything after them
    CHECK(a.NonZero() != b.NonZero());

    // a budget: five at once, then two a second
    Meter m;
    int got = 0;
    for (int i = 0; i < 20; ++i) got += m.Take(1000, 2000, 5) ? 1 : 0;
    CHECK(got == 5);
    CHECK(!m.Take(1400, 2000, 5) && m.Take(1500, 2000, 5) && !m.Take(1501, 2000, 5));
    got = 0;
    for (uint32_t now = 2000; now < 12000; now += 10) got += m.Take(now, 2000, 5) ? 1 : 0;
    CHECK(got >= 20 && got <= 21);  // ten seconds at two a second
    got = 0;
    for (int i = 0; i < 20; ++i) got += m.Take(999999, 2000, 5) ? 1 : 0;  // a long rest fills it, but not past the burst
    CHECK(got == 5);
    got = 0;
    for (int i = 0; i < 20; ++i) got += m.Take(5, 2000, 5) ? 1 : 0;  // a clock that stepped back is a long time too, no more
    CHECK(got == 5);
    Meter slow;  // less than one a second
    got = 0;
    for (uint32_t now = 0; now < 20000; now += 50) got += slow.Take(now, 500, 1) ? 1 : 0;
    CHECK(got >= 10 && got <= 11);
    Meter zeroed = Meter();  // as it lies in memory that was only zeroed
    CHECK(zeroed.Take(77, 1000, 3) && zeroed.Take(77, 1000, 3) && zeroed.Take(77, 1000, 3) && !zeroed.Take(77, 1000, 3));
}

// ---- changes that make the receiving game work: a budget for each player ---------------------------------------------------------
static WireState Sent(const NetPeerState& s, uint32_t seq, uint32_t time) {
    WireState w = {};
    ToWire(s, &w);
    w.seq = seq;
    w.time = time;
    w.nick[0] = 'P';
    return w;
}
static void ChangeTests() {
    static PeerView v;
    v.Reset();
    uint32_t now = 500000, seq = 0;
    NetPeerState s = At(0.f, 0.f);
    s.zone[0] = 7;
    // an ordinary evening: he walks, gets into a car, drives, gets out, changes his suit, goes through a door, every few seconds
    for (int step = 0; step < 20 * 60 * 5; ++step, now += 50) {  // five minutes
        s.pos[0] += 0.5f;
        s.carPos[0] = s.pos[0];
        const int second = step / 20;
        if (step % 20 == 0) {
            if (second % 11 == 3) { s.inCar = true; s.car = 7; }
            if (second % 11 == 8) { s.inCar = false; s.car = 0; }
            if (second % 30 == 15) s.suit = (s.suit + 1) % 10;
            if (second % 23 == 9) s.zone[0] = s.zone[0] == 7 ? 9u : 7u;
            if (second % 40 == 20) s.weapon = s.weapon ? 0 : 0x16;
        }
        CHECK(v.Take(Sent(s, ++seq, now), now, now, true) != PeerView::kOld);
        CHECK(!v.Muted(now));
    }
    // a game that sends another suit in every state: ten changes pass, then he is not shown for ten seconds
    int shown = 0;
    uint32_t mutedAt = 0;
    for (int step = 0; step < 40; ++step, now += 50) {
        s.suit = step % 2 ? 3 : 4;
        v.Take(Sent(s, ++seq, now), now, now, true);
        if (!v.Muted(now)) ++shown;
        else if (!mutedAt) mutedAt = now;
    }
    CHECK(shown >= 8 && shown <= 12 && mutedAt && v.mutedSeconds == 10 && v.heard);
    CHECK(v.Muted(mutedAt + 9900) && !v.Muted(mutedAt + 10000));
    // he keeps it up: thirty seconds the second time, a minute the third and every time after
    for (int stage = 0; stage < 3; ++stage) {
        now = v.mutedUntil + 50;
        mutedAt = 0;
        for (int step = 0; step < 60 && !mutedAt; ++step, now += 50) {
            s.suit = step % 2 ? 3 : 4;
            v.Take(Sent(s, ++seq, now), now, now, true);
            if (v.Muted(now)) mutedAt = now;
        }
        CHECK(mutedAt && v.mutedSeconds == (stage == 0 ? 30u : 60u));
    }
    // five quiet minutes later it starts from ten seconds again
    now = v.mutedUntil + 301000;
    s.suit = 5;
    v.Take(Sent(s, ++seq, now), now, now, true);
    mutedAt = 0;
    for (int step = 0; step < 60 && !mutedAt; ++step, now += 50) {
        s.suit = step % 2 ? 3 : 4;
        v.Take(Sent(s, ++seq, now), now, now, true);
        if (v.Muted(now)) mutedAt = now;
    }
    CHECK(mutedAt && v.mutedSeconds == 10);
    // each kind of change is counted, and what is no change is not
    NetPeerState a = At(0.f, 0.f), b = a;
    CHECK(PeerView::Changes(a, b) == 0);
    b.pos[0] = 30.f;
    b.yaw = 2.f;
    b.motion = 0x2421;
    b.weapon = 5;
    b.kind = 2;
    b.shots = 9;
    CHECK(PeerView::Changes(a, b) == 0);  // walking, turning, another motion, another weapon, a shot
    b.pos[0] = 50.f;
    CHECK(PeerView::Changes(a, b) == 1);  // a jump
    b = a; b.suit = 2;
    CHECK(PeerView::Changes(a, b) == 1);
    b = a; b.inCar = true; b.car = 7; b.carPos[0] = 900.f;
    CHECK(PeerView::Changes(a, b) == 1);  // into a car (where the car stands is not a jump of his)
    NetPeerState c = b;
    c.car = 8;
    CHECK(PeerView::Changes(b, c) == 1);
    c = b; c.carPos[0] = 1000.f;
    CHECK(PeerView::Changes(b, c) == 0);
    c.carPos[0] = 1100.f;
    CHECK(PeerView::Changes(b, c) == 1);
    b = a; b.passenger = true; b.rideWith = 1;
    CHECK(PeerView::Changes(a, b) == 1);
    c = b; c.seat = 1;
    CHECK(PeerView::Changes(b, c) == 1);
    b = a; b.zone[2] = 5; b.pos[0] = 5000.f;
    CHECK(PeerView::Changes(a, b) == 1);  // another place: one change, however far
}

// ---- sessions ---------------------------------------------------------------------------------------------------------------------
static void SessionTests() {
    for (int pass = 0; pass < 2; ++pass) {
        // (the second pass: the same in memory that was only zeroed, as the game's DLL has it)
        StartSession(3, pass == 1);
        Node& host = g_n[0];
        CHECK(host.S().mode() == Session::kHost && host.S().me() == 0 && host.S().roster().Count() == 4 && host.S().roster().Present() == 15);
        CHECK(host.Count(NetEvent::kHeard) == 3 && host.Count(NetEvent::kHeard, 1) == 1 && host.Count(NetEvent::kHeard, 2) == 1 && host.Count(NetEvent::kHeard, 3) == 1);
        for (int c = 1; c <= 3; ++c) {
            Node& n = g_n[c];
            CHECK(n.S().mode() == Session::kClient && n.S().me() == c && n.Count(NetEvent::kNumber) == 1 && n.Count(NetEvent::kNumber, c) == 1);
            CHECK(n.Count(NetEvent::kHeard) == 3 && n.Count(NetEvent::kHeard, 0) == 1 && n.Count(NetEvent::kHeard, c) == 0);
            CHECK(Is(n.S().View(0).nick, "Host") && n.S().View(0).ping == 0 && host.S().View(c).ping == 0);
            char name[16];
            snprintf(name, sizeof name, "Caller%d", c);
            CHECK(Is(host.S().View(c).nick, name) && host.S().Heard(c) && !n.S().Heard(c));
            for (int other = 1; other <= 3; ++other) {
                if (other == c) continue;
                snprintf(name, sizeof name, "Caller%d", other);
                const PeerView& v = n.S().View(other);
                CHECK(v.heard && Is(v.nick, name) && v.ping == -1);  // a ping is measured on a direct link only
                NetPeerState got = {};
                CHECK(v.snaps.Sample(g_now - 50, 0, &got) && Near(got.pos[0], g_n[other].mine.pos[0], 1.5f) && got.zone[0] == 7);
            }
            const NetEvent* heard = n.Last(NetEvent::kHeard);
            CHECK(heard && heard->ip == host.ip && heard->port == host.port);
        }
        for (Node& n : g_n)
            CHECK(!n.Count(NetEvent::kFull) && !n.Count(NetEvent::kClosed) && !n.Count(NetEvent::kOtherVersion) && !n.Count(NetEvent::kFlood) && !n.Count(NetEvent::kMuted) &&
                  !n.Count(NetEvent::kGone) && !n.Count(NetEvent::kNoAnswer) && !n.Count(NetEvent::kServerLost) && !n.Count(NetEvent::kRestarted));
        // the key took one answer of the server for each caller (nothing is lost on this network)
        CHECK(CountSent(0, kKeyMark) == 3);
        // every state on the wire carries both keys, none of them 0, and the two directions use different ones
        const Datagram up = LastSent(1, 0, kStateMark), down = LastSent(0, 1, kStateMark);
        WireState wu, wd;
        memcpy(&wu, up.data, sizeof wu);
        memcpy(&wd, down.data, sizeof wd);
        CHECK(up.size == (int)sizeof wu && wu.key && wu.give && wd.key == wu.give && wd.give == wu.key && wu.key != wu.give);
        // each caller has its own key of the server
        WireState w2;
        memcpy(&w2, LastSent(2, 0, kStateMark).data, sizeof w2);
        CHECK(w2.key != wu.key && w2.give != wu.give);

        // ---- chat: a line is shown once, under the number of who said it
        uint16_t line[96];
        U16(line, "hello there", 96);
        CHECK(host.Count(NetEvent::kChat) == 0 && g_n[2].S().Say(line, g_now));
        Rounds(25);  // (six copies, 150 ms apart)
        CHECK(host.Count(NetEvent::kChat) == 1 && g_n[1].Count(NetEvent::kChat) == 1 && g_n[3].Count(NetEvent::kChat) == 1 && g_n[2].Count(NetEvent::kChat) == 0);
        for (int c = 0; c <= 3; ++c) {
            if (c == 2) continue;
            const NetEvent* e = g_n[c].Last(NetEvent::kChat);
            CHECK(e && e->who == 2 && Is(e->text, "hello there") && Is(e->name, "Caller2"));
        }
        U16(line, "the server speaks", 96);
        CHECK(host.S().Say(line, g_now));
        Rounds(25);
        CHECK(host.Count(NetEvent::kChat) == 1);
        for (int c = 1; c <= 3; ++c) {
            const NetEvent* e = g_n[c].Last(NetEvent::kChat);
            CHECK(g_n[c].Count(NetEvent::kChat) == (c == 2 ? 1 : 2) && e && e->who == 0 && Is(e->text, "the server speaks") && Is(e->name, "Host"));
        }
        const uint16_t nothing[] = {' ', 0x200B, '\n', 0};
        CHECK(!host.S().Say(nothing, g_now));  // nothing left of it: nothing goes out
        size_t mark = g_sent.size();
        Rounds(8);
        CHECK(CountSent(mark, kChatMark) == 0);

        // ---- a fourth caller: the server is full, his game is told so and is in no session any more
        g_n[4].S().Join(host.ip, host.port, g_now);
        Rounds(6);
        CHECK(g_n[4].Count(NetEvent::kFull) == 1 && g_n[4].S().mode() == Session::kIdle && host.S().roster().Count() == 4);
        CHECK(!g_n[4].Count(NetEvent::kHeard) && !host.Count(NetEvent::kGone));

        // ---- a caller says goodbye: the others are told once, his place is free, the fourth can come in
        g_n[3].S().Leave(g_now);
        Rounds(4);
        CHECK(host.Count(NetEvent::kGone, 3) == 1 && host.Last(NetEvent::kGone)->a == NetEvent::kLeft && Is(host.Last(NetEvent::kGone)->name, "Caller3"));
        CHECK(g_n[1].Count(NetEvent::kGone, 3) == 1 && g_n[1].Last(NetEvent::kGone)->a == NetEvent::kNotNamed && g_n[2].Count(NetEvent::kGone, 3) == 1);
        CHECK(host.S().roster().Count() == 3 && !g_n[1].S().View(3).heard && g_n[3].S().mode() == Session::kIdle);
        g_n[4].S().Join(host.ip, host.port, g_now);
        Rounds(6);
        CHECK(g_n[4].S().me() == 3 && host.Count(NetEvent::kHeard, 3) == 2 && g_n[1].S().View(3).heard && Is(g_n[1].S().View(3).nick, "Caller4"));

        // ---- a caller's game is started again on the same port: the same place, a new key, told as "started again"
        g_n[1].on = false;
        g_now += 2000;
        g_n[1].on = true;
        g_n[1].events.clear();
        g_n[1].S().Join(host.ip, host.port, g_now);
        mark = g_sent.size();
        Rounds(10);
        CHECK(host.Count(NetEvent::kRestarted, 1) == 1 && host.Count(NetEvent::kHeard, 1) == 1 && host.Count(NetEvent::kGone, 1) == 0 && host.S().roster().Count() == 4);
        CHECK(g_n[1].S().me() == 1 && g_n[1].Count(NetEvent::kHeard) == 3 && g_n[2].Count(NetEvent::kRestarted, 1) == 1 && CountSent(mark, kKeyMark) == 1);

        // ---- his router gives the route another port: taken as the same player once the old port has been silent a second
        g_n[2].port = 50123;
        Rounds(30);
        CHECK(host.Count(NetEvent::kMoved, 2) == 1 && host.Last(NetEvent::kMoved)->a == 50123 && host.Last(NetEvent::kMoved)->b == 47902);
        CHECK(g_n[2].S().me() == 2 && g_n[2].Count(NetEvent::kNumber) == 1 && host.S().roster().Count() == 4 && !g_n[2].Count(NetEvent::kFull));
        uint32_t ip = 0;
        uint16_t port = 0;
        CHECK(host.S().SeatAddress(2, &ip, &port) && ip == g_n[2].ip && port == 50123 && !host.S().SeatAddress(0, &ip, &port));
        Rounds(110);  // (the others go on hearing him, and he them)
        CHECK(g_n[1].S().View(2).heard && g_n[2].S().View(1).heard && g_n[2].S().View(0).heard && !host.Count(NetEvent::kGone, 2));

        // ---- a caller falls silent: after five seconds his place is free and the others are told
        g_n[4].on = false;
        Rounds(110);
        CHECK(host.Count(NetEvent::kGone, 3) == 2 && host.Last(NetEvent::kGone)->a == NetEvent::kSilent && host.S().roster().Count() == 3 && !g_n[1].S().View(3).heard);

        // ---- the server closes: every caller is told once; it opens again (a new secret): they are back without doing anything
        for (int c = 1; c <= 2; ++c) g_n[c].events.clear();
        host.S().Leave(g_now);
        Rounds(2);
        CHECK(host.S().mode() == Session::kIdle);
        for (int c = 1; c <= 2; ++c) CHECK(g_n[c].Count(NetEvent::kClosed) == 1 && !g_n[c].S().AnyHeard() && g_n[c].S().mode() == Session::kClient);
        Rounds(130);  // nothing answers for six seconds and more: no second notice for a server that said goodbye
        for (int c = 1; c <= 2; ++c) CHECK(g_n[c].Count(NetEvent::kServerLost) == 0 && g_n[c].Count(NetEvent::kNoAnswer) == 0);
        uint16_t server[24];
        U16(server, "Greenvale", 24);
        host.events.clear();
        host.S().Host(g_now);
        host.S().SetNames(server, host.nick);
        Rounds(12);
        CHECK(host.S().roster().Count() == 3 && host.Count(NetEvent::kHeard) == 2);
        for (int c = 1; c <= 2; ++c) CHECK(g_n[c].S().View(0).heard && g_n[c].Count(NetEvent::kHeard, 0) == 1 && g_n[c].S().View(3 - c).heard);

        // ---- the server vanishes without a word: told after five seconds
        host.on = false;
        Rounds(110);
        for (int c = 1; c <= 2; ++c) CHECK(g_n[c].Count(NetEvent::kServerLost) == 1 && g_n[c].Count(NetEvent::kStoryLost) >= 1 && !g_n[c].S().AnyHeard());
        host.on = true;
    }

    // ---- a server that never answers: told once, after six seconds
    StartSession(0);
    g_n[1].S().Join(0x0A0000F0u, 47900, g_now);  // nobody is there
    Rounds(110);
    CHECK(g_n[1].Count(NetEvent::kNoAnswer) == 0);
    Rounds(20);
    CHECK(g_n[1].Count(NetEvent::kNoAnswer) == 1);
    Rounds(200);
    CHECK(g_n[1].Count(NetEvent::kNoAnswer) == 1 && g_n[1].S().mode() == Session::kClient);

    // ---- the list of servers
    StartSession(2);
    {
        Node& asker = g_n[5];
        WireQuery q;
        asker.S().Ask(g_now, &q);
        CHECK(q.mark == kQueryMark && q.version == kVersion && q.nonce != 0);
        NodeSend(&asker, &q, sizeof q, g_n[0].ip, g_n[0].port);
        Deliver();
        const NetEvent* e = asker.Last(NetEvent::kInfo);
        CHECK(asker.Count(NetEvent::kInfo) == 1 && e && e->ip == g_n[0].ip && e->port == g_n[0].port && e->a == 3 && Is(e->name, "Greenvale") && Is(e->text, "Host"));
        // an answer that does not repeat the question's number, and one that comes after three seconds, are not taken
        WireInfo info;
        memcpy(&info, LastSent(0, 5, kInfoMark).data, sizeof info);
        WireInfo wrong = info;
        wrong.nonce ^= 1;
        Inject(asker, &wrong, sizeof wrong, g_n[0].ip, g_n[0].port);
        CHECK(asker.Count(NetEvent::kInfo) == 1);
        Inject(asker, &info, sizeof info, 0x0B000009u, 47900);  // the right number from wherever: one more server of the list
        CHECK(asker.Count(NetEvent::kInfo) == 2);
        g_now += 3100;
        Inject(asker, &info, sizeof info, g_n[0].ip, g_n[0].port);
        CHECK(asker.Count(NetEvent::kInfo) == 2);
        // the next question has another number: the old answer does not fit it
        WireQuery q2;
        asker.S().Ask(g_now, &q2);
        CHECK(q2.nonce != q.nonce);
        Inject(asker, &info, sizeof info, g_n[0].ip, g_n[0].port);
        CHECK(asker.Count(NetEvent::kInfo) == 2);
        // a name full of tricks comes out clean, a number of players that cannot be is 1
        WireInfo odd = info;
        odd.nonce = q2.nonce;
        odd.players = 900;
        const uint16_t trick[] = {'G', '\n', 0x202E, 'x', 0};
        memcpy(odd.name, trick, sizeof trick);
        for (int i = 0; i < 16; ++i) odd.nick[i] = 'n';  // not ended
        Inject(asker, &odd, sizeof odd, g_n[0].ip, g_n[0].port);
        e = asker.Last(NetEvent::kInfo);
        CHECK(asker.Count(NetEvent::kInfo) == 3 && e->a == 1 && Is(e->name, "G x") && Is(e->text, "nnnnnnnnnnnnnnn"));
        // a hundred questions in one moment: eight answers
        const size_t mark = g_sent.size();
        for (int i = 0; i < 100; ++i) Inject(g_n[0], &q2, sizeof q2, 0x0B000000u + (uint32_t)i, 4000);
        CHECK(CountSent(mark, kInfoMark) == 8);
        // only a server answers
        const size_t mark2 = g_sent.size();
        Inject(g_n[1], &q2, sizeof q2, 0x0B000001u, 4000);
        Inject(asker, &q2, sizeof q2, 0x0B000001u, 4000);
        CHECK(g_sent.size() == mark2);
    }

    // ---- another version of the protocol: told once a minute, whatever the datagram's size
    StartSession(1);
    {
        WireState old = {};
        old.mark = kStateMark;
        old.version = kVersion - 1;
        for (int i = 0; i < 5; ++i) Inject(g_n[0], &old, 184, 0x0B000001u, 4000);
        CHECK(g_n[0].Count(NetEvent::kOtherVersion) == 1 && g_n[0].Last(NetEvent::kOtherVersion)->a == kVersion - 1 && g_n[0].S().roster().Count() == 2);
        g_now += 61000;
        Inject(g_n[0], &old, 184, 0x0B000001u, 4000);
        CHECK(g_n[0].Count(NetEvent::kOtherVersion) == 2);
        // a caller hears of it only from its own server's address
        Inject(g_n[1], &old, 184, 0x0B000001u, 4000);
        CHECK(g_n[1].Count(NetEvent::kOtherVersion) == 0);
        Inject(g_n[1], &old, 184, g_n[0].ip, g_n[0].port);
        CHECK(g_n[1].Count(NetEvent::kOtherVersion) == 1);
        // the list's question and answer of another version are simply not for this one
        old.mark = kQueryMark;
        g_now += 61000;
        Inject(g_n[0], &old, 8, 0x0B000001u, 4000);
        CHECK(g_n[0].Count(NetEvent::kOtherVersion) == 2);
    }
}

// ---- what somebody hostile can send ----------------------------------------------------------------------------------------------
static void HostileTests() {
    const uint32_t stranger = 0x0B000001u;
    // ---- a state from an address that never got the server's key is not taken, whatever key it carries
    StartSession(2);
    {
        Node& host = g_n[0];
        WireState real;
        memcpy(&real, LastSent(1, 0, kStateMark).data, sizeof real);
        const WireState blank = Sent(At(5.f, 5.f), 1, 1000);  // no key at all
        const WireState* tries[2] = {&real, &blank};           // ... and a key that is another address's
        for (const WireState* w : tries) {
            const uint32_t sentBefore = host.S().Sent();
            const size_t mark = g_sent.size();
            Inject(host, w, sizeof *w, stranger, 1234);
            CHECK(host.S().roster().Count() == 3 && host.S().roster().Find(stranger, 1234) == 0 && !host.Count(NetEvent::kHeard, 3));
            // the only answer is the key for that address: one datagram, an eighth of the state's weight
            CHECK(g_sent.size() == mark + 1 && g_sent.back().size == (int)sizeof(WireKey) && g_sent.back().toIp == stranger && g_sent.back().toPort == 1234);
            CHECK(host.S().Sent() - sentBefore == sizeof(WireKey));
            WireKey k;
            memcpy(&k, g_sent.back().data, sizeof k);
            CHECK(k.mark == kKeyMark && k.key == w->give && k.give != 0 && k.give != real.key);
        }
        // the key is that address's alone: the same address gets the same key, the next port another
        WireKey k1, k2, k3;
        Inject(host, &blank, sizeof blank, stranger, 1234);
        memcpy(&k1, g_sent.back().data, sizeof k1);
        Inject(host, &blank, sizeof blank, stranger, 1234);
        memcpy(&k2, g_sent.back().data, sizeof k2);
        Inject(host, &blank, sizeof blank, stranger, 1235);
        memcpy(&k3, g_sent.back().data, sizeof k3);
        CHECK(k1.give == k2.give && k1.give != k3.give);
        // with it the stranger is a caller like any other: the server is open to whoever can receive at his address
        WireState join = blank;
        join.key = k1.give;
        join.give = 777;
        Inject(host, &join, sizeof join, stranger, 1234);
        CHECK(host.S().roster().Find(stranger, 1234) == 3 && host.Count(NetEvent::kHeard, 3) == 1);

        // ---- somebody who knows a caller's address but not his key speaks in his name: nothing of it is used
        const uint32_t seqBefore = host.S().View(1).seq;
        WireState forged = real;
        forged.key ^= 0x5A5A5A5Au;
        forged.seq += 100000;  // (taken, this would shut the real player's states out as "old")
        forged.pos[0] = 99999.f;
        for (int i = 0; i < 50; ++i) Inject(host, &forged, sizeof forged, g_n[1].ip, g_n[1].port);
        CHECK(host.S().View(1).seq == seqBefore);
        forged.key = 0;
        Inject(host, &forged, sizeof forged, g_n[1].ip, g_n[1].port);
        CHECK(host.S().View(1).seq == seqBefore);
        Rounds(4);
        NetPeerState at = {};
        CHECK(host.S().View(1).seq > seqBefore && host.S().View(1).seq < seqBefore + 10 && host.S().View(1).snaps.Sample(g_now - 50, 0, &at) && at.pos[0] < 1000.f);
        // a goodbye in his name, a chat line in his name
        WireBye bye = {kByeMark, kVersion, kByeLeft, real.key ^ 1u, 0};
        Inject(host, &bye, sizeof bye, g_n[1].ip, g_n[1].port);
        bye.key = 0;
        Inject(host, &bye, sizeof bye, g_n[1].ip, g_n[1].port);
        WireChat chat = {};
        chat.mark = kChatMark;
        chat.version = kVersion;
        chat.id = 4242;
        chat.key = real.key ^ 1u;
        U16(chat.text, "not me", 96);
        Inject(host, &chat, sizeof chat, g_n[1].ip, g_n[1].port);
        CHECK(host.S().roster().Used(1) && !host.Count(NetEvent::kGone) && !host.Count(NetEvent::kChat) && !g_n[2].Count(NetEvent::kChat));
        // ... and the same towards a caller, in the server's name: a goodbye, "the server is full", a state, a key
        Node& caller = g_n[1];
        WireState down;
        memcpy(&down, LastSent(0, 1, kStateMark, 0).data, sizeof down);
        WireBye closed = {kByeMark, kVersion, kByeLeft, down.key ^ 1u, 0};
        Inject(caller, &closed, sizeof closed, host.ip, host.port);
        closed.reason = kByeFull;
        Inject(caller, &closed, sizeof closed, host.ip, host.port);
        WireState lie = down;
        lie.key ^= 1u;
        lie.seq += 100000;
        lie.you = 3;
        const uint32_t serverSeq = caller.S().View(0).seq;
        Inject(caller, &lie, sizeof lie, host.ip, host.port);
        WireKey key = {kKeyMark, kVersion, 0, down.key ^ 1u, 12345, {0, 0}};
        Inject(caller, &key, sizeof key, host.ip, host.port);
        CHECK(caller.S().mode() == Session::kClient && caller.S().me() == 1 && caller.S().View(0).heard && caller.S().View(0).seq == serverSeq);
        CHECK(!caller.Count(NetEvent::kClosed) && !caller.Count(NetEvent::kFull) && caller.Count(NetEvent::kNumber) == 1);
        Rounds(4);
        CHECK(host.S().View(1).heard && caller.S().View(0).seq > serverSeq);  // (the made-up key did not replace the real one)
        // the right key from another address than the server's is nothing either
        Inject(caller, &down, sizeof down, stranger, host.port);
        closed.key = down.key;
        closed.reason = kByeLeft;
        Inject(caller, &closed, sizeof closed, stranger, host.port);
        CHECK(!caller.Count(NetEvent::kClosed) && caller.S().View(0).heard);
        // What is not guarded: whoever can read the traffic has the keys. With them a goodbye is a goodbye.
        Inject(caller, &closed, sizeof closed, host.ip, host.port);
        CHECK(caller.Count(NetEvent::kClosed) == 1);
    }

    // ---- a place cannot be taken over from another port without the key of that port
    StartSession(3);
    {
        Node& host = g_n[0];
        WireState real;
        memcpy(&real, LastSent(2, 0, kStateMark).data, sizeof real);
        g_n[2].on = false;  // his game hangs for two seconds
        Rounds(40);
        const size_t mark = g_sent.size();
        WireState forged = real;
        forged.seq += 50;
        Inject(host, &forged, sizeof forged, g_n[2].ip, 51000);  // his address, another port, the key of his old port
        uint32_t ip = 0;
        uint16_t port = 0;
        CHECK(host.S().roster().Find(g_n[2].ip, 51000) == 0 && host.S().SeatAddress(2, &ip, &port) && port == g_n[2].port && !host.Count(NetEvent::kMoved));
        CHECK(CountSent(mark, kKeyMark) == 1);
        g_n[2].on = true;
        Rounds(4);
        CHECK(host.S().View(2).heard && !host.Count(NetEvent::kGone));
    }

    // ---- "the server is full" is taken only with the caller's own key, and only before he is let in
    StartSession(0);
    {
        Node& caller = g_n[1];
        g_n[0].on = false;  // (the server's answers are written by hand here)
        caller.S().Join(g_n[0].ip, g_n[0].port, g_now);
        Rounds(2);
        WireState hello;
        memcpy(&hello, LastSent(1, 0, kStateMark).data, sizeof hello);
        CHECK(hello.key == 0 && hello.give != 0);
        WireBye full = {kByeMark, kVersion, kByeFull, hello.give ^ 1u, 0};
        Inject(caller, &full, sizeof full, g_n[0].ip, g_n[0].port);
        full.key = hello.give;
        Inject(caller, &full, sizeof full, stranger, 47900);
        CHECK(caller.S().mode() == Session::kClient && !caller.Count(NetEvent::kFull));
        Inject(caller, &full, sizeof full, g_n[0].ip, g_n[0].port);
        CHECK(caller.S().mode() == Session::kIdle && caller.Count(NetEvent::kFull) == 1);
    }

    // ---- chat: a line cannot pretend to be somebody else's, cannot carry tricks, and cannot come in floods
    StartSession(3);
    {
        Node& host = g_n[0];
        uint16_t line[96];
        U16(line, "x", 96);
        g_n[2].S().Say(line, g_now);
        Rounds(25);
        WireChat real;
        memcpy(&real, LastSent(2, 0, kChatMark).data, sizeof real);
        for (Node& n : g_n) n.events.clear();
        // caller 2 writes "I am the server" into the datagram: everybody still sees player 2
        WireChat lie = real;
        lie.who = 0;
        lie.id = 5001;
        U16(lie.text, "trust me", 96);
        Inject(host, &lie, sizeof lie, g_n[2].ip, g_n[2].port);
        CHECK(host.Count(NetEvent::kChat) == 1 && host.Last(NetEvent::kChat)->who == 2);
        for (int c = 1; c <= 3; c += 2) {
            const NetEvent* e = g_n[c].Last(NetEvent::kChat);
            CHECK(g_n[c].Count(NetEvent::kChat) == 1 && e->who == 2 && Is(e->name, "Caller2") && Is(e->text, "trust me"));
        }
        CHECK(g_n[2].Count(NetEvent::kChat) == 0);
        // a line with a line break, a direction mark and no end: clean at the server, clean on the wire to the others
        WireChat dirty = real;
        dirty.id = 5002;
        for (int i = 0; i < 96; ++i) dirty.text[i] = (uint16_t)(i % 7 == 3 ? '\n' : i % 11 == 5 ? 0x202E : 'a' + i % 26);
        const size_t mark = g_sent.size();
        Inject(host, &dirty, sizeof dirty, g_n[2].ip, g_n[2].port);
        CHECK(host.Count(NetEvent::kChat) == 2 && Shown(host.Last(NetEvent::kChat)->text, 96));
        int relayed = 0;
        for (size_t i = mark; i < g_sent.size(); ++i) {
            WireChat c;
            if (g_sent[i].size != (int)sizeof c) continue;
            memcpy(&c, g_sent[i].data, sizeof c);
            if (c.mark != kChatMark) continue;
            ++relayed;
            CHECK(Shown(c.text, 96) && c.who == 2 && c.key != real.key);
        }
        CHECK(relayed == 2);
        // the same line again (it is sent six times): shown once, passed on each time
        Inject(host, &dirty, sizeof dirty, g_n[2].ip, g_n[2].port);
        CHECK(host.Count(NetEvent::kChat) == 2 && g_n[1].Count(NetEvent::kChat) == 2);
        // sixty different lines in one moment: five are shown anywhere, and the server passes no more on
        Rounds(80);  // (four seconds: his budget of lines is full again)
        for (Node& n : g_n) n.events.clear();
        const size_t mark2 = g_sent.size();
        for (int i = 0; i < 60; ++i) {
            WireChat c = real;
            c.id = 9000u + (uint32_t)i;
            char text[32];
            snprintf(text, sizeof text, "flood %d", i);
            U16(c.text, text, 96);
            Inject(host, &c, sizeof c, g_n[2].ip, g_n[2].port);
        }
        CHECK(host.Count(NetEvent::kChat) == (int)Session::kLinesBurst && g_n[1].Count(NetEvent::kChat) == (int)Session::kLinesBurst &&
              g_n[3].Count(NetEvent::kChat) == (int)Session::kLinesBurst);
        CHECK(CountSent(mark2, kChatMark) == 2 * (int)Session::kLinesBurst);
        // ten thousand copies of one line: the datagrams themselves have a budget
        const size_t mark3 = g_sent.size();
        WireChat again = real;
        again.id = 9000;  // (one of the lines that were taken)
        for (int i = 0; i < 10000; ++i) Inject(host, &again, sizeof again, g_n[2].ip, g_n[2].port);
        CHECK(CountSent(mark3, kChatMark) <= 2 * (int)Session::kChatDataBurst);
        Rounds(220);  // within ten seconds the server says what it dropped, and of whom
        const NetEvent* flood = host.Last(NetEvent::kFlood);
        CHECK(flood && flood->who == 2 && flood->a > 9000 && host.Count(NetEvent::kFlood, 1) == 0 && host.Count(NetEvent::kFlood, 3) == 0);
        // after it he can speak again
        U16(line, "sorry", 96);
        g_n[2].S().Say(line, g_now);
        Rounds(25);
        CHECK(host.Last(NetEvent::kChat) && g_n[1].Last(NetEvent::kChat) && Is(host.Last(NetEvent::kChat)->text, "sorry") && Is(g_n[1].Last(NetEvent::kChat)->text, "sorry"));
        // a hostile server: lines under every number, more than anybody types; a caller shows a dozen
        WireChat down;
        memcpy(&down, LastSent(0, 1, kChatMark).data, sizeof down);
        g_n[1].events.clear();
        for (int i = 0; i < 400; ++i) {
            WireChat c = down;
            c.id = 20000u + (uint32_t)i;
            c.who = (uint8_t)(i % 5);  // (4 is no player, 1 is this caller himself)
            Inject(g_n[1], &c, sizeof c, host.ip, host.port);
        }
        CHECK(g_n[1].Count(NetEvent::kChat) <= (int)Session::kServerLinesBurst && g_n[1].Count(NetEvent::kChat) >= 5 && g_n[1].Count(NetEvent::kChat, 1) == 0);
    }

    // ---- a flood of states: sixty at once, a hundred a second, and the server passes no more than it takes
    StartSession(3);
    {
        Node& host = g_n[0];
        WireState real;
        memcpy(&real, LastSent(1, 0, kStateMark).data, sizeof real);
        Rounds(40);  // (his budget is full)
        const uint32_t seqBefore = host.S().View(1).seq;
        const size_t mark = g_sent.size();
        for (int i = 0; i < 5000; ++i) {
            WireState w = real;
            w.seq = seqBefore + 1u + (uint32_t)i;
            w.time = real.time + 3000u + (uint32_t)i;
            Inject(host, &w, sizeof w, g_n[1].ip, g_n[1].port);
        }
        CHECK(host.S().View(1).seq - seqBefore <= Session::kStatesBurst && CountSent(mark, kStateMark) <= 2 * (int)Session::kStatesBurst);
        g_now += 1000;
        const size_t mark2 = g_sent.size();
        for (int i = 0; i < 5000; ++i) {
            WireState w = real;
            w.seq = seqBefore + 6000u + (uint32_t)i;
            w.time = real.time + 9000u + (uint32_t)i;
            Inject(host, &w, sizeof w, g_n[1].ip, g_n[1].port);
        }
        CHECK(CountSent(mark2, kStateMark) <= 2 * 60 && CountSent(mark2, kStateMark) >= 2 * 50);
        // a caller's budget for its server is larger (the server passes on two more players), and is a budget all the same
        WireState down;
        memcpy(&down, LastSent(0, 2, kStateMark, 0).data, sizeof down);
        const uint32_t before = g_n[2].S().View(0).seq;
        for (int i = 0; i < 5000; ++i) {
            WireState w = down;
            w.who = 0;
            w.seq = before + 1u + (uint32_t)i;
            w.time = down.time + 3000u + (uint32_t)i;
            Inject(g_n[2], &w, sizeof w, host.ip, host.port);
        }
        CHECK(g_n[2].S().View(0).seq - before <= Session::kServerStatesBurst);
    }

    // ---- a hostile server gives a caller another number in every state: one change in two seconds
    StartSession(2);
    {
        Node& caller = g_n[1];
        WireState down;
        memcpy(&down, LastSent(0, 1, kStateMark, 0).data, sizeof down);
        g_n[0].on = false;
        const int before = caller.Count(NetEvent::kNumber);
        for (int i = 0; i < 100; ++i, g_now += 50) {  // five seconds
            WireState w = down;
            w.who = 0;
            w.seq = down.seq + 1u + (uint32_t)i;
            w.time = down.time + 50u * (uint32_t)(i + 1);
            w.you = (uint8_t)(2 + i % 2);
            Inject(caller, &w, sizeof w, g_n[0].ip, g_n[0].port);
        }
        CHECK(caller.Count(NetEvent::kNumber) - before >= 2 && caller.Count(NetEvent::kNumber) - before <= 3);
    }

    // ---- a caller whose game changes his suit in every state: the server and the others stop showing him, each on its own
    StartSession(3);
    {
        for (int r = 0; r < 40; ++r) {
            g_n[3].mine.suit = r % 2 ? 3 : 4;
            Rounds(1);
        }
        CHECK(g_n[0].Count(NetEvent::kMuted, 3) == 1 && g_n[0].Last(NetEvent::kMuted)->a == 10 && Is(g_n[0].Last(NetEvent::kMuted)->name, "Caller3"));
        CHECK(g_n[1].Count(NetEvent::kMuted, 3) == 1 && g_n[2].Count(NetEvent::kMuted, 3) == 1 && g_n[3].Count(NetEvent::kMuted) == 0);
        CHECK(g_n[0].S().View(3).Muted(g_now) && g_n[1].S().View(3).Muted(g_now) && g_n[0].S().View(3).heard && !g_n[0].S().View(1).Muted(g_now));
        g_n[3].mine.suit = 0;
        Rounds(210);
        CHECK(!g_n[0].S().View(3).Muted(g_now) && !g_n[1].S().View(3).Muted(g_now) && g_n[0].Count(NetEvent::kMuted) == 1 && !g_n[0].Count(NetEvent::kGone));
    }

    // ---- no answer outweighs its question: whatever comes from an address outside the session, the server never sends more
    // bytes than came. And whatever comes from anywhere, every value that reaches a game stays within what the game can use.
    StartSession(3);
    {
        Rounds(10);
        uint16_t line[96];
        U16(line, "seed", 96);
        g_n[1].S().Say(line, g_now);
        g_n[0].S().Say(line, g_now);
        Rounds(25);
        WireQuery q;
        g_n[5].S().Ask(g_now, &q);
        NodeSend(&g_n[5], &q, sizeof q, g_n[0].ip, g_n[0].port);
        Deliver();
        g_n[3].S().Leave(g_now);  // (a goodbye for the collection)
        Rounds(3);
        g_n[3].S().Join(g_n[0].ip, g_n[0].port, g_now);
        Rounds(10);
        const std::vector<Datagram> first = g_sent;  // real datagrams of every kind, to bend
        CHECK(first.size() > 500);
        int taken = 0, strangers = 0, lines = 0;
        for (int round = 0; round < 400000; ++round) {
            // (a datagram of the session's first minute, or one of the last second: the keys change when a game joins again)
            const Datagram base = Rnd() % 4 == 0 || g_sent.empty() ? first[Rnd() % first.size()] : g_sent[Rnd() % g_sent.size()];
            Datagram d = {};
            const int kind = (int)(Rnd() % 8);
            if (kind == 0) {  // noise of any length
                d.size = (int)(Rnd() % (sizeof d.data + 1));
                for (int i = 0; i < d.size; ++i) d.data[i] = (unsigned char)Rnd();
            } else if (kind == 1) {  // noise under our mark and version, in one of our sizes
                static const int sizes[6] = {sizeof(WireState), sizeof(WireChat), sizeof(WireQuery), sizeof(WireInfo), sizeof(WireBye), sizeof(WireKey)};
                static const uint32_t marks[6] = {kStateMark, kChatMark, kQueryMark, kInfoMark, kByeMark, kKeyMark};
                d.size = sizes[Rnd() % 6];
                for (int i = 0; i < d.size; ++i) d.data[i] = (unsigned char)Rnd();
                const uint32_t m = marks[Rnd() % 6];
                const uint16_t v = kVersion;
                memcpy(d.data, &m, 4);
                memcpy(d.data + 4, &v, 2);
            } else {  // a real datagram with a few bytes changed: anywhere, or past its keys so that it is still let in
                d = base;
                const int flips = (int)(Rnd() % 5);  // (none: the datagram once more, as somebody who recorded it would send it)
                for (int f = 0; f < flips; ++f) {
                    const int from = kind >= 5 && d.size > 16 ? 16 : 0;
                    const int at = from + (int)(Rnd() % (unsigned)(d.size - from));
                    if (kind == 7 && at + 4 <= d.size) {
                        const uint32_t odd[8] = {0u, 0xFFFFFFFFu, 0x7FC00000u, 0x7F800000u, 0xFF800000u, 0x80000000u, 0x7FFFFFFFu, Rnd() << 8 | Rnd()};
                        memcpy(d.data + (at & ~3), &odd[Rnd() % 8], 4);
                    } else {
                        d.data[at] = (unsigned char)Rnd();
                    }
                }
                if (Rnd() % 16 == 0 && d.size > 9) d.size -= 1 + (int)(Rnd() % 8);  // cut short
            }
            // from where it claims to come: the real sender, another game of the session, or an address nobody has
            uint32_t fromIp = base.fromIp;
            uint16_t fromPort = base.fromPort;
            const unsigned where = Rnd() % 10;
            if (where >= 8) {
                fromIp = stranger + Rnd() % 4;
                fromPort = (uint16_t)(1000 + Rnd() % 4);
            } else if (where == 7) {
                const Node& other = g_n[Rnd() % 4];
                fromIp = other.ip;
                fromPort = other.port;
            }
            // to the game it was written for, or to any of the four
            int addressee = (int)(Rnd() % 4);
            if (Rnd() % 4)
                for (int i = 0; i < 4; ++i)
                    if (g_n[i].ip == base.toIp && g_n[i].port == base.toPort) addressee = i;
            Node& to = g_n[addressee];
            bool member = false;
            for (int i = 0; i < 4; ++i) member = member || (g_n[i].ip == fromIp && g_n[i].port == fromPort);
            const uint32_t sentBefore = to.S().Sent();
            g_keep = false;
            to.S().Receive(d.data, d.size, fromIp, fromPort, g_now, g_now);
            Drain(to);
            if (!member) {
                ++strangers;
                CHECK(to.S().Sent() - sentBefore <= (uint32_t)d.size);
                CHECK(&to == &g_n[0] || to.S().Sent() == sentBefore);  // a game that joined answers nobody but its server
            }
            Deliver();
            for (int i = 0; i < 4; ++i) {
                Session& s = g_n[i].S();
                CHECK(s.me() >= -1 && s.me() < kMaxPlayers && s.roster().Count() >= 1 && s.roster().Count() <= kMaxPlayers);
                for (int n = 0; n < kMaxPlayers; ++n) {
                    PeerView& v = s.View(n);
                    if (!v.heard) continue;
                    ++taken;
                    CheckState(v.last);
                    CHECK(Shown(v.nick, 16));
                    NetPeerState shown = {};
                    if (v.snaps.Sample(g_now, v.snaps.Delay(), &shown)) CheckState(shown);
                }
            }
            if (round % 16 == 15) {  // the games go on meanwhile; one that was thrown out by a bent datagram joins again
                g_now += 50;
                for (int c = 1; c <= 3; ++c)
                    if (g_n[c].S().mode() == Session::kIdle) g_n[c].S().Join(g_n[0].ip, g_n[0].port, g_now);
                if (round % 512 == 511) {  // and they talk
                    U16(line, "still here", 96);
                    lines += g_n[Rnd() % 4].S().Say(line, g_now) ? 1 : 0;
                }
                for (Node& n : g_n) {
                    n.mine.pos[0] += 1.f;
                    n.events.clear();
                }
                g_keep = true;
                Round();
                g_keep = false;
                if (g_sent.size() > 900) g_sent.erase(g_sent.begin(), g_sent.end() - 600);
            }
        }
        g_keep = true;
        CHECK(lines > 500);
        CHECK(taken > 100000 && strangers > 50000);
        // and when it stops, the session is whole again within seconds: nothing that was sent has broken it for good
        for (int r = 0; r < 1400; ++r) {  // seventy seconds (a player who was not shown for a minute is shown again)
            for (int c = 1; c <= 3; ++c)
                if (g_n[c].S().mode() == Session::kIdle) g_n[c].S().Join(g_n[0].ip, g_n[0].port, g_now);
            Rounds(1);
        }
        CHECK(g_n[0].S().roster().Count() == 4);
        int nodeOf[kMaxPlayers] = {0, -1, -1, -1};  // (a game that joined again may have another number than at the start)
        for (int c = 1; c <= 3; ++c) {
            const int me = g_n[c].S().me();
            CHECK(me >= 1 && me < kMaxPlayers && nodeOf[me] == -1);
            if (me >= 1 && me < kMaxPlayers) nodeOf[me] = c;
        }
        for (int i = 0; i < 4; ++i)
            for (int n = 0; n < kMaxPlayers; ++n) {
                if (n == g_n[i].S().me() || nodeOf[n] < 0) continue;
                CHECK(g_n[i].S().Heard(n) && !g_n[i].S().View(n).Muted(g_now));
                NetPeerState at = {};
                CHECK(g_n[i].S().View(n).snaps.Sample(g_now - 50, 0, &at) && Near(at.pos[0], g_n[nodeOf[n]].mine.pos[0], 2.f));
            }
    }
    for (Node& n : g_n)
        if (n.raw) {
            free(n.raw);
            n.raw = nullptr;
        }
}

// ---- more of what a forger or a server gone wrong can try. Each guard checked here was found unwatched by weakening it in a
// copy of netproto.h and running the tests above: they passed, because they looked at something else.
static void ForgeryTests() {
    const uint32_t stranger = 0x0B000001u;
    // ---- towards a caller, in its server's name
    StartSession(2);
    {
        Rounds(60);  // (three seconds: nothing below is hidden by the hold on a new number)
        Node& host = g_n[0];
        Node& caller = g_n[1];
        WireState down, up;
        memcpy(&down, LastSent(0, 1, kStateMark, 0).data, sizeof down);
        memcpy(&up, LastSent(1, 0, kStateMark).data, sizeof up);
        CHECK(down.who == 0 && down.you == 1 && down.key == up.give && up.key == down.give && down.key != 0 && up.key != 0);
        for (Node& n : g_n) n.events.clear();
        const uint32_t serverSeq = caller.S().View(0).seq;
        // a state without the caller's key
        WireState lie = down;
        lie.seq += 10;
        lie.time += 500;
        lie.pos[0] = 4321.f;
        lie.key ^= 1u;
        Inject(caller, &lie, sizeof lie, host.ip, host.port);
        lie.key = 0;
        Inject(caller, &lie, sizeof lie, host.ip, host.port);
        CHECK(caller.S().View(0).seq == serverSeq);
        // with the key, from another address or another port
        lie.key = down.key;
        Inject(caller, &lie, sizeof lie, stranger, host.port);
        Inject(caller, &lie, sizeof lie, host.ip, (uint16_t)(host.port + 1));
        CHECK(caller.S().View(0).seq == serverSeq);
        // another player's state "passed on", without the key
        const uint32_t otherSeq = caller.S().View(2).seq;
        WireState other = lie;
        other.who = 2;
        other.seq = otherSeq + 10;
        other.key = down.key ^ 0x100u;
        Inject(caller, &other, sizeof other, host.ip, host.port);
        CHECK(caller.S().View(2).heard && caller.S().View(2).seq == otherSeq);
        // a state under the caller's own number, key and address right (a server gone wrong): nothing is made of it
        WireState self = lie;
        self.who = 1;
        Inject(caller, &self, sizeof self, host.ip, host.port);
        CHECK(!caller.S().View(1).heard && !caller.Count(NetEvent::kHeard) && caller.S().View(0).seq == serverSeq);
        // a chat line in the server's name: without the key, or with it from elsewhere
        WireChat c = {};
        c.mark = kChatMark;
        c.version = kVersion;
        c.id = 777;
        c.key = down.key ^ 1u;
        U16(c.text, "not the host", 96);
        Inject(caller, &c, sizeof c, host.ip, host.port);
        c.key = 0;
        Inject(caller, &c, sizeof c, host.ip, host.port);
        c.key = down.key;
        Inject(caller, &c, sizeof c, stranger, host.port);
        CHECK(!caller.Count(NetEvent::kChat));
        // the key the caller sends back is not replaced by a key datagram that is no answer to it
        WireKey key = {kKeyMark, kVersion, 0, down.key ^ 1u, 12345, {0, 0}};
        Inject(caller, &key, sizeof key, host.ip, host.port);
        key.key = down.key;
        Inject(caller, &key, sizeof key, stranger, host.port);
        key.give = 0;  // (and "no key" is no key to take)
        Inject(caller, &key, sizeof key, host.ip, host.port);
        host.on = false;  // (so that what the caller sends next is seen as it left him)
        Rounds(1);
        WireState next;
        memcpy(&next, LastSent(1, 0, kStateMark).data, sizeof next);
        CHECK(next.seq > up.seq && next.key == up.key);
        host.on = true;
        Rounds(2);
        // what is not guarded, as said: with the key and from the address it is the server's line
        Inject(caller, &c, sizeof c, host.ip, host.port);
        CHECK(caller.Count(NetEvent::kChat) == 1 && caller.Last(NetEvent::kChat)->who == 0 && Is(caller.Last(NetEvent::kChat)->name, "Host"));
    }

    // ---- a datagram is taken only in its exact size: nothing may hang on its end
    StartSession(2);
    {
        Rounds(60);
        Node& host = g_n[0];
        WireState up;
        memcpy(&up, LastSent(1, 0, kStateMark).data, sizeof up);
        for (Node& n : g_n) n.events.clear();
        g_n[1].on = false;  // (his own game is silent meanwhile)
        unsigned char buf[sizeof(WireChat) + 8];
        const uint32_t seqBefore = host.S().View(1).seq;
        WireState longer = up;
        longer.seq += 5;
        longer.time += 250;
        memset(buf, 0x4D, sizeof buf);
        memcpy(buf, &longer, sizeof longer);
        Inject(host, buf, (int)sizeof longer + 1, g_n[1].ip, g_n[1].port);
        Inject(host, buf, (int)sizeof longer + 8, g_n[1].ip, g_n[1].port);
        Inject(host, buf, (int)sizeof longer - 1, g_n[1].ip, g_n[1].port);
        CHECK(host.S().View(1).seq == seqBefore);
        WireChat c = {};
        c.mark = kChatMark;
        c.version = kVersion;
        c.id = 31337;
        c.key = up.key;
        U16(c.text, "tail", 96);
        memset(buf, 0, sizeof buf);
        memcpy(buf, &c, sizeof c);
        Inject(host, buf, (int)sizeof c + 1, g_n[1].ip, g_n[1].port);
        Inject(host, buf, (int)sizeof c - 2, g_n[1].ip, g_n[1].port);
        CHECK(!host.Count(NetEvent::kChat));
        WireBye bye = {kByeMark, kVersion, kByeLeft, up.key, 0};
        memset(buf, 0, sizeof buf);
        memcpy(buf, &bye, sizeof bye);
        Inject(host, buf, (int)sizeof bye + 4, g_n[1].ip, g_n[1].port);
        CHECK(host.S().roster().Used(1) && !host.Count(NetEvent::kGone));
        WireQuery q = WireQuery();
        q.mark = kQueryMark;
        q.version = kVersion;
        q.nonce = 5;
        memset(buf, 0, sizeof buf);
        memcpy(buf, &q, sizeof q);
        const size_t mark = g_sent.size();
        Inject(host, buf, (int)sizeof q + 1, stranger, 4000);
        Inject(host, buf, (int)sizeof q - 1, stranger, 4000);
        Inject(host, buf, 12, stranger, 4000);  // (the question as it was before it was made heavier than its answer)
        CHECK(CountSent(mark, kInfoMark) == 0);
        // the same ones in their own sizes are taken
        Inject(host, &longer, sizeof longer, g_n[1].ip, g_n[1].port);
        Inject(host, &c, sizeof c, g_n[1].ip, g_n[1].port);
        Inject(host, &q, sizeof q, stranger, 4000);
        CHECK(host.S().View(1).seq == longer.seq && host.Count(NetEvent::kChat) == 1 && CountSent(mark, kInfoMark) == 1);
        // a goodbye with a reason that is not "I leave" is no goodbye
        bye.reason = kByeFull;
        Inject(host, &bye, sizeof bye, g_n[1].ip, g_n[1].port);
        bye.reason = 7;
        Inject(host, &bye, sizeof bye, g_n[1].ip, g_n[1].port);
        CHECK(host.S().roster().Used(1) && !host.Count(NetEvent::kGone) && host.S().mode() == Session::kHost);
        bye.reason = kByeLeft;
        Inject(host, &bye, sizeof bye, g_n[1].ip, g_n[1].port);
        CHECK(!host.S().roster().Used(1) && host.Count(NetEvent::kGone, 1) == 1 && host.S().mode() == Session::kHost);
    }

    // ---- what a server passes on is built of the fields it knows: nothing rides along in bits and bytes that mean nothing
    StartSession(3);
    {
        Rounds(60);
        Node& host = g_n[0];
        WireState up;
        memcpy(&up, LastSent(1, 0, kStateMark).data, sizeof up);
        g_n[1].on = false;
        WireState w = up;
        w.seq += 5;
        w.time += 250;
        w.flags |= 0xFFFFFFE0u;
        const uint16_t name[16] = {'A', 'b', 0, 'h', 'i', 'd', 'd', 'e', 'n', 0x202E, '\n', 0xE000, 'x', 'y', 'z', 'w'};
        memcpy(w.nick, name, sizeof name);
        const size_t mark = g_sent.size();
        Inject(host, &w, sizeof w, g_n[1].ip, g_n[1].port);
        int passed = 0;
        for (size_t i = mark; i < g_sent.size(); ++i) {
            WireState q;
            if (g_sent[i].size != (int)sizeof q || g_sent[i].fromIp != host.ip) continue;
            memcpy(&q, g_sent[i].data, sizeof q);
            if (q.mark != kStateMark || q.who != 1) continue;
            ++passed;
            CHECK((q.flags & ~0x7Fu) == 0 && (q.flags & 0x1Fu) == (up.flags & 0x1Fu) && q.seq == w.seq && q.echo == 0);
            CHECK(q.nick[0] == 'A' && q.nick[1] == 'b');
            for (int k = 2; k < 16; ++k) CHECK(q.nick[k] == 0);
        }
        CHECK(passed == 2);
        WireChat c = {};
        c.mark = kChatMark;
        c.version = kVersion;
        c.id = 4141;
        c.key = up.key;
        c.spare = 0xEE;
        const uint16_t tail[] = {'o', 'k', 0, 'p', 'a', 'y', 'l', 'o', 'a', 'd'};
        memcpy(c.text, tail, sizeof tail);
        for (int i = 10; i < 96; ++i) c.text[i] = (uint16_t)(0x4000 + i);
        const size_t mark2 = g_sent.size();
        Inject(host, &c, sizeof c, g_n[1].ip, g_n[1].port);
        passed = 0;
        for (size_t i = mark2; i < g_sent.size(); ++i) {
            WireChat q;
            if (g_sent[i].size != (int)sizeof q) continue;
            memcpy(&q, g_sent[i].data, sizeof q);
            if (q.mark != kChatMark) continue;
            ++passed;
            CHECK(q.who == 1 && q.spare == 0 && q.text[0] == 'o' && q.text[1] == 'k');
            for (int k = 2; k < 96; ++k) CHECK(q.text[k] == 0);
        }
        CHECK(passed == 2);
    }

    // ---- the answers a server gives to addresses outside its session have budgets of their own
    StartSession(3);
    {
        Rounds(60);
        Node& host = g_n[0];
        const WireState blank = Sent(At(5.f, 5.f), 1, 1000);
        // a thousand states without a key from a thousand addresses in one moment: sixty-four keys go out
        size_t mark = g_sent.size();
        for (int i = 0; i < 1000; ++i) Inject(host, &blank, sizeof blank, 0x0C000000u + (uint32_t)i, 5000);
        CHECK(CountSent(mark, kKeyMark) == (int)Session::kKeysBurst && g_sent.size() == mark + Session::kKeysBurst);
        g_now += 1000;
        mark = g_sent.size();
        for (int i = 0; i < 1000; ++i) Inject(host, &blank, sizeof blank, 0x0C000000u + (uint32_t)i, 5000);
        CHECK(CountSent(mark, kKeyMark) == 64);
        // every place is taken; an address that has its key and keeps calling is told "full" twice at once, twice a second
        g_now += 2000;
        Inject(host, &blank, sizeof blank, stranger, 5000);
        WireKey k;
        memcpy(&k, g_sent.back().data, sizeof k);
        CHECK(g_sent.back().size == (int)sizeof k && k.mark == kKeyMark && k.give != 0);
        WireState join = blank;
        join.key = k.give;
        join.give = 999;
        mark = g_sent.size();
        for (int i = 0; i < 100; ++i) Inject(host, &join, sizeof join, stranger, 5000);
        CHECK(CountSent(mark, kByeMark) == (int)Session::kFullBurst && g_sent.size() == mark + Session::kFullBurst && host.S().roster().Count() == 4);
        WireBye full;
        memcpy(&full, g_sent.back().data, sizeof full);
        CHECK(g_sent.back().size == (int)sizeof full && full.reason == kByeFull && full.key == 999 && g_sent.back().toIp == stranger);
        g_now += 1000;
        mark = g_sent.size();
        for (int i = 0; i < 100; ++i) Inject(host, &join, sizeof join, stranger, 5000);
        CHECK(CountSent(mark, kByeMark) == 2);
    }

    // ---- a flood of answers to the list's question (whoever saw the question knows its number): sixty-four are taken
    StartSession(1);
    {
        Node& asker = g_n[5];
        WireQuery q;
        asker.S().Ask(g_now, &q);
        WireInfo info = {};
        info.mark = kInfoMark;
        info.version = kVersion;
        info.players = 2;
        info.nonce = q.nonce;
        U16(info.name, "Flood", 24);
        for (int i = 0; i < 1000; ++i) Inject(asker, &info, sizeof info, 0x0D000000u + (uint32_t)i, 47900);
        CHECK(asker.Count(NetEvent::kInfo) == (int)Session::kAnswersBurst);
        // and when nobody takes what a session has to tell, it keeps sixteen and drops the rest
        g_now += 2000;
        WireQuery q2;
        asker.S().Ask(g_now, &q2);
        info.nonce = q2.nonce;
        for (int i = 0; i < 40; ++i) asker.S().Receive(&info, sizeof info, 0x0D000000u + (uint32_t)i, 47900, g_now, g_now);
        NetEvent e;
        int kept = 0;
        while (asker.S().Next(&e)) {
            CHECK(e.kind == NetEvent::kInfo && e.ip == 0x0D000000u + (uint32_t)kept);
            ++kept;
        }
        CHECK(kept == 16);
    }
    // ---- a state that was taken once is not taken again, and neither is an older one: a recording played back moves nobody
    StartSession(2);
    {
        Rounds(60);
        Node& host = g_n[0];
        const size_t count = g_sent.size();
        const uint32_t seqBefore = host.S().View(1).seq;
        NetPeerState before = {}, after = {};
        CHECK(host.S().View(1).snaps.Sample(g_now, 0, &before));
        int played = 0;
        for (size_t i = 0; i < count; ++i) {
            const Datagram d = g_sent[i];
            if (d.fromIp != g_n[1].ip || d.size != (int)sizeof(WireState)) continue;
            ++played;
            Inject(host, d.data, d.size, d.fromIp, d.fromPort);
        }
        CHECK(played > 60 && host.S().View(1).seq == seqBefore && host.S().View(1).snaps.Sample(g_now, 0, &after) && before.pos[0] == after.pos[0]);
    }
}

// ---- the administrators, the bans, the players' list
static void AdminTests() {
    for (int pass = 0; pass < 2; ++pass) {
        StartSession(3, pass == 1);
        Node& host = g_n[0];
        PlayerLine line;
        Rounds(30);
        // the list: every game knows every player's line; the server's player is an administrator, the others are not
        CHECK(host.S().AmAdmin() && host.S().Line(0, g_now, &line) && line.admin && host.S().Line(2, g_now, &line) && !line.admin && line.ping >= 0);
        for (int c = 1; c <= 3; ++c) {
            CHECK(!g_n[c].S().AmAdmin() && !g_n[c].Count(NetEvent::kRights));
            for (int n = 0; n < 4; ++n) CHECK(g_n[c].S().Line(n, g_now, &line) && line.admin == (n == 0) && !line.muted && line.minutes == 0 && (n == 0) == (line.ping < 0));
            CHECK(!g_n[c].S().Line(4, g_now, &line) && !g_n[c].S().Line(-1, g_now, &line));
        }
        // who is no administrator can ask for nothing: his own game says so, and a datagram he makes by hand is left alone
        CHECK(g_n[1].S().Act(kActKick, 2, g_now) == Session::kActNoRight && !g_n[1].S().SetAdmin(1, true));
        const WireState real = [] { const Datagram d = LastSent(1, 0, kStateMark); WireState w; memcpy(&w, d.data, sizeof w); return w; }();
        for (int act = 0; act < 8; ++act) {
            const WireAdmin a = {kAdminMark, kVersion, (uint8_t)act, 2, real.key, 1000u + (uint32_t)act, 0};
            Inject(host, &a, sizeof a, g_n[1].ip, g_n[1].port);
        }
        CHECK(!host.Count(NetEvent::kAct) && host.S().roster().Count() == 4 && !host.S().Locked());
        // the server makes player 1 an administrator: his game is told
        CHECK(!host.S().SetAdmin(0, true) && !host.S().SetAdmin(9, true) && host.S().SetAdmin(1, true));
        Rounds(3);
        CHECK(g_n[1].S().AmAdmin() && g_n[1].Count(NetEvent::kRights) == 1 && g_n[1].Last(NetEvent::kRights)->a == 1 && !g_n[2].S().AmAdmin());
        CHECK(g_n[2].S().Line(1, g_now, &line) && line.admin);
        // the same datagram from another address, or without the key, still does nothing
        WireAdmin forged = {kAdminMark, kVersion, kActKick, 2, real.key, 77, 0};
        Inject(host, &forged, sizeof forged, g_n[3].ip, g_n[3].port);
        Inject(host, &forged, sizeof forged, 0x0B000001u, 5);
        forged.key ^= 1;
        Inject(host, &forged, sizeof forged, g_n[1].ip, g_n[1].port);
        CHECK(!host.Count(NetEvent::kAct) && host.S().roster().Count() == 4);
        // nobody touches the server's player, himself or another administrator
        CHECK(g_n[1].S().Act(kActKick, 0, g_now) == Session::kActProtected && g_n[1].S().Act(kActBan, 1, g_now) == Session::kActProtected);
        host.S().SetAdmin(2, true);
        Rounds(3);
        CHECK(g_n[1].S().Act(kActKick, 2, g_now) == Session::kActProtected);
        for (int t = 0; t < 256; t = t < 5 ? t + 1 : t + 50) {
            if (t == 3) continue;
            const WireAdmin a = {kAdminMark, kVersion, kActKick, (uint8_t)t, real.key, 2000u + (uint32_t)t, 0};
            Inject(host, &a, sizeof a, g_n[1].ip, g_n[1].port);
            g_now += 1000;
            Rounds(1);
        }
        CHECK(!host.Count(NetEvent::kAct) && host.S().roster().Count() == 4);
        host.S().SetAdmin(2, false);
        Rounds(3);
        CHECK(g_n[2].Count(NetEvent::kRights) == 2 && g_n[2].Last(NetEvent::kRights)->a == 0);
        // the voice: taken by the administrator, once however many copies come, and given back
        uint16_t text[96];
        U16(text, "hello", 96);
        CHECK(g_n[1].S().Act(kActMute, 3, g_now) == Session::kActSent);
        Rounds(16);
        CHECK(host.Count(NetEvent::kAct, 1) == 1 && host.Last(NetEvent::kAct)->a == kActMute && host.Last(NetEvent::kAct)->b == 3 && Is(host.Last(NetEvent::kAct)->name, "Caller3"));
        CHECK(g_n[2].S().Line(3, g_now, &line) && line.muted);
        g_n[3].S().Say(text, g_now);
        Rounds(25);
        CHECK(!host.Count(NetEvent::kChat, 3) && !g_n[1].Count(NetEvent::kChat, 3));
        CHECK(host.S().Act(kActUnmute, 3, g_now) == Session::kActDone);
        g_n[3].S().Say(text, g_now);
        Rounds(25);
        CHECK(host.Count(NetEvent::kChat, 3) == 1 && g_n[1].Count(NetEvent::kChat, 3) == 1);
        // the door: a newcomer is refused and told why, those inside stay
        CHECK(g_n[1].S().Act(kActKick, 3, g_now) == Session::kActSent);
        Rounds(16);
        CHECK(host.Count(NetEvent::kGone, 3) == 1 && host.Last(NetEvent::kGone)->a == NetEvent::kPutOut && host.S().roster().Count() == 3);
        CHECK(g_n[3].S().mode() == Session::kIdle && g_n[3].Count(NetEvent::kOut) == 1 && g_n[3].Last(NetEvent::kOut)->a == kByeKicked);
        CHECK(!g_n[2].S().Line(3, g_now, &line));
        g_n[3].S().Join(host.ip, host.port, g_now);  // back at once: not for half a minute
        Rounds(10);
        CHECK(g_n[3].S().mode() == Session::kIdle && g_n[3].Count(NetEvent::kOut) == 2 && host.S().roster().Count() == 3);
        Rounds((int)Session::kKickHoldMs / 50);
        CHECK(host.S().Act(kActLock, 0, g_now) == Session::kActDone && host.S().Locked());
        Rounds(3);
        CHECK(g_n[2].S().Locked());
        g_n[3].S().Join(host.ip, host.port, g_now);
        Rounds(10);
        CHECK(g_n[3].Count(NetEvent::kOut) == 3 && g_n[3].Last(NetEvent::kOut)->a == kByeLocked && host.S().roster().Count() == 3 && g_n[2].S().View(0).heard);
        CHECK(g_n[1].S().Act(kActUnlock, 0, g_now) == Session::kActSent);
        Rounds(16);
        CHECK(!host.S().Locked());
        g_n[3].S().Join(host.ip, host.port, g_now);
        Rounds(10);
        CHECK(g_n[3].S().me() == 3 && host.S().roster().Count() == 4);
        // the right belongs to the player and not to his place, nor to whoever calls from his address
        g_n[1].port = 50999;
        Rounds(40);
        CHECK(host.Count(NetEvent::kMoved, 1) == 1 && !g_n[1].S().AmAdmin() && host.S().Line(1, g_now, &line) && !line.admin);
        host.S().SetAdmin(3, true);
        Rounds(3);
        g_n[3].S().Leave(g_now);
        Rounds(2);
        g_n[4].S().Join(host.ip, host.port, g_now);
        Rounds(8);
        CHECK(g_n[4].S().me() == 3 && !g_n[4].S().AmAdmin());
        // the ban: the address stays out, in the next session too, until it is lifted
        CHECK(host.S().Act(kActBan, 2, g_now) == Session::kActDone && host.S().BanCount() == 1 && host.S().BanAt(0) == g_n[2].ip && !host.S().AddBan(g_n[2].ip));
        Rounds(2);
        CHECK(g_n[2].Last(NetEvent::kOut) && g_n[2].Last(NetEvent::kOut)->a == kByeBanned);
        Rounds((int)Session::kKickHoldMs / 50 + 10);
        g_n[2].S().Join(host.ip, host.port, g_now);
        Rounds(10);
        CHECK(g_n[2].S().mode() == Session::kIdle && !host.S().roster().Used(2));
        host.S().Host(g_now);
        CHECK(host.S().BanCount() == 1);
        g_n[2].S().Join(host.ip, host.port, g_now);
        Rounds(10);
        CHECK(g_n[2].S().mode() == Session::kIdle);
        CHECK(!host.S().RemoveBan(1) && !host.S().RemoveBan(-1) && host.S().RemoveBan(0) && host.S().BanCount() == 0);
        g_n[2].S().Join(host.ip, host.port, g_now);
        Rounds(10);
        CHECK(g_n[2].S().mode() == Session::kClient && g_n[2].S().me() > 0);
        for (uint32_t i = 1; i <= 40; ++i) host.S().AddBan(i);
        CHECK(host.S().BanCount() == Session::kMaxBans && host.S().BanAt(0) == 9 && host.S().Banned(40) && !host.S().Banned(8) && !host.S().AddBan(0));
        host.S().ClearBans();
        // a caller takes "out" and the list from its server only, and only with its own key
        Rounds(25);
        Node& c = g_n[2];
        const Datagram list = LastSent(0, 2, kListMark);
        WireList l;
        memcpy(&l, list.data, sizeof l);
        for (uint8_t& f : l.flags) f = 0xFF;
        for (uint16_t& v : l.ping) v = 60000;
        for (uint8_t& v : l.loss) v = 255;
        WireList bad = l;
        bad.key ^= 0x10;
        Inject(c, &bad, sizeof bad, host.ip, host.port);
        Inject(c, &l, sizeof l, 0x0B000001u, 9);
        CHECK(!c.S().AmAdmin());
        WireBye out = {kByeMark, kVersion, kByeBanned, l.key ^ 1, 0};
        Inject(c, &out, sizeof out, host.ip, host.port);
        out.key = l.key;
        Inject(c, &out, sizeof out, 0x0B000001u, 9);
        out.reason = kByeLocked;  // the door is for those outside
        Inject(c, &out, sizeof out, host.ip, host.port);
        CHECK(c.S().mode() == Session::kClient);
        Inject(c, &l, sizeof l, host.ip, host.port);  // the server's own, with nonsense in it: narrowed to what can be shown
        for (int n = 0; n < 4; ++n)
            if (c.S().Line(n, g_now, &line) && n) CHECK(line.ping >= -1 && line.ping < 5000 && line.loss <= 100);
        CHECK(c.S().AmAdmin());  // (it did arrive)
        // a server of 0.8.38 sends no list: the lines are there, the numbers are "not known"
        c.S().Join(host.ip, host.port, g_now);
        CHECK(!c.S().AmAdmin() && !c.S().Line(0, g_now, &line));
    }
}

// ---- hits, and the time and the weather for everybody --------------------------------------------------------------------------
static void FightTests() {
    // what a weapon does: something for every weapon, never the whole health, the endless double like the plain one
    CHECK(HitPercent(0, 1) == 6 && HitPercent(-1, 1) == 0 && HitPercent(31, 1) == 0 && HitPercent(33, 1) == 0 && HitPercent(64, 1) == 0 && HitPercent(5, 0) == 0);
    for (int i = 1; i <= 30; ++i)
        for (int rays = 1; rays <= 300; rays += 7) {
            const int pct = HitPercent(i, rays);
            CHECK(pct >= 1 && pct <= kHitCap && pct == HitPercent(i + 33, rays) && HitReach(i) == HitReach(i + 33));
        }
    CHECK(HitPercent(kShotgun, 2) == 18 && HitPercent(kShotgun, 16) == 45 && HitReach(0) < 100.f && HitReach(21) < 100.f && HitReach(22) > 1000.f);
    for (int pass = 0; pass < 2; ++pass) {
        StartSession(3, pass == 1);
        Node& host = g_n[0];
        PlayerLine line;
        const WireState real = [] { const Datagram d = LastSent(1, 0, kStateMark); WireState w; memcpy(&w, d.data, sizeof w); return w; }();
        uint32_t id = 5000;
        const auto hit = [&](int kind, int who, int item, int count, int by) {  // a datagram of player 1 made by hand
            WireHit h = {kHitMark, kVersion, (uint8_t)kind, (uint8_t)who, real.key, ++id, (uint16_t)item, (uint8_t)count, (uint8_t)by, {0, 0}};
            Inject(host, &h, sizeof h, g_n[1].ip, g_n[1].port);
            Rounds(20);
        };
        const auto hits = [&] { return host.Count(NetEvent::kHit) + g_n[1].Count(NetEvent::kHit) + g_n[2].Count(NetEvent::kHit) + g_n[3].Count(NetEvent::kHit); };
        // off by default, and nobody but the server's player or an administrator switches it on
        CHECK(!host.S().Fire() && !g_n[1].S().Fire() && !g_n[1].S().Strike(2, 22, 1, g_now) && !host.S().Strike(1, 22, 1, g_now));
        hit(kHitOne, 2, 22, 1, 1);
        hit(kHitOne, 0, 22, 1, 1);
        CHECK(hits() == 0 && g_n[1].S().Act(kActFireOn, 0, g_now) == Session::kActNoRight);
        CHECK(host.S().Act(kActFireOn, 0, g_now) == Session::kActDone);
        Rounds(3);
        for (int c = 1; c <= 3; ++c) CHECK(g_n[c].S().Fire() && g_n[c].Count(NetEvent::kFire) == 1 && g_n[c].Last(NetEvent::kFire)->a == 1);
        // a caller hits another caller: he alone is told, once, by whom and with what
        CHECK(g_n[1].S().Strike(2, 22, 1, g_now));
        Rounds(20);
        CHECK(hits() == 1 && g_n[2].Count(NetEvent::kHit, 1) == 1 && g_n[2].Last(NetEvent::kHit)->a == 22 && g_n[2].Last(NetEvent::kHit)->b == 1);
        // ... the server, and the server him
        CHECK(g_n[1].S().Strike(0, 27, 5, g_now) && host.S().Strike(3, 25, 1, g_now));
        Rounds(20);
        CHECK(hits() == 3 && host.Count(NetEvent::kHit, 1) == 1 && host.Last(NetEvent::kHit)->b == 5 && g_n[3].Count(NetEvent::kHit, 0) == 1);
        // not himself, not nobody, not with something that is no weapon, not without a ray
        CHECK(!g_n[1].S().Strike(1, 22, 1, g_now) && !g_n[1].S().Strike(7, 22, 1, g_now) && !g_n[1].S().Strike(2, 100, 1, g_now) && !g_n[1].S().Strike(2, 22, 0, g_now) &&
              !g_n[1].S().Strike(2, 22, 17, g_now));
        hit(kHitOne, 1, 22, 1, 1); hit(kHitOne, 9, 22, 1, 1); hit(kHitOne, 255, 22, 1, 1); hit(kHitOne, 2, 100, 1, 1); hit(kHitOne, 2, 22, 0, 1); hit(kHitOne, 2, 22, 200, 1); hit(7, 2, 22, 1, 1);
        hit(kHitOne, 0, 100, 1, 1); hit(kHitOne, 0, 22, 0, 1); hit(kHitOne, 0, 22, 17, 1);
        CHECK(hits() == 3);
        const size_t quiet = g_sent.size();
        hit(kHitOne, 1, 22, 1, 1);
        CHECK(CountSent(quiet, kHitMark) == 0);  // (nothing is passed on either)
        // whoever the datagram says did it: it was the one it came from
        hit(kHitOne, 2, 22, 1, 3);
        CHECK(hits() == 4 && g_n[2].Count(NetEvent::kHit, 1) == 2 && !g_n[2].Count(NetEvent::kHit, 3));
        hit(kHitOne, 0, 22, 1, 3);
        CHECK(host.Last(NetEvent::kHit)->who == 1 && host.Count(NetEvent::kHit, 1) == 2);
        host.events.clear();
        CHECK(hits() == 3);
        // without the key, or from another address: nothing
        WireHit f = {kHitMark, kVersion, kHitOne, 2, real.key ^ 1u, ++id, 22, 1, 1, {0, 0}};
        Inject(host, &f, sizeof f, g_n[1].ip, g_n[1].port);
        f.key = real.key; f.id = ++id;
        Inject(host, &f, sizeof f, g_n[3].ip, g_n[3].port);
        Inject(host, &f, sizeof f, 0x0B000001u, 5);
        Rounds(20);
        CHECK(hits() == 3);
        // out of reach: a fist from ten metres, a gun from two hundred, another place of the game, a car, a pause
        hit(kHitOne, 2, 0, 1, 1);
        CHECK(!host.S().Strike(2, 0, 1, g_now));
        CHECK(hits() == 3);
        g_n[2].mine.pos[0] = g_n[1].mine.pos[0] + 10.f;
        Rounds(3);
        hit(kHitOne, 2, 0, 1, 1);
        CHECK(hits() == 4);
        g_n[2].mine.pos[0] += 2000.f; Rounds(3); hit(kHitOne, 2, 25, 1, 1); g_n[2].mine.pos[0] -= 2000.f;
        CHECK(hits() == 4);
        g_n[2].mine.zone[0] = 8; Rounds(3); hit(kHitOne, 2, 25, 1, 1); g_n[2].mine.zone[0] = 7;
        CHECK(hits() == 4);
        g_n[2].mine.paused = true; Rounds(3); hit(kHitOne, 2, 25, 1, 1); g_n[2].mine.paused = false;
        CHECK(hits() == 4);
        g_n[1].mine.inCar = true; Rounds(3); hit(kHitOne, 2, 25, 1, 1); g_n[1].mine.inCar = false;
        CHECK(hits() == 4);
        Rounds(3);
        hit(kHitOne, 2, 25, 1, 1);
        CHECK(hits() == 5);
        // a flood of hits: cut to twenty at once and fifteen a second
        const int before = hits();
        for (int i = 0; i < 200; ++i) {
            WireHit h = {kHitMark, kVersion, kHitOne, 0, real.key, ++id, 22, 1, 1, {0, 0}};
            Inject(host, &h, sizeof h, g_n[1].ip, g_n[1].port);
        }
        Rounds(20);
        CHECK(hits() - before >= 10 && hits() - before <= 21);
        Rounds(300);
        // beaten: believed from the beaten one alone, and when the named one did hit him a moment ago
        const auto falls = [&](int n) { return host.S().Line(n, g_now, &line) ? line.falls : -1; };
        const auto wins = [&](int n) { return host.S().Line(n, g_now, &line) ? line.wins : -1; };
        hit(kHitDown, 2, 0, 0, 3);  // player 1 speaks of player 2: it is about himself, and 3 never hit him
        CHECK(falls(1) == 0 && falls(2) == 0 && wins(3) == 0);
        g_n[2].S().Down(1, g_now);  // the last hit is fifteen seconds old
        Rounds(20);
        CHECK(falls(2) == 0);
        CHECK(g_n[1].S().Strike(2, 22, 1, g_now));
        Rounds(10);
        hit(kHitDown, 2, 0, 0, 1);  // (whoever hit him cannot say that he fell)
        CHECK(falls(2) == 0);
        g_n[2].S().Down(1, g_now);
        Rounds(10);
        CHECK(falls(2) == 1 && wins(1) == 1 && host.Count(NetEvent::kDown, 2) == 1 && host.Last(NetEvent::kDown)->a == 1 && Is(host.Last(NetEvent::kDown)->name, "Caller2"));
        CHECK(g_n[3].Count(NetEvent::kDown, 2) == 1 && g_n[1].Count(NetEvent::kDown, 2) == 1);
        g_n[2].S().Down(1, g_now);  // once for one fight
        Rounds(10);
        CHECK(g_n[1].S().Strike(2, 22, 1, g_now));
        Rounds(5);
        g_n[2].S().Down(1, g_now);  // and not twice in three seconds
        Rounds(20);
        CHECK(falls(2) == 1 && g_n[3].Count(NetEvent::kDown) == 1);
        Rounds(60);
        g_n[2].S().Down(1, g_now);  // counted already: a later word about the same fight is nothing new
        Rounds(10);
        CHECK(falls(2) == 2);
        const int fell = falls(2);
        Rounds(70);
        g_n[2].S().Down(1, g_now);
        Rounds(10);
        CHECK(falls(2) == fell);
        CHECK(g_n[1].S().Strike(0, 22, 1, g_now));
        Rounds(5);
        host.S().Down(1, g_now);
        Rounds(25);
        CHECK(falls(0) == 1 && wins(1) == fell + 1 && g_n[2].Count(NetEvent::kDown, 0) == 1);
        CHECK(g_n[3].S().Line(1, g_now, &line) && line.wins == fell + 1 && g_n[3].S().Line(2, g_now, &line) && line.falls == fell);
        // a caller takes a hit from its server alone, with its key, meant for it, while hits are allowed
        Node& c = g_n[2];
        const uint32_t key = [] { const Datagram d = LastSent(0, 2, kListMark); WireList l; memcpy(&l, d.data, sizeof l); return l.key; }();
        const int had = c.Count(NetEvent::kHit);
        const auto give = [&](uint32_t k, int who, int by, int item, uint32_t fromIp) {
            WireHit h = {kHitMark, kVersion, kHitOne, (uint8_t)who, k, ++id, (uint16_t)item, 1, (uint8_t)by, {0, 0}};
            Inject(c, &h, sizeof h, fromIp, host.port);
        };
        give(key ^ 2u, 2, 1, 22, host.ip); give(key, 2, 1, 22, 0x0B000001u); give(key, 1, 0, 22, host.ip); give(key, 2, 9, 22, host.ip); give(key, 2, 2, 22, host.ip); give(key, 2, 1, 99, host.ip);
        CHECK(c.Count(NetEvent::kHit) == had);
        give(key, 2, 1, 22, host.ip);
        CHECK(c.Count(NetEvent::kHit) == had + 1);
        CHECK(host.S().Act(kActFireOff, 0, g_now) == Session::kActDone);
        Rounds(3);
        CHECK(!c.S().Fire() && c.Last(NetEvent::kFire)->a == 0);
        give(key, 2, 1, 22, host.ip);
        CHECK(c.Count(NetEvent::kHit) == had + 1);

        // the time and the weather: an administrator among the callers asks, everybody is told once, nonsense is not done
        host.S().SetAdmin(1, true);
        Rounds(3);
        CHECK(g_n[1].S().Act(kActTime, 0, g_now, 1442) == Session::kActNoRight && g_n[1].S().Act(kActWeather, 0, g_now, 0) == Session::kActNoRight &&
              g_n[1].S().Act(kActWeather, 0, g_now, 5) == Session::kActNoRight && host.S().Act(kActLock, 0, g_now, 3) == Session::kActNoRight);
        const int acts = host.Count(NetEvent::kAct);
        const uint32_t odd[][2] = {{kActTime, 1442}, {kActTime, 0xFFFFFFFFu}, {kActWeather, 0}, {kActWeather, 5}, {kActFireOn, 1}, {kActRace, 4}, {kActGather, 0}, {kActGather, kPlaces + 1}, {kActGather, 100}, {kActGather, 101 + kPlaces}, {kActGather, 257}, {kLastAct + 1, 0}, {255, 0}};
        for (const auto& o : odd) {
            const WireAdmin a = {kAdminMark, kVersion, (uint8_t)o[0], 0, real.key, ++id, o[1]};
            Inject(host, &a, sizeof a, g_n[1].ip, g_n[1].port);
            Rounds(20);
        }
        CHECK(host.Count(NetEvent::kAct) == acts && !host.S().Fire());
        CHECK(g_n[1].S().Act(kActTime, 0, g_now, 1110) == Session::kActSent);
        Rounds(20);
        CHECK(host.Count(NetEvent::kAct) == acts + 1 && host.Last(NetEvent::kAct)->a == kActTime && host.Last(NetEvent::kAct)->b == 1110 && host.Last(NetEvent::kAct)->who == 1);
        for (int k = 1; k <= 3; ++k) CHECK(g_n[k].Count(NetEvent::kDaySet) == 1 && g_n[k].Last(NetEvent::kDaySet)->a == 1110);
        CHECK(host.S().Act(kActTime, 0, g_now, kTimeStop) == Session::kActDone && host.S().Act(kActWeather, 0, g_now, 3) == Session::kActDone);
        Rounds(3);
        for (int k = 1; k <= 3; ++k)
            CHECK(g_n[k].Count(NetEvent::kDaySet) == 1 && g_n[k].Count(NetEvent::kSky) == 1 && g_n[k].Last(NetEvent::kSky)->a == 3 && g_n[k].S().Sky() == 3);
        // who joins later gets the weather that stands, and no old "set the time"
        g_n[3].S().Leave(g_now);
        Rounds(3);
        g_n[3].events.clear();
        g_n[3].S().Join(host.ip, host.port, g_now);
        Rounds(40);
        CHECK(g_n[3].Count(NetEvent::kSky) == 1 && !g_n[3].Count(NetEvent::kDaySet) && g_n[3].S().Line(3, g_now, &line) && line.falls == 0);
        CHECK(host.S().Act(kActWeather, 0, g_now, 4) == Session::kActDone);
        Rounds(3);
        CHECK(g_n[2].Last(NetEvent::kSky)->a == 0);
        // everybody is called to a place: told once, and not to who joins later
        CHECK(g_n[1].S().Act(kActGather, 0, g_now, 0) == Session::kActNoRight && g_n[2].S().Act(kActGather, 0, g_now, 2) == Session::kActNoRight);
        CHECK(g_n[1].S().Act(kActGather, 0, g_now, 2) == Session::kActSent);
        Rounds(20);
        CHECK(host.Last(NetEvent::kAct)->a == kActGather && host.Last(NetEvent::kAct)->b == 2);
        for (int k = 1; k <= 3; ++k) CHECK(g_n[k].Count(NetEvent::kGather) == 1 && g_n[k].Last(NetEvent::kGather)->a == 2);
        CHECK(host.S().Act(kActGather, 0, g_now, kOutside + kPlaces) == Session::kActDone);  // the same way twice: before the last door
        Rounds(3);
        for (int k = 1; k <= 3; ++k) CHECK(g_n[k].Count(NetEvent::kGather) == 2 && g_n[k].Last(NetEvent::kGather)->a == (int)kOutside + kPlaces);
        g_n[3].S().Leave(g_now);
        Rounds(3);
        g_n[3].events.clear();
        g_n[3].S().Join(host.ip, host.port, g_now);
        Rounds(40);
        CHECK(g_n[3].S().me() == 3 && !g_n[3].Count(NetEvent::kGather));
        {
            WireList bad;
            memcpy(&bad, LastSent(0, 2, kListMark).data, sizeof bad);
            for (int place : {0, 5, 105, kPlaces + 1, 100, 101 + kPlaces, 255}) {  // a place that is none
                ++bad.placeId;
                bad.place = (uint8_t)place;
                Inject(c, &bad, sizeof bad, host.ip, host.port);
                Rounds(10);
            }
            // (the server's own lists come in between and say the true place again, which counts as a new call)
            for (const NetEvent& e : c.events)
                if (e.kind == NetEvent::kGather) CHECK(PlaceOk((uint32_t)e.a));
        }
        Rounds(200);
        // a server that sets the clock with every list is not followed that often
        WireList l;
        memcpy(&l, LastSent(0, 2, kListMark).data, sizeof l);
        const int days = c.Count(NetEvent::kDaySet);
        for (int i = 0; i < 30; ++i) {
            ++l.dayId;
            Inject(c, &l, sizeof l, host.ip, host.port);
        }
        CHECK(c.Count(NetEvent::kDaySet) - days <= 7);
        l.minute = 1500; ++l.dayId; l.weather = 77;
        Rounds(200);
        const int days2 = c.Count(NetEvent::kDaySet);
        Inject(c, &l, sizeof l, host.ip, host.port);
        CHECK(c.Count(NetEvent::kDaySet) == days2 && c.S().Sky() == 0);
        g_n[2].S().Leave(g_now);  // his count goes with him
        Rounds(3);
        g_n[2].S().Join(host.ip, host.port, g_now);
        Rounds(10);
        CHECK(g_n[2].S().me() == 2 && falls(2) == 0 && wins(1) > 0);
        // a new session starts without any of it
        host.S().Host(g_now);
        CHECK(!host.S().Fire() && host.S().Sky() == 0 && host.S().Line(0, g_now, &line) && line.falls == 0);
    }
}

// ---- the races
// A driver of the tests: he goes from point to point in straight lines, `speed` units in a twentieth of a second.
struct Driver {
    int next = 0;
    float speed = 10.f;
    void Go(int course, NetPeerState* s) {
        float left = speed;
        while (left > 0.f && next < kRacePoints) {
            const RaceCourse::Point& p = CourseOf(course).point[next];
            const float dx = (float)p.x - s->carPos[0], dz = (float)p.z - s->carPos[2], d = sqrtf(dx * dx + dz * dz);
            if (d <= left) {
                s->carPos[0] = (float)p.x;
                s->carPos[2] = (float)p.z;
                left -= d;
                ++next;
            } else {
                s->carPos[0] += dx / d * left;
                s->carPos[2] += dz / d * left;
                left = 0.f;
            }
        }
    }
};
static int News(const Node& n, int news, int who = -2) {
    int count = 0;
    for (const NetEvent& e : n.events) count += e.kind == NetEvent::kRace && e.a == news && (who == -2 || e.who == who) ? 1 : 0;
    return count;
}
static void AtStart(Node& n, int course, int slot) {
    n.mine.inCar = true;
    n.mine.zone[0] = 0;
    float at[3];
    RaceGrid(course, slot, sinf(CourseOf(course).yaw), cosf(CourseOf(course).yaw), at);
    for (int i = 0; i < 3; ++i) n.mine.carPos[i] = at[i];
}
static void RaceTests() {
    // the circuits: every place is on the map, neighbours are further apart than the reach, and the start looks to the first point
    for (int c = 1; c <= kCourses; ++c) {
        const RaceCourse& k = CourseOf(c);
        float x = k.x, z = k.z, length = 0.f;
        for (int i = 0; i < kRacePoints; ++i) {
            const float dx = (float)k.point[i].x - x, dz = (float)k.point[i].z - z, d = sqrtf(dx * dx + dz * dz);
            CHECK(d > 2.f * kRaceReach && d < 4500.f && fabsf(x) < 40000.f && fabsf(z) < 40000.f);
            if (!i) CHECK(sinf(k.yaw) * dx + cosf(k.yaw) * dz > 0.f);
            x = (float)k.point[i].x;
            z = (float)k.point[i].z;
            length += d;
        }
        CHECK(length > 12000.f && length < 30000.f);
        for (int a = 0; a < 4; ++a)
            for (int b = 0; b < a; ++b) {  // no two cars stand in one another
                float p[3], q[3];
                RaceGrid(c, a, sinf(k.yaw), cosf(k.yaw), p);
                RaceGrid(c, b, sinf(k.yaw), cosf(k.yaw), q);
                CHECK(sqrtf((p[0] - q[0]) * (p[0] - q[0]) + (p[2] - q[2]) * (p[2] - q[2])) > 25.f);
            }
    }
    CHECK(&CourseOf(0) == &CourseOf(1) && &CourseOf(9) == &CourseOf(1));
    CHECK(RaceSlot(0xD, 0) == 0 && RaceSlot(0xD, 2) == 1 && RaceSlot(0xD, 3) == 2);
    CHECK(ActValueOk(kActRace, 0) && ActValueOk(kActRace, 3) && !ActValueOk(kActRace, 4) && !ActOnPlayer(kActRace));
    // the server's side alone
    {
        RaceRun run;
        run.Reset();
        const RaceCourse::Point* p = CourseOf(1).point;
        CHECK(!run.On());
        run.Move(0, true, 0.f, 0.f, 1000, 0);
        run.Start(1, 1000);
        CHECK(run.View().phase == kRaceGather && run.Clock(1000) == -28000);
        run.Tick(20999);
        CHECK(run.View().phase == kRaceGather);
        run.Tick(21000);
        CHECK(run.View().phase == kRaceGrid && run.View().entrants == 1);
        run.Move(0, true, (float)p[0].x, (float)p[0].z, 25000, 0);  // before the start nothing counts
        CHECK(run.View().passed[0] == 0);
        run.Tick(29000);
        CHECK(run.View().phase == kRaceRun);
        run.Move(1, true, (float)p[0].x, (float)p[0].z, 29050, 0);  // who takes no part passes nothing
        CHECK(run.View().passed[1] == 0);
        // a point is passed on the way between two states, and never two at once out of their order
        run.Move(0, true, (float)p[0].x - 290.f, (float)p[0].z, 29100, 0);
        CHECK(run.View().passed[0] == 0);
        run.Move(0, true, (float)p[0].x + 290.f, (float)p[0].z, 29200, 0);
        CHECK(run.View().passed[0] == 1);
        run.Move(0, true, (float)p[2].x, (float)p[2].z, 29300, 0);  // (the third before the second)
        CHECK(run.View().passed[0] == 1);
        // on foot: no point, and the way back to the car is no way driven
        run.Move(0, true, (float)p[1].x - 290.f, (float)p[1].z, 30000, 0);
        run.Move(0, false, (float)p[1].x, (float)p[1].z, 30050, 0);
        CHECK(run.View().passed[0] == 1);
        run.Move(0, true, (float)p[1].x + 290.f, (float)p[1].z, 30100, 0);
        CHECK(run.View().passed[0] == 1);
        // a leap across a point is no way driven either
        run.Move(0, true, (float)p[1].x - 400.f, (float)p[1].z, 30150, 0);
        CHECK(run.View().passed[0] == 1);
        for (int i = 1; i < kRacePoints; ++i) run.Move(0, true, (float)p[i].x, (float)p[i].z, 31000u + 100u * (uint32_t)i, 0);
        CHECK(run.View().passed[0] == kRacePoints && run.View().took[0] == 32400u - 29000u && RaceViewOk(run.View()));
        run.Tick(32400);
        CHECK(run.View().phase == kRaceOver);
        run.Tick(32400 + kRaceOverMs);
        CHECK(!run.On() && run.View().took[0] == 3400u);
    }
    // the finish is timed between two states, and the driver's way to the server and back is taken off
    {
        RaceRun run;
        run.Reset();
        for (int n = 0; n < 2; ++n) run.Move(n, true, 0.f, 0.f, 0, 0);
        run.Start(2, 0);
        run.Tick(20000);
        run.Tick(28000);
        const RaceCourse::Point* p = CourseOf(2).point;
        for (int i = 0; i + 1 < kRacePoints; ++i) run.Move(0, true, (float)p[i].x, (float)p[i].z, 30000, 0), run.Move(1, true, (float)p[i].x, (float)p[i].z, 30000, 0);
        for (int n = 0; n < 2; ++n) {
            run.Move(n, true, (float)p[14].x - 200.f, (float)p[14].z, 40000, 0);
            run.Move(n, true, (float)p[14].x + 200.f, (float)p[14].z, 40100, n ? 60 : 0);
        }
        CHECK(run.View().took[0] == 12050u && run.View().took[1] == 11990u);
    }
    // nobody at the wheel: no race; the last one has a minute and a half after the first; nothing runs for ever
    {
        RaceRun run;
        run.Reset();
        run.Start(3, 0);
        run.Tick(20000);
        CHECK(!run.On());
        for (int n = 0; n < 3; ++n) run.Move(n, true, 0.f, 0.f, 0, 0);
        run.Start(3, 0);
        run.Tick(20000);
        run.Tick(28000);
        run.Tick(28000 + kRaceLimitMs - 1);
        CHECK(run.View().phase == kRaceRun);
        run.Tick(28000 + kRaceLimitMs);
        CHECK(run.View().phase == kRaceOver);
        run.Start(3, 0);
        run.Tick(20000);
        run.Tick(28000);
        for (int i = 0; i < kRacePoints; ++i) run.Move(1, true, (float)CourseOf(3).point[i].x, (float)CourseOf(3).point[i].z, 90000, 0);
        run.Tick(90000 + kRaceLastMs - 1);
        CHECK(run.View().phase == kRaceRun);
        run.Gone(0);
        run.Tick(90000 + kRaceLastMs - 1);
        CHECK(run.View().phase == kRaceRun && run.View().gone == 1);
        run.Tick(90000 + kRaceLastMs);
        CHECK(run.View().phase == kRaceOver);
        // everybody left has finished: over at once
        run.Start(3, 0);
        for (int n = 0; n < 3; ++n) run.Move(n, n < 2, 0.f, 0.f, 0, 0);
        run.Tick(20000);
        run.Tick(28000);
        for (int i = 0; i < kRacePoints; ++i) run.Move(1, true, (float)CourseOf(3).point[i].x, (float)CourseOf(3).point[i].z, 90000, 0);
        run.Tick(90001);
        CHECK(run.View().phase == kRaceRun && run.View().entrants == 3);
        run.Gone(0);
        run.Tick(90002);
        CHECK(run.View().phase == kRaceOver);
        // the number of a race is never 0
        for (int i = 0; i < 300; ++i) {
            run.Start(1, 0);
            CHECK(run.View().id != 0);
        }
    }
    // the order of the drivers
    {
        RaceView v = {};
        v.id = 1; v.course = 1; v.phase = kRaceRun; v.entrants = 15;
        const RaceCourse::Point* p = CourseOf(1).point;
        v.passed[0] = 3; v.passed[1] = kRacePoints; v.took[1] = 90000; v.passed[2] = 3; v.passed[3] = kRacePoints; v.took[3] = 80000;
        const float x[4] = {(float)p[3].x + 500.f, 0.f, (float)p[3].x + 100.f, 0.f}, z[4] = {(float)p[3].z, 0.f, (float)p[3].z, 0.f};
        bool known[4] = {true, true, true, true};
        int order[4];
        CHECK(RaceOrder(v, x, z, known, order) == 4 && order[0] == 3 && order[1] == 1 && order[2] == 2 && order[3] == 0);
        known[2] = false;
        CHECK(RaceOrder(v, x, z, known, order) == 4 && order[2] == 0 && order[3] == 2);
        v.passed[2] = 4;
        CHECK(RaceOrder(v, x, z, known, order) == 4 && order[2] == 2);
        v.entrants = 5;
        CHECK(RaceOrder(v, x, z, known, order) == 2 && order[0] == 2 && order[1] == 0);
    }
    // whole races over the wire: the server, two callers who drive and one on foot
    for (int pass = 0; pass < 4; ++pass) {
        const int course = pass % 3 + 1;
        StartSession(3, pass == 1);
        Node& host = g_n[0];
        RaceView v;
        int32_t clock;
        CHECK(!host.S().Race(&v, &clock, g_now) && !g_n[1].S().Race(&v, &clock, g_now));
        CHECK(g_n[1].S().Act(kActRace, 0, g_now, 1) == Session::kActNoRight && host.S().Act(kActRace, 0, g_now, 4) == Session::kActNoRight);
        for (int n = 0; n < 3; ++n) AtStart(g_n[n], course, n);
        Rounds(4);
        if (pass == 2) {  // an administrator among the callers calls it
            CHECK(host.S().SetAdmin(2, true));
            Rounds(3);
            CHECK(g_n[2].S().Act(kActRace, 0, g_now, (uint32_t)course) == Session::kActSent);
            Rounds(2);
        } else {
            CHECK(host.S().Act(kActRace, 0, g_now, (uint32_t)course) == Session::kActDone);
        }
        Rounds(8);
        for (int n = 0; n < 4; ++n) {
            CHECK(News(g_n[n], NetEvent::kRaceCalled) == 1 && g_n[n].Last(NetEvent::kRace)->b == course);
            CHECK(g_n[n].S().Race(&v, &clock, g_now) && v.phase == kRaceGather && v.course == course && clock < -(int32_t)kRaceGridMs);
        }
        Rounds(400);
        for (int n = 0; n < 4; ++n) {
            CHECK(News(g_n[n], NetEvent::kRaceLined) == 1 && g_n[n].S().Race(&v, &clock, g_now) && v.phase == kRaceGrid && v.entrants == 7);
            int32_t theirs;
            CHECK(host.S().Race(&v, &theirs, g_now) && abs(theirs - clock) <= 50);
        }
        for (int guard = 0; guard < 300 && !News(host, NetEvent::kRaceGo); ++guard) Rounds(1);
        CHECK(News(host, NetEvent::kRaceGo) == 1 && host.S().Race(&v, &clock, g_now) && clock >= 0 && clock <= 100);
        Driver d[3];
        const float speed[3] = {10.f, 14.f, 12.f};
        for (int n = 0; n < 3; ++n) d[n].speed = speed[n];
        if (pass == 3) d[0].speed = 0.f;  // one never moves
        for (int guard = 0; guard < 4000 && !News(host, NetEvent::kRaceEnded); ++guard) {
            for (int n = 0; n < 3; ++n) d[n].Go(course, &g_n[n].mine);
            const int done = News(host, NetEvent::kRaceDone);
            Rounds(1);
            if (News(host, NetEvent::kRaceDone) > done && host.S().Race(&v, &clock, g_now)) {  // the time is the server's clock at the finish
                const int who = host.Last(NetEvent::kRace)->a == NetEvent::kRaceDone ? host.Last(NetEvent::kRace)->who : -1;
                CHECK(who < 0 || abs((int)v.took[who] - clock) <= 150);
            }
            if (guard == 300) {  // on the way everybody sees the same order
                int order[4];
                for (int n = 0; n < 4; ++n) CHECK(g_n[n].S().Race(&v, &clock, g_now) && g_n[n].S().RacePlaces(v, order) == 3 && order[0] == 1 && order[1] == 2 && order[2] == 0);
            }
            if (pass == 3 && guard == 1200) g_n[1].on = g_n[1].on && !News(host, NetEvent::kRaceDone, 1);
        }
        Rounds(6);
        for (int n = 0; n < 4; ++n) {
            if (!g_n[n].on) continue;
            CHECK(News(g_n[n], NetEvent::kRaceGo) == 1 && News(g_n[n], NetEvent::kRaceEnded) == 1 && News(g_n[n], NetEvent::kRaceOff) == 0);
            for (int k = 0; k < 3; ++k) CHECK(News(g_n[n], NetEvent::kRaceDone, k) == (d[k].speed > 0.f ? 1 : 0));
            CHECK(News(g_n[n], NetEvent::kRaceDone, 3) == 0);
            RaceView w;
            CHECK(host.S().Race(&v, &clock, g_now) && g_n[n].S().Race(&w, &clock, g_now) && !memcmp(v.took, w.took, sizeof v.took) && w.phase == kRaceOver && RaceViewOk(w));
            CHECK(v.took[1] && v.took[2] && v.took[1] < v.took[2] && (pass == 3 ? !v.took[0] : v.took[2] < v.took[0]));
        }
        Rounds(400);
        for (int n = 0; n < 4; ++n) CHECK(!g_n[n].on || (!g_n[n].S().Race(&v, &clock, g_now) && News(g_n[n], NetEvent::kRaceOff) == 0));
        const size_t quiet = g_sent.size();
        Rounds(100);
        CHECK(CountSent(quiet, kRaceMark) == 0);  // no race: not a word about it
    }
    // called off, called anew, a driver who leaves, one who comes in the middle, a server that falls silent
    {
        StartSession(3);
        Node& host = g_n[0];
        RaceView v;
        int32_t clock;
        for (int n = 0; n < 3; ++n) AtStart(g_n[n], 1, n);
        Rounds(4);
        host.S().Act(kActRace, 0, g_now, 1);
        Rounds(100);
        host.S().Act(kActRace, 0, g_now, 0);
        Rounds(30);
        for (int n = 0; n < 4; ++n) CHECK(!g_n[n].S().Race(&v, &clock, g_now) && News(g_n[n], NetEvent::kRaceOff) == 1);
        host.S().Act(kActRace, 0, g_now, 1);
        Rounds(50);
        host.S().Act(kActRace, 0, g_now, 2);  // another one instead
        Rounds(20);
        for (int n = 0; n < 4; ++n) CHECK(g_n[n].S().Race(&v, &clock, g_now) && v.course == 2 && clock < -26000 && News(g_n[n], NetEvent::kRaceCalled) == 3);
        // a passenger and somebody elsewhere take no part
        g_n[1].mine.passenger = true;
        g_n[2].mine.zone[0] = 5;
        Rounds(560);
        CHECK(host.S().Race(&v, &clock, g_now) && v.phase == kRaceRun && v.entrants == 1);
        g_n[3].S().Leave(g_now);
        Rounds(10);
        g_n[3].events.clear();
        g_n[3].S().Join(host.ip, host.port, g_now);
        Rounds(20);
        CHECK(g_n[3].S().Race(&v, &clock, g_now) && v.phase == kRaceRun && News(g_n[3], NetEvent::kRaceCalled) == 0 && News(g_n[3], NetEvent::kRaceGo) == 0);
        // forged: without the key, from elsewhere, with numbers that cannot be; and a caller cannot send the server one
        const Datagram real = LastSent(0, 2, kRaceMark);
        WireRace w;
        memcpy(&w, real.data, sizeof w);
        const auto refused = [&](WireRace f, uint32_t ip, uint16_t port) {
            RaceView before, after;
            int32_t a, b;
            g_n[2].S().Race(&before, &a, g_now);
            Inject(g_n[2], &f, sizeof f, ip, port);
            g_n[2].S().Race(&after, &b, g_now);
            g_now += 200;
            return !memcmp(&before, &after, sizeof before) && a == b;
        };
        WireRace f = w;
        f.passed[0] = 5;
        f.key ^= 1u;
        CHECK(refused(f, host.ip, host.port));
        f.key = w.key;
        CHECK(refused(f, g_n[1].ip, g_n[1].port));
        f = w; f.course = 4; CHECK(refused(f, host.ip, host.port));
        f = w; f.course = 0; CHECK(refused(f, host.ip, host.port));
        f = w; f.id = 0; CHECK(refused(f, host.ip, host.port));
        f = w; f.phase = 9; CHECK(refused(f, host.ip, host.port));
        f = w; f.entrants = 0xFF; CHECK(refused(f, host.ip, host.port));
        f = w; f.passed[0] = 200; CHECK(refused(f, host.ip, host.port));
        f = w; f.passed[0] = kRacePoints; CHECK(refused(f, host.ip, host.port));  // at the finish without a time
        f = w; f.took[0] = 5; CHECK(refused(f, host.ip, host.port));              // a time without the finish
        f = w; f.passed[3] = 2; CHECK(refused(f, host.ip, host.port));            // a point of somebody who takes no part
        f = w; f.passed[0] = 15; f.took[0] = 0xFFFFFFFFu; CHECK(refused(f, host.ip, host.port));
        f = w; f.passed[0] = 3; f.clock = 0x7FFFFFFF; CHECK(refused(f, host.ip, host.port));
        f = w; f.passed[0] = 3; f.clock = -100000; CHECK(refused(f, host.ip, host.port));
        f = w; f.phase = kRaceGather; CHECK(refused(f, host.ip, host.port));      // back in time
        const RaceView hostView = (host.S().Race(&v, &clock, g_now), v);
        WireRace up = w;
        up.phase = kRaceOver;
        up.key = LastSent(2, 0, kStateMark).size ? [&] { WireState st; const Datagram d = LastSent(2, 0, kStateMark); memcpy(&st, d.data, sizeof st); return st.key; }() : 0u;
        Inject(host, &up, sizeof up, g_n[2].ip, g_n[2].port);
        CHECK(host.S().Race(&v, &clock, g_now) && !memcmp(&v, &hostView, sizeof v));
        // a real one overtaken by a later one takes no point back
        g_n[0].mine.carPos[0] = (float)CourseOf(2).point[0].x;
        g_n[0].mine.carPos[2] = (float)CourseOf(2).point[0].z;
        Rounds(10);
        CHECK(g_n[2].S().Race(&v, &clock, g_now) && v.passed[0] == 1);
        CHECK(refused(w, host.ip, host.port));
        // a flood of them is cut short
        for (int i = 0; i < 500; ++i) {
            w.passed[0] = 1;
            Inject(g_n[2], &w, sizeof w, host.ip, host.port);
        }
        w.passed[0] = 2;
        Inject(g_n[2], &w, sizeof w, host.ip, host.port);
        CHECK(g_n[2].S().Race(&v, &clock, g_now) && v.passed[0] == 1);
        // silence: after four seconds there is no race for the caller
        host.on = false;
        Rounds(70);
        CHECK(g_n[2].S().Race(&v, &clock, g_now));
        Rounds(20);
        CHECK(!g_n[2].S().Race(&v, &clock, g_now));
    }
    // the driver in front leaves: the race goes on without him, and whoever takes his number drives no race of his
    {
        StartSession(3);
        Node& host = g_n[0];
        RaceView v;
        int32_t clock;
        for (int n = 1; n < 3; ++n) AtStart(g_n[n], 3, n);
        Rounds(4);
        host.S().Act(kActRace, 0, g_now, 3);
        Rounds(570);
        CHECK(host.S().Race(&v, &clock, g_now) && v.phase == kRaceRun && v.entrants == 6);
        g_n[1].S().Leave(g_now);
        Rounds(8);
        CHECK(host.S().Race(&v, &clock, g_now) && v.phase == kRaceRun && v.gone == 2);
        g_n[4].S().Join(host.ip, host.port, g_now);
        AtStart(g_n[4], 3, 1);
        g_n[4].mine.carPos[0] = (float)CourseOf(3).point[0].x;
        g_n[4].mine.carPos[2] = (float)CourseOf(3).point[0].z;
        Rounds(20);
        CHECK(g_n[4].S().me() == 1 && host.S().Race(&v, &clock, g_now) && v.passed[1] == 0);
        g_n[2].S().Leave(g_now);
        Rounds(8);
        CHECK(host.S().Race(&v, &clock, g_now) && v.phase == kRaceOver);
        // a session that ends takes its race with it
        host.S().Host(g_now);
        CHECK(!host.S().Race(&v, &clock, g_now));
    }
}

// The bots' way (tools/nettrail.h): only where the player has been, a few steps behind him.
static float FromWay(const float (*way)[3], int n, const float p[3]) {
    float best = 1e9f;
    for (int i = 0; i + 1 < n; ++i) {
        const float ax = way[i + 1][0] - way[i][0], az = way[i + 1][2] - way[i][2], len = ax * ax + az * az;
        float k = len > 0.f ? ((p[0] - way[i][0]) * ax + (p[2] - way[i][2]) * az) / len : 0.f;
        k = k < 0.f ? 0.f : k > 1.f ? 1.f : k;
        const float x = p[0] - way[i][0] - ax * k, z = p[2] - way[i][2] - az * k, d = sqrtf(x * x + z * z);
        if (d < best) best = d;
    }
    return best;
}
static void TrailTests() {
    // round three corners of a counter, 15 units a second, then he stands
    static const float way[5][3] = {{0, 0, 0}, {60, 0, 0}, {60, 5, 40}, {0, 5, 40}, {0, 5, 90}};
    const unsigned zone[3] = {1, 2, 3};
    static Trail t;
    float me[3] = {0, 0, 0};
    int leg = 0;
    float worst = 0.f, fastest = 0.f, closest = 1e9f, most = 0.f;
    t.Hear(me, 1.5f, zone, 5.f);
    CHECK(fabsf(Trail::Apart(t.at, me) - 5.f) < 0.01f);
    for (int k = 0; k < 600; ++k) {
        float left = 15.f * 0.05f;
        while (leg < 4 && left > 0.f) {
            const float d = Trail::Apart(me, way[leg + 1]);
            if (d <= left) { for (int i = 0; i < 3; ++i) me[i] = way[leg + 1][i]; left -= d; ++leg; continue; }
            for (int i = 0; i < 3; ++i) me[i] += (way[leg + 1][i] - me[i]) * (left / d);
            left = 0.f;
        }
        t.Hear(me, 0.f, zone, 5.f);
        const float was[3] = {t.at[0], t.at[1], t.at[2]};
        t.Step(0.05f, 9.f);
        const float step = Trail::Apart(was, t.at);
        if (step > fastest) fastest = step;
        if (k < 40) continue;  // (it still comes from beside him)
        const float off = FromWay(way, 5, t.at), d = Trail::Apart(t.at, me);
        if (off > worst) worst = off;
        if (d < closest) closest = d;
        if (t.Behind() > most) most = t.Behind();
    }
    CHECK(worst < 1.f);      // (a corner is cut by less than the points are apart)
    CHECK(fastest <= Trail::kFastest * 0.05f + 0.01f);
    CHECK(closest > 6.f && most < 24.f);
    CHECK(!t.moves && fabsf(t.Behind() - 9.f) < 1.5f);
    // he comes back the way he came: it lets him pass and does not end inside him
    for (int k = 0; k < 200; ++k) {
        if (me[2] > 81.f && Trail::Apart(t.at, me) > 7.f) me[2] -= 0.275f;  // (the figure is solid: netbody.h)
        t.Hear(me, 3.1f, zone, 5.f);
        t.Step(0.05f, 9.f);
    }
    t.Step(0.05f, 9.f);
    const float rest = Trail::Apart(t.at, me);
    printf("trail: off the way %.2f, step %.2f, closest %.1f, most behind %.1f, after he came back %.1f\n", worst, fastest, closest, most, rest);
    CHECK(rest > 6.5f && rest < 9.f);
    // a door: beside him in the new place at once
    const float inside[3] = {500, 0, 500};
    const unsigned other[3] = {1, 2, 4};
    t.Hear(inside, 0.f, other, -5.f);
    CHECK(fabsf(Trail::Apart(t.at, inside) - 5.f) < 0.01f && !t.moves);
}

// The co-op story's channel inside a session (the channel itself has its own test).
static void StoryTests() {
    StartSession(3, false);
    Node& host = g_n[0];
    StoryMsg m = {};
    int from = -1;
    m.kind = 40;
    CHECK(!g_n[1].S().StoryWith(0) && !host.S().TellStory(1, m) && !host.S().NextStory(&from, &m));   // off when a session starts
    m.b = 5;
    CHECK(g_n[1].S().TellStory(0, m));  // told early: it waits until the server opens the channel
    Rounds(20);
    CHECK(CountSent(0, kStoryMark) == 0);
    {   // enemies told to a server that plays no story: neither taken nor passed on, though the key is right
        WireState w;
        memcpy(&w, LastSent(1, 0, kStateMark).data, sizeof w);
        WireFoes p = WireFoes(), q;
        p.mark = kFoesMark; p.version = kVersion; p.key = w.key; p.count = 1; p.area = 5; p.foe[0].key = 11; p.foe[0].to = 0xFF;
        Inject(host, &p, FoesSize(1), g_n[1].ip, g_n[1].port);
        CHECK(!host.S().NextFoes(&q) && CountSent(0, kFoesMark) == 0);
    }
    host.S().SetStory(true, g_now);
    Rounds(60);
    for (int c = 1; c <= 3; ++c) CHECK(host.S().StoryWith(c) && g_n[c].S().StoryWith(0));
    CHECK(host.S().NextStory(&from, &m) && from == 1 && m.who == 1 && m.b == 5 && !host.S().NextStory(&from, &m));
    // a caller cannot speak for another one: the server writes whose it is
    m.who = 3;
    CHECK(g_n[2].S().TellStory(0, m));
    for (int c = 1; c <= 3; ++c)
        for (uint32_t k = 0; k < 500; ++k) { StoryMsg x = {}; x.kind = 41; x.b = k; x.c = (uint32_t)c; CHECK(host.S().TellStory(c, x)); }
    int got[4] = {0};
    for (int r = 0; r < 200; ++r) {
        Rounds(1);
        for (int c = 1; c <= 3; ++c)
            while (g_n[c].S().NextStory(&from, &m)) { CHECK(from == 0 && m.b == (uint32_t)got[c] && m.c == (uint32_t)c); ++got[c]; }
    }
    CHECK(got[1] == 500 && got[2] == 500 && got[3] == 500);
    CHECK(host.S().NextStory(&from, &m) && from == 2 && m.who == 2);
    // a datagram without the key, from another address, cut short or claiming more than it holds
    WireStory w = {};
    w.mark = kStoryMark; w.version = kVersion; w.epoch = 99; w.first = 1; w.count = 1; w.msg[0].kind = 42;
    const int one = (int)(sizeof w - sizeof w.msg + sizeof(StoryMsg));
    Inject(host, &w, one, g_n[1].ip, g_n[1].port);
    Inject(g_n[1], &w, one, host.ip, host.port);
    WireState real;
    memcpy(&real, LastSent(1, 0, kStateMark).data, sizeof real);
    w.key = real.key;
    Inject(host, &w, one, g_n[1].ip + 9, g_n[1].port);
    Inject(host, &w, one - 3, g_n[1].ip, g_n[1].port);
    w.count = 40;
    Inject(host, &w, one, g_n[1].ip, g_n[1].port);
    Rounds(10);
    CHECK(!host.S().NextStory(&from, &m) && !g_n[1].S().NextStory(&from, &m));
    CHECK(host.Count(NetEvent::kStoryLost) == 0 && host.Count(NetEvent::kFlood) == 0);
    // the enemies: a caller's go through the server to the other two, under the number the server knows him by
    {
        WireFoes p = WireFoes(), q;
        p.count = 2; p.area = 5; p.seq = 7; p.who = 3;
        p.foe[0].key = 11; p.foe[1].key = 12; p.foe[0].to = p.foe[1].to = 0xFF; p.foe[1].pos[2] = 40.f;
        g_n[1].S().SendFoes(p);
        Rounds(3);
        CHECK(host.S().NextFoes(&q) && q.who == 1 && q.count == 2 && q.foe[1].pos[2] == 40.f && !host.S().NextFoes(&q));
        CHECK(g_n[2].S().NextFoes(&q) && q.who == 1 && q.seq == 7 && g_n[3].S().NextFoes(&q) && q.who == 1 && !g_n[1].S().NextFoes(&q));
        host.S().SendFoes(p);
        Rounds(3);
        for (int c = 1; c <= 3; ++c) CHECK(g_n[c].S().NextFoes(&q) && q.who == 0 && !g_n[c].S().NextFoes(&q));
        // without the key, cut short, with a place that is no number
        WireFoes bad = p;
        bad.mark = kFoesMark; bad.version = kVersion; bad.key = 0;
        Inject(host, &bad, FoesSize(2), g_n[1].ip, g_n[1].port);
        bad.key = real.key;
        Inject(host, &bad, FoesSize(2) - 4, g_n[1].ip, g_n[1].port);
        const uint32_t nan = 0x7FC00000u;
        memcpy(&bad.foe[0].pos[0], &nan, 4);
        Inject(host, &bad, FoesSize(2), g_n[1].ip, g_n[1].port);
        CHECK(!host.S().NextFoes(&q));
        // a flood of them does not reach the others
        bad.foe[0].pos[0] = 0;
        const int before = CountSent(0, kFoesMark);
        for (int k = 0; k < 500; ++k) Inject(host, &bad, FoesSize(2), g_n[1].ip, g_n[1].port);
        CHECK(CountSent(0, kFoesMark) - before <= 2 * 31);
        int kept = 0;
        while (host.S().NextFoes(&q)) ++kept;
        CHECK(kept == 8);
    }
    // a player leaves: nothing is told to an empty place
    g_n[3].S().Leave(g_now);
    Rounds(10);
    CHECK(!host.S().StoryWith(3) && !host.S().TellStory(3, m) && host.S().StoryWith(1));
}

int main() {
    // ---- sizes are part of the protocol
    CHECK(sizeof(WireQuery) == 96 && sizeof(WireBye) == 16 && sizeof(WireKey) == 24);
    CHECK(sizeof(WireState) == 192 && sizeof(WireChat) == 208 && sizeof(WireInfo) == 92);
    CHECK(OurMark(kStateMark) && OurMark(kByeMark) && OurMark(kKeyMark) && !OurMark(0x12345678u));

    // ---- a state survives the wire
    {
        NetPeerState s = At(10.f, -20.f, 1.5f);
        s.zone[0] = 3; s.zone[1] = 4; s.zone[2] = 5;
        s.kind = 2; s.motion = 0x2421; s.suit = 12; s.inCar = true; s.car = 77; s.weapon = 0x18; s.layerMotion = 0x2524; s.motionFrame = 12.5f; s.motionRate = 1.25f;
        s.layerOn = true; s.waistOn = true; s.paused = true; s.passenger = true; s.layerSeq = 7; s.shots = 9; s.waist[3] = 1.f;
        s.carPos[1] = 4.f; s.carRot[1] = -3.f; s.carSpeed = -12.5f; s.carSteer = 0.3f; s.carLamps = 0xFFFFFFFFu;
        WireState w = {};
        ToWire(s, &w);
        CHECK(ValidState(w));
        NetPeerState r = {};
        FromWire(w, &r);
        CHECK(r.zone[2] == 5 && r.kind == 2 && r.motion == 0x2421 && r.suit == 12 && r.inCar && r.car == 77 && r.weapon == 0x18);
        CHECK(r.layerOn && r.waistOn && r.paused && r.passenger && r.layerSeq == 7 && r.shots == 9 && r.waist[3] == 1.f && r.carRot[1] == -3.f);
        CHECK(Near(r.pos[0], 10.f) && Near(r.pos[2], -20.f) && Near(r.yaw, 1.5f));
        CHECK(Near(r.carSpeed, -12.5f) && Near(r.carSteer, 0.3f) && r.carLamps == kCarLampBits);  // only the lamp bits pass
        // each bad value is refused
        WireState b = w; b.version = kVersion - 1; CHECK(!ValidState(b));
        b = w; b.mark = kChatMark; CHECK(!ValidState(b));
        b = w; b.pos[1] = NAN; CHECK(!ValidState(b));
        b = w; b.pos[0] = INFINITY; CHECK(!ValidState(b));
        b = w; b.carPos[2] = 2.0e6f; CHECK(!ValidState(b));
        b = w; b.yaw = 1000.f; CHECK(!ValidState(b));
        b = w; b.suit = 41; CHECK(!ValidState(b));
        b = w; b.suit = -1; CHECK(!ValidState(b));
        b = w; b.motion = 0x10000; CHECK(!ValidState(b));
        b = w; b.weapon = 0x16E; CHECK(!ValidState(b));
        b = w; b.kind = 4; CHECK(!ValidState(b));
        b = w; b.car = 0x10000; CHECK(!ValidState(b));
        b = w; b.waist[0] = 1.5f; CHECK(!ValidState(b));
        b = w; b.layerMotion = -2; CHECK(!ValidState(b));
        b = w; b.carSpeed = NAN; CHECK(!ValidState(b));
        b = w; b.carSteer = 9.f; CHECK(!ValidState(b));
        b = w; b.clock = 86400; CHECK(!ValidState(b));
        b = w; b.clock = 43200; CHECK(ValidState(b));
        b = w; b.weather = 16; CHECK(!ValidState(b));
        b = w; b.weather = 0x85; CHECK(ValidState(b));
        b = w; b.motionRate = NAN; CHECK(!ValidState(b));
        CHECK(Near(r.motionFrame, 12.5f) && Near(r.motionRate, 1.25f) && r.layerMotion == 0x2524);
        // a number that is not a character's motion is not passed on
        b = w; b.motion = 0x29D3; b.layerMotion = 5;
        NetPeerState odd = {};
        FromWire(b, &odd);
        CHECK(ValidState(b) && odd.motion == -1 && odd.layerMotion == -1 && !odd.layerOn);
        CHECK(CharacterMotion(0x2413) && CharacterMotion(0x2A65) && !CharacterMotion(0x29D4) && !CharacterMotion(0x3000) && !CharacterMotion(-1));
        // exactly the game's character motion files: York's own, the residents' (his motion at the wheel is one of theirs),
        // the scenes', the late additions at the end of the index
        CHECK(CharacterMotion(0x2471) && CharacterMotion(0x2590) && CharacterMotion(0x2554) && CharacterMotion(0x2DC9) && CharacterMotion(0x4107) && CharacterMotion(0x4112));
        // ... and none of what else lies between them: the game's text file, textures and layouts of the mini games, the
        // folders themselves, the car doors, the menu's and the backgrounds' motions
        CHECK(!CharacterMotion(0x2400) && !CharacterMotion(0x2403) && !CharacterMotion(0x2404) && !CharacterMotion(0x2411) && !CharacterMotion(0x2412));
        CHECK(!CharacterMotion(0x2555) && !CharacterMotion(0x2556) && !CharacterMotion(0x25DD) && !CharacterMotion(0x2A2F) && !CharacterMotion(0x2BF1));
        CHECK(!CharacterMotion(0x29D0) && !CharacterMotion(0x29DF) && CharacterMotion(0x29CF) && CharacterMotion(0x29E0));
        CHECK(!CharacterMotion(0x2DCA) && !CharacterMotion(0x2DCB) && !CharacterMotion(0x2DE0) && !CharacterMotion(0x4106) && !CharacterMotion(0x4113) && !CharacterMotion(0xFFFF));
        int motions = 0;
        for (int id = -10; id < 0x12000; ++id) motions += CharacterMotion(id) ? 1 : 0;
        CHECK(motions == 2447);  // 2484 motion files under UPDATA/MOTION less 16 doors, 9 of the menu, 12 of the backgrounds
        // a weapon is a weapon; anything else York carries is not put into a figure's hand
        b = w; b.weapon = 74;  // a first aid kit
        FromWire(b, &odd);
        CHECK(ValidState(b) && odd.weapon == 0);
        CHECK(WeaponItem(1) && WeaponItem(30) && WeaponItem(34) && WeaponItem(63) && !WeaponItem(0) && !WeaponItem(31) && !WeaponItem(33) && !WeaponItem(64) && !WeaponItem(0x16D) && !WeaponItem(-1));
        // a waist's turn that is no turn is not passed on; a frame or a rate no motion has is replaced
        b = w; b.waist[0] = b.waist[1] = b.waist[2] = b.waist[3] = 1.f;
        FromWire(b, &odd);
        CHECK(ValidState(b) && !odd.waistOn);
        b = w; b.waist[3] = 0.f;
        FromWire(b, &odd);
        CHECK(ValidState(b) && !odd.waistOn);
        b = w; b.motionFrame = 900000.f; b.motionRate = -3.f;
        FromWire(b, &odd);
        CHECK(ValidState(b) && odd.motionFrame == -1.f && odd.motionRate == 1.f);
        b = w; b.motionRate = 50.f;
        FromWire(b, &odd);
        CHECK(ValidState(b) && odd.motionRate == 1.f);
    }

    // ---- numbers of the states
    CHECK(NewerSeq(5, 4) && !NewerSeq(4, 4) && !NewerSeq(3, 4));
    CHECK(NewerSeq(1, 0xFFFFFFFFu));          // the number wrapped round
    CHECK(NewerSeq(1, 5000));                 // far behind: the other game started again
    CHECK(!NewerSeq(4000, 5000));             // a late one

    // ---- between two states the figure is on the line between them
    {
        SnapBuffer b;
        NetPeerState out = {};
        CHECK(!b.Sample(1000, 100, &out));
        // his clock is 5000 ms ahead of ours; states every 50 ms, each takes 20 ms to arrive; he walks 1 unit per state along x
        for (int i = 0; i <= 10; ++i) b.Push(6000 + i * 50, 1020 + i * 50, At((float)i, 0.f));
        // our clock 1320: his 6300 was sent then (delta = -4980 with the 20 ms on the way: his time = now + 4980 - delay)
        CHECK(b.Sample(1420, 100, &out));     // his time 6300: the state number 6
        CHECK(Near(out.pos[0], 6.f, 0.05f));
        CHECK(b.Sample(1445, 100, &out));     // half way to the next
        CHECK(Near(out.pos[0], 6.5f, 0.05f));
        CHECK(b.Sample(900, 100, &out) && Near(out.pos[0], 0.f));  // before everything: the oldest
    }

    // ---- uneven arrival does not show: the sender's clock decides, not the moment of arrival
    {
        SnapBuffer b;
        const int late[8] = {0, 30, 5, 45, 0, 20, 40, 10};
        for (int i = 0; i < 8; ++i) b.Push(100 + i * 50, 1000 + i * 50 + late[i], At((float)i * 2.f, 0.f));
        NetPeerState out = {};
        float last = -1.f;
        bool even = true;
        for (uint32_t now = 1120; now <= 1400; now += 10) {
            CHECK(b.Sample(now, 100, &out));
            if (last >= 0.f && !Near(out.pos[0] - last, 0.4f, 0.02f)) even = false;  // 2 units per 50 ms = 0.4 per 10 ms
            last = out.pos[0];
        }
        CHECK(even);
    }

    // ---- a route that got longer for good is followed within a few seconds (no lasting stutter)
    {
        SnapBuffer b;
        NetPeerState out = {};
        uint32_t sent = 1000;
        for (int i = 0; i < 40; ++i, sent += 50) b.Push(sent, sent + 20, At((float)i, 0.f));     // 20 ms on the way
        for (int i = 40; i < 200; ++i, sent += 50) b.Push(sent, sent + 320, At((float)i, 0.f));   // 320 ms from now on
        // eight seconds later the figure is again 100 ms behind the newest state, not 300 ms ahead of anything known
        const uint32_t now = sent - 50 + 320;
        CHECK(b.Sample(now + 100, 100, &out) && Near(out.pos[0], 199.f, 0.6f));
        CHECK(b.Age(now) <= 5);
    }

    // ---- nothing newer: the last movement is carried on for a quarter of a second, then the figure stands
    {
        SnapBuffer b;
        b.Push(1000, 1000, At(0.f, 0.f));
        b.Push(1050, 1050, At(1.f, 0.f));
        NetPeerState out = {};
        CHECK(b.Sample(1150 + 100, 100, &out) && Near(out.pos[0], 3.f, 0.05f));   // 100 ms past the newest
        CHECK(b.Sample(1050 + 250 + 100, 100, &out) && Near(out.pos[0], 6.f, 0.05f));
        CHECK(b.Sample(1050 + 2000 + 100, 100, &out) && Near(out.pos[0], 6.f, 0.05f));  // no farther
        // a paused player is not carried on
        NetPeerState p = At(2.f, 0.f);
        p.paused = true;
        b.Push(1100, 1100, p);
        CHECK(b.Sample(1500, 100, &out) && Near(out.pos[0], 2.f) && out.paused);
    }

    // ---- a jump (a door, a car, another place) is not walked through
    {
        SnapBuffer b;
        b.Push(1000, 1000, At(0.f, 0.f));
        b.Push(1050, 1050, At(500.f, 0.f));
        NetPeerState out = {};
        CHECK(b.Sample(1025 + 100, 100, &out) && Near(out.pos[0], 0.f));
        CHECK(b.Sample(1050 + 100, 100, &out) && Near(out.pos[0], 500.f));
        NetPeerState car = At(500.f, 0.f);
        car.inCar = true;
        b.Push(1100, 1100, car);
        CHECK(b.Sample(1075 + 100, 100, &out) && !out.inCar);
        CHECK(b.Sample(1100 + 100, 100, &out) && out.inCar);
    }

    // ---- a turn goes the short way round
    {
        SnapBuffer b;
        b.Push(1000, 1000, At(0.f, 0.f, 3.0f));
        b.Push(1100, 1100, At(0.f, 0.f, -3.0f));
        NetPeerState out = {};
        CHECK(b.Sample(1050 + 100, 100, &out));
        CHECK(fabsf(out.yaw) > 3.0f);  // through pi, not through zero
        CHECK(Near(AngleStep(3.0f, -3.0f), 0.2832f, 0.001f) && Near(AngleStep(0.f, 1.f), 1.f));
    }

    // ---- late and repeated states are dropped; a restarted game is taken
    {
        SnapBuffer b;
        b.Push(1000, 1000, At(0.f, 0.f));
        b.Push(1100, 1100, At(2.f, 0.f));
        b.Push(1050, 1110, At(99.f, 0.f));   // late
        b.Push(1100, 1120, At(98.f, 0.f));   // again
        NetPeerState out = {};
        CHECK(b.Sample(1050 + 100, 100, &out) && Near(out.pos[0], 1.f, 0.05f));
        b.Push(4000000000u, 400000, At(7.f, 0.f));  // a clock far from the one before: another computer, or his started again
        CHECK(b.Sample(400200, 100, &out) && Near(out.pos[0], 7.f));
        CHECK(b.Age(400100) == 100);
    }

    // ---- more states than the buffer holds
    {
        SnapBuffer b;
        for (int i = 0; i < 500; ++i) b.Push(1000 + i * 50, 1000 + i * 50, At((float)i, 0.f));
        NetPeerState out = {};
        CHECK(b.Sample(1000 + 499 * 50 + 100, 100, &out) && Near(out.pos[0], 499.f, 0.05f));
        CHECK(b.Sample(1000 + 480 * 50 + 125, 100, &out) && Near(out.pos[0], 480.5f, 0.05f));
    }

    // ---- loss and ping
    {
        LossMeter m;
        for (uint32_t s = 1; s <= 400; ++s)
            if (s % 10 != 0) m.Took(s);      // every tenth is lost
        CHECK(m.Percent() >= 9 && m.Percent() <= 11);
        LossMeter clean;
        for (uint32_t s = 1; s <= 300; ++s) clean.Took(s);
        CHECK(clean.Percent() == 0);
        CHECK(RoundTrip(1500, 1400, 30) == 70);
        CHECK(RoundTrip(1500, 0, 30) == -1 && RoundTrip(1500, 1400, 0xFFFF) == -1 && RoundTrip(1500, 1600, 0) == -1);
    }

    // ---- anything at all may arrive: random bytes never get past the checks into the buffer with a value out of range
    {
        SnapBuffer b;
        int passed = 0;
        for (int n = 0; n < 200000; ++n) {
            WireState w;
            unsigned char* raw = (unsigned char*)&w;
            for (size_t i = 0; i < sizeof w; ++i) raw[i] = (unsigned char)Rnd();
            if (n % 2) { w.mark = kStateMark; w.version = kVersion; }
            if (n % 4 == 3) {  // mostly sane, one field random
                NetPeerState s = At(1.f, 2.f);
                ToWire(s, &w);
                raw[8 + Rnd() % (sizeof w - 8)] = (unsigned char)Rnd();
            }
            if (!ValidState(w)) continue;
            ++passed;
            NetPeerState s = {};
            FromWire(w, &s);
            CHECK(s.suit >= 0 && s.suit < 41 && s.kind >= 0 && s.kind <= 3 && (s.weapon == 0 || FigureItem(s.weapon)));
            CHECK(s.motion == -1 || CharacterMotion(s.motion));
            CHECK(s.layerMotion == -1 || (CharacterMotion(s.layerMotion)));
            CHECK(s.motionRate > 0.05f && s.motionRate < 5.f && (s.motionFrame == -1.f || (s.motionFrame >= 0.f && s.motionFrame < 65536.f)));
            CHECK(fabsf(s.pos[0]) < 1.0e6f && fabsf(s.carPos[2]) < 1.0e6f && fabsf(s.yaw) < 100.f);
            CHECK(w.who < kMaxPlayers && w.you < kMaxPlayers && s.rideWith >= -1 && s.rideWith < kMaxPlayers && (s.passenger || s.rideWith == -1));
            b.Push(w.time, Rnd(), s);
            NetPeerState out = {};
            if (b.Sample(Rnd(), 100, &out)) CHECK(fabsf(out.pos[0]) < 3.0e6f && out.pos[0] == out.pos[0]);
        }
        CHECK(passed > 1000);
    }

    // ---- the clock: a performance counter as wrapped milliseconds
    {
        CHECK(ClockMs(0, 10000000) == 0 && ClockMs(10000000, 10000000) == 1000 && ClockMs(12345, 1000) == 12345);
        CHECK(ClockMs(1, 0) == 0 && ClockMs(-5, 1000) == 0);
        // the very number for any time since the computer was switched on (the game computes with 24 bits: whole numbers only)
        const int64_t rates[5] = {1000, 3579545, 10000000, 2400000000ll, 3000000001ll};
        for (int64_t rate : rates)
            for (int i = 0; i < 4000; ++i) {
                const int64_t count = (int64_t)(((uint64_t)Rnd() << 32 | Rnd()) % ((uint64_t)rate * 86400u * 400u));
                CHECK(ClockMs(count, rate) == (uint32_t)((unsigned __int128)count * 1000u / (uint64_t)rate));
            }
        // it wraps like a 32-bit millisecond clock and never steps back or by more than the time that passed
        const int64_t perSecond = 3579545;  // an old counter's rate: not a whole number of counts a millisecond
        const int64_t day25 = (int64_t)perSecond * 86400 * 25;  // past 2^31 ms
        const int64_t day50 = (int64_t)perSecond * 86400 * 50;  // past 2^32 ms
        const int64_t bases[3] = {0, day25 - perSecond, day50 - perSecond};
        for (int64_t base : bases) {
            uint32_t last = ClockMs(base, perSecond);
            bool ok = true;
            for (int i = 1; i <= 4000; ++i) {  // two seconds in steps of half a millisecond
                const uint32_t now = ClockMs(base + (int64_t)i * perSecond / 2000, perSecond);
                if (now - last > 1u) ok = false;  // 0 or 1 ms forward, also through the wrap
                last = now;
            }
            CHECK(ok);
            CHECK(ClockMs(base + 2 * perSecond, perSecond) - ClockMs(base, perSecond) == 2000u);
        }
    }

    // ---- a restarted game is told from a late datagram by the sender's clock
    CHECK(Restarted(1, 500, 90000, 60000));      // numbers from 1 again, his clock 30 s on
    CHECK(!Restarted(499, 500, 59950, 60000));   // only late
    CHECK(!Restarted(499, 500, 60000, 60000));
    CHECK(!Restarted(501, 500, 90000, 60000));   // a newer number is simply newer
    CHECK(!Restarted(3, 500, 60400, 60000));     // within a second: could be a state that overtook another

    // ---- the frame of a looping motion is compared round the cycle
    CHECK(Near(FrameAhead(29.f, 1.f, 30, true), -2.f) && Near(FrameAhead(1.f, 29.f, 30, true), 2.f));
    CHECK(Near(FrameAhead(10.f, 4.f, 30, true), 6.f) && Near(FrameAhead(4.f, 10.f, 30, true), -6.f));
    CHECK(Near(FrameAhead(29.f, 1.f, 30, false), 28.f));  // played once: plain numbers
    {   // the frame of a motion between two states: a walk of 160 frames seen by a game, and by a game that hears of it from the
        // double, which shows it a second and a half later (two buffers, one behind the other)
        static SnapBuffer one, two;
        one.Reset();
        two.Reset();
        const auto frame = [](uint32_t t) { return (float)fmod((double)t * 0.06, 160.0); };
        float worst1 = 0.f, worst2 = 0.f, copy = 0.f;
        int jumps = 0, seen = 0;
        uint32_t sent1 = 0, sent2 = 0;
        for (uint32_t now = 10000; now < 40000; now += 9) {
            if (now - sent1 >= 45) {
                sent1 = now;
                NetPeerState s = At(1.f, 1.f);
                s.motion = 0x2413;
                s.motionFrame = frame(now);
                s.motionRate = 1.f;
                one.Push(now, now + 3 + Rnd() % 6, s);
            }
            NetPeerState a = {}, b = {};
            if (now > 12000 && now - sent2 >= 47) {
                sent2 = now;
                CHECK(one.Sample(now, 1500, &a));
                two.Push(now, now + 3 + Rnd() % 6, a);
            }
            if (now < 14000) continue;
            CHECK(one.Sample(now, 100, &a) && two.Sample(now, 100, &b));
            const float d1 = fabsf(FrameAhead(a.motionFrame, frame(now - 103), 160, true));
            const float d2 = fabsf(FrameAhead(b.motionFrame, frame(now - 1606), 160, true));
            if (d1 > worst1) worst1 = d1;
            if (d2 > worst2) worst2 = d2;
            // the figure's own copy, starting anywhere: it falls into step and is not jumped about after that
            float pace = 1.f;
            const float ahead = FrameAhead(b.motionFrame, copy, 160, true);
            if (CycleJump(ahead, &pace)) {
                copy = b.motionFrame;
                ++jumps;
            }
            copy += 9.f * 0.06f * pace;
            if (copy >= 160.f) copy -= 160.f;
            if (++seen > 300) CHECK(fabsf(ahead) < 2.5f);
        }
        CHECK(worst1 < 1.f && worst2 < 1.5f && jumps <= 1 && seen > 2000);
        // a game that stands sends the same frame: it is not carried on
        NetPeerState still = At(1.f, 1.f), out = {};
        still.motionFrame = 40.f;
        still.motionRate = 1.f;
        still.paused = true;
        one.Reset();
        one.Push(1000, 1000, still);
        CHECK(one.Sample(1200, 100, &out) && out.motionFrame == 40.f);
        float pace = 0.f;
        CHECK(!CycleJump(0.5f, &pace) && pace == 1.f && !CycleJump(10.f, &pace) && Near(pace, 1.2f) && !CycleJump(-12.f, &pace) && Near(pace, 0.8f) && CycleJump(12.5f, &pace) && CycleJump(-13.f, &pace));
        // a walk goes round and is learnt; getting into a car, played once and then held at its end, is not
        CycleWatch watch;
        int again = 0;
        for (int i = 0; i < 100; ++i) again += watch.Step(0x241E, 1, (float)fmod(i * 3.0, 70.0));
        CHECK(again == 4);
        again = 0;
        for (int i = 0; i < 100; ++i) again += watch.Step(0x2500, 0, i * 3.f < 110.f ? i * 3.f : 110.f);
        for (int i = 0; i < 20; ++i) again += watch.Step(0x2501 + i, 0, 0.f);
        again += watch.Step(0x2413, 0, 150.f) + watch.Step(0x2413, 1, 3.f) + watch.Step(0x2413, 1, -1.f) + watch.Step(0x2413, 1, 2.f);
        CHECK(again == 0);
        // stands, walks, runs: the same answer at any frame rate, though the game moves York sixty times a second at most
        for (int fps : {30, 60, 93, 144, 180}) {
            const float speeds[3] = {0.f, 5.5f, 15.f};
            for (int want = 0; want < 3; ++want) {
                PaceWatch pace = {};
                int steps = 0, wrong = 0;
                for (int i = 1; i < fps * 3; ++i) {
                    const int now = fps > 60 ? i * 60 / fps : 0, was = fps > 60 ? (i - 1) * 60 / fps : 0;
                    const float moved = fps > 60 ? (float)(now - was) * speeds[want] / 60.f : speeds[want] / (float)fps;
                    if (pace.Step(moved * 0.6f, moved * 0.8f, 1.f / (float)fps)) ++steps;
                    if (steps && pace.kind != want) ++wrong;
                }
                CHECK(steps >= 20 && steps <= 30 && wrong == 0);
            }
        }
        PaceWatch jumped = {};
        jumped.kind = 1;
        CHECK(jumped.Step(500.f, 0.f, 0.2f) && jumped.kind == 1 && !jumped.Step(1.f, 1.f, 0.f) && jumped.time == 0.f);
        // a motion the game fades into: held at its frame as long as the fade lasts, then it runs
        NetPeerState fade = At(1.f, 1.f), at = {};
        fade.motionFrame = 5.f;
        fade.motionRate = -6.f;  // a tenth of a second
        one.Reset();
        one.Push(1000, 1000, fade);
        CHECK(one.Sample(1150, 100, &at) && at.motionFrame == 5.f && Near(at.motionRate, -3.f));
        CHECK(one.Sample(1300, 100, &at) && Near(at.motionFrame, 11.f) && at.motionRate == 1.f);
        CHECK(ValidState(Sent(fade, 1, 1000)));
        // the open town is one place, and so is a level of a building whichever door one came by
        const uint32_t town1[3] = {0, 0, 26}, town2[3] = {0, 1, 9}, room1[3] = {7, 1, 2}, other[3] = {7, 2, 2}, door[3] = {7, 1, 3}, no[3] = {kNowhere, kNowhere, kNowhere};
        CHECK(SamePlace(town1, town2) && SamePlace(room1, room1) && !SamePlace(room1, other) && SamePlace(room1, door) && !SamePlace(town1, room1) && !SamePlace(town1, no));
        // health goes with a state in whole percent; what is none is "not known"
        for (int percent = -1; percent <= 102; ++percent) {
            NetPeerState h = At(1.f, 1.f), back = {};
            h.health = percent;
            h.inCar = h.paused = true;
            const WireState w = Sent(h, 1, 1000);
            FromWire(w, &back);
            CHECK(ValidState(w) && back.health == (percent >= 1 && percent <= 100 ? percent : 0) && back.inCar && back.paused && !back.passenger);
        }
        {
            WireState w = Sent(At(1.f, 1.f), 1, 1000);
            NetPeerState back = {};
            w.flags |= 0xFF00u;
            FromWire(w, &back);
            CHECK(back.health == 0);
        }
        // the torch, the menu and the sky share the same word: each comes back as it went, and none disturbs another
        for (int sky = -1; sky <= 8; ++sky)
            for (int bits = 0; bits < 16; ++bits) {
                NetPeerState h = At(1.f, 1.f), back = {};
                h.health = 77;
                h.sky = sky;
                h.light = bits & 1;
                h.tilt = sky * 40 - 100;
                h.floor = (sky * 5 + 3) & 15;
                h.busy = (sky + 1 + bits * 3) & 15;
                h.menu = bits & 2;
                h.paused = bits & 4;
                h.skyForced = bits & 8;
                const WireState w = Sent(h, 1, 1000);
                FromWire(w, &back);
                const int known = sky >= 1 && sky <= 4 ? sky : 0;
                CHECK(ValidState(w) && back.health == 77 && back.light == h.light && back.paused == h.paused && back.menu == h.menu);
                CHECK(back.floor == h.floor && back.busy == (h.light || h.busy > 13 ? 0 : h.busy));
                CHECK(back.tilt == (h.light ? (h.tilt < -127 ? -127 : h.tilt > 127 ? 127 : h.tilt) : 0));
                CHECK(back.sky == known && back.skyForced == (known && h.skyForced) && !back.inCar && !back.passenger);
            }
        {   // what an angler holds up, and his line
            NetPeerState drives = At(1.f, 1.f), back = {};
            drives.inCar = true;
            drives.busy = kBusyLine;  // (a car's place is no water)
            FromWire(Sent(drives, 1, 1000), &back);
            CHECK(back.inCar && !back.busy);
            CHECK(BusyOfCatch(0x75, 0) == 4 && BusyOfCatch(0x77, 5) == 6 && BusyOfCatch(0, 2) == 7 && BusyOfCatch(0, 7) == 12 && !BusyOfCatch(0, 1) && !BusyOfCatch(0, 8) && !BusyOfCatch(0x78, 0));
            for (int b = -2; b < 20; ++b) CHECK((CatchOf(b) != nullptr) == (b >= 4 && b <= 12) && BusyKind(b) == (b >= 4 && b <= 13 ? kBusyFishing : b));
            CHECK(CatchOf(BusyOfCatch(0, 2))->model == 0xEC9 && CatchOf(BusyOfCatch(0, 7))->model == 0xEC5 && CatchOf(BusyOfCatch(0x76, 0))->textures == 0xDA5);
            const float his[3] = {100.f, 5.f, 100.f}, near[3] = {150.f, 0.f, 90.f}, away[3] = {700.f, 0.f, 100.f}, none[3] = {NAN, 0.f, 0.f};
            CHECK(LineOk(his, near) && !LineOk(his, his) && !LineOk(his, away) && !LineOk(his, none));
        }
        {   // the rods, and what is asked of the disk for a figure
            CHECK(FigureItem(0x9F) && FigureItem(0xA0) && !FigureItem(0x9E) && !FigureItem(0xA1) && !WeaponItem(0x9F) && !WeaponItem(0xA0) && FigureItem(30) && !FigureItem(31) && !FigureItem(0));
            NetPeerState h = At(1.f, 1.f), back = {};
            h.weapon = 0xA0;
            FromWire(Sent(h, 1, 1000), &back);
            CHECK(back.weapon == 0xA0);
            for (int id = 0x2D90; id < 0x2DC0; ++id) CHECK(RodMotion(id) == 0 || (CharacterMotion(id) && RodMotion(id) >= 0x2D98 && RodMotion(id) <= 0x2DA1));
            CHECK(RodMotion(0x2DA2) == 0x2D99 && RodMotion(0x2DAE) == 0x2D98 && RodMotion(0x2DA8) == 0 && RodMotion(-1) == 0);
            static Fetches f;
            CHECK(!f.May(0, 5) && !f.May(-3, 5) && f.May(7, 5) && !f.May(7, 60004) && f.May(7, 60005) && !f.May(7, 60006));
            for (int i = 1; i < Fetches::kMax; ++i) CHECK(f.May(100 + i, 10));
            CHECK(!f.May(5000, 11) && f.count == Fetches::kMax && f.May(7, 200000));
        }
        {   // in the menu while the game behind it goes on
            WireState w = Sent(At(1.f, 1.f), 1, 1000);
            NetPeerState back = {};
            w.flags |= 0x40u;
            FromWire(w, &back);
            CHECK(back.menu && !back.paused);
        }
        for (uint32_t sky = 5; sky < 8; ++sky) {
            WireState w = Sent(At(1.f, 1.f), 1, 1000);
            NetPeerState back = {};
            w.flags |= sky << 16 | 0x80000u;
            FromWire(w, &back);
            CHECK(back.sky == 0 && !back.skyForced);
        }
        // the places: every number leads to a building of its own, and only those numbers are places
        for (uint32_t v = 0; v < 600; ++v) CHECK(PlaceOk(v) == (v != 5 && v != 105 && ((v >= 1 && v <= (uint32_t)kPlaces) || (v > kOutside && v <= kOutside + (uint32_t)kPlaces))));
        CHECK(!PlaceOk(0xFFFFFFFFu) && !PlaceByArea(0) && !PlaceByArea(17) && !PlaceByArea(0xFFFFFFFFu));
        for (int i = 1; i <= kPlaces; ++i) {
            const Place& pl = PlaceOf((uint32_t)i);
            CHECK(PlaceByArea(pl.area) == i && pl.area && pl.inside && pl.outside && &PlaceOf(kOutside + (uint32_t)i) == &pl);
        }
        // nowhere is no place of the game, and passes the checks of a state
        NetPeerState none = {};
        NowhereYet(&none);
        const WireState w = Sent(none, 1, 1000);
        CHECK(ValidState(w) && w.zone[0] == kNowhere && none.paused);
    }
    CHECK(FrameAhead(NAN, 1.f, 30, true) == 0.f && FrameAhead(5000.f, 1.f, 30, true) == 0.f);

    // ---- the wheels' speed, the steering and the waist's turn are taken between two states as well
    {
        SnapBuffer b;
        NetPeerState s0 = At(0.f, 0.f), s1 = At(1.f, 0.f), out = {};
        s0.inCar = s1.inCar = true;
        s0.carSpeed = 10.f; s1.carSpeed = 20.f;
        s0.carSteer = -0.2f; s1.carSteer = 0.2f;
        s0.waistOn = s1.waistOn = true;
        s0.waist[3] = 1.f;                         // no turn
        s1.waist[0] = 0.1736f; s1.waist[3] = 0.9848f;  // 20 degrees about x
        b.Push(5000, 1000, s0);
        b.Push(5050, 1050, s1);
        CHECK(b.Sample(1125, 100, &out));  // his time 5025: half way
        CHECK(Near(out.carSpeed, 15.f, 0.05f) && Near(out.carSteer, 0.f, 0.005f));
        CHECK(Near(out.waist[0], 0.0872f, 0.002f) && Near(out.waist[3], 0.9962f, 0.002f));  // 10 degrees, length one
        const float n2 = out.waist[0] * out.waist[0] + out.waist[1] * out.waist[1] + out.waist[2] * out.waist[2] + out.waist[3] * out.waist[3];
        CHECK(Near(n2, 1.f, 0.001f));
        // turns far apart (he let go of the aim and took it again) are not mixed
        SnapBuffer c;
        s1.waist[0] = 1.f; s1.waist[3] = 0.f;
        c.Push(5000, 1000, s0);
        c.Push(5050, 1050, s1);
        CHECK(c.Sample(1125, 100, &out) && out.waist[3] == 1.f && out.waist[0] == 0.f);
    }

    // ---- how far in the past the other player is shown follows the route
    {
        SnapBuffer b;
        CHECK(b.Delay() == SnapBuffer::kDelayMin);
        uint32_t sent = 1000, got = 1020;
        // an even route: it stays at the least
        for (int i = 0; i < 200; ++i, sent += 50, got += 50) b.Push(sent, got, At((float)i, 0.f));
        CHECK(b.Delay() == SnapBuffer::kDelayMin);
        // every tenth state is lost: gaps of 100 ms; within two seconds the delay covers them, and never jumps
        uint32_t before = b.Delay();
        bool smooth = true;
        for (int i = 0; i < 200; ++i, sent += 50, got += 50) {
            if (i % 10 == 9) continue;
            b.Push(sent, got, At((float)i, 0.f));
            if (b.Delay() > before + 4u || b.Delay() + 1u < before) smooth = false;
            before = b.Delay();
            if (i == 40) CHECK(b.Delay() >= 130u);
        }
        CHECK(smooth && b.Delay() == 100u + SnapBuffer::kDelayRoom);
        // a very bad route: never more than the most
        for (int i = 0; i < 100; ++i, sent += 400, got += 400) b.Push(sent, got, At((float)i, 0.f));
        CHECK(b.Delay() == SnapBuffer::kDelayMax);
        // even again: back to the least, a millisecond a state
        for (int i = 0; i < 600; ++i, sent += 50, got += 50) b.Push(sent, got, At((float)i, 0.f));
        CHECK(b.Delay() == SnapBuffer::kDelayMin);
        // his game stands (four states a second, marked paused): that is not a bad route
        NetPeerState held = At(0.f, 0.f);
        held.paused = true;
        for (int i = 0; i < 40; ++i, sent += 250, got += 250) b.Push(sent, got, held);
        CHECK(b.Delay() == SnapBuffer::kDelayMin);
        for (int i = 0; i < 20; ++i, sent += 50, got += 50) b.Push(sent, got, At((float)i, 0.f));
        CHECK(b.Delay() == SnapBuffer::kDelayMin);
        b.Reset();
        CHECK(b.Delay() == SnapBuffer::kDelayMin);
    }

    // ---- protocol 8: whose state it is, whom it goes to, who is there, whose car a passenger rides in
    {
        NetPeerState s = At(1.f, 2.f);
        s.passenger = true;
        s.rideWith = 2;
        WireState w = {};
        ToWire(s, &w);
        CHECK(w.rideWith == 3 && w.who == 0 && w.you == 0 && w.present == 0 && ValidState(w));
        NetPeerState r = {};
        FromWire(w, &r);
        CHECK(r.passenger && r.rideWith == 2);
        s.passenger = false;  // no ride: nobody's car, whatever the field held
        ToWire(s, &w);
        FromWire(w, &r);
        CHECK(w.rideWith == 0 && !r.passenger && r.rideWith == -1);
        WireState b = w; b.who = kMaxPlayers; CHECK(!ValidState(b));
        b = w; b.you = kMaxPlayers; CHECK(!ValidState(b));
        b = w; b.present = 1u << kMaxPlayers; CHECK(!ValidState(b));
        b = w; b.rideWith = kMaxPlayers + 1; CHECK(!ValidState(b));
        b = w; b.who = 3; b.you = 3; b.present = 15; b.rideWith = kMaxPlayers; CHECK(ValidState(b));
        // a state passed on by the server: whose it is, and nothing to measure a ping from
        w.echo = 1234; w.echoAge = 5; w.seq = 77; w.time = 9000;
        WireState q;
        w.key = 5; w.give = 6;  // the keys it came with were between its sender and the server
        w.nick[0] = 'A'; w.nick[1] = 7; w.nick[2] = 'b';
        Relayed(w, 2, 3, 0x0D, 111, 222, &q);
        CHECK(q.who == 2 && q.you == 3 && q.present == 0x0D && q.seq == 77 && q.time == 9000 && RoundTrip(10000, q.echo, q.echoAge) == -1 && ValidState(q));
        CHECK(q.key == 111 && q.give == 222 && q.nick[0] == 'A' && q.nick[1] == ' ' && q.nick[2] == 'b' && q.nick[3] == 0);
    }
    // ---- a passenger's seat goes over the wire; a seat the cars do not have is refused
    {
        NetPeerState s = At(1.f, 2.f);
        s.passenger = true;
        s.rideWith = 0;
        s.seat = 1;
        WireState w = {};
        ToWire(s, &w);
        NetPeerState r = {};
        FromWire(w, &r);
        CHECK(w.seat == 1 && ValidState(w) && r.passenger && r.rideWith == 0 && r.seat == 1);
        s.seat = 7;  // nonsense from this side never goes out
        ToWire(s, &w);
        CHECK(w.seat == 0 && ValidState(w));
        s.seat = 1;
        s.passenger = false;  // no ride, no seat
        ToWire(s, &w);
        FromWire(w, &r);
        CHECK(w.seat == 0 && r.seat == 0);
        w.seat = kPassengerSeats;
        CHECK(!ValidState(w));
    }
    // ---- several figures: which numbered car shows a player's car, which seat is free, which figure shows whom
    {
        CHECK(CarNumberAllowed(7) && CarNumberAllowed(8) && CarNumberAllowed(77) && CarNumberAllowed(90));
        CHECK(!CarNumberAllowed(0) && !CarNumberAllowed(9) && !CarNumberAllowed(76) && !CarNumberAllowed(91) && !CarNumberAllowed(-3));
        CHECK(CarNumberFor(80, -1, nullptr, 0) == 80);            // his own number when nothing stands in the way
        CHECK(CarNumberFor(0, -1, nullptr, 0) == 7);              // a car without a number, or one outside the range
        CHECK(CarNumberFor(500, -1, nullptr, 0) == 7);
        CHECK(CarNumberFor(7, 7, nullptr, 0) == 8);               // never the car this York sits in
        CHECK(CarNumberFor(8, 8, nullptr, 0) == 7);
        const int one[1] = {7};
        CHECK(CarNumberFor(7, -1, one, 1) == 8);                  // two players in the same model: the second gets the next car
        CHECK(CarNumberFor(7, 8, one, 1) == 77);
        const int two[2] = {7, 8};
        CHECK(CarNumberFor(7, 77, two, 2) == 78);
        CHECK(CarNumberFor(80, 80, two, 2) == 77);
        int all[16], n = 0;
        all[n++] = 7; all[n++] = 8;
        for (int k = 77; k <= 90; ++k) all[n++] = k;
        CHECK(n == 16 && CarNumberFor(7, -1, all, n) == -1);     // nothing left (four players cannot get here)
        // three other players, every one in "car 7", this York in car 8: three different cars, none of them his
        int used[3], count = 0;
        for (int k = 0; k < 3; ++k) {
            const int got = CarNumberFor(7, 8, used, count);
            CHECK(got > 0 && got != 8);
            for (int i = 0; i < count; ++i) CHECK(used[i] != got);
            used[count++] = got;
        }

        CHECK(FreeSeat(nullptr, 0) == 0);
        const int front[1] = {0}, back[1] = {1}, both[2] = {1, 0}, odd[2] = {9, -1};
        CHECK(FreeSeat(front, 1) == 1 && FreeSeat(back, 1) == 0 && FreeSeat(both, 2) == -1 && FreeSeat(odd, 2) == 0);

        int slots[3] = {-1, -1, -1};
        bool heard[kMaxPlayers] = {false, false, false, false};
        CHECK(FigureSlots(slots, 3, heard) == 0 && slots[0] == -1);
        heard[2] = true;
        CHECK(FigureSlots(slots, 3, heard) == 1 && slots[0] == 2 && slots[1] == -1);
        heard[0] = heard[3] = true;                               // two more come: the first figure keeps its player
        CHECK(FigureSlots(slots, 3, heard) == 3 && slots[0] == 2 && slots[1] == 0 && slots[2] == 3);
        heard[2] = false;                                         // the first one leaves: the others keep their figures
        CHECK(FigureSlots(slots, 3, heard) == 2 && slots[0] == -1 && slots[1] == 0 && slots[2] == 3);
        heard[1] = true;                                          // a new one takes the figure that is free
        CHECK(FigureSlots(slots, 3, heard) == 3 && slots[0] == 1 && slots[1] == 0 && slots[2] == 3);
        int bad[3] = {3, 3, 9};                                   // whatever the table held: one figure a player, no nonsense
        CHECK(FigureSlots(bad, 3, heard) == 3 && bad[0] == 3 && bad[1] != 3 && bad[2] != 3 && bad[1] != bad[2] && bad[1] >= 0 && bad[2] >= 0);
        int few[1] = {-1};                                        // fewer figures than players: the lowest number gets it
        CHECK(FigureSlots(few, 1, heard) == 1 && few[0] == 0);
    }
    // ---- one other player's book
    {
        static PeerView v;
        WireState w = {};
        ToWire(At(5.f, 6.f), &w);
        w.seq = 10; w.time = 5000; w.nick[0] = 'A'; w.nick[1] = 'b';
        for (int i = 2; i < 16; ++i) w.nick[i] = 'x';  // not ended on the wire
        CHECK(!v.heard && v.Take(w, 100000, 200000, true) == PeerView::kFirst);
        CHECK(v.heard && v.seq == 10 && v.time == 5000 && v.heardAt == 200000 && v.nick[15] == 0 && v.nick[14] == 'x' && v.ping == -1);
        CHECK(v.Take(w, 100050, 200050, true) == PeerView::kOld && v.heardAt == 200000);  // the same one again
        w.seq = 9; w.time = 4950;
        CHECK(v.Take(w, 100050, 200050, true) == PeerView::kOld);                         // one that came late
        // our clock comes back in his next state: the ping, only when he sent it himself
        w.seq = 11; w.time = 5050; w.echo = 99990; w.echoAge = 20;
        CHECK(v.Take(w, 100050, 200050, false) == PeerView::kTaken && v.ping == -1);
        w.seq = 12; w.time = 5100;
        CHECK(v.Take(w, 100050, 200100, true) == PeerView::kTaken && v.ping == 40);
        // what goes back to him: his clock and how long it was held
        WireState out = {};
        v.Echo(100075, &out);
        CHECK(out.echo == 5100 && out.echoAge == 25);
        // his game started again: numbers from one, his clock went on
        w.seq = 1; w.time = 9000; w.echo = 0;
        CHECK(v.Take(w, 104000, 204000, true) == PeerView::kRestarted && v.seq == 1 && v.ping == -1);
        v.Reset();
        v.Echo(100075, &out);
        CHECK(!v.heard && out.echo == 0 && out.echoAge == 0xFFFF && v.nick[0] == 0);
    }
    // ---- the server's seats
    {
        Roster r;
        bool moved = true;
        CHECK(r.Count() == 1 && r.Present() == 1 && r.Find(10, 1) == 0 && !r.Used(0) && !r.Used(1));
        CHECK(r.Admit(10, 1, 1000, &moved) == 1 && !moved && r.Admit(20, 1, 1000, &moved) == 2 && r.Admit(10, 2, 1100, &moved) == 3 && !moved);
        CHECK(r.Count() == 4 && r.Present() == 15 && r.Find(10, 2) == 3 && r.Find(20, 1) == 2 && r.Find(20, 2) == 0);
        CHECK(r.Admit(30, 1, 1200, &moved) == 0);  // full
        // the same computer from another port while its old port is silent for over a second: the same player
        r.Heard(1, 5000); r.Heard(2, 5000); r.Heard(3, 5000);
        CHECK(r.Admit(20, 7, 5500, &moved) == 0);                      // his old port spoke half a second ago: a stranger, and no seat is free
        CHECK(r.Admit(20, 7, 6100, &moved) == 2 && moved && r.Find(20, 7) == 2 && r.Find(20, 1) == 0 && r.Count() == 4);
        // silence frees a seat for the next caller
        r.Heard(1, 9000); r.Heard(2, 9000);
        CHECK(r.Silent(9500, 5000) == 0 && r.Silent(10200, 5000) == 3);
        r.Free(3);
        CHECK(r.Count() == 3 && r.Present() == 7 && !r.Used(3) && r.Silent(10200, 5000) == 0);
        CHECK(r.Admit(30, 1, 10200, &moved) == 3 && !moved);
        r.Free(0); r.Free(9); r.Heard(-1, 0);  // nothing to break
        CHECK(r.Count() == 4);
    }
    // ---- whose figure is shown while there is one figure
    {
        bool heard[4] = {false, false, false, false}, here[4] = {false, false, false, false};
        CHECK(FigurePlayer(-1, heard, here) == -1);
        heard[2] = true;
        CHECK(FigurePlayer(-1, heard, here) == 2);            // somewhere else, but the only one
        heard[3] = here[3] = true;
        CHECK(FigurePlayer(2, heard, here) == 3);             // the one who is here before the one who is not
        heard[1] = here[1] = true;
        CHECK(FigurePlayer(3, heard, here) == 3);             // the one shown stays while he is here
        here[3] = false;
        CHECK(FigurePlayer(3, heard, here) == 1);
        here[1] = false;
        CHECK(FigurePlayer(1, heard, here) == 1);             // nobody is here: no change for nothing
        heard[1] = false;
        CHECK(FigurePlayer(1, heard, here) == 2);
        CHECK(FigurePlayer(7, heard, here) == 2 && FigurePlayer(-5, heard, here) == 2);
    }
    TextTests();
    KeyTests();
    ChangeTests();
    SessionTests();
    HostileTests();
    ForgeryTests();
    AdminTests();
    FightTests();
    RaceTests();
    TrailTests();
    StoryTests();

    if (g_failed) { printf("netproto: %d checks failed\n", g_failed); return 1; }
    printf("netproto: all checks passed\n");
    return 0;
}
