// The events of the co-op story: who leads a script, who shows it as well, and what of it the leader decides for all. No Windows
// and no game in here, so that the build host can try it; modules/net_story.cpp gives it the game.
//
// Whoever's game starts an event leads it and says so (which script, which event, where, with whom). The other games start the same
// event of their own copy of the game a moment later: a mirror. What the leader's player or his game's dice decide while it runs
// (an answer, a button in time, a random number) comes as a value with the mark of the command it belongs to, and the mirror's
// command takes it instead of deciding itself. When the leader's run is over he says that too; the shared state is taken from the
// story once both runs are over (StoryState::MirrorEnds).
//
// The same event started in two games at once: the lower number leads it, which is the server when it is one of the two. Nothing
// here waits for ever: a leader who left, a run that hangs and an event that cannot be started are let go.
#pragma once
#include <stdint.h>
#include "netstory.h"

namespace ufx {
namespace net {

enum PlayKind : uint8_t {
    kStEvent = 16,     // a = serial, b = script | event << 16, c = the start's own number, d = its flags
    kStEventMore = 17, // a = serial, b = actor | class << 16, c = area | variant << 16, d = sub-place | talk line << 16
    kStEventTalk = 18, // a = serial, b c d = six of the talk's numbers (two in each)
    kStEventAt = 19,   // a = serial, b c d = where the leader stands (floats); the last of the four: the event is told
    kStEventEnd = 20,  // a = serial
    kStEventValue = 21,// a = serial, b = the command's mark, c = the script's result, d = the buttons | condition << 31
    kStEventSkip = 22, // a = serial, b = the part of it that the leader skipped (see Run::part)
    kStEventHere = 23, // a = serial, b = its leader, c = 0 on the way to it, 1 = it runs here now (or will not run here at all)
};
enum PlayClass : uint8_t {
    kPlayScene = 1,    // takes the players' control away (event mode), or shows a scene or a film
    kPlayStory = 2,    // changes the place, the chapter, or shows a film: nobody misses it, wherever he is
    kPlayTalk = 4,     // began as a talk with somebody
};

struct PlayEvent {
    uint8_t who;
    uint8_t cls;
    uint16_t serial;
    uint16_t dsb, ev, actor, line;
    uint32_t a, flags;
    uint32_t zone[3];
    uint16_t talk[6];
    float pos[3];
};

struct PlayValue { uint32_t mark, result, buttons; bool condition; };

class StoryPlay {
public:
    static constexpr int kRuns = 12, kValues = 96;
    static constexpr uint32_t kGatherMs = 2500, kComeMs = 25000;  // how long a leader waits at the beginning for the others
    static constexpr uint32_t kAgainMs = 4000, kStartMs = 45000, kLongMs = 60000, kTailMs = 30000;
    static constexpr uint32_t kCopyMs = 1000, kPartsMost = 1000;
    struct Game {
        void* ctx;
        void (*tell)(void* ctx, const StoryMsg& m);
        int (*wish)(void* ctx, const PlayEvent& e);   // 1 = show it here too, 0 = only the state is taken
        int (*ready)(void* ctx, const PlayEvent& e);  // 1 = it can start now, 0 = not yet, -1 = it cannot
        int (*start)(void* ctx, const PlayEvent& e);  // the run's number in this game, -1 = refused now
        bool (*alive)(void* ctx, int id);
        void (*skip)(void* ctx, int id);
        void (*mirror)(void* ctx, bool on);           // the first mirror begins, the last one is over
    };
    enum Phase : uint8_t { kFree = 0, kOwn, kQueued, kRunning, kGone };
    struct Run {
        PlayEvent e;
        Phase phase;
        bool ended;      // the leader's run is over
        bool shown;      // it ran on this screen
        bool held;       // the shared state waits for this run
        int part;        // the parts of the event done here: a skip goes to the end of one, and the next may be skipped again or not
        int skipTo;      // the leader has skipped the parts below this one
        int aloneTo;     // this player passed over the parts below this one by himself: the leader was asked and did not answer
        bool gathered;
        uint8_t here, coming;  // (a leader's) the players whose games show it, and who are on their way
        int id;
        uint32_t since, endedAt;
        int count, known;  // known = how many of the values that come next are here already (the start was told again)
        PlayValue value[kValues];
        bool used[kValues];
        uint32_t ahead[4];  // (a mirror's) commands this player answered before the leader's word for them came
        int aheads;
    };

