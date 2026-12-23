// netbot: stand-ins for the other players, for trying the multiplayer with ONE running game (or with none: bots talk to each
// other on the build host). It speaks the protocol of src/netproto.h over UDP and keeps its books with the same PeerView and
// Roster the game uses.
//
//   netbot <address[:port]> [--circle] [--car] [--players N] [--loss N] [--seconds N]
//       joins a game's server (F10 -> Multiplayer -> start a server). By default it is that game's York once more: everything he
//       does (his motions, weapon, shots, suit, car) is sent back a second and a half later, 30 units aside, so the figure shows
//       exactly what a second player would send. --circle: it walks, runs and stands on a circle around him instead (motions as
//       far as it has learnt them from him); --car: it drives a circle in car number 7.
//       --players N (2 or 3): that many players join from this one program, each from its own port: the first as asked, the
//       others the kinds that are left (a walker on the circle, a car, the double).
//   netbot --host [port] [--clock HH:MM] [--weather N] [--seconds N]
//       waits like a server, for up to three callers (other bots, or games that join it: F10 -> Multiplayer -> join 127.0.0.1),
//       and passes each caller's states and chat lines on to the others as a game's server does. With --clock it has a day of
//       its own that starts at HH:MM and runs as the game's does (3 game seconds a second), and with --weather a weather profile
//       0..15: the games that joined should follow both.
//
// --loss N: N per cent of datagrams are dropped both ways.
// It prints what it hears once a second: every other player's place, the ping and the loss, and the chat lines.
#ifdef _WIN32
#include <winsock2.h>
typedef int socklen_t;
static void SleepMs(int ms) { Sleep(ms); }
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
static void SleepMs(int ms) { usleep(ms * 1000); }
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/netproto.h"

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
static bool Same(const sockaddr_in& a, const sockaddr_in& b) { return a.sin_addr.s_addr == b.sin_addr.s_addr && a.sin_port == b.sin_port; }

static int g_loss = 0, g_clockStart = -1, g_weather = 0xFF;
static unsigned g_rng = 99;
static bool Drop() {
    g_rng = g_rng * 1664525u + 1013904223u;
    return g_loss > 0 && (int)((g_rng >> 8) % 100u) < g_loss;
}

enum Kind { kDouble, kCircle, kCar };

// One player of this program: a server, or one that joined.
struct Bot {
    SOCKET s = INVALID_SOCKET;
    bool host = false;
    Kind kind = kDouble;
    char nick[16] = "Bot";
    char tag[24] = "netbot";
    sockaddr_in server = {};
    Roster roster;
    sockaddr_in seatAddr[kMaxPlayers] = {};
    PeerView view[kMaxPlayers];
    int me = -1;                 // its number: 0 a server, told by the server otherwise
    uint32_t seqOut = 0, seen[16] = {0}, chatId = 0;
    int seenAt = 0, taken = 0, bad = 0;
    unsigned start = 0, lastSend = 0, lastChat = 0, lastStep = 0, lastAny = 0;
    bool done = false;
    // What the bot wears and how it moves is copied from the York it follows: his suit, and the motions he plays while he
    // stands, walks, runs and sits at the wheel (York's own by number until learnt).
    int motionFor[4] = {0x2413, 0x241E, 0x2421, 0x2590};
    struct Past { unsigned at; NetPeerState s; };
    Past ring[64] = {};
    int ringAt = 0;
    float angle = 0.f, aside = 30.f, centre[3] = {0, 0, 0};
    bool haveCentre = false;

