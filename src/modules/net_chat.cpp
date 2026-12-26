// The chat of the net co-op, the friend's name over his figure and his mark on the pause map. Drawn with the mod's own font (so
// Ukrainian works), once per frame from the Present hook.
//
//   T          opens the line (while a session runs, in the game window, with the F10 menu closed)
//   Enter      sends, Esc closes, Backspace erases, Tab completes a command
//   Tab (held) the list of players: number, name, who is an administrator, what he does, ping, losses, how long he plays
//
//   /nick name the name the others see (kept in the ini as [Coop] NetNick)
//   /skin N    York's suit, 1..20 as the photo mode counts them; the others see it
//   /switch    York or the other hero, back and forth (not named: he is a spoiler); the others see it
//   /players   the list of players as lines of the chat
//   /tp who    York goes to a player (the same location only); alone: to the one the figure shows
//   /clear, /help
// and for the server's player and the administrators he names (net::Session decides, never this file):
//   /kick who, /ban who, /mute who, /unmute who, /lock, /unlock
//   /ff        the players can hurt each other, or no longer (net_fight.cpp)
//   /race 1, 2, 3, /race stop: the town's circuits for everybody (net_race.cpp)
//   /time 18:30, /time stop, /time go; /weather clear, cloudy, rain, game: for everybody in the session (net_world.cpp)
// for the server's player alone:
//   /admin who gives the right, a second time takes it back; /bans, /unban N
// `who` is the number of the list or the beginning of a name.
//
// While the line is open the game sees no keys (the hooks of ui/menu.cpp ask NetChatBlocksInput). Letters come from the key state
// through ToUnicodeEx with the layout of the game window, so the layout switch of Windows works.
#include "../base.h"
#include "../ui/ui.h"

