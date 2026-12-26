// netbot: stand-ins for the other players, for trying the multiplayer with ONE running game (or with none: bots talk to each
// other on the build host). Everything it decides about a datagram and everything it sends goes through net::Session of
// src/netproto.h, the same code the game runs: what is tried with bots is the game's own network code.
//
//   netbot <address[:port]> [--circle] [--car] [--players N] [--loss N] [--seconds N]
//       joins a game's server (F10 -> Multiplayer -> start a server). By default it is that game's York once more: everything he
//       does (his motions, weapon, shots, car) is sent back a second and a half later. On foot it walks where he has walked, a few
//       steps behind him (nettrail.h): a bot knows no walls, and 30 units aside, as it used to go, it went through the furniture.
//       His car it still drives 30 units aside. --circle: it walks, runs and stands on a circle around him instead, through
//       whatever is there; --car: it drives a circle in car number 7.
//       --players N (2 or 3): that many players join from this one program, each from its own port: the first as asked, the
//       others follow him too, and one drives a car.
//   netbot --host [port] [--clock HH:MM] [--weather N] [--seconds N]
//       waits like a server, for up to three callers (other bots, or games that join it: F10 -> Multiplayer -> join 127.0.0.1),
//       and passes each caller's states and chat lines on to the others as a game's server does. With --clock it has a day of
//       its own that starts at HH:MM and runs as the game's does (3 game seconds a second), and with --weather a weather profile
//       0..15: the games that joined should follow both.
//
// With friendly fire on (the server's /ff; a --host bot allows it with --ff) a bot takes hits, says "beaten" when its health is
// gone, and answers each hit with a pistol shot a second later. On foot it also shoots at the player it follows every eight
// seconds, so that being hit can be tried even when hitting does not work.
//
// A bot with a car (--car) takes part in the races (/race 1, 2, 3): it drives from point to point in straight lines, --speed N
// units a second (150 = 54 km/h). A --host bot calls one itself with --race N, five seconds after it has a caller.
//
// The co-op story: a joining bot is a player whose game is always ready. It takes everything a server's game tells, says of every
// event that it has come, and prints what it was told. With --host --story it is the server of a story: a game that joins it from
// its main menu begins a new game by itself, and the bot takes and passes on what that game tells (the first event of the game,
// a flag, an item).
//
// --loss N: N per cent of datagrams are dropped both ways.
// It prints what it hears every five seconds: every other player's place, the ping and the loss, and the chat lines.
#ifdef _WIN32
#include <winsock2.h>
typedef int socklen_t;
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
typedef int SOCKET;
#define INVALID_SOCKET (-1)
#define closesocket close
static unsigned NowMs() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (unsigned)(t.tv_sec * 1000u + t.tv_nsec / 1000000u) + 100000u; }
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/netproto.h"
#include "../src/netplay.h"
#include "nettrail.h"

using namespace ufx;
using namespace ufx::net;

#ifdef _WIN32
// The same clock as the game's (NetClock in net_coop.cpp): GetTickCount steps by 15.6 ms, and a bot that stamps its states with
// it shows a shaking figure that is the bot's own doing.
static unsigned NowMs() {
    LARGE_INTEGER perSecond, count;
    if (!QueryPerformanceFrequency(&perSecond) || !QueryPerformanceCounter(&count)) return GetTickCount();
    return ClockMs(count.QuadPart, perSecond.QuadPart);
}
#endif

static void Text16(uint16_t* to, const char* from, int max) {
    int n = 0;
    for (; n < max - 1 && from[n]; ++n) to[n] = (unsigned char)from[n];
    to[n] = 0;
}
static void Text8(char* to, const uint16_t* from, int max) {
    int n = 0;
    for (; n < max - 1 && from[n]; ++n) to[n] = from[n] < 128 && from[n] >= 32 ? (char)from[n] : '?';
    to[n] = 0;
}
static int g_loss = 0, g_clockStart = -1, g_weather = 0xFF;
static unsigned g_rng = 99;
static bool Drop() {
    g_rng = g_rng * 1664525u + 1013904223u;
    return g_loss > 0 && (int)((g_rng >> 8) % 100u) < g_loss;
}

enum Kind { kDouble, kCircle, kCar };
constexpr int kPrintSeconds = 5;

// Random bytes from the system, for the session's keys.
static void Seed(Session* s) {
    unsigned char bytes[32] = {0};
    bool got = false;
#ifdef _WIN32
    typedef BOOLEAN(WINAPI* GenRandom)(void*, ULONG);
    const HMODULE m = LoadLibraryA("advapi32.dll");
    const GenRandom gen = m ? (GenRandom)(void*)GetProcAddress(m, "SystemFunction036") : nullptr;
    got = gen && gen(bytes, sizeof bytes);
#else
    if (FILE* f = fopen("/dev/urandom", "rb")) {
        got = fread(bytes, 1, sizeof bytes, f) == sizeof bytes;
        fclose(f);
    }
#endif
    if (!got) printf("netbot: the system gave no random bytes, the keys are made from the clock\n");
    s->Seed(bytes, sizeof bytes);
    const unsigned now = NowMs();
    s->Seed(&now, sizeof now);
}

