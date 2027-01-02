// The F10 menu and the blocking of the game's own input while it is open.
//
// Layout (1280x720 coordinates): the menu lies over the whole living game, darkened. Eight sections in a line at the top,
// their tabs under them, the settings of the open tab at the left, a card about the chosen one at the right, the keys at the
// bottom. The home page, the tools, the mods, multiplayer, the language and the like are pages of their own (hits.cpp gives
// them their mouse, arrows and pad). A choice from more than three names opens a panel at the right with the list out of the
// way, so that the game is seen while it changes. The photo mode and the quest editor are a narrow panel at the right edge.
// Keys: F10 opens/closes, Up/Down selects, Left/Right changes (on a row of actions it only picks one), Enter toggles, opens
// the choices, takes a typed number or does the action, Delete or Backspace puts the default back (a changed row has a red
// dot), Q/E the section, Tab the tab, Ctrl+F the search, F1 the whole description, V before/after, R a restart, Esc closes.
// A gamepad ([Menu] PadControl) does the same: View + Menu (Create + Options) held together opens and closes, the D-pad or the
// left stick moves and changes (held, it repeats, and a slider speeds up), A / Cross is Enter, B / Circle is Esc, X / Square
// the default, Y / Triangle the search, R3 is F1, LB / RB the section, LT / RT the tab. The hints name the pad's buttons
// while it is used. In the photo mode the right mouse button or L3, held, fades the panel away to show the picture (a peek).
// A change of a setting that has an ini key is written to UltimateFix.ini at once (a slider when the drag ends). Rows
// without a key (most of the photo mode and the cheats) last for the session only.
#include "ui.h"
#include "theme.h"
#include "../recommend.h"
#include "../sites.h"
#include "../story.h"
#include "../menupad.h"
#include "../item_names.h"
#include <mmsystem.h>

namespace ufx {
int RenderScalePercent(int baseW);      // render_scale.cpp: the scale as it is really applied
extern bool g_dpfixPresent;             // main.cpp: DPfix manages the picture, so no preset fits
void XInputRightStick(void* raw);       // xinput_input.cpp
void XInputStickForget();
bool PadHasNoSticks(unsigned id);       // sony_layout.cpp: the WinMM device in this slot has fewer than two axes
unsigned PadAxisCount(unsigned id);
bool PadZCarriesTriggers(unsigned id);  // sony_layout.cpp: Z of this WinMM pad is the shared trigger axis
bool PadIsRawSony(unsigned id);         // sony_layout.cpp: a Sony pad left in its own layout (SonyLayout=0)
namespace ui {
namespace {

volatile bool g_open = false;

enum Kind { kBool, kInt };
// A text in both languages of the menu: Ukrainian and English.
struct Tr {
    const wchar_t* uk;
    const wchar_t* en;
};
bool PadSony();  // below: PlayStation names (a Sony pad, or the icon theme says so)

// The shoulder buttons and triggers in the menu's texts are named after the pad in use: LB RB LT RT on an Xbox pad, L1 R1 L2 R2
// on a Sony one (issue #44: an Xbox player read "aim on L2, fire on R2"). A text that names them the other way is rewritten
// once and kept; a text that already mixes both families (it explains both) is left as it is.
namespace padnames {
inline bool Alnum(wchar_t c) { return (c >= L'0' && c <= L'9') || (c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z'); }
// 0 = not a button name here, 1 = an Xbox name (LB RB LT RT), 2 = a Sony name (L1 R1 L2 R2)
inline int At(const wchar_t* s, const wchar_t* at) {
    if ((at[0] != L'L' && at[0] != L'R') || (at > s && Alnum(at[-1])) || Alnum(at[2])) return 0;
    if (at[1] == L'B' || at[1] == L'T') return 1;
    if (at[1] == L'1' || at[1] == L'2') return 2;
    return 0;
}
struct Slot {
    const wchar_t* from;
    wchar_t* to;
    bool sony;
};
Slot g_slots[128];
int g_count = 0;
SRWLOCK g_lock = SRWLOCK_INIT;

const wchar_t* For(const wchar_t* s) {
    if (!s) return s;
    int have = 0, len = 0;
    for (const wchar_t* p = s; *p; ++p, ++len)
        if (p[1]) have |= At(s, p);
    const bool sony = PadSony();
    if (have != (sony ? 1 : 2)) return s;  // nothing to rename, or both families in one text
    AcquireSRWLockExclusive(&g_lock);
    const wchar_t* out = s;
    int i = 0;
    for (; i < g_count; ++i)
        if (g_slots[i].from == s && g_slots[i].sony == sony) break;
    if (i < g_count) {
        out = g_slots[i].to;
    } else if (g_count < 128) {
        wchar_t* to = (wchar_t*)HeapAlloc(GetProcessHeap(), 0, (size_t)(len + 1) * sizeof(wchar_t));
        if (to) {
            for (int k = 0; k <= len; ++k) to[k] = s[k];
            for (int k = 0; k + 1 < len; ++k) {
                const int kind = At(s, s + k);
                if (kind == 1 && sony) to[k + 1] = s[k + 1] == L'B' ? L'1' : L'2';
                else if (kind == 2 && !sony) to[k + 1] = s[k + 1] == L'1' ? L'B' : L'T';
            }
            g_slots[g_count].from = s;
            g_slots[g_count].to = to;
            g_slots[g_count].sony = sony;
            ++g_count;
            out = to;
        }
    }
    ReleaseSRWLockExclusive(&g_lock);
    return out;
}
}  // namespace padnames

const wchar_t* Tx(const Tr& t) { return padnames::For((g_cfg.language == 1 && t.en) ? t.en : t.uk); }

// "Not in the default ini": GetPrivateProfileIntW gives it back for a missing key (no <climits> here for INT_MIN).
constexpr int kNoDefault = -999999;

struct Item {
    Tr label;
    int* value;
    Kind kind;
    int lo, hi, step;
    bool restart;  // takes effect after the game is restarted
    const wchar_t* section;
    const wchar_t* key;
    void (*apply)();  // called after a change, may be null
    const Tr* names;  // text for the values lo..hi instead of a number (may be null)
    Tr hint;          // description under the list; '\n' separates lines
    Tr group;         // heading shown above this item (uk == null: same group as the previous item)
    const int* presets = nullptr;                 // ready values shown as buttons
    int presetCount = 0;
    const Tr* presetNames = nullptr;              // their names
    void (*format)(int value, wchar_t* out) = nullptr;  // text for the value
    bool resolution = false;                      // typed numbers below 1280 are heights (1080 -> 1920x1080)
    void (*running)(wchar_t* out) = nullptr;      // what actually runs now, when a setting waits for a restart (empty = same)
    int def = kNoDefault;  // the value of the default ini, read once at the first opening (LoadDefaults); kNoDefault = none
    int boot = kNoDefault;  // a restart row: the value this run started with, which is what runs (SnapshotBoot); kNoDefault = none
    bool more = false;             // shown only in the "All" view (menu_layout.h)
    Tr brief = {nullptr, nullptr};  // the line under the name (menu_layout.h)
};

void PerfCornerPicked() {
    g_cfg.panel[kPanelFps].moved = 0;
    SavePanels();
}
const Tr kStatsLookTr[kStatsLooks] = {{L"Докладно", L"In detail"}, {L"Коротко", L"In short"}, {L"Лише графік", L"Only the graph"}};
const Tr kPerfCornerTr[4] = {{L"Угорі ліворуч", L"Top left"}, {L"Угорі праворуч", L"Top right"}, {L"Унизу ліворуч", L"Bottom left"}, {L"Унизу праворуч", L"Bottom right"}};
const Tr kLayerTr[5] = {{L"Кадр гри", L"The picture"}, {L"Сцена", L"Scene"}, {L"Світіння", L"Bloom"}, {L"Розфокус", L"Depth of field"}, {L"Глибина", L"Depth"}};
const Tr kCarTrigTr[4] = {{L"Вимкнено", L"Off"}, {L"Опір", L"Resistance"}, {L"Клік (стінка)", L"Click (a wall)"}, {L"Вібрація", L"Vibration"}};
const Tr kGlyphTr[4] = {{L"Вимкнено", L"Off"}, {L"Авто", L"Auto"}, {L"Xbox", L"Xbox"}, {L"PlayStation", L"PlayStation"}};
const Tr kAntialiasModeTr[2] = {{L"FXAA", L"FXAA"}, {L"SMAA", L"SMAA"}};
const Tr kSharpenModeTr[2] = {{L"Звичайна", L"Unsharp mask"}, {L"Адаптивна (AMD RCAS)", L"Adaptive (AMD RCAS)"}};
const Tr kSmaaQualityTr[3] = {{L"Низька", L"Low"}, {L"Середня", L"Medium"}, {L"Висока", L"High"}};
const Tr kGameAliasTr[3] = {{L"Вимк. (як на PC)", L"Off (as on PC)"}, {L"Як у шейдері гри", L"As in the game's shader"}, {L"Під роздільність 3D", L"For the 3D resolution"}};
const Tr kCarStabilityTr[3] = {{L"Вимкнено", L"Off"}, {L"М'яка", L"Mild"}, {L"Сильна", L"Strong"}};
const Tr kSoftShadowsTr[3] = {{L"Як у грі", L"The game's"}, {L"М'які (16 відліків)", L"Soft (16 taps)"}, {L"Дуже м'які (36 відліків)", L"Softer (36 taps)"}};
const Tr kSoftWidthTr[4] = {{L"Найвужчий (піксель мапи)", L"Narrowest (a map pixel)"}, {L"Вузький", L"Narrow"}, {L"Середній", L"Medium"}, {L"Широкий", L"Wide"}};
const Tr kCarTwoWheelTr[4] = {{L"Як у грі", L"The game's"}, {L"М'яко (10 %)", L"Mild (10 %)"}, {L"Середньо (3 %)", L"Medium (3 %)"}, {L"Сильно (1 %)", L"Strong (1 %)"}};
const Tr kCarCentreTr[4] = {{L"Як у грі", L"The game's"}, {L"Вище на 10 см", L"10 cm higher"}, {L"Вище на 20 см", L"20 cm higher"}, {L"Вище на 30 см", L"30 cm higher"}};
const Tr kCarPressTr[4] = {{L"Вимкнено", L"Off"}, {L"Слабкий (×1,5)", L"Light (x1.5)"}, {L"Середній (×2)", L"Medium (x2)"}, {L"Сильний (×3)", L"Strong (x3)"}};
const Tr kCarSetupTr[3] = {{L"Як у грі", L"The game's"}, {L"Підвіска Xbox 360", L"Xbox 360 suspension"}, {L"Підвіска й шини Xbox 360", L"Xbox 360 suspension and tyres"}};
const Tr kMapOrientTr[3] = {{L"Обертається", L"Rotates"}, {L"Північ угорі", L"North up"}, {L"Південь угорі", L"South up"}};
const Tr kDifficultyTr[3] = {{L"Легка", L"Easy"}, {L"Звичайна", L"Normal"}, {L"Важка", L"Hard"}};
const Tr kSurroundTr[3] = {{L"Вимкнено", L"Off"}, {L"Авто", L"Auto"}, {L"Авто, боки навпаки", L"Auto, sides swapped"}};
const Tr kPhysStepsTr[4] = {{L"Як у грі (до 4)", L"As the game (up to 4)"}, {L"1 крок", L"1 step"}, {L"2 кроки", L"2 steps"}, {L"3 кроки", L"3 steps"}};
const Tr kAoModeTr[2] = {{L"Простий (12 точок)", L"Plain (12 taps)"}, {L"По горизонту, м'який", L"Horizon-based, soft"}};
const Tr kPacingTr[4] = {{L"Вимкнено", L"Off"}, {L"Ліміт 60 к/с", L"Limit 60 fps"}, {L"30 к/с (як Xbox)", L"30 fps (like Xbox)"}, {L"60 к/с, цілі кроки", L"60 fps, whole steps"}};
const Tr kTriggerTestTr[7] = {{L"Вимкнено", L"Off"}, {L"Клік пістолета", L"Pistol click"}, {L"Важкий клік", L"Heavy click"},
                              {L"Автомат: вібрація", L"Machine gun: vibration"}, {L"Опір", L"Resistance"}, {L"Повільна вібрація", L"Slow rumble"},
                              {L"Обидва триґери", L"Both triggers"}};
const Tr kXboxContrastTr[4] = {{L"Вимкнено", L"Off"}, {L"А: як на консолі", L"A: as on the console"}, {L"Б: навколо сірого", L"B: around mid grey"},
                               {L"В: розтяг рівнів", L"C: level stretch"}};
const Tr kXboxChromaTr[3] = {{L"Вимкнено", L"Off"}, {L"А: як на консолі", L"A: as on the console"}, {L"Б: 1 = повний колір", L"B: 1 = full colour"}};
const int kResPresets[5] = {0, 1280, 1920, 2560, 3840};
const Tr kResNames[5] = {{L"Вимкнено", L"Off"}, {L"720p", L"720p"}, {L"1080p", L"1080p"}, {L"2K", L"2K"}, {L"4K", L"4K"}};

// "1920×1080".
// The height an output width gets: always 16:9, as the output module makes it (output_resolution.cpp ignores OutputHeight).
int WantedHeight(int w) { return w * 9 / 16; }
// The height of what runs now: the output module's own, or the game's 720.
int RunningHeight(int runningW) {
    if (g_outputW && g_outputH) return runningW * g_outputH / g_outputW;
    return (runningW * 9 + 8) / 16;
}

void FormatResolution(int w, wchar_t* out) {
    if (w <= 0) {
        lstrcpyW(out, g_cfg.language == 1 ? L"Off" : L"Вимкнено");
        return;
    }
    wsprintfW(out, L"%d×%d", w, WantedHeight(w));
}

// What runs right now, shown when it differs from what is chosen (the output waits for a restart, the scene for a moment).
void RunningOutput(wchar_t* out) {
    out[0] = 0;
    int running = g_outputW ? g_outputW : 1280;
    int wanted = g_cfg.outputWidth ? g_cfg.outputWidth : 1280;
    if (running != wanted) wsprintfW(out, g_cfg.language == 1 ? L"now running: %d×%d" : L"зараз працює: %d×%d", running, RunningHeight(running));
}

void RunningScene(wchar_t* out) {
    out[0] = 0;
    int baseWanted = g_cfg.outputWidth ? g_cfg.outputWidth : 1280;
    int wanted = baseWanted * RenderScalePercent(baseWanted) / 100;
    int running = g_sceneWidth ? g_sceneWidth : (g_outputW ? g_outputW : 1280);
    int baseH = g_cfg.outputWidth ? WantedHeight(baseWanted) : 720;
    int wantedH = wanted * baseH / baseWanted;
    if (running != wanted) wsprintfW(out, g_cfg.language == 1 ? L"will be %d×%d, now %d×%d" : L"буде %d×%d, зараз %d×%d", wanted, wantedH, running, RunningHeight(running));
    else if (!g_cfg.outputWidth && g_cfg.renderScale > 100)  // a roundabout: the scene is drawn big, shrunk to 720p, then stretched
        lstrcpyW(out, g_cfg.language == 1 ? L"tip: set the output to 1080p" : L"порада: поставте вихід 1080p");
    else wsprintfW(out, L"= %d×%d", wanted, wantedH);
}

// "200%  ·  3840×2160": the size of the scene that percent gives.
int g_dollPutPick = 0, g_dollGonePick = 0;
const int kDollValues[1] = {1};
const Tr kDollPutNames[1] = {{L"Поставити", L"Put"}};
const Tr kDollGoneNames[1] = {{L"Прибрати", L"Remove"}};
const Tr kFaceTargetTr[2] = {{L"Йорк", L"York"}, {L"Персонаж", L"The character"}};
void DollPut() {
    g_dollPutPick = 0;
    RequestDoll(1);
    PhotoThaw(120);  // the loader needs the game running
}
void DollGone() {
    g_dollGonePick = 0;
    RequestDoll(2);
    PhotoThaw(6);
}
void DollThaw() { PhotoThaw(6); }
const Tr kPlayAsTr[5] = {{L"Йорк", L"York"}, {L"Емілі", L"Emily"}, {L"Третій (спойлер)", L"The third (spoiler)"}, {L"Четвертий (спойлер)", L"The fourth (spoiler)"}, {L"П'ятий (спойлер)", L"The fifth (spoiler)"}};  // not named in the menu: story spoilers
void PlayAsChanged2() { PhotoThaw(180); }
void PlayAsChanged() { g_cfg.playAsOn = 1; PhotoThaw(180); }  // the model loads from disk
void FormatDoll(int v, wchar_t* out) {
    char name[16];
    if (DollName(v, name)) wsprintfW(out, L"%d %S", v, name);
    else wsprintfW(out, L"%d", v);
}
void FormatMove(int v, wchar_t* out) { wsprintfW(out, L"%s%d.%d", v < 0 ? L"-" : v > 0 ? L"+" : L"", (v < 0 ? -v : v) / 10, (v < 0 ? -v : v) % 10); }
void FormatTenths(int v, wchar_t* out) { wsprintfW(out, L"%d.%d", v / 10, v % 10); }
void FormatStops(int v, wchar_t* out) {
    const int a = v < 0 ? -v : v;
    wsprintfW(out, L"%s%d.%d EV", v < 0 ? L"-" : (v > 0 ? L"+" : L""), a / 10, a % 10);
}

void FormatScale(int v, wchar_t* out) {
    int base = g_cfg.outputWidth ? g_cfg.outputWidth : 1280;
    int baseH = g_cfg.outputWidth ? WantedHeight(base) : 720;
    wsprintfW(out, L"%d%%  ·  %d×%d", v, base * v / 100, baseH * v / 100);
}

const int kScalePresets[5] = {100, 150, 200, 300, 400};
const Tr kScaleNames[5] = {{L"1×", L"1x"}, {L"1,5×", L"1.5x"}, {L"2×", L"2x"}, {L"3×", L"3x"}, {L"4×", L"4x"}};

// ---- Quick quality presets: one click sets the whole picture block (a new output resolution waits for a restart, the rest applies at once).
int g_qualityPick = 0;

void PutValue(int* field, const wchar_t* section, const wchar_t* key, int v) {
    *field = v;
    wchar_t text[16];
    wsprintfW(text, L"%d", v);
    WritePrivateProfileStringW(section, key, text, g_paths.iniFile);
}

// The output cannot be larger than the monitor (a bigger one leaves a white strip in the loading screens): a larger choice is cut back.
void ApplyOutputLimit() {
    int fit = MonitorFitWidth();
    if (g_cfg.outputWidth > fit) {
        Log("menu: output %d is larger than the monitor, set to %d (use the 3D multiple for a bigger picture)", g_cfg.outputWidth, fit);
        PutValue(&g_cfg.outputWidth, L"Graphics", L"OutputWidth", fit);
    }
}

// What the three quality presets set.      light  balanced  quality
const int kPresetRender[3] = {100, 125, 200}, kPresetShadow[3] = {100, 200, 200}, kPresetAniso[3] = {8, 16, 16};
const int kPresetAa[3] = {60, 40, 0}, kPresetSharp[3] = {20, 20, 25}, kPresetAo[3] = {0, 40, 50}, kPresetBlur[3] = {0, 1, 1};

// The preset the settings are now (0..2), or 3: the player's own.
int CurrentPreset() {
    if (g_dpfixPresent) return 3;
    for (int i = 0; i < 3; ++i)
        if (g_cfg.outputWidth == MonitorFitWidth() && g_cfg.renderScale == kPresetRender[i] && g_cfg.shadowScale == kPresetShadow[i] &&
            g_cfg.anisotropy == kPresetAniso[i] && g_cfg.antialias == kPresetAa[i] && g_cfg.sharpen == kPresetSharp[i] &&
            g_cfg.ambientOcclusion == kPresetAo[i] && g_cfg.keepBlurLook == kPresetBlur[i])
            return i;
    return 3;
}

void ApplyQuality() {
    int q = g_qualityPick;
    g_qualityPick = 0;
    if (q < 1 || q > 3) return;
    const int* render = kPresetRender;
    const int* shadow = kPresetShadow;
    const int* aniso = kPresetAniso;
    const int* aa = kPresetAa;
    const int* sharp = kPresetSharp;
    const int* ao = kPresetAo;
    const int* blur = kPresetBlur;
    int i = q - 1;
    PutValue(&g_cfg.outputWidth, L"Graphics", L"OutputWidth", MonitorFitWidth());  // the monitor: the upscale is the 3D multiplier
    PutValue(&g_cfg.outputHeight, L"Graphics", L"OutputHeight", 0);
    PutValue(&g_cfg.renderScale, L"Graphics", L"RenderScale", render[i]);
    PutValue(&g_cfg.shadowScale, L"Graphics", L"ShadowScale", shadow[i]);
    PutValue(&g_cfg.anisotropy, L"Graphics", L"Anisotropy", aniso[i]);
    PutValue(&g_cfg.antialias, L"Graphics", L"Antialias", aa[i]);
    PutValue(&g_cfg.sharpen, L"Graphics", L"Sharpen", sharp[i]);
    PutValue(&g_cfg.ambientOcclusion, L"Graphics", L"AmbientOcclusion", ao[i]);
    PutValue(&g_cfg.keepBlurLook, L"Graphics", L"KeepBlurLook", blur[i]);
    PutValue(&g_cfg.framePacing, L"Time", L"FramePacing", 0);
    ApplyGraphicsTweaks();
    Log("menu: quality preset %d applied (%s)", q, LiveBuffers() ? "at once, only a new output resolution needs a restart" : "resolution, shadows and blur need a restart");
}

#define NOTR {nullptr, nullptr}

// ---- "Restore defaults" button, the last row of every settings page: puts this page's settings back to the values of
// the default ini (stored in the DLL).
int g_resetPick = 0;
const int kResetValues[2] = {1, 2};
const Tr kResetNames[2] = {{L"Ця сторінка", L"This page"}, {L"Усі налаштування", L"Everything"}};
void ResetPageDefaults();
#define RESET_ITEM \
    {{L"Відновити типові налаштування", L"Restore default settings"}, &g_resetPick, kInt, 0, 2, 1, false, nullptr, nullptr, ResetPageDefaults, nullptr, \
     {L"Повертає налаштування до типових: тільки цієї сторінки або всіх. Перед цим мод запитає підтвердження. Те, що потребує перезапуску, діятиме після нього. Свої значення збережіть, скопіювавши UltimateFix.ini.", \
      L"Puts settings back to their defaults: this page only or all of them. You are asked to confirm first. Anything that needs a restart takes effect after it. To keep your own values, copy UltimateFix.ini first."}, \
     {L"Типові", L"Defaults"}, kResetValues, 2, kResetNames, nullptr, false},


// The quality presets as a row of the first page: what the three set, then the notice that says what waits for a restart.
const int kQualityValues[3] = {1, 2, 3};
const Tr kQualityNames[3] = {{L"Легкий", L"Light"}, {L"Баланс", L"Balanced"}, {L"Якість", L"Quality"}};
void QualityPicked() {
    if (!g_qualityPick) return;
    ApplyQuality();
    wchar_t output[96];
    RunningOutput(output);
    if (!LiveBuffers())
        ShowNotice(L"Якість графіки застосовано", L"Graphics quality applied", L"Роздільність, тіні й розмиття зміняться після перезапуску гри.",
                   L"Resolution, shadows and blur change after the game is restarted.", 6);
    else if (output[0])
        ShowNotice(L"Якість графіки застосовано", L"Graphics quality applied", L"Вихідна роздільність зміниться після перезапуску гри, решта вже діє.",
                   L"The output resolution changes after the game is restarted, the rest is on already.", 6);
    else
        ShowNotice(L"Якість графіки застосовано", L"Graphics quality applied", L"Усе вже діє, перезапуск не потрібен.", L"All of it is on already, no restart is needed.", 4);
}
// The preset the video card is good for, -1 while its name is not known (or DPfix runs).
int SuggestedPreset() {
    static int known = -2;
    if (known == -2) {
        char card[96];
        VideoCardName(card, 96);
        if (g_dpfixPresent) known = -1;
        else if (card[0]) known = recommend::Preset(card, MonitorFitWidth());
    }
    return known == -2 ? -1 : known;
}

Item g_pageDisplay[] = {
    {{L"Якість графіки", L"Graphics quality"}, &g_qualityPick, kInt, 0, 3, 1, false, nullptr, nullptr, QualityPicked, nullptr,
     {L"Ставить усю графіку одним вибором. Легкий: 3D 1×, тіні 100 %, анізотропія 8×. Баланс: 3D 1,25×, тіні 200 %, затінення в кутках, анізотропія 16×. Якість: 3D 2×, тіні 200 %, затінення в кутках, анізотропія 16×. Стрілки вибирають, Enter застосовує. Діє одразу; перезапуску потребує лише нова вихідна роздільність.",
      L"Sets all of the graphics with one choice. Light: 3D 1x, shadows 100 %, anisotropy 8x. Balanced: 3D 1.25x, shadows 200 %, ambient occlusion, anisotropy 16x. Quality: 3D 2x, shadows 200 %, ambient occlusion, anisotropy 16x. The arrows pick, Enter applies. It works at once; only a new output resolution needs a restart."},
     NOTR, kQualityValues, 3, kQualityNames, nullptr, false},
    {{L"Режим без рамки", L"Borderless window"}, &g_cfg.borderless, kBool, 0, 1, 1, false, L"Display", L"Borderless", nullptr, nullptr,
     {L"Вікно без рамки на весь екран: миттєвий Alt+Tab, без зміни режиму екрана.", L"A window without a border over the whole screen: instant Alt+Tab, no screen mode change."},
     {L"Вікно", L"Window"}},
    {{L"Розтягувати картинку на весь екран", L"Stretch the picture to the screen"}, &g_cfg.scaleToWindow, kBool, 0, 1, 1, false, L"Display", L"ScaleToWindow", nullptr, nullptr,
     {L"Картинка 16:9 розтягується на вікно без рамки зі збереженням пропорцій (чорні смуги на інших моніторах). Вимкнено: гра сама розтягує картинку на все вікно, не зберігаючи пропорцій.", L"The 16:9 picture fills the borderless window keeping its proportions (black bars on other monitors). Off: the game itself stretches the picture over the whole window without keeping the proportions."}, NOTR},
    {{L"Ховати курсор миші", L"Hide the mouse cursor"}, &g_cfg.hideCursor, kBool, 0, 1, 1, false, L"Display", L"HideCursor", nullptr, nullptr,
     {L"Курсор не показується над вікном гри. У меню F10 він видимий, поки меню керують не ґеймпадом (тоді він з'являється з першим рухом миші).", L"The cursor is hidden over the game window. In the F10 menu it is visible unless the menu is used with a gamepad (then it comes back as soon as the mouse moves)."}, NOTR},
    {{L"Вимкнути масштабування Windows (DPI)", L"Disable Windows scaling (DPI)"}, &g_cfg.dpiAware, kBool, 0, 1, 1, true, L"Display", L"DpiAware", nullptr, nullptr,
     {L"Потрібно на екранах із масштабом 125% і більше, інакше вікно виходить розмитим.", L"Needed on screens scaled 125% or more, otherwise the window is blurry."},
     {L"Система", L"System"}},
    {{L"Журнал показу (діагностика)", L"Display log (diagnostics)"}, &g_cfg.displayDebug, kBool, 0, 1, 1, false, L"Display", L"Debug", nullptr, nullptr,
     {L"У режимі без рамки пише в журнал перші кадри й кожну зміну способу показу (з розміром буфера), а завжди: розміри вікна протягом 4 секунд після кожного натискання Esc. Для пошуку проблем із показом.", L"In the borderless window, writes the first frames and every change of the way the picture is presented (with the buffer size) to the log, and always the window geometry for 4 seconds after each Esc press. For tracking down display problems."}, NOTR},
    {{L"Непрозорість панелі меню, %", L"Menu panel opacity, %"}, &g_cfg.menuOpacity, kInt, 20, 100, 5, false, L"Menu", L"Opacity", nullptr, nullptr,
     {L"Чим менше, тим більше крізь меню видно гру. Текст лишається чітким. Змінюється одразу.", L"The lower, the more of the game shows through the menu. The text stays sharp. Changes at once."},
     {L"Вигляд меню", L"Look of the menu"}},
    {{L"Анімація меню", L"Menu animation"}, &g_cfg.menuAnimations, kBool, 0, 1, 1, false, L"Menu", L"Animations", nullptr, nullptr,
     {L"Меню з'являється плавно, повзунок перемикача пересувається. Вимкнено: усе змінюється миттєво. Закривається меню завжди одразу.",
      L"The menu fades in, the knob of a switch slides across. Off: everything changes at once. The menu always closes at once."}, NOTR},
    {{L"Керування меню ґеймпадом", L"Gamepad control of the menu"}, &g_cfg.menuPadControl, kBool, 0, 1, 1, false, L"Menu", L"PadControl", nullptr, nullptr,
     {L"Меню F10 працює й на ґеймпаді: View + Menu разом (на DualSense Create + Options) відкриває і закриває його, хрестовина або лівий стік ходять, A / хрестик вибирає, B / коло закриває, LB / RB (L1 / R1) перемикають розділ, LT / RT вкладку, X / квадрат повертає типове (у бібліотеці модів відкриває теку мода), Y / трикутник відкриває пошук, R3 показує весь опис, L3 порівнює картинку до й після, а затиснутий у фоторежимі ховає панель, щоб побачити кадр. Гра в цей час ґеймпада не бачить. Діє з наступного відкриття меню.",
      L"The F10 menu also works on a gamepad: View + Menu together (Create + Options on a DualSense) opens and closes it, the D-pad or the left stick moves, A / Cross picks, B / Circle closes, LB / RB (L1 / R1) switch the section, LT / RT the tab, X / Square restores the default (in the mods' library it opens a mod's folder), Y / Triangle opens the search, R3 shows the whole description, L3 compares the picture before and after and, held in the photo mode, hides the panel to show the picture. The game does not see the pad meanwhile. Takes effect the next time the menu opens."}, NOTR},
    {{L"Перевіряти оновлення", L"Check for updates"}, &g_cfg.checkUpdates, kBool, 0, 1, 1, true, L"Menu", L"CheckUpdates", nullptr, nullptr,
     {L"На старті один анонімний запит до GitHub: чи вийшла нова версія. Якщо так, плашка на старті й сторінка «Про мод» пропонують F9: мод сам завантажить її, замінить X3DAudio1_7.dll та іконки й перезапустить гру. Налаштування, моди й копії збережень лишаються.",
      L"One anonymous request to GitHub at the start: is a new version out. If so, the start card and the About page offer F9: the mod downloads it, replaces X3DAudio1_7.dll and the icons and restarts the game. Settings, mods and save backups stay."}, NOTR},
    {{L"Панель статистики кадру", L"Frame statistics panel"}, &g_cfg.frameStats, kBool, 0, 1, 1, false, L"Debug", L"FrameStats", nullptr, nullptr,
     {L"Панель справа вгорі: кадри за секунду, частота екрана, графік останніх кадрів (червоний стовпчик: кадр, помітно довший за середній), найгірший кадр із 30, на що пішов час кадру, процесор, відеокарта й пам'ять. «Виведення кадру» — драйвер, очікування відеокарти й екрана. Поки меню відкрите, видно лише головне з панелі.",
      L"A panel top right: frames per second, the screen's refresh rate, a graph of the last frames (a red bar: a frame clearly longer than average), the worst frame of 30, where the frame time went, the processor, the video card and the memory. \"Showing the frame\" is the driver, waiting for the video card and the screen. While the menu is open only the main part shows."}, {L"Діагностика", L"Diagnostics"}},
    {{L"Вигляд панелі статистики", L"Look of the statistics panel"}, &g_cfg.statsCompact, kInt, 0, 2, 1, false, L"Debug", L"FrameStatsCompact", nullptr, kStatsLookTr,
     {L"Докладно: графік, частини кадру й комп'ютер. Коротко: один рядок із кадрами за секунду, графіком, часом кадру, найгіршим кадром і температурою відеокарти (її видно лише на NVIDIA). Лише графік: швидкість і графік без решти.",
      L"In detail: the graph, the parts of a frame and the computer. In short: one line with the frames per second, the graph, the frame time, the worst frame and the video card's temperature (known only on NVIDIA). Only the graph: the rate and the graph, nothing else."}, NOTR},
    {{L"Розкладка часу кадру в журнал", L"Frame time breakdown in the log"}, &g_cfg.frameProfile, kBool, 0, 1, 1, false, L"Debug", L"FrameProfile", nullptr, nullptr,
     {L"Щодесять секунд у ufx.log з'являється, на що пішов середній і найгірший кадр: оновлення світу гри (і фізика в ньому), малювання (і виклики малювання в ньому), робота самого мода, очікування обмежувача кадрів і показ кадру, а також скільки викликів малювання в кадрі й наскільки зайнятий процесор. У грі нічого не змінює. Щоб знайти, що гальмує: увімкніть, пограйте кілька хвилин там, де повільно, і надішліть UltimateFix\\ufx.log.",
      L"Every ten seconds ufx.log gets what an average frame and the worst frame were spent on: the game's world update (and the physics in it), the drawing (and the draw calls in it), the mod's own work, the frame limit's wait and showing the frame, with the number of draw calls a frame and how busy the processor was. Changes nothing in the game. To find what is slow: switch it on, play a few minutes where it is slow and send UltimateFix\\ufx.log."}, {L"Діагностика", L"Diagnostics"}},
    {{L"Показувати FPS і час кадру", L"Show FPS and frame time"}, &g_cfg.perfOverlay, kBool, 0, 1, 1, false, L"Debug", L"PerfOverlay", nullptr, nullptr,
     {L"У кутку: FPS, час кадру, скільки Present чекає (чим більше, тим сильніше впирається відеокарта) і скільки відеокарта витрачає на проходи мода (SSAO, фільтри). Для пошуку, що гальмує.", L"In the corner: FPS, frame time, how long Present waits (the more, the more the video card is the limit) and how much video time the mod's passes take (SSAO, filters). For finding what slows things down."}, {L"Діагностика", L"Diagnostics"}},
    {{L"Де показувати FPS", L"Where the FPS panel sits"}, &g_cfg.perfCorner, kInt, 0, 3, 1, false, L"Debug", L"PerfOverlayCorner", PerfCornerPicked, kPerfCornerTr,
     {L"Кут екрана для панелі FPS (вибір кута скасовує перетягування). Угорі ліворуч вона лягає на смуги здоров'я гри; угорі праворуч стає під панель статистики кадру, якщо та ввімкнена.", L"The corner of the screen for the FPS panel (picking one forgets a dragged place). In the top left one it lies over the game's health bars; in the top right one it goes under the frame statistics panel when that is on."}, NOTR},
    {{L"Лише FPS і час кадру", L"Only FPS and frame time"}, &g_cfg.perfCompact, kBool, 0, 1, 1, false, L"Debug", L"PerfOverlayCompact", nullptr, nullptr,
     {L"Маленька панель з одним рядком замість трьох.", L"A small panel with one line instead of three."}, NOTR},
    RESET_ITEM
};
constexpr int kFilterCountForMenu = 18;  // kFilterCount of the photo page below (14 filters + 4 own presets)
void FormatFilterForMenu(int v, wchar_t* out);

Item g_pageGraphics[] = {
    {{L"Вихідна роздільність", L"Output resolution"}, &g_cfg.outputWidth, kInt, 0, 3840, 320, true, L"Graphics", L"OutputWidth", ApplyOutputLimit, nullptr,
     {L"Реальна роздільність картинки й чіткого інтерфейсу: типово розмір вашого монітора, і більше за монітор не дозволено (інакше під час завантаження внизу біла смужка). Якщо хочете чіткішу картинку, обирайте «Роздільність 3D» (множник): сцена рахується більшою й стискається до монітора.\nЩоб ввести своє значення, натисніть Enter на цьому пункті й введіть ширину (або висоту, наприклад 1080). Вимк. = як у грі (1280×720).",
      L"The real resolution of the picture and the sharp interface: by default the size of your monitor, and more than the monitor is not allowed (otherwise a white strip appears at the bottom in loading screens). For a sharper picture choose the 3D resolution (multiple): the scene is computed bigger and shrunk to the monitor.\nTo type your own value, press Enter on this row and type a width (or a height, e.g. 1080). Off = as the game (1280×720)."},
     {L"Роздільність", L"Resolution"}, kResPresets, 5, kResNames, FormatResolution, true, RunningOutput},
    {{L"Роздільність 3D", L"3D resolution"}, &g_cfg.renderScale, kInt, 100, 400, 25, true, L"Graphics", L"RenderScale", nullptr, nullptr,
     {L"Суперсемплінг сцени: 1× = рівно розмір виходу, 2× = вдвічі більше за шириною й висотою (при виході 1920 це точно 2×2, найчистіше), 3× дуже важко, 4× ще майже вдвічі важче й забирає багато відеопам'яті. 2× — це 4 відліки на кожен піксель екрана: та сама ідея, що в DLAA, але без шлейфів за рухомим. Унизу картки видно, який розмір сцени вийде.\nСцена обмежена 7680 пікселями завширшки. Інший множник: Enter, «Своє значення» і число у відсотках (100–400).",
      L"Supersampling of the scene: 1x = exactly the output size, 2x = twice the width and height (with a 1920 output exactly 2x2, the cleanest), 3x is very heavy, 4x nearly twice as heavy again and takes a lot of video memory. 2x means 4 samples for every screen pixel: the idea behind DLAA, without trails behind moving things. The foot of the card shows the size of the scene that comes out.\nThe scene is limited to 7680 pixels wide. Another multiple: Enter, \"Your own value\" and a percentage (100-400)."},
     {L"Множник від виходу", L"Multiple of the output"}, kScalePresets, 5, kScaleNames, FormatScale, false, RunningScene},
    {{L"Збільшувати буфери розмиття й свічення", L"Enlarge blur and bloom buffers"}, &g_cfg.scalePostBuffers, kBool, 0, 1, 1, true, L"Graphics", L"ScalePostBuffers", nullptr, nullptr,
     {L"Розмиття та свічення (bloom) рахуються в тій самій роздільності, що й сцена, а не в оригінальній.", L"Blur and bloom are computed at the resolution of the scene, not the original one."}, NOTR},
    {{L"Розмір мап тіней, % (100 = оригінал)", L"Shadow map size, % (100 = original)"}, &g_cfg.shadowScale, kInt, 100, 400, 100, true, L"Graphics", L"ShadowScale", nullptr, nullptr,
     {L"Чіткість тіней: 200 = 1024/2048, 400 = 2048/4096. Більше значення: більше відеопам'яті.", L"Shadow sharpness: 200 = 1024/2048, 400 = 2048/4096. More: more video memory."},
     {L"Тіні", L"Shadows"}},
    {{L"Глибина тіней 32-біт", L"32-bit shadow depth"}, &g_cfg.shadowPrecision, kBool, 0, 1, 1, true, L"Graphics", L"ShadowPrecision", nullptr, nullptr,
     {L"Прибирає смуги й «танцюючі» краї тіней (як у DPfix і ZachFix). Якщо тіні зникли чи стали жорсткими, вимкніть.", L"Removes banding and dancing shadow edges (as DPfix and ZachFix do). If shadows vanish or turn hard, turn it off."}, NOTR},
    {{L"Розмиття не меншає з роздільністю", L"Keep blur size at high resolution"}, &g_cfg.keepBlurLook, kBool, 0, 1, 1, true, L"Graphics", L"KeepBlurLook", nullptr, nullptr,
     {L"Свічення, глибина різкості й розмиття лишаються такими ж за розміром на екрані, як у 720p. Без цього при більшій роздільності 3D вони стають вужчими.", L"Bloom, depth of field and blur keep the same size on screen as at 720p. Without it they get narrower with a higher 3D resolution."},
     {L"Чіткість і вигляд", L"Sharpness and look"}},
    {{L"Затінення в кутках (SSAO), %", L"Ambient occlusion (SSAO), %"}, &g_cfg.ambientOcclusion, kInt, 0, 100, 10, false, L"Graphics", L"AmbientOcclusion", nullptr, nullptr,
     {L"Притемнює щілини й місця, де предмети стикаються. Рахується з буфера глибини гри. Змінюється одразу. Починайте з 40–60.", L"Darkens creases and contact areas. Computed from the game's depth buffer. Changes at once. Start with 40–60."},
     {L"Чіткість і вигляд", L"Sharpness and look"}},
    {{L"Радіус затінення, пікселів", L"Occlusion radius, pixels"}, &g_cfg.aoRadius, kInt, 2, 40, 2, false, L"Graphics", L"AoRadius", nullptr, nullptr,
     {L"Наскільки далеко від кута шукається перекриття (при 720p; на більших роздільностях росте пропорційно). Для простого способу більше за 20 не діє.", L"How far from a corner occlusion is searched (at 720p; scales up with the resolution). The plain way stops at 20."}, NOTR},
    {{L"Спосіб затінення", L"Occlusion method"}, &g_cfg.aoMode, kInt, 0, 1, 1, false, L"Graphics", L"AoMode", nullptr, kAoModeTr,
     {L"По горизонту (типово): 8 напрямків і розмиття з урахуванням глибини, м'які тіні в кутах і під предметами, без смуг навіть на великому радіусі; трохи важчий. Простий: старий спосіб, 12 точок без розмиття. Змінюється одразу.",
      L"Horizon-based (default): 8 directions and a depth-aware blur, soft shade in corners and under objects, no stripes even at a large radius; a little heavier. Plain: the old way, 12 taps without a blur. Changes at once."}, NOTR},
    {{L"Показати лише затінення (перевірка)", L"Show the occlusion only (check)"}, &g_cfg.aoView, kBool, 0, 1, 1, false, nullptr, nullptr, nullptr, nullptr,
     {L"Замість картинки гри видно тільки затінення: біле = без затінення, темне = затінено. Так видно, чи смужка чи пляма від затінення, чи від самої гри. Лише для перевірки, у файл не пишеться.",
      L"Instead of the game's picture only the occlusion shows: white = none, dark = shaded. It tells whether a strip or a spot comes from the occlusion or from the game itself. For checking only, not saved."}, NOTR},
    {{L"Згладжування країв, %", L"Edge smoothing, %"}, &g_cfg.antialias, kInt, 0, 100, 10, false, L"Graphics", L"Antialias", nullptr, nullptr,
     {L"Прибирає «драбинки» на краях. Власний фільтр гри (рядок «Власний фільтр країв гри») на PC вимкнений. Змінюється одразу. Спосіб обирається рядком нижче: з FXAA поєднуйте з різкістю 20–30, бо воно трохи розмиває; зі SMAA ставте 100.", L"Removes jagged edges. The game's own filter (the 'The game's own edge filter' row) is off on PC. Changes at once. The method is chosen in the row below: with FXAA combine it with sharpening 20–30, since it blurs slightly; with SMAA set 100."},
     {L"Чіткість і вигляд", L"Sharpness and look"}},
    {{L"Спосіб згладжування", L"Smoothing method"}, &g_cfg.antialiasMode, kInt, 0, 1, 1, false, L"Graphics", L"AntialiasMode", nullptr, kAntialiasModeTr,
     {L"FXAA: швидке, але трохи розмиває всю картинку. SMAA: знаходить самі «драбинки» на межах предметів і вирівнює лише їх, тож текстури й текст лишаються чіткішими; трохи важче для відеокарти. Діє, коли «Згладжування країв» більше 0. Якщо SMAA не запуститься на вашій відеокарті, мод сам повернеться до FXAA (цей рядок теж перемкнеться на FXAA) і запише причину в журнал. Змінюється одразу. У грі ще не перевірено.", L"FXAA: fast, but blurs the whole picture slightly. SMAA: finds the jagged steps on the borders of objects and straightens only them, so textures and text stay sharper; a little heavier for the video card. Works while 'Edge smoothing' is above 0. If SMAA cannot start on your video card, the mod goes back to FXAA by itself (this row switches to FXAA too) and writes the reason to the log. Changes at once. Not yet verified in the game."}, NOTR},
    {{L"Якість SMAA", L"SMAA quality"}, &g_cfg.smaaQuality, kInt, 0, 2, 1, false, L"Graphics", L"SmaaQuality", nullptr, kSmaaQualityTr,
     {L"Наскільки далеко вздовж межі шукається її кінець: низька близько 8 пікселів, середня 16, висока 32. Що далі, то рівніші майже горизонтальні й майже вертикальні лінії (дахи, дроти, край дороги). Діє лише зі способом SMAA. Змінюється одразу; під час перемикання гра може на мить пригальмувати.", L"How far along a border its end is looked for: low about 8 pixels, medium 16, high 32. The farther, the smoother nearly horizontal and nearly vertical lines get (roofs, wires, the edge of the road). Only with the SMAA method. Changes at once; the game may hitch for a moment when you switch."}, NOTR},
    {{L"Власний фільтр країв гри", L"The game's own edge filter"}, &g_cfg.gameAlias, kInt, 0, 2, 1, false, L"Graphics", L"GameAliasFilter", nullptr, kGameAliasTr,
     {L"Власний фільтр самої гри, який вона ніколи не вмикає: у шейдера фінальної картинки є варіант, що бере кожен піксель сцени з чотирьох точок навскіс навколо нього й усереднює їх (м'якші краї, менше мерехтіння). PC-версія досі щокадру рахує для нього зсув, але вибирає варіант без нього. Чи малювала з ним версія для Xbox 360, не підтверджено. Вимк. = як на PC. Як у шейдері гри: зсув, який рахує гра, картинка трохи м'якша. Під роздільність 3D: ті самі чотири точки на чверть пікселя екрана; найбільше дає з «Роздільністю 3D» понад 1× (менше мерехтять дроти, паркани й краї дахів), на 1× картинка лише трохи м'якшає. Працює і з «Виглядом Xbox 360». Змінюється одразу. У грі ще не перевірено.",
      L"The game's own filter that it never switches on: the shader of the final picture has a variant that takes every scene pixel from four diagonal points around it and averages them (softer edges, less shimmer). The PC version still computes its offset every frame but picks the variant without it. Whether the Xbox 360 version drew with it is not confirmed. Off = as on PC. As in the game's shader: the offset the game computes, a slightly softer picture. For the 3D resolution: the same four points a quarter of a screen pixel apart; it does the most with a '3D resolution' above 1x (wires, fences and roof edges shimmer less), at 1x the picture only gets slightly softer. Works with the 'Xbox 360 look' too. Changes at once. Not yet verified in the game."}, NOTR},
    {{L"Різкість фінальної картинки, %", L"Sharpening of the final picture, %"}, &g_cfg.sharpen, kInt, 0, 100, 10, false, L"Graphics", L"Sharpen", nullptr, nullptr,
     {L"Підвищення різкості готового кадру. Спосіб обирається рядком нижче. Починайте з 30–50; звичайна різкість понад це дає ореоли, з адаптивною вони значно слабші. Змінюється одразу.", L"Sharpens the finished frame. The method is chosen in the row below. Start with 30–50; the unsharp mask gives halos above that, the adaptive one keeps them much weaker. Changes at once."},
     {L"Чіткість і вигляд", L"Sharpness and look"}},
    {{L"Спосіб різкості", L"Sharpening method"}, &g_cfg.sharpenMode, kInt, 0, 1, 1, false, L"Graphics", L"SharpenMode", nullptr, kSharpenModeTr,
     {L"Адаптивна (типово): наш код алгоритму RCAS з AMD FidelityFX FSR 1. Нерізкі дрібні деталі підсилює на повну, а контрастні краї (гілки на тлі неба, дроти) лише трохи, тож навколо них немає світлих ореолів, а шум і зерно не підсилюються. Найкраще разом із «Роздільністю 3D» 150–200%. Звичайна: стара різкість, однаково підсилює всі краї. Сила: рядок вище. Якщо адаптивна не запуститься на вашій відеокарті, мод сам повернеться до звичайної (цей рядок теж перемкнеться) і запише причину в журнал. Змінюється одразу. У грі ще не перевірено.",
      L"Adaptive (default): our own code of the RCAS algorithm from AMD FidelityFX FSR 1. Soft fine detail gets the full strength and contrasty edges (branches against the sky, wires) only a little, so they get no bright halos, and noise and grain are not raised. Best with a '3D resolution' of 150–200%. Unsharp mask: the old sharpening, it pushes every edge the same. Strength: the row above. If the adaptive one cannot start on your video card, the mod goes back to the unsharp mask by itself (this row switches too) and writes the reason to the log. Changes at once. Not yet verified in the game."}, NOTR},
    {{L"Фільтри під інтерфейсом", L"Filters under the interface"}, &g_cfg.filtersUnderHud, kBool, 0, 1, 1, false, L"Graphics", L"FiltersUnderHud", nullptr, nullptr,
     {L"Згладжування, різкість і «Вигляд кадру в грі» діють лише на 3D-картинку, ще до того, як гра малює свій інтерфейс: субтитри, значки, мапа й меню гри лишаються чіткими, без ореолів і розмиття (на консолі інтерфейс теж не фільтрувався). Гамма телевізора й повзунки фоторежиму, як і раніше, діють на весь кадр. Кадри без 3D-картинки гри (титульний екран, завантаження, відео) фільтруються цілими, як раніше. Вимкнено: усе на готовому кадрі разом з інтерфейсом. Змінюється одразу. У грі ще не перевірено.",
      L"Smoothing, sharpening and 'Look of the picture in play' apply to the 3D picture only, before the game draws its interface: subtitles, icons, the map and the game's menus stay sharp, with no halos or blur (the console never filtered its interface either). The TV gamma and the photo mode sliders still cover the whole frame. Frames without the game's 3D picture (title screen, loading, videos) are filtered whole as before. Off: everything on the finished frame with the interface. Changes at once. Not yet verified in the game."}, NOTR},
    {{L"Сила світіння (bloom), %", L"Glow (bloom), %"}, &g_cfg.bloomStrength, kInt, 0, 300, 10, false, L"Graphics", L"BloomStrength", nullptr, nullptr,
     {L"Власне світіння гри навколо яскравих місць. 100 = як у грі, 0 = вимкнено, більше = сильніше. Змінюється одразу.",
      L"The game's own glow around bright spots. 100 = as the game, 0 = off, more = stronger. Changes at once."}, NOTR},
    {{L"Плавне світіння й розфокус", L"Smooth glow and depth of field"}, &g_cfg.smoothBloom, kBool, 0, 1, 1, false, L"Graphics", L"SmoothBloom", nullptr, nullptr,
     {L"Свічення (bloom) навколо ламп і фар та розмиття глибини різкості гра рахує в малих буферах і розтягує на екран одним простим відліком, тому на 1440p і 4K їхні краї мають квадратні сходинки. Мод читає ці буфери плавним бікубічним фільтром (чотири відліки замість одного): ореоли й розмиті краї стають круглими й рівними. Яскравість та сама, світіння трохи ширше. Найбільше дає з вимкненим «Збільшувати буфери розмиття й свічення»: з ним буфери вже більші й сходинки менші. Фінальну картинку тоді малює копія шейдера гри, як для «Вигляду Xbox 360»; без нього кольори лишаються як на PC. Покращення, на консолі такого не було. Змінюється одразу. У грі ще не перевірено.",
      L"The game computes the glow (bloom) around lamps and headlights and the blur of its depth of field in small buffers and stretches them over the screen with one plain tap, so at 1440p and 4K their edges show square steps. The mod reads these buffers with a smooth bicubic filter (four taps instead of one): halos and blurred edges become round and even. The same brightness, a slightly wider glow. It does the most with 'Enlarge blur and bloom buffers' off: with it the buffers are already larger and the steps smaller. The final picture is then drawn by a copy of the game's shader, as for the 'Xbox 360 look'; without that look the colours stay as on PC. An improvement, the console did not have it. Changes at once. Not yet verified in the game."}, NOTR},
    {{L"Дизеринг проти смуг", L"Dither against banding"}, &g_cfg.dither, kBool, 0, 1, 1, false, L"Graphics", L"Dither", nullptr, nullptr,
     {L"Гра записує фінальну картинку з 8 бітами на колір, тому плавні переходи (нічне небо, туман, темні кімнати, краї ореолів) розпадаються на смуги-сходинки. Мод перед цим записом додає дуже дрібний нерухомий шум на пів рівня яскравості: смуги зникають, а сам шум не видно як зернистість (він не рухається від кадру до кадру). Чисто чорне й чисто біле не змінюються. З «Виглядом Xbox 360» той самий шум додається ще й після гамми телевізора, яка знову розтягує темні рівні. Фінальну картинку тоді малює копія шейдера гри, як для «Плавного світіння й розфокусу»; без «Вигляду Xbox 360» кольори лишаються як на PC. Покращення, на консолі такого не було. Змінюється одразу. У грі ще не перевірено.",
      L"The game stores the final picture with 8 bits per colour, so smooth gradients (a night sky, fog, dark rooms, the edges of halos) break into stepped bands. Right before that write the mod adds a very fine, still noise of half a brightness level: the bands go away, and the noise itself does not show as grain (it does not move from frame to frame). Pure black and pure white do not change. With the 'Xbox 360 look' the same noise is also added after the TV gamma, which stretches the dark levels apart again. The final picture is then drawn by a copy of the game's shader, as for 'Smooth glow and depth of field'; without the 'Xbox 360 look' the colours stay as on PC. An improvement, the console did not have it. Changes at once. Not yet verified in the game."}, NOTR},
    {{L"Експозиція (яскравість сцени)", L"Exposure (scene brightness)"}, &g_cfg.exposureComp, kInt, -30, 30, 1, false, L"Graphics", L"ExposureComp", nullptr, nullptr,
     {L"Поправка до автоекспозиції гри в кроках діафрагми: +1.0 удвічі яскравіше, -1.0 удвічі темніше. Гра й далі сама підлаштовується під світло. Змінюється одразу.",
      L"A correction to the game's auto exposure in stops: +1.0 twice as bright, -1.0 half as bright. The game still adapts to the light by itself. Changes at once."},
     NOTR, nullptr, 0, nullptr, FormatStops},
    {{L"Вигляд кадру в грі", L"Look of the picture in play"}, &g_cfg.gameLook, kInt, 0, kFilterCountForMenu - 1, 1, false, L"Graphics", L"GameLook", nullptr, nullptr,
     {L"Фільтр фоторежиму, що діє весь час, не лише у фоторежимі: тепла, холодна, кіно, плівка, нуар, ваші пресети «Мій 1..4» тощо. «Без» = картинка гри. У фоторежимі діють його власні повзунки. Змінюється одразу.",
      L"A photo mode filter that stays on all the time, not only in photo mode: warm, cold, cinema, film, noir, your presets \"Mine 1..4\" and more. \"None\" = the game's picture. In photo mode its own sliders apply. Changes at once."},
     NOTR, nullptr, 0, nullptr, FormatFilterForMenu},
    {{L"Анізотропна фільтрація текстур (макс.)", L"Anisotropic texture filtering (max)"}, &g_cfg.anisotropy, kInt, 1, 16, 1, false, L"Graphics", L"Anisotropy", ApplyGraphicsTweaks, nullptr,
     {L"Чіткість текстур під кутом (дорога, стіни). Гра за замовчуванням 8.", L"Sharpness of textures at an angle (road, walls). The game uses 8."}, NOTR},
    {{L"Ближня площина камери", L"Camera near plane"}, &g_cfg.nearPlane, kInt, 10, 200, 5, false, L"Graphics", L"NearPlane", nullptr, nullptr,
     {L"Проти блимання далеких поверхонь (дорога, дахи, написи «перебивають» одне одного). Більше = точніша глибина вдалині, але занадто велике значення зрізає те, що впритул до камери. Гра: 1.0; типово 20.0 (найточніше, так далекі текстури не блимають). Якщо щось впритул до камери зрізається, зменшіть. Катсцени не змінюються. Діє одразу.",
      L"Against far surfaces flickering (roads, roofs, decals fighting each other). Higher = more depth precision far away, but too high cuts what is right at the camera. Game: 1.0; default 20.0 (the most precise: far textures do not flicker). If something right at the camera is cut, lower it. Cutscenes are not changed. Changes at once."},
     NOTR, nullptr, 0, nullptr, FormatTenths},
    {{L"Ближня площина пішки", L"Near plane on foot"}, &g_cfg.nearPlaneFoot, kInt, 10, 200, 5, false, L"Graphics", L"NearPlaneOnFoot", nullptr, nullptr,
     {L"Та сама площина, поки Йорк іде пішки. Пішки він ходить уздовж стін, і вища площина прорізає дірку в стіні збоку від камери, тому тут типово 2.5; значення з рядка вище діє за кермом. Якщо далекі поверхні пішки блимають, збільшуйте; якщо в стінах поряд з'являються дірки, зменшуйте. Не більше за значення з рядка вище. Діє одразу.",
      L"The same plane while York is on foot. On foot he walks along walls, and a higher plane cuts a hole into a wall beside the camera, so the default here is 2.5; the value of the row above counts behind the wheel. If far surfaces flicker on foot, raise it; if holes show in walls beside you, lower it. Never above the value of the row above. Changes at once."},
     NOTR, nullptr, 0, nullptr, FormatTenths},
    {{L"Стабільніші далекі тіні", L"Steadier far shadows"}, &g_cfg.shadowBiasFix, kBool, 0, 1, 1, false, L"Graphics", L"ShadowBiasFix", ApplyShadowBias, nullptr,
     {L"Більше зміщення глибини для двох дальніх каскадів тіней: вдалині не повзуть смуги тіней, коли рухається камера. Діє одразу.",
      L"More depth bias on the two far shadow cascades: no crawling shadow stripes in the distance as the camera moves. Changes at once."}, NOTR},
    {{L"Світловий стовп цілі", L"Objective light pillar"}, &g_cfg.markerLightFix, kBool, 0, 1, 1, false, L"Fixes", L"MarkerLightFix", nullptr, nullptr,
     {L"Стовп світла над ціллю завдання має бути напівпрозорий, як у версії для Xbox 360. Гра зблизька малює його без змішування, і він стає суцільним білим блоком. Мод змішує його за прозорістю його ж текстури. Змінюється одразу. У грі ще не перевірено.",
      L"The pillar of light over an objective should be half transparent, as on the Xbox 360. Up close the game draws it without blending and it turns into a solid white block. The mod blends it by the alpha of its own texture. Changes at once. Not yet verified in the game."}, NOTR},
    {{L"Яскравість стовпа цілі, %", L"Objective pillar brightness, %"}, &g_cfg.markerBrightness, kInt, 10, 200, 10, false, L"Fixes", L"MarkerBrightness", nullptr, nullptr,
     {L"Колір світлового стовпа у відсотках від його власного: 100 — як є. Уночі гра висвітлює всю картинку, і стовп стає білим замість зеленого: зменшуйте, доки він знову не стане зеленим (спробуйте 40–60). Працює, коли ввімкнено «Світловий стовп цілі». Змінюється одразу. У грі ще не перевірено.",
      L"The colour of the light pillar in percent of its own: 100 is as it is. At night the game brightens the whole picture and the pillar turns white instead of green: lower this until it is green again (try 40 to 60). Works while \"Objective light pillar\" is on. Changes at once. Not yet verified in the game."}, NOTR},
    {{L"Згладжені далекі тіні", L"Smoother far shadows"}, &g_cfg.farShadowFilter, kBool, 0, 1, 1, false, L"Graphics", L"FarShadowFilter", nullptr, nullptr,
     {L"Дальній каскад сонячних тіней (приблизно від 200 одиниць) гра читає одним відліком, тому вдалині краї тіней стовпів, парканів і будинків жорсткі, «сходинками» й повзуть, коли рухається камера. Мод фільтрує його тими самими чотирма відліками, що й гра два ближчі каскади. Це виправлення шейдера гри, не відновлення з консолі. Змінюється одразу. У грі ще не перевірено.",
      L"The game reads the far sun shadow cascade (from about 200 units out) with a single tap, so far shadow edges of poles, fences and houses are hard, stair-stepped and crawl as the camera moves. The mod filters it with the same four taps the game uses for the two near cascades. A fix to the game's shader, not a console restoration. Changes at once. Not yet verified in the game."}, NOTR},
    {{L"Міпмапи для текстур без них", L"Mipmaps for textures without them"}, &g_cfg.generateMips, kBool, 0, 1, 1, true, L"Graphics", L"GenerateMips", nullptr, nullptr,
     {L"Частина текстур гри збережена без зменшених копій (міпмапів): вдалині вони мерехтять і «кипять», коли камера рухається. Мод будує ці копії під час завантаження, тож зміну видно на текстурах, які гра завантажить далі. Трохи більше відеопам'яті.",
      L"Some of the game's textures are stored without their smaller copies (mipmaps): far away they shimmer as the camera moves. The mod builds those copies when they load, so a change shows on the textures the game loads next. A little more video memory."}, NOTR},
    {{L"Кут огляду в грі, %", L"Field of view in play, %"}, &g_cfg.gameFov, kInt, 70, 150, 5, false, L"Graphics", L"FieldOfView", nullptr, nullptr,
     {L"У відсотках від кута самої гри (близько 65°): 100 як у грі, 120 приблизно 78°, 140 приблизно 91°. Наближення при прицілюванні й камера в машині зберігаються, лише ширші. Катсцени й фоторежим не змінюються. Змінюється одразу.",
      L"In percent of the game's own angle (about 65°): 100 as the game, 120 about 78°, 140 about 91°. The zoom when aiming and the car camera stay, only wider. Cutscenes and the photo mode are not changed. Changes at once."}, NOTR},
    {{L"Зсув відбиттів (експеримент)", L"Reflection offset fix (experiment)"}, &g_cfg.reflectionBiasFix, kBool, 0, 1, 1, false, L"Graphics", L"ReflectionBiasFix", ApplyGraphicsTweaks, nullptr,
     {L"Матриця зсуву відбиттів двічі брала ширину замість ширини й висоти (помилка PC-порту), тож відбиття в калюжах і склі були трохи зсунуті по вертикалі. Виправлення знайдене нами в дизасемблері гри; у грі ще не підтверджене. Змінюється одразу.", L"The reflection offset matrix took the width twice instead of width and height (a bug of the PC port), so reflections in puddles and glass were shifted slightly vertically. The fix was found by us in the game disassembly; not yet confirmed in the game. Changes at once."}, NOTR},
    {{L"Вигляд Xbox 360 (експеримент)", L"Xbox 360 look (experiment)"}, &g_cfg.xboxLook, kBool, 0, 1, 1, false, L"Graphics", L"XboxLook", nullptr, nullptr,
     {L"Повертає те, що картинка мала на консолі, а на PC зникло: кольорокорекцію сцени (контраст, насиченість і відтінок для години доби й погоди: гра досі рахує ці числа щокадру, але її шейдер їх не читає) і гамму телевізора. Сила й варіанти нижче. У головному меню гри не діє. У грі ще не перевірено, тому типово вимкнено. Для повного вигляду ввімкніть ще «Експозиція як на Xbox». Змінюється одразу.",
      L"Brings back what the picture had on the console and lost on PC: the scene colour grading (contrast, saturation and tint for the hour and the weather: the game still computes these numbers every frame, but its shader does not read them) and the TV gamma. Strength and variants are below. Does nothing in the game's main menu. Not checked in the game yet, so off by default. For the full look also turn on 'Xbox exposure'. Changes at once."},
     {L"Вигляд Xbox 360", L"Xbox 360 look"}},
    {{L"Кольорокорекція сцени, %", L"Scene colour grading, %"}, &g_cfg.xboxGrade, kInt, 0, 100, 10, false, L"Graphics", L"XboxGrade", nullptr, nullptr,
     {L"Наскільки сильно застосовувати контраст, насиченість і колірний відтінок, які гра задає для години доби й погоди. 0 = кольори як на PC. Діє лише з увімкненим «Вигляд Xbox 360». Змінюється одразу.",
      L"How strongly the contrast, saturation and colour tint the game sets for the hour and the weather are applied. 0 = the PC colours. Works only with 'Xbox 360 look' on. Changes at once."}, NOTR},
    {{L"Контраст: варіант формули", L"Contrast: formula variant"}, &g_cfg.xboxContrast, kInt, 0, 3, 1, false, L"Graphics", L"XboxContrastFormula", nullptr, kXboxContrastTr,
     {L"Формулу консолі прочитано із захопленого кадру консольної версії: правильний варіант А. Варіанти Б і В лишено тільки для порівняння. Діє лише з увімкненим «Вигляд Xbox 360». Змінюється одразу.",
      L"The console's formula was read from a captured frame of the console version: variant A is the right one. Variants B and C are kept only for comparing. Works only with 'Xbox 360 look' on. Changes at once."}, NOTR},
    {{L"Насиченість: варіант формули", L"Saturation: formula variant"}, &g_cfg.xboxChroma, kInt, 0, 2, 1, false, L"Graphics", L"XboxChromaFormula", nullptr, kXboxChromaTr,
     {L"Формулу консолі прочитано із захопленого кадру консольної версії: правильний варіант А. Варіант Б лишено тільки для порівняння. Діє лише з увімкненим «Вигляд Xbox 360». Змінюється одразу.",
      L"The console's formula was read from a captured frame of the console version: variant A is the right one. Variant B is kept only for comparing. Works only with 'Xbox 360 look' on. Changes at once."}, NOTR},
    {{L"Нічний відтінок версії для PC", L"The PC version's night tone"}, &g_cfg.xboxNightTint, kBool, 0, 1, 1, false, L"Graphics", L"XboxNightTint", nullptr, nullptr,
     {L"У темних сценах версія для PC замінює велику частину кольору синюватим сірим. На консолі такого кроку немає, тому картинка PC поруч із консольною виглядала блідою, з бузковим відтінком. Вимкнено = як на консолі: кольори насиченіші, чорне глибше. Увімкнено = лишити відтінок PC. Діє лише з увімкненим «Вигляд Xbox 360». Змінюється одразу.",
      L"In dark scenes the PC version replaces a large part of the colour by a bluish grey. The console has no such step, which is why the PC picture looked pale and magenta next to the console's. Off = as on the console: richer colours, deeper blacks. On = keep the PC tone. Works only with 'Xbox 360 look' on. Changes at once."}, NOTR},
    {{L"Гамма телевізора (HDTV), %", L"TV gamma (HDTV), %"}, &g_cfg.xboxGamma, kInt, 0, 100, 10, false, L"Graphics", L"XboxGamma", nullptr, nullptr,
     {L"Консоль виводила картинку на телевізор через криву BT.709: тіні темніші й глибші, ніж на моніторі. Діє на весь кадр разом з інтерфейсом гри (меню F10 не зачіпає). 0 = вимкнено (типово): це загальна властивість консолі, для цієї гри не підтверджена, а справжній кадр із консолі виявився світлішим, ніж картинка з нею. Діє лише з увімкненим «Вигляд Xbox 360». Змінюється одразу.",
      L"The console sent the picture to a TV through the BT.709 curve: darker, deeper shadows than on a monitor. Applies to the whole frame with the game's interface (not to the F10 menu). 0 = off (the default): a general property of the console, not confirmed for this game, and a real console frame turned out brighter than the picture with it. Works only with 'Xbox 360 look' on. Changes at once."}, NOTR},
    {{L"М'які світлі ділянки, %", L"Soft highlights, %"}, &g_cfg.xboxShoulder, kInt, 0, 100, 10, false, L"Graphics", L"XboxShoulder", nullptr, nullptr,
     {L"Яскраві місця (небо, лампи) не вибілюються різко, а стискаються плавно. На консолі цього не було: це покращення, а не відновлення. 0 = вимкнено. Діє лише з увімкненим «Вигляд Xbox 360». Змінюється одразу.",
      L"Bright areas (sky, lamps) roll off smoothly instead of clipping to white. The console did not have this: an improvement, not a restoration. 0 = off. Works only with 'Xbox 360 look' on. Changes at once."}, NOTR},
    {{L"Експозиція як на Xbox", L"Xbox exposure"}, &g_cfg.xboxExposure, kBool, 0, 1, 1, false, L"Graphics", L"XboxExposure", ApplyGraphicsTweaks, nullptr,
     {L"PC-версія затемнює картинку на 15% (множник 0,85), консоль ні. Увімкнення знімає множник. Працює й без перемикача «Вигляд Xbox 360».", L"The PC version darkens the picture by 15% (a 0.85 factor), the console did not. Turning it on removes the factor. Works without the 'Xbox 360 look' switch too."}, NOTR},
    {{L"Іконки кнопок ґеймпада", L"Gamepad button icons"}, &g_cfg.glyphTheme, kInt, 0, 3, 1, true, L"Graphics", L"GlyphTheme", nullptr, kGlyphTr,
     {L"Іконки підказок при грі з ґеймпадом. Авто: PlayStation для DualSense, інакше Xbox.\nПотрібні файли в UltimateFix\\glyphs\\gamepad.", L"Hint icons when playing with a gamepad. Auto: PlayStation for a DualSense, else Xbox.\nThe files must be in UltimateFix\\glyphs\\gamepad."},
     {L"Інтерфейс", L"Interface"}},
    {{L"Затемнення до останнього пікселя", L"Fades to the last pixel"}, &g_cfg.fullscreenEdgeFix, kBool, 0, 1, 1, false, L"Graphics", L"FullscreenEdgeFix", ApplyEdgeFix, nullptr,
     {L"На роздільності понад 1280×720 затемнення, екрани завантаження й сповіщення про предмет лишали смужку в 1 піксель справа й знизу. Тепер вони накривають екран повністю. Змінюється одразу.",
      L"Above 1280x720 fades, loading screens and the item notice left a 1-pixel strip at the right and the bottom. Now they cover the whole screen. Changes at once."}, NOTR},
    {{L"Півпіксельний зсув 2D", L"2D half-pixel offset"}, &g_cfg.pixelOffsetFix, kBool, 0, 1, 1, false, L"Graphics", L"FixPixelOffset", nullptr, nullptr,
     {L"Для чіткого 2D у вищій роздільності: підтискає сусідні спрайти атласу. Якщо інтерфейс поплив, вимкніть. Діє лише тоді, коли задано вихідну роздільність (не 1280×720). Змінюється одразу.", L"For sharp 2D at a higher resolution: stops neighbouring atlas sprites from bleeding in. If the interface drifts, turn it off. Works only when an output resolution is set (not 1280×720). Changes at once."}, NOTR},
    RESET_ITEM
};
Item g_pageWorld[] = {
    {{L"Дальність світла ліхтарів, %", L"Lamp light distance, %"}, &g_cfg.expLampLight, kInt, 100, 400, 25, false, L"Graphics", L"LampLightDistance", ApplyExperimental, nullptr,
     {L"Світло вуличних ліхтарів та інших ламп гра гасить, коли камера відходить: у місті за 200 одиниць, деінде за 140, тому пляму світла під ліхтарем видно лише зблизька. Тут ця відстань у відсотках від ігрової: 100 — як у грі, 200 (типово) — удвічі далі. Туман усе одно обрізає світло. Змінюється одразу. Підтверджено гравцем.",
      L"The game puts out the light of street lamps and other lamps as the camera moves away: at 200 units in the town, 140 elsewhere, so the pool of light under a lamp shows only close by. This is that distance in % of the game's: 100 is the game, 200 (default) twice as far. The fog still ends the light. Changes at once. Confirmed by a player."}, NOTR},
    {{L"Час підказки на екрані, %", L"Tip time on screen, %"}, &g_cfg.expTipTime, kInt, 100, 400, 50, false, L"Experimental", L"TipTime", ApplyExperimental, nullptr,
     {L"Вікно підказки гра тримає 2 секунди, хоч який довгий текст. 100 — як у грі, 200 — 4 секунди, 400 — 8 секунд. Змінюється одразу, діє на наступну підказку. Експеримент: знайдено порівнянням із кодом Xbox 360, у грі ще не перевірено.",
      L"The game keeps a tip window for 2 seconds whatever the length of its text. 100 is the game, 200 is 4 seconds, 400 is 8 seconds. Changes at once, for the next tip. Experimental: found by comparing with the Xbox 360 code, not yet checked in the game."}, NOTR},
    {{L"Дальність світла сонця", L"Sun light distance"}, &g_cfg.expSunLight, kInt, 1000, 10000, 500, false, L"Experimental", L"SunLightDistance", ApplyExperimental, nullptr,
     {L"Як далеко від камери об'єкти ще освітлює сонце. Гра: 1000; далі вона малює об'єкт лише з розсіяним світлом, і, оскільки відстань міряється вздовж погляду, далекий схил то темнішає, то світлішає, коли повертаєш камеру. Збільшіть (спробуйте 5000), щоб далекі схили й ліс лишалися освітленими. Не менше за «Дальність тіней сонця». Більше об'єктів проходить ще один прохід малювання, тож картинка може трохи сповільнитись. Змінюється одразу. Експеримент: причину виведено з коду, у грі ще не перевірено.",
      L"How far from the camera objects still get the sun's light. The game: 1000; beyond that it draws an object with ambient light only, and because the distance is measured along the view, a far hillside turns dark and bright as you turn the camera. Raise it (try 5000) so far hills and forest stay lit. Never below \"Sun shadow distance\". More objects go through one more drawing pass, so the picture may get a little slower. Changes at once. Experimental: the cause is worked out from the code, not yet checked in the game."}, NOTR},
    {{L"Дальність тіней сонця", L"Sun shadow distance"}, &g_cfg.expSunShadow, kInt, 1000, 3000, 250, false, L"Experimental", L"SunShadowDistance", ApplyExperimental, nullptr,
     {L"Тіні сонця гра малює до 1000 одиниць, а все далі вважає затіненим чи освітленим без тіні, тому далекі об'єкти міняють яскравість, коли перетинають цю межу. Більше значення відсуває межу, але далекі тіні стають м'якшими (та сама мапа тіней на більшу відстань). 1000 — як у грі. Змінюється одразу. Експеримент: знайдено порівнянням із кодом Xbox 360, у грі ще не перевірено.",
      L"The game draws sun shadows up to 1000 units and treats everything farther without them, so far objects change brightness as they cross that line. A higher value moves the line away, but far shadows get softer (the same shadow map over a longer range). 1000 is the game. Changes at once. Experimental: found by comparing with the Xbox 360 code, not yet checked in the game."}, NOTR},
    {{L"Стабільні тіні сонця", L"Steady sun shadows"}, &g_cfg.expStableShadows, kBool, 0, 1, 1, false, L"Experimental", L"StableShadows", nullptr, nullptr,
     {L"Краї тіней «танцюють» і повзуть, коли рухається чи повертається камера (так робить і гра без мода). Причина: кожну з трьох мап тіней гра щокадру заново підганяє під погляд, повертаючи й розтягуючи її вздовж напрямку камери, тож жоден піксель мапи не лишається на своєму місці на землі. З цією опцією мапи підганяє мод: вони тримають напрямок у світі, не міняють розмір при повороті камери й зсуваються лише на цілі пікселі мапи. Ціна: ігрова підгонка віддає більше мапи ближнім тіням, тож найближчі тіні можуть стати трохи м'якшими (збільште «Розмір мап тіней»); можливі тонкі смуги на освітлених поверхнях або тінь, що відстає від об'єкта. Змінюється одразу, тож порівняти легко: увімкніть і вимкніть, дивлячись на ту саму тінь. StableShadowsPad в ini — запас у бік сонця. У 0.8.34 опція не діяла через помилку мода (виправлено в 0.8.35); її картинку в грі ще ніхто не підтвердив.",
      L"The edges of shadows dance and crawl as the camera moves or turns (the game alone does it too). The cause: the game fits each of its three shadow maps to the view anew every frame, turning and stretching it along the camera's direction, so no pixel of a map stays on its spot of the ground. With this on, the mod fits the maps: they keep their direction in the world, keep their size while the camera turns and move by whole pixels of the map only. The price: the game's fit gives more of the map to near shadows, so the nearest shadows can get a little softer (raise 'Shadow map size'); thin stripes on lit surfaces or a shadow standing off its object are possible. Changes at once, so it is easy to compare: switch it on and off while looking at the same shadow. StableShadowsPad in the ini is the margin towards the sun. In 0.8.34 the option did nothing because of a fault of the mod (fixed in 0.8.35); nobody has confirmed its picture in the game yet."}, NOTR},
    {{L"М'які тіні сонця", L"Soft sun shadows"}, &g_cfg.expSoftShadows, kInt, 0, 2, 1, false, L"Experimental", L"SoftShadows", nullptr, kSoftShadowsTr,
     {L"Гра згладжує край тіні сонця чотирма відліками мапи тіней, тому він завширшки з один її піксель: жорсткий, а де мапа груба — «сходинками». Мод бере сітку з 16 або 36 відліків у всіх трьох каскадах; наскільки широким стає край, задає наступний рядок. Коштує часу відеокарти, і то більше, що вища роздільність 3D: якщо кадрів стало менше, оберіть нижчий рівень. Це вигляд, якого в грі не було, не відновлення з консолі. Змінюється одразу. Перший запуск у грі показав, що відеокарта приймає шейдери; картинку ще не підтверджено.",
      L"The game smooths the edge of a sun shadow with four taps of the shadow map, so the edge is about one of its pixels wide: hard, and stair-stepped where the map is coarse. The mod takes a grid of 16 or 36 taps in all three cascades; the next row says how wide the edge becomes. It costs the video card time, the more the higher the 3D resolution: if the frame rate drops, pick the lower level. A look the game never had, not a console restoration. Changes at once. A first run in the game showed the video card takes the shaders; the picture is not confirmed yet."}, NOTR},
    {{L"Ширина краю м'яких тіней", L"Soft shadow edge width"}, &g_cfg.expSoftShadowWidth, kInt, 0, 3, 1, false, L"Experimental", L"SoftShadowWidth", nullptr, kSoftWidthTr,
     {L"Діє, коли ввімкнено «М'які тіні сонця». «Найвужчий»: відліки стоять через один піксель мапи тіней, тож край на чотири або шість її пікселів; з великими мапами («Розмір мап тіней» 400 %) це близько 2 см біля камери, майже як у грі. «Вузький», «Середній» і «Широкий» дають сталу ширину на землі, хоч якого розміру мапа: приблизно 9, 18 і 36 см біля камери у відкритому світі зі «Стабільними тінями сонця» (з ігровою підгонкою мап ширина інша й міняється з поглядом); далекі тіні лишаються чіткими, як у грі. Відліки такої сітки стоять рідше, тому в кожному пікселі екрана вона повернута й зсунута по-своєму, і замість смуг видно дрібне зерно; що вища роздільність 3D і що більше відліків, то зерно менш помітне. Кожен відлік береться на тій глибині, яку має там сама поверхня: інакше освітлений схил затіняв би сам себе. Якщо відеокарта не прийме довший шейдер, лишиться «Найвужчий» (рядок у журналі). Змінюється одразу. У грі ще не перевірено.",
      L"Works while \"Soft sun shadows\" is on. \"Narrowest\": the taps are one pixel of the shadow map apart, so the edge is four or six of its pixels; with large maps (\"Shadow map size\" 400 %) that is about 2 cm near the camera, almost the game's own. \"Narrow\", \"Medium\" and \"Wide\" give a fixed width on the ground whatever the map's size: about 9, 18 and 36 cm near the camera in the open world with \"Steady sun shadows\" (with the game's own fit of the maps the width is another and changes with the view); far shadows stay as sharp as the game's. The taps of such a grid are further apart, so in every pixel of the screen the grid is turned and shifted in its own way, and fine grain shows instead of stripes; the higher the 3D resolution and the more taps, the less the grain shows. Every tap is taken at the depth the surface itself has there: otherwise a lit slope would shadow itself. If the video card does not take the longer shader, \"Narrowest\" stays (a line in the log). Changes at once. Not yet verified in the game."}, NOTR},
    {{L"Ефекти предметів за часом, а не кадрами", L"Item effects by time, not frames"}, &g_cfg.expItemTimers, kBool, 0, 1, 1, true, L"Experimental", L"ItemTimersByTime", nullptr, nullptr,
     {L"Дія їжі й напоїв на швидкість голоду та сну в порті рахується за кадри: при 60 кадрах/с закінчується удвічі раніше, ніж на Xbox 360, при 180 — ушестеро. З цим параметром триває стільки ж, скільки на Xbox 360, за будь-якої кількості кадрів. Експеримент: знайдено порівнянням із кодом Xbox 360, у грі ще не перевірено.",
      L"The effect of food and drinks on the hunger and sleep rates is counted in frames by the port: at 60 frames/s it ends twice as early as on the Xbox 360, at 180 six times. With this it lasts as long as on the Xbox 360 at any frame rate. Experimental: found by comparing with the Xbox 360 code, not yet checked in the game."}, NOTR},
    {{L"Повтор розділу: баланс, як на Xbox 360", L"Chapter replay: balance as on the Xbox 360"}, &g_cfg.expReplayBalance, kBool, 0, 1, 1, true, L"Experimental", L"ReplayBalance", nullptr, nullptr,
     {L"Під час повтору розділу на Xbox 360 сила ворогів і зброї береться за розділом вашого справжнього збереження, а складність — та, яку вибрано в меню повтору. Порт бере розділ, який повторюєте (вороги слабші), і скидає складність. Параметр повертає поведінку Xbox 360: змінює баланс повторів. Потрібен перезапуск гри. Експеримент: знайдено порівнянням із кодом Xbox 360, у грі ще не перевірено.",
      L"In a chapter replay on the Xbox 360 the strength of enemies and weapons follows the chapter of your real save, and the difficulty is the one chosen in the replay menu. The port takes the replayed chapter (weaker enemies) and resets the difficulty. This brings the Xbox 360 behaviour back: it changes the balance of replays. Needs a restart of the game. Experimental: found by comparing with the Xbox 360 code, not yet checked in the game."}, NOTR},
    {{L"Згасання звуків після події, с", L"Sound fade after an event, s"}, &g_cfg.expEventFade, kInt, 1, 10, 1, true, L"Experimental", L"EventSoundFade", ApplyExperimental, nullptr,
     {L"Коли подія закінчується (наприклад, гонка), гра глушить усі її звуки за 1 секунду, тож переможна мелодія обривається. Тут — за скільки секунд вони згасають: 1 — як у грі. Діє на всі події, тож голоси й звуки сцен теж стихатимуть довше. Змінюється одразу. Експеримент: знайдено порівнянням із кодом Xbox 360, у грі ще не перевірено.",
      L"When an event ends (a race, for example) the game fades all its sounds in 1 second, so the victory jingle is cut. This is how many seconds the fade takes: 1 is the game. It applies to every event, so voices and scene sounds also fade longer. Changes at once. Experimental: found by comparing with the Xbox 360 code, not yet checked in the game."}, NOTR},
    {{L"Кермо м'якшає зі швидкістю, %", L"Steering eases off with speed, %"}, &g_cfg.expSteerEase, kInt, 0, 80, 10, false, L"Experimental", L"SteerEase", nullptr, nullptr,
     {L"Машина надто різко реагує на кермо на великій швидкості, особливо з клавіатури. Це число звужує найбільший кут повороту коліс: на повній швидкості машини на стільки відсотків, нижче — пропорційно. 0 — як у грі; спробуйте 30–50. Діє лише на машину, якою керуєте ви. Змінюється одразу. Експеримент: у грі ще не перевірено.",
      L"The car answers the wheel too sharply at high speed, most of all from the keyboard. This number narrows the largest angle the wheels may turn: by that many percent at the car's top speed, in proportion below it. 0 is the game's handling; try 30 to 50. Only for the car you drive. Changes at once. Experimental: not yet checked in the game."}, NOTR},
    {{L"Швидкість керма, %", L"Steering speed, %"}, &g_cfg.expSteerRate, kInt, 25, 200, 5, false, L"Experimental", L"SteerRate", ApplyExperimental, nullptr,
     {L"Як швидко колеса вашої машини повертаються за стіком чи клавішами, у відсотках від ігрового. Гра повертає колеса від прямого положення до упору приблизно за 0.2 секунди, тому з клавіатури машина смикається й на швидкості зривається в занос. Менше число — кермо повертається плавніше: спробуйте 40–60. Діє лише на машину, якою керуєте ви. Змінюється одразу. Експеримент: у грі ще не перевірено.",
      L"How fast the wheels of your car turn after the stick or the keys, in percent of the game's speed. The game turns the wheels from straight to full lock in about 0.2 seconds, so on a keyboard the car jerks and at speed breaks into a slide. A lower number turns the wheel more gently: try 40 to 60. Only for the car you drive. Changes at once. Experimental: not yet checked in the game."}, NOTR},
    {{L"Тяга двигуна, %", L"Engine pull, %"}, &g_cfg.expCarEngine, kInt, 25, 300, 25, false, L"Experimental", L"CarEngine", nullptr, nullptr,
     {L"Гра множить тягу коліс на тривалість кадру, тому на 60 кадрах за секунду машина тягне вдвічі слабше, ніж на 30 (як на консолі). Це число — тяга у відсотках від тієї, яку гра дає на вашій частоті кадрів: 100 — як у грі, 200 на 60 кадрах — як на консолі. Менша тяга — колеса рідше зриваються в занос. Діє лише на машину, якою керуєте ви. Змінюється одразу. Експеримент: у грі ще не перевірено.",
      L"The game multiplies the pull of the wheels by the frame time, so at 60 frames a second the car pulls half as hard as at 30 (the console's rate). This number is the pull in percent of what the game gives at your frame rate: 100 is the game, 200 at 60 frames is the console. Less pull means the wheels break loose less often. Only for the car you drive. Changes at once. Experimental: not yet checked in the game."}, NOTR},
    {{L"Сила гальм, %", L"Brake force, %"}, &g_cfg.expCarBrakes, kInt, 25, 300, 25, false, L"Experimental", L"CarBrakes", nullptr, nullptr,
     {L"Силу гальм гра так само множить на тривалість кадру: на 60 кадрах гальма вдвічі слабші, ніж на 30. Це число — сила гальм у відсотках від тієї, яку гра дає на вашій частоті кадрів: 100 — як у грі, 200 на 60 кадрах — як на консолі. Сильніші гальма зупиняють швидше, але легше блокують колеса. Діє лише на машину, якою керуєте ви. Змінюється одразу. Експеримент: у грі ще не перевірено.",
      L"The game multiplies the brake force by the frame time in the same way: at 60 frames the brakes are half as strong as at 30. This number is the brake force in percent of what the game gives at your frame rate: 100 is the game, 200 at 60 frames is the console. Stronger brakes stop sooner but lock the wheels more easily. Only for the car you drive. Changes at once. Experimental: not yet checked in the game."}, NOTR},
    {{L"Зависла репліка: чекати голос, с", L"Stuck line: wait for the voice, s"}, &g_cfg.expVoiceWait, kInt, 0, 15, 1, false, L"Experimental", L"VoiceWaitLimit", nullptr, nullptr,
     {L"Розмова не йде далі, доки не скінчиться голос репліки, і гра чекає без обмеження. Якщо голос не закінчується (бурмотіння Йорка в третьому завданні з коморою Milk Barn, яке триває, доки не пропустиш сцену), розмова застрягає. Це число — скільки секунд після кінця тексту репліки чекати, перш ніж мод зупинить голос і пустить розмову далі; спробуйте 3. 0 — без обмеження, як у грі. Змінюється одразу. Довгі очікування мод записує в ufx.log і без обмеження. Експеримент: у грі ще не перевірено.",
      L"A talk does not go on until the voice of its line has ended, and the game waits with no limit. If the voice never ends (York's mumbling in the third Milk Barn storeroom job, which goes on until you skip the scene), the talk is stuck. This number is how many seconds past the end of the line's text to wait before the mod stops the voice and lets the talk go on; try 3. 0 means no limit, as in the game. Changes at once. Long waits are written to ufx.log even without a limit. Experimental: not yet checked in the game."}, NOTR},
    {{L"Темні частинки, як на консолі", L"Dark particles as on the console"}, &g_cfg.expSceneFloor, kBool, 0, 1, 1, false, L"Experimental", L"SceneFloor", nullptr, nullptr,
     {L"Деякі ефекти (бризки з тіней, темні хмари) не додають світло, а забирають його. На ПК картинка при цьому може піти «нижче нуля» і стати чорною; на Xbox 360 вона зупиняється на нулі, і лишається колір (пурпуровий у бризок тіней). З цією опцією мод обрізає картинку на нулі перед фінальною обробкою. Змінюється одразу. Увага: до версії 0.8.31 з цією опцією відеоролики гри були чорні. Відтепер вона працює лише в ігровому світі, але якщо ролики чорні — вимкніть її. Експеримент: причину виведено з коду, у грі ще не перевірено.",
      L"Some effects (the spray from the shadows, dark clouds) do not add light but take it away. On PC the picture can then go below zero and turn black; on the Xbox 360 it stops at zero and a colour is left (purple for the shadows' spray). With this on, the mod cuts the picture off at zero before the final processing. Changes at once. Warning: up to version 0.8.31 the game's videos were black with this on. It now works only in the game world, but if the videos are black, switch it off. Experimental: the cause is worked out from the code, not yet checked in the game."}, NOTR},
    {{L"Бризки тіней, як на Xbox 360", L"Shadows' spray as on the Xbox 360"}, &g_cfg.expConsoleSpray, kBool, 0, 1, 1, true, L"Experimental", L"ConsoleShadowSpray", nullptr, nullptr,
     {L"Коли влучаєте в тінь, на Xbox 360 з неї летять яскраві пурпурові краплі, а на ПК темна пляма. Причина у файлах гри: на ПК під п'ятьма назвами ефектів бризок лежить один і той самий опис, а дві картинки замінено темними. Консольні описи й картинки збереглися в архівах гри у «зеленому» наборі; мод під час запуску збирає з них консольний варіант (п'ять описів збігаються з консольними байт у байт, картинки відрізняються лише кольором) і підставляє його замість ігрового. Нічого не завантажується, файли гри не змінюються; зібране лежить у UltimateFix\\cache\\spray. Потрібен перезапуск гри. Чи саме цей ефект гра показує при влучанні в тінь, виведено з коду й у грі ще не перевірено. Темної хмари, з якою тінь гине на консолі, це не повертає: її причину не знайдено.",
      L"When you hit a shadow, on the Xbox 360 bright magenta drops fly out of it, on PC a dark splash. The cause is in the game's files: on PC one and the same description lies under the five names of the spray effects, and two pictures were replaced by dark ones. The console's descriptions and pictures are still in the game's archives, in its \"green\" set; at start the mod builds the console's version from them (the five descriptions equal the console's byte for byte, the pictures differ in colour only) and loads it in place of the game's. Nothing is downloaded and the game's files are not changed; what was built lies in UltimateFix\\cache\\spray. Needs a restart of the game. That this is the effect the game shows when a shadow is hit is read from the code and not checked in the game yet. It does not bring back the dark cloud a shadow dies with on the console: its cause is not found."}, NOTR},
    {{L"Виправлення сценаріїв гри", L"Fixes of the game's scripts"}, &g_cfg.expScriptFixes, kBool, 0, 1, 1, true, L"Experimental", L"ScriptFixes", nullptr, nullptr,
     {L"У сценаріях подій самої гри є описки авторів. Мод виправляє чотири з них у пам'яті, коли гра завантажує сценарій (файли гри не змінюються). 1) Побічне завдання №2: якщо остання розмова відбувається на дивані, гра не дає обіцяну колекційну картку, хоча в трьох інших варіантах цієї розмови дає. 2) Мітки місць призначення на мапі, які гра прибирає разом із повідомленням «Now, my priority is to get to the destination», не повертаються через 10 секунд, як задумано, а лише після нового входу в локацію. 3) Три картини в галереї в одному з розділів не показують спільну репліку, яку показують шість сусідніх. 4) У розмовах із шістьма жителями в автомобілі жест на сердиту відповідь названо з помилкою, тож гра його ніколи не знаходить і показує звичайний. Виправлення робиться лише тоді, коли сценарій точно той, що в грі (звіряються номер, розмір і контрольна сума). Потрібен перезапуск гри. Знайдено читанням сценаріїв, у грі ще не перевірено.",
      L"The game's own event scripts have slips of their authors. The mod corrects four of them in memory when the game loads a script (the game's files are not changed). 1) Side mission 2: when its last talk is held on a sofa the game does not hand over the promised trading card, which the three other versions of that talk do. 2) The destination marks on the map, which the game takes away with the message \"Now, my priority is to get to the destination\", do not come back after 10 seconds as meant, only when the area is entered again. 3) Three paintings of the gallery never show, in one chapter, the common remark that the six beside them show. 4) In the talks with six residents in a car the gesture for an angry answer has a misspelt name, so the game never finds it and shows the ordinary one. A correction is made only when the script is exactly the game's own (its number, size and checksum are compared). Needs a restart of the game. Found by reading the scripts, not yet checked in the game."}, NOTR},
    {{L"Розклад жителів: описки в назвах дій", L"Residents' timetable: misspelt action names"}, &g_cfg.expRoutineNames, kBool, 0, 1, 1, true, L"Experimental", L"RoutineNames", nullptr, nullptr,
     {L"Розклад каже, що житель робить о певній годині: обідає, працює за столом, ходить по крамницях. У тринадцяти місцях назву дії записано з опискою (idirng, idring, shoping, relaxr…), гра не знаходить такої дії, і житель у цей час просто стоїть. З цією опцією мод, коли гра нічого не знайшла, питає ще раз із назвою, як її записано в усіх інших місцях; ті самі дії ті самі жителі вже виконують в інші години. Назву, яку гра знаходить сама, мод не чіпає. Потрібен перезапуск гри. Коли спрацьовує, пише в ufx.log рядок «routines: …». Знайдено читанням таблиць гри, у грі ще не перевірено.",
      L"The timetable says what a resident does at an hour: has lunch, works at a desk, goes shopping. In thirteen places the action's name has a typing slip (idirng, idring, shoping, relaxr...), the game finds no such action and the resident just stands for that time. With this on, when the game has found nothing the mod asks once more with the name as it is spelt everywhere else; the same residents already do the same things at other hours. A name the game finds by itself is never touched. Needs a restart of the game. When it acts it writes a line \"routines: ...\" to ufx.log. Found by reading the game's tables, not yet checked in the game."}, NOTR},
    {{L"Фізика одягу за реальним часом", L"Clothes physics in real time"}, &g_cfg.expClothTiming, kBool, 0, 1, 1, true, L"Experimental", L"ClothTiming", nullptr, nullptr,
     {L"Поли плаща, краватка й волосся героя та жителів рухаються окремою фізикою. У вільній грі вона робить один крок 1/30 секунди на кожен показаний кадр, скільки б кадрів не було: на 30 к/с це реальний час, на 60 — удвічі швидше за самого героя, на 120 — учетверо. У сценах крок 1/60 с, тож понад 60 к/с те саме. З цією опцією крок триває стільки, скільки справді тривав кадр (ніколи не довше, ніж у грі, і не коротше 1/240 с); на 30 к/с нічого не змінюється. Автомобілів та решти фізики світу це не зачіпає. Потрібен перезапуск гри. Виведено з коду гри; як тканина виглядає з опцією, у грі ще не бачили.",
      L"The coat tails, tie and hair of the hero and the residents move by a physics of their own. In free play it takes one step of 1/30 second for every frame shown, however many frames there are: real time at 30 frames a second, twice as fast as the hero himself at 60, four times at 120. In scenes the step is 1/60 s, so above 60 frames a second it is the same. With this on, a step lasts as long as the frame really did (never longer than the game's, never shorter than 1/240 s); at 30 frames a second nothing changes. Cars and the rest of the world's physics are not touched. Needs a restart of the game. Worked out from the game's code; how the cloth looks with it has not been seen in the game yet."}, NOTR},
    {{L"Консольне розмиття", L"Console blur"}, &g_cfg.expConsoleBlur, kBool, 0, 1, 1, false, L"Experimental", L"ConsoleBlur", nullptr, nullptr,
     {L"Глибина різкості й м'який фокус, як на Xbox 360. Гра змішує різку картинку з її розмитою копією: удалині та зблизька сильніше, а потроху всюди. Копія розмита тому, що вона мала: на консолі 256x144 за будь-якої роздільності, а на ПК вона росте разом із роздільністю 3D (448x252 при 1280x720, 1344x756 при 4K), тож розмиття майже зникає. З цією опцією мод робить копію консольного розміру і змішує її за консольною формулою. Працює і без «Вигляду Xbox 360». Змінюється одразу. Число рядків копії — ConsoleBlurRows в ini (144 — як на консолі, більше — слабше розмиття). Автор спробував: розмиття є; пліч-о-пліч із консоллю ще не порівнювали.",
      L"Depth of field and soft focus as on the Xbox 360. The game mixes the sharp picture with a blurred copy of it: more far away and up close, and a little everywhere. The copy is blurred because it is small: 256x144 on the console at any resolution, while on PC it grows with the 3D resolution (448x252 at 1280x720, 1344x756 at 4K), so the blur all but goes. With this on, the mod makes a copy of the console's size and mixes it by the console's formula. Works without the 'Xbox 360 look' too. Changes at once. The number of rows of the copy is ConsoleBlurRows in the ini (144 is the console's, more gives a weaker blur). Tried by the author: the blur shows; not yet compared with the console side by side."}, NOTR},
    {{L"Консольне світіння", L"Console bloom"}, &g_cfg.expConsoleBloom, kBool, 0, 1, 1, false, L"Experimental", L"ConsoleBloom", nullptr, nullptr,
     {L"Ореол навколо ламп і яскравих поверхонь такої ширини, як на Xbox 360. Світіння — це маленька картинка, розтягнута на екран: на консолі 256x144 за будь-якої роздільності, а на ПК вона росте разом із роздільністю 3D (224x126 при 1280x720, 672x378 при 4K), тож що вища роздільність, то вужчий ореол. З цією опцією мод робить із ігрового світіння копію консольного розміру. При 1280x720 і менше нічого не змінює. Найкраще разом із «Плавним світінням і розфокусом», інакше видно квадрати малої картинки. Змінюється одразу. Число рядків копії — ConsoleBloomRows в ini. На машині автора запрацювало; з консоллю не порівнювали.",
      L"The glow round lamps and bright surfaces as wide as on the Xbox 360. The bloom is a small picture stretched over the screen: 256x144 on the console at any resolution, while on PC it grows with the 3D resolution (224x126 at 1280x720, 672x378 at 4K), so the higher the resolution, the narrower the glow. With this on, the mod makes a copy of the console's size from the game's bloom. Changes nothing at 1280x720 and below. Best together with 'Smooth glow and depth of field', or the small picture shows its squares. Changes at once. The number of rows of the copy is ConsoleBloomRows in the ini. It ran on the author's machine; not compared with the console."}, NOTR},
    {{L"Кооператив: пройти гру разом", L"Co-op: play the story together"}, &g_cfg.netStory, kBool, 0, 1, 1, true, L"Coop", L"CoopStory", nullptr, nullptr,
     {L"Дає серверу режим спільної історії: пункт «Онлайн» у головному меню гри та кнопку на сторінці «Мультиплеєр». Заставки, розмови, завдання, предмети, час, погода й вороги спільні для всіх гравців; шкоди своїм немає, зберігає гру лише гравець сервера. Поза спільною історією нічого не змінює: одиночна гра працює, як без нього. Вимкнено за замовчуванням: тоді немає ні пункту меню, ні жодного перехоплення коду цього режиму. Потрібен перезапуск гри, у всіх гравців. Це тест: удвох пройдено лише початок гри, на одному комп'ютері. Збереження кооперативу окреме, dp_coop.sav: ваше dp.sav він не змінює.",
      L"Gives the server a shared story: the Online entry of the game's main menu and a button on the Multiplayer page. Cutscenes, talks, quests, items, time, weather and enemies are common to all players; they cannot hurt each other, and only the server's player saves. Outside a shared story it changes nothing: the game for one works as without it. Off by default: then there is neither the menu entry nor any code hook of this mode. Needs a restart of the game, for every player. This is a test: only the beginning of the game has been played by two, on one computer. Co-op has a save of its own, dp_coop.sav: it does not change your dp.sav."}, NOTR},
    {{L"Кооператив: спільні вороги", L"Co-op: shared enemies"}, &g_cfg.netFoes, kBool, 0, 1, 1, false, L"Coop", L"CoopFoes", nullptr, nullptr,
     {L"У спільній історії кожного ворога веде одна гра, найближча до нього, а інші показують його там само; здоров'я спільне, тож ворога добивають разом. Вимкнено: у кожного гравця вороги свої. Якщо вороги смикаються або стоять на місці, вимкніть це й напишіть нам. Змінюється одразу, має збігатися в усіх гравців. Експеримент: у грі ще не перевірено.",
      L"In the shared story each enemy is led by one game, the one nearest to it, and the others show it in the same place; its health is common, so an enemy is beaten together. Off: every player has enemies of their own. If enemies twitch or stand still, switch this off and tell us. Changes at once and should be the same for all players. Experimental: not yet checked in the game."}, NOTR},
    {{L"Низ мосту June Bridge", L"June Bridge's underside"}, &g_cfg.expBridge, kBool, 0, 1, 1, true, L"Experimental", L"BridgeUnderside", nullptr, nullptr,
     {L"Знизу крізь цей міст видно небо, а на Xbox 360 він закритий. У моделі низ є, і на його картинці за балками намальовано іржаву плиту, але на ПК плиту вирізано прозорістю. З цією опцією її видно. Якщо цю картинку замінює набір текстур, діє його версія. Потрібен перезапуск. Експеримент: причину знайдено у файлах гри, у грі ще не перевірено.",
      L"From below you see the sky through this bridge, while on the Xbox 360 it is closed. The model has an underside, and its picture shows a rusty plate behind the girders, but on PC the plate is cut out by transparency. With this on, it shows. If a texture pack replaces this picture, the pack's version is used. Needs a restart. Experimental: the cause was found in the game's files, not yet checked in the game."}, NOTR},
    {{L"Налаштування машини", L"Car setup"}, &g_cfg.expCarSetup, kInt, 0, 2, 1, false, L"Experimental", L"CarSetup", ApplyExperimental, kCarSetupTr,
     {L"Порівняння коду двох версій показало, що порт міняє машину, якою керуєте ви: пружини підвіски в 0.9 раза, амортизатори в 12 разів жорсткіші, а сила шин у 15 разів більша, ніж на Xbox 360. Числа самої машини у файлах гри лишилися консольні. «Підвіска Xbox 360» прибирає множники підвіски: кузов знову хитається й нахиляється в поворотах. «Підвіска й шини Xbox 360» прибирає ще й множник шин; це перевірка, з фізичним рушієм порту машина може тримати дорогу надто слабо. Підвіска застосовується, коли ви сідаєте в машину (вийдіть і сядьте знову), шини одразу. Поставте решту пунктів машини на їхні типові значення. Гравець, який це спробував, каже, що стало гірше: кузов надто хиткий, а з консольними шинами машина погано розганяється. Замість цього спробуйте «Стабілізація машини».",
      L"A comparison of the two versions' code shows that the port changes the car you drive: the suspension springs are 0.9 times and the dampers 12 times the Xbox 360's, and the tyre force is 15 times larger. The car's own numbers in the game files are still the console's. 'Xbox 360 suspension' removes the suspension factors: the body sways and leans in turns again. 'Xbox 360 suspension and tyres' also removes the tyre factor; this one is a test, with the port's physics engine the car may hold the road too weakly. The suspension applies when you get into a car (get out and in again), the tyres at once. Put the other car rows back to their defaults. A player who tried it says it is worse: the body sways too much, and with the console's tyres the car pulls badly. Try \"Car stability aid\" instead."}, NOTR},
    {{L"Бокове зчеплення шин, %", L"Sideways tyre grip, %"}, &g_cfg.expCarSideGrip, kInt, 5, 100, 5, false, L"Experimental", L"CarSideGrip", nullptr, nullptr,
     {L"Лише бокова сила шин вашої машини, у відсотках від ігрової: 100 — як у грі. Розгін і гальмування зберігають своє зчеплення. Порт множить силу шин на 15 проти консольного числа, і за логом та словами гравця машина не ковзає: траєкторія повертає так само швидко, як кузов, або й швидше, тож машина крутиться на місці, як іграшкова. З меншою боковою силою шини можуть зісковзнути раніше, ніж машина розвернеться чи перекинеться. Спробуйте 50, 25, 15; 7 — приблизно консольне число. Діє лише на машину, якою керуєте ви. Змінюється одразу. Експеримент: у грі ще не перевірено.",
      L"Only the sideways force of your car's tyres, in percent of the game's: 100 is the game. Pulling away and braking keep their grip. The port multiplies the tyre force by 15 against the console's number, and by a player's log and report the car does not slide: its path turns as fast as its body or faster, so the car pivots on the spot like a toy. With less sideways force the tyres can give way before the car comes round or tips over. Try 50, 25, 15; 7 is about the console's number. Only for the car you drive. Changes at once. Experimental: not yet checked in the game."}, NOTR},
    {{L"Стабілізація машини", L"Car stability aid"}, &g_cfg.expCarStability, kInt, 0, 2, 1, false, L"Experimental", L"CarStability", nullptr, kCarStabilityTr,
     {L"Не дає машині розвернутися на нерівності чи в різкому маневрі. Перед кожним кроком фізики мод порівнює, як швидко обертається кузов і як швидко повертає сама траєкторія машини; різниця між ними — це занос. Малий занос мод не чіпає. Коли кузов починає обертатися значно швидше за траєкторію, зайве обертання гаситься, і кут заносу тримається біля 30° («М'яка») або 15° («Сильна»). Кермо, двигун, шини й підвіска лишаються ігрові. На малій швидкості вимкнено, тож розвороти на місці працюють, як раніше; розворот ручним гальмом на швидкості стане слабшим. Діє лише на машину, якою керуєте ви. Змінюється одразу. У 0.8.26 правило мало ваду й могло саме розкручувати кузов; від 0.8.27 воно лише забирає обертання. Гравець, який спробував 0.8.26, поліпшення не побачив.",
      L"Keeps the car from spinning round on a bump or in a sharp move. Before every physics step the mod compares how fast the body turns with how fast the car's path itself turns; the difference between them is the slide. A small slide is left alone. When the body starts to turn much faster than the path, the extra turn is taken off, and the slide angle is held near 30 degrees (Mild) or 15 (Strong). Steering, engine, tyres and suspension stay the game's. Off at low speed, so turning on the spot works as before; a handbrake turn at speed gets weaker. Only for the car you drive. Changes at once. In 0.8.26 the rule had a fault and could itself spin the body up; from 0.8.27 it only takes rotation off. The player who tried 0.8.26 saw no improvement."}, NOTR},
    {{L"Зчеплення на двох колесах", L"Grip on two wheels"}, &g_cfg.expCarTwoWheelGrip, kInt, 0, 3, 1, false, L"Experimental", L"CarTwoWheelGrip", nullptr, kCarTwoWheelTr,
     {L"Проти різких розворотів машини. Запис гравця показав, що перед майже кожним таким розворотом машина їде на двох колесах чи на одному або летить, а колесо, яке ще торкається землі, передає бічну силу, набагато більшу за своє навантаження (до 240 разів), і розвертає всю машину. Поки машину тримають менш ніж три колеса, мод зменшує бічну силу її шин до 10, 3 або 1 % від ігрової; коли три колеса знову на землі, сила повертається за третину секунди, тож колесо не «хапає» одразу після приземлення. На чотирьох колесах нічого не змінюється. Сила лише зменшується, ніколи не зростає. За звітом гравця краще поводиться лише «М'яко»: за його логом на чотирьох колесах машина їде лише близько 70 % часу, тож «Середньо» й «Сильно» зрізають зчеплення приблизно в третині кроків звичайної їзди. Діє лише на машину, якою керуєте ви. Змінюється одразу. Експеримент: у грі ще не перевірено.",
      L"Against the car's sudden spins. A player's record shows that before nearly every such spin the car rides on two wheels or one, or is in the air, and that the wheel still touching the ground passes on a sideways force far beyond its load (up to 240 times it) and swings the whole car round. While fewer than three wheels carry the car, the mod lowers the sideways force of its tyres to 10, 3 or 1 % of the game's; once three wheels are down again the force comes back over a third of a second, so a wheel does not grab the moment it lands. On four wheels nothing changes. The force is only ever lowered, never raised. By a player's report only Mild behaves better: by his log the car rides on all four wheels only about 70 % of the time, so Medium and Strong cut the grip in about a third of the steps of ordinary driving. Only for the car you drive. Changes at once. Experimental: not yet checked in the game."}, NOTR},
    {{L"Центр мас машини", L"Car's mass centre"}, &g_cfg.expCarMassCentre, kInt, 0, 3, 1, false, L"Experimental", L"CarMassCentre", nullptr, kCarCentreTr,
     {L"Висота центра мас вашої машини відносно тієї, яку задає гра. У 0.8.30 цей рядок опускав центр мас, і поїздка гравця показала протилежне очікуваному: з центром мас на 10 см нижче всі чотири колеса несли машину лише в 49 % кроків фізики, на 30 см нижче — у 14 %, тоді як з ігровою висотою — близько 70 %. Тому від 0.8.31 рядок піднімає центр мас на 10, 20 або 30 см одразу після того, як гра задала свою висоту. Сама гра опускає центр мас, що швидше їде машина (до 33 см на найбільшій швидкості); повний запис поїздки гравця показав, що й вище стає гірше (на 10 см вище всі чотири колеса несли машину в 39 % кроків, на 30 см — у 20 %, з ігровою висотою — у 74 %), тож висота центра мас не є причиною; рядок лишено для порівнянь. Маса, шини, підвіска й двигун лишаються ігровими. На «Як у грі» ігрова висота повертається одразу. Діє лише на машину, якою керуєте ви. Змінюється одразу. Експеримент: у грі ще не перевірено.",
      L"The height of your car's mass centre against the one the game sets. In 0.8.30 this row lowered the mass centre, and a player's drive showed the opposite of what was expected: with it 10 cm lower all four wheels carried the car in only 49 % of the physics steps, with 30 cm lower in 14 %, against about 70 % at the game's height. So from 0.8.31 the row raises the mass centre by 10, 20 or 30 cm, right after the game has set its own height. The game itself lowers the mass centre the faster the car goes (by up to 33 cm at the top speed); a player's full trace showed that higher is worse as well (10 cm higher: all four wheels carried the car in 39 % of the steps, 30 cm higher in 20 %, at the game's height in 74 %), so the height of the mass centre is not the cause; the row is kept for comparisons. Mass, tyres, suspension and engine stay the game's. With \"The game's\" the game's height is back at once. Only for the car you drive. Changes at once. Experimental: not yet checked in the game."}, NOTR},
    {{L"Притиск машини до дороги", L"Car's downforce"}, &g_cfg.expCarDownforce, kInt, 0, 3, 1, false, L"Experimental", L"CarDownforce", nullptr, kCarPressTr,
     {L"Щоб у поворотах машина не ставала на два колеса. Повний запис поїздки гравця показав: поки всі чотири колеса на дорозі, вони несуть лише чверть ваги машини (бібліотека фізики гри ділить силу тяжіння на кількість дотиків тіла), тому підвіска майже повністю розтиснута, і вже за нахилу кузова на два градуси внутрішні колеса повисають. Мод додає силу, яка тисне машину прямо вниз так, щоб кожне колесо, що торкається дороги, несло в 1,5, 2 або 3 рази більше, ніж у машини, яка стоїть, і водночас піднімає центр мас на стільки, на скільки ця сила притискає кузов, щоб він лишився на рівні дороги, де його тримає гра. У повітрі сили немає, на місці й на малій швидкості теж (вона наростає від 5 до 30 % найбільшої швидкості), тож стоїть машина так само, як у грі. Зворотний бік: на ходу кузов сидить нижче (приблизно на 4, 8 або 16 см), і на різкій нерівності підвіска раніше доходить до упору. Притиск версій 0.8.30–0.8.35 був у багато разів слабший (додавав колесам близько десятої частини навантаження) і користі не дав. Діє лише на машину, якою керуєте ви. Змінюється одразу. Експеримент: у грі ще не перевірено.",
      L"So that the car does not go onto two wheels in corners. A player's full trace of a drive showed that while all four wheels are on the road they carry only a quarter of the car's weight (the game's physics library divides gravity by the number of things the body touches), so the suspension is almost fully extended and the inner wheels hang as soon as the body leans by two degrees. The mod adds a force that pushes the car straight down so that every wheel touching the road carries 1.5, 2 or 3 times what it carries when the car stands, and at the same time raises the mass centre by as much as that force presses the body down, so that it stays level with the road, where the game keeps it. There is no push in the air and none at rest or at low speed (it comes in between 5 and 30 % of the top speed), so the car stands just as in the game. The other side of it: on the move the body sits lower (by about 4, 8 or 16 cm) and the suspension reaches the end of its travel sooner on a hard bump. The downforce of 0.8.30 to 0.8.35 was many times weaker (it added about a tenth to the wheels' load) and gave no gain. Only for the car you drive. Changes at once. Experimental: not yet checked in the game."}, NOTR},
    {{L"Повна вага тіл у фізиці", L"Full weight of bodies in the physics"}, &g_cfg.expFullWeight, kBool, 0, 1, 1, false, L"Experimental", L"PhysicsFullWeight", nullptr, nullptr,
     {L"Перевірка причини для машини, що стає на два колеса. Бібліотека фізики гри ділить силу тяжіння на кількість дотиків тіла, тому машина на чотирьох колесах тисне на підвіску лише чвертю своєї ваги. Цей рядок вимикає таке ділення в самій бібліотеці. Діє на всі тіла гри, не лише на вашу машину: усі машини сидять приблизно на 23 см нижче, а предмети, що лежать чи спираються на щось, тиснуть усією вагою. Мод піднімає центр мас кожної машини, якою хтось керує, на стільки, на скільки просідає її підвіска. Поки рядок увімкнено, «Притиск машини до дороги» не діє. За моделлю це приблизно так само добре, як притиск на рівні «Середній»; рядок потрібен, щоб побачити, чи справді річ у діленні. Змінюється одразу. Експеримент: у грі ще не перевірено.",
      L"A test of the cause for the car that goes onto two wheels. The game's physics library divides gravity by the number of things a body touches, so a car on four wheels presses on its suspension with only a quarter of its weight. This row switches that division off in the library itself. It acts on every body of the game, not only on your car: all cars sit about 23 cm lower, and things that lie or lean on something press with their whole weight. The mod raises the mass centre of every driven car by the distance its suspension gives way. While the row is on, \"Car's downforce\" does nothing. By a model it is about as good as the downforce at its Medium level; the row is there to see whether the division really is the cause. Changes at once. Experimental: not yet checked in the game."}, NOTR},
    {{L"Запис машини в лог", L"Car record in the log"}, &g_cfg.expCarLog, kBool, 0, 1, 1, false, L"Experimental", L"CarLog", nullptr, nullptr,
     {L"Нічого не змінює в грі, лише записує. Коли машину різко розвертає, мод зберігає в UltimateFix\\ufx.log шістнадцять кроків фізики довкола цієї миті: швидкість, обертання кузова, кермо, а для кожного колеса — чи стоїть воно на землі, навантаження, ковзання й силу, яку воно передало. Так видно, що саме сталося перед розворотом. Не більше десяти записів за сеанс. Потрібен для звітів про керування машиною: увімкніть, проїдьтеся до розвороту й надішліть лог. Діє лише на машину, якою керуєте ви. Змінюється одразу. Експеримент: у грі ще не перевірено.",
      L"Changes nothing in the game, it only records. When the car is thrown round, the mod saves into UltimateFix\\ufx.log the sixteen physics steps around that moment: speed, the body's rotation, steering, and for every wheel whether it stands on the ground, its load, its slip and the force it passed on. That shows what happened just before the spin. Ten records a session at most. Meant for reports about the car's handling: switch it on, drive until the car spins, and send the log. Only for the car you drive. Changes at once. Experimental: not yet checked in the game."}, NOTR},
    {{L"Повний запис машини у файл", L"Full car trace to a file"}, &g_cfg.expCarTrace, kBool, 0, 1, 1, false, L"Experimental", L"CarTrace", nullptr, nullptr,
     {L"Нічого не змінює в грі, лише записує. Поки машина рухається, кожен виклик її керування (раз на кадр) стає рядком файлу UltimateFix\\car_trace.csv: час, швидкість, кермо, положення й нахил кузова, його швидкість і обертання, центр мас, а для кожного колеса — навантаження, точка й напрямки дотику, ковзання, передана сила, хід підвіски, оберти, кут повороту, тяга й гальмо. Також записує, що в цю мить зробили правила самого мода. Близько 4 МБ за хвилину, щонайбільше 48 МБ; з кожним запуском гри файл починається заново. Потрібен для звітів про керування машиною: увімкніть, проїдьтеся кілька хвилин і надішліть цей файл разом з UltimateFix\\ufx.log (у zip він стає значно меншим). Діє лише на машину, якою керуєте ви. Змінюється одразу. Експеримент: у грі ще не перевірено.",
      L"Changes nothing in the game, it only records. While the car moves, every call of its control (once a frame) becomes one line of the file UltimateFix\\car_trace.csv: time, speed, steering, the body's place and tilt, its velocity and rotation, the mass centre, and for every wheel its load, the point and directions of its contact, slip, the force it passed on, suspension travel, axle speed, steering angle, drive and brake torque. It also notes what the mod's own rules did at that moment. About 4 MB a minute, 48 MB at most; the file starts anew with every start of the game. Meant for reports about the car's handling: switch it on, drive for a few minutes and send this file together with UltimateFix\\ufx.log (it gets much smaller in a zip). Only for the car you drive. Changes at once. Experimental: not yet checked in the game."}, NOTR},
    {{L"Зчеплення шин, %", L"Tyre grip, %"}, &g_cfg.expCarGrip, kInt, 50, 300, 25, false, L"Experimental", L"CarGrip", nullptr, nullptr,
     {L"Наскільки сильно шини вашої машини тримають дорогу, у відсотках від того, що дає гра: 100 — як у грі. Більше — машину менше заносить і розвертає на нерівностях і в поворотах; спробуйте 150–200. Діє лише на машину, якою керуєте ви. Змінюється одразу. Доки стоїть 100, мод нічого не чіпає. Експеримент: у грі ще не перевірено.",
      L"How hard the tyres of your car hold the road, in percent of what the game gives: 100 is the game. More means the car slides and spins less on bumps and in turns; try 150 to 200. Only for the car you drive. Changes at once. While it stays at 100 the mod touches nothing. Experimental: not yet checked in the game."}, NOTR},
    {{L"Ще 13 лічильників для високого FPS", L"13 more counters for high FPS"}, &g_cfg.expMoreTicks, kBool, 0, 1, 1, true, L"Experimental", L"MoreTickCounters", nullptr, nullptr,
     {L"Гра рахує частину таймерів цілими кроками кадру; понад 120 кадрів/с такі лічильники стоять. Мод уже виправляє 88 з них, тут ще 13, знайдених пізніше (серед них лічильник часу гри). Працює разом із «Фізика в реальному часі понад 120 к/с». Експеримент: знайдено порівнянням із кодом Xbox 360, у грі ще не перевірено.",
      L"The game counts some timers in whole frame steps; above 120 frames/s such counters stand still. The mod already fixes 88 of them, these are 13 more found later (the play time counter among them). Works together with \"Real-time physics above 120 fps\". Experimental: found by comparing with the Xbox 360 code, not yet checked in the game."}, NOTR},
    {{L"Дальність, клас 3 (гра 5000)", L"Draw distance, class 3 (game: 5000)"}, &g_cfg.farClass3, kInt, 5000, 10000, 1000, false, L"World", L"FarClass3", ApplyWorldDistance, nullptr,
     {L"Далі цієї відстані об'єкти класу 3 не малюються. Числа це одиниці світу: усе місто близько 80000 завширшки, а гра завантажує навколо вас область приблизно 10000. Тому більше 10000 поставити не можна: це нічого не додало б. Типово 5000 (як у грі).", L"Class 3 objects farther than this are not drawn. The numbers are world units: the whole town is about 80000 wide and the game loads an area of about 10000 around you, so the value stops at 10000: more would add nothing. Default 5000 (as the game)."}, {L"Дальність малювання", L"Draw distance"}},
    {{L"Дальність, клас 4 (гра 1000)", L"Draw distance, class 4 (game: 1000)"}, &g_cfg.farClass4, kInt, 1000, 5000, 500, false, L"World", L"FarClass4", ApplyWorldDistance, nullptr,
     {L"Відстань, на якій зникають об'єкти класу 4 (двері, манекени тощо). Гра 1000, найбільше 5000: далі нічого не змінюється, бо завантажена область обмежена.", L"Distance at which class 4 objects (doors, mannequins, ...) vanish. Game 1000, at most 5000: beyond that nothing changes, the loaded area is limited."}, NOTR},
    {{L"Двері, будки й автомати (гра 500)", L"Doors, booths and vending machines (game 500)"}, &g_cfg.farClass5, kInt, 500, 10000, 500, false, L"World", L"FarClass5", ApplyWorldDistance, nullptr,
     {L"Двері будівель, будки й автомати у грі не малюються далі 500: здалеку видно порожній отвір. Типово 3000; якщо вони ще з'являються на очах, ставте більше (найбільше 10000, далі гра нічого не вантажить).", L"Doors of buildings, booths and vending machines are not drawn beyond 500 in the game: from afar there is an empty doorway. Default 3000; if they still appear in sight, set more (at most 10000: the game loads nothing beyond)."}, NOTR},
    {{L"Радіус активації об'єктів (×, гра: 1)", L"Object activation radius (×, game: 1)"}, &g_cfg.activationScale, kInt, 1, 3, 1, false, L"World", L"ActivationScale", ApplyWorldExtra, nullptr,
     {L"Радіус, у якому об'єкти оновлюються (ШІ, анімація). Більше значення: більше навантаження.", L"Radius in which objects are updated (AI, animation). More: more load."}, {L"Об'єкти", L"Objects"}},
    {{L"Дальність деталей LOD (×, гра 1)", L"Model detail distance, LOD (×, game: 1)"}, &g_cfg.lodScale, kInt, 1, 4, 1, false, L"World", L"LodScale", ApplyWorldExtra, nullptr,
     {L"Детальні моделі лишаються далі від камери. Більше значення: більше трикутників.", L"Detailed models stay farther from the camera. More: more triangles."}, NOTR},
    {{L"Повні далекі моделі (×, гра 1)", L"Full model of far objects (×, game: 1)"}, &g_cfg.alt3dScale, kInt, 1, 3, 1, false, L"World", L"Alternate3DScale", nullptr, nullptr,
     {L"Проти появи будинків і предметів перед носом: далекі об'єкти, які гра малює спрощеними, отримують повну модель з більшої відстані. 2 це ще одне кільце клітинок, 3 вся завантажена область. Потребує памʼяті (4 ГБ, мод ставить сам). ЕКСПЕРИМЕНТАЛЬНО: далекі об'єкти можуть мерехтіти; тоді поставте 1. Змінюється одразу.", L"Against buildings and props popping in right in front of you: far objects that the game draws in a simplified form get their full model from farther away. 2 is one more ring of cells, 3 the whole loaded area. Needs memory (4 GB, set by the mod). EXPERIMENTAL: far objects may flicker; if so, set 1. Changes at once."}, NOTR},
    {{L"Повна деталізація зовнішніх клітинок", L"Full detail in the outer cells"}, &g_cfg.highDetail, kBool, 0, 1, 1, false, L"World", L"HighDetail", ApplyWorldExtra, nullptr,
     {L"Зовнішнє кільце світу вантажиться з повним набором ресурсів. Потребує багато пам'яті (4 ГБ, мод ставить сам).", L"The outer ring of the world loads the full resource set. Needs a lot of memory (4 GB, set by the mod)."}, NOTR},
    {{L"Видимість в інтер'єрах", L"Visibility indoors"}, &g_cfg.interiorVisibility, kInt, 0, 2, 1, false, L"World", L"InteriorVisibility", ApplyWorldExtra, nullptr,
     {L"Подушки й речі біля стін і дзеркал зникали через хибний тест. 0 як у грі, 1 міст на першому місці, 2 на обох.", L"Pillows and props near walls and mirrors vanished because of a faulty test. 0 as the game, 1 bridge at the first place, 2 at both."},
     {L"Інтер'єри", L"Interiors"}},
    RESET_ITEM
};
Item g_pageGameplay[] = {
    {{L"Складність (нова гра і зараз)", L"Difficulty (new game and now)"}, &g_cfg.difficulty, kInt, 0, 2, 1, false, L"Gameplay", L"Difficulty", ApplyDifficulty, kDifficultyTr,
     {L"PC-версія завжди стартувала на легкій, консоль на звичайній. Змінюється одразу, навіть у грі; екран вибору нової гри відкривається на цій складності. Діє лише з DifficultyControl=1 в UltimateFix.ini (так типово).", L"The PC version always started on easy, the console on normal. Changes at once, even in the game; the new-game selection screen opens on it. Works only with DifficultyControl=1 in UltimateFix.ini (the default)."},
     {L"Складність", L"Difficulty"}},
    {{L"Відбиття на мокрих поверхнях", L"Wet surface reflections"}, &g_cfg.wetReflections, kBool, 0, 1, 1, false, L"Gameplay", L"WetReflections", ApplyGameplay, nullptr,
     {L"Вмикає недосяжний у PC-коді шлях вологих відбиттів: калюжі й мокрий асфальт відбивають світло. Ідея й адреса з ZachFix; перевірено в грі. Змінюється одразу.", L"Turns on the wet reflection path that the PC code never reaches: puddles and wet asphalt reflect light. The idea and the address come from ZachFix; checked in the game. Changes at once."}, {L"Вигляд і бій", L"Look and combat"}},
    {{L"Допуск кута прицілу (при збоях)", L"Aim angle tolerance (only for glitches)"}, &g_cfg.aimTolerance, kBool, 0, 1, 1, true, L"Gameplay", L"AimTolerance", nullptr, nullptr,
     {L"Порівняння меж кута камери з допуском. Потрібне лише коли приціл «залипає» біля межі.", L"Compares the camera angle limits with a tolerance. Only needed when the aim sticks at the limit."}, NOTR},
    {{L"Об'ємний звук 5.1 / 7.1", L"Surround sound 5.1 / 7.1"}, &g_cfg.surround, kInt, 0, 2, 1, false, L"Audio", L"Surround", ApplySurround, kSurroundTr,
     {L"Діє лише тоді, коли звуковий пристрій у Windows має більше двох каналів (5.1, 7.1, просторовий звук для навушників); на стерео нічого не змінюється. Гра щокадру задає кожному звуку гучність у вигляді, придатному лише для стерео. Пристрій із більшою кількістю каналів, найімовірніше, такого не приймає, і звук лишається там і з тією гучністю, з якими почався (гравці описували звук гальм, що не стихає). «Авто» робить як на Xbox 360: звук у світі чутно з того боку, де його джерело, решта звуків іде на передні й тилові колонки. Якщо ліве й праве переплутані, оберіть «Авто, боки навпаки». У грі ще не перевірено; що знайдено й зроблено, пише UltimateFix\\ufx.log (рядки «audio:»). Змінюється одразу.",
      L"Acts only when the Windows sound device has more than two channels (5.1, 7.1, spatial sound for headphones); on stereo nothing is changed. Every frame the game gives each sound a volume made for stereo only, which a wider device should not take: the sound then keeps the place and the volume it started with (players described a brake sound that never stops). 'Auto' does what the Xbox 360 did: a sound in the world is heard from the side its source is on, other sounds go to the front and rear speakers. If left and right are mixed up, choose 'Auto, sides swapped'. Not yet checked in the game; UltimateFix\\ufx.log says what was found and done (lines starting with 'audio:'). Changes at once."},
     {L"Звук", L"Sound"}},
    RESET_ITEM
};
// The waypoint to the game's objective: the key (always with Ctrl) and a button that does the same, for the pad.
const int kObjectiveKeys[3] = {0, VK_F7, VK_F8};
const Tr kObjectiveKeyNames[3] = {{L"Вимкнено", L"Off"}, {L"Ctrl+F7", L"Ctrl+F7"}, {L"Ctrl+F8", L"Ctrl+F8"}};
void FormatObjectiveKey(int v, wchar_t* out) { wsprintfW(out, g_cfg.language == 1 ? L"Ctrl + key %d" : L"Ctrl + клавіша %d", v); }
int g_objectivePick = 0;
const int kObjectiveValues[1] = {1};
const Tr kObjectiveNames[1] = {{L"Поставити", L"Set"}};
void DoObjective() { g_objectivePick = 0; WaypointToObjective(); }

Item g_pageMapItems[] = {
    {{L"Мітка (F7): на мапі й у світі", L"Waypoint (F7): map and world"}, &g_cfg.waypoint, kBool, 0, 1, 1, true, L"Waypoint", L"Enabled", nullptr, nullptr,
     {L"F7 на мапі паузи ставить мітку в центрі мапи (де хрестик), F7 у світі ставить її там, де ви стоїте (або де вільна камера); Shift+F7 прибирає. У світі над місцем мітки висить напис «N Yards» ігровим шрифтом (як у самій грі), за краєм екрана він стоїть на краю зі стрілкою; у катсценах напису немає. На мапі червоний X, коли увімкнено «Усі плитки мапи» і мапа не обертається (північ або південь угорі). Те саме робить натискання тачпада DualSense. Потрібен перезапуск.",
      L"F7 on the pause map sets the waypoint at the middle of the map (the cross), F7 in the world sets it where you stand (or where the free camera is); Shift+F7 removes it. In the world an \"N Yards\" label in the game's font hangs over the place (like the game's own), off the screen it sits on the edge with an arrow; in cutscenes there is no label. On the map a red X, when 'All map tiles' is on and the map does not turn (north or south up). A DualSense touchpad click does the same. Needs a restart."},
     {L"Мітка", L"Waypoint"}},
    {{L"Мітка як ціль гри (мінімапа)", L"Waypoint as a game objective"}, &g_cfg.waypointMinimap, kBool, 0, 1, 1, true, L"Waypoint", L"Minimap", nullptr, nullptr,
     {L"Мітка стає точкою цілі в рідному списку мапи гри: на мінімапі з'являються червоні стрілки гри на краю в бік мітки (чим далі, тим їх більше), на мапі паузи іконка цілі. Так само, як гра показує свої завдання. Потрібен перезапуск.",
      L"The waypoint becomes an objective point in the game's own map list: the minimap shows the game's red arrows on its edge towards the waypoint (more of them the farther it is), the pause map shows the objective icon. Just like the game shows its own goals. Needs a restart."},
     NOTR},
    {{L"Напис мітки за краєм екрана", L"Waypoint label off the screen"}, &g_cfg.waypointEdge, kBool, 0, 1, 1, false, L"Waypoint", L"EdgeLabel", nullptr, nullptr,
     {L"Коли мітка поза екраном або за спиною, показувати відстань біля краю зі стрілкою. Вимкнено (типово): нічого, як у міток самої гри; напрямок видно на мінімапі.", L"When the waypoint is off the screen or behind you, show the distance at the edge with an arrow. Off (default): nothing, like the game's own marks; the minimap shows the way."}, NOTR},
    {{L"Стрілки гри над міткою", L"The game's arrows over the waypoint"}, &g_cfg.waypointBeacon, kBool, 0, 1, 1, true, L"Waypoint", L"Beacon", nullptr, nullptr,
     {L"Поки місце мітки видно на екрані, над ним стоять рідні червоні стрілки гри з написом «N Yards», як над сюжетними цілями (чим далі, тим стрілок більше; ближче 15 ярдів вони зелені). Напис мода лишається, коли мітка за краєм екрана чи позаду, і поки гра не завантажила картинку стрілок. Вимкнути можна одразу; щоб увімкнути знову, потрібен перезапуск.",
      L"While the waypoint's place is on the screen, the game's own red arrows with \"N Yards\" stand over it, as over story goals (more arrows the farther it is; green within 15 yards). The mod's label stays for a waypoint off the screen or behind you, and while the game has not loaded the arrow picture. Turning it off works at once; turning it back on needs a restart."},
     NOTR},
    {{L"Мітка на ціль гри: клавіша", L"Waypoint to the game's objective: key"}, &g_cfg.waypointObjectiveKey, kInt, 0, 254, 1, false, L"Waypoint", L"ObjectiveKey", nullptr, nullptr,
     {L"Ctrl і ця клавіша ставлять мітку на поточну ціль гри (спершу сюжетне місце призначення, потім інші точки цілей на мапі), тож відстань і стрілка на краю екрана працюють і для сюжетних цілей. Ще одне натискання: наступна ціль, якщо їх кілька. Якщо цілі на мапі немає, нічого не зміниться. Там, де гра вже показує над ціллю свої стрілки, мод других не малює. Enter: свій код клавіші. Змінюється одразу.",
      L"Ctrl and this key put the waypoint on the game's current objective (the story destination first, then the other objective points of the map), so the distance and the arrow on the screen edge work for story goals too. Press again for the next one when there are several. With no objective on the map nothing changes. Where the game already shows its own arrows over the goal, the mod draws no second ones. Enter: a key code of your own. Changes at once."},
     NOTR, kObjectiveKeys, 3, kObjectiveKeyNames, FormatObjectiveKey},
    {{L"Мітка на поточну ціль гри", L"Waypoint to the game's current objective"}, &g_objectivePick, kInt, 0, 1, 1, false, nullptr, nullptr, DoObjective, nullptr,
     {L"Те саме, що Ctrl+F7, кнопкою: зручно з ґеймпадом. Працює під час гри; якщо цілі на мапі немає, мітка лишається як була. Що гра зараз вважає ціллю, видно в розділі «Сюжет».",
      L"The same as Ctrl+F7, as a button: handy with a gamepad. Works while playing; with no objective on the map the waypoint stays as it was. The Story section shows what the game counts as the goal now."},
     NOTR, kObjectiveValues, 1, kObjectiveNames, nullptr, false},
    {{L"Орієнтація мапи", L"Map orientation"}, &g_cfg.mapOrientation, kInt, 0, 2, 1, false, L"Map", L"Orientation", ApplyMapFix, kMapOrientTr,
     {L"Обертається як у грі, або північ чи південь завжди угорі (стрілка Йорка обертається замість мапи).", L"Rotates as in the game, or north or south is always up (York's arrow turns instead of the map)."}, {L"Мапа", L"Map"}},
    {{L"Найменший масштаб, %", L"Smallest zoom, %"}, &g_cfg.mapMinZoom, kInt, 10, 100, 5, false, L"Map", L"MinZoom", ApplyMapFix, nullptr,
     {L"Наскільки можна віддалити мапу (гра: 100). 20 показує все місто.", L"How far the map can zoom out (game: 100). 20 shows the whole town."}, NOTR},
    {{L"Масштаб при відкритті, %", L"Zoom when opened, %"}, &g_cfg.mapDefaultZoom, kInt, 10, 350, 10, false, L"Map", L"DefaultZoom", ApplyMapFix, nullptr,
     {L"З яким масштабом відкривається мапа.", L"The zoom the map opens with."}, NOTR},
    {{L"Усі плитки мапи", L"All map tiles"}, &g_cfg.mapFix, kBool, 0, 1, 1, true, L"Map", L"Enabled", nullptr, nullptr,
     {L"Малює всі 64 плитки одразу й тримає їх у пам'яті (близько 100 МБ). Вимкнення повертає мапу гри.", L"Draws all 64 tiles at once and keeps them in memory (about 100 MB). Turning it off restores the game's map."}, NOTR},
    RESET_ITEM
};
Item g_pageInput[] = {
    {{L"Автоперемикання клавіатура / ґеймпад", L"Auto switch keyboard / gamepad"}, &g_cfg.autoSwitchInput, kBool, 0, 1, 1, false, L"Input", L"AutoSwitch", nullptr, nullptr,
     {L"Без цього гра в режимі клавіатури ігнорує ґеймпад. Режим міняється за тим, чим ви щойно скористались.", L"Without it the game in keyboard mode ignores the gamepad. The mode follows whatever you used last."},
     {L"Ґеймпад", L"Gamepad"}},
    {{L"DualSense / DualShock як Xbox 360", L"DualSense / DualShock as an Xbox 360 pad"}, &g_cfg.sonyLayout, kBool, 0, 1, 1, false, L"Input", L"SonyLayout", nullptr, nullptr,
     {L"Переводить осі й кнопки Sony в розкладку Xbox, яку чекає гра (камера не крутиться сама).", L"Converts Sony axes and buttons to the Xbox layout the game expects (the camera no longer spins by itself)."}, NOTR},
    {{L"Бокове переміщення в бою на LB/RB", L"Combat strafe on LB/RB"}, &g_cfg.combatStrafe, kBool, 0, 1, 1, false, L"Input", L"CombatStrafe", nullptr, nullptr,
     {L"Як на консолі: у режимі прицілювання на ціль LB/RB роблять крок убік. Ці кнопки також зайняті: LB прицілювання, RB постріл (з «Приціл на L2, стрільба на R2»: L1 біг, R1 затримка дихання й захоплення цілі), тож натискання будь-якої з них під час захоплення цілі теж робить крок убік. Змінюється одразу. Експериментально.", L"As on the console: while locked on a target LB/RB sidestep. These buttons are also bound: LB aim, RB fire (with 'Aim on L2, fire on R2': L1 run, R1 hold breath and lock-on), so pressing either while locked on also sidesteps. Changes at once. Experimental."}, NOTR},
    {{L"Швидкий розворот, як на Xbox 360", L"Quick turn, as on the Xbox 360"}, &g_cfg.quickTurn, kBool, 0, 1, 1, false, L"Input", L"QuickTurn", nullptr, nullptr,
     {L"Як на консолі: Йорк стоїть чи йде спиною до камери, ви тягнете лівий стік назад і водночас (щонайпізніше за п'яту частину секунди) натискаєте кнопку бігу, і він розвертається на місці. Пізніше Йорк уже встигає повернутися сам. Кнопка бігу: L1 з пунктом «Приціл на L2, стрільба на R2», лівий триґер у розкладці гри; на клавіатурі S разом із лівим Shift. Якщо біг уже затиснутий, нічого не міняється: Йорк повертається сам, як і раніше. Не діє під час прицілювання, в машині, у катсценах і з відкритим цим меню. Змінюється одразу. Експериментально.", L"As on the console: with York standing or walking with his back to the camera, pull the left stick back and press Run at the same moment (at the latest a fifth of a second later), and he turns around on the spot. Later York has already turned by himself. Run is L1 with 'Aim on L2, fire on R2', the left trigger in the game's layout; on the keyboard S together with Left Shift. If Run is already held nothing changes: York turns by himself as before. Not while aiming, in a car, in cutscenes or with this menu open. Changes at once. Experimental."}, NOTR},
    {{L"Приціл на L2, стрільба на R2", L"Aim on L2, fire on R2"}, &g_cfg.triggerFire, kBool, 0, 1, 1, false, L"Input", L"TriggerFire", nullptr, nullptr,
     {L"Приціл на лівому триґері, стрільба на правому; біг переходить на L1, затримка дихання й захоплення цілі на R1. Для машини є окремий пункт нижче. Розкладка гри лишається на ґеймпаді Sony, який гра читає через Windows із вимкненим пунктом «DualSense / DualShock як ґеймпад Xbox 360». Вимкнено: приціл L1, стрільба R1, як у грі. Змінюється одразу.", L"Aim on the left trigger, fire on the right; run moves to L1, hold breath and lock-on to R1. The car has its own row below. The game's layout stays on a Sony pad read through Windows with 'DualSense / DualShock as an Xbox 360 pad' off. Off: aim L1, fire R1, as the game. Changes at once."}, NOTR},
    {{L"Газ на R2, гальмо на L2 в машині", L"Gas on R2, brake on L2 in the car"}, &g_cfg.triggerDrive, kBool, 0, 1, 1, false, L"Input", L"TriggerDrive", nullptr, nullptr,
     {L"За кермом газ на правому триґері, гальмо й задній хід на лівому, як на консолі; решта кнопок машини лишається там, де їх має гра. Сирена / прискорення переходять на бічні кнопки L1 і R1. Вимкнено: розкладка гри (гальмо L1, газ R1). Не діє на ґеймпаді Sony, який гра читає через Windows із вимкненим пунктом «DualSense / DualShock як ґеймпад Xbox 360». Змінюється одразу.", L"Behind the wheel the gas is on the right trigger, the brake and reverse on the left, as on the console; the car's other buttons stay where the game has them. Siren / boost move to the shoulder buttons L1 and R1. Off: the game's layout (brake L1, gas R1). Not on a Sony pad read through Windows with 'DualSense / DualShock as an Xbox 360 pad' off. Changes at once."}, NOTR},
    {{L"Поміняти місцями триґери L2/R2", L"Swap the L2/R2 triggers"}, &g_cfg.swapTriggers, kBool, 0, 1, 1, false, L"Input", L"SwapTriggers", nullptr, nullptr,
     {L"Міняє місцями L2 і R2: кнопки, вісь триґерів і ефекти DualSense. Не діє на ґеймпад Sony з вимкненим пунктом «DualSense / DualShock як ґеймпад Xbox 360» і на 4-осьові ґеймпади DirectInput, де вісь Z це правий стік.", L"Swaps L2 and R2: the buttons, the trigger axis and the DualSense effects. Not on a Sony pad with 'DualSense / DualShock as an Xbox 360 pad' off, nor on 4-axis DirectInput pads, whose Z axis is the right stick."}, NOTR},
    {{L"Ґеймпад через XInput (запасний)", L"Gamepad through XInput (fallback)"}, &g_cfg.xinputFallback, kBool, 0, 1, 1, false, L"Input", L"XInputFallback", nullptr, nullptr,
     {L"Страховка для Steam Input, DS4Windows, Xbox-ґеймпада.", L"A fallback for Steam Input, DS4Windows, an Xbox pad."}, NOTR},
    {{L"Виправляти осі правого стіка", L"Correct the right stick's axes"}, &g_cfg.rightStickCheck, kBool, 0, 1, 1, false, L"Input", L"RightStickCheck", nullptr, nullptr,
     {L"Буває, що Windows описує правий стік ґеймпада Xbox неправильно (найчастіше, коли гру запущено через Steam): камера їде вбік, коли стік тягнуть угору чи вниз. Мод порівнює стік із XInput і, якщо осі переплутані, читає його звідти. Вимкніть, якщо стік уже виправляє розкладка Steam Input для цієї гри: разом вони повертають його ще раз. Або лишіть увімкненим і поверніть у Steam типову розкладку. Змінюється одразу.", L"Windows sometimes describes the right stick of an Xbox pad wrongly (mostly with the game started through Steam): the camera moves sideways when the stick is pushed up or down. The mod compares the stick with XInput and reads it from there when the axes are mixed up. Turn this off if a Steam Input layout for this game already corrects the stick: both together turn it again. Or leave it on and put the default layout back in Steam. Changes at once."}, NOTR},
    {{L"Відсутній ґеймпад питати у фоні", L"Ask about a missing gamepad in the background"}, &g_cfg.padPollThread, kBool, 0, 1, 1, false, L"Input", L"PadPollThread", nullptr, nullptr,
     {L"Коли ґеймпада немає, Windows на деяких системах відповідає на питання про нього 18-60 мс, і гра смикалась двічі на секунду. Увімкнено: про відсутній ґеймпад двічі на секунду питає окремий фоновий потік, а гра одразу отримує його останню відповідь. Щойно ґеймпад з'явиться, гра знову сама читає його щокадру (підключений ґеймпад відповідає швидко). Вимкнено: питає сама гра, двічі на секунду. Змінюється одразу.",
      L"With no gamepad, Windows takes 18-60 ms to answer a question about it on some systems, and the game hitched twice a second. On: a background thread asks about the missing gamepad twice a second, and the game gets its last answer at once. As soon as a gamepad appears, the game reads it itself every frame again (a connected gamepad answers fast). Off: the game asks itself, twice a second. Changes at once."}, NOTR},
    {{L"DualSense напряму через HID", L"DualSense directly over HID"}, &g_cfg.nativeDualSense, kBool, 0, 1, 1, true, L"Input", L"NativeDualSense", nullptr, nullptr,
     {L"Типово увімкнено: мод сам шукає DualSense і, якщо Windows дає відкрити пристрій, читає його напряму, а гра отримує ці дані замість ґеймпада з Windows. Так буває й з увімкненим Steam Input, і тоді його розкладка для гри не діє: щоб нею користуватися, вимкніть цей пункт. Через Bluetooth вібрація й адаптивні триґери працюють лише з цим пунктом; через USB працюють і без нього. Без DualSense нічого не змінює, гра читає ґеймпад як раніше. Потрібен перезапуск.",
      L"On by default: the mod looks for a DualSense and, when Windows lets it open the device, reads it directly, and the game gets that instead of the pad Windows shows it. That also happens with Steam Input on, and then Steam Input's mapping for the game does not apply: to use it, turn this off. Over Bluetooth, rumble and adaptive triggers work only with this on; over USB they work without it too. With no DualSense nothing changes and the game reads the pad as before. Needs a restart."}, NOTR},
    {{L"Адаптивні триґери DualSense", L"DualSense adaptive triggers"}, &g_cfg.adaptiveTriggers, kBool, 0, 1, 1, false, L"Input", L"AdaptiveTriggers", nullptr, nullptr,
     {L"Триґер пострілу відчувається по-різному для різної зброї (пістолет, дробовик, автомат, гранатомет...). Діє лише з увімкненим «Приціл на L2, стрільба на R2»; з «Поміняти місцями триґери L2/R2» ефект переходить на лівий триґер. За кермом діють окремі рядки нижче. Потрібен DualSense, який Windows бачить як Sony (Steam Input для гри вимкнено), USB або Bluetooth. Змінюється одразу.", L"The fire trigger feels different for different weapons (pistol, shotgun, SMG, RPG...). Works only with 'Aim on L2, fire on R2' on; with 'Swap the L2/R2 triggers' the effect moves to the left trigger. Behind the wheel the rows below apply. Needs a DualSense that Windows sees as a Sony pad (Steam Input off for the game), USB or Bluetooth. Changes at once."},
     {L"Адаптивні триґери", L"Adaptive triggers"}},
    {{L"Сила ефекту, %", L"Effect strength, %"}, &g_cfg.adaptiveStrength, kInt, 0, 100, 10, false, L"Input", L"AdaptiveStrength", nullptr, nullptr,
     {L"Загальна сила опору й вібрації триґерів. 0 вимикає ефекти.", L"Overall strength of the trigger resistance and vibration. 0 turns the effects off."}, NOTR},
    {{L"Легкий опір триґера прицілу", L"Light resistance of the aim trigger"}, &g_cfg.adaptiveAim, kBool, 0, 1, 1, false, L"Input", L"AdaptiveAim", nullptr, nullptr,
     {L"Триґер прицілу трохи тримає, коли ви цілитесь (лише з «Приціл на L2, стрільба на R2»; з «Поміняти місцями триґери L2/R2» це правий триґер).", L"The aim trigger pushes back a little while you aim (only with 'Aim on L2, fire on R2'; with 'Swap the L2/R2 triggers' it is the right one)."}, NOTR},
    {{L"Тест ефекту (відчуйте триґер)", L"Effect test (feel the trigger)"}, &g_cfg.triggerTest, kInt, 0, 6, 1, false, nullptr, nullptr, nullptr, kTriggerTestTr,
     {L"Діє, поки відкрите меню, навіть із вимкненими адаптивними триґерами: виберіть ефект стрілками й натискайте правий триґер. Клік пістолета, важкий клік, вібрація автомата, опір, повільна вібрація, обидва триґери. Вимк. або закриття меню знімає ефект. Якщо нічого не відчувається, надішліть журнал: рядки dualsense output.", L"Works while the menu is open, also with adaptive triggers off: pick an effect with the arrows and press the right trigger. Pistol click, heavy click, machine-gun vibration, resistance, slow rumble, both triggers. Off or closing the menu removes the effect. If you feel nothing, send the log: the dualsense output lines."}, NOTR},
    {{L"Газ (R2): ефект", L"Gas (R2): effect"}, &g_cfg.carGasEffect, kInt, 0, 3, 1, false, L"Input", L"CarGasEffect", nullptr, kCarTrigTr,
     {L"Що відчуває цей триґер за кермом: опір по ходу, клік (стінка, яка піддається) або вібрація. Діє з «Газ на R2, гальмо на L2 в машині» та «Адаптивні триґери DualSense». Ефект лишається й при відкритому меню, тож налаштовувати можна просто в дорозі. Змінюється одразу.", L"What this trigger feels like behind the wheel: resistance along the travel, a click (a wall that gives way) or vibration. Needs 'Gas on R2, brake on L2 in the car' and 'DualSense adaptive triggers'. The effect stays while this menu is open, so it can be tuned on the road. Changes at once."},
     {L"Триґери в машині (DualSense)", L"Triggers in the car (DualSense)"}},
    {{L"Газ (R2): сила, %", L"Gas (R2): strength, %"}, &g_cfg.carGasStrength, kInt, 0, 100, 10, false, L"Input", L"CarGasStrength", nullptr, nullptr,
     {L"Сила ефекту цього триґера за кермом. 0 вимикає його.", L"How strong this trigger's effect is behind the wheel. 0 turns it off."}, NOTR},
    {{L"Газ (R2): початок ходу", L"Gas (R2): where it begins"}, &g_cfg.carGasStart, kInt, 0, 8, 1, false, L"Input", L"CarGasStart", nullptr, nullptr,
     {L"З якого місця ходу триґера починається ефект: 0 одразу, 8 майже в кінці.", L"Where along the trigger's travel the effect begins: 0 at once, 8 near the end."}, NOTR},
    {{L"Гальмо (L2): ефект", L"Brake (L2): effect"}, &g_cfg.carBrakeEffect, kInt, 0, 3, 1, false, L"Input", L"CarBrakeEffect", nullptr, kCarTrigTr,
     {L"Що відчуває цей триґер за кермом: опір по ходу, клік (стінка, яка піддається) або вібрація. Діє з «Газ на R2, гальмо на L2 в машині» та «Адаптивні триґери DualSense». Ефект лишається й при відкритому меню, тож налаштовувати можна просто в дорозі. Змінюється одразу.", L"What this trigger feels like behind the wheel: resistance along the travel, a click (a wall that gives way) or vibration. Needs 'Gas on R2, brake on L2 in the car' and 'DualSense adaptive triggers'. The effect stays while this menu is open, so it can be tuned on the road. Changes at once."},
     NOTR},
    {{L"Гальмо (L2): сила, %", L"Brake (L2): strength, %"}, &g_cfg.carBrakeStrength, kInt, 0, 100, 10, false, L"Input", L"CarBrakeStrength", nullptr, nullptr,
     {L"Сила ефекту цього триґера за кермом. 0 вимикає його.", L"How strong this trigger's effect is behind the wheel. 0 turns it off."}, NOTR},
    {{L"Гальмо (L2): початок ходу", L"Brake (L2): where it begins"}, &g_cfg.carBrakeStart, kInt, 0, 8, 1, false, L"Input", L"CarBrakeStart", nullptr, nullptr,
     {L"З якого місця ходу триґера починається ефект: 0 одразу, 8 майже в кінці.", L"Where along the trigger's travel the effect begins: 0 at once, 8 near the end."}, NOTR},
    {{L"Профіль стіків Xbox 360", L"Xbox 360 stick profile"}, &g_cfg.stickProfile, kBool, 0, 1, 1, false, L"Input", L"StickProfile", nullptr, nullptr,
     {L"Плавна мертва зона 24% без згладжування, залежного від FPS. PC-версія реагувала лише після 40% ходу стіка.", L"A smooth 24% dead zone without frame-rate dependent smoothing. The PC version reacted only past 40% of the stick travel."},
     {L"Стіки й триґери", L"Sticks and triggers"}},
    {{L"Аналогові триґери авто (експеримент)", L"Analog car triggers (experiment)"}, &g_cfg.analogTriggers, kBool, 0, 1, 1, false, L"Input", L"AnalogTriggers", nullptr, nullptr,
     {L"Ідея ZachFix. У Director's Cut гальмо й прискорення авто на плечових кнопках; вмикайте лише для досліду.", L"A ZachFix idea. In the Director's Cut the car's brake and boost are on the shoulder buttons; turn on only to try."}, NOTR},
    {{L"Чутливість миші, %", L"Mouse sensitivity, %"}, &g_cfg.mouseSensitivity, kInt, 25, 400, 25, false, L"Input", L"MouseSensitivity", ApplyInputExtras, nullptr,
     {L"Швидкість огляду мишею понад налаштування самої гри. 100 = як у грі; 400 = вчетверо швидше, і найбільша швидкість повороту теж. Діє одразу.", L"Mouse look speed over the game's own setting. 100 = as the game; less is slower, more is faster. Changes at once."},
     {L"Миша", L"Mouse"}},
    {{L"Інвертувати мишу по горизонталі", L"Invert the mouse horizontally"}, &g_cfg.invertMouseX, kBool, 0, 1, 1, false, L"Input", L"InvertMouseX", ApplyInputExtras, nullptr,
     {L"Рух миші вліво повертає камеру вправо і навпаки.", L"Moving the mouse left turns the camera right and back."}, NOTR},
    {{L"Інвертувати мишу по вертикалі", L"Invert the mouse vertically"}, &g_cfg.invertMouseY, kBool, 0, 1, 1, false, L"Input", L"InvertMouseY", ApplyInputExtras, nullptr,
     {L"Рух миші вгору опускає камеру і навпаки, як у льотних іграх.", L"Moving the mouse up looks down and back, as in flight games."}, NOTR},
    {{L"Менше затримки вводу", L"Lower input latency"}, &g_cfg.lowLatencyInput, kBool, 0, 1, 1, false, L"Input", L"LowLatencyInput", ApplyInputExtras, nullptr,
     {L"Опитує ґеймпад перед фіксацією стану: на один такт менше затримки.", L"Polls the gamepad before committing its state: one tick less delay."}, NOTR},
    {{L"Вібрація ґеймпада", L"Gamepad vibration"}, &g_cfg.vibration, kBool, 0, 1, 1, false, L"Input", L"Vibration", nullptr, nullptr,
     {L"Передає рушійну вібрацію гри на ґеймпад (XInput, а для DualSense напряму через HID).", L"Sends the game's rumble to the gamepad (XInput, and for a DualSense directly over HID)."}, {L"Вібрація", L"Vibration"}},
    {{L"Вібрація авто й пострілів (DualSense)", L"Car and shot haptics (DualSense)"}, &g_cfg.synthHaptics, kBool, 0, 1, 1, false, L"Input", L"SynthHaptics", nullptr, nullptr,
     {L"Легкий гул двигуна в авто (за правим триґером) і поштовх на кожен постріл: сильніший для дробовика, магнума й РПГ, дрібніший для пістолета, гудіння для автоматичної зброї. Робиться зі стану гри на двох моторах ґеймпада, до вібрації самої гри (удари, аварії). Працює й без вібрації самої гри, коли гра на передньому плані в режимі ґеймпада; гул авто потребує «DualSense напряму через HID». Це не тонкий haptic DualSense, якому потрібен аудіопотік. Змінюється одразу.", L"A light engine hum in a car (by the right trigger) and a kick for every shot: harder for the shotgun, magnum and RPG, lighter for the pistol, a buzz for automatic weapons. Made from the game state on the pad's two motors, added to the game's own vibration (hits, crashes). Works with the game's vibration off too, while the game is in front and in gamepad mode; the car hum needs 'DualSense directly over HID'. It is not the DualSense's fine haptics, which need an audio stream. Changes at once."}, NOTR},
    {{L"Сила вібрації, %", L"Vibration strength, %"}, &g_cfg.vibrationStrength, kInt, 0, 100, 10, false, L"Input", L"VibrationStrength", nullptr, nullptr,
     {L"Загальний множник вібрації.", L"Overall vibration multiplier."}, NOTR},
    RESET_ITEM
};
Item g_pageFixes[] = {
    {{L"Пауза гри, поки відкрите меню", L"Pause the game while the menu is open"}, &g_cfg.pauseInMenu, kBool, 0, 1, 1, false, L"Time", L"PauseInMenu", nullptr, nullptr,
     {L"Час у грі зупиняється, поки відкрите F10. Якщо після закриття щось зависло (катсцена), вимкніть.", L"Game time stops while F10 is open. If something hangs after closing it (a cutscene), turn it off."}, NOTR},
    {{L"Автовідновлення після лагу", L"Recover by itself after lag"}, &g_cfg.autoRecover, kBool, 0, 1, 1, false, L"Time", L"AutoRecover", nullptr, nullptr,
     {L"Експеримент, користь не доведена. Якщо 60 кадрів поспіль повільні (понад 30 мс, це близько 2 секунд; у режимі 30 к/с понад 60 мс, близько 4 секунд), мод на 4 кадри притримує годинник гри й фізику. Задумано як повтор того, що робило відкриття й закриття F10, але FPS тоді повертався з іншої причини: поки меню відкрите, мод не опитував відсутній ґеймпад (це тепер окремо лікує ThrottleMissingPad в ini). Не частіше раза на 20 секунд, пише в журнал «pacer: recover».",
      L"An experiment, not shown to help. When 60 frames in a row are slow (over 30 ms, about 2 seconds; over 60 ms in the 30 fps mode, about 4 seconds), the mod holds the game clock and physics for 4 frames. It was meant to repeat what opening and closing F10 did, but the frame rate came back then for another reason: while the menu was open the mod did not poll the missing pad (ThrottleMissingPad in the ini now handles that on its own). At most once per 20 seconds, logged as 'pacer: recover'."}, NOTR},
    {{L"Кроків фізики на кадр (проти зависань)", L"Physics steps per frame (against lag)"}, &g_cfg.physicsSteps, kInt, 0, 3, 1, false, L"Time", L"PhysicsSteps", nullptr, kPhysStepsTr,
     {L"Гра робить 1–4 кроки фізики на кадр залежно від часу кадру, а кожен зайвий крок подовжує кадр і викликає ще більше кроків: порочне коло, що закінчується близько 20 к/с. Це лише гіпотеза: справжню причину лагів знайдено в іншому місці (опитування ґеймпада), тож типово 0, тобто як у грі. 1–3 обмежують фізику, але машини й предмети йдуть повільніше за реальний час при низькому FPS. Змінюється одразу.", L"The game takes 1-4 physics steps per frame depending on the frame time, and each extra step lengthens the frame and asks for still more steps: a spiral that ends near 20 fps. This is only a guess: the real cause of the lag was found elsewhere (the pad poll), so the default is 0, the game's own. 1-3 cap physics, but cars and props run slower than real time at a low frame rate. Changes at once."}, NOTR},
    {{L"Фізика в реальному часі понад 120 к/с", L"Real-time physics above 120 fps"}, &g_cfg.highFpsPhysics, kBool, 0, 1, 1, false, L"Time", L"HighFpsPhysics", nullptr, nullptr,
     {L"Коли ліміт кадрів вимкнено й гра видає понад 120 к/с, кадр коротший за пів кроку фізики, а гра однаково робить цілий крок на кожен кадр. Через це авто їде у стільки разів швидше, у скільки FPS більший за 60, пальне згоряє швидше, а внутрішні таймери авто завмирають. З цією опцією короткі кадри ділять цілі кроки, як на Xbox 360: час накопичується, і крок робиться, коли набігає ціла 1/60 с. Фізика, керування авто, пальне, пробіг і звук шин та двигуна йдуть у реальному часі. Авто й предмети тоді рухаються 60 разів на секунду, хоч скільки кадрів малюється, тож у машині картинка може здаватися менш плавною. Кадри завдовжки в цілий крок і більше (60 к/с і нижче, ліміт кадрів) не зачіпаються. Змінюється одразу. У грі ще не перевірено.",
      L"With the frame limit off and more than 120 fps, a frame is shorter than half a physics step, yet the game takes a whole step every frame. So a car drives as many times too fast as the frame rate is above 60, fuel burns faster, and the car's internal timers stand still. With this on, short frames share whole steps as on the Xbox 360: their time is gathered and a step is taken when a whole 1/60 s has passed. Physics, car control, fuel, mileage and the tyre and engine sounds keep real time. Cars and props then move 60 times per second however many frames are drawn, so the picture in a car may look less smooth. Frames of a whole step or longer (60 fps and below, the frame limit) are not touched. Changes at once. Not yet checked in the game."}, NOTR},
    {{L"Крок часу і ліміт кадрів", L"Time step and frame limit"}, &g_cfg.framePacing, kInt, 0, 3, 1, false, L"Time", L"FramePacing", nullptr, kPacingTr,
     {L"Вимк. (типово): кадри не обмежені й ідуть за частотою екрана. На екранах 61–139 Гц гра без ліміту біжить надто швидко (75 Гц: у 1,25 раза, 120 Гц: удвічі), тому там мод сам тримає ліміт 60 і пише про це в журнал; від 140 Гц кадри розблоковані, а машину тримає «Фізика в реальному часі понад 120 к/с». Ліміт 60 к/с: у середньому 60 кадрів на секунду за будь-якої частоти екрана, час гри не відстає від справжнього. «60 к/с, цілі кроки» і «30 к/с» підганяють час цілими кроками 1/60 с і смикаються, коли гра нижче 60 к/с. Змінюється одразу.",
      L"Off (default): the frames are not limited and follow the screen. On screens of 61–139 Hz an unlimited game runs too fast (75 Hz: 1.25 times, 120 Hz: twice), so there the mod keeps the 60 limit by itself and says so in the log; from 140 Hz the frames are free, and \"Real-time physics above 120 fps\" keeps the car right. Limit 60 fps: 60 frames a second on average at any refresh rate, the game clock keeps real time. \"60 fps, whole steps\" and \"30 fps\" move time in whole 1/60 s steps and hitch below 60 fps. Changes at once."},
     {L"Час", L"Time"}},
    {{L"Відносний час (проти зависань)", L"Relative time (against slowdowns)"}, &g_cfg.relativeQpc, kBool, 0, 1, 1, true, L"Time", L"RelativeQpc", nullptr, nullptr,
     {L"Лікує падіння FPS після днів роботи ПК: гра тримала час у єдиній точності.", L"Cures the FPS drop after days of uptime: the game kept time in single precision."}, NOTR},
    {{L"Захист від нульової дельти кадру", L"Zero frame delta guard"}, &g_cfg.zeroDeltaGuard, kBool, 0, 1, 1, true, L"Fixes", L"ZeroDeltaGuard", nullptr, nullptr,
     {L"Нульовий крок кадру ставив швидкість у NaN і вішав гру.", L"A zero frame step turned speed into NaN and froze the game."}, {L"Помилки гри", L"Game bugs"}},
    {{L"Меню й ящик без зависань на нульовому кадрі", L"Menus and the toolbox survive a zero frame"}, &g_cfg.zeroFrameMenus, kBool, 0, 1, 1, true, L"Fixes", L"ZeroFrameMenus", nullptr, nullptr,
     {L"Панель, що відкривається, починає з нульової непрозорості. Кадр нульової тривалості (дні роботи Windows без перезавантаження, сотні FPS, пауза мода) лишав її на нулі, і гра вважала панель закритою: ящик повертав до вибору WEAPONS/ITEMS («не беруться речі»), а список побічних завдань і перегляд «mission» на карті зависали на порожньому екрані з мертвими кнопками. Тепер панель просто чекає наступного кадру. Потрібен перезапуск. У грі ще не перевірено.",
      L"A panel that opens starts at zero opacity. A frame of zero length (days of Windows uptime, hundreds of FPS, the mod's own pause) left it at zero, and the game took the panel for closed: the toolbox fell back to the WEAPONS/ITEMS choice (\"cannot take items out\"), and the side missions list and the map's mission view hung on an empty screen with dead buttons. Now the panel just waits for the next frame. Restart needed. Not yet checked in the game."}, NOTR},
    {{L"Захист від зависання на NaN", L"Guard against the NaN freeze"}, &g_cfg.nanTrapGuard, kBool, 0, 1, 1, true, L"Fixes", L"NanTrapGuard", nullptr, nullptr,
     {L"Порт навмисно зациклюється назавжди, якщо кут стає «не числом» (так висла катсцена після лікарні). Тепер кут стає 0, гра йде далі, а в ufx.log з'являється рядок, звідки прийшло погане число.",
      L"The port loops forever on purpose when an angle is not a number (that is how the cutscene after the hospital hung). Now the angle becomes 0, the game goes on, and ufx.log names where the bad number came from."}, NOTR},
    {{L"Тримати звукові бібліотеки в пам'яті", L"Keep the sound libraries loaded"}, &g_cfg.pinAudio, kBool, 0, 1, 1, true, L"Fixes", L"PinAudio", nullptr, nullptr,
     {L"Після кожного ролика гра закриває COM на один раз більше, ніж відкрила, і Windows може вивантажити XAudio2 посеред гри (виліт «XAudio2_7.dll unloaded»). З цим XAudio2 і XACT лишаються в пам'яті до кінця гри.",
      L"After every video the game closes COM once more than it opened it, and Windows may unload XAudio2 in the middle of the game (the \"XAudio2_7.dll unloaded\" crash). With this XAudio2 and XACT stay loaded until the game ends."}, NOTR},
    {{L"Точність обчислень як у Direct3D 9", L"Maths precision as with Direct3D 9"}, &g_cfg.pinFpu, kBool, 0, 1, 1, false, L"Fixes", L"PinFpu", nullptr, nullptr,
     {L"Тримає точність обчислень головного потоку такою, яку ставить звичайний Direct3D 9. Від неї залежить, наприклад, межа прицілу (через це в режимі сумісності XP Йорк не міг цілитись угору). Діє одразу.",
      L"Keeps the precision of the main thread's maths at what a plain Direct3D 9 sets. The aim limit depends on it, for example (why York could not aim up in XP compatibility mode). Changes at once."}, NOTR},
    {{L"Швидше підвантаження світу", L"Faster world streaming"}, &g_cfg.fasterLoading, kBool, 0, 1, 1, true, L"Fixes", L"FasterLoading", nullptr, nullptr,
     {L"Потік завантаження гри між запитами чекав 16 мс, і кожне підвантаження могло коштувати цілий такт таймера. Тепер 1 мс: менше ривків, коли світ підвантажується. Потрібен перезапуск.",
      L"The game's loader thread waited 16 ms between requests, so every load could cost a whole timer tick. Now 1 ms: fewer hitches while the world streams in. Restart needed."}, NOTR},
    {{L"Автоприціл у груди", L"Lock-on aims at the chest"}, &g_cfg.lockOnAim, kBool, 0, 1, 1, true, L"Fixes", L"LockOnAim", nullptr, nullptr,
     {L"Автоприціл гри цілиться в пояс ворога й опускає точку на десяту частину відстані: за кілька метрів це вже стегна чи коліна. З цим точка не опускається і стоїть трохи вище пояса (висота: LockOnHeight в UltimateFix.ini). Потрібен перезапуск.",
      L"The game's lock-on aims at the enemy's waist and lowers the point by a tenth of the distance: a few metres away that is the hips or the knees. With this the point does not drop and sits a little above the waist (height: LockOnHeight in UltimateFix.ini). Restart needed."}, NOTR},
    {{L"Вода річки, як на Xbox 360", L"River water as on the Xbox 360"}, &g_cfg.riverWater, kBool, 0, 1, 1, false, L"Fixes", L"RiverWater", nullptr, nullptr,
     {L"На ПК річка пласка й синя: гра має для неї запис «_river» (відбиття, освітлені хвилі, відблиски), але не застосовує його. Мод дає річці значення з цього запису і збільшує карту хвиль у 16 разів, бо з масштабом гри хвилі дрібніші за піксель. Масштаб підібрано на око за знімками Xbox 360. Діє лише в сцені «Ласкаво просимо до Ґрінвейла» (приїзд Йорка); всюди далі вода лишається як у порті. Змінюється одразу.",
      L"On PC the river is flat and blue: the game has a \"_river\" record for it (reflection, lit waves, sparkle) but never applies it. The mod gives the river the values of that record and makes the wave map 16 times larger, because at the game's scale the waves are smaller than a pixel. The scale was picked by eye against Xbox 360 pictures. It works only in the scene \"Welcome to Greenvale\" (York's arrival); everywhere else the water stays as the port draws it. Changes at once."}, NOTR},
    {{L"QTE на високому FPS", L"QTE at high FPS"}, &g_cfg.qteFix, kBool, 0, 1, 1, true, L"Fixes", L"QteFix", nullptr, nullptr,
     {L"У QTE «розхитування» (A↔D або стік) гра множила рух на час кадру, тож вище 60 FPS кожне перемикання рахувалось менше. З цим перемикання рахується як на 60 FPS. Потрібен перезапуск.",
      L"In the waggle QTE (A/D or the stick) the game multiplied the travel by the frame time, so above 60 FPS every swap counted less. With this a swap counts as at 60 FPS. Restart needed."}, NOTR},
    {{L"Дротики летять рівно", L"Darts fly straight"}, &g_cfg.dartSpinFix, kBool, 0, 1, 1, true, L"Fixes", L"DartSpinFix", nullptr, nullptr,
     {L"На високому FPS гра перекидає дротик у польоті через голову й крутить навколо осі, бо рахує нахил за рухом його вістря від кадру до кадру. З цим він летить вістрям уперед.",
      L"At a high frame rate the game flips a dart end over end in the air and spins it about its axis, because it takes the tilt from how its tip moved between two frames. With this it flies point first."}, NOTR},
    {{L"Звуки кроків на високому FPS", L"Footsteps at high FPS"}, &g_cfg.motionMarkFix, kBool, 0, 1, 1, true, L"Fixes", L"MotionSoundFix", nullptr, nullptr,
     {L"Вище 60 FPS гра запускає звук кроку, удару чи іншого руху кілька разів поспіль, і вони спотворюються, накладаючись один на одного. З цим кожен звук і ефект руху починається один раз.",
      L"Above 60 FPS the game starts the sound of a step, a blow or another movement several times in a row, and they distort on top of each other. With this every sound and effect of a movement starts once."}, NOTR},
    {{L"Пози не тремтять на високому FPS", L"Poses hold still at high FPS"}, &g_cfg.motionEndFix, kBool, 0, 1, 1, true, L"Fixes", L"MotionEndFix", nullptr, nullptr,
     {L"Вище 60 FPS гра хитає туди-сюди позу, якою закінчується анімація: кришка запальнички Йорка трясеться. З цим поза стоїть нерухомо, як на 60 FPS.",
      L"Above 60 FPS the game rocks the pose at the end of an animation back and forth: the lid of York's lighter shakes. With this the pose stands still, as at 60 FPS."}, NOTR},
    {{L"Годинники на високому FPS", L"Clocks at high FPS"}, &g_cfg.clockFix, kBool, 0, 1, 1, true, L"Fixes", L"ClockFix", nullptr, nullptr,
     {L"Гра рухає маятник годинника за кадрами, а не за часом: на 200 FPS він майже в сім разів швидший, ніж на 30. З цим він робить повний хід за дві секунди на будь-якій частоті кадрів.",
      L"The game moves the pendulum of a clock by the frame, not by time: at 200 FPS it is nearly seven times as fast as at 30. With this it takes two seconds for a full swing at any frame rate."}, NOTR},
    {{L"Йорк не тремтить у меню паузи", L"Steady York in the pause menu"}, &g_cfg.menuStageFix, kBool, 0, 1, 1, false, L"Fixes", L"MenuStageFix", nullptr, nullptr,
     {L"Меню паузи і куріння, щоб згаяти час, гра показує на сцені далеко під світом, де її числа надто грубі: руки й очі Йорка тремтять. З цим сцена стоїть ближче. Діє з наступного відкриття меню.",
      L"The game shows the pause menu, and York smoking to pass the time, on a stage far under the world, where its numbers are too coarse: his hands and eyes tremble. With this the stage is nearer. Takes effect the next time the menu opens."}, NOTR},
    {{L"Телевізійний шум на високому FPS", L"TV static at high FPS"}, &g_cfg.tvStaticFix, kBool, 0, 1, 1, true, L"Fixes", L"TvStaticFix", nullptr, nullptr,
     {L"Шум на екрані зламаного телевізора змінюється в грі щокадру: на 200 FPS він миготить майже в сім разів швидше, ніж на 30. З цим він змінюється 30 разів на секунду на будь-якій частоті кадрів.",
      L"The game changes the static of a broken TV in every frame: at 200 FPS it flickers nearly seven times as fast as at 30. With this it changes 30 times a second at any frame rate."}, NOTR},
    {{L"Телевізори без мерехтіння", L"Steady TV picture"}, &g_cfg.steadyTv, kBool, 0, 1, 1, false, L"Gameplay", L"SteadyTvPicture", nullptr, nullptr,
     {L"Гра 30 разів на секунду перемикає екран телевізора між світлішою і темнішою картинкою, тому він мерехтить. З цим лишається світліша. На шум зламаних телевізорів не впливає. Змінюється одразу.",
      L"The game switches the screen of a TV between a lighter and a darker picture 30 times a second, so it shimmers. With this the lighter one stays. The static of broken TVs is not touched. Changes at once."}, NOTR},
    {{L"Мухи на високому FPS", L"Flies at high FPS"}, &g_cfg.suitFliesFix, kBool, 0, 1, 1, true, L"Fixes", L"SuitFliesFix", nullptr, nullptr,
     {L"Мухи довкола Йорка в брудному костюмі рухаються в грі за кадрами, а не за часом: на 200 FPS вони втричі швидші, ніж на 60. З цим вони літають як на 60 FPS.",
      L"The game moves the flies round York in a dirty suit by the frame, not by time: at 200 FPS they are over three times as fast as at 60. With this they fly as at 60 FPS."}, NOTR},
    {{L"4 ГБ пам'яті автоматично", L"4 GB of memory automatically"}, &g_cfg.autoLargeAddress, kBool, 0, 1, 1, true, L"Fixes", L"AutoLargeAddress", nullptr, nullptr,
     {L"Гра 32-бітна і бачить лише 2 ГБ: з великим масштабом рендеру їх бракує. Мод сам ставить DP.exe прапор 4 ГБ, діє з наступного запуску. Оригінал лишається як DP.exe.bak; після перевірки файлів у Steam мод зробить це знову.",
      L"The game is 32-bit and sees only 2 GB: a big render scale runs out of it. The mod gives DP.exe the 4 GB flag itself, from the next start. The original stays as DP.exe.bak; after Steam verifies the files the mod does it again."}, NOTR},
    {{L"Потоки гри по черзі (світ)", L"Game threads in turn (world)"}, &g_cfg.serialSetThread, kBool, 0, 1, 1, true, L"Fixes", L"SerialSetThread", nullptr, nullptr,
     {L"Фоновий потік гри будує об'єкти світу, поки головний вже оновлює наступний кадр, без жодного замка. Тепер головний чекає, поки той закінчить (до 1 мс на кадр, лише коли є що будувати). Те, що давав режим сумісності Windows 98, без втрати швидкості. Потрібен перезапуск.",
      L"A worker thread of the game builds world objects while the main thread already updates the next frame, with no lock. Now the main thread waits for it to finish (up to 1 ms a frame, only when there is something to build). What the Windows 98 compatibility mode gave, without the slowdown. Restart needed."}, NOTR},
    {{L"Маршрути жителів при зміні локації", L"Resident routes on a level change"}, &g_cfg.routeFlushWait, kBool, 0, 1, 1, true, L"Fixes", L"RouteFlushWait", nullptr, nullptr,
     {L"Коли ви заходите в приміщення, гра прибирає жителів, а потік маршрутів ще може дописувати шлях у одного з них: псування пам'яті або житель, що назавжди «чекає маршрут». Тепер зміна локації чекає, поки він закінчить (зазвичай частки мілісекунди, щонайбільше 250 мс). Потрібен перезапуск.",
      L"When you enter a building the game clears the residents while the route thread may still write a path into one of them: memory damage, or a resident who waits for a route forever. Now the level change waits for it to finish (usually a fraction of a millisecond, at most 250 ms). Restart needed."}, NOTR},
    {{L"День і ніч у будівлях", L"Day and night in buildings"}, &g_cfg.houseListFix, kBool, 0, 1, 1, true, L"Fixes", L"HouseListFix", nullptr, nullptr,
     {L"Виправляє байтовий порядок HOUSE_LIST.NOD: у будівлях знову працює світло дня й ночі.", L"Fixes the byte order of HOUSE_LIST.NOD: day and night lighting works in buildings again."}, NOTR},
    {{L"Прибрати зайве опитування ґеймпада", L"Remove the stray joystick poll"}, &g_cfg.removeExtraJoyPoll, kBool, 0, 1, 1, true, L"Fixes", L"RemoveExtraJoyPoll", nullptr, nullptr,
     {L"Гра опитувала ґеймпад зі сміттям у пам'яті; це заморожувало стіки.", L"The game polled the joystick with garbage in memory; this froze the sticks."}, NOTR},
    {{L"Alt+Tab без зависання", L"Alt+Tab without freezing"}, &g_cfg.resetRefreshFix, kBool, 0, 1, 1, true, L"Fixes", L"ResetRefreshFix", nullptr, nullptr,
     {L"Частота оновлення не копіюється у параметри Reset: гра не вішається після Alt+Tab.", L"The refresh rate is not copied into the Reset parameters: the game does not hang after Alt+Tab."}, NOTR},
    {{L"Захист читання файлів гри", L"Game file read guard"}, &g_cfg.resourceReadGuard, kBool, 0, 1, 1, true, L"Fixes", L"ResourceReadGuard", nullptr, nullptr,
     {L"Запакований файл гри, який не розпаковується (пошкоджений або диск його не читає), гра читала знову й знову без кінця: мовчазне зависання на екрані завантаження. З цим пунктом спроб щонайбільше 5, далі файл вважається відсутнім, а його назва потрапляє в журнал; гра може піти далі без нього або зупинитися зі звітом про збій. Розпаковування також не виходить за межі відведеної пам'яті. Цілі файли читаються так само, як раніше. У грі ще не перевірено; у SafeMode вимкнено.",
      L"A packed game file that does not unpack (damaged, or the disk cannot read it) was read again and again without end: a silent hang on a loading screen. With this on there are 5 attempts at most, then the file counts as missing and its name goes to the log; the game may go on without it or stop with a crash report. Unpacking also cannot write past its buffer. Files that are fine are read exactly as before. Not yet checked in the game; off in SafeMode."}, NOTR},
    {{L"Пропускати заставки", L"Skip the intro"}, &g_cfg.skipIntro, kBool, 0, 1, 1, true, L"Fixes", L"SkipIntro", nullptr, nullptr,
     {L"Одразу до титульного екрана.", L"Straight to the title screen."}, NOTR},
    {{L"Без анімації посадки в машину", L"Skip getting in and out of the car"}, &g_cfg.skipCarDoors, kBool, 0, 1, 1, false, L"Gameplay", L"SkipCarAnimations", nullptr, nullptr,
     {L"Йорк одразу опиняється за кермом або біля машини, без анімації посадки. Гра й сама вміє пропускати її (Start або Esc, із затемненням); тут те саме відбувається щоразу й без затемнення. Сцени не змінюються. Змінюється одразу.",
      L"York is at the wheel or beside the car at once, without the door animation. The game can skip it itself (Start or Esc, with a fade); this does the same every time and without the fade. Scenes are not touched. Changes at once."}, NOTR},
    {{L"Камера тримається за машиною", L"Camera stays behind the car"}, &g_cfg.carCamBehind, kBool, 0, 1, 1, false, L"Gameplay", L"CarCameraBehind", nullptr, nullptr,
     {L"У поворотах камера лишається позаду машини. Гра відводить її вбік разом із кермом (до 25°). Наскільки камера відстає від повороту, задає пункт «Відставання камери машини, °». Правим стіком, як і раніше, можна озирнутися. Вид із салону не змінюється. Змінюється одразу.",
      L"In a bend the camera stays behind the car. The game swings it aside with the steering (by up to 25°). How far the camera hangs back in the bend is set by \"Car camera lag, °\". The right stick still looks around. The view from inside the car is not changed. Changes at once."}, NOTR},
    {{L"Відставання камери машини, °", L"Car camera lag, °"}, &g_cfg.carCamLag, kInt, 3, 30, 1, false, L"Gameplay", L"CarCameraLag", nullptr, nullptr,
     {L"Працює разом із пунктом «Камера тримається за машиною». На скільки градусів камера відстає в крутому повороті (чверть оберту за секунду): 3 — рівно позаду машини, 10 — вільніше, 30 — дуже вільно. Змінюється одразу.",
      L"Works with \"Camera stays behind the car\". How many degrees the camera hangs back in a hard bend (a quarter turn a second): 3 is straight behind the car, 10 is looser, 30 is very loose. Changes at once."}, NOTR},
    {{L"Текст із теки (накладка перекладу)", L"Text from a folder (translation overlay)"}, &g_cfg.textOverlay, kBool, 0, 1, 1, true, L"Language", L"TextOverlay", nullptr, nullptr,
     {L"Покладіть у теку UltimateFix\\text файл mes_all.json (переклад, як його зберігає SWERY Localization Tool) і, якщо ви її змінювали, мапу glyphmap.json. Повідомлення, текст яких відрізняється від завантаженого грою, замінюються в пам'яті; файли гри не змінюються. Окремі рядки можна виправити файлами *.txt із рядками «0x1234 = текст». Що відхилено й чому, записано в UltimateFix\\loc.log. Якщо в теці немає файлів, нічого не змінюється. У грі ще не перевірено.",
      L"Put mes_all.json (the translation as the SWERY Localization Tool saves it) and, if you changed it, the glyph map glyphmap.json into the folder UltimateFix\\text. The messages whose text differs from what the game loaded are replaced in memory; the game's files stay as they are. Single lines can be corrected with *.txt files that hold lines '0x1234 = text'. What was refused and why is in UltimateFix\\loc.log. With no files in the folder nothing changes. Not tested in the game yet."},
     {L"Інструменти перекладача", L"Translator tools"}},
    {{L"Показувати номери повідомлень", L"Show message numbers"}, &g_cfg.showMessageId, kBool, 0, 1, 1, true, L"Language", L"ShowMessageId", nullptr, nullptr,
     {L"Над кожним текстом гри дрібно пишеться його номер (наприклад 0x1A2B). Саме цей номер пишуть у файлах накладки. Увімкнути можна лише з перезапуском, вимкнути одразу. У грі ще не перевірено.",
      L"The number of every game text is printed over it in small type (0x1A2B, for example). It is the number the overlay files use. Switching it on needs a restart, switching it off works at once. Not tested in the game yet."}, NOTR},
    {{L"Журнал відсутніх літер", L"Missing glyph log"}, &g_cfg.glyphLog, kBool, 0, 1, 1, true, L"Language", L"GlyphLog", nullptr, nullptr,
     {L"У файл UltimateFix\\loc.log записується номер повідомлення й клітинка шрифту, якщо ця клітинка порожня в атласі шрифту або лежить за його межами, а також повідомлення, яке не вмістилося в один прохід малювання (768 прямокутників). Кожна знахідка один раз. У грі ще не перевірено.",
      L"UltimateFix\\loc.log gets the message number and the font cell whenever the cell is empty in the font atlas or lies beyond it, and every message that does not fit into one draw (768 quads). Each finding once. Not tested in the game yet."}, NOTR},
    {{L"Зберегти весь текст гри у файл", L"Save all game text to a file"}, &g_cfg.textDump, kBool, 0, 1, 1, true, L"Language", L"TextDump", nullptr, nullptr,
     {L"Під час запуску весь MES_ALL.MES, який завантажила гра, записується в UltimateFix\\mes_dump.json у тому самому вигляді, що й mes_all.json інструмента перекладу. Його можна порівняти з файлом, який дає DPMsgTool, і так перевірити, що мод читає текст правильно. Файл пишеться за кожного запуску, тож потім вимкніть.",
      L"At start the whole MES_ALL.MES the game loaded is written to UltimateFix\\mes_dump.json in the same form as the translation tool's mes_all.json. Compare it with the file DPMsgTool gives to check that the mod reads the text right. It is written at every start, so switch it off afterwards."}, NOTR},
    {{L"Виправлення диму в пролозі", L"Prologue smoke fix"}, &g_cfg.smokeTune, kBool, 0, 1, 1, true, L"Fixes", L"SmokeSheet", nullptr, nullptr,
     {L"На комп'ютері дим у пролозі зливається в суцільну чорну пляму з рівним краєм, а за дверима стирчить чорний клин. Мод робить аркуш диму наново з рідного аркуша гри (рідший, з м'яким краєм) і ховає чорну фігуру за дверима. Разом із текстурою диму з мода Fix (Darkanioid1997) виходить дим із сірими пасмами. Потребує перезапуску.",
      L"On PC the prologue's smoke adds up to a solid black blob with a straight rim, and a black wedge sticks out behind the door. The mod makes the smoke sheet again from the game's own (thinner, with a soft rim) and hides the black shape behind the door. With the smoke texture of the Fix mod (Darkanioid1997) it gives a smoke with grey wisps. Needs a restart."},
     {L"Дим у пролозі", L"Prologue smoke"}},
    RESET_ITEM
};
Item g_pageSave[] = {
    {{L"Захист файлу збереження", L"Save file protection"}, &g_cfg.saveGuard, kBool, 0, 1, 1, true, L"Save", L"Guard", nullptr, nullptr,
     {L"Запис через тимчасовий файл і атомарна заміна: збій посередині не пошкодить dp.sav.", L"Written through a temporary file and replaced atomically: a failure halfway cannot damage dp.sav."}, {L"Збереження", L"Saves"}},
    {{L"Скільки резервних копій тримати", L"Backups to keep"}, &g_cfg.saveBackups, kInt, 1, 200, 5, false, L"Save", L"Backups", nullptr, nullptr,
     {L"Копії в UltimateFix\\savebackups, кожна підписана датою й місцем у сюжеті (епізод, розділ, час гри). Типово 60.",
      L"Copies in UltimateFix\\savebackups, each named by its date and where the story stood (episode, chapter, play time). Default 60."}, NOTR},
    {{L"Стискати резервні копії", L"Compress the backups"}, &g_cfg.compressBackups, kBool, 0, 1, 1, false, L"Save", L"CompressBackups", nullptr, nullptr,
     {L"Тека savebackups стискається засобами Windows (NTFS): 60 копій по 8 МБ займають у рази менше місця. Читаються як звичайні файли. Нові копії стискаються одразу, ті, що вже є, під час наступного запуску.",
      L"The savebackups folder is compressed by Windows (NTFS): 60 copies of 8 MB take a fraction of the space. They read as plain files. New copies are compressed at once, the ones already there at the next start."}, NOTR},
    {{L"Відновлювати пошкоджений файл", L"Restore a damaged file"}, &g_cfg.saveRestoreDamaged, kBool, 0, 1, 1, false, L"Save", L"RestoreDamaged", nullptr, nullptr,
     {L"Якщо dp.sav має неправильний розмір, береться найновіша копія.", L"If dp.sav has the wrong size, the newest backup is used."}, NOTR},
    {{L"Показувати повідомлення про збереження", L"Show save messages"}, &g_cfg.saveWarnings, kBool, 0, 1, 1, false, L"Save", L"Warnings", nullptr, nullptr,
     {L"Вікно, коли збереження не вдалось або відновлене з копії.", L"A message when a save failed or was restored from a backup."}, NOTR},
    RESET_ITEM
};

// ---- Photo mode page: the free camera, frozen time, filters, a screenshot button.
constexpr int kBuiltinFilters = 14, kOwnPresets = 4, kFilterCount = kBuiltinFilters + kOwnPresets;
const Tr kFilterTr[kFilterCount] = {{L"Без", L"None"}, {L"Тепла", L"Warm"}, {L"Холодна", L"Cold"}, {L"Чорно-біла", L"B&W"},
                                    {L"Кіно", L"Cinema"}, {L"Вінтаж", L"Vintage"}, {L"Сепія", L"Sepia"}, {L"Нуар", L"Noir"},
                                    {L"Плівка", L"Film"}, {L"Знебарвлена", L"Bleach bypass"}, {L"Сон", L"Dream"},
                                    {L"Відеокасета", L"VHS"}, {L"Ніч", L"Night"}, {L"Туман", L"Fog"},
                                    {L"Мій 1", L"Mine 1"}, {L"Мій 2", L"Mine 2"}, {L"Мій 3", L"Mine 3"}, {L"Мій 4", L"Mine 4"}};
// The sliders of the look, in the order of the presets below and of the [PhotoPresets] lines.
constexpr int kLookCount = 11;
int* const kLook[kLookCount] = {&g_cfg.photoBright, &g_cfg.photoContrast, &g_cfg.photoSat, &g_cfg.photoVignette, &g_cfg.photoTemp,
                                &g_cfg.photoTint, &g_cfg.photoSepia, &g_cfg.photoFade, &g_cfg.photoGrain, &g_cfg.photoAberration,
                                &g_cfg.photoBars};
const int kLookLo[kLookCount] = {-100, -100, -100, 0, -100, -100, 0, 0, 0, 0, 0};
//                                        bright contr  sat  vign  temp  tint sepia fade grain  ca  bars
const signed char kFilterLook[kBuiltinFilters][kLookCount] = {{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},           // none
                                                              {0, 0, 10, 0, 70, 0, 0, 0, 0, 0, 0},         // warm
                                                              {0, 0, 5, 0, -75, 20, 0, 0, 0, 0, 0},        // cold
                                                              {0, 10, -100, 20, 0, 0, 0, 0, 0, 0, 0},      // black and white
                                                              {-5, 20, -20, 45, 35, 0, 0, 0, 10, 0, 60},   // cinema
                                                              {5, 10, -40, 50, 80, 0, 25, 25, 25, 0, 0},   // vintage
                                                              {0, 5, -100, 35, 0, 0, 100, 10, 15, 0, 0},   // sepia
                                                              {-10, 45, -100, 60, 0, 0, 0, 0, 35, 0, 30},  // noir
                                                              {0, 5, -10, 30, 30, -5, 0, 30, 40, 10, 0},   // film
                                                              {0, 35, -55, 30, -10, 0, 0, 0, 10, 0, 0},    // bleach bypass
                                                              {10, -25, -10, 40, 10, 35, 0, 35, 0, 0, 0},  // dream
                                                              {0, -10, 20, 25, 10, -10, 0, 15, 45, 60, 0}, // VHS
                                                              {-15, 15, -30, 55, -60, -10, 0, 0, 15, 0, 0}, // night
                                                              {10, -35, -35, 20, -15, 0, 0, 45, 5, 0, 0}};  // fog
int g_savePick = 0;
const int kSaveValues[kOwnPresets] = {1, 2, 3, 4};
const Tr kSaveNames[kOwnPresets] = {{L"Мій 1", L"Mine 1"}, {L"Мій 2", L"Mine 2"}, {L"Мій 3", L"Mine 3"}, {L"Мій 4", L"Mine 4"}};

int Clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

// [PhotoPresets] MineN = 11 numbers separated by commas; false when the line is not there (an empty slot).
bool ReadOwnPreset(int slot, int* out) {
    wchar_t key[16], text[200];
    wsprintfW(key, L"Mine%d", slot);
    if (GetPrivateProfileStringW(L"PhotoPresets", key, L"", text, 200, g_paths.iniFile) == 0) return false;
    const wchar_t* p = text;
    for (int i = 0; i < kLookCount; ++i) {
        while (*p == L' ' || *p == L',') ++p;
        bool neg = *p == L'-';
        if (neg) ++p;
        if (*p < L'0' || *p > L'9') return false;
        int v = 0;
        while (*p >= L'0' && *p <= L'9') v = v * 10 + (*p++ - L'0');
        out[i] = Clamp(neg ? -v : v, kLookLo[i], 100);
    }
    return true;
}

// The look of the picture outside photo mode ([Graphics] GameLook): one of the filters or own presets, values in kLook order.
// An own preset is read from the ini when the choice changes (or after a preset is saved), not every frame.
int g_gameLookCached = -1;
int g_gameLookValues[kLookCount];
bool g_gameLookValid = false;

bool GameLookValuesImpl(int* out) {
    const int f = g_cfg.gameLook;
    if (f <= 0 || f >= kFilterCount) return false;
    if (f != g_gameLookCached) {
        g_gameLookCached = f;
        if (f < kBuiltinFilters) {
            for (int i = 0; i < kLookCount; ++i) g_gameLookValues[i] = kFilterLook[f][i];
            g_gameLookValid = true;
        } else {
            g_gameLookValid = ReadOwnPreset(f - kBuiltinFilters + 1, g_gameLookValues);
        }
    }
    if (!g_gameLookValid) return false;
    for (int i = 0; i < kLookCount; ++i) out[i] = g_gameLookValues[i];
    return true;
}

void ResetLook() {
    g_cfg.photoFilter = 0;
    for (int i = 0; i < kLookCount; ++i) *kLook[i] = 0;
}

int g_shotPick = 0;
struct Batch {
    bool active;
    int next, wait, savedFilter;
    int saved[11];
} g_batch = {};
const int kShotValues[2] = {1, 2};
const Tr kShotNames[2] = {{L"Зробити знімок", L"Take a picture"}, {L"З кожним фільтром", L"With every filter"}};


void ApplyFov() { g_cfg.photoFovOn = 1; }  // touching the slider means: use my value

void ApplyFilter() {
    // a filter is a set of the sliders below; the own presets come from [PhotoPresets] in the ini (an empty one changes nothing)
    const int f = Clamp(g_cfg.photoFilter, 0, kFilterCount - 1);
    if (f < kBuiltinFilters) {
        for (int i = 0; i < kLookCount; ++i) *kLook[i] = kFilterLook[f][i];
        return;
    }
    int v[kLookCount];
    if (!ReadOwnPreset(f - kBuiltinFilters + 1, v)) return;
    for (int i = 0; i < kLookCount; ++i) *kLook[i] = v[i];
}

void SaveOwnPreset() {
    const int slot = g_savePick;
    g_savePick = 0;
    if (slot < 1 || slot > kOwnPresets) return;
    wchar_t key[16], text[200];
    wsprintfW(key, L"Mine%d", slot);
    wsprintfW(text, L"%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d", *kLook[0], *kLook[1], *kLook[2], *kLook[3], *kLook[4], *kLook[5], *kLook[6],
              *kLook[7], *kLook[8], *kLook[9], *kLook[10]);
    WritePrivateProfileStringW(L"PhotoPresets", key, text, g_paths.iniFile);
    g_gameLookCached = -1;  // the in-game look may use this preset
    g_cfg.photoFilter = kBuiltinFilters + slot - 1;
    Log("photo mode: own preset %d saved (%S)", slot, text);
}

void FormatFilter(int v, wchar_t* out) {
    const int f = Clamp(v, 0, kFilterCount - 1);
    lstrcpyW(out, Tx(kFilterTr[f]));
    int dummy[kLookCount];
    if (f >= kBuiltinFilters && !ReadOwnPreset(f - kBuiltinFilters + 1, dummy))
        lstrcatW(out, g_cfg.language == 1 ? L" (empty)" : L" (порожній)");
}

void FormatFilterForMenu(int v, wchar_t* out) { FormatFilter(v, out); }
static_assert(kFilterCountForMenu == kFilterCount, "the in-game look lists every filter");



void FormatSuit(int v, wchar_t* out) {
    if (v < 1) lstrcpyW(out, g_cfg.language == 1 ? L"untouched" : L"не змінювати");
    else wsprintfW(out, g_cfg.language == 1 ? L"Suit %d" : L"Костюм %d", v);
}

const Tr kPoseTr[10] = {{L"не змінювати", L"untouched"}, {L"Спокій", L"Calm"}, {L"Дія 1", L"Action 1"}, {L"Дія 2", L"Action 2"}, {L"Дія 3", L"Action 3"},
                        {L"Дія 4", L"Action 4"}, {L"Дія 5", L"Action 5"}, {L"Дія 6", L"Action 6"}, {L"Дія 7", L"Action 7"}, {L"Зброя в руках", L"Weapon in hand"}};
const int kPoseState[10] = {-1, 0, 4, 5, 6, 7, 8, 0xC, 0xE, 999};  // 999 / 1000: a state of the equipped weapon (see PoseTick)  // the game's states that need no weapon, no target and no object
int g_applyPick = 0;
const int kApplyValues[1] = {1};
const Tr kApplyNames[1] = {{L"Застосувати", L"Apply"}};
void ApplyCostumeNow();
void ApplyPoseNow();
// ---- York's face on the photo page: one named pick per part of the face, each with its strength, mixed together ----
// The channels were named from York's pose library (CHARA/11_FC/CPL01.XFE: which face bones each of its 60 poses moves). The
// picks are turned into the 58 channel weights that combat_strafe.cpp adds to the face each frame.
int g_faceSel[4] = {0, 0, 0, 0}, g_faceAmt[4] = {100, 100, 100, 100}, g_faceNose = 0;
const int kFaceCh0[] = {0, 42, 21, 22, 28, 30, 29, 40, 44, 45, 24, 39, 34, 23, 35, 31, 36, 37, 32, 33, 48};
const Tr kFaceTr0[] = {{L"як у грі", L"the game's"}, {L"Легка усмішка", L"Slight smile"}, {L"Усмішка (закрита)", L"Smile, closed"}, {L"Широка усмішка (з зубами)", L"Broad smile"}, {L"Усмішка з примруженням", L"Grin with a squint"}, {L"Сміх", L"Laugh"}, {L"Усмішка лівим кутиком", L"Smirk left"}, {L"Самовпевнена усмішка", L"Cocky smirk right"}, {L"Легка зацікавленість", L"Mild attentive"}, {L"М'який погляд", L"Soft look"}, {L"Сум", L"Sad"}, {L"Ридання", L"Sob"}, {L"Біль / плач", L"Pain / crying"}, {L"Страх / розпач", L"Fear / distress"}, {L"Переляканий оскал", L"Scared grimace"}, {L"Подив (рот «о»)", L"Surprise (mouth in an o)"}, {L"Огида", L"Disgust"}, {L"Гримаса праворуч", L"Wince right"}, {L"Гнівний крик", L"Angry shout"}, {L"Оскал люті", L"Snarl"}, {L"Крик / ревіння", L"Scream / roar"}};
const int kFaceCh1[] = {0, 16, 18, 17, 19, 20, 43};
const Tr kFaceTr1[] = {{L"як у грі", L"the game's"}, {L"Внутрішні кінці брів вгору", L"Inner brows up"}, {L"Сумні брови (будиночком)", L"Sad brows"}, {L"Насуплені брови", L"Frown (both brows)"}, {L"Насуплена права брова", L"Frown right brow"}, {L"Насуплена ліва брова", L"Frown left brow"}, {L"Скептичні брови", L"Skeptical brows"}};
const int kFaceCh2[] = {0, 41, 2, 3, 12, 13, 14};
const Tr kFaceTr2[] = {{L"як у грі", L"the game's"}, {L"Заплющені очі", L"Eyes closed"}, {L"Моргання правим оком", L"Blink right"}, {L"Моргання лівим оком", L"Blink left"}, {L"Широко розплющені очі", L"Eyes wide"}, {L"Нижня повіка права вгору", L"Lower lid right up"}, {L"Нижня повіка ліва вгору", L"Lower lid left up"}};
const int kFaceCh3[] = {0, 4, 5, 6, 7, 8, 9, 25, 26, 27, 38, 10, 11};
const Tr kFaceTr3[] = {{L"як у грі", L"the game's"}, {L"Фонема А (відкритий рот)", L"Viseme A (jaw open)"}, {L"Фонема Е (кутики назад)", L"Viseme E (corners back)"}, {L"Фонема О (округлений рот)", L"Viseme O (round)"}, {L"Фонема У (губи трубочкою)", L"Viseme U (pucker)"}, {L"Фонема І (розтягнуті губи)", L"Viseme I (stretched)"}, {L"Стиснуті губи (М/Б/П)", L"Lips pressed (M/B/P)"}, {L"Надуті губи", L"Pout"}, {L"Розтулені губи, зуби", L"Lips parted, teeth"}, {L"Губи закочені всередину", L"Lips rolled inward"}, {L"Вишкірені зуби", L"Teeth bared"}, {L"Вищир праворуч", L"Sneer right"}, {L"Вищир ліворуч", L"Sneer left"}};
void FaceCompose() {
    const int* const tables[4] = {kFaceCh0, kFaceCh1, kFaceCh2, kFaceCh3};
    bool any = g_faceNose != 0;
    for (int& w : g_cfg.photoFaceW) w = 0;
    for (int g = 0; g < 4; ++g) {
        const int ch = tables[g][g_faceSel[g]];
        if (!ch) continue;
        g_cfg.photoFaceW[ch - 2] += g_faceAmt[g];
        any = true;
    }
    g_cfg.photoFaceW[15 - 2] += g_faceNose;  // channel 15: the nose wrinkle
    g_cfg.photoFaceOn = any;
    PhotoThaw(6);
}
void FaceForget() {  // the photo mode ended: the rows show the game's own face again
    for (int& v : g_faceSel) v = 0;
    g_faceNose = 0;
}
void FormatFace(int v, wchar_t* out) { wsprintfW(out, L"%d %%", v); }
const Tr kBodySetTr[4] = {{L"Йорк", L"York"}, {L"Жителі (день)", L"Residents (day)"}, {L"Катсцени", L"Cutscenes"}, {L"Вбивця в дощовику", L"Raincoat Killer"}};
// A change of the motion or of the face has to be worked out by the game: a few frames of running time, as for a pose
void PhotoAnimChanged() { PhotoThaw(6); }
void FormatBodyNo(int v, wchar_t* out) {
    if (v) wsprintfW(out, L"№ %d", v);
    else lstrcpyW(out, g_cfg.language == 1 ? L"untouched" : L"не змінювати");
}



void ApplyCostumeNow() {
    g_applyPick = 0;
    if (g_cfg.photoCostume < 1) return;
    PhotoThaw(120);  // the loaders need the game running
    // one row of 30: the game keeps suits as a set (1..3) of ten
    g_cfg.photoSuitSet = (g_cfg.photoCostume - 1) / 10 + 1;
    RequestSuit((g_cfg.photoCostume - 1) % 10 + 1);
}

}  // namespace (the chat's /skin)
bool WearSuit(int number) {
    if (number < 1 || number > 20) return false;
    g_cfg.photoSuitSet = (number - 1) / 10 + 1;
    if (g_cfg.photoCostume > 0) g_cfg.photoCostume = number;  // the photo mode's row shows it too, instead of putting its own back
    RequestSuit((number - 1) % 10 + 1);
    return true;
}
// The chat's /switch: the game's own change of the player, between York and the last of the "Play as" row. PlayAsTick asks the
// game for it in free play, on foot. Returns who is wanted now, or -1 while an earlier change is still being made.
int SwitchHero() {
    if (g_cfg.playAsOn) return -1;
    g_cfg.photoPlayAs = g_cfg.photoPlayAs == 4 ? 0 : 4;
    PlayAsChanged();
    return g_cfg.photoPlayAs;
}
namespace {

// The suit is worn as it is scrolled to, with no "Wear" button. A suit loads from disk (up to a second), so the one the row
// has stood on for a third of a second is worn, not every one passed on the way. Called every frame (BatchTick's place).
void CostumeTick() {
    static int seenSuit = 0, seenSet = 0, wornSuit = 0, wornSet = 0;
    static DWORD changedAt = 0;
    const int suit = g_cfg.photoCostume, set = g_cfg.photoSuitSet;
    if (suit != seenSuit || set != seenSet) {
        seenSuit = suit;
        seenSet = set;
        changedAt = GetTickCount();
        return;
    }
    if (suit < 1) {  // "untouched" (also after leaving the photo mode): the next choice is worn again
        wornSuit = 0;
        return;
    }
    if ((suit == wornSuit && set == wornSet) || GetTickCount() - changedAt < 330) return;
    wornSuit = suit;
    wornSet = set;
    ApplyCostumeNow();
}

void ApplyPoseNow() {
    g_applyPick = 0;
    int i = g_cfg.photoAnim;
    if (i < 1 || i > 9) return;
    PhotoThaw(60);
    RequestPose(kPoseState[i] + 1);
}

void ApplyShot() {
    const int pick = g_shotPick;
    g_shotPick = 0;
    if (pick == 1) {
        RequestScreenshot();
        return;
    }
    // every filter in turn (own presets that are saved too), one shot each, then the look the player had
    if (pick == 2 && !g_batch.active) {
        g_batch.active = true;
        g_batch.next = 1;
        g_batch.wait = 0;
        g_batch.savedFilter = g_cfg.photoFilter;
        for (int i = 0; i < kLookCount; ++i) g_batch.saved[i] = *kLook[i];
        Log("photo mode: a shot with every filter started");
    }
}

// Runs every frame from OnFrame (after the screenshot pass of this frame).
void BatchTick() {
    CostumeTick();
    if (!g_batch.active) return;
    if (g_batch.wait > 0) {
        if (--g_batch.wait == 0) {
            wchar_t suffix[48];
            wsprintfW(suffix, L"_f%02d", g_batch.next - 1);
            RequestScreenshotNamed(suffix);
        }
        return;
    }
    while (g_batch.next < kFilterCount) {
        const int f = g_batch.next++;
        int v[kLookCount];
        if (f >= kBuiltinFilters && !ReadOwnPreset(f - kBuiltinFilters + 1, v)) continue;  // an empty own preset
        g_cfg.photoFilter = f;
        ApplyFilter();
        g_batch.wait = 3;  // the filter is drawn two frames before the shot is taken
        return;
    }
    g_cfg.photoFilter = g_batch.savedFilter;
    for (int i = 0; i < kLookCount; ++i) *kLook[i] = g_batch.saved[i];
    g_batch.active = false;
    Log("photo mode: a shot with every filter done (UltimateFix\\screenshots, files _f01.._f17)");
}

Item g_pagePhoto[] = {
    {{L"Вільна камера", L"Free camera"}, &g_cfg.photoActive, kBool, 0, 1, 1, false, nullptr, nullptr, nullptr, nullptr,
     {L"Камера летить за мишею й WASD (Space/C вгору й вниз, Shift швидше, Ctrl повільніше). Закрийте меню (F10 чи Esc), щоб керувати нею; F10 відкриває його знову. Затисніть праву кнопку миші (L3 на ґеймпаді), щоб побачити кадр без меню. F6 вмикає й вимикає весь фоторежим.",
      L"The camera flies with the mouse and WASD (Space/C up and down, Shift faster, Ctrl slower). Close the menu (F10 or Esc) to steer it; F10 opens it again. Hold the right mouse button (L3 on a gamepad) to see the picture without the menu. F6 switches the whole photo mode on and off."},
     {L"Камера", L"Camera"}},
    // The most used action, right under the camera: it was the last of 30 rows, below the costumes and the poses.
    {{L"Знімок", L"Picture"}, &g_shotPick, kInt, 0, 2, 1, false, nullptr, nullptr, ApplyShot, nullptr,
     {L"Зберігає PNG кадру без меню в UltimateFix\\screenshots (клавіша F11 теж; Shift+F11 — без інтерфейсу гри). «З кожним фільтром» знімає ту саму сцену з усіма фільтрами й вашими пресетами, по файлу на кожен; заморозьте час, щоб сцена не змінювалась.",
      L"Saves a PNG of the frame without the menu to UltimateFix\\screenshots (the F11 key too; Shift+F11 without the game's HUD). \"With every filter\" shoots the same scene with all filters and your presets, a file each; freeze time so that the scene stays."},
     NOTR, kShotValues, 2, kShotNames, nullptr, false},
    {{L"Заморозити час гри", L"Freeze game time"}, &g_cfg.photoFreeze, kBool, 0, 1, 1, false, nullptr, nullptr, nullptr, nullptr,
     {L"Усе в грі завмирає: персонажі, машини, вода. Камера літає далі.", L"Everything in the game stands still: characters, cars, water. The camera keeps flying."}, NOTR},
    {{L"Сховати інтерфейс", L"Hide the interface"}, &g_cfg.photoHud, kBool, 0, 1, 1, false, nullptr, nullptr, nullptr, nullptr,
     {L"Ховає HUD, радар і підказки. Також клавіша F4.", L"Hides the HUD, radar and prompts. Also the F4 key."}, NOTR},
    {{L"Приховати Йорка", L"Hide York"}, &g_cfg.photoHideYork, kBool, 0, 1, 1, false, nullptr, nullptr, DollThaw, nullptr,
     {L"Йорка не видно в кадрі, доки триває фоторежим: для знімків краєвидів та інших персонажів. Експериментально.", L"York is not drawn while the photo mode lasts: for pictures of the scenery and of other characters. Experimental."}, NOTR},
    {{L"Приховати інших", L"Hide the others"}, &g_cfg.photoHideOthers, kBool, 0, 1, 1, false, nullptr, nullptr, DollThaw, nullptr,
     {L"Жителів, ворогів і тварин не видно в кадрі, доки триває фоторежим. Персонаж, якого ви поставили самі, лишається. Експериментально.", L"Residents, enemies and animals are not drawn while the photo mode lasts. A character you placed yourself stays. Experimental."}, NOTR},
    {{L"Швидкість камери", L"Camera speed"}, &g_cfg.freeCamSpeed, kInt, 1, 500, 5, false, L"FreeCam", L"Speed", nullptr, nullptr,
     {L"Одиниць світу за секунду. Із Shift утричі швидше.", L"World units per second. Three times faster with Shift."}, NOTR},
    {{L"Гарячі клавіші F5 / F4 / F6", L"Hotkeys F5 / F4 / F6"}, &g_cfg.freeCam, kBool, 0, 1, 1, false, L"FreeCam", L"Enabled", nullptr, nullptr,
     {L"F5 вмикає вільну камеру, F4 ховає інтерфейс (клавіші змінюються в ini). F6 вмикає весь фоторежим і працює завжди.", L"F5 switches the free camera, F4 hides the interface (keys are set in the ini). F6 switches the whole photo mode and always works."}, NOTR},
    {{L"Свій кут огляду", L"Own field of view"}, &g_cfg.photoFovOn, kBool, 0, 1, 1, false, nullptr, nullptr, nullptr, nullptr,
     {L"Вимкнено: кут огляду як у грі (близько 65°). Увімкніть, щоб задати свій повзунком нижче.", L"Off: the game's own field of view (about 65°). Turn on to set your own with the slider below."}, NOTR},
    {{L"Кут огляду (FOV)", L"Field of view"}, &g_cfg.freeCamFov, kInt, 30, 120, 5, false, nullptr, nullptr, ApplyFov, nullptr,
     {L"Від 30° (вузький, як телеоб'єктив) до 120° (широкий). Працює, коли ввімкнено «Свій кут огляду». Діє, поки ввімкнена вільна камера (F5 або фоторежим): коли її вимкнути, «Свій кут огляду» теж вимикається. Меню значення у файл не пише; [FreeCam] Fov в UltimateFix.ini задає кут від запуску гри до першого вимкнення вільної камери.", L"From 30° (narrow, like a telephoto) to 120° (wide). Works when \"Own field of view\" is on. Lasts while the free camera is on (F5 or the photo mode): switching it off also turns \"Own field of view\" off. The menu does not write the value to the file; [FreeCam] Fov in UltimateFix.ini sets it from the start of the game until the free camera is first switched off."}, NOTR},
    {{L"Нахил камери", L"Camera tilt"}, &g_cfg.photoRoll, kInt, -45, 45, 1, false, nullptr, nullptr, nullptr, nullptr,
     {L"Нахиляє горизонт на кут у градусах.", L"Tilts the horizon by an angle in degrees."}, NOTR},
    {{L"Фільтр", L"Filter"}, &g_cfg.photoFilter, kInt, 0, kFilterCount - 1, 1, false, nullptr, nullptr, ApplyFilter, nullptr,
     {L"Готовий вигляд кадру (← → гортати). Нижче його можна підправити вручну. «Мій 1..4» це ваші пресети: зберігаються кнопками нижче.",
      L"A ready look for the picture (← → to browse). Fine-tune it by hand below. \"Mine 1..4\" are your own presets, saved with the buttons below."},
     {L"Вигляд кадру", L"Look of the picture"}, nullptr, 0, nullptr, FormatFilter, false},
    {{L"Яскравість", L"Brightness"}, &g_cfg.photoBright, kInt, -100, 100, 5, false, nullptr, nullptr, nullptr, nullptr, {nullptr, nullptr}, NOTR},
    {{L"Контраст", L"Contrast"}, &g_cfg.photoContrast, kInt, -100, 100, 5, false, nullptr, nullptr, nullptr, nullptr, {nullptr, nullptr}, NOTR},
    {{L"Насиченість", L"Saturation"}, &g_cfg.photoSat, kInt, -100, 100, 5, false, nullptr, nullptr, nullptr, nullptr, {nullptr, nullptr}, NOTR},
    {{L"Віньєтка", L"Vignette"}, &g_cfg.photoVignette, kInt, 0, 100, 5, false, nullptr, nullptr, nullptr, nullptr, {nullptr, nullptr}, NOTR},
    {{L"Температура (холодніше / тепліше)", L"Temperature (colder / warmer)"}, &g_cfg.photoTemp, kInt, -100, 100, 5, false, nullptr, nullptr, nullptr, nullptr, {nullptr, nullptr}, NOTR},
    {{L"Відтінок (зелений / пурпуровий)", L"Tint (green / magenta)"}, &g_cfg.photoTint, kInt, -100, 100, 5, false, nullptr, nullptr, nullptr, nullptr, {nullptr, nullptr}, NOTR},
    {{L"Сепія", L"Sepia"}, &g_cfg.photoSepia, kInt, 0, 100, 5, false, nullptr, nullptr, nullptr, nullptr, {nullptr, nullptr}, NOTR},
    {{L"Вицвітання", L"Fade"}, &g_cfg.photoFade, kInt, 0, 100, 5, false, nullptr, nullptr, nullptr, nullptr,
     {L"Світліші тіні й тьмяніші світла, як на старій плівці.", L"Lighter shadows and dimmer highlights, as on old film."}, NOTR},
    {{L"Зерно плівки", L"Film grain"}, &g_cfg.photoGrain, kInt, 0, 100, 5, false, nullptr, nullptr, nullptr, nullptr, {nullptr, nullptr}, NOTR},
    {{L"Хроматична аберація", L"Chromatic aberration"}, &g_cfg.photoAberration, kInt, 0, 100, 5, false, nullptr, nullptr, nullptr, nullptr,
     {L"Кольорові облямівки, що ростуть до країв кадру, як у дешевого об'єктива.", L"Colour fringes growing towards the edges, as with a cheap lens."}, NOTR},
    {{L"Кінорамка", L"Letterbox"}, &g_cfg.photoBars, kInt, 0, 100, 5, false, nullptr, nullptr, nullptr, nullptr,
     {L"Чорні смуги згори й знизу, як у широкоекранному кіно.", L"Black bars at the top and the bottom, as in widescreen cinema."}, NOTR},
    {{L"Зберегти як мій пресет", L"Save as my preset"}, &g_savePick, kInt, 0, kOwnPresets, 1, false, nullptr, nullptr, SaveOwnPreset, nullptr,
     {L"Записує всі повзунки вигляду вище в UltimateFix.ini ([PhotoPresets]). Потім пресет вибирається у «Фільтр» як «Мій 1..4».",
      L"Writes every slider of the look above to UltimateFix.ini ([PhotoPresets]). Then pick it in \"Filter\" as \"Mine 1..4\"."},
     {nullptr, nullptr}, kSaveValues, kOwnPresets, kSaveNames, nullptr, false},
    {{L"Різкість, %", L"Sharpening, %"}, &g_cfg.sharpen, kInt, 0, 100, 10, false, L"Graphics", L"Sharpen", nullptr, nullptr, {nullptr, nullptr}, NOTR},
    {{L"Згладжування країв, %", L"Edge smoothing, %"}, &g_cfg.antialias, kInt, 0, 100, 10, false, L"Graphics", L"Antialias", nullptr, nullptr, {nullptr, nullptr}, NOTR},
    {{L"Затінення в кутках, %", L"Ambient occlusion, %"}, &g_cfg.ambientOcclusion, kInt, 0, 100, 10, false, L"Graphics", L"AmbientOcclusion", nullptr, nullptr, {nullptr, nullptr}, NOTR},
    {{L"Костюм", L"Suit"}, &g_cfg.photoCostume, kInt, 0, 30, 1, false, nullptr, nullptr, nullptr, nullptr,
     {L"Йорк одягає костюм, щойно ви на ньому зупинилися (за третину секунди), окремої кнопки немає. ЕКСПЕРИМЕНТАЛЬНО, зробіть збереження. Костюм вантажиться з диска, на це йде до секунди (час гри на цей час запускається). Усі костюми гри в одному рядку: у Йорка їх 20 (далі повторюються). Костюми 2, 12 і 22 це слот додаткового пакета DLC і можуть бути порожніми. Не в катсцені й не в машині.",
      L"York wears the suit as soon as you stop on it (a third of a second), there is no separate button. EXPERIMENTAL, save first. The suit loads from disk, which takes up to a second (game time runs for that moment). All the game's suits in one row: York has 20 (they repeat after that). Suits 2, 12 and 22 are the DLC add-on slot and may be empty. Not in a cutscene or a car."},
     NOTR, nullptr, 0, nullptr, FormatSuit},
    {{L"Поза Йорка (експериментально)", L"York's pose (experimental)"}, &g_cfg.photoAnim, kInt, 0, 9, 1, false, nullptr, nullptr, nullptr, kPoseTr,
     {L"Виберіть позу й натисніть «Застосувати». «Спокій» і «Дія 1–7» не потребують зброї (це стани гри 4–8, 12, 14, назви невідомі). «Зброя в руках» бере стан класу зброї, яку Йорк тримає (потрібна зброя в руках). Зробіть збереження. «Спокій» повертає Йорка як було.",
      L"Pick a pose and press \"Apply\". \"Calm\" and \"Action 1-7\" need no weapon (game states 4-8, 12, 14, names unknown). \"Weapon in hand\" uses the state of the class of the weapon York holds (a weapon must be in his hand). Save first. \"Calm\" puts York back."},
     NOTR},
    {{L"Застосувати позу", L"Apply the pose"}, &g_applyPick, kInt, 0, 1, 1, false, nullptr, nullptr, ApplyPoseNow, nullptr, {nullptr, nullptr}, NOTR,
     kApplyValues, 1, kApplyNames, nullptr, false},
    {{L"Персонаж (експериментально)", L"Character (experimental)"}, &g_cfg.photoDollId, kInt, 1, 49, 1, false, nullptr, nullptr, nullptr, nullptr,
     {L"Житель Грінвейла, якого поставити поруч із Йорком як нерухому «ляльку» для знімка: без поведінки, без розкладу, у збереження не потрапляє. Ім'я поруч із номером гра показує своє внутрішнє (англійською). Зробіть збереження перед спробами. У грі ще не перевірено.",
      L"A Greenvale resident to put next to York as a still \"doll\" for the picture: no behaviour, no schedule, never in a save. The name beside the number is the game's internal one. Save before trying. Not yet verified in the game."},
     NOTR, nullptr, 0, nullptr, FormatDoll},
    {{L"Поставити персонажа", L"Put the character"}, &g_dollPutPick, kInt, 0, 1, 1, false, nullptr, nullptr, DollPut, nullptr,
     {L"Ставить вибраного жителя за два кроки перед Йорком, обличчям до нього. Модель вантажиться з диска, тож на мить час гри запускається. Лише у вільній грі, пішки, не в катсцені. Попередній персонаж зникає: одночасно стоїть один.",
      L"Puts the chosen resident two steps in front of York, facing him. The model loads from disk, so the game's time runs for a moment. Free play on foot only, not in a cutscene. The one before disappears: one stands at a time."},
     NOTR, kDollValues, 1, kDollPutNames, nullptr, false},
    {{L"Прибрати персонажа", L"Remove the character"}, &g_dollGonePick, kInt, 0, 1, 1, false, nullptr, nullptr, DollGone, nullptr,
     {L"Прибирає поставленого персонажа. Він також зникає сам, коли фоторежим закінчується або починається катсцена.",
      L"Removes the character that was put. It also goes by itself when the photo mode ends or a cutscene begins."},
     NOTR, kDollValues, 1, kDollGoneNames, nullptr, false},
    {{L"Персонаж: ліворуч / праворуч", L"Character: left / right"}, &g_cfg.dollMoveX, kInt, -1000, 1000, 1, false, nullptr, nullptr, DollThaw, nullptr,
     {L"Пересуває персонажа вбік від місця, де його поставлено (відносно того, куди він тоді дивився).", L"Moves the character sideways from where it was put (relative to where it faced then)."},
     NOTR, nullptr, 0, nullptr, FormatMove},
    {{L"Персонаж: назад / вперед", L"Character: back / forward"}, &g_cfg.dollMoveZ, kInt, -1000, 1000, 1, false, nullptr, nullptr, DollThaw, nullptr,
     {L"Пересуває персонажа вперед або назад.", L"Moves the character forward or back."}, NOTR, nullptr, 0, nullptr, FormatMove},
    {{L"Персонаж: нижче / вище", L"Character: lower / higher"}, &g_cfg.dollMoveY, kInt, -300, 300, 1, false, nullptr, nullptr, DollThaw, nullptr,
     {L"Піднімає або опускає персонажа. Землі під ним гра не шукає: він стоїть на висоті Йорка, поправте тут.", L"Raises or lowers the character. The game does not find the ground for it: it stands at York's height, adjust it here."},
     NOTR, nullptr, 0, nullptr, FormatMove},
    {{L"Персонаж: поворот, градуси", L"Character: turn, degrees"}, &g_cfg.dollTurn, kInt, -180, 180, 5, false, nullptr, nullptr, DollThaw, nullptr,
     {L"Повертає персонажа навколо себе.", L"Turns the character on the spot."}, NOTR},
    {{L"Персонаж: набір анімацій", L"Character: motion set"}, &g_cfg.dollBodySet, kInt, 0, 3, 1, false, nullptr, nullptr, DollThaw, kBodySetTr,
     {L"Звідки брати анімацію тіла для персонажа: ті самі набори, що й для Йорка. Жителям найкраще пасує набір жителів.", L"Where the character's body motion comes from: the same sets as York's. The residents' set fits residents best."}, NOTR},
    {{L"Персонаж: анімація тіла", L"Character: body motion"}, &g_cfg.dollBodyNo, kInt, 0, 322, 1, false, nullptr, nullptr, DollThaw, nullptr,
     {L"0 = стоїть спокійно. Інакше персонаж отримує анімацію з цим номером із вибраного набору. Назв анімації не мають, лише номери. У грі ще не перевірено.", L"0 = stands calm. Otherwise the character gets the motion with this number of the chosen set. The motions have numbers, not names. Not yet verified in the game."},
     NOTR, nullptr, 0, nullptr, FormatBodyNo},
    {{L"Персонаж: кадр анімації, %", L"Character: frame of the motion, %"}, &g_cfg.dollFrame, kInt, 0, 100, 1, false, nullptr, nullptr, DollThaw, nullptr,
     {L"Який момент анімації тримати: 0 початок, 100 кінець. Діє, поки «Персонаж: програвати» вимкнено.", L"Which moment of the motion to hold: 0 the start, 100 the end. Used while \"Character: play\" is off."}, NOTR},
    {{L"Персонаж: програвати анімацію", L"Character: play the motion"}, &g_cfg.dollPlay, kBool, 0, 1, 1, false, nullptr, nullptr, DollThaw, nullptr,
     {L"Увімкнено: анімація йде сама (вимкніть «Зупинити час»). Вимкнено: тримається кадр із повзунка вище.", L"On: the motion runs by itself (turn \"Freeze time\" off). Off: the frame of the slider above is held."}, NOTR},
    {{L"Йорк: ліворуч / праворуч", L"York: left / right"}, &g_cfg.photoMoveX, kInt, -300, 300, 1, false, nullptr, nullptr, nullptr, nullptr,
     {L"Пересуває Йорка вбік від місця, де він стояв (відносно того, куди він тоді дивився). Одиниця = десята частина одиниці гри; утримуйте ← → для швидшого руху. 0 в усіх чотирьох рядках повертає його на місце. Поки Йорк пересунутий, гра ним не керує, а земля й стіни його не тримають. Не за кермом і не в катсцені. У грі ще не перевірено.",
      L"Moves York sideways from where he stood (relative to where he faced then). One step is a tenth of a game unit; hold the arrows to go faster. 0 in all four rows puts him back. While York is moved the game does not control him, and the ground and walls do not hold him. Not at the wheel and not in a cutscene. Not yet verified in the game."},
     NOTR, nullptr, 0, nullptr, FormatMove},
    {{L"Йорк: назад / вперед", L"York: back / forward"}, &g_cfg.photoMoveZ, kInt, -300, 300, 1, false, nullptr, nullptr, nullptr, nullptr,
     {L"Пересуває Йорка вперед або назад від місця, де він стояв.", L"Moves York forward or back from where he stood."},
     NOTR, nullptr, 0, nullptr, FormatMove},
    {{L"Йорк: нижче / вище", L"York: lower / higher"}, &g_cfg.photoMoveY, kInt, -300, 300, 1, false, nullptr, nullptr, nullptr, nullptr,
     {L"Піднімає або опускає Йорка: посадити на паркан, поставити на дах, втопити в землю.", L"Raises or lowers York: sit him on a fence, stand him on a roof, sink him into the ground."},
     NOTR, nullptr, 0, nullptr, FormatMove},
    {{L"Йорк: поворот, градуси", L"York: turn, degrees"}, &g_cfg.photoTurn, kInt, -180, 180, 5, false, nullptr, nullptr, nullptr, nullptr,
     {L"Повертає Йорка навколо себе від напрямку, куди він дивився.", L"Turns York on the spot from the direction he faced."}, NOTR},
    {{L"Набір анімацій тіла (експериментально)", L"Body motion set (experimental)"}, &g_cfg.photoBodySet, kInt, 0, 3, 1, false, nullptr, nullptr, PhotoAnimChanged, kBodySetTr,
     {L"Звідки брати анімацію тіла: Йорк (322), жителі вдень (134), додаткові з катсцен (244), Вбивця в дощовику (56). Лише набори, які гра тримає в пам'яті. Назв анімації не мають, лише номери.",
      L"Where the body motion comes from: York (322), residents by day (134), cutscene extras (244), the Raincoat Killer (56). Only sets the game keeps in memory. The motions have numbers, not names."}, NOTR},
    {{L"Анімація тіла", L"Body motion"}, &g_cfg.photoBodyNo, kInt, 0, 322, 1, false, nullptr, nullptr, PhotoAnimChanged, nullptr,
     {L"0 = не змінювати. Інакше Йорк отримує анімацію з цим номером із вибраного набору; обличчя нижче керується окремо. Не за кермом і не в катсцені. Збережіться перед спробами. У грі ще не перевірено.",
      L"0 = untouched. Otherwise York gets the motion with this number of the chosen set; the face below is controlled on its own. Not at the wheel and not in a cutscene. Save first. Not yet verified in the game."},
     NOTR, nullptr, 0, nullptr, FormatBodyNo},
    {{L"Кадр анімації, %", L"Frame of the motion, %"}, &g_cfg.photoFrame, kInt, 0, 100, 1, false, nullptr, nullptr, PhotoAnimChanged, nullptr,
     {L"Який момент анімації тримати: 0 початок, 100 кінець. Діє, поки «Програвати анімацію» вимкнено.", L"Which moment of the motion to hold: 0 the start, 100 the end. Used while \"Play the motion\" is off."}, NOTR},
    {{L"Програвати анімацію", L"Play the motion"}, &g_cfg.photoPlay, kBool, 0, 1, 1, false, nullptr, nullptr, PhotoAnimChanged, nullptr,
     {L"Увімкнено: анімація йде сама (вимкніть «Зупинити час», інакше вона стоїть). Вимкнено: тримається кадр із повзунка вище.", L"On: the motion runs by itself (turn \"Freeze time\" off or it stands). Off: the frame of the slider above is held."}, NOTR},
    {{L"Міміка для", L"The face of"}, &g_cfg.photoFaceTarget, kInt, 0, 1, 1, false, nullptr, nullptr, PhotoAnimChanged, kFaceTargetTr,
     {L"Кому дістається міміка з рядків нижче: Йоркові чи поставленому персонажеві. Другий тим часом має власне обличчя гри.", L"Who gets the face of the rows below: York or the character that was put. The other one keeps the game's own face meanwhile."}, NOTR},
    {{L"Емоція", L"Emotion"}, &g_faceSel[0], kInt, 0, 20, 1, false, nullptr, nullptr, FaceCompose, kFaceTr0,
     {L"Вираз усього обличчя: усмішка, сум, сміх, страх, огида, крик. Окремо від анімації тіла. Нижче можна додати брови, повіки й рот поверх.", L"The expression of the whole face: smile, sadness, laughter, fear, disgust, shout. Apart from the body motion. Brows, lids and mouth below can be added over it."}, {L"Міміка Йорка (експериментально)", L"York's face (experimental)"}},
    {{L"Емоція: сила", L"Emotion: strength"}, &g_faceAmt[0], kInt, -100, 150, 5, false, nullptr, nullptr, FaceCompose, nullptr,
     {L"100 = повний рух, як у грі; більше перебільшує, від'ємне рухає у зворотний бік.", L"100 = the full movement as the game uses it; more exaggerates, a negative value moves the other way."},
     NOTR, nullptr, 0, nullptr, FormatFace},
    {{L"Брови", L"Brows"}, &g_faceSel[1], kInt, 0, 6, 1, false, nullptr, nullptr, FaceCompose, kFaceTr1,
     {L"Брови поверх емоції: підняті, сумні, насуплені, скептичні.", L"Brows over the emotion: raised, sad, frowning, skeptical."}, NOTR},
    {{L"Брови: сила", L"Brows: strength"}, &g_faceAmt[1], kInt, -100, 150, 5, false, nullptr, nullptr, FaceCompose, nullptr,
     {L"100 = повний рух, як у грі; більше перебільшує, від'ємне рухає у зворотний бік.", L"100 = the full movement as the game uses it; more exaggerates, a negative value moves the other way."},
     NOTR, nullptr, 0, nullptr, FormatFace},
    {{L"Повіки", L"Lids"}, &g_faceSel[2], kInt, 0, 6, 1, false, nullptr, nullptr, FaceCompose, kFaceTr2,
     {L"Повіки: заплющені очі, моргання одним оком (підморгування), широко розплющені, примруження.", L"Lids: eyes closed, one eye shut (a wink), eyes wide, a squint."}, NOTR},
    {{L"Повіки: сила", L"Lids: strength"}, &g_faceAmt[2], kInt, -100, 150, 5, false, nullptr, nullptr, FaceCompose, nullptr,
     {L"100 = повний рух, як у грі; більше перебільшує, від'ємне рухає у зворотний бік.", L"100 = the full movement as the game uses it; more exaggerates, a negative value moves the other way."},
     NOTR, nullptr, 0, nullptr, FormatFace},
    {{L"Рот", L"Mouth"}, &g_faceSel[3], kInt, 0, 12, 1, false, nullptr, nullptr, FaceCompose, kFaceTr3,
     {L"Форма рота: фонеми А Е О У І, стиснуті чи надуті губи, вишкірені зуби, вищир.", L"The shape of the mouth: visemes A E O U I, pressed or pouting lips, bared teeth, a sneer."}, NOTR},
    {{L"Рот: сила", L"Mouth: strength"}, &g_faceAmt[3], kInt, -100, 150, 5, false, nullptr, nullptr, FaceCompose, nullptr,
     {L"100 = повний рух, як у грі; більше перебільшує, від'ємне рухає у зворотний бік.", L"100 = the full movement as the game uses it; more exaggerates, a negative value moves the other way."},
     NOTR, nullptr, 0, nullptr, FormatFace},
    {{L"Зморщений ніс", L"Nose wrinkle"}, &g_faceNose, kInt, 0, 150, 5, false, nullptr, nullptr, FaceCompose, nullptr,
     {L"Додає зморщений ніс до будь-якого виразу.", L"Adds a wrinkled nose to any expression."}, NOTR, nullptr, 0, nullptr, FormatFace},
    {{L"Поверх міміки гри", L"Over the game's face"}, &g_cfg.photoFaceAdd, kBool, 0, 1, 1, false, nullptr, nullptr, PhotoAnimChanged, nullptr,
     {L"Вимкнено: обличчя лише з рядків вище. Увімкнено: вони додаються до того, що гра робить сама (розмова, біль).", L"Off: the face comes from the rows above alone. On: they are added to what the game does itself (talking, pain)."}, NOTR},
    {{L"Без моргання", L"No blinking"}, &g_cfg.photoNoBlink, kBool, 0, 1, 1, false, nullptr, nullptr, PhotoAnimChanged, nullptr,
     {L"Йорк не моргає: для знімка з відкритими очима.", L"York does not blink: for a picture with open eyes."}, NOTR},
};

// ---- Cheats and world control. Each button is a one-shot action: the pick variable is put back to 0 at once.
int g_cheatPick = 0;
const int kMoneyValues[3] = {1, 2, 3};
const Tr kMoneyNames[3] = {{L"+1000", L"+1000"}, {L"+10000", L"+10000"}, {L"Максимум", L"Maximum"}};
const int kTimeValues[5] = {1, 2, 3, 4, 5};
const Tr kTimeNames[5] = {{L"Північ", L"Midnight"}, {L"Ранок 7:00", L"Morning 7:00"}, {L"День 12:00", L"Noon 12:00"}, {L"Вечір 18:00", L"Evening 18:00"}, {L"Ніч 23:00", L"Night 23:00"}};
const int kWeatherValues[4] = {1, 2, 3, 4};
const Tr kWeatherNames[4] = {{L"Ясно", L"Clear"}, {L"Хмарно", L"Cloudy"}, {L"Дощ", L"Rain"}, {L"Як у грі", L"The game's"}};
const int kOneValue[1] = {1};
const Tr kAmmoNames[1] = {{L"Поповнити", L"Refill"}};
const Tr kCameraNames[1] = {{L"Перемістити", L"Move"}};

void FormatSpeed(int v, wchar_t* out) { wsprintfW(out, L"×%d.%d", v / 10, v % 10); }

void DoMoney() { int p = g_cheatPick; g_cheatPick = 0; CheatMoney(p == 1 ? 1000 : p == 2 ? 10000 : -1); }
void DoTime() {
    static const int hours[6] = {0, 0, 7, 12, 18, 23};
    int p = g_cheatPick;
    g_cheatPick = 0;
    if (p >= 1 && p <= 5) CheatSetHour(hours[p]);
}
void DoWeather() { int p = g_cheatPick; g_cheatPick = 0; CheatWeather(p); }
void DoAmmo() { g_cheatPick = 0; CheatAmmo(); }
// the spawner
int g_carPick = 0, g_itemPick = 1, g_itemCount = 1, g_carDo = 0, g_itemDo = 0;
const int kCarNumbers[16] = {7, 8, 90, 77, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89};
const Tr kCarTr[16] = {{L"Патрульна Йорка", L"York's squad car"}, {L"Патрульна, другий тип", L"Squad car, second type"}, {L"Патрульна (невразлива)", L"Patrol car (invulnerable)"},
    {L"Carmen GT", L"Carmen GT"}, {L"Machina", L"Machina"}, {L"Elephant T-3", L"Elephant T-3"}, {L"Tough chap", L"Tough chap"}, {L"AppleStar", L"AppleStar"},
    {L"Mezger C600", L"Mezger C600"}, {L"Rockabilly 58'", L"Rockabilly 58'"}, {L"Woodland", L"Woodland"}, {L"Jogcargo", L"Jogcargo"}, {L"Victoria", L"Victoria"},
    {L"SR sportwagon", L"SR sportwagon"}, {L"Wave R2000", L"Wave R2000"}, {L"S33 Condor", L"S33 Condor"}};
const Tr kCarDoNames[1] = {{L"Поставити", L"Put"}};
const Tr kItemDoNames[1] = {{L"Дати", L"Give"}};
}  // namespace
}  // namespace ui
int CarNumberOf(int pick) { return pick >= 1 && pick <= 16 ? ui::kCarNumbers[pick - 1] : 0; }
const wchar_t* CarNameOf(int pick) { return pick >= 1 && pick <= 16 ? ui::kCarTr[pick - 1].en : L""; }
namespace ui {
namespace {
void DoCar() { g_carDo = 0; if (g_carPick >= 0 && g_carPick < 16) CheatSpawnCar(kCarNumbers[g_carPick]); }
void DoItem() { g_itemDo = 0; CheatGiveItem(g_itemPick, g_itemCount); }
void FormatItem(int v, wchar_t* out) {
    const char* n = v >= 0 && v < kItemNameCount ? kItemNames[v] : "";
    if (*n) wsprintfW(out, L"%d %.30S", v, n);  // the rows' value buffers hold 40 characters
    else wsprintfW(out, L"%d (%s)", v, g_cfg.language == 1 ? L"empty" : L"порожньо");
}
void DoCamera() { g_cheatPick = 0; CheatYorkToCamera(); }

Item g_pageCheats[] = {
    {{L"Гроші", L"Money"}, &g_cheatPick, kInt, 0, 3, 1, false, nullptr, nullptr, DoMoney, nullptr,
     {L"Додає гроші (до 99999). Змінюється одразу. Деякі розділи можуть змінювати їх самі.", L"Adds money (up to 99999). Applies at once. Some chapters may change it themselves."},
     {L"Гроші й здоров'я", L"Money and health"}, kMoneyValues, 3, kMoneyNames, nullptr, false},
    {{L"Невразливість (повне здоров'я)", L"Invulnerability (full health)"}, &g_cfg.cheatGod, kBool, 0, 1, 1, false, nullptr, nullptr, nullptr, nullptr,
     {L"Здоров'я щокадру повертається до максимуму. Анімація смерті від падіння чи вибуху може все одно відіграти.", L"Health is put back to the maximum every frame. A death animation from a fall or an explosion may still play."}, NOTR},
    {{L"Година доби", L"Time of day"}, &g_cheatPick, kInt, 0, 5, 1, false, nullptr, nullptr, DoTime, nullptr,
     {L"Переходить до години. Якщо вибрана година раніша за поточну, настає наступний день. Скидає список подій дня, тож не робіть цього під час квестів. Краще на вулиці й не в катсцені.", L"Jumps to the hour. An hour earlier than the current one means the next day. Resets the day's event list, so not during quests. Best outdoors and outside a cutscene."},
     {L"Час і погода", L"Time and weather"}, kTimeValues, 5, kTimeNames, nullptr, false},
    {{L"Зупинити годинник", L"Stop the clock"}, &g_cfg.cheatClockStop, kBool, 0, 1, 1, false, nullptr, nullptr, nullptr, nullptr,
     {L"Час доби не рухається.", L"The time of day does not move."}, NOTR},
    {{L"Швидкість годинника", L"Clock speed"}, &g_cfg.cheatClockSpeed, kInt, 1, 100, 1, false, nullptr, nullptr, nullptr, nullptr,
     {L"10 = як у грі (×1.0). Менше повільніше, більше швидше.", L"10 = as the game (×1.0). Less is slower, more is faster."}, NOTR, nullptr, 0, nullptr, FormatSpeed},
    {{L"Погода", L"Weather"}, &g_cheatPick, kInt, 0, 4, 1, false, nullptr, nullptr, DoWeather, nullptr,
     {L"Ставить погоду й тримає її, поки не оберете «Як у грі». Сніг у грі не підтримується.", L"Sets the weather and keeps it until you pick \"The game's\". Snow does not exist in the game."},
     NOTR, kWeatherValues, 4, kWeatherNames, nullptr, false},
    {{L"Набої зброї в руках", L"Ammunition of the weapon in hand"}, &g_cheatPick, kInt, 0, 1, 1, false, nullptr, nullptr, DoAmmo, nullptr,
     {L"Магазин зброї, яку Йорк тримає, до максимуму.", L"Fills the magazine of the weapon York holds."},
     {L"Предмети й переміщення", L"Items and moving"}, kOneValue, 1, kAmmoNames, nullptr, false},
    {{L"Грати за (експериментально)", L"Play as (experimental)"}, &g_cfg.photoPlayAs, kInt, 0, 4, 1, false, nullptr, nullptr, PlayAsChanged, kPlayAsTr,
     {L"Ви граєте за іншого персонажа, за якого гра сама дає грати: зі своєю моделлю й анімаціями, можна бігати й робити все як завжди. Це власний перемикач гри. Діє у вільній грі, пішки; модель вантажиться з диска секунду-дві. Персонаж лишається, доки ви не виберете іншого або сюжет сам не змінить його. ГРА ЗАПИСУЄ У ЗБЕРЕЖЕННЯ, КИМ ВИ ГРАЄТЕ: перед збереженням поверніть свого персонажа, якщо не хочете лишитися іншим.",
      L"You play another character the game itself lets you play, with its own model and motions: run and do everything as usual. It is the game's own switch. Works in free play on foot; the model takes a second or two to load. The character stays until you pick another or the story changes it. THE GAME WRITES WHO YOU PLAY INTO THE SAVE: put your own character back before saving unless you want to stay someone else."},
     {L"Персонаж", L"Character"}},
    {{L"Напарник із ґеймпада (експериментально)", L"A partner on the gamepad (experimental)"}, &g_cfg.coopPartner, kBool, 0, 1, 1, false, nullptr, nullptr, PlayAsChanged2, nullptr,
     {L"Проба локального кооперативу: поруч із Йорком з'являється другий персонаж (житель із рядка нижче), яким керує ґеймпад, а Йорк лишається на клавіатурі й миші. Лівий стік ходить (до упору = біг), Y / трикутник повертає напарника до Йорка. Це «лялька»: вороги його не бачать, він не б'ється, не відчиняє дверей, землі під собою не шукає (тримається висоти Йорка) і проходить крізь стіни. Ходу й біг він переймає в Йорка: пройдіться і пробіжіться Йорком, щоб напарник їх вивчив. Вільна гра, пішки. У грі ще не перевірено.",
      L"A try at local co-op: a second character (the resident of the row below) appears next to York and is driven by the gamepad, while York keeps the keyboard and mouse. The left stick walks (fully tilted = runs), Y / Triangle brings the partner back to York. It is a \"doll\": enemies do not see it, it does not fight or open doors, it does not find the ground (it keeps York's height) and it walks through walls. It learns walking and running from York: walk and run with York so the partner knows them. Free play on foot. Not yet verified in the game."},
     NOTR},
    {{L"Хто напарник", L"Who the partner is"}, &g_cfg.photoDollId, kInt, 1, 49, 1, false, nullptr, nullptr, nullptr, nullptr,
     {L"Житель Грінвейла, чию модель має напарник (6 = Емілі). Щоб змінити на ходу, вимкніть і ввімкніть напарника.", L"The Greenvale resident whose model the partner has (6 = Emily). To change it on the go, switch the partner off and on."},
     NOTR, nullptr, 0, nullptr, FormatDoll},
    {{L"Машина", L"Car"}, &g_carPick, kInt, 0, 15, 1, false, nullptr, nullptr, nullptr, kCarTr,
     {L"Яку машину поставити. Це власні машини гри: патрульні та ті, що Йорк отримує за завдання.", L"Which car to put. They are the game's own cars: the squad cars and the ones York gets for missions."},
     {L"Спавнер (експериментально)", L"Spawner (experimental)"}},
    {{L"Поставити машину перед Йорком", L"Put the car in front of York"}, &g_carDo, kInt, 0, 1, 1, false, nullptr, nullptr, DoCar, nullptr,
     {L"Гра показує вибрану машину і мод ставить її за кілька кроків перед Йорком, боком до нього. Лише у вільній грі надворі у Грінвейлі. Кожна машина у грі одна: якщо вона вже десь стоїть, вона переїде сюди. Збережіться перед спробою. У грі ще не перевірено.",
      L"The game shows the chosen car and the mod puts it a few steps in front of York, side on. Free play outdoors in Greenvale only. The game has one of each car: if it stands somewhere already, it moves here. Save before trying. Not yet verified in the game."},
     NOTR, kOneValue, 1, kCarDoNames, nullptr, false},
    {{L"Предмет", L"Item"}, &g_itemPick, kInt, 1, 365, 1, false, nullptr, nullptr, nullptr, nullptr,
     {L"Який предмет дати: 1–66 зброя, 67–73 набої, далі їжа, аптечки, ключі, картки та інше. Назви англійською, з даних гри.", L"Which item to give: 1-66 weapons, 67-73 ammunition, then food, first aid, keys, cards and the rest. The names come from the game's data."},
     NOTR, nullptr, 0, nullptr, FormatItem},
    {{L"Кількість", L"Count"}, &g_itemCount, kInt, 1, 20, 1, false, nullptr, nullptr, nullptr, nullptr,
     {L"Скільки разів дати; для набоїв і подібного гра множить на розмір пачки.", L"How many to give; for ammunition and the like the game multiplies by the pack size."}, NOTR},
    {{L"Дати предмет", L"Give the item"}, &g_itemDo, kInt, 0, 1, 1, false, nullptr, nullptr, DoItem, nullptr,
     {L"Власний виклик гри «видати предмет», без вікна «отримано». Якщо в інвентарі немає місця, предмет іде у сховище. Сюжетні предмети (ключі, докази) можуть зламати проходження: давайте їх обережно. У грі ще не перевірено.",
      L"The game's own give-item call, without the \"obtained\" window. With no room in the inventory the item goes to the storage. Story items (keys, evidence) can break the story: give them with care. Not yet verified in the game."},
     NOTR, kOneValue, 1, kItemDoNames, nullptr, false},
    {{L"Політ Йорка (F3)", L"Fly York (F3)"}, &g_cfg.cheatFly, kBool, 0, 1, 1, false, nullptr, nullptr, nullptr, nullptr,
     {L"Йорк летить, куди ведете: WASD відносно камери, мишка або Q/E повертають, Space вгору, Ctrl (або C) вниз, Shift учетверо швидше. Поки летить, гра не бачить клавіш і пада, не рухає його й не дає впасти. Вимкніть біля землі, бо з висоти він упаде (згодиться невразливість). Не в машині й не в катсцені. Клавіша й швидкість: [Cheats] FlyKey, FlySpeed в UltimateFix.ini.",
      L"York flies where you steer: WASD relative to the camera, the mouse or Q/E turn, Space up, Ctrl (or C) down, Shift four times faster. While he flies the game sees no keys or pad, neither moves him nor lets him fall. Turn it off near the ground, from a height he falls (invulnerability helps). Not in a car or a cutscene. Key and speed: [Cheats] FlyKey, FlySpeed in UltimateFix.ini."}, NOTR},
    {{L"Швидкість польоту", L"Flying speed"}, &g_cfg.flySpeed, kInt, 10, 500, 10, false, L"Cheats", L"FlySpeed", nullptr, nullptr,
     {L"Одиниць гри за секунду (120 за замовчуванням). Shift під час польоту учетверо швидше. Діє одразу.",
      L"Game units per second (120 by default). Shift while flying is four times faster. Changes at once."}, NOTR},
    {{L"Йорк до камери", L"York to the camera"}, &g_cheatPick, kInt, 0, 1, 1, false, nullptr, nullptr, DoCamera, nullptr,
     {L"Спершу вмикніть вільну камеру в фоторежимі й підлетіть, куди треба. Кнопка переставляє гравця туди. Не в приміщенні й не в машині. Зробіть збереження.", L"First turn on the free camera in the photo mode and fly where you want. The button puts the player there. Not indoors or in a car. Save first."},
     NOTR, kOneValue, 1, kCameraNames, nullptr, false},
};

// ---- Diagnostics: the long-session hint and two buttons (the folder with the logs, a report file).
int g_diagPick = 0;
int g_panelsDo = 0;
void PanelEditStart();
const Tr kOpenNames[1] = {{L"Відкрити", L"Open"}};
const Tr kWriteNames[1] = {{L"Записати", L"Write"}};

void FormatHours(int v, wchar_t* out) {
    if (v < 1) lstrcpyW(out, g_cfg.language == 1 ? L"Off" : L"Вимкнено");
    else wsprintfW(out, g_cfg.language == 1 ? L"%d h" : L"%d год", v);
}

void DoOpenLogs() { g_diagPick = 0; OpenLogFolder(); }
void DoReport() { g_diagPick = 0; WriteDiagnosticReport(); }

Item g_pageDiag[] = {
    {{L"Перегляд шару кадру", L"Frame layer view"}, &g_cfg.layerView, kInt, 0, 4, 1, false, nullptr, nullptr, nullptr, kLayerTr,
     {L"Замість готової картинки показує одну з тих, з яких гра її складає: сцену до обробки, світіння (bloom), розмиту сцену для глибини різкості або глибину. Щоб зрозуміти, на якому кроці з'являється дефект. Тіней окремим шаром тут немає. Не зберігається: після перезапуску знову звичайна картинка.",
      L"Instead of the finished picture shows one of those the game builds it from: the scene before post processing, the bloom, the blurred scene of the depth of field, or the depth. To see at which step a fault appears. Shadows are not a layer of their own here. Not saved: after a restart the picture is normal again."}, NOTR},
    {{L"Персонажі: імена, координати, анімація", L"Characters: names, positions, motion"}, &g_cfg.charWatch, kBool, 0, 1, 1, false, L"Debug", L"CharacterWatch", nullptr, nullptr,
     {L"Над кожним персонажем поблизу: ім'я або вид, номер, координати й розмір анімації. Хто робить дивне (стрибає далеко за кадр, повільно злітає чи провалюється), підсвічується червоним і записується в UltimateFix\\ufx.log разом з анімацією. Увімкнення й клавіша Numpad 5 пишуть у журнал повний список. Для повідомлень про персонажів, що «літають».",
      L"Over every character nearby: name or kind, number, position and motion size. One that does something odd (jumps far in a frame, slowly rises or sinks) turns red and goes to UltimateFix\\ufx.log with its motion. Switching it on and Numpad 5 write the full list to the log. For reports of floating characters."}, NOTR},
    {{L"Нагадування про довгу сесію", L"Long session reminder"}, &g_cfg.sessionReminderHours, kInt, 0, 24, 1, false, L"General", L"SessionReminderHours", nullptr, nullptr,
     {L"Через стільки годин гри мод один раз покаже вгорі екрана коротку підказку: збережіться й перезапустіть гру, коли буде зручно. Довгі сесії цієї гри, за відгуками, бувають нестабільними; причини в коді гри ми не підтвердили. Та сама підказка з'явиться раніше, якщо звукова система гри зайняла 48 зі своїх 64 комірок завантаження (гра не перевіряє, чи вони скінчилися; кількість щогодини пишеться в журнал). «Вимк.»: ніколи. Змінюється одразу.",
      L"After this many hours of play the mod shows a short hint at the top of the screen, once: save, and restart the game when convenient. Long sessions of this game are reported to become unstable; we did not confirm a cause in its code. The same hint comes earlier if the game's sound system holds 48 of its 64 load slots (the game does not check for running out; the number is logged every hour). Off: never. Changes at once."},
     NOTR, nullptr, 0, nullptr, FormatHours},
    {{L"Тека журналів", L"Log folder"}, &g_diagPick, kInt, 0, 1, 1, false, nullptr, nullptr, DoOpenLogs, nullptr,
     {L"Відкриває в Провіднику теку UltimateFix поруч із DP.exe: журнали ufx.log і ufx-prev.log (попередній запуск), звіти про збої crash_*.dmp, резервні копії збережень, знімки екрана, діагностичний звіт. Гра при цьому згорнеться або сховається за вікном Провідника.",
      L"Opens the UltimateFix folder next to DP.exe in Explorer: the logs ufx.log and ufx-prev.log (the previous run), crash dumps crash_*.dmp, save backups, screenshots, the diagnostic report. The game is minimised or goes behind the Explorer window."},
     NOTR, kOneValue, 1, kOpenNames, nullptr, false},
    {{L"Розташування панелей", L"Place of the panels"}, &g_panelsDo, kInt, 0, 1, 1, false, nullptr, nullptr, PanelEditStart, nullptr,
     {L"Панелі мода поверх гри на одному екрані: стартова картка, сповіщення, FPS і статистика кадру. Кожну можна перетягнути мишею, змінити її розмір і тло, вимкнути, вибрати вигляд, а картці й сповіщенням ще й час показу. Працює також із клавіатури й ґеймпада.",
      L"The mod's panels over the game on one screen: the start card, the notices, the FPS and the frame statistics. Each can be dragged with the mouse, given another size and background, switched off or given another look, the card and the notices also a time to stay. Works from the keyboard and the gamepad too."},
     NOTR, kOneValue, 1, kOpenNames, nullptr, false},
    {{L"Діагностичний звіт", L"Diagnostic report"}, &g_diagPick, kInt, 0, 1, 1, false, nullptr, nullptr, DoReport, nullptr,
     {L"Записує файл UltimateFix\\ufx_report.txt: версія мода, Windows, пам'ять, DXVK чи звичайний Direct3D 9, прапор великої адресації (LAA), які місця гри змінено, а які лишилися як були, і ваші налаштування. У файлі немає імені користувача, назви комп'ютера й назв тек. Додавайте його разом з ufx.log, коли повідомляєте про помилку.",
      L"Writes the file UltimateFix\\ufx_report.txt: the mod version, Windows, memory, DXVK or plain Direct3D 9, the large address flag (LAA), which places of the game are patched and which are untouched, and your settings. The file holds no user name, computer name or folder names. Attach it together with ufx.log when you report a problem."},
     NOTR, kOneValue, 1, kWriteNames, nullptr, false},
};

// ---- The mission editor: its own set of sections in place of the menu's (g_editor), opened from the "Mission editor" section ----
bool g_editor = false;
int g_msSlot = 1, g_msDo[9];
const int kMsOne[1] = {1};
const Tr kMsOpenNames[1] = {{L"Відкрити", L"Open"}}, kMsFileNames[1] = {{L"Блокнот", L"Notepad"}},
         kMsReadNames[1] = {{L"Перечитати", L"Read again"}}, kMsHereNames[1] = {{L"Тут", L"Here"}}, kMsRunNames[1] = {{L"Запустити", L"Run"}},
         kMsStopNames[1] = {{L"Зупинити", L"Stop"}}, kMsFrontNames[1] = {{L"Перед Йорком", L"In front of York"}};
void SelectPage(int page);
void MsSlotChanged() { MissionLoad(g_msSlot); }
void MsOpen();
void MsBack();
int g_studioDo[2];
void StudioOpen();
void StudioBack();
void MsFile() { g_msDo[2] = 0; MissionOpenFile(); }
void MsRead() { g_msDo[3] = 0; MissionLoad(g_msSlot); }
void MsRun() { g_msDo[5] = 0; MissionRequest(2, g_msSlot); }
void MsRestart() { g_msDo[4] = 0; MissionRequest(4, g_msSlot); }
void MsStop() { g_msDo[6] = 0; MissionRequest(3); }
void MsBrowser() { g_msDo[7] = 0; EditorOpenBrowser(); }
void MsStudio() { g_msDo[8] = 0; EditorOpenStudio(); }
void MsText(const wchar_t* t, wchar_t* out) {  // a text of the file in a row: its first characters
    if (!t[0]) { lstrcpyW(out, g_cfg.language == 1 ? L"(empty)" : L"(порожньо)"); return; }
    lstrcpynW(out, t, 30);  // the rows' value buffers hold 40 characters
    if (lstrlenW(t) > 29) lstrcatW(out, L"…");
}
void FormatMsSlot(int v, wchar_t* out) {
    wchar_t name[40];
    MsText(g_mission.name, name);
    name[24] = 0;
    if (g_mission.exists) wsprintfW(out, L"%d · %s", v, name);
    else wsprintfW(out, g_cfg.language == 1 ? L"%d · empty slot" : L"%d · порожній слот", v);
}
void FormatMsName(int, wchar_t* out) { MsText(g_mission.name, out); }
void FormatMsAuthor(int, wchar_t* out) { MsText(g_mission.author, out); }
void FormatMsBanner(int, wchar_t* out) { MsText(g_mission.banner, out); }
void FormatMsSteps(int, wchar_t* out) { wsprintfW(out, L"%d", g_mission.stepCount); }
void FormatMsEnd(int, wchar_t* out) { MsText(g_mission.endText, out); }
void FormatMsState(int, wchar_t* out) { lstrcpynW(out, MissionState(), 38); }
int g_msZero = 0;  // the value of the rows that only show a text
#define MS_TEXT(uk, en, fmt, dUk, dEn) {{uk, en}, &g_msZero, kInt, 0, 0, 1, false, nullptr, nullptr, nullptr, nullptr, {dUk, dEn}, NOTR, nullptr, 0, nullptr, fmt}
#define MS_BUTTON(uk, en, slot, fn, names, dUk, dEn) {{uk, en}, &g_msDo[slot], kInt, 0, 1, 1, false, nullptr, nullptr, fn, nullptr, {dUk, dEn}, NOTR, kMsOne, 1, names, nullptr, false}
#define ST_BUTTON(uk, en, slot, fn, names, dUk, dEn) {{uk, en}, &g_studioDo[slot], kInt, 0, 1, 1, false, nullptr, nullptr, fn, nullptr, {dUk, dEn}, NOTR, kMsOne, 1, names, nullptr, false}
const Tr kMsBrowserNames[1] = {{L"Відкрити", L"Open"}}, kMsRestartNames[1] = {{L"Спочатку", L"From the start"}};
Item g_pageMsMission[] = {
    {{L"Слот квесту", L"Quest slot"}, &g_msSlot, kInt, 1, 9, 1, false, nullptr, nullptr, MsSlotChanged, nullptr,
     {L"Дев'ять власних квестів (файли missionN.ini), а після них квести з модів: файли .dpquest із теки quests мода.", L"Nine quests of your own (files missionN.ini), and after them the quests of mods: .dpquest files from a mod's quests folder."},
     NOTR, nullptr, 0, nullptr, FormatMsSlot},
    MS_BUTTON(L"Відкрити DPQuest Studio", L"Open DPQuest Studio", 8, MsStudio, kMsBrowserNames,
              L"Окрема програма для квестів: блоки на полотні, зв'язки між ними, властивості кроку, кадр гри у вікні програми з вільною камерою, кнопка «Запустити в грі». Зберігає файли .dpquest. Гра має бути у вікні без рамки. Квест зі студії запускається в слоті 9.",
              L"A separate program for quests: blocks on a canvas, the links between them, a step's properties, the game's picture in the program's window with a free camera, a \"Run in the game\" button. Saves .dpquest files. The game has to be in a borderless window. A quest from the studio runs in slot 9."),
    MS_BUTTON(L"Відкрити редактор квестів (браузер)", L"Open the quest editor (browser)", 7, MsBrowser, kMsBrowserNames,
              L"Редактор це сторінка, яку мод показує у вашому браузері (лише на цьому комп'ютері): список кроків, властивості кроку, тексти, і жива гра поруч: де стоїть Йорк, котра година, кнопки «поставити тут», «запустити», «зупинити». Згорніть гру через Alt+Tab. У грі ще не перевірено.",
              L"The editor is a page the mod shows in your browser (this computer only): the list of steps, a step's properties, the texts, and the live game beside them: where York stands, the time, the buttons \"put here\", \"run\", \"stop\". Switch away from the game with Alt+Tab. Not yet checked in the game."),
    MS_TEXT(L"Назва", L"Name", FormatMsName, L"З файлу квесту.", L"From the quest's file."),
    MS_TEXT(L"Автор", L"Author", FormatMsAuthor, L"З файлу квесту.", L"From the quest's file."),
    MS_TEXT(L"Кроків", L"Steps", FormatMsSteps, L"Скільки кроків у квесті (до 16).", L"How many steps the quest has (up to 16)."),
    MS_TEXT(L"Банер початку", L"Start banner", FormatMsBanner, L"Текст банера, який гра показує на початку квесту. Порожньо = без банера.", L"The text of the banner the game shows when the quest starts. Empty = none."),
    MS_TEXT(L"Текст наприкінці", L"End text", FormatMsEnd, L"Що мод показує, коли квест завершено.", L"What the mod shows when the quest is done."),
    MS_BUTTON(L"Відкрити файл у Блокноті", L"Open the file in Notepad", 2, MsFile, kMsFileNames,
              L"Той самий файл квесту як текст, якщо зручніше правити руками. Порожній слот отримує приклад.", L"The same quest file as text, if editing by hand suits you better. An empty slot gets an example."),
    MS_BUTTON(L"Перечитати файл", L"Read the file again", 3, MsRead, kMsReadNames, L"Бере з файлу те, що ви щойно змінили.", L"Takes what you have just changed from the file."),
};
Item g_pageMsTest[] = {
    MS_BUTTON(L"Запустити квест", L"Run the quest", 5, MsRun, kMsRunNames,
              L"Продовжує з кроку, на якому квест зупинився минулого разу (або з першого). Вільна гра, пішки, не сцена. ЗБЕРЕЖІТЬСЯ ПЕРЕД СПРОБОЮ.",
              L"Goes on from the step the quest stopped at last time (or from the first). Free play on foot, no scene. SAVE BEFORE TRYING."),
    MS_BUTTON(L"Запустити з першого кроку", L"Run from the first step", 4, MsRestart, kMsRestartNames, L"Починає квест заново, з банером.", L"Starts the quest over, with its banner."),
    MS_BUTTON(L"Зупинити квест", L"Stop the quest", 6, MsStop, kMsStopNames, L"Прибирає персонажа квесту; крок запам'ятовується.", L"Removes the quest's character; the step is remembered."),
    MS_TEXT(L"Стан", L"State", FormatMsState, L"Що з квестом зараз або чому він не запустився.", L"What the quest is doing now, or why it did not start."),
};

// The page of the panel: a list of settings, or a page of its own drawn by `draw` (with the hits of hits.cpp).
struct Page {
    Item* items;
    int count;
    bool about;  // a page without a list of settings
    void (*draw)(int context);
};
void DrawHome(int context);
void DrawTools(int context);
void DrawStory(int context);
void DrawLanguages(int context);
void DrawAbout(int context);
void DrawMods(int context) { ModsPage(false, context); }
void DrawModsAdd(int context) { ModsPage(true, context); }
void DrawNetLobby(int context) { NetPage(kNetTabLobby, context); }
void DrawNetServers(int context) { NetPage(kNetTabServers, context); }
void DrawNetPlaces(int context) { NetPage(kNetTabPlaces, context); }
void DrawNetRace(int context) { NetPage(kNetTabRace, context); }
void DrawNetTest(int context) { NetPage(kNetTabTest, context); }
#include "menu_layout.h"

#define SETTINGS_PAGE {nullptr, 0, false, nullptr}
#define OWN_PAGE(draw) {nullptr, 0, true, draw}
// In the order of PageId (menu_layout.h); the mission editor's and the photo mode's own pages follow.
Page g_pages[] = {
    OWN_PAGE(DrawHome),
    SETTINGS_PAGE, SETTINGS_PAGE, SETTINGS_PAGE, SETTINGS_PAGE,
    SETTINGS_PAGE, SETTINGS_PAGE, SETTINGS_PAGE, SETTINGS_PAGE,
    SETTINGS_PAGE, SETTINGS_PAGE, SETTINGS_PAGE, SETTINGS_PAGE, SETTINGS_PAGE,
    OWN_PAGE(DrawMods), OWN_PAGE(DrawModsAdd),
    OWN_PAGE(DrawNetLobby), OWN_PAGE(DrawNetServers), OWN_PAGE(DrawNetPlaces), OWN_PAGE(DrawNetRace), OWN_PAGE(DrawNetTest),
    OWN_PAGE(DrawTools), SETTINGS_PAGE, SETTINGS_PAGE, SETTINGS_PAGE, OWN_PAGE(ResidentsPage), OWN_PAGE(DrawStory),
    SETTINGS_PAGE, SETTINGS_PAGE, SETTINGS_PAGE, SETTINGS_PAGE, OWN_PAGE(DrawLanguages), OWN_PAGE(DrawAbout),
    // the quest editor's own window (shown instead of the pages above while g_editor is set)
    {g_pageMsMission, (int)(sizeof(g_pageMsMission) / sizeof(Item)), false, nullptr},
    {g_pageMsTest, (int)(sizeof(g_pageMsTest) / sizeof(Item)), false, nullptr},
    // the photo mode's own window (g_studio); filled in MergePages
    SETTINGS_PAGE, SETTINGS_PAGE, SETTINGS_PAGE, SETTINGS_PAGE, SETTINGS_PAGE,
};
constexpr int kEditorPages = 2, kStudioPages = 5;
constexpr int kPageCount = (int)(sizeof(g_pages) / sizeof(Page));
constexpr int kMainPages = kPageCount - kEditorPages - kStudioPages;
static_assert(kMainPages == kLayoutPages, "g_pages and PageId do not match");
constexpr int kStudioFirst = kMainPages + kEditorPages;
bool g_studio = false;  // the photo mode's window is open in place of the menu's sections
// The photo mode and the quest editor are windows of their own: a narrow panel at the right, the picture in sight.
inline bool SideWindow() { return g_studio || g_editor; }
// The pages of the window that is open now.
inline int PageLo() { return g_studio ? kStudioFirst : g_editor ? kMainPages : 0; }
inline int PageN() { return g_studio ? kStudioPages : g_editor ? kEditorPages : kMainPages; }

// The line of sections at the top; each is a run of pages shown as tabs under it.
const Tr kGfxTabs[4] = {{L"Екран", L"Screen"}, {L"Чіткість", L"Sharpness"}, {L"Світло й тіні", L"Light and shadows"}, {L"Колір і стиль", L"Colour and style"}};
const Tr kCtlTabs[4] = {{L"Загальне", L"General"}, {L"Бій і машина", L"Combat and driving"}, {L"DualSense", L"DualSense"}, {L"Миша", L"Mouse"}};
const Tr kWorldTabs[5] = {{L"Ґеймплей", L"Gameplay"}, {L"Мапа й мітка", L"Map and marker"}, {L"Дальність", L"Distance"}, {L"Машина", L"Car"}, {L"Експериментальне", L"Experimental"}};
const Tr kModTabs[2] = {{L"Бібліотека", L"Library"}, {L"Як додати мод", L"How to add a mod"}};
const Tr kNetTabs[5] = {{L"Лобі", L"Lobby"}, {L"Сервери", L"Servers"}, {L"Локації", L"Places"}, {L"Перегони", L"Races"}, {L"Тест наодинці", L"Try it alone"}};
const Tr kToolTabs[6] = {{L"Усе", L"All"}, {L"Гравець", L"Player"}, {L"Світ", L"World"}, {L"Предмети й машини", L"Items and cars"}, {L"Жителі", L"Residents"}, {L"Сюжет", L"Story"}};
const Tr kSystemTabs[6] = {{L"Виправлення", L"Fixes"}, {L"Збереження", L"Saves"}, {L"Діагностика", L"Diagnostics"}, {L"Панель", L"Panel"}, {L"Мова", L"Language"}, {L"Про мод", L"About"}};
struct Group {
    Tr name;
    int first, count;
    const Tr* tabs;
};
constexpr int kSections = 8;
const Group kGroups[kSections] = {{{L"Головна", L"Home"}, kHome, 1, nullptr},
                                  {{L"Графіка", L"Graphics"}, kGfxScreen, 4, kGfxTabs},
                                  {{L"Керування", L"Controls"}, kCtlGeneral, 4, kCtlTabs},
                                  {{L"Гра і світ", L"Game and world"}, kWorldPlay, 5, kWorldTabs},
                                  {{L"Моди", L"Mods"}, kMods, 2, kModTabs},
                                  {{L"Мультиплеєр", L"Multiplayer"}, kNetLobby, 5, kNetTabs},
                                  {{L"Інструменти", L"Tools"}, kTools, 6, kToolTabs},
                                  {{L"Система", L"System"}, kSysFixes, 6, kSystemTabs}};
int SectionOf(int page) {
    for (int i = 0; i < kSections; ++i)
        if (page >= kGroups[i].first && page < kGroups[i].first + kGroups[i].count) return i;
    return 0;
}
bool CheatPage(int page) { return page >= kCheatPlayer && page <= kCheatThings; }

constexpr int Count(int bytes) { return bytes / (int)sizeof(Item); }
constexpr int kStoreMax = Count(sizeof(g_pageDisplay)) + Count(sizeof(g_pageGraphics)) + Count(sizeof(g_pageWorld)) +
                          Count(sizeof(g_pageGameplay)) + Count(sizeof(g_pageMapItems)) + Count(sizeof(g_pageInput)) +
                          Count(sizeof(g_pageFixes)) + Count(sizeof(g_pageSave)) + Count(sizeof(g_pageDiag)) +
                          Count(sizeof(g_pageCheats)) + kLayoutPages;
alignas(Item) unsigned char g_store[kStoreMax * sizeof(Item)];
alignas(Item) unsigned char g_studioStore[(sizeof(g_pagePhoto) / sizeof(Item) + 5) * sizeof(Item)];
bool g_pagesMerged = false;

void CopyItem(Item* to, const Item& from) {
    const unsigned char* a = (const unsigned char*)&from;
    unsigned char* b = (unsigned char*)to;
    for (unsigned k = 0; k < sizeof(Item); ++k) b[k] = a[k];
}

// Fills the pages of the panel from the arrays above, in the order of menu_layout.h.
void BuildLayout() {
    struct Source {
        const Item* items;
        int count;
    };
    const Source sources[10] = {{g_pageDisplay, Count(sizeof(g_pageDisplay))}, {g_pageGraphics, Count(sizeof(g_pageGraphics))},
                                {g_pageWorld, Count(sizeof(g_pageWorld))},     {g_pageGameplay, Count(sizeof(g_pageGameplay))},
                                {g_pageMapItems, Count(sizeof(g_pageMapItems))}, {g_pageInput, Count(sizeof(g_pageInput))},
                                {g_pageFixes, Count(sizeof(g_pageFixes))},     {g_pageSave, Count(sizeof(g_pageSave))},
                                {g_pageDiag, Count(sizeof(g_pageDiag))},       {g_pageCheats, Count(sizeof(g_pageCheats))}};
    const Item* reset = nullptr;
    for (const Source& src : sources)
        for (int i = 0; i < src.count && !reset; ++i)
            if (src.items[i].value == &g_resetPick) reset = &src.items[i];
    Item* out = (Item*)g_store;
    for (int p = 0; p < kLayoutPages; ++p) {
        Page& pg = g_pages[p];
        if (pg.about) continue;
        pg.items = out;
        pg.count = 0;
        for (const Place& place : kPlaces) {
            if (place.page != p) continue;
            const Item* found = nullptr;
            for (const Source& src : sources)
                for (int i = 0; i < src.count && !found; ++i)
                    if (src.items[i].value != &g_resetPick && !lstrcmpW(src.items[i].label.uk, place.label)) found = &src.items[i];
            if (!found) {
                Log("menu: a line of the layout names no setting (page %d)", p);
                continue;
            }
            CopyItem(out, *found);
            out->more = place.more != 0;
            out->brief = place.brief;
            out->group = {nullptr, nullptr};
            ++out;
            ++pg.count;
        }
        if (pg.count && reset && (p < kCheatPlayer || p > kCheatThings)) {  // "Restore defaults", in the "All" view
            CopyItem(out, *reset);
            out->more = true;
            out->brief = {L"Ця сторінка або всі налаштування", L"This page or every setting"};
            out->group = {nullptr, nullptr};
            ++out;
            ++pg.count;
        }
    }
}

// Rows whose module, once it was installed at the start, reads the value on every use: switching them off (the icons: to
// another set too) works at once, only switching them on from off waits for the restart.
bool LiveOnceInstalled(const Item& it) {
    return it.value == &g_cfg.waypoint || it.value == &g_cfg.waypointMinimap || it.value == &g_cfg.waypointBeacon ||
           it.value == &g_cfg.showMessageId || it.value == &g_cfg.glyphLog || it.value == &g_cfg.glyphTheme ||
           it.value == &g_cfg.generateMips;
}

// What every restart row started this run with. ui::Install merges the pages last of all modules, after LoadConfig clamped
// the values and the DPfix check overrode its own, so g_cfg holds what runs. Before, every restart row showed its amber tag
// all the time, so the colour said nothing; now it marks only a row whose value differs from what runs.
void SnapshotBoot() {
    for (Page& pg : g_pages) {
        if (pg.about || !pg.items) continue;
        for (int i = 0; i < pg.count; ++i) {
            Item& it = pg.items[i];
            if (it.restart && it.value) it.boot = LiveOnceInstalled(it) && *it.value ? kNoDefault : *it.value;  // installed: live
        }
    }
}

// The rows whose buffers are made again while the game runs (modules/live_buffers.cpp).
bool BufferRow(const Item& it) {
    return it.value == &g_cfg.renderScale || it.value == &g_cfg.scalePostBuffers || it.value == &g_cfg.shadowScale ||
           it.value == &g_cfg.shadowPrecision || it.value == &g_cfg.keepBlurLook;
}

// A change of the row needs a restart in this run: a restart row, unless its module is installed and reads it live.
bool RestartRow(const Item& it) { return it.restart && it.value && it.boot != kNoDefault && !(LiveBuffers() && BufferRow(it)) && !LiveOption(it.value); }
// The row's value differs from what runs: it waits for a restart.
bool Pending(const Item& it) { return RestartRow(it) && *it.value != it.boot; }

int PendingCount() {
    int n = 0;
    for (const Page& pg : g_pages) {
        if (pg.about || !pg.items) continue;
        for (int i = 0; i < pg.count; ++i)
            if (Pending(pg.items[i])) ++n;
    }
    return n;
}

void MergePages() {
    if (g_pagesMerged) return;
    g_pagesMerged = true;
    BuildLayout();
    {   // The photo mode's window: the photo rows cut into its sections at the rows that begin each, a "back" row at the end of every one
        static const wchar_t* const starts[kStudioPages] = {L"Вільна камера", L"Фільтр", L"Костюм", L"Поза Йорка (експериментально)", L"Персонаж (експериментально)"};
        const int total = (int)(sizeof(g_pagePhoto) / sizeof(Item));
        int section[sizeof(g_pagePhoto) / sizeof(Item)];
        int cur = 0;
        for (int i = 0; i < total; ++i) {
            for (int k = 0; k < kStudioPages; ++k)
                if (!lstrcmpW(g_pagePhoto[i].label.uk, starts[k])) cur = k;
            // the rows of York's own place and motions lie behind the character's in the list: they belong to "Motions"
            if (!lstrcmpW(g_pagePhoto[i].label.uk, L"Йорк: ліворуч / праворуч")) cur = 3;
            section[i] = cur;
        }
        Item* out = (Item*)g_studioStore;
        for (int k = 0; k < kStudioPages; ++k) {
            Page& pg = g_pages[kStudioFirst + k];
            pg.items = out;
            pg.count = 0;
            for (int i = 0; i <= total; ++i) {
                const Item* from = i < total && section[i] == k ? &g_pagePhoto[i] : nullptr;
                if (!from) continue;
                const unsigned char* a = (const unsigned char*)from;
                unsigned char* b = (unsigned char*)out;
                for (unsigned n = 0; n < sizeof(Item); ++n) b[n] = a[n];
                ++out;
                ++pg.count;
            }
        }
    }
    SnapshotBoot();
}

int g_page = 0;
int g_sel = 0;     // selected item of the page
int g_scroll = 0;  // first visible row
u8 g_prev[256];    // previous key states, for edge detection
bool g_dragging = false;
bool g_padHolding = false;  // this frame's change is a repeat of a held pad Left/Right: written to the ini once it is let go
volatile int g_wheel = 0;  // wheel steps since the last frame (taken from the game's wheel word)
int g_chipSel = 0;          // the highlighted button on a row of action buttons (the arrows move it, Enter presses it)
int g_chipRow = -1;         // the item that highlight belongs to
bool g_swallowEsc = false;  // the Esc that closed the menu is still held: the game must not see it as a new press
bool g_swallowRmb = false;  // the same for the right mouse button that held a peek at the photo (the game's aim)
// Hold to peek on the photo page: while the right mouse button or L3 is held, the panel fades away and the picture shows
// clean (the game still sees no input: the menu stays open). g_peekAmount is how far the panel has faded (0 shown, 1 gone).
bool g_peeking = false;
float g_peekAmount = 0.f;

// ---- the gamepad ([Menu] PadControl) ------------------------------------------------------------------------
// The menu reads pad 0 itself once per frame (ReadMenuPad, from the sources the game's read uses) while the game is shown a
// neutral pad, and menupad.h turns the data into the menu's buttons. While the menu is closed the joyGetPosEx hook watches
// for the open pair in what the game is about to get (PadForGame) and asks OnFrame to open it.
enum { kPadNone = 0, kPadFromDualSense = 1, kPadFromWinmm = 2, kPadFromXInput = 3 };
MenuPad g_pad;
bool g_padOn = false;             // this opening of the menu is driven by the pad too (PadControl when it opened)
bool g_padMode = false;           // the last input came from the pad: the hints name its buttons and the mouse cursor is hidden
unsigned g_padRepeat = 0;         // the part of this frame's pad presses that are repeats of a held button
unsigned g_padHeld = 0;           // the logical buttons held now (not those still held from the opening): L3 peeks while held
DWORD g_padGameButtons = 0;       // the buttons of the menu's last read, in the layout the game gets them
int g_padSource = kPadNone;       // where the menu's last read came from
volatile LONG g_padOpenWanted = 0;  // the hook saw the open pair while the menu was closed: OnFrame opens it
volatile LONG g_padSwallow = 0;     // pad buttons the game must not see until they are let go (they opened or closed the menu)
volatile DWORD g_padSeenAt = 0;     // GetTickCount of the game's last read that found a pad (the start card names the pair)
volatile LONG g_padSeenSource = kPadNone;  // and where it came from
bool ReadMenuPad(MenuPadRaw* raw, DWORD* gameButtons, int* source);  // with the hooks below
// The mouse: hover selects a row only when the mouse really moved, so a resting cursor does not take the selection back from
// the keys or the pad every frame (it did: the cursor rests in the middle of the window, over the list, when the menu opens).
float g_mouseX = 0, g_mouseY = 0;
bool g_mouseKnown = false;  // false: the next frame only learns where the cursor is
bool g_mouseMoved = false;  // it moved since the frame before

// ---- layout (1280x720 coordinates) -----------------------------------------------------------------------
// The menu covers the whole picture: sections at the top, their tabs under them, the list at the left, the description of the
// chosen setting on a card at the right, the keys at the bottom. The photo mode and the quest editor are a narrow panel at the
// right edge, so that the picture stays in sight.
constexpr float kWindowX = 856, kWindowW = 424;
constexpr int kShown = 11;  // rows of a list in sight
float ListX() { return SideWindow() ? 864.f : 40.f; }
float ListR() { return SideWindow() ? 1272.f : 776.f; }
float ListTop() { return SideWindow() ? 108.f : 168.f; }
float RowH() { return SideWindow() ? 40.f : 42.f; }
int RowPx() { return SideWindow() ? 16 : 17; }
constexpr float kCardX = 824, kCardW = 400, kCardBottom = 630;  // the description
int g_filter = 0;  // [Menu] ShowAll: 0 the basic rows, 1 every row, 2 the rows changed from their defaults
constexpr float kConfirmW = 560, kConfirmH = 210, kConfirmX = 360, kConfirmY = 255;  // the question
constexpr float kHelpX = 200, kHelpY = 96, kHelpW = 880, kHelpMost = 528;  // a whole description
float g_helpH = 528;  // the card is as tall as its text needs
using namespace theme;  // the colours: theme.h

bool Changed(const Item& it);
int g_rows[256];  // the items shown, in order
int g_rowCount = 0;

// The rows of the page: in the panel by the filter; the windows of the photo mode and the quest editor show everything.
void BuildRows() {
    Page& pg = g_pages[g_page];
    const int filter = SideWindow() || CheatPage(g_page) ? 1 : g_filter;
    g_rowCount = 0;
    if (pg.about || !pg.items) return;
    bool selShown = false;
    for (int i = 0; i < pg.count && g_rowCount < 256; ++i) {
        const Item& it = pg.items[i];
        const bool shown = filter == 1 || (filter == 0 ? !it.more : it.value == &g_resetPick ? g_rowCount > 0 : Changed(it));
        if (!shown) continue;
        g_rows[g_rowCount++] = i;
        if (i == g_sel) selShown = true;
    }
    if (!selShown) g_sel = g_rowCount ? g_rows[0] : 0;
}

// The chosen setting, or null on a page without one (no settings, or nothing passes the filter).
Item* Chosen() {
    Page& pg = g_pages[g_page];
    return pg.about || !g_rowCount || g_sel >= pg.count ? nullptr : &pg.items[g_sel];
}

// Row number of the chosen item.
int SelectedRow() {
    for (int r = 0; r < g_rowCount; ++r)
        if (g_rows[r] == g_sel) return r;
    return 0;
}

// The selection moved by `by` shown rows; `wrap` goes round at the ends.
void MoveSelection(int by, bool wrap) {
    if (!g_rowCount) return;
    int at = SelectedRow() + by;
    if (at < 0) at = wrap ? g_rowCount - 1 : 0;
    if (at >= g_rowCount) at = wrap ? 0 : g_rowCount - 1;
    g_sel = g_rows[at];
}

int MaxScroll() { return g_rowCount > kShown ? g_rowCount - kShown : 0; }
void ScrollBy(int rows) {
    g_scroll += rows;
    if (g_scroll > MaxScroll()) g_scroll = MaxScroll();
    if (g_scroll < 0) g_scroll = 0;
}
void KeepSelectionVisible() {
    const int r = SelectedRow();
    if (r < g_scroll) g_scroll = r;
    if (r >= g_scroll + kShown) g_scroll = r - kShown + 1;
    ScrollBy(0);
}

// --- input -------------------------------------------------------------------------------------------
bool Down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

// True once per key press.
bool Pressed(int vk) {
    bool now = Down(vk);
    bool was = g_prev[vk] != 0;
    return now && !was;
}

const int kMenuKeys[] = {VK_F10, VK_ESCAPE, VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_SPACE, VK_TAB,
                         VK_PRIOR, VK_NEXT, VK_LBUTTON, VK_RBUTTON, VK_BACK, 'Y', 'N', 'R', VK_F9, VK_F1,
                         'V', 'Q', 'E', 'F', 'P', 'Z', VK_DELETE, VK_F3};  // every key given to Pressed() must be here, or a held one counts every frame

void RememberKeys() {
    for (int vk : kMenuKeys) g_prev[vk] = Down(vk) ? 1 : 0;
    for (int d = 0; d < 10; ++d) {
        g_prev[0x30 + d] = Down(0x30 + d) ? 1 : 0;
        g_prev[VK_NUMPAD0 + d] = Down(VK_NUMPAD0 + d) ? 1 : 0;
    }
}

// A key of the menu or a mouse button went down this frame (the hints go back to the keys).
bool AnyKeyPressed() {
    for (int vk : kMenuKeys)
        if (Pressed(vk)) return true;
    for (int d = 0; d < 10; ++d)
        if (Pressed(0x30 + d) || Pressed(VK_NUMPAD0 + d)) return true;
    return false;
}

// ---- Quiet motion ([Menu] Animations) -----------------------------------------------------------------------------
// One clock for the whole menu: MotionFrame reads QueryPerformanceCounter once per drawn frame, so every animation runs in
// seconds and looks the same at 30 fps pacing, at 60 fps or with the physics above 120. Nothing here changes the layout or
// the hit tests: the fade moves and fades what is drawn (SetOverlayFade), the glides only say where a highlight is drawn.
long long g_motionFreq = 0;   // ticks per second
long long g_motionNow = 0;    // the tick of this drawn frame
float g_motionDt = 0.f;       // seconds since the drawn frame before, at most 0.1
unsigned g_motionFrame = 16;  // counts drawn frames; jumps by two at every opening, so nothing glides from where it was at the closing
long long g_openedAt = 0;     // the tick the menu opened at: the fade-in runs from it (closing stays instant)
float g_openAlpha = 1.f;   // this frame's fade-in (and peek)
Item* g_flipItem = nullptr;   // the switch flipped last and when: its knob slides over
long long g_flipAt = 0;
constexpr float kFadeSeconds = 0.14f;  // the switch's time is ui.h's kSwitchSeconds

void MotionFrame() {
    LARGE_INTEGER q;
    if (!g_motionFreq) {
        QueryPerformanceFrequency(&q);
        g_motionFreq = q.QuadPart > 0 ? q.QuadPart : 1;
    }
    QueryPerformanceCounter(&q);
    const long long prev = g_motionNow;
    g_motionNow = q.QuadPart;
    const float dt = prev ? (float)((double)(g_motionNow - prev) / (double)g_motionFreq) : 0.f;
    g_motionDt = dt < 0.f ? 0.f : dt > 0.1f ? 0.1f : dt;
    ++g_motionFrame;
}
}  // namespace

bool MotionOn() { return g_cfg.menuAnimations != 0; }

long long MotionStamp() {
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    return q.QuadPart;
}

float MotionProgress(long long from, float seconds) {
    if (!MotionOn() || !g_motionFreq || seconds <= 0.f) return 1.f;
    const float t = (float)((double)(g_motionNow - from) / (double)g_motionFreq) / seconds;
    if (t <= 0.f) return 0.f;
    if (t >= 1.f) return 1.f;
    const float u = 1.f - t;
    return 1.f - u * u * u;  // ease-out cubic: quick at first, settling softly
}

namespace {

void Save(const Item& it) {
    if (!it.key) return;  // not stored (a test)
    wchar_t value[16];
    wsprintfW(value, L"%d", *it.value);
    WritePrivateProfileStringW(it.section, it.key, value, g_paths.iniFile);
}

Item* g_unsaved = nullptr;  // a slider dragged (or a value held on the pad) right now: written to the ini and the log once, when it ends

void FlushUnsaved() {
    if (!g_unsaved) return;
    Item& it = *g_unsaved;
    g_unsaved = nullptr;
    Save(it);
    Log("menu: %S = %d", it.key, *it.value);
}

// ---- Ctrl+Z: the changes made since the game was started, newest last. Those of one frame (a quality preset, "restore defaults")
// are one step; a drag or a held direction is one too.
struct Undo {
    Item* item;
    int was;
    unsigned frame;
};
Undo g_undo[256];
int g_undoCount = 0;
bool g_undoing = false;

void UndoNote(Item& it) {
    if (g_undoing || !it.key || g_unsaved == &it) return;
    if (g_undoCount == 256) {
        for (int i = 128; i < 256; ++i) g_undo[i - 128] = g_undo[i];
        g_undoCount = 128;
    }
    g_undo[g_undoCount++] = {&it, *it.value, g_motionFrame};
}

void SetValue(Item& it, int v) {
    if (v < it.lo) v = it.lo;
    if (v > it.hi) v = it.hi;
    if (v == *it.value) return;
    UndoNote(it);
    *it.value = v;
    if (it.kind == kBool) {  // its knob slides over (DrawItemRow)
        g_flipItem = &it;
        g_flipAt = MotionStamp();
    }
    if (g_unsaved && g_unsaved != &it) FlushUnsaved();
    // Every step of a drag, or every repeat of a held pad direction (about 11 a second), rewrote the whole ini file on the
    // game thread and logged a line.
    if ((g_dragging || g_padHolding) && it.key) {
        g_unsaved = &it;
    } else {
        if (g_unsaved == &it) g_unsaved = nullptr;  // written now: the flush would only write and log the same value again
        Save(it);
        if (it.key) Log("menu: %S = %d", it.key, v);
    }
    if (it.apply) it.apply();
}

void UndoLast() {
    FlushUnsaved();
    if (!g_undoCount) {
        ShowNotice(L"Нема чого скасовувати", L"Nothing to undo", L"Від запуску гри нічого не змінено.", L"Nothing was changed since the game started.", 3);
        return;
    }
    const unsigned frame = g_undo[g_undoCount - 1].frame;
    int n = 0;
    Item* last = nullptr;
    g_undoing = true;
    while (g_undoCount && g_undo[g_undoCount - 1].frame == frame) {
        const Undo u = g_undo[--g_undoCount];
        SetValue(*u.item, u.was);
        last = u.item;
        ++n;
    }
    g_undoing = false;
    wchar_t text[160];
    if (n == 1) lstrcpynW(text, Loc(Tx(last->label)), 160);
    else wsprintfW(text, g_cfg.language == 1 ? L"Settings put back: %d" : L"Повернено налаштувань: %d", n);
    ShowNotice(L"Скасовано", L"Undone", text, text, 3);
}

int g_confirm = 0;  // 0 nothing, 1 asking about this page, 2 asking about everything, 3 asking to restart the game
constexpr int kConfirmRestart = 3;
// The button of the question Enter / A presses, moved with ← → (keys or pad) or the mouse: 0 yes, 1 no. From the sofa a
// pad has no other way to see which answer it is about to give, so the focused one carries a ring (DrawConfirm).
int g_confirmFocus = 0;

// Every question starts here. Wiping ALL settings and restarting the game are the answers that cannot be taken back (the
// restart loses the unsaved progress), so they start on "no": an A pressed once more out of habit or a double tap (A or X
// has just pressed the chip that asks) keeps the player's values and the game. Y, a click or ← then A still say yes.
void AskConfirm(int what) {
    g_confirm = what;
    g_confirmFocus = (what == 2 || what == kConfirmRestart) ? 1 : 0;
}

// The two answers of the question, side by side under its text: 0 yes, 1 no (the hit boxes and the drawing share these).
constexpr float kConfirmBtnW = 244, kConfirmBtnH = 44, kConfirmBtnTop = 142;
float ConfirmButtonX(int i) { return kConfirmX + 28 + (float)i * 260; }
bool OverConfirmButton(int i, float mx, float my) {
    const float x = ConfirmButtonX(i), y = kConfirmY + kConfirmBtnTop;
    return mx >= x && mx <= x + kConfirmBtnW && my >= y && my <= y + kConfirmBtnH;
}

// The card with the selected row's whole description (F1, R3, a click on the description box): about 15 Ukrainian hints are
// longer than the box's six lines and lost their ending. It is modal like the question: the list under it does not move.
bool g_helpOpen = false;
int g_helpScroll = 0;  // its first visible line
int g_helpMax = 0;     // the largest first line, from the last frame it was drawn
int g_helpPage = 1;    // lines that PgUp / PgDn (LT / RT) move it

void PinToggle(const Item& it);
bool Pinned(const Item& it);

void OpenHelp() {
    g_helpOpen = true;
    g_helpScroll = 0;
    g_helpMax = 0;  // until it is drawn once nothing scrolls
}

// Called by the chips: only asks. The work is done by PerformReset after the player confirms.
void ResetPageDefaults() {
    int pick = g_resetPick;
    g_resetPick = 0;
    if (pick == 1 || pick == 2) AskConfirm(pick);
}

int RestorePage(Page& pg, const wchar_t* tmp) {
    int restored = 0;
    if (pg.about || !pg.items) return 0;
    for (int i = 0; i < pg.count; ++i) {
        Item& it = pg.items[i];
        if (!it.key || !it.section || !it.value) continue;
        int v = (int)GetPrivateProfileIntW(it.section, it.key, kNoDefault, tmp);
        if (v == kNoDefault) continue;  // not in the default ini
        SetValue(it, v);
        ++restored;
    }
    return restored;
}

// Writes the default ini (as the DLL writes a new one, OutputWidth set to the monitor) to UltimateFix\defaults.tmp, so the
// defaults can be read with the same GetPrivateProfileIntW as the real ini. The caller deletes the file. False: not written.
bool WriteDefaultsFile(wchar_t* tmp) {
    lstrcpyW(tmp, g_paths.dataDir);
    lstrcatW(tmp, L"defaults.tmp");
    HANDLE h = CreateFileW(tmp, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    unsigned long length = 0;
    const char* text = DefaultIniText(&length);
    DWORD written;
    WriteFile(h, text, length, &written, nullptr);
    CloseHandle(h);
    return true;
}

void PerformReset(int scope) {
    wchar_t tmp[MAX_PATH];
    if (!WriteDefaultsFile(tmp)) return;
    int restored = 0;
    if (scope == 2) {
        for (Page& pg : g_pages) restored += RestorePage(pg, tmp);
    } else {
        restored = RestorePage(g_pages[g_page], tmp);
    }
    DeleteFileW(tmp);
    Log("menu: defaults restored (%s, %d settings)", scope == 2 ? "everything" : "this page", restored);
}

// ---- "Restart the game": shown in the sidebar while settings wait for a restart (R, X / Square or a click), asked first.
void AskRestart() {
    if (PendingCount() > 0 || ModsChanged()) AskConfirm(kConfirmRestart);
}

// The restart ends the process at once (TerminateProcess, as after an update): never while the game writes dp.sav, which
// CREATE_ALWAYS has emptied by then, and never while an update writes its files.
void PerformRestart() {
    FlushUnsaved();  // every other change is in the ini already
    if (SaveWriteInFlight()) {
        Log("menu: restart refused: the game is writing its save right now");
        ShowNotice(L"Зачекайте", L"Wait a moment", L"Гра саме записує збереження. Спробуйте ще раз за мить.",
                   L"The game is writing its save right now. Try again in a moment.", 4, kNoticeWarning);
        return;
    }
    if (UpdateState() == 2) {
        Log("menu: restart refused: an update is being installed");
        ShowNotice(L"Зачекайте", L"Wait a moment", L"Встановлюється оновлення: після нього гра перезапуститься сама.",
                   L"An update is being installed: the game restarts by itself after it.", 4, kNoticeWarning);
        return;
    }
    Log("menu: restart from the menu (%d settings waited for it)", PendingCount());
    RestartGameNow();
}

// ---- What was changed: every setting with an ini key learns its default once, from the same defaults.tmp as Restore
// defaults (so the marks, the Backspace reset and the full reset always agree, migrated keys included). A row whose value
// differs gets a grey dot after its label, a slider a tick at the default, a preset row a line under the default button,
// and Backspace on the selected row puts that one setting back.
bool Changed(const Item& it) { return it.def != kNoDefault && it.value && *it.value != it.def; }

void LoadDefaults() {
    static bool loaded = false;
    if (loaded) return;
    loaded = true;
    wchar_t tmp[MAX_PATH];
    if (!WriteDefaultsFile(tmp)) {
        Log("menu: defaults.tmp could not be written: no default marks, Backspace does nothing");
        return;
    }
    int known = 0, changed = 0;
    for (Page& pg : g_pages) {
        if (pg.about || !pg.items) continue;
        for (int i = 0; i < pg.count; ++i) {
            Item& it = pg.items[i];
            if (!it.key || !it.section || !it.value) continue;  // not stored: a test, a button that does something once
            int v = (int)GetPrivateProfileIntW(it.section, it.key, kNoDefault, tmp);
            if (v == kNoDefault) continue;  // not in the default ini
            // SetValue keeps a value inside the row's range, so a default outside it could never be reached by Backspace
            if (v < it.lo) v = it.lo;
            if (v > it.hi) v = it.hi;
            it.def = v;
            ++known;
            if (Changed(it)) ++changed;
        }
    }
    DeleteFileW(tmp);
    Log("menu: defaults known for %d settings, %d changed (grey dot; Backspace restores one)", known, changed);
}

bool Contains(const wchar_t* text, const wchar_t* part) {
    for (; text && *text; ++text) {
        int i = 0;
        while (part[i] && text[i] == part[i]) ++i;
        if (!part[i]) return true;
    }
    return false;
}

// A value of a row as the row shows its values: "Off", the name, the formatted value or the number.
void FormatValue(const Item& it, int v, wchar_t* out) {
    const bool en = g_cfg.language == 1;
    if (it.kind == kBool) {
        lstrcpyW(out, v ? (en ? L"On" : L"Увімкнено") : (en ? L"Off" : L"Вимкнено"));
        return;
    }
    if (it.names && v >= it.lo && v <= it.hi) {
        lstrcpyW(out, Tx(it.names[v - it.lo]));
        return;
    }
    if (it.format) {
        it.format(v, out);
        return;
    }
    for (int i = 0; i < it.presetCount; ++i)
        if (it.presets[i] == v) {
            lstrcpyW(out, Tx(it.presetNames[i]));
            return;
        }
    wsprintfW(out, Contains(it.label.uk, L", %") ? L"%d %%" : L"%d", v);
}

void Change(Item& it, int direction) {
    if (it.kind == kBool) {
        SetValue(it, *it.value ? 0 : 1);
        return;
    }
    int v = *it.value + direction * it.step;
    if (direction > 0 && v > it.hi && *it.value < it.hi) v = it.hi;  // do not skip the last value
    if (direction < 0 && v < it.lo && *it.value > it.lo) v = it.lo;
    // an enumeration wraps around, a number stops at its ends
    if (it.names && v > it.hi) v = it.lo;
    else if (it.names && v < it.lo) v = it.hi;
    SetValue(it, v);
}

bool g_editing = false;
bool g_pageFresh = false;  // the page was opened in this frame: a page of its own puts its focus where it starts
int CurrentPreset();

// ---- choosing from a list: the list of settings steps aside and the choices stand in a panel at the right
bool g_choosing = false;
int g_chooseSel = 0, g_chooseScroll = 0;
constexpr int kChooseShown = 10;
constexpr float kChooseX = 832, kChooseR = 1240, kChooseTop = 184, kChooseRow = 44;

void SelectPage(int page);
void MsOpen() {
    g_msDo[0] = 0;
    g_studio = false;
    g_editor = true;
    g_pageMsMission[0].hi = MissionFilesRefresh();  // quest files of the mods come after the nine slots
    if (g_msSlot > g_pageMsMission[0].hi) g_msSlot = 1;
    MissionLoad(g_msSlot);
    SelectPage(kMainPages);
}
bool g_studioFromTools = false;  // opened from the menu (Esc goes back there), not by its key
void StudioOpen() { g_studioDo[0] = 0; g_editor = false; g_studio = true; g_studioFromTools = true; SelectPage(kStudioFirst); }
void StudioBack() { g_studioDo[1] = 0; g_studio = false; SelectPage(kTools); }
void MsBack() { g_msDo[1] = 0; g_editor = false; SelectPage(kTools); }

void SelectPage(int page) {
    NetPageLeave();  // a field that is being typed into
    if (SideWindow()) g_page = PageLo() + (((page - PageLo()) % PageN()) + PageN()) % PageN();
    else g_page = page < 0 || page >= kMainPages ? kHome : page;
    g_sel = 0;
    g_pageFresh = true;
    g_chipRow = -1;  // the highlight of an action row does not carry over to row 0 of this page
    g_scroll = 0;
    g_editing = false;
    g_choosing = false;
    g_confirm = 0;
    g_helpOpen = false;
    FlushUnsaved();  // a value held on the pad when RB / LB left its page
    BuildRows();
}

// The next or previous section (a page of its own window in the photo mode and the quest editor).
void StepSection(int by) {
    if (SideWindow()) SelectPage(g_page + by);
    else SelectPage(kGroups[(SectionOf(g_page) + by + kSections) % kSections].first);
}

// The next or previous tab of the section.
void StepTab(int by) {
    if (SideWindow()) {
        SelectPage(g_page + by);
        return;
    }
    const Group& g = kGroups[SectionOf(g_page)];
    if (g.count > 1) SelectPage(g.first + (g_page - g.first + by + g.count) % g.count);
}

// Esc / B: from a window back to the menu, from the menu to the game.
void Back() {
    if (g_editor) {
        MsBack();
    } else if (g_studio) {  // leaving the window leaves the photo mode: the camera must not stay behind
        PhotoModeLeave();
        if (g_studioFromTools) StudioBack();
        else {  // opened by its key or from the start card: the next opening of the menu starts on its first page
            g_open = false;
            g_studio = false;
            SelectPage(kHome);
        }
    } else {
        g_open = false;
    }
}

// Opens the page of a setting with that row chosen.
void OpenSetting(int page, int item) {
    if (g_filter == 2 || (g_filter == 0 && g_pages[page].items[item].more)) g_filter = 1;  // it must be in sight; not written to the ini
    SelectPage(page);
    g_sel = item;
    BuildRows();
    KeepSelectionVisible();
}

// Mouse position in the game's 1280x720 picture; false if the picture is not under the cursor.
bool MousePosition(float* x, float* y) {
    HWND w = GameWindowHandle();
    POINT p;
    if (!w || !GetCursorPos(&p) || !ScreenToClient(w, &p)) return false;
    // The display module keeps g_fit current on every frame: the 16:9 rectangle while it scales the picture into the
    // borderless window itself, otherwise the whole client area, over which the plain Present stretches it.
    FitRect f = g_fit;
    if (f.w <= 0 || f.h <= 0) return false;
    *x = (float)(p.x - f.x) * 1280.f / (float)f.w;
    *y = (float)(p.y - f.y) * 720.f / (float)f.h;
    return true;
}

// ---- names, values and the controls of a row ----------------------------------------------------------------------
// The preset equal to the value, -1 = a value of one's own.
int PresetIndex(const Item& it) {
    for (int i = 0; i < it.presetCount; ++i)
        if (it.presets[i] == *it.value) return i;
    return -1;
}

// A row that does something once (a quality preset, money, the hour, the weather, Apply ...): its value is put back to 0 at
// once, so it is none of the presets. The arrows only move the highlight on such a row, Enter does it.
bool IsActionRow(const Item& it) { return it.presets && !it.key && !it.format && PresetIndex(it) < 0; }
bool TextOnly(const Item& it) { return it.kind == kInt && !it.names && !it.presets && it.hi <= it.lo; }
// A choice of things and not an amount: by names, by ready values, or numbers that stand for something with a name.
bool Listed(const Item& it) {
    return it.names || it.presets || it.format == FormatFilter || it.format == FormatFilterForMenu || it.format == FormatDoll || it.format == FormatItem ||
           it.format == FormatSuit;
}
bool HasBar(const Item& it) {
    return it.kind == kInt && !SideWindow() && !TextOnly(it) && (!Listed(it) || it.format == FormatScale);
}
int ChoiceCount(const Item& it) {
    if (it.presets) return it.presetCount + (it.format && it.key ? 1 : 0);  // and a value of one's own
    return (it.hi - it.lo) / it.step + 1;
}
int ChoiceValue(const Item& it, int i) { return it.presets ? it.presets[i] : it.lo + i * it.step; }
bool OwnChoice(const Item& it, int i) { return it.presets && i >= it.presetCount; }
// Enter opens the panel of choices; two or three are stepped through in the row, and in the side windows the arrows do it.
bool OpensChoices(const Item& it) { return !SideWindow() && it.kind == kInt && Listed(it) && !IsActionRow(it) && !TextOnly(it) && ChoiceCount(it) > 3; }

// The name as a row shows it: without the unit, which stands by the value, and without a closing remark in brackets longer
// than a key's name; the whole name is on the card of F1.
const wchar_t* RowName(const Item& it, wchar_t* out) {
    lstrcpynW(out, Loc(Tx(it.label)), 120);
    for (int pass = 0; pass < 2; ++pass) {
        int n = lstrlenW(out);
        for (int i = 0; i + 2 < n; ++i)
            if (out[i] == L',' && out[i + 1] == L' ' && out[i + 2] == L'%') out[i] = 0, n = i;
        if (n > 6 && out[n - 1] == L')') {
            int k = n - 1;
            while (k > 0 && out[k] != L'(') --k;
            if (k > 2 && n - k > 5 && out[k - 1] == L' ') out[k - 1] = 0;
        }
    }
    return out;
}
bool Experimental(const Item& it) { return g_page == kWorldExperimental || g_page == kWorldCar || Contains(it.label.en, L"experiment"); }

// A value in few words: the name of a ready value (2x), else as FormatValue writes it.
void ShortValue(const Item& it, int v, wchar_t* out) {
    for (int i = 0; it.presets && i < it.presetCount; ++i)
        if (it.presets[i] == v) {
            lstrcpynW(out, Loc(Tx(it.presetNames[i])), 64);
            return;
        }
    FormatValue(it, v, out);
}

// The value a row shows; an action row shows the highlighted action, the quality row the preset the settings are now.
void RowValue(const Item& it, bool sel, wchar_t* out) {
    if (IsActionRow(it)) {
        out[0] = 0;
        if (it.value == &g_qualityPick && !sel) {
            const int now = CurrentPreset();
            lstrcpyW(out, now < 3 ? Tx(it.presetNames[now]) : g_cfg.language == 1 ? L"Own" : L"Власна");
        } else if (sel && it.presetCount > 1) {
            const int i = g_chipSel < 0 ? 0 : g_chipSel >= it.presetCount ? it.presetCount - 1 : g_chipSel;
            lstrcpynW(out, Tx(it.presetNames[i]), 40);
            if (it.value == &g_qualityPick && i == SuggestedPreset()) lstrcatW(out, g_cfg.language == 1 ? L", suggested" : L", радимо");
        }
        return;
    }
    ShortValue(it, *it.value, out);
}

// Where the control of a row lies across it.
struct Control {
    wchar_t text[80];
    float x, right;       // the value's box; the text is in its middle when the row has arrows, else at its right end
    float left;           // where the whole control begins: the name stops before it
    float back, next;     // the arrows' zones, `arrow` wide
    float bar;            // the slider, kBarW wide
    float arrow;
    bool arrows, hasBar;
};
constexpr float kBarW = 130;
void ControlOf(const Item& it, bool sel, Control* c) {
    const bool side = SideWindow();
    const float right = ListR() - 16;
    c->arrow = side ? 30.f : 44.f;
    c->arrows = c->hasBar = false;
    c->back = c->next = c->bar = 0;
    RowValue(it, sel, c->text);
    float w = c->text[0] ? TextWidth(c->text, RowPx(), kSemibold) : 0.f;
    c->right = right;
    if (it.kind == kBool) {
        c->right = right - kSwitchW - (side ? 10.f : 14.f);
        if (side) w = 0;
    } else if (IsActionRow(it) && (it.presetCount == 1 || !sel)) {
        if (!c->text[0]) w = 20;
    } else if (TextOnly(it)) {
        const float most = side ? 250.f : 420.f;
        if (w > most) w = most;
    } else {
        c->hasBar = HasBar(it);
        c->arrows = sel;
        const float least = side ? 0.f : !sel ? (c->hasBar ? 64.f : 0.f) : c->hasBar ? 64.f : 150.f;
        const float most = side ? 190.f : 420.f;
        if (w < least) w = least;
        if (w > most) w = most;
        if (sel) c->right = c->next = right + (side ? 10.f : 14.f) - c->arrow;
    }
    c->x = c->left = c->right - w;
    if (c->arrows) c->left = c->back = c->x - c->arrow;
    if (c->hasBar) c->left = c->bar = c->left - 18 - kBarW;
}

int ValueAt(const Item& it, float mx, float x, float w) {  // the value for a mouse x on a slider
    float t = (mx - x) / w;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    const int steps = (it.hi - it.lo) / it.step;
    return it.lo + (int)(t * (float)steps + 0.5f) * it.step;
}

// One step of a row's value with the arrows.
void StepValue(Item& it, int dir, int scale) {
    if (TextOnly(it)) return;
    if (IsActionRow(it)) {  // only the highlight moves: a stray arrow must not apply a preset or spend money
        g_chipSel += dir;
        if (g_chipSel < 0) g_chipSel = 0;
        if (g_chipSel >= it.presetCount) g_chipSel = it.presetCount - 1;
    } else if (it.presets) {
        int i = PresetIndex(it);
        if (i < 0) {  // a value of one's own: the nearest ready one in that direction
            i = dir > 0 ? it.presetCount : -1;
            for (int k = 0; k < it.presetCount; ++k) {
                if (dir > 0 && it.presets[k] > *it.value && k < i) i = k;
                if (dir < 0 && it.presets[k] < *it.value && k > i) i = k;
            }
        } else {
            i += dir;
        }
        if (i >= 0 && i < it.presetCount) SetValue(it, it.presets[i]);
    } else {
        Change(it, dir * scale);
    }
}

// The description of a row. A setting without one (the photo sliders, three filter sliders) gets one made from what the row
// knows, so its box is not empty: its range or choices, the default and, for a row without a restart note, that it applies at
// once. `out` holds at least 512 characters. Null for a row of buttons without a text: there is nothing to say about it.
const wchar_t* HintText(const Item& it, wchar_t* out) {
    const wchar_t* h = Tx(it.hint);
    if (h && *h) return h;
    if (!it.value || IsActionRow(it)) return nullptr;
    const bool en = g_cfg.language == 1;
    wchar_t a[64], b[64];
    out[0] = 0;
    if (it.kind == kBool) {
        lstrcpyW(out, en ? L"A switch: on or off." : L"Перемикач: увімкнено або вимкнено.");
    } else if (it.names || it.presets) {
        lstrcpyW(out, en ? L"Choices: " : L"Варіанти: ");
        const int n = it.names ? it.hi - it.lo + 1 : it.presetCount;
        for (int i = 0; i < n; ++i) {
            const wchar_t* name = it.names ? Tx(it.names[i]) : Tx(it.presetNames[i]);
            if (lstrlenW(out) + lstrlenW(name) + 4 > 300) break;  // the rest of the sentence still fits the 512
            if (i) lstrcatW(out, L", ");
            lstrcatW(out, name);
        }
        lstrcatW(out, L".");
    } else {
        FormatValue(it, it.lo, a);
        FormatValue(it, it.hi, b);
        wsprintfW(out, en ? L"From %s to %s" : L"Від %s до %s", a, b);
        // a formatted value (tenths, stops, a scale) would read its step as a raw number
        if (!it.format && it.step > 1) wsprintfW(out + lstrlenW(out), en ? L", in steps of %d" : L", крок %d", it.step);
        lstrcatW(out, L".");
    }
    if (it.def != kNoDefault && !Changed(it)) {  // a changed row names its default on the line under the text already
        FormatValue(it, it.def, a);
        wsprintfW(out + lstrlenW(out), en ? L" Default: %s." : L" Типово: %s.", a);
    }
    if (!RestartRow(it)) {  // a restart row has its own note under the text
        if (it.key) lstrcatW(out, en ? L" Applies at once." : L" Діє одразу.");
        else lstrcatW(out, en ? L" Applies at once, until the game is closed (not saved)." : L" Діє одразу, до виходу з гри (не зберігається).");
    }
    return out;
}

// --- typing a number ----------------------------------------------------------------------------------------
wchar_t g_editText[12];
int g_editLen = 0;

// On the pad there are no digits: the box starts with the value and Up/Down (or Left/Right) step it. Such a value is taken
// as it is (no "a number below 1280 is a height"), and it may be negative, which the typed digits cannot be.
bool g_editPad = false;
int g_editValue = 0;

void BeginEdit() {
    g_editing = true;
    g_editPad = false;
    g_editLen = 0;
    g_editText[0] = 0;
}

void ShowPadEditValue() {
    wsprintfW(g_editText, L"%d", g_editValue);
    g_editLen = lstrlenW(g_editText);
}

void BeginPadEdit(const Item& it) {
    BeginEdit();
    g_editPad = true;
    g_editValue = *it.value;
    ShowPadEditValue();
}

// Up/Right one step more, Down/Left one less; a held direction speeds up as a slider does.
void PadEditStep(const Item& it, unsigned pad) {
    const unsigned bit = (pad & kPadUp) ? kPadUp : (pad & kPadDown) ? kPadDown : (pad & kPadRight) ? kPadRight : kPadLeft;
    const int dir = (bit == kPadUp || bit == kPadRight) ? +1 : -1;
    int v = g_editPad ? g_editValue : *it.value;
    if (!g_editPad && g_editLen) {  // digits typed first: step from them
        v = 0;
        for (int i = 0; i < g_editLen; ++i) v = v * 10 + (g_editText[i] - L'0');
    }
    v += dir * it.step * MenuPadStepScale(MenuPadRepeats(g_pad, bit));
    if (v < it.lo) v = it.lo;
    if (v > it.hi) v = it.hi;
    g_editPad = true;
    g_editValue = v;
    ShowPadEditValue();
}

void ConfirmEdit(Item& it) {
    g_editing = false;
    if (g_editPad) {
        g_editPad = false;
        SetValue(it, g_editValue);
        return;
    }
    if (g_editLen == 0) return;
    int n = 0;
    for (int i = 0; i < g_editLen; ++i) n = n * 10 + (g_editText[i] - L'0');
    if (it.resolution && n > 0 && n < 1280) n = (n * 16 + 4) / 9;  // a height: 1080 -> 1920
    SetValue(it, n);
}

void HandleEditKeys(Item& it) {
    if (Pressed(VK_ESCAPE)) { g_editing = false; return; }
    if (Pressed(VK_RETURN)) { ConfirmEdit(it); return; }
    if (Pressed(VK_BACK) && g_editLen > 0) {
        if (g_editPad) {  // the stepped value becomes typed digits (or nothing, if it was negative)
            g_editPad = false;
            if (g_editValue < 0) g_editLen = 1;
        }
        g_editText[--g_editLen] = 0;
    }
    for (int d = 0; d < 10; ++d)
        if (Pressed(0x30 + d) || Pressed(VK_NUMPAD0 + d)) {
            if (g_editPad) {  // a digit after the pad's steps starts a typed number
                g_editPad = false;
                g_editLen = 0;
                g_editText[0] = 0;
            }
            if (g_editLen >= 6) continue;
            g_editText[g_editLen++] = (wchar_t)(L'0' + d);
            g_editText[g_editLen] = 0;
        }
}

bool g_dragScroll = false;
float g_cardH = 0;  // the height of the description's card as drawn last, for a click on it

// Places drawn this frame outside the page itself that take a click: sections, tabs, the filter, the hints.
struct Hot {
    float x, y, w, h;
    int action, arg;
};
enum { kActPage, kActFilter, kActSearch, kActRestart, kActBack, kActDefault, kActNextTab, kActAccept, kActCompare, kActDetails, kActShot, kActHide, kActPin };
Hot g_hot[40];
int g_hotCount = 0;
void HotAdd(float x, float y, float w, float h, int action, int arg = 0) {
    if (g_hotCount < 40) g_hot[g_hotCount++] = {x, y, w, h, action, arg};
}
int HotAt(float mx, float my) {
    for (int i = 0; i < g_hotCount; ++i)
        if (mx >= g_hot[i].x && mx < g_hot[i].x + g_hot[i].w && my >= g_hot[i].y && my < g_hot[i].y + g_hot[i].h) return i;
    return -1;
}

// ---- search ---------------------------------------------------------------------------------------------------
// Typed with the keyboard of the game's window, or picked letter by letter with the pad; a result is a setting of the panel's
// pages by its name or its short line.
struct Found {
    short page, item;  // item -1: the page itself; page -1: a window of its own (item 0 the photo mode, 1 the quest editor)
};
const Tr kWindows[2] = {{L"Фоторежим", L"Photo mode"}, {L"Редактор квестів", L"Quest editor"}};
bool g_searching = false;
wchar_t g_query[40];
int g_queryLen = 0, g_foundCount = 0, g_foundSel = 0, g_foundScroll = 0;
Found g_found[160];
constexpr int kFoundShown = 9;
constexpr float kFoundX = 224, kFoundR = 1056, kFoundTop = 186, kFoundH = 50;
// the pad's letters: four in a row beside the results
bool g_onLetters = false;
int g_letter = 0;
constexpr int kLetterColumns = 4;
constexpr float kLetterX = 1072, kLetterSize = 44;
const wchar_t* Letters() {
    return g_cfg.language == 1 ? L"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789" : L"АБВГҐДЕЄЖЗИІЇЙКЛМНОПРСТУФХЦЧШЩЬЮЯ' 3";
}

bool Holds(const wchar_t* text, const wchar_t* lowerQuery) {
    if (!text) return false;
    wchar_t lower[200];
    lstrcpynW(lower, text, 200);
    CharLowerW(lower);
    return Contains(lower, lowerQuery);
}

void Search() {
    g_foundCount = g_foundSel = g_foundScroll = 0;
    if (!g_queryLen) {  // nothing typed: everything that was changed, on every page
        for (int p = 0; p < kMainPages; ++p)
            for (int i = 0; !g_pages[p].about && i < g_pages[p].count && g_foundCount < 160; ++i)
                if (g_pages[p].items[i].key && Changed(g_pages[p].items[i])) g_found[g_foundCount++] = {(short)p, (short)i};
        return;
    }
    wchar_t q[40];
    lstrcpynW(q, g_query, 40);
    CharLowerW(q);
    for (int i = 0; i < 2; ++i)
        if (Holds(kWindows[i].uk, q) || Holds(kWindows[i].en, q)) g_found[g_foundCount++] = {-1, (short)i};
    for (const Group& g : kGroups)
        for (int i = 0; i < g.count; ++i) {
            const Tr& name = g.tabs ? g.tabs[i] : g.name;
            if (Holds(name.uk, q) || Holds(name.en, q) || (!i && (Holds(g.name.uk, q) || Holds(g.name.en, q)))) g_found[g_foundCount++] = {(short)(g.first + i), -1};
        }
    for (int p = 0; p < kMainPages; ++p) {
        const Page& pg = g_pages[p];
        if (pg.about || !pg.items) continue;
        for (int i = 0; i < pg.count && g_foundCount < 160; ++i) {
            const Item& it = pg.items[i];
            if (it.value == &g_resetPick) continue;
            // in the menu's language, in the other one, and in a community translation
            if (Holds(it.label.uk, q) || Holds(it.label.en, q) || Holds(it.brief.uk, q) || Holds(it.brief.en, q) || Holds(Loc(Tx(it.label)), q))
                g_found[g_foundCount++] = {(short)p, (short)i};
        }
    }
}

// The characters typed since the last frame, by the layout of the game's window (as the multiplayer chat reads them).
void SearchTyping() {
    static bool prev[256];
    static DWORD backAt = 0;
    BYTE state[256];
    for (int i = 0; i < 256; ++i) state[i] = 0;
    if (Down(VK_SHIFT)) state[VK_SHIFT] = state[VK_LSHIFT] = 0x80;
    if (Down(VK_RMENU) && Down(VK_CONTROL)) state[VK_CONTROL] = state[VK_MENU] = 0x80;  // AltGr
    if (GetKeyState(VK_CAPITAL) & 1) state[VK_CAPITAL] = 1;
    const HKL layout = GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(), nullptr));
    const DWORD now = GetTickCount();
    bool changed = false;
    for (int vk = 8; vk < 255; ++vk) {
        const bool down = Down(vk), was = prev[vk];
        prev[vk] = down;
        if (vk == VK_BACK) {
            if (down && (!was || (int)(now - backAt) >= 0) && g_queryLen) {
                backAt = now + (was ? 40 : 400);
                --g_queryLen;
                changed = true;
            }
            continue;
        }
        if (!down || was) continue;
        if (vk != VK_SPACE && (vk < '0' || (vk >= VK_LWIN && vk <= VK_SLEEP) || (vk >= VK_F1 && vk <= VK_F24) || (vk >= VK_LSHIFT && vk <= VK_RMENU))) continue;
        if (Down(VK_CONTROL) != (state[VK_CONTROL] != 0)) continue;
        wchar_t out[4];
        if (ToUnicodeEx((UINT)vk, MapVirtualKeyExW((UINT)vk, 0, layout), state, out, 4, 0, layout) == 1 && out[0] >= 32 && g_queryLen < 39) {
            g_query[g_queryLen++] = out[0];
            changed = true;
        }
    }
    g_query[g_queryLen] = 0;
    if (changed) Search();
}

void SearchStart() {
    SearchTyping();  // what is held now is not typed into the field
    g_searching = true;
    g_onLetters = g_padMode;
    g_queryLen = 0;
    g_query[0] = 0;
    Search();
}

void SearchJump(int n) {
    if (n < 0 || n >= g_foundCount) return;
    g_searching = false;
    const Found f = g_found[n];
    if (f.page < 0) f.item ? MsOpen() : StudioOpen();
    else if (f.item < 0) SelectPage(f.page);
    else OpenSetting(f.page, f.item);
}

void TypeLetter(int n) {
    const wchar_t* letters = Letters();
    if (n < 0 || n >= lstrlenW(letters) || g_queryLen >= 39) return;
    g_query[g_queryLen++] = letters[n];
    g_query[g_queryLen] = 0;
    Search();
}

void SearchInput(unsigned pad) {
    SearchTyping();
    float mx = 0, my = 0;
    const bool at = MousePosition(&mx, &my), click = Pressed(VK_LBUTTON) && at;
    if (Pressed(VK_ESCAPE) || (pad & kPadBack) || (click && HotAt(mx, my) >= 0)) {
        g_searching = false;
        g_wheel = 0;
        return;
    }
    if (!g_padMode) g_onLetters = false;
    int move = (Pressed(VK_DOWN) ? 1 : 0) - (Pressed(VK_UP) ? 1 : 0);
    if (pad & kPadX && g_queryLen) {
        g_query[--g_queryLen] = 0;
        Search();
    }
    if (g_onLetters) {
        const int n = lstrlenW(Letters());
        if ((pad & kPadLeft) && g_letter % kLetterColumns == 0 && g_foundCount) g_onLetters = false;
        else if ((pad & kPadLeft) && g_letter % kLetterColumns) --g_letter;
        if ((pad & kPadRight) && g_letter % kLetterColumns < kLetterColumns - 1 && g_letter + 1 < n) ++g_letter;
        if ((pad & kPadUp) && g_letter >= kLetterColumns) g_letter -= kLetterColumns;
        if ((pad & kPadDown) && g_letter + kLetterColumns < n) g_letter += kLetterColumns;
        if (pad & kPadAccept) TypeLetter(g_letter);
    } else {
        move += ((pad & kPadDown) ? 1 : 0) - ((pad & kPadUp) ? 1 : 0);
        if (pad & kPadRight) g_onLetters = true;
        if (pad & kPadAccept) {
            SearchJump(g_foundSel);
            return;
        }
    }
    g_foundSel += move;
    if (g_foundSel >= g_foundCount) g_foundSel = g_foundCount - 1;
    if (g_foundSel < 0) g_foundSel = 0;
    g_foundScroll -= g_wheel;
    g_wheel = 0;
    if (move && g_foundSel < g_foundScroll) g_foundScroll = g_foundSel;
    if (move && g_foundSel >= g_foundScroll + kFoundShown) g_foundScroll = g_foundSel - kFoundShown + 1;
    if (g_foundScroll > g_foundCount - kFoundShown) g_foundScroll = g_foundCount - kFoundShown;
    if (g_foundScroll < 0) g_foundScroll = 0;
    if (Pressed(VK_RETURN)) {
        SearchJump(g_foundSel);
        return;
    }
    if (!at) return;
    const int row = my >= kFoundTop && mx >= kFoundX && mx < kFoundR ? g_foundScroll + (int)((my - kFoundTop) / kFoundH) : -1;
    if (row < 0 || row >= g_foundCount || row >= g_foundScroll + kFoundShown) return;
    if (g_mouseMoved) g_foundSel = row;
    if (click) SearchJump(row);
}

// before / after (further down)
struct Comparison {
    bool on, capture, held;
    int item, original;
    float split;  // layout units
};
Comparison g_cmp = {false, false, false, 0, 0, 640.f};
constexpr float kCmpBoxY = 616, kCmpSliderX = 440, kCmpSliderW = 400, kCmpSliderY = 658;
extern float g_frameMs;
bool CanCompare(const Item& it);
void CompareStart(const Item& it);
void CompareInput(unsigned pad);
void CompareEnd(bool keep);
int SelectedTriggerKind();
bool DragFigure(float mx, float my);  // the photo mode: a character taken with the mouse (further down)

void ChooseStart(const Item& it) {
    g_choosing = true;
    g_chooseSel = 0;
    for (int i = 0; i < ChoiceCount(it); ++i)
        if (OwnChoice(it, i) ? PresetIndex(it) < 0 : ChoiceValue(it, i) == *it.value) g_chooseSel = i;
    g_chooseScroll = g_chooseSel - kChooseShown / 2;
}

// One choice taken: it applies at once and the panel stays, so that the next one can be compared with it.
void ChooseTake(Item& it, int i) {
    if (OwnChoice(it, i)) {
        g_choosing = false;
        if (g_padMode) BeginPadEdit(it);
        else BeginEdit();
        return;
    }
    SetValue(it, ChoiceValue(it, i));
}

void ChooseInput(Item& it, unsigned pad) {
    const int n = ChoiceCount(it);
    if (Pressed(VK_ESCAPE) || (pad & kPadBack)) {
        g_choosing = false;
        g_wheel = 0;
        return;
    }
    int move = (Pressed(VK_DOWN) || (pad & kPadDown) ? 1 : 0) - (Pressed(VK_UP) || (pad & kPadUp) ? 1 : 0);
    move += kChooseShown * ((Pressed(VK_NEXT) || (pad & kPadPageDown) ? 1 : 0) - (Pressed(VK_PRIOR) || (pad & kPadPageUp) ? 1 : 0));
    g_chooseSel += move;
    if (g_chooseSel < 0) g_chooseSel = 0;
    if (g_chooseSel >= n) g_chooseSel = n - 1;
    g_chooseScroll -= g_wheel;
    g_wheel = 0;
    if (move && g_chooseSel < g_chooseScroll) g_chooseScroll = g_chooseSel;
    if (move && g_chooseSel >= g_chooseScroll + kChooseShown) g_chooseScroll = g_chooseSel - kChooseShown + 1;
    if (g_chooseScroll > n - kChooseShown) g_chooseScroll = n - kChooseShown;
    if (g_chooseScroll < 0) g_chooseScroll = 0;
    if (Pressed(VK_RETURN) || Pressed(VK_SPACE) || (pad & kPadAccept)) {
        ChooseTake(it, g_chooseSel);
        return;
    }
    if (Pressed(VK_BACK) || Pressed(VK_DELETE) || (pad & kPadX))
        if (Changed(it)) SetValue(it, it.def);
    float mx, my;
    if (!MousePosition(&mx, &my)) return;
    const bool click = Pressed(VK_LBUTTON);
    const int row = mx >= kChooseX && mx < kChooseR && my >= kChooseTop && my < kChooseTop + kChooseShown * kChooseRow ? g_chooseScroll + (int)((my - kChooseTop) / kChooseRow) : -1;
    if (row >= 0 && row < n) {
        if (g_mouseMoved) g_chooseSel = row;
        if (click) ChooseTake(it, row);
    } else if (click && (mx < 824 || HotAt(mx, my) >= 0)) {  // beside the panel, or its "Back"
        g_choosing = false;
    }
}

// Enter, A or a click on the value of a row.
void AcceptRow(Item& it, bool pad) {
    if (TextOnly(it)) return;
    if (IsActionRow(it)) {
        const int i = g_chipSel < 0 ? 0 : g_chipSel >= it.presetCount ? it.presetCount - 1 : g_chipSel;
        SetValue(it, it.presets[i]);
    } else if (OpensChoices(it)) {
        ChooseStart(it);
    } else if (it.kind == kInt && !Listed(it) && it.key) {
        if (pad) BeginPadEdit(it);
        else BeginEdit();
    } else {
        StepValue(it, +1, 1);
    }
}

// This frame's pad: the menu's buttons that went down or repeated (0 without pad control or without a pad).
unsigned PadFrame() {
    g_padRepeat = 0;
    g_padHeld = 0;
    if (!g_padOn) return 0;
    MenuPadRaw raw = {};
    int source = kPadNone;
    if (!ReadMenuPad(&raw, &g_padGameButtons, &source)) g_padGameButtons = 0;
    if (source && source != g_padSource) {
        static int logs = 0;
        if (logs < 4) {
            ++logs;
            Log("menu: gamepad control on (%s)", source == kPadFromDualSense ? "DualSense read directly"
                                                  : source == kPadFromXInput  ? "XInput pad"
                                                                              : "WinMM pad");
        }
    }
    if (source) g_padSource = source;
    const MenuPadFrame f = MenuPadUpdate(g_pad, raw, GetTickCount());
    g_padRepeat = f.repeat;
    g_padHeld = f.down;
    if (f.down | f.pressed) g_padMode = true;
    return f.pressed;
}

// Where the mouse is and whether it moved: a move, a click, the wheel or a key gives the hints back to the keyboard.
void MouseFrame() {
    float x, y;
    g_mouseMoved = false;
    if (!MousePosition(&x, &y)) return;
    const float dx = x - g_mouseX, dy = y - g_mouseY;
    if (g_mouseKnown && dx * dx + dy * dy > 1.f) g_mouseMoved = true;
    g_mouseX = x;
    g_mouseY = y;
    g_mouseKnown = true;
}

void SetFilter(int filter) {
    g_filter = filter;
    wchar_t text[4];
    wsprintfW(text, L"%d", filter);
    WritePrivateProfileStringW(L"Menu", L"ShowAll", text, g_paths.iniFile);
    g_scroll = 0;
    BuildRows();
    KeepSelectionVisible();
}

void RunHot(const Hot& h) {
    Item* it = Chosen();
    switch (h.action) {
        case kActPage: SelectPage(h.arg); break;
        case kActFilter: SetFilter(h.arg); break;
        case kActSearch: SearchStart(); break;
        case kActRestart: AskRestart(); break;
        case kActBack: Back(); break;
        case kActDefault: if (it && Changed(*it)) SetValue(*it, it->def); break;
        case kActNextTab: StepTab(1); break;
        case kActAccept:
            if (it) AcceptRow(*it, false);
            else HitsInput(0, 0, true, false, false, 0, 0, 0);
            break;
        case kActCompare: if (it && CanCompare(*it)) CompareStart(*it); break;
        case kActDetails: if (it) OpenHelp(); break;
        case kActPin: if (it) PinToggle(*it); break;
        case kActShot: RequestScreenshot(); break;
        case kActHide: g_open = false; break;  // the camera flies on; F10 brings the panel back
        default: break;
    }
}

// The question (restore defaults, restart): left and right pick a button, Enter / A presses it; Y yes, Esc / N / B no.
void ConfirmInput(unsigned pad) {
    g_wheel = 0;
    if (Pressed(VK_LEFT) || (pad & kPadLeft)) g_confirmFocus = 0;
    if (Pressed(VK_RIGHT) || (pad & kPadRight)) g_confirmFocus = 1;
    float mx, my;
    const bool at = MousePosition(&mx, &my);
    if (at && g_mouseMoved) {  // the focus follows the mouse onto a button, as hover selects a row
        if (OverConfirmButton(0, mx, my)) g_confirmFocus = 0;
        else if (OverConfirmButton(1, mx, my)) g_confirmFocus = 1;
    }
    const bool press = Pressed(VK_RETURN) || (pad & kPadAccept);
    bool yes = Pressed('Y') || (press && g_confirmFocus == 0);
    bool no = Pressed(VK_ESCAPE) || Pressed('N') || (pad & kPadBack) || (press && g_confirmFocus == 1);
    if (Pressed(VK_LBUTTON) && at) {
        if (OverConfirmButton(0, mx, my)) yes = true;
        else if (OverConfirmButton(1, mx, my)) no = true;
    }
    if (yes) {
        if (g_confirm == kConfirmRestart) PerformRestart();  // returns only when it was refused (a notice says why)
        else PerformReset(g_confirm);
        g_confirm = 0;
    } else if (no) {
        Log("menu: question %d answered no", g_confirm);  // the yes side logs what it did
        g_confirm = 0;
    }
}

// The card with a whole description: up, down, the wheel and PgUp / PgDn (LT / RT) scroll it.
void HelpInput(unsigned pad) {
    int lines = -g_wheel * 2;
    g_wheel = 0;
    if (Pressed(VK_UP) || (pad & kPadUp)) --lines;
    if (Pressed(VK_DOWN) || (pad & kPadDown)) ++lines;
    if (Pressed(VK_PRIOR) || (pad & kPadPageUp)) lines -= g_helpPage;
    if (Pressed(VK_NEXT) || (pad & kPadPageDown)) lines += g_helpPage;
    g_helpScroll += lines;
    if (g_helpScroll > g_helpMax) g_helpScroll = g_helpMax;
    if (g_helpScroll < 0) g_helpScroll = 0;
    // a click outside the card closes it and does nothing else
    float mx, my;
    const bool outside = Pressed(VK_LBUTTON) && MousePosition(&mx, &my) && (mx < kHelpX || mx >= kHelpX + kHelpW || my < kHelpY || my >= kHelpY + g_helpH);
    const Item* it = Chosen();
    if (it && (Pressed('P') || (pad & kPadX))) PinToggle(*it);
    if (Pressed(VK_ESCAPE) || Pressed(VK_F1) || (pad & (kPadBack | kPadDetails)) || outside) g_helpOpen = false;
}

// The mouse on the list of settings.
void ListMouse(float mx, float my, bool click, bool held) {
    Page& pg = g_pages[g_page];
    const float top = ListTop(), h = RowH(), left = ListX(), right = ListR();
    if (g_rowCount > kShown) {  // the scroll bar: click or drag
        if (click && mx >= right + 2 && mx <= right + 22 && my >= top && my <= top + h * kShown) g_dragScroll = true;
        if (g_dragScroll && held) {
            float t = (my - top) / (h * (float)kShown);
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            g_scroll = (int)(t * (float)MaxScroll() + 0.5f);
            return;
        }
    }
    static float barX = 0, barW = 1;
    if (held && g_dragging) {
        if (Item* it = Chosen()) SetValue(*it, ValueAt(*it, mx, barX, barW));
        return;
    }
    if (mx < left || mx >= right || my < top || my >= top + h * kShown) return;
    const int r = g_scroll + (int)((my - top) / h);
    if (r >= g_rowCount) return;
    if (g_mouseMoved && !held) g_sel = g_rows[r];
    if (!click) return;
    g_sel = g_rows[r];
    if (g_chipRow != g_sel) g_chipRow = g_sel, g_chipSel = 0;
    Item& it = pg.items[g_sel];
    Control c;
    ControlOf(it, true, &c);
    const float inRow = my - top - (float)(r - g_scroll) * h;
    const bool thin = SideWindow() && it.kind == kInt && !Listed(it) && !TextOnly(it) && inRow >= h - 9;  // the line under the row
    if (it.kind == kBool) {
        Change(it, +1);
    } else if (thin || (c.hasBar && mx >= c.bar - 10 && mx <= c.bar + kBarW + 10)) {
        barX = thin ? left + 16 : c.bar;
        barW = thin ? right - left - 32 : kBarW;
        g_dragging = true;
        SetValue(it, ValueAt(it, mx, barX, barW));
    } else if (c.arrows && mx >= c.back && mx < c.back + c.arrow) {
        StepValue(it, -1, 1);
    } else if (c.arrows && mx >= c.next) {
        StepValue(it, +1, 1);
    } else if (mx >= c.x || (IsActionRow(it) && it.presetCount == 1)) {
        AcceptRow(it, false);
    }
}

// The panel editor (panel_edit.h, below the start card).
struct PanelEditState {
    bool on;
    int panel, row;
    bool dragging, sizing, sliding, boxDrag;  // what the held left button does
    float grabX, grabY;
    float fixedX, fixedW;    // while sizing: the side that stays, and the width at 100 %
    bool right, bottom;      // the side of the screen the panel belongs to: it grows away from it
    float boxX, boxY;        // the box with the settings
    bool boxPlaced;
    float lineX, lineY;      // guide lines of a snap, 0 = none
    bool dirty;
    DWORD again;
    int heldDir;
};
PanelEditState g_pe = {};
void PanelEditInput(unsigned pad);
void PanelEditDraw();
void PanelEditEnd();

void HandleInput(bool foreground) {
    if (!foreground) {
        MenuPadRestart(g_pad);  // what is held when the focus comes back is not a press
        g_mouseKnown = false;
        g_peeking = false;      // the panel comes back behind another window; a button still held there peeks again
        return;
    }
    // The mouse wheel: the game keeps its movement in a 16-bit word (it never reaches our window hook); take it.
    {
        volatile short* word = (volatile short*)(uintptr_t)0x014AFFC0;
        short w = *word;
        if (w) {
            *word = 0;
            int steps = w / 120;
            if (steps == 0) steps = w > 0 ? 1 : -1;
            g_wheel = g_wheel + steps;
        }
    }
    const unsigned pad = PadFrame();
    MouseFrame();
    if (g_mouseMoved || g_wheel || AnyKeyPressed()) g_padMode = false;
    if (pad & kPadOpen) {  // the pair that opened the menu closes it from anywhere, a question or a typed number too
        g_open = false;
        g_wheel = 0;
        return;
    }
    // The photo page previews the filters on the live picture, and the panel covers a part of it: held, the right mouse button
    // or L3 fades the panel away (OnFrame) and nothing else of the menu reacts meanwhile. Not over a question.
    const bool peeking = g_studio && !g_confirm && (Down(VK_RBUTTON) || (g_padHeld & kPadPeek));
    if (peeking != g_peeking) {
        g_peeking = peeking;
        static bool logged = false;
        if (peeking && !logged) {
            logged = true;
            Log("menu: photo page peek (the panel hidden while the right mouse button or L3 is held)");
        }
    }
    if (peeking) {
        g_wheel = 0;
        return;
    }
    if (g_cmp.on) {
        CompareInput(pad);
        return;
    }
    if (g_pe.on) {
        PanelEditInput(pad);
        return;
    }
    if (g_searching) {
        SearchInput(pad);
        return;
    }
    if (g_confirm) {
        ConfirmInput(pad);
        return;
    }
    Item* chosen = Chosen();
    if (g_helpOpen && chosen) {
        HelpInput(pad);
        return;
    }
    if (g_choosing && chosen) {
        ChooseInput(*chosen, pad);
        return;
    }
    const bool side = SideWindow(), own = g_pages[g_page].about, typing = NetPageTyping();
    if (!side && !typing && ((Down(VK_CONTROL) && Pressed('F')) || (pad & kPadY))) {
        SearchStart();
        return;
    }
    float mx = 0, my = 0;
    const bool at = MousePosition(&mx, &my), click = at && Pressed(VK_LBUTTON), held = Down(VK_LBUTTON);
    if (click) {
        const int hot = HotAt(mx, my);
        if (hot >= 0) {
            g_wheel = 0;
            g_editing = false;
            const Hot h = g_hot[hot];
            RunHot(h);
            return;
        }
    }
    // the FPS panels are dragged while the menu is open
    if (at && PerfPanelMouse(mx, my, click, held)) {
        g_wheel = 0;
        return;
    }
    if (typing) {  // a text field of the multiplayer page has the keyboard
        if (click) {
            NetPageLeave();
            HitsInput(0, 0, false, true, false, 0, mx, my);
        }
        g_wheel = 0;
        return;
    }
    if (g_editing && chosen) {
        Item& it = *chosen;
        g_wheel = 0;
        if (pad & kPadBack) {  // B cancels the number, as Esc does; A takes it, as Enter does
            g_editing = false;
            g_editPad = false;
            return;
        }
        if (pad & kPadAccept) {
            ConfirmEdit(it);
            return;
        }
        if (pad & (kPadUp | kPadDown | kPadLeft | kPadRight)) PadEditStep(it, pad);
        HandleEditKeys(it);
        if (click) g_editing = false;  // a click elsewhere cancels
        return;
    }
    if (Down(VK_CONTROL) && Pressed('Z')) {
        UndoLast();
        g_wheel = 0;
        return;
    }
    if (chosen && !side && Pressed('P')) PinToggle(*chosen);
    if (chosen && (Pressed(VK_F1) || (pad & kPadDetails))) {
        OpenHelp();
        g_wheel = 0;
        return;
    }
    const int pageBefore = g_page;
    const bool trying = SelectedTriggerKind() != 0;  // L2 / R2 are for feeling the effect there
    if (Pressed(VK_ESCAPE) || (pad & kPadBack)) {
        Back();
        g_wheel = 0;
        return;
    }
    if (Pressed('R')) AskRestart();
    if (Pressed('E') || (pad & kPadNextSection)) StepSection(1);
    else if (Pressed('Q') || (pad & kPadPrevSection)) StepSection(-1);
    else if (Pressed(VK_TAB)) StepTab(Down(VK_SHIFT) ? -1 : 1);
    else if (!side && !trying && (pad & ~g_padRepeat & kPadPageDown)) StepTab(1);
    else if (!side && !trying && (pad & ~g_padRepeat & kPadPageUp)) StepTab(-1);
    if (g_page != pageBefore) {
        g_wheel = 0;
        return;
    }
    if (g_studio && (pad & ~g_padRepeat & kPadPageDown)) RequestScreenshot();  // RT, the shutter
    if (g_studio && (pad & kPadY)) {  // the panel goes, the camera stays; the pair or F10 brings it back
        g_open = false;
        g_wheel = 0;
        return;
    }

    const int dx = (Pressed(VK_RIGHT) || (pad & kPadRight) ? 1 : 0) - (Pressed(VK_LEFT) || (pad & kPadLeft) ? 1 : 0);
    const int page = (Pressed(VK_NEXT) ? 1 : 0) - (Pressed(VK_PRIOR) ? 1 : 0);
    if (own) {  // a page of its own: the places it drew take the input
        const int dy = (Pressed(VK_DOWN) || (pad & kPadDown) ? 1 : 0) - (Pressed(VK_UP) || (pad & kPadUp) ? 1 : 0);
        const int wheel = g_wheel;
        g_wheel = 0;
        if (g_page == kMods && (pad & kPadX)) ModsPageFolder();
        if (page) HitsPage(page * 8);
        HitsInput(dx, dy, Pressed(VK_RETURN) || Pressed(VK_SPACE) || (pad & kPadAccept), click, g_mouseMoved, wheel, mx, my);
        return;
    }
    if (chosen && (Pressed('V') || (!side && (pad & kPadPeek))) && CanCompare(*chosen)) {
        CompareStart(*chosen);
        return;
    }
    const int prevSel = g_sel;
    if (Pressed(VK_UP)) MoveSelection(-1, true);
    if (Pressed(VK_DOWN)) MoveSelection(1, true);
    // The pad's Up/Down wrap around at the ends on a press only: a held one stops there instead of running round again.
    if (pad & kPadUp) MoveSelection(-1, !(g_padRepeat & kPadUp));
    if (pad & kPadDown) MoveSelection(1, !(g_padRepeat & kPadDown));
    if (page) MoveSelection(page * (kShown - 1), false);
    chosen = Chosen();
    if (chosen) {
        Item& it = *chosen;
        if (g_chipRow != g_sel) {
            g_chipRow = g_sel;
            const int now = CurrentPreset();
            g_chipSel = it.value != &g_qualityPick ? 0 : now < 3 ? now : SuggestedPreset() < 0 ? 1 : SuggestedPreset();
        }
        int dir = Pressed(VK_RIGHT) ? +1 : Pressed(VK_LEFT) ? -1 : 0;
        int scale = 1;  // steps per change: a slider held on the pad speeds up
        if (!dir && (pad & (kPadLeft | kPadRight))) {
            const unsigned bit = (pad & kPadRight) ? kPadRight : kPadLeft;
            const bool again = (g_padRepeat & bit) != 0;
            if (!(again && it.kind == kBool)) {  // a held direction must not flip a switch on and off ten times a second
                dir = bit == kPadRight ? +1 : -1;
                if (again && it.kind == kInt && !it.names && !it.presets) scale = MenuPadStepScale(MenuPadRepeats(g_pad, bit));
                g_padHolding = again;  // the first press is written at once, the repeats when the direction is let go
            }
        }
        if (dir) StepValue(it, dir, scale);
        g_padHolding = false;  // A, X or a key below writes at once
        if (Pressed(VK_RETURN) || Pressed(VK_SPACE)) AcceptRow(it, false);
        else if (pad & kPadAccept) AcceptRow(it, true);
        // one setting back to its default, no question: it is one value, and the card shows it. Not during a drag.
        if ((Pressed(VK_BACK) || Pressed(VK_DELETE) || (pad & kPadX)) && Changed(it) && !g_dragging) SetValue(it, it.def);
        if (g_choosing || g_editing || g_confirm || SideWindow() != side || g_page != pageBefore) {  // the row opened something
            g_wheel = 0;
            return;
        }
    }
    if (side && at && DragFigure(mx, my)) {  // a figure in the picture is taken, moved and turned with the mouse
        g_wheel = 0;
        return;
    }
    if (g_wheel) ScrollBy(-g_wheel * 2);
    g_wheel = 0;
    if (!held) {
        g_dragging = false;
        g_dragScroll = false;
        // A pad hold writes its value when Left/Right is let go, not in the gaps between its repeats.
        if (!g_padOn || !(g_pad.down & (kPadLeft | kPadRight))) FlushUnsaved();
    }
    if (g_sel != prevSel) KeepSelectionVisible();
    if (at) {
        const float cardTop = kCardBottom - g_cardH;
        if (click && !side && chosen && mx >= kCardX && mx < kCardX + kCardW && my >= cardTop && my < kCardBottom) {
            OpenHelp();  // a click on the card: its whole text
            return;
        }
        ListMouse(mx, my, click, held);
    }
}

// --- drawing ---------------------------------------------------------------------------------------------
// ---- the pad's buttons in the hints ----------------------------------------------------------------------
// PlayStation names for a DualSense or another Sony pad, as the game's own icons do ([Graphics] GlyphTheme: Xbox and
// PlayStation as chosen, otherwise by the pad).
bool PadSonyFor(int source) {
    if (g_cfg.glyphTheme == 2) return false;
    if (g_cfg.glyphTheme == 3) return true;
    return source == kPadFromDualSense || SonyPadActive() || PadIsRawSony(0);
}
bool PadSony() { return PadSonyFor(g_padSource ? g_padSource : (int)g_padSeenSource); }

// A key or a button as a small cap: white on grey, square with soft corners. `y` is the top of a line of `px` text the cap
// stands in, so caps and words share their middle. Returns its width; `draw` false only measures.
float PadCap(const wchar_t* label, bool, float x, float y, int px, bool draw) {
    const int fpx = px > 14 ? px - 3 : px - 2;
    const float h = (float)px + 6.f, tw = TextWidth(label, fpx, kSemibold), w = tw + 12.f > h ? tw + 12.f : h, centre = y + 0.665f * (float)px;
    if (draw) {
        FillRound(x, centre - h / 2, w, h, 4.f, kCap);
        DrawText(label, x + (w - tw) / 2.f, MidY(centre, fpx), kWhite, fpx, kSemibold);
    }
    return w;
}

// The cap(s) of a token: {A} {B} {X} {Y} {LB} {RB} {LT} {RT} {R3} {L3} {OPEN}. Returns the width, 0 for an unknown token.
float PadToken(const wchar_t* t, int n, float x, float y, int px, bool draw) {
    auto is = [t, n](const wchar_t* s) {
        int i = 0;
        while (i < n && s[i] && s[i] == t[i]) ++i;
        return i == n && !s[i];
    };
    const bool ps = PadSony();
    auto button = [&](int, int, const wchar_t* label, bool disc, float at) { return PadCap(label, disc, at, y, px, draw); };
    if (is(L"A")) return button(0, 0, ps ? L"×" : L"A", true, x);
    if (is(L"B")) return button(0, 1, ps ? L"○" : L"B", true, x);
    if (is(L"X")) return button(0, 2, ps ? L"□" : L"X", true, x);
    if (is(L"Y")) return button(0, 3, ps ? L"▲" : L"Y", true, x);
    if (is(L"LB")) return button(2, 1, ps ? L"L1" : L"LB", false, x);
    if (is(L"RB")) return button(2, 2, ps ? L"R1" : L"RB", false, x);
    if (is(L"LT")) return button(2, 3, ps ? L"L2" : L"LT", false, x);
    if (is(L"RT")) return button(2, 4, ps ? L"R2" : L"RT", false, x);
    if (is(L"R3")) return button(2, 6, L"R3", false, x);
    if (is(L"L3")) return button(2, 5, L"L3", false, x);
    if (is(L"OPEN")) {
        float w = button(2, 0, ps ? L"Create" : L"View", false, x);
        const float plus = TextWidth(L"+", px);
        if (draw) DrawText(L"+", x + w + 4.f, y, kFaint, px);
        w += 8.f + plus;
        return w + button(1, 7, ps ? L"Options" : L"Menu", false, x + w);
    }
    return 0.f;
}

// A hint line with the pad's buttons: plain text, and tokens in braces drawn as key caps. What does not fit in maxW is left
// out from the first piece that would cross it (a text piece is cut with "…").
void DrawPadLineImpl(const wchar_t* text, float x, float y, u32 color, int px, float maxW) {
    const float right = x + maxW;
    const wchar_t* p = Loc(text);  // the whole line with its {A} tokens is what a translation holds
    while (*p) {
        if (*p == L'{') {
            const wchar_t* e = p + 1;
            while (*e && *e != L'}') ++e;
            if (!*e) return;
            const float w = PadToken(p + 1, (int)(e - p - 1), x, y, px, false);
            if (x + w > right) return;
            x += PadToken(p + 1, (int)(e - p - 1), x, y, px, true);
            p = e + 1;
            continue;
        }
        wchar_t piece[256];
        int n = 0;
        while (p[n] && p[n] != L'{' && n < 255) {
            piece[n] = p[n];
            ++n;
        }
        piece[n] = 0;
        p += n;
        const float w = TextWidth(piece, px);
        if (x + w > right) {
            DrawFitted(piece, x, y, color, px, right - x);
            return;
        }
        x += DrawText(piece, x, y, color, px);
    }
}

// ---- dragging a character in the photo mode ----------------------------------------------------------------
// York or the placed character, taken with the mouse in the picture: moved along the ground (Shift: up and down), turned by
// the wheel. It writes the same offsets as the sliders of the "Motions" and "People" tabs, so they show what was done.
struct Dragged {
    int who;        // 0 none, 1 York, 2 the placed character
    float pos[3];   // where the mod last put it (the game follows a frame later)
    float yaw;
    float right, fwd, up;       // the offsets, in world units
    float grabX, grabY;         // from the mouse to the feet on the screen when taken
    int axis;                   // taken by a handle of its mark: 1 along X, 2 up and down, 3 along Z; 0 = by the body, over the ground
};
Dragged g_drag = {};
int g_dragHover = 0;            // what is under the mouse: 0 nothing, 1 York, 2 the character
int g_dragHoverAxis = 0;        // and which handle of its mark (1 X, 2 Y, 3 Z), 0 = the body

bool ToScreen(float x, float y, float z, float* sx, float* sy) {
    const float* m = (const float*)(uintptr_t)0x01481238;  // the view-projection the game draws with
    float c[4];
    for (int j = 0; j < 4; ++j) c[j] = x * m[j] + y * m[4 + j] + z * m[8 + j] + m[12 + j];
    if (!(c[3] > 0.5f)) return false;
    *sx = (c[0] / c[3] * 0.5f + 0.5f) * 1280.f;
    *sy = (-c[1] / c[3] * 0.5f + 0.5f) * 720.f;
    return true;
}

// 1 York, 2 the character, 0 neither: whose figure the point (mx, my) is on.
int FigureAt(float mx, float my) {
    int best = 0;
    float bestD = 1e9f;
    for (int who = g_editor ? 2 : 1; who <= 2; ++who) {  // the editor drags the quest's character only
        float pos[3], yaw, fx, fy, hx, hy;
        if (!(who == 1 ? YorkSpot(pos, &yaw) : DollSpot(pos, &yaw))) continue;
        if (!ToScreen(pos[0], pos[1], pos[2], &fx, &fy) || !ToScreen(pos[0], pos[1] + 18.f, pos[2], &hx, &hy)) continue;
        const float height = fy - hy;
        if (height < 8.f) continue;
        const float half = height * 0.28f + 8.f, cx = (fx + hx) * 0.5f;
        if (mx < cx - half || mx > cx + half || my < hy - 6.f || my > fy + 10.f) continue;
        const float d = (mx - cx) * (mx - cx);
        if (d < bestD) bestD = d, best = who;
    }
    return best;
}

// The mark of a figure that can be moved: three short axes just over its head, as editors draw them (red X, green up,
// blue Z). Each end is a handle: taken with the mouse, it moves the figure along that axis only.
bool GizmoEnds(const float* pos, float* cx, float* cy, float ends[3][2]) {
    const float base[3] = {pos[0], pos[1] + 18.f, pos[2]};
    if (!ToScreen(base[0], base[1], base[2], cx, cy) || *cx < 0 || *cx > 1280 || *cy < 0 || *cy > 720) return false;
    static const float axes[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (int a = 0; a < 3; ++a) {
        float ex, ey, dx = 0, dy = 0, len2 = 0;
        if (ToScreen(base[0] + axes[a][0] * 7.f, base[1] + axes[a][1] * 7.f, base[2] + axes[a][2] * 7.f, &ex, &ey)) {
            dx = ex - *cx;
            dy = ey - *cy;
            len2 = dx * dx + dy * dy;
        }
        if (len2 < 30.f * 30.f) {  // seen end on, or far away: still 30 units long, so that the handle can be taken
            if (len2 < 9.f) {
                dx = a == 1 ? 0.f : (a == 0 ? 26.f : -20.f);
                dy = a == 1 ? -30.f : 20.f;
            } else {
                float k = 900.f / len2, r = k > 4.f ? k * 0.5f : 1.5f;  // the square root of k (> 1) by Newton steps
                for (int n = 0; n < 6; ++n) r = 0.5f * (r + k / r);
                dx *= r;
                dy *= r;
            }
        } else if (len2 > 70.f * 70.f) {  // near the camera: no longer than 70
            float k = 70.f * 70.f / len2, r = k;  // k < 1
            for (int n = 0; n < 4; ++n) r = 0.5f * (r + k / r);
            dx *= r;
            dy *= r;
        }
        ends[a][0] = *cx + dx;
        ends[a][1] = *cy + dy;
    }
    return true;
}
// The handle of that mark under the point: 1 X, 2 Y, 3 Z, 0 none.
int GizmoHandleAt(const float* pos, float mx, float my) {
    float cx, cy, ends[3][2];
    if (!GizmoEnds(pos, &cx, &cy, ends)) return 0;
    int best = 0;
    float bestD = 13.f * 13.f;
    for (int a = 0; a < 3; ++a) {
        const float d = (mx - ends[a][0]) * (mx - ends[a][0]) + (my - ends[a][1]) * (my - ends[a][1]);
        if (d < bestD) bestD = d, best = a + 1;
    }
    return best;
}
void DrawGizmo(const float* pos, bool lit, int litAxis) {
    float cx, cy, ends[3][2];
    if (!GizmoEnds(pos, &cx, &cy, ends)) return;
    static const u32 colours[3] = {0xFFE5484D, 0xFF3FB56B, 0xFF4C8DFF};
    static const wchar_t* const names[3] = {L"X", L"Y", L"Z"};
    for (int a = 0; a < 3; ++a) {
        const float dx = ends[a][0] - cx, dy = ends[a][1] - cy;
        const bool hot = litAxis == a + 1;
        const u32 colour = lit || hot ? colours[a] : Alpha(colours[a], 0xB0);
        for (int i = 1; i <= 12; ++i) FillRound(cx + dx * (float)i / 12.f - 1.5f, cy + dy * (float)i / 12.f - 1.5f, 3, 3, 1.5f, colour);
        const float r = hot ? 11.f : 8.f;
        if (hot) FillRound(cx + dx - r - 2, cy + dy - r - 2, 2 * r + 4, 2 * r + 4, r + 2, kWhite);
        FillRound(cx + dx - r, cy + dy - r, 2 * r, 2 * r, r, colour);
        DrawText(names[a], cx + dx - TextWidth(names[a], 11, kSemibold) / 2, cy + dy - 8, kWhite, 11, kSemibold);
    }
    FillRound(cx - 4, cy - 4, 8, 8, 4, kWhite);
}

float Clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
int Tenths(float v) { return (int)(v * 10.f + (v < 0 ? -0.5f : 0.5f)); }

void DragWrite() {
    if (g_drag.who == 1) {
        g_cfg.photoMoveX = Tenths(g_drag.right);
        g_cfg.photoMoveZ = Tenths(g_drag.fwd);
        g_cfg.photoMoveY = Tenths(g_drag.up);
    } else {
        g_cfg.dollMoveX = Tenths(g_drag.right);
        g_cfg.dollMoveZ = Tenths(g_drag.fwd);
        g_cfg.dollMoveY = Tenths(g_drag.up);
    }
    PhotoThaw(3);  // the frozen game needs a moment to put the figure there
}

// True while the mouse belongs to a figure (the panel then takes no click).
// Let go in the mission editor: the place becomes the running step's own, in the quest's file.
void DragCommit() {
    if (!g_editor || g_drag.who != 2) return;
    float pos[3] = {g_drag.pos[0], g_drag.pos[1], g_drag.pos[2]};
    const float yaw = g_drag.yaw + (float)g_cfg.dollTurn * (3.14159265f / 180.f);
    if (MissionPlaceCharacter(pos, yaw)) {
        DollRebase(pos, yaw);
        g_cfg.dollMoveX = g_cfg.dollMoveY = g_cfg.dollMoveZ = g_cfg.dollTurn = 0;
        PhotoThaw(3);
        ShowNotice(L"Місце персонажа збережено в квесті", L"The character's place is saved in the quest", L"Крок тепер ставить його саме тут.",
                   L"The step puts them exactly here now.", 4);
    } else {
        ShowNotice(L"Місце не збережено", L"The place was not saved", L"Спершу запустіть квест на кроці з розмовою.", L"Run the quest up to a step with a talk first.", 4,
                   kNoticeWarning);
    }
}

bool DragFigure(float mx, float my) {
    const bool held = Down(VK_LBUTTON);
    if (!held) {
        if (g_drag.who) DragCommit();
        g_drag.who = 0;
    }
    g_dragHover = g_drag.who;
    g_dragHoverAxis = g_drag.who ? g_drag.axis : 0;
    const bool outside = mx < kWindowX;
    if (!g_drag.who) {
        if (!outside) return false;
        g_dragHover = 0;
        for (int who = g_editor ? 2 : 1; who <= 2 && !g_dragHoverAxis; ++who) {  // a handle of a mark first: it lies over the figure
            float at[3], heading;
            if (!(who == 1 ? YorkSpot(at, &heading) : DollSpot(at, &heading))) continue;
            g_dragHoverAxis = GizmoHandleAt(at, mx, my);
            if (g_dragHoverAxis) g_dragHover = who;
        }
        if (!g_dragHover) g_dragHover = FigureAt(mx, my);
        if (g_dragHover && g_wheel && !g_editor) {  // turn it (in the editor: while it is held)
            int& turn = g_dragHover == 1 ? g_cfg.photoTurn : g_cfg.dollTurn;
            turn += g_wheel * 5;
            while (turn > 180) turn -= 360;
            while (turn < -180) turn += 360;
            g_wheel = 0;
            PhotoThaw(3);
        }
        if (!g_dragHover || !Pressed(VK_LBUTTON)) return false;
        float pos[3], yaw, fx, fy;
        if (!(g_dragHover == 1 ? YorkSpot(pos, &yaw) : DollSpot(pos, &yaw)) || !ToScreen(pos[0], pos[1], pos[2], &fx, &fy)) return false;
        const bool york = g_dragHover == 1;
        g_drag = {g_dragHover,
                  {pos[0], pos[1], pos[2]},
                  yaw,
                  (float)(york ? g_cfg.photoMoveX : g_cfg.dollMoveX) * 0.1f,
                  (float)(york ? g_cfg.photoMoveZ : g_cfg.dollMoveZ) * 0.1f,
                  (float)(york ? g_cfg.photoMoveY : g_cfg.dollMoveY) * 0.1f,
                  fx - mx,
                  fy - my,
                  g_dragHoverAxis};
        Log("photo drag: %s taken (axis %d)", york ? "York" : "the character", g_dragHoverAxis);
        return true;
    }
    if (g_wheel) {  // turned while held
        int& turn = g_drag.who == 1 ? g_cfg.photoTurn : g_cfg.dollTurn;
        turn += g_wheel * 5;
        while (turn > 180) turn -= 360;
        while (turn < -180) turn += 360;
        g_wheel = 0;
        PhotoThaw(3);
    }
    // where the feet are on the screen, and how a step of one unit along x, z and up moves them there
    float fx, fy, ax, ay, bx, by, ux, uy;
    const float* p = g_drag.pos;
    if (!ToScreen(p[0], p[1], p[2], &fx, &fy) || !ToScreen(p[0] + 1.f, p[1], p[2], &ax, &ay) || !ToScreen(p[0], p[1], p[2] + 1.f, &bx, &by) ||
        !ToScreen(p[0], p[1] + 1.f, p[2], &ux, &uy))
        return true;
    const float wantX = mx + g_drag.grabX - fx, wantY = my + g_drag.grabY - fy;
    if (wantX * wantX + wantY * wantY < 1.f) return true;
    const float limit = (g_drag.who == 1 ? 30.f : 100.f);
    if (g_drag.axis == 2 || (!g_drag.axis && Down(VK_SHIFT))) {
        const float perUnit = uy - fy;
        if (perUnit > -0.05f && perUnit < 0.05f) return true;
        const float up = Clamp(wantY / perUnit, -3.f, 3.f);
        const float next = Clamp(g_drag.up + up, -30.f, 30.f);
        g_drag.pos[1] += next - g_drag.up;
        g_drag.up = next;
    } else {
        const float j00 = ax - fx, j01 = bx - fx, j10 = ay - fy, j11 = by - fy;
        const float det = j00 * j11 - j01 * j10;
        if (det > -0.02f && det < 0.02f) return true;  // the ground is seen edge on
        float dx = Clamp((wantX * j11 - wantY * j01) / det, -4.f, 4.f);
        float dz = Clamp((wantY * j00 - wantX * j10) / det, -4.f, 4.f);
        if (g_drag.axis == 1 || g_drag.axis == 3) {  // along one axis: the mouse's way measured along that axis on the screen
            const float ux1 = g_drag.axis == 1 ? j00 : j01, uy1 = g_drag.axis == 1 ? j10 : j11, len2 = ux1 * ux1 + uy1 * uy1;
            if (len2 < 0.0004f) return true;  // the axis points at the camera
            const float along = Clamp((wantX * ux1 + wantY * uy1) / len2, -4.f, 4.f);
            dx = g_drag.axis == 1 ? along : 0.f;
            dz = g_drag.axis == 3 ? along : 0.f;
        }
        // the sine and cosine of the heading, without the C library
        float a = g_drag.yaw;
        while (a > 3.14159265f) a -= 6.2831853f;
        while (a < -3.14159265f) a += 6.2831853f;
        auto sine = [](float v) {
            if (v > 1.5707963f) v = 3.14159265f - v;
            if (v < -1.5707963f) v = -3.14159265f - v;
            const float v2 = v * v;
            return v * (1.f - v2 / 6.f * (1.f - v2 / 20.f * (1.f - v2 / 42.f)));
        };
        float quarter = a + 1.5707963f;
        if (quarter > 3.14159265f) quarter -= 6.2831853f;
        const float sn = sine(a), cs = sine(quarter);
        const float right = Clamp(g_drag.right + cs * dx - sn * dz, -limit, limit);
        const float fwd = Clamp(g_drag.fwd + sn * dx + cs * dz, -limit, limit);
        g_drag.pos[0] += sn * (fwd - g_drag.fwd) + cs * (right - g_drag.right);
        g_drag.pos[2] += cs * (fwd - g_drag.fwd) - sn * (right - g_drag.right);
        g_drag.right = right;
        g_drag.fwd = fwd;
    }
    DragWrite();
    return true;
}

// ---- before / after -----------------------------------------------------------------------------------------
// On a row of the picture that works without a restart, V (L3) keeps the frame as it is and hides the panel: left of a red
// line the kept frame, right of it the game with the value being changed. The game stands still meanwhile.
bool CanCompare(const Item& it) {
    // the graphics tabs, and of the gameplay tab only what changes the picture (not sound, difficulty and the like)
    if (g_studio || g_editor) return false;
    const bool graphics = g_page == kGfxScreen || g_page == kGfxSharp || g_page == kGfxLight || g_page == kGfxStyle;
    if (!graphics && g_page != kWorldDistance && it.value != &g_cfg.wetReflections && it.value != &g_cfg.riverWater) return false;
    if (!it.value || !it.key || RestartRow(it) || IsActionRow(it)) return false;
    return it.value != &g_cfg.borderless && it.value != &g_cfg.scaleToWindow && it.value != &g_cfg.hideCursor &&
           it.value != &g_cfg.glyphTheme;  // the pad's icons show only while a pad is played with: nothing to compare with the keys
}

void CompareStart(const Item& it) {
    g_cmp = {true, true, false, g_sel, *it.value, 640.f};
    Log("compare: %S, from %d", it.key, *it.value);
}

void CompareEnd(bool keep) {
    if (!g_cmp.on) return;
    g_cmp.on = false;
    g_cmp.held = false;
    g_dragging = false;
    FlushUnsaved();
    Item& it = g_pages[g_page].items[g_cmp.item];
    if (!keep && *it.value != g_cmp.original) SetValue(it, g_cmp.original);
}

// One step of the value, as ← → do on the row.
void CompareStep(Item& it, int dir) {
    if (it.presets) {
        int i = PresetIndex(it);
        if (i < 0) i = dir > 0 ? -1 : it.presetCount;
        i += dir;
        if (i >= 0 && i < it.presetCount) SetValue(it, it.presets[i]);
    } else {
        Change(it, dir);
    }
}

void CompareInput(unsigned pad) {
    Item& it = g_pages[g_page].items[g_cmp.item];
    g_wheel = 0;
    if (Pressed(VK_ESCAPE) || (pad & kPadBack)) {
        CompareEnd(false);
        return;
    }
    if (Pressed(VK_RETURN) || Pressed('V') || (pad & kPadAccept)) {
        CompareEnd(true);
        return;
    }
    if (g_cmp.capture) return;  // the frame "before" is not taken yet: the value must not move
    CameraPadState sticks = {};
    const bool stick = g_padOn && CameraPad(&sticks) && sticks.lx != 0.f;
    if (stick) {  // the whole width in about a second and a half at full tilt
        const float seconds = g_frameMs > 0.f && g_frameMs < 100.f ? g_frameMs / 1000.f : 0.016f;
        g_cmp.split += sticks.lx * 820.f * seconds;
        pad &= ~(kPadLeft | kPadRight);  // the stick's own left and right are not steps of the value
    }
    // the arrows: a step at once, and again while one is held (the value here is watched, not read)
    static DWORD again = 0;
    static int heldDir = 0;
    int dir = Down(VK_RIGHT) ? 1 : Down(VK_LEFT) ? -1 : Down(VK_UP) ? 1 : Down(VK_DOWN) ? -1 : 0;
    const bool slow = it.kind == kBool || it.names || it.presets;  // choices do not run on by themselves
    if (!dir) {
        heldDir = 0;
    } else if (dir != heldDir) {
        heldDir = dir;
        again = GetTickCount() + 350;
        CompareStep(it, dir);
    } else if (!slow && (int)(GetTickCount() - again) >= 0) {
        again = GetTickCount() + 70;
        CompareStep(it, dir);
    }
    if (pad & kPadRight) CompareStep(it, +1);
    if (pad & kPadLeft) CompareStep(it, -1);
    if (Pressed(VK_SPACE) && it.kind == kBool) Change(it, +1);
    if (pad & kPadPageUp) g_cmp.split -= 80;
    if (pad & kPadPageDown) g_cmp.split += 80;
    float mx, my;
    const bool slider = it.kind == kInt && !it.names && !it.presets && it.hi > it.lo;
    if (!Down(VK_LBUTTON)) {
        if (g_cmp.held) {  // the dragged value is written once it is let go
            g_cmp.held = false;
            g_dragging = false;
            FlushUnsaved();
        }
    } else if (MousePosition(&mx, &my)) {
        if (slider && (g_cmp.held || (Pressed(VK_LBUTTON) && my >= kCmpSliderY - 12 && my <= kCmpSliderY + 12 && mx >= kCmpSliderX - 12 &&
                                      mx <= kCmpSliderX + kCmpSliderW + 12))) {
            g_cmp.held = true;
            g_dragging = true;
            float t = (mx - kCmpSliderX) / kCmpSliderW;
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            const int steps = (it.hi - it.lo) / it.step;
            SetValue(it, it.lo + (int)(t * (float)steps + 0.5f) * it.step);
        } else if (!slider && Pressed(VK_LBUTTON) && my >= kCmpSliderY - 14 && my <= kCmpSliderY + 14 && mx >= 440 && mx <= 840) {
            CompareStep(it, mx < 640 ? -1 : 1);
        } else if (my < kCmpBoxY) {
            g_cmp.split = mx;
        }
    }
    if (g_cmp.split < 40) g_cmp.split = 40;
    if (g_cmp.split > 1240) g_cmp.split = 1240;
}

void CompareFrame() {
    const bool en = g_cfg.language == 1;
    Item& it = g_pages[g_page].items[g_cmp.item];
    SetOverlayFade(1.f, 0.f);
    if (g_cmp.capture) {
        g_cmp.capture = false;
        if (!CompareCapture()) {
            g_cmp.on = false;
            ShowNotice(L"Порівняння недоступне", L"Comparison is not available", L"Подробиці в UltimateFix\\ufx.log.", L"Details in UltimateFix\\ufx.log.", 5, kNoticeError);
        }
        return;
    }
    const float x = SnapWhole(g_cmp.split);
    CompareDraw(x);
    FillRect(x - 1.5f, 0, 3, 720, kAccentHi);
    FillRound(x - 20, 340, 40, 40, 20, kAccentHi);
    DrawText(L"‹ ›", x - TextWidth(L"‹ ›", 18) / 2, 347, kWhite, 18);
    wchar_t was[64], now[64], line[160];
    FormatValue(it, g_cmp.original, was);
    FormatValue(it, *it.value, now);
    wsprintfW(line, en ? L"Before · %s" : L"До · %s", was);
    float w = TextWidth(line, 16) + 28;
    FillRect(24, 22, w, 34, Alpha(kBg, 0xD0));
    DrawText(line, 38, 29, kWhite, 16);
    wsprintfW(line, en ? L"After · %s" : L"Після · %s", now);
    w = TextWidth(line, 16) + 28;
    FillRect(1256 - w, 22, w, 34, Alpha(kBg, 0xD0));
    DrawText(line, 1256 - w + 14, 29, kWhite, 16);
    FillRect(290, kCmpBoxY, 700, 702 - kCmpBoxY, Alpha(kBg, 0xD0));
    const wchar_t* name = Tx(it.label);
    DrawFitted(name, 640 - TextWidth(name, 15, kSemibold) / 2, kCmpBoxY + 7, kWhite, 15, 670, kSemibold);
    if (it.kind == kInt && !it.names && !it.presets && it.hi > it.lo) {  // drag it with the mouse
        const float t = (float)(*it.value - it.lo) / (float)(it.hi - it.lo);
        FillRound(kCmpSliderX, kCmpSliderY - 3, kCmpSliderW, 6, 3, kLine2);
        FillRound(kCmpSliderX, kCmpSliderY - 3, kCmpSliderW * t, 6, 3, kAccent);
        FillRound(kCmpSliderX + kCmpSliderW * t - 8, kCmpSliderY - 8, 16, 16, 8, kWhite);
        DrawText(now, kCmpSliderX + kCmpSliderW + 20, kCmpSliderY - 9, kWhite, 15);
    } else {
        wchar_t choice[80];
        wsprintfW(choice, L"‹    %s    ›", now);
        DrawText(choice, 640 - TextWidth(choice, 17) / 2, kCmpSliderY - 10, kAccentText, 17);
    }
    if (g_padMode) {
        DrawPadLineImpl(en ? L"left stick drags the line     D-pad value     {A} keep     {B} as it was" : L"лівий стік тягне лінію     хрестовина: значення     {A} лишити     {B} як було",
                        310, 678, kMuted, 13, 660);
    } else {
        const wchar_t* keys = en ? L"drag the line with the mouse     ← → value     Enter keep     Esc as it was" : L"тягніть лінію мишею     ← → значення     Enter лишити     Esc як було";
        DrawFitted(keys, 640 - TextWidth(keys, 13) / 2, 678, kMuted, 13, 680);
    }
}

int TriggerRowKind(const Item& it) {
    if (it.value == &g_cfg.adaptiveStrength) return 1;
    if (it.value == &g_cfg.adaptiveAim) return 2;
    if (it.value == &g_cfg.carGasEffect || it.value == &g_cfg.carGasStrength || it.value == &g_cfg.carGasStart) return 3;
    if (it.value == &g_cfg.carBrakeEffect || it.value == &g_cfg.carBrakeStrength || it.value == &g_cfg.carBrakeStart) return 4;
    if (it.value == &g_cfg.triggerTest) return 5;
    return 0;
}
int SelectedTriggerKind() {
    if (g_studio || g_editor || g_page != kCtlSense) return 0;
    const Page& pg = g_pages[g_page];
    return g_sel < pg.count ? TriggerRowKind(pg.items[g_sel]) : 0;
}

// Two buttons at the bottom of the sidebar: the language of the menu.
void SetLanguage(int language) {
    if (language == g_cfg.language && !LangActive()[0]) return;
    if (LangActive()[0]) LangSelect(L"");
    g_cfg.language = language;
    WritePrivateProfileStringW(L"Menu", L"Language", language ? L"1" : L"0", g_paths.iniFile);
    Log("menu: language %s", language ? "English" : "Ukrainian");
}

// The field a number is typed into, at the right end of the row.
void DrawEditBox(float y) {
    const float w = 150, h = 30, x = ListR() - 16 - w, centre = y + RowH() / 2;
    FillRect(x, centre - h / 2, w, h, kWhite);
    Outline(x, centre - h / 2, w, h, 2, kInk);
    wchar_t text[16];
    wsprintfW(text, L"%s|", g_editText);
    TextRight(text, x + w - 12, centre, kInk, RowPx(), kSemibold);
}

// One row of a list: the name, and at the right what it is set to; the chosen one is black on white and carries the arrows.
void DrawItemRow(const Item& it, float y, bool sel) {
    const float x = ListX() + 16, h = RowH(), centre = y + h / 2;
    const int px = RowPx();
    const bool typing = sel && g_editing;
    if (sel) FillRect(ListX(), y, ListR() - ListX(), h, kLight);
    if (Changed(it)) FillRound(ListX() + 3, centre - 3, 6, 6, 3, kAccentText);
    const u32 color = sel ? kInk : kText;
    Control c;
    ControlOf(it, sel, &c);
    wchar_t name[120];
    DrawFitted(RowName(it, name), x, MidY(centre, px), color, px, (typing ? ListR() - 166 : c.left) - 16 - x, sel ? kSemibold : kMedium);
    if (typing) {
        DrawEditBox(y);
        return;
    }
    if (it.kind == kBool) {
        const float travel = &it == g_flipItem ? MotionProgress(g_flipAt, kSwitchSeconds) : 1.f;
        if (!SideWindow()) TextRight(c.text, c.right, centre, sel ? kInk : *it.value ? kText : kValueOff, px, kSemibold);
        Switch(ListR() - 16 - kSwitchW, centre - kSwitchH / 2, *it.value != 0, travel, sel);
        return;
    }
    if (c.hasBar) {
        const float t = (float)(*it.value - it.lo) / (float)(it.hi - it.lo);
        FillRect(c.bar, centre - 2, kBarW, 4, sel ? kTrackLight : kTrack);
        FillRect(c.bar, centre - 2, kBarW * t, 4, sel ? kInk : kText);
    } else if (sel && SideWindow() && !Listed(it) && !TextOnly(it) && it.hi > it.lo && it.value != &g_msSlot) {
        const float w = ListR() - ListX() - 32, t = (float)(*it.value - it.lo) / (float)(it.hi - it.lo);
        FillRect(x, y + h - 5, w, 2, kTrackLight);
        FillRect(x, y + h - 5, w * t, 2, kInk);
    }
    if (c.arrows) {
        DrawIcon(kIconLeft, c.back + c.arrow / 2 - 8, centre - 8, 16, kInk);
        DrawIcon(kIconRight, c.next + c.arrow / 2 - 8, centre - 8, 16, kInk);
    }
    if (!c.text[0]) {
        if (IsActionRow(it)) DrawIcon(kIconArrow, c.right - 20, centre - 10, 20, color);
        return;
    }
    const float room = c.right - c.x;
    float w = TextWidth(c.text, px, kSemibold);
    if (w > room) w = room;
    DrawFitted(c.text, c.arrows ? c.x + (room - w) / 2 : c.right - w, MidY(centre, px), color, px, room + 1, kSemibold);
}

void DrawList() {
    const Page& pg = g_pages[g_page];
    for (int r = g_scroll; r < g_rowCount && r < g_scroll + kShown; ++r)
        DrawItemRow(pg.items[g_rows[r]], ListTop() + (float)(r - g_scroll) * RowH(), g_rows[r] == g_sel);
    ScrollThumb(ListR() + (SideWindow() ? 3.f : 10.f), ListTop(), RowH() * (float)kShown, g_scroll, kShown, g_rowCount);
    if (!g_rowCount)
        DrawText(g_cfg.language == 1 ? L"Everything here is at its default: no setting was changed." : L"Тут усе, як типово: змінених налаштувань немає.", 56, 180, kMuted, 16);
}

// ---- the keys at the bottom ----------------------------------------------------------------------------------------
// One hint: the key as a cap (of the keyboard, or of the pad when it was used last) and what it does. It takes a click.
// Returns the x after it.
float DrawHint(const wchar_t* padKey, const wchar_t* key, const wchar_t* text, float x, float centre, int action, bool draw = true) {
    const float from = x, y = MidY(centre, 16);
    if (g_padMode && padKey) {
        int n = 0;
        while (padKey[n] && padKey[n] != L' ') ++n;
        x += PadToken(padKey, n, x, y, 16, draw);
        if (padKey[n]) x += 4 + PadToken(padKey + n + 1, lstrlenW(padKey + n + 1), x + 4, y, 16, draw);
    } else {
        x += PadCap(key, false, x, y, 16, draw);
    }
    x += 8;
    x += draw ? DrawText(text, x, y, kHintText, 16) : TextWidth(text, 16);
    if (draw && action >= 0) HotAdd(from - 6, centre - 16, x - from + 12, 32, action);
    return x + 24;
}

// The amber button at the right of the hints, while something waits for a restart.
void DrawRestartButton() {
    if (!PendingCount() && !ModsChanged()) return;
    const bool en = g_cfg.language == 1;
    wchar_t label[96];
    if (PendingCount()) wsprintfW(label, en ? L"Restart the game, changes waiting: %d" : L"Перезапустити гру, чекають змін: %d", PendingCount());
    else lstrcpyW(label, en ? L"Restart the game, the mods changed" : L"Перезапустити гру, моди змінилися");
    const float w = TextWidth(label, 15, kSemibold) + 28;
    ButtonFace(label, 1224 - w, 664, w, 32, kButtonAmber, false, true, 15);
    HotAdd(1224 - w, 664, w, 32, kActRestart);
}

void DrawHints() {
    const bool en = g_cfg.language == 1;
    const float y = 680;
    float x = 56;
    if (g_helpOpen) {
        x = DrawHint(L"A", L"↑ ↓", en ? L"Scroll" : L"Гортати", x, y, -1);
        x = DrawHint(L"B", L"Esc", en ? L"Close" : L"Закрити", x, y, -1);
        const Item* open = Chosen();
        if (open && open->key) DrawHint(L"X", L"P", Pinned(*open) ? (en ? L"Take off Home" : L"Прибрати з головної") : (en ? L"Pin to Home" : L"Закріпити на головній"), x, y, -1);
        return;
    }
    const Item* it = Chosen();
    if (g_choosing) {
        x = DrawHint(L"A", L"Enter", en ? L"Choose" : L"Вибрати", x, y, -1);
        DrawHint(L"B", L"Esc", en ? L"To the list" : L"До списку", x, y, kActBack);
        return;
    }
    if (g_editing) {
        x = DrawHint(L"A", L"Enter", en ? L"Take it" : L"Прийняти", x, y, -1);
        DrawHint(L"B", L"Esc", en ? L"Cancel" : L"Скасувати", x, y, -1);
        return;
    }
    if (it) {
        if (!TextOnly(*it)) x = DrawHint(L"A", L"Enter", IsActionRow(*it) ? (en ? L"Do it" : L"Виконати") : (en ? L"Change" : L"Змінити"), x, y, kActAccept);
        if (Changed(*it)) x = DrawHint(L"X", L"Del", en ? L"Default" : L"Типове", x, y, kActDefault);
        if (CanCompare(*it)) x = DrawHint(L"L3", L"V", en ? L"Before, after" : L"До й після", x, y, kActCompare);
    } else {
        x = DrawHint(L"A", L"Enter", en ? L"Choose" : L"Вибрати", x, y, kActAccept);
        if (g_padMode && g_page == kMods && ModCount()) x = DrawHint(L"X", L"", en ? L"Its folder" : L"Тека мода", x, y, -1);
    }
    if (g_page != kHome && !SelectedTriggerKind()) x = DrawHint(L"LT RT", L"Tab", en ? L"Tab" : L"Вкладка", x, y, kActNextTab);
    if (it || g_page == kHome) x = DrawHint(L"Y", L"Ctrl F", en ? L"Search" : L"Пошук", x, y, kActSearch);
    x = DrawHint(L"B", L"Esc", en ? L"To the game" : L"До гри", x, y, kActBack);
    // what is good to know but not needed: only where there is room, and with the keyboard
    const float most = PendingCount() || ModsChanged() ? 840.f : 1224.f;
    auto spare = [&](const wchar_t* key, const wchar_t* text, int action) {
        if (!g_padMode && DrawHint(nullptr, key, text, x, y, -1, false) - 24 <= most) x = DrawHint(nullptr, key, text, x, y, action);
    };
    if (it && it->key && !SideWindow()) spare(L"P", Pinned(*it) ? (en ? L"Off Home" : L"З головної") : (en ? L"To Home" : L"На головну"), kActPin);
    if (it && g_undoCount) spare(L"Ctrl Z", en ? L"Undo" : L"Скасувати", -1);
    DrawRestartButton();
}

// ---- the card of the chosen setting ----------------------------------------------------------------------------------
// Its facts in a line: small names with the values under them.
struct Fact {
    const wchar_t* label;
    wchar_t value[64];
    u32 color;
};

int Facts(const Item& it, Fact* f) {
    const bool en = g_cfg.language == 1;
    if (!it.value || IsActionRow(it) || TextOnly(it)) return 0;
    int n = 0;
    auto add = [&](const wchar_t* label, u32 color) -> wchar_t* {
        f[n].label = label;
        f[n].color = color;
        f[n].value[0] = 0;
        return f[n++].value;
    };
    if (g_page == kCtlSense) {  // these rows do nothing without the controller
        const bool here = DualSenseConnected();
        lstrcpyW(add(L"DualSense", here ? kText : kWarn), here ? (en ? L"connected" : L"підключено") : (en ? L"not found" : L"не знайдено"));
    }
    if (it.def != kNoDefault) ShortValue(it, it.def, add(en ? L"Default" : L"Типово", kText));
    if (it.format == FormatScale) {
        const int base = g_cfg.outputWidth ? g_cfg.outputWidth : 1280;
        wsprintfW(add(en ? L"Scene" : L"Сцена", kText), L"%d×%d", base * *it.value / 100, (g_cfg.outputWidth ? WantedHeight(base) : 720) * *it.value / 100);
    }
    const bool pending = Pending(it);
    if (pending) ShortValue(it, it.boot, add(en ? L"Runs now" : L"Зараз діє", kText));
    if (RestartRow(it)) lstrcpyW(add(en ? L"Takes effect" : L"Почне діяти", kWarn), en ? L"after a restart" : L"після перезапуску");
    else lstrcpyW(add(en ? L"Takes effect" : L"Почне діяти", kText), it.key ? (en ? L"at once" : L"одразу") : (en ? L"at once, not saved" : L"одразу, не зберігається"));
    return n;
}

float DrawFacts(const Fact* f, int n, float x, float y, float right) {
    for (int i = 0; i < n; ++i) {
        const float a = TextWidth(f[i].label, 15), b = TextWidth(f[i].value, 15, kSemibold), w = a > b ? a : b;
        if (x + w > right + 1) break;
        DrawText(f[i].label, x, y, kFactName, 15);
        DrawText(f[i].value, x, y + 20, f[i].color, 15, kSemibold);
        x += w + 28;
    }
    return x;
}

void DrawCard(const Item& it, float most) {
    const bool en = g_cfg.language == 1;
    const float x = kCardX + 24, w = kCardW - 48;
    wchar_t name[120], made[512], brief[256];
    RowName(it, name);
    const wchar_t* text = HintText(it, made);
    brief[0] = 0;
    u32 briefColor = kText;
    const int felt = g_page == kCtlSense ? TriggerRowKind(it) : 0;
    if (felt && felt != 5) {  // the effect of this row is on the trigger now
        const bool left = (felt == 2 || felt == 4) != (g_cfg.swapTriggers != 0);
        lstrcpyW(brief, left ? (en ? L"Press L2 to feel it" : L"Натисніть L2, і відчуєте") : (en ? L"Press R2 to feel it" : L"Натисніть R2, і відчуєте"));
        briefColor = kWarn;
    } else if (it.brief.uk) {
        wsprintfW(brief, L"%s%s", Experimental(it) ? (en ? L"Experiment. " : L"Експеримент. ") : L"", Loc(Tx(it.brief)));
    }
    if (g_editing) {
        text = made;
        if (g_padMode) wsprintfW(made, en ? L"Up and down change the value, from %d to %d." : L"↑ ↓ змінюють значення, від %d до %d.", it.lo, it.hi);
        else wsprintfW(made, en ? L"Type a value from %d to %d and press Enter." : L"Введіть значення від %d до %d і натисніть Enter.", it.lo, it.hi);
        if (it.resolution && !g_padMode)
            lstrcatW(made, en ? L" A width (1920, 2560, 3840) or a height (1080, 1440, 2160)." : L" Ширина (1920, 2560, 3840) або висота (1080, 1440, 2160).");
    }
    Fact facts[5];
    const int factCount = Facts(it, facts);
    const float nameH = 32.f * (float)DrawLines(name, 0, 0, 0, 30, 32, w, 2, false, kTitle);
    const float briefH = brief[0] ? 6 + 20.f * (float)DrawLines(brief, 0, 0, 0, 16, 20, w, 2, false, kMedium) : 0.f;
    const float factsH = factCount ? 29 + 42.f : 0.f;
    int room = (int)((most - 42 - nameH - briefH - 10 - factsH) / 21);
    if (room < 1) room = 1;
    const int lines = text ? DrawLines(text, 0, 0, 0, 15, 21, w, 99, false) : 0, shown = lines < room ? lines : room;
    const float h = 42 + nameH + briefH + (shown ? 10 + 21.f * (float)shown : 0.f) + factsH;
    float y = kCardBottom - h;
    g_cardH = h;
    FillRect(kCardX, y, kCardW, h, Alpha(kBg, 0xE0));
    y += 22;
    DrawLines(name, x, y - 3, kWhite, 30, 32, w, 2, true, kTitle);
    y += nameH;
    if (brief[0]) {
        DrawLines(brief, x, y + 6, briefColor, 16, 20, w, 2, true, kMedium);
        y += briefH;
    }
    if (shown) {
        DrawLinesEx(text, x, y + 10, kMuted, 15, 21, w, 0, shown, true, lines > shown ? (g_padMode ? L" R3" : L" F1") : nullptr, kText);
        y += 10 + 21.f * (float)shown;
    }
    if (factCount) {
        FillRect(x, y + 16, w, 1, kHair);
        DrawFacts(facts, factCount, x, y + 29, x + w);
    }
}

// ---- choosing from a list ----------------------------------------------------------------------------------------------
void DrawChoices(const Item& it) {
    const bool en = g_cfg.language == 1;
    const float x = 848, w = 1224 - x;
    FillRect(824, 84, 456, 636, 0xFF0C0C0F);
    wchar_t name[120], text[80];
    DrawFitted(RowName(it, name), x, 104, kWhite, 34, w, kTitle);
    DrawFitted(RestartRow(it) ? (en ? L"Works after the game is restarted" : L"Запрацює після перезапуску гри")
                              : (en ? L"Works at once: look at the game on the left" : L"Діє одразу: дивіться на гру ліворуч"),
               x, 147, 0xFFC9C9CC, 16, w);
    const int n = ChoiceCount(it);
    for (int i = g_chooseScroll < 0 ? 0 : g_chooseScroll; i < n && i < g_chooseScroll + kChooseShown; ++i) {
        const float y = kChooseTop + (float)(i - g_chooseScroll) * kChooseRow, centre = y + kChooseRow / 2;
        const bool sel = i == g_chooseSel, own = OwnChoice(it, i), now = own ? PresetIndex(it) < 0 : ChoiceValue(it, i) == *it.value;
        if (sel) FillRect(kChooseX, y, kChooseR - kChooseX, kChooseRow, kLight);
        if (own) {
            if (now) {
                wchar_t v[64];
                FormatValue(it, *it.value, v);
                wsprintfW(text, en ? L"A value of your own: %s" : L"Своє значення: %s", v);
            } else {
                lstrcpyW(text, en ? L"A value of your own…" : L"Своє значення…");
            }
        } else {
            FormatValue(it, ChoiceValue(it, i), text);
        }
        DrawFitted(text, x, MidY(centre, 17), sel ? kInk : kText, 17, w - 34, sel ? kSemibold : kMedium);
        if (now) DrawIcon(kIconCheck, 1224 - 18, centre - 9, 18, kAccent);
    }
    ScrollThumb(1250, kChooseTop, kChooseRow * kChooseShown, g_chooseScroll, kChooseShown, n);
    DrawHint(L"B", L"Esc", en ? L"Back" : L"Назад", x, 648, kActBack);
}

// ---- search ----------------------------------------------------------------------------------------------------------------
void DrawSearch() {
    const bool en = g_cfg.language == 1;
    FillRect(0, 0, 1280, 720, 0xFF0A0A0D);
    DrawText(en ? L"Search all the settings and pages" : L"Пошук серед усіх налаштувань і сторінок", 240, 72, 0xFFC9C9CC, 16);
    if (!g_queryLen) {
        wchar_t text[96];
        if (g_foundCount) wsprintfW(text, en ? L"Start typing. Changed by you: %d" : L"Почніть писати. Змінено вами: %d", g_foundCount);
        else lstrcpyW(text, en ? L"Start typing. Nothing was changed yet." : L"Почніть писати. Поки що нічого не змінено.");
        DrawText(text, 256, 116, kFaint, 20);
    }
    const float qw = g_queryLen ? DrawPlain(g_query, 240, 94, kLight, 52, kTitle) : 0.f;
    if ((GetTickCount() / 500) % 2 == 0 || !g_queryLen) FillRect(240 + qw + 4, 104, 3, 44, kAccentText);
    FillRect(240, 163, 800, 3, kLight);
    for (int i = g_foundScroll; i < g_foundCount && i < g_foundScroll + kFoundShown; ++i) {
        const float y = kFoundTop + (float)(i - g_foundScroll) * kFoundH, centre = y + kFoundH / 2;
        const bool sel = i == g_foundSel && !g_onLetters;
        const int page = g_found[i].page;
        if (sel) FillRect(kFoundX, y, kFoundR - kFoundX, kFoundH, kLight);
        if (page < 0 || g_found[i].item < 0) {  // a page or a window
            const Group& in = kGroups[page < 0 ? SectionOf(kTools) : SectionOf(page)];
            const Tr& title = page < 0 ? kWindows[g_found[i].item] : in.tabs ? in.tabs[page - in.first] : in.name;
            DrawFitted(Loc(Tx(title)), 240, MidY(centre, 17), sel ? kInk : kText, 17, 440, kSemibold);
            DrawFitted(Loc(Tx(in.name)), 700, MidY(centre, 16), sel ? kInkMuted : 0xFFB4B4B8, 16, 230);
            TextRight(en ? L"page" : L"сторінка", 1040 - 28, centre, sel ? kInkMuted : 0xFFB4B4B8, 16);
            DrawIcon(kIconArrow, 1040 - 20, centre - 10, 20, sel ? kInk : kText);
            continue;
        }
        const Item& it = g_pages[page].items[g_found[i].item];
        const Group& g = kGroups[SectionOf(page)];
        wchar_t name[120], where[96], value[80];
        ShortValue(it, *it.value, value);
        if (IsActionRow(it)) value[0] = 0;
        DrawFitted(RowName(it, name), 240, MidY(centre, 17), sel ? kInk : kText, 17, 440, kSemibold);
        wsprintfW(where, L"%s, %s", Loc(Tx(g.name)), Loc(Tx(g.tabs[page - g.first])));
        const float room = 1040 - 700 - 110.f, vw = TextWidth(value, 17, kSemibold);
        DrawFitted(where, 700, MidY(centre, 16), sel ? kInkMuted : 0xFFB4B4B8, 16, vw > 100 ? 330 - vw : room);
        DrawFitted(value, 1040 - (vw < 200 ? vw : 200), MidY(centre, 17), sel ? kInk : kText, 17, 200, kSemibold);
    }
    ScrollThumb(kFoundR + 4, kFoundTop, kFoundH * kFoundShown, g_foundScroll, kFoundShown, g_foundCount);
    if (g_queryLen && !g_foundCount)
        DrawText(en ? L"Nothing found. Try a shorter word." : L"Нічого не знайдено. Спробуйте коротше слово.", 240, 200, kMuted, 17);
    if (g_padMode) {
        const wchar_t* letters = Letters();
        for (int i = 0; letters[i]; ++i) {
            const float x = kLetterX + (float)(i % kLetterColumns) * kLetterSize, y = 186 + (float)(i / kLetterColumns) * kLetterSize;
            const bool on = g_onLetters && i == g_letter;
            const wchar_t one[2] = {letters[i] == L' ' ? L'_' : letters[i], 0};
            FillRect(x + 2, y + 2, kLetterSize - 4, kLetterSize - 4, on ? kLight : kTile);
            DrawPlain(one, x + (kLetterSize - PlainWidth(one, 18, kSemibold)) / 2, MidY(y + kLetterSize / 2, 18), on ? kInk : kText, 18, kSemibold);
        }
    }
    float x = DrawHint(L"B", L"Esc", en ? L"Close the search" : L"Закрити пошук", 240, 680, kActBack);
    if (g_padMode) {
        x = DrawHint(L"A", L"", g_onLetters ? (en ? L"Type" : L"Набрати") : (en ? L"Open" : L"Відкрити"), x, 680, -1);
        DrawHint(L"X", L"", en ? L"Erase" : L"Стерти", x, 680, -1);
    }
}

// ---- the pages of their own ------------------------------------------------------------------------------------------------
float g_frameMs = 0;            // the time of a frame, over the last half a second, for the home page
DWORD g_aboutDrawnAt = 0;  // the home or the About page was drawn in the last frames: F9 there updates

// Counted anew every half a second. (A running average kept the slow first frames of the game, and of a page whose pictures were
// just read, for a long while: the home page said 4 fps.)
void FrameClock() {
    static u64 last = 0;
    static float sum = 0.f;
    static int frames = 0;
    // what the menu itself costs, for a log: the time of a frame before it was opened and two seconds after
    static float before = 0.f;
    static DWORD openAt = 0;
    static bool was = false;
    static int said = 0;
    const u64 now = TickNow();
    if (last) {
        const float ms = (float)TickMicros(last, now) / 1000.f;
        if (ms < 1000.f) sum += ms, ++frames;
        else sum = 0.f, frames = 0;
        if (sum >= 500.f) {
            g_frameMs = sum / (float)frames;
            sum = 0.f;
            frames = 0;
        }
    }
    last = now;
    if (g_open != was) {
        was = g_open;
        before = g_frameMs;
        openAt = g_open ? StampNow() : 0;
    }
    if (openAt && GetTickCount() - openAt > 2000) {
        openAt = 0;
        if (said++ < 8) Log("menu: a frame took %d us before it was opened, %d us with it open", (int)(before * 1000.f), (int)(g_frameMs * 1000.f));
    }
}

// A newer release and F9, the download, or a failure: a line of text, or false when there is nothing to say.
bool UpdateLine(wchar_t* t, u32* color) {
    const bool en = g_cfg.language == 1;
    const int st = UpdateState();
    if (st == 0) return false;
    *color = st == 4 ? kError : kWarn;
    if (st == 1) wsprintfW(t, en ? L"Version %S is out: F9 updates (the game restarts, save first)" : L"Вийшла версія %S: F9 оновлює (гра перезапуститься, спершу збережіться)", UpdateVersion());
    else if (st == 2) wsprintfW(t, en ? L"Downloading version %S..." : L"Завантажується версія %S...", UpdateVersion());
    else if (st == 3) wsprintfW(t, en ? L"Version %S is installed, restarting" : L"Версію %S встановлено, перезапуск", UpdateVersion());
    else lstrcpyW(t, en ? L"The update failed: F9 tries again" : L"Оновлення не вдалося: F9 пробує ще раз");
    return true;
}

// The settings the home page shows when the player has pinned none, by their Ukrainian labels.
const wchar_t* const kHomeRows[4] = {L"Роздільність 3D", L"Кут огляду в грі, %", L"Вигляд кадру в грі", L"Складність (нова гра і зараз)"};
bool FindByLabel(const wchar_t* label, int* page, int* item) {
    for (int p = 0; p < kMainPages; ++p)
        for (int i = 0; !g_pages[p].about && i < g_pages[p].count; ++i)
            if (!lstrcmpW(g_pages[p].items[i].label.uk, label)) {
                *page = p;
                *item = i;
                return true;
            }
    return false;
}

// The pinned ones: [Menu] Pins, "Section.Key;Section.Key" (the ini is not in Unicode, a label would not survive it).
constexpr int kPins = 5;
Item* g_pins[kPins];
int g_pinCount = -1;  // -1 = not read yet

void PinsRead() {
    if (g_pinCount >= 0) return;
    g_pinCount = 0;
    wchar_t all[512], name[96];
    GetPrivateProfileStringW(L"Menu", L"Pins", L"", all, 512, g_paths.iniFile);
    for (const wchar_t* at = all; *at && g_pinCount < kPins;) {
        int n = 0;
        while (at[n] && at[n] != L';') ++n;
        for (int p = 0; p < kMainPages; ++p)
            for (int i = 0; !g_pages[p].about && i < g_pages[p].count && g_pinCount < kPins; ++i) {
                Item& it = g_pages[p].items[i];
                if (!it.key || !it.section || lstrlenW(it.key) + lstrlenW(it.section) > 90) continue;
                wsprintfW(name, L"%s.%s", it.section, it.key);
                if (lstrlenW(name) != n || Pinned(it)) continue;
                int k = 0;
                while (k < n && name[k] == at[k]) ++k;
                if (k == n) g_pins[g_pinCount++] = &it;
            }
        at += n;
        if (*at) ++at;
    }
}
bool Pinned(const Item& it) {
    PinsRead();
    for (int i = 0; i < g_pinCount; ++i)
        if (g_pins[i] == &it) return true;
    return false;
}
void PinToggle(const Item& it) {
    if (!it.key || !it.section || SideWindow()) return;
    const wchar_t* name = Loc(Tx(it.label));
    if (Pinned(it)) {
        int n = 0;
        for (int i = 0; i < g_pinCount; ++i)
            if (g_pins[i] != &it) g_pins[n++] = g_pins[i];
        g_pinCount = n;
        ShowNotice(L"Прибрано з головної", L"Off the Home page", name, name, 3);
    } else if (g_pinCount >= kPins) {
        ShowNotice(L"На головній уже п'ять", L"Home holds five already", L"Спершу приберіть одне: P на ньому.", L"Take one off first: P on it.", 4);
        return;
    } else {
        g_pins[g_pinCount++] = const_cast<Item*>(&it);
        ShowNotice(L"Закріплено на головній", L"Pinned to the Home page", name, name, 3);
    }
    wchar_t all[512] = L"";
    for (int i = 0; i < g_pinCount; ++i) {
        if (lstrlenW(all) + lstrlenW(g_pins[i]->section) + lstrlenW(g_pins[i]->key) + 3 >= 512) break;
        if (i) lstrcatW(all, L";");
        lstrcatW(all, g_pins[i]->section);
        lstrcatW(all, L".");
        lstrcatW(all, g_pins[i]->key);
    }
    WritePrivateProfileStringW(L"Menu", L"Pins", g_pinCount ? all : nullptr, g_paths.iniFile);
    Log("menu: pinned to the home page: %d", g_pinCount);
}
// The n-th setting of the home page.
bool HomeSetting(int n, int* page, int* item) {
    PinsRead();
    if (!g_pinCount) return n < 4 && FindByLabel(kHomeRows[n], page, item);
    if (n >= g_pinCount) return false;
    for (int p = 0; p < kMainPages; ++p)
        if (!g_pages[p].about && g_pins[n] >= g_pages[p].items && g_pins[n] < g_pages[p].items + g_pages[p].count) {
            *page = p;
            *item = (int)(g_pins[n] - g_pages[p].items);
            return true;
        }
    return false;
}
int HomeSettings() {
    PinsRead();
    return g_pinCount ? g_pinCount : 4;
}

void HomeRow(int row, bool) {
    int page, item;
    if (row == 0) g_open = false;
    else if (row == HomeSettings() + 1) AskRestart();
    else if (HomeSetting(row - 1, &page, &item)) OpenSetting(page, item);
}
void GoPage(int page, bool) { SelectPage(page); }
void GoPhoto(int, bool) { StudioOpen(); }
void GoQuests(int, bool) { MsOpen(); }

// A tile: a picture (or a plain ground) with a title and a line at its bottom.
void Tile(const wchar_t* title, const wchar_t* text, float x, float y, float w, float h, const wchar_t* picture, float px, float py, int titlePx, int textPx,
          float insetX, float insetY, HitFn run, int arg) {
    const bool focus = HitAdd(x, y, w, h, run, arg);
    if (picture) {
        MenuPicture(picture, x, y, w, h, px, py);
        const float shade = h > 200 ? 170.f : 110.f;
        FillGradient(x, y + h - shade, w, shade, Alpha(kBg, 0), Alpha(kBg, 0xE6), false);
    } else {
        FillRect(x, y, w, h, focus ? kCap : kTile);
    }
    if (focus) Outline(x - 5, y - 5, w + 10, h + 10, 3, kLight);
    const float room = w - 2 * insetX, line = (float)textPx * 1.3f, bottom = y + h - insetY;
    DrawFitted(text, x + insetX, MidY(bottom - line / 2, textPx), kHintText, textPx, room);
    DrawFitted(title, x + insetX, MidY(bottom - line - (float)titlePx * 0.53f, titlePx), kWhite, titlePx, room, kTitle);
}

void DrawHome(int context) {
    const bool en = g_cfg.language == 1;
    HitsBegin(context);
    g_aboutDrawnAt = GetTickCount();
    wchar_t line[200];
    u32 color = 0xFFC9C9CC;
    DrawText(L"UltimateFIX", 56, 98, kWhite, 72, kHeavy);
    if (!UpdateLine(line, &color)) {
        const int fps = g_frameMs > 0.1f ? (int)(1000.f / g_frameMs + 0.5f) : 0;
        if (fps) wsprintfW(line, en ? L"Version %S. The game runs at %d fps." : L"Версія %S. Гра працює на %d к/с.", kVersion, fps);
        else wsprintfW(line, en ? L"Version %S" : L"Версія %S", kVersion);
    }
    DrawFitted(line, 56, 184, color, 17, 700);

    const bool wait = PendingCount() || ModsChanged();
    const int last = HomeSettings() + 1, rows = wait ? last + 1 : last;
    const float h = rows <= 5 ? 44.f : rows == 6 ? 40.f : 35.f;
    for (int i = 0; i < rows; ++i) {
        const float y = 222 + (float)i * h, centre = y + h / 2;
        const bool sel = HitAdd(40, y, 560, h, HomeRow, i, kHitList);
        if (sel) FillRect(40, y, 560, h, kLight);
        const u32 text = sel ? kInk : i == last ? kWarn : kText;
        if (i == 0) {
            TextMid(en ? L"Back to the game" : L"Повернутися до гри", 56, centre, text, 17, kSemibold);
        } else if (i == last) {
            TextMid(en ? L"Restart the game" : L"Перезапустити гру", 56, centre, text, 17, kSemibold);
            if (PendingCount()) wsprintfW(line, en ? L"changes waiting: %d" : L"чекають змін: %d", PendingCount());
            else lstrcpyW(line, en ? L"the mods changed" : L"моди змінилися");
            TextRight(line, 584, centre, text, 17, kSemibold);
        } else {
            int page, item;
            if (!HomeSetting(i - 1, &page, &item)) continue;
            const Item& it = g_pages[page].items[item];
            wchar_t name[120];
            TextMid(RowName(it, name), 56, centre, text, 17, kSemibold);
            ShortValue(it, *it.value, line);
            TextRight(line, 584, centre, text, 17, kSemibold);
        }
    }
    const float w = 280, y = 478, th = 156;
    Tile(en ? L"Multiplayer" : L"Мультиплеєр", en ? L"Play together, up to 4 players" : L"Грати разом, до 4 гравців", 56, y, w, th, L"lot.jpg", 0.5f, 0.5f, 28, 15, 16, 12, GoPage, kNetLobby);
    Tile(en ? L"Photo mode" : L"Фоторежим", en ? L"Free camera, poses, filters" : L"Вільна камера, пози, фільтри", 56 + 296, y, w, th, L"scene.jpg", 0.5f, 0.5f, 28, 15, 16, 12, GoPhoto, 0);
    int on = 0;
    for (int i = 0; i < ModCount(); ++i)
        if (ModAt(i)->enabled) ++on;
    wsprintfW(line, en ? L"%d of %d on" : L"Увімкнено %d з %d", on, ModCount());
    Tile(en ? L"Mods" : L"Моди", line, 56 + 592, y, w, th, L"mods.jpg", 0.5f, 0.5f, 28, 15, 16, 12, GoPage, kMods);
    Tile(en ? L"Residents" : L"Жителі", en ? L"Who is where, and what is next" : L"Хто де зараз і куди піде", 56 + 888, y, w, th, L"residents.jpg", 0.5f, 0.3f, 28, 15, 16, 12, GoPage, kGuideResidents);
}

void DrawTools(int context) {
    const bool en = g_cfg.language == 1;
    HitsBegin(context);
    const float w = (1168 - 32) / 3.f;
    Tile(en ? L"Photo mode" : L"Фоторежим", en ? L"Free camera, poses, faces, filters. Opens in a window of its own, F6" : L"Вільна камера, пози, міміка, фільтри. Відкривається своїм вікном, F6",
         56, 172, 2 * w + 16, 264, L"emily.jpg", 0.5f, 0.08f, 44, 17, 20, 16, GoPhoto, 0);
    Tile(en ? L"Guide" : L"Довідник", en ? L"The residents' timetable, the episode and the quests" : L"Розклад жителів, епізод і завдання", 56 + 2 * (w + 16), 172, w, 264, L"guide.jpg", 0.2f, 0.5f, 32, 16, 20, 16,
         GoPage, kGuideResidents);
    Tile(en ? L"Quest editor" : L"Редактор квестів", en ? L"Quests of your own, tried in the game" : L"Власні квести й перевірка їх у грі", 56, 452, w, 160, L"quests.jpg", 0.5f, 0.5f, 32, 16, 20, 16, GoQuests, 0);
    Tile(en ? L"Cheats" : L"Читкоди", en ? L"Health, flying, money, time and weather" : L"Здоров'я, політ, гроші, час і погода", 56 + w + 16, 452, w, 160, L"heroes.jpg", 0.5f, 0.5f, 32, 16, 20, 16, GoPage, kCheatPlayer);
    Tile(en ? L"Items and cars" : L"Предмети й машини", en ? L"Get an item, place a car" : L"Дати предмет, поставити машину", 56 + 2 * (w + 16), 452, w, 160, L"car.jpg", 0.4f, 0.55f, 32, 16, 20, 16, GoPage, kCheatThings);
}

int g_langScroll = 0;
constexpr int kLangShown = 6;
bool ScrollLanguages(int by) {
    const int most = LangCount() + 2 - kLangShown, to = g_langScroll + by;
    if (to < 0 || to > (most > 0 ? most : 0)) return false;
    g_langScroll = to;
    return true;
}
void PickLanguage(int i, bool) {
    if (i < 2) SetLanguage(i);
    else if (i - 2 < LangCount()) LangSelect(LangCode(i - 2));
}

void DrawLanguages(int context) {
    const bool en = g_cfg.language == 1;
    HitsBegin(context, ScrollLanguages);
    const wchar_t* active = LangActive();
    const int count = LangCount() + 2;
    float y = 172;
    if (g_langScroll > count - 1) g_langScroll = 0;
    for (int i = g_langScroll; i < count && i < g_langScroll + kLangShown; ++i, y += 64) {
        const bool now = i < 2 ? !active[0] && g_cfg.language == i : active[0] && !lstrcmpiW(active, LangCode(i - 2));
        const bool sel = HitAdd(40, y, 736, 64, PickLanguage, i, kHitList);
        if (sel) FillRect(40, y, 736, 64, kLight);
        DrawPlain(i == 0 ? L"Українська" : i == 1 ? L"English" : LangTitle(i - 2), 56, MidY(y + 32, 36), sel ? kInk : kText, 36, kTitle);
        if (now) TextRight(en ? L"Chosen" : L"Вибрано", 760, y + 32, sel ? kInk : kText, 16);
    }
    ScrollThumb(786, 172, 64 * kLangShown, g_langScroll, kLangShown, count);
    DrawLines(en ? L"It changes at once. A translation of the menu of your own is a file in the folder UltimateFix\\lang: put it there and the language appears in this list. The language of the game itself is changed by a mod with a translation."
                 : L"Змінюється одразу. Власний переклад меню це файл у теці UltimateFix\\lang: покладіть його туди, і мова з'явиться в цьому списку. Мову самої гри змінює мод із перекладом.",
              56, y + 18, 0xFFC9C9CC, 16, 23, 704, 4, true);
}

void AboutLogs(int, bool) { OpenLogFolder(); }
// The report is written, its folder is shown and the page for a new issue opens: the player attaches the two files.
void AboutReport(int, bool) {
    WriteDiagnosticReport();
    OpenLogFolder();
    OpenWebPage(L"https://github.com/LittleBitUA/UltimateFIXDP/issues/new");
    ShowNotice(L"Опишіть проблему в браузері", L"Describe the problem in the browser", L"Додайте з відкритої теки файли ufx.log та ufx_report.txt.",
               L"Attach ufx.log and ufx_report.txt from the folder that opened.", 8);
}
void AboutSite(int, bool) { OpenWebPage(L"https://ultimatefixdp.github.io"); }

void DrawAbout(int context) {
    const bool en = g_cfg.language == 1;
    HitsBegin(context);
    g_aboutDrawnAt = GetTickCount();
    wchar_t line[200];
    wsprintfW(line, L"UltimateFIXDP %S", kVersion);
    DrawText(line, 56, 162, kWhite, 72, kHeavy);
    DrawFitted(en ? L"Dmytro Bydlov, the \"Little Bit\" team. MIT licence: use and change it freely."
                  : L"Дмитро Бидлов, команда «Little Bit». Ліцензія MIT: користуйтесь і змінюйте вільно.",
               56, 252, 0xFFDADADC, 17, 720);
    static const struct {
        Tr name, what;
    } credits[6] = {
        {{L"h714je", L"h714je"}, {L"дослідження порту й багато ідей", L"research of the port and many ideas"}},
        {{L"Cesario67", L"Cesario67"}, {L"DPStabilityFix: збереження, час, розкладка DualSense", L"DPStabilityFix: saves, timing, the DualSense layout"}},
        {{L"Behelit09", L"Behelit09"}, {L"MapFix, CrashFix і FreeCam: мапа, навігація, вільна камера", L"MapFix, CrashFix and FreeCam: map, navigation, free camera"}},
        {{L"Durante", L"Durante"}, {L"DPfix: роздільність, тіні, підміна текстур", L"DPfix: resolution, shadows, texture replacement"}},
        {{L"Kenney Input Prompts", L"Kenney Input Prompts"}, {L"іконки кнопок (CC0)", L"button icons (CC0)"}},
        {{L"Тестувальники", L"Testers"}, {L"Gold flin, Tree Fan, EliParker", L"Gold flin, Tree Fan, EliParker"}},
    };
    float y = 298;
    for (const auto& c : credits) {
        FillRect(56, y, 720, 1, kHair);
        TextMid(Tx(c.name), 56, y + 18, kText, 16, kSemibold);
        DrawFitted(Tx(c.what), 306, MidY(y + 18, 16), kMuted, 16, 470);
        y += 36;
    }
    y += 18;
    float x = 56;
    x += Button(en ? L"Report a problem" : L"Повідомити про проблему", x, y, 0, 44, kButtonLight, AboutReport) + 12;
    x += Button(en ? L"Open the log folder" : L"Відкрити теку журналів", x, y, 0, 44, kButtonGrey, AboutLogs) + 12;
    Button(L"ultimatefixdp.github.io", x, y, 0, 44, kButtonGrey, AboutSite);
    u32 color;
    if (UpdateLine(line, &color)) DrawFitted(line, 56, y + 62, color, 17, 1100);
}

// True when `size` bytes at `p` can be read: committed pages that allow reading, over the whole range. The Story page reads
// the game's memory through pointers the game made; before a game is started they may be null or point nowhere.
bool Readable(const void* p, size_t size) {
    const u8* at = (const u8*)p;
    const u8* end = at + size;
    if (!p || end < at) return false;
    const DWORD readable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    while (at < end) {
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery(at, &mbi, sizeof(mbi))) return false;
        if (mbi.State != MEM_COMMIT || !(mbi.Protect & readable) || (mbi.Protect & PAGE_GUARD)) return false;
        at = (const u8*)mbi.BaseAddress + mbi.RegionSize;
    }
    return true;
}

// Reads the game's story state (story.h) without calling or changing anything of the game. 0 = read, 1 = the game has not set
// its data up yet, 2 = the game's code is not the one the offsets were taken from.
int ReadStory(StoryState* out) {
    static int sitesOk = -1;
    if (sitesOk < 0) {
        sitesOk = 1;
        for (const SiteDef& site : kStorySites)
            if (!BytesMatch(site.va, site.bytes, site.len)) {
                sitesOk = 0;
                Log("story: %s at %08X differs from DP.exe 1.01b, the Story page stays empty", site.name, site.va);
            }
    }
    if (!sitesOk) return 2;
    constexpr u32 kEventCorePtrVa = 0x00BD9FE8;  // CEvCore, the script interpreter that owns the flags (getter FUN_00408960)
    const u8* game = *(const u8* volatile*)(uintptr_t)kGameManagerPtrVa;
    const u8* core = *(const u8* volatile*)(uintptr_t)kEventCorePtrVa;
    if (!Readable(game, kStoryGameSpan) || !Readable(core, 0x12B8)) return 1;
    StoryView view;
    view.game = game;
    view.flags = *(const u8* const volatile*)(core + 0x3C);
    view.flagBytes = *(const volatile u32*)(core + 0x40);
    const u8* project = *(const u8* const volatile*)(core + 0x12AC);
    view.groups = *(const u8* const volatile*)(core + 0x12B4);
    if (view.flagBytes == 0 || view.flagBytes > 0x10000 || !Readable(view.flags, view.flagBytes) || !Readable(project, 0x1C)) return 1;
    view.groupCount = *(const volatile u32*)(project + 0x18);
    if (view.groupCount == 0 || view.groupCount > 0x400 || !Readable(view.groups, view.groupCount * kStoryGroupSize)) return 1;
    view.destAllowed = (const u8*)(uintptr_t)kStoryDestTableVa;
    StoryDecode(view, out);
    return 0;
}

// The Story page: what the game itself keeps about the progress, shown and nothing more.
// The town's story destinations by number (docs/engine/14_destinations.md: named by the event names and the dialogue around
// every script command 0xAC that raises them; numbers no text names are left out and stay numbers).
struct DestinationName {
    int index;
    const wchar_t* uk;
    const wchar_t* en;
};
const DestinationName kDestinations[] = {
    {1, L"відділок шерифа", L"the sheriff's department"},
    {2, L"лікарня", L"the hospital"},
    {3, L"лісовий парк", L"the Forest Park"},
    {4, L"лісопилка", L"the lumbermill"},
    {5, L"театр", L"the playhouse"},
    {6, L"готель", L"the hotel"},
    {7, L"галерея", L"the gallery"},
    {8, L"закусочна A&G", L"the A&G Diner"},
    {10, L"бар зі сценою (Carol)", L"Carol's bar"},
    {11, L"ферма White Spruce", L"White Spruce Farm"},
    {12, L"бар (Richard)", L"Richard's bar"},
    {13, L"маєток (Harry)", L"Harry's mansion"},
    {15, L"кладовище", L"the graveyard"},
    {17, L"лісовий парк", L"the Forest Park"},
    {20, L"дім (George)", L"George's house"},
    {31, L"дім (Thomas, Carol)", L"Thomas and Carol's house"},
    {33, L"дім (Becky)", L"Becky's house"},
    {67, L"театр", L"the playhouse"},
    {71, L"закусочна A&G, задній двір", L"the A&G Diner, back yard"},
};

// The name of a destination, or null. The finale's zone 49 writes the same group: there number 1 is the clock tower.
const wchar_t* DestinationText(int index, bool en) {
    const u8* game = *(const u8* volatile*)(uintptr_t)kGameManagerPtrVa;
    if (index == 1 && Readable(game + 0x834FE0, 4) && *(const volatile int*)(game + 0x834FE0) == 49) return en ? L"the clock tower" : L"годинникова вежа";
    for (const DestinationName& d : kDestinations)
        if (d.index == index) return en ? d.en : d.uk;
    return nullptr;
}

void DrawStory(int context) {
    const bool en = g_cfg.language == 1;
    HitsBegin(context);
    StoryState st = {};
    const int result = ReadStory(&st);
    const float x = 56, w = 680;
    if (result) {
        DrawLines(result == 1 ? (en ? L"The game has not set its story data up yet. Open this page while playing."
                                    : L"Гра ще не підготувала дані сюжету. Відкрийте цю сторінку під час гри.")
                              : (en ? L"This DP.exe keeps its story data elsewhere, so the page stays empty (see UltimateFix\\ufx.log)."
                                    : L"Цей DP.exe тримає дані сюжету в інших місцях, тому сторінка порожня (див. UltimateFix\\ufx.log)."),
                  x, 180, kText, 17, 24, w, 4, true);
        return;
    }
    wchar_t line[400];
    DrawText(en ? L"Episode" : L"Епізод", x, 180, 0xFFC9C9CC, 16);
    if (st.episode > 0) wsprintfW(line, en ? L"Episode %d, chapter %d" : L"Епізод %d, розділ %d", st.episode, st.chapter);
    else lstrcpyW(line, en ? L"Before the first episode" : L"Ще до першого епізоду");
    DrawText(line, x, 198, kWhite, 56, kHeavy);
    float y = 282;
    auto row = [&](const wchar_t* label, int lines) {
        FillRect(x, y, w, 1, kHair);
        DrawText(label, x, MidY(y + 26, 17), 0xFFC9C9CC, 17);
        const int used = DrawLines(line, x + 230, MidY(y + 26, 17), kText, 17, 23, w - 230, lines, true, kSemibold);
        y += 52 + 23.f * (float)(used > 1 ? used - 1 : 0);
    };
    if (!st.destKnown) {
        lstrcpyW(line, en ? L"No data in the game" : L"Немає даних у грі");
    } else if (st.destIndex < 0) {
        lstrcpyW(line, en ? L"No story place in the town right now" : L"Зараз у місті немає сюжетного місця");
    } else {
        const u8* t = st.destWindow;
        const wchar_t* place = DestinationText(st.destIndex, en);
        int n = place ? wsprintfW(line, L"%s", place) : wsprintfW(line, en ? L"story place %d" : L"сюжетне місце № %d", st.destIndex);
        if (t[0] | t[1] | t[2] | t[3]) n += wsprintfW(line + n, en ? L", from %02d:%02d to %02d:%02d" : L", з %02d:%02d до %02d:%02d", t[0], t[1], t[2], t[3]);
        else n += wsprintfW(line + n, en ? L", at any time" : L", у будь-який час");
        if (st.destActive > 1) wsprintfW(line + n, en ? L" (active in all: %d)" : L" (усього активних: %d)", st.destActive);
    }
    row(en ? L"Current destination" : L"Поточна ціль", 2);
    int yards = 0;
    const int points = WaypointObjectives(&yards);
    if (points >= 0) {  // not with the waypoint switched off
        if (points > 0) wsprintfW(line, en ? L"%d on the map, the first is %d yards away" : L"%d на мапі, до першої %d ярдів", points, yards);
        else lstrcpyW(line, en ? L"none on the game's map right now" : L"зараз на мапі гри немає");
        row(en ? L"Objective points" : L"Точки цілі", 2);
    }
    if (st.sideKnown) wsprintfW(line, en ? L"Done %d of %d, taken %d" : L"Виконано %d з %d, узято %d", st.sideDone, kStorySideQuests, st.sideTaken);
    else lstrcpyW(line, en ? L"No data in the game" : L"Немає даних у грі");
    row(en ? L"Side quests" : L"Побічні завдання", 1);
    if (st.sideKnown && st.sideOpenCount) {
        int n = wsprintfW(line, en ? L"numbers " : L"номери ");
        for (int i = 0; i < st.sideOpenCount; ++i) n += wsprintfW(line + n, i ? L", %d" : L"%d", st.sideOpen[i]);
        row(en ? L"Taken, not done yet" : L"Узяті, ще не виконані", 3);
    }
    wsprintfW(line, en ? L"raised %d of %d" : L"піднято %d з %d", st.flagsRaised, st.flagsTotal);
    row(en ? L"Story flags" : L"Сюжетні прапори", 1);
    FillRect(x, y, w, 1, kHair);
    DrawText(st.finished ? (en ? L"The game has been finished. This page only shows, nothing is changed here." : L"Гру вже пройдено. Лише перегляд: тут нічого не змінюється.")
                         : (en ? L"This page only shows, nothing is changed here." : L"Лише перегляд: тут нічого не змінюється."),
             x, y + 16, 0xFFC9C9CC, 16);
}

// The question of g_confirm (restore defaults, restart the game) over the whole picture.
void DrawConfirm() {
    const bool en = g_cfg.language == 1, restart = g_confirm == kConfirmRestart;
    FillRect(0, 0, 1280, 720, 0xA0000000);
    FillRect(kConfirmX, kConfirmY, kConfirmW, kConfirmH, kRaised);
    const wchar_t* title = restart          ? (en ? L"Restart the game now?" : L"Перезапустити гру зараз?")
                           : g_confirm == 2 ? (en ? L"Restore the defaults of ALL settings?" : L"Повернути типові значення ВСІХ налаштувань?")
                                            : (en ? L"Restore the defaults of this page?" : L"Повернути типові значення цієї сторінки?");
    DrawFitted(title, kConfirmX + 28, kConfirmY + 18, kWhite, 34, kConfirmW - 56, kTitle);
    DrawLines(restart ? (en ? L"The game closes and starts again in a few seconds. Progress since the last save is lost: save first."
                            : L"Гра закриється й за кілька секунд запуститься знову. Незбережений прогрес пропаде: спершу збережіться.")
                      : (en ? L"Your current values will be replaced. This cannot be undone." : L"Ваші поточні значення буде замінено. Скасувати це не вийде."),
              kConfirmX + 28, kConfirmY + 70, kMuted, 16, 23, kConfirmW - 56, 2, true);
    const wchar_t* yes = restart ? (en ? L"Restart" : L"Перезапустити") : (en ? L"Restore" : L"Повернути");
    const wchar_t* no = restart ? (en ? L"Not now" : L"Пізніше") : (en ? L"Keep mine" : L"Лишити мої");
    ButtonFace(yes, ConfirmButtonX(0), kConfirmY + kConfirmBtnTop, kConfirmBtnW, kConfirmBtnH, kButtonRed, g_confirmFocus == 0);
    ButtonFace(no, ConfirmButtonX(1), kConfirmY + kConfirmBtnTop, kConfirmBtnW, kConfirmBtnH, kButtonGrey, g_confirmFocus == 1);
}

// The card of g_helpOpen: the chosen setting's whole name and description (scrolled by HelpInput) and its facts. Solid: the
// list must not show through the text.
void DrawHelpCard(const Item& it) {
    const bool en = g_cfg.language == 1;
    const float x = kHelpX + 40, w = kHelpW - 80;
    constexpr float kLineH = 25;
    wchar_t made[512];
    const wchar_t* hint = HintText(it, made);
    Fact facts[5];
    const int n = Facts(it, facts);
    const int total = hint ? DrawLines(hint, 0, 0, 0, 17, kLineH, w, 999, false) : 0;
    const float head = 26 + 38.f * (float)DrawLines(Tx(it.label), 0, 0, 0, 34, 38, w, 2, false, kTitle) + 14, foot = n ? 96.f : 30.f;
    g_helpH = head + kLineH * (float)(total ? total : 1) + foot;
    if (g_helpH > kHelpMost) g_helpH = kHelpMost;
    int visible = (int)((g_helpH - head - foot) / kLineH + 0.01f);
    if (visible < 1) visible = 1;
    g_helpMax = total > visible ? total - visible : 0;
    g_helpPage = visible > 1 ? visible - 1 : 1;  // one line stays in sight across a page
    if (g_helpScroll > g_helpMax) g_helpScroll = g_helpMax;
    FillRect(0, 0, 1280, 720, 0x90000000);
    FillRect(kHelpX, kHelpY, kHelpW, g_helpH, kRaised);
    DrawLines(Tx(it.label), x, kHelpY + 26, kWhite, 34, 38, w, 2, true, kTitle);
    const float y = kHelpY + head;
    if (hint) DrawLinesEx(hint, x, y, kText, 17, kLineH, w, g_helpScroll, visible, true, nullptr, 0);
    else DrawText(en ? L"No description." : L"Опису немає.", x, y, kFaint, 17);
    ScrollThumb(kHelpX + kHelpW - 20, y, kLineH * (float)visible, g_helpScroll, visible, total);
    if (n) {
        const float factsY = kHelpY + g_helpH - 66;
        FillRect(x, factsY - 14, w, 1, kHair);
        DrawFacts(facts, n, x, factsY, x + w);
    }
    if (SideWindow()) DrawHint(L"B", L"Esc", en ? L"Close" : L"Закрити", kHelpX, kHelpY + g_helpH + 28, -1);  // the pages have it at the bottom
}

// A key's name for a hint (the photo page's key line, the strip of the flying camera): F1..F24, a letter or a digit. Anything
// else is left out of the hint (false, `out` empty).
bool KeyLabel(int vk, wchar_t* out) {
    if (vk >= VK_F1 && vk <= VK_F24) {
        wsprintfW(out, L"F%d", vk - VK_F1 + 1);
        return true;
    }
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) {
        out[0] = (wchar_t)vk;
        out[1] = 0;
        return true;
    }
    out[0] = 0;
    return false;
}

const Tr kStudioTabs[kStudioPages] = {{L"Камера", L"Camera"}, {L"Картинка", L"Picture"}, {L"Костюми", L"Suits"}, {L"Анімації", L"Motions"}, {L"Спавнер", L"Spawner"}};
const Tr kEditorTabs[kEditorPages] = {{L"Квест", L"Quest"}, {L"Перевірка", L"Test"}};

// The window of the photo mode or the quest editor: tabs, the rows, the description of the chosen one.
void DrawSide() {
    const bool en = g_cfg.language == 1;
    for (int who = g_editor ? 2 : 1; who <= 2; ++who) {  // what the mouse can take wears the mark
        float pos[3], yaw;
        if (who == 1 ? YorkSpot(pos, &yaw) : DollSpot(pos, &yaw)) DrawGizmo(g_drag.who == who ? g_drag.pos : pos, g_dragHover == who, g_dragHover == who ? g_dragHoverAxis : 0);
    }
    FillRect(kWindowX, 0, kWindowW, 720, Alpha(kBg, 0xEB));
    TextMid(g_editor ? (en ? L"Quest editor" : L"Редактор квестів") : (en ? L"Photo mode" : L"Фоторежим"), 880, 37, 0xFFC9C9CC, 16, kSemibold);
    DrawIcon(kIconClose, 1238, 29, 16, kText);
    HotAdd(1224, 21, 44, 32, kActBack);
    const Tr* tabs = g_editor ? kEditorTabs : kStudioTabs;
    const int count = PageN();
    int px = 19;
    float gap = 13, total = 0;
    for (;; --px) {
        total = 0;
        for (int i = 0; i < count; ++i) total += TextWidth(Tx(tabs[i]), px, kTitle);
        if (total + gap * (float)(count - 1) <= 376 || px <= 13) break;
    }
    float x = 880;
    for (int i = 0; i < count; ++i) {
        const float w = TextMid(Tx(tabs[i]), x, 76, PageLo() + i == g_page ? kWhite : kFaint, px, kTitle);
        HotAdd(x - gap / 2, 54, w + gap, 44, kActPage, PageLo() + i);
        x += w + gap;
    }
    DrawList();

    const Item* it = Chosen();
    const float y = 603;
    if (DrawNoticeInBox(872, 596, 392, 104, g_page * 100000 + g_sel)) {
        // the description comes back when the notice is over
    } else if (it) {
        wchar_t made[512];
        const wchar_t* hint = HintText(*it, made);
        FillRect(880, y, 376, 1, kHair);
        if (hint) DrawLinesEx(hint, 880, y + 12, kMuted, 15, 20, 376, 0, 4, true, g_padMode ? L" R3" : L" F1", kText);
    }

    wchar_t shot[8] = L"";
    KeyLabel(g_cfg.screenshotKey, shot);
    if (g_studio) {  // the shutter, and beside it what hides the window and what takes the picture
        const wchar_t *hide = en ? L"Hide the panel" : L"Сховати панель", *take = en ? L"Picture" : L"Знімок";
        const float w0 = DrawHint(L"Y", L"F10", hide, 0, 0, -1, false) - 24 + 28, w1 = DrawHint(L"RT", shot, take, 0, 0, -1, false) - 24 + 28;
        const float left = SnapWhole((kWindowX - w0 - w1 - 64 - 44) / 2), centre = 664;
        FillRect(left, centre - 19, w0, 38, Alpha(kBg, 0xCC));
        DrawHint(L"Y", L"F10", hide, left + 14, centre, kActHide);
        FillRoundFramed(left + w0 + 22, centre - 32, 64, 64, 32, kAccent, kLight, 4);
        HotAdd(left + w0 + 22, centre - 32, 64, 64, kActShot);
        const float x1 = left + w0 + 22 + 64 + 22;
        FillRect(x1, centre - 19, w1, 38, Alpha(kBg, 0xCC));
        DrawHint(L"RT", shot, take, x1 + 14, centre, kActShot);
    }
    if (g_dragHover) {
        const wchar_t* who = g_dragHover == 1 ? (en ? L"York" : L"Йорк") : g_editor ? (en ? L"Quest character" : L"Персонаж квесту") : (en ? L"Character" : L"Персонаж");
        const wchar_t* how = en ? L"drag: move   Shift: up and down   wheel: turn" : L"тягніть: рухати   Shift: вгору й униз   колесо: повернути";
        const float w = TextWidth(how, 15) + 32, left = SnapWhole((kWindowX - w) / 2);
        FillRect(left, 556, w, 56, Alpha(kBg, 0xD8));
        DrawText(who, left + 16, 562, kWhite, 16, kSemibold);
        DrawText(how, left + 16, 585, kMuted, 15);
    }
    if (g_helpOpen && it) DrawHelpCard(*it);
    if (g_confirm) DrawConfirm();
}

// The darkening over the game, by what the page needs; [Menu] Opacity makes it stronger or weaker (80 is as designed).
u32 Dark(float a) {
    a = a * (float)g_cfg.menuOpacity / 80.f;
    return Alpha(kBg, (u32)((a > 0.97f ? 0.97f : a) * 255.f));
}
constexpr float kFarDark = 0.62f;  // the right side: the whole game is dark, yet a changed colour can still be seen there
void DrawGround() {
    const Page& pg = g_pages[g_page];
    if (g_choosing) {
        FillRect(0, 0, 1280, 720, Dark(0.05f));
    } else if (g_page == kHome) {
        FillGradient(0, 0, 486, 720, Dark(0.92f), Dark(0.8f), true);
        FillGradient(486, 0, 359, 720, Dark(0.8f), Dark(kFarDark), true);
        FillRect(845, 0, 435, 720, Dark(kFarDark));
    } else if (!pg.about || g_page == kMods || g_page == kModsAdd || SectionOf(g_page) == SectionOf(kNetLobby)) {
        FillGradient(0, 0, 640, 720, Dark(0.94f), Dark(0.88f), true);
        FillGradient(640, 0, 282, 720, Dark(0.88f), Dark(kFarDark), true);
        FillRect(922, 0, 358, 720, Dark(kFarDark));
    } else {
        FillRect(0, 0, 1280, 720, Dark(0.8f));
    }
    FillGradient(0, 0, 1280, 90, Dark(0.9f), Dark(0.55f), false);
    FillGradient(0, 90, 1280, 100, Dark(0.55f), Dark(0), false);
    FillGradient(0, 560, 1280, 130, Dark(0), Dark(0.92f), false);
    FillRect(0, 690, 1280, 30, Dark(0.92f));
}

// The sections, the search and the tabs under them. The gaps and then the letters shrink when a translation is long.
void DrawTop() {
    const bool en = g_cfg.language == 1;
    const float centre = 46;
    const wchar_t* search = en ? L"Search" : L"Пошук";
    const float sw = TextWidth(search, 17), sx = 1224 - sw - 28;
    const wchar_t *before = g_padMode ? L"LB" : L"Q", *after = g_padMode ? L"RB" : L"E";
    auto cap = [&](const wchar_t* key, float x, bool draw) {
        return g_padMode ? PadToken(key, 2, x, MidY(centre, 16), 16, draw) : PadCap(key, false, x, MidY(centre, 16), 16, draw);
    };
    const float caps = cap(before, 0, false) + cap(after, 0, false);
    int px = 17;
    float gap = 28, names = 0;
    for (;; --px) {
        names = 0;
        for (const Group& g : kGroups) names += TextWidth(Tx(g.name), px, kSemibold);
        gap = (sx - 24 - 56 - caps - names) / (float)(kSections + 1);
        if (gap >= 14 || px <= 13) break;
    }
    if (gap > 28) gap = 28;
    float x = 56 + cap(before, 56, true) + gap;
    const int now = SectionOf(g_page);
    for (int i = 0; i < kSections; ++i) {
        const float w = TextMid(Tx(kGroups[i].name), x, centre, i == now ? kWhite : kMuted, px, kSemibold);
        if (i == now) FillRect(x, 62, w, 3, kAccentText);
        HotAdd(x - gap / 2, 24, w + gap, 44, kActPage, kGroups[i].first);
        x += w + gap;
    }
    cap(after, x, true);
    DrawIcon(kIconSearch, sx, centre - 9, 18, 0xFFC9C9CC);
    TextMid(search, sx + 28, centre, 0xFFC9C9CC, 17);
    HotAdd(sx - 12, 24, sw + 52, 44, kActSearch);
    if (g_choosing) return;

    const Group& g = kGroups[now];
    if (!g.tabs) return;
    float right = 1224;
    if (!g_pages[g_page].about && !CheatPage(g_page)) {
        const wchar_t* filters[3] = {en ? L"Basic" : L"Основне", en ? L"All" : L"Усе", en ? L"Changed" : L"Змінені"};
        for (int i = 2; i >= 0; --i) {
            const float w = TextWidth(filters[i], 16, kSemibold);
            TextMid(filters[i], right - w, 120, i == g_filter ? kWhite : kFaint, 16, kSemibold);
            HotAdd(right - w - 9, 98, w + 18, 44, kActFilter, i);
            right -= w + 18;
        }
        right -= 12;
    }
    px = 34;
    for (;; --px) {
        names = 26.f * (float)(g.count - 1);
        for (int i = 0; i < g.count; ++i) names += TextWidth(Tx(g.tabs[i]), px, kTitle);
        if (56 + names <= right || px <= 20) break;
    }
    x = 56;
    for (int i = 0; i < g.count; ++i) {
        const float w = TextMid(Tx(g.tabs[i]), x, 120, g.first + i == g_page ? kWhite : kFaint, px, kTitle);
        HotAdd(x - 13, 96, w + 26, 48, kActPage, g.first + i);
        x += w + 26;
    }
}

void Draw() {
    SetOverlayFade(g_openAlpha, 0.f);
    g_hotCount = 0;
    if (!g_rowCount && !g_pages[g_page].about) BuildRows();
    if (SideWindow()) {
        DrawSide();
        return;
    }
    if (g_searching) {
        DrawSearch();
        return;
    }
    const Page& pg = g_pages[g_page];
    DrawGround();
    DrawTop();
    if (pg.about) {
        static int context = 0;
        if (g_pageFresh) context += 100;  // opened just now: its first control has the focus
        g_pageFresh = false;
        pg.draw(context + g_page);
        DrawHints();
        DrawNoticeBelow(640, 150, 760);
        if (g_confirm) DrawConfirm();  // the restart is asked on these pages too
        return;
    }
    const Item* it = Chosen();
    if (g_choosing && it) {
        DrawChoices(*it);
        DrawHints();
        DrawNoticeBelow(412, 100, 640);
        return;
    }
    DrawList();
    // The answer to a button of the page stands over the card for its few seconds; another row chosen ends it early.
    const bool notice = DrawNoticeInBox(kCardX, 168, kCardW, 100, g_page * 100000 + g_sel);
    g_cardH = 0;
    if (it) DrawCard(*it, notice ? 350.f : 462.f);
    if (g_helpOpen && it) DrawHelpCard(*it);
    DrawHints();
    if (g_confirm) DrawConfirm();
}

// --- hooks that keep the game from seeing input while the menu is open --------------------------------------
SHORT(WINAPI* r_GetAsyncKeyState)(int) = nullptr;
BOOL(WINAPI* r_GetKeyboardState)(PBYTE) = nullptr;
BOOL(WINAPI* r_GetCursorPos)(LPPOINT) = nullptr;
BOOL(WINAPI* r_SetCursorPos)(int, int) = nullptr;
MMRESULT(WINAPI* r_joyGetPosEx)(UINT, LPJOYINFOEX) = nullptr;
int(WINAPI* r_ShowCursor)(BOOL) = nullptr;

// True while the Esc that closed the menu is still held (it is cleared once the key is up). The game saw Esc as up the
// whole time the menu was open, so the same press would reach it as a new one (its own pause or back action).
bool g_hintArrow = false;  // the start card shows the mouse arrow: the game must not take the cursor away
bool g_hintOver = false;   // and the arrow is over the card, or a click on it is still held: the button is not the game's
bool SwallowEsc() {
    if (g_swallowEsc && (r_GetAsyncKeyState(VK_ESCAPE) & 0x8000) == 0) g_swallowEsc = false;
    return g_swallowEsc;
}
// The right mouse button of a peek, when F10 or the pad's pair closed the menu while it was still held: the game would aim.
bool SwallowRmb() {
    if (g_swallowRmb && (r_GetAsyncKeyState(VK_RBUTTON) & 0x8000) == 0) g_swallowRmb = false;
    return g_swallowRmb;
}

// The game asks for the keys even when another window is in front, and acted on them there (Enter, issue #23): while our
// process does not own the foreground window it is told nothing is pressed. Looked up at most once per millisecond tick.
bool GameInFront() {
    if (g_twoRole == 2) return TwoInputFront();
    if (g_twoRole == 1 && g_padSeenAt) return false;  // two windows: the keys are the other one's (without a pad they stay here)
    static DWORD at = 0;
    static bool front = true;
    const DWORD now = GetTickCount();
    if (now != at) {
        at = now;
        DWORD pid = 0;
        HWND w = GetForegroundWindow();
        front = w && GetWindowThreadProcessId(w, &pid) && pid == GetCurrentProcessId();
    }
    return front;
}

SHORT WINAPI H_GetAsyncKeyState(int vk) {
    if (!GameInFront()) return 0;
    if (g_open || FreeCamBlocksInput() || NetChatBlocksInput()) return 0;
    if (vk == VK_ESCAPE && g_swallowEsc) {
        SwallowEsc();
        return 0;  // also the first call after the release: its "pressed since the last call" bit belongs to the old press
    }
    if (vk == VK_RBUTTON && g_swallowRmb) {
        SwallowRmb();
        return 0;
    }
    if (vk == VK_LBUTTON && g_hintOver) return 0;
    return r_GetAsyncKeyState(vk);
}

BOOL WINAPI H_GetKeyboardState(PBYTE state) {
    if (GameInFront() && !g_open && !FreeCamBlocksInput() && !NetChatBlocksInput()) {
        BOOL ok = r_GetKeyboardState(state);
        if (ok && SwallowEsc()) state[VK_ESCAPE] = 0;
        if (ok && SwallowRmb()) state[VK_RBUTTON] = 0;
        if (ok && g_hintOver) state[VK_LBUTTON] = 0;
        return ok;
    }
    for (int i = 0; i < 256; ++i) state[i] = 0;
    return TRUE;
}

BOOL WINAPI H_GetCursorPos(LPPOINT p) {
    const bool others = g_twoRole == 1 && g_padSeenAt;  // the mouse is the other window's
    if (!g_open && !FreeCamBlocksInput() && !others) return r_GetCursorPos(p);
    RECT r;
    HWND w = GameWindowHandle();
    if (!w || !GetWindowRect(w, &r)) return r_GetCursorPos(p);
    p->x = (r.left + r.right) / 2;  // the game believes the mouse rests in the middle: no camera spin
    p->y = (r.top + r.bottom) / 2;
    return TRUE;
}

// The game calls ShowCursor(FALSE) twice every frame while it has the focus (TRUE in the background). Passed through,
// the Windows counter ran without limit (hundreds of thousands below zero after an hour), and showing the cursor for
// the menu then took as many calls in one frame. Only a change of visibility is passed on, so the counter stays near 0.
// While the menu is open the game's calls are ignored; we keep the counter at zero (cursor visible) ourselves.
bool g_cursorHidden = false;  // where our calls left the real counter: below zero (hidden) or not

int WINAPI H_ShowCursor(BOOL show) {
    if (g_open || g_hintArrow) return 0;
    if ((show == FALSE) == g_cursorHidden) return g_cursorHidden ? -1 : 0;  // already as the game wants it
    int count = r_ShowCursor(show);
    g_cursorHidden = count < 0;
    return count;
}

// `arrow` false: the counter is kept the same, but no cursor image is shown (the pad drives the menu; the cursor resting in
// the middle of the panel only covered it). The next mouse move brings the arrow back (MouseFrame, g_padMode).
void EnsureCursorVisible(bool arrow) {
    int count = ShowCursor(TRUE);  // our own import, not the game's hooked one
    while (count < 0) count = ShowCursor(TRUE);
    if (count > 0) ShowCursor(FALSE);
    g_cursorHidden = false;
    SetCursor(arrow ? LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)) : nullptr);
}

BOOL WINAPI H_SetCursorPos(int x, int y) { return (g_open || g_hintArrow || FreeCamBlocksInput() || (g_twoRole == 1 && g_padSeenAt)) ? TRUE : r_SetCursorPos(x, y); }

// --- a missing pad, asked about on a worker thread ------------------------------------------------------------
// With no pad Windows answers joyGetPosEx only after it has looked through the device list: 18-62 ms per call in the
// logs, so even the half-second throttle (ThrottleMissingPad) left a hitch on the game thread twice a second. While a slot
// has no pad, a low-priority worker asks Windows about it every 500 ms and the hook answers at once with the worker's last
// result. When the worker gets an answer with a pad, the hook asks Windows itself again, on the game thread: a present
// pad answers fast and the game needs fresh data every frame. Only the result code is handed over: a failed call gives no
// pad data (the throttle has always answered with the code alone), and the data of the worker's successful call would be
// up to half a second old; the hook's own call in the same poll gets fresh data instead.
constexpr unsigned kPadSlots = 16;      // WinMM joystick ids 0..15
constexpr DWORD kPadPollMs = 500;
constexpr DWORD kPadForgetMs = 2000;    // a slot the game has not asked about for this long is left alone (the menu is open, ...)
volatile LONG g_padMissing[kPadSlots];  // 1 = the hook answers this slot from the worker (written by the game thread only)
volatile LONG g_padFlags[kPadSlots];    // the dwFlags the game asks this slot with
volatile LONG g_padAsked[kPadSlots];    // GetTickCount of the game's last question about it
// The worker's last answer: the take count in the high 16 bits (the game thread raises it each time it hands the slot over),
// the MMRESULT in the low 16. The worker stores its answer only if the count is still the one it read before its call, so
// a slow call that started before the pad came and went cannot report a stale "pad present" for the new take.
volatile LONG g_padAnswer[kPadSlots];
unsigned g_padTakes[kPadSlots];         // game thread only
volatile LONG g_padIdle = 0;            // 1 = the worker waits for g_padWake without a timeout
HANDLE g_padWake = nullptr;             // auto-reset: a slot was handed over, or the game asks again after a pause
int g_padWorker = 0;                    // 0 = not started, 1 = running, -1 = could not be started (game thread only)

DWORD WINAPI PadWorker(void*) {
    LARGE_INTEGER qf;
    QueryPerformanceFrequency(&qf);
    double total = 0, worst = 0;
    int calls = 0;
    bool said = false;
    for (;;) {
        bool any = false;
        if (*(volatile int*)&g_cfg.padPollThread) {  // switched off in the menu: the hook takes the slots back on its next poll
            for (unsigned id = 0; id < kPadSlots; ++id) {
                if (!g_padMissing[id] || GetTickCount() - (DWORD)g_padAsked[id] > kPadForgetMs) continue;
                any = true;
                const LONG before = g_padAnswer[id];
                JOYINFOEX j;
                DWORD* words = (DWORD*)&j;
                for (unsigned i = 0; i < sizeof(j) / sizeof(DWORD); ++i) words[i] = 0;
                j.dwSize = sizeof(j);
                j.dwFlags = (DWORD)g_padFlags[id];
                LARGE_INTEGER q0, q1;
                QueryPerformanceCounter(&q0);
                const MMRESULT r = r_joyGetPosEx(id, &j);
                QueryPerformanceCounter(&q1);
                InterlockedCompareExchange(&g_padAnswer[id], (LONG)(((ULONG)before & 0xFFFF0000u) | ((ULONG)r & 0xFFFFu)), before);
                const double ms = (double)(q1.QuadPart - q0.QuadPart) * 1000.0 / (double)qf.QuadPart;
                total += ms;
                if (ms > worst) worst = ms;
                if (!said && ++calls >= 4) {  // about two seconds in: the first call alone may include the driver's start-up
                    said = true;
                    const double avg = total / calls;
                    Log("input: the missing pad is polled on a worker thread (%d.%02d ms per call, %d.%02d ms at most, %d calls)", (int)avg,
                        (int)(avg * 100.0) % 100, (int)worst, (int)(worst * 100.0) % 100, calls);
                }
            }
        }
        if (any) {
            WaitForSingleObject(g_padWake, kPadPollMs);
        } else {
            // Nothing to ask: sleep until the hook hands a slot over or asks again. Should the hook look at g_padIdle just
            // before it is set, it sees it set on its next poll, a frame later.
            InterlockedExchange(&g_padIdle, 1);
            WaitForSingleObject(g_padWake, INFINITE);
            InterlockedExchange(&g_padIdle, 0);
        }
    }
}

bool StartPadWorker() {
    if (g_padWorker) return g_padWorker > 0;
    g_padWake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HANDLE t = g_padWake ? CreateThread(nullptr, 0, PadWorker, nullptr, 0, nullptr) : nullptr;
    if (!t) {
        g_padWorker = -1;
        Log("input: the pad worker thread could not be started (error %u); a missing pad is asked about on the game thread", (unsigned)GetLastError());
        return false;
    }
    SetThreadPriority(t, THREAD_PRIORITY_LOWEST);
    CloseHandle(t);
    g_padWorker = 1;
    return true;
}

// A direct call for this slot just failed: hand the slot to the worker. False when the worker is off or cannot run.
bool PadToWorker(UINT id, const JOYINFOEX* info, MMRESULT r) {
    if (id >= kPadSlots || !info || info->dwSize != sizeof(JOYINFOEX) || !g_cfg.padPollThread || r == JOYERR_NOERROR) return false;
    if (!StartPadWorker()) return false;
    InterlockedExchange(&g_padFlags[id], (LONG)info->dwFlags);
    InterlockedExchange(&g_padAsked[id], (LONG)GetTickCount());
    const ULONG take = (++g_padTakes[id] & 0x7FFFu) << 16;
    InterlockedExchange(&g_padAnswer[id], (LONG)(take | ((ULONG)r & 0xFFFFu)));  // the failure just seen, until the worker knows better
    InterlockedExchange(&g_padMissing[id], 1);
    SetEvent(g_padWake);
    return true;
}

// The answer for a slot the worker holds, at once. False (and the slot back on the game thread) when the worker has seen a
// pad or was switched off: the caller then asks Windows itself.
bool PadFromWorker(UINT id, const JOYINFOEX* info, MMRESULT* r) {
    // A call with no record or a record of the wrong size is a parameter error that Windows answers at once: it is passed on
    // and leaves the slot with the worker.
    if (id >= kPadSlots || !g_padMissing[id] || !info || info->dwSize != sizeof(JOYINFOEX)) return false;
    const MMRESULT code = (MMRESULT)((ULONG)g_padAnswer[id] & 0xFFFFu);
    if (code == JOYERR_NOERROR || !g_cfg.padPollThread) {
        InterlockedExchange(&g_padMissing[id], 0);
        return false;
    }
    InterlockedExchange(&g_padAsked[id], (LONG)GetTickCount());
    if ((DWORD)g_padFlags[id] != info->dwFlags) InterlockedExchange(&g_padFlags[id], (LONG)info->dwFlags);
    if (g_padIdle) SetEvent(g_padWake);  // the game asks again after a pause (the menu was open)
    *r = code;
    return true;
}

// With no pad Windows answers a joyGetPosEx(0) only after it has looked through the device list (cfgmgr32, kernel calls): the
// sampling profiler of this mod found 80% of the frame in ntdll because of it. A slot without a pad is asked about by the
// worker above (PadPollThread); with that off, a failed answer for pad 0 is reused for half a second (ThrottleMissingPad),
// so the slow question is asked on the game thread twice a second, not every frame. `asked`: Windows was asked on this
// thread, so the data is fresh (an answer from the worker or the throttle is only a failure code). Used by the hook for the
// game and by the menu's own read of the pad while the game is shown a neutral one.
DWORD g_padFailTick = 0;
MMRESULT g_padFailCode = JOYERR_NOERROR;

MMRESULT AskWinmm(UINT id, LPJOYINFOEX info, bool* asked) {
    MMRESULT r;
    *asked = false;
    if (PadFromWorker(id, info, &r)) return r;
    const DWORD nowTick = GetTickCount();
    if (id == 0 && g_cfg.throttleMissingPad && g_padFailCode != JOYERR_NOERROR && nowTick - g_padFailTick < 500) return g_padFailCode;
    *asked = true;
    r = r_joyGetPosEx(id, info);
    // A slot the worker takes needs no throttle: it is answered from the worker until a pad is there, and then the next poll
    // must ask Windows at once.
    const bool taken = PadToWorker(id, info, r);
    if (id == 0) {
        if (r != JOYERR_NOERROR && !taken) {
            g_padFailCode = r;
            g_padFailTick = nowTick;
        } else {
            g_padFailCode = JOYERR_NOERROR;
        }
    }
    return r;
}

// The bits of the open pair in the pad-0 data of this source, 0 when the layout of the pad is not known: on a 4-axis
// DirectInput pad (right stick on Z/R) buttons 6 and 7 are often the triggers, and aiming while firing must not open the menu.
DWORD OpenPairFor(int source) {
    if (source == kPadFromDualSense || source == kPadFromXInput) return kPadOpenPair;  // made in the Xbox layout
    if (PadIsRawSony(0)) return (1u << 8) | (1u << 9);  // a Sony pad in its own layout: Create, Options
    return PadZCarriesTriggers(0) || (g_cfg.sonyLayout && SonyPadActive()) ? kPadOpenPair : 0;  // Xbox layout, or a converted Sony pad
}

// While the menu is closed: pad 0 as the game is about to get it. The open pair asks OnFrame to open the menu, and buttons that
// opened or closed the menu are kept from the game until they are let go. The first half of the pair is held back for a
// moment (kPairWaitMs), so that Start (the game's pause) or Back does not reach the game when the other half follows; a half
// tapped alone reaches it that moment later, one held alone from then on.
constexpr DWORD kPairWaitMs = 120, kPairTapMs = 60;
DWORD g_pairPrev = 0;      // the buttons of the poll before
DWORD g_pairHeld = 0;      // the half held back now
DWORD g_pairHeldAt = 0;
DWORD g_pairTap = 0;       // a half let go while held back: shown to the game until g_pairTapUntil
DWORD g_pairTapUntil = 0;

void PadForGame(JOYINFOEX* info, int source) {
    const DWORD now = GetTickCount();
    g_padSeenAt = now | 1;
    g_padSeenSource = source;
    const DWORD b = info->dwButtons;
    const DWORD pair = g_cfg.menu && g_cfg.menuPadControl ? OpenPairFor(source) : 0;
    DWORD swallow = (DWORD)g_padSwallow;
    if (!pair) {
        g_pairHeld = g_pairTap = 0;
    } else if ((b & pair) == pair && !(swallow & pair)) {
        InterlockedExchange(&g_padOpenWanted, 1);
        swallow |= pair;
        g_pairHeld = g_pairTap = 0;
    } else {
        if (g_pairHeld && !(b & g_pairHeld)) {  // tapped alone
            g_pairTap = g_pairHeld;
            g_pairTapUntil = now + kPairTapMs;
            g_pairHeld = 0;
        } else if (g_pairHeld && now - g_pairHeldAt >= kPairWaitMs) {  // held alone: the game's
            g_pairHeld = 0;
        }
        const DWORD fresh = b & pair & ~g_pairPrev & ~swallow;
        if (!g_pairHeld && fresh && (b & pair) != pair) {
            g_pairHeld = fresh;
            g_pairHeldAt = now;
        }
    }
    g_pairPrev = b;
    swallow &= b;  // a let-go button is the game's again
    InterlockedExchange(&g_padSwallow, (LONG)swallow);
    DWORD out = b & ~swallow & ~g_pairHeld;
    if (g_pairTap) {
        if ((int)(now - g_pairTapUntil) < 0) out |= g_pairTap;
        else g_pairTap = 0;
    }
    if (out == b) return;
    info->dwButtons = out;
    int count = 0;
    for (int i = 0; i < 32; ++i) count += (out >> i) & 1;
    info->dwButtonNumber = (DWORD)count;
}

// The pad for the partner (the co-op experiment): read here, past the game's hook, from whichever source has one
bool PartnerPadImpl(float* x, float* y, u32* buttons) {
    JOYINFOEX j = {};
    j.dwSize = sizeof j;
    j.dwFlags = JOY_RETURNALL;
    bool asked = false;
    const bool ok = (g_cfg.nativeDualSense && DualSenseToJoy(&j)) || AskWinmm(0, &j, &asked) == JOYERR_NOERROR || XInputToJoy(&j);
    if (!ok) return false;
    float fx = ((float)j.dwXpos - 32767.f) / 32767.f, fy = (32767.f - (float)j.dwYpos) / 32767.f;
    if (fx * fx + fy * fy < 0.04f) fx = fy = 0.f;  // dead zone of a fifth
    *x = fx;
    *y = fy;
    *buttons = j.dwButtons;
    return true;
}

MMRESULT WINAPI H_joyGetPosEx(UINT id, LPJOYINFOEX info) {
    if (id != 0 && g_cfg.onlyFirstPad) return JOYERR_UNPLUGGED;  // the game only ever uses slot 0
    if (g_twoRole == 2) {  // two windows: the pad is the other one's
        if (id == 0) PadCapture(nullptr);
        if (!g_open) AutoInputTick(id, info, JOYERR_UNPLUGGED, r_GetAsyncKeyState);
        return JOYERR_UNPLUGGED;
    }
    // (with the partner on, the pad is the partner's: the game gets a pad at rest, as while the menu is open)
    if ((!g_open && !FreeCamBlocksInput() && !g_cfg.coopPartner) || id != 0 || !info) {
        MMRESULT r;
        int source = kPadNone;
        if (id == 0 && info && g_cfg.nativeDualSense && DualSenseToJoy(info)) {
            r = JOYERR_NOERROR;  // a DualSense read directly: no WinMM call, no conversion needed
            source = kPadFromDualSense;
        } else {
            // Only the WinMM answer is cached (AskWinmm): the XInput fallback below is cheap (it scans for a new pad once a
            // second itself) and still runs every poll, so a pad seen only through XInput does not bring the slow question back.
            static double s_ms = 0, s_worst = 0;
            static int s_calls = 0, s_cached = 0, s_logs = 0;
            LARGE_INTEGER q0, q1, qf;
            QueryPerformanceCounter(&q0);
            bool asked = false;  // Windows was asked on this thread (not answered from the worker or the throttle)
            r = AskWinmm(id, info, &asked);
            QueryPerformanceCounter(&q1);
            if (id == 0) {  // the time this poll spent on the game thread, the answers without a WinMM call included
                QueryPerformanceFrequency(&qf);
                const double ms = (double)(q1.QuadPart - q0.QuadPart) * 1000.0 / (double)qf.QuadPart;
                s_ms += ms;
                if (ms > s_worst) s_worst = ms;
                if (!asked) ++s_cached;
                if (++s_calls >= 120) {
                    if (s_logs < 6) {
                        ++s_logs;
                        const double avg = s_ms / s_calls;
                        Log("input: reading the pad takes %d.%02d ms per call on the game thread on average, %d.%02d ms at most (%d calls, %d answered without asking Windows)",
                            (int)avg, (int)(avg * 100.0) % 100, (int)s_worst, (int)(s_worst * 100.0) % 100, s_calls, s_cached);
                    }
                    s_ms = s_worst = 0;
                    s_calls = s_cached = 0;
                }
            }
            // A WinMM device without sticks in slot 0 is not the gamepad: the XInput pad, when there is one, takes its place. With
            // no XInput pad the WinMM answer stays, as before.
            bool replaced = false;
            if (r == JOYERR_NOERROR && id == 0 && info && g_cfg.xinputFallback && PadHasNoSticks(0)) {
                static bool s_said = false, s_saidNone = false;
                if (XInputToJoy(info)) {
                    replaced = true;
                    source = kPadFromXInput;
                    if (!s_said) {
                        s_said = true;
                        Log("input: the WinMM device in slot 0 reports %u axes, which is not a gamepad; the XInput pad is used instead", PadAxisCount(0));
                    }
                } else if (!s_saidNone) {
                    s_saidNone = true;
                    Log("input: the WinMM device in slot 0 reports %u axes, which is not a gamepad, and XInput has no pad: the game gets that device as it is", PadAxisCount(0));
                }
            }
            if (asked && r == JOYERR_NOERROR && info && !replaced) ConvertSonyLayout(id, info);
            if (id == 0 && r != JOYERR_NOERROR) XInputStickForget();
            if (id == 0 && r == JOYERR_NOERROR && info && !replaced && g_cfg.xinputFallback && PadZCarriesTriggers(0) && !SonyPadActive()) {
                if (g_cfg.rightStickCheck) XInputRightStick(info);
                else XInputStickForget();  // switched back on, the stick is compared afresh
            }  // xinput_input.cpp: a WinMM Xbox-layout pad whose right stick axes are described wrongly
            if (r == JOYERR_NOERROR && !replaced) source = kPadFromWinmm;
            if (r != JOYERR_NOERROR && id == 0 && g_cfg.xinputFallback && XInputToJoy(info)) {
                r = JOYERR_NOERROR;
                source = kPadFromXInput;
            }
            static bool s_fallbackOff = false;
            if (r != JOYERR_NOERROR && id == 0 && !g_cfg.xinputFallback && !s_fallbackOff) {
                s_fallbackOff = true;
                Log("input: no WinMM pad, and the XInput fallback is off ([Input] XInputFallback=0): an Xbox pad without Steam Input stays unseen");
            }
        }
        if (id == 0 && r == JOYERR_NOERROR && info && info->dwSize == sizeof(JOYINFOEX) && !g_open) PadForGame(info, source);
        if (id == 0) PadCapture(r == JOYERR_NOERROR ? info : nullptr);
        if (!g_open) AutoInputTick(id, info, (unsigned)r, r_GetAsyncKeyState);
        return r;
    }
    info->dwXpos = info->dwYpos = info->dwZpos = info->dwRpos = info->dwUpos = info->dwVpos = 0x7FFF;
    info->dwButtons = 0;
    info->dwButtonNumber = 0;
    info->dwPOV = 0xFFFF;
    PadCapture(info);
    return JOYERR_NOERROR;
}

// The menu's own read of pad 0, once per frame while it is open (the game then gets a neutral pad from the hook): the sources
// and the order of the game's read above, so the menu sees the pad the game would. `gameButtons` are the buttons in the
// layout the game gets them (they are kept from it after the menu closes, PadForGame); `raw` has them in the Xbox layout
// menupad.h reads. False: no pad.
bool ReadMenuPad(MenuPadRaw* raw, DWORD* gameButtons, int* source) {
    raw->valid = false;
    *source = kPadNone;
    if (g_twoRole == 2) return false;
    JOYINFOEX j;
    DWORD* words = (DWORD*)&j;
    for (unsigned i = 0; i < sizeof(j) / sizeof(DWORD); ++i) words[i] = 0;
    j.dwSize = sizeof(j);
    j.dwFlags = JOY_RETURNALL;
    if (g_cfg.nativeDualSense && DualSenseToJoy(&j)) {
        *source = kPadFromDualSense;
    } else {
        bool asked = false;
        const MMRESULT r = r_joyGetPosEx ? AskWinmm(0, &j, &asked) : (MMRESULT)JOYERR_UNPLUGGED;
        if (r == JOYERR_NOERROR && g_cfg.xinputFallback && PadHasNoSticks(0) && XInputToJoy(&j)) {
            *source = kPadFromXInput;  // as in the game's hook: a WinMM device without sticks is not the gamepad
        } else if (r == JOYERR_NOERROR && asked) {
            ConvertSonyLayout(0, &j);
            *source = kPadFromWinmm;
        } else if (g_cfg.xinputFallback && XInputToJoy(&j)) {
            *source = kPadFromXInput;
        }
    }
    if (!*source) return false;
    *gameButtons = j.dwButtons;
    DWORD b = j.dwButtons;
    bool zTriggers = true;  // DualSenseToJoy, XInputToJoy and ConvertSonyLayout put both triggers on Z
    if (*source == kPadFromWinmm) {
        zTriggers = PadZCarriesTriggers(0) || (g_cfg.sonyLayout && SonyPadActive());
        if (PadIsRawSony(0)) {  // SonyLayout=0: the game gets the Sony order; the menu reads it in the Xbox order (sony_layout.cpp)
            static const u8 from[10] = {1, 2, 0, 3, 4, 5, 8, 9, 10, 11};
            DWORD x = 0;
            for (int i = 0; i < 10; ++i)
                if ((b >> from[i]) & 1) x |= 1u << i;
            if (b & (1u << 6)) x |= kXbLT;
            if (b & (1u << 7)) x |= kXbRT;
            b = x;
            zTriggers = false;  // Z is the right stick there
        }
    }
    raw->valid = true;
    raw->buttons = b;
    raw->pov = (j.dwFlags & JOY_RETURNPOV) ? j.dwPOV : 0xFFFF;
    raw->x = j.dwXpos;
    raw->y = j.dwYpos;
    raw->z = j.dwZpos;
    raw->zTriggers = zTriggers;
    raw->rx = j.dwUpos;
    raw->ry = j.dwRpos;
    return true;
}

template <class F>
bool Hook(const char* dll, const char* name, F* real, void* replacement) {
    void** slot = FindImportSlot(GetModuleHandleW(nullptr), dll, name);
    if (!slot) return false;
    *real = (F)*slot;
    return SwapImport(slot, replacement, nullptr);
}

}  // namespace

bool IsOpen() { return g_open; }
// Where the measuring panels (FPS, the frame's parts) go while the menu is open: below the tabs, over the free part of a page
// with a list. False: there is no room now and a panel nobody dragged is not drawn.
bool PanelRoom(float* right, float* top) {
    if (!g_open) return true;
    if (CompareActive() || g_pe.on) return true;
    if (SideWindow()) {
        *right = kWindowX;
        return true;
    }
    if (g_searching || g_choosing || g_helpOpen || g_confirm || g_pages[g_page].draw) return false;
    *top = 164;
    return true;
}
void OpenMenuPage(int netTab) { SelectPage(kNetLobby + netTab); }
// The co-op's option from the lobby: on (or off again while it waits), and the question about the restart it needs.
bool CoopWaits() { return g_cfg.netStory && !NetStoryHooks(); }
void CoopSwitch() {
    int page, item;
    if (NetStoryHooks() || !FindByLabel(L"Кооператив: пройти гру разом", &page, &item)) return;
    Item& it = g_pages[page].items[item];
    SetValue(it, *it.value ? 0 : 1);
    if (*it.value) AskRestart();
}
void HideMenu() { g_open = false; }
void CloseMenu() { if (g_open && !g_studio && !g_editor) g_open = false; }
bool PadHintsShown() { return g_open && g_padMode; }
void SwallowEscapeKey() { g_swallowEsc = true; }
bool EscapeSwallowed() { return g_swallowEsc; }
DWORD g_cameraPadAt = 0;  // the camera was flown with the pad just now: its strip names the pad's buttons
bool CameraPad(CameraPadState* out) {
    if (!g_cfg.menuPadControl) return false;
    MenuPadRaw raw = {};
    DWORD gameButtons = 0;
    int source = kPadNone;
    if (!ReadMenuPad(&raw, &gameButtons, &source)) return false;
    auto stick = [](unsigned v, bool up) {
        float f = ((float)v - 32767.f) / 32767.f;
        if (up) f = -f;
        if (f > -0.2f && f < 0.2f) return 0.f;  // a dead zone of a fifth
        return f > 1.f ? 1.f : f < -1.f ? -1.f : f;
    };
    out->lx = stick(raw.x, false);
    out->ly = stick(raw.y, true);
    out->rx = stick(raw.rx, false);
    out->ry = stick(raw.ry, true);
    out->buttons = raw.buttons;
    out->lt = (raw.buttons & kXbLT) ? 1.f : 0.f;
    out->rt = (raw.buttons & kXbRT) ? 1.f : 0.f;
    if (raw.zTriggers) {  // both triggers on one axis: the left one above the centre
        const float z = ((float)raw.z - 32767.f) / 32767.f;
        if (z > 0.1f) out->lt = z;
        if (z < -0.1f) out->rt = -z;
    }
    if (out->lx != 0.f || out->ly != 0.f || out->rx != 0.f || out->ry != 0.f || out->lt > 0.f || out->rt > 0.f || out->buttons)
        g_cameraPadAt = GetTickCount() | 1;
    return true;
}
bool CompareActive() { return g_open && g_cmp.on; }
bool PanelEditOn() { return g_open && g_pe.on; }
bool HintArrow() { return g_hintArrow; }
int TriggerPreview() { const int k = g_open ? SelectedTriggerKind() : 0; return k == 5 ? 0 : k; }
void DrawPadLine(const wchar_t* text, float x, float y, u32 argb, int px, float maxW) { DrawPadLineImpl(text, x, y, argb, px, maxW); }

// Replaces the game's wheel reader: while the menu is open the wheel steps go to the menu and the game sees none
// (otherwise the weapon changes behind the menu).
short __attribute__((cdecl)) WheelReadHook() {
    volatile short* word = (volatile short*)(uintptr_t)0x014AFFC0;
    short w = *word;
    if (g_open && w) {
        *word = 0;
        int steps = w / 120;
        if (steps == 0) steps = w > 0 ? 1 : -1;
        g_wheel = g_wheel + steps;
        return 0;
    }
    return g_open ? (short)0 : w;
}

bool Install() {
    int n = 0;
    MergePages();
    LangRefresh();  // the chosen translation, before anything of the mod is drawn
    g_filter = (int)GetPrivateProfileIntW(L"Menu", L"ShowAll", 0, g_paths.iniFile);
    if (g_filter < 0 || g_filter > 2) g_filter = 0;
    if (PatchJump(kSiteWheelRead.va, kSiteWheelRead.bytes, kSiteWheelRead.len, (const void*)WheelReadHook)) ++n;
    if (Hook("USER32.dll", "GetAsyncKeyState", &r_GetAsyncKeyState, (void*)H_GetAsyncKeyState)) ++n;
    if (Hook("USER32.dll", "GetKeyboardState", &r_GetKeyboardState, (void*)H_GetKeyboardState)) ++n;
    if (Hook("USER32.dll", "GetCursorPos", &r_GetCursorPos, (void*)H_GetCursorPos)) ++n;
    if (Hook("USER32.dll", "SetCursorPos", &r_SetCursorPos, (void*)H_SetCursorPos)) ++n;
    if (Hook("USER32.dll", "ShowCursor", &r_ShowCursor, (void*)H_ShowCursor)) ++n;
    if (Hook("WINMM.dll", "joyGetPosEx", &r_joyGetPosEx, (void*)H_joyGetPosEx)) ++n;
    if (g_cfg.menu) Log("menu: F10 menu ready (%d input hooks)", n);
    else Log("menu: off (Menu Enabled=0); only the input hooks are installed (%d), for the pad", n);
    return true;
}

namespace {
// The menu has just been opened (before its first HandleInput): whether the pad drives it this time, and the pad and the mouse
// start afresh, so the pair that opened it, still held, does not close it again at once.
void PadOpening(bool byPad) {
    g_padOn = g_cfg.menuPadControl && r_joyGetPosEx;  // without the hook the game would see the pad behind the menu
    static bool said = false;
    if (g_cfg.menuPadControl && !r_joyGetPosEx && !said) {
        said = true;
        Log("menu: gamepad control off: the joyGetPosEx hook is not in place, the game would see the pad behind the menu");
    }
    MenuPadRestart(g_pad);
    g_padMode = byPad && g_padOn;
    g_mouseKnown = false;
    g_pairHeld = g_pairTap = 0;  // a half of the pair held back when F10 opened the menu is not shown to the game later
}

// Everything that must happen when the menu opens or closes, whatever opened or closed it.
void OpenChanged(bool foreground) {
    g_editing = false;  // half-typed digits or a pending question must not wait for the next opening (and hit item 0)
    g_chipRow = -1;     // the button highlight starts on the first button again
    g_confirm = 0;
    g_helpOpen = false;
    g_dragging = false;
    CompareEnd(true);  // closed by F10 while comparing: the value stays
    PanelEditEnd();
    g_searching = g_choosing = false;
    g_pageFresh = true;
    g_peeking = false;  // every opening starts with the panel in sight
    g_peekAmount = 0.f;
    FlushUnsaved();
    Log("menu: %s", g_open ? "opened" : "closed");
    if (g_open) {
        LoadDefaults();  // once, at the first opening: the ini and the pages are ready by now
        g_swallowEsc = false;
        g_swallowRmb = false;
        g_openedAt = MotionStamp();  // the fade-in starts now
        g_motionFrame += 2;
        g_flipItem = nullptr;
        static bool motionLogged = false;
        if (MotionOn() && !motionLogged) {
            motionLogged = true;
            Log("menu: animations on (fade-in 140 ms, switch 120 ms)");
        }
        return;
    }
    if (g_cfg.photoFreeze && !g_cfg.photoActive)  // York would stand still without a visible reason
        ShowNotice(L"Час гри заморожено", L"The game time is frozen", L"Щоб відпустити, натисніть F6.", L"Press F6 to let it run.", 5, kNoticeWarning);
    if (g_cfg.hideCursor) SetCursor(nullptr);
    if (Down(VK_ESCAPE)) g_swallowEsc = true;
    if (Down(VK_RBUTTON)) g_swallowRmb = true;
    // The pad buttons held now (B or the pair that closed the menu) would reach the game as new presses: B is its cancel, Start
    // its pause. They stay the game's once let go (PadForGame). A request to open the menu seen meanwhile is stale.
    if (g_padOn) InterlockedExchange(&g_padSwallow, (LONG)g_padGameButtons);
    g_padGameButtons = 0;
    InterlockedExchange(&g_padOpenWanted, 0);
    // The game turns the mouse movement into camera movement as the distance from the window centre (and puts the cursor
    // back there); while the menu was open it was told the cursor rests in the centre. Put the real one there too, or the
    // first frame after closing reads the whole distance to where the menu was clicked as a camera turn.
    HWND w = GameWindowHandle();
    RECT r;
    if (foreground && w && GetWindowRect(w, &r)) SetCursorPos((r.left + r.right) / 2, (r.top + r.bottom) / 2);  // our own import
}
}  // namespace

static volatile bool g_wantPhoto = false;
bool PhotoPageOpen() { return g_open && g_studio; }
void OpenPhotoPage() { g_wantPhoto = true; }

// The card at the start: what the menu holds and that it is on F10. It shows for the first seconds of a start ([Menu]
// StartHintSeconds, fading out in the last one) and goes away for good once the menu was opened. [Menu] StartHint=0 turns it
// off. Until a world is loaded the mouse is free, so its parts can be clicked.
bool g_everOpened = false;
DWORD g_hintStart = 0;

bool g_hintVisible = false;  // the card is on screen this frame: F9 on it updates

namespace {
enum HintPart { kHintNone, kHintSettings, kHintPhoto, kHintMods, kHintUpdate, kHintMenu };
int g_hintState = 0;  // the update's state the card was drawn with

// The part of the card under the mouse, in the card as it was drawn last.
int HintAt(float mx, float my) {
    const PanelRect& p = PanelPlaceOf(kPanelStart);
    if (mx < p.x || mx >= p.x + p.w || my < p.y || my >= p.y + p.h) return kHintNone;
    const float k = p.w / 420.f, x = (mx - p.x) / k, y = (my - p.y) / k;
    if (!g_hintState) return y >= 110 ? kHintMenu : x < 145 ? kHintSettings : x < 275 ? kHintPhoto : kHintMods;
    if (y < 102) return kHintNone;
    return x >= 300 ? kHintMenu : g_hintState == 1 || g_hintState == 4 ? kHintUpdate : kHintNone;
}

// Between OverlayBegin and OverlayEnd. st: UpdateState; a: 0..1, its fade; over: the HintPart under the mouse, -1 = an example.
void DrawStartCard(int st, bool pad, float a, int over) {
    auto alpha = [a](u32 c) { return ((u32)((float)(c >> 24) * a) << 24) | (c & 0xFFFFFF); };
    const bool en = g_cfg.language == 1;
    const float k = (float)g_cfg.panel[kPanelStart].scale / 100.f;
    auto px = [k](float v) { return (int)(v * k + 0.5f); };
    wchar_t line[128], sub[128];
    const wchar_t* press = nullptr;  // what F9 does now
    u32 lineColor = kText;
    line[0] = sub[0] = 0;
    if (st == 1) {
        wsprintfW(line, en ? L"Version %S is out" : L"Вийшла версія %S", UpdateVersion());
        lstrcpyW(sub, en ? L"The game restarts by itself" : L"Гра перезапуститься сама");
        press = en ? L"Update" : L"Оновити";
    } else if (st == 2) {
        wsprintfW(line, en ? L"Downloading %S" : L"Завантажується %S", UpdateVersion());
        lstrcpyW(sub, en ? L"A few seconds" : L"Кілька секунд");
    } else if (st == 3) {
        wsprintfW(line, en ? L"Version %S is in" : L"Версію %S встановлено", UpdateVersion());
        lstrcpyW(sub, en ? L"The game is restarting" : L"Гра перезапускається");
    } else if (st == 4) {
        lstrcpyW(line, en ? L"The update failed" : L"Оновлення не вдалося");
        lstrcpyW(sub, en ? L"Details in UltimateFix\\ufx.log" : L"Подробиці в UltimateFix\\ufx.log");
        press = en ? L"Try again" : L"Ще раз";
        lineColor = kError;
    }
    // Three icons with what the menu holds (or the news of an update), and a foot with the keys. It goes under the frame
    // statistics panel when that one is in the corner.
    const float upper = (st ? 102.f : 110.f) * k, w = SnapWhole(420 * k), h = SnapWhole(upper + 50 * k), under = FrameStatsBottom();
    float dy = under > 0.f ? under + 12.f : 32.f;
    if (dy + h > 720) dy = 720 - h;
    const PanelRect at = PanelAt(kPanelStart, 1280 - w - (under > 0.f ? 24.f : 32.f), dy, w, h);
    const float x = at.x, y = at.y, middle = y + upper + 25 * k;
    if (over >= 0) g_hintState = st;
    FillRect(x, y, w, upper, alpha(PanelGround(kPanelStart, kBg)));
    FillRect(x, y + upper, w, h - upper, alpha(PanelGround(kPanelStart, 0xFF232328)));
    const u32 lit = alpha(0x24FFFFFF);
    if (!st) {
        static const int icons[3] = {kIconSliders, kIconCamera, kIconBox};
        const wchar_t* names[3] = {en ? L"Settings" : L"Налаштування", en ? L"Photo mode" : L"Фоторежим", en ? L"Mods" : L"Моди"};
        const float cw = (w - 32 * k) / 3;
        for (int i = 0; i < 3; ++i) {
            const float cx = x + 16 * k + cw * ((float)i + 0.5f);
            if (over == kHintSettings + i) FillRect(cx - cw / 2, y + 8 * k, cw, upper - 16 * k, lit);
            DrawIcon(icons[i], cx - 17 * k, y + 24 * k, 34 * k, alpha(kText));
            const float tw = TextWidth(names[i], px(15)), room = cw - 8 * k;
            DrawFitted(names[i], cx - (tw < room ? tw : room) / 2, MidY(y + 80 * k, px(15)), alpha(kText), px(15), room);
        }
        if (over == kHintMenu) FillRect(x, y + upper, w, h - upper, lit);
    } else {
        DrawIcon(kIconDownload, x + 24 * k, y + 28 * k, 44 * k, alpha(kText));
        DrawFitted(line, x + 88 * k, MidY(y + 41 * k, px(30)), alpha(lineColor), px(30), w - 108 * k, kTitle);
        DrawFitted(sub, x + 88 * k, MidY(y + 70 * k, px(15)), alpha(kMuted), px(15), w - 108 * k);
        if (over == kHintUpdate) FillRect(x, y + upper, 300 * k, h - upper, lit);
        if (over == kHintMenu) FillRect(x + 300 * k, y + upper, w - 300 * k, h - upper, lit);
    }
    // a key on the foot; with `draw` false only its width
    auto cap = [&](const wchar_t* label, float left, u32 ground, u32 ink, bool draw) {
        const float cw = TextWidth(label, px(16), kSemibold) + 16 * k;
        if (draw) {
            FillRound(left, middle - 13 * k, cw, 26 * k, 4 * k, alpha(ground));
            DrawText(label, left + 8 * k, MidY(middle, px(16)), alpha(ink), px(16), kSemibold);
        }
        return cw;
    };
    float right = x + w - 18 * k;
    auto capLeft = [&](const wchar_t* label, u32 ground, u32 ink) { right -= cap(label, 0, ground, ink, false); cap(label, right, ground, ink, true); right -= 8 * k; };
    auto wordLeft = [&](const wchar_t* word) { right -= TextWidth(word, px(15)); DrawText(word, right, MidY(middle, px(15)), alpha(kMuted), px(15)); right -= 8 * k; };
    if (press) {
        const float kw = cap(L"F9", x + 18 * k, kAccent, kWhite, true);
        DrawText(press, x + 26 * k + kw, MidY(middle, px(15)), alpha(kText), px(15), kSemibold);
    } else {
        DrawText(L"UltimateFIX", x + 18 * k, MidY(middle, px(23)), alpha(kText), px(23), kTitle);
    }
    if (st) {
        wordLeft(en ? L"menu" : L"меню");
        capLeft(L"F10", kCap, kWhite);
    } else {
        if (pad) {
            const bool ps = PadSony();
            capLeft(ps ? L"Options" : L"Menu", kCap, kWhite);
            wordLeft(L"+");
            capLeft(ps ? L"Create" : L"View", kCap, kWhite);
            wordLeft(en ? L"or" : L"або");
        }
        capLeft(L"F10", kLight, kInk);
    }
}
#include "panel_edit.h"
}  // namespace

int g_hintPart = 0;  // the part of the card under the arrow

void StartHint(void* device) {
    g_hintVisible = false;
    if (!g_cfg.startHint || g_everOpened) return;
    const DWORD now = GetTickCount();
    if (!g_hintStart) g_hintStart = now ? now : 1;
    if (g_hintPart && now - g_hintStart > 1000) g_hintStart = now - 1000;  // it does not go away under the mouse
    const DWORD t = now - g_hintStart, usual = (DWORD)g_cfg.startHintSeconds * 1000;
    const int st = UpdateState();
    // with a newer release the card stays 40 seconds, and as long as the download runs
    const DWORD kShow = st == 2 || st == 3 ? t + 2000 : st && usual < 40000 ? 40000 : usual, kFade = 1000;
    if (t >= kShow) {
        g_everOpened = true;  // shown once per start
        return;
    }
    float a = t > kShow - kFade ? (float)(kShow - t) / (float)kFade : 1.0f;
    if (t < 250) a = (float)t / 250.0f;  // a quick fade in
    if (!OverlayBegin(device)) return;
    g_hintVisible = true;
    // With a pad, the card also names the pad's pair that opens the menu. Once seen it stays: in keyboard mode the game asks
    // the pad only now and then, and a line that came and went with that made the whole card blink.
    static bool padSeen = false;
    if (g_padSeenAt) padSeen = true;
    DrawStartCard(st, g_cfg.menuPadControl && r_joyGetPosEx && padSeen, a, g_hintPart);
    OverlayEnd();
}

// Before the menu's own input: the arrow over the card. Only while no world is loaded (in play the mouse turns the camera and
// stays the game's), and only once the mouse was moved; the game's cursor position is left alone, it just cannot put the
// arrow back into the middle.
void HintMouse(bool foreground) {
    static float lastX = 0, lastY = 0;
    static bool known = false;
    static DWORD movedAt = 0;
    const DWORD now = GetTickCount();
    float mx = 0, my = 0;
    const bool can = g_hintVisible && !g_open && foreground && !g_twoRole && !PlayerObjectNow() && !FreeCamBlocksInput() && MousePosition(&mx, &my);
    if (!can) known = false, movedAt = 0;
    else if (known && (mx - lastX > 1 || lastX - mx > 1 || my - lastY > 1 || lastY - my > 1)) movedAt = now ? now : 1u;
    if (can) known = true, lastX = mx, lastY = my;
    const int part = movedAt ? HintAt(mx, my) : 0;
    const bool arrow = movedAt && (part || now - movedAt < 3000);
    if (arrow) EnsureCursorVisible(true);
    else if (g_hintArrow && !g_open && g_cfg.hideCursor) SetCursor(nullptr);
    g_hintArrow = arrow;
    g_hintPart = part;
    g_hintOver = part || (g_hintOver && Down(VK_LBUTTON));
    if (!part || !Pressed(VK_LBUTTON)) return;
    RememberKeys();  // the menu must not take the same click again
    Log("menu: the start card was clicked (%d)", part);
    if (part == kHintUpdate) {
        UpdateStart();
        return;
    }
    g_hintArrow = false;
    g_studio = g_editor = false;
    if (part == kHintPhoto) {  // as from the Tools page
        g_open = true;
        StudioOpen();
        g_studioFromTools = false;
    } else {
        g_open = true;
        SelectPage(part == kHintSettings ? kGfxScreen : part == kHintMods ? kMods : kHome);
    }
}

namespace {
// ---- The photo page's peek and the keys of the flying camera ---------------------------------------------------------
// The peek moves at the opening's pace: kFadeSeconds there and back with Animations on, at once with them off.
void PeekFrame() {
    const float target = g_peeking ? 1.f : 0.f;
    if (!MotionOn()) {
        g_peekAmount = target;
        return;
    }
    const float step = g_motionDt / kFadeSeconds;
    if (g_peekAmount < target) g_peekAmount = g_peekAmount + step > target ? target : g_peekAmount + step;
    else if (g_peekAmount > target) g_peekAmount = g_peekAmount - step < target ? target : g_peekAmount - step;
}
float PeekEased() { return g_peekAmount * g_peekAmount * (3.f - 2.f * g_peekAmount); }  // smoothstep: soft at both ends

// While the panel is away, one small pill at the bottom centre says how to get it back, so a held button never looks as if
// the menu had closed. It fades in as the panel fades out.
void PeekChip(float amount) {
    SetOverlayFade(amount, 0.f);
    const wchar_t* text = g_cfg.language == 1 ? L"Release to bring the menu back" : L"Відпустіть, щоб повернути меню";
    const float tw = TextWidth(text, 13), w = tw + 36, h = 30, x = SnapWhole((1280 - w) / 2), y = 720 - 28 - h;
    FillRect(x, y, w, h, kRaised);
    DrawText(text, x + 18, y + 7, kText, 13);
}

// One hint of the strip: up to two keys as caps (and the pad's pair), then what they do.
struct StripHint {
    wchar_t key1[8], key2[8];
    bool padPair;  // the pad's open pair after the keys (the only pad buttons that work while the camera flies)
    const wchar_t* label;
};

// Draws (or with draw false only measures) the hints in a row from x, with a hairline before hint `split` (the flying keys
// first, then the actions). Returns the width.
float StripRow(const StripHint* hints, int count, int split, float x, float y, int px, bool draw) {
    const float x0 = x;
    for (int i = 0; i < count; ++i) {
        const StripHint& h = hints[i];
        if (i == split && i > 0) {
            if (draw) FillRect(x - 3, y - 1, 1, (float)px + 3, kLine2);
            x += 16;
        }
        if (h.key1[0]) x += PadCap(h.key1, false, x, y, px, draw) + 4;
        if (h.key2[0]) x += PadCap(h.key2, false, x, y, px, draw) + 4;
        if (h.padPair) x += PadToken(L"OPEN", 4, x, y, px, draw) + 4;
        x += 2;
        x += draw ? DrawText(h.label, x, y, kMuted, px) : TextWidth(h.label, px);
        if (i + 1 < count) x += 18;
    }
    return x - x0;
}

// With the menu closed and the free camera on, a quiet strip at the bottom centre names the keys for 6 s: nothing on screen
// said WASD, F11 or how to get back. It comes back for 6 s whenever the menu closes over the flying camera, the camera is
// switched on, or an F key is pressed (F4 showing the interface again, F11 ...). Not while the interface is hidden: that is
// a picture being composed. It is drawn in OnFrame, after this frame's screenshot was taken (display.cpp runs ScreenshotFrame
// first), so it never lands in a picture.

// The keys of the flying camera, shown while it flies until the player hides them (H, X on the pad) for a clean picture.
// The strip speaks of the device used last: it used to swap between the two every few seconds, which looked like blinking.
void PhotoKeysStrip(void* device, bool foreground, bool menuJustClosed) {
    (void)menuJustClosed;
    static bool wasActive = false, hidden = false, onPad = false, hWas = false;
    static DWORD padAt = 0, from = 0;
    static unsigned buttonsWere = 0xFFFFFFFFu;
    const bool active = g_cfg.photoActive != 0;
    const DWORD now = GetTickCount();
    if (active && !wasActive) {
        hidden = false;
        from = now ? now : 1;
        buttonsWere = 0xFFFFFFFFu;
    }
    wasActive = active;
    if (!active) return;
    CameraPadState flown = {};
    if (foreground && CameraPad(&flown)) {
        if (flown.buttons & ~buttonsWere & kXbX) hidden = !hidden;
        buttonsWere = flown.buttons;
    }
    if (g_cameraPadAt != padAt) {  // the pad moved or pressed something
        padAt = g_cameraPadAt;
        if (padAt) onPad = true;
    }
    const bool hKey = foreground && Down('H');
    if (hKey && !hWas) hidden = !hidden;
    hWas = hKey;
    if (foreground && (Down('W') || Down('A') || Down('S') || Down('D') || Down(VK_SPACE) || Down(VK_SHIFT) || hKey)) onPad = false;
    if (hidden || g_cfg.photoHud || StudioCameraQuiet()) return;  // (the Studio only holds the picture still for a drag)
    const float a = now - from < 200 ? (float)(now - from) / 200.f : 1.f;
    const bool en = g_cfg.language == 1;
    StripHint hints[9];
    int n = 0;
    auto add = [&](const wchar_t* k1, const wchar_t* k2, bool pair, const wchar_t* label) {
        StripHint& h = hints[n++];
        lstrcpynW(h.key1, k1 ? k1 : L"", 8);
        lstrcpynW(h.key2, k2 ? k2 : L"", 8);
        h.padPair = pair;
        h.label = label;
    };
    add(L"WASD", nullptr, false, en ? L"fly" : L"летіти");
    add(L"Space", L"C", false, en ? L"up / down" : L"вгору / вниз");
    add(L"Shift", nullptr, false, en ? L"faster" : L"швидше");
    add(L"Ctrl", nullptr, false, en ? L"slower" : L"повільніше");
    int split = n;
    wchar_t key[8];
    if (g_cfg.screenshotKey && KeyLabel(g_cfg.screenshotKey, key)) add(key, nullptr, false, en ? L"picture" : L"знімок");
    if (g_cfg.freeCam && g_cfg.freeCamHudKey && KeyLabel(g_cfg.freeCamHudKey, key)) add(key, nullptr, false, en ? L"interface" : L"інтерфейс");
    // the pad's pair too once a pad was seen, as the start card does (it must not come and go)
    const bool pad = g_cfg.menuPadControl && r_joyGetPosEx && g_padSeenAt;
    add(L"F10", nullptr, pad, en ? L"menu" : L"меню");
    add(L"H", nullptr, false, en ? L"hide this" : L"сховати");
    add(L"Esc", nullptr, false, en ? L"leave" : L"вийти");
    // 13 px when it fits the screen, else 12, else the slower and faster keys go first
    int px = 13;
    const float maxW = 1280 - 2 * 24 - 2 * 18;
    float w = StripRow(hints, n, split, 0, 0, px, false);
    if (w > maxW) w = StripRow(hints, n, split, 0, 0, px = 12, false);
    while (w > maxW && split > 2) {  // keep WASD and Space / C
        for (int i = split - 1; i + 1 < n; ++i) hints[i] = hints[i + 1];
        --split;
        --n;
        w = StripRow(hints, n, split, 0, 0, px, false);
    }
    if (!OverlayBegin(device)) return;
    SetOverlayFade(a, 0.f);
    if (onPad) {  // two short lines instead of one across the whole screen
        const wchar_t* first = en ? L"left stick fly     right stick look     {LT} {RT} down / up     {LB} {RB} slower / faster"
                                  : L"лівий стік летіти     правий дивитися     {LT} {RT} вниз / вгору     {LB} {RB} повільніше / швидше";
        const wchar_t* second = en ? L"{A} picture     {Y} interface     {X} hide this     {B} leave     {OPEN} menu"
                                   : L"{A} знімок     {Y} інтерфейс     {X} сховати     {B} вийти     {OPEN} меню";
        const float bw = 640, bh = 62, bx = (1280 - bw) / 2, by = 720 - 20 - bh;
        FillRect(bx, by, bw, bh, Alpha(kPanel, 0xC0));
        FillRect(bx, by, bw, 2, kAccent);
        DrawPadLineImpl(first, bx + 16, by + 12, kMuted, 12, bw - 24);
        DrawPadLineImpl(second, bx + 16, by + 36, kMuted, 12, bw - 24);
        SetOverlayFade(1.f, 0.f);
        OverlayEnd();
        return;
    }
    const float h = (float)px + 21, x = SnapWhole((1280 - w) / 2 - 18), y = 720 - 24 - h;
    FillRect(x, y, w + 36, h, Alpha(kPanel, 0xCC));
    FillRect(x, y, w + 36, 3, kAccent);
    StripRow(hints, n, split, x + 18, y + 11, px, true);
    SetOverlayFade(1.f, 0.f);
    OverlayEnd();
}
}  // namespace

void OnFrame(void* device) {
    MergePages();
    FrameClock();
    HWND w = GameWindowHandle();
    if (!w) return;
    bool foreground = GetForegroundWindow() == w;
    const bool wasOpen = g_open;
    if (g_wantPhoto) {
        g_wantPhoto = false;
        g_open = true;
        g_editor = false;
        g_studio = true;  // the photo mode opens in its own window
        g_studioFromTools = false;
        SelectPage(kStudioFirst);
    }
    if (foreground && Pressed(VK_F10)) {
        g_open = !g_open;
        g_sel = 0;
        if (g_open) {  // the rows are built when a page is chosen: on the very first opening nothing had chosen one yet
            g_scroll = 0;
            BuildRows();
        }
    }
    // The pad's pair, seen by the hook in what the game was about to get (PadForGame); not for a window in the background
    bool byPad = false;
    if (InterlockedExchange(&g_padOpenWanted, 0) && foreground && !g_open && g_cfg.menuPadControl) {
        g_open = true;
        byPad = true;
        g_sel = 0;
        g_scroll = 0;
        BuildRows();
    }
    HintMouse(foreground);
    if (g_open && !wasOpen) {
        PadOpening(byPad);
        LangRefresh();  // a new or an edited file of UltimateFix\lang is picked up without a restart
    }
    // F9: the update, only while the start card shows it or the About page is open (never a stray key in the middle of a game)
    if (foreground && Pressed(VK_F9) && (g_hintVisible || (g_open && GetTickCount() - g_aboutDrawnAt < 500))) UpdateStart();
    if (g_open) SyncDifficultyFromGame();
    if (g_open) EnsureCursorVisible(!g_padMode && !g_peeking);  // no arrow over the picture of a peek
    if (g_open) HandleInput(foreground);
    if (g_open != wasOpen) OpenChanged(foreground);  // F10, Esc or the photo mode key
    if (g_swallowEsc && !Down(VK_ESCAPE)) g_swallowEsc = false;  // a later Esc press is the game's again
    if (g_swallowRmb && !Down(VK_RBUTTON)) g_swallowRmb = false;
    RememberKeys();
    BatchTick();
    if (g_open) g_everOpened = true;
    if (!g_open) {
        StartHint(device);
        PhotoKeysStrip(device, foreground, wasOpen);
        return;
    }

    if (!OverlayBegin(device)) {
        Log("menu: could not set up drawing, closing");
        g_open = false;
        OpenChanged(foreground);
        return;
    }
    MotionFrame();
    PeekFrame();
    // The peek fades the panel with the same alpha as the opening, so the two never fight (an opening peek just stays hidden).
    const float peek = PeekEased();
    g_openAlpha = MotionProgress(g_openedAt, kFadeSeconds) * (1.f - peek);
    if (g_cmp.on) {  // the panel is gone while comparing
        CompareFrame();
        OverlayEnd();
        return;
    }
    if (g_pe.on) {  // the panels in their places, and the box with their settings
        PanelEditDraw();
        OverlayEnd();
        return;
    }
    if (peek < 1.f) {  // fully faded it is not drawn at all
        SetOverlayFade(g_openAlpha, 0.f);
        Draw();
    }
    if (peek > 0.f) PeekChip(peek);
    SetOverlayFade(1.f, 0.f);  // the notice and the performance panels are drawn after the menu in the same frame
    OverlayEnd();
}

void PhotoLookReset() {
    ResetLook();
    FaceForget();
}
bool GameLookValues(int* out) { return GameLookValuesImpl(out); }

}  // namespace ui
bool PartnerPad(float* x, float* y, u32* buttons) { return ui::PartnerPadImpl(x, y, buttons); }
}  // namespace ufx
