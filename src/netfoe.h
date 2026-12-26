// The enemies of a shared story: who leads which one, and what is told of him. Portable, tested by tests/test_netfoe.cpp.
//
// An enemy stands in the files of his place under a number of its own (`key`), the same in every game. Each is led by one game: it
// runs him as ever and tells the others ten times a second where he is and what he does; theirs only show it. The lead goes to
// whoever's York is clearly nearer, so that an enemy goes for the player beside him.
//
// Nobody hands out the leads. Every told enemy carries an `epoch`: the higher one wins, the lower player's number when they are
// equal, and a leader who falls silent is replaced by the lowest number that is there. Games that thought differently for a moment
// agree again with the next datagram.
#pragma once
#include <stdint.h>

namespace ufx {
namespace net {

constexpr uint32_t kFoesMark = 0x46584655u;
constexpr int kFoesPerPacket = 20, kFoesMax = 160;
constexpr uint32_t kFoeSendMs = 100, kFoeSilentMs = 1500, kFoeWaitMs = 1000, kFoeGiveMs = 1500, kFoeLagMs = 130;
// The enemies the open country makes by itself have no number in the files: the game that made one gives it a number above those.
constexpr uint32_t kFoeForgetMs = 10000;
inline bool Made(uint16_t key) { return key >= 0x8000u && key != 0xFFFFu; }
inline uint16_t MadeKey(int player, uint32_t serial) { const uint16_t k = (uint16_t)(0x8000u | (uint32_t)(player & 3) << 12 | (serial & 0xFFFu)); return k; }
enum FoeFlag : uint8_t { kFoeDead = 1, kFoeWaits = 2, kFoeTurned = 4 };  // waits = he lies in wait for a York and has not come out yet;
// turned = he goes on walls and ceilings, `turn` says how he is turned (a quaternion, ten-thousandths)

// His states (+618h). A hit of another player begins the same one here, not merely "he reels": thrown back, knocked down and falling dead
// look different and take different times, and the body lies and fades from there. Only these beginnings are taken from the wire.
inline bool FoeGrips(int state) { return state == 0xC || state == 0xD; }
inline uint16_t FoeFall(int state, int step) {
    const bool ok = state == 0xF ? step == 0 || step == 10 || step == 20 : state == 0x10 ? step == 10 || step == 20 : state == 0x13 && step == 0;
    return ok ? (uint16_t)(state | step << 8) : (uint16_t)0;
}
// The game throws dice for one of two ways to fall dead; the number of the enemy decides instead, the same in every game.
inline int FoeLies(uint16_t key) { return 1 + ((key ^ key >> 1 ^ key >> 4) & 1); }

struct FoeWire {
    uint16_t key;
    uint8_t epoch, to;      // `to` = the player the lead is offered to, FFh nobody
    float pos[3];
    uint16_t yaw;           // a turn = 65536
    uint16_t motion;        // the number of his motion, 0 = not known
    uint16_t frame;         // sixteenths
    int16_t health;
    uint8_t state, flags, rate, step;  // rate: thirty-seconds; step: of a boss's state
    int16_t turn[4];
};
static_assert(sizeof(FoeWire) == 36, "the wire format of an enemy");
struct WireFoes {
    uint32_t mark;
    uint16_t version;
    uint8_t count, who;
    uint32_t key;
    uint32_t seq;
    uint8_t area, variant;
    uint16_t run;  // the story's game: what is told of the one before a load is not taken
    FoeWire foe[kFoesPerPacket];
};
static_assert(sizeof(WireFoes) == 20 + 36 * kFoesPerPacket, "the wire format of the enemies");

inline bool FoeFinite(float v) { return v > -100000.f && v < 100000.f; }  // (false for what is not a number)
inline bool FoeTurnOk(const int16_t t[4]) {  // of length one, as near as makes no matter
    int64_t sum = 0;
    for (int i = 0; i < 4; ++i) sum += (int64_t)t[i] * t[i];
    return sum > 98000000 && sum < 102000000;
}
// The turn of a quaternion into the wire; false = it is none.
inline bool FoeTurn(const float q[4], int16_t t[4]) {
    float sum = 0.f;
    for (int i = 0; i < 4; ++i) {
        if (!(q[i] > -1.01f && q[i] < 1.01f)) return false;
        sum += q[i] * q[i];
        t[i] = (int16_t)(int)(q[i] * 10000.f + (q[i] < 0.f ? -0.5f : 0.5f));
    }
    return sum > 0.985f && sum < 1.015f && FoeTurnOk(t);
}
inline bool FoeOk(const FoeWire& f) {
    return f.key != 0xFFFF && (f.to == 0xFF || f.to < 4) && FoeFinite(f.pos[0]) && FoeFinite(f.pos[1]) && FoeFinite(f.pos[2]) && f.health >= 0 && f.health < 30000 && f.state < 0x40 &&
           (f.flags & ~kFoeTurned) <= kFoeWaits && f.motion < 0x5000 && (!(f.flags & kFoeTurned) || FoeTurnOk(f.turn));
}
// The length of a datagram of `count` enemies, and whether one that came is whole.
inline int FoesSize(int count) { return 20 + 36 * count; }
inline bool FoesOk(const WireFoes& p, int size) {
    if (p.count > kFoesPerPacket || size != FoesSize(p.count) || p.area >= 0x60 || p.variant >= 8 || p.who >= 4) return false;
    for (int i = 0; i < p.count; ++i)
        if (!FoeOk(p.foe[i])) return false;
    return true;
}

// A boss is fought by every game for itself, against one health. The blows are told one by one; that alone does not bring in a player
// who comes when the fight has begun, nor what a boss heals of himself. So each game also says now and then how much of him is left,
// as a share of the whole, and since when it fights him. The longest fight is right, the lower number when they are equal.
class BossShare {
public:
    static constexpr uint32_t kTellMs = 2000, kQuietMs = 1500, kEvenS = 3;
    static constexpr uint32_t kFar = 65535 / 20;  // so far apart, he is put right in the middle of the blows too
    void Begin(uint32_t now) { began_ = now; told_ = now; struck_ = now - kQuietMs; }
    void Struck(uint32_t now) { struck_ = now; }
    bool Due(uint32_t now) {
        if (now - told_ < kTellMs) return false;
        told_ = now;
        return true;
    }
    uint32_t Age(uint32_t now) const { return (now - began_) / 1000u; }
    static uint16_t Of(float has, float whole) {
        const float s = has / whole * 65535.f;
        return s >= 65535.f ? (uint16_t)65535 : s > 0.f ? (uint16_t)s : (uint16_t)0;
    }
    // Is `share` of player `who`, who has fought him for `age` seconds, right for this game, where `mine` is left?
    bool Take(int who, uint32_t age, uint16_t share, int me, uint16_t mine, uint32_t now) {
        const uint32_t own = Age(now);
        if (age > 86400u || !share || who == me) return false;
        if (age + kEvenS < own || (age <= own + kEvenS && who > me)) return false;
        const uint32_t d = share > mine ? (uint32_t)(share - mine) : (uint32_t)(mine - share);
        if (d < 66u) return false;  // (a thousandth)
        if (d < kFar && now - struck_ < kQuietMs) return false;
        began_ = now - age * 1000u;  // one fight from now on
        return true;
    }

private:
    uint32_t began_ = 0, told_ = 0, struck_ = 0;
};

// Where a boss stands and what he does. One game leads him, chosen like the leader of any enemy (FoeBook, under a key no file uses);
// the others stand theirs in the same place and begin the same states. A boss that holds a York, falls or goes over to the next part
// of the fight is about his own game, so only the states in `begins` are ever taken from another one.
struct BossKind {
    uint32_t vtable, begin;   // his class, and its own function that begins a state
    uint32_t begins;          // the states that may be begun from outside, as bits
    bool motion;              // that function takes a motion too (-1 = its own)
};
constexpr BossKind kBossKinds[] = {
    {0x782974, 0x67B750, 0x0AE1FFu, true},  {0x782ABC, 0x681210, 0x0AE1FFu, true},  {0x783094, 0x687200, 0x0AE1FFu, true},
    {0x783144, 0x68D1B0, 0x0007FFu, false}, {0x783264, 0x6934D0, 0x00047Bu, false}, {0x78334C, 0x6980B0, 0x00007Fu, false},
    {0x783724, 0x6A0170, 0x00077Fu, false},
};
constexpr int kBossKindCount = 7;
// The last of the list stands on one of four turning tiers and nowhere else: each update of his puts him back on the one he is on, at the
// angle he is found at (6A13F0). So his place is taken over only while both games have him standing on the same tier (`frame` of his record
// is that tier + 1, 0 = in a leap or in the middle of something); if they stay on two tiers he is put on the leader's one.
constexpr int kBossTiers = 6;
struct BossTier {
    enum Do { kLeave, kPlace, kMove };
    uint32_t apart;  // since when on two tiers, 0 = they are not
    Do Look(uint32_t mine, uint32_t told, uint32_t now) {
        if (!mine || !told || mine > 4 || told > 4) { apart = 0; return kLeave; }
        if (mine == told) { apart = 0; return kPlace; }
        if (!apart) apart = now ? now : 1u;
        if (now - apart < 2500u) return kLeave;
        apart = 0;
        return kMove;
    }
};
constexpr uint8_t kBossSteps = 12;
inline uint16_t BossKey(int kind, uint32_t part) { return (uint16_t)(0x7F00u | (uint32_t)kind << 4 | (part & 0xFu)); }
inline bool IsBossKey(uint16_t key) { return (key & 0xFF00u) == 0x7F00u; }
inline bool BossBegins(const BossKind& k, uint32_t state) { return state < 32 && (k.begins >> state & 1); }

// What a game that does not lead does about his state. His own head goes on thinking (that is what keeps his blows, sparks and sounds
// whole), so he may choose something else for a moment; he is put right when the leader, asked later than that, still says otherwise.
class BossFollow {
public:
    enum Do { kNothing, kBegin, kForward };  // kForward: the next step of the state he is in
    static constexpr uint32_t kGraceMs = 250, kAgainMs = 200, kBehindMs = 300;
    void Clear() { *this = BossFollow(); }
    // `heardAt` = when the leader's word came. *state = what to begin.
    Do Look(const BossKind& k, uint32_t mine, uint32_t step, uint32_t told, uint32_t toldStep, uint32_t heardAt, uint32_t now, uint32_t* state) {
        if (!known_ || mine != mine_) {
            mine_ = mine;
            changedAt_ = now;
            behind_ = false;
        }
        const bool news = !known_ || told != told_;
        told_ = told;
        known_ = true;
        if (!BossBegins(k, mine)) return kNothing;           // (he is at something of this game's own)
        const uint32_t want = BossBegins(k, told) ? told : 0;  // (the leader's is at something of that game's own: this one waits)
        if (want != mine) {
            behind_ = false;
            if (news) owed_ = true;
            if (!owed_ && (int32_t)(heardAt - changedAt_) < (int32_t)kGraceMs) return kNothing;
            if (asked_ && now - askedAt_ < kAgainMs) return kNothing;
            asked_ = true;
            askedAt_ = now;
            *state = want;
            return kBegin;
        }
        owed_ = false;
        // He waits here for something the leader's has already met (York is near that one, not this one).
        if (want != told || toldStep <= step || toldStep > kBossSteps) {
            behind_ = false;
            return kNothing;
        }
        if (!behind_ || step != behindStep_) {
            behind_ = true;
            behindStep_ = step;
            behindAt_ = now;
            return kNothing;
        }
        if (now - behindAt_ < kBehindMs) return kNothing;
        behind_ = false;
        return kForward;
    }

private:
    uint32_t mine_ = 0, told_ = 0, changedAt_ = 0, askedAt_ = 0, behindAt_ = 0, behindStep_ = 0;
    bool known_ = false, owed_ = false, asked_ = false, behind_ = false;
};

class FoeBook {
public:
    enum Role { kWait, kLead, kFollow };
    struct Foe {
        uint16_t key;
        uint8_t leader, epoch, to;
        bool used, heard, dead, told;
        bool up;                // he has come out somewhere: he lies in wait in no game any more
        uint32_t since, heardAt, giveAt, movedAt, lossAt, askedAt;
        FoeWire last;
        float from[3], at[3];   // the two last places told
        uint16_t fromYaw, atYaw;
        int16_t fromTurn[4];
        uint32_t fromMs, atMs;
    };