// One player of this program: a server, or one that joined.
struct Bot {
    SOCKET s = INVALID_SOCKET;
    bool host = false;
    Kind kind = kDouble;
    char nick[16] = "Bot";
    char tag[24] = "netbot";
    Session session;
    int taken[kMaxPlayers] = {0}, dropped = 0;
    unsigned start = 0, lastSend = 0, lastChat = 0, lastStep = 0, lastAny = 0;
    uint32_t lastSeq[kMaxPlayers] = {0};
    bool done = false;
    // How the bot moves is copied from the York it follows: the motions he plays while he stands, walks, runs and sits at the wheel (York's own by number until learnt).
    int motionFor[4] = {0x2413, 0x241E, 0x2421, 0x2590};
    CycleWatch watch;
    struct Past { unsigned at; NetPeerState s; };
    Past ring[64] = {};
    int ringAt = 0;
    Trail trail;
    bool circles = false;            // --circle: round him, through walls
    float gap = 9.f, side = 8.f;     // how far behind him it walks, and where it stands when he has just come
    float angle = 0.f, aside = 30.f, radius = 12.f, centre[3] = {0, 0, 0};
    bool haveCentre = false;
    // The bot's own gun in a fight: York's as he last fired it, a pistol until then. It stops, turns to the one it shoots at, takes
    // aim for a moment, and the flash comes with the shot that counts.
    int gunItem = 22, gunStand = 0x2509, gunFire = 0x250A;
    unsigned aimFrom = 0, aimUntil = 0, firedAt = 0;
    uint32_t seenShots[kMaxPlayers] = {0};
    uint32_t shots = 1, fires = 0, hisShots = 0, pastShots = 0, pastSeq = 0;
    bool aims = false, hisShotsKnown = false;
    float aimPos[3] = {0.f, 0.f, 0.f}, lastPos[3] = {0.f, 0.f, 0.f};
    int health = 100, shootAt = -1;
    unsigned shootWhen = 0, safeUntil = 0, ownShot = 0;
    int raceId = 0, raceNext = 0;    // the race it drives, and the point it drives to
    float raceAt[3] = {0.f, 0.f, 0.f}, raceYaw = 0.f, raceSpeed = 150.f;

    // ---- the co-op story
    bool story = false, toldMode[kMaxPlayers] = {false};
    int records = 0, foesTold = 0;
    unsigned storyPrint = 0;
    // Its blows and shots in the story. It has no world: whom they hurt it works out from the places of the enemies the server tells,
    // and what stands before its figure (a fence) the server looks for itself.
    struct Foe { FoeWire w; unsigned at; uint8_t area, variant; } foes[64] = {};
    unsigned storyRun = 0, strikeAt = 0, struckAt = 0;
    bool strikesGun = false;
    void Heard(const WireFoes& p, unsigned now) {
        for (int i = 0; i < p.count && i < kFoesPerPacket; ++i) {
            Foe* to = nullptr;
            for (Foe& f : foes) if (f.at && f.w.key == p.foe[i].key) to = &f;
            for (Foe& f : foes) if (!to && (!f.at || now - f.at > 2000)) to = &f;
            if (to) *to = {p.foe[i], now ? now : 1u, p.area, p.variant};
        }
    }
    void Struck(const NetPeerState& mine, unsigned now, bool gun) {
        if (!storyRun || host || mine.inCar || (struckAt && now - struckAt < (gun ? 60u : 500u))) return;
        struckAt = now ? now : 1u;
        strikesGun = gun;
        strikeAt = now + (gun ? 0u : 300u);  // (a blow lands a little after it is begun)
        if (!strikeAt) strikeAt = 1;
        printf("%s: %s (item %d, motions %d and %d)\n", tag, gun ? "shoots" : "strikes", mine.weapon, mine.motion, mine.layerMotion);
    }
    void Lands(const NetPeerState& mine, unsigned now) {
        if (!strikeAt || (int)(now - strikeAt) < 0) return;
        strikeAt = 0;
        if (!strikesGun) session.TellStory(0, Rec(52, (uint16_t)mine.weapon));
        Foe* best = nullptr;
        float least = strikesGun ? 250.f : 15.f;
        for (Foe& f : foes) {
            if (!f.at || now - f.at > 1500 || (f.w.flags & kFoeDead) || f.w.health <= 0 || IsBossKey(f.w.key) || f.area != mine.zone[0] || f.variant != mine.zone[1]) continue;
            const float x = f.w.pos[0] - mine.pos[0], z = f.w.pos[2] - mine.pos[2], d = sqrtf(x * x + z * z);
            const float along = d > 0.1f ? (x * sinf(mine.yaw) + z * cosf(mine.yaw)) / d : 1.f;
            if (d >= least || along < (strikesGun ? 0.94f : 0.3f) || fabsf(f.w.pos[1] - mine.pos[1]) > 30.f) continue;
            least = d;
            best = &f;
        }
        if (!best) return;
        const unsigned loss = strikesGun ? 10 : 30;
        session.TellStory(0, Rec(48, best->w.key, best->area | (unsigned)best->variant << 8 | 1u << 16, loss, storyRun << 16));
        printf("%s: takes %u from enemy %u, %d units away (health %d before)\n", tag, loss, best->w.key, (int)least, best->w.health);
    }
    StoryMsg Rec(uint8_t kind, uint16_t a, uint32_t b = 0, uint32_t c = 0, uint32_t d = 0) {
        StoryMsg m = {};
        m.kind = kind;
        m.who = (uint8_t)(session.me() < 0 ? 0 : session.me());
        m.a = a;
        m.b = b;
        m.c = c;
        m.d = d;
        return m;
    }
    void Story(unsigned now) {
        enum { kMode = 32, kBegin = 33, kNew = 36, kChapter = 37, kReady = 40, kRun = 41, kFoeHit = 48, kFoeDead = 49 };
        if (host && story)
            for (int n = 1; n < kMaxPlayers; ++n) {
                if (!session.StoryWith(n)) toldMode[n] = false;
                else if (!toldMode[n]) toldMode[n] = session.TellStory(n, Rec(kMode, 0, 6));
            }
        StoryMsg m;
        int from = 0;
        while (session.NextStory(&from, &m)) {
            ++records;
            if (host) {
                if (m.kind == kRun) {
                    printf("%s: player %d is in run %u of the story\n", tag, from, m.a);
                    if (m.a != 1) session.TellStory(from, Rec(kNew, 1));
                } else {
                    for (int n = 1; n < kMaxPlayers; ++n)
                        if (n != from || m.kind < kStFirstOther) session.TellStory(n, m);  // (a state goes back to him too: that settles it)
                }
            } else if (m.kind == kMode) {
                printf("%s: the server plays a co-op story\n", tag);
                session.TellStory(0, Rec(kRun, 0));
            } else if (m.kind == kBegin) {
                printf("%s: the beginning of run %u: place %u %u %u, chapter %u\n", tag, m.a, m.b & 255, m.b >> 8 & 255, m.b >> 16 & 255, m.c >> 16 & 255);
            } else if (m.kind == kNew || m.kind == kReady) {
                printf("%s: run %u: %s\n", tag, m.a, m.kind == kNew ? "a new game" : "everything has come");
                // Its game is always ready: it plays in the run at once. When everything has come it lacks nothing (bit 2); asking again
                // each time made the server tell the whole state once a second (seen in the log of 2026-12-24).
                session.TellStory(0, Rec(kRun, m.a, m.kind == kReady ? 5 : 1));
                storyRun = m.a;
            }
            if (m.kind == kStEvent) printf("%s: player %d starts event %u of script %u\n", tag, m.who, m.b >> 16, m.b & 0xFFFF);
            else if (m.kind == kStEventAt) session.TellStory(from, Rec(kStEventHere, m.a, m.who, 1));
            else if (m.kind == kStEventEnd) printf("%s: player %d's event is over (his event number %u)\n", tag, m.who, m.a);
            else if (m.kind == kStAdd && m.a == 0) {  // the first cell is the money, told as a float
                float money;
                memcpy(&money, &m.b, 4);
                printf("%s: player %d, money %+.2f\n", tag, m.who, money);
            } else if (m.kind == kStSet || m.kind == kStAdd) printf("%s: player %d, state %u %s %d\n", tag, m.who, m.a, m.kind == kStAdd ? "+" : "=", (int)m.b);
            else if (m.kind == kChapter) printf("%s: chapter %u, step %u\n", tag, m.b & 255, m.b >> 8 & 255);
            else if (m.kind == kFoeHit) printf("%s: player %d takes %u from enemy %u\n", tag, m.who, m.c, m.a);
            else if (m.kind == kFoeDead) printf("%s: enemy %u is dead (player %d)\n", tag, m.a, m.who);
        }
        WireFoes p;
        while (session.NextFoes(&p)) {
            foesTold += p.count;
            if (p.run == storyRun) Heard(p, now);
        }
        if (now - storyPrint >= 5000u) {
            storyPrint = now;
            if (records || foesTold) printf("%s: %d records of the story, %d places of enemies in 5 s\n", tag, records, foesTold);
            records = foesTold = 0;
        }
    }

