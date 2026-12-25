// "Place of the panels": the mod's own panels over the game (the start card, the notices, the FPS panel, the frame statistics)
// drawn as samples in their places, each moved, resized and tuned on the spot. Included inside menu.cpp. The panels themselves
// are drawn by their own code (DrawStartCard here, overlay.cpp, diagnostics.cpp) through PanelAt, which remembers where each
// one is; this file only changes g_cfg.panel and the few settings beside it.
enum PanelRow { kRowShow, kRowLook, kRowX, kRowY, kRowSize, kRowGround, kRowTime, kRowReset, kRowDone };
constexpr float kPeW = 400, kPeHead = 52, kPeRow = 36;

const wchar_t* PanelName(int id) {
    static const Tr names[kPanelCount] = {{L"Стартова картка", L"Start card"}, {L"Сповіщення", L"Notices"}, {L"Панель FPS", L"FPS panel"}, {L"Статистика кадру", L"Frame statistics"}};
    return Tx(names[id]);
}
int* PanelSwitch(int id) { return id == kPanelStart ? &g_cfg.startHint : id == kPanelFps ? &g_cfg.perfOverlay : id == kPanelStats ? &g_cfg.frameStats : nullptr; }

// A panel that is off is only drawn while it is the chosen one, so it does not lie over the others.
bool PanelSeen(int id) { return id == g_pe.panel || !PanelSwitch(id) || *PanelSwitch(id); }

int PanelRows(int* rows) {
    const int id = g_pe.panel;
    int n = 0;
    if (PanelSwitch(id)) rows[n++] = kRowShow;
    if (id == kPanelFps || id == kPanelStats) rows[n++] = kRowLook;
    rows[n++] = kRowX;
    rows[n++] = kRowY;
    rows[n++] = kRowSize;
    rows[n++] = kRowGround;
    if (id == kPanelStart || id == kPanelNotice) rows[n++] = kRowTime;
    rows[n++] = kRowReset;
    rows[n++] = kRowDone;
    return n;
}

struct PanelRowInfo {
    const wchar_t* name;
    int lo, hi, step, now;  // lo == hi: no slider
};
PanelRowInfo PanelRowOf(int row) {
    const bool en = g_cfg.language == 1;
    const PanelCfg& c = g_cfg.panel[g_pe.panel];
    const PanelRect& p = PanelPlaceOf(g_pe.panel);
    const float roomX = 1280 - p.w, roomY = 720 - p.h;
    switch (row) {
        case kRowShow: return {en ? L"Show" : L"Показувати", 0, 0, 1, *PanelSwitch(g_pe.panel)};
        case kRowLook: return {en ? L"Look" : L"Вигляд", 0, 0, 1, g_pe.panel == kPanelFps ? g_cfg.perfCompact : g_cfg.statsCompact};
        case kRowX: return {en ? L"Left to right" : L"Зліва направо", 0, 100, 1, roomX > 1 ? (int)(p.x * 100 / roomX + 0.5f) : 0};
        case kRowY: return {en ? L"Top to bottom" : L"Згори вниз", 0, 100, 1, roomY > 1 ? (int)(p.y * 100 / roomY + 0.5f) : 0};
        case kRowSize: return {en ? L"Size" : L"Розмір", 60, PanelMostScale(g_pe.panel), 5, c.scale};
        case kRowGround: return {en ? L"Background" : L"Тло", 0, 100, 5, c.opacity};
        case kRowTime:
            if (g_pe.panel == kPanelStart) return {en ? L"Shown for" : L"Скільки показувати", 3, 60, 1, g_cfg.startHintSeconds};
            return {en ? L"Shown for" : L"Скільки показувати", 50, 300, 10, g_cfg.noticeTime};
        case kRowReset: return {en ? L"Back to the default" : L"Повернути типове", 0, 0, 1, 0};
        default: return {en ? L"Done" : L"Готово", 0, 0, 1, 0};
    }
}
const wchar_t* PanelLookName() {
    const bool en = g_cfg.language == 1;
    if (g_pe.panel == kPanelFps) return g_cfg.perfCompact ? (en ? L"One line" : L"Один рядок") : (en ? L"Three lines" : L"Три рядки");
    return Tx(kStatsLookTr[g_cfg.statsCompact]);
}

