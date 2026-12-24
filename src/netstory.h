// The co-op story: what the multiplayer needs so that several players go through one story together. Two layers, both without
// a word about Windows or the game, so that the build host can try them:
//
//  StoryLink   an ordered channel that loses nothing between two games, on top of the session's datagrams. What goes through it
//              are records of sixteen bytes: a kind and four numbers. No text, no name of a file, nothing of a free size.
//  StoryState  the part of the game's state that is the same for everybody (flags, variables, chapter, items, money). Each game
//              compares it with a copy ten times a second and tells the others what changed. The table of the fields says where
//              they are and between which bounds a value may lie: a record names a field by its place in that table, so nothing
//              that comes over the wire can point anywhere else in the game's memory, and a value out of bounds is not written.
//
// The order of things is the server's. A caller's change is written in its own game at once and goes to the server; the server
// writes it, and tells everybody, the caller too. A caller leaves alone what others say of a field while a change of its own is
// on the way there and back: when it is back, the server's order holds everywhere.
//
// An event script that one game started (its owner) runs in the other games as well, as a picture of it (a mirror). What the
// mirror's run writes into the shared state is thrown away, and what the owner's run wrote is taken in its place, when both
// are over: so an item is given once, and an answer counts as the owner gave it.
#pragma once
#include <stdint.h>

namespace ufx {
namespace net {

constexpr uint32_t kStoryMark = 0x54584655u;  // "UFXT"

struct StoryMsg {
    uint8_t kind;   // StoryKind
    uint8_t who;    // whose it is: set by the server
    uint16_t a;
    uint32_t b, c, d;
};
static_assert(sizeof(StoryMsg) == 16, "a record of the story");

constexpr int kStoryPerPacket = 40;
struct WireStory {
    uint32_t mark;
    uint16_t version, count;
    uint32_t key;
    uint32_t epoch;       // the run of the sender's numbers: another one = it started anew
    uint32_t first;       // the number of the first record here (numbers start at 1)
    uint32_t ackEpoch;    // the receiver's run as this game knows it, 0 = it knows none
    uint32_t ack;         // every record up to this one has come
    uint32_t stamp;       // counts the sender's datagrams: an older one that comes late says nothing about what has come
    StoryMsg msg[kStoryPerPacket];
};
static_assert(sizeof(WireStory) == 672, "the wire format of the story");

// One direction out and one in, between two games.
class StoryLink {
public:
    static constexpr int kQueue = 4096, kWindow = 200, kInbox = 1024;
    static constexpr uint32_t kResendMs = 120, kIdleMs = 1000;