namespace ufx {
bool WorldActive();
void CheatYorkTo(const float place[4]);

namespace {

constexpr int kLines = 12, kLineLen = 128, kInputMax = 80;
constexpr u32 kViewProjVa = 0x01481238;
constexpr u32 kOwnLine = 0xFFB8C0CC;  // the grey of what the chat itself says
struct Line { wchar_t text[kLineLen]; DWORD at; u32 colour; } g_lines[kLines];
int g_lineCount = 0;
wchar_t g_input[kInputMax + 1];
int g_inputLen = 0;
bool g_open = false, g_block = false;
bool g_prev[256];
// Where each other player's figure stands (combat_strafe.cpp says every update), for the name over it.
struct FigureMark {
    float pos[3];
    DWORD at;
    bool shown;
} g_figures[net::kMaxPlayers];
// The players on the pause map drawn this frame, by their numbers.
struct Mark {
    float v[4];
    DWORD at;
    wchar_t nick[16];
    bool edge;
} g_marks[net::kMaxPlayers];
// A place of the world on the screen (the mod's 1280 x 720 units); false when it is behind the camera or off the screen.
bool OnScreen(const float* pos, float up, float* x, float* y) {
    const float* m = (const float*)(uintptr_t)kViewProjVa;
    const float in[4] = {pos[0], pos[1] + up, pos[2], 1.f};
    float c[4];
    for (int j = 0; j < 4; ++j) c[j] = in[0] * m[j] + in[1] * m[4 + j] + in[2] * m[8 + j] + in[3] * m[12 + j];
    if (!(c[3] > 0.5f && c[3] < 4000.f)) return false;
    *x = (c[0] / c[3] * 0.5f + 0.5f) * 1280.f;
    *y = (-c[1] / c[3] * 0.5f + 0.5f) * 720.f;
    return *x > -100.f && *x < 1380.f && *y > 0.f && *y < 720.f;
}

enum CommandId { kCmdStart, kCmdNick, kCmdSkin, kCmdSwitch, kCmdPlayers, kCmdTp, kCmdGo, kCmdAll, kCmdHeal, kCmdClear, kCmdHelp, kCmdKick, kCmdBan, kCmdMute, kCmdUnmute, kCmdLock, kCmdUnlock, kCmdFire, kCmdTime, kCmdWeather, kCmdRace, kCmdAdmin, kCmdBans, kCmdUnban, kCmdCome };
// right: 0 everybody, 1 administrators, 2 the server's player
struct Command { int id; const wchar_t* name; bool argument; int right; const wchar_t* uk; const wchar_t* en; };
const Command kCommands[] = {
    {kCmdNick, L"/nick", true, 0, L"ім'я, яке бачать інші", L"the name the others see"},
    {kCmdSkin, L"/skin", true, 0, L"костюм Йорка, від 1 до 20", L"York's suit, 1 to 20"},
    {kCmdSwitch, L"/switch", false, 0, L"Йорк або інший герой (спойлер)", L"York or the other hero (spoiler)"},
    {kCmdPlayers, L"/players", false, 0, L"хто в грі та пінг (або утримуйте Tab)", L"who plays and the ping (or hold Tab)"},
    {kCmdTp, L"/tp", true, 0, L"перейти до гравця", L"go to a player"},
    {kCmdCome, L"/come", true, 0, L"спільна історія: опинитися біля гравця", L"the shared story: go to where a player is"},
    {kCmdStart, L"/start", false, 0, L"спільна історія: не чекати на інших, почати подію", L"the shared story: do not wait for the others, begin the event"},
    {kCmdGo, L"/go", true, 0, L"перейти до будівлі: номер, «5 двір» або список", L"go to a building: a number, \"5 out\" or the list"},
    {kCmdHeal, L"/heal", false, 0, L"відновити здоров'я (не під час бою)", L"full health (not in a fight)"},
    {kCmdClear, L"/clear", false, 0, L"очистити чат", L"empty the chat"},
    {kCmdHelp, L"/help", false, 0, L"список команд", L"the commands"},
    {kCmdKick, L"/kick", true, 1, L"вигнати гравця", L"put a player out"},
    {kCmdBan, L"/ban", true, 1, L"вигнати й більше не пускати", L"put a player out for good"},
    {kCmdMute, L"/mute", true, 1, L"вимкнути гравцеві чат", L"silence a player's chat"},
    {kCmdUnmute, L"/unmute", true, 1, L"повернути гравцеві чат", L"give the chat back"},
    {kCmdLock, L"/lock", false, 1, L"не пускати нових гравців", L"let no new players in"},
    {kCmdUnlock, L"/unlock", false, 1, L"знову пускати нових", L"let new players in again"},
    {kCmdFire, L"/ff", false, 1, L"вогонь по своїх: увімкнути або вимкнути", L"friendly fire: on or off"},
    {kCmdTime, L"/time", true, 1, L"час для всіх: 18:30, stop, go", L"everybody's time: 18:30, stop, go"},
    {kCmdWeather, L"/weather", true, 1, L"погода для всіх: ясно, хмарно, дощ, гра", L"everybody's weather: clear, cloudy, rain, game"},
    {kCmdAll, L"/all", true, 1, L"зібрати всіх у будівлі: номер зі списку /go", L"take everybody to a building of the /go list"},
    {kCmdRace, L"/race", true, 1, L"перегони: траса 1, 2, 3 або stop", L"a race: circuit 1, 2, 3 or stop"},
    {kCmdAdmin, L"/admin", true, 2, L"дати або забрати права", L"give or take the rights"},
    {kCmdBans, L"/bans", false, 2, L"кого заблоковано", L"who is banned"},
    {kCmdUnban, L"/unban", true, 2, L"зняти блокування за номером", L"lift a ban by its number"},
};
bool MayUse(const Command& c) { return c.right == 0 || (c.right == 1 ? NetAmAdmin() : NetMode() == kNetHost); }

bool En() { return g_cfg.language == 1; }
bool Down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
bool Front() {
    DWORD pid = 0;
    HWND w = GetForegroundWindow();
    return w && GetWindowThreadProcessId(w, &pid) && pid == GetCurrentProcessId();
}

void AddLine(const wchar_t* text, u32 colour = 0xFFFFFFFF) {
    if (g_lineCount == kLines) {
        for (int i = 1; i < kLines; ++i) g_lines[i - 1] = g_lines[i];
        --g_lineCount;
    }
    Line& l = g_lines[g_lineCount++];
    lstrcpynW(l.text, text, kLineLen);
    l.at = GetTickCount();
    l.colour = colour;
}

bool StartsWith(const wchar_t* text, const wchar_t* head) {
    for (; *head; ++text, ++head)
        if (*text != *head) return false;
    return true;
}

void Own(const wchar_t* uk, const wchar_t* en) { AddLine(En() ? en : uk, kOwnLine); }

// The player a command is about: the number of the list (1..4) or the beginning of a name, whatever the case. -1 = none, or
// several names begin that way.
int PlayerBy(const wchar_t* who, const NetPlayer* list, int count) {
    if (who[0] >= L'1' && who[0] <= L'9' && !who[1])
        for (int i = 0; i < count; ++i)
            if (list[i].number == who[0] - L'1') return i;
    const int length = lstrlenW(who);
    int found = -1, hits = 0;
    for (int i = 0; length && i < count; ++i) {
        if (lstrcmpiW(list[i].nick, who) == 0) return i;
        wchar_t begin[16];
        lstrcpynW(begin, list[i].nick, length + 1 < 16 ? length + 1 : 16);
        if (length < 16 && lstrcmpiW(begin, who) == 0) {
            found = i;
            ++hits;
        }
    }
    return hits == 1 ? found : -1;
}

// York walks: a suit or another place while he sits in a car is asking for trouble.
bool OnFoot() {
    const u32 york = PlayerObjectNow();
    if (!york) return false;
    const u32 state = *(volatile u32*)(uintptr_t)(york + 0x654);
    return state != 0x87 && state != 0x88 && state != 0x38;
}

bool Word(const wchar_t* a, const wchar_t* b) { return lstrcmpiW(a, b) == 0; }
// "18:30", "18.30", "18", "stop", "go": the minute of the day, net::kTimeStop, net::kTimeGo; -1 = none of them.
int MinuteOf(const wchar_t* a) {
    if (Word(a, L"stop") || Word(a, L"стоп")) return (int)net::kTimeStop;
    if (Word(a, L"go") || Word(a, L"далі")) return (int)net::kTimeGo;
    int part[2] = {0, 0}, digits[2] = {0, 0}, at = 0;
    for (; *a; ++a) {
        if (*a >= L'0' && *a <= L'9' && digits[at] < 2) {
            part[at] = part[at] * 10 + (*a - L'0');
            ++digits[at];
        } else if ((*a == L':' || *a == L'.') && !at) {
            at = 1;
        } else {
            return -1;
        }
    }
    if (!digits[0] || (at && digits[1] != 2) || part[0] > 23 || part[1] > 59) return -1;
    return part[0] * 60 + part[1];
}

void Run(int id, const wchar_t* arg) {
    wchar_t line[kLineLen];
    NetPlayer list[net::kMaxPlayers];
    const int count = NetPlayers(list, net::kMaxPlayers);
    int number = 0;
    for (const wchar_t* c = arg; *c >= L'0' && *c <= L'9' && number < 1000; ++c) number = number * 10 + (*c - L'0');
    if (NetStoryOn() && (id == kCmdGo || id == kCmdAll || id == kCmdSwitch || id == kCmdRace)) {
        Own(L"* у спільному проходженні це вимкнено; /come гравець веде до нього", L"* not in the shared story; /come player goes to a player");
        return;
    }
    switch (id) {
    case kCmdCome: {
        int n = -1;
        const int i = *arg ? PlayerBy(arg, list, count) : -1;
        if (i >= 0 && !list[i].me) n = list[i].number;
        for (int k = 0; !*arg && n < 0 && k < count; ++k)
            if (!list[k].me) n = list[k].number;  // (no name: the first of the others)
        if (!NetStoryLive()) Own(L"* /come діє лише у спільному проходженні", L"* /come works only in the shared story");
        else if (n < 0) Own(L"* немає такого гравця: номери є в списку на Tab", L"* no such player: the numbers are in the Tab list");
        else if (!OnFoot()) Own(L"* спершу вийдіть із машини", L"* get out of the car first");
        else if (!NetStoryCome(n)) Own(L"* зараз не можна: триває подія або гравця не чути", L"* not now: an event runs, or the player is not heard");
        break;
    }
    case kCmdStart:
        if (!NetStoryLive()) Own(L"* /start діє лише у спільному проходженні", L"* /start works only in the shared story");
        else if (!NetStoryStart()) Own(L"* зараз жодна подія не чекає", L"* no event waits now");
        break;
    case kCmdNick: {
        if (!*arg) {
            wsprintfW(line, En() ? L"* your name is %s; /nick name changes it" : L"* ваше ім'я %s; /nick ім'я змінює його", g_cfg.netNick);
        } else {
            wchar_t clean[16];
            if (net::CleanCopy((uint16_t*)clean, (const uint16_t*)arg, 16)) lstrcpyW(g_cfg.netNick, clean);  // as the others will see it
            WritePrivateProfileStringW(L"Coop", L"NetNick", g_cfg.netNick, g_paths.iniFile);
            wsprintfW(line, En() ? L"* your name is now %s" : L"* тепер ваше ім'я %s", g_cfg.netNick);
        }
        AddLine(line, kOwnLine);
        break;
    }
    case kCmdSkin: {
        static DWORD wornAt = 0;
        if (number < 1 || number > 20) Own(L"* /skin і номер костюма від 1 до 20 (2 і 12 потребують доповнення)", L"* /skin and a suit from 1 to 20 (2 and 12 need the add-on)");
        else if (!OnFoot()) Own(L"* спершу вийдіть із машини", L"* get out of the car first");
        else if (wornAt && GetTickCount() - wornAt < 2000) Own(L"* зачекайте дві секунди", L"* wait two seconds");
        else if (ui::WearSuit(number)) {
            wornAt = StampNow();
            wsprintfW(line, En() ? L"* suit %d" : L"* костюм %d", number);
            AddLine(line, kOwnLine);
        }
        break;
    }
    case kCmdSwitch: {
        // (the others' games take a new figure once in five seconds)
        static DWORD switchedAt = 0;
        if (!OnFoot() || !WorldActive()) Own(L"* лише у вільній грі, пішки", L"* only in free play, on foot");
        else if (switchedAt && GetTickCount() - switchedAt < 6000) Own(L"* зачекайте кілька секунд", L"* wait a few seconds");
        else {
            const int who = ui::SwitchHero();
            if (who < 0) {
                Own(L"* попередня зміна ще триває", L"* the last change is still being made");
                break;
            }
            switchedAt = StampNow();
            NetSaveMoved("the hero is changed");
            if (who) {
                Own(L"* інший герой; ще раз /switch поверне Йорка", L"* the other hero; /switch again brings York back");
            }
            else Own(L"* знову Йорк", L"* York again");
        }
        break;
    }
    case kCmdPlayers:
        for (int i = 0; i < count; ++i) {
            wchar_t ping[24] = L"";
            if (list[i].ping >= 0) wsprintfW(ping, En() ? L", ping %d ms" : L", пінг %d мс", list[i].ping);
            wsprintfW(line, L"* %d. %s%s%s", list[i].number + 1, list[i].nick, list[i].admin ? (En() ? L" (administrator)" : L" (адміністратор)") : L"", ping);
            AddLine(line, kOwnLine);
        }
        break;
    case kCmdTp: {
        int n = -1;
        if (*arg) {
            const int i = PlayerBy(arg, list, count);
            if (i < 0) {
                Own(L"* немає такого гравця: номери є в списку на Tab", L"* no such player: the numbers are in the Tab list");
                break;
            }
            n = list[i].me ? -1 : list[i].number;
        } else {
            n = NetFigureWho();
        }
        float place[4];
        if (!OnFoot()) {
            Own(L"* спершу вийдіть із машини", L"* get out of the car first");
        } else if (n >= 0 && WorldActive() && NetPlaceOf(n, place)) {
            place[0] += 8.f;
            place[1] += 1.f;
            CheatYorkTo(place);
            wsprintfW(line, En() ? L"* York goes to %s" : L"* Йорк переходить до гравця %s", NetNickOf(n));
            AddLine(line, kOwnLine);
        } else {
            Own(L"* гравця не чути або він в іншій локації", L"* the player is not heard or is in another location");
        }
        break;
    }
    case kCmdGo:
    case kCmdAll: {
        const wchar_t* word = arg;
        while (*word >= L'0' && *word <= L'9') ++word;
        while (*word == L' ') ++word;
        const bool outside = Word(word, L"out") || Word(word, L"двір") || Word(word, L"надвір");
        const u32 value = (u32)number + (outside ? net::kOutside : 0u);
        if (number < 1 || number > net::kPlaces || !net::PlaceOk((u32)number) || (*word && !outside)) {
            g_lineCount = 0;  // (the list and what is said about it take the whole chat)
            int first = 0;  // (two in a line)
            for (int i = 1; i <= net::kPlaces; ++i) {
                if (!net::PlaceOk((u32)i)) continue;
                if (!first) {
                    first = i;
                    continue;
                }
                const net::Place &a = net::PlaceOf((u32)first), &b = net::PlaceOf((u32)i);
                wsprintfW(line, L"* %d. %s;  %d. %s", first, En() ? a.en : a.uk, i, En() ? b.en : b.uk);
                AddLine(line, kOwnLine);
                first = 0;
            }
            if (first) {
                wsprintfW(line, L"* %d. %s", first, En() ? net::PlaceOf((u32)first).en : net::PlaceOf((u32)first).uk);
                AddLine(line, kOwnLine);
            }
            if (id == kCmdAll) Own(L"* /all 2 збирає всіх у готелі, /all 2 двір перед входом", L"* /all 2 takes everybody to the hotel, /all 2 out before its door");
            else Own(L"* /go 2 веде до готелю, /go 2 двір до його входу", L"* /go 2 goes to the hotel, /go 2 out to its door");
        } else if (id == kCmdAll) {
            NetAct(net::kActGather, 0, value);
        } else {
            wchar_t name[64];
            NetPlaceText(name, (int)value);
            wsprintfW(line, En() ? L"* You go to %s" : L"* Перехід: %s", name);
            AddLine(line, kOwnLine);
            NetGoPlace((int)value);
        }
        break;
    }
    case kCmdHeal:
        if (WorldActive()) NetHeal();
        else Own(L"* зараз не можна", L"* not now");
        break;
    case kCmdClear: g_lineCount = 0; break;
    case kCmdHelp:
        for (const Command& c : kCommands) {
            if (c.right || c.id == kCmdHelp || (c.id == kCmdClear && NetAmAdmin())) continue;  // (the chat holds twelve lines)
            wsprintfW(line, L"* %s  %s", c.name, En() ? c.en : c.uk);
            AddLine(line, kOwnLine);
        }
        if (NetAmAdmin()) {
            Own(L"* /kick, /ban, /mute, /unmute і гравець: ім'я або номер зі списку", L"* /kick, /ban, /mute, /unmute and a player: a name or a number of the list");
            Own(L"* /lock, /unlock  закрити й відкрити вхід", L"* /lock, /unlock  close and open the door");
            Own(L"* /ff  вогонь по своїх; /time 18:30, stop, go; /weather ясно, хмарно, дощ, гра", L"* /ff  friendly fire; /time 18:30, stop, go; /weather clear, cloudy, rain, game");
        }
        if (NetAmAdmin()) Own(L"* /all номер  зібрати всіх у будівлі; /race 1, 2, 3 або stop  перегони", L"* /all number  everybody to a building; /race 1, 2, 3 or stop  a race");
        if (NetMode() == kNetHost) Own(L"* /admin гравець  дати або забрати права; /bans, /unban номер", L"* /admin player  give or take the rights; /bans, /unban number");
        break;
    case kCmdLock:
    case kCmdUnlock: NetAct(id == kCmdLock ? net::kActLock : net::kActUnlock, 0); break;
    case kCmdFire: NetAct(NetFire() ? net::kActFireOff : net::kActFireOn, 0); break;
    case kCmdTime: {
        const int minute = MinuteOf(arg);
        if (minute < 0) Own(L"* /time 18:30, /time stop або /time go; раніший час настане вже наступного дня", L"* /time 18:30, /time stop or /time go; an earlier time is the next day's");
        else NetAct(net::kActTime, 0, (u32)minute);
        break;
    }
    case kCmdWeather: {
        const int w = Word(arg, L"clear") || Word(arg, L"ясно") ? 1 : Word(arg, L"cloudy") || Word(arg, L"хмарно") ? 2 : Word(arg, L"rain") || Word(arg, L"дощ") ? 3 :
                      Word(arg, L"game") || Word(arg, L"гра") ? 4 : 0;
        if (!w) Own(L"* /weather і одне зі слів: ясно, хмарно, дощ, гра", L"* /weather and one of: clear, cloudy, rain, game");
        else NetAct(net::kActWeather, 0, (u32)w);
        break;
    }
    case kCmdRace:
        if (Word(arg, L"stop") || Word(arg, L"стоп")) NetAct(net::kActRace, 0, 0);
        else if (number >= 1 && number <= net::kCourses && !arg[1]) NetAct(net::kActRace, 0, (u32)number);
        else Own(L"* /race 1, 2 або 3; /race stop скасовує", L"* /race 1, 2 or 3; /race stop calls it off");
        break;
    case kCmdKick:
    case kCmdBan:
    case kCmdMute:
    case kCmdUnmute:
    case kCmdAdmin: {
        const int i = PlayerBy(arg, list, count);
        if (i < 0) {
            Own(L"* немає такого гравця: номери є в списку на Tab", L"* no such player: the numbers are in the Tab list");
            break;
        }
        const NetPlayer& p = list[i];
        if (id == kCmdAdmin) {
            if (p.me || !NetSetAdmin(p.number, !p.admin)) {
                Own(L"* права сервера не змінюються", L"* the server's rights do not change");
                break;
            }
            wsprintfW(line, p.admin ? (En() ? L"* %s is no longer an administrator" : L"* %s більше не адміністратор") : (En() ? L"* %s is an administrator now" : L"* %s тепер адміністратор"), p.nick);
            AddLine(line, kOwnLine);
            break;
        }
        const int act = id == kCmdKick ? net::kActKick : id == kCmdBan ? net::kActBan : id == kCmdMute ? net::kActMute : net::kActUnmute;
        const int result = NetAct(act, p.number);
        if (result == net::Session::kActProtected) Own(L"* себе, сервер та іншого адміністратора чіпати не можна", L"* not yourself, the server or another administrator");
        else if (result == net::Session::kActNoPlayer) Own(L"* цього гравця вже немає", L"* that player is gone");
        else if (result == net::Session::kActSent) {
            wsprintfW(line, En() ? L"* asked the server about %s" : L"* запит серверу про гравця %s", p.nick);
            AddLine(line, kOwnLine);
        }
        break;
    }
    case kCmdBans: {
        wchar_t bans[9][40];
        const int n = NetBans(bans, 9);
        if (!n) Own(L"* нікого не заблоковано", L"* nobody is banned");
        for (int i = 0; i < n; ++i) {
            wsprintfW(line, L"* %d. %s", i + 1, bans[i]);
            AddLine(line, kOwnLine);
        }
        break;
    }
    case kCmdUnban:
        if (NetUnban(number - 1)) Own(L"* блокування знято", L"* the ban is lifted");
        else Own(L"* /unban і номер зі списку /bans", L"* /unban and a number of the /bans list");
        break;
    default: break;
    }
}

void Submit() {
    g_input[g_inputLen] = 0;
    if (!g_inputLen) return;
    wchar_t line[kLineLen];
    if (g_input[0] != L'/') {
        wsprintfW(line, L"%s: %s", g_cfg.netNick, g_input);  // (15 + 2 + 80 characters at most)
        NetPlayer list[net::kMaxPlayers];
        const int count = NetPlayers(list, net::kMaxPlayers);
        for (int i = 0; i < count; ++i)
            if (list[i].me && list[i].muted) {
                Own(L"* адміністратор вимкнув вам чат", L"* an administrator has silenced your chat");
                return;
            }
        AddLine(line);
        NetChatSay(g_input);  // the line alone: the others put the name they know in front of it
        return;
    }
    // the command is the first word, whatever follows is its argument
    int head = 0;
    while (g_input[head] && g_input[head] != L' ') ++head;
    const wchar_t* arg = g_input + head;
    while (*arg == L' ') ++arg;
    for (const Command& c : kCommands) {
        if (lstrlenW(c.name) != head || !StartsWith(g_input, c.name)) continue;
        if (MayUse(c)) Run(c.id, arg);
        else Own(L"* ця команда лише для адміністратора", L"* this command is an administrator's");
        return;
    }
    Own(L"* немає такої команди: /help покаже всі", L"* no such command: /help shows them all");
}

// The keys of the line: each key once per press (Backspace repeats while held).
void Typing() {
    const int key = NetTypeInto(g_input, &g_inputLen, kInputMax, g_prev);
    if (key == 2) { g_open = false; return; }
    if (key == 1) { Submit(); g_open = false; return; }
    if (key == 3) {  // the first command that begins this way
        g_input[g_inputLen] = 0;
        for (const Command& c : kCommands)
            if (g_input[0] == L'/' && MayUse(c) && StartsWith(c.name, g_input)) {
                lstrcpyW(g_input, c.name);
                g_inputLen = lstrlenW(g_input);
                if (g_inputLen < kInputMax && c.argument) g_input[g_inputLen++] = L' ';
                break;
            }
    }
}

// `own`: a text of the mod's own, which has a translation; a name or a chat line has none and is drawn as it is.
void Shadowed(const wchar_t* text, float x, float y, u32 colour, int px, int weight = ui::kRegular, bool own = false) {
    const u32 a = colour & 0xFF000000u;
    const auto draw = own ? ui::DrawText : ui::DrawPlain;
    draw(text, x + 1, y + 1, a, px, weight);
    draw(text, x, y, colour, px, weight);
}

// A player's health: nothing while it is not known (a game of 0.8.38 does not tell it).
void HealthBar(float x, float y, float w, int percent) {
    if (percent < 1 || percent > 100) return;
    const float h = 6.f, fill = ui::SnapWhole((w - 2.f) * (float)percent * 0.01f);
    ui::FillRect(x, y, w, h, 0xC0101216);
    ui::FillRect(x + 1.f, y + 1.f, fill < 1.f ? 1.f : fill, h - 2.f, percent > 60 ? 0xFF3CC46A : percent > 30 ? 0xFFE0B040 : 0xFFE05050);
}

// He has his menu open: a round mark with the three lines of a menu, over his name. `x`, `y` = its middle.
void MenuMark(float x, float y) {
    ui::FillRoundFramed(x - 12.f, y - 12.f, 24.f, 24.f, 12.f, 0xE0101216, 0xFFFFFFFF, 2.f);
    for (int i = 0; i < 3; ++i) ui::FillRect(x - 6.f, y - 5.f + 4.f * (float)i, 12.f, 2.f, 0xFFFFFFFF);
}

// The list of players, while Tab is held: over the game's picture, nothing of it is a button.
void PlayersPanel() {
    NetPlayer list[net::kMaxPlayers];
    const int count = NetPlayers(list, net::kMaxPlayers);
    bool fights = NetFire();  // a column more while there is something to count
    for (int i = 0; i < count; ++i) fights = fights || list[i].wins || list[i].falls;
    const float w = fights ? 925.f : 835.f, rowH = 34.f, headH = 78.f, h = headH + rowH * (float)count + 14.f, left = 640.f - w * 0.5f, top = 150.f;
    const u32 text = 0xFFF2F4F7, muted = 0xFFB8C0CC, line = 0x30FFFFFF;
    ui::FillRoundFramed(left, top, w, h, 10, 0xF6101216, 0x40FFFFFF, 1.f);  // (at 0xE0 the town's signs showed through the rows)
    wchar_t t[64];
    wsprintfW(t, En() ? L"Players: %d of %d" : L"Гравці: %d з %d", count, net::kMaxPlayers);
    ui::DrawText(t, left + 22, top + 14, text, 19, ui::kSemibold);
    if (NetLocked()) {
        const wchar_t* door = En() ? L"The door is closed" : L"Вхід закрито";
        ui::DrawText(door, left + w - 22 - ui::TextWidth(door, 14), top + 18, 0xFFE0B040, 14);
    }
    if (NetFire()) ui::DrawText(En() ? L"Friendly fire" : L"Вогонь по своїх", left + 230, top + 18, 0xFFFF8A8A, 14);
    const float cName = left + 58, cRole = left + 250, cDoes = left + 390, cHealth = left + 530, cPing = left + 650, cLoss = left + 720, cFight = left + 810, cTime = left + w - 22;
    const auto right = [](const wchar_t* s, float x, float y, u32 colour, int px) { ui::DrawPlain(s, x - ui::PlainWidth(s, px), y, colour, px); };
    const auto head = [&](const wchar_t* s, float x, bool atRight) { ui::DrawText(s, atRight ? x - ui::TextWidth(s, 13) : x, top + 50, muted, 13); };
    head(L"№", left + 22, false);
    head(En() ? L"Name" : L"Ім'я", cName, false);
    head(En() ? L"Role" : L"Роль", cRole, false);
    head(En() ? L"Now" : L"Зараз", cDoes, false);
    head(En() ? L"Health" : L"Здоров'я", cHealth, false);
    head(En() ? L"Ping" : L"Пінг", cPing, true);
    head(En() ? L"Loss" : L"Втрати", cLoss, true);
    head(En() ? L"Time" : L"Час", cTime, true);
    if (fights) head(En() ? L"Won : lost" : L"Бої", cFight, true);
    for (int i = 0; i < count; ++i) {
        const NetPlayer& p = list[i];
        const float y = top + headH + rowH * (float)i;
        ui::FillRect(left + 14, y - 4, w - 28, 1, line);
        if (p.me) ui::FillRect(left + 14, y - 3, w - 28, rowH - 1, 0x18FFFFFF);
        wsprintfW(t, L"%d", p.number + 1);
        ui::DrawPlain(t, left + 22, y + 4, muted, 15);
        ui::DrawPlain(p.nick, cName, y + 3, text, 16, ui::kSemibold);
        ui::DrawText(p.number == 0 ? (En() ? L"server" : L"сервер") : p.admin ? (En() ? L"administrator" : L"адміністратор") : (En() ? L"player" : L"гравець"), cRole, y + 4,
                     p.admin ? 0xFFE0B040 : muted, 15);
        const wchar_t* does = p.busy == net::kBusyShop ? (En() ? L"in a shop" : L"у крамниці") : p.busy == net::kBusyFishing ? (En() ? L"fishing" : L"рибалить") : p.busy == net::kBusyDarts ? (En() ? L"playing darts" : L"грає в дартс") : p.menu ? (En() ? L"in the menu" : L"у меню") : p.paused ? (En() ? L"paused" : L"на паузі") : !p.here ? (En() ? L"in another place" : L"в іншій локації") : p.inCar ? (En() ? L"in a car" : L"у машині") : (En() ? L"on foot" : L"пішки");
        if (p.muted) wsprintfW(t, En() ? L"%s, no chat" : L"%s, без чату", does);
        else lstrcpyW(t, does);
        ui::DrawFitted(t, cDoes, y + 4, muted, 15, 135.f);
        HealthBar(cHealth, y + 11, 60.f, p.health);
        if (p.ping >= 0) wsprintfW(t, En() ? L"%d ms" : L"%d мс", p.ping);
        else lstrcpyW(t, L"·");
        right(t, cPing, y + 4, p.ping < 0 ? muted : p.ping < 80 ? 0xFF3CC46A : p.ping < 160 ? 0xFFE0B040 : 0xFFFF8A8A, 15);
        if (p.loss >= 0) wsprintfW(t, L"%d %%", p.loss);
        else lstrcpyW(t, L"·");
        right(t, cLoss, y + 4, p.loss > 4 ? 0xFFFF8A8A : muted, 15);
        if (fights) {
            wsprintfW(t, L"%d : %d", p.wins, p.falls);
            right(t, cFight, y + 4, text, 15);
        }
        if (p.minutes >= 60) wsprintfW(t, En() ? L"%d h %d min" : L"%d год %d хв", p.minutes / 60, p.minutes % 60);
        else if (p.minutes > 0) wsprintfW(t, En() ? L"%d min" : L"%d хв", p.minutes);
        else if (p.minutes == 0) lstrcpyW(t, En() ? L"< 1 min" : L"< 1 хв");
        else lstrcpyW(t, L"·");
        right(t, cTime, y + 4, muted, 15);
    }
}

}  // namespace

bool NetChatBlocksInput() { return g_block; }

int NetTypeInto(wchar_t* text, int* length, int max, bool* prev) {
    static DWORD backAt = 0;
    BYTE state[256];
    for (int i = 0; i < 256; ++i) state[i] = 0;
    if (Down(VK_SHIFT)) state[VK_SHIFT] = state[VK_LSHIFT] = 0x80;
    if (Down(VK_RMENU) && Down(VK_CONTROL)) state[VK_CONTROL] = state[VK_MENU] = 0x80;  // AltGr
    if (GetKeyState(VK_CAPITAL) & 1) state[VK_CAPITAL] = 1;
    const HKL layout = GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(), nullptr));
    const DWORD now = GetTickCount();
    int result = 0;
    for (int vk = 8; vk < 255; ++vk) {
        const bool down = Down(vk), was = prev[vk];
        prev[vk] = down;
        if (result) continue;  // the rest only remembered
        if (vk == VK_BACK) {
            if (down && (!was || (int)(now - backAt) >= 0)) {
                backAt = now + (was ? 40 : 400);
                if (*length) --*length;
            }
            continue;
        }
        if (!down || was) continue;
        if (vk == VK_ESCAPE) { result = 2; continue; }
        if (vk == VK_RETURN) { result = 1; continue; }
        if (vk == VK_TAB) { result = 3; continue; }
        if (vk < 0x20 || (vk >= VK_LWIN && vk <= VK_SLEEP) || (vk >= VK_F1 && vk <= VK_F24) || (vk >= VK_SHIFT && vk <= VK_MENU) || (vk >= VK_LSHIFT && vk <= VK_RMENU) ||
            (vk >= VK_PRIOR && vk <= VK_DELETE && vk != VK_SPACE) || Down(VK_CONTROL) != (state[VK_CONTROL] != 0))
            continue;
        wchar_t out[4];
        const int n = ToUnicodeEx((UINT)vk, MapVirtualKeyExW((UINT)vk, 0, layout), state, out, 4, 0, layout);
        if (n == 1 && out[0] >= 32 && *length < max) text[(*length)++] = out[0];
    }
    text[*length] = 0;
    return result;
}