void PanelMove(float x, float y) {  // the place becomes the player's own
    const PanelRect& p = PanelPlaceOf(g_pe.panel);
    PanelCfg& c = g_cfg.panel[g_pe.panel];
    if (x > 1280 - p.w) x = 1280 - p.w;
    if (y > 720 - p.h) y = 720 - p.h;
    c.x = (int)SnapWhole(x > 0 ? x : 0);
    c.y = (int)SnapWhole(y > 0 ? y : 0);
    c.moved = 1;
    g_pe.dirty = true;
}

void PanelRowSet(int row, int v) {
    const PanelRowInfo r = PanelRowOf(row);
    const PanelRect& p = PanelPlaceOf(g_pe.panel);
    PanelCfg& c = g_cfg.panel[g_pe.panel];
    if (r.hi > r.lo) v = v < r.lo ? r.lo : v > r.hi ? r.hi : v;
    if (r.hi > r.lo && v == r.now) return;
    g_pe.dirty = true;
    if (row == kRowX) PanelMove((1280 - p.w) * (float)v / 100, p.y);
    else if (row == kRowY) PanelMove(p.x, (720 - p.h) * (float)v / 100);
    else if (row == kRowSize) c.scale = v;
    else if (row == kRowGround) c.opacity = v;
    else if (row == kRowTime) (g_pe.panel == kPanelStart ? g_cfg.startHintSeconds : g_cfg.noticeTime) = v;
    else if (row == kRowShow) *PanelSwitch(g_pe.panel) = !r.now;
    else if (row == kRowLook && g_pe.panel == kPanelFps) g_cfg.perfCompact = !g_cfg.perfCompact;
    else if (row == kRowLook) g_cfg.statsCompact = (v + kStatsLooks) % kStatsLooks;
}

void PanelEditFlush() {
    if (!g_pe.dirty) return;
    g_pe.dirty = false;
    SavePanels();
}

void PanelEditStart() {
    g_panelsDo = 0;
    g_pe.on = true;
    g_pe.row = 0;
    g_pe.dragging = g_pe.sizing = g_pe.sliding = g_pe.boxDrag = false;
    g_pe.heldDir = 1;  // the key that opened this is not a step here
    g_pe.again = GetTickCount() + 600;
    if (!g_pe.boxPlaced) {
        g_pe.boxPlaced = true;
        g_pe.boxX = (1280 - kPeW) / 2;
        g_pe.boxY = 170;
    }
    Log("menu: the places of the panels are being changed");
}
void PanelEditEnd() {
    if (!g_pe.on) return;
    g_pe.on = false;
    PanelEditFlush();
}

void PanelRowPress(int row) {
    if (row == kRowDone) {
        PanelEditEnd();
    } else if (row == kRowReset) {
        PanelDefaults(g_pe.panel);
        g_pe.dirty = true;
    } else {
        PanelRowSet(row, PanelRowOf(row).now + 1);
    }
}

void PanelPick(int id) {
    g_pe.panel = (id + kPanelCount) % kPanelCount;
    g_pe.row = 0;
}

// The corner that resizes: the one that looks into the screen.
void PanelHandle(const PanelRect& p, float* x, float* y) {
    *x = p.x + p.w / 2 > 640 ? p.x : p.x + p.w;
    *y = p.y + p.h / 2 > 360 ? p.y : p.y + p.h;
}

float Near(float v, const float* at, int n, float* line) {  // the nearest snapping place within 7 units
    *line = 0;
    for (int i = 0; i < n; ++i) {
        const float d = v - at[i];
        if (d > -7 && d < 7) {
            *line = (float)i + 1;
            return at[i];
        }
    }
    return v;
}

float PanelSliderAt(float mx, const PanelRowInfo& r) {
    const float t = (mx - (g_pe.boxX + kPeW - 206)) / 120;
    return (float)r.lo + (t < 0 ? 0 : t > 1 ? 1 : t) * (float)(r.hi - r.lo);
}

