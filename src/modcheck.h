// What a mod may hold, for an archive that is about to be installed and for a folder that is there: game data only.
// A list of allowed kinds (anything not on it is refused), paths that stay inside the mod's folder, and a look at the first
// bytes so that a program or an archive under a harmless name is caught too. The mod itself never runs anything from a mod
// folder; these rules keep other programs from arriving on the disk through it.
// No Windows headers and no C library: the host tests it (tests/test_modcheck.cpp).
#pragma once
#include <stddef.h>

namespace modcheck {

enum Verdict {
    kOk,
    kBadPath,    // leaves the folder, a device name, strange characters
    kBadKind,    // not a kind of file a mod may bring
    kBadContent  // looks like a program or an archive whatever it is called
};

inline char Lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

inline bool Equal(const char* a, int n, const char* b) {
    int i = 0;
    for (; i < n; ++i)
        if (!b[i] || Lower(a[i]) != b[i]) return false;
    return !b[i];
}

// One part of a path ("textures", "FONTWIDE.DDS").
inline bool GoodPart(const char* p, int n) {
    if (n <= 0 || n > 100) return false;
    if (p[n - 1] == '.' || p[n - 1] == ' ' || p[0] == ' ') return false;  // Windows drops them: two names for one file
    bool dots = true;
    for (int i = 0; i < n; ++i) {
        const unsigned char c = (unsigned char)p[i];
        if (c < 32 || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|' || c == '\\' || c == '/') return false;
        if (c != '.') dots = false;
    }
    if (dots) return false;  // "." and ".."
    int stem = 0;
    while (stem < n && p[stem] != '.') ++stem;
    while (stem > 0 && p[stem - 1] == ' ') --stem;
    static const char* const kDevices[] = {"con", "prn", "aux", "nul", "com0", "com1", "com2", "com3", "com4", "com5", "com6", "com7", "com8", "com9",
                                           "lpt0", "lpt1", "lpt2", "lpt3", "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9"};
    for (const char* d : kDevices)
        if (Equal(p, stem, d)) return false;
    return true;
}

// A relative path with '/' between its parts, as a zip holds it (a folder entry ends with '/').
inline bool GoodPath(const char* path, int n) {
    if (n <= 0 || n > 200) return false;
    if (path[n - 1] == '/') --n;
    int from = 0, parts = 0;
    for (int i = 0; i <= n; ++i) {
        if (i < n && path[i] != '/') continue;
        if (!GoodPart(path + from, i - from)) return false;  // also catches "/x" and "a//b"
        from = i + 1;
        if (++parts > 10) return false;
    }
    return true;
}

// By the file's name: the kinds the game, the text overlay and the mods page read.
inline bool AllowedKind(const char* path, int n) {
    int base = n;
    while (base > 0 && path[base - 1] != '/') --base;
    const char* name = path + base;
    const int len = n - base;
    if (Equal(name, len, "mod.ini")) return true;
    int dot = len - 1;
    while (dot >= 0 && name[dot] != '.') --dot;
    if (dot <= 0) return false;
    const char* ext = name + dot + 1;
    const int el = len - dot - 1;
    static const char* const kExt[] = {
        "dds", "png", "jpg", "jpeg", "bmp",                              // pictures
        "xpc", "xmd", "xam", "xca", "xnv", "dsb", "mes", "nod", "pkg",   // the game's own formats
        "xwb", "xsb", "xgs", "wav", "ogg", "wmv",                        // sound and video
        "json", "txt", "md", "dpquest"};                                            // texts and translations
    for (const char* e : kExt)
        if (Equal(ext, el, e)) return true;
    return false;
}

// The first bytes of the file.
inline bool LooksExecutable(const unsigned char* d, size_t n) {
    if (n >= 2 && d[0] == 'M' && d[1] == 'Z') return true;                                      // Windows programs and DLLs
    if (n >= 4 && d[0] == 0x7F && d[1] == 'E' && d[2] == 'L' && d[3] == 'F') return true;       // Linux programs
    if (n >= 2 && d[0] == '#' && d[1] == '!') return true;                                      // scripts
    if (n >= 4 && d[0] == 'P' && d[1] == 'K' && (d[2] == 3 || d[2] == 5 || d[2] == 7)) return true;  // an archive inside
    if (n >= 4 && d[0] == 'R' && d[1] == 'a' && d[2] == 'r' && d[3] == '!') return true;
    if (n >= 4 && d[0] == '7' && d[1] == 'z' && d[2] == 0xBC && d[3] == 0xAF) return true;
    if (n >= 4 && d[0] == 'M' && d[1] == 'S' && d[2] == 'C' && d[3] == 'F') return true;        // cabinet
    if (n >= 8 && d[0] == 0xD0 && d[1] == 0xCF && d[2] == 0x11 && d[3] == 0xE0) return true;    // installer packages
    return false;
}

// A file of an archive; `data` null = only its name is judged.
inline Verdict Judge(const char* path, int n, const unsigned char* data, size_t size) {
    if (!GoodPath(path, n)) return kBadPath;
    if (path[n - 1] == '/') return kOk;  // a folder
    if (!AllowedKind(path, n)) return kBadKind;
    if (data && LooksExecutable(data, size)) return kBadContent;
    return kOk;
}

// The archive's single top folder ("DP-HD-Textures/"), to be left out: its length with the '/', 0 when there is none.
// A folder the mod manager knows (text, textures, files, updata, quests, textfix) is part of the mod and stays.
inline int TopFolder(const char* first, int n) {
    int i = 0;
    while (i < n && first[i] != '/') ++i;
    if (i >= n) return 0;
    if (Equal(first, i, "text") || Equal(first, i, "textures") || Equal(first, i, "files") || Equal(first, i, "updata") || Equal(first, i, "quests") ||
        Equal(first, i, "textfix"))
        return 0;
    return i + 1;
}

// "owner/repository" as GitHub writes them.
inline bool GoodRepo(const char* s) {
    int slash = -1, n = 0;
    for (; s[n]; ++n) {
        const char c = s[n];
        if (c == '/') {
            if (slash >= 0) return false;
            slash = n;
        } else if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.')) {
            return false;
        }
    }
    if (n > 90 || slash <= 0 || slash >= n - 1) return false;
    return GoodPart(s, slash) && GoodPart(s + slash + 1, n - slash - 1);
}

// Is the release `tag` newer than the version a mod has? Two dotted numbers are compared as numbers; anything else counts as
// newer when it is not the same text. A leading 'v' does not count.
inline bool NewerTag(const char* tag, const char* have) {
    if (*tag == 'v' || *tag == 'V') ++tag;
    if (*have == 'v' || *have == 'V') ++have;
    if (!*tag) return false;
    if (!*have) return true;
    int same = 0;
    while (tag[same] && tag[same] == have[same]) ++same;
    if (!tag[same] && !have[same]) return false;
    auto numbers = [](const char* s) {
        for (; *s; ++s)
            if (!((*s >= '0' && *s <= '9') || *s == '.')) return false;
        return true;
    };
    if (!numbers(tag) || !numbers(have)) return true;
    while (*tag || *have) {
        long a = 0, b = 0;
        while (*tag >= '0' && *tag <= '9') a = a * 10 + (*tag++ - '0');
        while (*have >= '0' && *have <= '9') b = b * 10 + (*have++ - '0');
        if (a != b) return a > b;
        if (*tag == '.') ++tag;
        if (*have == '.') ++have;
    }
    return false;
}

}  // namespace modcheck