    bool Heard(int n) const { return n >= 0 && n < kMaxPlayers && n != me && view[n].heard; }
    // The York it copies and circles: the server's for one that joined, the first caller heard for a server.
    int Follow() const {
        if (!host) return Heard(0) ? 0 : -1;
        for (int n = 1; n < kMaxPlayers; ++n)
            if (Heard(n)) return n;
        return -1;
    }
    bool HaveTarget() const { return host ? roster.Count() > 1 : true; }
    void SendAll(const void* data, int size, int except = 0) {
        if (host) {
            for (int n = 1; n < kMaxPlayers; ++n)
                if (n != except && roster.Used(n) && !Drop()) sendto(s, (const char*)data, size, 0, (sockaddr*)&seatAddr[n], sizeof seatAddr[n]);
        } else if (!Drop()) {
            sendto(s, (const char*)data, size, 0, (sockaddr*)&server, sizeof server);
        }
    }
    void Gone(int n, const char* why) {
        if (n < 0 || n >= kMaxPlayers) return;
        if (view[n].heard) printf("%s: player %d is gone (%s)\n", tag, n, why);
        view[n].Reset();
        if (host) roster.Free(n);
    }

    void Receive(unsigned now) {
        for (int k = 0; k < 64; ++k) {
            union { WireState st; WireChat chat; WireQuery q; WireInfo info; WireBye bye; unsigned char raw[512]; } u;
            sockaddr_in from = {};
            socklen_t fromLen = sizeof from;
            const int got = (int)recvfrom(s, (char*)&u, sizeof u, 0, (sockaddr*)&from, &fromLen);
            if (got <= 0) break;
            if (Drop()) continue;
            if (got < 8 || !OurMark(u.q.mark)) { ++bad; continue; }
            if (u.q.version != kVersion) { printf("%s: a datagram of protocol version %d (this bot speaks %d)\n", tag, u.q.version, kVersion); continue; }
            const int seat = host ? roster.Find(from.sin_addr.s_addr, from.sin_port) : 0;
            const bool known = host ? seat != 0 : Same(from, server);
            if (got == (int)sizeof(WireQuery) && u.q.mark == kQueryMark && host) {
                WireInfo info = {};
                info.mark = kInfoMark;
                info.version = kVersion;
                info.players = (uint16_t)roster.Count();
                Text16(info.name, "netbot", 24);
                Text16(info.nick, nick, 16);
                sendto(s, (const char*)&info, sizeof info, 0, (sockaddr*)&from, sizeof from);
                continue;
            }
            if (got == (int)sizeof(WireBye) && u.q.mark == kByeMark) {
                if (!known) continue;
                if (host) { if (u.bye.reason == kByeLeft) Gone(seat, "he left"); continue; }
                printf("%s: the server says goodbye (%s)\n", tag, u.bye.reason == kByeFull ? "it is full" : "it closed");
                done = true;
                return;
            }
            if (got == (int)sizeof(WireChat) && u.q.mark == kChatMark) {
                if (!known) continue;
                bool was = false;
                for (uint32_t id : seen) was = was || id == u.chat.id;
                u.chat.text[95] = 0;
                if (!was && u.chat.id) {
                    seen[seenAt++ % 16] = u.chat.id;
                    char line[100];
                    Text8(line, u.chat.text, 100);
                    printf("%s: chat: %s\n", tag, line);
                }
                if (host && u.chat.id) SendAll(&u.chat, sizeof u.chat, seat);
                continue;
            }
            if (got != (int)sizeof(WireState) || !ValidState(u.st)) { ++bad; continue; }
            int who = 0;
            if (host) {
                who = seat;
                if (!who) {
                    bool moved = false;
                    who = roster.Admit(from.sin_addr.s_addr, from.sin_port, now, &moved);
                    if (!who) {
                        WireBye b = {kByeMark, kVersion, kByeFull};
                        sendto(s, (const char*)&b, sizeof b, 0, (sockaddr*)&from, sizeof from);
                        continue;
                    }
                    seatAddr[who] = from;
                    view[who].Reset();
                    printf("%s: a caller from port %d is player %d%s\n", tag, ntohs(from.sin_port), who, moved ? " (the same one from another port)" : "");
                }
                roster.Heard(who, now);
            } else {
                if (!known) continue;
                if (u.st.you > 0 && u.st.you != me) {
                    me = u.st.you;
                    view[me].Reset();
                    printf("%s: this bot is player %d\n", tag, me);
                }
                who = u.st.who;
                if (who == me) continue;
            }
            const PeerView::Took took = view[who].Take(u.st, now, now, host || who == 0);
            if (took == PeerView::kOld) continue;
            lastAny = now;
            if (host) {
                WireState q;
                const uint8_t present = roster.Present();
                for (int n = 1; n < kMaxPlayers; ++n)
                    if (n != who && roster.Used(n) && !Drop()) {
                        Relayed(u.st, who, n, present, &q);
                        sendto(s, (const char*)&q, sizeof q, 0, (sockaddr*)&seatAddr[n], sizeof seatAddr[n]);
                    }
            } else if (who == 0) {
                for (int n = 1; n < kMaxPlayers; ++n)
                    if (n != me && view[n].heard && !(u.st.present & (1u << n))) Gone(n, "the server no longer names him");
            }
            const NetPeerState& last = view[who].last;
            if (who == Follow()) {
                ring[ringAt++ % 64] = {now, last};
                if (!last.paused && last.motion > 0 && last.kind >= 0 && last.kind <= 3) motionFor[last.kind] = last.motion;
            }
            if (took == PeerView::kFirst) {
                char name[20];
                Text8(name, view[who].nick, 20);
                printf("%s: player %d, %s, is heard%s (zone %u %u %u)\n", tag, who, name, !host && who ? " through the server" : "", last.zone[0], last.zone[1], last.zone[2]);
            }
            ++taken;
        }
        for (int n = 0; n < kMaxPlayers; ++n)
            if (Heard(n) && now - view[n].heardAt > 5000) {
                if (!host && n == 0) {
                    printf("%s: nothing from the server for 5 s\n", tag);
                    for (PeerView& v : view) v.Reset();
                    break;
                }
                Gone(n, "nothing for 5 s");
            }
        if (host)
            for (int seat = roster.Silent(now, 5000); seat; seat = roster.Silent(now, 5000)) Gone(seat, "silent");
    }

