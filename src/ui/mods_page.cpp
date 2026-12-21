// The "Mods" page of the F10 menu: the mods in UltimateFix\mods\ (mods.cpp) as a library of tiles, two or three across,
// each with its cover, a green dot while it is used (grey while not) and its name. A tile opens the mod's view: the cover
// large, what it brings, its whole description and the buttons (on or off, higher, lower, its folder). Everything is saved at
// once; texts and game files are used from the next start, textures follow the switch at once (LiveTextures, whose own switch
// stands at the right of the page's first line). The last tile opens the mods folder; without mods the page explains how a
// mod folder is laid out.
#include "../base.h"
#include "ui.h"
#include "theme.h"

namespace ufx {
namespace ui {
namespace {

using namespace theme;  // the menu's colours (theme.h); the switch is the menu's too (ui.h)
constexpr float kButtonH = 30, kChipH = 22;
constexpr u32 kOn = 0xFF3FB56B, kOff = 0xFF5C5C63;  // the dot of a mod that is used, and of one that is not

int g_sel = 0;         // the selected tile: 0..ModCount()-1 are mods, ModCount() is "open the folder", -1 is the textures' switch
int g_scroll = 0;      // the first row of tiles shown
bool g_detail = false; // the view of the selected mod instead of the library
int g_button = 0;      // the focused button of that view
// geometry of the last frame, for the mouse
enum Action { kSwitchIt, kUp, kDown, kOpenMod, kOpenAll, kLibrary, kTile, kInstall, kLive };
struct Hit {
    float x, y, w, h;
    Action action;
    int arg;
    bool enabled;
};
Hit g_hits[24];
int g_hitCount = 0;
int g_columns = 3;
unsigned g_drawn = 0;  // GetTickCount of the last drawn frame: a page opened again starts with the library

bool English() { return g_cfg.language == 1; }
const wchar_t* T(const wchar_t* uk, const wchar_t* en) { return English() ? en : uk; }

void Toggle(int row) {
    if (row < 0) LiveTexturesFlip();
    else ModToggle(row);
}

void Move(int dir) {
    const int count = ModCount();
    if (g_sel < 0 || g_sel >= count || g_sel + dir < 0 || g_sel + dir >= count) return;
    ModMove(g_sel, dir);
    g_sel += dir;
}

void AddHit(float x, float y, float w, float h, Action action, int arg = 0, bool enabled = true) {
    if (g_hitCount < 24) g_hits[g_hitCount++] = {x, y, w, h, action, arg, enabled};
}

bool HasText(const ModInfo& m) { return m.textJson || m.textFiles; }

// "1.2  ·  Author"; empty when the mod gives neither.
void Byline(const ModInfo& m, wchar_t* out) {
    if (m.version[0] && m.author[0]) wsprintfW(out, L"%s  ·  %s", m.version, m.author);
    else if (m.version[0]) wsprintfW(out, T(L"версія %s", L"version %s"), m.version);
    else lstrcpyW(out, m.author);
}

// What a mod brings, short: the list's second line when the mod names no version or author.
void ShortContents(const ModInfo& m, wchar_t* out) {
    wchar_t part[40];
    out[0] = 0;
    if (HasText(m)) lstrcpyW(out, T(L"текст", L"text"));
    if (m.textures) {
        wsprintfW(part, T(L"%sтекстури: %d", L"%stextures: %d"), out[0] ? L"  ·  " : L"", m.textures);
        lstrcatW(out, part);
    }
    if (m.files) {
        wsprintfW(part, T(L"%sфайли гри: %d", L"%sgame files: %d"), out[0] ? L"  ·  " : L"", m.files);
        lstrcatW(out, part);
    }
    if (!out[0]) lstrcpyW(out, T(L"порожній", L"empty"));
}

// The first letter of the name in upper case, for a cover that is not there.
void Initial(const ModInfo& m, wchar_t* out) {
    const wchar_t* p = m.name;
    while (*p == L' ' || *p == L'[' || *p == L'(' || *p == L'_' || *p == L'-') ++p;
    out[0] = *p ? *p : L'?';
    out[1] = 0;
    CharUpperW(out);
}

// The cover over w x h, cut to that shape from its middle; without a picture a calm field with the initial.
void WideCover(const ModInfo& m, float x, float y, float w, float h, float radius, u32 tint) {
    u32 tw = 0, th = 0;
    if (void* tex = m.cover[0] ? ImageTexture(m.cover, &tw, &th) : nullptr) {
        float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
        if (tw && th) {
            const float have = (float)tw / (float)th, want = w / h;
            if (have > want) {
                const float cut = (1.f - want / have) * 0.5f;
                u0 = cut;
                u1 = 1.f - cut;
            } else {
                const float cut = (1.f - have / want) * 0.5f;
                v0 = cut;
                v1 = 1.f - cut;
            }
        }
        DrawImage(tex, x, y, w, h, u0, v0, u1, v1, tint, radius);
        return;
    }
    FillRound(x, y, w, h, radius, kSelected);
    const int px = ((int)(h * 0.4f) / 8) * 8;
    if (px >= 16) {
        wchar_t letter[2];
        Initial(m, letter);
        DrawText(letter, x + (w - TextWidth(letter, px, kSemibold)) * 0.5f, y + h * 0.5f - 0.73f * (float)px, Alpha(kFaint, 0x60), px, kSemibold);
    }
}

float Chip(float x, float y, const wchar_t* label, u32 color, bool draw) {
    const float w = TextWidth(label, 13) + 18;
    if (draw) {
        FillRoundFramed(x, y, w, kChipH, 6, kSelected, kLine2);
        DrawText(label, x + 9, y + 3, color, 13);
    }
    return w;
}

// The red button that Enter presses (the menu's rule: red is the chosen thing, an action only while Enter would press it).
float FolderButton(float x, float y, bool draw) {
    const wchar_t* label = T(L"Відкрити теку модів", L"Open the mods folder");
    const float w = TextWidth(label, 15) + 32;
    if (draw) {
        FillRound(x, y, w, 32, 8, kAccent);
        DrawText(label, x + 16, y + 6, kWhite, 15);
        AddHit(x, y, w, 32, kOpenAll);
    }
    return 32;
}

// How a mod folder is laid out, with the button that opens the folder. `level` 0..4 says how much of it is shown, for the
// smaller panels: a smaller font, then without the note, without the introduction, and one line per entry. Returns the height.
constexpr int kHelpLevels = 5;
float FolderHelp(float x, float y, float w, int level, bool draw) {
    const int px = level == 0 ? 14 : 13;
    const float lh = (float)px + 6;
    const int valueLines = level <= 3 ? 2 : 1;
    float cy = y;
    if (draw) DrawText(T(L"Як додати мод", L"How to add a mod"), x, cy, kText, 20, kSemibold);
    cy += 34;
    if (level <= 2) {
        cy += lh * (float)DrawLines(T(L"Кожен мод — окрема тека в UltimateFix\\mods\\ поруч із DP.exe. Що в ній може бути:",
                                      L"Each mod is a folder of its own in UltimateFix\\mods\\ next to DP.exe. What it can hold:"),
                                    x, cy, kMuted, px, lh, w, 3, draw);
        cy += 10;
    }
    const wchar_t* const keys[6] = {L"text\\", L"textures\\", T(L"файли гри", L"game files"), L"mod.txt", L"description.txt", L"cover.png"};
    const wchar_t* const values[6] = {
        T(L"переклад: mes_all.json і glyphmap.json (SWERY Localization Tool)",
          L"a translation: mes_all.json and glyphmap.json (SWERY Localization Tool)"),
        T(L"заміни текстур: <хеш>.dds або .png", L"texture replacements: <hash>.dds or .png"),
        T(L"просто в теці мода: fontwide.xpc, mes_all.mes, FONTWIDE.DDS або шлях UPDATA\\...",
          L"right in the mod folder: fontwide.xpc, mes_all.mes, FONTWIDE.DDS or a path UPDATA\\..."),
        T(L"Назва:, Автор:, Версія:, Опис: (UTF-8; або mod.ini); \\n в описі — новий рядок",
          L"Name:, Author:, Version:, Description: (UTF-8; or mod.ini); \\n in it breaks the line"),
        T(L"довгий опис: увесь текст файлу (або опис.txt)", L"a long description: the whole text of the file"),
        T(L"картинка 350×350, PNG або JPG (або cover.jpg, preview.png)", L"the picture, 350×350, PNG or JPG (or cover.jpg, preview.png)"),
    };
    float keyW = 0;
    for (const wchar_t* key : keys) {
        const float kw = TextWidth(key, px);
        if (kw > keyW) keyW = kw;
    }
    keyW += 16;
    if (keyW > w * 0.45f) keyW = w * 0.45f;
    for (int i = 0; i < 6; ++i) {
        if (draw) DrawFitted(keys[i], x, cy, kText, px, keyW - 8);
        cy += lh * (float)DrawLines(values[i], x + keyW, cy, kMuted, px, lh, w - keyW, valueLines, draw) + 3;
    }
    if (level <= 1) {
        cy += 8;
        cy += 18.f * (float)DrawLines(T(L"Хеші текстур: DumpTextures=1 у [Debug] UltimateFix.ini, гра скине всі текстури в UltimateFix\\textures\\dump\\ з готовими назвами",
                                        L"Texture hashes: DumpTextures=1 in [Debug] of UltimateFix.ini dumps every texture to UltimateFix\\textures\\dump\\ named by its hash"),
                                      x, cy, kFaint, 13, 18, w, 2, draw);
    }
    cy += 16;
    cy += FolderButton(x, cy, draw);
    return cy - y;
}

// The most of FolderHelp that fits in `room`.
int HelpLevel(float w, float room) {
    for (int level = 0; level < kHelpLevels - 1; ++level)
        if (FolderHelp(0, 0, w, level, false) <= room) return level;
    return kHelpLevels - 1;
}

// The description, word-wrapped: in a smaller font when it needs more lines than fit, cut with "…" when even that is not
// enough. Without one, a faint line says how to add one (or that the folder is empty).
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
    static const float kLineH[3] = {22, 20, 18};
    for (int i = 0; i < 3; ++i) {
        const int lines = (int)(h / kLineH[i]);
        if (lines < 1) continue;
        if (i < 2 && DrawLines(text, 0, 0, 0, kPx[i], kLineH[i], w, lines + 1, false) > lines) continue;
        DrawLines(text, x, y, color, kPx[i], kLineH[i], w, lines, true);
        return;
    }
}

// One button of the mod's view; `at` is its place among them for the keys and the pad.
float ViewButton(float x, float y, const wchar_t* label, Action action, int at, bool enabled, bool red) {
    const float w = TextWidth(label, 14) + 28;
    const bool focus = g_button == at;
    const u32 fill = red ? kAccent : focus ? kHover : kRaised;
    const u32 frame = focus ? (red ? kWhite : kAccentText) : red ? kAccent : kLine2;
    FillRoundFramed(x, y, w, kButtonH, 8, fill, frame, focus ? 2.f : 1.f);
    DrawText(label, x + 14, y + 6, enabled ? (red ? kWhite : kText) : Alpha(kFaint, 0x80), 14);
    AddHit(x, y, w, kButtonH, action, at, enabled);
    return w + 8;
}
constexpr int kViewButtons = 5;  // on / off, higher, lower, folder, back; a sixth: install the update

bool CanInstall(const ModInfo& m) {
    const ModUpdate* u = ModUpdateOf(m.folder);
    return u && (u->state == kModUpdateAvailable || u->state == kModUpdateFailed);
}

// What GitHub says about the mod, and the button that installs a newer release. Returns the height used.
float UpdateBlock(const ModInfo& m, float left, float y, float width) {
    const ModUpdate* u = ModUpdateOf(m.folder);
    if (!u) return 0;
    wchar_t line[400];
    u32 color = kMuted;
    const ModUpdateState state = u->state;
    if (state == kModUpdateChecking) lstrcpyW(line, T(L"GitHub: перевіряється…", L"GitHub: checking…"));
    else if (state == kModUpdateUnknown) lstrcpyW(line, T(L"GitHub: відповіді немає (немає мережі або релізу).", L"GitHub: no answer (offline or no release)."));
    else if (state == kModUpdateCurrent) wsprintfW(line, T(L"Остання версія на GitHub: %s", L"Newest release on GitHub: %s"), u->tag);
    else if (state == kModUpdateAvailable) wsprintfW(line, T(L"Доступна нова версія: %s", L"A new version is out: %s"), u->tag), color = kWarn;
    else if (state == kModUpdateDownloading) lstrcpyW(line, T(L"Завантажується…", L"Downloading…")), color = kText;
    else if (state == kModUpdateInstalled) lstrcpyW(line, T(L"Оновлення встановлено. Діятиме після перезапуску гри.", L"Update installed. Used after the game is restarted.")), color = kWarn;
    else if (state == kModUpdateFailed) lstrcpyW(line, T(L"Оновити не вдалося. Нічого не змінено; подробиці в ufx.log.", L"The update failed. Nothing changed; details in ufx.log.")), color = kError;
    else {
        wsprintfW(line, T(L"Архів не встановлено: у ньому є файли, які не належать грі (%d): ", L"Archive not installed: it holds files that are no game data (%d): "), u->refused);
        for (int i = 0; i < u->refused && i < 3; ++i) {
            if (i) lstrcatW(line, L", ");
            lstrcatW(line, u->bad[i]);
        }
        color = kError;
    }
    const bool button = state == kModUpdateAvailable || state == kModUpdateFailed;
    const wchar_t* label = state == kModUpdateFailed ? T(L"Спробувати ще", L"Try again") : T(L"Завантажити й перевірити", L"Download and check");
    const float bw = button ? TextWidth(label, 14) + 28 : 0;
    const int lines = DrawLines(line, left, y + 6, color, 14, 19, width - bw - 12, 3, true);
    if (button) ViewButton(left + width - bw, y, label, kInstall, kViewButtons, true, true);
    const float used = (float)lines * 19.f + 12;
    return button && used < kButtonH + 10 ? kButtonH + 10 : used;
}

void Detail(const ModInfo& m, int index, float left, float top, float right, float bottom) {
    const float width = right - left;
    const float coverW = SnapWhole(width * 0.46f), coverH = SnapWhole(coverW * 9.f / 16.f);
    WideCover(m, left, top, coverW, coverH, 10, 0xFFFFFFFF);
    float x = left + coverW + 20;
    const float w = right - x;
    float y = top;
    y += 28.f * (float)DrawLines(m.name, x, y, kText, 20, 28, w, 2, true, kSemibold) + 4;
    wchar_t line[160];
    Byline(m, line);
    DrawFitted(line[0] ? line : T(L"Автор: невідомий", L"Author unknown"), x, y, kMuted, 14, w);
    y += 26;
    FillRound(x, y + 5, 10, 10, 5, m.enabled ? kOn : kOff);
    DrawText(m.enabled ? T(L"Увімкнено", L"On") : T(L"Вимкнено", L"Off"), x + 18, y, m.enabled ? kText : kMuted, 14);
    y += 28;
    float cx = x;
    auto chip = [&](const wchar_t* text) {
        const float cw = TextWidth(text, 13) + 18;
        if (cx > x && cx + cw > right) {
            cx = x;
            y += kChipH + 6;
        }
        cx += Chip(cx, y, text, kMuted, true) + 6;
    };
    wchar_t part[48];
    if (HasText(m)) chip(T(L"Текст", L"Text"));
    if (m.textures) {
        wsprintfW(part, T(L"Текстури: %d", L"Textures: %d"), m.textures);
        chip(part);
    }
    if (m.files) {
        wsprintfW(part, T(L"Файли гри: %d", L"Game files: %d"), m.files);
        chip(part);
    }
    if (!HasText(m) && !m.textures && !m.files) chip(T(L"Порожній", L"Empty"));
    if (m.foreign) {
        wsprintfW(part, T(L"Сторонні файли: %d", L"Foreign files: %d"), m.foreign);
        chip(part);
    }
    y += kChipH + 10;
    if (HasText(m)) {  // which mod's text this run shows, or the next start's
        bool shadowed = false;
        for (int k = 0; k < index; ++k) {
            const ModInfo* above = ModAt(k);
            if (above && above->enabled && HasText(*above)) shadowed = true;
        }
        const wchar_t* source = nullptr;
        if (ModTextSource() == index)
            source = m.enabled ? T(L"текст звідси", L"text from here") : T(L"текст звідси до перезапуску", L"text from here until the restart");
        else if (m.enabled && shadowed) source = T(L"текст перекрито модом вище", L"text overridden by a mod above");
        else if (m.enabled) source = T(L"текст — з наступного запуску", L"text from the next start");
        if (source) DrawLines(source, x, y, kFaint, 13, 18, w, 2, true);
    }

    // the buttons under the cover, then the description across the page
    float by = top + coverH + 14, bx = left;
    bx += ViewButton(bx, by, m.enabled ? T(L"Вимкнути", L"Switch off") : T(L"Увімкнути", L"Switch on"), kSwitchIt, 0, true, !m.enabled);
    bx += ViewButton(bx, by, T(L"Вище", L"Up"), kUp, 1, index > 0, false);
    bx += ViewButton(bx, by, T(L"Нижче", L"Down"), kDown, 2, index + 1 < ModCount(), false);
    bx += ViewButton(bx, by, T(L"Тека мода", L"Folder"), kOpenMod, 3, true, false);
    ViewButton(bx, by, T(L"‹ До бібліотеки", L"‹ Library"), kLibrary, 4, true, false);
    float dy = by + kButtonH + 18;
    dy += UpdateBlock(m, left, dy - 6, width);
    if (bottom - dy >= 18) {
        FillRect(left, dy - 9, width, 1, kLine);
        Description(m, left, dy, width, bottom - dy);
    }
}

void Library(float left, float top, float right, float bottom) {
    const int count = ModCount(), tiles = count + 1;
    const float width = right - left, gap = 14;
    g_columns = width >= 640 ? 3 : 2;
    const float w = SnapWhole((width - gap * (float)(g_columns - 1)) / (float)g_columns);
    float coverH = SnapWhole(w * 0.46f);
    const float two = SnapWhole((bottom - top - gap) * 0.5f) - 52;  // so that two rows are seen even on the small panel
    if (coverH > two && two >= 56) coverH = two;
    const float h = coverH + 52;
    int fit = (int)((bottom - top + gap) / (h + gap));
    if (fit < 1) fit = 1;
    const int rows = (tiles + g_columns - 1) / g_columns, row = g_sel / g_columns;
    if (row < g_scroll) g_scroll = row;
    if (row >= g_scroll + fit) g_scroll = row - fit + 1;
    if (g_scroll > rows - fit) g_scroll = rows - fit;
    if (g_scroll < 0) g_scroll = 0;
    for (int i = g_scroll * g_columns; i < tiles && i < (g_scroll + fit) * g_columns; ++i) {
        const float x = left + (float)(i % g_columns) * (w + gap), y = top + (float)(i / g_columns - g_scroll) * (h + gap);
        const bool sel = i == g_sel;
        FillRoundFramed(x, y, w, h, 10, sel ? kSelected : kRaised, sel ? kAccent : kLine, sel ? 2.f : 1.f);
        AddHit(x, y, w, h, kTile, i);
        if (i == count) {
            DrawText(L"+", x + (w - TextWidth(L"+", 32)) * 0.5f, y + coverH * 0.5f - 22, kFaint, 32);
            DrawFitted(T(L"Відкрити теку модів", L"Open the mods folder"), x + 12, y + coverH + 8, sel ? kWhite : kText, 14, w - 24);
            DrawFitted(T(L"додати мод вручну", L"add a mod by hand"), x + 12, y + coverH + 29, kFaint, 12, w - 24);
            continue;
        }
        const ModInfo& m = *ModAt(i);
        WideCover(m, x + 2, y + 2, w - 4, coverH - 2, 8, m.enabled ? 0xFFFFFFFFu : 0x70FFFFFFu);
        const ModUpdate* u = ModUpdateOf(m.folder);
        if (u && u->state == kModUpdateAvailable) {
            const wchar_t* tag = T(L"є оновлення", L"update");
            const float tw = TextWidth(tag, 12) + 16;
            FillRound(x + w - tw - 8, y + 8, tw, 22, 6, kAccent);
            DrawText(tag, x + w - tw, y + 11, kWhite, 12);
        }
        FillRound(x + 12, y + coverH + 13, 10, 10, 5, m.enabled ? kOn : kOff);
        DrawFitted(m.name, x + 28, y + coverH + 8, sel ? kWhite : m.enabled ? kText : kMuted, 14, w - 40);
        wchar_t sub[160];
        Byline(m, sub);
        if (!sub[0]) ShortContents(m, sub);
        DrawFitted(sub, x + 28, y + coverH + 29, kFaint, 12, w - 40);
    }
    if (rows > fit) {
        const float trackH = (float)fit * (h + gap) - gap, frac = (float)fit / (float)rows;
        const float pos = (float)g_scroll / (float)(rows - fit);
        FillRound(right + 9, top, 4, trackH, 2, kLine);
        FillRound(right + 7, top + (trackH - trackH * frac) * pos, 8, trackH * frac, 4, kFaint);
    }
}

void ClampSelection() {
    const int tiles = ModCount() + 1;
    if (g_sel < -1 || (g_sel < 0 && g_detail)) g_sel = 0;
    if (g_sel >= tiles) g_sel = tiles - 1;
    if (g_sel >= ModCount()) g_detail = false;
}

void Run(Action action) {
    if (action == kSwitchIt) Toggle(g_sel);
    else if (action == kUp) Move(-1);
    else if (action == kDown) Move(1);
    else if (action == kOpenMod) ModOpenFolder(g_sel);
    else if (action == kLibrary) g_detail = false;
    else if (action == kInstall) ModUpdateInstall(ModAt(g_sel)->folder);
    else if (action == kLive) LiveTexturesFlip();
    else OpenModsFolder();
}

void OpenTile() {
    if (g_sel < 0) {
        LiveTexturesFlip();
        return;
    }
    if (g_sel >= ModCount()) {
        OpenModsFolder();
        return;
    }
    g_detail = true;
    g_button = 0;
}

}  // namespace

// Esc / B on the mod's view goes back to the library. False: the library is shown, the menu takes the key.
bool ModsPageBack() {
    if (!g_detail) return false;
    g_detail = false;
    return true;
}

// dx, dy: the arrows, the D-pad or the wheel. accept: Enter or A. toggle: Space or Y. openFolder: the pad's X.
void ModsPageInput(int dx, int dy, bool accept, bool toggle, bool openFolder, bool click, float mx, float my) {
    if (GetTickCount() - g_drawn > 500) g_detail = false;  // the page is shown again: the library first
    ClampSelection();
    const int count = ModCount();
    if (toggle && g_sel < count) Toggle(g_sel);
    if (openFolder) {
        if (g_sel >= 0 && g_sel < count) ModOpenFolder(g_sel);
        else OpenModsFolder();
    }
    if (g_detail) {
        const int buttons = kViewButtons + (CanInstall(*ModAt(g_sel)) ? 1 : 0);
        if (g_button >= buttons) g_button = 0;
        if (dx || dy) g_button = (g_button + (dx ? dx : dy) + buttons) % buttons;
        if (accept) {
            const Action actions[kViewButtons + 1] = {kSwitchIt, kUp, kDown, kOpenMod, kLibrary, kInstall};
            Run(actions[g_button]);
        }
    } else {
        // the textures' switch stands over the tiles: up from the first row goes to it, down or sideways comes back
        if (g_sel < 0) {
            if (dy > 0 || dx) g_sel = 0;
        } else if (dy < 0 && g_sel < g_columns) g_sel = -1;
        else {
            if (dx && g_sel + dx >= 0) g_sel += dx;
            if (dy && g_sel + dy * g_columns >= 0 && g_sel + dy * g_columns <= count) g_sel += dy * g_columns;
            else if (dy > 0 && g_sel / g_columns < count / g_columns) g_sel = count;
        }
        ClampSelection();
        if (accept) OpenTile();
    }
    if (!click) return;
    for (int i = 0; i < g_hitCount; ++i) {
        const Hit& b = g_hits[i];
        if (mx < b.x || mx >= b.x + b.w || my < b.y || my >= b.y + b.h) continue;
        if (!b.enabled) return;
        if (b.action == kTile) {
            g_sel = b.arg;
            OpenTile();
        } else {
            if (g_detail && b.action != kLive) g_button = b.arg;
            Run(b.action);
        }
        return;
    }
}

void ModsPage(float left, float top, float right, float bottom) {
    const int count = ModCount();
    static DWORD looked = 0;
    const bool shownAgain = GetTickCount() - g_drawn > 500;
    if (shownAgain) g_detail = false;
    g_drawn = GetTickCount();
    if (shownAgain || g_drawn - looked > 2000) {  // a mod copied in (Alt+Tab) appears while the page is open
        looked = g_drawn;
        RefreshMods();
    }
    ClampSelection();
    g_hitCount = 0;
    ModUpdatesCheck();
    const wchar_t* keys;
    if (g_detail)
        keys = PadHintsShown() ? T(L"← → вибір     {A} натиснути     {B} до бібліотеки     {X} тека мода", L"← → select     {A} press     {B} library     {X} its folder")
                               : T(L"← → вибір     Enter натиснути     Пробіл вмк. / вимк.     Esc до бібліотеки", L"← → select     Enter press     Space on / off     Esc library");
    else
        keys = PadHintsShown() ? T(L"{A} відкрити     {Y} вмк. / вимк.     {X} тека мода     {LB} {RB} розділ     {B} закрити", L"{A} open     {Y} on / off     {X} its folder     {LB} {RB} section     {B} close")
                               : T(L"Enter відкрити     Пробіл вмк. / вимк.     Tab розділ     Esc закрити", L"Enter open     Space on / off     Tab section     Esc close");
    if (PadHintsShown()) DrawPadLine(keys, left, bottom + 8, kFaint, 13, right + 24 - left);
    else DrawFitted(keys, left, bottom + 8, kFaint, 13, right - left);
    const float width = right - left;
    if (count == 0) {  // a calm card in the middle that says how to make one
        const float w = width < 640 ? width : 640, x = left + (width - w) / 2, pad = width < 640 ? 22 : 28;
        const int level = HelpLevel(w - 2 * pad, bottom - top - 2 * pad);
        const float h = FolderHelp(0, 0, w - 2 * pad, level, false) + 2 * pad;
        float y = top + (bottom - top - h) / 2;
        if (y < top) y = top;
        FillRoundFramed(x, y, w, h, 12, kRaised, kLine2);  // opaque like the menu's dialog: a frame shows through a see-through fill
        FolderHelp(x + pad, y + pad, w - 2 * pad, level, true);
        return;
    }
    const ModInfo* newer = nullptr;
    for (int i = 0; i < count && !newer; ++i) {
        const ModUpdate* u = ModUpdateOf(ModAt(i)->folder);
        if (u && u->state == kModUpdateAvailable) newer = ModAt(i);
    }
    // The textures' switch at the right of the first line: a mod's textures follow its switch at once (LiveTextures). Up from
    // the first row of tiles reaches it; the mouse reaches it in the mod's view too.
    const wchar_t* liveLabel = T(L"Текстури без перезапуску", L"Textures without a restart");
    const float liveW = TextWidth(liveLabel, 14) + 12 + kSwitchW, liveX = right - liveW;
    const bool liveFocus = g_sel < 0 && !g_detail;
    if (liveFocus) FillRoundFramed(liveX - 10, top - 6, liveW + 20, kSwitchH + 8, 8, kSelected, kAccent, 2.f);
    DrawText(liveLabel, liveX, top, g_cfg.liveTextures ? kText : kMuted, 14);
    Switch(right - kSwitchW, top - 2, g_cfg.liveTextures != 0);
    AddHit(liveX - 10, top - 6, liveW + 20, kSwitchH + 8, kLive);
    const float noteW = width - liveW - 28;
    wchar_t banner[160];
    if (newer && !g_detail) {
        wsprintfW(banner, T(L"Доступне оновлення для: %s", L"An update is available for: %s"), newer->name);
        DrawFitted(banner, left, top, kWarn, 14, noteW);
    } else if (ModsChanged())
        DrawFitted(T(L"Збережено. Діятиме після перезапуску: кнопка внизу зліва або R.", L"Saved. Takes effect after a restart: the button bottom left, or R."), left, top, kWarn, 14, noteW);
    else if (TexturesLive())
        DrawFitted(T(L"Текстури мода змінюються одразу, тексти й файли гри — після перезапуску.", L"A mod's textures change at once, its texts and game files after a restart."), left, top, kMuted, 14, noteW);
    else
        DrawFitted(T(L"Мод, що стоїть раніше, перекриває наступні.", L"An earlier mod wins over the later ones."), left, top, kMuted, 14, noteW);
    if (g_detail) Detail(*ModAt(g_sel), g_sel, left, top + 30, right, bottom);
    else Library(left, top + 30, right, bottom);
}

}  // namespace ui
}  // namespace ufx