    void Bind(const Game& g, int me) {
        g_ = g;
        me_ = me;
        serial_ = 0;
        mirror_ = false;
        for (Run& r : run_) r.phase = kFree;
        for (Part& p : part_) p.parts = 0;
        for (Past& p : past_) p.at = 0;
    }
    void SetMe(int me) { me_ = me; }
    // Everything running is let go (the story begins anew).
    void Clear() {
        for (Run& r : run_) r.phase = kFree;
        for (Part& p : part_) p.parts = 0;
        Mirrored();
    }
    bool Mirroring() const { return mirror_; }
    bool Busy() const {
        for (const Run& r : run_)
            if (r.phase == kOwn || r.phase == kQueued || r.phase == kRunning) return true;
        return false;
    }
    bool ScenePending() const {
        for (const Run& r : run_)
            if ((r.phase == kQueued || r.phase == kRunning) && (r.e.cls & kPlayScene)) return true;
        return false;
    }

    // Another player's start of it has been told, or it runs here: there is nothing to decide about it.
    bool Knows(const PlayEvent& e) const {
        for (const Run& r : run_)
            if (r.phase != kFree && !r.ended && Same(r.e, e)) return true;
        return false;
    }
    // Wants() says no to `e` only because of another scene: it may be begun after that.
    bool PutsOff(const PlayEvent& e) const {
        for (const Run& r : run_)
            if (r.phase != kFree && Same(r.e, e)) return false;
        return ScenePending();
    }

    enum Say { kAllow, kDeny };
    // This game is about to start an event the others should see. kAllow: it goes on, and Started() is told the run's number.
    Say Wants(const PlayEvent& e, uint32_t now) {
        for (Run& r : run_)
            if ((r.phase == kRunning || (r.phase == kGone && !CanStillShow(r))) && Same(r.e, e)) return kDeny;  // it runs here already, as a mirror
        for (const Past& p : past_)
            if (p.at && p.dsb == e.dsb && p.ev == e.ev && now - p.at < kAgainMs) return kDeny;  // both came to the same place
        for (Run& r : run_)
            if ((r.phase == kQueued || CanStillShow(r)) && Same(r.e, e)) return kAllow;  // told by another already: this start becomes the mirror
        return ScenePending() ? kDeny : kAllow;
    }
    // The same event is begun once more while its first run here is still new. A zone of the forest does that: three starts in three
    // updates, and the script's own "once" ends the copies. The others are told of the first alone.
    bool Again(const PlayEvent& e, uint32_t now) const {
        for (const Run& r : run_)
            if (r.phase == kOwn && !r.ended && now - r.since < kCopyMs && Same(r.e, e)) return true;
        return false;
    }
    // The run of an event Wants() allowed: it is led from here, or it is the mirror that waited.
    void Started(PlayEvent e, int id, uint32_t now) {
        for (Run& r : run_)
            if ((r.phase == kQueued || CanStillShow(r)) && Same(r.e, e)) {
                r.phase = kRunning;
                r.id = id;
                r.since = now;
                r.shown = r.held = true;
                TellHere(r.e, 1);
                Mirrored();
                return;
            }
        Run* r = Room();
        if (!r) return;
        e.who = (uint8_t)me_;
        e.serial = ++serial_;
        Fresh(r, e, kOwn, now);
        r->id = id;
        TellStart(e, g_.tell, g_.ctx);
    }
    static void TellStart(const PlayEvent& e, void (*tell)(void*, const StoryMsg&), void* ctx) {
        StoryMsg m = {};
        m.who = e.who;
        m.a = e.serial;
        m.kind = kStEvent;
        m.b = e.dsb | (uint32_t)e.ev << 16;
        m.c = e.a;
        m.d = e.flags;
        tell(ctx, m);
        m.kind = kStEventMore;
        m.b = e.actor | (uint32_t)e.cls << 16;
        m.c = (e.zone[0] & 0xFFFFu) | e.zone[1] << 16;
        m.d = (e.zone[2] & 0xFFFFu) | (uint32_t)e.line << 16;
        tell(ctx, m);
        m.kind = kStEventTalk;
        m.b = e.talk[0] | (uint32_t)e.talk[1] << 16;
        m.c = e.talk[2] | (uint32_t)e.talk[3] << 16;
        m.d = e.talk[4] | (uint32_t)e.talk[5] << 16;
        tell(ctx, m);
        m.kind = kStEventAt;
        m.b = StoryBits(e.pos[0]);
        m.c = StoryBits(e.pos[1]);
        m.d = StoryBits(e.pos[2]);
        tell(ctx, m);
    }