    void Reset(uint32_t epoch) {
        epoch_ = epoch ? epoch : 1u;
        head_ = 1;
        next_ = 1;
        sent_ = 1;
        theirEpoch_ = 0;
        got_ = 0;
        inHead_ = inCount_ = 0;
        ackDue_ = false;
        lastOut_ = lastTry_ = 0;
        any_ = false;
        heard_ = false;
        restarted_ = false;
        stamp_ = 0;
        known_ = 0;
    }
    // False: the queue is full, which takes a receiver that has stopped listening. The caller starts the link anew.
    bool Tell(const StoryMsg& m) {
        if (next_ - head_ >= (uint32_t)kQueue) return false;
        out_[next_ % kQueue] = m;
        ++next_;
        return true;
    }
    uint32_t Waiting() const { return next_ - head_; }
    bool Heard() const { return heard_; }        // the other game speaks this channel (an older version of the mod does not)
    // The other game lost the thread (it was started again): everything has to be told anew. True once.
    bool TakeRestart() {
        const bool r = restarted_;
        restarted_ = false;
        return r;
    }
    bool Next(StoryMsg* m) {
        if (!inCount_) return false;
        *m = in_[inHead_];
        inHead_ = (inHead_ + 1) % kInbox;
        --inCount_;
        return true;
    }
    // A datagram that is due, if one is. Called until it says no.
    bool Due(uint32_t now, WireStory* p) {
        const uint32_t most = head_ + (uint32_t)kWindow < next_ ? head_ + (uint32_t)kWindow : next_;
        if (sent_ < head_) sent_ = head_;
        if (sent_ >= most && head_ < next_ && now - lastTry_ >= kResendMs) sent_ = head_;  // nothing came back: from the start of the window
        const bool data = sent_ < most;
        if (!data && !ackDue_ && any_ && now - lastOut_ < kIdleMs) return false;
        *p = WireStory();
        p->epoch = epoch_;
        p->first = sent_;
        p->ackEpoch = theirEpoch_;
        p->ack = got_;
        p->stamp = ++stamp_;
        int n = 0;
        for (; n < kStoryPerPacket && sent_ < most; ++n) p->msg[n] = out_[sent_++ % kQueue];
        p->count = (uint16_t)n;
        if (n) lastTry_ = now;
        ackDue_ = false;
        lastOut_ = now;
        any_ = true;
        return true;
    }
    void Take(const WireStory& p) {
        if (p.count > kStoryPerPacket || !p.epoch || p.epoch == pastEpoch_) return;
        heard_ = true;
        if (p.epoch != stampEpoch_) {  // he started anew: what is still in the air from his run before is let go
            pastEpoch_ = stampEpoch_;
            stampEpoch_ = p.epoch;
            theirStamp_ = 0;
        }
        const bool newer = p.stamp > theirStamp_;
        if (newer) theirStamp_ = p.stamp;
        if (p.epoch != theirEpoch_) {
            // Another run of his numbers: it begins with 1, or this game missed its beginning and says so (ackEpoch 0).
            if (p.first != 1 || !p.count) {
                if (p.first != 1) { theirEpoch_ = 0; got_ = 0; ackDue_ = true; }
                if (newer) TakeAck(p);
                return;
            }
            theirEpoch_ = p.epoch;
            got_ = 0;
        }
        if (newer) TakeAck(p);
        for (int i = 0; i < p.count; ++i) {
            const uint32_t seq = p.first + (uint32_t)i;
            if (seq != got_ + 1) continue;  // had already, or one before it is still missing
            if (inCount_ == kInbox) break;  // not taken yet: he sends it again
            in_[(inHead_ + inCount_++) % kInbox] = p.msg[i];
            got_ = seq;
        }
        if (p.count) ackDue_ = true;
    }

private:
    void TakeAck(const WireStory& p) {
        if (p.ackEpoch == epoch_) {
            if (p.ack >= head_ && p.ack < next_) head_ = p.ack + 1;
            known_ = epoch_;
        } else if (known_ == epoch_ && p.ackEpoch == 0) {
            restarted_ = true;  // he had this run and has it no more
            known_ = 0;
        }
    }
    StoryMsg out_[kQueue], in_[kInbox];
    uint32_t epoch_, head_, next_, sent_;  // head_ = the oldest record not confirmed, next_ = the number of the next new one
    uint32_t theirEpoch_, got_, known_ = 0;
    uint32_t stamp_ = 0, theirStamp_ = 0, stampEpoch_ = 0, pastEpoch_ = 0;
    int inHead_, inCount_;
    uint32_t lastOut_, lastTry_;
    bool ackDue_, any_, heard_, restarted_;
};

// ---- The shared state ------------------------------------------------------------------------------------------------------------

enum StoryKind : uint8_t {
    kStNone = 0,
    kStSet = 1,       // a = cell, b = value (a cell of bits: b = which bits, c = their values)
    kStAdd = 2,       // a = cell, b = what is added (a signed number, or a float's bits)
    kStFull = 3,      // a = cell, b = value: the server's word on it, whatever was there
    kStFullEnd = 4,   // the whole state has been told; b = its sum
    kStAudit = 5,     // b = the sum of the server's state here in the order
    kStAskFull = 6,   // a caller's sums do not agree
    kStFirstOther = 16,  // everything above is for the layer above (events, enemies, the start)
};

enum StoryClass : uint8_t { kFieldSet = 0, kFieldBits = 1, kFieldAdd = 2, kFieldAddFloat = 3 };

struct StoryField {
    uint32_t offset;     // from the start of the game's state object
    uint8_t size;        // of an element: 1, 2 or 4
    uint8_t cls;         // StoryClass
    uint16_t count;
    int32_t low, high;   // a value outside is not written (bits: not looked at; a float: its bounds as whole numbers)
    uint32_t stride;     // from one element to the next, 0 = its size
};

inline float StoryFloat(uint32_t bits) {
    union { uint32_t u; float f; } v;
    v.u = bits;
    return v.f;
}
inline uint32_t StoryBits(float f) {
    union { uint32_t u; float f; } v;
    v.f = f;
    return v.u;
}

class StoryState {
public:
    static constexpr int kMaxCells = 8192, kHeld = 4096;
    typedef void (*TellFn)(void* ctx, const StoryMsg& m);          // to the server, or (on the server) to every caller
    typedef void (*WroteFn)(void* ctx, int cell, uint32_t was, uint32_t now);  // a value of another player was written

