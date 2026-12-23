// Host test of src/netproto.h: the checks of what comes over the wire and the buffer that smooths the other player's movement.
#include <math.h>
#include <stdio.h>
#include <string.h>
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

int main() {
    // ---- sizes are part of the protocol
    CHECK(sizeof(WireQuery) == 8 && sizeof(WireBye) == 8);
    CHECK(sizeof(WireState) == 184 && sizeof(WireChat) == 204 && sizeof(WireInfo) == 88);
    CHECK(OurMark(kStateMark) && OurMark(kByeMark) && !OurMark(0x12345678u));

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
            CHECK(s.suit >= 0 && s.suit < 41 && s.kind >= 0 && s.kind <= 3 && s.weapon >= 0 && s.weapon <= 0x16D);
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
        Relayed(w, 2, 3, 0x0D, &q);
        CHECK(q.who == 2 && q.you == 3 && q.present == 0x0D && q.seq == 77 && q.time == 9000 && RoundTrip(10000, q.echo, q.echoAge) == -1 && ValidState(q));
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
    // ---- a session of four over a pretend network: every caller hears the server and the two other callers by their numbers
    {
        struct Side {
            PeerView view[kMaxPlayers];
            int me = -1;
            uint32_t seq = 0;
        };
        static Side side[kMaxPlayers];  // 0 = the server
        static Roster roster;
        roster.Reset();
        side[0].me = 0;
        uint32_t now = 50000;
        for (int round = 0; round < 60; ++round, now += 50) {
            // every caller sends its state to the server (caller n from "address" 100 + n, and its clock runs n seconds ahead)
            for (int n = 1; n < kMaxPlayers; ++n) {
                if (round < n * 3) continue;  // they join one after another
                WireState w = {};
                NetPeerState s = At(100.f * (float)n + (float)round, 0.f);
                s.zone[0] = 7;
                ToWire(s, &w);
                w.seq = ++side[n].seq;
                w.time = now + (uint32_t)n * 1000u;
                w.who = (uint8_t)(side[n].me > 0 ? side[n].me : 0);
                w.nick[0] = (uint16_t)('A' + n);
                side[n].view[0].Echo(w.time, &w);
                // the server's end
                CHECK(ValidState(w));
                int seat = roster.Find(100u + (uint32_t)n, 1);
                bool moved = false;
                if (!seat) seat = roster.Admit(100u + (uint32_t)n, 1, now, &moved);
                CHECK(seat > 0 && !moved);
                roster.Heard(seat, now);
                if (side[0].view[seat].Take(w, now, now, true) == PeerView::kOld) continue;
                for (int to = 1; to < kMaxPlayers; ++to) {
                    if (to == seat || !roster.Used(to)) continue;
                    WireState q;
                    Relayed(w, seat, to, roster.Present(), &q);
                    CHECK(ValidState(q));
                    // (seats are given in the order of joining here, so seat `to` is side `to`)
                    if (q.you > 0) side[to].me = q.you;
                    CHECK(q.who != side[to].me);
                    side[to].view[q.who].Take(q, now + (uint32_t)to * 1000u, now, false);
                }
            }
            // the server's own state to every caller
            WireState w = {};
            NetPeerState s = At((float)round, 50.f);
            s.zone[0] = 7;
            ToWire(s, &w);
            w.seq = ++side[0].seq;
            w.time = now;
            w.present = roster.Present();
            for (int to = 1; to < kMaxPlayers; ++to) {
                if (!roster.Used(to)) continue;
                w.you = (uint8_t)to;
                side[0].view[to].Echo(now, &w);
                side[to].me = w.you;
                side[to].view[0].Take(w, now + (uint32_t)to * 1000u, now, true);
            }
        }
        CHECK(roster.Count() == 4 && roster.Present() == 15);
        for (int n = 0; n < kMaxPlayers; ++n) {
            CHECK(side[n].me == n);
            for (int other = 0; other < kMaxPlayers; ++other) {
                if (other == n) { CHECK(!side[n].view[other].heard); continue; }
                const PeerView& v = side[n].view[other];
                CHECK(v.heard);
                NetPeerState got = {};
                // each is shown from his own clock: caller `other` was at 100 * other + round, the server at round
                CHECK(v.snaps.Sample(now - 50 + (uint32_t)n * 1000u, 0, &got));
                if (other) CHECK(Near(got.pos[0], 100.f * (float)other + 59.f, 0.5f) && v.nick[0] == (uint16_t)('A' + other));
                else CHECK(Near(got.pos[0], 59.f, 0.5f) && Near(got.pos[2], 50.f));
                // the ping is measured only on a direct link (here nothing takes time: 0), never through the server
                if (n == 0 || other == 0) CHECK(v.ping == 0);
                else CHECK(v.ping == -1);
            }
        }
    }

    if (g_failed) { printf("netproto: %d checks failed\n", g_failed); return 1; }
    printf("netproto: all checks passed\n");
    return 0;
}
