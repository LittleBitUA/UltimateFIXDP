// Overlay drawing used by the in-game menu (internal to the ui module).
#pragma once
#include "../base.h"
#include "icon_shapes.h"

namespace ufx {
namespace ui {

// Saves the device state and prepares drawing into the back buffer in 1280x720 layout units. Returns false on
// failure, in which case nothing was changed and OverlayEnd must not be called.
int SwitchHero();           // menu.cpp: York or the other hero; -1 = still changing
bool WearSuit(int number);  // menu.cpp: 1..20 as the photo mode counts York's suits
bool OverlayBegin(void* device);
void OverlayEnd();

// Font weights for DrawText: Fira Sans for the text, Fira Sans Extra Condensed for tabs and titles (overlay.cpp loads them
// from UltimateFix\fonts; Segoe UI stands in for a missing one and draws what they do not have, such as Japanese).
constexpr int kRegular = 400;
constexpr int kMedium = 500;
constexpr int kSemibold = 600;
constexpr int kTitle = 1700;  // the condensed face, bold
constexpr int kHeavy = 1800;  // and extra bold

// The nearest whole number (halves go up, negative values too). Without the C runtime there is no roundf; the overlay uses
// it to put text and edges on whole back buffer pixels, and the menu to keep a dragged panel on whole layout units.
inline float SnapWhole(float v) {
    int i = (int)v;              // truncates towards zero
    if ((float)i > v) --i;       // floor for negative values
    return (float)(v - (float)i >= 0.5f ? i + 1 : i);
}

// Community translations of the interface (l10n.cpp). Loc gives the translation of an English text when a file of
// UltimateFix\lang is in use, else the text itself; the text primitives below call it, so callers need not.
const wchar_t* Loc(const wchar_t* text);
void LangRefresh();                    // looks for the files again and rereads the one in use (at the start and when the menu opens)
int LangCount();                       // files besides en.json and uk.json
const wchar_t* LangCode(int i);        // "ja" for ja.json
const wchar_t* LangTitle(int i);       // what that file calls its language ("_name"), else its code
const wchar_t* LangActive();           // the code in use, "" = the menu's own Ukrainian or English
const wchar_t* LangName();             // what the file in use calls its language
void LangSelect(const wchar_t* code);  // "" = back to the menu's own; written to [Menu] LanguageFile
void FillRect(float x, float y, float w, float h, u32 argb);
void VideoCardName(char* out, int cap);  // the adapter's description, "" when unknown
// A rectangle with rounded corners of radius r (layout units; at most half the shorter side, so r = h / 2 is a pill). The
// straight edges lie on whole pixels like FillRect's, the corners are anti-aliased. Without the disk texture it is drawn
// square by FillRect.
void FillRound(float x, float y, float w, float h, float r, u32 argb);
// The same with a border of `frameWidth` layout units (whole pixels, at least one) in `frame` and the inside in `fill`.
void FillRoundFramed(float x, float y, float w, float h, float r, u32 fill, u32 frame, float frameWidth = 1.f);
// The on/off switch of the menu and the mods page: a pill (red when on, grey when off) with a round white knob, its top-left
// corner at x,y. The knob is centred in back buffer pixels, so it sits evenly in the track at every scale. `travel` is how
// far the knob has come since the switch flipped (0 = still at the old side, 1 = at rest on its side); the track colour
// follows it.
constexpr float kSwitchW = 44, kSwitchH = 22;
constexpr float kSwitchSeconds = 0.12f;  // how long the knob takes to slide across ([Menu] Animations)
void Switch(float x, float y, bool on, float travel = 1.f, bool light = false);  // light: on the white of a chosen row
// A rectangle that goes from one colour to another, across (left to right) or down.
void FillGradient(float x, float y, float w, float h, u32 from, u32 to, bool across);
// A line icon (icon_shapes.h: kIconSearch ...) in a square of `size` units.
void DrawIcon(int icon, float x, float y, float size, u32 argb);
// The menu's fade-in: every primitive here multiplies its alpha by `alpha` (0..1) and is drawn `offsetY` layout units lower
// (in whole pixels, so text stays crisp while it rises). Only the menu sets it, around its own Draw, and puts 1, 0 back right
// after: the notice and the performance panels drawn later in the same frame must not inherit it.
void SetOverlayFade(float alpha, float offsetY);
// Draws text with its top-left corner at x,y. Returns the width in layout units. One string is at most 255 characters
// (longer ones are not drawn): long texts are wrapped by the caller.
float DrawText(const wchar_t* text, float x, float y, u32 argb, int pixelHeight, int weight = kRegular);
float TextWidth(const wchar_t* text, int pixelHeight, int weight = kRegular);
// The same for a text that is not the mod's own (another player's name, a chat line): it is not looked up in the translation.
float DrawPlain(const wchar_t* text, float x, float y, u32 argb, int pixelHeight, int weight = kRegular);
float PlainWidth(const wchar_t* text, int pixelHeight, int weight = kRegular);
// How many of the first `length` characters fit in `maxWidth` layout units (measured only, nothing is drawn or cached).
int TextFit(const wchar_t* text, int length, float maxWidth, int pixelHeight, int weight = kRegular);
// Draws `text` cut with "…" when it is wider than maxW. Returns the width drawn.
float DrawFitted(const wchar_t* text, float x, float y, u32 color, int px, float maxW, int weight = kRegular);
// Word wrap: '\n' starts a new line, and a line that would be wider than maxW breaks at the last space that fits. At most
// maxLines lines; when the text needs more, the last one ends with "…". Returns the number of lines; with draw = false
// it only counts them.
int DrawLines(const wchar_t* text, float x, float y, u32 color, int px, float lineH, float maxW, int maxLines, bool draw,
              int weight = kRegular);
// The same from line `skip` of the wrapped text on (a scrolled text keeps the wrap it has unscrolled), drawn from y. When the
// text goes on past the last line, that line ends with "…" and then `tail` (null = nothing) in tailColor: the description box
// says there how to read the rest. Returns the number of lines drawn, or with draw = false how many there would be.
int DrawLinesEx(const wchar_t* text, float x, float y, u32 color, int px, float lineH, float maxW, int skip, int maxLines, bool draw,
                const wchar_t* tail, u32 tailColor, int weight = kRegular);

// A picture read from a file (PNG, JPG, BMP, DDS through d3dx9_43), cached by its path; `width` and `height` get the size
// of the file, for cropping. Null when it cannot be read (tried once, logged once) and, for a frame, while another picture
// was read in the same overlay pass. The texture belongs to the overlay: no Release.
void* ImageTexture(const wchar_t* path, u32* width, u32* height);
// Draws a texture over x,y,w,h (layout units, on whole pixels like FillRect) with the texture coordinates u0,v0..u1,v1 and
// the colour and alpha of `tint`; `radius` rounds its corners (anti-aliased, over any background).
void DrawImage(void* texture, float x, float y, float w, float h, float u0, float v0, float u1, float v1, u32 tint = 0xFFFFFFFF,
               float radius = 0.f);

// Quiet motion of the menu ([Menu] Animations; the clock lives in menu.cpp and advances once per drawn menu frame).
bool MotionOn();                                // the setting is on
long long MotionStamp();                        // the QueryPerformanceCounter tick now, for when a switch flipped
float MotionProgress(long long from, float seconds);  // eased 0..1 since `from` over `seconds`; 1 when motion is off

// ---- hits.cpp: the places of a page that take the mouse, the arrows and the pad, and the controls the pages share.
typedef void (*HitFn)(int arg, bool click);  // click: with the mouse, else Enter / A
enum { kHitList = 1,    // a row of a list: up and down go to the row beside it, and scroll when it is out of sight
       kHitMouse = 2,   // for the mouse only, never focused (the switch on a row)
       kHitStill = 4 }; // the mouse passing over it does not focus it, a click does
void HitsBegin(int context, bool (*scroll)(int by) = nullptr);  // before a page is drawn; another context starts at its first control
bool HitAdd(float x, float y, float w, float h, HitFn run, int arg = 0, unsigned flags = 0);  // true: it has the focus
void HitsFocus(HitFn run, int arg);
bool HitsMove(int dx, int dy);
void HitsPage(int by);  // so many rows down (up: negative)
void HitsInput(int dx, int dy, bool accept, bool click, bool moved, int wheel, float mx, float my);
float MidY(float centre, int px);  // the y for DrawText that puts a line's middle at `centre`
float TextMid(const wchar_t* text, float x, float centre, u32 color, int px, int weight = kRegular);
void TextRight(const wchar_t* text, float right, float centre, u32 color, int px, int weight = kRegular);
void Outline(float x, float y, float w, float h, float line, u32 color);
enum { kButtonGrey, kButtonRed, kButtonLight, kButtonAmber };
void ButtonFace(const wchar_t* label, float x, float y, float w, float h, int style, bool focus, bool enabled = true, int px = 17);
float ButtonWide(const wchar_t* label, int px = 17);
float Button(const wchar_t* label, float x, float y, float w, float h, int style, HitFn run, int arg = 0, bool enabled = true, int px = 17);  // w 0: by the text; returns the width
void SwitchRow(const wchar_t* label, float x, float y, float w, float h, bool on, HitFn run, int arg = 0, bool enabled = true);
void MenuPicture(const wchar_t* file, float x, float y, float w, float h, float px = 0.5f, float py = 0.5f);
void ScrollThumb(float x, float y, float h, int first, int shown, int count);

// Final-image passes, run on the finished back buffer right before the menu is drawn.
void SharpenFrame(void* device, int percent);   // unsharp mask, 0 = off
void AntialiasFrame(void* device, int percent); // edge-directional smoothing (FXAA-like), 0 = off
void SceneFloorPass(void* device);  // max(scene, 0) in front of the final composite (subtractive particles, issue 41)
// The console-sized blurred copy of the scene ([Experimental] ConsoleBlur), made from the game's one (`source`, the texture
// at stage 3 of the composite) with `rows` rows. Returns the texture (no reference added) and its size, or null.
void* ConsoleBlurPass(void* device, void* source, int rows, int which, u32* outW, u32* outH);  // which: 0 blurred scene, 1 bloom
void AmbientOcclusionPass(void* device, int strengthPercent, int radiusPixels);  // in front of the final composite
void ColorFrame(void* device);                  // photo filters: brightness, contrast, saturation, tint, vignette
// The same helpers for passes that live in other files: a pixel shader from HLSL (the first profile that compiles; with
// `logName` the compiler's message is logged when a profile fails), and one pass over the finished back buffer (c0 = texel
// size and percent / 100, `extra` = c1 and c2 or null).
bool BuildPixelShader(void* device, const char* source, size_t length, void** shader, const char* const* profiles, const char* logName);
void FinalImagePass(void* device, void** shader, bool* failed, const char* name, const char* source, size_t length,
                    const char* const* profiles, int percent, const float* extra);
// Xbox 360 look (xbox_look.cpp). Begin runs right before the game's final composite draw: when the bound pixel shader is the
// game's composite, it is swapped for ours and true is returned; End then puts the shader and the constants back. The same
// pair draws the smooth upscaling of the bloom and the depth of field ([Graphics] SmoothBloom) and the dither against banding
// ([Graphics] Dither), with the Xbox look off too.
struct LookSaved {
    void* shader;        // the game's pixel shader (a reference is held until End)
    float constants[12];  // c20, c21 and c22 as they were
    void* blurTexture;    // the game's texture at stage 3, while the mod's console-sized copy is bound there (a reference is held)
    void* bloomTexture;   // the same for the bloom at stage 1 ([Experimental] ConsoleBloom)
    bool offset;         // c17 was changed for the game's 4-tap filter (GameAliasFilter=2)
    float aliasOffset[4];  // c17 as it was
    bool smooth;           // c23 was set for the smooth upscaling (SmoothBloom)
    float sizeRegister[4];  // c23 as it was
    DWORD filters[4];      // min and mag filter of stages 1 and 3 as they were
    u32 filterSet;         // which of them were set to linear for the draw (bit i = filters[i])
};
bool XboxLookBegin(void* device, LookSaved* saved);
void XboxLookEnd(void* device, const LookSaved* saved);
// The "frame layer" diagnostic: the same pair, drawing one of the composite's source pictures ([g_cfg.layerView]).
bool LayerViewBegin(void* device, LookSaved* saved);
void LayerViewEnd(void* device, const LookSaved* saved);
// The game's own 4-tap filter without the grading ([Graphics] GameAliasFilter): the same Begin/End pair, for the case where
// XboxLookBegin did not take the draw. Begin swaps the game's variant 30 for its variant 31; End puts the shader and c17 back.
bool GameAliasBegin(void* device, LookSaved* saved);
void GameAliasEnd(void* device, const LookSaved* saved);
void XboxGammaFrame(void* device);              // display gamma of the console on the finished picture
void RequestScreenshot();                       // a PNG of the next frame (no menu in it)
void OpenPhotoPage();                           // opens the menu on the photo mode page
void PerfPostBegin(void* device);   // GPU time of the final-image passes (with the performance overlay)
void PerfPostEnd(void* device);
void PerfOverlayFrame(void* device, double fps, double frameMs, double presentMs, double physicsMs);
// The FPS panel moved with the mouse (called while the F10 menu is open; layout units). True while the mouse belongs to it.
bool PerfPanelMouse(float mx, float my, bool click, bool held);
void FrameStatsPush(double frameMs);
void FrameStatsPanel(void* device, double totalMs, double gameMs, double physicsMs, double presentMs, double worstMs, double busyMs);
void PerfPanelSample();                         // the panel editor's examples of the two panels (inside OverlayBegin)
void StatsPanelSample();
int PanelMostScale(int id);                     // the largest size of a panel, percent
bool PhotoPageOpen();                           // the menu is open on that page
void ResidentsPage(int context);                // the timetable viewer (residents.cpp)
// The open menu's last input came from the gamepad: a page's hint line then names the pad's buttons, drawn by DrawPadLine,
// whose text has the buttons as tokens drawn as small key caps in the pad's family: {A} {B} {X} {Y} {LB} {RB} {LT} {RT} {OPEN}.
bool PadHintsShown();
void DrawPadLine(const wchar_t* text, float x, float y, u32 argb, int px, float maxW);
enum { kNetTabLobby, kNetTabServers, kNetTabPlaces, kNetTabRace, kNetTabTest };
void NetPage(int tab, int context);              // multiplayer (net_page.cpp)
bool NetPageTyping();                            // one of its text fields has the keyboard
void NetPageLeave();                             // a click beside everything leaves the field
void ModsPage(bool add, int context);            // the mods' library, or how to add one (mods_page.cpp)
void ModsPageFolder();                           // the pad's X: the chosen mod's folder
void OpenMenuPage(int netTab);                   // menu.cpp: another tab of the multiplayer section
void ScreenshotFrame(void* device);              // saves a PNG when the screenshot key is pressed
void ReleasePostResources();                     // before the device is reset (also frees the reused state block)
// "Before / after" (overlay.cpp): keep this frame's picture, then draw it left of the line over the live game.
bool CompareCapture();
void CompareDraw(float splitX);

// SMAA 1x (smaa.cpp): the other choice for AntialiasFrame. Returns false when it cannot run (a shader that does not
// compile, a texture that cannot be made): it says so in the log once, and the caller uses its FXAA-like pass instead.
bool SmaaFrame(void* device, int percent);
void ReleaseSmaaTargets();                       // its render targets: before the device is reset, and while FXAA is chosen

// Building blocks of overlay.cpp for a final-image pass in another file.
void* PostBackBuffer(void* device, UINT* width, UINT* height, UINT* format);  // the caller releases the surface
// The copy of the back buffer the final-image passes share (a render target of the same size and format, made on
// demand). The pointers belong to overlay.cpp: no Release. False = it cannot be created.
bool PostCopyTarget(void* device, UINT width, UINT height, UINT format, void** texture, void** surface);
void PostFullQuad(UINT width, UINT height);      // between OverlayBegin and OverlayEnd: texture coordinates 0..1 over the target

}  // namespace ui
}  // namespace ufx
