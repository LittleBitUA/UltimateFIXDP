// Multiplayer: the co-op story. Every player's game runs the whole story, and this keeps the runs one: what the players have, what
// has happened, the chapter, and the scenes, which begin together and take the same turns. The rules are portable and tested on the
// build host (netstory.h: the state and the channel, netplay.h: the events); here they meet the game.
//
//   the start    the server's player starts a game or loads a save as ever. The others' games are at the title (or anywhere else) and
//                go into the same game: the state comes over the channel, the game's own way of loading a save does the rest.
//   the state    flags, variables, items, money, what was taken from where: compared ten times a second (kShared, kKeyed).
//   the events   a script that shows a scene, changes the place or the chapter is started in every game (70E300 is where all of them
//                begin); answers, buttons in time and dice are the leader's (447B50 runs every command of a script).
//   the places   a story event fetches the others; into a building of the story they follow by themselves.
//
// What goes over the wire are records of four numbers (StoryMsg). A field is named by its place in the tables below, a script by its
// number, and it is looked up in the game's own list of scripts. Nothing is a text, a path or an address.
//
// Only the server saves. The guests' games never write dp.sav (net_save.cpp).
//
// Read in the code of DP.exe 1.01b; NOT yet run in a game with two players.
#include "../base.h"
#include "../sites.h"
#undef near
#include "../netbody.h"
#include "../netplay.h"

