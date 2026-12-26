// The enemies of a shared story (src/netfoe.h): one leader each, whatever is lost on the way; the hand-over; the dead; bad datagrams.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>
#include "../src/netfoe.h"
using namespace ufx::net;
static int g_bad = 0, g_all = 0;
#define CHECK(c) do { ++g_all; if (!(c)) { ++g_bad; std::printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)

struct Game {
    FoeBook book;
    bool here = true;
    float pos[2] = {0, 0};
    uint32_t seq = 0;
};
struct Mail { uint32_t at; int to; WireFoes p; };

struct World {
    std::unique_ptr<Game[]> g{new Game[4]()};
    int players, foes;
    float foe[40][2];
    uint32_t now = 1000;
    int loss = 0;
    std::vector<Mail> post;
    World(int p, int f, int l) : players(p), foes(f), loss(l) {
        for (int n = 0; n < p; ++n) {
            g[n].book.Clear();
            g[n].book.SetMe(n);
            g[n].book.Enter(5, 1);
        }
        for (int k = 0; k < f; ++k) foe[k][0] = (float)(k * 30), foe[k][1] = 0;
    }
    uint8_t Others(int me) const {
        uint8_t m = 0;
        for (int n = 0; n < players; ++n) if (n != me && g[n].here) m |= (uint8_t)(1 << n);
        return m;
    }
    // returns the number of enemies that had not exactly one leader
    int Step(uint32_t ms) {
        now += ms;
        for (size_t i = 0; i < post.size();) {
            if ((int32_t)(now - post[i].at) < 0) { ++i; continue; }
            if (g[post[i].to].here) g[post[i].to].book.Take(post[i].p, now);
            post.erase(post.begin() + (long)i);
        }
        std::vector<int> leads((size_t)foes, 0);
        for (int n = 0; n < players; ++n) {
            if (!g[n].here) continue;
            std::vector<uint16_t> mine;
            for (int k = 0; k < foes; ++k) {
                const uint16_t key = (uint16_t)(100 + k);
                if (g[n].book.Ask(key, Others(n), now) != FoeBook::kLead) continue;
                ++leads[(size_t)k];
                float d[4];
                for (int m = 0; m < 4; ++m) d[m] = m < players && m != n && g[m].here ? std::abs(g[m].pos[0] - foe[k][0]) : -1.f;
                g[n].book.Offer(key, std::abs(g[n].pos[0] - foe[k][0]), d, false, now);
                mine.push_back(key);
            }
            if (!g[n].book.Due(now)) continue;
            g[n].book.Sent(now);
            WireFoes p;
            std::memset(&p, 0, sizeof p);
            p.who = (uint8_t)n;
            p.area = 5;
            p.variant = 1;
            p.seq = ++g[n].seq;
            const int first = g[n].book.First((int)mine.size());
            for (size_t i = 0; i < mine.size() && p.count < kFoesPerPacket - 2; ++i) {
                const uint16_t key = mine[(i + (size_t)first) % mine.size()];
                FoeWire& w = p.foe[p.count++];
                w = FoeWire();
                g[n].book.Fill(key, &w);
                w.pos[0] = foe[key - 100][0];
                w.health = 80;
            }
            p.count = (uint8_t)(p.count + g[n].book.FillDead(p.foe + p.count, kFoesPerPacket - p.count));
            CHECK(FoesOk(p, FoesSize(p.count)));
            for (int m = 0; m < players; ++m)
                if (m != n && std::rand() % 100 >= loss) post.push_back({now + 20 + (uint32_t)(std::rand() % 60), m, p});
        }
        int odd = 0;
        for (int k = 0; k < foes; ++k) odd += leads[(size_t)k] != 1;
        return odd;
    }
};