    void Send(unsigned now) {
        if (!HaveTarget() || now - lastSend < 45) return;
        lastSend = now;
        const float dt = (float)(now - lastStep) / 1000.f;
        lastStep = now;
        const int f = Follow();
        const bool heard = f >= 0;
        const NetPeerState none = NetPeerState();
        const NetPeerState& last = heard ? view[f].last : none;
        const bool car = kind == kCar;
        NetPeerState mine = {};
        mine.motion = mine.layerMotion = -1;
        mine.rideWith = -1;
        // On foot the circle goes round the other York wherever he walks. In a car it stays where he stood when the bot first
        // heard him (moved only when he has gone far away), or he could never walk up to the car; and the car waits while he
        // stands near it and is not yet inside, so he can get in.
        if (heard && (!car || !haveCentre || fabsf(last.pos[0] - centre[0]) > 400.f || fabsf(last.pos[2] - centre[2]) > 400.f)) {
            for (int i = 0; i < 3; ++i) centre[i] = last.pos[i];
            haveCentre = true;
        }
        const float cx = haveCentre ? centre[0] : 0.f, cy = haveCentre ? centre[1] : 0.f, cz = haveCentre ? centre[2] : 0.f;
        // on foot: 8 s walking, 8 s running, 4 s standing, and again; in a car: always driving
        const unsigned phase = ((now - start) / 1000u) % 20u;
        const int moves = car ? 3 : phase < 8 ? 1 : phase < 16 ? 2 : 0;
        const float r = car ? 45.f : 12.f;
        bool waits = false;
        if (car && heard && !last.passenger) {
            const float wx = cx + r * cosf(angle) - last.pos[0], wz = cz + r * sinf(angle) - last.pos[2];
            waits = wx * wx + wz * wz < 28.f * 28.f;
        }
        const float speed = waits ? 0.f : car ? 22.f : moves == 1 ? 5.5f : moves == 2 ? 15.f : 0.f;  // units a second, as York's own
        angle += speed / r * dt;
        mine.pos[0] = cx + r * cosf(angle);
        mine.pos[1] = cy;
        mine.pos[2] = cz + r * sinf(angle);
        mine.yaw = atan2f(-sinf(angle), cosf(angle));  // forward = (sin, cos) of the heading: the tangent of the circle
        for (int i = 0; i < 3; ++i) { mine.zone[i] = last.zone[i]; mine.carPos[i] = mine.pos[i]; }
        mine.carRot[1] = mine.yaw;
        mine.kind = moves;
        mine.motion = motionFor[moves];
        mine.suit = heard ? last.suit : 0;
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
                mine = NetPeerState();
                mine.motion = mine.layerMotion = -1;
                mine.rideWith = -1;
                mine.clock = 0xFFFFFFFFu;
                mine.weather = 0xFF;
                mine.motionFrame = -1.f;
                mine.motionRate = 1.f;
                mine.paused = true;
            } else {
                // Where he was exactly a second and a half ago, between two of his states (the buffer that smooths him here).
                // The newest state old enough, sent as it was with the bot's own stamp, was up to 50 ms off in time: the double
                // shook by that much of his speed, which looked like a fault of the game.
                mine = best->s;
                view[f].snaps.Sample(now, 1500, &mine);
                mine.paused = false;
                mine.passenger = false;  // (his ride is his own: the double sits in no car)
                mine.rideWith = -1;
                mine.clock = 0xFFFFFFFFu;  // the double has no day of its own
                mine.weather = 0xFF;
                mine.pos[0] += aside;
                mine.carPos[0] += aside;
            }
        }
        WireState p = {};
        ToWire(mine, &p);
        p.seq = ++seqOut;
        p.time = now;
        Text16(p.nick, nick, 16);
        if (host) {
            p.present = roster.Present();
            for (int n = 1; n < kMaxPlayers; ++n) {
                if (!roster.Used(n)) continue;
                p.you = (uint8_t)n;
                view[n].Echo(now, &p);
                if (!Drop()) sendto(s, (const char*)&p, sizeof p, 0, (sockaddr*)&seatAddr[n], sizeof seatAddr[n]);
            }
        } else {
            p.who = (uint8_t)(me > 0 ? me : 0);
            view[0].Echo(now, &p);
            if (!Drop()) sendto(s, (const char*)&p, sizeof p, 0, (sockaddr*)&server, sizeof server);
        }
    }

    void Chat(unsigned now) {
        const int link = host ? Follow() : 0;
        if (!Heard(link) || now - lastChat <= 15000) return;
        lastChat = now;
        WireChat c = {};
        c.mark = kChatMark;
        c.version = kVersion;
        c.id = (now << 8) ^ ++chatId ^ ((uint32_t)(me + 1) << 28);
        if (!c.id) c.id = 1;
        char line[96];
        snprintf(line, sizeof line, "%s: ping %d ms, loss %d %%", nick, view[link].ping, view[link].loss.Percent());
        Text16(c.text, line, 96);
        for (int k = 0; k < 3; ++k) SendAll(&c, sizeof c);
    }

    void Print(unsigned now) {
        for (int n = 0; n < kMaxPlayers; ++n) {
            NetPeerState shown = {};
            if (!Heard(n) || !view[n].snaps.Sample(now, 100, &shown)) continue;
            printf("%s: player %d %s at %.1f %.1f %.1f%s, motion %d, suit %d, weapon %d, ping %d ms, loss %d %%\n", tag, n, shown.inCar ? "in a car" : "on foot",
                   shown.inCar ? shown.carPos[0] : shown.pos[0], shown.pos[1], shown.inCar ? shown.carPos[2] : shown.pos[2], shown.paused ? " (paused)" : "",
                   shown.motion, shown.suit, shown.weapon, view[n].ping, view[n].loss.Percent());
        }
        printf("%s: %d states taken in the last second, %d bad datagrams\n", tag, taken, bad);
        taken = 0;
    }
};

