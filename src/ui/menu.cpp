// The F10 settings menu and the blocking of the game's own input while it is open.
//
// Layout (1280x720 coordinates): a sidebar with the sections on the left, the settings of the chosen section on the right
// (grouped, with switches and sliders, scrollable), a description of the selected setting at the bottom.
// Keys: F10 opens/closes, Up/Down selects, Left/Right changes (on a row of action buttons it only moves the highlight),
// Enter/Space toggles or presses the highlighted button, Backspace puts the selected setting back to its default (a changed
// one has a grey dot after its label), F1 shows the selected row's whole description on a card (a click on the description
// box too), Tab / PgUp / PgDn switches the section, Esc closes. The mouse
// works too: click a section, a switch, a slider, a button or the value; the wheel scrolls.
// A gamepad ([Menu] PadControl) does the same: View + Menu (Create + Options) held together opens and closes, the D-pad or the
// left stick moves and changes (held, it repeats, and a slider speeds up), A / Cross is Enter, B / Circle is Esc, Y / Triangle
// is Backspace, R3 is F1, LB / RB the section, LT / RT a screen of rows. The hints at the bottom name the pad's buttons while
// it is used. On the photo page the right mouse button or L3, held, fades the panel away to show the picture (a peek).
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
    g_cfg.perfMoved = 0;
    WritePrivateProfileStringW(L"Debug", L"PerfOverlayMoved", L"0", g_paths.iniFile);
}
const Tr kPerfCornerTr[4] = {{L"Угорі ліворуч", L"Top left"}, {L"Угорі праворуч", L"Top right"}, {L"Унизу ліворуч", L"Bottom left"}, {L"Унизу праворуч", L"Bottom right"}};
const Tr kLayerTr[5] = {{L"Кадр гри", L"The picture"}, {L"Сцена", L"Scene"}, {L"Світіння", L"Bloom"}, {L"Розфокус", L"Depth of field"}, {L"Глибина", L"Depth"}};
const Tr kCarTrigTr[4] = {{L"Вимкнено", L"Off"}, {L"Опір", L"Resistance"}, {L"Клік (стінка)", L"Click (a wall)"}, {L"Вібрація", L"Vibration"}};
const Tr kGlyphTr[4] = {{L"Вимк.", L"Off"}, {L"Авто", L"Auto"}, {L"Xbox", L"Xbox"}, {L"PlayStation", L"PlayStation"}};
const Tr kAntialiasModeTr[2] = {{L"FXAA", L"FXAA"}, {L"SMAA", L"SMAA"}};
const Tr kSharpenModeTr[2] = {{L"Звичайна", L"Unsharp mask"}, {L"Адаптивна (AMD RCAS)", L"Adaptive (AMD RCAS)"}};
const Tr kSmaaQualityTr[3] = {{L"Низька", L"Low"}, {L"Середня", L"Medium"}, {L"Висока", L"High"}};
const Tr kGameAliasTr[3] = {{L"Вимк. (як на PC)", L"Off (as on PC)"}, {L"Як у шейдері гри", L"As in the game's shader"}, {L"Під роздільність 3D", L"For the 3D resolution"}};
const Tr kCarStabilityTr[3] = {{L"Вимкнено", L"Off"}, {L"М'яка", L"Mild"}, {L"Сильна", L"Strong"}};
const Tr kCarTwoWheelTr[4] = {{L"Як у грі", L"The game's"}, {L"М'яко (10 %)", L"Mild (10 %)"}, {L"Середньо (3 %)", L"Medium (3 %)"}, {L"Сильно (1 %)", L"Strong (1 %)"}};
const Tr kCarCentreTr[4] = {{L"Як у грі", L"The game's"}, {L"Вище на 10 см", L"10 cm higher"}, {L"Вище на 20 см", L"20 cm higher"}, {L"Вище на 30 см", L"30 cm higher"}};
const Tr kCarPressTr[4] = {{L"Вимкнено", L"Off"}, {L"Слабкий (×1,5)", L"Light (x1.5)"}, {L"Середній (×2)", L"Medium (x2)"}, {L"Сильний (×3)", L"Strong (x3)"}};
const Tr kCarSetupTr[3] = {{L"Як у грі", L"The game's"}, {L"Підвіска Xbox 360", L"Xbox 360 suspension"}, {L"Підвіска й шини Xbox 360", L"Xbox 360 suspension and tyres"}};
const Tr kMapOrientTr[3] = {{L"Обертається", L"Rotates"}, {L"Північ угорі", L"North up"}, {L"Південь угорі", L"South up"}};
const Tr kDifficultyTr[3] = {{L"Легка", L"Easy"}, {L"Звичайна", L"Normal"}, {L"Важка", L"Hard"}};
const Tr kSurroundTr[3] = {{L"Вимк.", L"Off"}, {L"Авто", L"Auto"}, {L"Авто, боки навпаки", L"Auto, sides swapped"}};
const Tr kPhysStepsTr[4] = {{L"Як у грі (до 4)", L"As the game (up to 4)"}, {L"1 крок", L"1 step"}, {L"2 кроки", L"2 steps"}, {L"3 кроки", L"3 steps"}};
const Tr kAoModeTr[2] = {{L"Простий (12 точок)", L"Plain (12 taps)"}, {L"По горизонту, м'який", L"Horizon-based, soft"}};
const Tr kPacingTr[4] = {{L"Вимк.", L"Off"}, {L"Ліміт 60 к/с", L"Limit 60 fps"}, {L"30 к/с (як Xbox)", L"30 fps (like Xbox)"}, {L"60 к/с, цілі кроки", L"60 fps, whole steps"}};
const Tr kTriggerTestTr[7] = {{L"Вимк.", L"Off"}, {L"Клік пістолета", L"Pistol click"}, {L"Важкий клік", L"Heavy click"},
                              {L"Автомат: вібрація", L"Machine gun: vibration"}, {L"Опір", L"Resistance"}, {L"Повільна вібрація", L"Slow rumble"},
                              {L"Обидва триґери", L"Both triggers"}};
const Tr kXboxContrastTr[4] = {{L"Вимк.", L"Off"}, {L"А: як на консолі", L"A: as on the console"}, {L"Б: навколо сірого", L"B: around mid grey"},
                               {L"В: розтяг рівнів", L"C: level stretch"}};
const Tr kXboxChromaTr[3] = {{L"Вимк.", L"Off"}, {L"А: як на консолі", L"A: as on the console"}, {L"Б: 1 = повний колір", L"B: 1 = full colour"}};
const int kResPresets[5] = {0, 1280, 1920, 2560, 3840};
const Tr kResNames[5] = {{L"Вимк.", L"Off"}, {L"720p", L"720p"}, {L"1080p", L"1080p"}, {L"2K", L"2K"}, {L"4K", L"4K"}};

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
        lstrcpyW(out, g_cfg.language == 1 ? L"Off" : L"Вимк.");
        return;
    }
    wsprintfW(out, L"%d×%d", w, WantedHeight(w));
}

// What runs right now (the settings below only change after a restart), shown when it differs from what is chosen.
void RunningOutput(wchar_t* out) {
    out[0] = 0;
    int running = g_outputW ? g_outputW : 1280;
    int wanted = g_cfg.outputWidth ? g_cfg.outputWidth : 1280;
    if (running != wanted) wsprintfW(out, g_cfg.language == 1 ? L"now running: %d×%d" : L"зараз працює: %d×%d", running, RunningHeight(running));
}

void RunningScene(wchar_t* out) {
    out[0] = 0;
    int baseWanted = g_cfg.outputWidth ? g_cfg.outputWidth : 1280;
    int wanted = baseWanted * (g_cfg.renderScale < 100 ? 100 : g_cfg.renderScale) / 100;
    if (wanted > 7680) wanted = 7680;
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

const int kScalePresets[4] = {100, 150, 200, 300};
const Tr kScaleNames[4] = {{L"1×", L"1x"}, {L"1,5×", L"1.5x"}, {L"2×", L"2x"}, {L"3×", L"3x"}};

// ---- Quick quality presets: one click sets the whole picture block (some of it applies after a restart).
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
    Log("menu: quality preset %d applied (resolution, shadows and blur need a restart)", q);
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


Item g_pageDisplay[] = {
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
     {L"Панель з'являється плавно, виділення ковзає до вибраного рядка й розділу, повзунок перемикача пересувається. Вимкнено: усе змінюється миттєво. Закривається меню завжди одразу.",
      L"The panel fades in, the selection glides to the chosen row and section, the knob of a switch slides across. Off: everything changes at once. The menu always closes at once."}, NOTR},
    {{L"Керування меню ґеймпадом", L"Gamepad control of the menu"}, &g_cfg.menuPadControl, kBool, 0, 1, 1, false, L"Menu", L"PadControl", nullptr, nullptr,
     {L"Меню F10 працює й на ґеймпаді: View + Menu разом (на DualSense Create + Options) відкриває і закриває його, хрестовина або лівий стік ходять, A / хрестик вибирає, B / коло закриває, LB / RB (L1 / R1) перемикають розділ, LT / RT гортають на екран, Y / трикутник повертає типове, R3 показує весь опис, X / квадрат на сторінці «Моди» відкриває теку мода, на інших перезапускає гру, коли налаштування чекають перезапуску (спершу запитає), затиснутий L3 на сторінці фоторежиму ховає меню, щоб побачити кадр. Гра в цей час ґеймпада не бачить. Діє з наступного відкриття меню.",
      L"The F10 menu also works on a gamepad: View + Menu together (Create + Options on a DualSense) opens and closes it, the D-pad or the left stick moves, A / Cross picks, B / Circle closes, LB / RB (L1 / R1) switch the section, LT / RT scroll a screen, Y / Triangle restores the default, R3 shows the whole description, X / Square opens a mod's folder on the Mods page and, on the others, restarts the game while settings wait for a restart (it asks first), and L3 held on the photo mode page hides the menu to show the picture. The game does not see the pad meanwhile. Takes effect the next time the menu opens."}, NOTR},
    {{L"Перевіряти оновлення", L"Check for updates"}, &g_cfg.checkUpdates, kBool, 0, 1, 1, true, L"Menu", L"CheckUpdates", nullptr, nullptr,
     {L"На старті один анонімний запит до GitHub: чи вийшла нова версія. Якщо так, плашка на старті й сторінка «Про мод» пропонують F9: мод сам завантажить її, замінить X3DAudio1_7.dll та іконки й перезапустить гру. Налаштування, моди й копії збережень лишаються.",
      L"One anonymous request to GitHub at the start: is a new version out. If so, the start card and the About page offer F9: the mod downloads it, replaces X3DAudio1_7.dll and the icons and restarts the game. Settings, mods and save backups stay."}, NOTR},
    {{L"Панель статистики кадру", L"Frame statistics panel"}, &g_cfg.frameStats, kBool, 0, 1, 1, false, L"Debug", L"FrameStats", nullptr, nullptr,
     {L"Окрема панель справа вгорі, як у Windows: всього, гра (процесор), з них фізика, Present (драйвер, очікування відеокарти й екрана), найгірший кадр за 30 кадрів, час проходів мода, FPS, частота екрана й графік останніх 120 кадрів. Червоні стовпчики: кадри, що помітно довші за середній. Для пошуку лагів.",
      L"A separate panel top right, like the Windows one: total, game (CPU), of which physics, Present (driver, waiting for the video card and screen), the worst frame of 30, the time of the mod's passes, FPS, screen refresh rate and a graph of the last 120 frames. Red bars: frames clearly longer than average. For finding lag."}, {L"Діагностика", L"Diagnostics"}},
    {{L"Розкладка часу кадру в журнал", L"Frame time breakdown in the log"}, &g_cfg.frameProfile, kBool, 0, 1, 1, false, L"Debug", L"FrameProfile", nullptr, nullptr,
     {L"Щодесять секунд у ufx.log з'являється, на що пішов середній і найгірший кадр: оновлення світу гри (і фізика в ньому), малювання (і виклики малювання в ньому), робота самого мода, очікування обмежувача кадрів і показ кадру, а також скільки викликів малювання в кадрі й наскільки зайнятий процесор. У грі нічого не змінює. Щоб знайти, що гальмує: увімкніть, пограйте кілька хвилин там, де повільно, і надішліть UltimateFix\\ufx.log.",
      L"Every ten seconds ufx.log gets what an average frame and the worst frame were spent on: the game's world update (and the physics in it), the drawing (and the draw calls in it), the mod's own work, the frame limit's wait and showing the frame, with the number of draw calls a frame and how busy the processor was. Changes nothing in the game. To find what is slow: switch it on, play a few minutes where it is slow and send UltimateFix\\ufx.log."}, {L"Діагностика", L"Diagnostics"}},
    {{L"Показувати FPS і час кадру", L"Show FPS and frame time"}, &g_cfg.perfOverlay, kBool, 0, 1, 1, false, L"Debug", L"PerfOverlay", nullptr, nullptr,
     {L"У кутку: FPS, час кадру, скільки Present чекає (чим більше, тим сильніше впирається відеокарта) і скільки відеокарта витрачає на проходи мода (SSAO, фільтри). Для пошуку, що гальмує.", L"In the corner: FPS, frame time, how long Present waits (the more, the more the video card is the limit) and how much video time the mod's passes take (SSAO, filters). For finding what slows things down."}, {L"Діагностика", L"Diagnostics"}},
    {{L"Де показувати FPS", L"Where the FPS panel sits"}, &g_cfg.perfCorner, kInt, 0, 3, 1, false, L"Debug", L"PerfOverlayCorner", PerfCornerPicked, kPerfCornerTr,
     {L"Кут екрана для панелі FPS (вибір кута скасовує перетягування). Угорі ліворуч вона лягає на смуги здоров'я гри; угорі праворуч стає під панель статистики кадру, якщо та ввімкнена.", L"The corner of the screen for the FPS panel (picking one forgets a dragged place). In the top left one it lies over the game's health bars; in the top right one it goes under the frame statistics panel when that is on."}, NOTR},
    {{L"Лише FPS і час кадру", L"Only FPS and frame time"}, &g_cfg.perfCompact, kBool, 0, 1, 1, false, L"Debug", L"PerfOverlayCompact", nullptr, nullptr,
     {L"Маленька панель з одним рядком замість трьох.", L"A small panel with one line instead of three."}, NOTR},
    {{L"Розмір панелей FPS і статистики, %", L"Size of the FPS and statistics panels, %"}, &g_cfg.perfScale, kInt, 70, 200, 10, false, L"Debug", L"PerfOverlayScale", nullptr, nullptr,
     {L"Більше значення: більші цифри й панель. Поки меню відкрите, обидві панелі можна перетягнути мишею; подвійний клік по панелі повертає її в кут.", L"More: bigger figures and panel. While the menu is open both panels are dragged with the mouse; a double click on a panel puts it back in its corner."}, NOTR},
    {{L"Непрозорість тла панелей, %", L"Opacity of the panels' background, %"}, &g_cfg.perfOpacity, kInt, 0, 100, 5, false, L"Debug", L"PerfOverlayOpacity", nullptr, nullptr,
     {L"0: лише цифри без тла. Текст завжди непрозорий.", L"0: only the figures, no background. The text is always opaque."}, NOTR},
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
     {L"Суперсемплінг сцени: 1× = рівно розмір виходу, 2× = вдвічі більше за шириною й висотою (при виході 1920 це точно 2×2, найчистіше), 3× дуже важко. 2× — це 4 відліки на кожен піксель екрана: та сама ідея, що в DLAA, але без шлейфів за рухомим. Поруч із назвою видно, який розмір сцени вийде.\nСцена обмежена 7680 пікселями завширшки. Іншого множника: клік по останній кнопці й число у відсотках (100–400).",
      L"Supersampling of the scene: 1x = exactly the output size, 2x = twice the width and height (with a 1920 output exactly 2x2, the cleanest), 3x is very heavy. 2x means 4 samples for every screen pixel: the idea behind DLAA, without trails behind moving things. Next to the name you can see the size of the scene that comes out.\nThe scene is limited to 7680 pixels wide. Another multiple: click the last button and type a percentage (100-400)."},
     {L"Множник від виходу", L"Multiple of the output"}, kScalePresets, 4, kScaleNames, FormatScale, false, RunningScene},
    {{L"Збільшувати буфери розмиття й свічення", L"Enlarge blur and bloom buffers"}, &g_cfg.scalePostBuffers, kBool, 0, 1, 1, true, L"Graphics", L"ScalePostBuffers", nullptr, nullptr,
     {L"Розмиття та свічення (bloom) рахуються в тій самій роздільності, що й сцена, а не в оригінальній.", L"Blur and bloom are computed at the resolution of the scene, not the original one."}, NOTR},
    {{L"Розмір мап тіней, % (100 = оригінал)", L"Shadow map size, % (100 = original)"}, &g_cfg.shadowScale, kInt, 100, 400, 100, true, L"Graphics", L"ShadowScale", nullptr, nullptr,
     {L"Чіткість тіней: 200 = 1024/2048, 400 = 2048/4096. Більше значення: більше відеопам'яті.", L"Shadow sharpness: 200 = 1024/2048, 400 = 2048/4096. More: more video memory."},
     {L"Тіні", L"Shadows"}},
    {{L"Глибина тіней 32-біт", L"32-bit shadow depth"}, &g_cfg.shadowPrecision, kBool, 0, 1, 1, true, L"Graphics", L"ShadowPrecision", nullptr, nullptr,
     {L"Прибирає смуги й «танцюючі» краї тіней (як у DPfix і ZachFix). Якщо тіні зникли чи стали жорсткими, вимкніть.", L"Removes banding and dancing shadow edges (as DPfix and ZachFix do). If shadows vanish or turn hard, turn it off."}, NOTR},
    {{L"Розмиття не меншає з роздільністю", L"Keep blur size at high resolution"}, &g_cfg.keepBlurLook, kBool, 0, 1, 1, true, L"Graphics", L"KeepBlurLook", nullptr, nullptr,
     {L"Свічення, глибина різкості й розмиття лишаються такими ж за розміром на екрані, як у 720p. Без цього при RenderScale вони стають вужчими. Потребує перезапуску.", L"Bloom, depth of field and blur keep the same size on screen as at 720p. Without it they get narrower with RenderScale. Needs a restart."},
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
     {L"Частина текстур гри збережена без зменшених копій (міпмапів): вдалині вони мерехтять і «кипять», коли камера рухається. Мод будує ці копії під час завантаження. Потрібен перезапуск; трохи більше відеопам'яті.",
      L"Some of the game's textures are stored without their smaller copies (mipmaps): far away they shimmer as the camera moves. The mod builds those copies when they load. Restart needed; a little more video memory."}, NOTR},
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
    {{L"Ефекти предметів за часом, а не кадрами", L"Item effects by time, not frames"}, &g_cfg.expItemTimers, kBool, 0, 1, 1, true, L"Experimental", L"ItemTimersByTime", nullptr, nullptr,
     {L"Дія їжі й напоїв на швидкість голоду та сну в порті рахується за кадри: при 60 кадрах/с закінчується удвічі раніше, ніж на Xbox 360, при 180 — ушестеро. З цим параметром триває стільки ж, скільки на Xbox 360, за будь-якої кількості кадрів. Потрібен перезапуск гри. Експеримент: знайдено порівнянням із кодом Xbox 360, у грі ще не перевірено.",
      L"The effect of food and drinks on the hunger and sleep rates is counted in frames by the port: at 60 frames/s it ends twice as early as on the Xbox 360, at 180 six times. With this it lasts as long as on the Xbox 360 at any frame rate. Needs a restart of the game. Experimental: found by comparing with the Xbox 360 code, not yet checked in the game."}, NOTR},
    {{L"Повтор розділу: баланс, як на Xbox 360", L"Chapter replay: balance as on the Xbox 360"}, &g_cfg.expReplayBalance, kBool, 0, 1, 1, true, L"Experimental", L"ReplayBalance", nullptr, nullptr,
     {L"Під час повтору розділу на Xbox 360 сила ворогів і зброї береться за розділом вашого справжнього збереження, а складність — та, яку вибрано в меню повтору. Порт бере розділ, який повторюєте (вороги слабші), і скидає складність. Параметр повертає поведінку Xbox 360: змінює баланс повторів. Потрібен перезапуск гри. Експеримент: знайдено порівнянням із кодом Xbox 360, у грі ще не перевірено.",
      L"In a chapter replay on the Xbox 360 the strength of enemies and weapons follows the chapter of your real save, and the difficulty is the one chosen in the replay menu. The port takes the replayed chapter (weaker enemies) and resets the difficulty. This brings the Xbox 360 behaviour back: it changes the balance of replays. Needs a restart of the game. Experimental: found by comparing with the Xbox 360 code, not yet checked in the game."}, NOTR},
    {{L"Згасання звуків після події, с", L"Sound fade after an event, s"}, &g_cfg.expEventFade, kInt, 1, 10, 1, true, L"Experimental", L"EventSoundFade", ApplyExperimental, nullptr,
     {L"Коли подія закінчується (наприклад, гонка), гра глушить усі її звуки за 1 секунду, тож переможна мелодія обривається. Тут — за скільки секунд вони згасають: 1 — як у грі. Діє на всі події, тож голоси й звуки сцен теж стихатимуть довше. Перший раз (з 1 на більше) потрібен перезапуск гри, далі змінюється одразу. Експеримент: знайдено порівнянням із кодом Xbox 360, у грі ще не перевірено.",
      L"When an event ends (a race, for example) the game fades all its sounds in 1 second, so the victory jingle is cut. This is how many seconds the fade takes: 1 is the game. It applies to every event, so voices and scene sounds also fade longer. The first change (from 1 to more) needs a restart of the game, after that it changes at once. Experimental: found by comparing with the Xbox 360 code, not yet checked in the game."}, NOTR},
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
    {{L"Консольне розмиття", L"Console blur"}, &g_cfg.expConsoleBlur, kBool, 0, 1, 1, false, L"Experimental", L"ConsoleBlur", nullptr, nullptr,
     {L"Глибина різкості й м'який фокус, як на Xbox 360. Гра змішує різку картинку з її розмитою копією: удалині та зблизька сильніше, а потроху всюди. Копія розмита тому, що вона мала: на консолі 256x144 за будь-якої роздільності, а на ПК вона росте разом із роздільністю 3D (448x252 при 1280x720, 1344x756 при 4K), тож розмиття майже зникає. З цією опцією мод робить копію консольного розміру і змішує її за консольною формулою. Працює і без «Вигляду Xbox 360». Змінюється одразу. Число рядків копії — ConsoleBlurRows в ini (144 — як на консолі, більше — слабше розмиття). Автор спробував: розмиття є; пліч-о-пліч із консоллю ще не порівнювали.",
      L"Depth of field and soft focus as on the Xbox 360. The game mixes the sharp picture with a blurred copy of it: more far away and up close, and a little everywhere. The copy is blurred because it is small: 256x144 on the console at any resolution, while on PC it grows with the 3D resolution (448x252 at 1280x720, 1344x756 at 4K), so the blur all but goes. With this on, the mod makes a copy of the console's size and mixes it by the console's formula. Works without the 'Xbox 360 look' too. Changes at once. The number of rows of the copy is ConsoleBlurRows in the ini (144 is the console's, more gives a weaker blur). Tried by the author: the blur shows; not yet compared with the console side by side."}, NOTR},
    {{L"Консольне світіння", L"Console bloom"}, &g_cfg.expConsoleBloom, kBool, 0, 1, 1, false, L"Experimental", L"ConsoleBloom", nullptr, nullptr,
     {L"Ореол навколо ламп і яскравих поверхонь такої ширини, як на Xbox 360. Світіння — це маленька картинка, розтягнута на екран: на консолі 256x144 за будь-якої роздільності, а на ПК вона росте разом із роздільністю 3D (224x126 при 1280x720, 672x378 при 4K), тож що вища роздільність, то вужчий ореол. З цією опцією мод робить із ігрового світіння копію консольного розміру. При 1280x720 і менше нічого не змінює. Найкраще разом із «Плавним світінням і розфокусом», інакше видно квадрати малої картинки. Змінюється одразу. Число рядків копії — ConsoleBloomRows в ini. На машині автора запрацювало; з консоллю не порівнювали.",
      L"The glow round lamps and bright surfaces as wide as on the Xbox 360. The bloom is a small picture stretched over the screen: 256x144 on the console at any resolution, while on PC it grows with the 3D resolution (224x126 at 1280x720, 672x378 at 4K), so the higher the resolution, the narrower the glow. With this on, the mod makes a copy of the console's size from the game's bloom. Changes nothing at 1280x720 and below. Best together with 'Smooth glow and depth of field', or the small picture shows its squares. Changes at once. The number of rows of the copy is ConsoleBloomRows in the ini. It ran on the author's machine; not compared with the console."}, NOTR},
    {{L"Кооператив: пройти гру разом", L"Co-op: play the story together"}, &g_cfg.netStory, kBool, 0, 1, 1, true, L"Coop", L"CoopStory", nullptr, nullptr,
     {L"Дає серверу режим спільної історії: пункт «Онлайн» у головному меню гри та кнопку на сторінці «Мультиплеєр». Заставки, розмови, завдання, предмети, час, погода й вороги спільні для всіх гравців; шкоди своїм немає, зберігає гру лише гравець сервера. Поза спільною історією нічого не змінює: одиночна гра працює, як без нього. Вимкнено за замовчуванням: тоді немає ні пункту меню, ні жодного перехоплення коду цього режиму. Потрібен перезапуск гри, у всіх гравців. Це тест: удвох пройдено лише початок гри, на одному комп'ютері. Перед першою спробою збережіть копію dp.sav.",
      L"Gives the server a shared story: the Online entry of the game's main menu and a button on the Multiplayer page. Cutscenes, talks, quests, items, time, weather and enemies are common to all players; they cannot hurt each other, and only the server's player saves. Outside a shared story it changes nothing: the game for one works as without it. Off by default: then there is neither the menu entry nor any code hook of this mode. Needs a restart of the game, for every player. This is a test: only the beginning of the game has been played by two, on one computer. Keep a copy of dp.sav before the first try."}, NOTR},
    {{L"Кооператив: спільні вороги", L"Co-op: shared enemies"}, &g_cfg.netFoes, kBool, 0, 1, 1, false, L"Coop", L"CoopFoes", nullptr, nullptr,
     {L"У спільній історії кожного ворога веде одна гра, найближча до нього, а інші показують його там само; здоров'я спільне, тож ворога добивають разом. Вимкнено: у кожного гравця вороги свої. Якщо вороги смикаються або стоять на місці, вимкніть це й напишіть нам. Змінюється одразу, має збігатися в усіх гравців. Експеримент: у грі ще не перевірено.",
      L"In the shared story each enemy is led by one game, the one nearest to it, and the others show it in the same place; its health is common, so an enemy is beaten together. Off: every player has enemies of their own. If enemies twitch or stand still, switch this off and tell us. Changes at once and should be the same for all players. Experimental: not yet checked in the game."}, NOTR},
    {{L"Двобічні поверхні (перевірка)", L"Two-sided surfaces (a check)"}, &g_cfg.expTwoSided, kBool, 0, 1, 1, false, L"Experimental", L"TwoSidedModels", nullptr, nullptr,
     {L"Перевірка для мосту, крізь який видно знизу: усі моделі світу малюються з обох боків, а не лише з лицьового. Якщо з цим у мосту з'являється низ — поверхня там є, але однобічна. Це не для постійної гри: зворотні боки освітлені неправильно, може бути видно оболонки приміщень, картинка трохи повільніша. Тіні й відбиття не змінюються. Змінюється одразу. Експеримент: у грі ще не перевірено.",
      L"A check for the bridge you can see through from below: every world model is drawn from both sides, not only from its front. If the bridge gets an underside with this on, the surface is there but one-sided. Not for normal play: back sides are lit wrongly, the shells of rooms may show, the picture is a little slower. Shadows and reflections do not change. Changes at once. Experimental: not yet checked in the game."}, NOTR},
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
     {L"Гра рахує частину таймерів цілими кроками кадру; понад 120 кадрів/с такі лічильники стоять. Мод уже виправляє 88 з них, тут ще 13, знайдених пізніше (серед них лічильник часу гри). Працює разом із «Фізика в реальному часі понад 120 к/с». Потрібен перезапуск гри. Експеримент: знайдено порівнянням із кодом Xbox 360, у грі ще не перевірено.",
      L"The game counts some timers in whole frame steps; above 120 frames/s such counters stand still. The mod already fixes 88 of them, these are 13 more found later (the play time counter among them). Works together with \"Real-time physics above 120 fps\". Needs a restart of the game. Experimental: found by comparing with the Xbox 360 code, not yet checked in the game."}, NOTR},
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
const Tr kObjectiveKeyNames[3] = {{L"Вимк.", L"Off"}, {L"Ctrl+F7", L"Ctrl+F7"}, {L"Ctrl+F8", L"Ctrl+F8"}};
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