    bool Heard(int n) const { return session.Heard(n); }
    // The York it copies and circles: the server's for one that joined, the first caller heard for a server.
    int Follow() const {
        if (!host) return Heard(0) ? 0 : -1;
        for (int n = 1; n < kMaxPlayers; ++n)
            if (Heard(n)) return n;
        return -1;
    }
    // A suit of its own (a row of the game's suit tables, 2..9: York's third to tenth), another one for every bot, and the next
    // row while the York it follows wears that one: three men in one suit could not be told apart. (Row 1 is the add-on's.)
    int Suit(int his) const {
        static const int rows[kMaxPlayers] = {2, 4, 6, 8};
        const int n = session.me();
        const int own = rows[n > 0 && n < kMaxPlayers ? n : 0];
        return own == his ? own + 1 : own;
    }
    static void SendRaw(void* ctx, const void* data, int size, uint32_t ip, uint16_t port) {
        if (Drop()) return;
        sockaddr_in to = {};
        to.sin_family = AF_INET;
        to.sin_addr.s_addr = ip;
        to.sin_port = port;
        sendto(((Bot*)ctx)->s, (const char*)data, size, 0, (sockaddr*)&to, sizeof to);
    }

    void Events() {
        NetEvent e;
        while (session.Next(&e)) {
            char name[28], text[100];
            Text8(name, e.name, 28);
            Text8(text, e.text, 100);
            switch (e.kind) {
            case NetEvent::kHeard:
                lastSeq[e.who] = 0;
                printf("%s: player %d, %s, is heard%s (port %d)\n", tag, e.who, name, e.a ? " through the server" : "", ntohs(e.port));
                break;
            case NetEvent::kRestarted: printf("%s: player %d's game was started again\n", tag, e.who); lastSeq[e.who] = 0; break;
            case NetEvent::kGone: {
                static const char* const why[5] = {"he left", "nothing for 5 s", "the server no longer names him", "silent", "put out"};
                printf("%s: player %d is gone (%s)\n", tag, e.who, why[e.a >= 0 && e.a < 5 ? e.a : 3]);
                break;
            }
            case NetEvent::kNumber: printf("%s: this bot is player %d\n", tag, e.who); break;
            case NetEvent::kMoved: printf("%s: player %d calls from port %d now (was %d)\n", tag, e.who, ntohs((unsigned short)e.a), ntohs((unsigned short)e.b)); break;
            case NetEvent::kFull: printf("%s: the server is full\n", tag); done = true; break;
            case NetEvent::kOut: printf("%s: put out of the session (%s)\n", tag, e.a == kByeBanned ? "banned" : e.a == kByeLocked ? "the door is closed" : "kicked"); done = true; break;
            case NetEvent::kRights: printf("%s: this bot is %s\n", tag, e.a ? "an administrator now" : "an administrator no longer"); break;
            case NetEvent::kAct: printf("%s: player %d did act %d (%d)\n", tag, e.who, e.a, e.b); break;
            case NetEvent::kFire: printf("%s: friendly fire is %s\n", tag, e.a ? "on" : "off"); break;
            case NetEvent::kDaySet: printf("%s: the time was set to %d:%02d\n", tag, e.a / 60, e.a % 60); break;
            case NetEvent::kGather: printf("%s: everybody is called to place %d%s\n", tag, e.a > (int)kOutside ? e.a - (int)kOutside : e.a, e.a > (int)kOutside ? ", before its door" : ""); break;
            case NetEvent::kRace: {
                static const char* const news[6] = {"is called on circuit", "the cars go to the grid", "the start", "finished", "is over", "is off"};
                if (e.a == NetEvent::kRaceDone) printf("%s: race: player %d finished in %d ms\n", tag, e.who, e.b);
                else printf("%s: race: %s %d\n", tag, news[e.a >= 0 && e.a < 6 ? e.a : 0], e.b);
                break;
            }
            case NetEvent::kSky: printf("%s: the weather was set to %d\n", tag, e.a); break;
            case NetEvent::kDown: printf("%s: player %d was beaten by player %d\n", tag, e.who, e.a); break;
            case NetEvent::kHit: {
                const unsigned now = NowMs();
                if ((int)(safeUntil - now) > 0 && safeUntil) break;
                health -= HitPercent(e.a, e.b);
                printf("%s: hit by player %d with item %d (%d rays), health %d\n", tag, e.who, e.a, e.b, health > 0 ? health : 0);
                if (health <= 0) {
                    session.Down(e.who, now);
                    health = 100;
                    safeUntil = (now + 5000u) | 1u;
                    shootAt = -1;
                } else if (shootAt < 0) {
                    shootAt = e.who;
                    shootWhen = now + 1000;
                }
                break;
            }
            case NetEvent::kClosed: printf("%s: the server closed the session\n", tag); done = true; break;
            case NetEvent::kServerLost: printf("%s: nothing from the server for 5 s\n", tag); break;
            case NetEvent::kNoAnswer: printf("%s: no answer from the server in 6 s\n", tag); break;
            case NetEvent::kOtherVersion: printf("%s: a datagram of protocol version %d (this bot speaks %d)\n", tag, e.a, kVersion); break;
            case NetEvent::kChat: printf("%s: chat: player %d, %s: %s\n", tag, e.who, name, text); break;
            case NetEvent::kMuted: printf("%s: player %d is not shown for %d s (too many changes)\n", tag, e.who, e.a); break;
            case NetEvent::kFlood: dropped += e.a; printf("%s: %d datagrams of player %d were dropped for their number\n", tag, e.a, e.who); break;
            default: break;
            }
        }
    }