    // A record about an event from player `m.who`. `*pass`: a server passes it on to the others. False: not one of these.
    bool Take(const StoryMsg& m, uint32_t now, bool* pass) {
        *pass = false;
        if (m.kind < kStEvent || m.kind > kStEventHere) return false;
        if (m.who >= kPeople || m.who == me_) return true;
        if (m.kind <= kStEventAt) {
            Part& p = part_[m.who];
            if (m.kind == kStEvent) {
                p.e = PlayEvent();
                p.e.who = m.who;
                p.e.serial = m.a;
                p.e.dsb = (uint16_t)m.b;
                p.e.ev = (uint16_t)(m.b >> 16);
                p.e.a = m.c;
                p.e.flags = m.d;
                p.parts = 1;
                return true;
            }
            if (p.parts != m.kind - kStEvent || p.e.serial != m.a) { p.parts = 0; return true; }
            ++p.parts;
            if (m.kind == kStEventMore) {
                p.e.actor = (uint16_t)m.b;
                p.e.cls = (uint8_t)(m.b >> 16) & 7u;
                p.e.zone[0] = m.c & 0xFFFFu;
                p.e.zone[1] = m.c >> 16;
                p.e.zone[2] = m.d & 0xFFFFu;
                if (p.e.zone[0] >= 0x60 || p.e.zone[1] >= 8) { p.parts = 0; return true; }  // no such place
                p.e.line = (uint16_t)(m.d >> 16);
            } else if (m.kind == kStEventTalk) {
                const uint32_t w[3] = {m.b, m.c, m.d};
                for (int i = 0; i < 6; ++i) p.e.talk[i] = (uint16_t)(w[i / 2] >> (i & 1 ? 16 : 0));
            } else {
                const uint32_t w[3] = {m.b, m.c, m.d};
                for (int i = 0; i < 3; ++i) {
                    const float f = StoryFloat(w[i]);
                    p.e.pos[i] = f > -200000.f && f < 200000.f ? f : 0.f;
                }
                p.parts = 0;
                *pass = Begin(p.e, now);
            }
            return true;
        }
        if (m.kind == kStEventHere) {
            *pass = m.b != (uint32_t)me_;
            for (Run& own : run_)
                if (m.b == (uint32_t)me_ && own.phase == kOwn && own.e.serial == m.a) {
                    if (m.c) own.here |= (uint8_t)(1u << m.who); else own.coming |= (uint8_t)(1u << m.who);
                }
            return true;
        }
        Run* r = Find(m.who, m.a);
        if (!r) return true;
        *pass = true;
        if (m.kind == kStEventEnd) {
            if (!r->ended) r->endedAt = now;
            r->ended = true;
        } else if (m.kind == kStEventSkip) {
            if (m.b < kPartsMost && (int)m.b >= r->skipTo) r->skipTo = (int)m.b + 1;
        } else if (r->known > 0) {
            --r->known;
        } else {
            Keep(r, {m.b, m.c, m.d & 0x7FFFFFFFu, (m.d >> 31) != 0});
            for (int i = 0; i < r->aheads; ++i)
                if (r->ahead[i] == m.b) {
                    r->used[r->count - 1] = true;
                    r->ahead[i] = r->ahead[--r->aheads];
                    break;
                }
        }
        return true;
    }

    // The events that run now, told whole to a player whose game has just come into the story (or was away for a while): the start,
    // everything decided so far, the skip. `who` leads his own ones himself. A game that knows them already takes nothing twice.
    // `who` = -1: this game's own events only, for a link that broke.
    void TellRuns(int who, void (*tell)(void*, const StoryMsg&), void* ctx) const {
        for (const Run& r : run_) {
            if (r.phase == kFree || r.ended || r.e.who == who || (who < 0 && r.phase != kOwn)) continue;
            TellStart(r.e, tell, ctx);
            StoryMsg m = {};
            m.who = r.e.who;
            m.a = r.e.serial;
            m.kind = kStEventValue;
            for (int i = 0; i < r.count; ++i) {
                m.b = r.value[i].mark;
                m.c = r.value[i].result;
                m.d = (r.value[i].buttons & 0x7FFFFFFFu) | (r.value[i].condition ? 0x80000000u : 0u);
                tell(ctx, m);
            }
            if (!r.skipTo) continue;
            m.kind = kStEventSkip;
            m.b = (uint32_t)r.skipTo - 1;
            m.c = m.d = 0;
            tell(ctx, m);
        }
    }
    // Is `e` on this screen as another player's, or was it a moment ago?
    enum Shown { kNew, kShows, kWas };
    Shown ShownHere(const PlayEvent& e, uint32_t now) const {
        for (const Run& r : run_)
            if (r.phase == kRunning && Same(r.e, e)) return kShows;
        for (const Run& r : run_)
            if (r.phase == kGone && !CanStillShow(r) && Same(r.e, e)) return kWas;
        for (const Past& p : past_)
            if (p.at && p.dsb == e.dsb && p.ev == e.ev && now - p.at < kAgainMs) return kWas;
        return kNew;
    }