static void OneLeader(int players, int foes, int loss) {
    World w(players, foes, loss);
    w.g[1].pos[0] = (float)foes * 30.f;
    int odd = 0, steps = 0;
    for (int i = 0; i < 1200; ++i) {
        const int o = w.Step(16);
        if (i > 250) odd += o, steps += foes;
    }
    std::printf("%d players, %d enemies, loss %d %%: without exactly one leader %d of %d looks\n", players, foes, loss, odd, steps);
    CHECK(odd * 100 <= steps * (loss ? 3 : 1));
    // whoever is clearly nearer leads
    if (foes >= 10) {
        CHECK(w.g[0].book.Ask(100, w.Others(0), w.now) == FoeBook::kLead);
        CHECK(w.g[1].book.Ask((uint16_t)(100 + foes - 1), w.Others(1), w.now) == FoeBook::kLead);
    }
    // two walk past each other again and again: the lead goes to and fro, and hardly ever is it nobody's or two players'
    odd = steps = 0;
    int moved = 0, was = -1;
    for (int i = 0; i < 4000; ++i) {
        const float x = (float)(i % 2000 < 1000 ? i % 1000 : 1000 - i % 1000) / 1000.f * (float)foes * 30.f;
        w.g[0].pos[0] = x;
        w.g[1].pos[0] = (float)foes * 30.f - x;
        odd += w.Step(16);
        steps += foes;
        const int leads = w.g[0].book.At(100)->leader;
        moved += was >= 0 && leads != was;
        was = leads;
    }
    std::printf("    walking: %d changes of one enemy's leader, not exactly one %d of %d looks\n", moved, odd, steps);
    if (players == 2) CHECK(moved >= 2);  // (else a third one stands beside him)
    CHECK(odd * 100 <= steps * (loss ? 8 : 4));
    w.g[0].pos[0] = 0;
    w.g[1].pos[0] = (float)foes * 30.f;
    for (int i = 0; i < 600; ++i) w.Step(16);
    // the one who led goes away: somebody else does within two seconds
    w.g[1].here = false;
    for (int i = 0; i < 130; ++i) w.Step(16);
    odd = 0;
    for (int i = 0; i < 60; ++i) odd += w.Step(16);
    CHECK(odd <= (loss ? foes * 2 : 0));
}