void FormatSet(int v, wchar_t* out) { wsprintfW(out, g_cfg.language == 1 ? L"Set %d" : L"Набір %d", v); }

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
const Tr kOpenNames[1] = {{L"Відкрити", L"Open"}};
const Tr kWriteNames[1] = {{L"Записати", L"Write"}};

void FormatHours(int v, wchar_t* out) {
    if (v < 1) lstrcpyW(out, g_cfg.language == 1 ? L"Off" : L"Вимк.");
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
              L"Окрема програма для квестів: блоки на полотні, зв'язки між ними, властивості кроку, гра поруч (де стоїть Йорк, який крок іде), кнопка «Запустити в грі». Зберігає файли .dpquest. Згорніть гру через Alt+Tab. Квест зі студії запускається в слоті 9.",
              L"A separate program for quests: blocks on a canvas, the links between them, a step's properties, the game beside it (where York stands, which step runs), a \"Run in the game\" button. Saves .dpquest files. Switch away with Alt+Tab. A quest from the studio runs in slot 9."),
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

struct Page {
    Tr title;
    Tr subtitle;
    Item* items;
    int count;
    bool about;  // a page without a list of settings
    void (*custom)() = nullptr;  // what draws a page without settings (null: the About text)
    bool residents = false;  // a page without settings that shows the residents' timetable instead (residents.cpp)
    bool mods = false;       // the mod manager (mods_page.cpp)
    bool net = false;        // multiplayer (net_page.cpp)
    bool hub = false;        // a page of cards: the home page, the tools, the languages
};
void DrawStory();
void DrawHome();
void DrawTools();
void DrawLanguages();
#include "menu_layout.h"

#define SETTINGS_PAGE(uk, en, subUk, subEn) {{uk, en}, {subUk, subEn}, nullptr, 0, false}
#define GFX_PAGE SETTINGS_PAGE(L"Графіка", L"Graphics", L"Екран, чіткість, тіні, колір", L"Screen, sharpness, shadows, colour")
#define CTL_PAGE SETTINGS_PAGE(L"Керування", L"Controls", L"Ґеймпад, DualSense, миша", L"Gamepad, DualSense, mouse")
#define WORLD_PAGE SETTINGS_PAGE(L"Гра і світ", L"Game and world", L"Складність, мапа, дальність промальовування", L"Difficulty, map, draw distance")
#define CHEAT_PAGE SETTINGS_PAGE(L"Читкоди", L"Cheats", L"Інструменти · діють лише цей запуск", L"Tools · for this session only")
#define SYSTEM_PAGE SETTINGS_PAGE(L"Система", L"System", L"Виправлення, збереження, журнали, вигляд панелі", L"Fixes, saves, logs, look of the panel")
// In the order of PageId (menu_layout.h); the mission editor's and the photo mode's own pages follow.
Page g_pages[] = {
    {{L"Головна", L"Home"}, {L"Найважливіше з одного погляду", L"The essentials at a glance"}, nullptr, 0, true, DrawHome, false, false, false, true},
    GFX_PAGE, GFX_PAGE, GFX_PAGE, GFX_PAGE,
    CTL_PAGE, CTL_PAGE, CTL_PAGE, CTL_PAGE,
    WORLD_PAGE, WORLD_PAGE, WORLD_PAGE,
    SETTINGS_PAGE(L"Гра і світ", L"Game and world", L"Експериментальне: ще не перевірено в грі, вмикайте по одному й повідомляйте", L"Experimental: not yet checked in the game, turn on one at a time and report"),
    {{L"Моди", L"Mods"}, {L"Переклади, текстури й інші моди з теки UltimateFix\\mods", L"Translations, textures and other mods from UltimateFix\\mods"}, nullptr, 0, true, nullptr, false, true},
    {{L"Інструменти", L"Tools"}, {L"Фоторежим, читкоди, квести, мультиплеєр", L"Photo mode, cheats, quests, multiplayer"}, nullptr, 0, true, DrawTools, false, false, false, true},
    CHEAT_PAGE, CHEAT_PAGE, CHEAT_PAGE,
    {{L"Мультиплеєр", L"Multiplayer"}, {L"Свій сервер, список серверів, підключення за адресою", L"Your own server, the server list, joining by address"}, nullptr, 0, true, nullptr, false, false, true},
    {{L"Довідник", L"Guide"}, {L"Де хто зараз за розкладом гри і куди піде далі", L"Where everyone is now by the game's timetable, and where next"}, nullptr, 0, true, nullptr, true},
    {{L"Довідник", L"Guide"}, {L"Епізод, побічні завдання, поточна ціль (лише перегляд)", L"Episode, side quests, current destination (read-only)"}, nullptr, 0, true, DrawStory},
    SYSTEM_PAGE, SYSTEM_PAGE, SYSTEM_PAGE, SYSTEM_PAGE,
    {{L"Система", L"System"}, {L"Автор і подяки", L"Author and credits"}, nullptr, 0, true},
    {{L"Мова інтерфейсу", L"Interface language"}, {L"Власні переклади: файли з теки UltimateFix\\lang", L"Your own translations: files from UltimateFix\\lang"}, nullptr, 0, true, DrawLanguages, false, false, false, true},
    // the editor's own sections (shown instead of the ones above while g_editor is set)
    {{L"Квест", L"Quest"}, {L"Редактор місій · слот, редактор у браузері, файл", L"Mission editor · slot, the editor in the browser, file"}, g_pageMsMission, (int)(sizeof(g_pageMsMission) / sizeof(Item)), false},
    {{L"Перевірка", L"Test"}, {L"Редактор місій · запустити й подивитися", L"Mission editor · run it and see"}, g_pageMsTest, (int)(sizeof(g_pageMsTest) / sizeof(Item)), false},
    // the photo mode's own window (shown instead of the menu's sections while g_studio is set); filled in MergePages
    {{L"Камера і знімок", L"Camera and picture"}, {L"Фоторежим · вільна камера, час, знімок", L"Photo mode · free camera, time, picture"}, nullptr, 0, false},
    {{L"Картинка", L"Picture look"}, {L"Фоторежим · фільтри, колір, різкість", L"Photo mode · filters, colour, sharpness"}, nullptr, 0, false},
    {{L"Костюми", L"Suits"}, {L"Фоторежим · костюм Йорка", L"Photo mode · York's suit"}, nullptr, 0, false},
    {{L"Анімації", L"Motions"}, {L"Фоторежим · поза, анімація тіла, міміка, місце Йорка", L"Photo mode · pose, body motion, face, York's place"}, nullptr, 0, false},
    {{L"Спавнер", L"Spawner"}, {L"Фоторежим · персонаж поруч із Йорком", L"Photo mode · a character next to York"}, nullptr, 0, false},
};
constexpr int kEditorPages = 2, kStudioPages = 5;
constexpr int kPageCount = (int)(sizeof(g_pages) / sizeof(Page));
constexpr int kMainPages = kPageCount - kEditorPages - kStudioPages;
static_assert(kMainPages == kLayoutPages, "g_pages and PageId do not match");
constexpr int kStudioFirst = kMainPages + kEditorPages;
bool g_studio = false;  // the photo mode's window is open in place of the menu's sections
// The photo mode and the mission editor are windows of their own: a narrow panel at the right, the picture in sight.
inline bool SideWindow() { return g_studio || g_editor; }
// The sections of the sidebar now: the menu's own, or the mission editor's
inline int PageLo() { return g_studio ? kStudioFirst : g_editor ? kMainPages : 0; }
inline int PageN() { return g_studio ? kStudioPages : g_editor ? kEditorPages : kMainPages; }

// The sidebar of the panel: seven sections. A group is a run of pages shown as tabs.
constexpr int kSections = 7;
const Tr kSectionNames[kSections] = {{L"Головна", L"Home"}, {L"Графіка", L"Graphics"}, {L"Керування", L"Controls"},
                                     {L"Гра і світ", L"Game and world"}, {L"Моди", L"Mods"}, {L"Інструменти", L"Tools"}, {L"Система", L"System"}};
const int kSectionPage[kSections] = {kHome, kGfxScreen, kCtlGeneral, kWorldPlay, kMods, kTools, kSysFixes};
const Tr kGfxTabs[4] = {{L"Екран", L"Screen"}, {L"Чіткість", L"Sharpness"}, {L"Світло й тіні", L"Light and shadows"}, {L"Колір і стиль", L"Colour and style"}};
const Tr kCtlTabs[4] = {{L"Загальне", L"General"}, {L"Бій і машина", L"Combat and driving"}, {L"DualSense", L"DualSense"}, {L"Миша", L"Mouse"}};
const Tr kWorldTabs[4] = {{L"Ґеймплей", L"Gameplay"}, {L"Мапа й мітка", L"Map and marker"}, {L"Дальність", L"Distance"}, {L"Експериментальне", L"Experimental"}};
const Tr kCheatTabs[3] = {{L"Гравець", L"Player"}, {L"Світ", L"World"}, {L"Предмети й машини", L"Items and cars"}};
const Tr kGuideTabs[2] = {{L"Жителі", L"Residents"}, {L"Сюжет", L"Story"}};
const Tr kSystemTabs[5] = {{L"Виправлення", L"Fixes"}, {L"Збереження", L"Saves"}, {L"Діагностика", L"Diagnostics"}, {L"Панель", L"Panel"}, {L"Про мод", L"About"}};
struct Group {
    int first, count, section;
    int parent;  // the page Esc / B goes back to, -1 = Esc closes the menu
    const Tr* tabs;
};
const Group kGroups[] = {{kHome, 1, 0, -1, nullptr},          {kGfxScreen, 4, 1, -1, kGfxTabs},
                         {kCtlGeneral, 4, 2, -1, kCtlTabs},   {kWorldPlay, 4, 3, -1, kWorldTabs},
                         {kMods, 1, 4, -1, nullptr},          {kTools, 1, 5, -1, nullptr},
                         {kCheatPlayer, 3, 5, kTools, kCheatTabs}, {kNet, 1, 5, kTools, nullptr},
                         {kGuideResidents, 2, 5, kTools, kGuideTabs}, {kSysFixes, 5, 6, -1, kSystemTabs},
                         {kLang, 1, -1, kHome, nullptr}};
const Group& GroupOf(int page) {
    for (const Group& g : kGroups)
        if (page >= g.first && page < g.first + g.count) return g;
    return kGroups[0];
}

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
           it.value == &g_cfg.showMessageId || it.value == &g_cfg.glyphLog || it.value == &g_cfg.glyphTheme;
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

// A change of the row needs a restart in this run: a restart row, unless its module is installed and reads it live.
bool RestartRow(const Item& it) { return it.restart && it.value && it.boot != kNoDefault; }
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
int g_hoverRow = -1;        // the item whose button the mouse is over this frame, -1 = none
int g_hoverChip = 0;        // that button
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
// The panel can be moved and resized with the mouse: its place and size are variables and everything else is worked out from them by
// UpdateLayout(). Defaults: 1080 x 616 at 100,52.
constexpr float kPanelW0 = 1080, kPanelH0 = 616, kPanelX0 = 100, kPanelY0 = 52;
constexpr float kPanelWMin = 820, kPanelHMin = 520;
float kPx = kPanelX0, kPy = kPanelY0, kPw = kPanelW0, kPh = kPanelH0;  // panel
constexpr float kSideW = 224;                                           // sidebar width
float kCx = 352, kCr = 1148;                                            // content left / right edge
float kListTop = 170, kListBottom = 508;                                // item list area
float kRowH = 55;  // 40 in the photo mode's and the mission editor's own windows
constexpr float kHeadH = 34;
float kNavH = 44;  // sidebar rows: 44, or less when a small panel would put the last one over the language buttons
float kNavTop = 150;
float kSliderX = 818, kLangY = 612;
float kHintBoxTop = 10, kHintBoxBottom = 96;  // the description box, below kListBottom
bool g_showAll = false;  // [Menu] ShowAll: the rows of the "All" view
constexpr float kConfirmW = 520, kConfirmH = 170;  // the "restore defaults?" box
float kConfirmX = 380, kConfirmY = 275;            // centred on the panel, wherever it was moved
// While settings wait for a restart, the sidebar shows how many over the language buttons, and a button that restarts the
// game. The section rows make room for them; at the default size they still are 44 units tall.
constexpr float kRestartRoom = 56, kRestartW = 176, kRestartH = 30;
bool g_restartShown = false;  // the block is laid out this frame (UpdateLayout)
float kRestartY = 572;        // the top of the button

// The photo mode's window is a narrow panel at the right edge, so that the picture stays in sight; it is not moved or sized.
constexpr float kStudioW = 376, kStudioH = 672, kStudioX = 1280 - kStudioW - 24, kStudioY = 24;
constexpr float kStudioRowH = 52, kStudioBackH = 36;
float StudioBackY() { return kPy + kPh - 82; }

void UpdateLayout() {
    static bool studioLaid = false;
    static float mainX, mainY, mainW, mainH;  // the main panel's place while a side window is shown
    if (SideWindow()) {
        if (!studioLaid) {
            studioLaid = true;
            mainX = kPx, mainY = kPy, mainW = kPw, mainH = kPh;
        }
        kPx = kStudioX, kPy = kStudioY, kPw = kStudioW, kPh = kStudioH;
        kCx = kPx + 20;
        kCr = kPx + kPw - 24;
        kRowH = kStudioRowH;
        kListTop = kPy + 92;
        kListBottom = kPy + kPh - 192;
        kHintBoxTop = 6.f;
        kHintBoxBottom = 102.f;
        kNavTop = kPy + 54;
        kSliderX = kCx;
        kLangY = StudioBackY();
        g_restartShown = false;
        kConfirmX = (1280 - kConfirmW) / 2;
        kConfirmY = (720 - kConfirmH) / 2;
        return;
    }
    if (studioLaid) {
        studioLaid = false;
        kPx = mainX, kPy = mainY, kPw = mainW, kPh = mainH;
    }
    if (kPw < kPanelWMin) kPw = kPanelWMin;
    if (kPh < kPanelHMin) kPh = kPanelHMin;
    if (kPw > 1280) kPw = 1280;
    if (kPh > 720) kPh = 720;
    if (kPx < 0) kPx = 0;
    if (kPy < 0) kPy = 0;
    if (kPx + kPw > 1280) kPx = 1280 - kPw;
    if (kPy + kPh > 720) kPy = 720 - kPh;
    kCx = kPx + kSideW + 28;
    kCr = kPx + kPw - 32;
    const bool own = g_studio || g_editor;  // their windows keep the one-line rows
    kRowH = own ? 40.f : 55.f;
    kListTop = own ? kPy + 118 : kPy + 134;
    kListBottom = own ? kPy + kPh - 160 : kPy + kPh - 144;
    kHintBoxTop = own ? 18.f : 10.f;
    kHintBoxBottom = own ? 118.f : 96.f;
    kNavTop = kPy + 98;
    kSliderX = kCr - 330;
    kLangY = kPy + kPh - 56;
    g_restartShown = PendingCount() > 0 || ModsChanged();
    kRestartY = kLangY - 10 - kRestartH;
    kNavH = (kLangY - 10 - (g_restartShown ? kRestartRoom : 0.f) - kNavTop) / (float)(own ? PageN() : kSections);
    if (kNavH > 44) kNavH = 44;
    kConfirmX = SnapWhole(kPx + (kPw - kConfirmW) / 2);  // the panel is at least 820 x 520, so the box is always inside it
    kConfirmY = SnapWhole(kPy + (kPh - kConfirmH) / 2);
}
using namespace theme;  // the colours: theme.h, the website's tokens
constexpr u32 kPanelBg = Alpha(kPanel, 0xF4);  // the panel's own alpha, which the Opacity setting then scales