    // `base` = the game's state object. False: the table has more cells than there is room for.
    bool Bind(const StoryField* table, int fields, uint8_t* base, bool server, TellFn tell, WroteFn wrote, void* ctx) {
        table_ = table;
        fields_ = fields;
        base_ = base;
        server_ = server;
        tell_ = tell;
        wrote_ = wrote;
        ctx_ = ctx;
        cells_ = 0;
        for (int f = 0; f < fields; ++f) {
            if (cells_ + table[f].count > kMaxCells) return false;
            for (int i = 0; i < table[f].count; ++i) {
                field_[cells_] = (uint16_t)f;
                index_[cells_++] = (uint16_t)i;
            }
        }
        for (int c = 0; c < cells_; ++c) {
            pending_[c] = 0;
            shadow_[c] = Read(c);
        }
        ready_ = server;   // a caller waits for the whole state first
        mirror_ = false;
        fullSum_ = 0;
        wrong_ = 0;
        return true;
    }
    int Cells() const { return cells_; }
    bool Ready() const { return ready_; }
    uint32_t Refused() const { return wrong_; }
    void Rebase(uint8_t* base) { base_ = base; }
    const StoryField& FieldOf(int cell) const { return table_[field_[cell]]; }
    int IndexOf(int cell) const { return index_[cell]; }

    // What this game changed since the last time goes out. While a mirror runs nothing does: its writes are not the story's.
    int Look() {
        if (!ready_ || mirror_) return 0;
        int told = 0;
        for (int c = 0; c < cells_; ++c) {
            const uint32_t now = Read(c), was = shadow_[c];
            if (now == was) continue;
            StoryMsg m = {};
            m.a = (uint16_t)c;
            const uint8_t cls = table_[field_[c]].cls;
            if (cls == kFieldAdd) {
                m.kind = kStAdd;
                m.b = (uint32_t)(Signed(c, now) - Signed(c, was));
            } else if (cls == kFieldAddFloat) {
                m.kind = kStAdd;
                const float d = StoryFloat(now) - StoryFloat(was);
                if (!(d > -1.0e9f && d < 1.0e9f)) continue;  // not a number: kept out of the story
                m.b = StoryBits(d);
            } else if (cls == kFieldBits) {
                m.kind = kStSet;
                m.b = now ^ was;
                m.c = now & m.b;
            } else {
                m.kind = kStSet;
                m.b = now;
            }
            shadow_[c] = now;
            if (!server_ && pending_[c] < 0xFFFF) ++pending_[c];
            tell_(ctx_, m);
            ++told;
        }
        return told;
    }

    // ---- a mirror's run: between these two the writes of this game are nobody's
    void MirrorBegins() {
        Look();
        mirror_ = true;
    }
    void MirrorEnds() {
        if (!mirror_) return;
        mirror_ = false;
        for (int c = 0; c < cells_; ++c) {
            const uint32_t held = Read(c);
            if (held == shadow_[c]) continue;
            Write(c, shadow_[c]);
            if (wrote_) wrote_(ctx_, c, held, shadow_[c]);
        }
    }
    bool Mirror() const { return mirror_; }