    void Receive(unsigned now) {
        for (int k = 0; k < 192; ++k) {
            unsigned char data[704];
            sockaddr_in from = {};
            socklen_t fromLen = sizeof from;
            const int got = (int)recvfrom(s, (char*)data, sizeof data, 0, (sockaddr*)&from, &fromLen);
            if (got <= 0) break;
            if (Drop()) continue;
            session.Receive(data, got, from.sin_addr.s_addr, from.sin_port, now, now);
            Events();
            if (done) return;
            for (int n = 0; n < kMaxPlayers; ++n) {
                if (!Heard(n) || session.View(n).seq == lastSeq[n]) continue;
                lastSeq[n] = session.View(n).seq;
                Watch(n, session.View(n).last);
                lastAny = now;
                ++taken[n];
                if (n != Follow()) continue;
                Learn(session.View(n).last);
                const NetPeerState& last = session.View(n).last;
                if (last.inCar || last.passenger) trail.known = false;  // (from where he gets out it begins again)
                else if (last.zone[0] != kNowhere) trail.Hear(last.pos, last.yaw, last.zone, side);
                ring[ringAt++ % 64] = {now, last};
                // Only a motion that goes round. (Whatever he played at that speed was taken before: York got into his car, that
                // became the bot's "standing", and it slid round him sitting on nothing.)
                // (And on foot only one of the player's own, 2413h..2554h: he already sits, in a cycle of its own from the
                // residents' motions, while he is still getting in.)
                const bool own = last.kind == 3 || (last.motion >= 0x2413 && last.motion <= 0x2554);
                if (own && !last.paused && !last.passenger && last.kind >= 0 && last.kind <= 3 && watch.Step(last.motion, last.kind, last.motionFrame)) motionFor[last.kind] = last.motion;
            }
        }
        session.Tick(now);
        Events();
    }