    // Once an update.
    void Step(uint32_t now) {
        for (Run& r : run_) {
            if (r.phase == kOwn) {
                if (g_.alive(g_.ctx, r.id)) continue;
                Tell(kStEventEnd, r.e.serial);
                Remember(r.e, now);
                r.phase = kFree;
            }
        }
        // Mirrors begin one after another, in the order they were told.
        bool runs = false;
        for (const Run& r : run_) runs = runs || (r.phase == kRunning && (r.e.cls & kPlayScene));
        Run* next = nullptr;
        for (Run& r : run_)
            if (r.phase == kQueued && (!next || (int32_t)(r.since - next->since) < 0 || (r.since == next->since && r.e.serial < next->e.serial))) next = &r;
        if (next && !runs) {
            const int ready = g_.ready(g_.ctx, next->e);
            if (ready > 0) {
                const int id = g_.start(g_.ctx, next->e);
                if (id != -1 && next->phase == kQueued) {  // (start may have gone through Started already)
                    next->phase = kRunning;
                    next->shown = true;
                    next->id = id;
                    next->since = now;
                    TellHere(next->e, 1);
                }
            }
            if (next->phase == kQueued && (ready < 0 || now - next->since > kStartMs)) {
                next->phase = next->ended ? kFree : kGone;  // only the state is taken, once the leader is done
                next->since = now;
                next->held = false;
                TellHere(next->e, 1);
                ++missed_;
            }
        }
        for (Run& r : run_) {
            if (r.phase == kRunning) {
                if (!g_.alive(g_.ctx, r.id)) {
                    r.phase = r.ended ? kFree : kGone;
                    r.since = now;
                    Remember(r.e, now);
                    continue;
                }
                if (r.part < r.skipTo) g_.skip(g_.ctx, r.id);
                // A script that goes on for minutes without holding the player, or long after its leader's, holds no state back.
                if (r.held && ((!(r.e.cls & kPlayScene) && now - r.since > kLongMs) || (r.ended && now - r.endedAt > kTailMs && !(r.e.cls & kPlayScene)) ||
                               (r.ended && now - r.endedAt > 6 * kTailMs)))
                    r.held = false;
            } else if (r.phase == kGone && (r.ended || now - r.since > (r.held ? kTailMs : 10 * kLongMs))) {
                r.phase = kFree;
            }
        }
        Mirrored();
    }
    // Player `who` left: his events are over.
    void Left(int who, uint32_t now) {
        for (Run& r : run_)
            if (r.phase > kOwn && r.e.who == who && !r.ended) { r.ended = true; r.endedAt = now; }
        if (who >= 0 && who < kPeople) part_[who].parts = 0;
    }