    // A record about the state. `mine` (a caller): it was this game's own, come back from the server. False: not one of these.
    // On the server the caller of this function passes the record on to everybody when `*pass` says so.
    bool Take(const StoryMsg& m, bool mine, bool* pass) {
        *pass = false;
        if (m.kind < kStSet || m.kind > kStAskFull) return false;
        if (m.kind == kStSet || m.kind == kStAdd) {
            const int c = m.a;
            if (c >= cells_) { ++wrong_; return true; }
            const uint8_t cls = table_[field_[c]].cls;
            if ((m.kind == kStAdd) != (cls == kFieldAdd || cls == kFieldAddFloat)) { ++wrong_; return true; }
            if (mine) {
                if (pending_[c]) --pending_[c];
                return true;
            }
            if (!server_ && !ready_) return true;  // the whole state is on its way, and has this in it
            if (server_ && !Allowed(c, m)) {
                // A caller's change that cannot be. The server's own value goes to everybody, so the caller comes back to it.
                ++wrong_;
                *pass = true;  // (the caller's count of changes on the way must come out right)
                TellFull(c);
                return true;
            }
            *pass = server_;
            Merge(c, m);
            return true;
        }
        if (m.kind == kStFull && !server_) {
            const int c = m.a;
            if (c >= cells_ || !ValueOk(c, m.b)) { ++wrong_; return true; }
            pending_[c] = 0;
            Put(c, m.b);
            return true;
        }
        if (m.kind == kStFullEnd && !server_) {
            ready_ = true;
            asked_ = false;
            return true;
        }
        if (m.kind == kStAudit && !server_) {
            if (!ready_ || asked_) return true;
            for (int c = 0; c < cells_; ++c)
                if (pending_[c]) return true;  // on the way: the sums cannot agree now
            Look();
            for (int c = 0; c < cells_; ++c)
                if (pending_[c]) return true;
            if (Sum() == m.b) return true;
            asked_ = true;
            ++healed_;
            StoryMsg q = {};
            q.kind = kStAskFull;
            tell_(ctx_, q);
            return true;
        }
        if (m.kind == kStAskFull && server_) wantsFull_ = true;
        return true;
    }
    bool TakeWantsFull() {
        const bool w = wantsFull_;
        wantsFull_ = false;
        return w;
    }
    uint32_t Healed() const { return healed_; }