    void Send(unsigned now) {
        if (!session.HaveTarget() || now - lastSend < 45) return;
        lastSend = now;
        const float dt = (float)(now - lastStep) / 1000.f;
        lastStep = now;
        const int f = Follow();
        const bool heard = f >= 0;
        const NetPeerState none = NetPeerState();
        const NetPeerState& last = heard ? session.View(f).last : none;
        const bool car = kind == kCar;
        NetPeerState mine = {};
        mine.motion = mine.layerMotion = -1;
        mine.rideWith = -1;
        // On foot the circle goes round the other York wherever he walks. In a car it stays where he stood when the bot first
        // heard him (moved only when he has gone far away), or he could never walk up to the car; and the car waits while he
        // stands near it and is not yet inside, so he can get in.
        // A walker does the same while he sits in a car, on a wider circle: the bot knows no walls, and the narrow one led
        // through the car's body.
        const bool sits = heard && (last.inCar || last.passenger);
        if (heard && ((!car && !sits) || !haveCentre || fabsf(last.pos[0] - centre[0]) > 400.f || fabsf(last.pos[2] - centre[2]) > 400.f)) {
            for (int i = 0; i < 3; ++i) centre[i] = last.pos[i];
            haveCentre = true;
        }
        const float cx = haveCentre ? centre[0] : 0.f, cy = haveCentre ? centre[1] : 0.f, cz = haveCentre ? centre[2] : 0.f;
        // on foot: 8 s walking, 8 s running, 4 s standing, and again; in a car: always driving
        const unsigned phase = ((now - start) / 1000u) % 20u;
        const int moves = car ? 3 : phase < 8 ? 1 : phase < 16 ? 2 : 0;
        const float wide = sits ? 32.f : 12.f, most = 6.f * (dt < 0.2f ? dt : 0.2f);  // (eased, or the figure would jump)
        radius += wide - radius > most ? most : wide - radius < -most ? -most : wide - radius;
        const float r = car ? 45.f : radius;
        bool waits = false;
        if (car && heard && !last.passenger) {
            const float wx = cx + r * cosf(angle) - last.pos[0], wz = cz + r * sinf(angle) - last.pos[2];
            waits = wx * wx + wz * wz < 28.f * 28.f;
        }
        const float speed = waits || aims ? 0.f : car ? 22.f : moves == 1 ? 5.5f : moves == 2 ? 15.f : 0.f;  // units a second, as York's own
        angle += speed / r * dt;
        mine.pos[0] = cx + r * cosf(angle);
        mine.pos[1] = cy;
        mine.pos[2] = cz + r * sinf(angle);
        mine.yaw = atan2f(-sinf(angle), cosf(angle));  // forward = (sin, cos) of the heading: the tangent of the circle
        for (int i = 0; i < 3; ++i) { mine.zone[i] = last.zone[i]; mine.carPos[i] = mine.pos[i]; }
        mine.carRot[1] = mine.yaw;
        mine.kind = moves;
        mine.motion = motionFor[moves];
        mine.inCar = car;
        mine.car = car ? 7 : 0;
        mine.carSpeed = car ? speed : 0.f;
        mine.carSteer = car ? 0.25f : 0.f;
        mine.carLamps = car ? (waits ? 0x90u : 0x10u) : 0u;  // headlights, and the brake lamp while it waits
        mine.motionFrame = -1.f;  // the bot has no animator: the game runs the cycle on its own
        mine.motionRate = 1.f;
        mine.clock = g_clockStart >= 0 ? (uint32_t)((g_clockStart + (now - start) * 3u / 1000u) % 86400u) : 0xFFFFFFFFu;
        mine.weather = (uint8_t)g_weather;
        if (kind == kDouble && !host) {  // the double: his own state of a second and a half ago, aside
            const Past* best = nullptr;
            for (const Past& p : ring)
                if (p.at && now - p.at >= 1500 && (!best || p.at > best->at)) best = &p;
            if (!best || !heard) {
                // Nothing of his is old enough yet, and a server sends nothing until it has heard its caller: a first state
                // that only says "here I am" (no place of the game, marked paused) opens the session.
                NowhereYet(&mine);
            } else {
                // Where he was exactly a second and a half ago, between two of his states (the buffer that smooths him here).
                // The newest state old enough, sent as it was with the bot's own stamp, was up to 50 ms off in time: the double
                // shook by that much of his speed, which looked like a fault of the game.
                mine = best->s;
                session.View(f).snaps.Sample(now, 1500, &mine);
                mine.paused = false;
                mine.passenger = false;  // (his ride is his own: the double sits in no car)
                mine.rideWith = -1;
                mine.clock = 0xFFFFFFFFu;  // the double has no day of its own
                mine.weather = 0xFF;
                mine.pos[0] += aside;
                mine.carPos[0] += aside;
            }
        }
        if (!car && !circles && !mine.inCar && heard && trail.known) {
            trail.Step(aims ? 0.f : dt, gap);
            for (int i = 0; i < 3; ++i) { mine.pos[i] = mine.carPos[i] = trail.at[i]; mine.zone[i] = last.zone[i]; }
            const int does = !trail.moves ? 0 : trail.runs ? 2 : 1;
            // Standing, the double does what he did a second and a half ago; the rest are the cycles learnt from him.
            if (does || mine.kind != 0 || kind != kDouble || host) {
                mine.kind = does;
                mine.motion = motionFor[does];
                mine.motionFrame = -1.f;
                mine.motionRate = 1.f;
            } else {
                trail.Turn(mine.yaw, dt);
            }
            mine.yaw = trail.yaw;
        }
        // Bots alone have nobody to take the place from: their cars are in the town.
        if (car && mine.zone[0] == kNowhere) for (uint32_t& z : mine.zone) z = 0;
        if (car) Race(&mine, heard ? last.pos[1] : 0.f, now, dt);
        if (!heard && !host) NowhereYet(&mine);  // (a walker has no circle to walk before it has heard the York it circles)
        Aim(&mine, now);
        mine.suit = Suit(last.suit);
        mine.health = health;
        uint16_t name[16];
        Text16(name, nick, 16);
        session.SendState(mine, name, now, now);
    }

