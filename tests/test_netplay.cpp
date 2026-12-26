// Host test of src/netplay.h: three games that play one story. Each "game" here runs scripts of a few kinds of steps; what a
// script gives, sets and decides must come out the same everywhere, once.
#include <stdio.h>
#include <string.h>
#include <deque>
#include <vector>
#include "../src/netplay.h"

using namespace ufx::net;
static int g_failed = 0;
#define CHECK(x) do { if (!(x)) { ++g_failed; printf("line %d: %s\n", __LINE__, #x); } } while (0)

enum Op { kSay, kAsk, kDice, kGive, kFlagByAnswer, kOnce, kHang };
struct Script { uint16_t dsb, ev; uint8_t cls; std::vector<std::pair<Op, int>> steps; };
static const Script kScripts[] = {
    {345, 6, kPlayScene | kPlayTalk, {{kSay, 40}, {kAsk, 2}, {kFlagByAnswer, 0}, {kGive, 3}, {kSay, 30}}},
    {587, 1, kPlayScene | kPlayStory, {{kOnce, 9}, {kSay, 100}, {kDice, 6}, {kFlagByAnswer, 4}, {kGive, 5}, {kSay, 50}}},
    {12, 2, 0, {{kHang, 1 << 30}}},
};
struct State { uint32_t flags; int32_t item; };
static const StoryField kTable[] = {{0, 4, kFieldBits, 1, 0, 0, 0}, {4, 4, kFieldAdd, 1, 0, 999, 0}};
struct Proc { int id; const Script* s; size_t at; int left; int result; };
struct Sim {
    int me;
    State mem;
    StoryState st;
    StoryPlay play;
    std::vector<Proc> procs;
    int nextId, answers, zone, shown;
    unsigned dice;
    bool present;
};
static Sim g_sim[3];
struct Msg { unsigned at; int to; StoryMsg m; };
static std::deque<Msg> g_air;
static unsigned g_now = 1000;
static unsigned g_lag = 60;

static void Send(int from, StoryMsg m) {
    m.who = (uint8_t)(m.kind >= kStEvent ? m.who : from);
    if (from) { g_air.push_back({g_now + g_lag, 0, m}); return; }
    for (int n = 1; n < 3; ++n) g_air.push_back({g_now + g_lag, n, m});
}
static void TellIt(void* c, const StoryMsg& m) { Send(((Sim*)c)->me, m); }
static int Run(Sim& s, const Script* sc) { s.procs.push_back({++s.nextId, sc, 0, 0, 0}); return s.nextId; }
static const Script* Of(const PlayEvent& e) { for (const Script& s : kScripts) if (s.dsb == e.dsb && s.ev == e.ev) return &s; return nullptr; }
static int Wish(void* c, const PlayEvent& e) { Sim& s = *(Sim*)c; return (e.cls & kPlayStory) || (int)e.zone[0] == s.zone; }
static int Ready(void* c, const PlayEvent& e) { Sim& s = *(Sim*)c; if ((int)e.zone[0] != s.zone) { static int wait = 0; if (++wait % 50 == 0) s.zone = (int)e.zone[0]; return 0; } return s.present ? 1 : 0; }
static int StartIt(void* c, const PlayEvent& e) { Sim& s = *(Sim*)c; ++s.shown; const Script* sc = Of(e); return sc ? Run(s, sc) : -1; }
static bool AliveIt(void* c, int id) { for (const Proc& p : ((Sim*)c)->procs) if (p.id == id) return true; return false; }
static void SkipIt(void* c, int id) { for (Proc& p : ((Sim*)c)->procs) if (p.id == id && p.left > 1) p.left = 1; }
static void MirrorIt(void* c, bool on) { Sim& s = *(Sim*)c; if (on) s.st.MirrorBegins(); else s.st.MirrorEnds(); }

