// The places of a page that take the mouse, the arrows and the pad alike, and the few controls the pages share. A page is
// drawn first and answers the input of the next frame: every control it draws calls HitAdd, which says whether the control has
// the focus. The focus is remembered by what a control does (its function and argument), not by its number, so it stays where
// it was when a button appears or a row goes.
#include "../base.h"
#include "ui.h"
#include "theme.h"

namespace ufx {
namespace ui {
namespace {

using namespace theme;

struct Hit {
    float x, y, w, h;
    HitFn run;
    int arg;
    unsigned flags;
};
constexpr int kMaxHits = 96;
Hit g_hits[kMaxHits];
int g_hitCount = 0;
Hit g_focus;           // the focused control as it was last drawn (run null: none yet)
bool g_seen = false;   // it was drawn in this frame
int g_context = -1;
bool (*g_scroll)(int by) = nullptr;

bool Same(const Hit& a, const Hit& b) { return a.run == b.run && a.arg == b.arg; }

// The gap between two spans, 0 when they overlap.
float Gap(float a0, float a1, float b0, float b1) { return b0 > a1 ? b0 - a1 : a0 > b1 ? a0 - b1 : 0.f; }

// The nearest control in a direction: how far it lies that way, and twice how far aside.
int Neighbour(int dx, int dy) {
    const Hit& f = g_focus;
    int best = -1;
    float bestD = 1e9f;
    for (int i = 0; i < g_hitCount; ++i) {
        const Hit& h = g_hits[i];
        if ((h.flags & kHitMouse) || Same(h, f)) continue;
        const float way = dx > 0 ? h.x - (f.x + f.w) : dx < 0 ? f.x - (h.x + h.w) : dy > 0 ? h.y - (f.y + f.h) : f.y - (h.y + h.h);
        if (way < -2.f) continue;
        const float aside = dx ? Gap(f.y, f.y + f.h, h.y, h.y + h.h) : Gap(f.x, f.x + f.w, h.x, h.x + h.w);
        // among equals the one whose near edge lines up with the focus
        const float edge = dx ? h.y - f.y : h.x - f.x;
        const float d = way + aside * 2.f + (edge < 0.f ? -edge : edge) * 0.05f;
        if (d < bestD) bestD = d, best = i;
    }
    return best;
}

}  // namespace

void HitsBegin(int context, bool (*scroll)(int by)) {
    if (context != g_context) {
        g_context = context;
        g_focus.run = nullptr;
    } else if (g_focus.run && !g_seen) {  // the focused control is gone: the nearest one takes over
        int best = -1;
        float bestD = 1e9f;
        for (int i = 0; i < g_hitCount; ++i) {
            const Hit& h = g_hits[i];
            if (h.flags & kHitMouse) continue;
            const float d = Gap(g_focus.x, g_focus.x + g_focus.w, h.x, h.x + h.w) + Gap(g_focus.y, g_focus.y + g_focus.h, h.y, h.y + h.h);
            if (d < bestD) bestD = d, best = i;
        }
        if (best >= 0) g_focus = g_hits[best];
        else g_focus.run = nullptr;
    }
    g_scroll = scroll;
    g_hitCount = 0;
    g_seen = false;
}

bool HitAdd(float x, float y, float w, float h, HitFn run, int arg, unsigned flags) {
    if (g_hitCount >= kMaxHits) return false;
    const Hit hit = {x, y, w, h, run, arg, flags};
    g_hits[g_hitCount++] = hit;
    if (flags & kHitMouse) return false;
    if (g_focus.run && !Same(g_focus, hit)) return false;
    g_focus = hit;
    g_seen = true;
    return true;
}

void HitsFocus(HitFn run, int arg) {
    g_focus.run = run;
    g_focus.arg = arg;
}

bool HitsMove(int dx, int dy) {
    if (!g_focus.run || (!dx && !dy)) return false;
    if (dy && (g_focus.flags & kHitList)) {  // along a list: the row beside it, the list scrolled when that one is out of sight
        Hit next = g_focus;
        next.arg += dy;
        for (int i = 0; i < g_hitCount; ++i)
            if (Same(g_hits[i], next)) {
                g_focus = g_hits[i];
                return true;
            }
        if (g_scroll && g_scroll(dy)) {
            g_focus.arg += dy;
            return true;
        }
    }
    const int n = Neighbour(dx, dy);
    if (n < 0) return false;
    g_focus = g_hits[n];
    return true;
}

void HitsPage(int by) {
    const int dir = by < 0 ? -1 : 1;
    for (int n = by * dir; n > 0; --n)
        if (!HitsMove(0, dir)) return;
}

void HitsInput(int dx, int dy, bool accept, bool click, bool moved, int wheel, float mx, float my) {
    if (wheel) {
        if (g_scroll) {
            for (int n = wheel < 0 ? -wheel : wheel; n > 0; --n)
                if (!g_scroll(wheel < 0 ? 1 : -1)) break;
        } else {
            HitsMove(0, wheel < 0 ? 1 : -1);
        }
    }
    HitsMove(dx, 0);
    HitsMove(0, dy);
    int over = -1;
    for (int i = 0; i < g_hitCount; ++i) {
        const Hit& h = g_hits[i];
        if (mx >= h.x && mx < h.x + h.w && my >= h.y && my < h.y + h.h) over = i;  // the last one drawn lies on top
    }
    if (over >= 0 && !(g_hits[over].flags & kHitMouse) && ((moved && !(g_hits[over].flags & kHitStill)) || click)) g_focus = g_hits[over];
    if (click) {
        if (over < 0) return;
        const Hit h = g_hits[over];  // a copy: what it does may draw another page
        h.run(h.arg, true);
    } else if (accept && g_focus.run) {
        const Hit h = g_focus;
        h.run(h.arg, false);
    }
}

// ---- controls -------------------------------------------------------------------------------------------------------
float MidY(float centre, int px) { return centre - 0.665f * (float)px; }

float TextMid(const wchar_t* text, float x, float centre, u32 color, int px, int weight) { return DrawText(text, x, MidY(centre, px), color, px, weight); }

void TextRight(const wchar_t* text, float right, float centre, u32 color, int px, int weight) {
    DrawText(text, right - TextWidth(text, px, weight), MidY(centre, px), color, px, weight);
}

void Outline(float x, float y, float w, float h, float line, u32 color) {
    FillRect(x, y, w, line, color);
    FillRect(x, y + h - line, w, line, color);
    FillRect(x, y + line, line, h - 2 * line, color);
    FillRect(x + w - line, y + line, line, h - 2 * line, color);
}

void ButtonFace(const wchar_t* label, float x, float y, float w, float h, int style, bool focus, bool enabled, int px) {
    u32 fill = kButton, text = kText;
    if (style == kButtonRed) fill = focus ? kAccentHi : kAccent, text = kWhite;
    else if (style == kButtonLight || focus) fill = kLight, text = kInk;
    else if (style == kButtonAmber) fill = kWarn, text = kInk;
    if (!enabled) fill = focus ? kOffLight : kButton, text = focus ? kInk : kFaint;
    if (focus && (style == kButtonRed || style == kButtonLight)) Outline(x - 5, y - 5, w + 10, h + 10, 2, kLight);
    FillRect(x, y, w, h, fill);
    const int weight = kSemibold;
    float tw = TextWidth(label, px, weight);
    if (tw > w - 16) tw = w - 16;
    DrawFitted(label, x + (w - tw) * 0.5f, MidY(y + h * 0.5f, px), text, px, w - 14, weight);
}

float ButtonWide(const wchar_t* label, int px) { return TextWidth(label, px, kSemibold) + 44; }

float Button(const wchar_t* label, float x, float y, float w, float h, int style, HitFn run, int arg, bool enabled, int px) {
    if (w <= 0.f) w = ButtonWide(label, px);
    const bool focus = HitAdd(x, y, w, h, run, arg);
    ButtonFace(label, x, y, w, h, style, focus, enabled, px);
    return w;
}

void SwitchRow(const wchar_t* label, float x, float y, float w, float h, bool on, HitFn run, int arg, bool enabled) {
    const bool focus = HitAdd(x, y, w, h, run, arg);
    if (focus) FillRect(x, y, w, h, kLight);
    const float centre = y + h * 0.5f;
    DrawFitted(label, x + 16, MidY(centre, 17), focus ? kInk : enabled ? kText : kFaint, 17, w - 32 - kSwitchW - 14, kSemibold);
    Switch(x + w - 16 - kSwitchW, centre - kSwitchH * 0.5f, on, 1.f, focus);
}

// A picture of UltimateFix\menu over the whole box, cut to its shape at (px, py) of what is left over; a plain tile without it.
void MenuPicture(const wchar_t* file, float x, float y, float w, float h, float px, float py) {
    wchar_t path[MAX_PATH + 64];
    wsprintfW(path, L"%smenu\\%s", g_paths.dataDir, file);
    u32 iw = 0, ih = 0;
    void* tex = ImageTexture(path, &iw, &ih);
    if (!tex || !iw || !ih) {
        FillRect(x, y, w, h, kTile);
        return;
    }
    float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
    const float have = (float)iw / (float)ih, want = w / h;
    if (have > want) {
        const float shown = want / have;
        u0 = (1.f - shown) * px;
        u1 = u0 + shown;
    } else {
        const float shown = have / want;
        v0 = (1.f - shown) * py;
        v1 = v0 + shown;
    }
    DrawImage(tex, x, y, w, h, u0, v0, u1, v1);
}

void ScrollThumb(float x, float y, float h, int first, int shown, int count) {
    if (count <= shown || shown < 1) return;
    FillRect(x, y, 3, h, 0x24FFFFFF);
    const float part = h * (float)shown / (float)count;
    FillRect(x, y + (h - part) * (float)first / (float)(count - shown), 3, part, kLight);
}

}  // namespace ui
}  // namespace ufx