    // A bot with a car drives the race: from the grid in straight lines from point to point (it knows no walls), a little slower
    // than a good driver, each bot at its own speed.
    void Race(NetPeerState* mine, float height, unsigned now, float dt) {
        RaceView v;
        int32_t clock;
        const int me = session.me();
        if (!session.Race(&v, &clock, now) || !RaceIn(v, me) || (v.phase != kRaceGrid && v.phase != kRaceRun)) {
            raceId = 0;
            return;
        }
        const RaceCourse& c = CourseOf(v.course);
        if (raceId != v.id) {
            raceId = v.id;
            raceNext = 0;
            RaceGrid(v.course, RaceSlot(v.entrants, me), sinf(c.yaw), cosf(c.yaw), raceAt);
            raceYaw = c.yaw;
            printf("%s: on the grid of circuit %d, place %d\n", tag, v.course, RaceSlot(v.entrants, me) + 1);
        }
        const float speed = raceSpeed + 12.f * (float)me;
        float left = clock >= 0 ? speed * (dt < 0.2f ? dt : 0.2f) : 0.f;
        const bool moves = left > 0.f && raceNext < kRacePoints;
        while (left > 0.f && raceNext < kRacePoints) {
            const RaceCourse::Point& p = c.point[raceNext];
            const float dx = (float)p.x - raceAt[0], dz = (float)p.z - raceAt[2], d = sqrtf(dx * dx + dz * dz);
            if (d <= left) {
                ++raceNext;
                left -= d;
                continue;
            }
            raceYaw = atan2f(dx, dz);
            raceAt[0] += dx / d * left;
            raceAt[2] += dz / d * left;
            raceAt[1] += ((p.y ? (float)p.y : height) - raceAt[1]) * (left / d);
            left = 0.f;
        }
        for (int i = 0; i < 3; ++i) mine->pos[i] = mine->carPos[i] = raceAt[i];
        mine->yaw = mine->carRot[1] = raceYaw;
        mine->carSpeed = moves ? speed : 0.f;
        mine->carSteer = 0.f;
        mine->carLamps = moves ? 0x10u : 0x90u;
    }

    // Another player fired: says how far beside this bot he was looking (to see that a shot is aimed).
    void Watch(int n, const NetPeerState& s) {
        if (s.shots != seenShots[n] && seenShots[n] && !s.inCar) {
            const float turn = s.yaw - atan2f(lastPos[0] - s.pos[0], lastPos[2] - s.pos[2]);
            printf("%s: player %d fires, %d degrees beside this bot\n", tag, n, (int)(fabsf(atan2f(sinf(turn), cosf(turn))) * 57.29578f));
        }
        seenShots[n] = s.shots;
    }
    // How York shoots: his gun, the motion he stands in with it and the one of the shot, taken the moment he fires.
    void Learn(const NetPeerState& s) {
        if (hisShotsKnown && s.shots != hisShots && s.weapon >= kFirstGun && s.kind == 0 && s.motion >= 0x2478 && s.motion <= 0x2519 && s.layerOn && s.layerMotion >= 0x2478 &&
            s.layerMotion <= 0x2519) {
            gunItem = s.weapon;
            gunStand = s.motion;
            gunFire = s.layerMotion;
        }
        hisShots = s.shots;
        hisShotsKnown = true;
    }
    void Aim(NetPeerState* mine, unsigned now) {
        // (the double outside a fight fires the player's shots after him; one count goes on through both)
        if (kind == kDouble && !session.Fire()) {
            const bool knows = pastShots || pastSeq, more = mine->shots != pastShots && mine->shots - pastShots < 8;
            if (more) shots += mine->shots - pastShots;
            if (mine->layerSeq != pastSeq) ++fires;
            // A blow: a new motion of the upper body with a thing in the hand (247Dh only takes it out), or the thing wore off.
            const bool gun = mine->weapon >= kFirstGun;
            if (knows && mine->weapon > 0 && (more || (!gun && mine->layerSeq != pastSeq && mine->layerOn && mine->layerMotion != 0x247D))) Struck(*mine, now, gun);
            Lands(*mine, now);
        }
        pastShots = mine->shots;
        pastSeq = mine->layerSeq;
        mine->shots = shots;
        aims = false;
        if (kind != kCar && session.Fire() && !mine->inCar) {
            // In a fight the double keeps the player's steps but not his gun: his shots, repeated 1.5 s late, went wherever he had aimed.
            mine->weapon = gunItem;
            mine->layerOn = mine->waistOn = false;
            mine->layerMotion = -1;
            // Nor his flinch: the double played it 1.5 s after hitting him, as if the shot had hurt the bot. So in a fight it has only
            // the motions that go round: standing, walking, running.
            if (mine->kind >= 0 && mine->kind <= 2 && mine->motion != motionFor[mine->kind]) {
                mine->motion = motionFor[mine->kind];
                mine->motionFrame = -1.f;
                mine->motionRate = 1.f;
            }
            const int f = shootAt >= 0 ? shootAt : Follow();
            aims = aimFrom && (int)(now - aimFrom) >= 0 && (int)(aimUntil - now) > 0 && Heard(f);
            if (aims) {
                const NetPeerState& at = session.View(f).last;
                const float* to = at.inCar ? at.carPos : at.pos;
                for (int i = 0; i < 3; ++i) mine->pos[i] = mine->carPos[i] = aimPos[i];
                mine->yaw = atan2f(to[0] - aimPos[0], to[2] - aimPos[2]);
                mine->kind = 0;
                mine->motion = gunStand;
                mine->motionFrame = -1.f;
                mine->motionRate = 1.f;
                if (firedAt && now - firedAt < 500) {
                    mine->layerOn = true;
                    mine->layerMotion = gunFire;
                }
            }
        }
        mine->layerSeq = fires;
        if (aims) return;
        const int since = aimUntil ? (int)(now - aimUntil) : -1;  // (back to where it would be by now, not in one jump)
        if (since >= 0 && since < 800 && !mine->inCar)
            for (int i = 0; i < 3; ++i) mine->pos[i] = mine->carPos[i] = aimPos[i] + (mine->pos[i] - aimPos[i]) * ((float)since / 800.f);
        for (int i = 0; i < 3; ++i) lastPos[i] = mine->pos[i];
    }