    // ---- for the script's commands: whose run is it?
    int Own(int id) const {
        for (int i = 0; i < kRuns; ++i)
            if (run_[i].phase == kOwn && run_[i].id == id) return i;
        return -1;
    }
    int Mirror(int id) const {
        for (int i = 0; i < kRuns; ++i)
            if (run_[i].phase == kRunning && run_[i].id == id) return i;
        return -1;
    }
    const Run& At(int i) const { return run_[i]; }
    // The leader's script waits at its first command until the others' games are there (`others` = their numbers as bits;
    // `loading` = those of them whose games are on their way into the story: they cannot say yet that they come).
    bool Gathered(int run, uint8_t others, uint32_t now, uint8_t loading = 0) {
        if (run < 0 || run_[run].phase != kOwn) return true;
        Run& r = run_[run];
        const uint32_t waited = now - r.since;
        if (!r.gathered && ((r.here & others) == others || waited >= kComeMs || (waited >= kGatherMs && !((r.coming | loading) & others & ~r.here)))) r.gathered = true;
        return r.gathered;
    }
    void Decided(int run, const PlayValue& v) {
        if (run < 0 || run_[run].phase != kOwn) return;
        StoryMsg m = {};
        m.kind = kStEventValue;
        m.who = (uint8_t)me_;
        m.a = run_[run].e.serial;
        m.b = v.mark;
        m.c = v.result;
        m.d = (v.buttons & 0x7FFFFFFFu) | (v.condition ? 0x80000000u : 0u);
        g_.tell(g_.ctx, m);
        Keep(&run_[run], v);  // (for those who come later)
    }
    // The leader skipped part `part` of his event. False: that was told already.
    bool Skipped(int run, int part) {
        if (run < 0 || run_[run].phase != kOwn || part < run_[run].skipTo || part >= (int)kPartsMost) return false;
        run_[run].skipTo = part + 1;
        Tell(kStEventSkip, run_[run].e.serial, (uint32_t)part);
        return true;
    }
    // The script of this run came to the end of a part (the leader's and the mirror's alike).
    void PartDone(int run) {
        if (run >= 0 && run_[run].part < (int)kPartsMost) ++run_[run].part;
    }
    // A mirror's scene: is it passed over now? The word of the skip counts after the end too: both come together when the leader's
    // script has nothing left to do. `asked` = this player's own button, which is good once the leader is out of it.
    bool SkipsHere(int run, bool asked) const {
        if (run < 0 || run_[run].phase != kRunning) return asked;
        return run_[run].part < run_[run].skipTo || (run_[run].ended && asked);
    }
    // This player skips the part on his screen alone. What the leader decides in it is not waited for any more; the next part is.
    void SkipAlone(int run) {
        if (run >= 0 && run_[run].phase == kRunning && run_[run].part < (int)kPartsMost) run_[run].aloneTo = run_[run].part + 1;
    }
    enum Answer { kValue, kWait, kNever };
    // What the leader decided at the command with this mark. kNever: he is past the end of the event and said nothing of it.
    Answer ValueFor(int run, uint32_t mark, PlayValue* out) {
        if (run < 0 || run_[run].phase != kRunning) return kNever;
        Run& r = run_[run];
        for (int i = 0; i < r.count; ++i)
            if (!r.used[i] && r.value[i].mark == mark) {
                r.used[i] = true;
                *out = r.value[i];
                return kValue;
            }
        return r.ended || r.part < r.skipTo || r.part < r.aloneTo ? kNever : kWait;
    }
    // This player pressed the button a scene waits for, before its leader did: the leader's word for that command is old when it comes.
    void AnswerAhead(int run, uint32_t mark) {
        if (run >= 0 && run_[run].phase == kRunning && run_[run].aheads < 4) run_[run].ahead[run_[run].aheads++] = mark;
    }
    uint32_t Missed() const { return missed_; }

private:
    static constexpr int kPeople = 4;
    struct Part { PlayEvent e; int parts; };
    struct Past { uint16_t dsb, ev; uint32_t at; uint8_t who; uint16_t serial; };
    static bool Same(const PlayEvent& a, const PlayEvent& b) { return a.dsb == b.dsb && a.ev == b.ev; }
    // It was not shown here (the player was elsewhere), and its leader is still in it: who comes to it now sees it after all.
    static bool CanStillShow(const Run& r) { return r.phase == kGone && !r.shown && !r.ended; }
    static void Keep(Run* r, const PlayValue& v) {
        if (r->count == kValues) {  // a script that decides without end: the oldest are let go
            for (int i = 1; i < kValues; ++i) { r->value[i - 1] = r->value[i]; r->used[i - 1] = r->used[i]; }
            --r->count;
        }
        r->used[r->count] = false;
        r->value[r->count++] = v;
    }
    // False: the event is led by this game (a server does not pass the other's start on).
    bool Begin(const PlayEvent& e, uint32_t now) {
        for (Run& r : run_)
            if (r.phase > kOwn && r.e.who == e.who && r.e.serial == e.serial) {
                if (Same(r.e, e)) {  // told again: its leader is there after all, and his values come from the first one
                    r.ended = false;
                    r.known = r.count;
                    TellHere(e, r.phase == kQueued ? 0 : 1);
                    return true;
                }
                r.ended = true;  // (he counts anew: this one is of a game he has left)
                r.endedAt = now;
                r.e.serial = 0;
            }
        for (const Past& p : past_)  // told again after it was over here
            if (p.at && p.who == e.who && p.serial == e.serial && p.dsb == e.dsb && p.ev == e.ev && now - p.at < kLongMs) {
                TellHere(e, 1);
                return true;
            }
        for (Run& r : run_)
            if (r.phase == kOwn && Same(r.e, e)) {
                if (me_ < e.who) return false;
                // both started it, and the other leads: this game's run becomes the mirror
                const int id = r.id, part = r.part;
                Fresh(&r, e, kRunning, now);
                r.id = id;
                r.part = part;
                TellHere(e, 1);
                Mirrored();
                return true;
            }
        for (const Past& p : past_)  // it has just been here, led by this game or by a third
            if (p.at && p.dsb == e.dsb && p.ev == e.ev && now - p.at < kAgainMs && me_ < e.who) return false;
        for (const Run& r : run_)
            if (r.phase > kOwn && r.phase != kGone && Same(r.e, e) && r.e.who < e.who) return false;  // two callers at once: the first one leads
        if (Run* r = Room()) {
            Fresh(r, e, g_.wish(g_.ctx, e) ? kQueued : kGone, now);
            if (r->phase == kGone) r->held = false;
            TellHere(e, r->phase == kGone ? 1 : 0);
            Mirrored();
        }
        return true;
    }
    void Fresh(Run* r, const PlayEvent& e, Phase phase, uint32_t now) {
        r->e = e;
        r->phase = phase;
        r->ended = false;
        r->part = r->skipTo = r->aloneTo = 0;
        r->shown = phase == kOwn || phase == kRunning;
        r->held = phase != kOwn;
        r->gathered = false;
        r->here = r->coming = 0;
        r->id = -1;
        r->since = now;
        r->endedAt = 0;
        r->count = r->known = r->aheads = 0;
    }
    Run* Room() {
        for (Run& r : run_)
            if (r.phase == kFree) return &r;
        return nullptr;
    }
    Run* Find(int who, uint16_t serial) {
        for (Run& r : run_)
            if (r.phase > kOwn && r.e.who == who && r.e.serial == serial) return &r;
        return nullptr;
    }
    void Remember(const PlayEvent& e, uint32_t now) {
        Past* p = &past_[0];
        for (Past& q : past_) {
            if (q.dsb == e.dsb && q.ev == e.ev) { p = &q; break; }
            if (q.at == 0 || (p->at && (int32_t)(q.at - p->at) < 0)) p = &q;
        }
        *p = {e.dsb, e.ev, (now ? now : 1u), e.who, e.serial};
    }
    void Tell(uint8_t kind, uint16_t serial, uint32_t b = 0) {
        StoryMsg m = {};
        m.b = b;
        m.kind = kind;
        m.who = (uint8_t)me_;
        m.a = serial;
        g_.tell(g_.ctx, m);
    }
    void TellHere(const PlayEvent& e, uint32_t here) {
        StoryMsg m = {};
        m.kind = kStEventHere;
        m.who = (uint8_t)me_;
        m.a = e.serial;
        m.b = e.who;
        m.c = here;
        g_.tell(g_.ctx, m);
    }
    void Mirrored() {
        bool on = false;
        for (const Run& r : run_) on = on || (r.phase > kOwn && r.held);
        if (on == mirror_) return;
        mirror_ = on;
        g_.mirror(g_.ctx, on);
    }
    Game g_ = {};
    int me_ = 0;
    uint16_t serial_ = 0;
    bool mirror_ = false;
    uint32_t missed_ = 0;
    Run run_[kRuns];
    Part part_[kPeople];
    Past past_[8];
};

// Does York fall out of the world? He was put beside another player, or a scene moved him, to where his game has no ground yet. A fall
// is told from a slope, stairs or a ladder by its speed: his own feet do not take him down so fast. Fed once an update with his place;
// true = he must be caught.
class FallWatch {
public:
    static constexpr float kDrop = 50.f, kFast = 45.f, kJump = 600.f;  // units (ten to a metre), units a second
    static constexpr uint32_t kLookMs = 100, kGapMs = 400, kStandMs = 500;
    void Clear() { on_ = have_ = false; }
    bool Look(const float at[3], uint32_t now) {
        if (!(at[1] > -1.0e6f && at[1] < 1.0e6f)) { on_ = false; return false; }
        const uint32_t since = now - last_;
        const bool put = on_ && y_ - at[1] > kJump * (float)(since + 16u) / 1000.f;  // (a script or a door put him lower)
        if (!on_ || since > kGapMs || put || at[1] > y_ + 0.5f) {
            on_ = true;
            top_ = from_ = at[1];
            fromAt_ = stands_ = now;
        }
        const float moved = at[1] - y_;
        if (moved > 0.05f || moved < -0.05f) stands_ = now;
        y_ = at[1];
        last_ = now;
        if (now - fromAt_ >= kLookMs) {
            if ((from_ - at[1]) * 1000.f < kFast * (float)(now - fromAt_)) top_ = at[1];
            from_ = at[1];
            fromAt_ = now;
        }
        if (now - stands_ >= kStandMs) {
            have_ = true;
            for (int i = 0; i < 3; ++i) good_[i] = at[i];
        }
        return top_ - at[1] > kDrop;
    }
    const float* Good() const { return have_ ? good_ : nullptr; }  // where he last stood for half a second
    void Caught() { on_ = false; }

private:
    bool on_ = false, have_ = false;
    float top_ = 0, y_ = 0, from_ = 0, good_[3] = {};
    uint32_t last_ = 0, fromAt_ = 0, stands_ = 0;
};

// An event of the story waits until everybody has come to it. The game asks for it in two ways: a zone York stands in asks in every
// update, and begins it by itself as soon as it may; a press, or a zone that looks only at the step into it, asks once, and is
// begun from here (Next) when the others are there.
class WaitBook {
public:
    static constexpr int kMost = 4;
    static constexpr uint32_t kSteadyMs = 250, kGoneMs = 1500, kLongMs = 600000, kForceMs = 3000;
    enum Near { kElsewhere, kApart, kTogether };  // this player has gone from it; the others are not there yet; all are there
    void Clear() { for (One& o : one_) o.on = false; forced_ = false; }
    // May it begin now? No: it is kept here.
    bool Ask(const PlayEvent& e, bool together, uint32_t now) {
        One* o = nullptr;
        for (One& x : one_)
            if (x.on && x.e.dsb == e.dsb && x.e.ev == e.ev) o = &x;
        if (together || Forced(now)) {
            if (o) o->on = false;
            return true;
        }
        if (!o)
            for (One& x : one_)
                if (!x.on) { o = &x; break; }
        if (!o) return false;  // (it is asked for again)
        if (!o->on) *o = {true, 0, now, now, e};
        o->times = now - o->last < kSteadyMs ? o->times + 1 : 1;
        o->last = now;
        o->e = e;
        return false;
    }
    // Once an update. True: `out` is to be begun now.
    bool Next(Near (*where)(void*, const PlayEvent&), void* ctx, uint32_t now, PlayEvent* out) {
        for (One& o : one_) {
            if (!o.on) continue;
            const Near n = where(ctx, o.e);
            if (n == kElsewhere || now - o.first > kLongMs || (Steady(o) && now - o.last > kGoneMs)) { o.on = false; continue; }
            if (Steady(o) || !(n == kTogether || Forced(now))) continue;
            o.on = false;
            *out = o.e;
            return true;
        }
        return false;
    }
    void Force(uint32_t now) { forced_ = true; forcedAt_ = now; }
    const PlayEvent* Waits() const {
        for (const One& o : one_)
            if (o.on) return &o.e;
        return nullptr;
    }

private:
    struct One { bool on; int times; uint32_t first, last; PlayEvent e; } one_[kMost] = {};
    bool forced_ = false;
    uint32_t forcedAt_ = 0;
    static bool Steady(const One& o) { return o.times >= 3; }
    bool Forced(uint32_t now) const { return forced_ && now - forcedAt_ < kForceMs; }
};

// Events that begin with the script's own "only once" (command 05) and have been on this screen. Two Yorks at one place, or a start
// told late, would bring such a one again before its flag has gone through the story: it does not begin a second time.
class OnceBook {
public:
    static constexpr int kKept = 32;
    static constexpr uint32_t kKeepMs = 300000;
    void Clear() { for (One& o : one_) o.at = 0; }
    void Began(uint16_t dsb, uint16_t ev, uint32_t now) {
        One* to = &one_[0];
        for (One& o : one_) {
            if (o.at && o.dsb == dsb && o.ev == ev) { to = &o; break; }
            if (!o.at) { if (to->at) to = &o; }
            else if (to->at && (int32_t)(o.at - to->at) < 0) to = &o;
        }
        to->dsb = dsb;
        to->ev = ev;
        to->at = now ? now : 1u;
    }
    bool Was(uint16_t dsb, uint16_t ev, uint32_t now) const {
        for (const One& o : one_)
            if (o.at && o.dsb == dsb && o.ev == ev && now - o.at < kKeepMs) return true;
        return false;
    }

private:
    struct One { uint16_t dsb = 0, ev = 0; uint32_t at = 0; };
    One one_[kKept];
};

// A scene is skipped when everybody who sees it wants that. Every game asks here each time the game asks for its skip button; a wish
// goes to the others and is counted for ten seconds. Who is not at this scene (another place, his film is over, he sits in a loading
// screen) is not waited for, but for that the first moments of a scene are not enough: `grace`.
class SkipVote {
public:
    static constexpr int kPeople = 4;
    static constexpr uint32_t kWishMs = 10000, kHereMs = 2500, kPassMs = 3000, kGapMs = 1500, kTellMs = 700;
    enum Wish : uint8_t { kNo = 0, kYes = 1, kPassed = 2 };

