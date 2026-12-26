// Multiplayer: running games tell each other where their York is, what he does, holds and drives, and each shows another one
// as a second York (the figure of combat_strafe.cpp) and his car. Nothing else is shared: each game keeps its own story,
// enemies and time.
//
// One game is the server (it waits on a UDP port for whoever joins), the others join it by address: up to three of them
// (net::kMaxPlayers with the server). A caller talks to the server only; the server passes every caller's states and chat
// lines on to the other callers, tells each caller his number and who is in the session. Every other player has his own figure,
// car and name here (combat_strafe.cpp, cheats.cpp). Sessions are started from the
// "Multiplayer" page of the F10 menu (ui/net_page.cpp); the ini only keeps what the page remembers:
//   [Coop] NetNick=York        the name the other player sees
//   [Coop] ServerName=...      the name of this game's server in the other players' lists
//   [Coop] NetPort=47900       the UDP port a server listens on (and the port searched in the local network)
//   [Coop] Recent1..4          the addresses joined last
//   [Coop] NetPartner=1        start at once with the game: NetPeer=address joins it, NetPeer=mirror is the test for one player
//                              (the figure repeats this York a second and a half late, 30 units aside), no NetPeer = a server
//   [Coop] NetTest=1           shows the "test for one" button on the page (the mirror); off by default
//   [Coop] Ban1..32            the addresses this game's server lets in no more ("a.b.c.d name"; /ban, /bans and /unban in the chat)
//   [Coop] NetCarCollision=1, NetWeapons=1   switches for the two riskiest parts (see combat_strafe.cpp)
//
// The list of servers is the local network's: a broadcast question on NetPort, answered by every server there (virtual networks
// such as ZeroTier, Radmin VPN or Hamachi pass it on), plus the addresses joined before. There is no list of the whole internet:
// that needs a computer everybody's game reports to, and the mod has none.
//
// This file is the shell: the socket, the notices, the log, the server list and the chat lines. What is decided about a datagram
// (whose it is, whether it is taken, what is answered) is net::Session in netproto.h, which the build host tests with hostile
// datagrams; what the connection is guarded against is written there. Nothing that comes from the network is a file, a path, a
// command in words or a format string anywhere in here (an administrator's act is one of six fixed numbers): numbers go to the
// figures, cleaned texts to the screen and the log.
// ws2_32 is loaded at run time.
// The socket is used from the game's update and from the picture's frame: one small lock around all of it.
#include "../base.h"
#include "../sites.h"
#include <winsock2.h>

