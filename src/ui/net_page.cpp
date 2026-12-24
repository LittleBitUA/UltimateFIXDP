// The "Multiplayer" page of the F10 menu: your name, your own server, joining by address, and the list of servers (those of the
// local network, asked every few seconds while the page is shown, and the addresses joined before). The session itself is
// modules/net_coop.cpp. Mouse and keyboard; on the pad up/down walk the list and A joins the chosen server.
#include "../base.h"
#include "ui.h"
#include "theme.h"

namespace ufx {
namespace ui {
namespace {

using namespace theme;
constexpr float kFieldH = 30, kButtonH = 30, kRowH = 40;
enum Action { kNone, kFocusNick, kFocusName, kFocusAddress, kHost, kJoinAddress, kLeave, kRefresh, kMirror, kRow, kBotWalk, kBotCar, kBotHost, kBotTwo, kFire, kRace1, kRace2, kRace3, kRaceStop, kPlace, kPlaceAll, kPlaceDoor, kHostStory, kBotStory, kTwo };
struct Hit { float x, y, w, h; int action, row; };
Hit g_hits[64];
int g_hitCount = 0;

int g_focus = -1;  // the field that has the keyboard: 0 name of the player, 1 name of the server, 2 address
bool g_hold = false;  // the key that left a field is still down: the menu must not see it
bool g_prev[256];
wchar_t g_address[24];
int g_lenNick = 0, g_lenName = 0, g_lenAddress = 0;
bool g_filled = false;
DWORD g_drawnAt = 0, g_askedAt = 0;
int g_sel = 0;
wchar_t g_error[120];
DWORD g_errorAt = 0;

struct Row { wchar_t address[24]; NetServer server; bool answered; };
Row g_rows[20];
int g_rowCount = 0;
bool g_placeAll = false, g_placeDoor = false;  // the places: for everybody (an administrator), before the door

bool English() { return g_cfg.language == 1; }
const wchar_t* T(const wchar_t* uk, const wchar_t* en) { return English() ? en : uk; }
bool KeyDown(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

void Error(const wchar_t* uk, const wchar_t* en) {
    lstrcpynW(g_error, T(uk, en), 120);
    g_errorAt = GetTickCount();
}

void Save() {
    if (!g_cfg.netNick[0]) lstrcpyW(g_cfg.netNick, L"York");
    if (!g_cfg.netServerName[0]) lstrcpyW(g_cfg.netServerName, L"Greenvale");
    WritePrivateProfileStringW(L"Coop", L"NetNick", g_cfg.netNick, g_paths.iniFile);
    WritePrivateProfileStringW(L"Coop", L"ServerName", g_cfg.netServerName, g_paths.iniFile);
    g_lenNick = lstrlenW(g_cfg.netNick);
    g_lenName = lstrlenW(g_cfg.netServerName);
}

void Focus(int field) {
    if (g_focus >= 0 && field != g_focus) Save();
    g_focus = field;
    for (int vk = 0; vk < 256; ++vk) g_prev[vk] = KeyDown(vk);
}

void Join(const wchar_t* address) {
    Focus(-1);
    if (!NetJoin(address)) Error(L"Це не адреса. Приклад: 10.0.0.2 або 10.0.0.2:47900", L"Not an address. Example: 10.0.0.2 or 10.0.0.2:47900");
}

// The stand-in player (UltimateFix\\tools\\netbot.exe): this game becomes a server and the bot joins it from this computer, walking
// or driving a circle around York. Its console window opens minimised; stopping the server sends it home.
// One bot at a time: the process started last is remembered and sent home before another one starts or the session ends.
HANDLE g_botProcess = nullptr;
void StopBot() {
    if (!g_botProcess) return;
    if (WaitForSingleObject(g_botProcess, 0) == WAIT_TIMEOUT) TerminateProcess(g_botProcess, 0);
    CloseHandle(g_botProcess);
    g_botProcess = nullptr;
}

// The bot as a SERVER with a day of its own (22:00, weather profile 5): this game joins it, and its clock and weather should
// follow the bot's. The way to try the shared day with one game.
void StartBotHost(bool story = false) {
    wchar_t exe[MAX_PATH + 32], cmd[MAX_PATH + 96], address[32];
    wsprintfW(exe, L"%stools\\netbot.exe", g_paths.dataDir);
    if (GetFileAttributesW(exe) == INVALID_FILE_ATTRIBUTES) {
        Error(L"Немає файлу UltimateFix\\tools\\netbot.exe.", L"The file UltimateFix\\tools\\netbot.exe is missing.");
        return;
    }
    if (NetMode() != kNetOff) {
        Error(L"Спершу вийдіть із поточної сесії.", L"Leave the current session first.");
        return;
    }
    StopBot();
    const int port = (g_cfg.netPort >= 1024 && g_cfg.netPort <= 65000 ? g_cfg.netPort : 47900) + 1;
    wsprintfW(cmd, story ? L"\"%s\" --host %d --story" : L"\"%s\" --host %d --clock 22:00 --weather 5", exe, port);
    STARTUPINFOW si = {};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_SHOWMINNOACTIVE;
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(nullptr, cmd, nullptr, nullptr, FALSE, CREATE_NEW_CONSOLE, nullptr, nullptr, &si, &pi)) {
        Error(L"Бота не вдалося запустити.", L"The bot could not be started.");
        return;
    }
    CloseHandle(pi.hThread);
    g_botProcess = pi.hProcess;
    wsprintfW(address, L"127.0.0.1:%d", port);
    Log("multiplayer: the stand-in server was started on port %d (%s); joining it", port, story ? "a co-op story" : "clock 22:00, weather profile 5");
    Focus(-1);
    NetJoin(address, false);  // not one of the addresses to remember
}

void StartBot(bool car, bool two = false) {
    wchar_t exe[MAX_PATH + 32], cmd[MAX_PATH + 96];
    wsprintfW(exe, L"%stools\\netbot.exe", g_paths.dataDir);
    if (GetFileAttributesW(exe) == INVALID_FILE_ATTRIBUTES) {
        Error(L"Немає файлу UltimateFix\\tools\\netbot.exe.", L"The file UltimateFix\\tools\\netbot.exe is missing.");
        return;
    }
    if (NetMode() == kNetOff && !NetHostStart()) {
        Error(L"Порт зайнятий іншою програмою. Змініть [Coop] NetPort в ini.", L"The port is taken by another program. Change [Coop] NetPort in the ini.");
        return;
    }
    if (NetMode() != kNetHost || NetPeerHeard()) {
        Error(L"Бот підключається лише до вашого вільного сервера.", L"The bot joins only your own server while it is free.");
        return;
    }
    StopBot();
    const int port = g_cfg.netPort >= 1024 && g_cfg.netPort <= 65535 ? g_cfg.netPort : 47900;
    wsprintfW(cmd, L"\"%s\" 127.0.0.1:%d%s%s", exe, port, two ? L" --players 2" : car ? L" --car" : L"", NetStoryWanted() ? L" --story" : L"");
    STARTUPINFOW si = {};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_SHOWMINNOACTIVE;  // the game keeps the keyboard
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(nullptr, cmd, nullptr, nullptr, FALSE, CREATE_NEW_CONSOLE, nullptr, nullptr, &si, &pi)) {
        Error(L"Бота не вдалося запустити.", L"The bot could not be started.");
        Log("multiplayer: netbot did not start (error %u)", (unsigned)GetLastError());
        return;
    }
    CloseHandle(pi.hThread);
    g_botProcess = pi.hProcess;
    Log("multiplayer: the stand-in player was started (%s)", two ? "two players: the double and a walker" : car ? "driving a circle" : "the double");
}

void Do(int action, int row) {
    switch (action) {
        case kFocusNick: Focus(0); break;
        case kFocusName: Focus(1); break;
        case kFocusAddress: Focus(2); break;
        case kHost:
            Focus(-1);
            if (!NetHostStart()) Error(L"Порт зайнятий іншою програмою. Змініть [Coop] NetPort в ini.", L"The port is taken by another program. Change [Coop] NetPort in the ini.");
            break;
        case kHostStory:
            Focus(-1);
            if (!NetHostStart(true)) Error(L"Порт зайнятий іншою програмою. Змініть [Coop] NetPort в ini.", L"The port is taken by another program. Change [Coop] NetPort in the ini.");
            break;
        case kBotStory: Focus(-1); StartBotHost(true); break;
        case kTwo:  // a second window of the game: a real second player, for tests
            Focus(-1);
            if (NetMode() == kNetOff && !NetHostStart(NetStoryHooks())) Error(L"Порт зайнятий іншою програмою. Змініть [Coop] NetPort в ini.", L"The port is taken by another program. Change [Coop] NetPort in the ini.");
            else if (!TwoStart()) Error(L"Друге вікно не запустилося або вже відкрите.", L"The second window did not start, or it is open already.");
            else CloseMenu();
            break;
        case kJoinAddress: Join(g_address); break;
        case kLeave: Focus(-1); NetLeave(); StopBot(); break;
        case kRace1:
        case kRace2:
        case kRace3: Focus(-1); NetAct(net::kActRace, 0, (u32)(action - kRace1 + 1)); break;
        case kRaceStop: Focus(-1); NetAct(net::kActRace, 0, 0); break;
        case kFire: Focus(-1); NetAct(NetFire() ? net::kActFireOff : net::kActFireOn, 0); break;
        case kPlaceAll: Focus(-1); g_placeAll = !g_placeAll; break;
        case kPlaceDoor: Focus(-1); g_placeDoor = !g_placeDoor; break;
        case kPlace: {
            Focus(-1);
            const u32 value = (u32)row + (g_placeDoor ? net::kOutside : 0u);
            if (g_placeAll && NetAmAdmin()) NetAct(net::kActGather, 0, value);
            else NetGoPlace((int)value);
            CloseMenu();  // (the game stands while the menu is open, and York goes when it runs)
            break;
        }
        case kRefresh: NetDiscover(); g_askedAt = GetTickCount(); break;
        case kMirror: Focus(-1); if (g_cfg.netTest) NetMirrorStart(); break;
        case kBotWalk: Focus(-1); StartBot(false); break;
        case kBotCar: Focus(-1); StartBot(true); break;
        case kBotHost: Focus(-1); StartBotHost(); break;
        case kBotTwo: Focus(-1); StartBot(false, true); break;
        case kRow:
            Focus(-1);
            if (row == g_sel && row < g_rowCount) Join(g_rows[row].address);  // a second click on the chosen row joins
            g_sel = row;
            break;
    }
}

void AddHit(float x, float y, float w, float h, int action, int row = 0) {
    if (g_hitCount < 64) g_hits[g_hitCount++] = {x, y, w, h, action, row};
}

float Button(const wchar_t* label, float x, float y, int action, bool primary = false) {
    const float w = TextWidth(label, 14, kSemibold) + 28;
    if (primary) FillRound(x, y, w, kButtonH, 7, kAccent);
    else FillRoundFramed(x, y, w, kButtonH, 7, kSelected, kLine2);
    DrawText(label, x + 14, y + 6, kText, 14, kSemibold);
    AddHit(x, y, w, kButtonH, action);
    return w;
}

void Field(const wchar_t* label, const wchar_t* text, const wchar_t* hint, float x, float y, float w, int field, int action) {
    DrawText(label, x, y, kMuted, 13);
    const float fy = y + 20;
    const bool on = g_focus == field;
    FillRoundFramed(x, fy, w, kFieldH, 7, kRaised, on ? kAccent : kLine2, on ? 2.f : 1.f);
    if (!text[0] && !on) {
        DrawFitted(hint, x + 10, fy + 6, kFaint, 14, w - 20);
    } else {
        const float tw = DrawFitted(text, x + 10, fy + 6, kText, 14, w - 24);
        if (on && (GetTickCount() / 500) & 1) FillRect(x + 11 + tw, fy + 7, 1, 16, kText);
    }
    AddHit(x, fy, w, kFieldH, action);
}

// The rows of the list: the servers that answered, then the recent addresses that did not.
void BuildRows() {
    NetServer servers[16];
    const int n = NetServers(servers, 16);
    g_rowCount = 0;
    for (int i = 0; i < n; ++i) {
        Row& r = g_rows[g_rowCount++];
        r.server = servers[i];
        r.answered = true;
        const u32 ip = servers[i].ip;
        wsprintfW(r.address, L"%u.%u.%u.%u:%d", ip & 255, (ip >> 8) & 255, (ip >> 16) & 255, ip >> 24, servers[i].port);
    }
    for (int i = 0; i < 4; ++i) {
        const wchar_t* recent = NetRecent(i);
        if (!recent[0]) continue;
        bool listed = false;
        for (int k = 0; k < g_rowCount; ++k) listed = listed || lstrcmpW(g_rows[k].address, recent) == 0;
        if (listed) continue;
        Row& r = g_rows[g_rowCount++];
        lstrcpynW(r.address, recent, 24);
        r.answered = false;
    }
    if (g_sel >= g_rowCount) g_sel = g_rowCount ? g_rowCount - 1 : 0;
}

}  // namespace

bool NetPageTyping() {
    if (GetTickCount() - g_drawnAt > 300) {  // the page is not shown any more
        if (g_focus >= 0) Save();
        g_focus = -1;
        g_hold = false;
        return false;
    }
    if (g_hold && !KeyDown(VK_ESCAPE) && !KeyDown(VK_RETURN) && !KeyDown(VK_TAB)) g_hold = false;
    return g_focus >= 0 || g_hold;
}

void NetPageInput(bool up, bool down, bool accept, bool click, float mx, float my) {
    if (g_focus < 0 && !g_hold) {
        if (up && g_sel > 0) --g_sel;
        if (down && g_sel + 1 < g_rowCount) ++g_sel;
        if (accept && g_sel < g_rowCount && NetMode() == kNetOff) Join(g_rows[g_sel].address);
    }
    if (!click) return;
    for (int i = 0; i < g_hitCount; ++i) {
        const Hit& h = g_hits[i];
        if (mx >= h.x && mx < h.x + h.w && my >= h.y && my < h.y + h.h) {
            Do(h.action, h.row);
            return;
        }
    }
    Focus(-1);  // a click beside everything leaves the field
}

void NetPage(float left, float top, float right, float bottom) {
    const DWORD now = GetTickCount();
    g_drawnAt = now;
    g_hitCount = 0;
    if (!g_filled) {
        g_filled = true;
        lstrcpynW(g_address, NetRecent(0), 24);
        g_lenAddress = lstrlenW(g_address);
        g_lenNick = lstrlenW(g_cfg.netNick);
        g_lenName = lstrlenW(g_cfg.netServerName);
    }
    // the field that has the keyboard
    if (g_focus >= 0) {
        wchar_t* text = g_focus == 0 ? g_cfg.netNick : g_focus == 1 ? g_cfg.netServerName : g_address;
        int* length = g_focus == 0 ? &g_lenNick : g_focus == 1 ? &g_lenName : &g_lenAddress;
        const int key = NetTypeInto(text, length, g_focus == 0 ? 15 : g_focus == 1 ? 23 : 21, g_prev);
        if (key) {
            const int was = g_focus;
            g_hold = true;
            if (key == 3) Focus((was + 1) % (NetMode() == kNetOff ? 3 : 2));
            else if (key == 1 && was == 2) Join(g_address);
            else Focus(-1);
        }
    }
    const int mode = NetMode();
    if (mode != kNetHost && now - g_askedAt > 2500) {  // the list keeps itself fresh while the page is shown
        g_askedAt = now;
        NetDiscover();
    }
    BuildRows();

    const float w = right - left;
    const bool story = mode >= kNetHost && (NetStoryOn() || (mode == kNetHost && NetStoryWanted()));  // the co-op story: no places, races or fire
    float y = top;
    // ---- the state of the session
    {
        wchar_t line[160], peer[24];
        u32 dot = kFaint;
        const wchar_t* nick = NetPeerNick();
        if (mode == kNetOff) {
            lstrcpyW(line, T(L"Не в мережі. Створіть сервер або підключіться до чужого.", L"Offline. Start a server or join one."));
        } else if (mode == kNetMirror) {
            dot = 0xFFE0B040;
            lstrcpyW(line, T(L"Тест наодинці: друга фігура повторює вас із запізненням 1,5 с.", L"Test for one: the second figure repeats you 1.5 s late."));
        } else if (NetPeerHeard()) {
            dot = 0xFF3CC46A;
            NetPeerText(peer);
            int ping = -1, loss = 0;
            bool paused = false;
            wchar_t link[64] = L"";
            if (NetStats(&ping, &loss, &paused)) {
                if (ping >= 0) wsprintfW(link, T(L" Пінг %d мс, втрати %d %%.", L" Ping %d ms, loss %d %%."), ping, loss);
                if (paused) lstrcatW(link, T(L" Він на паузі.", L" He is paused."));
            }
            wchar_t names[80];
            if (NetNames(names, 80) > 1)  // several players: their names (the address shown for one would be only one of them)
                wsprintfW(line, T(L"У грі з %s.%s", L"Playing with %s.%s"), names, link);
            else
                wsprintfW(line, T(L"У грі з %s (%s).%s", L"Playing with %s (%s).%s"), nick[0] ? nick : names[0] ? names : L"?", peer, link);
        } else if (mode == kNetHost) {
            dot = 0xFFE0B040;
            wchar_t own[100];
            if (NetOwnAddresses(own, 100))
                wsprintfW(line, T(L"Сервер працює. Ваша адреса: %s", L"The server is up. Your address: %s"), own);
            else
                wsprintfW(line, T(L"Сервер «%s» запущено, порт %d. Чекає на гравця.", L"Server \"%s\" is up, port %d. Waiting for a player."), g_cfg.netServerName, g_cfg.netPort);
        } else {
            dot = 0xFFE0B040;
            lstrcpyW(peer, L"?");
            NetPeerText(peer);
            wsprintfW(line, T(L"Підключення до %s… Відповіді ще немає.", L"Joining %s… No answer yet."), peer);
        }
        FillRoundFramed(left, y, w, 46, 9, kRaised, kLine2);
        FillRound(left + 16, y + 18, 10, 10, 5, dot);
        float bw = 0;
        if (mode != kNetOff) {
            const wchar_t* label = mode == kNetHost ? T(L"Зупинити сервер", L"Stop the server") : T(L"Вийти", L"Leave");
            bw = TextWidth(label, 14, kSemibold) + 28;
            Button(label, right - bw - 8, y + 8, kLeave);
        }
        DrawFitted(line, left + 36, y + 14, kText, 15, w - 52 - bw);
        y += 46 + 18;
    }
    // ---- your name, your server
    const float gap = 14, col = mode == kNetOff ? (w - gap * 2) / 3 : (w - gap) / 2;
    Field(T(L"Ваше ім'я", L"Your name"), g_cfg.netNick, L"York", left, y, col, 0, kFocusNick);
    Field(T(L"Назва сервера", L"Server name"), g_cfg.netServerName, L"Greenvale", left + col + gap, y, col, 1, kFocusName);
    if (mode == kNetOff) Button(T(L"Створити сервер", L"Start a server"), left + (col + gap) * 2, y + 20, kHost, true);
    y += 20 + kFieldH + 16;
    if (mode == kNetOff) {  // ---- by address
        Field(T(L"Адреса сервера", L"Server address"), g_address, L"10.0.0.2", left, y, col * 2 + gap, 2, kFocusAddress);
        Button(T(L"Підключитись", L"Join"), left + (col + gap) * 2, y + 20, kJoinAddress);
        y += 20 + kFieldH + 12;
        if (NetStoryHooks()) {
            const float bw = Button(T(L"Сервер: пройти гру разом", L"Server: play the story together"), left, y, kHostStory);
            DrawFitted(T(L"Експеримент. Те саме є в головному меню гри: «Онлайн».", L"Experimental. The game's main menu has the same: Online."), left + bw + 14, y + 7, kFaint, 13, w - bw - 14);
            y += kButtonH + 8;
        } else if (!g_cfg.netStory) {  // (off by default: a test)
            DrawFitted(T(L"Тест: пройти всю гру разом. Увімкніть «Кооператив: пройти гру разом» (Світ → Експериментальне) і перезапустіть гру.",
                         L"A test: play the whole story together. Switch on \"Co-op: play the story together\" (World → Experimental) and restart the game."),
                       left, y, kFaint, 13, w);
            y += 24;
        }
    } else if (!story && NetAmAdmin()) {  // ---- what the server's player and the administrators set for everybody
        const bool fire = NetFire();
        DrawText(fire ? T(L"Вогонь по своїх: увімкнено", L"Friendly fire: on") : T(L"Вогонь по своїх: вимкнено", L"Friendly fire: off"), left, y, fire ? kText : kMuted, 13);
        Button(fire ? T(L"Вимкнути", L"Turn off") : T(L"Увімкнути", L"Turn on"), left, y + 20, kFire);
        NetRaceNow race;
        float x = left + w * 0.42f;
        DrawText(T(L"Перегони для всіх", L"A race for everybody"), x, y, kMuted, 13);
        if (NetRace(&race) && race.v.phase != net::kRaceOver) {
            Button(T(L"Зупинити перегони", L"Stop the race"), x, y + 20, kRaceStop);
        } else {
            const wchar_t* name[net::kCourses] = {T(L"Траса 1", L"Circuit 1"), T(L"Траса 2", L"Circuit 2"), T(L"Траса 3", L"Circuit 3")};
            float all = 8.f * (net::kCourses - 1);
            for (const wchar_t* n : name) all += TextWidth(n, 14, kSemibold) + 28;
            if (x + all > right) name[0] = L"1", name[1] = L"2", name[2] = L"3";  // (a narrow window: the numbers alone)
            for (int i = 0; i < net::kCourses; ++i) x += Button(name[i], x, y + 20, kRace1 + i) + 8;
        }
        y += 20 + kFieldH + 8;
    }
    if (g_error[0] && now - g_errorAt < 6000) DrawFitted(g_error, left, y, 0xFFFF8A8A, 13, w);
    else if (mode >= kNetHost) DrawFitted(T(L"У грі: чат на T, список гравців на Tab, усі команди: /help у чаті.", L"In the game: chat on T, the players on Tab, every command: /help in the chat."), left, y, kFaint, 13, w);
    y += 24;
    // the stand-in player: offered while there is nobody to play with (offline, or a server that waits)
    const bool bot = mode == kNetOff || (mode == kNetHost && !NetPeerHeard());
    const bool places = mode == kNetHost || (mode == kNetClient && (NetPeerHeard() || story));  // (no list of servers in a session)
    const float noteH = places ? (bot ? 66 : 28) : bot ? 82 : 58;
    if (story) {  // ---- the co-op story: how it stands and what the players have to know
        DrawText(T(L"Спільна історія (експеримент)", L"The shared story (experimental)"), left, y, kText, 18, kSemibold);
        y += 32;
        const bool live = NetStoryLive();
        const wchar_t* how = live ? T(L"Триває: ви в спільній грі.", L"Under way: you are in the shared game.")
                             : NetStoryAway() ? T(L"Ви вийшли зі спільної гри. Повернутися можна з головного меню.", L"You left the shared game. The main menu takes you back.")
                             : mode == kNetHost ? T(L"Почніть нову гру або завантажте збереження: усі підуть за вами.", L"Start a new game or load a save: everybody comes with you.")
                                                : T(L"Чекаємо, поки гравець сервера почне гру.", L"Waiting for the server's player to start.");
        DrawFitted(how, left, y, live ? 0xFF3CC46A : 0xFFE0B040, 15, w);
        y += 30;
        DrawLines(T(L"Предмети, завдання, час, погода й вороги спільні; костюм у кожного свій. Сцену чи розмову починає будь-хто, інші бачать її разом із ним. Зберігає гру лише гравець сервера. Своїм гравцям шкоди немає. Загубилися: /come у чаті переносить вас до іншого гравця.",
                    L"Items, quests, time, weather and enemies are shared; each player has a suit of their own. Anybody can start a scene or a talk, the others see it too. Only the server's player saves. Players cannot hurt each other. Lost? /come in the chat takes you to another player."),
                  left, y, kMuted, 14, 20, w, 5, true);
    } else if (places) {  // ---- in a session: where to go
        DrawText(T(L"Локації", L"Places"), left, y, kText, 18, kSemibold);
        float x = right;
        const bool admin = NetAmAdmin();
        const wchar_t* where = g_placeDoor ? T(L"Куди: до входу", L"Where: to the door") : T(L"Куди: всередину", L"Where: inside");
        x -= TextWidth(where, 14, kSemibold) + 28;
        Button(where, x, y - 5, kPlaceDoor);
        if (admin) {
            const wchar_t* who = g_placeAll ? T(L"Хто: усі гравці", L"Who: everybody") : T(L"Хто: лише я", L"Who: only me");
            x -= TextWidth(who, 14, kSemibold) + 28 + 8;
            Button(who, x, y - 5, kPlaceAll);
        }
        y += 34;
        const int columns = 4, rows = (net::kPlacesOpen + columns - 1) / columns;
        const float gapX = 8, cell = (w - gapX * (columns - 1)) / columns;
        float pitch = (bottom - noteH - y) / rows;
        pitch = pitch > 33 ? 33 : pitch < 24 ? 24 : pitch;
        const float cellH = pitch - 5;
        for (int number = 1, i = 0; number <= net::kPlaces; ++number) {
            if (!net::PlaceOk((u32)number)) continue;
            const net::Place& p = net::PlaceOf((u32)number);
            const float px = left + (cell + gapX) * (float)(i % columns), py = y + pitch * (float)(i / columns);
            if (py + cellH > bottom - noteH) break;  // (a panel made small: /go has them all)
            FillRoundFramed(px, py, cell, cellH, 6, kSelected, kLine2);
            DrawFitted(T(p.uk, p.en), px + 10, py + (cellH - 17) * 0.5f, kText, 13, cell - 20);
            AddHit(px, py, cell, cellH, kPlace, number);
            ++i;
        }
    } else {
    // ---- the list
    DrawText(T(L"Сервери", L"Servers"), left, y, kText, 18, kSemibold);
    {
        const wchar_t* label = T(L"Оновити", L"Refresh");
        Button(label, right - TextWidth(label, 14, kSemibold) - 28, y - 5, kRefresh);
    }
    y += 32;
    FillRect(left, y - 4, w, 1, kLine);
    int shown = 0;
    for (int i = 0; i < g_rowCount && y + kRowH <= bottom - noteH; ++i, ++shown) {
        const Row& r = g_rows[i];
        if (i == g_sel) FillRound(left, y, w, kRowH - 4, 7, kSelected);
        wchar_t state[64];
        if (r.answered) {
            DrawFitted(r.server.name, left + 14, y + 9, kText, 15, w * 0.34f, kSemibold);
            DrawFitted(r.server.nick, left + 14 + w * 0.36f, y + 10, kMuted, 14, w * 0.18f);
            wsprintfW(state, T(L"%d з 4", L"%d of 4"), r.server.players);
        } else {
            DrawFitted(T(L"недавній, не відповідає", L"recent, no answer"), left + 14, y + 10, kFaint, 14, w * 0.5f);
            state[0] = 0;
        }
        DrawFitted(r.address, left + 14 + w * 0.56f, y + 10, kMuted, 14, w * 0.26f);
        DrawText(state, right - 14 - TextWidth(state, 14), y + 10, r.answered && r.server.players < 4 ? 0xFF3CC46A : kFaint, 14);
        AddHit(left, y, w, kRowH - 4, kRow, i);
        y += kRowH;
    }
    if (!g_rowCount) {
        DrawText(T(L"У вашій мережі серверів не знайдено.", L"No servers found in your network."), left + 14, y + 8, kFaint, 14);
        y += kRowH;
    } else if (mode == kNetOff && shown && y + 18 <= bottom - noteH) {
        DrawText(T(L"Клацніть по вибраному рядку ще раз (або Enter), щоб підключитись.", L"Click the chosen row again (or Enter) to join."), left + 14, y + 4, kFaint, 12);
    }
    }
    // ---- what the list is, and the test for one
    const float ny = bottom - noteH + 8;
    FillRect(left, ny - 8, w, 1, kLine);
    if (!places)
    DrawLines(T(L"Тут сервери вашої мережі (також ZeroTier, Radmin VPN, Hamachi) і недавні адреси. Через інтернет: адреса сервера й відкритий у нього UDP-порт 47900.",
                L"Here are the servers of your network (also ZeroTier, Radmin VPN, Hamachi) and recent addresses. Over the internet: the server's address, with UDP port 47900 open there."),
              left, ny, kFaint, 12, 16, w, 2, true);
    if (!bot) {
        DrawFitted(T(L"Між іграми йдуть лише числа й текст чату, жодних файлів. Розмову не зашифровано.", L"Only numbers and chat text go between the games, never a file. The talk is not encrypted."),
                   left, places ? ny : ny + 32, kFaint, 12, w);
        return;
    }
    // a row of its own: beside the note the buttons left no room for it
    struct { const wchar_t* label; int action; bool show; } const row[7] = {
        {T(L"Друге вікно гри", L"Second game window"), kTwo, g_twoRole == 0 && NetStoryHooks()},  // the pad here, the keyboard there; it joins from the main menu, by the co-op's hooks (two_windows.cpp)
        {T(L"Бот-двійник", L"Bot: your double"), kBotWalk, true},
        {T(L"Бот у машині", L"Bot in a car"), kBotCar, true},
        {T(L"Два боти", L"Two bots"), kBotTwo, true},  // two players from one program: the server then has three
        {T(L"Бот-сервер (22:00)", L"Bot server (22:00)"), kBotHost, mode == kNetOff},
        {T(L"Бот-сервер історії", L"Bot server: story"), kBotStory, mode == kNetOff && NetStoryHooks()},
        {T(L"Тест наодинці", L"Test for one"), kMirror, mode == kNetOff && g_cfg.netTest},  // only for whoever asked for it in the ini: [Coop] NetTest=1
    };
    float x = left;
    for (const auto& b : row)
        if (b.show && x + TextWidth(b.label, 14, kSemibold) + 28 <= right) x += Button(b.label, x, places ? ny + 22 : ny + 38, b.action) + 8;
}

}  // namespace ui
}  // namespace ufx