int main(int argc, char** argv) {
#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    bool host = false;
    Kind first = kDouble;
    int seconds = 0, port = 47900, players = 1;
    const char* address = nullptr;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--host")) { host = true; if (i + 1 < argc && argv[i + 1][0] != '-') port = atoi(argv[++i]); }
        else if (!strcmp(argv[i], "--car")) first = kCar;
        else if (!strcmp(argv[i], "--circle")) first = kCircle;
        else if (!strcmp(argv[i], "--clock") && i + 1 < argc) { int h = 0, m = 0; if (sscanf(argv[++i], "%d:%d", &h, &m) >= 1) g_clockStart = (h % 24) * 3600 + (m % 60) * 60; }
        else if (!strcmp(argv[i], "--weather") && i + 1 < argc) g_weather = atoi(argv[++i]) & 15;
        else if (!strcmp(argv[i], "--loss") && i + 1 < argc) g_loss = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--seconds") && i + 1 < argc) seconds = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--players") && i + 1 < argc) players = atoi(argv[++i]);
        else address = argv[i];
    }
    if (!host && !address) {
        printf("netbot <address[:port]> [--circle] [--car] [--players N] [--loss N] [--seconds N]\nnetbot --host [port] [--clock HH:MM] [--weather N] [--seconds N]\n");
        return 2;
    }
    if (host || players < 1) players = 1;
    if (players > kMaxPlayers - 1) players = kMaxPlayers - 1;
    static Bot bots[kMaxPlayers - 1];
    const unsigned start = NowMs();
    // the kinds of the players after the first: whatever the first is not, a walker before a car before the double
    Kind kinds[3] = {first, first == kCircle ? kCar : kCircle, first == kDouble ? kCar : kDouble};
    for (int b = 0; b < players; ++b) {
        Bot& bot = bots[b];
        bot.host = host;
        bot.kind = host ? (first == kCar ? kCar : kCircle) : kinds[b];
        bot.start = bot.lastStep = bot.lastChat = bot.lastAny = start;
        bot.angle = (float)b * 2.1f;        // each on its own part of the circle
        bot.aside = b ? -30.f : 30.f;
        if (host) snprintf(bot.nick, sizeof bot.nick, "HostBot");
        else if (b) snprintf(bot.nick, sizeof bot.nick, "Bot%d", b + 1);
        if (players > 1) snprintf(bot.tag, sizeof bot.tag, "netbot %d", b + 1);
        bot.s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (bot.s == INVALID_SOCKET) { printf("no socket\n"); return 1; }
        sockaddr_in me = {};
        me.sin_family = AF_INET;
        if (host) {
            bot.me = 0;
            me.sin_port = htons((unsigned short)port);
            if (bind(bot.s, (sockaddr*)&me, sizeof me) != 0) { printf("port %d is taken\n", port); return 1; }
            printf("netbot: a server on UDP port %d, waiting for up to %d callers\n", port, kMaxPlayers - 1);
        } else {
            char ip[64];
            strncpy(ip, address, 63);
            ip[63] = 0;
            if (char* colon = strchr(ip, ':')) { *colon = 0; port = atoi(colon + 1); }
            bot.server.sin_family = AF_INET;
            bot.server.sin_addr.s_addr = inet_addr(ip);
            bot.server.sin_port = htons((unsigned short)port);
            bind(bot.s, (sockaddr*)&me, sizeof me);
            printf("%s: joining %s port %d (%s)\n", bot.tag, ip, port,
                   bot.kind == kCar ? "driving a circle" : bot.kind == kCircle ? "walking a circle" : "the double: repeats the other York 1.5 s late");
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
            bot.Chat(now);
            anyLeft = true;
        }
        if (!anyLeft) break;
        if (now - lastPrint >= 1000) {
            lastPrint = now;
            for (int b = 0; b < players; ++b)
                if (!bots[b].done) bots[b].Print(now);
            fflush(stdout);
        }
        SleepMs(5);
    }
    for (int b = 0; b < players; ++b) {
        Bot& bot = bots[b];
        if (!bot.done && bot.HaveTarget()) {
            WireBye bye = {kByeMark, kVersion, kByeLeft};
            for (int k = 0; k < 3; ++k) bot.SendAll(&bye, sizeof bye);
        }
        closesocket(bot.s);
    }
    return 0;
}