struct Row {
    int item;               // >= 0: index of the item; -1: a group heading
    Tr heading;
};
Row g_rows[256];
int g_rowCount = 0;

// The main panel shows a tab's rows without headings, the less used ones only in the "All" view; the windows of the photo mode
// and the mission editor show everything under their headings, as before.
void BuildRows() {
    Page& pg = g_pages[g_page];
    const bool own = g_studio || g_editor;
    g_rowCount = 0;
    int first = -1;
    bool selShown = false;
    for (int i = 0; i < pg.count; ++i) {
        if (!own && pg.items[i].more && !g_showAll) continue;
        if (own && pg.items[i].group.uk && g_rowCount < 254) g_rows[g_rowCount++] = {-1, pg.items[i].group};
        if (g_rowCount < 255) g_rows[g_rowCount++] = {i, {nullptr, nullptr}};
        if (first < 0) first = i;
        if (i == g_sel) selShown = true;
    }
    if (!selShown) g_sel = first < 0 ? 0 : first;
}

// The selection moved by `by` shown rows; `wrap` goes round at the ends.
void MoveSelection(int by, bool wrap) {
    int items[256], n = 0, at = 0;
    for (int r = 0; r < g_rowCount; ++r)
        if (g_rows[r].item >= 0) {
            if (g_rows[r].item == g_sel) at = n;
            items[n++] = g_rows[r].item;
        }
    if (!n) return;
    at += by;
    if (at < 0) at = wrap ? n - 1 : 0;
    if (at >= n) at = wrap ? 0 : n - 1;
    g_sel = items[at];
}

float RowHeight(const Row& r) { return r.item < 0 ? kHeadH : kRowH; }

// Row index of the selected item.
int SelectedRow() {
    for (int r = 0; r < g_rowCount; ++r)
        if (g_rows[r].item == g_sel) return r;
    return 0;
}

// Makes the selected row (and the heading above it) visible.
void KeepSelectionVisible() {
    int r = SelectedRow();
    if (r > 0 && g_rows[r - 1].item < 0) --r;  // the heading above the first item of a group
    if (r < g_scroll) g_scroll = r;
    for (;;) {
        float y = kListTop;
        int last = g_scroll;
        for (int i = g_scroll; i < g_rowCount; ++i) {
            y += RowHeight(g_rows[i]);
            if (y > kListBottom) break;
            last = i;
        }
        if (SelectedRow() <= last || g_scroll >= g_rowCount - 1) break;
        ++g_scroll;
    }
}

// Largest first row for which the rest of the rows still fit the list.
int MaxScroll() {
    float y = 0;
    int r = g_rowCount;
    while (r > 0 && y + RowHeight(g_rows[r - 1]) <= kListBottom - kListTop) y += RowHeight(g_rows[--r]);
    return r;
}

void ScrollBy(int rows) {
    g_scroll += rows;
    int mx = MaxScroll();
    if (g_scroll > mx) g_scroll = mx;
    if (g_scroll < 0) g_scroll = 0;
}

bool Scrollable() {
    float y = kListTop;
    for (int i = 0; i < g_rowCount; ++i) y += RowHeight(g_rows[i]);
    return y > kListBottom;
}

// The description box under the list (Draw), and the card that shows its whole text over the list and the box. The card is
// as wide as the panel's content with the list's scroll bar, which it hides.
bool OnHintBox(float mx, float my) {
    return mx >= kCx - 12 && mx < kCr + 12 && my >= kListBottom + kHintBoxTop && my < kListBottom + kHintBoxBottom;
}
void HelpCardRect(float* x, float* y, float* w, float* h) {
    *x = kCx - 12;
    *y = kListTop;
    *w = kCr + 24 - *x;
    *h = kListBottom + kHintBoxBottom - *y;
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
                         'V', 'Q', 'E', 'F'};  // every key given to Pressed() must be here, or a held one counts every frame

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
float g_openAlpha = 1.f, g_openRise = 0.f;  // this frame's fade-in (and peek): the alpha and how far below its place the panel is
Item* g_flipItem = nullptr;   // the switch flipped last and when: its knob slides over
long long g_flipAt = 0;
constexpr float kFadeSeconds = 0.14f, kRiseUnits = 6.f;  // the switch's time is ui.h's kSwitchSeconds
constexpr float kGlideLag = 0.03f;  // the glide's time constant: within a few units of the row after about 90 ms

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

