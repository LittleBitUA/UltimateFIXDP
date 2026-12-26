// Multiplayer in the game's own main menu: one more entry on its second row (between Special and Exit, where the menu has a place
// for an entry it does not use), and a page of its own behind it: a server for the co-op story or for free play, the servers of the
// local network, an address, the player's name. Drawn with the game's letters, moved through with the game's buttons and sounds.
//
// The title is one function (642640) with a state number. The entry is cursor 3, which the menu skips; the page is state 2000h, a
// number no branch of it knows, so that the game's own fades carry the player there and back. A caller's game goes into the server's
// from here too (Launch): the writes are those of the menu's "new game" and of the game's own restart (642C38..642C7A).
//
// Every hook is a jump at the first instruction of a step; Hook() keeps the registers and either does that instruction and goes on,
// or leaves the function by one of its two common ways out.
//
// Read in the code of DP.exe 1.01b; The entry was seen in the game on 2026-12-24, the page behind it not yet.
#include "../base.h"
#include "../sites.h"

namespace ufx {
namespace {
#define THISCALL __attribute__((thiscall))

constexpr u32 kUpdateOut = 0x644A5A, kDrawOut = 0x646D2E;
constexpr u32 kAreaOff = 0x834FE0;
constexpr int kEntry = 3, kPageState = 0x2000;
constexpr u32 kSoundMove = 0x2C6, kSoundYes = 0x2C7, kSoundNo = 0x2C8;

int State() { return *(volatile int*)(uintptr_t)0x14736D4; }
void SetNext(int s) { *(volatile int*)(uintptr_t)0x14736D8 = s; }
int& Cursor() { return *(int*)(uintptr_t)0x14736DC; }
bool HasSave() { return *(volatile int*)(uintptr_t)0x147372C != 0; }
bool HasSpecial() { return (*(volatile u8*)(uintptr_t)0x138854F & 0x80) != 0; }
u8* Game() { return *(u8* volatile*)(uintptr_t)kGameManagerPtrVa; }

u8* Fade() { return *(u8**)(((u8*(__cdecl*)())(uintptr_t)0x427780)() + 4); }
int FadeState() { return *(volatile int*)(Fade() + 0x164); }
void StartFade(int type) { ((void(THISCALL*)(void*, int, float, int, int))(uintptr_t)0x449A00)(Fade(), type, 30.0f, 0, 1); }
bool Pressed(int mode, u32 mask) {
    void* pads = ((void*(__cdecl*)())(uintptr_t)0x404400)();
    return ((int(THISCALL*)(void*, int, int, u32))(uintptr_t)0x708910)(pads, *(volatile u8*)(uintptr_t)0xBD77B4, mode, mask) != 0;
}
void Sound(u32 id) { ((void(THISCALL*)(void*, u32, int))(uintptr_t)0x46BB30)(((void*(__cdecl*)())(uintptr_t)0x4183D0)(), id, 0); }
bool LoaderBusy() { return ((u8(THISCALL*)(void*))(uintptr_t)0x6B3030)(((void*(__cdecl*)())(uintptr_t)0x4051F0)()) != 0; }

// ---- the texts: the mod's own message records, rewritten when what they say changes
enum { kIdEntry = 0x4430, kIdHead, kIdLine1, kIdLine2, kIdRow0 };  // the rows follow (text_overlay.cpp has the same ids)
constexpr int kMaxRows = 10;
constexpr int kIdGame = kIdRow0 + kMaxRows;  // GameLine
wchar_t g_said[kIdGame - kIdEntry + 1][100];

bool Put(int id, const wchar_t* text) {
    char utf[400];
    wchar_t clean[100];
    int n = 0;
    for (const wchar_t* p = text; *p && n < 78; ++p)  // a line of the game holds 80 letters; { } are marks of the text tools
        clean[n++] = *p < 32 || *p == L'{' || *p == L'}' ? L' ' : *p;
    clean[n] = 0;
    if (!WideCharToMultiByte(CP_UTF8, 0, clean, -1, utf, sizeof utf, nullptr, nullptr)) return false;
    return LabSetText((u32)id, utf);
}
void Say(int id, const wchar_t* uk, const wchar_t* en) {
    static u32 copy = 0;
    if (copy != LabTextsCopy()) {  // the game has read its texts again: these are blank there
        copy = LabTextsCopy();
        for (auto& s : g_said) s[0] = 0;
    }
    wchar_t* said = g_said[id - kIdEntry];
    const wchar_t* want = g_cfg.language == 1 ? en : uk;
    if (!lstrcmpW(said, want)) return;
    lstrcpynW(said, want, 100);
    if (Put(id, want) || Put(id, en)) return;
    wchar_t plain[100];  // a name in letters the game has no cells for
    int n = 0;
    for (; en[n] && n < 99; ++n) plain[n] = en[n] < 127 ? en[n] : L'?';
    plain[n] = 0;
    Put(id, plain);
}

void Draw(float x, float y, int flags, const float* colour, u32 id, int lines, float scale) {
    u8* m = ((u8*(__cdecl*)())(uintptr_t)0x40A3A0)();
    ((int(THISCALL*)(void*, float, float, int, const float*, u32, int, int, int, float, int))(uintptr_t)0x45C9F0)(m, x, y, flags, colour, id, 1, 0, lines, scale, -1);
}
void Field(int halves) { *(short*)(((u8*(__cdecl*)())(uintptr_t)0x40A3A0)() + 0x6C) = (short)halves; }
constexpr float kRed[4] = {0.640625f, 0, 0, 1}, kGrey[4] = {0.45f, 0.45f, 0.45f, 1};
float Pulse() {  // the menu's own: a chosen entry breathes
    int k = *(volatile int*)(uintptr_t)0x1474CDC % 60 - 30;
    if (k < 0) k = -k;
    return 1.0f + (float)k * 0.2f / 30.0f;
}

// ---- the page
enum Act { kNone, kCopySave, kHostStory, kHostFree, kJoin, kAddress, kName, kLeave, kMenu, kReturn };
struct Row { Act act; int k; };
Row g_rows[kMaxRows];
int g_rowCount = 0, g_at = 0, g_typing = 0;  // 1 the address, 2 the name
bool g_settle = false;  // the key that ended the typing is still down
bool g_prev[256];
wchar_t g_address[24], g_servers[4][24], g_error[100], g_errorEn[100];
int g_length = 0;
DWORD g_asked = 0;
bool g_ready = false, g_shown = false;

void Add(Act act, const wchar_t* uk, const wchar_t* en, int k = 0) {
    if (g_rowCount >= kMaxRows) return;
    Say(kIdRow0 + g_rowCount, uk, en);
    g_rows[g_rowCount++] = {act, k};
}
void Fail(const wchar_t* uk, const wchar_t* en) {
    lstrcpynW(g_error, uk, 100);
    lstrcpynW(g_errorEn, en, 100);
}

void Build() {
    const Act was = g_rowCount ? g_rows[g_at].act : kNone;
    const int wasK = g_rowCount ? g_rows[g_at].k : 0;
    wchar_t uk[200], en[200], names[80] = L"";
    g_rowCount = 0;
    const int mode = NetMode();
    const wchar_t *l1 = L" ", *l1e = L" ", *l2 = L" ", *l2e = L" ";
    if (mode == kNetOff) {
        if (GetTickCount() - g_asked > 2500) {
            g_asked = GetTickCount();
            NetDiscover();
        }
        if (NetStoryHooks()) Add(kHostStory, L"Створити сервер: пройти гру разом", L"Create a server: play the story together");
        Add(kHostFree, L"Створити сервер: вільна гра", L"Create a server: free play");
        NetServer found[4];
        const int n = NetServers(found, 4);
        for (int i = 0; i < n; ++i) {
            const u32 ip = found[i].ip;
            wsprintfW(g_servers[i], L"%u.%u.%u.%u:%d", ip & 255, (ip >> 8) & 255, (ip >> 16) & 255, ip >> 24, found[i].port);
            wsprintfW(uk, L"Приєднатися: %s, гравець %s (%d з 4)", found[i].name, found[i].nick, found[i].players);
            wsprintfW(en, L"Join: %s, player %s (%d of 4)", found[i].name, found[i].nick, found[i].players);
            Add(kJoin, uk, en, i);
        }
        const wchar_t* caret = (GetTickCount() / 500) & 1 ? L"_" : L" ";
        wsprintfW(uk, L"Адреса сервера: %s%s", g_address[0] || g_typing == 1 ? g_address : L"ввести", g_typing == 1 ? caret : L"");
        wsprintfW(en, L"Server address: %s%s", g_address[0] || g_typing == 1 ? g_address : L"type it", g_typing == 1 ? caret : L"");
        Add(kAddress, uk, en);
        wsprintfW(uk, L"Ваше ім'я: %s%s", g_cfg.netNick, g_typing == 2 ? caret : L"");
        wsprintfW(en, L"Your name: %s%s", g_cfg.netNick, g_typing == 2 ? caret : L"");
        Add(kName, uk, en);
        l1 = L"Експериментальна функція. До чотирьох гравців.";
        l1e = L"An experiment. Up to four players.";
        if (g_error[0]) l2 = g_error, l2e = g_errorEn;
        else if (g_typing) l2 = L"Enter: готово, Esc: скасувати", l2e = L"Enter: done, Esc: cancel";
        else if (!n) l2 = L"У вашій мережі серверів поки не знайдено", l2e = L"No servers found in your network yet";
        Say(kIdLine1, l1, l1e);
        Say(kIdLine2, l2, l2e);
    } else if (mode == kNetHost) {
        Add(kMenu, L"До головного меню", L"To the main menu");
        const bool first = NetStoryWanted() && !SaveCoopThere();
        if (first) Add(kCopySave, L"Продовжити разом із мого збереження", L"Go on together from my own save");
        Add(kLeave, L"Зупинити сервер", L"Stop the server");
        const int n = NetNames(names, 80);
        if (n) {
            wsprintfW(uk, L"Підключилися: %s", names);
            wsprintfW(en, L"Connected: %s", names);
        } else {
            wchar_t own[100] = L"";
            NetOwnAddresses(own, 60);
            wsprintfW(uk, L"Чекаємо на гравців. Ваша адреса: %s", own[0] ? own : L"?");
            wsprintfW(en, L"Waiting for players. Your address: %s", own[0] ? own : L"?");
        }
        Say(kIdLine1, uk, en);
        if (g_error[0]) Say(kIdLine2, g_error, g_errorEn);
        else if (first) Say(kIdLine2, L"У кооперативу своє збереження, його ще немає. Ваше лишиться як є", L"Co-op has a save of its own, not there yet. Yours stays as it is");
        else if (NetStoryWanted()) Say(kIdLine2, L"Почніть нову гру або завантажте збереження кооперативу", L"Start a new game or load the co-op save");
        else Say(kIdLine2, L"Вільна гра: кожен запускає свою гру", L"Free play: everybody starts a game of their own");
    } else {
        const bool heard = NetPeerHeard(), story = heard && NetStoryOn();
        if (story && NetStoryAway()) Add(kReturn, L"Повернутися у спільну гру", L"Back into the shared game");
        if (heard && !story) Add(kMenu, L"До головного меню", L"To the main menu");
        Add(kLeave, L"Відключитися", L"Disconnect");
        if (heard) {
            NetNames(names, 80);
            wsprintfW(uk, L"Ви у грі з: %s", names);
            wsprintfW(en, L"You play with: %s", names);
        } else {
            lstrcpyW(uk, L"Підключення...");
            lstrcpyW(en, L"Connecting...");
        }
        Say(kIdLine1, uk, en);
        if (story && NetStoryAway()) Say(kIdLine2, L"Спільна гра триває", L"The shared game goes on");
        else if (story) Say(kIdLine2, L"Щойно сервер почне або завантажить гру, ви опинитеся у ній", L"As soon as the server starts or loads a game, you are in it");
        else Say(kIdLine2, heard ? L"Вільна гра: почніть або завантажте свою гру" : L" ", heard ? L"Free play: start or load a game of your own" : L" ");
    }
    if (mode != kNetOff && !g_rowCount) Add(kMenu, L"До головного меню", L"To the main menu");
    if (mode == kNetOff) Add(kMenu, L"Назад", L"Back");
    int at = -1;  // the list grew or shrank: the choice stays with its row
    for (int i = 0; i < g_rowCount; ++i)
        if (g_rows[i].act == was && g_rows[i].k == wasK) at = i;
    g_at = at >= 0 ? at : 0;
}

void LeavePage() {
    StartFade(3);
    SetNext(2);
}
void Type(int what) {
    g_typing = what;
    g_error[0] = 0;
    g_length = lstrlenW(what == 1 ? g_address : g_cfg.netNick);
    for (int vk = 0; vk < 256; ++vk) g_prev[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
}
void Join(const wchar_t* address) {
    if (!NetJoin(address)) Fail(L"Це не адреса. Приклад: 10.0.0.2 або 10.0.0.2:47900", L"Not an address. Example: 10.0.0.2 or 10.0.0.2:47900");
}

void Choose(const Row& r) {
    g_error[0] = 0;
    switch (r.act) {
        case kHostStory:
        case kHostFree:
            if (!NetHostStart(r.act == kHostStory)) Fail(L"Порт зайнятий іншою програмою", L"The port is taken by another program");
            break;
        case kCopySave:
            if (!SaveCoopFromOwn()) Fail(L"Вашого збереження не знайдено", L"Your own save was not found");
            break;
        case kJoin: Join(g_servers[r.k]); break;
        case kAddress: Type(1); break;
        case kName: Type(2); break;
        case kLeave: NetLeave(); break;
        case kReturn: NetStoryBack(); break;
        case kMenu: LeavePage(); break;
        default: break;
    }
}

void PageUpdate() {
    if (!g_address[0] && !g_typing) lstrcpynW(g_address, NetRecent(0), 24);
    if (g_typing && GetForegroundWindow() != GameWindowHandle()) {  // what is typed now is meant for another window
        for (int vk = 0; vk < 256; ++vk) g_prev[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
        return;
    }
    if (g_typing) {
        const int key = NetTypeInto(g_typing == 1 ? g_address : g_cfg.netNick, &g_length, g_typing == 1 ? 21 : 15, g_prev);
        const int what = g_typing;
        if (key) {
            g_typing = 0;
            g_settle = true;
            if (what == 2) {
                if (!g_cfg.netNick[0]) lstrcpyW(g_cfg.netNick, L"York");
                WritePrivateProfileStringW(L"Coop", L"NetNick", g_cfg.netNick, g_paths.iniFile);
            } else if (key == 1 && g_address[0]) {
                Join(g_address);
            }
        }
        Build();
        return;
    }
    Build();
    if (FadeState() != 2) return;
    if (g_settle) {  // the menu must not take the Enter that ended the name
        if ((GetAsyncKeyState(VK_RETURN) | GetAsyncKeyState(VK_ESCAPE) | GetAsyncKeyState(VK_TAB)) & 0x8000) return;
        g_settle = false;
        Pressed(1, *(volatile u32*)(uintptr_t)0xA00218);
        return;
    }
    if (Pressed(1, *(volatile u32*)(uintptr_t)0xA0021C)) {
        Sound(kSoundNo);
        LeavePage();
    } else if (Pressed(1, *(volatile u32*)(uintptr_t)0xA00218)) {
        Sound(kSoundYes);
        Choose(g_rows[g_at]);
    } else if (Pressed(2, 0x10004)) {
        Sound(kSoundMove);
        g_at = (g_at + g_rowCount - 1) % g_rowCount;
    } else if (Pressed(2, 0x20008)) {
        Sound(kSoundMove);
        g_at = (g_at + 1) % g_rowCount;
    }
}

void PageDraw() {
    ((void(__cdecl*)())(uintptr_t)0x641B00)();
    if (!g_rowCount) return;
    const float middle = 640;
    Draw(middle, 150, 2, nullptr, kIdHead, 1, 1.0f);
    for (int i = 0; i < g_rowCount; ++i) {
        const bool on = i == g_at;
        const float s = on ? 1.0f + (Pulse() - 1.0f) * 0.4f : 1.0f;  // the lines are long: they breathe less
        Draw(middle, 216 + 38.0f * (float)i - (s - 1.0f) * 16.0f, 2, on ? kRed : nullptr, (u32)(kIdRow0 + i), 1, s);
    }
    Draw(middle, 592, 2, kGrey, kIdLine1, 1, 0.85f);
    Draw(middle, 626, 2, nullptr, kIdLine2, 1, 0.85f);
}

// ---- a caller's game goes into the server's. `kind`: 1 = a new game, 2 = the server's (its state is put in on the way, LoadHook)
void Launch(int kind) {
    volatile u16* how = (volatile u16*)(Game() + kAreaOff + 0x2C);
    *how = (u16)(kind == 1 ? *how & ~6u : (*how & ~2u) | 4u);
    *(volatile u8*)(uintptr_t)0xBE5EEC = 0;
    *(volatile int*)(uintptr_t)0x147372C = 0;  // (the last step would wait for the load screen, which was never opened)
    *(volatile int*)(uintptr_t)0x148C944 = 0;
    g_typing = 0;
    NetStoryGoing(kind == 2);
}

bool ReadyToLaunch(int state) {
    return (state == 2 || state == kPageState) && FadeState() == 2 && *(volatile u32*)(uintptr_t)0xBE5AD0 == 0 && *(volatile u32*)(uintptr_t)0x1474CE8 == 0 && !LoaderBusy();
}

// ---- what the server's player does in his menu is seen by those who wait at theirs
struct Watch { int state, cursor, sub; };
int g_watchPast = 0;  // the player waved this screen away (Back); it comes again with the next one
bool Watching(Watch* w) {
    if (g_typing || !NetTitleOfServer(&w->state, &w->cursor, &w->sub) || NetStoryAway()) return false;
    const int s = w->state;
    if (s != 0x5A && s != 3 && s != 5 && s != 6) {
        g_watchPast = 0;
        return false;
    }
    return g_watchPast != s;
}
void WatchUpdate(const Watch& w) {
    static const wchar_t* const kHardUk[3] = {L"Легко", L"Нормально", L"Складно"};
    static const wchar_t* const kHardEn[3] = {L"Easy", L"Normal", L"Hard"};
    wchar_t uk[100], en[100];
    const wchar_t* who = NetNickOf(0);
    const wchar_t *does = L"починає нову гру", *doesEn = L"starts a new game";
    if (w.state == 6 && w.cursor == 1) does = L"обирає збереження", doesEn = L"chooses a save";
    else if (w.state == 0x5A) does = L"починає нову гру замість збереженої", doesEn = L"starts a new game over the saved one";
    else if (w.state == 3) does = L"обирає складність", doesEn = L"chooses the difficulty";
    else if (w.state == 5) does = L"підтверджує складність", doesEn = L"confirms the difficulty";
    wsprintfW(uk, L"%s %s", who, does);
    wsprintfW(en, L"%s %s", who, doesEn);
    Say(kIdLine1, uk, en);
    Say(kIdLine2, L"Ви підете у гру разом", L"You go into the game together");
    if (w.state == 3 || w.state == 5)
        for (int i = 0; i < 3; ++i) Say(kIdRow0 + i, kHardUk[i], kHardEn[i]);
    if (FadeState() == 2 && Pressed(1, *(volatile u32*)(uintptr_t)0xA0021C)) {
        Sound(kSoundNo);
        g_watchPast = w.state;
    }
}
void WatchDraw(const Watch& w) {
    ((void(__cdecl*)())(uintptr_t)0x641B00)();
    Draw(640, 150, 2, nullptr, kIdHead, 1, 1.0f);
    Draw(640, 250, 2, nullptr, kIdLine1, 1, 1.0f);
    if ((w.state == 3 || w.state == 5) && w.sub >= 0 && w.sub < 3)
        for (int i = 0; i < 3; ++i) Draw(640, 330 + 44.0f * (float)i, 2, i == w.sub ? kRed : kGrey, (u32)(kIdRow0 + i), 1, 1.0f);
    Draw(640, 592, 2, kGrey, kIdLine2, 1, 0.85f);
}
void FollowCursor() {  // the server's player moves in the same main menu: the choice here goes with his
    static int last = -1;
    Watch w;
    if (!NetTitleOfServer(&w.state, &w.cursor, &w.sub) || w.state != 2) {
        last = -1;
        return;
    }
    if (w.cursor == last) return;
    last = w.cursor;
    if (w.cursor > 5 || (w.cursor == 1 && !HasSave()) || (w.cursor == 4 && !HasSpecial()) || (w.cursor == kEntry && !g_shown)) return;
    Cursor() = w.cursor;
}

u32 __cdecl OnUpdate() {
    const int state = State();
    if (state) NetTitleTell(state, Cursor(), *(volatile int*)(uintptr_t)0x14736E0);
    if (state == 0) {  // after a restart that brought this game out of its own story
        volatile u32* restart = (volatile u32*)(uintptr_t)0xBE1EB8;
        const int kind = NetStoryTitle(false);
        if (*restart == 1 && NetStoryLeft() && FadeState() == 7) {
            if (!kind) {
                Log("story: the shared game is gone before this one could go in; the title goes on as ever");
                *restart = 0;
                return 0;
            }
            Launch(kind);
            *restart = kind == 2 ? 2u : 0u;  // while it is not 0 the title is not drawn; the field clears it, a new game does not
            *(volatile int*)(uintptr_t)0x14736D4 = 6;
            SetNext(6);
            StartFade(0);
            Log("story: from the restart straight into the %s game", kind == 1 ? "new" : "server's");
            return kUpdateOut;
        }
        return 0;
    }
    const bool idle = ReadyToLaunch(state);
    bool has = false;
    if (SaveTitleStep(idle, &has)) {
        *(volatile int*)(uintptr_t)0x147372C = has ? 1 : 0;
        if (Cursor() <= 1) Cursor() = has ? 1 : 0;
    }
    const int kind = NetStoryTitle(idle);
    if (idle && kind) {
        Launch(kind);
        StartFade(3);
        SetNext(6);
        Log("story: from the title into the %s game", kind == 1 ? "new" : "server's");
        return kUpdateOut;
    }
    Watch w;
    if ((state == 2 || state == kPageState) && g_ready && LabTextsIn() && Watching(&w)) {
        WatchUpdate(w);
        return kUpdateOut;
    }
    if (state == 2 && FadeState() == 2) FollowCursor();
    if (state != kPageState) return 0;
    PageUpdate();
    return kUpdateOut;
}
u32 __cdecl OnDraw() {
    Watch w;
    if ((State() == 2 || State() == kPageState) && g_ready && LabTextsIn() && Watching(&w)) {
        WatchDraw(w);
        return kDrawOut;
    }
    if (State() != kPageState) return 0;
    PageDraw();
    return kDrawOut;
}
bool Shown() { return g_ready && LabTextsIn(); }
u32 __cdecl OnConfirm() {  // the sound and the fade have begun
    const bool shared = NetMode() == kNetClient && NetStoryOn() && Cursor() <= 1;  // his own game would be no part of the shared one
    if (Cursor() != kEntry && !shared) return 0;
    g_error[0] = 0;
    SetNext(kPageState);
    *(volatile int*)(uintptr_t)0x148C944 = 0;
    return kUpdateOut;
}
u32 __cdecl OnUp() {
    if (!Shown()) return 0;
    int& c = Cursor();
    switch (c) {
        case 0: c = 5; break;
        case 1: c = 0; break;
        case 2: c = HasSave() ? 1 : 0; break;
        case kEntry: c = HasSpecial() ? 4 : 2; break;
        case 4: c = 2; break;
        default: c = kEntry; break;
    }
    return kUpdateOut;
}
u32 __cdecl OnDown() {
    if (!Shown()) return 0;
    int& c = Cursor();
    switch (c) {
        case 0: c = HasSave() ? 1 : 2; break;
        case 1: c = 2; break;
        case 2: c = HasSpecial() ? 4 : kEntry; break;
        case 4: c = kEntry; break;
        case kEntry: c = 5; break;
        default: c = 0; break;
    }
    return kUpdateOut;
}
u32 __cdecl OnRow() {
    if (!Shown()) return 0;
    if (!g_shown) {
        g_shown = true;
        Log("multiplayer: the main menu has the multiplayer's entry");
    }
    // A short word on purpose: the place between the two neighbours is some 210 wide, and "Кооператив" is 180 before it breathes
    // (seen in the game: it lay on "Вийти з гри").
    Say(kIdEntry, L"Онлайн", L"Online");
    Say(kIdHead, L"Гра з друзями", L"Play with friends");
    const bool on = Cursor() == kEntry;
    const float s = on ? Pulse() : 1.0f;
    Field(20);
    Draw(489 - (s - 1.0f) * 54.0f, 574 - (s - 1.0f) * 16.0f, 4, on ? kRed : nullptr, kIdEntry, 1, s);
    Field(20);
    return 0;
}

// pushad; call `fn`; its answer goes where popad takes EAX from; popad; 0 = the original instruction and on, else there.
bool Hook(const SiteDef& s, u32(__cdecl* fn)()) {
    u8* p = AllocStub(48);
    if (!p || !BytesMatch(s.va, s.bytes, s.len)) return false;
    const u32 at = (u32)(uintptr_t)p;
    int n = 0;
    p[n++] = 0x60;
    p[n++] = 0xE8;
    PutRel32(p + n, at + n + 4, (u32)(uintptr_t)fn);
    n += 4;
    static const u8 kBack[] = {0x89, 0x44, 0x24, 0x1C, 0x61, 0x85, 0xC0, 0x74, 0x02, 0xFF, 0xE0};
    for (const u8 b : kBack) p[n++] = b;
    for (int i = 0; i < s.len; ++i) p[n++] = s.bytes[i];
    p[n++] = 0xE9;
    PutRel32(p + n, at + n + 4, s.va + s.len);
    return PatchJump(s.va, s.bytes, s.len, p);
}

}  // namespace

bool NetTitleShown() { return g_shown; }

void InstallNetTitle() {
    if (!g_cfg.netStory) return;
    const struct { const SiteDef* site; u32(__cdecl* fn)(); } all[] = {
        {&kSiteTitleUpdate, OnUpdate}, {&kSiteTitleDraw, OnDraw}, {&kSiteTitleConfirm, OnConfirm}, {&kSiteTitleUp, OnUp}, {&kSiteTitleDown, OnDown}, {&kSiteTitleRow, OnRow}};
    for (const auto& h : all)
        if (!BytesMatch(h.site->va, h.site->bytes, h.site->len)) {
            Log("multiplayer: %s at %08X differs from DP.exe 1.01b, no entry in the main menu", h.site->name, h.site->va);
            return;
        }
    bool ok = true;
    for (const auto& h : all) ok = ok && Hook(*h.site, h.fn);
    g_ready = ok;
    Log("multiplayer: the main menu's page is %s", ok ? "ready" : "not ready, a hook could not be set");
}

// One line in the middle, in the letters of the game's own menus; only from inside the game's 2D drawing. False: its texts are not in.
bool GameLine(float y, const wchar_t* uk, const wchar_t* en, float scale) {
    if (!LabTextsIn()) return false;
    Say(kIdGame, uk, en);
    Draw(640, y, 2, nullptr, kIdGame, 1, scale);
    return true;
}

}  // namespace ufx
