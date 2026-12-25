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
    kStFullEnd = 4,   // the whole state has been told (what was not named is zero); b = its sum
    kStAudit = 5,     // b = the sum of the server's state here in the order
    kStAskFull = 6,   // a caller's sums do not agree
    kStFullBegin = 8, // the whole state follows
    kStFirstOther = 16,  // everything above is for the layer above (events, enemies, the start)
};

enum StoryClass : uint8_t {
    kFieldSet = 0,
    kFieldBits = 1,      // `low` = which bits are the story's, 0 = all of them
    kFieldAdd = 2,
    kFieldAddFloat = 3,
    kFieldFloat = 4,     // the newer value holds, a float between the bounds
    kFieldBytes = 5,     // the newer value holds, every byte of it at most `high` (hours and minutes)
};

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
    static constexpr int kMaxCells = 8192, kMaxFields = 64;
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
        if (fields > kMaxFields) return false;
        for (int f = 0; f < fields; ++f) {
            shift_[f] = 0;
            if (cells_ + table[f].count > kMaxCells) return false;
            for (int i = 0; i < table[f].count; ++i) {
                field_[cells_] = (uint16_t)f;
                index_[cells_++] = (uint16_t)i;
            }
        }
        for (int c = 0; c < cells_; ++c) {
            pending_[c] = 0;
            ownBits_[c] = 0;
            shadow_[c] = picture_[c] = Read(c);
            stage_[c] = 0;
        }
        staging_ = false;
        asked_ = false;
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
    // The field that starts at `offset` in the table is kept `by` bytes further on for now (the game swaps a list for another one).
    void Shift(uint32_t offset, int32_t by) {
        for (int f = 0; f < fields_ && f < kMaxFields; ++f)
            if (table_[f].offset == offset) shift_[f] = by;
    }
    const StoryField& FieldOf(int cell) const { return table_[field_[cell]]; }
    int IndexOf(int cell) const { return index_[cell]; }

    // Three pictures of a cell: what the game holds, what it is known to hold (picture_), and what the story says (shadow_).
    // Outside a mirror the last two are one.
    //
    // What this game changed since the last time goes out.
    int Look() {
        if (!ready_) return 0;
        int told = 0;
        for (int c = 0; c < cells_; ++c) {
            const uint32_t now = Read(c), was = picture_[c];
            if (now == was) continue;
            StoryMsg m = {};
            m.a = (uint16_t)c;
            const uint8_t cls = table_[field_[c]].cls;
            uint32_t story = now;
            if (cls == kFieldAdd) {
                const int32_t d = Signed(c, now) - Signed(c, was);
                m.kind = kStAdd;
                m.b = (uint32_t)d;
                story = Plus(c, shadow_[c], m.b);
            } else if (cls == kFieldAddFloat) {
                m.kind = kStAdd;
                const float d = StoryFloat(now) - StoryFloat(was);
                if (!(d > -1.0e9f && d < 1.0e9f)) continue;  // not a number: kept out of the story
                m.b = StoryBits(d);
                story = Plus(c, shadow_[c], m.b);
            } else if (cls == kFieldBits) {
                m.kind = kStSet;
                m.b = now ^ was;
                m.c = now & m.b;
                story = (shadow_[c] & ~m.b) | m.c;
            } else {
                m.kind = kStSet;
                m.b = now;
                if (!ValueOk(c, now)) { picture_[c] = now; continue; }  // nobody would take it
            }
            picture_[c] = now;
            shadow_[c] = story;
            if (!server_ && pending_[c] < 0xFFFF) ++pending_[c];
            if (!server_ && cls == kFieldBits) ownBits_[c] |= m.b;
            tell_(ctx_, m);
            ++told;
        }
        return told;
    }

    // ---- a mirror's run: the game keeps the picture the story had when the event began, and what others say of it waits in the
    // copy. What the mirror's script writes is known (Swallow, after each of its commands) and told to nobody; what the player
    // does himself meanwhile goes out as ever.
    void MirrorBegins() {
        if (mirror_) return;
        Look();
        mirror_ = true;
    }
    void Swallow() {
        if (!mirror_) return;
        for (int c = 0; c < cells_; ++c) picture_[c] = Read(c);
    }
    // The story's own state takes the place of the picture. `quiet`: what is not told yet is the mirror's too.
    void MirrorEnds(bool quiet = false) {
        if (!mirror_) return;
        if (quiet) Swallow(); else Look();
        mirror_ = false;
        for (int c = 0; c < cells_; ++c) {
            const uint32_t held = Read(c);
            picture_[c] = shadow_[c];
            if (held == shadow_[c]) continue;
            Write(c, shadow_[c]);
            if (wrote_) wrote_(ctx_, c, held, shadow_[c]);
        }
    }
    // The story's state goes into another copy of the game's state object (the game was started anew under it).
    void MoveTo(uint8_t* base) {
        base_ = base;
        mirror_ = false;
        for (int c = 0; c < cells_; ++c) {
            Write(c, shadow_[c]);
            picture_[c] = shadow_[c];
        }
    }
    bool Mirror() const { return mirror_; }

    // A record about the state. `mine` (a caller): it was this game's own, come back from the server. False: not one of these.
    // On the server the caller of this function passes the record on to everybody when `*pass` says so.
    bool Take(const StoryMsg& m, bool mine, bool* pass) {
        *pass = false;
        if ((m.kind < kStSet || m.kind > kStAskFull) && m.kind != kStFullBegin) return false;
        if (m.kind == kStSet || m.kind == kStAdd) {
            const int c = m.a;
            if (c >= cells_) { ++wrong_; return true; }
            const uint8_t cls = table_[field_[c]].cls;
            if ((m.kind == kStAdd) != (cls == kFieldAdd || cls == kFieldAddFloat)) { ++wrong_; return true; }
            if (staging_) Stage(c, m);
            if (mine) {
                if (pending_[c]) --pending_[c];
                if (!pending_[c]) ownBits_[c] = 0;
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
        if (m.kind == kStFullBegin && !server_) {
            for (int c = 0; c < cells_; ++c) stage_[c] = 0;
            staging_ = true;
            return true;
        }
        if (m.kind == kStFull && !server_) {
            const int c = m.a;
            if (c >= cells_ || !ValueOk(c, m.b)) { ++wrong_; return true; }
            if (staging_) { stage_[c] = m.b; return true; }
            pending_[c] = 0;
            ownBits_[c] = 0;
            Put(c, m.b);
            return true;
        }
        if (m.kind == kStFullEnd && !server_) {
            if (!staging_) return true;
            staging_ = false;
            for (int c = 0; c < cells_; ++c) {
                pending_[c] = 0;
                ownBits_[c] = 0;
                Put(c, stage_[c]);
            }
            ready_ = true;
            asked_ = false;
            return true;
        }
        if (m.kind == kStAudit && !server_) {
            if (!ready_ || asked_ || mirror_) return true;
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
        StoryMsg b = {};
        b.kind = kStFullBegin;
        to(ctx, b);
        for (int c = 0; c < cells_; ++c) {
            if (!shadow_[c]) continue;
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
            shadow_[c] = picture_[c] = Read(c);
            pending_[c] = 0;
        }
    }

private:
    uint8_t* At(int c) const {
        const StoryField& f = table_[field_[c]];
        return base_ + f.offset + shift_[field_[c]] + (uint32_t)index_[c] * (f.stride ? f.stride : f.size);
    }
    uint32_t Read(int c) const {
        const volatile uint8_t* p = At(c);
        uint32_t v = 0;
        const int size = table_[field_[c]].size;
        for (int i = 0; i < size; ++i) v |= (uint32_t)p[i] << (8 * i);
        return v & Mask(c);
    }
    uint32_t Mask(int c) const {
        const StoryField& f = table_[field_[c]];
        return f.cls == kFieldBits && f.low ? (uint32_t)f.low : 0xFFFFFFFFu;
    }
    void Write(int c, uint32_t v) {
        volatile uint8_t* p = At(c);
        if (const uint32_t others = ~Mask(c)) {  // the bits beside the story's stay as they are
            uint32_t held = 0;
            for (int i = 0; i < table_[field_[c]].size; ++i) held |= (uint32_t)p[i] << (8 * i);
            v = (v & ~others) | (held & others);
        }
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
        if (f.cls == kFieldBits) return !(v & ~Mask(c));
        if (f.cls == kFieldBytes) {
            for (int i = 0; i < 4; ++i)
                if (((v >> (8 * i)) & 0xFFu) > (uint32_t)f.high) return false;
            return true;
        }
        if (f.cls == kFieldAddFloat || f.cls == kFieldFloat) {
            const float x = StoryFloat(v);
            return x >= (float)f.low && x <= (float)f.high;
        }
        const int32_t s = Signed(c, v);
        return s >= f.low && s <= f.high;
    }
    bool Allowed(int c, const StoryMsg& m) const {
        const uint8_t cls = table_[field_[c]].cls;
        if (cls == kFieldSet || cls == kFieldFloat || cls == kFieldBytes) return ValueOk(c, m.b);
        if (cls == kFieldBits && (m.b & ~Mask(c))) return false;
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
            const uint32_t s = Plus(c, shadow_[c], m.b);
            Put(c, s);
            return;
        }
        // This game's own word that is on its way to the server comes after this one: of a value, or of those bits.
        if (f.cls == kFieldBits) {
            const uint32_t bits = m.b & ~(pending_[c] ? ownBits_[c] : 0u);
            Put(c, (shadow_[c] & ~bits) | (m.c & bits));
        } else if (!pending_[c]) {
            Put(c, m.b);
        }
    }
    void Stage(int c, const StoryMsg& m) {
        if (!Allowed(c, m)) return;
        const uint8_t cls = table_[field_[c]].cls;
        stage_[c] = m.kind == kStAdd ? Plus(c, stage_[c], m.b) : cls == kFieldBits ? (stage_[c] & ~m.b) | (m.c & m.b) : m.b;
    }
    uint32_t Plus(int c, uint32_t to, uint32_t what) const {
        const StoryField& f = table_[field_[c]];
        if (f.cls == kFieldAddFloat) {
            float v = StoryFloat(to) + StoryFloat(what);
            v = v < (float)f.low ? (float)f.low : v > (float)f.high ? (float)f.high : v;
            return StoryBits(v);
        }
        int32_t v = Signed(c, to) + (int32_t)what;
        v = v < f.low ? f.low : v > f.high ? f.high : v;
        return f.size < 4 ? (uint32_t)v & ((1u << (8 * f.size)) - 1u) : (uint32_t)v;
    }
    // `v` is the story's value of the cell now. What the game holds beyond its picture (a change of its own not told yet) stays
    // on top; during a mirror only the copy changes.
    void Put(int c, uint32_t v) {
        shadow_[c] = v;
        if (mirror_) return;
        const uint32_t was = picture_[c], held = Read(c);
        picture_[c] = v;
        if (held == was) {
            if (v != was) {
                Write(c, v);
                if (wrote_) wrote_(ctx_, c, was, v);
            }
            return;
        }
        const StoryField& f = table_[field_[c]];
        if (f.cls == kFieldAdd) {
            Write(c, Plus(c, v, (uint32_t)(Signed(c, held) - Signed(c, was))));
        } else if (f.cls == kFieldAddFloat) {
            Write(c, Plus(c, v, StoryBits(StoryFloat(held) - StoryFloat(was))));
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
    bool server_ = false, ready_ = false, mirror_ = false, asked_ = false, wantsFull_ = false, staging_ = false;
    TellFn tell_ = nullptr;
    WroteFn wrote_ = nullptr;
    void* ctx_ = nullptr;
    int32_t shift_[kMaxFields];
    uint16_t field_[kMaxCells], index_[kMaxCells], pending_[kMaxCells];
    uint32_t shadow_[kMaxCells], picture_[kMaxCells], ownBits_[kMaxCells], stage_[kMaxCells];
    uint32_t fullSum_ = 0, wrong_ = 0, healed_ = 0;
};

// ---- Lists of keys ----------------------------------------------------------------------------------------------------------------
// What was taken from a place, which doors stand open, which events have been: tables of the game whose places are handed out in the
// order each game meets the things, so a place's number means nothing to another game. An entry is a key of four bytes, with four
// bytes of state behind it in some of the tables. Entries are added and their state changes; that one goes is each game's own
// business (the game clears what belongs to a place when York leaves it) and is not told.

struct StoryList {
    uint32_t offset;
    uint16_t count;
    uint8_t size;       // 4 = a key only, 8 = a key and four bytes of state, 2 = a key of two bytes
    uint8_t freeAt;     // where in the key the sign of a free place is: 2 = the upper half is FFFFh, 0 = the whole key is `freeKey`
    uint32_t freeKey;
};

enum : uint8_t { kStKey = 7 };  // a = list | flags, b = the key, c = its state

class StoryLists {
public:
    static constexpr int kMaxLists = 12, kMaxEntries = 2560;
    typedef void (*TellFn)(void* ctx, const StoryMsg& m);
    typedef void (*AddedFn)(void* ctx, int list, uint32_t key, uint32_t state);

    bool Bind(const StoryList* table, int lists, uint8_t* base, TellFn tell, AddedFn added, void* ctx) {
        table_ = table;
        lists_ = 0;
        base_ = base;
        tell_ = tell;
        added_ = added;
        ctx_ = ctx;
        refused_ = 0;
        if (lists > kMaxLists) return false;
        int at = 0;
        for (int l = 0; l < lists; ++l) {
            first_[l] = (uint16_t)at;
            at += table[l].count;
        }
        if (at > kMaxEntries) return false;
        lists_ = lists;
        Adopt();
        return true;
    }
    void Adopt() {
        for (bool& o : ours_) o = false;
        retelling_ = false;
        for (int l = 0; l < lists_; ++l)
            for (int i = 0; i < table_[l].count; ++i) Read(l, i, &key_[first_[l] + i], &state_[first_[l] + i]);
    }
    // The known entries go into another copy of the game's state object.
    void MoveTo(uint8_t* base) {
        base_ = base;
        for (int l = 0; l < lists_; ++l)
            for (int i = 0; i < table_[l].count; ++i) Write(l, i, key_[first_[l] + i], state_[first_[l] + i]);
    }
    // What is new here goes out. `quiet`: a mirror ran, or the place has just been loaded: it is taken as known.
    int Look(bool quiet = false) {
        int told = 0;
        for (int l = 0; l < lists_; ++l)
            for (int i = 0; i < table_[l].count; ++i) {
                uint32_t k, v;
                Read(l, i, &k, &v);
                const int at = first_[l] + i;
                if (k == key_[at] && v == state_[at]) continue;
                const bool moved = k != key_[at] && Known(l, k, v);
                key_[at] = k;
                state_[at] = v;
                ours_[at] = false;
                if (moved) ours_[at] = true;  // (whose it was is not looked up: it stays)
                if (quiet || moved || Free(l, k)) continue;
                ours_[at] = true;
                Tell(l, k, v, tell_, ctx_);
                ++told;
            }
        return told;
    }
    void TellAll(TellFn to, void* ctx) {
        Look();
        for (int l = 0; l < lists_; ++l)
            for (int i = 0; i < table_[l].count; ++i)
                if (!Free(l, key_[first_[l] + i])) Tell(l, key_[first_[l] + i], state_[first_[l] + i], to, ctx);
    }
    // Another game's entry. True: it was one, and it is new here (the server passes it on).
    bool Take(const StoryMsg& m) {
        const int l = m.a;
        if (m.kind != kStKey || l >= lists_ || Free(l, m.b) || (table_[l].size == 2 && (m.b >> 16))) { ++refused_; return false; }
        Look();
        int room = -1;
        for (int i = 0; i < table_[l].count; ++i) {
            const int at = first_[l] + i;
            if (key_[at] == m.b) {
                named_[at] = true;
                if (state_[at] == m.c || table_[l].size != 8) return false;
                Write(l, i, m.b, m.c);
                if (added_) added_(ctx_, l, m.b, m.c);
                return true;
            }
            if (room < 0 && Free(l, key_[at])) room = i;
        }
        if (room < 0) { ++refused_; return false; }  // full: the game itself writes past the table here
        Write(l, room, m.b, m.c);
        named_[first_[l] + room] = true;
        ours_[first_[l] + room] = false;
        if (added_) added_(ctx_, l, m.b, m.c);
        return true;
    }
    // All of the lists are told again to a game that runs with them: nothing is emptied on the way. Between the two calls Take()
    // marks what the server names; at the end the rest goes, but for what this game itself has told over this link.
    void Retell() {
        Look();
        for (bool& n : named_) n = false;
        retelling_ = true;
    }
    int Retold() {
        if (!retelling_) return 0;
        Look();
        retelling_ = false;
        int gone = 0;
        for (int l = 0; l < lists_; ++l)
            for (int i = 0; i < table_[l].count; ++i) {
                const int at = first_[l] + i;
                if (Free(l, key_[at]) || named_[at] || ours_[at]) continue;
                Write(l, i, table_[l].freeAt == 2 ? 0xFFFFFFFFu : table_[l].freeKey, 0);
                ++gone;
            }
        return gone;
    }
    // The link broke: what was told over it may not have come.
    void Unsent() {
        for (bool& o : ours_) o = false;
    }
    // Every place of the tables is made free (a new telling of all of them follows).
    void Empty() {
        for (int l = 0; l < lists_; ++l)
            for (int i = 0; i < table_[l].count; ++i) {
                uint32_t k, v;
                Read(l, i, &k, &v);
                if (!Free(l, k)) Write(l, i, table_[l].freeAt == 2 ? 0xFFFFFFFFu : table_[l].freeKey, 0);
            }
    }
    uint32_t Refused() const { return refused_; }

private:
    uint8_t* At(int l, int i) const { return base_ + table_[l].offset + (uint32_t)i * table_[l].size; }
    static uint32_t Get(const volatile uint8_t* p, int size) {
        uint32_t v = 0;
        for (int i = 0; i < size; ++i) v |= (uint32_t)p[i] << (8 * i);
        return v;
    }
    void Read(int l, int i, uint32_t* k, uint32_t* v) const {
        const int size = table_[l].size;
        *k = Get(At(l, i), size == 2 ? 2 : 4);
        *v = size == 8 ? Get(At(l, i) + 4, 4) : 0;
    }
    void Write(int l, int i, uint32_t k, uint32_t v) {
        volatile uint8_t* p = At(l, i);
        const int size = table_[l].size;
        if (size == 8)
            for (int b = 0; b < 4; ++b) p[4 + b] = (uint8_t)(v >> (8 * b));
        for (int b = 0; b < (size == 2 ? 2 : 4); ++b) p[b] = (uint8_t)(k >> (8 * b));
        key_[first_[l] + i] = k;
        state_[first_[l] + i] = size == 8 ? v : 0;
    }
    bool Free(int l, uint32_t k) const { return table_[l].freeAt == 2 ? (k >> 16) >= 0x8000u : k == table_[l].freeKey; }
    bool Known(int l, uint32_t k, uint32_t v) const {
        for (int i = 0; i < table_[l].count; ++i)
            if (key_[first_[l] + i] == k && state_[first_[l] + i] == v) return true;
        return false;
    }
    void Tell(int l, uint32_t k, uint32_t v, TellFn to, void* ctx) {
        StoryMsg m = {};
        m.kind = kStKey;
        m.a = (uint16_t)l;
        m.b = k;
        m.c = v;
        to(ctx, m);
    }
    const StoryList* table_ = nullptr;
    int lists_ = 0;
    uint8_t* base_ = nullptr;
    TellFn tell_ = nullptr;
    AddedFn added_ = nullptr;
    void* ctx_ = nullptr;
    uint32_t refused_ = 0;
    uint16_t first_[kMaxLists];
    uint32_t key_[kMaxEntries], state_[kMaxEntries];
    bool ours_[kMaxEntries], named_[kMaxEntries];  // told by this game over this link; named since Retell()
    bool retelling_ = false;
};

// ---- The things of a place ----------------------------------------------------------------------------------------------------------
// Crates, cupboards, windows, wheels: the game keeps a record of 40 bytes for each (its place and number, flags, and what its kind
// needs: mostly where it stands and how it is turned) and reads it when the thing is made. The records are handed out in the order
// things are met, like the lists above. Merely asking for one makes an empty record: that is not told. A thing that is pushed
// writes its place at every update: it is told when it has come to rest.

enum : uint8_t { kStObject = 24 };  // a = part | parts << 8, b = the key, c, d = two words of it

inline bool StoryPlain(uint32_t w) { return (w & 0x7F800000u) != 0x7F800000u; }  // (as a float it is a number, not infinite)
// Whether two words of a record say something else. Most are floats: a hair's breadth is no news.
inline bool StoryWordNew(uint32_t a, uint32_t b) {
    if (a == b) return false;
    float x, y;
    __builtin_memcpy(&x, &a, 4);
    __builtin_memcpy(&y, &b, 4);
    const auto size = [](float v) { return v < 0 ? -v : v; };
    const auto usual = [&](uint32_t w, float v) { return w == 0 || w == 0x80000000u || (StoryPlain(w) && size(v) > 0.00001f && size(v) < 1000000.f); };
    if (!usual(a, x) || !usual(b, y)) return true;
    const float most = size(x) > size(y) ? size(x) : size(y);
    return size(x - y) > (most <= 7.f ? 0.1f : 5.f);
}

class StoryObjects {
public:
    static constexpr int kCount = 4608, kWords = 9, kParts = 5;
    static constexpr uint32_t kRestMs = 400, kOnTheWayMs = 250;
    static constexpr uint32_t kPlaced = 0x4000000;  // the record holds the thing's place and turn
    // A mark of the mod's own in the flags (the game never reads that bit): switched off, where the files say on. The game keeps that by
    // having an empty record at all, and an empty one is not told.
    static constexpr uint32_t kOffMark = 0x40000;
    typedef void (*TellFn)(void* ctx, const StoryMsg& m);
    // A thing this game is carrying to the place it was told: what its own code writes into the record meanwhile is nobody's doing.
    typedef bool (*HeldFn)(uint32_t key);
    void HeldBy(HeldFn held) { held_ = held; }

    void Bind(uint8_t* records, TellFn tell, void* ctx) {
        base_ = records;
        tell_ = tell;
        ctx_ = ctx;
        refused_ = 0;
        broke_ = moved_ = marked_ = changed_ = 0;
        for (Echo& e : echo_) e.on = false;
        for (Part& p : part_) p.next = 0;
        for (int i = 0; i < kCount; ++i) {
            saidAt_[i] = 0;
            going_[i] = false;
            Read(i, &seen_[i]);
            told_[i] = seen_[i];
            since_[i] = 0;
        }
    }
    void MoveTo(uint8_t* records) {
        base_ = records;
        for (int i = 0; i < kCount; ++i) {
            Write(i, told_[i]);
            seen_[i] = told_[i];
            since_[i] = 0;
        }
    }
    void Empty() {
        const Record none = Free();
        for (int i = 0; i < kCount; ++i) {
            Write(i, none);
            seen_[i] = told_[i] = none;
            since_[i] = 0;
        }
        for (Part& p : part_) p.next = 0;
    }
    // `quiet`: a mirrored scene runs, what it changes changes in every game.
    int Look(uint32_t now, bool quiet = false) {
        int told = 0;
        for (int i = 0; i < kCount; ++i) {
            Record r;
            Read(i, &r);
            const bool same = Same(r, seen_[i]);
            if (same && !since_[i]) continue;
            if (!same) {
                if (held_ && r.key == told_[i].key && !((r.w[0] ^ told_[i].w[0]) & ~kPlaced) && held_(r.key)) {
                    seen_[i] = r;  // (told_ stays what the other game said: that is where it goes)
                    since_[i] = 0;
                    continue;
                }
                if (Echoes(i, r)) {  // (its body here put it back where it was: not this player's doing)
                    seen_[i] = told_[i] = r;
                    since_[i] = 0;
                    continue;
                }
                if (r.key != told_[i].key) told_[i] = Blank(r.key);
                seen_[i] = r;
                since_[i] = (now ? now : 1u);
            }
            if (quiet || IsFree(r.key)) {
                told_[i] = r;
                since_[i] = 0;
                continue;
            }
            const bool rests = r.w[0] != told_[i].w[0] || now - since_[i] >= kRestMs;  // (the flags go out at once)
            // On its way: four times a second, so that the others see it go. Where it comes to rest is then told to the hair.
            if (!rests && (!(r.w[0] & kPlaced) || (saidAt_[i] && now - saidAt_[i] < kOnTheWayMs))) continue;
            if (rests) since_[i] = r.w[0] == told_[i].w[0] ? 0 : since_[i];
            const bool exact = rests && going_[i];
            if (rests) going_[i] = false;
            if (!News(r, told_[i]) && !(exact && !Same(r, told_[i]))) continue;
            if (!rests) going_[i] = true;
            saidAt_[i] = (now ? now : 1u);
            told_[i] = r;
            Tell(r, tell_, ctx_);
            ++told;
        }
        return told;
    }
    // Every record that says something, those of `place` (its first two bytes) first, in at most `room` messages. How many were left out.
    int TellAll(uint32_t now, uint16_t place, int room, TellFn to, void* ctx) {
        Look(now);
        int left = 0;
        for (int pass = 0; pass < 2; ++pass)
            for (int i = 0; i < kCount; ++i) {
                const Record& r = seen_[i];
                if (IsFree(r.key) || ((uint16_t)r.key == place) != (pass == 0) || !News(r, Blank(r.key))) continue;
                if (room < Parts(r)) { ++left; continue; }
                room -= Parts(r);
                Tell(r, to, ctx);
            }
        return left;
    }
    // A part of another game's record. True: it is in order (the server passes it on); the record is written with its last part.
    bool Take(const StoryMsg& m) {
        const int at = m.a & 0xFF, all = m.a >> 8;
        if (m.kind != kStObject || m.who >= 4 || all < 1 || all > kParts || at >= all || IsFree(m.b) || (m.b & 0xFF) >= 0x60 || (m.b >> 8 & 0xFF) >= 8 ||
            (at > 0 && !StoryPlain(m.c)) || !StoryPlain(m.d)) {
            ++refused_;
            return false;
        }
        Part& p = part_[m.who];
        if (at == 0) {
            p.r = Blank(m.b);
            p.all = (uint8_t)all;
        } else if (at != p.next || all != p.all || m.b != p.r.key) {
            p.next = 0;
            ++refused_;
            return false;
        }
        p.r.w[at * 2] = m.c;
        if (at * 2 + 1 < kWords) p.r.w[at * 2 + 1] = m.d;
        p.next = (uint8_t)(at + 1);
        if (p.next < all) return true;
        p.next = 0;
        int room = -1, found = -1;
        for (int i = 0; i < kCount && found < 0; ++i) {
            Record r;
            Read(i, &r);
            if (r.key == m.b) found = i;
            else if (room < 0 && IsFree(r.key)) room = i;
        }
        if (found < 0) found = room;
        if (found < 0) { ++refused_; return true; }
        Record was;
        Read(found, &was);
        if (was.key != p.r.key) was = Blank(p.r.key);
        broke_ = (p.r.w[0] & kBroken) && !(was.w[0] & kBroken) ? p.r.key : 0;
        moved_ = (p.r.w[0] & kPlaced) && Elsewhere(p.r, was) ? p.r.key : 0;  // (to the hair: the last word is the exact place)
        marked_ = was.w[0] ^ p.r.w[0];
        changed_ = News(p.r, was) ? p.r.key : 0;
        if ((was.w[0] & kPlaced) && moved_ && News(p.r, was)) {
            Echo& e = echo_[echoAt_++ % kEchoes];
            e.on = true;
            e.at = found;
            e.was = was;
        }
        going_[found] = false;
        Write(found, p.r);
        seen_[found] = told_[found] = p.r;
        since_[found] = 0;
        return true;
    }
    // The thing the last Take() broke here (area | variant << 8 | number << 16), 0 = none; said once.
    uint32_t Broke() {
        const uint32_t key = broke_;
        broke_ = 0;
        return key;
    }
    // The thing the last Take() gave another place, 0 = none; said once.
    uint32_t Moved() {
        const uint32_t key = moved_;
        moved_ = 0;
        return key;
    }
    // Which flags of its record the last Take() changed; said once.
    uint32_t Marked() {
        const uint32_t bits = marked_;
        marked_ = 0;
        return bits;
    }
    // The thing whose record the last Take() changed in any way, 0 = none; said once.
    uint32_t Told() {
        const uint32_t key = changed_;
        changed_ = 0;
        return key;
    }
    uint32_t Refused() const { return refused_; }
    // This player has moved the thing while it was on its way to a told place: where it is now counts, and is told once it rests.
    void LetGo(uint32_t key, uint32_t now) {
        for (int i = 0; i < kCount; ++i) {
            if (told_[i].key != key || IsFree(key)) continue;
            Record r;
            Read(i, &r);
            if (r.key != key || Same(r, told_[i])) return;
            seen_[i] = r;
            since_[i] = (now ? now : 1u);
            return;
        }
    }
    // What was told last of a thing (its nine words), whatever this game's own copy of it has written since. `back`: into the record too.
    bool Said(uint32_t key, uint32_t w[kWords], bool back) {
        for (int i = 0; i < kCount; ++i) {
            if (told_[i].key != key || IsFree(key)) continue;
            Record r;
            Read(i, &r);
            if (r.key != key) return false;
            for (int k = 0; k < kWords; ++k) w[k] = told_[i].w[k];
            if (back) {
                Write(i, told_[i]);
                seen_[i] = told_[i];
                since_[i] = 0;
            }
            return true;
        }
        return false;
    }

private:
    HeldFn held_ = nullptr;
    static constexpr uint32_t kBroken = 2;
    static constexpr int kEchoes = 32;
    uint32_t broke_ = 0, moved_ = 0, marked_ = 0, changed_ = 0;
    struct Record { uint32_t key, w[kWords]; };
    // A thing with a body writes where it stands at every update. Told a new place it would answer with its old one, and two games
    // would go on telling each other for ever.
    struct Echo { bool on; int at; Record was; };
    bool Echoes(int i, const Record& r) {
        for (Echo& e : echo_)
            if (e.on && e.at == i && e.was.key == r.key) {
                const bool back = r.w[0] == seen_[i].w[0] && Near(r, e.was);
                e.on = false;
                if (back) return true;
            }
        return false;
    }
    static bool Near(const Record& a, const Record& b) {
        for (int k = 1; k < kWords; ++k) if (StoryWordNew(a.w[k], b.w[k])) return false;
        return true;
    }
    struct Part { Record r; uint8_t next, all; };
    static bool IsFree(uint32_t key) { return (key >> 16) >= 0x8000u; }
    static Record Blank(uint32_t key) { Record r = Record(); r.key = key; return r; }
    static Record Free() { return Blank(0xFFFFFFFFu); }
    static bool Same(const Record& a, const Record& b) {
        if (a.key != b.key) return false;
        for (int k = 0; k < kWords; ++k) if (a.w[k] != b.w[k]) return false;
        return true;
    }
    static bool Elsewhere(const Record& a, const Record& b) {
        if ((a.w[0] ^ b.w[0]) & kPlaced) return true;
        for (int k = 1; k < kWords; ++k) if (a.w[k] != b.w[k]) return true;
        return false;
    }
    static bool News(const Record& a, const Record& b) {
        if (a.w[0] != b.w[0]) return true;
        for (int k = 1; k < kWords; ++k) if (StoryWordNew(a.w[k], b.w[k])) return true;
        return false;
    }
    static int Parts(const Record& r) {
        int n = kWords;
        while (n > 1 && !r.w[n - 1]) --n;
        return (n + 1) / 2;
    }
    static void Tell(const Record& r, TellFn to, void* ctx) {
        for (int k = 1; k < kWords; ++k) if (!StoryPlain(r.w[k])) return;  // (not a number: a thing on its way out of the world)
        const int all = Parts(r);
        for (int k = 0; k < all; ++k) {
            StoryMsg m = {};
            m.kind = kStObject;
            m.a = (uint16_t)(k | all << 8);
            m.b = r.key;
            m.c = r.w[k * 2];
            m.d = k * 2 + 1 < kWords ? r.w[k * 2 + 1] : 0;
            to(ctx, m);
        }
    }
    void Read(int i, Record* r) const { __builtin_memcpy(r, base_ + i * 40, 40); }
    void Write(int i, const Record& r) { __builtin_memcpy(base_ + i * 40, &r, 40); }
    uint8_t* base_ = nullptr;
    TellFn tell_ = nullptr;
    void* ctx_ = nullptr;
    uint32_t refused_ = 0;
    Part part_[4];
    Record seen_[kCount], told_[kCount];
    uint32_t since_[kCount], saidAt_[kCount];
    bool going_[kCount];  // it was told on its way
    Echo echo_[kEchoes];
    uint32_t echoAt_ = 0;
};
static_assert(sizeof(uint32_t) * (1 + StoryObjects::kWords) == 40, "the game's record of a thing");

// ---- Who said the last word -------------------------------------------------------------------------------------------------------
// Two players change one thing within the time a message needs: each game would end with the other's value, for good. Everything goes
// by way of the server, so its order decides: when it passes on a word about a thing somebody else spoke of a moment ago, it passes
// it back to the speaker as well, and the last word is the same everywhere.
class StoryLastWord {
public:
    static constexpr uint32_t kMs = 1500;
    void Clear() { for (Word& w : word_) w.on = false; }
    // True: somebody else spoke of it a moment ago.
    bool Spoke(uint32_t key, int who, uint32_t now) {
        Word* to = &word_[0];
        for (Word& w : word_) {
            if (w.on && now - w.at > kMs) w.on = false;
            if (w.on && w.key == key) {
                const bool clash = w.who != who || w.clash;  // (once two speak of it, both hear all of it until it is quiet)
                w.clash = clash;
                w.who = who;
                w.at = now;
                return clash;
            }
            if (to->on && (!w.on || now - w.at > now - to->at)) to = &w;
        }
        *to = {true, false, who, key, now};
        return false;
    }

private:
    struct Word { bool on, clash; int who; uint32_t key, at; } word_[64] = {};
};

// ---- What lies about ----------------------------------------------------------------------------------------------------------------
// What falls out of a broken thing or an enemy lies in a table of the game's own: 128 places of 16 bytes, where and which item, -1 =
// free. It has no number, so it is known by what it is and where it fell. New here: told, and the others lay the same one there. Gone
// here with York beside it: he has it, and theirs goes.
struct StoryDrop {
    int item;
    bool gone;
    uint8_t area, variant;
    uint16_t run;  // twelve bits of it
    float at[3];
};
inline bool StoryDropItem(int item) { return item > 0 && item < 0x307 && item != 0x1E4; }  // (what 457E70 makes; that one is a car)
inline bool PackDrop(const StoryDrop& d, uint8_t kind, StoryMsg* m) {
    if (!StoryDropItem(d.item) || !(d.at[0] > -65000.f && d.at[0] < 65000.f) || !(d.at[1] > -8000.f && d.at[1] < 8000.f) || !(d.at[2] > -65000.f && d.at[2] < 65000.f)) return false;
    const auto whole = [](float v) { return (uint32_t)(int32_t)(v + (v < 0 ? -0.5f : 0.5f)); };
    *m = StoryMsg();
    m->kind = kind;
    m->a = (uint16_t)(d.item | (d.gone ? 0x400 : 0));
    m->b = d.area | (uint32_t)d.variant << 8 | whole(d.at[1] * 4.f) << 16;
    m->c = whole(d.at[0] * 8.f) << 12 | (d.run & 0xFFFu);
    m->d = whole(d.at[2] * 8.f) << 12;
    return true;
}
inline bool UnpackDrop(const StoryMsg& m, StoryDrop* d) {
    d->item = m.a & 0x3FF;
    d->gone = (m.a & 0x400) != 0;
    d->area = (uint8_t)m.b;
    d->variant = (uint8_t)(m.b >> 8);
    d->run = (uint16_t)(m.c & 0xFFF);
    d->at[0] = (float)((int32_t)m.c >> 12) / 8.f;
    d->at[1] = (float)((int32_t)m.b >> 16) / 4.f;
    d->at[2] = (float)((int32_t)m.d >> 12) / 8.f;
    return StoryDropItem(d->item) && !(m.a & 0xF800) && !(m.d & 0xFFF);
}
class StoryDrops {
public:
    static constexpr int kMost = 128;
    static constexpr uint32_t kSureMs = 300;  // (a place that is left takes its things along; York is gone from it by then)
    struct Lies { float at[3]; int32_t item; };
    typedef void (*TellFn)(void* ctx, int item, bool gone, const float* at);
    void Begin(const Lies* table) {  // the place is new here: what lies in it is taken as known
        for (int i = 0; i < kMost; ++i) known_[i] = table[i], hushed_[i] = false;
        for (Went& w : went_) w.on = false;
        for (Went& w : dead_) w.on = false;
    }
    void Look(const Lies* table, const float* york, uint32_t now, TellFn tell, void* ctx) {
        for (Went& w : went_)
            if (w.on && now - w.at >= kSureMs) {
                w.on = false;
                tell(ctx, w.what.item, true, w.what.at);
            }
        for (int i = 0; i < kMost; ++i) {
            const Lies& t = table[i];
            Lies& k = known_[i];
            if (t.item == k.item && (t.item < 0 || (t.at[0] == k.at[0] && t.at[1] == k.at[1] && t.at[2] == k.at[2]))) continue;
            if (k.item >= 0 && !hushed_[i]) {
                const float x = york[0] - k.at[0], y = york[1] - k.at[1], z = york[2] - k.at[2];
                if (x * x + y * y + z * z < 60.f * 60.f) Put(went_, k, now), Put(dead_, k, now);
            }
            k = t;
            hushed_[i] = false;
            if (t.item >= 0) tell(ctx, t.item, false, t.at);
        }
    }
    void TellAll(TellFn tell, void* ctx) const {
        for (int i = 0; i < kMost; ++i) if (known_[i].item >= 0 && !hushed_[i]) tell(ctx, known_[i].item, false, known_[i].at);
    }
    // The place in the table of what another game speaks of, -1 = it does not lie here.
    int Find(int item, const float* at) const {
        for (int i = 0; i < kMost; ++i) if (known_[i].item == item && !hushed_[i] && Near(known_[i].at, at)) return i;
        return -1;
    }
    // Whether what another game tells of is to be laid down here.
    bool Wanted(int item, const float* at, uint32_t now) const {
        int lie = 0;
        for (const Lies& k : known_) lie += k.item >= 0;
        if (lie >= kMost - 16 || Find(item, at) >= 0) return false;  // (room is left for what falls here)
        for (const Went& w : dead_) if (w.on && now - w.at < 3000 && w.what.item == item && Near(w.what.at, at)) return false;  // (the word crossed his)
        return true;
    }
    void Laid(const Lies* table) {  // told by another: not told back
        for (int i = 0; i < kMost; ++i)
            if (table[i].item >= 0 && known_[i].item < 0) known_[i] = table[i], hushed_[i] = false;
    }
    void Taken(int place, uint32_t now) {
        if (place < 0 || place >= kMost) return;
        Put(dead_, known_[place], now);
        hushed_[place] = true;
    }

private:
    struct Went { bool on; uint32_t at; Lies what; };
    static bool Near(const float* a, const float* b) {
        const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
        return x * x + z * z < 4.f && y > -8.f && y < 8.f;
    }
    template <int N> static void Put(Went (&list)[N], const Lies& what, uint32_t now) {
        Went* to = &list[0];
        for (Went& w : list) if (to->on && (!w.on || now - w.at > now - to->at)) to = &w;
        *to = {true, now, what};
    }
    Lies known_[kMost];
    bool hushed_[kMost];
    Went went_[16], dead_[16];
};
static_assert(sizeof(StoryDrops::Lies) == 16, "the game's record of a thing that lies about");

}  // namespace net
}  // namespace ufx