    void Clear() {
        for (Foe& f : foe_) f = Foe();
        for (uint32_t& s : seq_) s = 0;
        area_ = variant_ = 0xFF;
        cursor_ = deadCursor_ = 0;
        sentAt_ = 0;
    }
    // The place this York is in; another one = everything about the last is forgotten.
    bool Enter(uint8_t area, uint8_t variant) {
        if (area == area_ && variant == variant_) return false;
        Clear();
        area_ = area;
        variant_ = variant;
        return true;
    }
    void SetMe(int me) { me_ = (uint8_t)me; }
    int Me() const { return me_; }

    // Who leads the enemy `key`, asked once an update for each that this game has. `others` = the players in this place, as bits.
    Role Ask(uint16_t key, uint8_t others, uint32_t now) {
        Foe* f = Get(key, now);
        if (!f) return kLead;  // (no room: each game its own, as without a session)
        f->askedAt = now;
        others &= (uint8_t)~(1u << me_);
        if (f->leader == me_) {
            return kLead;
        }
        if (!others) {
            Lead(*f, now);
            return kLead;
        }
        const uint32_t patience = f->leader == 0xFF ? kFoeWaitMs : kFoeSilentMs;
        const bool gone = f->leader != 0xFF && !(others & (1u << f->leader));
        if (gone || now - (f->leader == 0xFF ? f->since : f->heardAt) >= patience) {
            int lowest = me_;
            for (int n = 0; n < 4; ++n)
                if ((others & (1u << n)) && n < lowest) lowest = n;
            if (lowest == me_ || f->leader == lowest) {  // (the lowest one is silent about him too)
                Lead(*f, now);
                return kLead;
            }
            f->leader = (uint8_t)lowest;
            f->heardAt = now;
        }
        return f->heard ? kFollow : kWait;
    }
    // A leader offers the enemy to the player who is clearly nearer. `mine` and `dist[n]` = the distances, below 0 = not there.
    // `busy` = he is in the middle of something that is about this York (a grip, a fall).
    void Offer(uint16_t key, float mine, const float dist[4], bool busy, uint32_t now) {
        Foe* f = Find(key);
        if (!f || f->leader != me_) return;
        if (f->to != 0xFF && now - f->giveAt >= kFoeGiveMs) f->to = 0xFF;
        if (busy || f->to != 0xFF || now - f->movedAt < 2000u) {
            if (busy) f->to = 0xFF;
            return;
        }
        int best = -1;
        for (int n = 0; n < 4; ++n)
            if (n != me_ && dist[n] >= 0.f && (best < 0 || dist[n] < dist[best])) best = n;
        if (best < 0 || dist[best] * 1.5f + 20.f >= mine) return;
        f->to = (uint8_t)best;
        f->giveAt = now;
    }
    void Died(uint16_t key, uint32_t now) {
        if (Foe* f = Get(key, now)) f->dead = true;
    }
    bool Dead(uint16_t key) const {
        const Foe* f = Find(key);
        return f && f->dead;
    }
    // An enemy who lay in wait has come out, here or in another game.
    void Up(uint16_t key, uint32_t now) {
        if (Foe* f = Get(key, now)) f->up = true;
    }
    bool IsUp(uint16_t key) const {
        const Foe* f = Find(key);
        return f && f->up;
    }
    const Foe* At(uint16_t key) const { return Find(key); }
    // He holds the York of the game that leads him: no blow of another player counts until that is over.
    bool HoldsAnother(uint16_t key, uint32_t now) const {
        const Foe* f = Find(key);
        return f && f->heard && f->leader != me_ && f->leader < 4 && now - f->heardAt < kFoeSilentMs && FoeGrips(f->last.state);
    }
    const Foe& Nth(int i) const { return foe_[i]; }  // (0..kFoesMax-1, used or not)
    // Health was lost here or somebody told of a loss: what the leader says of it is old for a moment.
    void Loss(uint16_t key, uint32_t now) {
        if (Foe* f = Get(key, now)) f->lossAt = (now ? now : 1u);
    }
    // The health a follower should have: his own, or the leader's when nothing is under way.
    int Health(uint16_t key, int own, uint32_t now) const {
        const Foe* f = Find(key);
        if (!f || !f->heard || f->leader == me_ || f->last.health <= 0 || own <= 0 || (f->lossAt && now - f->lossAt < 1500u)) return own;
        return f->last.health;
    }