    void Clear() { *this = SkipVote(); }
    void Heard(int who, uint32_t key, uint32_t wish, uint32_t now) {
        if (who < 0 || who >= kPeople || wish > kPassed) return;
        other_[who] = {key, now, (uint8_t)wish, true};
    }
    // Is the scene `key` on this screen skipped now? `pressed` = this player's button has just gone down; `others` = the other players
    // of this story, as bits.
    bool Ask(uint32_t key, bool pressed, uint8_t others, uint32_t grace, uint32_t now) {
        if (!on_ || key != key_ || now - asked_ > kGapMs || (passed_ && now - passedAt_ > kPassMs)) {
            if (!on_ || key != key_ || now - asked_ > kGapMs) since_ = now;
            on_ = true;
            key_ = key;
            wish_ = passed_ = false;
        }
        asked_ = now;
        others_ = others;
        if (pressed) {
            wish_ = true;
            wishAt_ = now;
        } else if (wish_ && now - wishAt_ > kWishMs) {
            wish_ = false;
        }
        bool missing = false;
        here_ = agreed_ = 0;
        for (int n = 0; n < kPeople; ++n) {
            if (!(others >> n & 1)) continue;
            const Other& o = other_[n];
            if (!o.on || o.key != key || now - o.at > kHereMs) {
                missing = missing || now - since_ < grace;
                continue;
            }
            if (o.wish == kPassed && !passed_) Pass(now);  // (he counted everybody already)
            here_ |= (uint8_t)(1u << n);
            if (o.wish) agreed_ |= (uint8_t)(1u << n);
        }
        if (!passed_ && wish_ && !missing && agreed_ == here_) Pass(now);
        return passed_;
    }
    // Something to say to the others now?
    bool Tell(uint32_t now, uint32_t* key, uint8_t* wish) {
        if (!on_ || now - asked_ > 500) return false;
        const uint8_t w = passed_ ? kPassed : wish_ ? kYes : kNo;
        if (told_ && toldKey_ == key_ && toldWish_ == w && now - toldAt_ < kTellMs) return false;
        told_ = true;
        toldKey_ = key_;
        toldWish_ = w;
        toldAt_ = now;
        *key = key_;
        *wish = w;
        return true;
    }
    // For the line on the screen: false = nobody has asked for a skip here.
    bool Shown(uint32_t now, bool* mine, uint8_t* here, uint8_t* agreed) const {
        if (!on_ || now - asked_ > 400 || passed_ || !(wish_ || agreed_) || !others_) return false;
        *mine = wish_;
        *here = here_;
        *agreed = agreed_;
        return true;
    }

private:
    struct Other { uint32_t key, at; uint8_t wish; bool on; } other_[kPeople] = {};
    uint32_t key_ = 0, since_ = 0, asked_ = 0, wishAt_ = 0, passedAt_ = 0, toldKey_ = 0, toldAt_ = 0;
    uint8_t toldWish_ = 0, here_ = 0, agreed_ = 0, others_ = 0;
    bool on_ = false, wish_ = false, passed_ = false, told_ = false;
    void Pass(uint32_t now) {
        passed_ = true;
        passedAt_ = now;
    }
};

}  // namespace net
}  // namespace ufx