void PanelEditInput(unsigned pad) {
    int rows[12];
    int count = PanelRows(rows);
    if (g_pe.row >= count) g_pe.row = count - 1;
    float mx = 0, my = 0;
    const bool at = MousePosition(&mx, &my), held = Down(VK_LBUTTON), click = at && Pressed(VK_LBUTTON);
    const int wheel = g_wheel;
    g_wheel = 0;
    if (Pressed(VK_ESCAPE) || (pad & kPadBack)) {
        PanelEditEnd();
        return;
    }
    if (!held) {
        g_pe.dragging = g_pe.sizing = g_pe.sliding = g_pe.boxDrag = false;
        g_pe.lineX = g_pe.lineY = 0;
    }
    const PanelRect p = PanelPlaceOf(g_pe.panel);
    if (at && g_pe.boxDrag) {
        g_pe.boxX = mx - g_pe.grabX;
        g_pe.boxY = my - g_pe.grabY;
        const float h = kPeHead + kPeRow * (float)count + 8;
        g_pe.boxX = g_pe.boxX < 0 ? 0 : g_pe.boxX > 1280 - kPeW ? 1280 - kPeW : g_pe.boxX;
        g_pe.boxY = g_pe.boxY < 0 ? 0 : g_pe.boxY > 720 - h ? 720 - h : g_pe.boxY;
        return;
    }
    if (at && g_pe.sliding) {
        const PanelRowInfo r = PanelRowOf(rows[g_pe.row]);
        PanelRowSet(rows[g_pe.row], r.lo + (int)((PanelSliderAt(mx, r) - (float)r.lo) / (float)r.step + 0.5f) * r.step);
        return;
    }
    if (at && g_pe.sizing) {
        const float w = g_pe.right ? g_pe.fixedX - mx : mx - g_pe.fixedX;
        PanelRowSet(kRowSize, (int)(w * 100 / g_pe.fixedW + 0.5f));
        return;
    }
    if (at && g_pe.dragging) {
        float x = mx - g_pe.grabX, y = my - g_pe.grabY;
        if ((int)x == (int)p.x && (int)y == (int)p.y) return;
        if (!Down(VK_SHIFT)) {
            const float xs[3] = {24, 1256 - p.w, 640 - p.w / 2}, ys[3] = {24, 696 - p.h, 360 - p.h / 2};
            x = Near(x, xs, 3, &g_pe.lineX);
            y = Near(y, ys, 3, &g_pe.lineY);
        } else {
            g_pe.lineX = g_pe.lineY = 0;
        }
        PanelMove(x, y);
        return;
    }
    const float bx = g_pe.boxX, by = g_pe.boxY, bh = kPeHead + kPeRow * (float)count + 8;
    const bool inBox = at && mx >= bx && mx < bx + kPeW && my >= by && my < by + bh;
    if (inBox) {
        const int over = my >= by + kPeHead ? (int)((my - by - kPeHead) / kPeRow) : -1;
        if (over >= 0 && over < count && (g_mouseMoved || click)) g_pe.row = over;
        if (click && over < 0) {
            if (mx < bx + 44) PanelPick(g_pe.panel - 1);
            else if (mx >= bx + kPeW - 44) PanelPick(g_pe.panel + 1);
            else {
                g_pe.boxDrag = true;
                g_pe.grabX = mx - bx;
                g_pe.grabY = my - by;
            }
            return;
        }
        if (click && over < count) {
            const PanelRowInfo r = PanelRowOf(rows[over]);
            if (r.hi > r.lo) {
                if (mx >= bx + kPeW - 216) g_pe.sliding = true;
            } else if (rows[over] == kRowLook) {
                PanelRowSet(kRowLook, r.now + (mx < bx + kPeW - 100 ? -1 : 1));
            } else {
                PanelRowPress(rows[over]);
            }
            return;
        }
    } else if (at && (click || wheel)) {
        float hx, hy;
        PanelHandle(p, &hx, &hy);
        if (click && mx > hx - 14 && mx < hx + 14 && my > hy - 14 && my < hy + 14) {
            g_pe.sizing = true;
            g_pe.right = p.x + p.w / 2 > 640;
            g_pe.fixedX = g_pe.right ? p.x + p.w : p.x;
            const int scale = g_cfg.panel[g_pe.panel].scale;
            g_pe.fixedW = p.w * 100 / (float)(scale > 0 ? scale : 100);
            return;
        }
        for (int i = 0; i < kPanelCount; ++i) {  // the chosen one first where two overlap
            const int id = (g_pe.panel + i) % kPanelCount;
            const PanelRect& q = PanelPlaceOf(id);
            if (!PanelSeen(id) || mx < q.x || mx >= q.x + q.w || my < q.y || my >= q.y + q.h) continue;
            if (id != g_pe.panel) PanelPick(id);
            if (click) {
                g_pe.dragging = true;
                g_pe.grabX = mx - q.x;
                g_pe.grabY = my - q.y;
            } else {
                PanelRowSet(kRowSize, g_cfg.panel[id].scale + (wheel > 0 ? 5 : -5));
            }
            return;
        }
    }
    if (!held) PanelEditFlush();
    if (Pressed('Q') || (pad & kPadPrevSection)) PanelPick(g_pe.panel - 1);
    else if (Pressed('E') || Pressed(VK_TAB) || (pad & kPadNextSection)) PanelPick(g_pe.panel + 1);
    count = PanelRows(rows);
    if (Pressed(VK_DOWN) || (pad & kPadDown)) g_pe.row = (g_pe.row + 1) % count;
    if (Pressed(VK_UP) || (pad & kPadUp)) g_pe.row = (g_pe.row + count - 1) % count;
    const int row = rows[g_pe.row];
    const PanelRowInfo r = PanelRowOf(row);
    if (Pressed(VK_DELETE) || (pad & kPadX)) {
        PanelRowPress(kRowReset);
    } else if (Pressed(VK_RETURN) || Pressed(VK_SPACE) || (pad & kPadAccept)) {
        if (r.hi == r.lo) PanelRowPress(row);
        return;
    }
    int dir = Down(VK_RIGHT) ? 1 : Down(VK_LEFT) ? -1 : 0;
    bool step = false;
    if (!dir) g_pe.heldDir = 0;
    else if (dir != g_pe.heldDir) step = true, g_pe.heldDir = dir, g_pe.again = GetTickCount() + 350;
    else if (r.hi > r.lo && (int)(GetTickCount() - g_pe.again) >= 0) step = true, g_pe.again = GetTickCount() + 40;
    if (pad & (kPadLeft | kPadRight)) step = true, dir = pad & kPadRight ? 1 : -1;
    if (step && (r.hi > r.lo || row == kRowLook)) PanelRowSet(row, r.now + dir * r.step);
    else if (step && row == kRowShow && (dir > 0) != (r.now != 0)) PanelRowPress(row);
}