namespace ufx {
namespace {
using net::PlayEvent;
using net::PlayValue;
using net::StoryMsg;
using net::StoryPlay;

#define THISCALL __attribute__((thiscall))

enum : u8 {
    kStMode = 32,       // the server plays a story; b = the version of this channel
    kStBegin = 33,      // a = the run, b = area | variant << 8 | room << 16 | mark << 24, c = kind | difficulty << 8 | chapter << 16 | sub-step << 24, d = the picks | episode << 24
    kStBeginAt = 34,    // b c d = where the server's York stands
    kStBeginTo = 35,    // b = his heading, c = the clock (day << 17 | seconds), d = 0
    kStNew = 36,        // a = the run: a new game begins there
    kStChapter = 37,    // b = chapter | sub-step << 8, c = the picks
    kStPage = 38,       // a = serial, b = the message, c = its line, d = the leader
    kStSceneSkip = 39,  // a = serial, b = which scene or film, d = the leader
    kStReady = 40,      // a = the run: everything about its beginning has been told
    kStRun = 41,        // a caller: a = the run he is in, 0 = none; b = bit 0 he plays in it now, bit 1 he stays at his title, bit 2 only news, he lacks nothing
    kStKeysBegin = 42,  // the lists of keys follow, from nothing
    kStSkipVote = 58,   // a = net::SkipVote::Wish, b = the scene (SkipVote's key): said by everybody who sees it, all the time it is on
    kStText = 59,       // a = the message, b = its line | open << 16, c = area | variant << 8 | room << 16: what this player reads by himself
    kStGot = 60,        // a = the item, b = how many: the game has just shown this player that he got it
    kStTitle = 61,      // the server's main menu: a = its state, b = its cursor | the difficulty's cursor << 8
    kStPress = 62,      // a = serial, b = the command's mark, c = the buttons, d = the leader: who does not lead pressed what the scene waits for
    kStMark = 63,       // the F7 mark: a = on | area << 1 | floor << 8, b = x, c = (short)y | (its object + 1) << 16, d = z
    kStWait = 64,       // an event waits here for the others: a = 1, or 0 = no more; b = area | variant << 8 | room << 16, c d = where (x, z)
    kStThingDone = 55,  // a = the thing's number, b = area | variant << 8 | what was done << 16 (a door: the side it is opened from | pushed << 8)
    kStDrop = 57,       // something fell to the ground, or was picked up from it (net::PackDrop)
    kStBlow = 52,       // a caller without a world of its own (tools/netbot.cpp) has struck with what it holds, there where its figure stands
};
constexpr u32 kChannelVersion = 7;

constexpr u32 kAreaOff = 0x834FE0;  // area; +4 variant, +8 room, +18h mark
constexpr u32 kRecordTo = 0x834FF8;

// ---- the shared fields: offsets from CGame, bounds (docs/technical/11). Everything a script or the player changes for good.
const net::StoryField kShared[] = {
    {0x8C5F0, 4, net::kFieldAddFloat, 1, 0, 99999, 0},       // money
    {0x8C5E0, 4, net::kFieldBits, 1, 0, 0, 0},               // the car's parts, and three bits of the scripts
    {0x8CA10, 1, net::kFieldSet, 1, -128, 127, 0},
    {0x8CA14, 1, net::kFieldSet, 200, 0, 255, 0},            // side stories: two counters, the chapters they were taken and done in
    {0x8CADC, 4, net::kFieldSet, 199, -2147483647 - 1, 2147483647, 0},  // the scripts' variables
    // the story's flags; 4732..4859 are rebuilt at every change of the place and stay each game's own
    {0x8CDF8, 1, net::kFieldBits, 591, 0, 0, 0},
    {0x8CDF8 + 591, 1, net::kFieldBits, 1, 0x0F, 0, 0},
    {0x8CDF8 + 607, 1, net::kFieldBits, 1, 0xF0, 0, 0},
    {0x8CDF8 + 608, 1, net::kFieldBits, 166, 0, 0, 0},
    {0x97698, 4, net::kFieldAdd, 379, 0, 999, 0},            // items: sent to the box, in the box, carried
    {0x97C84, 4, net::kFieldAdd, 379, 0, 999, 0},
    {0x98270, 4, net::kFieldAdd, 379, 0, 999, 0},
    {0x98F5C, 4, net::kFieldBits, 12, 0, 0, 0},              // ever had
    {0xCD368, 4, net::kFieldBytes, 128, 0, 59, 0},           // when the destinations are open
    {0xCD568, 4, net::kFieldBytes, 416, 0, 59, 0},
    {0xCDD74, 4, net::kFieldFloat, 2, 0, 100000, 0},
    {0xCED80, 4, net::kFieldBits, 1024, 0, 0, 0},            // messages read
    {0xCFD90, 4, net::kFieldBits, 32, 0, 0, 0},              // goods seen in the shops
    {0xCFF1C, 4, net::kFieldBits, 4, 0, 0, 0},               // the cards
    {0xCEB04, 1, net::kFieldBits, 1, 0x01, 0, 0},            // darts: the rules have been told (bit 7, a game is on, is each game's own), the names and the points of the list
    {0xCEB08, 4, net::kFieldSet, 3, 0, 0xFFFF, 0},
    {0xCEB14, 2, net::kFieldSet, 4, 0, 32767, 0},
    {0xCED51, 1, net::kFieldSet, 1, -128, 127, 0},           // the chapter in which the goods sold once a chapter were bought last
    {0xCFF2C, 4, net::kFieldSet, 2, 0, 10, 0},
    {0xD00A4, 4, net::kFieldFloat, 1072, 0, 100, 0},         // how worn the weapons are: carried, in the box
    {0xD1164, 4, net::kFieldFloat, 1072, 0, 100, 0},
};
constexpr u32 kCarriedOff = 0x98270, kCarriedAsideOff = 0x9885C;
// what was taken from where, doors, switches, events that were
const net::StoryList kKeyed[] = {
    {0xCAC68, 256, 8, 2, 0}, {0xCB468, 512, 4, 2, 0}, {0xCBC68, 64, 4, 2, 0},  {0xCBD68, 256, 8, 2, 0}, {0xCCD68, 128, 8, 2, 0},
    {0xCDDF0, 512, 4, 0, 0}, {0xCE5F8, 128, 4, 0, 0}, {0x8C610, 512, 2, 0, 0xFFFF},
};
constexpr u32 kBlockEnd = 0xD2300;

net::StoryState g_state;
net::StoryLists g_lists;
net::StoryObjects g_objects;
net::StoryLastWord g_lastWord;  // (the server)
net::StoryDrops g_drops;
constexpr u32 kObjectsOff = 0x9DC68;
StoryPlay g_play;
u8* g_block = nullptr;       // a caller's copy of the state object while his own game is somewhere else

bool g_hooks = false;
bool g_wanted = false;       // this game's server is a co-op one
bool g_on = false;           // a story is played in this session
bool g_bound = false;
bool g_live = false;         // this game is in the shared story now
u16 g_run = 0;               // the run of the story: goes up with every load
u16 g_myRun = 0;             // (a caller) the run his game is in
int g_kind = 0;              // of g_run: 0 = a new game, 1 = a save
bool g_launchNew = false;
bool g_haveBegin = false, g_haveAll = false;
struct Begin {
    u16 run;
    u8 zone[4];
    u8 difficulty, chapter, sub, episode, picks[3];
    float pos[3], yaw;
    u32 clock;
} g_begin;
u8 g_chapter = 0, g_sub = 0, g_picks[3];     // the story's
u8 g_chapterHere = 0, g_subHere = 0;         // what this game had when it was last looked at
bool g_modeTold[net::kMaxPlayers];
u8 g_need[net::kMaxPlayers];                 // what the server has to tell a caller: 1 = the state, 2 = the beginning too
u16 g_runOf[net::kMaxPlayers];
DWORD g_liveOf[net::kMaxPlayers];            // (the server) since when a caller plays in the run, 0 = he does not yet
bool g_awayOf[net::kMaxPlayers];
DWORD g_beganAt[net::kMaxPlayers];           // when a caller was told the beginning
DWORD g_toldAt[net::kMaxPlayers];            // when he was told the state or what runs, for the last time
bool g_wantsRuns[net::kMaxPlayers];
DWORD g_readyAt = 0;                         // (a caller) when the server had told everything
u16 g_goingNew = 0;                          // (a caller) the title launches this run as a new game
DWORD g_setOut[net::kMaxPlayers];            // when a caller said that his game goes into the run
DWORD g_runAt = 0;                           // (the server) when the run began
u32 g_oldPlayer = 0;                         // York's handle then: until it changes the game is still the one before the load
bool g_seenOut = false;
int g_enter[4];                              // the scripts of places just entered (event 30001), by their numbers in this game
int g_enterAt = 0;
DWORD g_enterSince = 0;                      // one of them waits since then for the shared story
struct First { int id; u16 dsb, ev, actor; u32 a, flags; } g_first;  // (the server) the event the game runs at once in a loaded place
u8 g_storedBack = 0;                         // (the server) the game's own next event was put aside for a pull: 1 = on the way, 2 = arrived
bool g_dirtyItems = false, g_dirtyMap = false;
StoryMsg g_keysHeld[2600];   // (all of the lists at once, and their two marks)
int g_keysCount = 0;
bool g_keysLost = false, g_retelling = false;
int g_inScripts = 0;         // depth: the scripts' step runs
int g_nowProcess = -1;       // whose command runs
struct Child { int id, root; } g_child[16];
int g_childAt = 0;
int g_partWas[StoryPlay::kRuns];  // the parts of the runs as this update began
DWORD g_lastLook = 0, g_lastAudit = 0, g_liveAt = 0, g_wantLaunchAt = 0;
bool g_mirrorStart = false;
bool g_going = false;  // the title launches the server's game: from here there is no way back to a save of his own
bool g_left = false, g_away = false;  // left for the shared game; a guest at his title by his own choice
int g_said = 0;

bool Say() { return g_said < 400 && ++g_said; }

// ---- the game
u8* Game() { return *(u8* volatile*)(uintptr_t)kGameManagerPtrVa; }
u8* Ev() { return *(u8* volatile*)(uintptr_t)0xBD9E58; }
u8* Core() { return *(u8* volatile*)(uintptr_t)0xBD9FE8; }
u8* Player() {
    void* table = *(void* volatile*)(uintptr_t)0xBD7670;
    const u32 handle = *(volatile u32*)(uintptr_t)0x8A9BA4;
    if (!table || handle == 0xFFFFFFFFu) return nullptr;
    return ((u8*(THISCALL*)(void*, u32))(uintptr_t)0x6C5FD0)(table, handle);
}
u8* Process(int id) { return Core() ? ((u8*(THISCALL*)(void*, int))(uintptr_t)0x70E9A0)(Core(), id) : nullptr; }
u32 Zone(int i) { return *(volatile u32*)(Game() + kAreaOff + 4 * i); }
bool InPlay() { return Game() && Ev() && Core() && *(volatile int*)(uintptr_t)kGameplayModeVa == 3 && Player(); }
bool FreePlay() {
    return InPlay() && !(*(volatile u32*)(Ev() + 0x44) & 0x40000u) && *(volatile u32*)(Ev() + 0x34) == 0 && *(volatile int*)(uintptr_t)kEventModeVa >= 0 &&
           *(volatile int*)(uintptr_t)0x8A721C >= 0 && *(volatile int*)(uintptr_t)0x8C4C14 >= 0 && *(volatile u32*)(uintptr_t)0x1470F24 == 0;
}
bool Seated(const u8* p) {
    const u32 st = *(volatile const u32*)(p + 0x654);
    return st == 0x87 || st == 0x88 || st == 0x38;
}
u8 OthersMask() {
    bool heard[net::kMaxPlayers];
    NetHeard(heard);
    u8 m = 0;
    for (int n = 0; n < net::kMaxPlayers; ++n)
        if (heard[n] && n != NetMyNumber() && (NetMode() != kNetHost || g_runOf[n] == g_run)) m |= (u8)(1u << n);
    return m;
}
bool Server() { return NetMode() == kNetHost; }
// (The server) the callers whose games come into this run just now: they were told of it and do not play in it yet, or have only
// just said so and are being told what runs.
u8 LoadingMask() {
    const DWORD now = GetTickCount();
    if (!Server()) return !g_haveAll || now - g_readyAt < 3000 ? 1 : 0;  // (a caller may be in the new game before the server is)
    u8 m = 0;
    for (int n = 1; n < net::kMaxPlayers; ++n) {
        if (!g_modeTold[n] || g_awayOf[n]) continue;
        const bool coming = g_runOf[n] == g_run ? (g_liveOf[n] ? now - g_liveOf[n] < 3000 : now - g_setOut[n] < 60000)
                                                  : g_kind == 0 ? now - g_runAt < 20000 : g_beganAt[n] && now - g_beganAt[n] < 25000;
        if (coming) m |= (u8)(1u << n);
    }
    return m;
}

// ---- to the others
void Tell(void*, const StoryMsg& m) {
    StoryMsg out = m;
    out.who = (u8)(NetMyNumber() < 0 ? 0 : NetMyNumber());
    NetStoryTell(-1, out);
}
struct To { int n; };
void TellOne(void* ctx, const StoryMsg& m) { NetStoryTell(((To*)ctx)->n, m); }
void Send(u8 kind, u16 a, u32 b, u32 c, u32 d, int to = -1) {
    StoryMsg m = {};
    m.kind = kind;
    m.who = (u8)(NetMyNumber() < 0 ? 0 : NetMyNumber());
    m.a = a;
    m.b = b;
    m.c = c;
    m.d = d;
    NetStoryTell(to, m);
}

void RunTell(bool news) { Send(kStRun, g_myRun, (g_live ? 1u : 0u) | (g_away ? 2u : 0u) | (news ? 4u : 0u), 0, 0); }
// The link broke and is there again: what was on its way is lost.
void RunAgain() {
    if (g_bound) g_lists.Unsent();
    RunTell(false);
    if (g_bound && g_live) g_play.TellRuns(-1, Tell, nullptr);
}

void Wrote(void*, int cell, u32 was, u32 now) {
    const u32 off = g_state.FieldOf(cell).offset;
    if (off == 0x98270 || off == 0x97C84 || off == 0x97698 || off == 0xD00A4 || off == 0xD1164) g_dirtyItems = true;
    if (off >= 0x8CDF8 && off < 0x8D0FE) g_dirtyMap = true;
    if (off == 0xCFF1C || off == 0xCD368 || off == 0xCD568) g_dirtyMap = true;
    if (off == 0x98270 && now > was && Say()) Log("story: item %d came (%u -> %u)", g_state.IndexOf(cell), was, now);
}

// ---- which scripts are for everybody: read from the script itself, as it lies in the game's memory
struct Desc {
    u16 grp, dsb, ev, z6;
    u32 z8;
    const char *section, *event;
    u16 actor, z16;
};
static_assert(sizeof(Desc) == 24, "the game's start record");
const u16* Record(const Desc& d, const u8** code) {
    *code = nullptr;
    return ((const u16*(THISCALL*)(void*, const Desc*, const u8**))(uintptr_t)0x70ED70)(Core(), &d, code);
}
struct Known { u16 dsb, ev; u8 cls; bool on; } g_known[128];
int g_knownAt = 0;
struct Seen { u16 dsb, ev; } g_seen[48];
int g_seenCount = 0;
struct Marks { bool mode, scene, text, area, chapter; };

void Scan(u16 grp, u16 dsb, u16 ev, int depth, Marks* f) {
    if (g_seenCount >= 48) return;
    for (int i = 0; i < g_seenCount; ++i)
        if (g_seen[i].dsb == dsb && g_seen[i].ev == ev) return;
    g_seen[g_seenCount++] = {dsb, ev};
    Desc d = {};
    d.grp = grp;
    d.dsb = dsb;
    d.ev = ev;
    const u8* p = nullptr;
    if (!Record(d, &p) || !p || IsBadReadPtr(p, 8)) return;
    const u8* blockEnd = p;  // (blocks lie inside one another; the end of the outermost is enough to know that an End is a real one)
    for (int i = 0; i < 6000; ++i) {
        if (IsBadReadPtr(p, 16)) return;
        const u16 blk = *(const u16*)p, len = *(const u16*)(p + 2);
        const u8 op = p[4], fl = p[6];
        const u16* a = (const u16*)(p + 8);
        const bool inside = p < blockEnd;
        if (len > 1024) return;
        if (op == 0x85 && len >= 2 && a[0]) f->mode = true;
        else if (op == 0x8F && len >= 2 && (a[0] == 1000 || a[0] == 1001 || a[0] == 1002)) f->scene = true;
        else if (op == 0x80) f->text = true;
        else if (op == 0x9F) f->area = true;
        else if (op == 0xB1) f->chapter = true;
        else if (op == 0x0B && len >= 8 && depth < 4) Scan(a[1], a[2], a[3], depth + 1, f);
        p += 8 + len;
        if ((fl & 1) && p + blk > blockEnd) blockEnd = p + blk;
        if (op == 1 && !inside && !(fl & 1)) return;
    }
}
u8 ClassOf(u16 grp, u16 dsb, u16 ev) {
    for (const Known& k : g_known)
        if (k.on && k.dsb == dsb && k.ev == ev) return k.cls;
    Marks f = {};
    g_seenCount = 0;
    Scan(grp, dsb, ev, 0, &f);
    u8 cls = 0;
    // A plain door changes the place and says nothing: everybody walks through doors for himself.
    if (f.mode || f.scene) cls |= net::kPlayScene;
    if (f.scene || f.chapter || (f.area && f.mode && f.text)) cls |= net::kPlayStory;
    g_known[g_knownAt] = {dsb, ev, cls, true};
    g_knownAt = (g_knownAt + 1) % 128;
    return cls;
}
net::OnceBook g_once;
// Does the script begin with "only once" (05)? What may stand before it does nothing one can see (A0, C6, 87).
bool OnlyOnce(const u8* p) {
    for (int i = 0; p && i < 6; ++i) {
        if (IsBadReadPtr(p, 16)) return false;
        const u8 op = p[4];
        if (op == 0x05) return true;
        if (op != 0xA0 && op != 0xC6 && op != 0x87) return false;
        p += 8 + *(const u16*)(p + 2);
    }
    return false;
}
bool NobodyElses(u16 dsb, u16 ev, u32 flags) {
    if (ev >= 30000 || (flags & 0x20000000u)) return true;  // the set-up of a place; shopping
    switch (dsb) {
    case 3: case 0x23C: case 0x6A: case 0x87: case 0x67: case 0x86: case 0x68: case 0x55: case 0x14D: return true;
    case 0x0E: return ev != 6 && ev != 0x37;
    default: return false;
    }
}

int RootOf(int id) {
    for (const Child& c : g_child)
        if (c.id == id && id > 0) return c.root;
    return id;
}
// Does the game pass over this run now (70F640: the process's state +10h is 1)? A skip goes to the next command 11h with 1, "all is
// done", which marks the process with bit 1, and ends in the update after it (722B70). What follows is a new part of the event: it
// is shown again and may be skipped again. `moved` = such a command has come in this very update. The state is on the process the
// event shows, which may be a child of the run's.
bool Passes(const u8* p, bool moved) { return p && *(volatile const int*)(p + 0x10) == 1 && (moved || !(*(volatile const u32*)(p + 4) & 1u)); }
bool PassedOver(int root, bool moved) {
    const u8* p = Process(root);
    if (Passes(p, moved)) return true;
    const u8* ev = Ev();
    if (!ev) return false;
    const int id = *(volatile const int*)(ev + (*(volatile const u32*)(ev + 4) & 0x40000000u ? 0x88 : 0x84));
    if (id <= 0 || id == root || RootOf(id) != root) return false;
    return Passes(Process(id), moved);
}
int MirrorScene() {  // the run of another player's scene that is on this screen, -1 = none
    for (int i = 0; i < StoryPlay::kRuns; ++i)
        if (g_play.At(i).phase == StoryPlay::kRunning && (g_play.At(i).e.cls & net::kPlayScene)) return i;
    return -1;
}
int OwnScene() {
    for (int i = 0; i < StoryPlay::kRuns; ++i)
        if (g_play.At(i).phase == StoryPlay::kOwn && (g_play.At(i).e.cls & net::kPlayScene)) return i;
    return -1;
}

// ---- starts the game asks for once and never again: what follows an enemy's death (49973B, 4997A7: flags 10000h) or a boss
// (4C2231, 4C8730, 4C87C4: 20000h). Put off for another player's scene, they are begun when it is over.
struct Reads { DWORD at; u16 id; u32 line, zone; } g_reads[net::kMaxPlayers];  // what the others read by themselves now
struct Got { int id, count; bool screen; } g_got[8];                             // what the others got, to be shown here
int g_gotCount = 0;
struct Later { bool on; u16 dsb, ev, actor; u32 a, flags, area, variant; DWORD since; } g_later[4];
void LaterAdd(const PlayEvent& e, DWORD now) {
    if (!(e.flags & 0x30000u) || (e.cls & net::kPlayTalk) || !g_play.PutsOff(e)) return;
    Later* free = nullptr;
    for (Later& l : g_later) {
        if (l.on && l.dsb == e.dsb && l.ev == e.ev) return;
        if (!l.on && !free) free = &l;
    }
    if (!free) return;
    *free = {true, e.dsb, e.ev, e.actor, e.a, e.flags, e.zone[0], e.zone[1], now};
    if (Say()) Log("story: script %u event %u waits until the scene is over", e.dsb, e.ev);
}
void LaterStep(DWORD now) {
    for (Later& l : g_later) {
        if (!l.on) continue;
        if (l.area != Zone(0) || l.variant != Zone(1) || now - l.since > 600000) { l.on = false; continue; }
        if (g_play.ScenePending() || !FreePlay()) continue;
        l.on = false;
        Desc d = {};
        d.dsb = l.dsb;
        d.ev = l.ev;
        d.actor = l.actor;
        const u8* code = nullptr;
        if (!Record(d, &code) || !code) continue;
        ((int(THISCALL*)(void*, const Desc*, u32, u32))(uintptr_t)0x70E300)(Core(), &d, l.a, l.flags);  // (through StartHook: the others see it)
        return;
    }
}

u32 Root(u32 v) {  // the whole part of a square root
    u32 r = 0;
    for (u32 bit = 1u << 15; bit; bit >>= 1)
        if ((unsigned long long)(r + bit) * (r + bit) <= v) r += bit;
    return r;
}
// ---- an event of the story waits until everybody has come to it (the user's decision of 2026-12-26: nobody is carried there)
net::WaitBook g_wait;
struct WaitsFor { DWORD at; u32 zone; float x, z; } g_waits[net::kMaxPlayers];  // who of the others waits, and where
DWORD g_waitSaid = 0;
bool g_waitStart = false;   // the start that comes now has waited already
bool g_waitLent = false;    // the waypoint shows where another player waits
void TalkFields(const PlayEvent& e) {  // what the talk's start leaves for its script (440140)
    u8* ev = Ev();
    *(volatile u32*)(ev + 0x44) |= 0x10u;
    *(volatile u16*)(ev + 0x52) = e.line;
    for (int i = 0; i < 4; ++i) *(volatile u16*)(ev + 0x307C + 2 * i) = e.talk[i];
    *(volatile u16*)(ev + 0x3086) = e.talk[4];
    *(volatile u16*)(ev + 0x3088) = e.talk[5];
    *(volatile u16*)(ev + 0x3084) = 0;
    *(volatile u16*)(ev + 0x308A) = 0;
}
// Who begins it is told by the flags: 2000h a zone (433550), 1000h a press at a thing or a person (4471A0), 10000000h a talk (440140),
// 200000h the partner's (43C7E0). A death, the end of a boss, an hour of the day and what the game's code begins do not wait.
bool WaitsForAll(const PlayEvent& e) {
    constexpr u32 kZone = 0x2000, kBegun = kZone | 0x1000u | 0x10000000u | 0x200000u;
    if (!(e.flags & kBegun) || (e.flags & 0x3C000u)) return false;
    return (e.cls & net::kPlayStory) || ((e.cls & net::kPlayScene) && (e.flags & kZone) && e.zone[1]);
}
// Is everybody at the place of `e`? Ten units are a metre.
int AwayFrom(const PlayEvent& e) {  // the number of a player who is not, -1 = all are there
    static DWORD unheard[net::kMaxPlayers];
    const u8 others = OthersMask();
    const float reach = e.zone[0] == 0 ? 90.f : 60.f;
    const DWORD now = GetTickCount();
    for (int n = 0; n < net::kMaxPlayers; ++n) {
        if (!(others >> n & 1)) { unheard[n] = 0; continue; }
        NetPeerState s;
        if (!NetCoopPlayer(n, &s)) {  // he is loading; or he sits at his main menu, and is not waited for
            if (!unheard[n]) unheard[n] = StampNow();
            if (now - unheard[n] < 20000) return n;
            continue;
        }
        unheard[n] = 0;
        const float* at = s.inCar ? s.carPos : s.pos;
        const float x = at[0] - e.pos[0], y = at[1] - e.pos[1], z = at[2] - e.pos[2];
        if (s.zone[0] != e.zone[0] || s.zone[1] != e.zone[1] || y > 30.f || y < -30.f || !(x * x + z * z < reach * reach)) return n;
    }
    return -1;
}
net::WaitBook::Near WaitNear(void*, const PlayEvent& e) {
    const u8* p = Player();
    if (!p || Zone(0) != e.zone[0] || Zone(1) != e.zone[1]) return net::WaitBook::kElsewhere;
    const float x = *(volatile const float*)(p + 0x58) - e.pos[0], z = *(volatile const float*)(p + 0x60) - e.pos[2];
    if (!(x * x + z * z < 40.f * 40.f)) return net::WaitBook::kElsewhere;
    return AwayFrom(e) < 0 ? net::WaitBook::kTogether : net::WaitBook::kApart;
}
void WaitTell(const PlayEvent* e) {
    if (e) Send(kStWait, 1, (e->zone[0] & 0xFFu) | (e->zone[1] & 0xFFu) << 8 | (e->zone[2] & 0xFFu) << 16, net::StoryBits(e->pos[0]), net::StoryBits(e->pos[2]));
    else Send(kStWait, 0, 0, 0, 0);
}
void WaitStep(DWORD now) {
    PlayEvent e;
    if (FreePlay() && !g_play.ScenePending() && g_wait.Next(WaitNear, nullptr, now, &e)) {
        Desc d = {};
        d.dsb = e.dsb;
        d.ev = e.ev;
        d.actor = e.actor;
        const u8* code = nullptr;
        if (Record(d, &code) && code) {
            if (e.cls & net::kPlayTalk) TalkFields(e);
            g_waitStart = true;
            const int id = ((int(THISCALL*)(void*, const Desc*, u32, u32))(uintptr_t)0x70E300)(Core(), &d, e.a, e.flags);  // (through StartHook: the others see it)
            g_waitStart = false;
            const u8* proc = id > 0 && (e.flags & 0x2000u) ? Process(id) : nullptr;
            if (proc && (proc[4] & 0x40u)) *(volatile u32*)(Ev() + 0x44) |= 8u;  // (433550)
            if (Say()) Log("story: script %u event %u has waited for the others and begins: %d", e.dsb, e.ev, id);
        }
    }
    const PlayEvent* w = g_wait.Waits();
    if (w && (!g_waitSaid || now - g_waitSaid >= 1000)) {
        if (!g_waitSaid) {
            const int n = AwayFrom(*w);
            wchar_t uk[160], en[160];
            wsprintfW(uk, L"Вона почнеться, коли підійде %s. Почати зараз: /start у чаті.", n >= 0 ? NetNickOf(n) : L"інший гравець");
            wsprintfW(en, L"It begins when %s comes. To begin it now: /start in the chat.", n >= 0 ? NetNickOf(n) : L"the other player");
            ShowNotice(L"Подія чекає", L"The event waits", uk, en, 6);
            if (Say()) Log("story: script %u event %u (class %u, flags %X) waits until everybody is here", w->dsb, w->ev, w->cls, w->flags);
        }
        g_waitSaid = (now ? now : 1u);
        WaitTell(w);
    } else if (!w && g_waitSaid) {
        g_waitSaid = 0;
        WaitTell(nullptr);
    }
    // where another player waits is shown with the waypoint, while York is in the same open country
    const WaitsFor* at = nullptr;
    for (WaitsFor& x : g_waits) {
        if (x.at && now - x.at > 4000) x.at = 0;
        if (x.at && !at && !w && !(x.zone & 0xFFFFu) && !Zone(0) && !Zone(1)) at = &x;
    }
    if (at) {
        const float place[3] = {at->x, 0.f, at->z};
        WaypointLend(place);
        g_waitLent = true;
    } else if (g_waitLent) {
        WaypointLend(nullptr);
        g_waitLent = false;
    }
}
void WaitClear() {
    g_wait.Clear();
    g_waitSaid = 0;
    for (WaitsFor& x : g_waits) x.at = 0;
    if (g_waitLent) WaypointLend(nullptr);
    g_waitLent = false;
}

// ---- pages and skips of the leader
struct Page { bool on; u16 serial; u8 who; u32 id, line; } g_page[24], g_filmSkip[8];
net::SkipVote g_vote;
struct Press { DWORD at; u16 serial; u32 mark, buttons; } g_press;  // (this game leads: another player pressed the scene's button)
DWORD g_steppedAt = 0;  // when the channel was read last
DWORD g_skipPressed = 0;
int g_pageAt = 0, g_filmAt = 0;
u32 g_turning[2];       // the page this window is being turned from
bool g_turnOn = false;
u32 g_pageTold[2];

// ---- the rooms
// A building is made of rooms with a model and a ground of their own (UPDATA/BG/<area>/<variant>/<room>), and only those near York are in
// memory: his door loads the one he comes into, and boxes on the floor load and drop the next ones (5026B0, kind 6). The third number of
// a place is the room. York put into a room that is not there falls out of the map. So the room is asked for first, the way those boxes
// do it (5DF5B0), and he is put there when its ground (+274h of its object) has come.
bool RoomHere(u32 room) {
    if (room >= 0x40 || (*(volatile u32*)(Game() + 0x8C5EC) & 2u)) return true;  // (open country is made of cells and follows the camera)
    const u8* r = *(const u8* volatile*)(uintptr_t)(0x1437688 + 4 * room);
    return r && *(const void* volatile*)(r + 0x274);
}
bool RoomFor(u32 room, const char* why) {
    static DWORD asked[0x40], first[0x40];
    static u32 place = 0xFFFFFFFFu;
    if (RoomHere(room)) return true;
    const DWORD now = GetTickCount();
    const u32 here = Zone(0) << 8 | Zone(1);
    if (here != place) {
        place = here;
        for (int i = 0; i < 0x40; ++i) asked[i] = first[i] = 0;
    }
    if (!first[room]) first[room] = (now ? now : 1u);
    if (now - first[room] > 6000) return true;  // (some have no model of their own: nothing more will come)
    if (asked[room] && now - asked[room] < 4000) return false;
    asked[room] = (now ? now : 1u);
    ((void(THISCALL*)(void*, int))(uintptr_t)0x5DF5B0)((void*)(uintptr_t)0x13936F0, (int)room);
    if (Say()) Log("story: room %u of place %u %u is not in memory, it is loaded: %s", room, Zone(0), Zone(1), why);
    return false;
}

// York is about to be put somewhere else in the same place: the picture goes dark, he is put, and it comes back.
struct { DWORD at, until; u8 who; } g_veil;
constexpr DWORD kDarkMs = 250;
bool Dark(int who, DWORD now) {  // asked in every update while he is to go; true = dark enough
    if (!g_veil.at || (int)(now - g_veil.until) > 0) g_veil.at = (now ? now : 1u);
    g_veil.until = now + 300;
    g_veil.who = (u8)who;
    return now - g_veil.at >= kDarkMs;
}

// ---- going to where the story is
volatile bool g_pull = false;
u8 g_pullZone[4];
float g_pullPos[3], g_pullYaw = 0.f;
DWORD g_pullAsked = 0, g_pulledAt = 0;
// The game's table of levels (two for each area, FFFFh = none): it waits for ever for the files of one that is not there.
bool LevelIs(u32 area, u32 variant) { return area < 0x60 && variant < 2 && *(const volatile u16*)(uintptr_t)(0x8BF3D0 + (area * 2 + variant) * 2) != 0xFFFF; }
void PullTo(const u32 zone[3], const float pos[3], float yaw, const char* why) {
    if (!LevelIs(zone[0], zone[1])) return;
    if (g_pull || (g_pulledAt && GetTickCount() - g_pulledAt < 8000)) return;
    g_pull = true;
    g_pullAsked = GetTickCount();
    for (int i = 0; i < 3; ++i) {
        g_pullZone[i] = (u8)(zone[i] < 0x60 ? zone[i] : 0);
        g_pullPos[i] = pos[i];
    }
    g_pullZone[3] = 0;
    g_pullYaw = yaw;
    if (Say()) Log("story: York goes to place %u %u %u: %s", zone[0], zone[1], zone[2], why);
}
void PutPlace(u8* g, const u8 zone[4], const float pos[3], float yaw) {  // into the record of the game's last place
    g[0x99040] = zone[1];
    g[0x99041] = zone[0];
    g[0x99042] = zone[2];
    g[0x99043] = zone[3];
    float* p = (float*)(g + 0x99048);
    for (int i = 0; i < 3; ++i) p[i] = pos[i];
    p[3] = 1.f;
    float* r = (float*)(g + 0x99058);
    r[0] = r[2] = r[3] = 0.f;
    r[1] = yaw;
    // The rooms that were in memory there (451450 writes them, 5D2100 loads by them). They were the ones of York's own last place, and the
    // room he came into was often not among them: he fell out of the map. Its own room, as with a door; the boxes load the next ones.
    *(u32*)(g + 0x99068) = zone[2] < 0x40 ? 1u << (zone[2] & 31) : 0u;
}
void PullStep() {
    if (!g_pull) return;
    if (GetTickCount() - g_pullAsked > 40000) {
        g_pull = false;
        if (Say()) Log("story: York could not go there, the game was busy");
        return;
    }
    u8* player = Player();
    if (!FreePlay() || Seated(player) || *(volatile u32*)(player + 0x654) == 0x40 || (*(volatile u32*)(uintptr_t)kActionGateVa & 0x268u)) return;
    g_pull = false;
    g_pulledAt = StampNow();
    u8* g = Game();
    NetLevelGoes("York goes to where the story is");
    // the game's own "again" after a Game Over (61B370..61B5D9) without its counters: the record's place, loaded anew
    PutPlace(g, g_pullZone, g_pullPos, g_pullYaw);
    *(volatile u32*)(g + 0x8C5EC) |= 0x80000000u;
    // An arrival like any other: the place's own script runs (as at 61B51F), and not the event the game keeps for its next start (446AF0).
    u8* ev = Ev();
    ev[0x28] = 0;
    ev[0x29] = 1;
    ev[0x2A] = 0;
    if (*(volatile u32*)(g + 0x8C5EC) & 0x1000000u) {
        *(volatile u32*)(g + 0x8C5EC) &= ~0x1000000u;
        if (Server()) g_storedBack = 1;  // (his next save needs it)
    }
    *(volatile u8*)(uintptr_t)0x1393A1A = 1;
    typedef void(THISCALL * GoToFn)(void* task, u32 area, u32 variant, u32 entry, u32 mode, u32 force);
    ((GoToFn)(uintptr_t)0x5DF190)((void*)(uintptr_t)0x13936F0, g_pullZone[0], g_pullZone[1], 0, *(volatile u32*)(g + kRecordTo), 1);
    *(volatile u32*)(g + 0x8C5EC) |= 0x40000u;
}

// The others are in a building of the story: York follows them in. Only when they enter it; whoever leaves again is let be.
void FollowStep() {
    static u32 was[net::kMaxPlayers][2];
    static DWORD since[net::kMaxPlayers];
    if (!FreePlay()) return;
    const DWORD now = GetTickCount();
    for (int n = 0; n < net::kMaxPlayers; ++n) {
        NetPeerState s;
        if (n == NetMyNumber() || !NetCoopPlayer(n, &s)) continue;
        if (s.zone[0] != was[n][0] || s.zone[1] != was[n][1]) {
            was[n][0] = s.zone[0];
            was[n][1] = s.zone[1];
            since[n] = s.zone[1] && !s.paused ? (now ? now : 1u) : 0;
        }
        if (!since[n]) continue;
        if ((Zone(0) == s.zone[0] && Zone(1) == s.zone[1]) || now - since[n] > 90000) {
            since[n] = 0;
            continue;
        }
        if (now - since[n] < 20000 || g_play.Busy() || g_pull) continue;
        if (Zone(1) && NetMyNumber() < n) continue;  // both are in the story's places: the higher number comes to the lower
        PullTo(s.zone, s.pos, s.yaw, "another player went into a building of the story");
        if (g_pull) since[n] = 0;  // (refused right after another way: asked again)
        return;
    }
}

// ---- the events' game (StoryPlay::Game)
float Far2(const PlayEvent& e) {
    const u8* p = Player();
    if (!p) return 1.0e12f;
    const float x = *(volatile const float*)(p + 0x58) - e.pos[0], z = *(volatile const float*)(p + 0x60) - e.pos[2];
    return x * x + z * z;
}
int Wish(void*, const PlayEvent& e) {
    if (g_once.Was(e.dsb, e.ev, GetTickCount())) {
        if (Say()) Log("story: script %u event %u of player %u has been here already, only its state is taken", e.dsb, e.ev, e.who);
        return 0;
    }
    if (e.cls & net::kPlayStory) return 1;
    if (!InPlay() || Zone(0) != e.zone[0] || Zone(1) != e.zone[1]) return 0;
    if (e.zone[1]) return 1;  // inside a building of the story everything is for everybody (Ready: he sees it from where he is)
    const float reach = e.cls & net::kPlayTalk ? 80.f : 200.f;
    return Zone(2) == e.zone[2] && Far2(e) < reach * reach;
}
int Ready(void*, const PlayEvent& e) {
    static DWORD told = 0;
    if (!FreePlay()) return 0;
    if (g_pull) return 0;
    u8* player = Player();
    if (Seated(player) && !(e.cls & net::kPlayTalk && Zone(0) == e.zone[0])) {
        // a passenger is let out by the scene itself (combat_strafe.cpp); a driver gets out himself
        if (*(volatile u32*)(player + 0x654) != 0x87 && (!told || GetTickCount() - told > 20000)) {
            told = StampNow();
            ShowNotice(L"Починається сцена", L"A scene begins", L"Вийдіть із машини, щоб побачити її разом з іншим гравцем.", L"Get out of the car to see it with the other player.", 6);
        }
        if (*(volatile u32*)(player + 0x654) != 0x87) return 0;
    }
    const u32 here[3] = {Zone(0), Zone(1), Zone(2)};
    if (!net::SamePlace(here, e.zone)) {
        float yaw = 0.f;
        NetPeerState s;
        if (NetCoopPlayer(e.who, &s)) yaw = s.yaw;
        PullTo(e.zone, e.pos, yaw, "a scene of the story");
        return 0;
    }
    if (*(volatile float*)(player + 0x5C) != *(volatile float*)(player + 0x5C)) return 0;
    // York is put where the scene begins, and the scene waits until he and the camera stand there: a script that sets no camera of its
    // own keeps the one it began with (537270), and that would still be the one of the place he came from.
    static u32 placed = 0;
    static DWORD placedAt = 0, first = 0;
    static float before[3];
    const DWORD now = GetTickCount();
    const u32 which = (((u32)e.who + 1) << 16) | e.serial;
    const float high = *(volatile float*)(player + 0x5C) - e.pos[1];
    NetPeerState s;
    const float yaw = NetCoopPlayer(e.who, &s) ? s.yaw : *(volatile float*)(player + 0x7C);
    // What one player looks at or whom he talks to carries nobody across the building: only an event of the story does, and what is near.
    const bool carries = (e.cls & net::kPlayStory) || Far2(e) < 80.f * 80.f;
    const bool goes = carries && placed != which && !Seated(player) && (Far2(e) > 20.f * 20.f || high > 10.f || high < -10.f);
    if (goes) {
        const bool dark = Dark(e.who, now);
        if (!RoomFor(e.zone[2], "a scene begins there") || !dark) return 0;
        placed = which;
        placedAt = first = (now ? now : 1u);
        for (int i = 0; i < 3; ++i) before[i] = *(volatile float*)(player + 0x58 + 4 * i);
        NetPutYork(player, e.pos, yaw);
        if (Say()) Log("story: York is put where the scene %u/%u begins", e.dsb, e.ev);
    } else if (placed == which && placedAt && high < -8.f) {  // no ground under him yet: he is held there until there is
        if (now - first > 6000) {
            if (Say()) Log("story: there is no ground here where the scene %u/%u begins, York goes back and only its state is taken", e.dsb, e.ev);
            placedAt = 0;
            NetPutYork(player, before, *(volatile float*)(player + 0x7C));
            return -1;
        }
        placedAt = (now ? now : 1u);
        NetPutYork(player, e.pos, yaw);
    }
    if (placed == which && now - placedAt < 400) { Dark(e.who, now); return 0; }
    return 1;
}
int Start(void*, const PlayEvent& e) {
    Desc d = {};
    d.dsb = e.dsb;
    d.ev = e.ev;
    d.actor = e.actor;
    const u8* code = nullptr;
    if (!Record(d, &code) || !code) {
        if (Say()) Log("story: script %u event %u is not loaded here", e.dsb, e.ev);
        return -1;
    }
    if (e.cls & net::kPlayTalk) {
        TalkFields(e);
    }
    g_mirrorStart = true;
    const int id = ((int(THISCALL*)(void*, const Desc*, u32, u32))(uintptr_t)0x70E300)(Core(), &d, e.a, e.flags);
    g_mirrorStart = false;
    if (id > 0 && OnlyOnce(code)) g_once.Began(e.dsb, e.ev, GetTickCount());
    if (Say()) Log("story: player %u's script %u event %u runs here as well: %d", e.who, e.dsb, e.ev, id);
    if (id != -1) g_turnOn = false;
    return id;
}
// York falls through the ground: he is put beside another player who stands, or where he last stood himself.
net::FallWatch g_fall;
void FallStep(DWORD now) {
    static DWORD lastCatch = 0;
    static int catches = 0;
    u8* player = g_live && InPlay() ? Player() : nullptr;
    if (!player || g_pull || Seated(player)) { g_fall.Clear(); return; }
    float at[3];
    for (int i = 0; i < 3; ++i) at[i] = *(volatile float*)(player + 0x58 + 4 * i);
    if (!g_fall.Look(at, now)) return;
    if (now - lastCatch > 20000) catches = 0;
    if (catches >= 12) return;  // (the game's own end of it, then)
    const float* to = nullptr;
    NetPeerState best;
    const u32 here[3] = {Zone(0), Zone(1), Zone(2)};
    for (int n = 0; n < net::kMaxPlayers && !to && catches < 4; ++n)
        if (n != NetMyNumber() && NetCoopPlayer(n, &best) && !best.inCar && net::SamePlace(best.zone, here) && best.pos[1] > at[1] + 30.f) to = best.pos;
    if (to && !RoomFor(best.zone[2], "York fell")) to = nullptr;  // (beside him there is no ground here yet)
    if (!to) to = g_fall.Good();
    RoomFor(Zone(2), "York fell");
    if (!to) return;
    const float where[3] = {to[0], to[1] + 1.f, to[2]};
    lastCatch = now;
    ++catches;
    NetPutYork(player, where, *(volatile float*)(player + 0x7C));
    g_fall.Caught();
    if (Say()) Log("story: York fell through the ground at %d %d %d and is put at %d %d %d", (int)at[0], (int)at[1], (int)at[2], (int)where[0], (int)where[1], (int)where[2]);
}
bool Alive(void*, int id) { return Process(id) != nullptr; }
void SkipRun(void*, int) {}  // (through the game's own skip: SkipHook)
u8* g_base = nullptr;  // the copy the tables are bound to: the game's own, or g_block
// The game puts the carried items aside for some chapters (450D10, 450DB0: bit 2000h). Asked before every look: a script may just
// have done it, and a look at the wrong list would tell everybody that all items are gone.
void ShiftNow() {
    if (!g_bound) return;
    u8* g = Game();
    g_state.Shift(kCarriedOff, g && g_base == g && (*(volatile u32*)(g + 0x8C5EC) & 0x2000u) ? (int32_t)(kCarriedAsideOff - kCarriedOff) : 0);
}
void AfterMirror();
void MirrorOn(void*, bool on) {
    if (!g_bound) return;
    ShiftNow();
    if (on) {
        g_state.MirrorBegins();
        g_lists.Look();
        g_objects.Look(GetTickCount());
        return;
    }
    g_state.MirrorEnds(true);
    g_lists.Look(true);
    g_objects.Look(GetTickCount(), true);
    AfterMirror();
}

// ---- what another player changed in the place this York stands in: the tables alone work only when a thing is made anew
constexpr int kThingBroke = 5;  // (not a list: a record of the things of the places)
constexpr int kDoorSwing = 6;   // (not a list either: what a player does with a door just now)
constexpr int kThingMoved = 7, kThingMarked = 8, kThingTold = 9;  // (nor these: a thing's new place, the marks that changed, its record as such)
struct Change { int list; u32 key, state; } g_change[256];
int g_changeCount = 0;
void Changed(void*, int list, u32 key, u32 state) {  // (from the lists; done between two updates, ChangesStep)
    if (list < 0 || list > kThingTold) return;
    for (int i = 0; i < g_changeCount; ++i)
        if (g_change[i].list == list && g_change[i].key == key) {
            g_change[i].state = list == kThingMarked || list == kThingTold ? g_change[i].state | state : state;
            return;
        }
    if (g_changeCount < 256) g_change[g_changeCount++] = {list, key, state};
}
constexpr u32 kThings = 0x1481358 + 0xC;  // the game's objects by number
constexpr int kThingMost = 0xA00;
constexpr u32 kItemTable = 0x77B384;       // the functions of an item that lies in the world
void ItemGone(u16 id, bool forGood) {
    for (int i = 0; i < kThingMost; ++i) {
        u8* o = *(u8* volatile*)(uintptr_t)(kThings + 4 * i);
        if (!o || *(volatile u32*)o != kItemTable || *(volatile u16*)(o + 0x4B0) != id || (*(volatile u8*)(o + 0x499) != 0) != forGood) continue;
        if (*(volatile u32*)(o + 0x434) & 0xC100u) return;  // it comes back by itself, or this York has it in his hand already
        ((void(THISCALL*)(void*, void*))(uintptr_t)0x6C5DA0)(*(void* volatile*)(uintptr_t)0xBD7670, o);
        if (Say()) Log("story: the thing %u was taken by another player, it is gone here too", id);
        return;
    }
}
void LampTurned(u16 id, u32 state) {
    if (!*(volatile u8*)(uintptr_t)0x1437A24) return;
    const int count = *(volatile int*)(uintptr_t)0x1437A28;
    const u8* nodes = *(const u8* volatile*)(uintptr_t)0x1437A38;
    if (!nodes || count < 0 || count > 4000) return;
    for (int i = 0; i < count; ++i) {
        if (*(const volatile u16*)(nodes + i * 0x3C + 0x2A) != id) continue;
        u8* lamp = *(u8* volatile*)(uintptr_t)(0x143C078 + 4 * i);
        if (!lamp || *(volatile u32*)(lamp + 0x44) != 0x5CFE40u) continue;
        u32 say[6] = {0, (state & 0xFF) ? 0x6Au : 0x6Bu, 0, 0, 0, 0};  // the messages the place itself sends when it is made (5D0190)
        ((void(__cdecl*)(void*, int, void*))(uintptr_t)0x5CFE40)(lamp, 0x19, say);
        return;
    }
}
// A door has two messages of its own for it, 68h locked and 69h unlocked (5711C0; the scripts send them, 436210): the sign, the
// way through and its record follow. The record's key is the first word of what the files say of the door (56E200).
u8* DoorOf(u16 id) {
    if (!*(volatile u8*)(uintptr_t)0x1437A24) return nullptr;
    const int count = *(volatile int*)(uintptr_t)0x1437A28;
    const u8* nodes = *(const u8* volatile*)(uintptr_t)0x1437A38;
    const u8* data = *(const u8* volatile*)(uintptr_t)0x1437A44;
    if (!nodes || !data || count < 0 || count > 4000) return nullptr;
    static const u32 doors[] = {0x77A87C, 0x77A944, 0x77AA0C, 0x77AAD4, 0x77AB9C, 0x77AC64};
    for (int i = 0; i < count; ++i) {
        u8* door = *(u8* volatile*)(uintptr_t)(0x143C078 + 4 * i);
        if (!door) continue;
        bool is = false;
        for (u32 table : doors) is = is || *(volatile u32*)door == table;
        if (!is) continue;
        const u8* says = data + *(const volatile u32*)(nodes + i * 0x3C + 0x38);
        if (*(const volatile u16*)(says + says[7] + 0x14) == id) return door;
    }
    return nullptr;
}
void DoorSay(u8* door, u32 what, u32 more) {
    const u32 handler = *(volatile u32*)(door + 0x44);
    u32 say[6] = {0, what, more, 0, 0, 0};  // (the first word: how long it takes, 0 = at once)
    if (handler) ((void(__cdecl*)(void*, int, void*))(uintptr_t)handler)(door, 0x19, say);
}
void DoorTurned(u16 id, u32 state) {
    u8* door = DoorOf(id);
    if (!door) return;
    const auto is = [door](u32 bit) { return (*(volatile u32*)(door + 0x434) & bit) != 0; };
    const u32 flags = state >> 16, word = state & 0xFFFF;
    const bool locked = (flags & 1) != 0;
    if (*(volatile u32*)door == 0x77AC64) {
        // The heavy one a player pushes along and lets fall shut: its word is the angle in degrees, written while it moves (5722D0,
        // 572040), and read when it is made (571EA0). It is turned as it is there: its leaf's own turn, about the upright.
        if (is(1) != locked) DoorSay(door, locked ? 0x68u : 0x69u, 0);
        const int leaf = *(volatile int*)(door + 0x478), degrees = (short)word;
        u8* bones = *(u8* volatile*)(door + 0x1E4);
        if (is(0x10000090) || leaf < 0 || leaf > 255 || !bones || degrees > 180 || degrees < -180) return;  // (this York has hold of it)
        const float a = (float)degrees * 0.0174532925f, h = a * 0.5f, q = h * h;
        *(volatile float*)(door + 0x46C) = a;
        // Pushed as far as it goes it stays open and nobody can take hold of it again (5722D0). So here too, or this York lets it fall
        // shut and the one who opened it stands before a door he cannot move.
        if (degrees <= -89 || degrees >= 89) *(volatile u32*)(door + 0x434) |= 0x20000000u;
        else *(volatile u32*)(door + 0x434) &= ~0x20000000u;
        volatile float* turn = (volatile float*)(bones + leaf * 0xA0);
        turn[0] = turn[2] = 0;
        turn[1] = h * (1.f - q / 6.f * (1.f - q / 20.f * (1.f - q / 42.f)));
        turn[3] = 1.f - q / 2.f * (1.f - q / 12.f * (1.f - q / 30.f * (1.f - q / 56.f)));
        return;
    }
    if (is(1) != locked) {
        DoorSay(door, locked ? 0x68u : 0x69u, 0);
        if (Say()) Log("story: door %u was %s by another player, here too", id, locked ? "locked" : "unlocked");
    }
    // What a script has left it like: standing open (64h, 65h; the word is side << 12 | leaf << 8 | degrees), and three marks more.
    const u32 side = word >> 12, leaf = word >> 8 & 0xF;
    if (is(0x10) != ((flags & 2) != 0) && (!(flags & 2) || (side <= 1 && leaf <= 2))) {
        if (flags & 2) DoorSay(door, 0x64u | side << 16, leaf | (word & 0xFF) << 16);
        else DoorSay(door, 0x65u, 2);  // (both leaves of a double one: with 0 the second stays drawn open, 56E900)
        if (Say()) Log("story: door %u stands %s now, here too", id, (flags & 2) ? "open" : "closed");
    }
    if (!(flags & 0xC) && (is(0x40) || is(0x1000))) DoorSay(door, 0xC8u, 0);
    if ((flags & 8) && !is(0x40)) DoorSay(door, 0xC9u, 0);
    if ((flags & 4) && !is(0x1000)) DoorSay(door, 0x12Fu, 0);
    if (is(0x400) != ((flags & 0x10) != 0)) DoorSay(door, (flags & 0x10) ? 0x12Eu : 0x12Du, 0);
    // The game writes the record anew with each of these, and its degrees may come out one less: what was told stands.
    u8* record = ((u8*(THISCALL*)(void*, int))(uintptr_t)0x454050)(Game(), id);
    if (record) *(volatile u32*)(record + 4) = state;
}
// A door York goes through is moved by one function (56E6E0: the side he comes from, whether he pushes), called when he has taken the
// handle; it falls shut by itself once its motion is over (570FC0). So the call is told and made in the other games as well.
typedef void(THISCALL* SwingFn)(u8* door, u32 side, u32 push);
void Tell(void*, const StoryMsg& m);
void ThingDone(u16 id, u32 what, u32 more = 0) {  // told to the others: York has done this to that thing
    StoryMsg m = {};
    m.c = more;
    m.kind = kStThingDone;
    m.a = id;
    m.b = ((u32)Zone(0) & 0xFF) | ((u32)Zone(1) & 0xFF) << 8 | what << 16;
    Tell(nullptr, m);
}
bool SwingSide(u32 side) { return side <= 3 || side == 8; }  // (4 and 5: he only tries a locked one)
void THISCALL SwingHook(u8* door, u32 side, u32 push) {
    ((SwingFn)(uintptr_t)0x56E6E0)(door, side, push);
    if (!g_on || !g_live || !SwingSide(side) || !InPlay()) return;
    const u16 id = (u16)((u32(THISCALL*)(void*))(uintptr_t)0x56E200)(door);
    if (DoorOf(id) != door) return;
    ThingDone(id, side | (push ? 0x100u : 0u));
}
// A lift's door goes up when York asks for it (message 46h, its word 3Ch = 0: 5747C0), waits and comes down by itself; where it is in
// that is its word +4A8h: -1 at rest, 0 up, 1 waits, 2 down (56EC60).
constexpr u32 kLiftSide = 9;
struct Lift { u8* door; int was; } g_lift[8];
void LiftsStep() {
    static DWORD last = 0;
    const DWORD now = GetTickCount();
    if (now - last < 200) return;
    last = now;
    const int count = *(volatile int*)(uintptr_t)0x1437A28;
    if (!*(volatile u8*)(uintptr_t)0x1437A24 || count < 0 || count > 4000) return;
    int n = 0;
    Lift seen[8] = {};
    for (int i = 0; i < count && n < 8; ++i) {
        u8* door = *(u8* volatile*)(uintptr_t)(0x143C078 + 4 * i);
        if (!door || *(volatile u32*)door != 0x77AB9C) continue;
        seen[n] = {door, *(volatile int*)(door + 0x4A8)};
        for (const Lift& l : g_lift)
            if (l.door == door && l.was == -1 && (seen[n].was == 0 || seen[n].was == 1)) ThingDone((u16)((u32(THISCALL*)(void*))(uintptr_t)0x56E200)(door), kLiftSide);
        ++n;
    }
    for (int i = 0; i < 8; ++i) g_lift[i] = seen[i];
}
void LiftCalled(u8* door, u16 id) {
    if (*(volatile int*)(door + 0x4A8) != -1 || (*(volatile u32*)(door + 0x434) & 1u)) return;
    static u32 ask[24];  // (its word 3Ch is 0: "he has asked for it")
    const u32 handler = *(volatile u32*)(door + 0x44);
    if (!handler) return;
    ((void(__cdecl*)(void*, int, void*))(uintptr_t)handler)(door, 0x46, ask);
    for (Lift& l : g_lift)
        if (l.door == door) l.was = *(volatile int*)(door + 0x4A8);  // (told by another: not told back)
    if (Say()) Log("story: another player asks for the lift %u, it opens here too", id);
}
u8* ThingOf(u16 id);
void ThingSay(u8* thing, u32 time, u32 what, u32 third = 0, u32 fourth = 0);
struct Blast { float at[3]; DWORD when; } g_blast[4];  // (see DropHook)
constexpr u32 kFuseSide = 10;
u8* g_lit[16];  // the barrels whose fuse is known to burn
void FusesStep() {  // the barrels whose fuse has been lit here since the last look
    const int count = *(volatile int*)(uintptr_t)0x1437A28;
    const u8* nodes = *(const u8* volatile*)(uintptr_t)0x1437A38;
    if (!*(volatile u8*)(uintptr_t)0x1437A24 || !nodes || count < 0 || count > 4000) return;
    u8* now[16] = {};
    int n = 0;
    for (int i = 0; i < count && n < 16; ++i) {
        u8* thing = *(u8* volatile*)(uintptr_t)(0x143C078 + 4 * i);
        if (!thing || *(volatile u32*)thing != 0x77CCF4 || !*(volatile u8*)(thing + 0x51B)) continue;
        now[n++] = thing;
        bool known = *(volatile u8*)(thing + 0x51B) > 2;
        for (const u8* l : g_lit) known = known || l == thing;
        known = known || NetBlastNear((const float*)(thing + 0x58));  // (set off by a blast of another game: that game tells of it)
        if (known) continue;
        ThingDone(*(const volatile u16*)(nodes + i * 0x3C + 0x2A), kFuseSide);
    }
    for (int i = 0; i < 16; ++i) g_lit[i] = now[i];
}
void FuseLit(u16 id) {
    u8* thing = ThingOf(id);
    if (!thing || *(volatile u32*)thing != 0x77CCF4) return;
    Blast* to = &g_blast[0];
    for (Blast& b : g_blast) if (b.when < to->when) to = &b;
    for (int i = 0; i < 3; ++i) to->at[i] = *(volatile float*)(thing + 0x58 + 4 * i);
    to->when = StampNow();
    if (*(volatile u8*)(thing + 0x51B)) return;  // (lit here too, by another barrel or by this York: it goes off by itself)
    *(volatile u32*)(thing + 0x51C) = 1;
    *(volatile u8*)(thing + 0x51B) = 1;
    for (u8*& l : g_lit)
        if (!l) {
            l = thing;  // (not told back)
            break;
        }
    if (Say()) Log("story: the barrel %u blows up in another player's game, here too", id);
}
// Two kinds show the same thing again, or go on from where they are, and their record says nothing new then: a set with four pictures
// (77DB14, its word +45Ch) and a knob that is turned by so many degrees (7787FC: bit 0 of its state while it turns, +458h how far).
constexpr u32 kPictureSide = 11, kTurnSide = 12;  // | the picture << 8; | (the degrees + 128) << 8
struct Shown { u8* thing; int was; } g_shown[16];
int ShownNow(const u8* thing) {
    if (*(const volatile u32*)thing == 0x77DB14) return *(const volatile int*)(thing + 0x45C);
    return (int)(*(const volatile u32*)(thing + 0x434) & 1u);
}
void ShownStep(bool quiet) {
    const int count = *(volatile int*)(uintptr_t)0x1437A28;
    const u8* nodes = *(const u8* volatile*)(uintptr_t)0x1437A38;
    if (!*(volatile u8*)(uintptr_t)0x1437A24 || !nodes || count < 0 || count > 4000) return;
    Shown now[16] = {};
    int n = 0;
    for (int i = 0; i < count && n < 16; ++i) {
        u8* thing = *(u8* volatile*)(uintptr_t)(0x143C078 + 4 * i);
        if (!thing || (*(volatile u32*)thing != 0x77DB14 && *(volatile u32*)thing != 0x7787FC)) continue;
        now[n] = {thing, ShownNow(thing)};
        const u16 id = *(const volatile u16*)(nodes + i * 0x3C + 0x2A);
        for (const Shown& s : g_shown) {
            if (s.thing != thing || s.was == now[n].was || quiet) continue;
            if (*(volatile u32*)thing == 0x77DB14) {
                if (now[n].was >= 0 && now[n].was < 4) ThingDone(id, kPictureSide | (u32)now[n].was << 8);
            } else if (now[n].was) {
                // (+458h is what is left to turn and shrinks from the first update on; the whole turn stands in the record, 5A40B8)
                const u8* record = ((const u8*(THISCALL*)(void*, void*))(uintptr_t)0x455620)(Game(), thing);
                const float by = record ? *(const volatile float*)(record + 8) * 57.29578f : 0.f;
                if (by > -721.f && by < 721.f) {
                    const int degrees = (int)(by + (by < 0 ? -0.5f : 0.5f));
                    const int small = degrees < -127 || degrees > 127 ? 0 : degrees;  // (all that 0.8.42 reads)
                    if (degrees) ThingDone(id, kTurnSide | (u32)(small + 128) << 8, (u32)(degrees + 1000));
                }
            }
        }
        ++n;
    }
    for (int i = 0; i < 16; ++i) g_shown[i] = now[i];
}
void ShownTold(u16 id, u32 how) {
    u8* thing = ThingOf(id);
    if (!thing || MirrorScene() >= 0) return;  // (the scene does it here as well)
    const u32 table = *(volatile u32*)thing;
    if ((how & 0xFF) == kPictureSide && table == 0x77DB14 && (how >> 8 & 0xFF) < 4) {
        if (ShownNow(thing) != (int)(how >> 8 & 0xFF)) ThingSay(thing, 0, 0x6Fu | (how >> 8 & 0xFF) << 16);
    } else if ((how & 0xFF) == kTurnSide && table == 0x7787FC && !(ShownNow(thing) & 1)) {
        const int whole = (int)(how >> 16), degrees = whole >= 280 && whole <= 1720 ? whole - 1000 : (int)(how >> 8 & 0xFF) - 128;
        if (degrees) ThingSay(thing, 30, 0x6Au | (u32)(degrees & 0xFFFF) << 16);
    } else {
        return;
    }
    for (Shown& s : g_shown) if (s.thing == thing) s.was = ShownNow(thing);  // (not told back)
}
void DoorSwung(u16 id, u32 how) {
    if ((how & 0xFF) == kFuseSide) return FuseLit(id);
    if ((how & 0xFF) == kPictureSide || (how & 0xFF) == kTurnSide) return ShownTold(id, how);
    u8* door = DoorOf(id);
    if (door && *(volatile u32*)door == 0x77AB9Cu) {
        if ((how & 0xFF) == kLiftSide) LiftCalled(door, id);
        return;
    }
    if (!door || *(volatile u32*)door == 0x77AC64u || !SwingSide(how & 0xFF)) return;  // (that kind has a way of its own, 5722D0)
    if (*(volatile u32*)(door + 0x434) & 0x101Du) return;                               // locked, standing open, or on the move already
    volatile float* blend = (volatile float*)(Player() + 0x644);                       // the function takes a time from York's own motion
    const float was = *blend;
    *blend = 0;
    ((SwingFn)(uintptr_t)0x56E6E0)(door, how & 0xFF, how >> 8 & 1);
    *blend = was;
    *(volatile u32*)(door + 0x434) |= 4u;
    if (Say()) Log("story: another player goes through door %u, it opens here too", id);
}
// Fences, crates, windows and the like. Every class of them has a message function (its table, +A4h) and in it a message of the
// game's own that breaks the thing at once, 7Bh: the splinters, the sound, the way through, the record. It makes the blow itself and
// does nothing to a thing that is broken already. Other classes give that number another meaning, so these tables alone.
bool Breaks(const u8* thing) {
    static const u32 tables[] = {0x77C564, 0x77C614, 0x77C824, 0x77C404, 0x77F1EC, 0x77C1F4, 0x77C144, 0x77F3A4, 0x77B4E4};
    for (u32 t : tables)
        if (*(const volatile u32*)thing == t) return true;
    return false;
}
// What falls out of a thing or an enemy is made by one function (457E70: the item, where, its turn, flags, two owners). When another
// player broke the thing, it has fallen out in his game already and is told from there (DropsStep): here nothing falls, or there would
// be two of it. Some kinds let it fall an update or two later, so the thing's place is remembered (they pass +58h).
struct Emptied { const u8* thing; DWORD at; } g_emptied[8];
int g_dropsHeld = 0;
void EmptiedBy(const u8* thing) {
    Emptied* to = &g_emptied[0];
    for (Emptied& e : g_emptied) if (e.at < to->at) to = &e;
    *to = {thing, StampNow()};
}
typedef u8*(THISCALL* DropFn)(void* items, int item, const void* at, const void* turn, u32 flags, u32 a, u32 b);
DropFn g_dropWas = nullptr;
// A barrel of powder (77CCF4) blows up in every game: its fuse (+51Bh) is lit there too. The blast hurts each game's own York as it
// should; what it does to the enemies, and what falls out of the things around it, is told by the game that lit it, so it does not
// count here once more.
constexpr float kBlastReach = 55.f;  // (the game's own reach is 50, 57CC90)
// Only what is let fall to be picked up has bit 800h, and only that is held back (b: it lay here when the place was loaded, 5EBEE0).
// Everybody else who asks for an item gets it: some use it without a look, scripts among them (42FF40, 4C2300, 5BB1F0).
constexpr u32 kLiesAbout = 0x800;
u8* THISCALL DropHook(void* items, int item, const void* at, const void* turn, u32 flags, u32 a, u32 b) {
    if (g_on && g_live && (flags & kLiesAbout) && b == 0xFFFFFFFFu) {
        bool held = g_dropsHeld > 0;
        held = held || (at && NetBlastNear((const float*)at));
        for (const Emptied& e : g_emptied) held = held || (e.at && (const u8*)at == e.thing + 0x58 && GetTickCount() - e.at < 5000);
        if (held) {
            if (Say()) Log("story: item %d falls out in the other player's game, not here", item);
            return nullptr;
        }
    }
    return g_dropWas(items, item, at, turn, flags, a, b);
}
// An enemy lays down what he left without a look whether he got it (47DEEB).
typedef void(THISCALL* PlaceFn)(void* item, const void* at, const void* turn, int snap, int c, int d);
PlaceFn g_placeWas = nullptr;
void THISCALL PlaceHook(void* item, const void* at, const void* turn, int snap, int c, int d) {
    if (item) g_placeWas(item, at, turn, snap, c, d);
}
// ---- what lies about (net::StoryDrops)
constexpr u32 kDropsOff = 0xCC568;
net::StoryDrop g_dropTold[net::StoryDrops::kMost + 32];  // (all that can lie in a place comes at once to one who enters it)
int g_dropTolds = 0;
void DropTell(void*, int item, bool gone, const float* at) {
    const net::StoryDrop d = {item, gone, (u8)Zone(0), (u8)Zone(1), g_run, {at[0], at[1], at[2]}};
    StoryMsg m;
    if (!net::PackDrop(d, kStDrop, &m)) return;
    Tell(nullptr, m);
    if (Say()) Log("story: item %d %s at %d %d %d, the others are told", item, gone ? "is picked up" : "lies", (int)at[0], (int)at[1], (int)at[2]);
}
void DropHeard(const net::StoryDrop& d, const net::StoryDrops::Lies* table, DWORD now) {
    const int place = g_drops.Find(d.item, d.at);
    if (d.gone) {
        if (place < 0) return;
        for (int i = 0; i < kThingMost; ++i) {
            u8* o = *(u8* volatile*)(uintptr_t)(kThings + 4 * i);
            if (!o || *(volatile u32*)o != kItemTable || *(volatile int*)(o + 0x4C0) != place || !(*(volatile u32*)(o + 0x434) & kLiesAbout)) continue;
            if (*(volatile u32*)(o + 0x434) & 0x6000u) return;  // (this York has it in his hand already)
            g_drops.Taken(place, now);
            ((void(THISCALL*)(void*, void*))(uintptr_t)0x6C5DA0)(*(void* volatile*)(uintptr_t)0xBD7670, o);
            if (Say()) Log("story: item %d was picked up by another player, it is gone here too", d.item);
            return;
        }
        return;
    }
    if (!g_drops.Wanted(d.item, d.at, now)) return;
    const float at[4] = {d.at[0], d.at[1], d.at[2], 0.f};
    u8* o = g_dropWas(*(void* volatile*)(uintptr_t)0xBDA0F8, d.item, at, (const void*)(uintptr_t)0x14812B8, kLiesAbout | 2u, 0xFFFFFFFFu, 0xFFFFFFFFu);
    if (!o) return;
    g_placeWas(o, at, nullptr, 1, d.item == 0x2DE || d.item == 0x2DF ? 0 : 1, 0);  // (as a broken crate does it, 585820)
    g_drops.Laid(table);
    if (Say()) Log("story: item %d fell to the ground in another player's game, it lies here too", d.item);
}
void DropsStep() {
    static u32 place = 0xFFFFFFFFu, york = 0;
    static u16 run = 0;
    static DWORD last = 0, since = 0, due[2];
    static u8 with = 0;
    const DWORD now = GetTickCount();
    const auto* table = (const net::StoryDrops::Lies*)(Game() + kDropsOff);
    const u32 here = ((u32)Zone(0) & 0xFF) | ((u32)Zone(1) & 0xFF) << 8, handle = *(volatile u32*)(uintptr_t)0x8A9BA4;
    bool first = false;
    if (here != place || handle != york || run != g_run || now - last > 500 || !since) {
        place = here;
        york = handle;
        run = g_run;
        since = StampNow();
        first = true;
        due[0] = due[1] = 0;
        g_drops.Begin(table);
    }
    last = now;
    float at[3];
    for (int i = 0; i < 3; ++i) at[i] = *(volatile float*)(Player() + 0x58 + 4 * i);
    g_drops.Look(table, at, now, DropTell, nullptr);
    const int n = g_dropTolds;
    g_dropTolds = 0;
    for (int i = 0; i < n; ++i)
        if (g_dropTold[i].area == (u8)here && g_dropTold[i].variant == (u8)(here >> 8) && g_dropTold[i].run == (g_run & 0xFFFu)) DropHeard(g_dropTold[i], table, now);
    // Somebody comes to where this York has been for a while: he is told what lies here, twice, for his game may still be loading.
    u8 mask = 0;
    for (int k = 0; k < net::kMaxPlayers; ++k) {
        NetPeerState s;
        if (k != NetMyNumber() && NetCoopPlayer(k, &s) && s.zone[0] == (u32)Zone(0) && s.zone[1] == (u32)Zone(1)) mask |= (u8)(1u << k);
    }
    if (first) with = mask;  // (who was here before this York knows better than he does what lies here)
    if (now - since > 3000) {
        if (mask & ~with) due[0] = now + 1500, due[1] = now + 6000;
        with = mask;
    }
    with &= mask;
    for (DWORD& d : due)
        if (d && (int)(now - d) >= 0) {
            d = 0;
            g_drops.TellAll(DropTell, nullptr);
        }
}
void BreakNow(u8* thing, u32 id, const char* who) {
    static u32 nothing[24];
    const u32 table = *(volatile u32*)thing;
    EmptiedBy(thing);
    ++g_dropsHeld;
    ((void(THISCALL*)(void*, u32, void*))(uintptr_t)*(volatile u32*)(uintptr_t)(table + 0xA4))(thing, 0x7B, nothing);
    --g_dropsHeld;
    if (Say()) Log("story: the thing %u (kind %08X) is broken by %s, here too", id, table, who);
}
// Every class of things whose message function takes a hit (1Ch); the doors are left out. A character has another function at that
// place of its table, so these alone.
bool TakesHit(const u8* thing) {
    static const u32 tables[] = {0x7774EC, 0x77798C, 0x7785DC, 0x778FD4, 0x779084, 0x77AF3C, 0x77B4E4, 0x77B6F4, 0x77B7A4, 0x77B904, 0x77B9B4, 0x77BC74, 0x77C774,
                                 0x77CAE4, 0x77CB94, 0x77CE54, 0x77CFB4, 0x77D114, 0x77DFE4, 0x77E094, 0x77E404, 0x77EC6C, 0x77EDCC, 0x77F13C, 0x77F454, 0x77F504};
    for (u32 t : tables)
        if (*(const volatile u32*)thing == t) return true;
    return Breaks(thing);
}
struct Hit {  // 50h bytes, as the game fills them for York's own blow (511E7E..511FD0)
    float pos[4], dir[4];
    void* source;
    u32 z24, z28, sourceId, z30;
    float angle;
    u32 part, z3C;
    int item;
    short damage;
    u8 kind, z47;
    u32 z48, z4C;
};
static_assert(sizeof(Hit) == 0x50, "the game's hit record");
// The game's own hit on a thing, by the way it sends every one of them: whoever listens (148132Ch), then the thing's handler (+44h).
void HitThing(u8* thing, Hit* h) {
    typedef void(__cdecl* EventFn)(void*, int, void*);
    const u32 listens = *(volatile u32*)(uintptr_t)0x148132C, handler = *(volatile u32*)(thing + 0x44);
    if (listens) ((EventFn)(uintptr_t)listens)(thing, 0x1C, h);
    if (handler) ((EventFn)(uintptr_t)handler)(thing, 0x1C, h);
}
u32 ThingId(const u8* thing) {  // its number in the place's list, FFFFFFFFh = it has none
    const int count = *(volatile int*)(uintptr_t)0x1437A28;
    const u8* nodes = *(const u8* volatile*)(uintptr_t)0x1437A38;
    if (!*(volatile u8*)(uintptr_t)0x1437A24 || !nodes || count < 0 || count > 4000) return 0xFFFFFFFFu;
    for (int i = 0; i < count; ++i)
        if (*(u8* volatile*)(uintptr_t)(0x143C078 + 4 * i) == thing) return *(const volatile u16*)(nodes + i * 0x3C + 0x2A);
    return 0xFFFFFFFFu;
}
void ThingBroke(u16 id) {
    if (!*(volatile u8*)(uintptr_t)0x1437A24) return;
    const int count = *(volatile int*)(uintptr_t)0x1437A28;
    const u8* nodes = *(const u8* volatile*)(uintptr_t)0x1437A38;
    if (!nodes || count < 0 || count > 4000) return;
    for (int i = 0; i < count; ++i) {
        if (*(const volatile u16*)(nodes + i * 0x3C + 0x2A) != id) continue;
        u8* thing = *(u8* volatile*)(uintptr_t)(0x143C078 + 4 * i);
        if (!thing) continue;  // (not made yet: it will be made broken)
        if (Breaks(thing)) BreakNow(thing, id, "another player");
        else if (*(const volatile u32*)thing == 0x77B9B4) {  // it has no message to break at once, but one hit is enough for it (5A2780)
            Hit h = {};  // (struck by nobody: it asks no questions then)
            for (int k = 0; k < 3; ++k) h.pos[k] = *(volatile float*)(thing + 0x58 + 4 * k);
            h.pos[3] = 1.f;
            h.dir[2] = 1.f;
            h.item = 4;
            h.damage = 1000;
            h.z48 = 1;
            EmptiedBy(thing);
            ++g_dropsHeld;
            HitThing(thing, &h);
            --g_dropsHeld;
            if (Say()) Log("story: the thing %u (kind %08X) is broken by another player and is hit here too", id, *(volatile u32*)thing);
        }
        return;
    }
}
// The blow of a player whose program has no fences of its own. Taken from the wire: that he struck. The rest is what this game knows
// of him, where his figure stands and what it holds. As in the game, a blow is a ray, so it meets the thing itself and not the
// point the thing is counted from (the middle of a long fence may be far away).
void BlowBy(int who) {
    static DWORD last[net::kMaxPlayers];
    NetPeerState s;
    if (who < 1 || who >= net::kMaxPlayers || !InPlay() || !NetCoopPlayer(who, &s) || s.inCar || s.zone[0] != (u32)Zone(0) || s.zone[1] != (u32)Zone(1)) return;
    const DWORD now = GetTickCount();
    if (last[who] && now - last[who] < 300) return;
    last[who] = now ? now : 1u;
    u8* york = Player();
    const u8* weapons = *(const u8* volatile*)(Game() + 0x835000);
    void* world = *(void* volatile*)(uintptr_t)0xBD7670;
    if (!york || !weapons || !world || !net::WeaponItem(s.weapon)) return;
    float ax, az;
    __asm__("fsincos" : "=t"(az), "=u"(ax) : "0"(s.yaw));
    static const float turn[5][2] = {{0.f, 1.f}, {0.342f, 0.94f}, {-0.342f, 0.94f}, {0.643f, 0.766f}, {-0.643f, 0.766f}}, height[3] = {11.f, 6.f, 15.f};
    u8* odd = nullptr;
    for (const float up : height)
        for (const auto& t : turn) {
            const float dx = ax * t[1] + az * t[0], dz = az * t[1] - ax * t[0];
            float from[4] = {s.pos[0], s.pos[1] + up, s.pos[2], 1.f}, to[4] = {s.pos[0] + dx * 16.f, s.pos[1] + up, s.pos[2] + dz * 16.f, 1.f};
            u32 met[0x128 / 4] = {};
            if (!((int(THISCALL*)(void*, void*, const float*, const float*, void*, u32, u32, int, int))(uintptr_t)0x6C86C0)(world, met, from, to, york, 0xFFFFFFFFu, 0xFFFF1FFFu, 1, 0x13)) continue;
            u8* thing = (u8*)(uintptr_t)met[0x9C / 4];
            if (!thing || thing == york) continue;
            if (!TakesHit(thing)) {
                if (!odd) odd = thing;
                continue;
            }
            Hit h = {};
            for (int i = 0; i < 4; ++i) h.pos[i] = ((const float*)met)[0x50 / 4 + i];
            h.dir[0] = dx;
            h.dir[2] = dz;
            h.angle = s.yaw;
            h.source = york;  // (some classes read it: an object that is certain to exist)
            h.sourceId = *(volatile u32*)(york + 0x3C4);
            h.part = met[0x7C / 4];
            h.item = s.weapon;
            const u8* row = weapons + s.weapon * 0xDC;
            h.damage = *(const volatile short*)(row + 0x76);
            h.kind = *(const volatile u8*)(row + 0x71);
            h.z47 = *(const volatile u8*)(row + 0xAE);
            h.z48 = 1;
            if (Say()) Log("story: player %d strikes the thing %d (kind %08X) with item %d, damage %d", who, (int)ThingId(thing), *(volatile u32*)thing, s.weapon, h.damage);
            // One class (5A2780) breaks only for who faces its front, and for anybody but York only within ten units of its middle. So
            // the blow is York's, and for the length of this call he faces the way the striker does.
            volatile float* faces = (volatile float*)(york + 0x7C);
            const float was = *faces;
            *faces = s.yaw;
            HitThing(thing, &h);
            *faces = was;
            return;
        }
    if (Say())
        Log("story: player %d strikes at %d %d %d and meets %s (kind %08X, sort %d)", who, (int)s.pos[0], (int)s.pos[1], (int)s.pos[2], odd ? "a thing that takes no hit" : "nothing",
            odd ? *(volatile u32*)odd : 0u, odd ? (int)*(volatile short*)(odd + 0x30) : -1);
}
// ---- things that stand elsewhere now
u8* ThingOf(u16 id) {
    if (!*(volatile u8*)(uintptr_t)0x1437A24) return nullptr;
    const int count = *(volatile int*)(uintptr_t)0x1437A28;
    const u8* nodes = *(const u8* volatile*)(uintptr_t)0x1437A38;
    if (!nodes || count < 0 || count > 4000) return nullptr;
    for (int i = 0; i < count; ++i)
        if (*(const volatile u16*)(nodes + i * 0x3C + 0x2A) == id)
            if (u8* thing = *(u8* volatile*)(uintptr_t)(0x143C078 + 4 * i)) return thing;
    return nullptr;
}
// The place is kept here and not read from the record: the crate's own update writes where it stands into it at every step
// (55FE10, 5604AA), so the told place would be gone before it is looked at.
struct Moving { bool on, looked; u32 key; DWORD told, done; float from[3]; u32 w[net::StoryObjects::kWords]; } g_moving[16];
bool OnItsWay(u32 key) {
    for (const Moving& m : g_moving) if (m.on && m.key == key) return true;
    return false;
}
void ThingMoved(u32 key) {
    Moving* to = nullptr;
    for (Moving& m : g_moving) if (m.on && m.key == key) to = &m;
    for (Moving& m : g_moving) if (!to && !m.on) to = &m;
    if (!to) to = &g_moving[0];
    to->on = g_objects.Said(key, to->w, false);
    to->key = key;
    to->told = GetTickCount();
    to->done = 0;
    to->looked = false;
}
// The crates York pushes (53D960, 55FE10, 5A48F0) are moved by the game's own code and their bodies follow: here they glide to the
// told place. A thing with a free body (59E380, 5C59E0) takes its place from the body. The game frees that body when York is far and
// builds it anew where the thing stands: so the thing is put there and its body freed (718F00), once it lies still in the other game.
bool MovingStep(Moving& m) {  // false: done with it
    const DWORD now = GetTickCount();
    if (m.done) return now - m.done < 1000;  // (its new body settles: that is not told either)
    u8* thing = ThingOf((u16)(m.key >> 16));
    const u8* york = Player();
    if (!thing || !york || (m.key & 0xFFFF) != ((u32)Zone(0) | (u32)Zone(1) << 8)) return false;
    const u32 table = *(volatile u32*)thing;
    const bool crate = table == 0x77C4B4, slides = crate || table == 0x77C6C4 || table == 0x77C354;
    const bool plain = table == 0x77CC44;  // (its record has a place and no turn, and it writes it only when it is put down)
    const bool body = table == 0x77C404 || (table == 0x77C144 && *(volatile u8*)(thing + 0x466) == 1) || table == 0x77CAE4 || table == 0x77CE54 || plain ||
                      (table == 0x77CCF4 && !*(volatile u8*)(thing + 0x51B)) || table == 0x778B9C;
    u8* record = (slides || body) ? ((u8*(THISCALL*)(void*, void*))(uintptr_t)0x455620)(Game(), thing) : nullptr;
    if (!record || !(m.w[0] & 0x4000000u) || ((*(const volatile u32*)(record + 4) | m.w[0]) & 2u)) return false;
    float place[8];
    __builtin_memcpy(place, m.w + 1, sizeof place);
    const auto arrive = [&] {
        for (int i = 0; i < 8; ++i) ((volatile u32*)(record + 8))[i] = m.w[1 + i];
        *(volatile u32*)(record + 4) |= 0x4000000u;
    };
    volatile float* at = (volatile float*)(thing + 0x58);
    volatile float* turn = (volatile float*)(thing + 0x78);
    float to[3], way[3], left = 0, near2 = 0;
    for (int i = 0; i < 3; ++i) {
        to[i] = place[i];
        way[i] = to[i] - at[i];
        left += way[i] * way[i];
        if (i != 1) near2 += (to[i] - *(const volatile float*)(york + 0x58 + 4 * i)) * (to[i] - *(const volatile float*)(york + 0x58 + 4 * i));
    }
    const bool rested = now - m.told > 600;
    const u32 does = *(volatile u32*)(thing + 0x434) & (crate ? 7u : 3u);
    if (slides && does == 2) return false;  // this York has his hands on it: where he pushes it is what counts now
    if (left < 0.0001f) {
        if (rested) arrive();
        return !rested;
    }
    if (body) {  // it waits here to be put there; if this York kicks it about meanwhile, that is the news
        if (!m.looked) for (int i = 0; i < 3; ++i) m.from[i] = at[i];
        m.looked = true;
        float moved = 0;
        for (int i = 0; i < 3; ++i) moved += (at[i] - m.from[i]) * (at[i] - m.from[i]);
        if (moved > 4.f * 4.f) {
            g_objects.LetGo(m.key, now);
            return false;
        }
    }
    if (near2 < 10.f * 10.f && now - m.told < 20000) return true;  // York stands there: once he has gone
    if (slides) {
        if (does != 1) return now - m.told < 20000;  // (it falls)
        const float part = left > 60.f * 60.f || (rested && left < 0.04f) ? 1.f : 0.15f;
        for (int i = 0; i < 3; ++i) at[i] = at[i] + way[i] * part, *(volatile float*)(thing + 0x3B0 + 4 * i) = at[i];
        if (crate && part == 1.f) for (int i = 0; i < 3; ++i) turn[i] = place[4 + i];
        return true;
    }
    if (!rested) return true;
    for (int i = 0; i < 3; ++i) {
        at[i] = *(volatile float*)(thing + 0x3B0 + 4 * i) = to[i];
        if (!plain) turn[i] = place[4 + i];
    }
    ((void(THISCALL*)(void*, int, int))(uintptr_t)0x6BABF0)(thing, 1, 0);  // its matrices first: the new body is built from them
    ((void(THISCALL*)(void*, int))(uintptr_t)0x6C1430)(thing, 0);
    ((void(THISCALL*)(void*, int))(uintptr_t)0x6C2020)(thing, 0);
    ((void(THISCALL*)(void*))(uintptr_t)0x718F00)(thing);
    arrive();
    m.done = StampNow();
    if (Say()) Log("story: the thing %u (kind %08X) lies elsewhere for another player, it is put there", m.key >> 16, table);
    return true;
}
// The marks every kind of thing has in its record (5C8C40 reads them when a thing is made): gone, hidden, a lamp's colour and the like.
void ThingMarked(u16 id, u32 bits) {
    u8* thing = ThingOf(id);
    if (!thing) return;
    const u8* record = ((const u8*(THISCALL*)(void*, void*))(uintptr_t)0x455620)(Game(), thing);
    if (!record) return;
    const u32 now = *(const volatile u32*)(record + 4);
    if ((bits & 0x200000u) && !(now & 0x200000u)) {  // hidden by a script, and shown again
        ((void(THISCALL*)(void*, int))(uintptr_t)0x45FC80)(thing, 1);
        ((void(THISCALL*)(void*, int))(uintptr_t)0x45FCC0)(thing, 1);
    }
    if ((bits & 0x400000u) && !(now & 0x400000u)) ((void(THISCALL*)(void*, int))(uintptr_t)0x45FC30)(thing, 1);
    if ((bits & 0x8000000u) && !(now & 0x8000000u)) ((void(THISCALL*)(void*, int, int))(uintptr_t)0x6BB180)(thing, 1, 0);  // stopped, and goes on (message 0Dh)
    if (!(now & bits)) return;
    if (Say()) Log("story: the thing %u (kind %08X) is marked %08X by another player, here too", id, *(volatile u32*)thing, now & bits);
    ((void(THISCALL*)(void*))(uintptr_t)0x5C8C40)(thing);
}
// What the rest of a record says is each kind's own affair. Most kinds have a message for it, the one the scripts send (19h with a number:
// 64h open, 65h close, 6Ah on, 6Bh off), and it is sent here only when this game's thing is not that way already. The others keep a
// plain number, or are taken out of the world. `bits`: which flags of the record are new.
void ThingSay(u8* thing, u32 time, u32 what, u32 third, u32 fourth) {
    const u32 handler = *(volatile u32*)(thing + 0x44);
    u32 say[6] = {time, what, third, fourth, 0, 0};
    if (handler) ((void(__cdecl*)(void*, int, void*))(uintptr_t)handler)(thing, 0x19, say);
}
// A barrier or a set the files switch on, switched off by a script: the game keeps an empty record of it, which says nothing to the
// others. It gets a mark of the mod's own (net::StoryObjects::kOffMark), and that goes the way of every other flag.
struct Bar { u8* thing; bool theirs; } g_bars[8];  // the bars that are on; theirs = another player's game has put it up, or it stood there when York came
void BarNow(u8* thing, bool on, bool theirs) {
    Bar* free = nullptr;
    for (Bar& b : g_bars) {
        if (b.thing == thing) {
            if (!on) b.thing = nullptr;
            return;
        }
        if (!b.thing && !free) free = &b;
    }
    if (on && free) *free = {thing, theirs};
}
bool Switched(const u8* thing) {  // is it on now?
    const u32 table = *(const volatile u32*)thing;
    return table == 0x77AE8C ? thing[0x4B1] != 0 : table == 0x77AF3C ? thing[0x466] != 0 : (*(const volatile u32*)(thing + 0x434) & 2) != 0;
}
// A fight bars the way out. Where it is another player's fight, its bar must not keep this York out: he goes through to him.
void BarredStep(DWORD now) {
    static net::BarredWay way;
    static DWORD lastAt = 0;
    static int to = -1;
    const u8* york = Player();
    bool behind = false;
    if (york && FreePlay() && !Seated(york) && !g_pull && (!lastAt || now - lastAt > 5000)) {
        const float me[3] = {*(const volatile float*)(york + 0x58), *(const volatile float*)(york + 0x5C), *(const volatile float*)(york + 0x60)};
        const u32 here[3] = {Zone(0), Zone(1), Zone(2)};
        for (Bar& b : g_bars) {
            if (!b.thing || !b.theirs || behind) continue;
            const float bar[3] = {*(const volatile float*)(b.thing + 0x58), *(const volatile float*)(b.thing + 0x5C), *(const volatile float*)(b.thing + 0x60)};
            NetPeerState s;
            for (int n = 0; n < net::kMaxPlayers && !behind; ++n)
                if (n != NetMyNumber() && NetCoopPlayer(n, &s) && !s.inCar && !s.passenger && s.zone[1] == here[1] && net::SamePlace(s.zone, here) && net::BarredWay::Behind(me, bar, s.pos)) {
                    behind = true;
                    to = n;
                }
        }
    }
    if (!way.Look(behind, now)) return;
    NetPeerState s;
    if (!NetCoopPlayer(to, &s)) return;
    const bool dark = Dark(to, now);
    if (!RoomFor(s.zone[2], "a barred way") || !dark) return;
    lastAt = (now ? now : 1u);
    way.since = 0;
    NetPutYork((u8*)york, s.pos, s.yaw);
    if (Say()) Log("story: the way is barred by player %d's fight, York goes through to him", to);
}
void SwitchesStep() {
    static struct { u8* thing; bool on; } was[24];
    static DWORD last = 0;
    static u32 place = 0xFFFFFFFFu;
    const DWORD now = GetTickCount();
    const u32 here = (u32)Zone(0) | (u32)Zone(1) << 8;
    if (now - last < 200 && here == place) return;
    last = now;
    const int count = *(volatile int*)(uintptr_t)0x1437A28;
    if (!*(volatile u8*)(uintptr_t)0x1437A24 || count < 0 || count > 4000) return;
    const bool came = here != place;
    if (came) {
        for (auto& w : was) w.thing = nullptr;
        for (Bar& b : g_bars) b.thing = nullptr;
    }
    place = here;
    bool stands[8] = {};
    decltype(was) seen = {};
    int n = 0;
    for (int i = 0; i < count && n < 24; ++i) {
        u8* thing = *(u8* volatile*)(uintptr_t)(0x143C078 + 4 * i);
        if (!thing) continue;
        const u32 table = *(volatile u32*)thing;
        if (table != 0x77AE8C && table != 0x77AF3C && table != 0x77DB14) continue;
        seen[n].thing = thing;
        seen[n].on = Switched(thing);
        if (table != 0x77DB14) {
            bool known = false;
            for (const auto& w : was) known = known || w.thing == thing;
            BarNow(thing, seen[n].on, !known);  // (a new one that is on already: put up before York came)
            for (int k = 0; k < 8; ++k) stands[k] = stands[k] || g_bars[k].thing == thing;
        }
        for (const auto& w : was)
            if (w.thing == thing && w.on != seen[n].on)
                if (u8* record = ((u8*(THISCALL*)(void*, void*))(uintptr_t)0x455620)(Game(), thing)) {
                    if (seen[n].on) *(volatile u32*)(record + 4) &= ~net::StoryObjects::kOffMark;
                    else *(volatile u32*)(record + 4) |= net::StoryObjects::kOffMark;
                }
        ++n;
    }
    for (int i = 0; i < 24; ++i) was[i].thing = seen[i].thing, was[i].on = seen[i].on;
    for (int k = 0; k < 8; ++k)
        if (!stands[k]) g_bars[k].thing = nullptr;
}
// Damaged, not broken yet: every kind that breaks goes through two stages, and the first comes when its strength is down to a bound.
// So its strength is put there and it gets a blow of no weight, which draws the cracks, sounds and writes the record by itself.
void ThingCracked(u8* thing, u32 id) {
    static const struct { u32 table; u16 stage, strength, bound; } kinds[] = {
        {0x77B4E4, 0x500, 0x4FA, 0x4FE}, {0x77C564, 0x458, 0x45C, 0x45E}, {0x77C614, 0x458, 0x45E, 0x45C}, {0x77C824, 0x6B9, 0x6BA, 0x6BE}, {0x77C404, 0x45E, 0x458, 0x45C},
        {0x77F1EC, 0x458, 0x45A, 0x45E}, {0x77F3A4, 0x6C0, 0x6BA, 0x6BE}, {0x77C1F4, 0x464, 0x45E, 0x462}, {0x77C144, 0x464, 0x45E, 0x462}};
    const u32 table = *(volatile u32*)thing;
    for (const auto& k : kinds) {
        if (k.table != table || *(volatile u8*)(thing + k.stage)) continue;
        const short bound = *(volatile short*)(thing + k.bound);
        if (bound < 1) return;  // (it breaks at one blow)
        *(volatile short*)(thing + k.strength) = bound;
        Hit h = {};
        for (int i = 0; i < 3; ++i) h.pos[i] = *(volatile float*)(thing + 0x58 + 4 * i);
        h.pos[3] = 1.f;
        h.dir[1] = 1.f;  // (as its own message 7Bh fills it)
        ((void(THISCALL*)(void*, u32, void*))(uintptr_t)*(volatile u32*)(uintptr_t)(table + 0xA4))(thing, 0x1C, &h);
        if (Say()) Log("story: the thing %u (kind %08X) is damaged by another player, here too", id, table);
    }
}
void ThingTold(u16 id, u32 bits) {
    u8* thing = ThingOf(id);
    if (!thing) return;  // (not made yet: it will be made so)
    u8* record = ((u8*(THISCALL*)(void*, void*))(uintptr_t)0x455620)(Game(), thing);
    if (!record) return;
    const u32 table = *(volatile u32*)thing, flags = *(volatile u32*)(record + 4), word = *(volatile u32*)(record + 8);
    if ((bits & flags & 1u) && !(flags & 2u) && Breaks(thing)) return ThingCracked(thing, id);
    const auto state = [thing] { return *(volatile u32*)(thing + 0x434); };
    const bool on = (flags & 1) != 0, off = !on && (flags & net::StoryObjects::kOffMark);
    switch (table) {
        case 0x77ADDC: {  // two wings that open: a cupboard; how far, in degrees
            if (!(bits & 1)) return;
            const bool open = (state() & 5) && !(state() & 2);
            if (on == open) return;
            *(volatile u32*)(thing + 0x434) &= on ? ~2u : ~1u;  // (the game itself never turns one round half-way)
            ThingSay(thing, 0, on ? 0x64u | (word & 0xFFFF) << 16 : 0x65u);
            break;
        }
        case 0x77DE84: {  // goes up, and down
            if (!(bits & 1)) return;
            const float up = *(volatile float*)(thing + 0x458), full = *(volatile float*)(thing + 0x460);
            const bool risen = !(state() & 2) && ((state() & 1) || (full > 0 && up >= full * 0.5f));
            if (on == risen) return;
            ThingSay(thing, 60, on ? 0x64u : 0x65u);
            break;
        }
        case 0x77AE8C:  // the way barred, and free
            if (!(on || off) || on == Switched(thing)) return;  // (neither: the record says nothing of it)
            BarNow(thing, on, true);
            ThingSay(thing, 0, on ? 0x6Au : 0x6Bu);
            break;
        case 0x77AF3C:  // the same, over a door
            if (!(on || off) || on == Switched(thing)) return;
            BarNow(thing, on, true);
            ThingSay(thing, 0, on ? 0x6Au : 0x6Bu);
            break;
        case 0x77D7A4:  // runs, and stands
            if (!(bits & 1) || on == ((state() & 1) != 0)) return;
            ThingSay(thing, 0, on ? 0x6Au : 0x6Bu);
            break;
        case 0x77DB14: {  // a set that is on or off (10h)
            const bool lit = (flags & 0x10) != 0;
            if ((bits & (0x10 | net::StoryObjects::kOffMark)) && (lit || (bits & 0x10) || (flags & net::StoryObjects::kOffMark)) && lit != Switched(thing)) {
                const u32 picture = (u32)ShownNow(thing);
                ThingSay(thing, 0, lit ? 0x6Au | (picture < 4 ? picture << 16 : 0) : 0x6Bu);
                for (Shown& s : g_shown) if (s.thing == thing) s.was = ShownNow(thing);
            }
            break;  // (which picture: ShownTold)
        }
        case 0x7787FC: return;  // turned by so much: ShownTold
        case 0x77D6F4: *(volatile u32*)(thing + 0x7C) = word; return;  // which way it is turned
        case 0x77DA64: *(volatile u32*)(thing + 0x80) = word; return;  // how it hangs
        case 0x77D644:                                                 // goes where the thing it belongs to is
            for (int i = 0; i < 3; ++i) *(volatile u32*)(thing + 0x58 + 4 * i) = *(volatile u32*)(record + 8 + 4 * i);
            *(volatile u32*)(thing + 0x458) = 1;
            return;
        case 0x77B7A4:  // tilted, for good (596830 does it by degrees and calls its script at the end: that one is told by itself)
            if (!(flags & 0x4000000u) || (state() & 2)) return;
            *(volatile u32*)(thing + 0x78) = *(const volatile u32*)(uintptr_t)0x76E86C;
            *(volatile u32*)(thing + 0x470) = 0;
            break;
        case 0x77BB14:  // comes to be seen
            if (!(flags & 0x4000000u) || (state() & 2) || *(volatile float*)(thing + 0x458) >= 1.f) return;
            ThingSay(thing, 0, 0x64u);
            break;
        case 0x77E094: {  // hangs until it is hit: the hit itself, which looks at the record first (5A1820)
            if (!(flags & 0x4000000u) || (state() & 7)) return;
            static u32 nothing[24];
            *(volatile u32*)(record + 4) = flags & ~0x4000000u;
            EmptiedBy(thing);
            ++g_dropsHeld;
            ((void(THISCALL*)(void*, u32, void*))(uintptr_t)0x5A1820)(thing, 0x1C, nothing);
            --g_dropsHeld;
            break;
        }
        case 0x77B854:  // a thing that goes down for good: started as its own message 6Ch does it (5BF1D0)
            if (!(bits & flags & 0x4000000u) || (state() & 0xE)) return;
            *(volatile u32*)(thing + 0x434) = 2;
            break;
        case 0x77BD24:
        case 0x77C4B4:
            if (table == 0x77BD24 && *(volatile u32*)(thing + 0x424) == 1) return;  // (that one stays for good)
            if (table == 0x77C4B4 && (bits & flags & 2u) && (state() & 7) == 2) {   // this York still pushes the crate that fell down elsewhere
                Changed(nullptr, kThingTold, (u32)Zone(0) | (u32)Zone(1) << 8 | (u32)id << 16, bits);
                return;
            }
            [[fallthrough]];
        case 0x77CB94:
        case 0x77CAE4:
        case 0x77CDA4:
        case 0x77CCF4:
        case 0x778B9C:  // knocked over and gone after a while: the thing leaves the world as it does by itself (57BFA0 and its like)
            if (!(bits & flags & 2u) || (*(volatile u32*)(thing + 0xDC) & 0x60u) == 0x60u) return;
            ((void(THISCALL*)(void*))(uintptr_t)0x718F00)(thing);
            ((void(THISCALL*)(void*))(uintptr_t)0x6BAB20)(thing);
            break;
        default:
            if ((bits & 0xFFFF) && !Breaks(thing) && table != 0x77B9B4 && Say())
                Log("story: the thing %u (kind %08X) is changed (%X) by another player, here on the next visit", id, table, flags);
            return;
    }
    if (Say()) Log("story: the thing %u (kind %08X) is changed (%X) by another player, here too", id, table, flags);
}
void ChangesStep() {
    for (Moving& m : g_moving)
        if (m.on) m.on = MovingStep(m);
    const int n = g_changeCount;
    if (!n) return;
    g_changeCount = 0;
    bool locks = false;
    for (int i = 0; i < n; ++i) {
        const Change c = g_change[i];
        if ((c.key & 0xFF) != (u32)Zone(0) || (c.key >> 8 & 0xFF) != (u32)Zone(1)) continue;
        const u16 id = (u16)(c.key >> 16);
        u32 said[net::StoryObjects::kWords];
        // (it may have waited for this game to come into play, and some kinds write their own state into the record at every update)
        if (c.list == kThingTold) g_objects.Said(c.key, said, true);
        if (c.list == 0) DoorTurned(id, c.state);
        else if (c.list == 1 || c.list == 2) ItemGone(id, c.list == 2);
        else if (c.list == 3) locks = true;
        else if (c.list == kThingBroke) ThingBroke(id);
        else if (c.list == kDoorSwing) DoorSwung(id, c.state);
        else if (c.list == kThingMoved) ThingMoved(c.key);
        else if (c.list == kThingMarked) ThingMarked(id, c.state);
        else if (c.list == kThingTold) ThingTold(id, c.state);
        else LampTurned(id, c.state);
    }
    if (!locks) return;
    ((void(THISCALL*)(void*, int))(uintptr_t)0x454110)(Game(), 0);  // the locks as the table has them, the way a place begins
    ((void(__cdecl*)())(uintptr_t)0x5E71A0)();
    if (Say()) Log("story: a lock was changed by another player, the doors here follow");
}

// What this game itself says of them, when it is the server: it speaks as one of the players (StoryLastWord).
void ThingTell(void*, const StoryMsg& m) {
    if (Server() && !(m.a & 0xFF)) g_lastWord.Spoke(m.b, 0, GetTickCount());
    Tell(nullptr, m);
}
u32 WordOfKey(const StoryMsg& m) { return m.b ^ (u32)m.a << 28 ^ 0x5A000000u; }
void KeyTell(void*, const StoryMsg& m) {
    if (Server()) g_lastWord.Spoke(WordOfKey(m), 0, GetTickCount());
    Tell(nullptr, m);
}
void Bind(u8* base) {
    g_base = base;
    g_state.Bind(kShared, sizeof kShared / sizeof kShared[0], base, Server(), Tell, Wrote, nullptr);
    g_lists.Bind(kKeyed, sizeof kKeyed / sizeof kKeyed[0], base, KeyTell, Changed, nullptr);
    g_objects.Bind(base + kObjectsOff, ThingTell, nullptr);
    g_lastWord.Clear();
    g_dropTolds = 0;
    g_objects.HeldBy(OnItsWay);
    for (Moving& m : g_moving) m.on = false;
    g_changeCount = 0;
    const StoryPlay::Game game = {nullptr, Tell, Wish, Ready, Start, Alive, SkipRun, MirrorOn};
    g_once.Clear();
    g_fall.Clear();
    g_play.Bind(game, NetMyNumber() < 0 ? 0 : NetMyNumber());
    for (Child& c : g_child) c.id = 0;
    for (Page& p : g_page) p.on = false;  // (the numbers of the events begin anew too)
    for (Page& p : g_filmSkip) p.on = false;
    g_press.at = g_skipPressed = 0;
    g_gotCount = 0;
    for (Reads& r : g_reads) r.at = 0;
    for (Later& l : g_later) l.on = false;
    g_turnOn = false;
    g_keysCount = 0;
    g_keysLost = g_retelling = false;
    g_bound = true;
    ShiftNow();
    if (base == Game()) g_state.Adopt();  // (the items may lie aside)
}

void TakeKey(const StoryMsg& m) {
    if (m.kind == kStKeysBegin) {
        if (g_base == g_block) {
            g_lists.Empty();
            g_objects.Empty();
        } else {  // this game runs with them: what the server does not name goes at the end
            g_lists.Retell();
        }
        g_retelling = true;
        return;
    }
    if (m.kind == kStReady) {
        if (g_retelling && g_base != g_block) g_lists.Retold();
        g_retelling = false;
        return;
    }
    const bool fresh = g_lists.Take(m);
    if (!fresh || !Server()) return;
    const bool clash = g_lastWord.Spoke(WordOfKey(m), m.who, GetTickCount());
    for (int n = 1; n < net::kMaxPlayers; ++n)
        if (n != m.who || clash) NetStoryTell(n, m);
}
void KeyStep(const StoryMsg& m) {  // (a mirrored scene has the lists as they were when it began)
    if (!g_play.Mirroring() || !g_live) TakeKey(m);
    else if (g_keysCount < (int)(sizeof g_keysHeld / sizeof g_keysHeld[0])) g_keysHeld[g_keysCount++] = m;
    else g_keysLost = true;
}
void AfterMirror() {
    for (int i = 0; i < g_keysCount; ++i) TakeKey(g_keysHeld[i]);
    g_keysCount = 0;
    if (g_keysLost && !Server()) RunTell(false);  // (there was no room for all of them: told again)
    g_keysLost = false;
}

// ---- the chapter
void ReadPicks(const u8* g, u8 p[3]) {
    p[0] = g[0xCED66];
    p[1] = g[0xCED67];
    p[2] = g[0x8CA11];
}
void ChapterTell(int to) { Send(kStChapter, 0, g_chapter | (u32)g_sub << 8, g_picks[0] | (u32)g_picks[1] << 8 | (u32)g_picks[2] << 16, 0, to); }
void ChapterLook(bool quiet) {
    const u8* g = Game();
    if (g[0x8C609] == g_chapterHere && g[0x8C60A] == g_subHere) return;
    g_chapterHere = g[0x8C609];
    g_subHere = g[0x8C60A];
    if (quiet) return;
    g_chapter = g_chapterHere;
    g_sub = g_subHere;
    ReadPicks(g, g_picks);
    Log("story: chapter %u, part %u from here", g_chapter, g_sub);
    ChapterTell(-1);
}
void ChapterApply() {
    u8* g = Game();
    if ((g[0x8C609] == g_chapter && g[0x8C60A] == g_sub) || g_play.Mirroring() || !FreePlay()) return;
    void* npcs = ((void*(__cdecl*)())(uintptr_t)0x4AD980)();
    void* weather = *(void* volatile*)(uintptr_t)0xBDA0F4;
    void* timer = *(void* volatile*)(uintptr_t)0xBE1EA0;
    if (!npcs || !weather || !timer) return;
    Log("story: chapter %u.%u -> %u.%u", g[0x8C609], g[0x8C60A], g_chapter, g_sub);
    // what the script's command does (42F3C0), with the other game's picks instead of new ones
    if (g[0x8C609] != g_chapter) {
        ((void(THISCALL*)(void*, u32))(uintptr_t)0x4526D0)(g, g_chapter);
        ((void(THISCALL*)(void*, u32))(uintptr_t)0x44F7E0)(g, g_sub);
        ((void(THISCALL*)(void*))(uintptr_t)0x4722B0)(weather);
        ((void(THISCALL*)(void*))(uintptr_t)0x472C70)(weather);
        ((void(THISCALL*)(void*, int, int))(uintptr_t)0x4735F0)(weather, *(volatile int*)((u8*)timer + 0xC), 1);
        ((void(__cdecl*)())(uintptr_t)0x4AECA0)();
        g[0xCED66] = g_picks[0];
        g[0xCED67] = g_picks[1];
        g[0x8CA11] = g_picks[2];
    } else {
        ((void(THISCALL*)(void*, u32))(uintptr_t)0x44F7E0)(g, g_sub);
    }
    ((void(THISCALL*)(void*))(uintptr_t)0x4AEF10)(npcs);
    ((void(THISCALL*)(void*, u32))(uintptr_t)0x4B5430)(npcs, 5);
    g_chapterHere = g_chapter;
    g_subHere = g_sub;
}

// ---- the beginning, from the server
void BeginTell(int n, bool all) {
    u8* g = Game();
    const u8* p = Player();
    if (all) {
        const u8 picks[3] = {g[0xCED66], g[0xCED67], g[0x8CA11]};
        Send(kStBegin, g_run, (Zone(0) & 0xFF) | (Zone(1) & 0xFF) << 8 | (Zone(2) & 0xFF) << 16 | (*(volatile u32*)(g + kRecordTo) & 0xFF) << 24,
             1u | (u32)(g[0x8C60B] & 0x7F) << 8 | (u32)g[0x8C609] << 16 | (u32)g[0x8C60A] << 24, picks[0] | (u32)picks[1] << 8 | (u32)picks[2] << 16 | (u32)g[0x8C608] << 24, n);
        Send(kStBeginAt, g_run, *(volatile const u32*)(p + 0x58), *(volatile const u32*)(p + 0x5C), *(volatile const u32*)(p + 0x60), n);
        const u8* timer = *(const u8* volatile*)(uintptr_t)0xBE1EA0;
        u32 clock = 7 * 3600;
        if (timer) clock = (u32)(*(volatile const int*)(timer + 0xC) * 3600 + *(volatile const int*)(timer + 0x10) * 60 + *(volatile const int*)(timer + 0x14));
        Send(kStBeginTo, g_run, *(volatile const u32*)(p + 0x7C), clock, (u32)(timer ? *(volatile const int*)(timer + 8) : 0), n);
    }
    To to = {n};
    g_state.TellAll(TellOne, &to);
    Send(kStKeysBegin, g_run, 0, 0, 0, n);
    g_lists.TellAll(TellOne, &to);
    const int left = g_objects.TellAll(GetTickCount(), (u16)((Zone(0) & 0xFF) | (Zone(1) & 0xFF) << 8), 3500 - (int)NetStoryWaiting(n), TellOne, &to);
    if (left) Log("story: %d things of other places did not fit in, they stay as player %d's game has them", left, n);
    ChapterTell(n);
    Send(kStReady, g_run, 0, 0, 0, n);
    Log("story: player %d is told the %s (run %u, %u records wait)", n, all ? "beginning" : "state", g_run, NetStoryWaiting(n));
}

float Number(u32 bits, float most) {
    const float f = net::StoryFloat(bits);
    return f > -most && f < most ? f : 0.f;
}
bool ZoneOk(const u8 z[4]) { return LevelIs(z[0], z[1]) && z[2] < 0x40; }

// ---- a caller's game goes into the server's
bool WantsLaunch() { return NetMode() == kNetClient && !g_away && g_on && g_run && g_myRun != g_run && (g_launchNew || (g_haveBegin && g_haveAll && g_begin.run == g_run)); }

// From inside the game to the title, by the block of the game's own soft restart (502FC4..50309A) without its saving.
void LeaveGame() {
    u8* g = Game();
    Log("story: this game is left for the shared one");
    NetLevelGoes("another game begins");
    g_live = false;
    g_left = true;
    *(volatile u32*)(uintptr_t)0xBE1EBC = 0;
    *(volatile u32*)(uintptr_t)0x13936F8 |= 0x200u;
    *(volatile u8*)(uintptr_t)0xBE5EEC = 0;
    ((void(THISCALL*)(void*, int, int, int))(uintptr_t)0x4094C0)(((void*(__cdecl*)())(uintptr_t)0x4092E0)(), 1, 0, 0);
    void* sound = ((void*(__cdecl*)())(uintptr_t)0x4183D0)();
    for (int i = 0; i < 3; ++i) ((void(THISCALL*)(void*, int, int))(uintptr_t)0x46B100)(sound, i, 0);
    ((void(THISCALL*)(void*, int))(uintptr_t)0x4ACA20)(((void*(__cdecl*)())(uintptr_t)0x4AD980)(), 0);
    u8* ev = Ev();
    ((void(THISCALL*)(void*))(uintptr_t)0x433440)(ev);
    *(volatile u32*)(ev + 0x308C) = 0;
    *(volatile u32*)(ev + 0x3090) = 0;
    *(volatile u32*)(g + 0x8C5EC) &= ~0x2000000u;
    ((void(THISCALL*)(void*, int))(uintptr_t)0x446AF0)(ev, 9);
    *(volatile u32*)(uintptr_t)0xBE1EB8 = 1;
    *(volatile u32*)(uintptr_t)0xBE1EB4 = 0;
}

// ---- the F7 mark is everybody's: whoever sets it or takes it away does it for all (waypoint.cpp keeps it)
void MarkSend(const WaypointMark& w, int to) {
    const int y = w.pos[1] < -32000.f ? -32000 : w.pos[1] > 32000.f ? 32000 : (int)w.pos[1];
    const u32 node = w.node >= 0 && w.node < 0xFFFF ? (u32)w.node + 1u : 0u;
    Send(kStMark, (u16)((w.on ? 1u : 0u) | ((u32)w.area & 0x7Fu) << 1 | ((u32)w.floor & 0xFFu) << 8), net::StoryBits(w.pos[0]), ((u32)y & 0xFFFFu) | node << 16, net::StoryBits(w.pos[2]), to);
}
void MarkTell(int to) {
    WaypointMark w;
    if (WaypointGet(&w) && w.on) MarkSend(w, to);
}
void MarkStep() {
    WaypointMark w;
    if (WaypointMine(&w)) MarkSend(w, -1);
}
void MarkHeard(const StoryMsg& m) {
    WaypointMark w = {};
    w.on = (m.a & 1u) != 0;
    w.area = (int)(m.a >> 1 & 0x7Fu);
    w.floor = (int)(signed char)(m.a >> 8);
    w.pos[0] = Number(m.b, 200000.f);
    w.pos[1] = (float)(short)(m.c & 0xFFFFu);
    w.pos[2] = Number(m.d, 200000.f);
    w.node = (int)(m.c >> 16) - 1;
    if (w.area >= 0x60) return;
    WaypointSet(w);
    if (Say()) Log("story: player %d %s the mark, %d %d (area %d)", m.who, w.on ? "sets" : "takes away", (int)w.pos[0], (int)w.pos[2], w.area);
}

// ---- what another player got: this game shows it as well, in its own way
typedef void*(THISCALL* GotFn)(void* screen, int item, int count, u8 flag);
GotFn g_gotWas = nullptr;
bool g_gotShow = false;
bool WindowOpen() {
    const u8* msg = *(const u8* volatile*)(uintptr_t)0xBDA000;
    return msg && *(volatile const int*)(msg + 0x120A8) >= 0;
}
void* THISCALL GotHook(void* screen, int item, int count, u8 flag) {
    if (g_on && g_live && !g_gotShow && item > 0 && item < 379 && count > 0) {
        const int root = RootOf(g_nowProcess);
        // (a script everybody runs shows it in every game by itself)
        if (!g_inScripts || (g_play.Own(root) < 0 && g_play.Mirror(root) < 0)) Send(kStGot, (u16)item, (u32)(count > 999 ? 999 : count), 0, 0);
    }
    return g_gotWas(screen, item, count, flag);
}
void GotStep() {
    if (!g_gotCount || !FreePlay() || WindowOpen() || ui::IsOpen() || *(volatile u8*)(uintptr_t)kMenuOpenVa || *(volatile u8*)(uintptr_t)0x147693C) return;
    u8* p = Player();
    if (*(volatile u32*)(p + 0x654) == 0x40 || (*(volatile u32*)(uintptr_t)kActionGateVa & 0x268u)) return;
    const Got g = g_got[0];
    for (int i = 1; i < g_gotCount; ++i) g_got[i - 1] = g_got[i];
    --g_gotCount;
    if (g.screen && !Seated(p)) {  // a card, or the first of its kind: the game's own screen with its picture
        g_gotShow = true;
        ((GotFn)(uintptr_t)kSiteStoryGot.va)((void*)(uintptr_t)0x1470F28, g.id, g.count, 0);
        g_gotShow = false;
    } else {
        *(volatile int*)(Game() + 8 + 4 * g.id) = g.count;  // the game's queue of "obtained" lines (454590)
    }
    if (Say()) Log("story: item %d, which another player got, is shown here (%s)", g.id, g.screen ? "its screen" : "a line");
}

// ---- what a player reads by himself: he examined something, or talks where no scene is shown. The others beside him see the text.
void ReadsStep(DWORD now) {
    static u32 told = 0, toldLine = 0;
    static DWORD toldAt = 0;
    const u8* msg = *(const u8* volatile*)(uintptr_t)0xBDA000;
    const int id = msg ? *(volatile const int*)(msg + 0x120A8) : -1;
    const u32 st = *(volatile u32*)(Player() + 0x654), line = msg ? *(volatile const u32*)(msg + 0x120AC) & 0xFFFFu : 0;
    const bool reads = id > 0 && id < 0xFFFF && id != 0x3B70 && id != 0x3B73 && MirrorScene() < 0 && OwnScene() < 0 &&
                       (st == 0x45 || st == 0x46 || (*(volatile u32*)(Ev() + 0x44) & 0x10u) || !FreePlay());
    const u32 want = reads ? (u32)id : 0;
    if (want == told && (!want || (line == toldLine && now - toldAt < 2000))) return;
    Send(kStText, (u16)(want ? want : told), line | (want ? 0x10000u : 0u), (Zone(0) & 0xFF) | (Zone(1) & 0xFF) << 8 | (Zone(2) & 0xFF) << 16, 0);
    if (want && want != told && Say()) Log("story: this player reads text %u, the others beside him see it", want);
    told = want;
    toldLine = line;
    toldAt = now;
}
// ... and hear it, from where he stands. The voice of a text is a file with the text's own number (46A430), and bit 8000h of the text
// says that it has one. The number came over the wire: a text this game has not got is not asked for.
void ReadsHear() {
    static struct { u16 id; int voice; } on[net::kMaxPlayers];  // voice: the game's handle + 1, 0 = none
    const u8* msg = *(const u8* volatile*)(uintptr_t)0xBDA000;
    const u8* texts = msg ? *(const u8* volatile*)(msg + 0x44) : nullptr;
    const u32 zone = (Zone(0) & 0xFF) | (Zone(1) & 0xFF) << 8 | (Zone(2) & 0xFF) << 16;
    const DWORD now = GetTickCount();
    for (int n = 0; n < net::kMaxPlayers; ++n) {
        const Reads& r = g_reads[n];
        const bool reads = r.at && now - r.at <= 5000 && r.zone == zone && n != NetMyNumber() && texts && FreePlay() && !WindowOpen() && MirrorScene() < 0 && OwnScene() < 0;
        const u16 id = reads ? r.id : (u16)0;
        if (id == on[n].id) continue;
        void* sounds = ((void*(__cdecl*)())(uintptr_t)0x4183D0)();
        if (on[n].voice) ((void(THISCALL*)(void*, int, int))(uintptr_t)0x46B0E0)(sounds, on[n].voice - 1, 0);
        on[n] = {id, 0};
        NetPeerState s;
        if (!id || id >= *(const u32*)(texts + 8) || !NetCoopPlayer(n, &s)) continue;
        const u32 at = *(const u32*)(texts + 12 + 4 * id);
        if (!at || !(*(const u16*)(texts + at + 4) & 0x8000u)) continue;
        const float from[3] = {s.pos[0], s.pos[1] + 15.f, s.pos[2]};
        const int voice = ((int(THISCALL*)(void*, int, const float*, int, int))(uintptr_t)0x46B050)(sounds, id, from, 0, 0);
        on[n].voice = voice == -1 ? 0 : voice + 1;
        if (Say()) Log("story: the voice of text %u, which player %d reads, %s", id, n, voice == -1 ? "is not to be had here" : "is heard from where he stands");
    }
}
DWORD g_lineAt = 0;  // when the game drew the line about a skip itself
typedef void(__cdecl* WindowFn)(void* task, u32 what);
WindowFn g_windowWas = nullptr;
void ReadsDraw() {
    if (!g_on || !g_live || !FreePlay() || WindowOpen() || MirrorScene() >= 0 || OwnScene() >= 0 || ui::IsOpen()) return;
    u8* msg = *(u8* volatile*)(uintptr_t)0xBDA000;
    const u8* texts = msg ? *(const u8* volatile*)(msg + 0x44) : nullptr;
    if (!texts) return;
    const u32 zone = (Zone(0) & 0xFF) | (Zone(1) & 0xFF) << 8 | (Zone(2) & 0xFF) << 16;
    const DWORD now = GetTickCount();
    for (int n = 0; n < net::kMaxPlayers; ++n) {
        const Reads& r = g_reads[n];
        if (!r.at || now - r.at > 5000 || r.zone != zone || n == NetMyNumber()) continue;
        NetPeerState s;
        if (!NetCoopPlayer(n, &s)) continue;
        const u8* p = Player();
        const float x = *(volatile const float*)(p + 0x58) - s.pos[0], z = *(volatile const float*)(p + 0x60) - s.pos[2];
        if (!Zone(1) && x * x + z * z > 250.f * 250.f) continue;
        // the number came over the wire: only a record this game has, and a line of it (MES: count at +8, offsets from +0Ch)
        if (r.id >= *(const u32*)(texts + 8)) continue;
        const u32 at = *(const u32*)(texts + 12 + 4 * r.id);
        if (!at || r.line >= *(const u16*)(texts + at + 2)) continue;
        const float left = (float)*(volatile int*)(uintptr_t)0x885890 + (float)*(volatile double*)(uintptr_t)0x772268, top = *(volatile float*)(uintptr_t)0x772254;
        ((int(THISCALL*)(void*, float, float, int, const float*, u32, int, int, int, float, int))(uintptr_t)0x45C9F0)(msg, left, top, 3, nullptr, r.id, 1, (int)r.line, 2, 1.0f, -1);
        return;
    }
}
void __cdecl WindowHook(void* task, u32 what) {
    g_windowWas(task, what);
    if ((what & 0xFF) != 0x12) return;
    ReadsDraw();
    wchar_t uk[120], en[120];
    if (g_on && !ui::IsOpen() && NetStorySkipLine(uk, false) && NetStorySkipLine(en, true) && GameLine(34.f, uk, en, 0.8f)) g_lineAt = StampNow();
}

struct TitleOf { DWORD at; u32 state; int cursor, sub; } g_titleOf;  // (a guest's) where the server's main menu stands

void Receive() {
    StoryMsg m;
    int from = 0;
    for (int k = 0; k < 4000 && NetStoryNext(&from, &m); ++k) {
        const bool server = Server();
        if (m.kind == kStSkipVote) {  // (the opening film is on before anybody is in play)
            if (server && !(from > 0 && from < net::kMaxPlayers && g_runOf[from] == g_run)) continue;
            g_vote.Heard(server ? from : m.who, m.b, m.a, GetTickCount());
            for (int n = 1; server && n < net::kMaxPlayers; ++n)
                if (n != from) NetStoryTell(n, m);
            continue;
        }
        // Only from those who are in this run: a guest still in the game before it (the server loaded a save) tells what is no more.
        if (server && m.kind != kStRun && !(g_live && from > 0 && from < net::kMaxPlayers && g_runOf[from] == g_run)) continue;
        if (m.kind == net::kStKey) {
            if (!g_bound) continue;
            KeyStep(m);
            continue;
        }
        if (m.kind == net::kStObject) {
            if (g_bound && g_objects.Take(m)) {
                constexpr u32 kMarks = 0xF9F00000u;  // (what 5C8C40 reads)
                const u32 key = g_objects.Broke(), moved = g_objects.Moved(), changed = g_objects.Told(), all = g_objects.Marked(), marks = all & kMarks;
                const bool here = g_live && Game() && (m.b & 0xFF) == (u32)Zone(0) && (m.b >> 8 & 0xFF) == (u32)Zone(1);
                if (here && key) Changed(nullptr, kThingBroke, key, 0);
                if (here && marks) Changed(nullptr, kThingMarked, m.b, marks);
                if (here && changed) Changed(nullptr, kThingTold, changed, all);
                if (here && moved) Changed(nullptr, kThingMoved, moved, 0);
                static bool clash[net::kMaxPlayers];  // (a record comes in parts, and all of them go the same way)
                if (server && m.who < net::kMaxPlayers && !(m.a & 0xFF)) clash[m.who] = g_lastWord.Spoke(m.b, m.who, GetTickCount());
                for (int n = 1; server && n < net::kMaxPlayers; ++n)
                    if (n != m.who || clash[n]) NetStoryTell(n, m);
            }
            continue;
        }
        if (m.kind == kStBlow) {
            if (server) BlowBy(from);
            continue;
        }
        if (m.kind < net::kStFirstOther) {
            bool pass = false;
            if (!g_bound) continue;
            if (g_state.Take(m, !server && m.who == NetMyNumber(), &pass) && pass)
                for (int n = 1; n < net::kMaxPlayers; ++n) NetStoryTell(n, m);
            continue;
        }
        if (NetFoeTake(m) || NetGamesTake(m)) {
            if (server)
                for (int n = 1; n < net::kMaxPlayers; ++n)
                    if (n != from) NetStoryTell(n, m);
            continue;
        }
        if (m.kind <= net::kStEventHere) {
            bool pass = false;
            if (!g_bound || !g_live) continue;
            g_play.Take(m, GetTickCount(), &pass);
            if (!server || !pass) continue;
            if (m.kind == net::kStEventAt) {  // the start is passed on whole, as this game took it
                for (int i = 0; i < StoryPlay::kRuns; ++i)
                    if (g_play.At(i).phase != StoryPlay::kFree && g_play.At(i).e.who == m.who && g_play.At(i).e.serial == m.a)
                        for (int n = 1; n < net::kMaxPlayers; ++n) {
                            To to = {n};
                            if (n != m.who) StoryPlay::TellStart(g_play.At(i).e, TellOne, &to);
                        }
                continue;
            }
            for (int n = 1; n < net::kMaxPlayers; ++n)
                if (n != m.who) NetStoryTell(n, m);
            continue;
        }
        switch (m.kind) {
        case kStChapter: {
            const u8 c = (u8)m.b, s = (u8)(m.b >> 8);
            if (c > 0x19 || s > 4) break;
            g_chapter = c;
            g_sub = s;
            for (int i = 0; i < 3; ++i) g_picks[i] = (u8)(m.c >> (8 * i)) & 3;
            if (server)
                for (int n = 1; n < net::kMaxPlayers; ++n)
                    if (n != m.who) NetStoryTell(n, m);
            break;
        }
        case kStPage:
        case kStSceneSkip: {
            if (server)
                for (int n = 1; n < net::kMaxPlayers; ++n)
                    if (n != m.who) NetStoryTell(n, m);
            Page& p = m.kind == kStPage ? g_page[g_pageAt++ % 24] : g_filmSkip[g_filmAt++ % 8];
            p.on = true;
            p.serial = m.a;
            p.who = m.who;
            p.id = m.b;
            p.line = m.c;
            break;
        }
        case kStDrop: {
            net::StoryDrop d;
            if (!net::UnpackDrop(m, &d)) break;
            if (server)
                for (int n = 1; n < net::kMaxPlayers; ++n)
                    if (n != m.who) NetStoryTell(n, m);
            if (g_live && InPlay() && g_dropTolds < (int)(sizeof g_dropTold / sizeof g_dropTold[0])) g_dropTold[g_dropTolds++] = d;
            break;
        }
        case kStThingDone:
            if (server)
                for (int n = 1; n < net::kMaxPlayers; ++n)
                    if (n != m.who) NetStoryTell(n, m);
            if (g_live && InPlay() && (m.b & 0xFF) == (u32)Zone(0) && (m.b >> 8 & 0xFF) == (u32)Zone(1)) Changed(nullptr, kDoorSwing, (m.b & 0xFFFFu) | (u32)m.a << 16, m.b >> 16 | (m.c & 0xFFFFu) << 16);
            break;
        case kStText:
        case kStGot:
        case kStWait:
        case kStMark: {
            if (m.who >= net::kMaxPlayers) break;
            if (server)
                for (int n = 1; n < net::kMaxPlayers; ++n)
                    if (n != m.who) NetStoryTell(n, m);
            if (!g_live || !Game()) break;
            if (m.kind == kStText) {
                g_reads[m.who] = {(m.b >> 16 & 1u) ? StampNow() : 0, m.a, m.b & 0xFFFFu, m.c};
            } else if (m.kind == kStGot) {
                if (m.a < 1 || m.a >= 379 || m.b < 1 || m.b > 999 || g_gotCount >= 8) break;
                const bool had = (Game()[0x98F5C + (m.a >> 3)] >> (m.a & 7) & 1) != 0;  // (4FDFB0; the state itself comes a moment later)
                g_got[g_gotCount++] = {m.a, (int)m.b, !had || (m.a >= 236 && m.a <= 300)};
            } else if (m.kind == kStWait) {
                const bool sane = (m.b & 0xFFu) < 0x60 && (m.b >> 8 & 0xFFu) < 8;
                const bool was = g_waits[m.who].at != 0;
                g_waits[m.who] = {m.a == 1 && sane ? StampNow() : 0, m.b & 0xFFFFFFu, Number(m.c, 200000.f), Number(m.d, 200000.f)};
                if (!was && g_waits[m.who].at && !g_wait.Waits()) {
                    wchar_t uk[120], en[120];
                    wsprintfW(uk, L"%s чекає на вас біля події. Опинитися там одразу: /come у чаті.", NetNickOf(m.who));
                    wsprintfW(en, L"%s waits for you at an event. To be there at once: /come in the chat.", NetNickOf(m.who));
                    ShowNotice(L"На вас чекають", L"You are waited for", uk, en, 6);
                }
            } else {
                MarkHeard(m);
            }
            break;
        }
        case kStPress: {
            if (m.d >= (u32)net::kMaxPlayers) break;
            if ((int)m.d != NetMyNumber()) {
                if (server) NetStoryTell((int)m.d, m);
                break;
            }
            g_press = {StampNow(), m.a, m.b, m.c & 0x0FFFFFFFu};
            break;
        }
        case kStRun:
            if (server && from > 0 && from < net::kMaxPlayers) {
                if (g_runOf[from] != m.a) g_setOut[from] = GetTickCount();
                g_runOf[from] = m.a;
                g_awayOf[from] = (m.b & 2u) != 0;
                const bool plays = (m.b & 1u) && m.a == g_run;
                if (!plays) g_liveOf[from] = 0;
                else if (!g_liveOf[from]) g_liveOf[from] = StampNow();
                if (g_live && !(m.b & 4u)) g_need[from] = m.a == g_run ? 1 : 2;
                if (g_live && g_bound && plays) g_wantsRuns[from] = true;  // the scenes that run: their starts passed him by
            }
            break;
        default:
            if (server) break;  // the rest is the server's word
            switch (m.kind) {
            case kStMode:
                if (!g_on) {
                    Log("story: the server plays a co-op story (channel %u, this game's %u)", m.b, kChannelVersion);
                    if (m.b != kChannelVersion) {
                        ShowNotice(L"Різні версії мода", L"Different versions of the mod", L"Для кооперативу потрібна однакова версія UltimateFIXDP.",
                                   L"The co-op story needs the same version of UltimateFIXDP.", 8);
                        break;
                    }
                    g_on = g_hooks;
                }
                if (g_on && m.b == kChannelVersion) RunAgain();  // (every time: he may have been away)
                break;
            case kStTitle:
                g_titleOf = {StampNow(), m.a, (int)(m.b & 0xFF), (int)(m.b >> 8 & 0xFF)};
                break;
            case kStNew:
                if (!m.a || !g_on) break;
                if (g_run != m.a) g_live = false;
                g_run = m.a;
                g_launchNew = g_myRun != g_run;
                g_haveBegin = g_haveAll = false;
                g_wantLaunchAt = GetTickCount();
                Log("story: the server begins a new game (run %u)", g_run);
                break;
            case kStBegin: {
                if (!m.a || !g_on) break;
                Begin& b = g_begin;
                b.run = m.a;
                for (int i = 0; i < 4; ++i) b.zone[i] = (u8)(m.b >> (8 * i));
                if (b.zone[2] == 0xFF) b.zone[2] = 0;  // (FFh = "no place in the record" to the game)
                b.difficulty = (u8)(m.c >> 8) & 0x7F;
                b.chapter = (u8)(m.c >> 16);
                b.sub = (u8)(m.c >> 24);
                for (int i = 0; i < 3; ++i) b.picks[i] = (u8)(m.d >> (8 * i)) & 3;
                b.episode = (u8)(m.d >> 24);
                if (!ZoneOk(b.zone) || b.chapter > 0x19 || b.sub > 4 || b.episode > 9 || b.difficulty > 3) {
                    Log("story: a beginning that cannot be: %08X %08X", m.b, m.c);
                    break;
                }
                if (g_run != m.a || (!g_live && g_myRun != m.a)) {  // (a new game he was told of and did not get into in time)
                    g_live = false;
                    if (!g_block) g_block = (u8*)VirtualAlloc(nullptr, kBlockEnd, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
                    if (!g_block) break;
                    Bind(g_block);  // (this game's own state is left alone until it goes over)
                }
                g_run = m.a;
                g_haveBegin = true;
                g_haveAll = false;
                g_launchNew = false;
                break;
            }
            case kStBeginAt: {
                const u32 w[3] = {m.b, m.c, m.d};
                for (int i = 0; i < 3; ++i) g_begin.pos[i] = Number(w[i], 200000.f);
                break;
            }
            case kStBeginTo:
                g_begin.yaw = Number(m.b, 100.f);
                g_begin.clock = m.c < 86400u ? m.c : 7 * 3600;
                break;
            case kStKeysBegin:
                if (g_bound) KeyStep(m);
                break;
            case kStReady:
                if (m.a != g_run) break;
                if (g_bound) KeyStep(m);
                g_haveAll = true;
                g_readyAt = GetTickCount();
                g_wantLaunchAt = GetTickCount();
                Log("story: everything about run %u has come (%u refused)", g_run, g_state.Refused() + g_lists.Refused() + g_objects.Refused());
                break;
            default: break;
            }
        }
    }
}

// What the server has to say to those who came, and what goes on whether a game runs or not.
void Talk() {
    if (Server()) {
        const bool on = g_wanted && g_hooks;
        if (on != g_on) {
            g_on = on;
            g_live = false;
            NetStoryOpen(on);
            for (bool& t : g_modeTold) t = false;
            for (u16& r : g_runOf) r = 0;
            for (DWORD& t : g_liveOf) t = 0;
            for (u8& n : g_need) n = 0;
            if (!g_run) g_run = (u16)(GetTickCount() | 1u);
            Log("story: the co-op story is %s", on ? "on" : "off");
        }
        if (!g_on) return;
        for (int n = 1; n < net::kMaxPlayers; ++n) {
            const bool with = NetStoryWith(n);
            if (NetStoryLost(n) || !with) {
                g_modeTold[n] = false;
                g_need[n] = 0;
                if (g_runOf[n] && g_bound) g_play.Left(n, GetTickCount());
                g_runOf[n] = 0;
                g_liveOf[n] = 0;
                g_beganAt[n] = 0;
                g_awayOf[n] = g_wantsRuns[n] = false;
            }
            if (!g_modeTold[n] && NetStoryTell(n, [] { StoryMsg m = {}; m.kind = kStMode; m.b = kChannelVersion; return m; }())) {
                g_modeTold[n] = true;  // (he answers with the run he is in, and then he is told what he lacks)
                if (!g_live && g_kind == 0 && g_run && g_liveAt == 0) Send(kStNew, g_run, 0, 0, 0, n);
            }
        }
        return;
    }
    if (NetMode() == kNetClient) {
        if (g_on && NetStoryLost(0)) RunAgain();
        return;
    }
}
void SessionStep() {
    static int mode = kNetOff;
    g_steppedAt = GetTickCount();
    const int now = NetMode();
    if (now != mode) {
        if (mode == kNetClient && g_on && g_myRun) NetSaveMoved("the co-op story is over");
        mode = now;
        g_on = g_live = g_bound = g_pull = g_away = false;
        g_haveBegin = g_haveAll = g_launchNew = false;
        g_run = g_myRun = 0;
        g_liveAt = 0;
        g_kind = 1;
        g_storedBack = 0;
        g_enterSince = 0;
        g_first.id = 0;
        for (int& e : g_enter) e = 0;
        g_play.Clear();
        g_once.Clear();
        g_vote.Clear();
        WaitClear();
        g_titleOf.at = 0;
        NetFoeForget();
        NetGamesForget();
    }
    if (now < kNetHost) return;
    Talk();
    if (g_on || now == kNetClient) Receive();
}

// A player who is not heard any more leads nothing: whoever mirrors his scene goes on alone.
void GoneStep(DWORD now) {
    static DWORD silent[net::kMaxPlayers];
    bool heard[net::kMaxPlayers];
    NetHeard(heard);
    for (int n = 0; n < net::kMaxPlayers; ++n) {
        if (heard[n] || n == NetMyNumber()) silent[n] = 0;
        else if (!silent[n]) silent[n] = (now ? now : 1u);
        else if (now - silent[n] > 6000) g_play.Left(n, now);
    }
}

// This game is in play now, in the run of the story.
void GoesLive() {
    u8* g = Game();
    if (Server()) {
        Bind(g);
        g_chapter = g_chapterHere = g[0x8C609];
        g_sub = g_subHere = g[0x8C60A];
        ReadPicks(g, g_picks);
        for (int n = 1; n < net::kMaxPlayers; ++n) g_need[n] = g_modeTold[n] ? (g_runOf[n] == g_run ? 1 : 2) : 0;
    } else {
        g_play.SetMe(NetMyNumber());
        g_chapterHere = g[0x8C609];
        g_subHere = g[0x8C60A];
    }
    g_live = true;
    SaveWorldIs(true, false);  // (a server put up in the middle of a game too: from here it is played together)
    g_liveAt = StampNow();
    g_lastLook = g_lastAudit = GetTickCount();
    if (!Server()) RunTell(true);
    Log("story: run %u is in play (%s, place %u %u %u, chapter %u.%u)", g_run, Server() ? "the server" : "a guest", Zone(0), Zone(1), Zone(2), g[0x8C609], g[0x8C60A]);
}

// The server's game after a load: it may run on for a moment as it was before.
bool LoadedNow(DWORD now) {
    if (g_enterSince) return true;  // the script of the place waits for this
    return FreePlay() && (g_seenOut || *(volatile u32*)(uintptr_t)0x8A9BA4 != g_oldPlayer || now - g_runAt > 8000);
}

// ---- once an update of the event module, before it
void Before() {
    SessionStep();
    if (!g_on) return;
    if (!InPlay()) {
        g_seenOut = true;
        if (g_storedBack == 1) g_storedBack = 2;
        return;
    }
    const DWORD now = GetTickCount();
    const bool holding = g_enterSince && now - g_enterSince < 9000;  // the first script of a place waits for the story
    if (g_storedBack == 2 && FreePlay() && !g_pull) {
        g_storedBack = 0;
        *(volatile u32*)(Game() + 0x8C5EC) |= 0x1000000u;
    }
    if (!g_live) {
        if (Server() ? (g_kind == 0 || LoadedNow(now)) : (g_run && g_myRun == g_run)) GoesLive();
        else if (WantsLaunch() && FreePlay()) LeaveGame();
        if (!g_live) return;
    }
    if (!Server() && WantsLaunch()) {
        if (FreePlay()) LeaveGame();
        return;
    }
    if (Server()) {
        // (after a load the others are told the beginning before the first scene runs, so that they can see it; who begins a new game
        // with the server is on his way already)
        const bool calm = (g_kind == 0 ? FreePlay() && !holding : FreePlay() || holding) && !g_play.Busy() && !(*(volatile u32*)(Game() + 0x8C5EC) & 0x2000u);
        for (int n = 1; n < net::kMaxPlayers; ++n) {
            if (g_toldAt[n] && now - g_toldAt[n] < 1000) continue;  // (however often he asks)
            if (g_need[n] == 1 || (g_need[n] == 2 && calm)) {
                BeginTell(n, g_need[n] == 2);
                if (g_need[n] == 2) g_beganAt[n] = StampNow();
                g_need[n] = 0;
                g_toldAt[n] = g_wantsRuns[n] ? 0 : StampNow();
                return;  // (one an update)
            }
            if (g_wantsRuns[n]) {
                To to = {n};
                g_play.TellRuns(n, TellOne, &to);
                MarkTell(n);
                g_wantsRuns[n] = false;
                g_toldAt[n] = StampNow();
            }
        }
        if (g_state.TakeWantsFull()) {
            for (int n = 1; n < net::kMaxPlayers; ++n)
                if (g_runOf[n] == g_run) g_need[n] = 1;
            if (Say()) Log("story: the state is told again, a guest's sums did not agree");
        }
    }
    ShiftNow();
    NetFightGuard(Player(), NetPeerHeard());
    GoneStep(now);
    g_play.Step(now);
    LaterStep(now);
    WaitStep(now);
    if (!g_play.Mirroring()) ChapterLook(false);  // (this game's own step into a chapter is told before the story's is asked for)
    ChapterApply();
    NetFoeStep();
    NetGamesStep();
    ChangesStep();
    if (g_live && InPlay()) {
        LiftsStep();
        SwitchesStep();
        BarredStep(now);
        FusesStep();
        ShownStep(MirrorScene() >= 0);
        DropsStep();
        GotStep();
        MarkStep();
    }
    PullStep();
    FollowStep();
}
void After() {
    if (!g_on || !g_live || !InPlay()) return;
    const DWORD now = GetTickCount();
    ReadsStep(now);
    ReadsHear();
    for (int i = 0; i < StoryPlay::kRuns; ++i) {  // the leader skipped his scene
        const StoryPlay::Run& r = g_play.At(i);
        if (r.phase != StoryPlay::kOwn) continue;
        const int part = g_partWas[i] < r.part ? g_partWas[i] : r.part;
        // (a short script is over in the same update it was skipped in: its process is gone by now)
        if ((PassedOver(r.id, part < r.part) || (!Process(r.id) && g_skipPressed && now - g_skipPressed < 100)) && g_play.Skipped(i, part) && Say())
            Log("story: the scene %u/%u, part %d, is skipped here, the others are told", r.e.dsb, r.e.ev, part);
    }
    ShiftNow();
    const bool scene = MirrorScene() >= 0 && !FreePlay();
    if (scene) {  // nothing in here is this player's doing
        g_state.Swallow();
        g_lists.Look(true);
        g_objects.Look(GetTickCount(), true);
        ChapterLook(true);
    } else if (now - g_lastLook >= 100) {
        g_lastLook = now;
        g_state.Look();
        g_lists.Look();
        g_objects.Look(now);
        ChapterLook(false);
    }
    if (Server() && now - g_lastAudit >= 5000 && !g_play.Mirroring()) {
        g_lastAudit = now;
        g_state.TellAudit();
    }
    if ((g_dirtyItems || g_dirtyMap) && FreePlay()) {
        u8* g = Game();
        if (g_dirtyItems) {
            ((void(THISCALL*)(void*))(uintptr_t)0x4FD450)(g);  // the lists the menus show
            const int hand = *(volatile int*)(g + 0x98E48);
            if (hand > 0 && hand < 379 && *(volatile int*)(g + kCarriedOff + 4 * hand) <= 0 && !(*(volatile u32*)(g + 0x8C5EC) & 0x2000u)) {
                Log("story: item %d left York's hand, another player used or put away the last one", hand);
                ((void(THISCALL*)(void*, int, int))(uintptr_t)0x4FD8A0)(Player(), 0, 0);
                ((void(__cdecl*)())(uintptr_t)0x4DFEA0)();
            }
        }
        if (g_dirtyMap) ((void(__cdecl*)())(uintptr_t)0x5E71A0)();
        g_dirtyItems = g_dirtyMap = false;
    }
}

// ---- the hooks
void THISCALL UpdateHook(void* ev) {
    Before();
    NetSceneClears();
    for (int i = 0; i < StoryPlay::kRuns; ++i) g_partWas[i] = g_play.At(i).phase == StoryPlay::kFree ? 0 : g_play.At(i).part;
    ((void(THISCALL*)(void*))(uintptr_t)0x4474F0)(ev);
    After();
    FallStep(GetTickCount());
    NetSceneClears();  // (a script has just begun one)
    NetHeldTick();
}
void THISCALL ScriptsHook(void* core, const float* step) {
    ++g_inScripts;
    ((void(THISCALL*)(void*, const float*))(uintptr_t)0x70D9D0)(core, step);
    --g_inScripts;
    g_nowProcess = -1;
}

typedef int(THISCALL* StartFn)(void* core, const Desc* d, u32 a, u32 flags);
typedef void(THISCALL* CommandFn)(u8* thread, const u8* header);
StartFn g_startWas = nullptr;
CommandFn g_commandWas = nullptr;

int THISCALL StartHook(void* core, const Desc* d, u32 a, u32 flags) {
    if (!g_on || g_mirrorStart || !d) return g_startWas(core, d, a, flags);
    if (!g_inScripts && !d->grp) {
        const u8* at = nullptr;
        const u16* which = Record(*d, &at);
        if (which && which[1] >= 30000 && which[1] <= 30001) {  // a place begins: this game is not the one before the load any more
            g_seenOut = true;
            if (g_storedBack == 1) g_storedBack = 2;
        }
        if (which && at && which[1] == 30001) {  // the script of a place York has come into: it may hold a scene (EnterScene)
            const int id = g_startWas(core, d, a, flags);
            if (id > 0) g_enter[g_enterAt++ % 4] = id;
            g_enterSince = 0;
            return id;
        }
        // A save's or a retry's own event, begun with the place (446F12, 447012) before the story is on again: shared from its first command.
        if (which && at && !g_live && Server() && *(volatile int*)(uintptr_t)kGameplayModeVa == 2 && !NobodyElses(which[0], which[1], flags) &&
            (ClassOf(0, which[0], which[1]) & net::kPlayScene)) {
            const u16 dsb = which[0], ev = which[1];
            const int id = g_startWas(core, d, a, flags);
            if (id > 0) {
                g_first = {id, dsb, ev, d->actor, a, flags};
                g_enterSince = 0;
            }
            return id;
        }
    }
    if (!g_live) return g_startWas(core, d, a, flags);
    if (g_inScripts) {  // a script starts another one: it belongs to the same run
        const int id = g_startWas(core, d, a, flags);
        const int root = RootOf(g_nowProcess);
        if (id > 0 && g_nowProcess > 0 && (g_play.Own(root) >= 0 || g_play.Mirror(root) >= 0)) g_child[g_childAt++ % 16] = {id, root};
        return id;
    }
    const u8* code = nullptr;
    const u16* rec = Record(*d, &code);
    if (!rec || !code || d->grp || NobodyElses(rec[0], rec[1], flags) || !InPlay()) return g_startWas(core, d, a, flags);
    PlayEvent e = {};
    e.dsb = rec[0];
    e.ev = rec[1];
    e.cls = ClassOf(0, e.dsb, e.ev);
    if (!e.cls) return g_startWas(core, d, a, flags);
    const u8* ev = Ev();
    if (*(volatile const u32*)(ev + 0x44) & 0x10u) e.cls |= net::kPlayTalk;
    e.actor = d->actor;
    e.a = a;
    e.flags = flags;
    e.line = *(volatile const u16*)(ev + 0x52);
    for (int i = 0; i < 4; ++i) e.talk[i] = *(volatile const u16*)(ev + 0x307C + 2 * i);
    e.talk[4] = *(volatile const u16*)(ev + 0x3086);
    e.talk[5] = *(volatile const u16*)(ev + 0x3088);
    const u8* p = Player();
    for (int i = 0; i < 3; ++i) {
        e.zone[i] = Zone(i);
        e.pos[i] = *(volatile const float*)(p + 0x58 + 4 * i);
    }
    const DWORD now = GetTickCount();
    if (g_play.Wants(e, now) == StoryPlay::kDeny) {
        static u32 last = 0;
        const u32 which = e.dsb | (u32)e.ev << 16;
        if (which != last && Say()) Log("story: script %u event %u is not begun here, another player's is on", e.dsb, e.ev);
        last = which;
        LaterAdd(e, now);
        return -1;
    }
    const bool copy = g_play.Again(e, now);
    const bool once = OnlyOnce(code);
    if (once && !copy && g_once.Was(e.dsb, e.ev, now)) {
        if (Say()) Log("story: script %u event %u is one that comes once, and it has been here", e.dsb, e.ev);
        return -1;
    }
    if (!g_waitStart && !copy && WaitsForAll(e) && FreePlay() && !g_play.Knows(e) && !g_wait.Ask(e, AwayFrom(e) < 0, now)) return -1;
    const int id = g_startWas(core, d, a, flags);
    if (id == -1 || copy) return id;
    if (once) g_once.Began(e.dsb, e.ev, now);
    g_play.Started(e, id, now);
    if (Say()) Log("story: script %u event %u begins here (class %u%s), run %d", e.dsb, e.ev, e.cls, g_play.Own(id) >= 0 ? ", led from here" : ", another player leads it", id);
    return id;
}

// A script's command. What it decides by this computer's dice, player or distances is the leader's to say.
// `at` = the command in the script itself. The header a command is run with is a copy on the stack (448C20, called at 722C29: it
// also moves thread+18h past the header), at the same address for every command.
struct Pending { u32 mark; const u8* at; int root; } g_pending[80];
struct Waiting { u32 mark; DWORD since; const u8* at; u8 op; } g_waiting[80];
constexpr DWORD kAnswerMs = 180000, kButtonsMs = 60000;  // how long a mirror waits for its leader's word

const u8* PlaceOf(const u8* thread) { return *(const u8* const*)(thread + 0x18) - 8; }
u32 MarkOf(const u8* thread, const u8* h) {
    u32 x = 2166136261u;
    const u16* rec = *(const u16* const*)(thread + 0x14);
    if (rec && (uintptr_t)rec > 0x10000) x = (x ^ (rec[0] | (u32)rec[1] << 16)) * 16777619u;
    int len = *(const u16*)(h + 2);
    if (len > 64) len = 64;
    const u8* rest = *(const u8* const*)(thread + 0x18);
    for (int i = 0; i < 8; ++i) x = (x ^ h[i]) * 16777619u;
    for (int i = 0; i < len; ++i) x = (x ^ rest[i]) * 16777619u;
    return x;
}
enum Decides { kNot, kResult, kCondition, kInput };
Decides DecidesOf(const u8* h, const u8* thread) {
    const u16* a = *(const u16* const*)(thread + 0x18);
    const u16 sub = *(const u16*)(h + 2) >= 2 && a ? a[0] : 0xFFFF;
    switch (h[4]) {
    case 0x83: case 0x10: return kInput;
    case 0xAF: case 0xB9: case 0xBA: return kCondition;
    case 0xAA: return sub == 3 ? kResult : kNot;
    case 0x84: return sub == 4 || sub == 5 ? kResult : kNot;
    case 0x8F:
        switch (sub) {
        case 0x08: case 0x0B: case 0x0D: case 0x17: case 0x18: case 0x19: case 0x23: case 0x24: case 0x27: case 0x2C: case 0x2713:
        case 0x7D3: case 0x7D5: case 0x7D6: case 0x266: case 0x192: return kResult;
        default: return kNot;
        }
    default: return kNot;
    }
}
void Hold(u8* thread) {  // the same command again in the next update (the script's own timer)
    *(u32*)(thread + 0x18) -= 8;
    *(float*)(thread + 0x50) = 1.0f;
    *(u32*)(thread + 0x78) |= 8u;
}
void Drop(u8* thread, const u8* h, const PlayValue& v, Decides what) {  // as if it had run, with the leader's outcome
    *(u32*)(thread + 0x18) += *(const u16*)(h + 2);
    if (h[6] & 1) *(u32*)(thread + 0x18) += *(const u16*)h;
    *(u32*)(thread + 0x68) = *(u32*)(thread + 0x6C) = 0;
    if (what == kCondition) {
        *(u32*)(thread + 0x70) = v.condition ? 1u : 0u;
        return;
    }
    if (u8* p = Process(*(int*)(thread + 0x20))) *(u32*)(p + 0x38) = v.result;
    if (h[4] == 0x8F) ((void(THISCALL*)(void*, u32, u32, u32))(uintptr_t)0x70E070)(Core(), 0x44, 0, v.result);
}
bool OnlyShows(u8 op) {
    switch (op) {
    case 0x01: case 0x06: case 0x07: case 0x08: case 0x09: case 0x0B: case 0x0C: case 0x0F: case 0x10: case 0x11: case 0x33: case 0x34: case 0x38: case 0x3A:
    case 0x80: case 0x81: case 0x82: case 0x83: case 0x90: return true;
    default: return false;
    }
}
int SlotOf(const u8* thread) {
    const u32 at = (u32)(uintptr_t)thread - 0xBDC960;
    return at < 80 * 0xC4 ? (int)(at / 0xC4) : 0;
}

// The first scene of a place comes before this game is in the shared story, and after a load before the others know of it: it waits
// for both, nine seconds at most. True: it waits (the command comes again).
bool WaitsForStory(u8* thread, u16 dsb, u16 ev, DWORD now) {
    if (!g_live && !Server() && !(g_run && g_myRun == g_run)) return false;
    bool wait = !g_live;
    if (g_live && Server() && g_kind != 0 && g_enterSince)
        for (int n = 1; n < net::kMaxPlayers; ++n) wait = wait || (g_need[n] == 2 && !g_awayOf[n]);
    if (!wait) return false;
    if (!g_enterSince) {
        g_enterSince = (now ? now : 1u);
        if (Say()) Log("story: the scene %u/%u of this place waits for the shared story", dsb, ev);
    }
    if (now - g_enterSince > 9000) return false;
    Hold(thread);
    return true;
}
bool FirstScene(u8* thread) {  // (g_first; true: it waits)
    const DWORD now = GetTickCount();
    const First f = g_first;
    if (WaitsForStory(thread, f.dsb, f.ev, now)) return true;
    g_first.id = 0;
    g_enterSince = 0;
    const u8* p = Player();
    if (!g_live || !p) return false;
    PlayEvent e = {};
    e.dsb = f.dsb;
    e.ev = f.ev;
    e.cls = ClassOf(0, f.dsb, f.ev);
    e.actor = f.actor;
    e.a = f.a;
    e.flags = f.flags;
    for (int i = 0; i < 3; ++i) {
        e.zone[i] = Zone(i);
        e.pos[i] = *(volatile const float*)(p + 0x58 + 4 * i);
    }
    if (g_play.Wants(e, now) == StoryPlay::kDeny) return false;
    g_play.Started(e, f.id, now);
    if (Say()) Log("story: script %u event %u, which this game goes on with, is shared, run %d", e.dsb, e.ev, f.id);
    return false;
}

// A place's own script begins its scenes by itself (command 0Bh: the scene runs in the same process, 70E300 never hears of it), and
// it does so before this game is back in the shared story. The scene is shared like any other start; what else the script does is
// for each game alone. True: the command was dealt with.
bool EnterScene(u8* thread, const u8* h) {
    const int id = *(volatile int*)(thread + 0x20);
    bool is = false;
    for (int e : g_enter) is = is || (e > 0 && e == id);
    if (!is || *(const u16*)(h + 2) < 8) return false;
    const u8* proc = Process(id);
    if (!proc || (*(volatile const u32*)(proc + 4) & 0x30u)) return false;  // (passed over by a skip)
    const u16* a = *(const u16* const*)(thread + 0x18);
    const bool yes = *(volatile const u32*)(thread + 0x70) != 0;
    if ((a[0] == 1 && !yes) || (a[0] == 2 && yes)) return false;  // the call has a condition (7239A0): the scene does not run now
    if (a[1] || NobodyElses(a[2], a[3], 0)) return false;  // (333/1 was shared in the log of 2026-12-24)
    const u8 cls = ClassOf(0, a[2], a[3]);
    if (!(cls & net::kPlayScene)) return false;
    const DWORD now = GetTickCount();
    if (WaitsForStory(thread, a[2], a[3], now)) return true;
    if (!g_live) return false;
    const u8* p = Player();
    if (!p || g_play.Own(id) >= 0 || g_play.Mirror(id) >= 0) return false;
    PlayEvent e = {};
    e.dsb = a[2];
    e.ev = a[3];
    e.cls = cls;
    for (int i = 0; i < 3; ++i) {
        e.zone[i] = Zone(i);
        e.pos[i] = *(volatile const float*)(p + 0x58 + 4 * i);
    }
    const StoryPlay::Shown shown = g_play.ShownHere(e, now);
    if (shown == StoryPlay::kShows) {  // the other player's is on this screen: what follows it here comes after it
        Hold(thread);
        return true;
    }
    if (shown == StoryPlay::kWas) {
        if (Say()) Log("story: the scene %u/%u of this place has been shown already, with another player", e.dsb, e.ev);
        *(u32*)(thread + 0x18) += *(const u16*)(h + 2);
        if (h[6] & 1) *(u32*)(thread + 0x18) += *(const u16*)h;
        *(u32*)(thread + 0x68) = *(u32*)(thread + 0x6C) = 0;
        return true;
    }
    if (g_play.Wants(e, now) == StoryPlay::kDeny) {  // (another scene is on: refusing would leave the place half made)
        if (Say()) Log("story: the scene %u/%u of this place is shown to this player alone", e.dsb, e.ev);
        return false;
    }
    g_enterSince = 0;
    g_play.Started(e, id, now);
    if (Say()) Log("story: the scene %u/%u of this place begins here%s, run %d", e.dsb, e.ev, g_play.Own(id) >= 0 ? ", led from here" : ", another player leads it", id);
    return false;  // (and goes on as the command of a shared run)
}

void THISCALL CommandHook(u8* thread, const u8* h) {
    if (g_on && thread && h) {
        if (g_first.id > 0 && *(volatile int*)(thread + 0x20) == g_first.id && FirstScene(thread)) return;
        if (h[4] == 0x0B && EnterScene(thread, h)) return;
    }
    if (!g_on || !g_live || !thread || !h) {
        g_commandWas(thread, h);
        return;
    }
    const int id = *(volatile int*)(thread + 0x20), root = RootOf(id), was = g_nowProcess;
    g_nowProcess = id;
    const int slot = SlotOf(thread);
    const int own = g_play.Own(root), mirror = own < 0 ? g_play.Mirror(root) : -1;
    const DWORD now = GetTickCount();
    const u8* at = PlaceOf(thread);
    const u16* arg = *(const u16* const*)(thread + 0x18);
    const bool partEnds = h[4] == 0x11 && thread[0x66] == 0 && *(const u16*)(h + 2) >= 2 && arg[0] == 1;  // (PassedOver)
    if (own >= 0) {
        if (!g_play.Gathered(own, (u8)(OthersMask() | LoadingMask()), now, LoadingMask())) {
            static DWORD told = 0;
            if (now - g_play.At(own).since > 3000 && (!told || now - told > 30000)) {
                told = (now ? now : 1u);
                ShowNotice(L"Зачекайте трохи", L"One moment", L"Сцена почнеться, коли інший гравець буде тут.", L"The scene begins when the other player is here.", 5);
            }
            Hold(thread);
            g_nowProcess = was;
            return;
        }
        Pending& p = g_pending[slot];
        if (p.mark && p.root == root && p.at != at) {
            const u8* proc = Process(id);
            PlayValue v = {p.mark, proc ? *(volatile const u32*)(proc + 0x38) : 0, *(volatile u32*)(thread + 0x74), *(volatile u32*)(thread + 0x70) != 0};
            g_play.Decided(own, v);
        }
        p.mark = 0;
        const Decides what = DecidesOf(h, thread);
        const u32 mark = what == kNot ? 0 : MarkOf(thread, h);
        g_commandWas(thread, h);
        if (partEnds) g_play.PartDone(own);
        if (mark) p = {mark, at, root};
        g_nowProcess = was;
        return;
    }
    if (mirror < 0) {
        g_commandWas(thread, h);
        g_nowProcess = was;
        return;
    }
    const Decides what = DecidesOf(h, thread);
    Waiting& w = g_waiting[slot];
    if (what == kInput) {
        w = {MarkOf(thread, h), now, at, h[4]};  // (the choice and the button ask for it themselves: ChoiceHook, ButtonsHook)
    } else if (what != kNot) {
        PlayValue v;
        const u32 mark = MarkOf(thread, h);
        const StoryPlay::Answer a = g_play.ValueFor(mirror, mark, &v);
        if (a == StoryPlay::kValue) {
            Drop(thread, h, v, what);
            w.at = nullptr;
            g_nowProcess = was;
            return;
        }
        if (w.at != at || w.mark != mark) w = {mark, now, at, h[4]};
        if (a == StoryPlay::kWait && now - w.since < kAnswerMs) {
            Hold(thread);
            g_nowProcess = was;
            return;
        }
        if (Say()) Log("story: command %02X of script event %u is decided here, the leader said nothing", h[4], g_play.At(mirror).e.ev);
    }
    const bool writes = !OnlyShows(h[4]);
    if (writes) {
        ShiftNow();
        if (FreePlay()) {
            g_state.Look();
            g_lists.Look();
            ChapterLook(false);
        } else {
            g_state.Swallow();
        }
    }
    g_commandWas(thread, h);
    if (partEnds) g_play.PartDone(mirror);
    if (writes) {
        ShiftNow();
        g_state.Swallow();
        g_lists.Look(true);
        g_objects.Look(GetTickCount(), true);
        ChapterLook(true);
    }
    g_nowProcess = was;
}

int MirrorOfProcess(int id) { return g_on && g_live ? g_play.Mirror(RootOf(id)) : -1; }
void THISCALL ChoiceHook(u8* ev) {
    typedef void(THISCALL * Fn)(void*);
    const Fn original = (Fn)(uintptr_t)0x432950;
    if (!g_on || !g_live || !(*(volatile u32*)(ev + 4) & 2u)) {
        original(ev);
        return;
    }
    u8* proc = *(u8* volatile*)(ev + 0x2DB0);
    if (!proc) proc = Process(*(volatile int*)(ev + 0x84));
    const int id = proc ? *(volatile int*)(proc + 8) : -1, run = MirrorOfProcess(id);
    if (run < 0) {
        original(ev);
        return;
    }
    // the mirror shows the question; the answer is the leader's
    const Waiting* asked = nullptr;
    for (int i = 0; i < 80; ++i) {
        const u8* t = (const u8*)(uintptr_t)(0xBDC960 + i * 0xC4);
        if (*(volatile const int*)(t + 0x20) == id && g_waiting[i].at && g_waiting[i].op == 0x83 && (!asked || (int)(g_waiting[i].since - asked->since) > 0)) asked = &g_waiting[i];
    }
    PlayValue v;
    const StoryPlay::Answer a = asked ? g_play.ValueFor(run, asked->mark, &v) : StoryPlay::kNever;
    if (a == StoryPlay::kNever || (a == StoryPlay::kWait && GetTickCount() - asked->since > kAnswerMs)) {
        original(ev);
        return;
    }
    if (a == StoryPlay::kWait) return;
    *(volatile u32*)(ev + 0x2DB0) = (u32)(uintptr_t)proc;
    *(volatile u32*)(proc + 0x38) = v.result;
    *(volatile u32*)(ev + 0x2DA8) = v.result;
    *(volatile u32*)(ev + 4) &= ~0x2000002u;
    if (Say()) Log("story: the leader's answer is %u", v.result);
}
// A scene that waits for one button, "go on" (the start of a profiling): whoever presses it does so for everybody. The buttons to be
// pressed in time stay the leader's.
bool WaitsForGo(const u8* thread) { return (*(volatile const u32*)(thread + 0x7C) & 0x0FFFFFFFu) == 1u; }
int THISCALL ButtonsHook(u8* thread) {
    typedef int(THISCALL * Fn)(void*);
    const Fn original = (Fn)(uintptr_t)0x723BE0;
    const int root = g_on && g_live ? RootOf(*(volatile int*)(thread + 0x20)) : -1;
    const int own = root > 0 ? g_play.Own(root) : -1;
    if (own >= 0) {
        const int did = original(thread);
        const Pending& p = g_pending[SlotOf(thread)];
        if (did || !g_press.at || !WaitsForGo(thread) || p.root != root || g_press.serial != g_play.At(own).e.serial || g_press.mark != p.mark) return did;
        g_press.at = 0;
        *(volatile u32*)(thread + 0x74) = 1;
        if (Say()) Log("story: another player pressed the button the scene waits for");
        return 1;
    }
    const int run = root > 0 ? g_play.Mirror(root) : -1;
    if (run < 0) return original(thread);
    PlayValue v;
    const Waiting& asked = g_waiting[SlotOf(thread)];
    const StoryPlay::Answer a = g_play.ValueFor(run, asked.mark, &v);
    if (a == StoryPlay::kValue) {
        *(volatile u32*)(thread + 0x74) = v.buttons;
        return 1;
    }
    if (a == StoryPlay::kNever || GetTickCount() - asked.since > kButtonsMs) return original(thread);
    *(volatile u32*)(thread + 0x74) = 0;
    if (!WaitsForGo(thread)) return 0;
    volatile u32& wants = *(volatile u32*)(thread + 0x7C);
    const u32 all = wants;
    wants = 1;  // (without the bits of the clock: the time is the leader's)
    const int did = original(thread);
    wants = all;
    if (!did || *(volatile u32*)(thread + 0x74) != 1u) {
        *(volatile u32*)(thread + 0x74) = 0;
        return 0;
    }
    const StoryPlay::Run& r = g_play.At(run);
    Send(kStPress, r.e.serial, asked.mark, 1, r.e.who);
    g_play.AnswerAhead(run, asked.mark);
    if (Say()) Log("story: this player pressed the button the scene waits for, player %d goes on with him", r.e.who);
    return 1;
}

typedef int(THISCALL* PadFn)(void* pad, u32 which, int mode, u32 mask);
int PadAsk(void* pad, u32 which, int mode, u32 mask) { return ((PadFn)(uintptr_t)0x708910)(pad, which, mode, mask); }
// Enter as the game asks for it, through its own import: the menu's rule lies there (ui/menu.cpp: no keys for a game that is not in
// front, or while the menu, the chat or the free camera has them).
bool EnterAsked() { return ((SHORT(WINAPI*)(int))(*(void* volatile*)(uintptr_t)0x76E248))(0x0D) != 0; }
bool EnterDown() { return EnterAsked() && *(volatile u8*)(uintptr_t)0x14810F0 == 0; }
// A skip needs everybody who sees the scene (net::SkipVote). `key` = what is on the screen.
bool Vote(u32 key, bool asked, DWORD graceMs) {
    const DWORD now = GetTickCount();
    if (now - g_steppedAt > 100) SessionStep();  // (a film may hold up the update the channel is read in)
    const bool pass = g_vote.Ask(key, asked, OthersMask(), graceMs, now);
    u32 k;
    u8 wish;
    if (g_vote.Tell(now, &k, &wish)) Send(kStSkipVote, wish, k, 0, 0);
    if (pass) {
        static u32 told = 0;
        if (told != key && Say()) Log("story: %08X is skipped, everybody who sees it agrees", key);
        told = key;
    }
    return pass;
}
bool CanSkip() { return Ev() && ((bool(__attribute__((fastcall))*)(void*))(uintptr_t)0x4332C0)(Ev()); }  // (the game's own rule; false under a film)
int THISCALL SkipHook(void* pad, u32 which, int mode, u32 mask) {  // (the key's own test behind it is passed over: both are asked here)
    const bool asked = PadAsk(pad, which, mode, mask) != 0 || EnterDown();
    if (!g_on || !g_live) return asked;
    const int m = MirrorScene(), own = m < 0 ? OwnScene() : -1;
    if (m < 0 && own < 0) return asked;
    const StoryPlay::Run& r = g_play.At(m >= 0 ? m : own);
    if (m >= 0 && g_play.SkipsHere(m, false)) return 1;  // the leader is past this part
    if (!CanSkip()) return 0;
    const u32 key = 0x80000000u | ((((r.e.dsb * 16777619u) ^ r.e.ev) * 16777619u) ^ (u32)r.part);
    if (!Vote(key, asked, m >= 0 && r.ended ? 0 : 1500)) return 0;
    if (own >= 0) g_skipPressed = StampNow();
    else g_play.SkipAlone(m);  // (he does not wait for the leader's words of this part)
    return 1;
}
constexpr u32 kProfileVa = 0x8C4C20;  // the number of the profiling on the screen (its module 627AB0h)
u32 FilmNow(bool scene) { return scene ? *(volatile u32*)(uintptr_t)0x8A6078 & 0xFFFF : 0x10000u | (*(volatile u32*)(uintptr_t)0x8A7220 & 0xFFFF); }
int FilmSkipOf(int asked, u32 film) {
    if (!g_on) return asked;
    const int m = g_live ? MirrorScene() : -1, own = g_live && m < 0 ? OwnScene() : -1;
    if (m >= 0) {
        const StoryPlay::Run& r = g_play.At(m);
        for (const Page& p : g_filmSkip)
            if (p.on && p.serial == r.e.serial && p.who == r.e.who && p.id == film) return 1;
        if (r.ended && r.part < r.skipTo) return 1;  // (the leader is out of it: what he skipped is not shown here to the end)
    }
    if (!Vote(film, asked != 0, g_live ? 1500 : 6000)) return 0;
    static u32 told = 0;
    if (own >= 0 && told != film + ((u32)g_play.At(own).e.serial << 17)) {
        told = film + ((u32)g_play.At(own).e.serial << 17);
        Send(kStSceneSkip, g_play.At(own).e.serial, film, 0, 0);
    }
    return 1;
}
int FilmSkip(int asked, bool scene) { return FilmSkipOf(asked, FilmNow(scene)); }
int THISCALL ProfileSkipHook(void* pad, u32 which, int mode, u32 mask) {
    return FilmSkipOf(PadAsk(pad, which, mode, mask), 0x20000u | (*(volatile u32*)(uintptr_t)kProfileVa & 0xFFFF));
}
int THISCALL SceneSkipHook(void* pad, u32 which, int mode, u32 mask) { return FilmSkip(PadAsk(pad, which, mode, mask), true); }
int THISCALL MovieSkipHook(void* pad, u32 which, int mode, u32 mask) { return FilmSkip(PadAsk(pad, which, mode, mask), false); }
int __cdecl MovieEnterHook() { return FilmSkip(EnterAsked() ? 1 : 0, false); }

int THISCALL PageHook(void* game, u32 mask) {
    const int asked = ((int(THISCALL*)(void*, u32))(uintptr_t)0x4547B0)(game, mask);
    if (!g_on || !g_live) return asked;
    const u8* msg = *(const u8* volatile*)(uintptr_t)0xBDA000;
    const u32 id = *(volatile const u32*)(msg + 0x120A8), line = *(volatile const u32*)(msg + 0x120AC);
    const int m = MirrorScene();
    if (m >= 0 && !g_play.At(m).ended) {
        if (g_turnOn && g_turning[0] == id && g_turning[1] == line) return 1;
        g_turnOn = false;
        for (Page& p : g_page)
            if (p.on && p.serial == g_play.At(m).e.serial && p.who == g_play.At(m).e.who && p.id == id && p.line == line) {
                p.on = false;
                g_turnOn = true;
                g_turning[0] = id;
                g_turning[1] = line;
                return 1;
            }
        // The leader's word for this page may never come: he turned it before this game was in the scene, or sits in a menu. The
        // player turns it himself when the leader is at another page already, and in any case after a while.
        static u32 stands[2] = {0xFFFFFFFFu, 0};
        static DWORD standsSince = 0;
        if (stands[0] != id || stands[1] != line) {
            stands[0] = id;
            stands[1] = line;
            standsSince = GetTickCount();
        }
        if (!asked) return 0;
        for (const Page& p : g_page)
            if (p.on && p.serial == g_play.At(m).e.serial && p.who == g_play.At(m).e.who) return 1;
        return GetTickCount() - standsSince > 8000 ? 1 : 0;
    }
    const int own = OwnScene();
    if (asked && own >= 0 && (g_pageTold[0] != id || g_pageTold[1] != line)) {
        g_pageTold[0] = id;
        g_pageTold[1] = line;
        Send(kStPage, g_play.At(own).e.serial, id, line, 0);
    }
    if (!asked) g_pageTold[0] = 0xFFFFFFFFu;
    return asked;
}

// ---- a game begins: from the title, after a Game Over
void NewRun(int kind) {
    g_live = g_bound = g_pull = false;
    g_liveAt = 0;
    g_storedBack = 0;
    g_seenOut = false;
    g_oldPlayer = *(volatile u32*)(uintptr_t)0x8A9BA4;
    g_runAt = GetTickCount();
    g_enterSince = 0;
    g_first.id = 0;
    for (int& e : g_enter) e = 0;
    for (DWORD& t : g_liveOf) t = 0;
    for (DWORD& t : g_beganAt) t = 0;
    g_play.Clear();
    g_once.Clear();
    NetFoeForget();
    NetGamesForget();
    g_kind = kind;
    g_run = (u16)(g_run + 1 ? g_run + 1 : 1);
    if (kind == 0) Send(kStNew, g_run, 0, 0, 0);
    Log("story: the server's game begins (%s), run %u", kind ? "a save" : "a new one", g_run);
}
// The game's own restart (from its last checkpoint) goes on with the same game, so also with the same save file.
bool SharedNow() { return g_on || (Server() && g_wanted); }
void THISCALL NewHook(u8* g) {
    SaveWorldIs(SharedNow(), false);
    ((void(THISCALL*)(void*))(uintptr_t)0x452BC0)(g);
    if (!g_on) {
        if (g_going && NetMode() != kNetHost) NetSaveMoved("the co-op story ended while this game went into it");
        g_going = false;
        return;
    }
    if (Server()) {
        NewRun(0);
        return;
    }
    g_going = g_left = false;
    if (g_launchNew || (g_goingNew && g_goingNew == g_run)) {  // (a beginning told meanwhile does not matter: the state is told anew)
        g_launchNew = false;
        g_goingNew = 0;
        g_myRun = g_run;
        NetFoeForget();
        NetGamesForget();
        Bind(g);
        RunTell(false);
        Log("story: this game begins anew with the server's, run %u", g_run);
    }
}
void THISCALL LoadHook(u8* g) {
    typedef void(THISCALL * Fn)(void*);
    const Fn original = (Fn)(uintptr_t)0x647130;
    const bool going = g_going && NetMode() != kNetHost;
    SaveWorldLoaded(SharedNow() || going, *(volatile u32*)(uintptr_t)0xBE1EB8 != 0);
    g_going = g_left = false;
    if (!going && (!g_on || Server() || !WantsLaunch() || g_launchNew)) {
        original(g);
        if (g_on && Server()) NewRun(1);
        return;
    }
    // the server's game in place of a save: everything as a new game has it, then what the story knows
    ((Fn)(uintptr_t)0x452BC0)(g);
    // The server may have loaded again since this game set out: then the rest of the new beginning is still on its way into the
    // copy, and this game turns round as soon as it is there.
    const bool whole = !g_on || (g_haveBegin && g_haveAll);
    if (whole) {
        g_base = g;
        ShiftNow();
        g_state.MoveTo(g);
        g_lists.MoveTo(g);
        g_objects.MoveTo(g + kObjectsOff);
    }
    const Begin& b = g_begin;
    g[0x8C608] = b.episode;
    g[0x8C609] = b.chapter;
    g[0x8C60A] = b.sub;
    g[0x8C60B] = b.difficulty;
    g[0xCED66] = b.picks[0];
    g[0xCED67] = b.picks[1];
    g[0x8CA11] = b.picks[2];
    g_chapter = g_chapterHere = b.chapter;
    g_sub = g_subHere = b.sub;
    PutPlace(g, b.zone, b.pos, b.yaw);
    int* clock = (int*)(g + 0x8C5F8);
    clock[1] = (int)(b.clock / 3600);
    clock[2] = (int)(b.clock / 60 % 60);
    clock[3] = (int)(b.clock % 60);
    u32* flags = (u32*)(g + 0x8C5EC);
    *flags |= 0x40000000u | 0x40000u;
    *flags &= ~(0x4000000u | 0x8000000u | 0x20000000u | 0x2000000u | 0x1000000u | 0x4000u);
    ((void(__cdecl*)(int))(uintptr_t)0x629000)(b.episode ? (int)b.chapter : -1);
    original(g);
    NetFoeForget();
    NetGamesForget();
    g_myRun = !whole ? 0 : g_on ? b.run : g_run;
    g_liveAt = 0;
    g_enterSince = 0;
    if (whole) RunTell(false);
    else Log("story: the server has begun again meanwhile, this game follows when it knows all of it");
    if (!g_on) NetSaveMoved("the co-op story ended while this game went into it");
    Log("story: this game goes into the server's, run %u: place %u %u %u, chapter %u.%u, %02d:%02d, money %d", g_run, b.zone[0], b.zone[1], b.zone[2], b.chapter, b.sub, clock[1],
        clock[2], (int)*(float*)(g + 0x8C5F0));
}
int THISCALL ReplayHook(u8* g, int chapter) {
    SaveWorldLoaded(SharedNow(), *(volatile u32*)(uintptr_t)0xBE1EB8 != 0);
    const int r = ((int(THISCALL*)(void*, int))(uintptr_t)0x454BE0)(g, chapter);
    if (g_on && Server()) NewRun(1);
    return r;
}
// The counter of a shop makes its list when it is opened (62F000, 62F300): what there is only one of is left out when York or his box has it.
// Another player may have bought it since, and it is everybody's then. The game's own "no" to an item that cannot be taken (-1: a sound and
// a line, and no money) is given for it.
using GiveFn = int(THISCALL*)(u8*, int, int, int, int, int);
int THISCALL ShopHook(u8* g, int item, int count, int a, int b, int c) {
    if (g_live && item > 0 && item < 379) {
        const u8* rows = *(const u8* volatile*)(g + 0x835000);
        if (rows && !IsBadReadPtr(rows + item * 0xDC, 0xDC) && rows[item * 0xDC + 0xD8] && (*(const volatile int*)(g + 0x98270 + 4 * item) > 0 || *(const volatile int*)(g + 0x97C84 + 4 * item) > 0)) {
            if (Say()) Log("story: item %d is sold already, another player has bought it", item);
            return -1;
        }
    }
    return ((GiveFn)(uintptr_t)0x5019B0)(g, item, count, a, b, c);
}
void THISCALL RetryHook(u8* g) {
    // What lies about is part of what the checkpoint brings back: a guest would find there what was picked up long ago.
    static net::StoryDrops::Lies lay[net::StoryDrops::kMost];
    auto* lies = (net::StoryDrops::Lies*)(g + kDropsOff);
    const u32 was[2] = {(u32)Zone(0), (u32)Zone(1)};
    for (int i = 0; i < net::StoryDrops::kMost; ++i) lay[i] = lies[i];
    ((void(THISCALL*)(void*))(uintptr_t)0x61A830)(g);
    if (!g_on) return;
    if (Server()) {  // his game went back to his last save: everybody goes with it
        NewRun(1);
        return;
    }
    if (!g_live || !g_bound) return;
    NetFoeAnew();
    // (his own checkpoint's event would run in the server's place: 446AF0)
    *(volatile u32*)(g + 0x8C5EC) &= ~0x3000000u;
    if (Ev()) Ev()[0x28] = 0;
    g_base = g;
    ShiftNow();
    g_state.MoveTo(g);
    g_lists.MoveTo(g);
    g_objects.MoveTo(g + kObjectsOff);
    g[0x8C609] = g_chapter;
    g[0x8C60A] = g_sub;
    NetPeerState s;
    const bool goes = NetCoopPlayer(0, &s) && LevelIs(s.zone[0], s.zone[1]);
    const bool same = goes && s.zone[0] == was[0] && s.zone[1] == was[1];  // (elsewhere the others tell him what lies there)
    for (int i = 0; i < net::StoryDrops::kMost; ++i) lies[i] = same ? lay[i] : net::StoryDrops::Lies{{0, 0, 0}, -1};
    if (goes) {
        const u8 zone[4] = {(u8)s.zone[0], (u8)s.zone[1], (u8)s.zone[2], g[0x99043]};
        PutPlace(g, zone, s.inCar ? s.carPos : s.pos, s.yaw);
        for (int i = 0; i < 3; ++i) *(u32*)(g + kAreaOff + 4 * i) = s.zone[i];
    }
    Log("story: York comes back beside the server's player");
}

bool Detour(const SiteDef& s, const void* hook, void** was) {
    u8* stub = AllocStub(16);
    if (!stub || !BytesMatch(s.va, s.bytes, s.len)) return false;
    for (int i = 0; i < s.len; ++i) stub[i] = s.bytes[i];
    stub[s.len] = 0xE9;
    const u32 rel = s.va + s.len - ((u32)(uintptr_t)stub + s.len + 5);
    for (int i = 0; i < 4; ++i) stub[s.len + 1 + i] = (u8)(rel >> (8 * i));
    *was = stub;
    return PatchJump(s.va, s.bytes, s.len, hook);
}
bool Call(const SiteDef& s, const void* hook) { return PatchCall(s.va, s.bytes, s.len, hook); }

}  // namespace

// The line under a scene somebody wants skipped; false: nobody does.
// The picture's frame. On the game's own map nothing of the event module runs, so a mark set there would be told only when it is closed.
void NetStoryFrame() {
    if (g_on && g_live && Game() && *(volatile u8*)(uintptr_t)kMenuOpenVa) MarkStep();
}
bool NetStoryLineDrawn() { return g_lineAt && GetTickCount() - g_lineAt < 150; }
bool NetStoryScene() { return g_on && g_live && (MirrorScene() >= 0 || OwnScene() >= 0) && !FreePlay(); }
float NetStoryVeil(const wchar_t** who) {
    if (!g_veil.at || !g_on) return 0.f;
    const DWORD now = GetTickCount();
    *who = NetNickOf(g_veil.who);
    const DWORD in = now - g_veil.at;
    const float dark = in >= kDarkMs ? 1.f : (float)in / (float)kDarkMs;
    if ((int)(now - g_veil.until) <= 0) return dark;
    const DWORD out = now - g_veil.until;
    if (out < 350) return dark * (1.f - (float)out / 350.f);
    g_veil.at = 0;
    return 0.f;
}
// ... or the one about an event that waits for somebody.
static bool WaitLine(wchar_t* out, bool en) {
    if (!g_live || !g_steppedAt || GetTickCount() - g_steppedAt > 1000 || !InPlay()) return false;
    if (const PlayEvent* w = g_wait.Waits()) {
        const int n = AwayFrom(*w);
        if (n < 0) return false;
        wsprintfW(out, en ? L"The event waits for %s" : L"Подія чекає, поки підійде %s", NetNickOf(n));
        return true;
    }
    for (int n = 0; n < net::kMaxPlayers; ++n) {
        const WaitsFor& x = g_waits[n];
        if (!x.at || GetTickCount() - x.at > 4000) continue;
        const u8* p = Player();
        if (Zone(0) != (x.zone & 0xFFu) || Zone(1) != (x.zone >> 8 & 0xFFu)) {
            wsprintfW(out, en ? L"%s waits for you at an event in another place" : L"%s чекає на вас біля події в іншому місці", NetNickOf(n));
            return true;
        }
        const float dx = *(volatile const float*)(p + 0x58) - x.x, dz = *(volatile const float*)(p + 0x60) - x.z;
        const u32 metres = Root((u32)((dx * dx + dz * dz) / 100.f));
        wsprintfW(out, en ? L"%s waits for you at an event: %u m" : L"%s чекає на вас біля події: %u м", NetNickOf(n), metres);
        return true;
    }
    return false;
}
bool NetStorySkipLine(wchar_t* out, bool en) {
    bool mine;
    u8 here, agreed;
    if (!g_on) return false;
    if (!g_vote.Shown(GetTickCount(), &mine, &here, &agreed)) return WaitLine(out, en);
    int all = 1, yes = mine ? 1 : 0, other = -1;
    for (int n = 0; n < net::kMaxPlayers; ++n) {
        if (!(here >> n & 1)) continue;
        ++all;
        const bool his = (agreed >> n & 1) != 0;
        yes += his ? 1 : 0;
        if (other < 0 && his != mine) other = n;  // the one who has not agreed yet; or, if this player has not, the one who asks
    }
    if (mine && other < 0) lstrcpyW(out, en ? L"Skipping..." : L"Пропускаємо...");
    else if (mine) wsprintfW(out, en ? L"Waiting for %s to agree to skip (%d of %d)" : L"Чекаємо, поки %s теж натисне пропуск (%d з %d)", NetNickOf(other), yes, all);
    else wsprintfW(out, en ? L"%s wants to skip this. Press the skip button too (%d of %d)" : L"%s хоче пропустити. Натисніть пропуск і ви (%d з %d)", NetNickOf(other), yes, all);
    return true;
}
// The server's main menu, told to those who wait at theirs.
void NetTitleTell(int state, int cursor, int sub) {
    static u32 was = 0;
    static DWORD at = 0;
    if (!g_on || !Server()) return;
    const u32 now = ((u32)state & 0xFFFFu) | ((u32)cursor & 0xFFu) << 16 | ((u32)sub & 0xFFu) << 24;
    if (now == was && GetTickCount() - at < 1000) return;
    was = now;
    at = GetTickCount();
    Send(kStTitle, (u16)state, ((u32)cursor & 0xFFu) | ((u32)sub & 0xFFu) << 8, 0, 0);
}
bool NetTitleOfServer(int* state, int* cursor, int* sub) {
    if (!g_on || Server() || !g_titleOf.at || GetTickCount() - g_titleOf.at > 3000) return false;
    *state = (int)g_titleOf.state;
    *cursor = g_titleOf.cursor;
    *sub = g_titleOf.sub;
    return true;
}
bool NetStoryOn() { return g_on; }
bool NetStoryLive() { return g_on && g_live; }
bool NetBlastNear(const float* at) {
    for (const Blast& b : g_blast) {
        if (!b.when || GetTickCount() - b.when > 700) continue;
        const float x = at[0] - b.at[0], y = at[1] - b.at[1], z = at[2] - b.at[2];
        if (x * x + y * y + z * z < kBlastReach * kBlastReach) return true;
    }
    return false;
}
void NetHoldDrops(bool on) { g_dropsHeld += on ? 1 : -1; }
u16 NetStoryRun() { return Server() ? g_run : g_myRun; }
bool NetStoryHooks() { return g_hooks; }
void NetStoryWant(bool on) { g_wanted = on && g_hooks; }
bool NetStoryWanted() { return g_wanted; }
bool NetStoryWaits() { return g_on && !g_live; }
// The title's update (net_title.cpp): the channel is read there too, and a guest's game that should go over is told how.
// `idle`: its menu is open, so no game of this player runs.
int NetStoryTitle(bool idle) {
    SessionStep();
    g_live = false;
    if (idle && g_on && !Server() && g_myRun && g_myRun == g_run) {  // he left the game by himself: he can go in again
        Log("story: this player is at the title again");
        g_away = true;
        g_myRun = 0;
        g_haveBegin = g_haveAll = false;
        if (!g_block) g_block = (u8*)VirtualAlloc(nullptr, kBlockEnd, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (g_block) Bind(g_block);
        RunTell(false);
    }
    return !g_on || !WantsLaunch() ? 0 : g_launchNew ? 1 : 2;
}
void NetStoryGoing(bool load) {
    g_going = load;
    g_goingNew = g_launchNew ? g_run : 0;
}
bool NetStoryLeft() { return g_left; }
bool NetStoryAway() { return g_on && g_away; }
void NetStoryBack() { g_away = false; }
// The event that waits here begins without the others being here (the chat's /start): they are brought to it, as a scene does.
bool NetStoryStart() {
    if (!g_on || !g_live || !g_wait.Waits()) return false;
    g_wait.Force(GetTickCount());
    return true;
}
// York goes to that player, wherever he is (the chat's /come); false: he is not heard, or York is with him.
bool NetStoryCome(int who) {
    NetPeerState s;
    if (!g_on || !g_live || !NetCoopPlayer(who, &s)) return false;
    PullTo(s.zone, s.inCar ? s.carPos : s.pos, s.yaw, "the player asked for it");
    return g_pull;
}

void InstallNetStory() {
    if (!g_cfg.netStory) {
        Log("story: the co-op story is switched off in the settings");
        return;
    }
    // Looked at first, all of them: half of these hooks would be worse than none.
    const SiteDef* all[] = {&kSiteStoryUpdate, &kSiteStoryScripts, &kSiteStoryStart, &kSiteStoryCommand, &kSiteStoryChoice, &kSiteStoryButtons, &kSiteStorySkip, &kSiteStorySkipEnter,
                            &kSiteStorySceneSkip, &kSiteStoryMovieSkip[0], &kSiteStoryMovieSkip[1], &kSiteStoryMovieEnter, &kSiteStoryPage[0], &kSiteStoryPage[1], &kSiteStoryPage[2],
                            &kSiteStoryPage[3], &kSiteStoryDoor, &kSiteStoryDrop, &kSiteStoryPlace, &kSiteStoryGot, &kSiteStoryWindow, &kSiteStoryLoad, &kSiteStoryNew, &kSiteStoryReplay, &kSiteStoryRetry, &kSiteStoryShop,
                            &kSiteStoryProfileSkip[0], &kSiteStoryProfileSkip[1], &kSiteStoryProfileSkip[2], &kSiteStoryProfileSkip[3]};
    for (const SiteDef* s : all)
        if (!BytesMatch(s->va, s->bytes, s->len)) {
            Log("story: %s at %08X differs from DP.exe 1.01b, no co-op story", s->name, s->va);
            return;
        }
    static const struct { u32 va; u8 bytes[8]; } calls[] = {{0x4332C0, {0x56, 0x57, 0x8B, 0xF9, 0xF7, 0x47, 0x04, 0x00}},
                                                            {0x454110, {0x51, 0x53, 0x55, 0x56, 0x57, 0x8D, 0xA9, 0x6A}}, {0x6C5DA0, {0x55, 0x8B, 0xEC, 0x51, 0x89, 0x4D, 0xFC, 0x8B}},
                                                            {0x455690, {0x8B, 0x44, 0x24, 0x04, 0x50, 0xE8, 0x86, 0xFF}},
                                                            {0x6C86C0, {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08, 0x89, 0x4D}},
                                                            {0x5CFE40, {0x0F, 0xB6, 0x44, 0x24, 0x08, 0x83, 0xEC, 0x28}},
                                                            {0x5DF5B0, {0x81, 0xEC, 0x84, 0x00, 0x00, 0x00, 0xA1, 0xCC}},
                                                            {0x46B050, {0x8B, 0x44, 0x24, 0x04, 0x83, 0xEC, 0x28, 0x6A}}, {0x46B0E0, {0x8B, 0x44, 0x24, 0x08, 0x8B, 0x4C, 0x24, 0x04}}};
    for (const auto& c : calls)
        if (!BytesMatch(c.va, c.bytes, 8)) {
            Log("story: the function at %08X differs from DP.exe 1.01b, no co-op story", c.va);
            return;
        }
    bool ok = Detour(kSiteStoryStart, (const void*)StartHook, (void**)&g_startWas) && Detour(kSiteStoryCommand, (const void*)CommandHook, (void**)&g_commandWas);
    ok = ok && Call(kSiteStoryScripts, (const void*)ScriptsHook) && Call(kSiteStoryUpdate, (const void*)UpdateHook);
    ok = ok && Call(kSiteStoryChoice, (const void*)ChoiceHook) && Call(kSiteStoryButtons, (const void*)ButtonsHook);
    static const u8 past[2] = {0xEB, 0x19};
    ok = ok && Call(kSiteStorySkip, (const void*)SkipHook) && WriteCode(kSiteStorySkipEnter.va, past, 2);
    ok = ok && Call(kSiteStorySceneSkip, (const void*)SceneSkipHook) && Call(kSiteStoryMovieSkip[0], (const void*)MovieSkipHook) &&
         Call(kSiteStoryMovieSkip[1], (const void*)MovieSkipHook) && Call(kSiteStoryMovieEnter, (const void*)MovieEnterHook);
    for (const SiteDef& s : kSiteStoryProfileSkip) ok = ok && Call(s, (const void*)ProfileSkipHook);
    for (const SiteDef& s : kSiteStoryPage) ok = ok && Call(s, (const void*)PageHook);
    ok = ok && Call(kSiteStoryDoor, (const void*)SwingHook) && Detour(kSiteStoryDrop, (const void*)DropHook, (void**)&g_dropWas) &&
         Detour(kSiteStoryPlace, (const void*)PlaceHook, (void**)&g_placeWas) && Detour(kSiteStoryGot, (const void*)GotHook, (void**)&g_gotWas) &&
         Detour(kSiteStoryWindow, (const void*)WindowHook, (void**)&g_windowWas);
    ok = ok && Call(kSiteStoryLoad, (const void*)LoadHook) && Call(kSiteStoryNew, (const void*)NewHook) && Call(kSiteStoryReplay, (const void*)ReplayHook) &&
         Call(kSiteStoryRetry, (const void*)RetryHook) && Call(kSiteStoryShop, (const void*)ShopHook);
    g_hooks = ok;
    Log("story: the co-op story is %s", ok ? "ready (an experiment)" : "not ready, a hook could not be set");
}

}  // namespace ufx