float GlideTo(Glide& g, float target, int index, int context) {
    const int moved = index > g.index ? index - g.index : g.index - index;
    if (!MotionOn() || g.frame + 1 != g_motionFrame || context != g.context || moved > 6) {
        g.pos = target;
    } else {
        // dt / (dt + lag) of the way that is left: it closes in as an exponential would (no exp() without the C runtime),
        // the same in seconds at any frame rate
        g.pos += (target - g.pos) * (g_motionDt / (g_motionDt + kGlideLag));
        const float left = target - g.pos;
        if (left < 0.25f && left > -0.25f) g.pos = target;
    }
    g.index = index;
    g.context = context;
    g.frame = g_motionFrame;
    return g.pos;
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

void SetValue(Item& it, int v) {
    if (v < it.lo) v = it.lo;
    if (v > it.hi) v = it.hi;
    if (v == *it.value) return;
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
constexpr float kConfirmBtnW = 200, kConfirmBtnH = 34, kConfirmBtnTop = 120;
float ConfirmButtonX(int i) { return kConfirmX + 40 + i * 240; }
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

// How many settings of a page differ from their defaults (the number in the sidebar).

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

// A value of a row as the row shows its values: "Off", the name, the formatted value or the number.
void FormatValue(const Item& it, int v, wchar_t* out) {
    const bool en = g_cfg.language == 1;
    if (it.kind == kBool) {
        lstrcpyW(out, v ? (en ? L"On" : L"Увімк.") : (en ? L"Off" : L"Вимк."));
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
    wsprintfW(out, L"%d", v);
}
void FormatDefault(const Item& it, wchar_t* out) { FormatValue(it, it.def, out); }

// Stores the place and size of the panel (the ini and g_cfg).
void SavePanelGeometry() {
    g_cfg.menuX = (int)kPx; g_cfg.menuY = (int)kPy; g_cfg.menuW = (int)kPw; g_cfg.menuH = (int)kPh;
    PutValue(&g_cfg.menuX, L"Menu", L"X", (int)kPx);
    PutValue(&g_cfg.menuY, L"Menu", L"Y", (int)kPy);
    PutValue(&g_cfg.menuW, L"Menu", L"Width", (int)kPw);
    PutValue(&g_cfg.menuH, L"Menu", L"Height", (int)kPh);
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
int g_focus = 1;  // the focused card of a hub page (the home page starts on the chosen preset)
int g_homePick = -1;  // the preset picked on the home page, -1 = what is set now (0 light, 1 balanced, 2 quality, 3 own)
int CurrentPreset();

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
bool g_studioFromTools = false;  // opened from the tools page (Esc goes back there), not by its key
void StudioOpen() { g_studioDo[0] = 0; g_editor = false; g_studio = true; g_studioFromTools = true; SelectPage(kStudioFirst); }
void StudioBack() { g_studioDo[1] = 0; g_studio = false; SelectPage(kTools); }
void MsBack() { g_msDo[1] = 0; g_editor = false; SelectPage(kTools); }

void SelectPage(int page) {
    if (g_studio || g_editor) g_page = PageLo() + (((page - PageLo()) % PageN()) + PageN()) % PageN();
    else g_page = page < 0 || page >= kMainPages ? kHome : page;
    g_sel = 0;
    g_homePick = -1;
    g_focus = g_page == kHome ? CurrentPreset() : 0;  // the home page starts on what is set
    g_chipRow = -1;  // the button highlight of the old page does not carry over to row 0 of this one
    g_scroll = 0;
    g_editing = false;
    g_confirm = 0;
    g_helpOpen = false;
    FlushUnsaved();  // a value held on the pad when RB / LB left its page: the About or Mods page never gets to the flush
    UpdateLayout();
    BuildRows();
}

// The next or previous section of the sidebar (a page of its own window in the photo mode and the mission editor).
void StepSection(int by) {
    if (g_studio || g_editor) {
        SelectPage(g_page + by);
        return;
    }
    int at = GroupOf(g_page).section;
    if (at < 0) at = 0;
    SelectPage(kSectionPage[(at + by + kSections) % kSections]);
}

// The next or previous tab of the section.
void StepTab(int by) {
    if (g_studio || g_editor) return;
    const Group& g = GroupOf(g_page);
    if (g.count > 1) SelectPage(g.first + (g_page - g.first + by + g.count) % g.count);
}

// Esc / B: back from a page that was opened from another one, else the menu closes.
void Back() {
    if (g_editor) {
        MsBack();
    } else if (g_studio) {  // leaving the window leaves the photo mode: the camera must not stay behind
        PhotoModeLeave();
        if (g_studioFromTools) StudioBack();
        else g_open = false, g_studio = false;
    } else if (GroupOf(g_page).parent >= 0) {
        SelectPage(GroupOf(g_page).parent);
    } else {
        g_open = false;
    }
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

// Geometry of the controls on a row.
constexpr float kChipH = 26, kChipGap = 6;  // the switch is ui.h's kSwitchW x kSwitchH

float SliderW(const Item& it) { return SideWindow() ? kCr - kCx : it.format ? 150.f : 200.f; }

float SliderPosition(const Item& it, float mx) {  // value for a mouse x on the slider
    float t = (mx - kSliderX) / SliderW(it);
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    int steps = (it.hi - it.lo) / it.step;
    int n = (int)(t * (float)steps + 0.5f);
    return (float)(it.lo + n * it.step);
}

// The buttons of an item with presets: the presets and a last one for a value of one's own.
int PresetIndex(const Item& it) {  // index of the preset equal to the value, -1 = a custom value
    for (int i = 0; i < it.presetCount; ++i)
        if (it.presets[i] == *it.value) return i;
    return -1;
}

// A row of buttons that each do something once (a quality preset, money, the hour, the weather, Apply ...): its value
// is put back to 0 at once, so it is none of the presets. The arrows only move the highlight on such a row.
bool IsActionRow(const Item& it) { return it.presets && !it.key && !it.format && PresetIndex(it) < 0; }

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

void ChipLayout(const Item& it, float* x, float* w, int* n) {
    // a last chip appears only when the value is none of the presets: it shows that value and a click types a new one
    wchar_t custom[32];
    custom[0] = 0;
    bool extra = it.format && PresetIndex(it) < 0;
    if (extra) it.format(*it.value, custom);
    *n = it.presetCount + (extra ? 1 : 0);
    float total = 0;
    for (int i = 0; i < *n; ++i) {
        w[i] = i < it.presetCount ? TextWidth(Tx(it.presetNames[i]), 15) + 24 : TextWidth(custom, 15) + 24;
        if (w[i] < 54) w[i] = 54;
        total += w[i] + (i ? kChipGap : 0);
    }
    if (SideWindow()) {  // under the label, from its left edge, squeezed when there are many
        const float room = kCr - kCx - kChipGap * (float)(*n - 1);
        const float sum = total - kChipGap * (float)(*n - 1);
        if (sum > room)
            for (int i = 0; i < *n; ++i) w[i] = w[i] * room / sum;
    }
    if (SideWindow() && it.presetCount == 1 && !it.key && *n == 1) w[0] = kCr - kCx;  // one button takes the row
    float cx = SideWindow() ? kCx : kCr - total;
    for (int i = 0; i < *n; ++i) {
        x[i] = cx;
        cx += w[i] + kChipGap;
    }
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
void SetLanguage(int language);

// The About page's one button, "Open the log folder": where it was last drawn (x, y, w, h; DrawAbout sets it every frame
// and HandleInput reads it), so a person looking for help finds the logs where they look, not only in Fixes > Diagnostics.
float g_aboutLogs[4] = {0, 0, 0, 0};
DWORD g_aboutLogsAt = 0;  // when it was drawn: a click on another page at the same place does nothing

bool AboutClick(float mx, float my) {
    if (GetTickCount() - g_aboutLogsAt > 500) return false;
    if (mx < g_aboutLogs[0] || mx >= g_aboutLogs[0] + g_aboutLogs[2] || my < g_aboutLogs[1] || my >= g_aboutLogs[1] + g_aboutLogs[3]) return false;
    DoOpenLogs();
    return true;
}

// Places drawn this frame that take a click: the tabs and the "Basic | All" toggle of the header, and the cards of a hub page.
struct Hot {
    float x, y, w, h;
    int action, arg;
};
enum { kActPreset, kActApply, kActPage, kActPhoto, kActQuests, kActLang, kActAll, kActSearch };
Hot g_cards[32];
int g_cardCount = 0;
Hot g_header[12];
int g_headerCount = 0;
bool Inside(const Hot& h, float mx, float my) { return mx >= h.x && mx < h.x + h.w && my >= h.y && my < h.y + h.h; }

bool SidebarClick(float mx, float my);
// ---- search ---------------------------------------------------------------------------------------------------
// Typed with the keyboard of the game's window; a result is a setting of the panel's pages by its name or its short line.
struct Found {
    short page, item;
};
bool g_searching = false;
wchar_t g_query[40];
int g_queryLen = 0, g_foundCount = 0, g_foundSel = 0, g_foundScroll = 0;
Found g_found[64];
constexpr float kFoundH = 34, kFoundTop = 46;  // below kListTop

bool Holds(const wchar_t* text, const wchar_t* lowerQuery) {
    if (!text) return false;
    wchar_t lower[200];
    lstrcpynW(lower, text, 200);
    CharLowerW(lower);
    for (const wchar_t* p = lower; *p; ++p) {
        int i = 0;
        while (lowerQuery[i] && p[i] == lowerQuery[i]) ++i;
        if (!lowerQuery[i]) return true;
    }
    return false;
}

void Search() {
    g_foundCount = g_foundSel = g_foundScroll = 0;
    if (!g_queryLen) return;
    wchar_t q[40];
    lstrcpynW(q, g_query, 40);
    CharLowerW(q);
    for (int p = 0; p < kMainPages; ++p) {
        const Page& pg = g_pages[p];
        if (pg.about || !pg.items) continue;
        for (int i = 0; i < pg.count && g_foundCount < 64; ++i) {
            const Item& it = pg.items[i];
            if (it.value == &g_resetPick) continue;
            // in the menu's language, in the other one, and in a community translation
            if (Holds(it.label.uk, q) || Holds(it.label.en, q) || Holds(it.brief.uk, q) || Holds(it.brief.en, q) || Holds(Loc(Tx(it.label)), q))
                g_found[g_foundCount++] = {(short)p, (short)i};
        }
    }
}

void SearchStart() {
    g_searching = true;
    g_queryLen = 0;
    g_query[0] = 0;
    Search();
}

void SearchJump(int n) {
    if (n < 0 || n >= g_foundCount) return;
    const Found f = g_found[n];
    g_searching = false;
    if (g_pages[f.page].items[f.item].more) g_showAll = true;  // a rarely used one: the "All" view, for now
    SelectPage(f.page);
    g_sel = f.item;
    BuildRows();
    KeepSelectionVisible();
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

int FoundShown() {
    const int n = (int)((kPy + kPh - 52 - (kListTop + kFoundTop)) / kFoundH);
    return n < 1 ? 1 : n;
}

void SearchInput(unsigned pad) {
    SearchTyping();
    if (Pressed(VK_ESCAPE) || (pad & kPadBack)) {
        g_searching = false;
        g_wheel = 0;
        return;
    }
    if (Pressed(VK_DOWN) || (pad & kPadDown)) ++g_foundSel;
    if (Pressed(VK_UP) || (pad & kPadUp)) --g_foundSel;
    g_foundScroll -= g_wheel;
    g_wheel = 0;
    if (g_foundSel >= g_foundCount) g_foundSel = g_foundCount - 1;
    if (g_foundSel < 0) g_foundSel = 0;
    const int shown = FoundShown();
    if (g_foundSel < g_foundScroll && (Down(VK_UP) || (pad & kPadUp))) g_foundScroll = g_foundSel;
    if (g_foundSel >= g_foundScroll + shown && (Down(VK_DOWN) || (pad & kPadDown))) g_foundScroll = g_foundSel - shown + 1;
    if (g_foundScroll > g_foundCount - shown) g_foundScroll = g_foundCount - shown;
    if (g_foundScroll < 0) g_foundScroll = 0;
    if (Pressed(VK_RETURN) || (pad & kPadAccept)) {
        SearchJump(g_foundSel);
        return;
    }
    float mx, my;
    if (!MousePosition(&mx, &my)) return;
    const float top = kListTop + kFoundTop;
    const int row = my >= top && mx >= kCx - 12 && mx < kCr + 12 ? g_foundScroll + (int)((my - top) / kFoundH) : -1;
    const bool on = row >= 0 && row < g_foundCount && row < g_foundScroll + shown;
    if (on && g_mouseMoved) g_foundSel = row;
    if (Pressed(VK_LBUTTON)) {
        if (on) SearchJump(row);
        else if (SidebarClick(mx, my)) g_searching = false;
    }
}

void DrawSearch() {
    const bool en = g_cfg.language == 1;
    const float x = kCx, w = kCr - kCx;
    FillRoundFramed(x, kListTop, w, 34, 8, kBg, kAccent);
    const bool blink = (GetTickCount() / 500) & 1;
    wchar_t line[48];
    wsprintfW(line, L"%s%s", g_query, blink ? L"|" : L"");
    if (g_queryLen || blink) DrawText(line, x + 12, kListTop + 7, kWhite, 15);
    if (!g_queryLen) DrawText(en ? L"Type a part of a setting's name" : L"Напишіть частину назви налаштування", x + 22, kListTop + 7, kFaint, 15);
    const float top = kListTop + kFoundTop;
    if (g_queryLen && !g_foundCount) DrawText(en ? L"Nothing found." : L"Нічого не знайдено.", x, top + 6, kMuted, 15);
    const int shown = FoundShown();
    for (int i = g_foundScroll; i < g_foundCount && i < g_foundScroll + shown; ++i) {
        const float y = top + (float)(i - g_foundScroll) * kFoundH;
        const Found f = g_found[i];
        const Item& it = g_pages[f.page].items[f.item];
        if (i == g_foundSel) {
            FillRect(x - 12, y + 1, w + 24, kFoundH - 2, kSelected);
            FillRect(x - 12, y + 1, 3, kFoundH - 2, kAccent);
        }
        const Group& group = GroupOf(f.page);
        wchar_t where[120];
        const wchar_t* section = group.section >= 0 ? Tx(kSectionNames[group.section]) : L"";
        if (group.tabs) wsprintfW(where, L"%s  ·  %s", section, Tx(group.tabs[f.page - group.first]));
        else lstrcpynW(where, section, 120);
        const float ww = TextWidth(where, 12);
        DrawFitted(Tx(it.label), x, y + 7, i == g_foundSel ? kWhite : kText, 15, w - ww - 16);
        DrawText(where, kCr - ww, y + 9, kFaint, 12);
    }
    DrawFitted(en ? L"↑ ↓ choose     Enter go to it     Esc close" : L"↑ ↓ вибір     Enter перейти     Esc закрити", x, kPy + kPh - 36, kFaint, 13, w);
}

bool HeaderClick(float mx, float my) {
    for (int i = 0; i < g_headerCount; ++i) {
        const Hot& h = g_header[i];
        if (!Inside(h, mx, my)) continue;
        if (h.action == kActPage) {
            SelectPage(h.arg);
        } else if (h.action == kActSearch) {
            SearchStart();
        } else {
            g_showAll = h.arg != 0;
            WritePrivateProfileStringW(L"Menu", L"ShowAll", g_showAll ? L"1" : L"0", g_paths.iniFile);
            g_scroll = 0;
            BuildRows();
            KeepSelectionVisible();
        }
        return true;
    }
    return false;
}

float LangButtonY() { return kPy + kPh - 56; }

// Clicks in the sidebar: a section, the restart button or the language. Returns true when the click was used.
bool SidebarClick(float mx, float my) {
    if (SideWindow()) {  // no sidebar: only the way back at the bottom
        if (mx >= kPx + 20 && mx < kPx + kPw - 20 && my >= StudioBackY() && my < StudioBackY() + kStudioBackH) {
            if (g_editor) {
                MsBack();
            } else {
                PhotoModeLeave();
                StudioBack();
            }
            return true;
        }
        return false;
    }
    if (g_restartShown && mx >= kPx + 24 && mx < kPx + 24 + kRestartW && my >= kRestartY && my < kRestartY + kRestartH) {
        AskRestart();
        return true;
    }
    const bool own = g_studio || g_editor;
    const int n = own ? PageN() : kSections;
    for (int i = 0; i < n; ++i) {
        float y = kNavTop + i * kNavH;
        if (mx >= kPx && mx < kPx + kSideW && my >= y && my < y + kNavH) {
            SelectPage(own ? PageLo() + i : kSectionPage[i]);
            return true;
        }
    }
    if (mx >= kPx + 20 && mx < kPx + kSideW - 20 && my >= LangButtonY() && my < LangButtonY() + 36) {
        // the language in the panel; in the photo mode's and the mission editor's windows the way back stands there
        if (g_editor) MsBack();
        else if (g_studio) StudioBack();
        else SelectPage(kLang);
        return true;
    }
    return false;
}

void SetLanguage(int language);
void RunCard(const Hot& c);
int SelectedTriggerKind();
bool DragFigure(float mx, float my);  // the photo mode: a character taken with the mouse (further down)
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

// The rows a pad trigger moves the selection by: about a screen of the list.
int PageRows() {
    const int n = (int)((kListBottom - kListTop) / kRowH) - 1;
    return n < 1 ? 1 : n;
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

// Moving and resizing the panel with the mouse, on every page (the About, Mods, Residents and Story pages return from
// HandleInput before its settings part, which held this until 0.7.9: there the panel could not be moved). True when the mouse
// was used for it this frame.
bool PanelMoveResize() {
    if (SideWindow()) return false;
    float mx, my;
    if (!MousePosition(&mx, &my)) return false;
    const bool click = Pressed(VK_LBUTTON);
    const bool held = Down(VK_LBUTTON);
    // moving and resizing the panel: the header (the top strip) moves it, the corner resizes it, a double click on the corner resets it
    static bool movingPanel = false, resizingPanel = false;
    static float grabX = 0, grabY = 0;
    static DWORD lastCornerClick = 0;
    if (!held) {
        if (movingPanel || resizingPanel) SavePanelGeometry();
        movingPanel = resizingPanel = false;
    }
    bool onCorner = mx >= kPx + kPw - 24 && mx <= kPx + kPw + 6 && my >= kPy + kPh - 24 && my <= kPy + kPh + 6;
    bool onHeader = mx >= kPx && mx < kPx + kPw && my >= kPy && my < kPy + 84;
    if (click && onCorner) {
        DWORD now = GetTickCount();
        if (now - lastCornerClick < 450) {
            kPx = kPanelX0; kPy = kPanelY0; kPw = kPanelW0; kPh = kPanelH0;
            UpdateLayout();
            SavePanelGeometry();
            BuildRows();
            KeepSelectionVisible();
        } else {
            resizingPanel = true;
        }
        lastCornerClick = now;
        return true;
    }
    if (click && onHeader && !resizingPanel) {
        movingPanel = true;
        grabX = mx - kPx;
        grabY = my - kPy;
        return true;
    }
    // The dragged place and size are kept on whole layout units: a fractional one stayed for the whole session (only the
    // ini got whole numbers) and put every edge of the menu between two units.
    if (movingPanel && held) {
        kPx = SnapWhole(mx - grabX);
        kPy = SnapWhole(my - grabY);
        UpdateLayout();
        return true;
    }
    if (resizingPanel && held) {
        kPw = SnapWhole(mx - kPx + 10);
        kPh = SnapWhole(my - kPy + 10);
        // the size stops at the screen edge; otherwise UpdateLayout moved the panel instead and it crept away frame by frame
        if (kPx + kPw > 1280) kPw = 1280 - kPx;
        if (kPy + kPh > 720) kPh = 720 - kPy;
        UpdateLayout();
        KeepSelectionVisible();
        return true;
    }
    return false;
}

void HandleInput(bool foreground) {
    Page& pg = g_pages[g_page];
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
    // The photo page previews the filters on the live picture, and the panel covers most of it: held, the right mouse button
    // or L3 fades the panel away (OnFrame) and nothing else of the menu reacts meanwhile (a click or a key would act on rows
    // nobody can see). Not over a question: its answer must stay in sight.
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
    if (g_searching) {
        SearchInput(pad);
        return;
    }
    if (!g_studio && !g_editor && !g_confirm && Down(VK_CONTROL) && Pressed('F')) {
        SearchTyping();  // what is held now is not typed into the field
        SearchStart();
        return;
    }
    if (g_confirm) {  // the question (restore defaults, restart): ← → pick a button, Enter / A presses it; Y yes, Esc / N / B no
        g_wheel = 0;
        if (Pressed(VK_LEFT) || (pad & kPadLeft)) g_confirmFocus = 0;
        if (Pressed(VK_RIGHT) || (pad & kPadRight)) g_confirmFocus = 1;
        float mx, my;
        const bool at = MousePosition(&mx, &my);
        if (at && g_mouseMoved) {  // the ring follows the mouse onto a button, as hover selects a row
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
        return;
    }
    if (g_helpOpen && !pg.about) {  // the description card: ↑ ↓, the wheel and PgUp / PgDn (LT / RT) scroll it
        g_hoverRow = -1;  // no button of the list under it lights up
        int lines = -g_wheel * 2;
        g_wheel = 0;
        if (Pressed(VK_UP) || (pad & kPadUp)) --lines;
        if (Pressed(VK_DOWN) || (pad & kPadDown)) ++lines;
        if (Pressed(VK_PRIOR) || (pad & kPadPageUp)) lines -= g_helpPage;
        if (Pressed(VK_NEXT) || (pad & kPadPageDown)) lines += g_helpPage;
        g_helpScroll += lines;
        if (g_helpScroll > g_helpMax) g_helpScroll = g_helpMax;
        if (g_helpScroll < 0) g_helpScroll = 0;
        // Esc, F1, B, R3 or a click outside the card closes it; the click does nothing else (it lands on the list or the sidebar)
        float mx, my, cx, cy, cw, ch;
        HelpCardRect(&cx, &cy, &cw, &ch);
        const bool outside = Pressed(VK_LBUTTON) && MousePosition(&mx, &my) && (mx < cx || mx >= cx + cw || my < cy || my >= cy + ch);
        if (Pressed(VK_ESCAPE) || Pressed(VK_F1) || (pad & (kPadBack | kPadDetails)) || outside) g_helpOpen = false;
        return;
    }
    {  // the FPS panel is dragged while the menu is open, where the menu's own panel does not cover it
        float fx = 0, fy = 0;
        const bool at = MousePosition(&fx, &fy);
        const bool outside = fx < kPx || fx >= kPx + kPw || fy < kPy || fy >= kPy + kPh;
        if (at && PerfPanelMouse(fx, fy, outside && Pressed(VK_LBUTTON), Down(VK_LBUTTON))) {
            g_wheel = 0;
            return;
        }
    }
    {  // the tabs and the toggle lie on the header, which moves the panel: they come first
        float hx = 0, hy = 0;
        if (Down(VK_LBUTTON) && MousePosition(&hx, &hy)) {
            bool onHeader = false;
            for (int i = 0; i < g_headerCount; ++i) onHeader = onHeader || Inside(g_header[i], hx, hy);
            if (onHeader) {
                if (Pressed(VK_LBUTTON)) HeaderClick(hx, hy);
                g_wheel = 0;
                return;
            }
        }
    }
    if (PanelMoveResize()) {
        g_wheel = 0;
        return;
    }
    const int pageBefore = g_page;
    if (pg.net && NetPageTyping()) {  // a text field of the multiplayer page has the keyboard
        float mx = 0, my = 0;
        const bool click = Pressed(VK_LBUTTON) && MousePosition(&mx, &my);
        NetPageInput(false, false, false, click, mx, my);
        g_wheel = 0;
        return;
    }
    const bool own = g_studio || g_editor;
    if (pg.hub) {  // cards: the arrows move the focus, Enter / A presses, the mouse points and clicks
        if (Pressed(VK_ESCAPE) || (pad & kPadBack)) Back();
        if (Pressed('R') || (pad & kPadAction)) AskRestart();
        if (Pressed(VK_TAB)) StepSection((GetAsyncKeyState(VK_SHIFT) & 0x8000) ? -1 : 1);
        if (Pressed(VK_NEXT) || (pad & kPadNextSection)) StepSection(1);
        if (Pressed(VK_PRIOR) || (pad & kPadPrevSection)) StepSection(-1);
        if (g_page != pageBefore) {
            g_wheel = 0;
            return;
        }
        int step = 0;
        if (Pressed(VK_LEFT) || Pressed(VK_UP) || (pad & (kPadLeft | kPadUp)) || g_wheel > 0) --step;
        if (Pressed(VK_RIGHT) || Pressed(VK_DOWN) || (pad & (kPadRight | kPadDown)) || g_wheel < 0) ++step;
        g_wheel = 0;
        if (g_cardCount) g_focus = (g_focus + step + g_cardCount) % g_cardCount;
        float mx = 0, my = 0;
        const bool at = MousePosition(&mx, &my);
        if (at && g_mouseMoved)
            for (int i = 0; i < g_cardCount; ++i)
                if (Inside(g_cards[i], mx, my)) g_focus = i;
        if (Pressed(VK_LBUTTON) && at && !SidebarClick(mx, my)) {
            for (int i = 0; i < g_cardCount; ++i)
                if (Inside(g_cards[i], mx, my)) {
                    g_focus = i;
                    RunCard(g_cards[i]);
                    return;
                }
        } else if ((Pressed(VK_RETURN) || Pressed(VK_SPACE) || (pad & kPadAccept)) && g_focus < g_cardCount) {
            RunCard(g_cards[g_focus]);
        }
        return;
    }
    if (pg.about) {  // nothing to change on this page: keys for the sections, clicks for the sidebar
        if ((Pressed(VK_ESCAPE) || (pad & kPadBack)) && !(pg.mods && ModsPageBack())) Back();
        if (!pg.net && (Pressed('R') || (!pg.mods && (pad & kPadAction)))) AskRestart();  // X / Square is the mod's folder on the Mods page
        if (Pressed(VK_TAB)) StepSection((GetAsyncKeyState(VK_SHIFT) & 0x8000) ? -1 : 1);
        if (Pressed(VK_NEXT) || (pad & kPadNextSection)) StepSection(1);
        if (Pressed(VK_PRIOR) || (pad & kPadPrevSection)) StepSection(-1);
        if (!pg.mods && !pg.net) {  // those two pages use the triggers and letters themselves
            if (Pressed('E') || (!pg.residents && (pad & kPadPageDown))) StepTab(1);
            if (Pressed('Q') || (!pg.residents && (pad & kPadPageUp))) StepTab(-1);
        }
        if (g_page != pageBefore) {  // the rest belongs to the page that was left
            g_wheel = 0;
            return;
        }
        if (pg.residents)
            ResidentsScroll(-g_wheel * 2 + ((Pressed(VK_DOWN) || (pad & kPadDown)) ? 1 : 0) - ((Pressed(VK_UP) || (pad & kPadUp)) ? 1 : 0) +
                            ((pad & kPadPageDown) ? PageRows() : 0) - ((pad & kPadPageUp) ? PageRows() : 0));
        float mx = 0, my = 0;
        const bool click = Pressed(VK_LBUTTON) && MousePosition(&mx, &my);
        if (pg.mods) {
            const int dx = (Pressed(VK_RIGHT) || (pad & kPadRight) ? 1 : 0) - (Pressed(VK_LEFT) || (pad & kPadLeft) ? 1 : 0);
            const int dy = (Pressed(VK_DOWN) || (pad & kPadDown) || g_wheel < 0 ? 1 : 0) - (Pressed(VK_UP) || (pad & kPadUp) || g_wheel > 0 ? 1 : 0);
            ModsPageInput(dx, dy, Pressed(VK_RETURN) || (pad & kPadAccept), Pressed(VK_SPACE) || (pad & kPadReset), (pad & kPadAction) != 0,
                          click && !SidebarClick(mx, my), mx, my);
        } else if (pg.net) {
            NetPageInput(Pressed(VK_UP) || g_wheel > 0 || (pad & kPadUp), Pressed(VK_DOWN) || g_wheel < 0 || (pad & kPadDown),
                         Pressed(VK_RETURN) || (pad & kPadAccept), click && !SidebarClick(mx, my), mx, my);
        } else if (click) {
            if (!SidebarClick(mx, my) && !pg.custom && !pg.residents) AboutClick(mx, my);  // only the About text has a button
        }
        g_wheel = 0;
        return;
    }
    if (g_editing) {
        Item& it = pg.items[g_sel];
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
        if (Pressed(VK_LBUTTON)) g_editing = false;  // a click elsewhere cancels
        return;
    }
    if (Pressed(VK_F1) || (pad & kPadDetails)) {
        OpenHelp();
        g_wheel = 0;
        return;
    }
    if (Pressed(VK_ESCAPE) || (pad & kPadBack)) Back();
    if (g_page != pageBefore) {
        g_wheel = 0;
        return;
    }
    if (Pressed('R') || (pad & kPadAction)) AskRestart();
    if ((Pressed('V') || (!own && (pad & kPadPeek))) && g_sel < pg.count && CanCompare(pg.items[g_sel])) {
        CompareStart(pg.items[g_sel]);
        return;
    }
    int prevSel = g_sel;
    if (Pressed(VK_UP)) MoveSelection(-1, true);
    if (Pressed(VK_DOWN)) MoveSelection(1, true);
    // The pad's Up/Down wrap around at the ends on a press only: a held one stops there instead of running round again.
    if (pad & kPadUp) MoveSelection(-1, !(g_padRepeat & kPadUp));
    if (pad & kPadDown) MoveSelection(1, !(g_padRepeat & kPadDown));
    if (own && (pad & kPadPageUp)) MoveSelection(-PageRows(), false);
    if (own && (pad & kPadPageDown)) MoveSelection(PageRows(), false);
    if (g_chipRow != g_sel) {
        g_chipRow = g_sel;
        g_chipSel = 0;
    }
    {
        Item& it = pg.items[g_sel];
        bool numeric = it.kind == kInt && !it.names && it.key;
        bool action = IsActionRow(it);
        const bool slider = it.kind == kInt && !it.names && !it.presets;
        int dir = Pressed(VK_RIGHT) ? +1 : Pressed(VK_LEFT) ? -1 : 0;
        int scale = 1;  // steps per change: a slider held on the pad speeds up
        if (!dir && (pad & (kPadLeft | kPadRight))) {
            const unsigned bit = (pad & kPadRight) ? kPadRight : kPadLeft;
            const bool again = (g_padRepeat & bit) != 0;
            if (!(again && it.kind == kBool)) {  // a held direction must not flip a switch on and off ten times a second
                dir = bit == kPadRight ? +1 : -1;
                if (again && slider) scale = MenuPadStepScale(MenuPadRepeats(g_pad, bit));
                g_padHolding = again;  // the first press is written at once, the repeats when the direction is let go
            }
        }
        if (dir) {
            if (action) {  // only the highlight moves: a stray arrow must not apply a preset or spend money
                g_chipSel += dir;
                if (g_chipSel < 0) g_chipSel = 0;
                if (g_chipSel >= it.presetCount) g_chipSel = it.presetCount - 1;
            } else if (it.presets) {  // step through the presets
                int i = PresetIndex(it);
                if (i < 0) {   // a custom value: the nearest preset in that direction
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
        g_padHolding = false;  // A, Y or a key below writes at once
        if (action) {  // Enter, Space or A presses the highlighted button
            if (Pressed(VK_RETURN) || Pressed(VK_SPACE) || (pad & kPadAccept)) {
                int i = g_chipSel < 0 ? 0 : (g_chipSel >= it.presetCount ? it.presetCount - 1 : g_chipSel);
                SetValue(it, it.presets[i]);
            }
        } else {
            if (Pressed(VK_RETURN)) {
                if (numeric) BeginEdit();
                else Change(it, +1);
            }
            if (pad & kPadAccept) {  // A: as Enter, but the number box starts with the value, which the pad then steps
                if (numeric) BeginPadEdit(it);
                else Change(it, +1);
            }
            if (Pressed(VK_SPACE)) Change(it, +1);
        }
        // Backspace (Y on the pad): this one setting back to its default, no question (one value, and it is shown in the
        // description). The typing box returned above, so its Backspace never gets here; not during a slider drag, which
        // would take it back.
        if ((Pressed(VK_BACK) || (pad & kPadReset)) && Changed(it) && !g_dragging) SetValue(it, it.def);
    }
    if (Pressed(VK_TAB)) StepSection((GetAsyncKeyState(VK_SHIFT) & 0x8000) ? -1 : 1);
    if (Pressed(VK_NEXT) || (pad & kPadNextSection)) StepSection(1);
    if (Pressed(VK_PRIOR) || (pad & kPadPrevSection)) StepSection(-1);
    const bool trying = SelectedTriggerKind() != 0;  // L2 / R2 are for feeling the effect there
    if (!own && (Pressed('E') || (!trying && (pad & kPadPageDown)))) StepTab(1);
    if (!own && (Pressed('Q') || (!trying && (pad & kPadPageUp)))) StepTab(-1);
    if (SideWindow() && Pressed('E')) SelectPage(g_page + 1);
    if (SideWindow() && Pressed('Q')) SelectPage(g_page - 1);
    if (g_page != pageBefore) {
        // The mouse code below works on the rows of the new page (SelectPage rebuilt them) but `pg` is still the old page:
        // an item index of one looked up in the other could even run past its end.
        g_wheel = 0;
        return;
    }

    if (SideWindow()) {  // a figure in the picture is taken, moved and turned with the mouse
        float dx = 0, dy = 0;
        if (MousePosition(&dx, &dy) && DragFigure(dx, dy)) {
            g_wheel = 0;
            return;
        }
    }

    // the wheel scrolls the list
    int wheel = g_wheel;
    g_wheel = 0;
    if (wheel) ScrollBy(-wheel * 2);

    float mx, my;
    bool click = Pressed(VK_LBUTTON);
    bool held = Down(VK_LBUTTON);
    g_hoverRow = -1;  // found again below while the mouse is over a button
    if (!held) {
        g_dragging = false;
        // A pad hold writes its value when Left/Right is let go, not in the gaps between its repeats.
        if (!g_padOn || !(g_pad.down & (kPadLeft | kPadRight))) FlushUnsaved();
    }
    if (MousePosition(&mx, &my)) {
        if (click && SidebarClick(mx, my)) return;
        if (click && OnHintBox(mx, my)) {  // the description box: its whole text on a card
            OpenHelp();
            return;
        }
        // the scroll bar: click or drag
        if (Scrollable()) {
            bool onBar = mx >= kCr + 4 && mx <= kCr + 30 && my >= kListTop && my <= kListBottom;
            if (click && onBar) g_dragScroll = true;
            if (!held) g_dragScroll = false;
            if (g_dragScroll) {
                float t = (my - kListTop) / (kListBottom - kListTop);
                if (t < 0) t = 0;
                if (t > 1) t = 1;
                g_scroll = (int)(t * (float)MaxScroll() + 0.5f);
                return;
            }
        }
        float y = kListTop;
        for (int r = g_scroll; r < g_rowCount; ++r) {
            float h = RowHeight(g_rows[r]);
            if (y + h > kListBottom) break;
            int idx = g_rows[r].item;
            if (idx >= 0 && my >= y && my < y + h && mx >= kCx - 8 && mx <= kCr + 8) {
                Item& it = pg.items[idx];
                bool slider = it.kind == kInt && !it.names && !it.presets;
                if (it.presets && !g_padMode) {  // the button under the mouse lights up, like a row does
                    float hx[8], hw[8];
                    int hn;
                    ChipLayout(it, hx, hw, &hn);
                    for (int i = 0; i < hn; ++i)
                        if (mx >= hx[i] && mx < hx[i] + hw[i]) {
                            g_hoverRow = idx;
                            g_hoverChip = i;
                        }
                }
                if (click || (held && g_dragging && idx == g_sel)) {
                    g_sel = idx;
                    if (it.kind == kBool) {
                        if (click) Change(it, +1);
                    } else if (it.presets) {
                        if (click) {
                            float cx[8], cw[8];
                            int n;
                            ChipLayout(it, cx, cw, &n);
                            for (int i = 0; i < n; ++i)
                                if (mx >= cx[i] && mx < cx[i] + cw[i]) {
                                    g_chipRow = idx;
                                    g_chipSel = i;
                                    if (i < it.presetCount) SetValue(it, it.presets[i]);
                                    else BeginEdit();  // the last one: a value of one's own
                                }
                        }
                    } else if (slider && mx >= kSliderX - 14 && mx <= kSliderX + SliderW(it) + 14 && (!SideWindow() || my >= y + 24 || (held && g_dragging))) {
                        g_dragging = true;
                        SetValue(it, (int)SliderPosition(it, mx));
                    } else if (slider && click && mx > kSliderX + SliderW(it) + 14) {
                        BeginEdit();  // a click on the number: type a value
                    } else if (click && it.names) {
                        // only a click on the value changes it (left half back, right half on); a click on the label just selects
                        wchar_t value[40];
                        wsprintfW(value, L"‹  %s  ›", Tx(it.names[*it.value - it.lo]));
                        float vw = TextWidth(value, 18);
                        if (mx >= kCr - vw - 8) Change(it, mx < kCr - vw / 2 ? -1 : +1);
                    }
                } else if (!held && g_mouseMoved) {
                    g_sel = idx;  // hover selects, when the mouse moved over the row (a resting cursor leaves the keys and the pad alone)
                }
            }
            y += h;
        }
        if (held && g_dragging) {
            Item& it = pg.items[g_sel];
            if (it.kind == kInt && !it.names && !it.presets) SetValue(it, (int)SliderPosition(it, mx));
        }
    }
    if (g_sel != prevSel) KeepSelectionVisible();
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

// A button's name for a line of plain text (a description, a question): 0 Accept, 1 Back, 2 Reset, 3 the open pair.
const wchar_t* PadWord(int which) {
    const bool en = g_cfg.language == 1;
    if (!PadSony()) {
        static const wchar_t* const xbox[4] = {L"A", L"B", L"Y", L"View + Menu"};
        return xbox[which & 3];
    }
    static const wchar_t* const uk[4] = {L"хрестик", L"коло", L"трикутник", L"Create + Options"};
    static const wchar_t* const enPs[4] = {L"Cross", L"Circle", L"Triangle", L"Create + Options"};
    return (en ? enPs : uk)[which & 3];
}

// One button as a small key cap: a disc for a face button, a rounded box for the others. Only characters every font of
// Windows and Wine has (WGL4: × ○ ▲ □), so no button turns into an empty box. Returns its width; `draw` false only measures.
// The cap is px + 3 high and starts one unit above the line, so the caps of the two hint lines (16 units apart) never overlap.
float PadCap(const wchar_t* label, bool disc, float x, float y, int px, bool draw) {
    const int fpx = px - 2;
    const float h = (float)px + 3.f, tw = TextWidth(label, fpx, kSemibold);
    const float w = disc ? (tw + 7.f > h ? tw + 7.f : h) : tw + 10.f;
    if (draw) {
        FillRoundFramed(x, y - 1.f, w, h, disc ? h / 2.f : 4.f, kHover, kLine2);
        DrawText(label, x + (w - tw) / 2.f, y - 1.f + (h - (float)fpx) / 2.f - 1.f, kText, fpx, kSemibold);
    }
    return w;
}

// A button as the pad's own icon from the mod's glyph atlas (UltimateFix\glyphs\gamepad\xbox.png or playstation.png: the
// pictures the game shows for its buttons, 8x8 cells of 128), the size and place of a key cap, so the menu's hints look like
// the game's. Returns the width, 0 when the atlas cannot be read (the caller then draws a key cap).
float PadIcon(int row, int col, float x, float y, int px, bool draw) {
    wchar_t path[MAX_PATH + 64];
    wsprintfW(path, L"%sUltimateFix\\glyphs\\gamepad\\%s", g_paths.gameDir, PadSony() ? L"playstation.png" : L"xbox.png");
    void* tex = ImageTexture(path, nullptr, nullptr);
    if (!tex) return 0.f;
    const float s = (float)px + 5.f;  // the icons fill about 120 of their 128-pixel cell
    if (draw) DrawImage(tex, x, y - 2.f, s, s, (float)col / 8.f, (float)row / 8.f, (float)(col + 1) / 8.f, (float)(row + 1) / 8.f);
    return s;
}

// The cap(s) of a token: {A} {B} {X} {Y} {LB} {RB} {LT} {RT} {R3} {L3} {OPEN}. Returns the width, 0 for an unknown token.
float PadToken(const wchar_t* t, int n, float x, float y, int px, bool draw) {
    auto is = [t, n](const wchar_t* s) {
        int i = 0;
        while (i < n && s[i] && s[i] == t[i]) ++i;
        return i == n && !s[i];
    };
    const bool ps = PadSony();
    // the icon from the atlas cell (row, col), or a key cap with the label when the atlas is missing
    auto button = [&](int row, int col, const wchar_t* label, bool disc, float at) {
        const float w = PadIcon(row, col, at, y, px, draw);
        return w > 0.f ? w : PadCap(label, disc, at, y, px, draw);
    };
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

// The box a number is typed into, right-aligned on a row.
void DrawEditBox(float y) {
    float w = 150;
    FillRoundFramed(kCr - w, y + 6, w, 28, 6, kBg, kAccent, 2);
    wchar_t text[16];
    wsprintfW(text, L"%s|", g_editText);
    float tw = TextWidth(text, 18);
    DrawText(text, kCr - 10 - tw, y + 10, kText, 18);
}

// Where the row's control lies across the row (the switch, the value, the buttons, the slider and its number), as DrawItemRow
// lays it out. False while a number is typed: the edit box has its own red frame.
bool ControlSpan(const Item& it, float* x0, float* x1) {
    *x1 = kCr;
    if (it.kind == kBool) {
        *x0 = kCr - kSwitchW;
    } else if (g_editing) {
        return false;
    } else if (it.names) {
        wchar_t v[40];
        wsprintfW(v, L"‹  %s  ›", Tx(it.names[*it.value - it.lo]));
        *x0 = kCr - TextWidth(v, 18);
    } else if (it.presets) {
        float bx[8], bw[8];
        int bn;
        ChipLayout(it, bx, bw, &bn);
        *x0 = bx[0];
    } else {
        *x0 = kSliderX - 8;  // the knob's half sticks out at the minimum
    }
    return true;
}

// With the pad driving there is no cursor to say where a press goes, and from the sofa the highlight's grey is faint: a
// quiet kFaint outline (the frame of a hovered chip) around the selected row's control shows what ← → and A act on; kLine2
// would be about 1.15:1 on the highlight and vanish into an off switch's track. Drawn with the highlight (Draw), so
// it glides with it, and filled with the highlight's colour, so the control drawn over it looks the same as before.
void DrawPadFocus(const Item& it, float rowY) {
    float x0, x1;
    if (!ControlSpan(it, &x0, &x1)) return;
    const float h = 32, cy = rowY + kRowH / 2;
    FillRoundFramed(x0 - 8, cy - h / 2, x1 - x0 + 16, h, it.kind == kBool ? h / 2 : 8, kSelected, kFaint, 2);
}

// `sel` only picks the colours: the highlight under the selected row is drawn by Draw, which lets it glide between rows.
// A row of the photo window: the name with the value at its right, and under them the slider or the buttons.
void DrawStudioRow(Item& it, float y, bool sel) {
    const float w = kCr - kCx;
    const u32 name = sel ? kWhite : kText;
    wchar_t value[48];
    if (it.kind == kBool) {
        DrawFitted(Tx(it.label), kCx, y + 16, name, 14, w - kSwitchW - 12);
        const float travel = &it == g_flipItem ? MotionProgress(g_flipAt, kSwitchSeconds) : 1.f;
        Switch(kCr - kSwitchW, y + (kRowH - kSwitchH) / 2, *it.value != 0, travel);
        return;
    }
    if (sel && g_editing) {
        DrawFitted(Tx(it.label), kCx, y + 16, name, 14, w - 164);
        DrawEditBox(y + (kRowH - 40) / 2);
        return;
    }
    if (it.names) {
        wsprintfW(value, L"‹  %s  ›", Tx(it.names[*it.value - it.lo]));
        const float vw = TextWidth(value, 14);
        DrawFitted(Tx(it.label), kCx, y + 16, name, 14, w - vw - 12);
        DrawText(value, kCr - vw, y + 16, sel ? kAccentText : kMuted, 14);
        return;
    }
    if (it.presets) {
        float cx[8], cw[8];
        int n;
        ChipLayout(it, cx, cw, &n);
        const bool actionRow = IsActionRow(it);
        const bool single = it.presetCount == 1 && !it.key;
        if (!single) DrawFitted(Tx(it.label), kCx, y + 6, name, 14, w);
        const int cur = PresetIndex(it);
        for (int i = 0; i < n; ++i) {
            const bool active = i == cur || (i == it.presetCount && cur < 0);
            const bool focus = sel && actionRow && g_chipRow == g_sel && i == g_chipSel;
            u32 fill = kRaised, frame = kLine2, text = actionRow ? kText : kMuted;
            if (active || focus) fill = frame = kAccent, text = kWhite;
            wchar_t label[48];
            if (i >= it.presetCount) it.format(*it.value, label);
            else lstrcpynW(label, single ? Tx(it.label) : Tx(it.presetNames[i]), 48);
            const float bx = single ? kCx : cx[i], bw = single ? w : cw[i], by = single ? y + 11 : y + 26, bh = single ? 30.f : 22.f;
            FillRoundFramed(bx, by, bw, bh, 6, fill, frame);
            const int px = single ? 14 : 13;
            float tw = TextWidth(label, px);
            if (tw > bw - 8) tw = bw - 8;
            DrawFitted(label, bx + (bw - tw) / 2, by + (single ? 5 : 2), text, px, bw - 6);
        }
        return;
    }
    if (it.format) it.format(*it.value, value);
    else wsprintfW(value, L"%d", *it.value);
    const float vw = TextWidth(value, 14);
    if (it.hi <= it.lo && vw > w * 0.45f) {  // a row that only shows a text, a long one
        DrawFitted(Tx(it.label), kCx, y + 6, name, 14, w);
        DrawFitted(value, kCx, y + 28, kMuted, 14, w);
        return;
    }
    DrawFitted(Tx(it.label), kCx, y + 8, name, 14, w - vw - 12);
    DrawText(value, kCr - vw, y + 8, kMuted, 14);
    if (it.hi <= it.lo) return;
    const float t = (float)(*it.value - it.lo) / (float)(it.hi - it.lo), cy = y + 38;
    FillRound(kCx, cy - 2, w, 4, 2, kLine2);
    FillRound(kCx, cy - 2, w * t, 4, 2, sel ? kAccent : kFaint);
    FillRound(kCx + w * t - 6, cy - 6, 12, 12, 6, kWhite);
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
    const bool outside = mx < kPx - 8.f || mx > kPx + kPw + 8.f || my < kPy || my > kPy + kPh;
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
    FillRound(24, 22, w, 34, 8, Alpha(kBg, 0xD0));
    DrawText(line, 38, 29, kWhite, 16);
    wsprintfW(line, en ? L"After · %s" : L"Після · %s", now);
    w = TextWidth(line, 16) + 28;
    FillRound(1256 - w, 22, w, 34, 8, Alpha(kBg, 0xD0));
    DrawText(line, 1256 - w + 14, 29, kWhite, 16);
    FillRound(290, kCmpBoxY, 700, 702 - kCmpBoxY, 10, Alpha(kBg, 0xD0));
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

void DrawItemRow(Item& it, float y, bool sel) {
    if (SideWindow()) {
        DrawStudioRow(it, y, sel);
        return;
    }
    // where the control of the row begins (the switch, the value, the first button or the slider): the label stops before it
    float limit = kSliderX - 22;
    if (it.kind == kBool) {
        limit = kCr - kSwitchW - 14;
    } else if (sel && g_editing) {
        limit = kCr - 150 - 14;
    } else if (it.names) {
        wchar_t v[40];
        wsprintfW(v, L"‹  %s  ›", Tx(it.names[*it.value - it.lo]));
        limit = kCr - TextWidth(v, 18) - 14;
    } else if (it.presets) {
        float bx[8], bw[8];
        int bn;
        ChipLayout(it, bx, bw, &bn);
        limit = bx[0] - 14;
    }
    const wchar_t* tag = g_cfg.language == 1 ? L"restart" : L"перезапуск";
    const bool restart = RestartRow(it);
    float tagRoom = restart ? TextWidth(tag, 12) + 10 : 0.f;
    // changed from the default: a small grey dot right after the label (grey, not red: it only says "yours", nothing is wrong)
    const bool changed = Changed(it);
    const float markRoom = changed ? 12.f : 0.f;
    const bool two = it.brief.uk && !(g_studio || g_editor);
    const float ly = two ? y + 7 : y + 10;
    float lw = DrawFitted(Tx(it.label), kCx, ly, sel ? kWhite : kText, two ? 16 : 18, limit - kCx - tagRoom - markRoom);
    if (changed) FillRound(kCx + lw + 7, ly + (two ? 11 : 12), 5, 5, 2.5f, kMuted);  // on the middle of the lower-case letters
    const int felt = sel && two && g_page == kCtlSense ? TriggerRowKind(it) : 0;
    if (felt && felt != 5) {  // the effect of this row is on the trigger now
        const bool left = (felt == 2 || felt == 4) != (g_cfg.swapTriggers != 0);
        DrawFitted(left ? (g_cfg.language == 1 ? L"Press L2 to feel it" : L"Натисніть L2 — відчуєте")
                        : (g_cfg.language == 1 ? L"Press R2 to feel it" : L"Натисніть R2 — відчуєте"),
                   kCx, y + 31, kAccentText, 13, limit - kCx);
    } else if (two) {
        const float bw = DrawFitted(Tx(it.brief), kCx, y + 31, kFaint, 13, limit - kCx);
        if (sel && CanCompare(it)) {
            const wchar_t* tag = g_padMode ? (g_cfg.language == 1 ? L"L3 · before / after" : L"L3 · до / після")
                                           : (g_cfg.language == 1 ? L"V · before / after" : L"V · до / після");
            if (kCx + bw + 14 + TextWidth(tag, 13) <= limit) DrawText(tag, kCx + bw + 14, y + 31, kAccentText, 13);
        }
    }
    if (restart) {
        // amber only while the row's value differs from what runs (it waits for the restart); faint, it only says when it applies
        const u32 tagColor = Pending(it) ? kWarn : kFaint;
        float tw = DrawText(tag, kCx + lw + markRoom + 10, ly + 4, tagColor, 12);
        if (it.running) {
            wchar_t t[64];
            it.running(t);
            if (t[0]) {  // what is really running now; a shorter wording when the long one would run into the control
                float x0 = kCx + lw + markRoom + 10 + tw + 10, room = limit - x0;
                const wchar_t* shown = t;
                wchar_t shorter[40];
                if (TextWidth(shown, 12) > room) {
                    const wchar_t* colon = t;
                    while (*colon && *colon != L':') ++colon;
                    if (*colon) {
                        wsprintfW(shorter, L"%s%s", g_cfg.language == 1 ? L"now" : L"зараз", colon);
                        shown = shorter;
                        if (TextWidth(shown, 12) > room) shown = colon + (colon[1] == L' ' ? 2 : 1);  // only the value
                    }
                    if (TextWidth(shown, 12) > room) shown = L"";  // not even that fits: leave it out
                }
                DrawText(shown, x0, ly + 4, tagColor, 12);  // in the tag's colour
            }
        }
    }

    float cy = y + kRowH / 2;
    if (it.kind == kBool) {
        const float travel = &it == g_flipItem ? MotionProgress(g_flipAt, kSwitchSeconds) : 1.f;
        Switch(kCr - kSwitchW, cy - kSwitchH / 2, *it.value != 0, travel);
        return;
    }
    if (sel && g_editing) {
        DrawEditBox(y + (kRowH - 40) / 2);
        return;
    }
    wchar_t value[40];
    if (it.names) {
        wsprintfW(value, L"‹  %s  ›", Tx(it.names[*it.value - it.lo]));
        float w = TextWidth(value, 18);
        DrawText(value, kCr - w, cy - 10, sel ? kAccentText : kText, 18);
        return;
    }
    if (it.presets) {  // buttons: the presets and one for a value of one's own
        float cx[8], cw[8];
        int n;
        ChipLayout(it, cx, cw, &n);
        int cur = PresetIndex(it);
        bool actionRow = IsActionRow(it);
        // the button of the default: a preset, or the last one while it shows a default that is none of the presets
        int defChip = -1;
        if (it.def != kNoDefault) {
            for (int i = 0; i < it.presetCount; ++i)
                if (it.presets[i] == it.def) defChip = i;
            if (defChip < 0 && cur < 0 && *it.value == it.def) defChip = it.presetCount;
        }
        for (int i = 0; i < n; ++i) {
            const bool active = i == cur || (i == it.presetCount && cur < 0);  // the preset the value is
            const bool action = it.presetCount == 1 && !it.key && i == 0;  // a button that does something (Apply, Take a picture ...)
            const bool focus = sel && actionRow && g_chipRow == g_sel && i == g_chipSel;  // the button Enter would press
            // the mouse is over this button (hover selects its row, so the hovered row is the selected one)
            const bool hover = sel && g_hoverRow == g_sel && i == g_hoverChip;
            // Quiet raised buttons with a hairline border; red is the chosen preset, and an action button only while Enter
            // would press it.
            u32 fill = kRaised, frame = kLine2, text = action ? kText : kMuted;
            if (active) {
                fill = frame = kAccent;
                text = kWhite;
            }
            if (hover) {  // a lighter fill and frame; the chosen one stays red
                fill = active ? kAccentHi : kHover;
                frame = active ? kAccentHi : kFaint;
                text = kWhite;
            }
            if (focus) {
                fill = frame = kAccentHi;
                text = kWhite;
            }
            FillRoundFramed(cx[i], cy - kChipH / 2, cw[i], kChipH, 6, fill, frame);
            wchar_t label[32];
            if (i < it.presetCount) lstrcpyW(label, Tx(it.presetNames[i]));
            else it.format(*it.value, label);
            float tw = TextWidth(label, 15);
            DrawText(label, cx[i] + (cw[i] - tw) / 2, cy - 9, text, 15);
            if (i == defChip) FillRect(cx[i] + 8, cy + kChipH / 2 + 3, cw[i] - 16, 1, kFaint);  // a hairline under the default
        }
        return;
    }
    // slider + the value (a click on it types a number)
    float sw = SliderW(it);
    if (it.hi <= it.lo) {  // a row that only shows a text (the mission editor's): no slider
        if (it.format) it.format(*it.value, value);
        else wsprintfW(value, L"%d", *it.value);
        DrawText(value, kCr - TextWidth(value, 16), cy - 9, kMuted, 16);
        return;
    }
    float t = (float)(*it.value - it.lo) / (float)(it.hi - it.lo);
    FillRound(kSliderX, cy - 3, sw, 6, 3, kLine2);
    FillRound(kSliderX, cy - 3, sw * t, 6, 3, sel ? kAccent : kFaint);  // red only on the selected row
    if (it.def != kNoDefault && it.hi > it.lo) {  // a thin tick at the default, under the knob (hidden by it while at the default)
        const float td = (float)(it.def - it.lo) / (float)(it.hi - it.lo);
        FillRect(kSliderX + sw * td - 0.5f, cy - 6, 1, 12, kMuted);  // FillRect puts a hairline on a whole pixel
    }
    FillRound(kSliderX + sw * t - 8, cy - 8, 16, 16, 8, kWhite);
    if (it.format) it.format(*it.value, value);
    else wsprintfW(value, L"%d", *it.value);
    float w = TextWidth(value, 18);
    DrawText(value, kCr - w, cy - 10, kText, 18);
}

// Two buttons at the bottom of the sidebar: the language of the menu.
void SetLanguage(int language) {
    if (language == g_cfg.language && !LangActive()[0]) return;
    if (LangActive()[0]) LangSelect(L"");
    g_cfg.language = language;
    WritePrivateProfileStringW(L"Menu", L"Language", language ? L"1" : L"0", g_paths.iniFile);
    Log("menu: language %s", language ? "English" : "Ukrainian");
}

const wchar_t* LanguageName() {
    if (LangActive()[0]) return LangName();
    return g_cfg.language == 1 ? L"English" : L"Українська";
}

void DrawLanguageButton() {
    const float x = kPx + 20, y = LangButtonY(), w = kSideW - 40;
    FillRoundFramed(x, y, w, 36, 8, g_page == kLang ? kHover : kRaised, kLine2);
    const wchar_t* more = g_cfg.language == 1 ? L"language ›" : L"мова ›";
    const float mw = TextWidth(more, 12);
    DrawFitted(LanguageName(), x + 12, y + 9, kText, 14, w - mw - 32);
    DrawText(more, x + w - 12 - mw, y + 11, kFaint, 12);
}

// ---- the pages of cards ------------------------------------------------------------------------------------
u32 Fade(u32 c);
void DrawUpdateLine(float x, float y, float width, bool en);
float g_frameMs = 0;            // the time of a frame, smoothed, for the home page
int g_frameCount = 0;

void FrameClock() {
    static u64 last = 0;
    const u64 now = TickNow();
    if (last) {
        const float ms = (float)TickMicros(last, now) / 1000.f;
        if (ms < 1000.f) g_frameMs = g_frameCount++ ? g_frameMs * 0.95f + ms * 0.05f : ms;
    }
    last = now;
}

// One card, remembered for the input of this frame. Where cards are choices (`choice`), red means chosen and the focus is a
// grey frame; elsewhere the focused card has the red frame. The fill is solid: through a see-through one the frame's colour
// tinted the whole card, and a focused card looked chosen.
void Card(float x, float y, float w, float h, int action, int arg, bool choice = false, bool chosen = false) {
    const bool focus = g_cardCount == g_focus;
    const u32 fill = chosen ? kSelected : focus ? kHover : kRaised;
    // with the pad there is no cursor: the focus is a white frame, plain to see from a distance
    const u32 frame = focus && g_padMode ? kWhite : chosen ? kAccent : focus ? (choice ? kFaint : kAccentText) : kLine;
    FillRoundFramed(x, y, w, h, 10, fill, frame, focus && g_padMode ? 3.f : focus || chosen ? 2.f : 1.f);
    if (g_cardCount < 32) g_cards[g_cardCount++] = {x, y, w, h, action, arg};
}

void RunCard(const Hot& c) {
    if (c.action == kActPreset) {
        g_homePick = c.arg;
    } else if (c.action == kActApply) {
        const int pick = g_homePick >= 0 ? g_homePick : CurrentPreset();
        if (pick > 2) return;  // "Own": nothing to apply
        g_qualityPick = pick + 1;
        ApplyQuality();
        ShowNotice(L"Якість графіки застосовано", L"Graphics quality applied", L"Роздільність, тіні й розмиття зміняться після перезапуску гри.",
                   L"Resolution, shadows and blur change after the game is restarted.", 6);
    } else if (c.action == kActPage) {
        SelectPage(c.arg);
    } else if (c.action == kActPhoto) {
        StudioOpen();
    } else if (c.action == kActQuests) {
        MsOpen();
    } else if (c.action == kActLang) {
        if (c.arg < 0) {
            SetLanguage(c.arg == -2 ? 0 : 1);
        } else {
            LangSelect(LangCode(c.arg));
        }
    }
}

void DrawHome() {
    const bool en = g_cfg.language == 1;
    const float x = kCx, w = kCr - kCx;
    float y = kListTop;
    wchar_t line[160];
    // graphics quality: three presets and one button
    FillRound(x, y, w, 136, 10, Fade(kRaised));
    DrawText(en ? L"Graphics quality" : L"Якість графіки", x + 20, y + 14, kText, 18, kSemibold);
    char card[96];
    VideoCardName(card, 96);
    const int suggested = card[0] && !g_dpfixPresent ? recommend::Preset(card, MonitorFitWidth()) : -1;
    wsprintfW(line, en ? L"%S%s%d×%d  ·  %d Hz" : L"%S%s%d×%d  ·  %d Гц", card, card[0] ? L"  ·  " : L"", MonitorFitWidth(), WantedHeight(MonitorFitWidth()),
              DisplayRefreshHz());
    {
        const float room = w - 220;
        float lw = TextWidth(line, 12);
        DrawFitted(line, x + w - 20 - (lw < room ? lw : room), y + 19, kFaint, 12, room);
    }
    const wchar_t* names[4] = {en ? L"Light" : L"Легкий", en ? L"Balanced" : L"Баланс", en ? L"Quality" : L"Якість", en ? L"Own" : L"Власне"};
    const int now = CurrentPreset(), picked = g_homePick >= 0 ? g_homePick : now;
    const int choices = now == 3 ? 4 : 3;  // "Own" is shown while the settings are no preset
    const float pw = (w - 40 - 8 * (float)(choices - 1)) / (float)choices;
    for (int i = 0; i < choices; ++i) {
        const float px = x + 20 + i * (pw + 8);
        Card(px, y + 46, pw, 34, kActPreset, i, true, i == picked);
        wchar_t label[64];
        if (i == suggested) wsprintfW(label, en ? L"%s · suggested" : L"%s · радимо", names[i]);
        else lstrcpyW(label, names[i]);
        float tw = TextWidth(label, 15);
        if (tw > pw - 12) tw = pw - 12;
        DrawFitted(label, px + (pw - tw) / 2, y + 53, i == picked ? kWhite : kMuted, 15, pw - 12);
    }
    const wchar_t* const info[3] = {en ? L"3D 1× · shadows 100 % · anisotropy 8×" : L"3D 1× · тіні 100 % · анізотропія 8×",
                                    en ? L"3D 1.25× · shadows 200 % · ambient occlusion · anisotropy 16×" : L"3D 1,25× · тіні 200 % · затінення · анізотропія 16×",
                                    en ? L"3D 2× · shadows 200 % · ambient occlusion · anisotropy 16×" : L"3D 2× · тіні 200 % · затінення · анізотропія 16×"};
    DrawFitted(picked < 3 ? info[picked] : en ? L"Your own settings, see Graphics." : L"Ваші власні налаштування, див. «Графіка».",
               x + 20, y + 100, kMuted, 13, w - 40 - 150);
    const bool applyFocus = g_cardCount == g_focus;
    if (picked < 3) FillRoundFramed(x + w - 150, y + 90, 130, 34, 8, applyFocus ? kAccentHi : kAccent, applyFocus ? kWhite : kAccent, applyFocus ? 2.f : 1.f);
    else FillRoundFramed(x + w - 150, y + 90, 130, 34, 8, kRaised, applyFocus ? kFaint : kLine2);
    const wchar_t* apply = en ? L"Apply" : L"Застосувати";
    DrawText(apply, x + w - 85 - TextWidth(apply, 15) / 2, y + 97, picked < 3 ? kWhite : kFaint, 15);
    if (g_cardCount < 32) g_cards[g_cardCount++] = {x + w - 150, y + 90, 130, 34, kActApply, 0};
    y += 150;
    // three tiles
    const float tw = (w - 28) / 3;
    int on = 0;
    for (int i = 0; i < ModCount(); ++i)
        if (ModAt(i)->enabled) ++on;
    Card(x, y, tw, 90, kActPage, kMods);
    DrawText(en ? L"Mods" : L"Моди", x + 16, y + 12, kFaint, 12);
    wsprintfW(line, en ? L"%d on of %d" : L"%d увімкнено з %d", on, ModCount());
    DrawFitted(line, x + 16, y + 34, kText, 17, tw - 32, kSemibold);
    DrawFitted(en ? L"Open the library" : L"Відкрити бібліотеку", x + 16, y + 62, kMuted, 13, tw - 32);
    float tx = x + tw + 14;
    Card(tx, y, tw, 90, kActPhoto, 0);
    DrawText(en ? L"Quick access" : L"Швидкий доступ", tx + 16, y + 12, kFaint, 12);
    DrawFitted(g_padMode ? (en ? L"Photo mode" : L"Фоторежим") : (en ? L"Photo mode · F6" : L"Фоторежим · F6"), tx + 16, y + 34, kText, 17, tw - 32, kSemibold);
    DrawFitted(!g_padMode ? (en ? L"Map marker · F7" : L"Мітка на мапі · F7")
               : PadSony() ? (en ? L"Map marker · touchpad" : L"Мітка на мапі · тачпад") : (en ? L"Press A to open" : L"A — відкрити"),
               tx + 16, y + 62, kMuted, 13, tw - 32);
    tx += tw + 14;
    Card(tx, y, tw, 90, kActPage, kSysDiag);
    DrawText(en ? L"The game now" : L"Стан гри · наживо", tx + 16, y + 12, kFaint, 12);
    if (g_frameMs > 0.1f) {
        const int tenths = (int)(g_frameMs * 10.f + 0.5f);
        wsprintfW(line, en ? L"%d fps · %d.%d ms" : L"%d к/с · %d,%d мс", (int)(1000.f / g_frameMs + 0.5f), tenths / 10, tenths % 10);
        DrawFitted(line, tx + 16, y + 34, kText, 17, tw - 32, kSemibold);
    }
    DrawFitted(en ? L"Logs and report" : L"Журнали й звіт", tx + 16, y + 62, kMuted, 13, tw - 32);
    y += 104;
    // the version, one line, and what is new on the About page
    Card(x, y, w, 44, kActPage, kSysAbout);
    wsprintfW(line, en ? L"Version %S · a new settings panel" : L"Версія %S · нова панель налаштувань", kVersion);
    DrawFitted(line, x + 16, y + 13, kText, 14, w - 180);
    const wchar_t* news = en ? L"About ›" : L"Про мод ›";
    DrawText(news, x + w - 16 - TextWidth(news, 13), y + 14, kAccentText, 13);
    DrawUpdateLine(x, y + 54, w, en);
}

void DrawTools() {
    const bool en = g_cfg.language == 1;
    struct Tile {
        const wchar_t* title;
        const wchar_t* text;
        const wchar_t* meta;
        int action, arg;
    };
    const Tile tiles[5] = {
        {en ? L"Photo mode" : L"Фоторежим", en ? L"Free camera, filters, suits, poses, characters." : L"Вільна камера, фільтри, костюми, пози, персонажі.", g_padMode ? (en ? L"opens in its own window" : L"окремим вікном") : L"F6", kActPhoto, 0},
        {en ? L"Cheats" : L"Читкоди", en ? L"Money, health, time, weather, items, cars, flying." : L"Гроші, невразливість, час, погода, предмети, машини, політ.", en ? L"for this session only" : L"діють лише цей запуск", kActPage, kCheatPlayer},
        {en ? L"Quests" : L"Квести", en ? L"Tasks of your own in the game's world: the mission editor." : L"Власні завдання у світі гри: редактор місій.", en ? L"experimental" : L"експериментально", kActQuests, 0},
        {en ? L"Multiplayer" : L"Мультиплеєр", en ? L"Your own server, the server list, joining by address." : L"Свій сервер, список серверів, підключення за адресою.", en ? L"experimental" : L"експериментально", kActPage, kNet},
        {en ? L"Guide" : L"Довідник", en ? L"Where the residents are now by the timetable, the episode and the destination." : L"Де зараз жителі за розкладом гри, епізод і поточна ціль.", en ? L"read-only" : L"лише перегляд", kActPage, kGuideResidents},
    };
    const float w = (kCr - kCx - 14) / 2;
    for (int i = 0; i < 5; ++i) {
        const float x = kCx + (i % 2) * (w + 14), y = kListTop + (i / 2) * 124.f;
        Card(x, y, w, 112, tiles[i].action, tiles[i].arg);
        DrawFitted(tiles[i].title, x + 18, y + 14, kText, 18, w - 36, kSemibold);
        DrawLines(tiles[i].text, x + 18, y + 44, kMuted, 13, 18, w - 36, 2, true);
        DrawFitted(tiles[i].meta, x + 18, y + 86, kFaint, 12, w - 36);
    }
}

void DrawLanguages() {
    const bool en = g_cfg.language == 1;
    const float x = kCx, w = kCr - kCx;
    const wchar_t* active = LangActive();
    float y = kListTop - 6;
    const int files = LangCount() > 6 ? 6 : LangCount();
    for (int i = -2; i < files; ++i) {
        const bool chosen = i < 0 ? !active[0] && g_cfg.language == (i == -2 ? 0 : 1) : active[0] && !lstrcmpiW(active, LangCode(i));
        Card(x, y, w, 36, kActLang, i, true, chosen);
        wchar_t file[40];
        wsprintfW(file, L"lang\\%s.json", i == -2 ? L"uk" : i == -1 ? L"en" : LangCode(i));
        const wchar_t* name = i == -2 ? L"Українська" : i == -1 ? L"English" : LangTitle(i);
        FillRound(x + 16, y + 13, 10, 10, 5, chosen ? kAccent : kLine2);
        DrawFitted(name, x + 40, y + 8, chosen ? kWhite : kText, 16, 250);
        DrawText(file, x + 310, y + 10, kFaint, 12);
        const wchar_t* state = i < 0 ? (en ? L"built in" : L"вбудована") : (en ? L"your file" : L"ваш файл");
        DrawText(state, x + w - 16 - TextWidth(state, 13), y + 9, kMuted, 13);
        y += 40;
    }
    y += 8;
    DrawLines(en ? L"Put the file of your translation (ja.json, for example) into UltimateFix\\lang and it appears here. A line reads \"Borderless window\": \"…\" and what is not translated shows in English. Approved translations from GitHub ship with the mod."
                 : L"Покладіть файл свого перекладу (наприклад ja.json) у теку UltimateFix\\lang, і він з'явиться тут. Рядок виглядає так: \"Borderless window\": \"…\", а чого не перекладено, показується англійською. Перевірені переклади з GitHub входять у мод.",
              x, y, kMuted, 13, 19, w, 4, true);
}

DWORD g_aboutDrawnAt = 0;  // the About page was drawn in the last frames: F9 there updates

// One line under the version: a newer release and F9, the download, or a failure.
void DrawUpdateLine(float x, float y, float width, bool en) {
    const int st = UpdateState();
    if (st == 0) return;
    wchar_t t[200];
    u32 c = kText;
    if (st == 1) wsprintfW(t, en ? L"Version %S is out: F9 updates (the game restarts, save first)" : L"Вийшла версія %S: F9 оновлює (гра перезапуститься, спершу збережіться)", UpdateVersion());
    else if (st == 2) wsprintfW(t, en ? L"Downloading version %S..." : L"Завантажується версія %S...", UpdateVersion());
    else if (st == 3) wsprintfW(t, en ? L"Version %S is installed, restarting" : L"Версію %S встановлено, перезапуск", UpdateVersion());
    else { wsprintfW(t, en ? L"The update failed: F9 tries again" : L"Оновлення не вдалося: F9 пробує ще раз"); c = kError; }
    FillRound(x, y + 3, 4, 14, 2, kAccent);
    DrawFitted(t, x + 12, y, c, 15, width - 12);
}

void DrawAbout() {
    g_aboutDrawnAt = GetTickCount();
    const bool en = g_cfg.language == 1;
    // Everything below fits between the top of the list and the closing hint: on a small panel the gaps shrink (never the letters)
    // and long lines are cut to the panel's width.
    const float top = kListTop - 4, bottom = kPy + kPh - 40, width = kCr - kCx;
    const float natural = 84 + 64 + 62 + 22 + 5 * 24 + 10 + 44 + 26;
    float s = (bottom - top) / natural;
    if (s > 1.f) s = 1.f;
    const float line = 24 * s < 18 ? 18 : 24 * s;
    float y = top;
    DrawText(L"UltimateFIXDP", kCx, y, kText, 30, kSemibold);
    wchar_t ver[48];
    wsprintfW(ver, en ? L"version %S" : L"версія %S", kVersion);
    const float vw = DrawText(ver, kCx, y + 40 * s, kFaint, 15);
    DrawUpdateLine(kCx + vw + 24, y + 40 * s, width - vw - 24, en);
    y += 84 * s;
    DrawText(en ? L"Author" : L"Автор", kCx, y, kAccentText, 13, kSemibold);
    DrawFitted(en ? L"Dmytro Bydlov, the \"Little Bit\" team" : L"Дмитро Бидлов, команда «Little Bit»", kCx, y + 20, kText, 20, width);
    y += 64 * s;
    DrawText(en ? L"Licence" : L"Ліцензія", kCx, y, kAccentText, 13, kSemibold);
    DrawFitted(en ? L"MIT: use and change it freely. All code is our own; other projects gave ideas, facts and addresses."
                  : L"MIT: користуйтесь і змінюйте вільно. Увесь код наш власний; інші проєкти дали ідеї, факти й адреси.",
               kCx, y + 20, kText, 15, width);
    y += 62 * s;
    DrawText(en ? L"Thanks" : L"Подяки", kCx, y, kAccentText, 13, kSemibold);
    const wchar_t* credits[5] = {
        en ? L"ZachFix (h714je): research of the port and many ideas" : L"ZachFix (h714je): дослідження порту й багато ідей",
        en ? L"DPStabilityFix (Cesario67): saves, timing, DualSense layout" : L"DPStabilityFix (Cesario67): збереження, час, розкладка DualSense",
        en ? L"MapFix, CrashFix and FreeCam (Behelit09, MIT): full map, navigation crash, free camera" : L"MapFix, CrashFix і FreeCam (Behelit09, MIT): повна мапа, аварія навігації, вільна камера",
        en ? L"DPfix (Durante): resolution, shadows, texture replacement" : L"DPfix (Durante): роздільність, тіні, підміна текстур",
        en ? L"Kenney Input Prompts (CC0): button icons" : L"Kenney Input Prompts (CC0): іконки кнопок",
    };
    for (int i = 0; i < 5; ++i) DrawFitted(credits[i], kCx, y + 20 + (float)i * line, kMuted, 15, width);
    y += 20 + 5 * line + 10 * s;
    DrawText(en ? L"Testers" : L"Тестувальники", kCx, y, kAccentText, 13, kSemibold);
    DrawFitted(L"Gold flin, Tree Fan, EliParker", kCx, y + 20, kMuted, 15, width);
    y += 44 * s;
    DrawFitted(en ? L"Website, guides and releases: ultimatefixdp.github.io" : L"Сайт, інструкції й випуски: ultimatefixdp.github.io",
               kCx, y + 6, kFaint, 15, width);
    // A quiet button on the line of the closing hint, at the right; the mouse lights it as the other buttons of the menu.
    const wchar_t* logs = en ? L"Open the log folder" : L"Відкрити теку журналів";
    const float bw = TextWidth(logs, 13) + 28, bh = 28, bx = kCr - bw, by = kPy + kPh - 36;
    if (g_padMode) DrawPadLineImpl(en ? L"{B} close     {LB} {RB} section" : L"{B} закрити     {LB} {RB} розділ", kCx, kPy + kPh - 30, kFaint, 13, width - bw - 16);
    else DrawText(en ? L"F10 or Esc close" : L"F10 або Esc закрити", kCx, kPy + kPh - 30, kFaint, 13);
    float mx = 0, my = 0;
    const bool hover = MousePosition(&mx, &my) && mx >= bx && mx < bx + bw && my >= by && my < by + bh;
    FillRoundFramed(bx, by, bw, bh, 6, hover ? kHover : kRaised, hover ? kFaint : kLine2);
    DrawText(logs, bx + 14, by + 6, hover ? kWhite : kText, 13);
    g_aboutLogs[0] = bx;
    g_aboutLogs[1] = by;
    g_aboutLogs[2] = bw;
    g_aboutLogs[3] = bh;
    g_aboutLogsAt = GetTickCount();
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

void DrawStory() {
    const bool en = g_cfg.language == 1;
    const float w = kCr - kCx;
    float y = kListTop - 4;
    if (g_padMode)
        DrawPadLineImpl(en ? L"Read-only: the mod changes nothing of the game here.     {B} close     {LB} {RB} section"
                           : L"Лише перегляд: мод тут нічого не змінює в грі.     {B} закрити     {LB} {RB} розділ",
                        kCx, kPy + kPh - 36, kFaint, 13, kCr + 24 - kCx);
    else
        DrawText(en ? L"Read-only: the mod changes nothing of the game here.     F10 or Esc close"
                    : L"Лише перегляд: мод тут нічого не змінює в грі.     F10 або Esc закрити",
                 kCx, kPy + kPh - 36, kFaint, 13);
    StoryState st = {};
    const int result = ReadStory(&st);
    if (result) {
        DrawLines(result == 1 ? (en ? L"The game has not set its story data up yet. Open this page while playing."
                                    : L"Гра ще не підготувала дані сюжету. Відкрийте цю сторінку під час гри.")
                              : (en ? L"This DP.exe keeps its story data elsewhere, so the page stays empty (see UltimateFix\\ufx.log)."
                                    : L"Цей DP.exe тримає дані сюжету в інших місцях, тому сторінка порожня (див. UltimateFix\\ufx.log)."),
                  kCx, y, kText, 17, 22, w, 4, true);
        return;
    }
    wchar_t line[400];

    DrawText(en ? L"Progress" : L"Прогрес", kCx, y, kAccentText, 13, kSemibold);
    if (st.episode > 0) wsprintfW(line, en ? L"Episode %d  ·  chapter %d  ·  step %d" : L"Епізод %d  ·  розділ %d  ·  крок %d", st.episode, st.chapter, st.step);
    else wsprintfW(line, en ? L"Before the first episode (chapter %d, step %d)" : L"Ще до першого епізоду (розділ %d, крок %d)", st.chapter, st.step);
    DrawText(line, kCx, y + 20, kText, 20);
    DrawText(st.finished ? (en ? L"The game has been finished." : L"Гру вже пройдено.") : (en ? L"The game has not been finished yet." : L"Гру ще не пройдено."),
             kCx, y + 48, st.finished ? kText : kFaint, 15);
    y += 80;

    DrawText(en ? L"Side quests" : L"Побічні завдання", kCx, y, kAccentText, 13, kSemibold);
    if (!st.sideKnown) {
        DrawText(en ? L"No data: the game's flag table has no such group." : L"Немає даних: у таблиці прапорів гри немає такої групи.", kCx, y + 20, kFaint, 15);
        y += 52;
    } else {
        wsprintfW(line, en ? L"Taken %d of %d, done %d" : L"Узято %d з %d, виконано %d", st.sideTaken, kStorySideQuests, st.sideDone);
        DrawText(line, kCx, y + 20, kText, 17);
        y += 46;
        if (st.sideOpenCount) {
            int n = wsprintfW(line, en ? L"Taken and not done yet (the game's own numbers, counted from 0): " : L"Узяті й ще не виконані (номери, як їх рахує гра, від 0): ");
            for (int i = 0; i < st.sideOpenCount; ++i) n += wsprintfW(line + n, i ? L", %d" : L"%d", st.sideOpen[i]);
            y += 19.f * (float)DrawLines(line, kCx, y, kMuted, 15, 19, w, 2, true);
        }
        y += 12;
    }

    DrawText(en ? L"Current destination" : L"Поточна ціль", kCx, y, kAccentText, 13, kSemibold);
    if (!st.destKnown) {
        lstrcpyW(line, en ? L"No data: the game's flag table has no such group." : L"Немає даних: у таблиці прапорів гри немає такої групи.");
    } else if (st.destIndex < 0) {
        lstrcpyW(line, en ? L"No story destination in the town right now." : L"Зараз у місті немає сюжетного місця призначення.");
    } else {
        const u8* t = st.destWindow;
        const wchar_t* place = DestinationText(st.destIndex, en);
        int n = place ? wsprintfW(line, en ? L"Go to %s" : L"Іти: %s", place)
                      : wsprintfW(line, en ? L"Story destination %d" : L"Сюжетне місце призначення № %d", st.destIndex);
        if (t[0] | t[1] | t[2] | t[3]) n += wsprintfW(line + n, en ? L", open from %02d:%02d to %02d:%02d" : L", час: з %02d:%02d до %02d:%02d", t[0], t[1], t[2], t[3]);
        else n += wsprintfW(line + n, en ? L", at any time" : L", у будь-який час");
        if (st.destActive > 1) wsprintfW(line + n, en ? L"  (%d active in all)" : L"  (усього активних: %d)", st.destActive);
    }
    DrawFitted(line, kCx, y + 20, kText, 17, w);
    int yards = 0;
    const int points = WaypointObjectives(&yards);
    if (points > 0) wsprintfW(line, en ? L"Objective points on the game's map: %d, the first is %d yards away. The \"Waypoint to the game's current objective\" button in \"Game and world\" (Ctrl+F7 by default) puts the waypoint on it."
                                  : L"Точок цілі на мапі гри: %d, до першої %d ярдів. Мітку на неї ставить кнопка «Мітка на поточну ціль гри» в розділі «Гра і світ» (типово ще й Ctrl+F7).", points, yards);
    else lstrcpyW(line, en ? L"The game's map has no objective point right now." : L"На мапі гри зараз немає точок цілі.");
    y += 46;
    if (points >= 0) y += 19.f * (float)DrawLines(line, kCx, y, kMuted, 15, 19, w, 3, true);  // not with the waypoint switched off
    y += 12;

    DrawText(en ? L"Story flags" : L"Сюжетні прапори", kCx, y, kAccentText, 13, kSemibold);
    wsprintfW(line, en ? L"Raised %d of %d" : L"Піднято %d з %d", st.flagsRaised, st.flagsTotal);
    DrawText(line, kCx, y + 20, kText, 17);
}

// The question of g_confirm (restore defaults, restart the game) over the whole panel.
void DrawConfirm() {
    const bool en = g_cfg.language == 1, restart = g_confirm == kConfirmRestart;
    FillRect(0, 0, 1280, 720, 0x90000000);
    FillRoundFramed(kConfirmX, kConfirmY, kConfirmW, kConfirmH, 12, kRaised, kLine2);  // calm: red is only on the yes button
    const wchar_t* title = restart        ? (en ? L"Restart the game now?" : L"Перезапустити гру зараз?")
                           : g_confirm == 2 ? (en ? L"Restore the defaults of ALL settings?" : L"Відновити типові значення ВСІХ налаштувань?")
                                            : (en ? L"Restore the defaults of this page?" : L"Відновити типові значення цієї сторінки?");
    DrawText(title, kConfirmX + 24, kConfirmY + 24, kText, 20);
    if (restart)  // two lines of 14 px end above the key line, as the one line of 15 px does
        DrawLines(en ? L"The game closes and starts again in a few seconds. Progress since the last save is lost: save first."
                     : L"Гра закриється й за кілька секунд запуститься знову. Незбережений прогрес пропаде: спершу збережіться.",
                  kConfirmX + 24, kConfirmY + 54, kMuted, 14, 16, kConfirmW - 48, 2, true);
    else
        DrawText(en ? L"Your current values will be replaced. This cannot be undone." : L"Ваші поточні значення буде замінено. Скасувати це не вийде.",
                 kConfirmX + 24, kConfirmY + 60, kMuted, 15);
    if (g_padMode)
        DrawPadLineImpl(en ? L"← → pick      {A} press      {B} no" : L"← → вибір      {A} натиснути      {B} ні", kConfirmX + 24, kConfirmY + 90, kFaint, 14,
                        kConfirmW - 48);
    else
        DrawFitted(en ? L"← →: pick      Enter: press      Y: yes      Esc or N: no" : L"← →: вибір      Enter: натиснути      Y: так      Esc або N: ні",
                   kConfirmX + 24, kConfirmY + 88, kFaint, 14, kConfirmW - 48);
    const wchar_t* yes = restart ? (en ? L"Yes, restart" : L"Так, перезапустити") : (en ? L"Yes, restore" : L"Так, відновити");
    const wchar_t* no = restart ? (en ? L"No, later" : L"Ні, пізніше") : (en ? L"No, keep" : L"Ні, лишити");
    const float by = kConfirmY + kConfirmBtnTop;
    // The focus ring: a 2-unit white frame 4 units outside the focused button, the dialog's own colour in the gap, so it
    // reads on the red button and on the grey one alike.
    const float fx = ConfirmButtonX(g_confirmFocus ? 1 : 0);
    FillRoundFramed(fx - 4, by - 4, kConfirmBtnW + 8, kConfirmBtnH + 8, 12, kRaised, kWhite, 2);
    FillRound(ConfirmButtonX(0), by, kConfirmBtnW, kConfirmBtnH, 8, kAccent);
    DrawText(yes, ConfirmButtonX(0) + kConfirmBtnW / 2 - TextWidth(yes, 16) / 2, by + 7, kWhite, 16);
    FillRoundFramed(ConfirmButtonX(1), by, kConfirmBtnW, kConfirmBtnH, 8, g_confirmFocus ? kHover : kSelected, kLine2);
    DrawText(no, ConfirmButtonX(1) + kConfirmBtnW / 2 - TextWidth(no, 16) / 2, by + 7, g_confirmFocus ? kWhite : kText, 16);
}

// Over the language buttons while settings wait for a restart: how many, and the button that restarts the game (it asks
// first). Its key is shown on it: R, or X / Square with the pad (not on the Mods page, where that opens a mod's folder).
void DrawRestartBlock() {
    const bool en = g_cfg.language == 1;
    wchar_t line[64];
    if (PendingCount()) wsprintfW(line, en ? L"Waiting for a restart: %d" : L"Чекають перезапуску: %d", PendingCount());
    else lstrcpyW(line, en ? L"The mods changed" : L"Моди змінилися");
    DrawFitted(line, kPx + 24, kRestartY - 20, kWarn, 13, kSideW - 48);
    const float x = kPx + 24;
    FillRoundFramed(x, kRestartY, kRestartW, kRestartH, 6, kRaised, Alpha(kWarn, 0x80));
    const wchar_t* label = en ? L"Restart the game" : L"Перезапустити гру";
    const bool padKey = g_padMode && !g_pages[g_page].mods;
    float keyW = 0;
    if (padKey) keyW = PadToken(L"X", 1, 0, 0, 13, false);
    else if (!g_padMode) keyW = TextWidth(L"R", 13, kSemibold);
    const float gap = keyW > 0 ? 8.f : 0.f;
    const float lw = TextWidth(label, 14);
    float tx = x + (kRestartW - lw - gap - keyW) / 2;
    if (tx < x + 8) tx = x + 8;
    tx += DrawFitted(label, tx, kRestartY + 7, kText, 14, x + kRestartW - 8 - keyW - gap - tx) + gap;
    if (padKey) PadToken(L"X", 1, tx, kRestartY + 8, 13, true);
    else if (!g_padMode) DrawText(L"R", tx, kRestartY + 8, kFaint, 13, kSemibold);
}

// The card of g_helpOpen: the selected row's label, its whole description (scrolled by HandleInput) and, under a hairline,
// its default, its value now and when a change applies. Solid, unlike the panel: the list must not show through the text.
void DrawHelpCard(const Item& it) {
    const bool en = g_cfg.language == 1;
    float x, y, w, h;
    HelpCardRect(&x, &y, &w, &h);
    FillRoundFramed(x, y, w, h, 10, kRaised, kLine2);
    const float left = x + 20, textW = w - 40 - 16;  // 16: the scroll bar
    DrawFitted(Tx(it.label), left, y + 18, kText, 18, w - 40, kSemibold);
    wchar_t made[512];
    const wchar_t* hint = HintText(it, made);
    constexpr float kLineH = 20;
    const float textTop = y + 52, factsY = y + h - 32;
    int visible = (int)((factsY - 16 - textTop) / kLineH);
    if (visible < 1) visible = 1;
    const int total = hint ? DrawLines(hint, 0, 0, 0, 15, kLineH, textW, 999, false) : 0;
    g_helpMax = total > visible ? total - visible : 0;
    g_helpPage = visible > 1 ? visible - 1 : 1;  // one line stays in sight across a page
    if (g_helpScroll > g_helpMax) g_helpScroll = g_helpMax;
    if (hint) DrawLinesEx(hint, left, textTop, kText, 15, kLineH, textW, g_helpScroll, visible, true, nullptr, 0);
    else DrawText(en ? L"No description." : L"Опису немає.", left, textTop, kFaint, 15);
    if (g_helpMax > 0) {  // where in the text the card is, as the list's scroll bar
        const float th = kLineH * (float)visible, bx = x + w - 20;
        FillRound(bx, textTop, 4, th, 2, kLine);
        const float frac = (float)visible / (float)total;
        FillRound(bx - 2, textTop + (th - th * frac) * ((float)g_helpScroll / (float)g_helpMax), 8, th * frac, 4, kFaint);
    }
    FillRect(left, factsY - 12, w - 40, 1, kLine);
    if (!it.value || IsActionRow(it)) return;  // a row of buttons has no value to name
    wchar_t facts[160], value[64];
    facts[0] = 0;
    if (it.def != kNoDefault) {
        FormatValue(it, it.def, value);
        wsprintfW(facts, en ? L"Default: %s  ·  " : L"Типово: %s  ·  ", value);
    }
    FormatValue(it, *it.value, value);
    wsprintfW(facts + lstrlenW(facts), en ? L"now: %s  ·  " : L"зараз: %s  ·  ", value);
    const float right = x + w - 20;
    const float fx = left + DrawFitted(facts, left, factsY, kMuted, 14, right - left);
    wchar_t when[128];
    const bool pending = Pending(it);
    if (pending) {
        FormatValue(it, it.boot, value);
        wsprintfW(when, en ? L"applies after a restart (runs: %s)" : L"діє після перезапуску (працює: %s)", value);
    } else if (RestartRow(it)) {
        lstrcpyW(when, en ? L"applies after a restart" : L"діє після перезапуску");
    } else {
        lstrcpyW(when, it.key ? (en ? L"applies at once" : L"діє одразу") : (en ? L"applies at once, not saved" : L"діє одразу, не зберігається"));
    }
    if (right - fx > 24) DrawFitted(when, fx, factsY, pending ? kWarn : kMuted, 14, right - fx);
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

// A background colour with its alpha scaled by the menu opacity setting.
u32 Fade(u32 c) {
    u32 a = (c >> 24) * (u32)g_cfg.menuOpacity / 100;
    return (c & 0x00FFFFFF) | (a << 24);
}

const Tr kStudioTabs[5] = {{L"Камера", L"Camera"}, {L"Фільтри", L"Filters"}, {L"Костюм", L"Suit"}, {L"Анімація", L"Motion"}, {L"Персонажі", L"People"}};

// The photo mode's window: tabs, the rows, the description of the chosen one, the way back.
void DrawStudio() {
    const bool en = g_cfg.language == 1;
    Page& pg = g_pages[g_page];
    FillRect(kPx, kPy, kPw, kPh, Alpha(kPanel, (Fade(kPanelBg) >> 24) < 0xD8 ? 0xD8 : (Fade(kPanelBg) >> 24)));
    FillRect(kPx, kPy, kPw, 3, kAccent);
    DrawText(g_editor ? (en ? L"Quest editor" : L"Редактор квестів") : (en ? L"Photo mode" : L"Фоторежим"), kCx, kPy + 16, kText, 20, kSemibold);
    g_headerCount = 0;
    g_cardCount = 0;
    static const Tr kEditorTabs[2] = {{L"Квест", L"Quest"}, {L"Перевірка", L"Test"}};
    const Tr* tabs = g_editor ? kEditorTabs : kStudioTabs;
    const int count = g_editor ? 2 : 5, first = g_editor ? kMainPages : kStudioFirst;
    float widths[5], total = 0;
    for (int i = 0; i < count; ++i) total += widths[i] = TextWidth(Tx(tabs[i]), 13);
    const float gap = g_editor ? 26.f : (kCr - kCx - total) / 4;
    float tx = kCx;
    for (int i = 0; i < count; ++i) {
        const bool cur = first + i == g_page;
        DrawText(Tx(tabs[i]), tx, kPy + 54, cur ? kWhite : kMuted, 13);
        if (cur) FillRect(tx, kPy + 76, widths[i], 3, kAccent);
        if (g_headerCount < 12) g_header[g_headerCount++] = {tx - 4, kPy + 48, widths[i] + 8, 32, kActPage, first + i};
        tx += widths[i] + gap;
    }
    FillRect(kCx, kPy + 79, kCr - kCx, 1, kLine2);

    float y = kListTop;
    int shown = 0;
    for (int r = g_scroll; r < g_rowCount; ++r) {
        const float h = RowHeight(g_rows[r]);
        if (y + h > kListBottom) break;
        const int i = g_rows[r].item;
        if (i < 0) {
            DrawText(Tx(g_rows[r].heading), kCx, y + 11, kAccentText, 12, kSemibold);
        } else {
            if (i == g_sel) {
                FillRect(kCx - 10, y + 1, kCr - kCx + 20, h - 2, kSelected);
                FillRect(kCx - 10, y + 1, 3, h - 2, kAccent);
            }
            DrawItemRow(pg.items[i], y, i == g_sel);
        }
        y += h;
        ++shown;
    }
    if (Scrollable()) {
        const float th = kListBottom - kListTop, frac = (float)shown / (float)g_rowCount;
        const int ms = MaxScroll();
        FillRound(kCr + 14, kListTop, 4, th, 2, kLine);
        FillRound(kCr + 13, kListTop + (th - th * frac) * (ms > 0 ? (float)g_scroll / (float)ms : 0.f), 6, th * frac, 3, kFaint);
    }

    const float boxY = kListBottom + kHintBoxTop, boxH = kHintBoxBottom - kHintBoxTop;
    FillRound(kCx - 10, boxY, kCr - kCx + 20, boxH, 8, kRaised);
    Item& cur = pg.items[g_sel];
    if (!DrawNoticeInBox(kCx - 10, boxY, kCr - kCx + 20, boxH, g_page * 100000 + g_sel)) {
        wchar_t made[512];
        const wchar_t* hint = HintText(cur, made);
        if (hint)
            DrawLinesEx(hint, kCx, boxY + 8, kMuted, 13, 17, kCr - kCx, 0, 5, true, g_padMode ? L" R3 ›" : L" F1 ›", kFaint);
    }

    for (int who = g_editor ? 2 : 1; who <= 2; ++who) {  // what the mouse can take wears the mark
        float pos[3], yaw;
        if (who == 1 ? YorkSpot(pos, &yaw) : DollSpot(pos, &yaw)) DrawGizmo(g_drag.who == who ? g_drag.pos : pos, g_dragHover == who, g_dragHover == who ? g_dragHoverAxis : 0);
    }
    if (g_dragHover) {
        const wchar_t* who = g_dragHover == 1 ? (en ? L"York" : L"Йорк") : g_editor ? (en ? L"Quest character" : L"Персонаж квесту") : (en ? L"Character" : L"Персонаж");
        const wchar_t* how = en ? L"drag: move   Shift: up and down   wheel: turn" : L"тягніть: рухати   Shift: вгору й униз   колесо: повернути";
        const float w = TextWidth(how, 13) + 32, x = SnapWhole((kPx - w) / 2), y = 640;
        FillRoundFramed(x, y, w, 48, 8, Alpha(kPanel, 0xD8), kAccent);
        DrawText(who, x + 16, y + 6, kWhite, 14, kSemibold);
        DrawText(how, x + 16, y + 26, kMuted, 13);
    }
    const float by = StudioBackY();
    FillRoundFramed(kPx + 20, by, kPw - 40, kStudioBackH, 8, kRaised, kLine2);
    const wchar_t* back = g_editor ? (en ? L"‹ Back to the menu" : L"‹ Назад до меню") : (en ? L"‹ Leave the photo mode" : L"‹ Вийти з фоторежиму");
    DrawText(back, kPx + (kPw - TextWidth(back, 14)) / 2, by + 9, kText, 14);

    if (g_helpOpen) {
        DrawHelpCard(cur);
        return;
    }
    if (g_confirm) {
        DrawConfirm();
        return;
    }
    wchar_t shot[8] = L"", line[200];
    if (g_editor) {
        DrawFitted(en ? L"Q E tab   drag the quest's character with the mouse" : L"Q E вкладка   персонажа квесту тягніть мишею", kCx, kPy + kPh - 36, kFaint, 12, kCr - kCx);
        DrawFitted(en ? L"F1 whole description   Esc back" : L"F1 увесь опис   Esc назад", kCx, kPy + kPh - 20, kFaint, 12, kCr - kCx);
        return;
    }
    KeyLabel(g_cfg.screenshotKey, shot);
    if (g_padMode) {
        DrawPadLineImpl(en ? L"{LB} {RB} tab   {OPEN} fly   {B} leave" : L"{LB} {RB} вкладка   {OPEN} політати   {B} вийти",
                        kCx, kPy + kPh - 34, kFaint, 12, kCr - kCx + 8);
        return;
    }
    DrawFitted(en ? L"Q E tab   hold right mouse button: picture only" : L"Q E вкладка   права кнопка миші: лише кадр", kCx, kPy + kPh - 36, kFaint, 12, kCr - kCx);
    if (shot[0]) wsprintfW(line, en ? L"F10 hide and fly   %s picture   Esc leave" : L"F10 сховати й літати   %s знімок   Esc вийти", shot);
    else lstrcpyW(line, en ? L"F10 hide and fly   Esc leave" : L"F10 сховати й літати   Esc вийти");
    DrawFitted(line, kCx, kPy + kPh - 20, kFaint, 12, kCr - kCx);
}

void Draw() {
    if (g_rowCount == 0) BuildRows();  // never an empty page
    // No dimming behind the panel on any page: the photo page must show the real picture (its filters are judged on it), and
    // a dimming on the other pages only made the game's brightness jump when the section changed.
    const bool photo = g_studio;
    SetOverlayFade(g_openAlpha, g_openRise);
    if (SideWindow()) {
        DrawStudio();
        return;
    }
    FillRect(kPx, kPy, kPw, kPh, Fade(kPanelBg));
    // Without the dimming a bright scene shows through a see-through panel and the rows get hard to read: the list, the
    // description box and the two key lines under it keep at least kPhotoListAlpha. The layer ends 4 units above the panel's
    // bottom, as it ends 4 units left of its right edge: an edge any higher would run through the key lines' text. A second layer of the panel's own colour tops its alpha up to that
    // (1 - (1 - a)(1 - b) = target), so the colour stays the panel's and only the scene behind it shows less.
    constexpr u32 kPhotoListAlpha = 0xE0;
    const u32 panelA = Fade(kPanelBg) >> 24;
    if (photo && panelA < kPhotoListAlpha) {
        const u32 b = 255 - (255 - kPhotoListAlpha) * 255 / (255 - panelA);
        FillRound(kCx - 20, kListTop - 8, kCr + 28 - (kCx - 20), kPy + kPh - 4 - (kListTop - 8), 12, Alpha(kPanel, b));
    }
    FillRect(kPx, kPy, kPw, 3, kAccent);
    FillRect(kPx + kPw - 15, kPy + kPh - 5, 11, 2, kFaint);  // the grip in the corner: drag to resize
    FillRect(kPx + kPw - 5, kPy + kPh - 15, 2, 11, kFaint);
    FillRect(kPx, kPy, kSideW, kPh, Fade(kBg));

    const bool own = g_studio || g_editor;
    DrawText(L"UltimateFIXDP", kPx + 24, kPy + 22, kText, 22, kSemibold);
    wchar_t ver[48];
#ifdef UFX_GOG_COPY
    wsprintfW(ver, g_cfg.language == 1 ? L"version %S · GOG" : L"версія %S · GOG", kVersion);
#else
    wsprintfW(ver, g_cfg.language == 1 ? L"version %S · Steam" : L"версія %S · Steam", kVersion);
#endif
    DrawText(ver, kPx + 24, kPy + 52, kFaint, 13);
    FillRect(kPx + 20, kPy + 84, kSideW - 40, 1, kLine);
    // the section highlight, under the names: it glides from the section before (kept relative to the top of the sidebar)
    static Glide navGlide;
    const int navCount = own ? PageN() : kSections;
    const int navAt = own ? g_page - PageLo() : GroupOf(g_page).section;
    if (navAt >= 0) {
        const float navY = kNavTop + GlideTo(navGlide, (float)navAt * kNavH, navAt, 0);
        FillRect(kPx, navY, kSideW, kNavH, kSelected);
        FillRect(kPx, navY, 4, kNavH, kAccent);
    }
    for (int i = 0; i < navCount; ++i) {
        // the content is centred on the row: a small panel with the restart block shrinks the rows below 44
        const float ty = kNavTop + i * kNavH + SnapWhole((kNavH - 20.f) / 2.f);
        DrawText(own ? Tx(g_pages[PageLo() + i].title) : Tx(kSectionNames[i]), kPx + 26, ty, i == navAt ? kWhite : kMuted, 17);
    }
    if (g_restartShown) DrawRestartBlock();
    if (!own) {
        DrawLanguageButton();
    } else {
        const float x = kPx + 20, y = LangButtonY(), w = kSideW - 40;
        FillRoundFramed(x, y, w, 36, 8, kRaised, kLine2);
        DrawFitted(g_cfg.language == 1 ? L"‹ Back to the menu" : L"‹ Назад до меню", x + 12, y + 9, kText, 14, w - 24);
    }

    Page& pg = g_pages[g_page];
    DrawText(Tx(pg.title), kCx, kPy + 20, kText, 26, kSemibold);
    DrawFitted(Tx(pg.subtitle), kCx, kPy + (own ? 62 : 56), kMuted, 15, kCr - kCx);
    g_headerCount = 0;
    g_cardCount = 0;
    if (own) {
        FillRect(kCx, kPy + 100, kCr - kCx, 1, kLine);
    } else {
        const Group& group = GroupOf(g_page);
        float tx = kCx;
        for (int i = 0; group.tabs && i < group.count; ++i) {
            const bool cur = group.first + i == g_page;
            const float w = DrawText(Tx(group.tabs[i]), tx, kPy + 96, cur ? kWhite : kMuted, 15);
            if (cur) FillRect(tx, kPy + 122, w, 3, kAccent);
            if (g_headerCount < 12) g_header[g_headerCount++] = {tx - 6, kPy + 88, w + 12, 38, kActPage, group.first + i};
            tx += w + 26;
        }
        FillRect(kCx, kPy + 125, kCr - kCx, 1, kLine);
        float headerRight = kCr;
        if (!pg.about) {  // "Basic | All"
            const bool en = g_cfg.language == 1;
            const wchar_t* names[2] = {en ? L"Basic" : L"Основні", en ? L"All" : L"Усі"};
            const float w0 = TextWidth(names[0], 13) + 24, w1 = TextWidth(names[1], 13) + 24;
            float bx = kCr - w0 - w1 - 6;
            headerRight = bx - 14;
            const float by = kPy + 24;
            FillRoundFramed(bx - 3, by - 3, w0 + w1 + 12, 32, 8, Fade(kRaised), kLine2);
            for (int i = 0; i < 2; ++i) {
                const float w = i ? w1 : w0;
                const bool cur = g_showAll == (i == 1);
                if (cur) FillRound(bx, by, w, 26, 6, kHover);
                DrawText(names[i], bx + 12, by + 4, cur ? kWhite : kMuted, 13);
                if (g_headerCount < 12) g_header[g_headerCount++] = {bx, by, w, 26, kActAll, i};
                bx += w + 6;
            }
        }
        {   // the search field
            const wchar_t* label = g_cfg.language == 1 ? L"Search" : L"Пошук";
            const float sw = 150, sx = headerRight - sw, sy = kPy + 21;
            if (sx > kCx + TextWidth(Tx(pg.title), 26, kSemibold) + 16) {
                FillRoundFramed(sx, sy, sw, 32, 8, kRaised, g_searching ? kAccent : kLine2);
                DrawText(label, sx + 12, sy + 7, kMuted, 13);
                DrawText(L"Ctrl F", sx + sw - 12 - TextWidth(L"Ctrl F", 12), sy + 8, kFaint, 12);
                if (g_headerCount < 12) g_header[g_headerCount++] = {sx, sy, sw, 32, kActSearch, 0};
            }
        }
    }
    if (g_searching) {
        DrawSearch();
        return;
    }
    if (pg.hub) {
        const bool en = g_cfg.language == 1;
        if (g_padMode)
            DrawPadLineImpl(en ? L"← → ↑ ↓ choose     {A} press     {LB} {RB} section     {B} back     {OPEN} open / close the menu"
                               : L"← → ↑ ↓ вибір     {A} натиснути     {LB} {RB} розділ     {B} назад     {OPEN} відкрити / закрити меню",
                            kCx, kPy + kPh - 24, kFaint, 12, kCr + 24 - kCx);
        else
            DrawFitted(en ? L"← → choose     Enter press     Tab section     Esc back" : L"← → вибір     Enter натиснути     Tab розділ     Esc назад",
                       kCx, kPy + kPh - 24, kFaint, 12, kCr + 24 - kCx);
    }
    if (pg.about) {
        if (pg.custom) pg.custom();
        else if (pg.residents) ResidentsPage(kCx, kListTop, kCr, kPy + kPh - 44);
        else if (pg.mods) ModsPage(kCx, kListTop, kCr, kPy + kPh - 44);
        else if (pg.net) NetPage(kCx, kListTop, kCr, kPy + kPh - 44);
        else DrawAbout();
        // These pages have no description box: a notice floats over the top of the content, under the page's title (the
        // floating box of the closed menu would land right on it). It is drawn last, over the page.
        DrawNoticeBelow((kCx + kCr) / 2, kPy + 108, kCr - kCx - 32);
        if (g_confirm) DrawConfirm();  // the restart is asked on these pages too
        return;
    }
    // The row highlight first, under the rows: it glides from the row before (relative to the top of the list) and jumps
    // on another page, when the list scrolled or across more than 6 rows. Not drawn while the selected row is out of sight.
    static Glide rowGlide;
    float y = kListTop;
    for (int r = g_scroll; r < g_rowCount; ++r) {
        float h = RowHeight(g_rows[r]);
        if (y + h > kListBottom) break;
        if (g_rows[r].item >= 0 && g_rows[r].item == g_sel) {
            const float hy = kListTop + GlideTo(rowGlide, y - kListTop, r, g_page * 100000 + g_scroll);
            FillRect(kCx - 12, hy + 1, kCr - kCx + 24, kRowH - 2, kSelected);
            FillRect(kCx - 12, hy + 1, 3, kRowH - 2, kAccent);
            if (g_padMode) DrawPadFocus(pg.items[g_sel], hy);
            break;
        }
        y += h;
    }
    y = kListTop;
    int shown = 0;
    for (int r = g_scroll; r < g_rowCount; ++r) {
        float h = RowHeight(g_rows[r]);
        if (y + h > kListBottom) break;
        if (g_rows[r].item < 0) {
            DrawText(Tx(g_rows[r].heading), kCx, y + 11, kAccentText, 13, kSemibold);
            float w = TextWidth(Tx(g_rows[r].heading), 13, kSemibold);  // the same weight, or the hairline runs into the text
            FillRect(kCx + w + 12, y + 19, kCr - kCx - w - 12, 1, kLine);
        } else {
            DrawItemRow(pg.items[g_rows[r].item], y, g_rows[r].item == g_sel);
        }
        y += h;
        ++shown;
    }
    if (Scrollable()) {
        float th = kListBottom - kListTop;
        FillRound(kCr + 14, kListTop, 4, th, 2, kLine);
        float frac = (float)shown / (float)g_rowCount;
        int ms = MaxScroll();
        float pos = ms > 0 ? (float)g_scroll / (float)ms : 0.f;
        FillRound(kCr + 12, kListTop + (th - th * frac) * pos, 8, th * frac, 4, g_dragScroll ? kAccent : kFaint);
    }

    // the description box: word-wrapped to its width, in a smaller font when the text needs more lines than fit
    const float hintTop = kListBottom + kHintBoxTop + 6, hintBottom = kListBottom + kHintBoxBottom - 2, hintW = kCr - kCx - 8;
    FillRound(kCx - 12, kListBottom + kHintBoxTop, kCr - kCx + 24, kHintBoxBottom - kHintBoxTop, 10, Fade(kRaised));  // as the site's hint
    Item& cur = pg.items[g_sel];
    const bool en = g_cfg.language == 1;
    // A notice (the answer to a button of this page, a failure, a warning) takes the box for its few seconds, so it appears
    // right under the row that caused it and never over the page's title. Selecting another row after 1.5 s ends it early.
    if (DrawNoticeInBox(kCx - 12, kListBottom + kHintBoxTop, kCr - kCx + 24, kHintBoxBottom - kHintBoxTop, g_page * 100000 + g_sel)) {
        // the selected row's description comes back when the notice is over
    } else if (g_editing) {
        wchar_t line[256];
        if (g_padMode)
            wsprintfW(line, en ? L"\"%s\": up and down change the value (from %d to %d), %s takes it, %s cancels." : L"«%s»: ↑ ↓ змінюють значення (від %d до %d), %s бере його, %s скасовує.",
                      Tx(cur.label), cur.lo, cur.hi, PadWord(0), PadWord(1));
        else
            wsprintfW(line, en ? L"Type a value for \"%s\" (from %d to %d) and press Enter. Esc cancels." : L"Введіть значення для «%s» (від %d до %d) і натисніть Enter. Esc скасовує.",
                      Tx(cur.label), cur.lo, cur.hi);
        int used = DrawLines(line, kCx + 4, hintTop, kText, 15, 19, hintW, 2, true);
        if (cur.resolution && !g_padMode)
            DrawLines(en ? L"A width (1920, 2560, 3840) or a height (1080, 1440, 2160): a number below 1280 is taken as a height."
                         : L"Ширина (1920, 2560, 3840) або висота (1080, 1440, 2160): число менше 1280 вважається висотою.",
                      kCx + 4, hintTop + 19.f * (float)used, kFaint, 15, 19, hintW, 4 - used, true);
    } else {
        wchar_t made[512];
        const wchar_t* hint = HintText(cur, made);
        // a row that waits names what runs until then; any other restart row only says when a change applies
        wchar_t note[128];
        const bool pending = Pending(cur);
        if (pending) {
            wchar_t now[64];
            FormatValue(cur, cur.boot, now);
            wsprintfW(note, en ? L"Waits for a restart (now: %s)." : L"Чекає перезапуску (зараз: %s).", now);
        } else {
            lstrcpyW(note, en ? L"Takes effect after the game is restarted." : L"Набуде чинності після перезапуску гри.");
        }
        // a changed row ends with its default and the key that brings it back: one more line kept free under the text
        const bool changed = Changed(cur);
        const bool restart = RestartRow(cur);
        const int reserved = (restart ? 1 : 0) + (changed ? 1 : 0);
        int px = 15;
        float lh = 18;
        int room = (int)((hintBottom - hintTop) / lh) - reserved;
        int lines = hint ? DrawLines(hint, 0, 0, 0, px, lh, hintW, 99, false) : 0;
        if (lines > room) {
            px = 13;
            lh = 15;
            room = (int)((hintBottom - hintTop) / lh) - reserved;
            lines = DrawLines(hint, 0, 0, 0, px, lh, hintW, 99, false);
        }
        // a text that is still too long ends with how to read all of it (the card, DrawHelpCard)
        const wchar_t* more = lines > room ? (en ? L" F1 / R3: in full" : L" F1 / R3: повністю") : nullptr;
        int used = hint ? DrawLinesEx(hint, kCx + 4, hintTop, kMuted, px, lh, hintW, 0, room, true, more, kFaint) : 0;
        if (restart) DrawFitted(note, kCx + 4, hintTop + lh * (float)used++ + 2, pending ? kWarn : kFaint, 13, hintW);
        if (changed) {
            wchar_t value[64], line[128];
            FormatDefault(cur, value);
            if (g_padMode) wsprintfW(line, en ? L"Default: %s  ·  %s restores" : L"Типово: %s  ·  %s повертає", value, PadWord(2));
            else wsprintfW(line, en ? L"Default: %s  ·  Backspace restores" : L"Типово: %s  ·  Backspace повертає", value);
            DrawFitted(line, kCx + 4, hintTop + lh * (float)used + 2, kFaint, 13, hintW);
        }
    }

    if (g_helpOpen) {  // over the list and the box; the key line under it is the card's
        DrawHelpCard(cur);
        if (g_padMode)
            DrawPadLineImpl(en ? L"↑ ↓ scroll     {LT} {RT} a screen up / down     {B} {R3} close" : L"↑ ↓ гортати     {LT} {RT} на екран вище / нижче     {B} {R3} закрити",
                            kCx, kPy + kPh - 36, kFaint, 13, kCr + 24 - kCx);
        else
            DrawFitted(en ? L"↑ ↓ or the wheel scroll     PgUp PgDn a screen     Esc or F1 close     a click outside the card closes"
                          : L"↑ ↓ або колесо гортати     PgUp PgDn на екран     Esc або F1 закрити     клік поза карткою закриває",
                       kCx, kPy + kPh - 36, kFaint, 13, kCr + 24 - kCx);
        return;
    }
    if (g_confirm) {
        DrawConfirm();
        return;
    }
    if (g_padMode) {  // the last input came from the pad: its buttons instead of the keys
        DrawPadLineImpl(en ? L"↑ ↓ select     ← → change / pick a button     {A} toggle / press / set a number     {B} close     {LB} {RB} section"
                           : L"↑ ↓ вибір     ← → змінити / вибрати кнопку     {A} вибрати / натиснути / число     {B} закрити     {LB} {RB} розділ",
                        kCx, kPy + kPh - 36, kFaint, 13, kCr + 24 - kCx);
        // the photo page names the peek right after the description (a narrow panel cuts the end of the line)
        if (photo)
            DrawPadLineImpl(en ? L"{Y} default     {R3} whole description     {L3} hold: the picture without the menu     {LT} {RT} a screen up / down     {OPEN} open / close the menu"
                               : L"{Y} типове     {R3} увесь опис     {L3} тримати: кадр без меню     {LT} {RT} на екран вище / нижче     {OPEN} відкрити / закрити меню",
                            kCx, kPy + kPh - 20, kFaint, 12, kCr + 24 - kCx);
        else if (SelectedTriggerKind())
            DrawPadLineImpl(en ? L"{Y} default     {R3} whole description     {LT} {RT} feel the effect     {OPEN} open / close the menu"
                               : L"{Y} типове     {R3} увесь опис     {LT} {RT} відчути ефект     {OPEN} відкрити / закрити меню",
                            kCx, kPy + kPh - 20, kFaint, 12, kCr + 24 - kCx);
        else if (!own)
            DrawPadLineImpl(en ? L"{Y} default     {R3} whole description     {LT} {RT} tab     {OPEN} open / close the menu"
                               : L"{Y} типове     {R3} увесь опис     {LT} {RT} вкладка     {OPEN} відкрити / закрити меню",
                            kCx, kPy + kPh - 20, kFaint, 12, kCr + 24 - kCx);
        else
            DrawPadLineImpl(en ? L"{Y} default     {R3} whole description     {LT} {RT} a screen up / down     {OPEN} open / close the menu"
                               : L"{Y} типове     {R3} увесь опис     {LT} {RT} на екран вище / нижче     {OPEN} відкрити / закрити меню",
                            kCx, kPy + kPh - 20, kFaint, 12, kCr + 24 - kCx);
        return;
    }
    DrawFitted(en ? own ? L"↑ ↓ select     ← → change / pick a button     Enter type a number / press     Tab section     wheel / click     F10 or Esc close" : L"↑ ↓ select   ← → change   Enter press   Q E tab   Tab section   Esc close"
                  : own ? L"↑ ↓ вибір     ← → змінити / вибрати кнопку     Enter ввести число / натиснути     Tab розділ     колесо / клік     F10 або Esc закрити" : L"↑ ↓ вибір   ← → змінити   Enter натиснути   Q E вкладка   Tab розділ   Esc закрити",
               kCx, kPy + kPh - 36, kFaint, 13, kCr + 24 - kCx);
    // the photo page: the peek and the picture key take the place of moving and resizing the panel
    if (photo) {
        wchar_t line[200], shot[8] = L"";
        KeyLabel(g_cfg.screenshotKey, shot);
        if (shot[0])
            wsprintfW(line, en ? L"Backspace default     F1 whole description     hold the right mouse button: the picture without the menu     %s picture"
                               : L"Backspace типове     F1 увесь опис     затисніть праву кнопку миші: кадр без меню     %s знімок", shot);
        else
            lstrcpyW(line, en ? L"Backspace default     F1 whole description     hold the right mouse button: the picture without the menu"
                              : L"Backspace типове     F1 увесь опис     затисніть праву кнопку миші: кадр без меню");
        DrawFitted(line, kCx, kPy + kPh - 20, kFaint, 12, kCr + 24 - kCx);
        return;
    }
    if (!own) {
        DrawFitted(en ? L"Backspace default   F1 whole description   header: move   corner: resize"
                      : L"Backspace типове   F1 увесь опис   заголовок: перенести   куточок: розмір",
                   kCx, kPy + kPh - 20, kFaint, 12, kCr + 4 - kCx);
        return;
    }
    DrawFitted(en ? L"Backspace default     F1 whole description     drag the header: move     drag the corner: resize     double-click the corner: reset"
                  : L"Backspace типове     F1 увесь опис     заголовок: перенести     куточок: розмір     подвійний клік по куточку: скинути",
               kCx, kPy + kPh - 20, kFaint, 12, kCr + 24 - kCx);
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
    return r_GetAsyncKeyState(vk);
}

BOOL WINAPI H_GetKeyboardState(PBYTE state) {
    if (GameInFront() && !g_open && !FreeCamBlocksInput() && !NetChatBlocksInput()) {
        BOOL ok = r_GetKeyboardState(state);
        if (ok && SwallowEsc()) state[VK_ESCAPE] = 0;
        if (ok && SwallowRmb()) state[VK_RBUTTON] = 0;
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
    if (g_open) return 0;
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

BOOL WINAPI H_SetCursorPos(int x, int y) { return (g_open || FreeCamBlocksInput() || (g_twoRole == 1 && g_padSeenAt)) ? TRUE : r_SetCursorPos(x, y); }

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
    g_showAll = GetPrivateProfileIntW(L"Menu", L"ShowAll", 0, g_paths.iniFile) != 0;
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
    g_searching = false;
    g_peeking = false;  // every opening starts with the panel in sight
    g_peekAmount = 0.f;
    FlushUnsaved();
    Log("menu: %s", g_open ? "opened" : "closed");
    if (g_open) {
        LoadDefaults();  // once, at the first opening: the ini and the pages are ready by now
        g_swallowEsc = false;
        g_swallowRmb = false;
        g_openedAt = MotionStamp();  // the fade-in starts now; the highlights start on their rows (GlideTo)
        g_motionFrame += 2;
        g_flipItem = nullptr;
        static bool motionLogged = false;
        if (MotionOn() && !motionLogged) {
            motionLogged = true;
            Log("menu: animations on (fade-in 140 ms, glide about 90 ms, switch 120 ms)");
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

// The hint at the start: a small card in the top right corner that the menu is on F10. It shows for 15 seconds of the first
// frames (fading out in the last one) and goes away for good once the menu was opened. [Menu] StartHint=0 turns it off.
bool g_everOpened = false;
DWORD g_hintStart = 0;

bool g_hintVisible = false;  // the card is on screen this frame: F9 on it updates

void StartHint(void* device) {
    g_hintVisible = false;
    if (!g_cfg.startHint || g_everOpened) return;
    const DWORD now = GetTickCount();
    if (!g_hintStart) g_hintStart = now ? now : 1;
    const DWORD t = now - g_hintStart;
    const int st = UpdateState();
    // with a newer release the card stays 40 seconds, and as long as the download runs
    const DWORD kShow = st == 2 || st == 3 ? t + 2000 : st ? 40000 : 15000, kFade = 1000;
    if (t >= kShow) {
        g_everOpened = true;  // shown once per start
        return;
    }
    float a = t > kShow - kFade ? (float)(kShow - t) / (float)kFade : 1.0f;
    if (t < 250) a = (float)t / 250.0f;  // a quick fade in
    auto alpha = [a](u32 c) { return ((u32)((float)(c >> 24) * a) << 24) | (c & 0xFFFFFF); };
    if (!OverlayBegin(device)) return;
    g_hintVisible = true;
    const bool en = g_cfg.language == 1;
    const wchar_t* title = L"UltimateFIXDP";
    // One card. Without an update: "settings ... press F10". With one: the update line and F9, F10 as a smaller hint.
    wchar_t line[128], sub[128], settings[64];
    const wchar_t* key = L"F10";
    const wchar_t* press = en ? L"press" : L"натисніть";
    u32 lineColor = kMuted;
    sub[0] = 0;
    // With a pad, the card also names the pad's pair that opens the menu. Once seen it stays: in keyboard mode the game asks
    // the pad only now and then, and a line that came and went with that made the whole card blink.
    static bool padSeen = false;
    if (g_padSeenAt) padSeen = true;
    const bool pad = g_cfg.menuPadControl && r_joyGetPosEx && padSeen;
    // (the second line of the update card has no room for the pad's pair as well: with a pad in use it was cut with "…",
    // and it changed length whenever the pad went quiet for 3 seconds; the pad's pair stays on the plain card below)
    lstrcpyW(settings, en ? L"F10 settings" : L"F10 налаштування");
    if (st == 1) {
        wsprintfW(line, en ? L"Version %S is out: press F9 to update" : L"Вийшла версія %S: натисніть F9, щоб оновити", UpdateVersion());
        wsprintfW(sub, en ? L"the game restarts by itself  ·  %s" : L"гра перезапуститься сама  ·  %s", settings);
        key = L"F9";
        press = en ? L"update" : L"оновити";
        lineColor = kText;
    } else if (st == 2) {
        wsprintfW(line, en ? L"Downloading version %S..." : L"Завантажується версія %S...", UpdateVersion());
        lstrcpyW(sub, en ? L"a few seconds" : L"кілька секунд");
        key = nullptr;
    } else if (st == 3) {
        wsprintfW(line, en ? L"Version %S is installed, restarting" : L"Версію %S встановлено, перезапуск", UpdateVersion());
        key = nullptr;
    } else if (st == 4) {
        lstrcpyW(line, en ? L"The update failed: F9 tries again" : L"Оновлення не вдалося: F9 спробує ще раз");
        wsprintfW(sub, en ? L"details in UltimateFix\\ufx.log  ·  %s" : L"подробиці в UltimateFix\\ufx.log  ·  %s", settings);
        key = L"F9";
        press = en ? L"retry" : L"ще раз";
        lineColor = kError;
    } else {
        lstrcpyW(line, en ? L"Settings, photo mode and mods" : L"Налаштування, фоторежим і моди");
        if (pad) wsprintfW(sub, en ? L"on the gamepad: %s together" : L"на ґеймпаді: %s разом", PadWord(3));
    }
    // The frame statistics panel (overlay.cpp) owns the top right corner down to 204; with it on, the card goes under it.
    const float w = 520, h = sub[0] ? 104 : 84, x = 1280 - w - 28, y = g_cfg.frameStats ? 216.f : 28.f;
    // A raised card with a hairline border and rounded corners, as the cards of the site; the red mark sits inside it
    FillRound(x + 3, y + 4, w, h, 10, alpha(0x60000000));  // shadow
    FillRoundFramed(x, y, w, h, 10, alpha(kRaised), alpha(kLine2));
    FillRound(x + 10, y + 16, 3, h - 32, 1.5f, alpha(kAccent));
    wchar_t ver[64];
    wsprintfW(ver, L"%S", kVersion);
    const float tw = DrawText(title, x + 22, y + 14, alpha(kWhite), 20, kSemibold);
    DrawText(ver, x + 22 + tw + 10, y + 19, alpha(kFaint), 14);
    const float textW = w - 22 - (key ? 64 + 18 + 16 : 18);
    DrawFitted(line, x + 22, y + 48, alpha(lineColor), 15, textW);
    if (sub[0]) DrawFitted(sub, x + 22, y + 74, alpha(kFaint), 13, textW);
    if (key) {  // the key cap on the right, its label above it
        const float kw = 64, kh = 40, kx = x + w - kw - 18, ky = y + (h - kh) / 2 + 8;
        const float pw = TextWidth(press, 12);
        DrawText(press, kx + (kw - pw) / 2, ky - 20, alpha(kFaint), 12);
        // a key cap like the site's <kbd>: a hairline border and a lip two units deep under it
        FillRound(kx, ky + 2, kw, kh, 7, alpha(kLine2));
        FillRoundFramed(kx, ky, kw, kh, 7, alpha(kHover), alpha(kLine2));
        const float fw = TextWidth(key, 20);
        DrawText(key, kx + (kw - fw) / 2, ky + 9, alpha(kWhite), 20);
    }
    OverlayEnd();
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
    FillRoundFramed(x, y, w, h, h / 2, kRaised, kLine2);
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
    if (hidden || g_cfg.photoHud) return;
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
    static bool geometryLoaded = false;
    if (!geometryLoaded) {
        geometryLoaded = true;
        kPx = (float)g_cfg.menuX; kPy = (float)g_cfg.menuY; kPw = (float)g_cfg.menuW; kPh = (float)g_cfg.menuH;
    }
    UpdateLayout();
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
    g_openRise = (1.f - MotionProgress(g_openedAt, kFadeSeconds)) * kRiseUnits;
    if (g_cmp.on) {  // the panel is gone while comparing
        CompareFrame();
        OverlayEnd();
        return;
    }
    if (peek < 1.f) {  // fully faded it is not drawn at all
        SetOverlayFade(g_openAlpha, g_openRise);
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
