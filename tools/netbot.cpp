// netbot: a stand-in for the second player, for trying the multiplayer with ONE running game (or with none: two bots talk to each
// other on the build host). It speaks the protocol of src/netproto.h over UDP.
//
//   netbot <address[:port]> [--circle] [--car] [--loss N] [--seconds N]
//       joins a game's server (F10 -> Multiplayer -> start a server). By default it is that game's York once more: everything he
//       does (his motions, weapon, shots, suit, car) is sent back a second and a half later, 30 units aside, so the figure shows
//       exactly what a second player would send. --circle: it walks, runs and stands on a circle around him instead (motions as
//       far as it has learnt them from him); --car: it drives a circle in car number 7.
//   netbot --host [port] [--clock HH:MM] [--weather N] [--seconds N]
//       waits like a server: for another bot, or for a game that joins it (F10 -> Multiplayer -> join 127.0.0.1). With --clock it
//       has a day of its own that starts at HH:MM and runs as the game's does (3 game seconds a second), and with --weather a
//       weather profile 0..15: the game that joined should follow both.
//
// --car: it drives a circle in car number 7 instead of walking; --loss N: N per cent of datagrams are dropped both ways;
// It prints what it hears once a second: the other player's place, the ping and the loss, and the chat lines.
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

int main(int argc, char** argv) {
#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    bool host = false, car = false, circle = false;
    int loss = 0, seconds = 0, port = 47900, clockStart = -1, weather = 0xFF;
    const char* address = nullptr;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--host")) { host = true; if (i + 1 < argc && argv[i + 1][0] != '-') port = atoi(argv[++i]); }
        else if (!strcmp(argv[i], "--car")) car = circle = true;
        else if (!strcmp(argv[i], "--circle")) circle = true;
        else if (!strcmp(argv[i], "--clock") && i + 1 < argc) { int h = 0, m = 0; if (sscanf(argv[++i], "%d:%d", &h, &m) >= 1) clockStart = (h % 24) * 3600 + (m % 60) * 60; }
        else if (!strcmp(argv[i], "--weather") && i + 1 < argc) weather = atoi(argv[++i]) & 15;
        else if (!strcmp(argv[i], "--loss") && i + 1 < argc) loss = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--seconds") && i + 1 < argc) seconds = atoi(argv[++i]);
        else address = argv[i];
    }
    if (!host && !address) {
        printf("netbot <address[:port]> [--car] [--loss N] [--seconds N]\nnetbot --host [port] [--seconds N]\n");
        return 2;
    }
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) { printf("no socket\n"); return 1; }
    sockaddr_in me = {}, peer = {};
    me.sin_family = peer.sin_family = AF_INET;
    bool havePeer = false;
    if (host) {
        me.sin_port = htons((unsigned short)port);
        if (bind(s, (sockaddr*)&me, sizeof me) != 0) { printf("port %d is taken\n", port); return 1; }
        printf("netbot: a server on UDP port %d, waiting\n", port);
    } else {
        char ip[64];
        strncpy(ip, address, 63);
        ip[63] = 0;
        if (char* colon = strchr(ip, ':')) { *colon = 0; port = atoi(colon + 1); }
        peer.sin_addr.s_addr = inet_addr(ip);
        peer.sin_port = htons((unsigned short)port);
        havePeer = true;
        bind(s, (sockaddr*)&me, sizeof me);
        printf("netbot: joining %s port %d (%s)\n", ip, port, car ? "driving a circle" : circle ? "walking a circle" : "the double: repeats the other York 1.5 s late");
    }