    // What came. False: it is old, or about another place.
    bool Take(const WireFoes& p, uint32_t now) {
        if (p.who >= 4 || p.who == me_ || p.area != area_ || p.variant != variant_) return false;
        if (seq_[p.who] && (int32_t)(p.seq - seq_[p.who]) <= 0 && seq_[p.who] - p.seq < 1000u) return false;
        seq_[p.who] = p.seq;
        for (int i = 0; i < p.count; ++i) {
            const FoeWire& w = p.foe[i];
            Foe* f = Get(w.key, now);
            if (!f) continue;
            if (w.flags & kFoeDead) {
                f->dead = true;
                continue;
            }
            if (!(w.flags & kFoeWaits)) f->up = true;  // (whoever says it)
            const int8_t newer = (int8_t)(w.epoch - f->epoch);
            const bool stale = f->leader != me_ && f->leader != p.who && f->leader != 0xFF && now - f->heardAt > kFoeSilentMs;
            const bool theirs = f->leader == p.who ? newer >= 0 : f->leader == 0xFF || newer > 0 || (newer == 0 && p.who < f->leader) || stale;
            if (!theirs) continue;
            if (w.to == me_) {  // the lead is offered to this game
                Note(*f, w, now);
                f->epoch = w.epoch;
                Lead(*f, now);
                continue;
            }
            f->leader = p.who;
            f->epoch = w.epoch;
            f->to = 0xFF;
            f->heardAt = now;
            Note(*f, w, now);
        }
        return true;
    }
    // Where a followed enemy is now: between the two last places told, a little behind.
    bool Where(uint16_t key, uint32_t now, float pos[3], float* yaw) const {
        const Foe* f = Find(key);
        if (!f || !f->heard) return false;
        const uint32_t span = f->atMs - f->fromMs;
        float t = 1.f;
        if (span > 0 && span < 1000u) {
            const int32_t into = (int32_t)(now - f->atMs);
            t = (float)into / (float)span;
            t = t < 0.f ? 0.f : t > 1.f ? 1.f : t;
        }
        const float dx = f->at[0] - f->from[0], dz = f->at[2] - f->from[2];
        if (dx * dx + dz * dz > 60.f * 60.f) t = 1.f;  // (he was put somewhere else: no slide across the room)
        for (int i = 0; i < 3; ++i) pos[i] = f->from[i] + (f->at[i] - f->from[i]) * t;
        const int16_t turn = (int16_t)(f->atYaw - f->fromYaw);
        *yaw = (float)(int16_t)(uint16_t)(f->fromYaw + (int)((float)turn * t)) * (6.28318531f / 65536.f);
        return true;
    }