int main() {
    std::srand(7);
    for (int loss : {0, 10, 30}) {
        OneLeader(2, 12, loss);
        OneLeader(4, 12, loss);
        OneLeader(3, 40, loss);
    }
    {   // alone: at once
        World w(1, 3, 0);
        CHECK(w.g[0].book.Ask(100, 0, 1000) == FoeBook::kLead);
    }
    {   // the dead are told to one who comes later, and stay dead
        World w(2, 4, 0);
        w.g[1].here = false;
        for (int i = 0; i < 30; ++i) w.Step(16);
        for (int k = 0; k < 4; ++k) w.g[0].book.Died((uint16_t)(200 + k), w.now);
        w.g[1].here = true;
        for (int i = 0; i < 60; ++i) w.Step(16);
        for (int k = 0; k < 4; ++k) CHECK(w.g[1].book.Dead((uint16_t)(200 + k)));
        CHECK(!w.g[1].book.Dead(100));
        w.g[1].book.Enter(6, 1);
        CHECK(!w.g[1].book.Dead(200));
    }
    {   // places between two datagrams, a turn over the seam, a jump without a slide
        std::unique_ptr<FoeBook> b(new FoeBook());
        b->Clear();
        b->SetMe(1);
        b->Enter(5, 1);
        WireFoes p;
        std::memset(&p, 0, sizeof p);
        p.area = 5;
        p.variant = 1;
        p.count = 1;
        p.foe[0].key = 9;
        p.foe[0].to = 0xFF;
        p.foe[0].health = 50;
        p.foe[0].yaw = 65000;
        p.seq = 1;
        CHECK(b->Take(p, 1000));
        p.foe[0].pos[0] = 10;
        p.foe[0].yaw = 1000;
        p.seq = 2;
        CHECK(b->Take(p, 1100));
        CHECK(!b->Take(p, 1100));  // the same one again
        float pos[3], yaw;
        CHECK(b->Where(9, 1150, pos, &yaw) && std::abs(pos[0] - 5.f) < 0.01f && std::abs(yaw) < 0.08f);
        CHECK(b->Where(9, 1500, pos, &yaw) && std::abs(pos[0] - 10.f) < 0.01f);
        CHECK(b->Health(9, 70, 1150) == 50);
        b->Loss(9, 1150);
        CHECK(b->Health(9, 40, 1150) == 40);  // in the same millisecond too
        CHECK(b->Health(9, 40, 1200) == 40);
        CHECK(b->Health(9, 40, 2700) == 50);
        p.foe[0].pos[0] = 500;
        p.seq = 3;
        CHECK(b->Take(p, 1200));
        CHECK(b->Where(9, 1210, pos, &yaw) && pos[0] == 500.f);
        p.area = 6;
        p.seq = 4;
        CHECK(!b->Take(p, 1300));  // another place
        // what is not whole or makes no sense
        p.area = 5;
        CHECK(FoesOk(p, FoesSize(1)) && !FoesOk(p, FoesSize(1) - 1) && !FoesOk(p, FoesSize(2)));
        WireFoes q = p;
        const uint32_t nan = 0x7FC00000u;
        std::memcpy(&q.foe[0].pos[1], &nan, 4);
        CHECK(!FoesOk(q, FoesSize(1)));
        q = p; q.foe[0].to = 9; CHECK(!FoesOk(q, FoesSize(1)));
        q = p; q.foe[0].health = -5; CHECK(!FoesOk(q, FoesSize(1)));
        q = p; q.count = 200; CHECK(!FoesOk(q, FoesSize(200)));
        q = p; q.who = 7; CHECK(!FoesOk(q, FoesSize(1)));
        {  // one on the walls: how he is turned
            FoeWire& w = p.foe[0];
            const FoeWire kept = w;
            const float one[4] = {0.f, 0.f, 0.70710678f, 0.70710678f}, two[4] = {-0.5f, -0.5f, -0.5f, -0.5f};
            int16_t t[4];
            const float none[4] = {0.f, 0.f, 0.f, 0.f}, big[4] = {5.f, 0.f, 0.f, 0.f};
            CHECK(!FoeTurn(none, t) && !FoeTurn(big, t) && FoeTurn(one, w.turn));
            w.flags = kFoeTurned;
            CHECK(FoesOk(p, FoesSize(1)));
            w.turn[0] = 9000;
            CHECK(!FoesOk(p, FoesSize(1)));
            w.turn[0] = 0;
            FoeBook b;
            b.Clear();
            b.SetMe(3);
            b.Enter(p.area, p.variant);
            WireFoes r = p;
            r.who = 1;
            r.foe[0].to = 0xFF;
            r.seq = 10;
            CHECK(b.Take(r, 5000));
            CHECK(FoeTurn(two, r.foe[0].turn));
            r.seq = 11;
            CHECK(b.Take(r, 5100));
            float q[4];
            CHECK(b.Turned(r.foe[0].key, 5100, q) && fabsf(q[2] * one[2] + q[3] * one[3]) > 0.999f);  // begins where he was (or its mirror)
            CHECK(b.Turned(r.foe[0].key, 5150, q));
            float len = 0.f, like = 0.f;
            for (int i = 0; i < 4; ++i) len += q[i] * q[i], like += q[i] * two[i];
            CHECK(len > 0.99f && len < 1.01f && like * like > 0.75f);
            CHECK(b.Turned(r.foe[0].key, 5400, q));
            like = 0.f;
            for (int i = 0; i < 4; ++i) like += q[i] * two[i];
            CHECK(like * like > 0.999f);
            r.foe[0].flags = 0;
            r.seq = 12;
            CHECK(b.Take(r, 5500) && !b.Turned(r.foe[0].key, 5500, q));
            w = kept;
        }
    }
    {   // two say they lead him: the higher epoch, then the lower number; the epoch goes round past 255
        std::unique_ptr<FoeBook> b(new FoeBook());
        b->Clear();
        b->SetMe(1);
        b->Enter(5, 1);
        uint32_t seq = 0;
        auto say = [&](int who, int epoch) {
            WireFoes p;
            std::memset(&p, 0, sizeof p);
            p.who = (uint8_t)who; p.area = 5; p.variant = 1; p.count = 1; p.seq = ++seq;
            p.foe[0].key = 9; p.foe[0].to = 0xFF; p.foe[0].health = 50; p.foe[0].epoch = (uint8_t)epoch;
            b->Take(p, 1000 + seq * 10);
            return (int)b->At(9)->leader;
        };
        CHECK(say(2, 254) == 2);
        CHECK(say(3, 253) == 2);  // an older word
        CHECK(say(3, 254) == 2);  // as new, a higher number
        CHECK(say(0, 254) == 0);  // as new, a lower number
        CHECK(say(3, 1) == 3);    // newer, past the seam
        CHECK(say(0, 255) == 3);
    }
    {   // more enemies than the book holds: no write past its end, the rest stay each game's own
        std::unique_ptr<FoeBook> b(new FoeBook());
        b->Clear();
        b->SetMe(1);
        b->Enter(5, 1);
        for (int k = 0; k < 400; ++k) b->Ask((uint16_t)k, 1, 1000);
        CHECK(b->Ask(399, 1, 1010) == FoeBook::kLead);
        CHECK(b->Ask(3, 1, 1010) == FoeBook::kWait);
        // a long night in one place: a thousand made ones, each gone before the next: there is always room
        b->Clear();
        b->Enter(5, 1);
        CHECK(!Made(5) && !Made(0xFFFF) && Made(MadeKey(3, 4095)) && MadeKey(0, 4096) == MadeKey(0, 0) && MadeKey(1, 0) != MadeKey(2, 0));
        for (int k = 0; k < 100; ++k) b->Died((uint16_t)k, 1000);
        for (uint32_t k = 0; k < 1000; ++k) {
            const uint32_t now = 1000 + k * 1000;
            CHECK(b->Ask(MadeKey(1, k), 1, now) == FoeBook::kWait && b->At(MadeKey(1, k)));
        }
        for (int k = 0; k < 100; ++k) CHECK(b->Dead((uint16_t)k));
    }
    {   // one who lies in wait: whoever says that he is out, he is out, and no later word of a game that does not know it hides him
        std::unique_ptr<FoeBook> b(new FoeBook());
        b->Clear();
        b->SetMe(1);
        b->Enter(5, 1);
        WireFoes p;
        std::memset(&p, 0, sizeof p);
        p.who = 0; p.area = 5; p.variant = 1; p.count = 1; p.seq = 1;
        p.foe[0].key = 9; p.foe[0].to = 0xFF; p.foe[0].health = 50; p.foe[0].epoch = 3; p.foe[0].flags = kFoeWaits;
        CHECK(FoeOk(p.foe[0]));
        b->Take(p, 1000);
        CHECK(!b->IsUp(9) && !b->Dead(9) && (b->At(9)->last.flags & kFoeWaits));
        WireFoes q = p;
        q.who = 2; q.foe[0].flags = 0; q.foe[0].epoch = 2;   // (not the leader's word: his place is not taken, the fact is)
        b->Take(q, 1100);
        CHECK(b->IsUp(9) && b->At(9)->leader == 0);
        p.seq = 2;
        b->Take(p, 1200);
        CHECK(b->IsUp(9));
        CHECK(!b->IsUp(10));
        b->Up(10, 1300);
        CHECK(b->IsUp(10));
        b->Enter(6, 1);
        CHECK(!b->IsUp(9) && !b->IsUp(10));
        p.foe[0].flags = 3;
        CHECK(!FoeOk(p.foe[0]));
    }
    {   // one who holds another player's York, and how he falls
        FoeBook b;
        b.Clear();
        b.SetMe(1);
        b.Enter(5, 1);
        CHECK(b.Ask(9, 1, 1000) == FoeBook::kWait && !b.HoldsAnother(9, 1000));
        WireFoes p = {};
        p.who = 0; p.area = 5; p.variant = 1; p.count = 1; p.seq = 1;
        p.foe[0].key = 9; p.foe[0].to = 0xFF; p.foe[0].epoch = 1; p.foe[0].health = 100; p.foe[0].state = 5;
        CHECK(b.Take(p, 1100) && !b.HoldsAnother(9, 1100));
        p.seq = 2; p.foe[0].state = 0xD;
        CHECK(b.Take(p, 1200) && b.HoldsAnother(9, 1200) && !b.HoldsAnother(10, 1200));
        CHECK(!b.HoldsAnother(9, 1200 + kFoeSilentMs));                     // (his game is silent: nobody knows any more)
        p.seq = 3; p.foe[0].state = 5;
        CHECK(b.Take(p, 1300) && !b.HoldsAnother(9, 1300));                 // he has let go
        p.seq = 4; p.foe[0].state = 0xC; p.foe[0].to = 1;
        CHECK(b.Take(p, 1400) && !b.HoldsAnother(9, 1400));                 // led from here: this game knows itself
        CHECK(FoeFall(0xF, 20) == (0xF | 20 << 8) && FoeFall(0x10, 10) && FoeFall(0x13, 0) == 0x13);
        CHECK(!FoeFall(0xF, 100) && !FoeFall(0x13, 20) && !FoeFall(0xC, 0) && !FoeFall(5, 0) && !FoeFall(0, 0) && !FoeFall(0x10, 0));
        int one = 0;
        for (int k = 0; k < 1000; ++k) { const int l = FoeLies((uint16_t)k); CHECK(l == 1 || l == 2); one += l == 1; }
        CHECK(one > 350 && one < 650);
    }
    {   // a boss: one health for all
        BossShare a, b;
        a.Begin(10000);          // player 1 has fought for a minute, player 0 comes in now
        b.Begin(70000);
        CHECK(!a.Due(11999) && a.Due(12000) && !a.Due(12001));
        CHECK(a.Age(70000) == 60 && b.Age(70000) == 0);
        CHECK(!a.Take(0, 0, 65535, 1, 30000, 70000));    // the new one does not make him whole again
        b.Struck(69999);
        CHECK(b.Take(1, 60, 30000, 0, 65535, 70000));    // he takes what is left, in the middle of the blows too
        CHECK(b.Age(70000) == 60);
        CHECK(!b.Take(1, 61, 30500, 0, 30000, 71000));   // even now: the lower number is right
        CHECK(a.Take(0, 61, 30500, 1, 30000, 72000));
        CHECK(!b.Take(1, 62, 40000, 0, 30000, 72000));   // and the higher one is not, however far apart
        a.Struck(80000);
        CHECK(!a.Take(0, 71, 31000, 1, 30000, 80100));   // a blow may be on its way
        CHECK(a.Take(0, 72, 31000, 1, 30000, 81500));
        CHECK(!a.Take(0, 72, 30050, 1, 30000, 81500));   // as good as the same
        CHECK(!a.Take(0, 72, 0, 1, 30000, 81500) && !a.Take(0, 0xFFFFFFFFu, 40000, 1, 30000, 81500));
        CHECK(BossShare::Of(50.f, 100.f) == 32767 && BossShare::Of(120.f, 100.f) == 65535 && BossShare::Of(-1.f, 100.f) == 0);
    }
    {   // a boss: which of his states come from another game
        for (const BossKind& k : kBossKinds) CHECK(BossBegins(k, 0) && !BossBegins(k, 0x16) && !BossBegins(k, 32) && !BossBegins(k, 0xFFFFFFFFu));
        const BossKind& g = kBossKinds[0];
        CHECK(BossBegins(g, 8) && !BossBegins(g, 9) && !BossBegins(g, 0xC) && BossBegins(g, 0xD) && !BossBegins(g, 0x15) && BossBegins(g, 0x13) && !BossBegins(g, 0x12) && !BossBegins(g, 0x14));
        CHECK(BossBegins(kBossKinds[3], 10) && !BossBegins(kBossKinds[3], 11) && !BossBegins(kBossKinds[4], 8) && !BossBegins(kBossKinds[4], 7) && !BossBegins(kBossKinds[5], 7) && !BossBegins(kBossKinds[5], 8));
        CHECK(IsBossKey(BossKey(5, 9)) && !Made(BossKey(5, 9)) && !IsBossKey(0x7E00) && !IsBossKey(0x8000) && BossKey(1, 3) != BossKey(1, 4) && BossKey(1, 3) != BossKey(2, 3));

        CHECK(kBossKinds[kBossTiers].vtable == 0x783724 && BossBegins(kBossKinds[6], 6) && !BossBegins(kBossKinds[6], 7) && BossBegins(kBossKinds[6], 10) && !BossBegins(kBossKinds[6], 11) &&
              IsBossKey(BossKey(6, 9)));
        {   // the one on the tiers
            BossTier b = {};
            CHECK(b.Look(0, 2, 10) == BossTier::kLeave && b.Look(2, 0, 10) == BossTier::kLeave && b.Look(5, 5, 10) == BossTier::kLeave && b.Look(2, 9, 10) == BossTier::kLeave);
            CHECK(b.Look(2, 2, 100) == BossTier::kPlace && b.Look(2, 3, 200) == BossTier::kLeave && b.Look(2, 3, 2699) == BossTier::kLeave && b.Look(2, 3, 2700) == BossTier::kMove);
            CHECK(b.Look(2, 3, 2716) == BossTier::kLeave && b.Look(2, 0, 4000) == BossTier::kLeave && b.Look(2, 3, 5300) == BossTier::kLeave && b.Look(3, 3, 5400) == BossTier::kPlace);
        }
        BossFollow f;
        uint32_t want = 99, t = 5000;
        f.Clear();
        CHECK(f.Look(g, 0, 0, 0, 0, t, t, &want) == BossFollow::kNothing);
        // the leader's begins something: here too, at once
        CHECK(f.Look(g, 0, 0, 2, 0, t + 100, t + 110, &want) == BossFollow::kBegin && want == 2);
        CHECK(f.Look(g, 2, 0, 2, 0, t + 100, t + 126, &want) == BossFollow::kNothing);
        // this one chooses before he has heard: he is left to it while the word may be on its way, then put right
        t = 6000;
        CHECK(f.Look(g, 7, 0, 2, 1, t - 50, t, &want) == BossFollow::kNothing);
        CHECK(f.Look(g, 7, 0, 2, 1, t + 150, t + 160, &want) == BossFollow::kNothing);
        CHECK(f.Look(g, 7, 0, 2, 1, t + 260, t + 270, &want) == BossFollow::kBegin && want == 2);
        CHECK(f.Look(g, 7, 0, 2, 1, t + 260, t + 286, &want) == BossFollow::kNothing);  // (not in every frame, should he refuse)
        CHECK(f.Look(g, 7, 0, 2, 1, t + 460, t + 480, &want) == BossFollow::kBegin);
        // and if the leader chose the same, nothing happens
        f.Clear();
        CHECK(f.Look(g, 2, 1, 2, 1, t, t, &want) == BossFollow::kNothing && f.Look(g, 6, 0, 2, 1, t, t + 16, &want) == BossFollow::kNothing);
        CHECK(f.Look(g, 6, 1, 6, 1, t + 100, t + 110, &want) == BossFollow::kNothing);
        // his own business is his own, whatever the leader says
        for (uint32_t s : {9u, 0xAu, 0xBu, 0xCu, 0x12u, 0x14u, 0x15u, 0x16u, 0x17u})
            for (uint32_t at = 0; at < 3000; at += 100) CHECK(f.Look(g, s, 0, 2, 0, t + at, t + at, &want) == BossFollow::kNothing);
        // the leader's holds his York: this one goes to rest and is not sent into the grip
        f.Clear();
        CHECK(f.Look(g, 2, 1, 2, 1, t, t, &want) == BossFollow::kNothing);
        CHECK(f.Look(g, 2, 1, 0xC, 0, t + 100, t + 110, &want) == BossFollow::kBegin && want == 0);
        CHECK(f.Look(g, 0, 0, 0xC, 1, t + 200, t + 210, &want) == BossFollow::kNothing && f.Look(g, 0, 0, 0xC, 5, t + 900, t + 910, &want) == BossFollow::kNothing);
        // the same state, a step behind: York is not near here
        f.Clear();
        CHECK(f.Look(g, 3, 1, 3, 3, t, t, &want) == BossFollow::kNothing && f.Look(g, 3, 1, 3, 3, t + 200, t + 290, &want) == BossFollow::kNothing);
        CHECK(f.Look(g, 3, 1, 3, 3, t + 300, t + 310, &want) == BossFollow::kForward);
        CHECK(f.Look(g, 3, 2, 3, 3, t + 300, t + 326, &want) == BossFollow::kNothing && f.Look(g, 3, 3, 3, 3, t + 600, t + 700, &want) == BossFollow::kNothing);
        CHECK(f.Look(g, 3, 4, 3, 3, t + 900, t + 1900, &want) == BossFollow::kNothing);  // (ahead: he is waited for)
        f.Clear();
        CHECK(f.Look(g, 3, 1, 3, 4, t, t, &want) == BossFollow::kNothing && f.Look(g, 3, 2, 3, 4, t + 200, t + 290, &want) == BossFollow::kNothing);
        CHECK(f.Look(g, 3, 2, 3, 4, t + 300, t + 320, &want) == BossFollow::kNothing);  // (he goes on by himself: counted anew from each step)
        f.Clear();
        for (uint32_t at = 0; at < 3000; at += 16) CHECK(f.Look(g, 3, 1, 3, 200, t + at, t + at, &want) == BossFollow::kNothing);  // no such step
    }
    {   // the residents
        CHECK(IsManKey(ManKey(0)) && IsManKey(ManKey(49)) && !IsBossKey(ManKey(49)) && !Made(ManKey(127)) && !IsManKey(BossKey(0, 0)) && ManKey(3) != ManKey(4));
        CHECK(ManWhat(1, -1, 5, 5) == 0 && ManWhat(1, 0, 5, 5) == 1 && ManWhat(1, 4000, 0, 0) == 4001 && ManWhat(1, 20000, 0, 0) == 0);
        CHECK(ManWhat(0x1B, 7, 2, 1) != ManWhat(0x1B, 7, 2, 2) && ManWhat(0x1B, 7, 2, 1) != ManWhat(0x1B, 7, 3, 1) && ManWhat(0x1B, 7, 127, 255) == 16384 && ManWhat(0x1B, 7, 0, 0) == 1);
        ManFollow m = {};
        typedef ManFollow M;
        CHECK(m.Look(1, 9, 0x1B, 9, 3.f, 50.f, true, false, 10) == M::kOwn && m.Look(1, 0, 1, 9, 3.f, 50.f, true, false, 10) == M::kOwn && m.Look(1, 9, 1, 0, 3.f, 50.f, true, false, 10) == M::kOwn);
        CHECK(m.Look(1, 9, 1, 9, 3.f, 50.f, true, false, 10) == M::kPull && m.Look(1, 9, 1, 9, 90.f, 50.f, true, false, 10) == M::kPull && m.Look(1, 9, 1, 9, 0.1f, 50.f, true, false, 10) == M::kOwn);
        CHECK(m.Look(1, 9, 1, 8, 90.f, 50.f, true, false, 10) == M::kOwn && m.Look(1, 9, 1, 8, 90.f, 300.f, false, false, 10) == M::kOwn);  // (seen; or not on his way at all)
        {
            ManFollow seen = {};   // however long he stays on another leg, one who is in sight is not put elsewhere
            bool jumped = false;
            for (uint32_t t = 100; t < 20000; t += 100) jumped = jumped || seen.Look(1, 9, 1, 8, 90.f, 50.f, true, false, t) == M::kJump;
            CHECK(!jumped);
        }
        CHECK(m.Look(1, 9, 1, 8, 90.f, 300.f, true, false, 100) == M::kOwn && m.Look(1, 9, 1, 8, 90.f, 300.f, true, false, 1599) == M::kOwn && m.Look(1, 9, 1, 8, 90.f, 300.f, true, false, 1600) == M::kJump);
        CHECK(m.Look(1, 9, 1, 9, 90.f, 300.f, true, false, 2000) == M::kPull && m.Look(1, 9, 1, 9, 90.f, 300.f, true, false, 3500) == M::kJump && m.Look(1, 9, 1, 8, 90.f, 20.f, true, true, 4000) == M::kJump);
        CHECK(m.Look(0x1B, 9, 0x1B, 9, 2.f, 50.f, false, false, 10) == M::kCopy && m.Look(0x1B, 9, 0x1B, 10, 2.f, 50.f, false, false, 10) == M::kOwn && m.Look(0x1B, 9, 0x1B, 9, 7.f, 50.f, false, false, 10) == M::kOwn);
        float nan = 0.f; nan /= nan;
        CHECK(m.Look(1, 9, 1, 9, nan, 50.f, true, false, 10) == M::kOwn);
        CHECK(!m.Play(0, 5, 1000) && !m.Play(5, 5, 1000) && m.Play(6, 5, 1000) && !m.Play(6, 6, 1016) && m.Play(6, 5, 1100) && !m.Play(6, 5, 1200) && !m.Play(6, 5, 9000) && m.Play(7, 5, 9100));
        // one who walks behind catches up with the leader's, and one ahead is waited for, never going backwards
        for (float gap : {-60.f, 60.f}) {
            float a = 0.f, b = -gap;
            bool back = false;
            for (int i = 0; i < 60 * 25; ++i) {
                a += 9.f / 60.f;
                const float was = b;
                b += 9.f / 60.f;
                const float d = a - b, s = M::Step(d < 0.f ? -d : d, 1.f / 60.f);
                b += d < 0.f ? -s : s;
                back = back || b < was;
            }
            CHECK(!back && a - b < 0.5f && b - a < 0.5f);
        }
    }
    for (int lossy = 0; lossy < 2; ++lossy) {   // two bosses with heads of their own, the word ten times a second and late: how much of the time do they do the same?
        std::srand(7 + lossy);
        const BossKind& k = kBossKinds[5];
        FoeBook book[2];
        BossFollow follow;
        uint32_t state[2] = {0, 0}, until[2] = {0, 0};
        struct Word { uint32_t at; WireFoes p; };
        std::vector<Word> way;
        uint32_t seq = 0, same = 0, all = 0, sent = 0, apart = 0, longest = 0;
        for (int n = 0; n < 2; ++n) { book[n].Clear(); book[n].Enter(3, 0); book[n].SetMe(n); }
        const uint16_t key = BossKey(5, 7);
        for (uint32_t now = 1000; now < 181000; now += 16) {
            for (int n = 0; n < 2; ++n)
                if (now >= until[n]) { state[n] = std::rand() % 7; until[n] = now + 600 + std::rand() % 2500; }
            const FoeBook::Role lead = book[0].Ask(key, 2, now), role = book[1].Ask(key, 1, now);
            if (lead == FoeBook::kLead && now - sent >= kFoeSendMs) {
                sent = now;
                WireFoes p = {};
                p.count = 1; p.who = 0; p.area = 3; p.seq = ++seq;
                FoeWire& w = p.foe[0];
                book[0].Fill(key, &w);
                w.health = 1; w.state = (uint8_t)state[0];
                CHECK(FoesOk(p, FoesSize(1)));
                if (!lossy || std::rand() % 100 >= 30) way.push_back({now + 40 + (uint32_t)std::rand() % 60, p});
            }
            for (size_t i = 0; i < way.size();) {
                if (now >= way[i].at) { book[1].Take(way[i].p, now); way.erase(way.begin() + (long)i); }
                else ++i;
            }
            const FoeBook::Foe* f = book[1].At(key);
            uint32_t want = 0;
            if (role == FoeBook::kFollow && f && follow.Look(k, state[1], 0, f->last.state, 0, f->heardAt, now, &want) == BossFollow::kBegin) { state[1] = want; until[1] = now + 600 + std::rand() % 2500; }
            if (now < 5000) continue;
            CHECK(role == FoeBook::kFollow);
            ++all;
            if (state[0] == state[1]) { ++same; apart = 0; }
            else { apart += 16; if (apart > longest) longest = apart; }
        }
        CHECK(same * 100 > all * (lossy ? 65u : 75u) && longest < (lossy ? 2000u : 900u));
        std::printf("a boss of two games: the same in %u %% of the time%s, never apart for more than %u ms\n", same * 100 / all, lossy ? " with a third of the words lost" : "", longest);
    }
    std::printf("netfoe: %d of %d checks failed\n", g_bad, g_all);
    return g_bad ? 1 : 0;
}
