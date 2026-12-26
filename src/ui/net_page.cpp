// The "Multiplayer" section of the F10 menu, five tabs: the lobby (who plays, your name, your own server and its rules), the
// servers (those of the local network, asked every few seconds while the tab is shown, and the addresses joined before), the
// places to go to, the races, and what one player can try alone. The session itself is modules/net_coop.cpp.
#include "../base.h"
#include "ui.h"
#include "theme.h"

namespace ufx {
namespace ui {
namespace {

using namespace theme;
enum Action { kFocusNick, kFocusName, kFocusAddress, kHost, kJoinAddress, kJoinRow, kLeave, kCopy, kRefresh, kMirror, kBotWalk, kBotCar, kBotHost, kBotTwo, kFire, kRace, kRaceStop, kPlaceAll, kPlaceDoor, kStory, kBotStory, kTwo, kGoLobby, kOwnSave };
constexpr float kCardX = 824, kCardW = 400;

int g_focus = -1;  // the field that has the keyboard: 0 name of the player, 1 name of the server, 2 address
bool g_hold = false;  // the key that left a field is still down: the menu must not see it
bool g_prev[256];
wchar_t g_address[24];
int g_lenNick = 0, g_lenName = 0, g_lenAddress = 0;
bool g_filled = false;
DWORD g_drawnAt = 0, g_askedAt = 0;
int g_sel = 0, g_scroll = 0;
wchar_t g_error[120];
DWORD g_errorAt = 0, g_copiedAt = 0;
bool g_storyWish = true;  // the server that is started next plays the shared story (when the co-op's hooks are in)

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

// This computer's addresses, put on the clipboard for the friend: the text the lobby shows, nothing else.
void CopyAddress() {
    wchar_t text[100];
    if (!NetOwnAddresses(text, 100)) return;
    const int bytes = (lstrlenW(text) + 1) * (int)sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, (SIZE_T)bytes);
    if (!memory) return;
    if (wchar_t* to = (wchar_t*)GlobalLock(memory)) {
        lstrcpyW(to, text);
        GlobalUnlock(memory);
        if (OpenClipboard(GameWindowHandle())) {
            EmptyClipboard();
            if (SetClipboardData(CF_UNICODETEXT, memory)) memory = nullptr;  // the clipboard owns it now
            CloseClipboard();
        }
    }
    if (memory) GlobalFree(memory);
    else g_copiedAt = GetTickCount();
}

void PortTaken() { Error(L"Порт зайнятий іншою програмою. Змініть [Coop] NetPort в ini.", L"The port is taken by another program. Change [Coop] NetPort in the ini."); }

void Do(int action, bool) {
    if (action > kFocusAddress) Focus(-1);
    switch (action) {
        case kFocusNick: Focus(0); break;
        case kFocusName: Focus(1); break;
        case kFocusAddress: Focus(2); break;
        case kHost:
            if (NetMode() != kNetOff) break;
            if (!NetHostStart(g_storyWish && NetStoryHooks())) PortTaken();
            else OpenMenuPage(kNetTabLobby);
            break;
        case kStory:
            if (NetMode() == kNetOff && NetStoryHooks()) g_storyWish = !g_storyWish;
            else if (!NetStoryHooks()) Error(L"Увімкніть «Кооператив» у «Гра і світ», «Експериментальне», і перезапустіть гру.", L"Turn on Co-op in Game and world, Experimental, and restart the game.");
            else Error(L"Правило обирають до запуску сервера.", L"This rule is chosen before the server starts.");
            break;
        case kFire: if (NetMode() >= kNetHost && NetAmAdmin()) NetAct(NetFire() ? net::kActFireOff : net::kActFireOn, 0); break;
        case kBotStory: StartBotHost(true); break;
        case kTwo:  // a second window of the game: a real second player, for tests
            if (NetMode() == kNetOff && !NetHostStart(NetStoryHooks())) PortTaken();
            else if (!TwoStart()) Error(L"Друге вікно не запустилося або вже відкрите.", L"The second window did not start, or it is open already.");
            else CloseMenu();
            break;
        case kJoinAddress: if (NetMode() == kNetOff) Join(g_address); break;
        case kJoinRow: if (NetMode() == kNetOff && g_sel < g_rowCount) Join(g_rows[g_sel].address); break;
        case kLeave: NetLeave(); StopBot(); break;
        case kCopy: CopyAddress(); break;
        case kOwnSave: if (!SaveCoopFromOwn()) Error(L"Вашого збереження не знайдено.", L"Your own save was not found."); break;
        case kRaceStop: NetAct(net::kActRace, 0, 0); break;
        case kPlaceAll: g_placeAll = !g_placeAll; break;
        case kPlaceDoor: g_placeDoor = !g_placeDoor; break;
        case kRefresh: NetDiscover(); g_askedAt = GetTickCount(); break;
        case kMirror: if (g_cfg.netTest) NetMirrorStart(); break;
        case kBotWalk: StartBot(false); break;
        case kBotCar: StartBot(true); break;
        case kBotHost: StartBotHost(); break;
        case kBotTwo: StartBot(false, true); break;
        case kGoLobby: OpenMenuPage(kNetTabLobby); break;
        default: break;
    }
}
void RaceHit(int course, bool) { NetAct(net::kActRace, 0, (u32)course); }
void PlaceHit(int number, bool) {
    const u32 value = (u32)number + (g_placeDoor ? net::kOutside : 0u);
    if (g_placeAll && NetAmAdmin()) NetAct(net::kActGather, 0, value);
    else NetGoPlace((int)value);
    CloseMenu();  // (the game stands while the menu is open, and York goes when it runs)
}
void RowHit(int row, bool click) {
    Focus(-1);
    static DWORD at = 0;
    const DWORD now = GetTickCount();
    const bool twice = click && row == g_sel && now - at < 500;
    at = now;
    g_sel = row;
    if (!click || twice) Do(kJoinRow, false);  // Enter, or a double click
}

// A field with its label over it, 68 units high in all.
void Field(const wchar_t* label, const wchar_t* text, const wchar_t* hint, float x, float y, float w, int field, int action) {
    TextMid(label, x, y + 10, kMuted, 15);
    const float fy = y + 24;
    const bool typing = g_focus == field, focus = HitAdd(x, fy, w, 44, Do, action);
    FillRect(x, fy, w, 44, kInput);
    Outline(x, fy, w, 44, typing || focus ? 2.f : 1.f, typing ? kAccentText : focus ? kLight : kInputLine);
    if (!text[0] && !typing) {
        DrawFitted(hint, x + 12, MidY(fy + 22, 17), kFaint, 17, w - 24);
    } else {
        const float tw = DrawFitted(text, x + 12, MidY(fy + 22, 17), kText, 17, w - 28);
        if (typing && (GetTickCount() / 500) & 1) FillRect(x + 14 + tw, fy + 12, 1, 20, kText);
    }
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

bool ScrollRows(int by) {
    constexpr int shown = 6;
    const int was = g_scroll;
    g_scroll += by;
    if (g_scroll > g_rowCount - shown) g_scroll = g_rowCount - shown;
    if (g_scroll < 0) g_scroll = 0;
    return g_scroll != was;
}

// ---- the lobby ------------------------------------------------------------------------------------------------------
void PlayerCard(float x, float y, int slot, const wchar_t* name, const wchar_t* sub, bool taken) {
    constexpr float w = 171, h = 330;
    if (!taken) {
        FillRect(x, y, w, h, kWell);
        DrawFitted(T(L"Вільне місце", L"A free place"), x + 14, MidY(y + h - 24, 16), kMuted, 16, w - 24);
        return;
    }
    MenuPicture(slot ? L"player2.jpg" : L"player1.jpg", x, y, w, h);
    FillGradient(x, y + h - 124, w, 74, Alpha(kBg, 0), Alpha(kBg, 0xE0), false);
    FillRect(x, y + h - 50, w, 50, Alpha(kBg, 0xE0));
    DrawFitted(name, x + 14, MidY(y + h - 45, 20), kText, 20, w - 24, kSemibold);
    DrawFitted(sub, x + 14, MidY(y + h - 21, 15), 0xFFDADADC, 15, w - 24);
}

void Lobby() {
    const int mode = NetMode();
    const bool story = mode >= kNetHost && (NetStoryOn() || (mode == kNetHost && NetStoryWanted()));
    NetPlayer players[4];
    const int count = mode >= kNetHost ? NetPlayers(players, 4) : 0;
    wchar_t line[200];
    for (int i = 0; i < 4; ++i) {
        const float x = 56 + (float)i * 183.f;
        if (i >= count) {
            if (i || count) PlayerCard(x, 172, i, L"", L"", false);
            else PlayerCard(x, 172, 0, g_cfg.netNick[0] ? g_cfg.netNick : L"York", mode == kNetMirror ? T(L"Тест наодинці", L"A test alone") : T(L"Не в мережі", L"Offline"), true);
            continue;
        }
        const NetPlayer& p = players[i];
        const wchar_t* state = p.busy == 3 ? T(L"у крамниці", L"in a shop") : p.busy == 1 ? T(L"рибалить", L"fishing") : p.busy == 2 ? T(L"грає в дартс", L"playing darts") : p.paused ? T(L"пауза", L"paused") : p.menu ? T(L"у меню", L"in a menu") : p.inCar ? T(L"за кермом", L"driving") : T(L"у грі", L"playing");
        if (p.me) lstrcpyW(line, p.number == 0 ? T(L"Господар сервера", L"The server's player") : p.admin ? T(L"Ви, адміністратор", L"You, an administrator") : T(L"Це ви", L"This is you"));
        else if (p.ping >= 0) wsprintfW(line, T(L"%d мс, %s", L"%d ms, %s"), p.ping, state);
        else lstrcpyW(line, state);
        PlayerCard(x, 172, p.me ? 0 : 1, p.nick[0] ? p.nick : L"?", line, true);
    }

    // how the session stands
    const wchar_t* more = L"";
    wchar_t peer[24] = L"?";
    if (mode == kNetOff) {
        lstrcpyW(line, T(L"Ви не в мережі.", L"You are offline."));
        more = T(L"Створіть сервер, і друг підключиться за вашою адресою, або знайдіть чужий на вкладці «Сервери».", L"Start a server and a friend joins by your address, or find another one on the Servers tab.");
    } else if (mode == kNetMirror) {
        lstrcpyW(line, T(L"Тест наодинці: друга фігура повторює вас із запізненням 1,5 с.", L"Test for one: the second figure repeats you 1.5 s late."));
    } else {
        wchar_t own[100];
        if (mode == kNetHost && NetOwnAddresses(own, 100)) wsprintfW(line, T(L"Сервер працює. Ваша адреса: %s", L"The server is up. Your address: %s"), own);
        else if (mode == kNetHost) wsprintfW(line, T(L"Сервер «%s» запущено, порт %d.", L"Server \"%s\" is up, port %d."), g_cfg.netServerName, g_cfg.netPort);
        else if (NetPeerHeard()) NetPeerText(peer), wsprintfW(line, T(L"Ви на сервері %s.", L"You are on the server %s."), peer);
        else NetPeerText(peer), wsprintfW(line, T(L"Підключення до %s… Відповіді ще немає.", L"Joining %s… No answer yet."), peer);
        if (!story) more = T(L"Кожен грає свою гру в спільному місті. Чат на T, гравці на Tab, усі команди: /help у чаті.", L"Everybody plays their own game in a shared town. Chat on T, players on Tab, every command: /help in the chat.");
        else if (NetStoryLive()) more = T(L"Ви в спільній грі. Зберігає її лише господар сервера. Загубилися: /come у чаті. Чат на T, гравці на Tab.", L"You are in the shared game. Only the server's player saves it. Lost? /come in the chat. Chat on T, players on Tab.");
        else if (NetStoryAway()) more = T(L"Ви вийшли зі спільної гри. Повернутися можна з головного меню.", L"You left the shared game. The main menu takes you back.");
        else if (mode == kNetHost) more = SaveCoopThere() ? T(L"Почніть нову гру або завантажте збереження кооперативу: усі підуть за вами. Воно окреме від вашого.", L"Start a new game or load the co-op save: everybody comes with you. It is separate from your own.")
                                                             : T(L"У кооперативу своє збереження, і його ще немає. Почніть нову гру або продовжте разом зі свого: ваше лишиться як є.", L"Co-op has a save of its own, not there yet. Start a new game, or go on together from yours: yours stays as it is.");
        else more = T(L"Чекаємо, поки господар сервера почне гру.", L"Waiting for the server's player to start.");
    }
    const DWORD now = GetTickCount();
    const bool error = g_error[0] && now - g_errorAt < 6000;
    DrawFitted(line, 56, MidY(530, 17), kText, 17, 720, kMedium);
    const int lines = DrawLines(error ? g_error : more, 56, 543, error ? kError : kMuted, 16, 21, 720, 2, true);
    float x = 56;
    const float by = lines > 1 ? 594.f : 582.f;
    if (mode == kNetOff) {
        x += Button(T(L"Створити сервер", L"Start a server"), x, by, 0, 44, kButtonRed, Do, kHost) + 12;
        Button(T(L"Перевірити адресу", L"My address"), x, by, 0, 44, kButtonGrey, Do, kCopy);
    } else {
        x += Button(mode == kNetHost ? T(L"Зупинити сервер", L"Stop the server") : T(L"Вийти", L"Leave"), x, by, 0, 44, kButtonRed, Do, kLeave) + 12;
        if (mode == kNetHost)
            x += Button(now - g_copiedAt < 2500 && g_copiedAt ? T(L"Адресу скопійовано", L"Address copied") : T(L"Скопіювати адресу", L"Copy the address"), x, by, 0, 44, kButtonGrey, Do, kCopy) + 12;
        if (mode == kNetHost && story && !NetStoryLive() && !SaveCoopThere()) Button(T(L"Взяти моє збереження", L"Take my own save"), x, by, 0, 44, kButtonGrey, Do, kOwnSave);
    }

    // the server's card
    const float cx = kCardX + 24, cw = kCardW - 48;
    const wchar_t* note = !NetStoryHooks() ? T(L"Щоб пройти гру разом, увімкніть «Кооператив» у «Гра і світ», «Експериментальне», і перезапустіть гру. Між іграми йдуть лише числа й текст чату, жодних файлів.",
                                               L"To play the story together, turn on Co-op in Game and world, Experimental, and restart the game. Only numbers and chat text go between the games, never files.")
                                           : T(L"Спільна історія ще експеримент: проходити гру разом можна, але не все перевірено. Між іграми йдуть лише числа й текст чату, жодних файлів.",
                                               L"The shared story is still an experiment: you can play it together, but not everything was checked. Only numbers and chat text go between the games, never files.");
    const int noteLines = DrawLines(note, 0, 0, 0, 15, 21, cw, 6, false);
    FillRect(kCardX, 172, kCardW, 324 + 21.f * (float)noteLines, Alpha(kBg, 0xE6));
    TextMid(T(L"Сервер", L"Server"), cx, 208, kText, 30, kTitle);
    Field(T(L"Ваше ім'я", L"Your name"), g_cfg.netNick, L"York", cx, 234, cw, 0, kFocusNick);
    Field(T(L"Назва сервера", L"Server name"), g_cfg.netServerName, L"Greenvale", cx, 312, cw, 1, kFocusName);
    const bool admin = mode >= kNetHost && NetAmAdmin();
    FillRect(cx, 390, cw, 1, kHair);
    SwitchRow(T(L"Спільна історія", L"Shared story"), kCardX + 8, 391, kCardW - 16, 40, mode == kNetOff ? g_storyWish && NetStoryHooks() : story, Do, kStory, mode == kNetOff && NetStoryHooks());
    FillRect(cx, 432, cw, 1, kHair);
    SwitchRow(T(L"Вогонь по своїх", L"Friendly fire"), kCardX + 8, 433, kCardW - 16, 40, mode >= kNetHost && !story && NetFire(), Do, kFire, admin && !story);
    DrawLines(note, cx, 482, kMuted, 15, 21, cw, 6, true);
}

// ---- the servers ----------------------------------------------------------------------------------------------------
void Servers() {
    constexpr float x = 40, w = 736, right = x + w - 16;
    constexpr int shown = 6;
    BuildRows();
    ScrollRows(0);
    TextMid(T(L"Сервер", L"Server"), x + 16, 185, kMuted, 15);
    TextMid(T(L"Гравці", L"Players"), right - 220, 185, kMuted, 15);
    TextRight(T(L"Господар", L"Hosted by"), right, 185, kMuted, 15);
    float y = 202;
    for (int i = g_scroll; i < g_rowCount && i < g_scroll + shown; ++i, y += 56) {
        const Row& r = g_rows[i];
        if (HitAdd(x, y, w, 56, RowHit, i, kHitList | kHitStill)) g_sel = i;
        const bool on = i == g_sel;
        if (on) FillRect(x, y, w, 56, kLight);
        const u32 ink = on ? kInk : kText, sub = on ? kInkMuted : kMuted;
        const float nw = DrawFitted(r.answered ? r.server.name : T(L"Недавній сервер", L"A recent server"), x + 16, MidY(y + 28, 17), ink, 17, 280, kSemibold);
        TextMid(r.address, x + 28 + nw, y + 28, sub, 15);
        if (r.answered) {
            wchar_t players[24];
            wsprintfW(players, T(L"%d з 4", L"%d of 4"), r.server.players);
            TextMid(players, right - 220, y + 28, ink, 17);
        }
        const wchar_t* who = r.answered ? r.server.nick : T(L"не відповідає", L"no answer");
        float ww = TextWidth(who, 17);
        if (ww > 130) ww = 130;
        DrawFitted(who, right - ww, MidY(y + 28, 17), r.answered ? ink : sub, 17, 132);
    }
    ScrollThumb(786, 202, 56 * shown, g_scroll, shown, g_rowCount);
    if (!g_rowCount) {
        DrawLines(T(L"У вашій мережі серверів не знайдено. Шукаємо далі.", L"No servers found in your network. Still looking."), x + 16, y + 12, kMuted, 17, 24, w - 32, 2, true);
        y += 56;
    }
    y += 20;
    const bool off = NetMode() == kNetOff;
    float bx = x + 16;
    bx += Button(T(L"Підключитись", L"Join"), bx, y, 0, 44, kButtonRed, Do, kJoinRow, off && g_rowCount > 0) + 12;
    bx += Button(T(L"Оновити", L"Refresh"), bx, y, 0, 44, kButtonGrey, Do, kRefresh) + 12;
    Button(T(L"Створити свій", L"Start your own"), bx, y, 0, 44, kButtonGrey, Do, off ? kHost : kGoLobby);
    if (g_error[0] && GetTickCount() - g_errorAt < 6000) DrawFitted(g_error, x + 16, y + 56, kError, 16, w - 32);
    else if (!off) DrawFitted(T(L"Ви вже в сесії: спершу вийдіть із неї в лобі.", L"You are in a session: leave it in the lobby first."), x + 16, y + 56, kMuted, 16, w - 32);

    const wchar_t* note = T(L"У списку сервери вашої мережі (також ZeroTier, Radmin VPN, Hamachi) і ті, до яких ви вже підключалися. Через інтернет потрібна адреса сервера й відкритий у нього UDP-порт 47900.",
                            L"The list has the servers of your network (also ZeroTier, Radmin VPN, Hamachi) and the ones you joined before. Over the internet you need the server's address, with UDP port 47900 open there.");
    const float cx = kCardX + 24, cw = kCardW - 48;
    const float noteH = 21.f * (float)DrawLines(note, 0, 0, 0, 15, 21, cw, 7, false), h = 20 + 32 + 12 + 68 + 12 + 44 + 14 + noteH + 20, top = 630 - h;
    FillRect(kCardX, top, kCardW, h, Alpha(kBg, 0xE6));
    DrawFitted(T(L"Підключитися за адресою", L"Join by address"), cx, MidY(top + 36, 30), kText, 30, cw, kTitle);
    Field(T(L"Адреса сервера", L"Server address"), g_address, L"10.0.0.2:47900", cx, top + 64, cw, 2, kFocusAddress);
    Button(T(L"Підключитись", L"Join"), cx, top + 144, cw, 44, kButtonGrey, Do, kJoinAddress, off);
    DrawLines(note, cx, top + 202, kMuted, 15, 21, cw, 7, true);
}

// ---- the places, the races, the tests ---------------------------------------------------------------------------------
void Title(const wchar_t* text, const wchar_t* sub) {
    DrawLines(text, 56, 172, kText, 19, 27, 1000, 1, true, kMedium);
    DrawLines(sub, 56, 200, kMuted, 16, 22, 1000, 2, true);
}

void Places() {
    const int mode = NetMode();
    const bool story = mode >= kNetHost && (NetStoryOn() || (mode == kNetHost && NetStoryWanted()));
    if (mode != kNetHost && !(mode == kNetClient && NetPeerHeard())) {
        Title(T(L"Локації працюють у сесії.", L"The places work in a session."), T(L"Створіть сервер у лобі або підключіться до чужого, і тут з'явиться, куди перенестися.", L"Start a server in the lobby or join one, and this tab takes you to places."));
        Button(T(L"До лобі", L"To the lobby"), 56, 256, 0, 44, kButtonLight, Do, kGoLobby);
        return;
    }
    if (story) {
        Title(T(L"У спільній історії локацій немає.", L"The shared story has no list of places."), T(L"Гра йде за сюжетом. Загубилися: /come у чаті переносить вас до іншого гравця.", L"The game follows the story. Lost? /come in the chat takes you to another player."));
        return;
    }
    Title(T(L"Виберіть, куди перенестися.", L"Choose where to go."), T(L"Меню закриється, і гра почне завантажувати місце. Те саме робить /go у чаті.", L"The menu closes and the game loads the place. /go in the chat does the same."));
    float x = 56;
    x += Button(g_placeDoor ? T(L"Куди: до входу", L"Where: to the door") : T(L"Куди: всередину", L"Where: inside"), x, 236, 0, 44, kButtonGrey, Do, kPlaceDoor) + 12;
    if (NetAmAdmin()) Button(g_placeAll ? T(L"Хто: усі гравці", L"Who: everybody") : T(L"Хто: лише я", L"Who: only me"), x, 236, 0, 44, kButtonGrey, Do, kPlaceAll);
    constexpr int columns = 4;
    constexpr float w = 283, gap = 12;
    const int rows = (net::kPlacesOpen + columns - 1) / columns;
    float step = (634.f - 296.f) / (float)rows;
    if (step > 54) step = 54;
    for (int number = 1, i = 0; number <= net::kPlaces; ++number) {
        if (!net::PlaceOk((u32)number)) continue;
        const net::Place& p = net::PlaceOf((u32)number);
        Button(T(p.uk, p.en), 56 + (w + gap) * (float)(i % columns), 296 + step * (float)(i / columns), w, step - 8, kButtonGrey, PlaceHit, number, true, 16);
        ++i;
    }
}

void Races() {
    const int mode = NetMode();
    const bool story = mode >= kNetHost && (NetStoryOn() || (mode == kNetHost && NetStoryWanted()));
    const bool admin = mode >= kNetHost && NetAmAdmin();
    NetRaceNow race;
    const bool on = mode >= kNetHost && NetRace(&race) && race.v.phase != net::kRaceOver;
    Title(on ? T(L"Перегони тривають.", L"A race is on.") : T(L"Перегони для всіх на сервері.", L"A race for everybody on the server."),
          story  ? T(L"У спільній історії перегонів немає.", L"The shared story has no races.")
          : mode < kNetHost ? T(L"Спершу створіть сервер у лобі або підключіться до чужого.", L"Start a server in the lobby or join one first.")
          : !admin ? T(L"Запускає їх господар сервера або адміністратор.", L"The server's player or an administrator starts them.")
                   : T(L"Виберіть трасу. Час рахує сервер, лічильник і місця видно на екрані.", L"Choose a circuit. The server keeps the time; the clock and the places are on the screen."));
    const wchar_t* const names[net::kCourses] = {T(L"Траса 1", L"Circuit 1"), T(L"Траса 2", L"Circuit 2"), T(L"Траса 3", L"Circuit 3")};
    const bool can = admin && !story;
    for (int i = 0; i < net::kCourses; ++i) {
        const float x = 56 + (float)i * 395.f, y = 260, w = 378, h = 160;
        const bool focus = HitAdd(x, y, w, h, RaceHit, i + 1);
        FillRect(x, y, w, h, focus ? kLight : kTile);
        wchar_t number[4];
        wsprintfW(number, L"%d", i + 1);
        TextMid(number, x + 20, y + 48, focus ? kInk : can ? kText : kFaint, 72, kHeavy);
        TextMid(names[i], x + 20, y + 124, focus ? kInk : can ? kText : kFaint, 32, kTitle);
    }
    if (on && can) Button(T(L"Зупинити перегони", L"Stop the race"), 56, 444, 0, 44, kButtonRed, Do, kRaceStop);
}

void Tests() {
    const int mode = NetMode();
    const bool off = mode == kNetOff, bot = off || (mode == kNetHost && !NetPeerHeard()), hooks = NetStoryHooks();
    Title(T(L"Перевірити мультиплеєр без друга.", L"Try the multiplayer without a friend."),
          bot ? T(L"Бот це окрема програма на цьому ж комп'ютері: вона підключається до гри так, як підключився б інший гравець.", L"The bot is a program on this computer: it joins the game the way another player would.")
              : T(L"Зараз ви в сесії. Щоб запустити тест, вийдіть із неї в лобі.", L"You are in a session. Leave it in the lobby to start a test."));
    struct Test { const wchar_t* name; const wchar_t* what; int action; bool show, can; };
    const Test tests[7] = {
        {T(L"Бот-двійник", L"Bot: your double"), T(L"Ходить поруч і повторює ваші рухи", L"Walks beside you and repeats your moves"), kBotWalk, true, bot},
        {T(L"Бот у машині", L"Bot in a car"), T(L"Їздить колом навколо вас", L"Drives a circle around you"), kBotCar, true, bot},
        {T(L"Два боти", L"Two bots"), T(L"На сервері стає троє гравців", L"Three players on the server"), kBotTwo, true, bot},
        {T(L"Бот-сервер", L"Bot server"), T(L"Ви в нього в гостях: година 22:00 і його погода", L"You are the guest: 22:00 and its weather"), kBotHost, true, off},
        {T(L"Друге вікно гри", L"Second game window"), T(L"Тут ґеймпад, там клавіатура: спільна історія вдвох", L"The pad here, the keyboard there: the shared story for two"), kTwo, g_twoRole == 0 && hooks, true},
        {T(L"Бот-сервер історії", L"Bot server: story"), T(L"Спільна історія, у якій господар бот", L"The shared story with the bot as its server"), kBotStory, hooks, off},
        {T(L"Тест наодинці", L"Test for one"), T(L"Друга фігура повторює вас із запізненням", L"The second figure repeats you a moment later"), kMirror, g_cfg.netTest != 0, off},
    };
    int n = 0;
    for (const Test& t : tests) {
        if (!t.show) continue;
        const float x = 56 + (float)(n % 3) * 395.f, y = 256 + (float)(n / 3) * 122.f, w = 378, h = 110;
        const bool focus = HitAdd(x, y, w, h, Do, t.action);
        FillRect(x, y, w, h, focus ? kLight : kTile);
        DrawFitted(t.name, x + 20, MidY(y + 40, 30), focus ? kInk : t.can ? kText : kFaint, 30, w - 40, kTitle);
        DrawLines(t.what, x + 20, y + 60, focus ? kInkMuted : kMuted, 15, 20, w - 40, 2, true);
        ++n;
    }
    if (g_error[0] && GetTickCount() - g_errorAt < 6000) DrawFitted(g_error, 56, 624, kError, 16, 1160);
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

void NetPageLeave() { if (g_focus >= 0) Focus(-1); }

void NetPage(int tab, int context) {
    const DWORD now = GetTickCount();
    g_drawnAt = now;
    if (!g_filled) {
        g_filled = true;
        lstrcpynW(g_address, NetRecent(0), 24);
        g_lenAddress = lstrlenW(g_address);
        g_lenNick = lstrlenW(g_cfg.netNick);
        g_lenName = lstrlenW(g_cfg.netServerName);
    }
    if (g_focus >= 0 && (tab == kNetTabServers) != (g_focus == 2)) Focus(-1);  // the field of another tab
    if (g_focus >= 0) {  // the field that has the keyboard
        wchar_t* text = g_focus == 0 ? g_cfg.netNick : g_focus == 1 ? g_cfg.netServerName : g_address;
        int* length = g_focus == 0 ? &g_lenNick : g_focus == 1 ? &g_lenName : &g_lenAddress;
        const int key = NetTypeInto(text, length, g_focus == 0 ? 15 : g_focus == 1 ? 23 : 21, g_prev);
        if (key) {
            const int was = g_focus;
            g_hold = true;
            if (key == 3 && was < 2) Focus(1 - was);
            else if (key == 1 && was == 2) Join(g_address);
            else Focus(-1);
        }
    }
    if (tab == kNetTabServers && NetMode() != kNetHost && now - g_askedAt > 2500) {  // the list keeps itself fresh while it is shown
        g_askedAt = now;
        NetDiscover();
    }
    HitsBegin(context, tab == kNetTabServers ? ScrollRows : nullptr);
    if (tab == kNetTabLobby) Lobby();
    else if (tab == kNetTabServers) Servers();
    else if (tab == kNetTabPlaces) Places();
    else if (tab == kNetTabRace) Races();
    else Tests();
}

}  // namespace ui
}  // namespace ufx