    // How one on the walls is turned now: between the two last told, the short way round, of length one again.
    bool Turned(uint16_t key, uint32_t now, float q[4]) const {
        const Foe* f = Find(key);
        if (!f || !f->heard || !(f->last.flags & kFoeTurned)) return false;
        const uint32_t span = f->atMs - f->fromMs;
        float t = span > 0 && span < 1000u ? (float)(int32_t)(now - f->atMs) / (float)span : 1.f;
        t = t < 0.f ? 0.f : t > 1.f ? 1.f : t;
        float dot = 0.f, len = 0.f;
        for (int i = 0; i < 4; ++i) dot += (float)f->fromTurn[i] * (float)f->last.turn[i];
        for (int i = 0; i < 4; ++i) {
            const float a = dot < 0.f ? -(float)f->fromTurn[i] : (float)f->fromTurn[i];
            q[i] = (a + ((float)f->last.turn[i] - a) * t) / 10000.f;
            len += q[i] * q[i];
        }
        if (!(len > 0.2f)) return false;
        float r = len > 1.f ? len : 1.f;
        for (int i = 0; i < 12; ++i) r = 0.5f * (r + len / r);
        for (int i = 0; i < 4; ++i) q[i] /= r;
        return true;
    }

    // The datagrams of a leader: Begin, Add for each enemy he leads (those it returns true for go in), End when it is time.
    bool Due(uint32_t now) const { return !sentAt_ || now - sentAt_ >= kFoeSendMs; }
    void Sent(uint32_t now) { sentAt_ = (now ? now : 1u); }
    // Which of this game's enemies are told in this datagram: all while they fit, else by turns.
    int First(int leading) {
        if (leading <= kFoesPerPacket - 2) return 0;
        cursor_ = (cursor_ + kFoesPerPacket - 2) % leading;
        return cursor_;
    }
    void Fill(uint16_t key, FoeWire* w) const {
        const Foe* f = Find(key);
        w->key = key;
        w->epoch = f ? f->epoch : 0;
        w->to = f ? f->to : 0xFF;
    }
    // Up to two of the dead, by turns: a player who comes later learns whom he will not meet.
    int FillDead(FoeWire* w, int room) {
        int n = 0;
        for (int i = 0; i < kFoesMax && n < 2 && n < room; ++i) {
            const Foe& f = foe_[(deadCursor_ + i) % kFoesMax];
            if (!f.used || !f.dead) continue;
            w[n] = FoeWire();
            w[n].key = f.key;
            w[n].to = 0xFF;
            w[n].flags = kFoeDead;
            ++n;
            if (n == 2 || n == room) {
                deadCursor_ = (deadCursor_ + i + 1) % kFoesMax;
                return n;
            }
        }
        deadCursor_ = 0;
        return n;
    }

private:
    const Foe* Find(uint16_t key) const {
        for (const Foe& f : foe_)
            if (f.used && f.key == key) return &f;
        return nullptr;
    }
    Foe* Find(uint16_t key) { return const_cast<Foe*>(static_cast<const FoeBook*>(this)->Find(key)); }
    Foe* Get(uint16_t key, uint32_t now) {
        if (Foe* f = Find(key)) return f;
        if (key == 0xFFFF) return nullptr;
        for (Foe& f : foe_) {
            if (f.used) continue;
            f = Foe();
            f.used = true;
            f.key = key;
            f.leader = f.to = 0xFF;
            f.since = f.heardAt = now;
            return &f;
        }
        for (Foe& f : foe_) {  // full: a made one nobody has seen or spoken of for a while gives way (those of the files stay known as dead)
            if (!Made(f.key) || now - f.askedAt < kFoeForgetMs || now - f.heardAt < kFoeForgetMs || now - f.since < kFoeForgetMs) continue;
            f = Foe();
            f.used = true;
            f.key = key;
            f.leader = f.to = 0xFF;
            f.since = f.heardAt = now;
            return &f;
        }
        return nullptr;
    }
    void Lead(Foe& f, uint32_t now) {
        f.leader = me_;
        ++f.epoch;
        f.to = 0xFF;
        f.movedAt = now;
    }
    static void Note(Foe& f, const FoeWire& w, uint32_t now) {
        const bool first = !f.heard;
        for (int i = 0; i < 3; ++i) {
            f.from[i] = first ? w.pos[i] : f.at[i];
            f.at[i] = w.pos[i];
        }
        f.fromYaw = first ? w.yaw : f.atYaw;
        for (int i = 0; i < 4; ++i) f.fromTurn[i] = first || !(f.last.flags & kFoeTurned) ? w.turn[i] : f.last.turn[i];
        f.atYaw = w.yaw;
        f.fromMs = first ? now - kFoeSendMs : f.atMs;
        f.atMs = now;
        f.last = w;
        f.heard = true;
    }