    // The whole state, told by the server. `to` gets the records (one caller, or all).
    void TellAll(TellFn to, void* ctx) {
        Look();
        for (int c = 0; c < cells_; ++c) {
            StoryMsg m = {};
            m.kind = kStFull;
            m.a = (uint16_t)c;
            m.b = shadow_[c];
            to(ctx, m);
        }
        StoryMsg e = {};
        e.kind = kStFullEnd;
        e.b = Sum();
        to(ctx, e);
    }
    void TellAudit() {
        if (!server_ || mirror_) return;
        Look();
        StoryMsg m = {};
        m.kind = kStAudit;
        m.b = Sum();
        tell_(ctx_, m);
    }
    uint32_t Sum() const {
        uint32_t h = 2166136261u;
        for (int c = 0; c < cells_; ++c) {
            uint32_t v = shadow_[c];
            for (int i = 0; i < 4; ++i, v >>= 8) h = (h ^ (v & 0xFF)) * 16777619u;
        }
        return h;
    }
    uint32_t Value(int c) const { return c >= 0 && c < cells_ ? shadow_[c] : 0; }
    // Takes what the game holds now as told already (its state was replaced from outside, by a load).
    void Adopt() {
        for (int c = 0; c < cells_; ++c) {
            shadow_[c] = Read(c);
            pending_[c] = 0;
        }
    }

private:
    uint8_t* At(int c) const {
        const StoryField& f = table_[field_[c]];
        return base_ + f.offset + (uint32_t)index_[c] * (f.stride ? f.stride : f.size);
    }
    uint32_t Read(int c) const {
        const volatile uint8_t* p = At(c);
        uint32_t v = 0;
        const int size = table_[field_[c]].size;
        for (int i = 0; i < size; ++i) v |= (uint32_t)p[i] << (8 * i);
        return v;
    }
    void Write(int c, uint32_t v) {
        volatile uint8_t* p = At(c);
        const int size = table_[field_[c]].size;
        for (int i = 0; i < size; ++i)
            if (p[i] != (uint8_t)(v >> (8 * i))) p[i] = (uint8_t)(v >> (8 * i));
    }
    // An element as a signed number when its bounds go below zero, unsigned otherwise.
    int32_t Signed(int c, uint32_t v) const {
        const StoryField& f = table_[field_[c]];
        if (f.low >= 0) return (int32_t)v;
        return f.size == 1 ? (int32_t)(int8_t)v : f.size == 2 ? (int32_t)(int16_t)v : (int32_t)v;
    }
    bool ValueOk(int c, uint32_t v) const {
        const StoryField& f = table_[field_[c]];
        if (f.size < 4 && (v >> (8 * f.size))) return false;
        if (f.cls == kFieldBits) return true;
        if (f.cls == kFieldAddFloat) {
            const float x = StoryFloat(v);
            return x >= (float)f.low && x <= (float)f.high;
        }
        const int32_t s = Signed(c, v);
        return s >= f.low && s <= f.high;
    }
    bool Allowed(int c, const StoryMsg& m) const {
        const uint8_t cls = table_[field_[c]].cls;
        if (cls == kFieldSet) return ValueOk(c, m.b);
        if (cls == kFieldBits) return table_[field_[c]].size == 4 || !(m.b >> (8 * table_[field_[c]].size));
        if (cls == kFieldAdd) {
            const int32_t range = table_[field_[c]].high - table_[field_[c]].low;
            return (int32_t)m.b >= -range && (int32_t)m.b <= range;
        }
        const float d = StoryFloat(m.b), range = (float)table_[field_[c]].high - (float)table_[field_[c]].low;
        return d >= -range && d <= range;
    }
    // Another player's change into this game's value.
    void Merge(int c, const StoryMsg& m) {
        const StoryField& f = table_[field_[c]];
        if (!Allowed(c, m)) { ++wrong_; return; }
        // What this game changed itself and has not told yet stays on top.
        if (f.cls == kFieldAdd || f.cls == kFieldAddFloat) {
            uint32_t s = shadow_[c];
            if (f.cls == kFieldAdd) {
                int32_t v = Signed(c, s) + (int32_t)m.b;
                v = v < f.low ? f.low : v > f.high ? f.high : v;
                s = (uint32_t)v;
                if (f.size < 4) s &= (1u << (8 * f.size)) - 1u;
            } else {
                float v = StoryFloat(s) + StoryFloat(m.b);
                v = v < (float)f.low ? (float)f.low : v > (float)f.high ? (float)f.high : v;
                s = StoryBits(v);
            }
            Put(c, s);
            return;
        }
        if (pending_[c]) return;  // this game's own word is on its way to the server and comes after this one
        if (f.cls == kFieldBits) Put(c, (shadow_[c] & ~m.b) | (m.c & m.b));
        else Put(c, m.b);
    }
    // `v` is the story's value of the cell now. What the game holds beyond the story's (a change of its own not told yet, or a
    // mirror's) is kept apart: during a mirror only the copy changes.
    void Put(int c, uint32_t v) {
        const uint32_t was = shadow_[c];
        if (mirror_) { shadow_[c] = v; return; }
        const uint32_t held = Read(c);
        shadow_[c] = v;
        if (held == was) {
            if (v != was) {
                Write(c, v);
                if (wrote_) wrote_(ctx_, c, was, v);
            }
            return;
        }
        const StoryField& f = table_[field_[c]];
        if (f.cls == kFieldAdd) {
            int32_t n = Signed(c, v) + (Signed(c, held) - Signed(c, was));
            n = n < f.low ? f.low : n > f.high ? f.high : n;
            Write(c, f.size < 4 ? (uint32_t)n & ((1u << (8 * f.size)) - 1u) : (uint32_t)n);
        } else if (f.cls == kFieldAddFloat) {
            Write(c, StoryBits(StoryFloat(v) + (StoryFloat(held) - StoryFloat(was))));
        } else if (f.cls == kFieldBits) {
            const uint32_t own = held ^ was;
            Write(c, (v & ~own) | (held & own));
        }  // (a plain value: the game's own newer one stays, and goes out with the next look)
    }
    void TellFull(int c) {
        StoryMsg m = {};
        m.kind = kStFull;
        m.a = (uint16_t)c;
        m.b = shadow_[c];
        tell_(ctx_, m);
    }

    const StoryField* table_ = nullptr;
    int fields_ = 0, cells_ = 0;
    uint8_t* base_ = nullptr;
    bool server_ = false, ready_ = false, mirror_ = false, asked_ = false, wantsFull_ = false;
    TellFn tell_ = nullptr;
    WroteFn wrote_ = nullptr;
    void* ctx_ = nullptr;
    uint16_t field_[kMaxCells], index_[kMaxCells], pending_[kMaxCells];
    uint32_t shadow_[kMaxCells];
    uint32_t fullSum_ = 0, wrong_ = 0, healed_ = 0;
};

}  // namespace net
}  // namespace ufx
