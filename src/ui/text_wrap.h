// Cutting and wrapping of the interface's texts, over TextFit, TextWidthRaw and DrawTextRaw. Included by overlay.cpp and by the
// Mac preview of the menu (tools/menu_preview), which draws with other primitives.

// Moved here from menu.cpp so the mods page wraps its descriptions the same way; `weight` lets a heading wrap too.
float DrawFitted(const wchar_t* text, float x, float y, u32 color, int px, float maxW, int weight) {
    text = Loc(text);
    int len = lstrlenW(text);
    int n = TextFit(text, len, maxW, px, weight);
    if (n >= len && len < 256) return DrawTextRaw(text, x, y, color, px, weight);
    n = TextFit(text, len, maxW - TextWidthRaw(L"…", px, weight), px, weight);
    if (n > 250) n = 250;
    while (n > 0 && text[n - 1] == L' ') --n;
    wchar_t cut[256];
    for (int i = 0; i < n; ++i) cut[i] = text[i];
    cut[n] = L'…';
    cut[n + 1] = 0;
    return DrawTextRaw(cut, x, y, color, px, weight);
}

int DrawLinesEx(const wchar_t* text, float x, float y, u32 color, int px, float lineH, float maxW, int skip, int maxLines, bool draw,
                const wchar_t* tail, u32 tailColor, int weight) {
    int lines = 0;  // laid out so far, the skipped ones included: the wrap of a scrolled text must not depend on the scroll
    const int last = skip + maxLines;
    const wchar_t* p = Loc(text);
    if (tail) tail = Loc(tail);
    for (;;) {
        const wchar_t* end = p;
        while (*end && *end != L'\n') ++end;
        do {
            int len = (int)(end - p);
            int n = TextFit(p, len > 250 ? 250 : len, maxW, px, weight);
            if (n < len) {
                int b = n;
                while (b > 0 && p[b] != L' ' && !l10n::CanBreakBetween(p[b - 1], p[b])) --b;
                if (b > 0) n = b;
                else if (n == 0) n = 1;  // one word wider than the line: cut it
            }
            const wchar_t* next = p + n;
            while (next < end && *next == L' ') ++next;
            bool more = next < end || *end != 0;
            const float ly = y + lineH * (float)(lines - skip);
            if (lines == last - 1 && lines >= skip && more) {  // the last line there is room for, and text is left: end it with "…" (and the tail)
                if (draw) {
                    const float tailW = tail ? TextWidthRaw(tail, px, weight) : 0.f;
                    int m = TextFit(p, len > 250 ? 250 : len, maxW - TextWidthRaw(L"…", px, weight) - tailW, px, weight);
                    if (m < len) {  // cut inside the paragraph: end at a word break
                        int b = m;
                        while (b > 0 && p[b] != L' ' && !l10n::CanBreakBetween(p[b - 1], p[b])) --b;
                        if (b > 0) m = b;
                    }
                    while (m > 0 && p[m - 1] == L' ') --m;
                    wchar_t line[256];
                    for (int i = 0; i < m; ++i) line[i] = p[i];
                    line[m] = L'…';
                    line[m + 1] = 0;
                    const float w = DrawTextRaw(line, x, ly, color, px, weight);
                    if (tail) DrawTextRaw(tail, x + w, ly, tailColor, px, weight);
                }
                return maxLines;
            }
            if (draw && n > 0 && lines >= skip) {
                wchar_t line[256];
                for (int i = 0; i < n; ++i) line[i] = p[i];
                line[n] = 0;
                DrawTextRaw(line, x, ly, color, px, weight);
            }
            ++lines;
            p = next;
        } while (p < end);
        if (*end == 0) break;
        p = end + 1;
    }
    return lines > skip ? lines - skip : 0;
}

int DrawLines(const wchar_t* text, float x, float y, u32 color, int px, float lineH, float maxW, int maxLines, bool draw, int weight) {
    return DrawLinesEx(text, x, y, color, px, lineH, maxW, 0, maxLines, draw, nullptr, 0, weight);
}