    Foe foe_[kFoesMax];
    uint32_t seq_[4], sentAt_;
    uint8_t me_, area_, variant_;
    int cursor_, deadCursor_;
};

// The residents. They live by one timetable and one clock in every game, so each game goes on leading its own: who opens a door, sits down
// or takes a broom does it by himself. What is told of them (in the enemies' datagram, under numbers of their own) only takes away the
// small differences: one on the same way as in the leader's game is drawn to the leader's place, one far off and not looked at is put on
// that way, and one who does the same thing on the same spot does it in the same motion.
constexpr uint8_t kManWalks = 1;  // +618h
inline uint16_t ManKey(int id) { return (uint16_t)(0x7D00u | (uint32_t)(id & 0x7F)); }
inline bool IsManKey(uint16_t key) { return key >= 0x7D00u && key <= 0x7D7Fu; }
// What he is about, in the place of the health (1..16384): the node he walks to, or the action and its step (+D58h, +619h).
inline int16_t ManWhat(uint8_t state, int node, int action, int step) {
    if (state == kManWalks) return (int16_t)(node >= 0 && node < 16000 ? node + 1 : 0);
    return (int16_t)(((action & 0x7F) | (step & 0x7F) << 7) + 1);
}
struct ManFollow {
    enum Do { kOwn, kPull, kJump, kCopy };
    uint32_t offAt;     // since when he is on another part of the way, or far behind, 0 = he is not
    uint16_t played;    // the leader's motion begun last
    uint8_t fought;     // how often the game took it back
    uint32_t playedAt;
    // `dist` = between the two places; `york` = from this York to the nearer of them; `onWay` = the leader's next node is on his way here
    Do Look(uint8_t state, int16_t what, uint8_t theirs, int16_t about, float dist, float york, bool onWay, bool fresh, uint32_t now) {
        if (state != theirs || !what || !about || !(dist >= 0.f && dist < 1.0e6f)) { offAt = 0; return kOwn; }
        if (state != kManWalks) {
            offAt = 0;
            return what == about && dist < 6.f ? kCopy : kOwn;
        }
        const bool same = what == about, unseen = fresh || york > 250.f;
        if (same && (dist < 15.f || !unseen)) { offAt = 0; return dist > 0.2f ? kPull : kOwn; }
        if ((!same && !onWay) || dist < 6.f || !unseen) { offAt = 0; return kOwn; }
        if (!offAt) offAt = now ? now : 1u;
        if (!fresh && now - offAt < 1500u) return same ? kPull : kOwn;
        offAt = 0;
        return kJump;
    }
    // How far he is drawn in this update: half of what is left in a second, never faster than somebody strolls.
    static float Step(float dist, float seconds) {
        const float v = dist * 2.f < 5.f ? dist * 2.f : 5.f, s = v * seconds;
        return s > dist ? dist : s;
    }
    // The leader's motion in the place of his own; false when the game has twice put its own back.
    bool Play(uint16_t want, uint16_t is, uint32_t now) {
        if (!want || want == is) return false;
        if (want != played) { played = want; fought = 0; }
        else if (now - playedAt < 1000u) { if (fought < 2) ++fought; }
        if (fought >= 2) return false;
        playedAt = now;
        return true;
    }
};

}  // namespace net
}  // namespace ufx