namespace ufx {
namespace {

struct Sock {
    int(WSAAPI* startup)(WORD, LPWSADATA);
    SOCKET(WSAAPI* socket)(int, int, int);
    int(WSAAPI* bind)(SOCKET, const sockaddr*, int);
    int(WSAAPI* ioctl)(SOCKET, long, u_long*);
    int(WSAAPI* sendto)(SOCKET, const char*, int, int, const sockaddr*, int);
    int(WSAAPI* recvfrom)(SOCKET, char*, int, int, sockaddr*, int*);
    int(WSAAPI* close)(SOCKET);
    int(WSAAPI* setsockopt)(SOCKET, int, int, const char*, int);
    int(WSAAPI* gethostname)(char*, int);
    hostent*(WSAAPI* gethostbyname)(const char*);
    int(WSAAPI* lastError)();
} g_ws;

// What goes over the wire, its checks and the smoothing are in netproto.h (portable, tested on the build host).
static_assert(sizeof(wchar_t) == 2, "the wire's text is 16-bit");
inline const wchar_t* W(const uint16_t* p) { return (const wchar_t*)p; }
inline const uint16_t* U(const wchar_t* p) { return (const uint16_t*)p; }
using net::NetEvent;
using net::Session;
// The other player is shown a little in the past, so there is always a newer state to move towards: 100 ms on an even route,
// more on one that delivers in bursts (net::SnapBuffer::Delay).

// The clock of everything that is measured between the two games: the stamp of a state, the time it came, the ping. It is the
// computer's performance counter in milliseconds. GetTickCount steps by 15.6 ms: a state read every 16.7 ms got a stamp up to
// 15.6 ms off, and the moment the figure is drawn for moved by 15.6 or 31.2 ms a frame instead of 16.7: the other player's car
// shook by up to half a metre at speed. Timeouts and notices keep GetTickCount.
u32 NetClock() {
    static LARGE_INTEGER perSecond;
    if (perSecond.QuadPart <= 0 && !QueryPerformanceFrequency(&perSecond)) perSecond.QuadPart = 0;
    LARGE_INTEGER count;
    if (perSecond.QuadPart <= 0 || !QueryPerformanceCounter(&count)) return GetTickCount();
    return net::ClockMs(count.QuadPart, perSecond.QuadPart);
}

int g_mode = kNetOff;
bool g_started = false;  // the ini's NetPartner was looked at
bool g_wsUp = false, g_wsFailed = false;
SOCKET g_sock = INVALID_SOCKET;
int g_boundPort = 0;     // the port the socket is bound to, 0 = whichever the system gave
constexpr int kPlayers = net::kMaxPlayers;
// The session. The DLL runs no constructors of global objects: all zero bytes are a valid idle session (netproto.h).
Session g_s;
int g_figure = -1;                 // the player whose York the figure shows (net::FigurePlayer), -1 = nobody
u32 g_lastSend = 0;       // when the last state went out, by NetClock
DWORD g_linkSaid = 0;        // when the link's numbers last went to the log
NetPeerState g_mineLast;     // this York's last state: sent again, marked "paused", while the game's own update stands still
bool g_haveMine = false;
DWORD g_lastGameSend = 0;
net::Meter g_logBudget, g_noticeBudget;  // what others do on the wire may write only so much here (see Say and Tell)
u32 g_logDropped = 0;

constexpr int kRing = 64;  // mirror: this York's own states, read back a second and a half later
struct Past { DWORD at; NetPeerState s; } g_ring[kRing];
int g_ringAt = 0;

volatile LONG g_netLock = 0;
struct Lock {
    Lock() { while (InterlockedExchange(&g_netLock, 1)) Sleep(0); }
    ~Lock() { InterlockedExchange(&g_netLock, 0); }
};
// Chat lines that came wait here for the chat window, with the name of whoever said them in front.
constexpr int kInLen = 128;
wchar_t g_in[8][kInLen];
int g_inHead = 0, g_inCount = 0;
struct { DWORD due; bool on; wchar_t text[96]; } g_echo;  // the mirror says a line back a second and a half later
u32 g_mineZone[3] = {0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu};  // where this York is, as the last state sent says

NetServer g_servers[16];
int g_serverCount = 0;
wchar_t g_recent[4][24];
bool g_recentRead = false;

void CopyClean(wchar_t* to, const wchar_t* from, int max) { net::CleanCopy((uint16_t*)to, U(from), max); }
const wchar_t* NickOf(int n) { return n >= 0 && n < kPlayers ? W(g_s.View(n).nick) : L""; }
bool Heard(int n) { return g_s.Heard(n); }
// Player `n` is heard, fresh, and not one who is kept off the screen for a while (PeerView::Muted).
bool Fresh(int n, DWORD now) { return Heard(n) && (int)(now - g_s.View(n).heardAt) <= 3000 && !g_s.View(n).Muted(now); }

// A chat line for the window: "name: text". The name is what this game knows of the player's number, never what the line says
// of itself; a player whose name is another's (or this York's) gets his number behind it, so nobody passes for somebody else.
void ChatIn(int who, const wchar_t* name, const wchar_t* text) {  // under the lock
    wchar_t* slot = g_in[(g_inHead + g_inCount) % 8];
    if (g_inCount == 8) g_inHead = (g_inHead + 1) % 8; else ++g_inCount;
    wchar_t mine[16];
    CopyClean(mine, g_cfg.netNick, 16);
    bool twice = g_mode >= kNetHost && net::SameText(U(name), U(mine));
    for (int n = 0; n < kPlayers; ++n) twice = twice || (n != who && Heard(n) && net::SameText(U(name), g_s.View(n).nick));
    if (!name[0]) wsprintfW(slot, g_cfg.language == 1 ? L"Player %d: %s" : L"Гравець %d: %s", who + 1, text);
    else if (twice) wsprintfW(slot, L"%s (%d): %s", name, who + 1, text);
    else wsprintfW(slot, L"%s: %s", name, text);
}

// A line of the mod's own for the chat window (who was put out, who is an administrator now). The first character marks it: no
// player's line can begin with it (net::CleanChar), so none can pass for one of these.
void ChatOwn(const wchar_t* text) {  // under the lock
    wchar_t* slot = g_in[(g_inHead + g_inCount) % 8];
    if (g_inCount == 8) g_inHead = (g_inHead + 1) % 8; else ++g_inCount;
    slot[0] = 1;
    lstrcpynW(slot + 1, text, kInLen - 1);
}

// The names that go with the banned addresses.
struct BanName { u32 ip; wchar_t nick[16]; } g_banNames[net::Session::kMaxBans];
const wchar_t* BanNameOf(u32 ip) {
    for (const BanName& b : g_banNames)
        if (b.ip == ip) return b.nick;
    return L"";
}
void BanNamed(u32 ip, const wchar_t* nick) {
    int at = 0;
    for (int i = net::Session::kMaxBans - 1; i >= 0; --i)
        if (!g_banNames[i].ip || g_banNames[i].ip == ip || !g_s.Banned(g_banNames[i].ip)) at = i;
    g_banNames[at].ip = ip;
    CopyClean(g_banNames[at].nick, nick, 16);
}
void SaveBans() {
    for (int i = 0; i < net::Session::kMaxBans; ++i) {
        wchar_t key[12], text[48];
        wsprintfW(key, L"Ban%d", i + 1);
        const u32 ip = g_s.BanAt(i);
        if (ip) wsprintfW(text, L"%u.%u.%u.%u %s", ip & 255, (ip >> 8) & 255, (ip >> 16) & 255, ip >> 24, BanNameOf(ip));
        else GetPrivateProfileStringW(L"Coop", key, L"", text, 48, g_paths.iniFile);
        if (ip || text[0]) WritePrivateProfileStringW(L"Coop", key, ip ? text : nullptr, g_paths.iniFile);
    }
}
u32 ParseAddress(const wchar_t* text, int* port, bool* ok);
void LoadBans() {
    g_s.ClearBans();
    for (BanName& b : g_banNames) b.ip = 0;
    for (int i = 0; i < net::Session::kMaxBans; ++i) {
        wchar_t key[12], text[48];
        wsprintfW(key, L"Ban%d", i + 1);
        GetPrivateProfileStringW(L"Coop", key, L"", text, 48, g_paths.iniFile);
        if (!text[0]) continue;
        bool ok = false;
        int port = 0;
        const u32 ip = ParseAddress(text, &port, &ok);
        if (!ok || !g_s.AddBan(ip)) continue;
        const wchar_t* nick = text;
        while (*nick && *nick != L' ') ++nick;
        BanNamed(ip, nick);
    }
    if (g_s.BanCount()) Log("multiplayer: %d banned address(es) from the settings", g_s.BanCount());
}

// a.b.c.d[:port] -> the address in network order; the port only when it is written
u32 ParseAddress(const wchar_t* text, int* port, bool* ok) {
    u32 part[4] = {0, 0, 0, 0};
    int n = 0, digits = 0;
    const wchar_t* c = text;
    while (*c == L' ') ++c;
    for (;; ++c) {
        if (*c >= L'0' && *c <= L'9') {
            part[n] = part[n] * 10 + (u32)(*c - L'0');
            if (++digits > 3 || part[n] > 255) { *ok = false; return 0; }
        } else if (*c == L'.' && digits && n < 3) {
            ++n;
            digits = 0;
        } else if (*c == 0 || *c == L' ' || *c == L':') {
            break;
        } else {
            *ok = false;
            return 0;
        }
    }
    *ok = n == 3 && digits > 0;
    if (*ok && *c == L':') {
        int p = 0;
        for (++c; *c >= L'0' && *c <= L'9' && p < 100000; ++c) p = p * 10 + (*c - L'0');
        if (p >= 1024 && p <= 65535) *port = p; else *ok = false;
    }
    return part[0] | (part[1] << 8) | (part[2] << 16) | (part[3] << 24);
}
inline u_short NetOrder(int port) { return (u_short)(((port & 0xFF) << 8) | ((port >> 8) & 0xFF)); }
inline int HostOrder(u_short port) { return ((port & 0xFF) << 8) | ((port >> 8) & 0xFF); }
inline bool Finite(float v, float limit) { return v > -limit && v < limit; }  // also false for what is not a number
int ServerPort() { return g_cfg.netPort >= 1024 && g_cfg.netPort <= 65535 ? g_cfg.netPort : 47900; }
// The socket (under the lock). `exact`: it must sit on NetPort (a server); otherwise any port will do when that one is taken
// (a second game on the same computer that only joins).
bool EnsureSocket(bool exact) {
    if (g_wsFailed) return false;
    if (!g_wsUp) {
        HMODULE m = LoadLibraryW(L"ws2_32.dll");
        static const char* const names[11] = {"WSAStartup", "socket", "bind", "ioctlsocket", "sendto", "recvfrom", "closesocket", "setsockopt", "gethostname", "gethostbyname", "WSAGetLastError"};
        void** slots = (void**)&g_ws;
        for (int i = 0; m && i < 11; ++i) {
            slots[i] = (void*)GetProcAddress(m, names[i]);
            if (!slots[i]) m = nullptr;
        }
        WSADATA wsa;
        if (!m || g_ws.startup(MAKEWORD(2, 2), &wsa) != 0) {
            g_wsFailed = true;
            Log("multiplayer: Winsock did not start; off");
            return false;
        }
        g_wsUp = true;
    }
    const int port = ServerPort();
    if (g_sock != INVALID_SOCKET && (!exact || g_boundPort == port)) return true;
    if (g_sock != INVALID_SOCKET) g_ws.close(g_sock);
    g_sock = g_ws.socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (g_sock == INVALID_SOCKET) return false;
    sockaddr_in me = {};
    me.sin_family = AF_INET;
    me.sin_port = NetOrder(port);
    g_boundPort = port;
    if (g_ws.bind(g_sock, (const sockaddr*)&me, sizeof me) != 0) {
        g_boundPort = 0;
        me.sin_port = 0;
        if (exact || g_ws.bind(g_sock, (const sockaddr*)&me, sizeof me) != 0) {
            Log("multiplayer: UDP port %d could not be opened (taken by another program?)", port);
            g_ws.close(g_sock);
            g_sock = INVALID_SOCKET;
            return false;
        }
    }
    u_long noWait = 1;
    g_ws.ioctl(g_sock, (long)FIONBIO, &noWait);
    const int yes = 1;
    g_ws.setsockopt(g_sock, SOL_SOCKET, SO_BROADCAST, (const char*)&yes, sizeof yes);
    return true;
}

// What the session sends goes out here.
void SendRaw(void*, const void* data, int size, uint32_t ip, uint16_t port) {
    if (g_sock == INVALID_SOCKET) return;
    sockaddr_in to = {};
    to.sin_family = AF_INET;
    to.sin_addr.s_addr = ip;
    to.sin_port = port;
    g_ws.sendto(g_sock, (const char*)data, size, 0, (const sockaddr*)&to, sizeof to);
}

// Random bytes for the session's keys, fresh for every session: from the system's own source. Should Windows not give any, the
// computer's fine clock and what differs from start to start are used instead, and the log says so.
void SeedSession() {
    typedef BOOLEAN(WINAPI* GenRandom)(void*, ULONG);
    static GenRandom gen = nullptr;
    static bool looked = false;
    if (!looked) {
        looked = true;
        if (const HMODULE m = LoadLibraryW(L"advapi32.dll")) gen = (GenRandom)(void*)GetProcAddress(m, "SystemFunction036");
    }
    u8 bytes[32] = {0};
    if (gen && gen(bytes, sizeof bytes)) {
        g_s.Seed(bytes, sizeof bytes);
        return;
    }
    Log("multiplayer: Windows gave no random bytes; the session's keys are made from the clocks");
    for (int i = 0; i < 64; ++i) {
        LARGE_INTEGER c;
        QueryPerformanceCounter(&c);
        const u32 mix[6] = {(u32)c.QuadPart, (u32)(c.QuadPart >> 32), GetTickCount(), GetCurrentProcessId(), GetCurrentThreadId(), (u32)(uintptr_t)&c};
        g_s.Seed(mix, sizeof mix);
        if (i % 16 == 15) Sleep(1);
    }
}

// The session's part of this file starts anew (the session itself is reset by its own Host, Join and Leave).
bool g_storyLost[net::kMaxPlayers];
struct Pain { int by, item, rays; } g_painIn[16];
int g_painCount = 0;
void ResetShell() {
    g_painCount = 0;
    for (bool& l : g_storyLost) l = false;
    NetDayRelease();
    g_figure = -1;
    g_lastSend = NetClock() - 1000u;  // (not 0: "a quarter of a second since the last one" is asked of the difference)
    g_linkSaid = GetTickCount();
    g_haveMine = false;
    g_echo.on = false;
    g_logBudget.Reset();
    g_noticeBudget.Reset();
    g_logDropped = 0;
    for (Past& p : g_ring) p.at = 0;
}
// The session that runs ends, with a goodbye to whoever is in it.
void EndSession() {
    g_s.Bind(SendRaw, nullptr);
    g_s.Leave(GetTickCount());
    ResetShell();
    g_mode = kNetOff;
}

void ReadRecent() {
    if (g_recentRead) return;
    g_recentRead = true;
    for (int i = 0; i < 4; ++i) {
        wchar_t key[12];
        wsprintfW(key, L"Recent%d", i + 1);
        GetPrivateProfileStringW(L"Coop", key, L"", g_recent[i], 24, g_paths.iniFile);
    }
}

// One state of this York to the others. Under the lock.
void SendState(DWORD now, const NetPeerState& mine) {
    const u32 clock = NetClock();
    g_lastSend = clock;
    g_s.SendState(mine, U(g_cfg.netNick), now, clock);
}

// What comes from the network may fill neither the log nor the screen: sixty lines at once and one a second after that, four
// notices at once and one in five seconds. (Somebody who joins and leaves ten times a second would do both.)
bool MayLog(DWORD now) {
    if (!g_logBudget.Take(now, 1000, 60)) {
        ++g_logDropped;
        return false;
    }
    if (g_logDropped) Log("multiplayer: %u more lines were not written", g_logDropped);
    g_logDropped = 0;
    return true;
}
bool MayTell(DWORD now) { return g_noticeBudget.Take(now, 200, 4); }

void AddServer(const NetEvent& e, DWORD now) {
    const int port = HostOrder(e.port);
    NetServer* s = nullptr;
    for (int k = 0; k < g_serverCount; ++k)
        if (g_servers[k].ip == e.ip && g_servers[k].port == port) s = &g_servers[k];
    if (!s && g_serverCount < 16) s = &g_servers[g_serverCount++];
    if (!s) return;
    s->ip = e.ip;
    s->port = port;
    s->players = e.a;
    CopyClean(s->name, W(e.name), 24);
    CopyClean(s->nick, W(e.text), 16);
    s->at = now;
}

// "* Time 18:30 (name)", "* Weather: rain (name)"
void DayText(wchar_t* to, int minute, const wchar_t* by) {
    const bool en = g_cfg.language == 1;
    if (minute < 1440) wsprintfW(to, en ? L"* The time is %d:%02d" : L"* Час: %d:%02d", minute / 60, minute % 60);
    else lstrcpyW(to, minute == 1440 ? (en ? L"* The clock stands" : L"* Годинник зупинено") : (en ? L"* The clock runs again" : L"* Годинник знову йде"));
    if (by) wsprintfW(to + lstrlenW(to), L" (%s)", by);
}
void SkyText(wchar_t* to, int weather, const wchar_t* by) {
    static const wchar_t* const kUk[5] = {L"", L"ясно", L"хмарно", L"дощ", L"як у грі"};
    static const wchar_t* const kEn[5] = {L"", L"clear", L"cloudy", L"rain", L"the game's own"};
    const bool en = g_cfg.language == 1;
    wsprintfW(to, en ? L"* Weather: %s" : L"* Погода: %s", (en ? kEn : kUk)[weather >= 1 && weather <= 4 ? weather : 0]);
    if (by) wsprintfW(to + lstrlenW(to), L" (%s)", by);
}

void GatherText(wchar_t* to, int place, const wchar_t* by) {
    wchar_t name[64];
    NetPlaceText(name, place);
    wsprintfW(to, g_cfg.language == 1 ? L"* Everybody goes to %s" : L"* Усі переходять: %s", name);
    if (by) wsprintfW(to + lstrlenW(to), L" (%s)", by);
}

// What the session has to tell: the log, a notice, the chat, the list. Under the lock.
void Events(DWORD now) {
    NetEvent e;
    wchar_t uk[160], en[160];
    while (g_s.Next(&e)) {
        const wchar_t* name = e.name[0] ? W(e.name) : L"?";
        switch (e.kind) {
        case NetEvent::kInfo: AddServer(e, now); break;
        case NetEvent::kChat: ChatIn(e.who, W(e.name), W(e.text)); break;
        case NetEvent::kNumber:
            if (MayLog(now)) Log("multiplayer: this game is player %d of the session", e.who);
            break;
        case NetEvent::kHeard: {
            const u32* z = g_s.View(e.who).last.zone;
            if (MayLog(now))
                Log("multiplayer: player %d, %S, is heard%s %u.%u.%u.%u port %d (zone %u %u %u)", e.who, name, e.a ? " through the server" : " from", e.ip & 255,
                    (e.ip >> 8) & 255, (e.ip >> 16) & 255, e.ip >> 24, HostOrder(e.port), z[0], z[1], z[2]);
            if (!MayTell(now)) break;
            wsprintfW(uk, L"%s у грі", name);
            wsprintfW(en, L"%s is in the game", name);
            ShowNotice(uk, en, L"Гравця видно, коли ви в одній локації. Чат: клавіша T.", L"The player is seen while you are in the same location. Chat: the T key.", 5);
            break;
        }
        case NetEvent::kRestarted:
            if (MayLog(now)) Log("multiplayer: player %d's game was started again (its states count from %u)", e.who, (u32)e.a);
            break;
        case NetEvent::kMoved:
            if (MayLog(now)) Log("multiplayer: player %d now calls from port %d (was %d): taken as the same player", e.who, HostOrder((u_short)e.a), HostOrder((u_short)e.b));
            break;
        case NetEvent::kGone: {
            static const char* const why[5] = {"he left", "nothing from him for 5 s", "the server no longer names him", "silent", "put out"};
            if (MayLog(now)) Log("multiplayer: player %d (%S) is gone: %s", e.who, name, why[e.a >= 0 && e.a < 5 ? e.a : 3]);
            if (e.a == NetEvent::kPutOut) break;  // (said by kAct already)
            // (a caller hears the other callers through the server, which says itself when one of them is gone: no notice for silence)
            if (e.a == NetEvent::kSeatSilent || (e.a == NetEvent::kSilent && g_mode != kNetHost) || !MayTell(now)) break;
            wsprintfW(uk, L"%s більше не в грі.", name);
            wsprintfW(en, L"%s is no longer in the game.", name);
            ShowNotice(L"Гравець вийшов", L"A player left", uk, en, 4);
            break;
        }
        case NetEvent::kFull:
            Log("multiplayer: the server is full");
            ShowNotice(L"Сервер зайнятий", L"The server is full", L"Усі місця на ньому зайняті.", L"Every place on it is taken.", 6);
            break;
        case NetEvent::kOut: {
            Log("multiplayer: this game was put out of the session (reason %d)", e.a);
            const bool ban = e.a == net::kByeBanned, lock = e.a == net::kByeLocked;
            ShowNotice(lock ? L"Вхід закрито" : ban ? L"Вас заблоковано" : L"Вас вигнали", lock ? L"The door is closed" : ban ? L"You are banned" : L"You were kicked",
                       lock ? L"Сервер зараз не пускає нових гравців." : ban ? L"Цей сервер більше не пускає вас." : L"Повернутися можна за пів хвилини.",
                       lock ? L"The server lets no new players in now." : ban ? L"This server does not let you in any more." : L"You can come back in half a minute.", 8);
            break;
        }
        case NetEvent::kRace: {
            const bool eng = g_cfg.language == 1;
            if (e.a == NetEvent::kRaceCalled) {
                Log("race: circuit %d is called", e.b);
                wsprintfW(uk, eng ? L"* A race on circuit %d: be at the wheel in the town, the start is near" : L"* Перегони, траса %d: сядьте за кермо в місті, скоро старт", e.b);
                ChatOwn(uk);
            } else if (e.a == NetEvent::kRaceDone) {
                const wchar_t* who = e.who == g_s.me() ? g_cfg.netNick : name;
                Log("race: player %d finished in %d ms", e.who, e.b);
                wsprintfW(uk, eng ? L"* %s finished: %d:%02d.%d" : L"* %s: фініш за %d:%02d.%d", who, e.b / 60000, e.b / 1000 % 60, e.b / 100 % 10);
                ChatOwn(uk);
            } else if (e.a == NetEvent::kRaceOff) {
                Log("race: called off, or nobody was at the wheel");
                ChatOwn(eng ? L"* There is no race" : L"* Перегони не відбулися");
            } else {
                Log("race: %s", e.a == NetEvent::kRaceLined ? "the cars go to the grid" : e.a == NetEvent::kRaceGo ? "the start" : "over");
            }
            break;
        }
        case NetEvent::kAct: {
            if (e.a == net::kActRace) {  // (kRace tells it)
                Log("multiplayer: player %d %s", e.who, e.b ? "called a race" : "called the race off");
                break;
            }
            static const wchar_t* const didUk[net::kLastAct + 1] = {L"", L"вигнано", L"заблоковано", L"без чату", L"знову в чаті", L"Вхід закрито", L"Вхід відкрито",
                                                     L"Вогонь по своїх увімкнено", L"Вогонь по своїх вимкнено", L"", L""};
            static const wchar_t* const didEn[net::kLastAct + 1] = {L"", L"kicked", L"banned", L"muted", L"unmuted", L"The door is closed", L"The door is open",
                                                     L"Friendly fire is on", L"Friendly fire is off", L"", L""};
            const int act = e.a >= 0 && e.a <= net::kLastAct ? e.a : 0;
            const bool person = net::ActOnPlayer((uint8_t)act);
            Log("multiplayer: player %d did act %d (%d, %S)", e.who, act, e.b, person ? name : L"-");
            const bool en = g_cfg.language == 1;
            const wchar_t* by = e.who ? NickOf(e.who) : g_cfg.netNick;
            if (act == net::kActGather) {
                if (NetStoryOn()) break;
                GatherText(uk, e.b, by);
                NetGoPlace(e.b);
            } else if (act == net::kActTime) {
                DayText(uk, e.b, by);
                if (e.b < (int)net::kTimeStop) NetDaySet(e.b);
                else NetDayStop(e.b == (int)net::kTimeStop);
            } else if (act == net::kActWeather) {
                SkyText(uk, e.b, by);
                NetSkySet(e.b);
            } else if (person) wsprintfW(uk, L"* %s: %s (%s)", name, en ? didEn[act] : didUk[act], by);
            else wsprintfW(uk, L"* %s (%s)", en ? didEn[act] : didUk[act], by);
            ChatOwn(uk);
            if ((act == net::kActFireOn || act == net::kActFireOff) && !e.who) {  // the server's player: kept for his next server
                g_cfg.netFire = act == net::kActFireOn ? 1 : 0;
                WritePrivateProfileStringW(L"Coop", L"FriendlyFire", g_cfg.netFire ? L"1" : L"0", g_paths.iniFile);
            }
            if (act == net::kActBan) {
                BanNamed(e.ip, name);
                SaveBans();
            }
            break;
        }
        case NetEvent::kHit: {  // kept for York's next update (net_fight.cpp)
            if (g_painCount < 16) g_painIn[g_painCount++] = {e.who, e.a, e.b};
            break;
        }
        case NetEvent::kDown: {
            if (e.who == g_s.me()) break;  // (York's own fall is said where it happens)
            Log("friendly fire: player %d was beaten by player %d", e.who, e.a);
            const wchar_t* winner = e.a == g_s.me() ? g_cfg.netNick : NickOf(e.a);
            wsprintfW(uk, g_cfg.language == 1 ? L"* %s beat %s" : L"* %s: перемога над %s", winner[0] ? winner : L"?", name);
            ChatOwn(uk);
            break;
        }
        case NetEvent::kStoryLost:
            if (MayLog(now)) Log("multiplayer: the story's channel with player %d begins anew", e.who);
            if (e.who >= 0 && e.who < kPlayers) g_storyLost[e.who] = true;
            break;
        case NetEvent::kFire:
            Log("multiplayer: friendly fire is %s", e.a ? "on" : "off");
            ChatOwn(e.a ? (g_cfg.language == 1 ? L"* Friendly fire is on: the players can hurt each other" : L"* Вогонь по своїх увімкнено: гравці можуть шкодити одне одному")
                        : (g_cfg.language == 1 ? L"* Friendly fire is off" : L"* Вогонь по своїх вимкнено"));
            break;
        case NetEvent::kDaySet:
            Log("multiplayer: the server's time was set to %d:%02d", e.a / 60, e.a % 60);
            DayText(uk, e.a, nullptr);
            ChatOwn(uk);
            if (g_cfg.netWorldSync) NetDaySet(e.a);
            break;
        case NetEvent::kGather:
            Log("multiplayer: everybody is called to place %d", e.a);
            GatherText(uk, e.a, nullptr);
            ChatOwn(uk);
            NetGoPlace(e.a);
            break;
        case NetEvent::kSky:
            Log("multiplayer: the server's weather was set to %d", e.a);
            SkyText(uk, e.a ? e.a : 4, nullptr);
            ChatOwn(uk);
            if (g_cfg.netWorldSync) NetSkySet(e.a ? e.a : 4);
            break;
        case NetEvent::kRights:
            Log("multiplayer: this game's player is %s", e.a ? "an administrator now" : "an administrator no longer");
            ChatOwn(e.a ? (g_cfg.language == 1 ? L"* You are an administrator now: /help" : L"* Ви тепер адміністратор: /help")
                        : (g_cfg.language == 1 ? L"* You are no longer an administrator" : L"* Ви більше не адміністратор"));
            break;
        case NetEvent::kClosed:
            g_figure = -1;
            if (MayLog(now)) Log("multiplayer: the server closed the session");
            if (MayTell(now)) ShowNotice(L"Сервер закрито", L"The server closed", L"Сесію завершено.", L"The session is over.", 4);
            break;
        case NetEvent::kServerLost:
            g_figure = -1;
            if (MayLog(now)) Log("multiplayer: nothing from the server for 5 s");
            if (MayTell(now))
                ShowNotice(L"Сервер зник зі зв'язку", L"The server is gone", L"Від нього нічого не чути вже 5 секунд.", L"Nothing has come from it for 5 seconds.", 4);
            break;
        case NetEvent::kNoAnswer: {
            uint32_t ip = 0;
            uint16_t port = 0;
            g_s.Server(&ip, &port);
            Log("multiplayer: no answer from the server in 6 s");
            wsprintfW(uk, L"Перевірте адресу, чи запущено там сервер і чи відкрито UDP-порт %d у брандмауері.", HostOrder(port));
            wsprintfW(en, L"Check the address, that a server runs there and that UDP port %d is open in its firewall.", HostOrder(port));
            ShowNotice(L"Сервер не відповідає", L"The server does not answer", uk, en, 8);
            break;
        }
        case NetEvent::kOtherVersion:  // (the session says it once a minute at most)
            Log("multiplayer: a datagram of protocol version %d came (this game speaks %d): the two mods are of different versions", e.a, net::kVersion);
            ShowNotice(L"Різні версії мода", L"Different versions of the mod", L"В іншого гравця інша версія UltimateFIXDP. Оновіть усі ігри до однієї версії.",
                       L"The other player has another version of UltimateFIXDP. Update every game to the same version.", 8);
            break;
        case NetEvent::kMuted:
            if (MayLog(now)) Log("multiplayer: player %d (%S) is not shown for %d s: his game sends changes faster than anybody plays", e.who, name, e.a);
            if (!MayTell(now)) break;
            wsprintfW(uk, L"%s: забагато змін за раз, не показуємо %d с.", name, e.a);
            wsprintfW(en, L"%s: too many changes at once, not shown for %d s.", name, e.a);
            ShowNotice(L"Гравця приховано", L"A player is hidden", uk, en, 5);
            break;
        case NetEvent::kFlood:
            if (MayLog(now)) Log("multiplayer: %d datagrams of player %d were dropped for their number", e.a, e.who);
            break;
        default: break;
        }
    }
    if (g_mode >= kNetHost && g_s.mode() == Session::kIdle) {  // the server had no place: this game is in no session any more
        ResetShell();
        g_mode = kNetOff;
    }
}

// Everything that came in, and what is due to go out. Under the lock.
void Pump(DWORD now) {
    if (g_sock == INVALID_SOCKET) return;
    if (g_mode == kNetHost) g_s.SetNames(U(g_cfg.netServerName), U(g_cfg.netNick));
    int errors = 0;
    const u32 clock = NetClock();
    // (a flood is read away, not left in the way of the players' own datagrams, but only so much of it in one frame)
    for (int i = 0; i < 192; ++i) {
        u8 data[704];  // larger than any datagram of ours; what does not fit is not ours and comes as an error
        sockaddr_in from = {};
        int fromLen = sizeof from;
        const int got = g_ws.recvfrom(g_sock, (char*)data, sizeof data, 0, (sockaddr*)&from, &fromLen);
        if (got == 0) continue;
        if (got < 0) {  // nothing more, or a datagram too large: those are skipped
            const int why = g_ws.lastError ? g_ws.lastError() : 0;
            if ((why == 10040 /*WSAEMSGSIZE*/ || why == 10054 /*WSAECONNRESET*/) && ++errors < 64) continue;
            break;
        }
        g_s.Receive(data, got, from.sin_addr.s_addr, from.sin_port, now, clock);
        Events(now);
    }
    g_s.Tick(now);
    Events(now);
    // The link's numbers once a minute: a player's log is the only witness of how a session over the internet went.
    if (g_mode >= kNetHost && g_s.AnyHeard() && (int)(now - g_linkSaid) > 60000) {
        g_linkSaid = now;
        for (int n = 0; n < kPlayers; ++n)
            if (Heard(n))
                Log("multiplayer: link to player %d (%S): ping %d ms, %d %% of states lost, shown %u ms in the past", n, NickOf(n), g_s.View(n).ping, g_s.View(n).loss.Percent(),
                    g_s.View(n).snaps.Delay());
    }
}

// The ini's NetPartner=1: the session starts with the game, as in the test builds.
void StartFromIni() {
    if (g_started) return;
    g_started = true;
    if (!g_cfg.netPartner) return;
    const wchar_t* peer = g_cfg.netPeer;
    if ((peer[0] == L'm' || peer[0] == L'M') && (peer[1] == L'i' || peer[1] == L'I')) NetMirrorStart();
    else if (peer[0]) NetJoin(peer);
    else NetHostStart();
}

}  // namespace

bool NetCoopOn() {
    StartFromIni();
    return g_mode != kNetOff;
}
int NetMode() {
    StartFromIni();
    return g_mode;
}

bool NetHostStart(bool story) {
    Lock lock;
    g_started = true;
    EndSession();
    NetStoryWant(story);
    if (!EnsureSocket(true)) return false;
    SeedSession();
    LoadBans();
    g_s.Host(GetTickCount());
    g_mode = kNetHost;
    if (g_cfg.netFire && !NetStoryWanted()) g_s.Act(net::kActFireOn, 0, GetTickCount());  // (never among friends in a story)
    Log("multiplayer: server \"%S\" on UDP port %d, waiting for players (up to %d with this game)", g_cfg.netServerName, g_boundPort, kPlayers);
    if (!NetStoryWanted()) ChatOwn(NetSaveText());
    return true;
}

bool NetJoin(const wchar_t* address, bool remember) {
    bool ok = false;
    int port = ServerPort();
    const u32 ip = ParseAddress(address, &port, &ok);
    if (!ok || !ip) return false;
    {
        Lock lock;
        g_started = true;
        EndSession();
        if (!EnsureSocket(false)) return false;
        SeedSession();
        g_s.Join(ip, NetOrder(port), GetTickCount());
        g_mode = kNetClient;
        Log("multiplayer: joining %u.%u.%u.%u port %d", ip & 255, (ip >> 8) & 255, (ip >> 16) & 255, ip >> 24, port);
        ChatOwn(NetSaveText());
        if (!remember) return true;
        // the addresses joined last, this one first
        ReadRecent();
        wchar_t text[24];
        wsprintfW(text, L"%u.%u.%u.%u:%d", ip & 255, (ip >> 8) & 255, (ip >> 16) & 255, ip >> 24, port);
        int at = 3;
        for (int i = 0; i < 4; ++i)
            if (lstrcmpW(g_recent[i], text) == 0) { at = i; break; }
        for (int i = at; i > 0; --i) lstrcpyW(g_recent[i], g_recent[i - 1]);
        lstrcpyW(g_recent[0], text);
    }
    for (int i = 0; i < 4; ++i) {
        wchar_t key[12];
        wsprintfW(key, L"Recent%d", i + 1);
        WritePrivateProfileStringW(L"Coop", key, g_recent[i], g_paths.iniFile);
    }
    return true;
}

void NetMirrorStart() {
    Lock lock;
    g_started = true;
    EndSession();
    g_mode = kNetMirror;
    g_figure = 1;  // the mirror's York is kept as player 1
    Log("multiplayer: mirror (no network: the figure repeats York 1.5 s late, 30 units aside)");
}

void NetLeave() {
    Lock lock;
    g_started = true;
    if (g_mode != kNetOff) Log("multiplayer: off");
    EndSession();
}

bool NetPeerText(wchar_t* out) {  // the address this game plays with: the server's, or (a server) its figure's player's; false = none
    Lock lock;
    uint32_t ip = 0;
    uint16_t port = 0;
    bool have = g_mode == kNetClient && g_s.Server(&ip, &port);
    if (g_mode == kNetHost) {
        have = g_s.SeatAddress(g_figure, &ip, &port);
        for (int n = 1; n < kPlayers && !have; ++n) have = g_s.SeatAddress(n, &ip, &port);
    }
    if (!have) return false;
    wsprintfW(out, L"%u.%u.%u.%u:%d", ip & 255, (ip >> 8) & 255, (ip >> 16) & 255, ip >> 24, HostOrder(port));
    return true;
}
// This computer's own IPv4 addresses, for the player to tell the other one ("192.168.1.5, 10.0.0.2"); false = none found.
bool NetOwnAddresses(wchar_t* out, int max) {
    Lock lock;
    out[0] = 0;
    char name[256];
    if (!g_wsUp || g_ws.gethostname(name, sizeof name) != 0) return false;
    const hostent* h = g_ws.gethostbyname(name);
    if (!h || h->h_addrtype != AF_INET || !h->h_addr_list) return false;
    int len = 0;
    for (int i = 0; h->h_addr_list[i] && i < 4; ++i) {
        const u8* a = (const u8*)h->h_addr_list[i];
        if (a[0] == 127 || (a[0] == 169 && a[1] == 254)) continue;  // this computer only, or no network
        if (len + 20 >= max) break;
        len += wsprintfW(out + len, len ? L", %u.%u.%u.%u" : L"%u.%u.%u.%u", a[0], a[1], a[2], a[3]);
    }
    return len > 0;
}
bool NetPeerHeard() { return g_mode == kNetMirror || (g_mode >= kNetHost && g_s.AnyHeard()); }
// The link's numbers: a game that joined shows its link to the server, a server the link to the player its figure shows (or to
// the first one heard). `peerPaused`: that player's game stands.
bool NetStats(int* pingMs, int* lossPercent, bool* peerPaused) {
    Lock lock;
    if (g_mode < kNetHost) return false;
    int n = g_mode == kNetClient ? 0 : g_figure;
    if (!Heard(n)) {
        n = -1;
        for (int i = 0; i < kPlayers && n < 0; ++i)
            if (Heard(i)) n = i;
    }
    if (n < 0) return false;
    *pingMs = g_s.View(n).ping;
    *lossPercent = g_s.View(n).loss.Percent();
    *peerPaused = g_s.View(Heard(g_figure) ? g_figure : n).last.paused;
    return true;
}
// The names of the players heard, "A, B, C" (at most `max` characters), and how many they are.
int NetNames(wchar_t* out, int max) {
    Lock lock;
    int count = 0, len = 0;
    out[0] = 0;
    if (g_mode < kNetHost) return 0;
    for (int n = 0; n < kPlayers; ++n) {
        if (!Heard(n)) continue;
        ++count;
        const wchar_t* nick = NickOf(n)[0] ? NickOf(n) : L"?";
        if (len + lstrlenW(nick) + 3 >= max) continue;
        len += wsprintfW(out + len, len ? L", %s" : L"%s", nick);
    }
    return count;
}
int NetMyNumber() { return g_mode == kNetOff ? -1 : g_mode == kNetMirror ? 0 : g_s.me(); }
int NetFigureWho() { return g_mode == kNetOff ? -1 : g_figure; }

// York's object in play, by the game's own handle; 0 = there is none.
u32 YorkNow() {
    void* table = *(void* volatile*)(uintptr_t)0xBD7670;
    const u32 handle = *(volatile u32*)(uintptr_t)0x8A9BA4;
    if (*(volatile u32*)(uintptr_t)kGameplayModeVa != 3 || !table || handle == 0xFFFFFFFFu) return 0;
    return ((u32(__attribute__((thiscall))*)(void*, u32))(uintptr_t)0x6C5FD0)(table, handle);
}

bool g_heldLast = false;  // the last state that went out was a held one
// What the others see as the mark over his head: the mod's menu, the game's, or the storage box (opened by 64D810, closed by 4F50F8;
// the camera asks for both bytes at 537270).
// The card of an item he has just got (its window's handle at 1470F24) stops his game too.
bool CardNow() { return *(volatile u32*)(uintptr_t)0x1470F24 != 0; }
// The shop's counter: the byte at +26h of the shop's talk (the singleton 4184E0 makes) is 0 when no shop is open (62E4A0).
bool ShopNow() {
    const u8* shop = *(const u8* volatile*)(uintptr_t)0xBDA0FC;
    return shop && *(const volatile u8*)(shop + 0x26) != 0;
}
bool MenuNow() { return CardNow() || ShopNow() || ui::IsOpen() || *(volatile u8*)(uintptr_t)kMenuOpenVa != 0 || *(volatile u8*)(uintptr_t)0x147693C != 0; }

// The picture's frame: what came in is read also while the game's own update does not run (the pause, the menu).
void NetPumpFrame() {
    if (g_sock == INVALID_SOCKET) return;
    Lock lock;
    const DWORD now = GetTickCount();
    // Under a card, the pause or the storage nothing more comes from the game: that is told at once, or his figure would run on.
    const bool stands = g_haveMine && (int)(now - g_lastGameSend) > 150 && (CardNow() || *(volatile u8*)(uintptr_t)kMenuOpenVa || *(volatile u8*)(uintptr_t)0x147693C);
    if ((int)(now - g_lastGameSend) < 100) g_heldLast = false;
    // The game's own update does not run in the pause and under the menu, so no state goes out from there. Four times a second
    // the last one is sent again from here, marked "paused": the other game keeps the session and the figure stands. Before the
    // game's update has run at all in this session (joined from the menu, or a scene plays), a state that only says "here I
    // am" goes out instead: without it a game that joins from the F10 menu never reaches the server.
    if (g_mode >= kNetHost && g_s.HaveTarget() && (!g_haveMine || (int)(now - g_lastGameSend) > 500 || stands) && (int)(NetClock() - g_lastSend) >= (stands && !g_heldLast ? 60 : 250)) {
        g_heldLast = true;
        NetPeerState held = g_mineLast;
        if (!g_haveMine) {
            net::NowhereYet(&held);
        } else if (const u32 york = YorkNow()) {
            // A script may hold York from the moment he comes into a place: the state of the place before would go out for all that time.
            const u8* game = *(const u8* volatile*)(uintptr_t)kGameManagerPtrVa;
            u32 zone[3];
            for (int i = 0; game && i < 3; ++i) zone[i] = *(const volatile u32*)(game + 0x834FE0 + 4 * i);
            if (game && !held.inCar && !net::SamePlace(held.zone, zone)) {
                for (int i = 0; i < 3; ++i) held.zone[i] = zone[i], held.pos[i] = *(const volatile float*)(uintptr_t)(york + 0x58 + 4 * i);
            }
        }
        held.paused = true;
        held.menu = MenuNow();
        if (ShopNow()) held.busy = net::kBusyShop;
        held.kind = held.inCar ? 3 : 0;
        SendState(now, held);
    }
    Pump(now);
}

// The question of the server list goes out: to the whole local network and to the addresses joined before.
void NetDiscover() {
    Lock lock;
    if (!EnsureSocket(false)) return;
    ReadRecent();
    if (!g_s.Seeded()) SeedSession();
    g_s.Bind(SendRaw, nullptr);
    net::WireQuery q;
    g_s.Ask(GetTickCount(), &q);
    SendRaw(nullptr, &q, sizeof q, 0xFFFFFFFFu, NetOrder(ServerPort()));
    for (int i = 0; i < 4; ++i) {
        bool ok = false;
        int port = ServerPort();
        const u32 ip = ParseAddress(g_recent[i], &port, &ok);
        if (ok && ip) SendRaw(nullptr, &q, sizeof q, ip, NetOrder(port));
    }
    // a server that has not answered the last few questions is not there any more
    const DWORD now = GetTickCount();
    int kept = 0;
    for (int i = 0; i < g_serverCount; ++i)
        if (now - g_servers[i].at < 9000) g_servers[kept++] = g_servers[i];
    g_serverCount = kept;
}

int NetServers(NetServer* out, int max) {
    Lock lock;
    int n = 0;
    for (; n < g_serverCount && n < max; ++n) out[n] = g_servers[n];
    return n;
}

const wchar_t* NetRecent(int i) {
    ReadRecent();
    return i >= 0 && i < 4 ? g_recent[i] : L"";
}

// This York's state goes out (20 times a second at most) and what came in is read. Game thread, never waits.
void NetCoopExchange(const NetPeerState& given) {
    const bool moved = g_mineZone[0] != given.zone[0] || g_mineZone[1] != given.zone[1] || g_mineZone[2] != given.zone[2];
    for (int i = 0; i < 3; ++i) g_mineZone[i] = given.zone[i];
    if (g_mode == kNetOff) return;
    static int placesSaid = 0;
    if (moved && placesSaid < 30) {
        ++placesSaid;
        Log("multiplayer: York's place is %u %u %u now, at %d %d %d", given.zone[0], given.zone[1], given.zone[2], (int)given.pos[0], (int)given.pos[1], (int)given.pos[2]);
    }
    NetPeerState mine = given;
    if (ShopNow()) mine.busy = net::kBusyShop;
    mine.menu = MenuNow();  // (the mod's menu does not stop the game in a session)
    Lock lock;
    const DWORD now = GetTickCount();  // read under the lock: a time taken before it could be older than what the other thread stored
    const u32 clock = NetClock();
    if (g_mode == kNetMirror) {
        if (clock - g_lastSend >= 50) {
            g_lastSend = clock;
            Past& p = g_ring[g_ringAt++ % kRing];
            p.at = now;
            p.s = mine;
            p.s.pos[0] += 30.f;
            p.s.carPos[0] += 30.f;
            g_s.View(1).snaps.Push(clock, clock, p.s);  // the same smoothing as for a real player: read back between two states
            net::CleanCopy(g_s.View(1).nick, U(g_cfg.netNick), 16);
        }
        if (g_echo.on && (int)(now - g_echo.due) >= 0) {
            g_echo.on = false;
            ChatIn(1, NickOf(1), g_echo.text);
        }
        return;
    }
    if (g_sock == INVALID_SOCKET) return;
    g_mineLast = mine;
    g_haveMine = true;
    g_lastGameSend = now;
    // 45, not 50: at sixty frames a second every third update is 50 ms after the last send, give or take a millisecond
    if (g_s.HaveTarget() && clock - g_lastSend >= 45) SendState(now, mine);
    Pump(now);
}

// Where the player the figure shows is now; false while nobody fresh is known. Which player that is, is decided here every
// call (net::FigurePlayer): the one shown stays as long as he is in this York's place.
bool NetCoopPeer(NetPeerState* out) {
    Lock lock;
    const DWORD now = GetTickCount();
    if (g_mode == kNetMirror) {
        const Past* best = nullptr;
        for (int i = 0; i < kRing; ++i) {
            const Past& p = g_ring[i];
            if (p.at && now - p.at >= 1500 && (!best || p.at > best->at)) best = &p;
        }
        if (!best || now - best->at > 4000) return false;
        *out = best->s;
        g_s.View(1).snaps.Sample(NetClock(), 1500, out);  // where he was exactly a second and a half ago, not the newest state that old
        return true;
    }
    if (g_mode < kNetHost) return false;
    bool heard[kPlayers], here[kPlayers];
    for (int n = 0; n < kPlayers; ++n) {
        heard[n] = Fresh(n, now);
        here[n] = heard[n] && net::SamePlace(g_s.View(n).last.zone, g_mineZone);
    }
    const int f = net::FigurePlayer(g_figure, heard, here);
    if (f != g_figure && f >= 0) Log("multiplayer: the figure shows player %d (%S) now", f, NickOf(f));
    if (f >= 0 || !Heard(g_figure)) g_figure = f;
    if (f < 0) return false;
    return g_s.View(f).snaps.Sample(NetClock(), g_s.View(f).snaps.Delay(), out);
}

// The server's York as a game that joined hears him (for the clock and the weather it follows); false anywhere else.
bool NetCoopServer(NetPeerState* out) {
    Lock lock;
    if (g_mode != kNetClient || !Fresh(0, GetTickCount())) return false;
    return g_s.View(0).snaps.Sample(NetClock(), g_s.View(0).snaps.Delay(), out);
}

// Every other player by his number, for the figures (each player has his own in this game). `heard[n]` = player n was heard
// within the last three seconds; returns how many. In the mirror the reflection is player 1.
int NetHeard(bool* heard) {
    Lock lock;
    int count = 0;
    const DWORD now = GetTickCount();
    for (int n = 0; n < kPlayers; ++n) {
        heard[n] = false;
        if (g_mode == kNetMirror) heard[n] = n == 1;
        else if (g_mode >= kNetHost) heard[n] = Fresh(n, now);
        count += heard[n] ? 1 : 0;
    }
    return count;
}
// Where player `who` is now, read between two of his states like the one the figure always showed; false while he is not heard.
bool NetCoopPlayer(int who, NetPeerState* out) {
    if (who < 0 || who >= kPlayers) return false;
    if (g_mode == kNetMirror) return who == 1 && NetCoopPeer(out);
    Lock lock;
    if (g_mode < kNetHost || !Fresh(who, GetTickCount())) return false;
    return g_s.View(who).snaps.Sample(NetClock(), g_s.View(who).snaps.Delay(), out);
}
const wchar_t* NetNickOf(int who) { return g_mode == kNetOff ? L"" : NickOf(who); }

// The players heard in this York's place whom the figure does not show: their names and places, for the name drawn in the
// world and the point on the pause map.
int NetOthers(NetOther* out, int max) {
    Lock lock;
    if (g_mode < kNetHost) return 0;
    const DWORD now = GetTickCount();
    int count = 0;
    for (int n = 0; n < kPlayers && count < max; ++n) {
        if (n == g_figure || !Fresh(n, now)) continue;
        NetPeerState s;
        if (!g_s.View(n).snaps.Sample(NetClock(), g_s.View(n).snaps.Delay(), &s)) continue;
        if (!net::SamePlace(s.zone, g_mineZone)) continue;
        NetOther& o = out[count++];
        o.number = n;
        o.inCar = s.inCar;
        for (int i = 0; i < 3; ++i) o.pos[i] = s.inCar ? s.carPos[i] : s.pos[i];
        CopyClean(o.nick, NickOf(n)[0] ? NickOf(n) : L"?", 16);
    }
    return count;
}

bool NetInMenu(int who) {
    Lock lock;
    if (who < 0 || who >= kPlayers || g_mode < kNetHost || !Fresh(who, GetTickCount())) return false;
    const NetPeerState& s = g_s.View(who).last;
    return s.menu;
}
int NetHealthOf(int who) {
    Lock lock;
    if (who < 0 || who >= kPlayers || g_mode == kNetOff) return 0;
    return g_mode == kNetMirror ? (who == 1 ? g_mineLast.health : 0) : Fresh(who, GetTickCount()) ? g_s.View(who).last.health : 0;
}

int NetMapPlayers(NetMapPlayer* out, int max) {
    bool heard[kPlayers];
    NetHeard(heard);
    int count = 0;
    for (int n = 0; n < kPlayers && count < max; ++n) {
        NetPeerState s;
        if (!heard[n] || !NetCoopPlayer(n, &s)) continue;
        NetMapPlayer& o = out[count];
        o.inside = s.zone[0] != 0;
        if (o.inside) {  // a building has coordinates of its own: he is shown at its door
            const int place = net::PlaceByArea(s.zone[0]);
            if (!place) continue;
            o.x = (float)net::PlaceOf((uint32_t)place).x;
            o.z = (float)net::PlaceOf((uint32_t)place).z;
        } else {
            o.x = s.inCar ? s.carPos[0] : s.pos[0];
            o.z = s.inCar ? s.carPos[2] : s.pos[2];
        }
        o.number = n;
        CopyClean(o.nick, NetNickOf(n)[0] ? NetNickOf(n) : L"?", 16);
        ++count;
    }
    return count;
}

int NetPlayers(NetPlayer* out, int max) {
    Lock lock;
    if (g_mode == kNetOff) return 0;
    const DWORD now = GetTickCount();
    const int me = NetMyNumber();
    int count = 0;
    for (int n = 0; n < kPlayers && count < max; ++n) {
        const bool mine = n == me;
        if (!mine && !(g_mode == kNetMirror ? n == 1 : Heard(n))) continue;
        NetPlayer& o = out[count++];
        o.number = n;
        o.me = mine;
        CopyClean(o.nick, mine ? g_cfg.netNick : NickOf(n), 16);
        if (!o.nick[0]) lstrcpyW(o.nick, L"?");
        net::PlayerLine line;
        g_s.Line(n, now, &line);
        o.ping = line.ping;
        o.loss = line.loss;
        o.minutes = line.minutes;
        o.admin = line.admin;
        o.muted = line.muted;
        o.wins = line.wins;
        o.falls = line.falls;
        const NetPeerState& s = mine ? g_mineLast : g_s.View(n).last;
        o.paused = !mine && s.paused;
        o.menu = !mine && s.menu;
        o.busy = mine ? 0 : net::BusyKind(s.busy);
        o.health = !mine || g_haveMine ? s.health : 0;
        o.inCar = (!mine || g_haveMine) && (s.inCar || s.passenger);
        o.here = mine || (g_mode != kNetMirror && net::SamePlace(s.zone, g_mineZone)) || g_mode == kNetMirror;
        // the caller's own way to the server, measured in this game, is the better number for his own line
        if (mine && g_mode == kNetClient && Heard(0)) o.ping = g_s.View(0).ping;
    }
    return count;
}
bool NetAmAdmin() { return g_mode >= kNetHost && g_s.AmAdmin(); }
bool NetLocked() { return g_mode >= kNetHost && g_s.Locked(); }
bool NetFire() { return g_mode >= kNetHost && g_s.Fire() && !NetStoryOn(); }
void NetStoryOpen(bool on) {
    Lock lock;
    if (g_mode == kNetHost) g_s.SetStory(on, GetTickCount());
}
bool NetStoryWith(int n) {
    Lock lock;
    return g_mode >= kNetHost && g_s.StoryWith(n);
}
// False: nobody to tell, or his queue is full. A player whose queue runs full has stopped listening: his channel begins anew.
bool NetStoryTell(int n, const net::StoryMsg& m) {
    Lock lock;
    if (g_mode < kNetHost) return false;
    bool told = false;
    for (int k = n < 0 ? 0 : n; k < (n < 0 ? kPlayers : n + 1); ++k) {
        if (!g_s.StoryWith(k)) continue;
        if (g_s.TellStory(k, m)) { told = true; continue; }
        Log("multiplayer: the story's queue for player %d is full", k);
        g_s.StoryAnew(k, GetTickCount());
        g_storyLost[k] = true;
    }
    return told;
}
bool NetStoryNext(int* from, net::StoryMsg* m) {
    Lock lock;
    return g_mode >= kNetHost && g_s.NextStory(from, m);
}
void NetFoesSend(net::WireFoes& p) {
    Lock lock;
    if (g_mode >= kNetHost) g_s.SendFoes(p);
}
bool NetFoesNext(net::WireFoes* p) {
    Lock lock;
    return g_mode >= kNetHost && g_s.NextFoes(p);
}
u32 NetStoryWaiting(int n) {
    Lock lock;
    return g_mode >= kNetHost ? g_s.StoryWaiting(n) : 0;
}
bool NetStoryLost(int n) {
    Lock lock;
    if (n < 0 || n >= kPlayers || !g_storyLost[n]) return false;
    g_storyLost[n] = false;
    return true;
}
bool NetStrike(int who, int item, int rays) {
    Lock lock;
    return g_mode >= kNetHost && g_s.Strike(who, item, rays, GetTickCount());
}
bool NetRace(NetRaceNow* out) {
    Lock lock;
    int32_t clock = 0;
    if (g_mode < kNetHost || !g_s.Race(&out->v, &clock, GetTickCount())) return false;
    out->clock = clock;
    out->me = g_s.me();
    out->count = g_s.RacePlaces(out->v, out->order);
    return true;
}
bool NetTakeHit(int* by, int* item, int* rays) {
    Lock lock;
    if (!g_painCount) return false;
    *by = g_painIn[0].by;
    *item = g_painIn[0].item;
    *rays = g_painIn[0].rays;
    for (int i = 1; i < g_painCount; ++i) g_painIn[i - 1] = g_painIn[i];
    --g_painCount;
    return true;
}
void NetDowned(int by) {
    Lock lock;
    if (g_mode < kNetHost) return;
    const DWORD now = GetTickCount();
    g_s.Down(by, now);
    wchar_t line[96];
    const wchar_t* nick = NickOf(by)[0] ? NickOf(by) : L"?";
    wsprintfW(line, g_cfg.language == 1 ? L"* %s beat you; nobody can hurt you for five seconds" : L"* %s: перемога над вами; п'ять секунд вас ніхто не зачепить", nick);
    ChatOwn(line);
    Events(now);
}
// The story moves the clock, the weather and the players itself, and nobody hurts a friend there.
bool NotInStory(int act) {
    return act == net::kActFireOn || act == net::kActRace || act == net::kActGather || act == net::kActTime || act == net::kActWeather;
}
int NetAct(int act, int target, u32 value) {
    Lock lock;
    if (g_mode < kNetHost) return net::Session::kActNoRight;
    if (NetStoryOn() && NotInStory(act)) {
        ChatOwn(g_cfg.language == 1 ? L"* not in the shared story" : L"* у спільному проходженні це вимкнено");
        return net::Session::kActNoRight;
    }
    const DWORD now = GetTickCount();
    const int result = g_s.Act((net::AdminAct)act, target, now, value);
    Events(now);
    return result;
}
bool NetSetAdmin(int n, bool on) {
    Lock lock;
    if (!g_s.SetAdmin(n, on)) return false;
    Log("multiplayer: player %d (%S) is %s", n, NickOf(n), on ? "an administrator now" : "an administrator no longer");
    return true;
}
int NetBans(wchar_t (*out)[40], int max) {
    Lock lock;
    int count = 0;
    for (int i = 0; i < g_s.BanCount() && count < max; ++i) {
        const u32 ip = g_s.BanAt(i);
        const wchar_t* nick = BanNameOf(ip);
        wsprintfW(out[count++], L"%s (%u.%u.%u.%u)", nick[0] ? nick : L"?", ip & 255, (ip >> 8) & 255, (ip >> 16) & 255, ip >> 24);
    }
    return count;
}
bool NetUnban(int i) {
    Lock lock;
    if (g_mode != kNetHost || !g_s.RemoveBan(i)) return false;
    SaveBans();
    return true;
}
bool NetPlaceOf(int n, float place[4]) {
    NetPeerState s;
    if (!NetCoopPlayer(n, &s) || !net::SamePlace(s.zone, g_mineZone)) return false;
    for (int i = 0; i < 3; ++i) place[i] = s.inCar ? s.carPos[i] : s.pos[i];
    place[3] = s.inCar ? s.carRot[1] : s.yaw;
    return true;
}

const wchar_t* NetPeerNick() { return g_mode == kNetOff ? L"" : NickOf(g_figure); }

bool NetPeerOnMap(float* x, float* z, float* y) {
    NetPeerState s;
    if (!NetCoopOn() || !NetCoopPeer(&s) || s.zone[0] != g_mineZone[0]) return false;
    *x = s.inCar ? s.carPos[0] : s.pos[0];
    *z = s.inCar ? s.carPos[2] : s.pos[2];
    if (y) *y = s.inCar ? s.carPos[1] : s.pos[1];
    return true;
}

void ChatTell(const wchar_t* text) {
    Lock lock;
    ChatOwn(text);
}

// `text` is the line alone: every game puts the name it knows for this player in front of it.
void NetChatSay(const wchar_t* text) {
    if (g_mode == kNetOff || !text[0]) return;
    Lock lock;
    const DWORD now = GetTickCount();
    if (g_mode == kNetMirror) {
        CopyClean(g_echo.text, text, 96);
        g_echo.due = now + 1500;
        g_echo.on = g_echo.text[0] != 0;
        return;
    }
    g_s.Say(U(text), now);
}

bool NetChatTake(wchar_t* text, int max) {
    Lock lock;
    if (!g_inCount) return false;
    lstrcpynW(text, g_in[g_inHead], max < kInLen ? max : kInLen);
    g_inHead = (g_inHead + 1) % 8;
    --g_inCount;
    return true;
}

}  // namespace ufx