    void Fight(unsigned now) {
        const int f = Follow();
        if (!session.Fire() || f < 0 || session.View(f).last.inCar) ownShot = now;  // (nobody is shot at in a race)
        else if (kind != kCar && shootAt < 0 && now - ownShot > 8000) {
            ownShot = now;
            shootWhen = now + 700;
            shootAt = f;
        }
        if (shootAt >= 0 && !aims && (!aimUntil || (int)(aimUntil - now) <= 0) && (int)(shootWhen - now) <= 700) {  // takes aim where it is now
            aimFrom = now;
            aimUntil = shootWhen + 600;
            for (int i = 0; i < 3; ++i) aimPos[i] = lastPos[i];
        }
        if (shootAt < 0 || (int)(now - shootWhen) < 0) return;
        printf("%s: shoots at player %d%s\n", tag, shootAt, session.Strike(shootAt, 22, 1, now) ? "" : " (does not count)");
        ++shots;
        ++fires;
        firedAt = now;
        shootAt = -1;
    }

    void Chat(unsigned now) {
        const int link = host ? Follow() : 0;
        if (!Heard(link) || now - lastChat <= 15000) return;
        lastChat = now;
        char line[96];
        uint16_t wide[96];
        snprintf(line, sizeof line, "ping %d ms, loss %d %%", session.View(link).ping, session.View(link).loss.Percent());
        Text16(wide, line, 96);
        session.Say(wide, now);
    }

    void Print(unsigned now) {
        for (int n = 0; n < kMaxPlayers; ++n) {
            NetPeerState shown = {};
            if (!Heard(n) || !session.View(n).snaps.Sample(now, 100, &shown)) continue;
            printf("%s: player %d %s at %.1f %.1f %.1f%s, motion %d, suit %d, weapon %d, ping %d ms, loss %d %%, %d states a second\n", tag, n, shown.inCar ? "in a car" : "on foot",
                   shown.inCar ? shown.carPos[0] : shown.pos[0], shown.pos[1], shown.inCar ? shown.carPos[2] : shown.pos[2], shown.paused ? " (paused)" : "",
                   shown.motion, shown.suit, shown.weapon, session.View(n).ping, session.View(n).loss.Percent(), taken[n] / kPrintSeconds);
            taken[n] = 0;
        }
        if (dropped) printf("%s: %d datagrams dropped for their number so far\n", tag, dropped);
    }
};

