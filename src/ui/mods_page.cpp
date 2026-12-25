// The "Mods" section of the F10 menu: the mods in UltimateFix\mods\ (mods.cpp) as a list, with the chosen one's picture,
// description and buttons on a card beside it, and a second tab that says how a mod folder is laid out. The mouse chooses a mod
// with a click (not by passing over it: the way to the card's buttons crosses other rows), its switch turns it on and off;
// Enter and A switch the focused one. Everything is saved at once; texts and game files are used from the next start, textures
// follow the switch at once (LiveTextures, whose own switch stands under the list).
#include "../base.h"
#include "ui.h"
#include "theme.h"

namespace ufx {
namespace ui {
namespace {

using namespace theme;
constexpr float kListX = 40, kListY = 168, kListW = 736, kModH = 104, kModStep = 112;
constexpr int kShown = 3;  // mods in sight
constexpr float kCardX = 824, kCardW = 400, kCardH = 462;

int g_sel = 0;     // the chosen mod
int g_scroll = 0;  // the first one in sight

bool English() { return g_cfg.language == 1; }
const wchar_t* T(const wchar_t* uk, const wchar_t* en) { return English() ? en : uk; }

void Clamp() {
    const int count = ModCount();
    if (g_sel >= count) g_sel = count - 1;
    if (g_sel < 0) g_sel = 0;
    if (g_scroll > count - kShown) g_scroll = count - kShown;
    if (g_scroll < 0) g_scroll = 0;
}

bool Scroll(int by) {
    const int was = g_scroll;
    g_scroll += by;
    Clamp();
    return g_scroll != was;
}

void RowHit(int arg, bool click) {
    g_sel = arg;
    if (!click) ModToggle(arg);
}
void SwitchHit(int arg, bool) {
    g_sel = arg;
    ModToggle(arg);
}
void LiveHit(int, bool) { LiveTexturesFlip(); }

void MoveHit(int dir, bool) {
    if (g_sel + dir < 0 || g_sel + dir >= ModCount()) return;
    ModMove(g_sel, dir);
    g_sel += dir;
    if (g_sel < g_scroll) g_scroll = g_sel;
    if (g_sel >= g_scroll + kShown) g_scroll = g_sel - kShown + 1;
}
void FolderHit(int, bool) { if (g_sel < ModCount()) ModOpenFolder(g_sel); }
void ModsFolderHit(int, bool) { OpenModsFolder(); }

bool HasText(const ModInfo& m) { return m.textJson || m.textFiles; }

// "Автор: Somebody, версія 1.2".
void Byline(const ModInfo& m, wchar_t* out) {
    if (!m.author[0]) lstrcpyW(out, T(L"Автор: невідомий", L"Author unknown"));
    else wsprintfW(out, T(L"Автор: %s", L"By %s"), m.author);
    if (m.version[0]) wsprintfW(out + lstrlenW(out), T(L", версія %s", L", version %s"), m.version);
}

// What a mod brings, short.
void ShortContents(const ModInfo& m, wchar_t* out) {
    wchar_t part[40];
    out[0] = 0;
    if (HasText(m)) lstrcpyW(out, T(L"текст", L"text"));
    if (m.textures) {
        wsprintfW(part, T(L"%sтекстури: %d", L"%stextures: %d"), out[0] ? L", " : L"", m.textures);
        lstrcatW(out, part);
    }
    if (m.files) {
        wsprintfW(part, T(L"%sфайли гри: %d", L"%sgame files: %d"), out[0] ? L", " : L"", m.files);
        lstrcatW(out, part);
    }
    if (!out[0]) lstrcpyW(out, T(L"порожній", L"empty"));
}


// The words on a cover that is not there: the first word of the name, at most five letters.
void Short(const ModInfo& m, wchar_t* out, int most) {
    const wchar_t* p = m.name;
    while (*p == L' ' || *p == L'[' || *p == L'(' || *p == L'_' || *p == L'-') ++p;
    int n = 0;
    while (p[n] && n < most && p[n] != L' ' && p[n] != L'-' && p[n] != L'_' && p[n] != L']' && p[n] != L')') out[n] = p[n], ++n;
    if (!n) out[n++] = L'?';
    out[n] = 0;
}

// A calm colour of the mod's own, by its folder's name.
u32 CoverColour(const ModInfo& m) {
    static const u32 colours[6] = {0xFF3E5A46, 0xFF4A4E66, 0xFF6B4A3A, 0xFF5A3E4C, 0xFF3C5663, 0xFF5E5836};
    u32 sum = 0;
    for (const wchar_t* p = m.folder; *p; ++p) sum = sum * 31 + *p;
    return colours[sum % 6];
}

// The cover over w x h, cut to that shape from its middle; without a picture a field of the mod's colour. True: a picture.
bool Cover(const ModInfo& m, float x, float y, float w, float h, u32 tint) {
    u32 tw = 0, th = 0;
    void* tex = m.cover[0] ? ImageTexture(m.cover, &tw, &th) : nullptr;
    if (!tex) {
        FillRect(x, y, w, h, CoverColour(m));
        return false;
    }
    float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
    if (tw && th) {
        const float have = (float)tw / (float)th, want = w / h;
        if (have > want) {
            const float side = (1.f - want / have) * 0.5f;
            u0 = side;
            u1 = 1.f - side;
        } else {
            const float side = (1.f - have / want) * 0.5f;
            v0 = side;
            v1 = 1.f - side;
        }
    }
    DrawImage(tex, x, y, w, h, u0, v0, u1, v1, tint);
    return true;
}

bool CanInstall(const ModInfo& m) {
    const ModUpdate* u = ModUpdateOf(m.folder);
    return u && (u->state == kModUpdateAvailable || u->state == kModUpdateFailed);
}


void UpdateHit(int, bool) {
    if (g_sel >= ModCount()) return;
    const ModInfo& m = *ModAt(g_sel);
    if (CanInstall(m)) ModUpdateInstall(m.folder);
}

// What GitHub says about the mod. Empty: it names no repository.
u32 UpdateText(const ModInfo& m, wchar_t* line) {
    line[0] = 0;
    const ModUpdate* u = ModUpdateOf(m.folder);
    if (!u) return kMuted;
    switch (u->state) {
        case kModUpdateChecking: lstrcpyW(line, T(L"GitHub: перевіряється…", L"GitHub: checking…")); return kMuted;
        case kModUpdateUnknown: lstrcpyW(line, T(L"GitHub: відповіді немає (немає мережі або релізу).", L"GitHub: no answer (offline or no release).")); return kMuted;
        case kModUpdateCurrent: wsprintfW(line, T(L"Остання версія на GitHub: %s", L"Newest release on GitHub: %s"), u->tag); return kMuted;
        case kModUpdateAvailable: wsprintfW(line, T(L"Доступна нова версія: %s", L"A new version is out: %s"), u->tag); return kWarn;
        case kModUpdateDownloading: lstrcpyW(line, T(L"Завантажується…", L"Downloading…")); return kText;
        case kModUpdateInstalled: lstrcpyW(line, T(L"Оновлення встановлено. Діятиме після перезапуску гри.", L"Update installed. Used after the game is restarted.")); return kWarn;
        case kModUpdateFailed: lstrcpyW(line, T(L"Оновити не вдалося. Нічого не змінено; подробиці в ufx.log.", L"The update failed. Nothing changed; details in ufx.log.")); return kError;
        default: break;
    }
    wsprintfW(line, T(L"Архів не встановлено: у ньому є файли, які не належать грі (%d): ", L"Archive not installed: it holds files that are no game data (%d): "), u->refused);
    for (int i = 0; i < u->refused && i < 3; ++i) {
        if (i) lstrcatW(line, L", ");
        lstrcatW(line, u->bad[i]);
    }
    return kError;
}

// The description, word-wrapped; in a smaller font when it needs more lines than fit, cut with "…" when even that is not
// enough. Without one, a line says how to add one (or that the folder is empty).
void Description(const ModInfo& m, float x, float y, float w, float h) {
    // the description in the menu's language when the mod gives one (English for a community translation)
    const wchar_t* own = English() ? m.descriptionEn : m.descriptionUk;
    const wchar_t* text = own[0] ? own : m.description[0] ? m.description : m.descriptionEn[0] ? m.descriptionEn : m.descriptionUk;
    u32 color = kMuted;
    if (!text[0]) {
        color = kFaint;
        if (!HasText(m) && !m.textures && !m.files)
            text = T(L"Тека мода порожня. Покладіть у неї text\\ (переклад), textures\\ (заміни текстур) або файли гри й перезапустіть гру.",
                     L"The mod folder is empty. Put text\\ (a translation), textures\\ (texture replacements) or game files in it and restart the game.");
        else if (m.cover[0])
            text = T(L"Опису немає. Автор мода може додати його рядком «Опис:» у mod.txt або файлом description.txt.",
                     L"No description. The mod's author can add one as a \"Description:\" line in mod.txt or as description.txt.");
        else
            text = T(L"Опису немає. Автор мода може додати його рядком «Опис:» у mod.txt або файлом description.txt, а картинку — файлом cover.png (350×350).",
                     L"No description. The mod's author can add one as a \"Description:\" line in mod.txt or as description.txt, and a picture as cover.png (350×350).");
    }
    static const int kPx[3] = {15, 14, 13};
    static const float kLineH[3] = {21, 19, 17};
    for (int i = 0; i < 3; ++i) {
        const int lines = (int)(h / kLineH[i]);
        if (lines < 1) continue;
        if (i < 2 && DrawLines(text, 0, 0, 0, kPx[i], kLineH[i], w, lines + 1, false) > lines) continue;
        DrawLines(text, x, y, color, kPx[i], kLineH[i], w, lines, true);
        return;
    }
}

// Which mod's text this run shows, or the next start's. Null: the mod has no text, or it is off.
const wchar_t* TextSource(const ModInfo& m, int index) {
    if (!HasText(m)) return nullptr;
    bool shadowed = false;
    for (int k = 0; k < index; ++k) {
        const ModInfo* above = ModAt(k);
        if (above && above->enabled && HasText(*above)) shadowed = true;
    }
    if (ModTextSource() == index)
        return m.enabled ? T(L"Текст гри зараз із цього мода.", L"The game's text comes from this mod now.")
                         : T(L"Текст гри з цього мода до перезапуску.", L"The game's text comes from this mod until the restart.");
    if (m.enabled && shadowed) return T(L"Його текст перекрито модом вище.", L"Its text is overridden by a mod above.");
    if (m.enabled) return T(L"Його текст діятиме з наступного запуску.", L"Its text is used from the next start.");
    return nullptr;
}

void ModCard(const ModInfo& m, int index) {
    const float x = kCardX, y = kListY, w = kCardW, in = x + 24, room = w - 48;
    FillRect(x, y, w, kCardH, Alpha(kBg, 0xE6));
    if (Cover(m, x, y, w, 150, 0xFFFFFFFF)) FillGradient(x, y + 50, w, 100, Alpha(kBg, 0), Alpha(kBg, 0xD8), false);
    const int lines = DrawLines(m.name, 0, 0, 0, 46, 44, room, 2, false, kHeavy);
    DrawLines(m.name, in, y + 134 - 44.f * (float)lines + MidY(22, 46), kWhite, 46, 44, room, 2, true, kHeavy);

    const float buttons = y + kCardH - 20 - 98, bw = (room - 10) / 2;
    float bottom = buttons - 12;
    wchar_t line[400];
    const u32 color = UpdateText(m, line);
    if (line[0]) {
        const int n = DrawLines(line, 0, 0, 0, 14, 19, room, 3, false);
        bottom -= 19.f * (float)n;
        DrawLines(line, in, bottom, color, 14, 19, room, 3, true);
        bottom -= 6;
    }
    const wchar_t* source = TextSource(m, index);
    if (m.foreign) wsprintfW(line, T(L"Сторонніх файлів: %d. Мод їх не використовує.", L"Foreign files: %d. They are not used."), m.foreign), source = line;
    if (source) {
        bottom -= 19;
        DrawFitted(source, in, bottom, m.foreign ? kWarn : kFaint, 14, room);
        bottom -= 6;
    }
    Description(m, in, y + 164, room, bottom - (y + 164));
    Button(T(L"Вище", L"Up"), in, buttons, bw, 44, kButtonGrey, MoveHit, -1, index > 0, 16);
    Button(T(L"Нижче", L"Down"), in + bw + 10, buttons, bw, 44, kButtonGrey, MoveHit, 1, index + 1 < ModCount(), 16);
    Button(T(L"Тека мода", L"Its folder"), in, buttons + 54, bw, 44, kButtonGrey, FolderHit, 0, true, 16);
    const ModUpdate* u = ModUpdateOf(m.folder);
    const bool can = CanInstall(m);
    Button(u && u->state == kModUpdateFailed ? T(L"Ще раз", L"Try again") : can ? T(L"Оновити", L"Update") : T(L"Оновлення", L"Update"), in + bw + 10, buttons + 54, bw, 44,
           can ? kButtonRed : kButtonGrey, UpdateHit, 0, can, 16);
}

void Library() {
    const int count = ModCount();
    if (!count) {
        DrawText(T(L"Модів ще немає", L"No mods yet"), 56, MidY(196, 40), kText, 40, kTitle);
        DrawLines(T(L"Мод це тека в UltimateFix\\mods поруч із DP.exe. Як її скласти, написано на сусідній вкладці.",
                    L"A mod is a folder in UltimateFix\\mods next to DP.exe. The tab beside this one says what goes into it."),
                  56, 228, kMuted, 17, 24, 700, 3, true);
        Button(T(L"Відкрити теку модів", L"Open the mods folder"), 56, 300, 0, 48, kButtonLight, ModsFolderHit);
        return;
    }
    const float right = kListX + kListW;
    for (int i = g_scroll; i < count && i < g_scroll + kShown; ++i) {
        const ModInfo& m = *ModAt(i);
        const float y = kListY + (float)(i - g_scroll) * kModStep;
        const bool focus = HitAdd(kListX, y, kListW, kModH, RowHit, i, kHitList | kHitStill);
        if (focus) g_sel = i;
        const bool on = i == g_sel;
        FillRect(kListX, y, kListW, kModH, on ? kLight : kWell);
        const u32 ink = on ? kInk : kText, sub = on ? kInkMuted : kMuted;
        if (!Cover(m, kListX + 12, y + 12, 80, 80, m.enabled ? 0xFFFFFFFFu : 0x90FFFFFFu)) {
            wchar_t name[8];
            Short(m, name, 5);
            DrawFitted(name, kListX + 20, MidY(y + 70, 34), kWhite, 34, 66, kHeavy);
        }
        const float tx = kListX + 110;
        const wchar_t* state = m.enabled ? T(L"Увімкнено", L"On") : T(L"Вимкнено", L"Off");
        const float sx = right - 16 - kSwitchW, stateX = sx - 14 - TextWidth(state, 17, kSemibold), room = stateX - 14 - tx;
        DrawFitted(m.name, tx, MidY(y + 30, 21), ink, 21, room, kSemibold);
        wchar_t line[160];
        Byline(m, line);
        DrawFitted(line, tx, MidY(y + 55, 15), sub, 15, room);
        ShortContents(m, line);
        const ModUpdate* u = ModUpdateOf(m.folder);
        const float lw = DrawFitted(line, tx, MidY(y + 77, 15), sub, 15, room);
        if (u && u->state == kModUpdateAvailable) {
            const wchar_t* tag = T(L"є оновлення", L"update");
            const float w = TextWidth(tag, 13, kSemibold) + 14;
            FillRect(tx + lw + 12, y + 66, w, 22, kWarn);
            TextMid(tag, tx + lw + 19, y + 77, kInk, 13, kSemibold);
        }
        TextMid(state, stateX, y + kModH * 0.5f, ink, 17, kSemibold);
        Switch(sx, y + (kModH - kSwitchH) * 0.5f, m.enabled, 1.f, on);
        HitAdd(stateX - 10, y, right - stateX + 10, kModH, SwitchHit, i, kHitMouse);
    }
    ScrollThumb(786, kListY, kModStep * kShown - 8, g_scroll, kShown, count);
    const float under = kListY + (float)(count < kShown ? count : kShown) * kModStep + 4;
    SwitchRow(T(L"Текстури без перезапуску", L"Textures without a restart"), kListX, under, kListW, 42, g_cfg.liveTextures != 0, LiveHit);
    const bool changed = ModsChanged();
    DrawLines(changed ? T(L"Збережено. Тексти й файли гри діятимуть після перезапуску: клавіша R або «Головна».",
                          L"Saved. Texts and game files are used after a restart: the R key, or Home.")
              : TexturesLive() ? T(L"Мод, що стоїть вище, перекриває нижчі. Текстури змінюються одразу, тексти й файли гри після перезапуску.",
                                   L"A mod higher up wins over the ones below. Textures change at once, texts and game files after a restart.")
                               : T(L"Мод, що стоїть вище, перекриває нижчі. Зміни діють після перезапуску.",
                                   L"A mod higher up wins over the ones below. Changes are used after a restart."),
              kListX + 16, under + 52, changed ? kWarn : kMuted, 15, 20, kListW - 32, 2, true);
    if (g_sel < count) ModCard(*ModAt(g_sel), g_sel);
}

void HowToAdd() {
    float y = 176;
    y += 27.f * (float)DrawLines(T(L"Кожен мод це окрема тека в UltimateFix\\mods поруч із DP.exe. Покладіть її туди, і мод з'явиться в бібліотеці. Що в ній може бути:",
                                   L"Every mod is a folder of its own in UltimateFix\\mods next to DP.exe. Put it there and the mod appears in the library. What it can hold:"),
                                 56, y, kText, 19, 27, 700, 4, true) + 16;
    const wchar_t* const keys[7] = {L"mod.ini, mod.txt", L"cover.png", T(L"<хеш>.dds, .png", L"<hash>.dds, .png"), L"mes_all.json", L"fontwide.xpc, UPDATA", L"quests", L"description.txt"};
    const wchar_t* const values[7] = {T(L"назва, автор, версія, опис", L"name, author, version, description"),
                                      T(L"картинка 350×350, PNG або JPG", L"the picture, 350×350, PNG or JPG"),
                                      T(L"заміни текстур у теці textures, діють одразу", L"replaced textures in the folder textures, used at once"),
                                      T(L"переклад тексту гри в теці text (SWERY Localization Tool)", L"the game's text in the folder text (SWERY Localization Tool)"),
                                      T(L"файли гри, діють після перезапуску", L"game files, used after a restart"),
                                      T(L"квести: файли .dpquest", L"quests: .dpquest files"),
                                      T(L"довгий опис: увесь текст файлу", L"a long description: the whole text of the file")};
    for (int i = 0; i < 7; ++i) {
        FillRect(56, y, 700, 1, kHair);
        DrawFitted(keys[i], 56, MidY(y + 21, 17), kText, 17, 200, kSemibold);
        DrawFitted(values[i], 266, MidY(y + 21, 16), kMuted, 16, 490);
        y += 42;
    }
    y += 6;
    y += 19.f * (float)DrawLines(T(L"Хеші текстур: DumpTextures=1 у [Debug] UltimateFix.ini, і гра складе всі текстури в UltimateFix\\textures\\dump з готовими назвами.",
                                   L"Texture hashes: DumpTextures=1 in [Debug] of UltimateFix.ini writes every texture to UltimateFix\\textures\\dump, named by its hash."),
                                 56, y, kFaint, 14, 19, 700, 2, true) + 14;
    Button(T(L"Відкрити теку модів", L"Open the mods folder"), 56, y, 0, 48, kButtonLight, ModsFolderHit);
}

}  // namespace

void ModsPageFolder() {
    if (g_sel < ModCount()) ModOpenFolder(g_sel);
    else OpenModsFolder();
}

void ModsPage(bool add, int context) {
    static DWORD drawn = 0, looked = 0;
    const DWORD now = GetTickCount();
    if (now - drawn > 500 || now - looked > 2000) {  // a mod copied in (Alt+Tab) appears while the page is open
        looked = now;
        RefreshMods();
    }
    drawn = now;
    ModUpdatesCheck();
    Clamp();
    HitsBegin(context, add ? nullptr : Scroll);
    if (add) HowToAdd();
    else Library();
}

}  // namespace ui
}  // namespace ufx