void NetFigureAt(int who, const float* pos, bool shown) {
    if (who < 0 || who >= net::kMaxPlayers) return;
    FigureMark& f = g_figures[who];
    for (int i = 0; i < 3; ++i) f.pos[i] = pos[i];
    f.shown = shown;
    f.at = GetTickCount();
}

void NetMapMark(float x, float y, float w, float h, int who, const wchar_t* nick, bool edge) {
    if (who < 0 || who >= net::kMaxPlayers) return;
    Mark& k = g_marks[who];
    k.edge = edge;
    k.v[0] = x;
    k.v[1] = y;
    k.v[2] = w;
    k.v[3] = h;
    k.at = GetTickCount();
    lstrcpynW(k.nick, nick, 16);
}

void NetChatFrame(void* device) {
    NetPumpFrame();
    NetStoryFrame();
    const bool race = NetRaceFrame();
    if (!NetCoopOn()) {
        g_open = g_block = false;
        return;
    }
    const DWORD now = GetTickCount();
    wchar_t got[kLineLen];
    while (NetChatTake(got, kLineLen)) {
        if (got[0] == 1) AddLine(got + 1, kOwnLine);  // the mod's own: who was put out, who is an administrator
        else AddLine(got, 0xFFFFE9A8);
    }
    const bool front = Front();
    if (g_open) {
        if (!front || ui::IsOpen()) g_open = false;
        else Typing();
    } else if (front && !ui::IsOpen()) {
        const bool t = Down('T') && !Down(VK_CONTROL) && !Down(VK_MENU);
        if (t && !g_prev['T'] && (WorldActive() || NetStoryOn())) {  // (in a scene York has no updates)
            g_open = true;
            g_inputLen = 0;
            for (int vk = 0; vk < 256; ++vk) g_prev[vk] = Down(vk);
        }
        g_prev['T'] = t;
    }
    // the game sees no keys while the line is open, and none of the keys that closed it until they are up
    if (g_open) g_block = true;
    else if (g_block && !Down(VK_ESCAPE) && !Down(VK_RETURN)) g_block = false;

    // Tab held: the players (not with Alt, Shift or Ctrl: those are Windows' and Steam's)
    const bool panel = front && !g_open && !g_block && !ui::IsOpen() && Down(VK_TAB) && !Down(VK_MENU) && !Down(VK_SHIFT) && !Down(VK_CONTROL);

    // what there is to draw
    int visible = 0;
    for (int i = 0; i < g_lineCount; ++i)
        if (g_open || now - g_lines[i].at < 12000) ++visible;
    // The name over the head of every figure that is shown, each player's over his own.
    float nameX[net::kMaxPlayers], nameY[net::kMaxPlayers];
    const wchar_t* nameOf[net::kMaxPlayers];
    int nameHealth[net::kMaxPlayers];
    bool nameMenu[net::kMaxPlayers];
    int nameCount = 0;
    bool hasFigure[net::kMaxPlayers];
    for (int n = 0; n < net::kMaxPlayers; ++n) {
        const FigureMark& f = g_figures[n];
        hasFigure[n] = f.shown && now - f.at < 250;
        const wchar_t* nick = NetNickOf(n);
        if (hasFigure[n] && nick[0] && !ui::IsOpen() && OnScreen(f.pos, 21.f, &nameX[nameCount], &nameY[nameCount])) {
            nameHealth[nameCount] = NetHealthOf(n);
            nameMenu[nameCount] = NetInMenu(n);
            nameOf[nameCount++] = nick;
        }
    }
    const bool name = nameCount > 0;
    // A player in this place whose figure is not shown at the moment (it is still being made, or the game gave none): a point
    // and a name where he is, so that he is not lost from sight altogether.
    NetOther others[net::kMaxPlayers];
    float otherX[net::kMaxPlayers], otherY[net::kMaxPlayers];
    int otherCount = 0;
    if (!ui::IsOpen() && WorldActive()) {
        const int n = NetOthers(others, net::kMaxPlayers);
        for (int i = 0; i < n; ++i) {
            const int number = others[i].number;
            if (number >= 0 && number < net::kMaxPlayers && hasFigure[number]) continue;
            if (OnScreen(others[i].pos, others[i].inCar ? 14.f : 21.f, &otherX[otherCount], &otherY[otherCount])) others[otherCount++] = others[i];
        }
    }
    bool mark = false;
    for (const Mark& k : g_marks) mark = mark || (now - k.at < 100 && k.v[2] > 100.f && k.v[3] > 100.f);
    wchar_t skip[120];
    const bool asks = !ui::IsOpen() && !NetStoryLineDrawn() && NetStorySkipLine(skip, En());  // (under a film the game draws nothing of its own)
    const wchar_t* whose = nullptr;
    const float veil = NetStoryVeil(&whose);
    if (!visible && !g_open && !name && !mark && !otherCount && !panel && !race && !asks && !(veil > 0.f)) return;
    if (!ui::OverlayBegin(device)) return;
    if (veil > 0.f) {  // York is put where the others are: not at one blow
        const u32 alpha = (u32)(veil * 255.f);
        ui::FillRect(-400, -200, 2080, 1120, alpha << 24);
        if (whose && whose[0]) {
            wchar_t text[80];
            wsprintfW(text, En() ? L"To %s..." : L"До гравця %s...", whose);
            ui::DrawPlain(text, ui::SnapWhole(640.f - ui::PlainWidth(text, 20, ui::kSemibold) * 0.5f), 350.f, alpha << 24 | 0xE8EAEE, 20, ui::kSemibold);
        }
    }
    for (int i = 0; i < nameCount; ++i) {
        const float w = ui::PlainWidth(nameOf[i], 16, ui::kSemibold);
        Shadowed(nameOf[i], ui::SnapWhole(nameX[i] - w * 0.5f), ui::SnapWhole(nameY[i] - 26.f), 0xFFFFFFFF, 16, ui::kSemibold);
        HealthBar(ui::SnapWhole(nameX[i] - 32.f), ui::SnapWhole(nameY[i] - 4.f), 64.f, nameHealth[i]);
        if (nameMenu[i]) MenuMark(ui::SnapWhole(nameX[i]), ui::SnapWhole(nameY[i] - 43.f));
    }
    for (int i = 0; i < otherCount; ++i) {
        const float w = ui::PlainWidth(others[i].nick, 16, ui::kSemibold);
        const float x = ui::SnapWhole(otherX[i]), y = ui::SnapWhole(otherY[i]);
        ui::FillRoundFramed(x - 6, y - 6, 12, 12, 6, 0xFF2F9BFF, 0xFFFFFFFF, 2.f);
        const int health = NetHealthOf(others[i].number);
        Shadowed(others[i].nick, ui::SnapWhole(x - w * 0.5f), y - (health ? 38.f : 28.f), 0xFFFFFFFF, 16, ui::kSemibold);
        HealthBar(x - 32.f, y - 16.f, 64.f, health);
        if (NetInMenu(others[i].number)) MenuMark(x, y - (health ? 55.f : 45.f));
    }
    float labelX[net::kMaxPlayers], labelY[net::kMaxPlayers];
    int labels = 0;
    for (int who = 0; who < net::kMaxPlayers; ++who) {
        const Mark& k = g_marks[who];
        if (!(now - k.at < 100 && k.v[2] > 100.f && k.v[3] > 100.f)) continue;
        const float x = ui::SnapWhole(k.v[0] * 1280.f / k.v[2]), y = ui::SnapWhole(k.v[1] * 720.f / k.v[3]);
        if (x > 20.f && x < 1260.f && y > 20.f && y < 700.f) {
            // his number of the Tab list in a round mark (hollow at the map's edge: he is farther that way), and the name beside it
            wchar_t digit[4];
            wsprintfW(digit, L"%d", who + 1);
            ui::FillRoundFramed(x - 10, y - 10, 20, 20, 10, k.edge ? 0xFF101216 : 0xFF2F6FBF, 0xFFFFFFFF, 2.f);
            ui::DrawPlain(digit, ui::SnapWhole(x - ui::PlainWidth(digit, 13, ui::kSemibold) * 0.5f), y - 8, 0xFFFFFFFF, 13, ui::kSemibold);
            const float w = ui::PlainWidth(k.nick, 15, ui::kSemibold);
            float ly = y - 10;
            const float lx = x + 15 + w > 1240.f ? x - 15 - w : x + 15;
            for (int i = 0; i < labels; ++i)  // players side by side: their names one under the other
                if (labelX[i] - lx < 130.f && lx - labelX[i] < 130.f && labelY[i] - ly < 17.f && ly - labelY[i] < 17.f) ly = labelY[i] + 17.f;
            labelX[labels] = lx;
            labelY[labels++] = ly;
            Shadowed(k.nick, lx, ly, 0xFFFFFFFF, 15, ui::kSemibold);
        }
    }
    const float left = 28.f, top = 96.f, lineH = 21.f;
    float y = top;
    for (int i = 0; i < g_lineCount; ++i) {
        const DWORD age = now - g_lines[i].at;
        if (!g_open && age >= 12000) continue;
        u32 alpha = 255;
        if (!g_open && age > 11000) alpha = 255 * (12000 - age) / 1000;  // the last second: fades
        Shadowed(g_lines[i].text, left, y, (g_lines[i].colour & 0x00FFFFFFu) | (alpha << 24), 16, ui::kSemibold, g_lines[i].colour == kOwnLine);
        y += lineH;
    }
    if (g_open) {
        const float boxY = top + kLines * lineH + 6.f, boxW = 460.f, boxH = 30.f;
        ui::FillRoundFramed(left - 8, boxY, boxW, boxH, 6, 0xD0101216, 0xFFE8EAEE, 1.f);
        wchar_t shown[kInputMax + 8];
        g_input[g_inputLen] = 0;
        wsprintfW(shown, L"> %s%s", g_input, (now / 500) & 1 ? L"_" : L"");
        ui::DrawFitted(shown, left, boxY + 6, 0xFFFFFFFF, 16, boxW - 16);
        if (g_input[0] == L'/') {  // the commands that begin this way; Tab takes the first
            float rowY = boxY + boxH + 2;
            bool first = true;
            int rows = 0;
            for (const Command& c : kCommands) {
                int head = 0;
                while (g_input[head] && g_input[head] != L' ') ++head;
                wchar_t typed[kInputMax + 1];
                lstrcpynW(typed, g_input, head + 1);
                if (!MayUse(c) || !StartsWith(c.name, typed) || ++rows > 10) continue;
                ui::FillRect(left - 8, rowY, boxW, 22, first ? 0xE0B4202A : 0xD0101216);
                ui::DrawText(c.name, left, rowY + 3, 0xFFFFFFFF, 14, ui::kSemibold);
                ui::DrawText(En() ? c.en : c.uk, left + 84, rowY + 3, first ? 0xFFFFFFFF : 0xFFB8C0CC, 14);
                rowY += 22;
                first = false;
            }
        }
    }
    if (asks) {  // under the picture's top edge: the subtitles and the game's own prompts lie below
        const float w = ui::PlainWidth(skip, 18, ui::kSemibold) + 40.f, x = ui::SnapWhole(640.f - w * 0.5f);
        ui::FillRoundFramed(x, 40.f, w, 38.f, 8, 0xE0101216, 0x60FFFFFF, 1.f);
        ui::DrawPlain(skip, x + 20.f, 49.f, 0xFFF2F4F7, 18, ui::kSemibold);
    }
    if (panel) PlayersPanel();
    else if (race) NetRaceDraw();
    ui::OverlayEnd();
}

}  // namespace ufx