static bool Trigger(Sim& s, const Script& sc) {
    PlayEvent e = {};
    e.dsb = sc.dsb; e.ev = sc.ev; e.cls = sc.cls; e.zone[0] = (uint32_t)s.zone;
    if (s.play.Wants(e, g_now) == StoryPlay::kDeny) return false;
    s.play.Started(e, Run(s, &sc), g_now);
    return true;
}
static void Scripts(Sim& s) {
    for (size_t i = 0; i < s.procs.size();) {
        const int id = s.procs[i].id;
        bool over = false;
        for (;;) {
            Proc& p = s.procs[i];
            if (p.at >= p.s->steps.size()) { over = true; break; }
            const auto step = p.s->steps[p.at];
            if (!s.play.Gathered(s.play.Own(id), (uint8_t)(7 & ~(1 << s.me)), g_now)) break;
            const uint32_t mark = (uint32_t)(p.s->dsb * 100 + p.at);
            const int own = s.play.Own(id), mirror = s.play.Mirror(id);
            if (step.first == kSay || step.first == kHang) {
                if (!p.left) p.left = step.second + 1;
                if (--p.left > 0) break;
            } else if (step.first == kAsk || step.first == kDice) {
                PlayValue v = {};
                if (mirror >= 0) {
                    const auto a = s.play.ValueFor(mirror, mark, &v);
                    if (a == StoryPlay::kWait) break;
                    p.result = a == StoryPlay::kValue ? (int)v.result : -1;
                } else {
                    if (step.first == kAsk && !p.left) p.left = 90;     // the player thinks
                    if (step.first == kAsk && --p.left > 0) break;
                    p.result = step.first == kAsk ? s.answers % step.second : (int)(s.dice = s.dice * 1103515245u + 12345u) / 65536 % step.second;
                    v.mark = mark; v.result = (uint32_t)p.result;
                    s.play.Decided(own, v);
                }
            } else {
                if (mirror >= 0) s.st.Look();
                if (step.first == kGive) s.mem.item += step.second;
                if (step.first == kFlagByAnswer) s.mem.flags |= 1u << (step.second + (p.result & 3));
                if (step.first == kOnce) { if (s.mem.flags & (1u << step.second)) { over = true; } s.mem.flags |= 1u << step.second; }
                if (mirror >= 0) s.st.Swallow();
                if (over) break;
            }
            ++p.at;
        }
        if (over) s.procs.erase(s.procs.begin() + (long)i); else ++i;
    }
}
static void Step(int n = 1) {
    while (n--) {
        g_now += 16;
        for (Sim& s : g_sim) {
            Scripts(s);
            s.st.Look();
            s.play.Step(g_now);
        }
        for (size_t k = 0; k < g_air.size();) {
            if ((int)(g_now - g_air[k].at) < 0) { ++k; continue; }
            const Msg x = g_air[k];
            g_air.erase(g_air.begin() + (long)k);
            Sim& s = g_sim[x.to];
            bool pass = false;
            if (s.play.Take(x.m, g_now, &pass)) {
                if (!x.to && pass) for (int t = 1; t < 3; ++t) if (t != x.m.who) {
                    if (x.m.kind == kStEventAt) {
                        for (int r = 0; r < StoryPlay::kRuns; ++r)
                            if (s.play.At(r).phase && s.play.At(r).e.who == x.m.who && s.play.At(r).e.serial == x.m.a) {
                                struct To { int t; } to = {t};
                                StoryPlay::TellStart(s.play.At(r).e, [](void* c, const StoryMsg& m) { g_air.push_back({g_now + g_lag, ((To*)c)->t, m}); }, &to);
                            }
                    } else g_air.push_back({g_now + g_lag, t, x.m});
                }
            } else if (s.st.Take(x.m, x.to && x.m.who == s.me, &pass) && pass) {
                for (int t = 1; t < 3; ++t) g_air.push_back({g_now + g_lag, t, x.m});
            }
        }
    }
}
static void RunsTo(Sim& s, int n) {
    struct To { int t; } to = {n};
    s.play.TellRuns(n, [](void* c, const StoryMsg& m) { g_air.push_back({g_now + g_lag, ((To*)c)->t, m}); }, &to);
}
static void Deaf() {  // no word of an event gets through, the state does
    for (size_t k = 0; k < g_air.size();)
        if (g_air[k].m.kind >= kStEvent) g_air.erase(g_air.begin() + (long)k); else ++k;
}
static void Begin() {
    g_air.clear();
    g_now += 100000;
    for (int n = 0; n < 3; ++n) {
        Sim& s = g_sim[n];
        s.me = n; s.mem = {}; s.procs.clear(); s.nextId = 100 * n; s.answers = n; s.zone = 0; s.shown = 0; s.dice = 77u + (unsigned)n; s.present = true;
        s.st.Bind(kTable, 2, (uint8_t*)&s.mem, n == 0, TellIt, nullptr, &s);
        s.play.Bind({&s, TellIt, Wish, Ready, StartIt, AliveIt, SkipIt, MirrorIt}, n);
    }
    // the callers have the whole state (both begin with nothing in it)
    StoryMsg b = {}, e = {}; b.kind = kStFullBegin; e.kind = kStFullEnd; bool pass;
    for (int n = 1; n < 3; ++n) { g_sim[n].st.Take(b, false, &pass); g_sim[n].st.Take(e, false, &pass); }
}
static bool Agree() {
    for (int n = 1; n < 3; ++n) if (memcmp(&g_sim[n].mem, &g_sim[0].mem, sizeof(State))) return false;
    for (Sim& s : g_sim) if (s.play.Busy() || s.play.Mirroring() || !s.procs.empty()) return false;
    return true;
}
int main() {
    for (int leader = 0; leader < 3; ++leader) {  // whoever talks: shown to all three, given once, answered as the leader answered
        Begin();
        CHECK(Trigger(g_sim[leader], kScripts[0]));
        Step(400);
        CHECK(Agree());
        CHECK(g_sim[0].mem.item == 3 && g_sim[0].mem.flags == 1u << (leader % 2));
        CHECK(g_sim[0].shown + g_sim[1].shown + g_sim[2].shown == 2);
    }
    // a story scene starts in two games, then in three, at once
    for (int mask : {3, 5, 6, 7}) {
        Begin();
        for (int n = 0; n < 3; ++n) if (mask & (1 << n)) CHECK(Trigger(g_sim[n], kScripts[1]));
        Step(500);
        CHECK(Agree());
        if (g_sim[0].mem.item != 5) printf("mask %d: item %d %d %d\n", mask, g_sim[0].mem.item, g_sim[1].mem.item, g_sim[2].mem.item);
        CHECK(g_sim[0].mem.item == 5);
    }
    // one is elsewhere: a talk is not shown to him but its outcome comes, a story scene fetches him
    Begin();
    g_sim[2].zone = 7;
    CHECK(Trigger(g_sim[1], kScripts[0]));
    Step(400);
    CHECK(Agree() && g_sim[2].shown == 0 && g_sim[2].mem.item == 3 && g_sim[2].zone == 7);
    CHECK(Trigger(g_sim[1], kScripts[1]));
    for (int k = 0; k < 900 && (k < 20 || g_sim[2].play.Busy()); ++k) Step();
    Step(30);
    CHECK(Agree() && g_sim[2].shown == 1 && g_sim[2].zone == 0 && g_sim[2].mem.item == 8);
    // he walks into the same place a moment after the others are done: not again
    CHECK(!Trigger(g_sim[2], kScripts[1]));
    // his game does not come to it at all (a menu stands open): the state is taken in the end
    Begin();
    g_sim[2].present = false;
    CHECK(Trigger(g_sim[0], kScripts[1]));
    Step(3400);
    CHECK(Agree() && g_sim[2].shown == 0 && g_sim[2].play.Missed() == 1 && g_sim[2].mem.item == 5);
    // the leader goes away in the middle of his talk: the others end it alone
    Begin();
    CHECK(Trigger(g_sim[1], kScripts[0]));
    Step(60);
    g_sim[1].procs.clear();
    g_sim[1].play.Clear();
    g_air.clear();
    for (int n : {0, 2}) g_sim[n].play.Left(1, g_now);
    Step(300);
    CHECK(!g_sim[0].play.Busy() && !g_sim[2].play.Busy() && !g_sim[0].play.Mirroring());
    // a script that never ends keeps nobody's state back for long
    Begin();
    CHECK(Trigger(g_sim[0], kScripts[2]));
    Step(30);
    CHECK(g_sim[1].play.Mirroring());
    g_sim[1].mem.item += 2;  // found meanwhile
    Step(4200);
    CHECK(!g_sim[1].play.Mirroring() && g_sim[0].mem.item == 2 && g_sim[2].mem.item == 2 && g_sim[1].mem.item == 2);
    // the leader waits for the one who is fetched, and not for a game that says nothing
    Begin();
    g_sim[2].zone = 7;
    CHECK(Trigger(g_sim[0], kScripts[1]));
    Step(20);
    CHECK(!g_sim[0].play.Gathered(0, 6, g_now) && g_sim[1].play.Busy());
    Step(100);
    CHECK(g_sim[0].play.Gathered(0, 6, g_now));
    for (int k = 0; k < 2; ++k) {
        Begin();
        CHECK(Trigger(g_sim[0], kScripts[1]));
        for (int t = 0; t < 8; ++t) { Step(); g_air.clear(); }
        CHECK(!g_sim[0].play.Gathered(0, 6, g_now));
        for (int t = 0; t < 160; ++t) { Step(); g_air.clear(); }
        CHECK(g_sim[0].play.Gathered(0, 6, g_now));
    }
    // another scene puts a start off, the same one does not
    Begin();
    CHECK(Trigger(g_sim[0], kScripts[1]));
    Step(20);
    PlayEvent other = {}, same = {};
    other.dsb = kScripts[0].dsb; other.ev = kScripts[0].ev; other.cls = kPlayScene;
    same.dsb = kScripts[1].dsb; same.ev = kScripts[1].ev; same.cls = kScripts[1].cls;
    CHECK(g_sim[1].play.Wants(other, g_now) == StoryPlay::kDeny && g_sim[1].play.PutsOff(other));
    CHECK(!g_sim[1].play.PutsOff(same));
    Step(600);
    CHECK(!g_sim[1].play.PutsOff(other));
    // One whose game is still loading hears nothing; he is told what runs when he comes, and sees it whole: once, answered alike.
    for (int early = 0; early < 2; ++early) {  // 1 = he begins the same scene himself before that word reaches him
        Begin();
        CHECK(Trigger(g_sim[0], kScripts[1]));
        for (int t = 0; t < 275; ++t) { Step(); Deaf(); }
        CHECK(g_sim[1].shown == 0 && !g_sim[0].procs.empty());
        CHECK(g_sim[0].play.At(0).count == 1);  // the dice have fallen
        if (early) CHECK(Trigger(g_sim[1], kScripts[1]));
        for (int n = 1; n < 3; ++n) RunsTo(g_sim[0], n);
        Step(600);
        CHECK(Agree());
        CHECK(g_sim[0].mem.item == 5 && g_sim[1].shown == (early ? 0 : 1) && g_sim[2].shown == 1);
    }
    // told again while it is shown: nothing twice; the values he has had are not offered to a later question again
    Begin();
    CHECK(Trigger(g_sim[0], kScripts[1]));
    Step(20);
    const PlayValue v1 = {7, 1, 0, false}, v2 = {7, 2, 0, false};
    g_sim[0].play.Decided(0, v1);
    Step(10);
    int here = g_sim[1].play.At(0).phase == StoryPlay::kRunning ? 0 : -1;
    CHECK(g_sim[1].play.ShownHere(g_sim[0].play.At(0).e, g_now) == StoryPlay::kShows);
    PlayValue got = {};
    CHECK(here == 0 && g_sim[1].play.ValueFor(0, 7, &got) == StoryPlay::kValue && got.result == 1);
    g_sim[1].play.Left(0, g_now);  // (the link broke: taken for gone)
    RunsTo(g_sim[0], 1);
    Step(10);
    CHECK(!g_sim[1].play.At(0).ended && g_sim[1].play.ValueFor(0, 7, &got) == StoryPlay::kWait);
    g_sim[0].play.Decided(0, v2);
    Step(10);
    CHECK(g_sim[1].play.ValueFor(0, 7, &got) == StoryPlay::kValue && got.result == 2);
    for (int k = 0; k < 600 && g_sim[1].play.Busy(); ++k) Step();
    CHECK(g_sim[1].play.ShownHere(g_sim[0].play.At(0).e, g_now) == StoryPlay::kWas);
    Step(600);
    CHECK(Agree() && g_sim[0].mem.item == 5 && g_sim[1].shown == 1);
    // told again when it is over here already
    g_sim[0].play.Started([] { PlayEvent e = {}; e.dsb = kScripts[1].dsb; e.ev = kScripts[1].ev; e.cls = kScripts[1].cls; return e; }(), Run(g_sim[0], &kScripts[1]), g_now);
    PlayEvent was = g_sim[0].play.At(0).e;
    Step(20);
    CHECK(g_sim[1].play.ShownHere(was, g_now) == StoryPlay::kWas);  // (the script saw its flag and ended at once)
    Step(1200);
    CHECK(g_sim[1].play.ShownHere(was, g_now) == StoryPlay::kNew);
    const int shown = g_sim[1].shown;
    static std::vector<StoryMsg> again;
    again.clear();
    StoryPlay::TellStart(was, [](void*, const StoryMsg& x) { again.push_back(x); }, nullptr);
    { bool on; for (const StoryMsg& x : again) g_sim[1].play.Take(x, g_now, &on); }
    Step(20);
    CHECK(g_sim[1].shown == shown);
    // a leader who counts anew: his old event is over, the new one with the same number is another
    Begin();
    CHECK(Trigger(g_sim[1], kScripts[2]));
    Step(20);
    g_sim[1].procs.clear();
    g_sim[1].play.Bind({&g_sim[1], TellIt, Wish, Ready, StartIt, AliveIt, SkipIt, MirrorIt}, 1);
    g_air.clear();
    CHECK(Trigger(g_sim[1], kScripts[0]));
    Step(10);
    CHECK(g_sim[0].play.At(0).ended && g_sim[0].play.At(1).phase == StoryPlay::kRunning && !g_sim[0].play.At(1).ended);
    // the skip and the end of a scene arrive together: the mirror is passed over all the same
    Begin();
    CHECK(Trigger(g_sim[0], kScripts[1]));
    Step(20);
    {
        int own = -1, mirror = -1;
        for (int i = 0; i < StoryPlay::kRuns; ++i) {
            if (g_sim[0].play.At(i).phase == StoryPlay::kOwn) own = i;
            if (g_sim[1].play.At(i).phase == StoryPlay::kRunning) mirror = i;
        }
        CHECK(own >= 0 && mirror >= 0);
        CHECK(!g_sim[1].play.SkipsHere(mirror, false) && !g_sim[1].play.SkipsHere(mirror, true));
        StoryMsg m = {};
        m.who = 0;
        m.a = g_sim[1].play.At(mirror).e.serial;
        bool pass;
        m.kind = kStEventEnd;
        g_sim[1].play.Take(m, g_now, &pass);
        CHECK(!g_sim[1].play.SkipsHere(mirror, false) && g_sim[1].play.SkipsHere(mirror, true));
        m.kind = kStEventSkip;
        g_sim[1].play.Take(m, g_now, &pass);
        CHECK(g_sim[1].play.SkipsHere(mirror, false));
    }
    // an event of several parts: each is skipped by itself, a mirror that is behind catches up, and the parts after it are shown
    Begin();
    CHECK(Trigger(g_sim[0], kScripts[1]));
    Step(20);
    {
        int own = -1, mirror = -1;
        for (int i = 0; i < StoryPlay::kRuns; ++i) {
            if (g_sim[0].play.At(i).phase == StoryPlay::kOwn) own = i;
            if (g_sim[1].play.At(i).phase == StoryPlay::kRunning) mirror = i;
        }
        CHECK(own >= 0 && mirror >= 0);
        StoryPlay& a = g_sim[0].play;
        StoryPlay& b = g_sim[1].play;
        const int id = g_sim[1].play.At(mirror).id;
        for (Proc& p : g_sim[1].procs) if (p.id == id) p.left = 1000;  // (the simulated skip would end the whole script)
        a.PartDone(own);
        CHECK(a.Skipped(own, 1) && !a.Skipped(own, 1) && !a.Skipped(own, 0));
        StoryMsg m = {};
        m.kind = kStEventSkip;
        m.a = b.At(mirror).e.serial;
        m.b = 1;
        bool pass;
        b.Take(m, g_now, &pass);
        PlayValue v;
        CHECK(pass && b.SkipsHere(mirror, false));                          // part 0, behind the leader
        CHECK(b.ValueFor(mirror, 77, &v) == StoryPlay::kNever);
        b.PartDone(mirror);
        CHECK(b.SkipsHere(mirror, false));                                  // part 1, the skipped one
        b.PartDone(mirror);
        CHECK(!b.SkipsHere(mirror, false) && !b.SkipsHere(mirror, true));   // part 2 is shown, and its answers are waited for
        CHECK(b.ValueFor(mirror, 77, &v) == StoryPlay::kWait);
        b.SkipAlone(mirror);                                                // his leader does not answer: he passes this part over alone,
        CHECK(!b.SkipsHere(mirror, false) && b.ValueFor(mirror, 77, &v) == StoryPlay::kNever);  // and waits for nothing more in it
        b.PartDone(mirror);
        CHECK(b.ValueFor(mirror, 77, &v) == StoryPlay::kWait);              // but in the next one he does
        a.PartDone(own);
        a.PartDone(own);
        CHECK(a.Skipped(own, 3));                                           // and a later one is skipped again
        again.clear();
        a.TellRuns(1, [](void*, const StoryMsg& x) { again.push_back(x); }, nullptr);
        CHECK(!again.empty() && again.back().kind == kStEventSkip && again.back().b == 3);
        m.b = 0xFFFFFFFFu;                                                  // no such part
        b.Take(m, g_now, &pass);
        CHECK(!b.SkipsHere(mirror, false));
        m.b = 3;
        b.Take(m, g_now, &pass);
        CHECK(b.SkipsHere(mirror, false));
    }
    // only his own events are told by a caller whose link broke
    Begin();
    CHECK(Trigger(g_sim[0], kScripts[1]));
    Step(20);
    again.clear();
    g_sim[1].play.TellRuns(-1, [](void*, const StoryMsg& x) { again.push_back(x); }, nullptr);
    CHECK(again.empty());
    g_sim[0].play.TellRuns(-1, [](void*, const StoryMsg& x) { again.push_back(x); }, nullptr);
    CHECK(again.size() == 4);
    // he was elsewhere and comes while the leader is still in it: his own start becomes the mirror; once it is over, it is not
    for (int late = 0; late < 2; ++late) {
        Begin();
        g_sim[1].zone = 7;
        CHECK(Trigger(g_sim[0], kScripts[0]));
        Step(late ? 700 : 40);
        CHECK(g_sim[1].shown == 0 && g_sim[1].play.At(0).phase == (late ? StoryPlay::kFree : StoryPlay::kGone));
        g_sim[1].zone = 0;
        CHECK(g_sim[1].play.ShownHere(g_sim[0].play.At(0).e, g_now) == StoryPlay::kNew);
        if (late) continue;
        CHECK(Trigger(g_sim[1], kScripts[0]));
        CHECK(g_sim[1].play.At(0).phase == StoryPlay::kRunning && g_sim[1].play.Mirroring());
        Step(700);
        CHECK(Agree() && g_sim[1].mem.item == 3);
    }
    // the leader waits for a game that is loading
    Begin();
    CHECK(Trigger(g_sim[0], kScripts[1]));
    for (int t = 0; t < 170; ++t) { g_now += 16; }
    CHECK(!g_sim[0].play.Gathered(0, 6, g_now, 4));
    CHECK(g_sim[0].play.Gathered(0, 6, g_now, 0));
    // an event at a place the game does not have
    for (int k = 0; k < 3; ++k) {
        Begin();
        bool on;
        PlayEvent e = {};
        e.who = 0; e.serial = 5; e.dsb = kScripts[1].dsb; e.ev = kScripts[1].ev; e.cls = kScripts[1].cls;
        e.zone[0] = k == 1 ? 0x60 : 1; e.zone[1] = k == 2 ? 8 : 0;
        static std::vector<StoryMsg> said;
        said.clear();
        StoryPlay::TellStart(e, [](void*, const StoryMsg& x) { said.push_back(x); }, nullptr);
        for (const StoryMsg& x : said) g_sim[1].play.Take(x, g_now, &on);
        CHECK(g_sim[1].play.Busy() == (k == 0));
    }
    // a zone begins the same scene three times in three updates: the first is told, a later one is a new event
    Begin();
    {
        PlayEvent e = {};
        e.dsb = kScripts[1].dsb; e.ev = kScripts[1].ev; e.cls = kScripts[1].cls;
        PlayEvent other = e;
        other.ev = (uint16_t)(e.ev + 1);
        StoryPlay& p = g_sim[0].play;
        CHECK(!p.Again(e, g_now));
        p.Started(e, Run(g_sim[0], &kScripts[1]), g_now);
        CHECK(p.Again(e, g_now + 8) && p.Again(e, g_now + 20) && !p.Again(other, g_now + 8) && !p.Again(e, g_now + 1000));
        CHECK(!g_sim[1].play.Again(e, g_now + 8));
        Step(400);
        CHECK(!p.Again(e, g_now));
    }
    {   // an event that comes once does not come twice
        OnceBook b;
        CHECK(!b.Was(271, 5, 1000));
        b.Began(271, 5, 1000);
        CHECK(b.Was(271, 5, 1000) && b.Was(271, 5, 200000) && !b.Was(271, 6, 1000) && !b.Was(270, 5, 1000));
        CHECK(!b.Was(271, 5, 1000 + OnceBook::kKeepMs));
        for (int i = 0; i < OnceBook::kKept - 1; ++i) b.Began(9, (uint16_t)i, 2000 + (uint32_t)i);
        b.Began(9, 5, 2900);     // (again: in its own row, nobody gives way)
        CHECK(b.Was(271, 5, 3000));
        b.Began(271, 5, 4000);   // (again: in its own row, and the newest now)
        b.Began(10, 1, 4001);    // the oldest gives way
        CHECK(b.Was(271, 5, 4002) && b.Was(10, 1, 4002) && !b.Was(9, 0, 4002) && b.Was(9, 1, 4002));
        b.Clear();
        CHECK(!b.Was(271, 5, 4002));
    }
    {   // York falls out of the world
        FallWatch w;
        float at[3] = {5, 100, 7};
        uint32_t t = 1000;
        const auto go = [&](float perUpdate, int updates) {
            int when = -1;
            for (int i = 0; i < updates; ++i) {
                at[1] += perUpdate;
                t += 16;
                if (w.Look(at, t) && when < 0) when = i;
            }
            return when;
        };
        CHECK(go(0, 60) < 0 && w.Good() && w.Good()[1] == 100.f);
        CHECK(go(-0.5f, 40) < 0 && go(0, 60) < 0 && w.Good()[1] == 80.f);   // stairs
        CHECK(go(-0.6f, 300) < 0);                                          // a long slope, 37 units a second
        at[1] = 80;
        CHECK(go(0, 60) < 0 && w.Good()[1] == 80.f);
        at[1] = 10;                                                         // a script puts him lower at once
        CHECK(go(0, 60) < 0 && w.Good()[1] == 10.f);
        at[1] = 80;
        CHECK(go(0, 60) < 0);
        const int fell = go(-3.f, 60);
        CHECK(fell >= 14 && fell <= 26 && w.Good()[1] == 80.f);             // caught, and he goes back to where he stood
        w.Caught();
        at[1] = 80;
        CHECK(go(0, 60) < 0);
        t += 5000;
        at[1] = -500;                                                       // another place, after a gap
        CHECK(go(0, 5) < 0);
        at[1] = 300;                                                        // put higher
        CHECK(go(0, 60) < 0);
        w.Clear();
        CHECK(!w.Good());
    }
    {   // a skip needs everybody who sees the scene
        const uint32_t key = 0x10048u;
        struct Seat { SkipVote v; int me; uint32_t on; bool passed; };
        const auto play = [&](Seat* s, int count, unsigned from, unsigned ms, int presses, unsigned pressAt, uint32_t grace) {
            std::deque<Msg> air;
            for (unsigned t = from; t < from + ms; t += 16) {
                for (int n = 0; n < count; ++n) {
                    if (!s[n].on || s[n].passed) continue;
                    uint8_t others = 0;
                    for (int k = 0; k < count; ++k) if (k != n) others |= (uint8_t)(1u << k);
                    const bool press = (presses >> n & 1) && t >= pressAt && t < pressAt + 16;
                    s[n].passed = s[n].v.Ask(s[n].on, press, others, grace, t);
                    uint32_t k; uint8_t w;
                    if (s[n].v.Tell(t, &k, &w)) for (int to = 0; to < count; ++to) if (to != n) { StoryMsg m = {}; m.who = (uint8_t)n; m.a = w; m.b = k; air.push_back({t + 60, to, m}); }
                }
                while (!air.empty() && (int)(t - air.front().at) >= 0) { s[air.front().to].v.Heard(air.front().m.who, air.front().m.b, air.front().m.a, t); air.pop_front(); }
            }
        };
        for (int count = 1; count <= 4; ++count)
            for (int presses = 0; presses < 1 << count; ++presses) {
                Seat s[4] = {};
                for (int n = 0; n < count; ++n) s[n] = {{}, n, key, false};
                play(s, count, 5000, 6000, presses, 8000, 1500);
                for (int n = 0; n < count; ++n) CHECK(s[n].passed == (presses == (1 << count) - 1));
            }
        {   // the other is elsewhere: not waited for, but not in the first moments, when he may still be on his way here
            Seat s[2] = {{{}, 0, key, false}, {{}, 1, 0, false}};
            play(s, 2, 5000, 1000, 1, 5100, 1500);
            CHECK(!s[0].passed);
            play(s, 2, 6000, 1000, 0, 0, 1500);
            CHECK(s[0].passed);
        }
        {   // two presses far apart are no agreement; within the time a wish holds they are
            Seat a[2] = {{{}, 0, key, false}, {{}, 1, key, false}};
            play(a, 2, 5000, 14000, 1, 7000, 1500);
            play(a, 2, 19000, 1000, 2, 19100, 1500);
            CHECK(!a[0].passed && !a[1].passed);
            Seat b[2] = {{{}, 0, key, false}, {{}, 1, key, false}};
            play(b, 2, 5000, 9000, 1, 7000, 1500);
            play(b, 2, 14000, 1000, 2, 14100, 1500);
            CHECK(b[0].passed && b[1].passed);
        }
        {   // a pass is for this scene alone, and nonsense is no vote
            SkipVote v;
            CHECK(v.Ask(key, true, 0, 1500, 5000));
            CHECK(!v.Ask(key + 1, false, 0, 1500, 5016) && !v.Ask(key, false, 0, 1500, 5032));
            v.Heard(-1, key, 1, 5032); v.Heard(4, key, 1, 5032); v.Heard(1, key, 3, 5032);
            CHECK(!v.Ask(key, true, 2, 1500, 5048));
            bool mine; uint8_t here, agreed;
            CHECK(v.Shown(5050, &mine, &here, &agreed) && mine && !here && !agreed && !v.Shown(6000, &mine, &here, &agreed));
        }
    }
    {   // the button a scene waits for was pressed here first: the leader's word for it is not taken for the next one like it
        Begin();
        PlayEvent e = {};
        e.dsb = kScripts[1].dsb; e.ev = kScripts[1].ev; e.cls = kScripts[1].cls;
        g_sim[0].play.Started(e, 500, g_now);
        g_sim[0].procs.push_back({500, &kScripts[1], 0, 100000, 0});
        Step(20);
        int run = -1;
        for (int i = 0; i < StoryPlay::kRuns; ++i) if (g_sim[1].play.At(i).phase == StoryPlay::kRunning) run = i;
        CHECK(run >= 0);
        PlayValue v = {};
        CHECK(g_sim[1].play.ValueFor(run, 77, &v) == StoryPlay::kWait);
        g_sim[1].play.AnswerAhead(run, 77);
        g_sim[0].play.Decided(g_sim[0].play.Own(500), {77, 0, 1, false});
        Step(20);
        CHECK(g_sim[1].play.ValueFor(run, 77, &v) == StoryPlay::kWait);
        g_sim[0].play.Decided(g_sim[0].play.Own(500), {77, 5, 1, false});
        Step(20);
        CHECK(g_sim[1].play.ValueFor(run, 77, &v) == StoryPlay::kValue && v.result == 5);
    }
    {   // an event waits until everybody is there
        typedef WaitBook W;
        static W::Near place;
        const auto where = [](void*, const PlayEvent&) { return place; };
        PlayEvent e = {}, out = {};
        e.dsb = 300; e.ev = 7; e.pos[0] = 5;
        PlayEvent other = e;
        other.ev = 8;
        W w;
        CHECK(w.Ask(e, true, 1000) && !w.Waits());                         // all are here
        // a zone asks in every update: it begins by itself, never from here
        place = W::kApart;
        uint32_t t = 1000;
        for (int i = 0; i < 200; ++i, t += 16) CHECK(!w.Ask(e, false, t) && !w.Next(where, nullptr, t, &out) && w.Waits());
        place = W::kTogether;
        CHECK(!w.Next(where, nullptr, t, &out));
        CHECK(w.Ask(e, true, t) && !w.Waits());
        // ... and is forgotten when he steps out of it
        for (int i = 0; i < 5; ++i, t += 16) w.Ask(e, false, t);
        CHECK(!w.Next(where, nullptr, t + W::kGoneMs - 100, &out) && w.Waits());
        CHECK(!w.Next(where, nullptr, t + W::kGoneMs + 100, &out) && !w.Waits());
        // a press asks once: begun from here when the others have come, and once only
        t += 10000;
        place = W::kApart;
        CHECK(!w.Ask(e, false, t));
        for (int i = 0; i < 3; ++i) CHECK(!w.Ask(e, false, t += 1000));    // (pressed again and again: still a press)
        for (int i = 0; i < 1000; ++i) CHECK(!w.Next(where, nullptr, t += 16, &out) && w.Waits());
        place = W::kTogether;
        CHECK(w.Next(where, nullptr, t, &out) && out.dsb == 300 && out.ev == 7 && out.pos[0] == 5.f && !w.Next(where, nullptr, t, &out) && !w.Waits());
        // he went away from it; it waited too long
        place = W::kElsewhere;
        w.Ask(e, false, t);
        CHECK(!w.Next(where, nullptr, t, &out) && !w.Waits());
        place = W::kApart;
        w.Ask(e, false, t);
        CHECK(!w.Next(where, nullptr, t + W::kLongMs - 1, &out) && w.Waits() && !w.Next(where, nullptr, t + W::kLongMs + 1, &out) && !w.Waits());
        // not waited for any more (/start), for a short while
        t += 2 * W::kLongMs;
        w.Ask(e, false, t);
        w.Ask(other, false, t);
        w.Force(t);
        CHECK(w.Next(where, nullptr, t, &out) && out.ev == 7 && w.Ask(other, false, t + 100) && !w.Waits());
        CHECK(!w.Ask(e, false, t + W::kForceMs));
        w.Clear();
        CHECK(!w.Waits());
        for (int i = 0; i < 10; ++i) { e.ev = (uint16_t)i; CHECK(!w.Ask(e, false, t + 9000)); }  // more than there is room for
    }
    {   // an event another player has told, or that runs here, is known
        Begin();
        PlayEvent e = {};
        e.dsb = kScripts[1].dsb; e.ev = kScripts[1].ev;
        CHECK(!g_sim[1].play.Knows(e));
        CHECK(Trigger(g_sim[0], kScripts[1]));
        CHECK(g_sim[0].play.Knows(e));
        Step(20);
        CHECK(g_sim[1].play.Knows(e));
        Step(900);
        CHECK(!g_sim[0].play.Knows(e) && !g_sim[1].play.Knows(e));
    }
    // nonsense from the wire
    Begin();
    bool pass;
    StoryMsg m = {};
    for (int k = 16; k < 24; ++k) for (int who = 0; who < 256; who += 51) { m.kind = (uint8_t)k; m.who = (uint8_t)who; m.a = 9; m.b = 0xFFFFFFFFu; m.c = 0x7FC00000u; m.d = 0xFFFFFFFFu; g_sim[0].play.Take(m, g_now, &pass); }
    Step(10);
    CHECK(!g_sim[0].play.Busy() && g_sim[0].procs.empty());
    if (g_failed) { printf("netplay: %d checks failed\n", g_failed); return 1; }
    printf("netplay: all checks passed\n");
    return 0;
}