void PanelEditDraw() {
    const bool en = g_cfg.language == 1;
    SetOverlayFade(1.f, 0.f);
    FillRect(0, 0, 1280, 720, Alpha(kBg, 0x60));
    for (int i = 0; i < kPanelCount; ++i) {
        const int id = (g_pe.panel + 1 + i) % kPanelCount;  // the chosen one last, over the others
        if (!PanelSeen(id)) continue;
        const PanelRect was = PanelPlaceOf(id);
        const int* on = PanelSwitch(id);
        SetOverlayFade(!on || *on ? 1.f : 0.5f, 0.f);
        if (id == kPanelStart) DrawStartCard(0, g_padSeenAt != 0, 1.f, -1);
        else if (id == kPanelNotice) DrawNoticeSample();
        else if (id == kPanelFps) PerfPanelSample();
        else StatsPanelSample();
        SetOverlayFade(1.f, 0.f);
        // A panel that changed its size keeps the side it stands at.
        const PanelRect& p = PanelPlaceOf(id);
        PanelCfg& c = g_cfg.panel[id];
        if (c.moved && was.w > 0 && !g_pe.dragging && (was.w != p.w || was.h != p.h)) {
            float x = (float)c.x, y = (float)c.y;
            if (was.x + was.w / 2 > 640) x = was.x + was.w - p.w;
            if (was.y + was.h / 2 > 360) y = was.y + was.h - p.h;
            c.x = (int)SnapWhole(x > 0 ? x : 0);
            c.y = (int)SnapWhole(y > 0 ? y : 0);
            g_pe.dirty = true;
        }
        if (id == g_pe.panel) {
            Outline(p.x - 3, p.y - 3, p.w + 6, p.h + 6, 2, kLight);
            float hx, hy;
            PanelHandle(p, &hx, &hy);
            FillRound(hx - 8, hy - 8, 16, 16, 8, kAccentHi);
        } else {
            Outline(p.x - 1, p.y - 1, p.w + 2, p.h + 2, 1, kHair);
        }
    }
    const float guideX[3] = {24, 1256, 640}, guideY[3] = {24, 696, 360};
    if (g_pe.lineX > 0) FillRect(guideX[(int)g_pe.lineX - 1], 0, 1, 720, kAccentHi);
    if (g_pe.lineY > 0) FillRect(0, guideY[(int)g_pe.lineY - 1], 1280, 1, kAccentHi);

    if (g_pe.dragging || g_pe.sizing) SetOverlayFade(0.25f, 0.f);  // the box steps back while a panel is under the mouse
    int rows[12];
    const int count = PanelRows(rows);
    const float x = g_pe.boxX, y = g_pe.boxY, h = kPeHead + kPeRow * (float)count + 8, right = x + kPeW - 16;
    FillRect(x, y, kPeW, h, Alpha(kBg, 0xF2));
    DrawIcon(kIconLeft, x + 16, y + 18, 16, kMuted);
    DrawIcon(kIconRight, x + kPeW - 32, y + 18, 16, kMuted);
    const wchar_t* name = PanelName(g_pe.panel);
    DrawText(name, x + (kPeW - TextWidth(name, 26, kTitle)) / 2, MidY(y + 27, 26), kText, 26, kTitle);
    for (int i = 0; i < count; ++i) {
        const float ry = y + kPeHead + kPeRow * (float)i, mid = ry + kPeRow / 2;
        const bool sel = i == g_pe.row;
        const PanelRowInfo r = PanelRowOf(rows[i]);
        if (sel) FillRect(x, ry, kPeW, kPeRow, kLight);
        const u32 ink = sel ? kInk : kText;
        TextMid(r.name, x + 16, mid, ink, 16, rows[i] >= kRowReset ? kSemibold : kMedium);
        wchar_t v[32];
        if (r.hi > r.lo) {
            const float sx = x + kPeW - 206, t = (float)(r.now - r.lo) / (float)(r.hi - r.lo), at = t < 0 ? 0 : t > 1 ? 1 : t;
            FillRect(sx, mid - 2, 120, 4, sel ? kTrackLight : kTrack);
            FillRect(sx, mid - 2, 120 * at, 4, ink);
            FillRound(sx + 120 * at - 6, mid - 6, 12, 12, 6, ink);
            if (rows[i] == kRowTime && g_pe.panel == kPanelStart) wsprintfW(v, en ? L"%d s" : L"%d с", r.now);
            else wsprintfW(v, L"%d %%", r.now);
            TextRight(v, right, mid, ink, 16, kSemibold);
        } else if (rows[i] == kRowShow) {
            Switch(right - kSwitchW, mid - kSwitchH / 2, r.now != 0, 1.f, sel);
        } else if (rows[i] == kRowLook) {
            DrawIcon(kIconRight, right - 12, mid - 6, 12, ink);
            const wchar_t* look = PanelLookName();
            TextRight(look, right - 24, mid, ink, 16, kSemibold);
            DrawIcon(kIconLeft, right - 24 - TextWidth(look, 16, kSemibold) - 24, mid - 6, 12, ink);
        }
    }
    // what the mouse and the keys do, under the box (over it when there is no room)
    const wchar_t* first = g_padMode ? (en ? L"{LB} {RB} panel     {A} pick     {X} default     {B} done" : L"{LB} {RB} панель     {A} вибрати     {X} типове     {B} готово")
                                     : (en ? L"Drag a panel, its red corner sets the size." : L"Тягніть панель мишею, червоний кут змінює розмір.");
    const wchar_t* second = g_padMode ? L"" : (en ? L"Shift: no snapping. Q and E: another panel. Esc: done." : L"Shift: без прилипання. Q та E: інша панель. Esc: готово.");
    const float ny = y + h + 50 < 720 ? y + h : y - 50;
    FillRect(x, ny, kPeW, 50, Alpha(kTile, 0xF2));
    if (g_padMode) {
        DrawPadLineImpl(first, x + 16, ny + 15, kMuted, 14, kPeW - 24);
    } else {
        DrawFitted(first, x + 16, MidY(ny + 16, 14), kMuted, 14, kPeW - 32);
        DrawFitted(second, x + 16, MidY(ny + 35, 14), kMuted, 14, kPeW - 32);
    }
    SetOverlayFade(1.f, 0.f);
}