#ifdef _WIN32
    u_long noWait = 1;
    ioctlsocket(s, FIONBIO, &noWait);
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
    SnapBuffer snaps;
    LossMeter meter;
    NetPeerState last = {};
    bool heard = false;
    uint32_t seqOut = 0, seqIn = 0, peerTime = 0, peerTimeAt = 0, seen[16] = {0}, chatId = 0;
    int seenAt = 0, ping = -1, taken = 0, bad = 0;
    const unsigned start = NowMs();
    unsigned lastSend = 0, lastPrint = start, lastChat = start, lastHeard = 0;
    unsigned rng = 99;
    // What the bot wears and how it moves is copied from the other York: his suit, and the motions he plays while he stands,
    // walks, runs and sits at the wheel (learnt as he does each; until then the game falls back on its own).
    int motionFor[4] = {0x2413, 0x241E, 0x2421, 0x2590};  // York's own motions by number: standing, walking, running, at the wheel
    // the double: his states, sent back late
    struct Past { unsigned at; NetPeerState s; };
    static Past ring[64];
    int ringAt = 0;
    float angle = 0.f;
    unsigned lastStep = start;
    auto drop = [&]() { rng = rng * 1664525u + 1013904223u; return loss > 0 && (int)((rng >> 8) % 100u) < loss; };
    for (;;) {
        const unsigned now = NowMs();
        if (seconds && now - start > (unsigned)seconds * 1000u) break;
        // ---- what came
        for (int n = 0; n < 64; ++n) {
            union { WireState st; WireChat chat; WireQuery q; WireInfo info; WireBye bye; unsigned char raw[512]; } u;
            sockaddr_in from = {};
            socklen_t fromLen = sizeof from;
            const int got = (int)recvfrom(s, (char*)&u, sizeof u, 0, (sockaddr*)&from, &fromLen);
            if (got <= 0) break;
            if (drop()) continue;
            if (got < 8 || !OurMark(u.q.mark)) { ++bad; continue; }
            if (u.q.version != kVersion) { printf("netbot: a datagram of protocol version %d (this bot speaks %d)\n", u.q.version, kVersion); continue; }
            if (got == (int)sizeof(WireQuery) && u.q.mark == kQueryMark && host) {
                WireInfo info = {};
                info.mark = kInfoMark;
                info.version = kVersion;
                info.players = havePeer ? 2 : 1;
                Text16(info.name, "netbot", 24);
                Text16(info.nick, "Bot", 16);
                sendto(s, (const char*)&info, sizeof info, 0, (sockaddr*)&from, sizeof from);
                continue;
            }
            if (got == (int)sizeof(WireBye) && u.q.mark == kByeMark) {
                if (!havePeer || from.sin_addr.s_addr != peer.sin_addr.s_addr || from.sin_port != peer.sin_port) continue;  // not from the one it plays with
                printf("netbot: the other side says goodbye (%s)\n", u.bye.reason == kByeFull ? "the server is full" : "it left");
                if (host) { havePeer = false; heard = false; snaps.Reset(); continue; }
                return 0;
            }
            if (got == (int)sizeof(WireChat) && u.q.mark == kChatMark) {
                bool was = false;
                for (uint32_t id : seen) was = was || id == u.chat.id;
                if (!was && u.chat.id) {
                    seen[seenAt++ % 16] = u.chat.id;
                    char line[100];
                    u.chat.text[95] = 0;
                    Text8(line, u.chat.text, 100);
                    printf("netbot: chat: %s\n", line);
                }
                continue;
            }
            if (got != (int)sizeof(WireState) || !ValidState(u.st)) { ++bad; continue; }
            if (host && !havePeer) { peer = from; havePeer = true; heard = false; seqIn = 0; snaps.Reset(); meter.Reset(); }
            if (from.sin_addr.s_addr != peer.sin_addr.s_addr || from.sin_port != peer.sin_port) {
                if (host) { WireBye b = {kByeMark, kVersion, kByeFull}; sendto(s, (const char*)&b, sizeof b, 0, (sockaddr*)&from, sizeof from); }
                continue;
            }
            if (heard && !NewerSeq(u.st.seq, seqIn)) continue;
            seqIn = u.st.seq;
            FromWire(u.st, &last);
            ring[ringAt++ % 64] = {now, last};
            if (!last.paused && last.motion > 0 && last.kind >= 0 && last.kind <= 3 && motionFor[last.kind] != last.motion) {
                if (motionFor[last.kind] < 0) printf("netbot: learnt his %s motion (%d)\n", last.kind == 0 ? "standing" : last.kind == 1 ? "walking" : last.kind == 2 ? "running" : "driving", last.motion);
                motionFor[last.kind] = last.motion;
            }
            snaps.Push(u.st.time, now, last);
            meter.Took(u.st.seq);
            peerTime = u.st.time ? u.st.time : 1;
            peerTimeAt = now;
            const int rt = RoundTrip(now, u.st.echo, u.st.echoAge);
            if (rt >= 0) ping = ping < 0 ? rt : (ping * 7 + rt) / 8;
            if (!heard) {
                char nick[20];
                u.st.nick[15] = 0;
                Text8(nick, u.st.nick, 20);
                printf("netbot: %s is heard (zone %u %u %u)\n", nick, last.zone[0], last.zone[1], last.zone[2]);
            }
            heard = true;
            lastHeard = now;
            ++taken;
        }
        if (host && !heard && now - (lastHeard ? lastHeard : start) > 120000) {
            printf("netbot: nobody for two minutes, closing the server\n");
            break;
        }
        if (!host && !heard && now - (lastHeard ? lastHeard : start) > 30000) {
            printf("netbot: nothing from the server for 30 s, leaving\n");
            break;
        }
        if (heard && now - lastHeard > 5000) {
            printf("netbot: nothing for 5 s\n");
            heard = false;
            snaps.Reset();
            if (host) havePeer = false;
        }
        // ---- this bot's York: a circle around the other one, in his location
        if (havePeer && now - lastSend >= 45) {
            lastSend = now;
            const float dt = (float)(now - lastStep) / 1000.f;
            lastStep = now;
            NetPeerState mine = {};
            mine.motion = mine.layerMotion = -1;
            // On foot the circle goes round the other York wherever he walks. In a car it stays where he stood when the bot first
            // heard him (moved only when he has gone far away), or he could never walk up to the car; and the car waits while he
            // stands near it and is not yet inside, so he can get in.
            static float centre[3];
            static bool haveCentre = false;
            if (heard && (!car || !haveCentre || fabsf(last.pos[0] - centre[0]) > 400.f || fabsf(last.pos[2] - centre[2]) > 400.f)) {
                for (int i = 0; i < 3; ++i) centre[i] = last.pos[i];
                haveCentre = true;
            }
            const float cx = haveCentre ? centre[0] : 0.f, cy = haveCentre ? centre[1] : 0.f, cz = haveCentre ? centre[2] : 0.f;
            // on foot: 8 s walking, 8 s running, 4 s standing, and again; in a car: always driving
            const unsigned phase = ((now - start) / 1000u) % 20u;
            const int kind = car ? 3 : phase < 8 ? 1 : phase < 16 ? 2 : 0;
            const float r = car ? 45.f : 12.f;
            bool waits = false;
            if (car && heard && !last.passenger) {
                const float wx = cx + r * cosf(angle) - last.pos[0], wz = cz + r * sinf(angle) - last.pos[2];
                waits = wx * wx + wz * wz < 28.f * 28.f;
            }
            const float speed = waits ? 0.f : car ? 22.f : kind == 1 ? 5.5f : kind == 2 ? 15.f : 0.f;  // units a second, as York's own
            angle += speed / r * dt;
            mine.pos[0] = cx + r * cosf(angle);
            mine.pos[1] = cy;
            mine.pos[2] = cz + r * sinf(angle);
            mine.yaw = atan2f(-sinf(angle), cosf(angle));  // forward = (sin, cos) of the heading: the tangent of the circle
            for (int i = 0; i < 3; ++i) { mine.zone[i] = last.zone[i]; mine.carPos[i] = mine.pos[i]; }
            mine.carRot[1] = mine.yaw;
            mine.kind = kind;
            mine.motion = motionFor[kind];
            mine.suit = heard ? last.suit : 0;
            mine.inCar = car;
            mine.car = car ? 7 : 0;
            mine.carSpeed = car ? speed : 0.f;
            mine.carSteer = car ? 0.25f : 0.f;
            mine.carLamps = car ? (waits ? 0x90u : 0x10u) : 0u;  // headlights, and the brake lamp while it waits
            mine.motionFrame = -1.f;  // the bot has no animator: the game runs the cycle on its own
            mine.motionRate = 1.f;
            mine.clock = clockStart >= 0 ? (uint32_t)((clockStart + (now - start) * 3u / 1000u) % 86400u) : 0xFFFFFFFFu;
            mine.weather = (uint8_t)weather;
            if (!circle && !host) {  // the double: his own state of a second and a half ago, 30 units aside
                const Past* best = nullptr;
                for (const Past& p : ring)
                    if (p.at && now - p.at >= 1500 && (!best || p.at > best->at)) best = &p;
                if (!best) {
                    // Nothing of his is old enough yet, and a server sends nothing until it has heard its caller: a first state
                    // that only says "here I am" (no place of the game, marked paused) opens the session.
                    mine = NetPeerState();
                    mine.motion = mine.layerMotion = -1;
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
                snaps.Sample(now, 1500, &mine);
                mine.paused = false;
                mine.clock = 0xFFFFFFFFu;  // the double has no day of its own
                mine.weather = 0xFF;
                mine.pos[0] += 30.f;
                mine.carPos[0] += 30.f;
                }
            }
            WireState p = {};
            ToWire(mine, &p);
            p.seq = ++seqOut;
            p.time = now;
            p.echo = peerTime;
            const unsigned held = now - peerTimeAt;
            p.echoAge = (uint16_t)(peerTime && held < 0xFFFF ? held : 0xFFFF);
            Text16(p.nick, host ? "HostBot" : "Bot", 16);
            if (!drop()) sendto(s, (const char*)&p, sizeof p, 0, (sockaddr*)&peer, sizeof peer);
        }
        if (havePeer && heard && now - lastChat > 15000) {
            lastChat = now;
            WireChat c = {};
            c.mark = kChatMark;
            c.version = kVersion;
            c.id = (now << 8) ^ ++chatId;
            char line[96];
            snprintf(line, sizeof line, "bot: ping %d ms, loss %d %%", ping, meter.Percent());
            Text16(c.text, line, 96);
            for (int k = 0; k < 3; ++k) sendto(s, (const char*)&c, sizeof c, 0, (sockaddr*)&peer, sizeof peer);
        }
        if (now - lastPrint >= 1000) {
            lastPrint = now;
            NetPeerState shown = {};
            if (heard && snaps.Sample(now, 100, &shown))
                printf("netbot: %s at %.1f %.1f %.1f%s, motion %d, suit %d, weapon %d, ping %d ms, loss %d %%, %d states a second, %d bad\n",
                       shown.inCar ? "in a car" : "on foot", shown.inCar ? shown.carPos[0] : shown.pos[0], shown.pos[1],
                       shown.inCar ? shown.carPos[2] : shown.pos[2], shown.paused ? " (paused)" : "", shown.motion, shown.suit, shown.weapon, ping,
                       meter.Percent(), taken, bad);
            taken = 0;
            fflush(stdout);
        }
        SleepMs(5);
    }
    if (havePeer) {
        WireBye b = {kByeMark, kVersion, kByeLeft};
        for (int k = 0; k < 3; ++k) sendto(s, (const char*)&b, sizeof b, 0, (sockaddr*)&peer, sizeof peer);
    }
    closesocket(s);
    return 0;
}
