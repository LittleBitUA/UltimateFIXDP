// Translations of the mod's own interface (UltimateFix\lang\<code>.json): a flat JSON object "English text": "translation".
// The lookup happens where the overlay draws, on the finished English string, so the texts in the code stay as they are.
// A text that was made with a format ("Default: %s") is matched against the template and its values are put into the
// translation by this code: a translator's string is never handed to wsprintf, so no file can crash the game or write past
// a buffer. No Windows headers and no C library: the host tests it (tests/test_l10n.cpp).
#pragma once
#include <stddef.h>

namespace l10n {

typedef unsigned short u16;
typedef wchar_t Ch;

constexpr int kMaxEntries = 3000;
constexpr int kMaxText = 4000;   // one key or value, in characters
constexpr int kHashSize = 8192;  // a power of two, more than twice the entries
constexpr int kMaxSpecs = 8;

struct Entry {
    const Ch* key;
    const Ch* value;
    unsigned hash;
    short literals;  // for a template: how many characters of the key are plain text; 0 = not a template
};

struct Table {
    Entry entries[kMaxEntries];
    short slots[kHashSize];  // entry index + 1, 0 = free
    int count;
    short templates[kMaxEntries];
    int templateCount;
    const Ch* name;  // "_name": the language as it calls itself; null when the file has none
};

inline int Length(const Ch* s) {
    int n = 0;
    while (s[n]) ++n;
    return n;
}

inline unsigned Hash(const Ch* s, int n) {
    unsigned h = 2166136261u;
    for (int i = 0; i < n; ++i) h = (h ^ (unsigned)s[i]) * 16777619u;
    return h;
}

// A printf conversion at s (s[0] == '%'): how many characters it takes, 0 = this '%' is plain text. The space flag is left
// out on purpose: "20 % darker" in a description is not a conversion. `kind` gets the conversion letter, '%' for "%%".
inline int SpecLength(const Ch* s, Ch* kind) {
    if (s[1] == L'%') {
        *kind = L'%';
        return 2;
    }
    int i = 1;
    while (s[i] == L'-' || s[i] == L'+' || s[i] == L'#' || s[i] == L'0') ++i;
    while (s[i] >= L'0' && s[i] <= L'9') ++i;
    if (s[i] == L'.') {
        ++i;
        while (s[i] >= L'0' && s[i] <= L'9') ++i;
    }
    if (s[i] == L'l' || s[i] == L'h') ++i;
    if (s[i] == L'l') ++i;
    const Ch c = s[i];
    if (c == L's' || c == L'S' || c == L'd' || c == L'i' || c == L'u' || c == L'x' || c == L'X' || c == L'c') {
        *kind = c;
        return i + 1;
    }
    return 0;
}

// The plain characters of a template, 0 when it has no conversion or too little text around it to be told apart.
inline int TemplateLiterals(const Ch* key) {
    int specs = 0, literals = 0;
    for (const Ch* p = key; *p;) {
        Ch kind = 0;
        const int n = *p == L'%' ? SpecLength(p, &kind) : 0;
        if (n && kind != L'%') ++specs;
        else if (*p != L' ') ++literals;
        p += n ? n : 1;
    }
    return specs && specs <= kMaxSpecs && literals >= 3 ? (literals > 30000 ? 30000 : literals) : 0;
}

inline const Entry* Find(const Table& t, const Ch* s, int n) {
    const unsigned h = Hash(s, n);
    for (unsigned i = h & (kHashSize - 1);; i = (i + 1) & (kHashSize - 1)) {
        if (!t.slots[i]) return nullptr;
        const Entry& e = t.entries[t.slots[i] - 1];
        if (e.hash != h) continue;
        int k = 0;
        while (k < n && e.key[k] == s[k]) ++k;
        if (k == n && !e.key[n]) return &e;
    }
}

inline void Add(Table& t, const Ch* key, const Ch* value) {
    const int n = Length(key);
    if (!n || !value[0] || t.count >= kMaxEntries || Find(t, key, n)) return;  // the first line wins
    Entry& e = t.entries[t.count];
    e.key = key;
    e.value = value;
    e.hash = Hash(key, n);
    e.literals = (short)TemplateLiterals(key);
    unsigned i = e.hash & (kHashSize - 1);
    while (t.slots[i]) i = (i + 1) & (kHashSize - 1);
    t.slots[i] = (short)(t.count + 1);
    if (e.literals) t.templates[t.templateCount++] = (short)t.count;
    ++t.count;
}

// ---- reading the file --------------------------------------------------------------------------------------

// One UTF-8 character; a broken byte becomes '?'.
inline unsigned Utf8Next(const char*& p, const char* end) {
    const unsigned char c = (unsigned char)*p++;
    if (c < 0x80) return c;
    int more = c >= 0xF0 && c < 0xF5 ? 3 : c >= 0xE0 ? (c < 0xF0 ? 2 : -1) : c >= 0xC2 && c < 0xE0 ? 1 : -1;
    if (more < 0) return '?';
    unsigned v = c & (0x3F >> more);
    while (more--) {
        if (p >= end || ((unsigned char)*p & 0xC0) != 0x80) return '?';
        v = (v << 6) | ((unsigned char)*p++ & 0x3F);
    }
    return v;
}

inline bool Put(Ch*& out, const Ch* limit, unsigned c) {
    if (c >= 0x10000 && sizeof(Ch) == 2) {  // a surrogate pair
        if (out + 2 > limit) return false;
        c -= 0x10000;
        *out++ = (Ch)(0xD800 + (c >> 10));
        *out++ = (Ch)(0xDC00 + (c & 0x3FF));
        return true;
    }
    if (out + 1 > limit) return false;
    *out++ = (Ch)c;
    return true;
}

// A JSON string at p (p at the opening quote), written to the pool. Null = broken, too long or the pool is full.
inline const Ch* ReadString(const char*& p, const char* end, Ch*& pool, const Ch* poolEnd) {
    if (p >= end || *p != '"') return nullptr;
    ++p;
    Ch* start = pool;
    const Ch* limit = pool + kMaxText < poolEnd - 1 ? pool + kMaxText : poolEnd - 1;
    while (p < end && *p != '"') {
        unsigned c;
        if (*p == '\\') {
            if (++p >= end) return nullptr;
            const char e = *p++;
            if (e == 'n') c = '\n';
            else if (e == 't') c = ' ';
            else if (e == 'r' || e == 'b' || e == 'f') continue;
            else if (e == 'u') {
                c = 0;
                for (int i = 0; i < 4; ++i, ++p) {
                    if (p >= end) return nullptr;
                    const char h = *p;
                    const int d = h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : h >= 'A' && h <= 'F' ? h - 'A' + 10 : -1;
                    if (d < 0) return nullptr;
                    c = c * 16 + (unsigned)d;
                }
            } else c = (unsigned char)e;  // \" \\ \/
        } else {
            c = Utf8Next(p, end);
        }
        if (c == 0) continue;
        if (!Put(pool, limit, c)) return nullptr;
    }
    if (p >= end) return nullptr;
    ++p;
    *pool++ = 0;
    return start;
}

inline void SkipSpace(const char*& p, const char* end) {
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
}

// Reads a whole file into the table (which must be zeroed) and the pool. Returns 0 when all of it was read, else the line
// of the first thing that is not understood (what was read before it stays in the table).
inline int Parse(Table& t, const char* data, size_t size, Ch* pool, size_t poolChars) {
    const char* p = data;
    const char* end = data + size;
    const Ch* poolEnd = pool + poolChars;
    if (size >= 3 && (unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) p += 3;
    SkipSpace(p, end);
    bool ok = p < end && *p == '{';
    if (ok) ++p;
    while (ok) {
        SkipSpace(p, end);
        if (p < end && *p == '}') return 0;
        const Ch* key = ReadString(p, end, pool, poolEnd);
        SkipSpace(p, end);
        if (!key || p >= end || *p != ':') break;
        ++p;
        SkipSpace(p, end);
        const Ch* value = ReadString(p, end, pool, poolEnd);
        if (!value) break;
        if (key[0] == L'_') {
            if (key[1] == L'n' && key[2] == L'a' && key[3] == L'm' && key[4] == L'e' && !key[5]) t.name = value;
        } else {
            Add(t, key, value);
        }
        SkipSpace(p, end);
        if (p < end && *p == ',') ++p;
        else if (p >= end || *p != '}') break;
    }
    int line = 1;
    for (const char* q = data; q < p && q < end; ++q)
        if (*q == '\n') ++line;
    return line;
}

// ---- translating -------------------------------------------------------------------------------------------

struct Span {
    const Ch* at;
    int n;
};

inline bool NumberChar(Ch c, Ch kind) {
    if (c >= L'0' && c <= L'9') return true;
    if (kind == L'x' || kind == L'X') return (c >= L'a' && c <= L'f') || (c >= L'A' && c <= L'F');
    return c == L'-' || c == L'+';
}

// Does `text` (n characters) read as the template `key`? The values go to `spans`.
inline bool Match(const Ch* key, const Ch* text, const Ch* textEnd, Span* spans, int specAt, int& steps) {
    if (++steps > 2000) return false;  // a bound on the backtracking
    while (*key) {
        Ch kind = 0;
        const int len = *key == L'%' ? SpecLength(key, &kind) : 0;
        if (!len || kind == L'%') {
            if (text >= textEnd || *text != *key) return false;
            ++text;
            key += len ? len : 1;
            continue;
        }
        if (specAt >= kMaxSpecs) return false;
        key += len;
        if (kind == L'c') {
            if (text >= textEnd) return false;
            spans[specAt++] = {text, 1};
            ++text;
            continue;
        }
        if (kind != L's' && kind != L'S') {
            const Ch* q = text;
            while (q < textEnd && NumberChar(*q, kind)) ++q;
            // "%d.%02d": the dot is plain text, so the greedy digits stop where they should
            if (q == text) return false;
            spans[specAt++] = {text, (int)(q - text)};
            text = q;
            continue;
        }
        for (const Ch* q = text; q <= textEnd; ++q) {  // a string: the shortest that lets the rest match
            spans[specAt] = {text, (int)(q - text)};
            if (Match(key, q, textEnd, spans, specAt + 1, steps)) return true;
            if (q < textEnd && *q == 0x00B7) break;  // a value never runs over the dot that joins the parts of a line
        }
        return false;
    }
    return text == textEnd;
}

struct Out {
    Ch* at;
    Ch* end;  // one before the end of the buffer: room for the terminator
    void Add(const Ch* s, int n) {
        for (int i = 0; i < n && at < end; ++i) *at++ = s[i];
    }
};

// One piece without separators: exact, else by a template. False = not known.
inline bool Piece(const Table& t, const Ch* s, int n, Out& out) {
    if (n <= 0 || n > kMaxText) return false;
    if (const Entry* e = Find(t, s, n)) {
        out.Add(e->value, Length(e->value));
        return true;
    }
    if (n > 400) return false;  // templates are short lines; long descriptions are exact
    const Entry* best = nullptr;
    Span spans[kMaxSpecs], bestSpans[kMaxSpecs];
    for (int i = 0; i < t.templateCount; ++i) {
        const Entry& e = t.entries[t.templates[i]];
        if (best && e.literals <= best->literals) continue;
        int steps = 0;
        if (!Match(e.key, s, s + n, spans, 0, steps)) continue;
        best = &e;
        for (int k = 0; k < kMaxSpecs; ++k) bestSpans[k] = spans[k];
    }
    if (!best) return false;
    int value = 0, values = 0;
    for (const Ch* p = best->key; *p;) {
        Ch kind = 0;
        const int len = *p == L'%' ? SpecLength(p, &kind) : 0;
        if (len && kind != L'%') ++values;
        p += len ? len : 1;
    }
    for (const Ch* p = best->value; *p;) {
        Ch kind = 0;
        const int len = *p == L'%' ? SpecLength(p, &kind) : 0;
        if (!len) {
            out.Add(p, 1);
            ++p;
            continue;
        }
        p += len;
        if (kind == L'%') {
            const Ch percent = L'%';
            out.Add(&percent, 1);
        } else if (value < values) {  // a conversion more than the English has stays empty
            const Span& v = bestSpans[value++];
            const Entry* known = Find(t, v.at, v.n);  // "Off", "now": values that are words of their own
            if (known) out.Add(known->value, Length(known->value));
            else out.Add(v.at, v.n);
        }
    }
    return true;
}

// The translation of `s` into out[cap]. A line made of parts joined with "  ·  " (or five spaces, the key hints) is
// translated part by part. False = nothing of it is known, and `out` is then not to be used.
inline bool Translate(const Table& t, const Ch* s, Ch* outBuffer, int cap) {
    if (cap < 2 || !t.count) return false;
    const int n = Length(s);
    Out out = {outBuffer, outBuffer + cap - 1};
    if (Piece(t, s, n, out)) {
        *out.at = 0;
        return true;
    }
    out.at = outBuffer;
    bool any = false;
    int from = 0, i = 0;
    auto flush = [&](int to) {
        if (to <= from) return;
        if (Piece(t, s + from, to - from, out)) any = true;
        else out.Add(s + from, to - from);
    };
    while (i < n) {
        int sep = 0;
        if (s[i] == L' ' && i + 4 < n && s[i + 1] == L' ' && s[i + 2] == 0x00B7 && s[i + 3] == L' ' && s[i + 4] == L' ') sep = 5;
        else if (s[i] == L' ' && i + 4 < n && s[i + 1] == L' ' && s[i + 2] == L' ' && s[i + 3] == L' ' && s[i + 4] == L' ') sep = 5;
        if (!sep) {
            ++i;
            continue;
        }
        flush(i);
        out.Add(s + i, sep);
        i += sep;
        from = i;
    }
    if (!from) return false;  // no separator: the whole line was already tried
    flush(n);
    *out.at = 0;
    return any;
}

// Scripts written without spaces between words: a line may break between any two of their characters, but not before
// closing punctuation. For the wrap of the overlay.
inline bool CjkChar(unsigned c) {
    return (c >= 0x2E80 && c <= 0x9FFF) || (c >= 0xAC00 && c <= 0xD7AF) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFF00 && c <= 0xFF60);
}
inline bool CjkClosing(unsigned c) {
    return c == 0x3001 || c == 0x3002 || c == 0xFF0C || c == 0xFF0E || c == 0x300D || c == 0x300F || c == 0xFF09 || c == 0xFF01 ||
           c == 0xFF1F || c == 0xFF1A || c == 0xFF1B || c == 0x30FC;
}
inline bool CanBreakBetween(unsigned before, unsigned after) { return (CjkChar(before) || CjkChar(after)) && !CjkClosing(after); }

}  // namespace l10n