int main(int argc, char** argv) {
#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    typedef UINT(WINAPI* BeginPeriod)(UINT);
    if (const HMODULE m = LoadLibraryA("winmm.dll"))
        if (const BeginPeriod begin = (BeginPeriod)(void*)GetProcAddress(m, "timeBeginPeriod")) begin(1);
#endif
    bool host = false, fire = false, story = false;
    Kind first = kDouble;
    int seconds = 0, port = 47900, players = 1, race = 0, gather = 0;
    float speed = 150.f;
    const char* address = nullptr;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--host")) { host = true; if (i + 1 < argc && argv[i + 1][0] != '-') port = atoi(argv[++i]); }
        else if (!strcmp(argv[i], "--car")) first = kCar;
        else if (!strcmp(argv[i], "--ff")) fire = true;
        else if (!strcmp(argv[i], "--story")) story = true;
        else if (!strcmp(argv[i], "--race") && i + 1 < argc) race = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--gather") && i + 1 < argc) gather = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--speed") && i + 1 < argc) speed = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "--circle")) first = kCircle;
        else if (!strcmp(argv[i], "--clock") && i + 1 < argc) { int h = 0, m = 0; if (sscanf(argv[++i], "%d:%d", &h, &m) >= 1) g_clockStart = (h % 24) * 3600 + (m % 60) * 60; }
        else if (!strcmp(argv[i], "--weather") && i + 1 < argc) g_weather = atoi(argv[++i]) & 15;
        else if (!strcmp(argv[i], "--loss") && i + 1 < argc) g_loss = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--seconds") && i + 1 < argc) seconds = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--players") && i + 1 < argc) players = atoi(argv[++i]);
        else address = argv[i];
    }
    if (!host && !address) {
        printf("netbot <address[:port]> [--circle] [--car] [--players N] [--loss N] [--seconds N]\nnetbot --host [port] [--clock HH:MM] [--weather N] [--ff] [--story] [--seconds N]\n");
        return 2;
    }
    if (host || players < 1) players = 1;
    if (players > kMaxPlayers - 1) players = kMaxPlayers - 1;
    static Bot bots[kMaxPlayers - 1];
    const unsigned start = NowMs();
    // the players after the first: one more that follows him, then one with a car (or the other way round)
    Kind kinds[3] = {first, first == kCircle ? kCar : kDouble, first == kDouble ? kCar : kDouble};
    for (int b = 0; b < players; ++b) {
        Bot& bot = bots[b];
        bot.host = host;
        bot.kind = host ? (first == kCar ? kCar : kCircle) : kinds[b];
        bot.start = bot.lastStep = bot.lastChat = bot.lastAny = start;
        bot.angle = (float)b * 2.1f;        // each on its own part of the circle
        bot.aside = b ? -30.f : 30.f;
        bot.gap = 9.f + 8.f * (float)b;     // one behind the other
        bot.side = b ? -5.f : 5.f;
        bot.circles = bot.kind == kCircle && first == kCircle;
        bot.raceSpeed = speed;
        if (host) snprintf(bot.nick, sizeof bot.nick, "HostBot");
        else if (b) snprintf(bot.nick, sizeof bot.nick, "Bot%d", b + 1);
        if (players > 1) snprintf(bot.tag, sizeof bot.tag, "netbot %d", b + 1);
        bot.s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (bot.s == INVALID_SOCKET) { printf("no socket\n"); return 1; }
        sockaddr_in me = {};
        me.sin_family = AF_INET;
        bot.session.Bind(Bot::SendRaw, &bot);
        Seed(&bot.session);
        if (host) {
            uint16_t server[24], name[16];
            Text16(server, "netbot", 24);
            Text16(name, bot.nick, 16);
            bot.session.SetNames(server, name);
            bot.session.Host(start);
            bot.story = story;
            bot.session.SetStory(story, start);
            if (fire) bot.session.Act(kActFireOn, 0, start);
            me.sin_port = htons((unsigned short)port);
            if (bind(bot.s, (sockaddr*)&me, sizeof me) != 0) { printf("port %d is taken\n", port); return 1; }
            printf("netbot: a server on UDP port %d, waiting for up to %d callers\n", port, kMaxPlayers - 1);
        } else {
            char ip[64];
            strncpy(ip, address, 63);
            ip[63] = 0;
            if (char* colon = strchr(ip, ':')) { *colon = 0; port = atoi(colon + 1); }
            bot.session.Join(inet_addr(ip), htons((unsigned short)port), start);
            bind(bot.s, (sockaddr*)&me, sizeof me);
            printf("%s: joining %s port %d (%s)\n", bot.tag, ip, port,
                   bot.kind == kCar ? "driving a circle" : bot.kind == kCircle ? "walking a circle" : "follows the other York and repeats what he does 1.5 s late");
        }
#ifdef _WIN32
        u_long noWait = 1;
        ioctlsocket(bot.s, FIONBIO, &noWait);
#else
        fcntl(bot.s, F_SETFL, fcntl(bot.s, F_GETFL, 0) | O_NONBLOCK);
#endif
    }
    unsigned lastPrint = start;
    for (;;) {
        const unsigned now = NowMs();
        if (seconds && now - start > (unsigned)seconds * 1000u) break;
        bool anyLeft = false;
        for (int b = 0; b < players; ++b) {
            Bot& bot = bots[b];
            if (bot.done) continue;
            bot.Receive(now);
            if (bot.done) continue;
            if (now - bot.lastAny > (host ? 120000u : 30000u)) {
                printf("%s: %s\n", bot.tag, host ? "nobody for two minutes, closing the server" : "nothing from the server for 30 s, leaving");
                bot.done = true;
                continue;
            }
            bot.Send(now);
            bot.Story(now);
            bot.Chat(now);
            bot.Fight(now);
            if (host && race && bot.Follow() >= 0 && now - start > 5000u) {
                bot.session.Act(kActRace, 0, now, (uint32_t)race);
                race = 0;
            }
            if (host && gather && bot.Follow() >= 0 && now - start > 5000u) {
                bot.session.Act(kActGather, 0, now, (uint32_t)gather);
                gather = 0;
            }
            anyLeft = true;
        }
        if (!anyLeft) break;
        if (now - lastPrint >= kPrintSeconds * 1000u) {
            lastPrint = now;
            for (int b = 0; b < players; ++b)
                if (!bots[b].done) bots[b].Print(now);
            fflush(stdout);
        }
        // Until something comes, five milliseconds at most. (A plain Sleep(5) took a whole step of Windows' clock, 15.6 ms: the
        // ping of a bot on the same computer read 15 ms, and it sent fewer states than a game does.)
        fd_set wait;
        FD_ZERO(&wait);
        SOCKET top = 0;
        for (int b = 0; b < players; ++b)
            if (!bots[b].done) {
                FD_SET(bots[b].s, &wait);
                if (bots[b].s > top) top = bots[b].s;
            }
        timeval most = {0, 5000};
        select((int)top + 1, &wait, nullptr, nullptr, &most);
    }
    for (int b = 0; b < players; ++b) {
        Bot& bot = bots[b];
        if (!bot.done) bot.session.Leave(NowMs());  // with a goodbye
        closesocket(bot.s);
    }
    return 0;
}
