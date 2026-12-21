// Mod manager: UltimateFix\mods\<folder>\ holds one mod each.
//
//   mod.ini      optional, UTF-8: Name=, Author=, Version=, Description= (any [section], first value wins); the same text may be
//                mod.txt or info.txt instead, with Назва / Автор / Версія / Опис as keys too and ':' in place of '='; \n in the
//                description is a line break
//   description.txt  optional (or опис.txt), any encoding Notepad saves: its whole text is the description, lines kept
//   cover.png    optional, the picture of the mod on the F10 page (350x350 recommended; or cover.jpg, preview.png,
//                preview.jpg, image.png; the first one there is used)
//   text\        a translation or text fix: mes_all.json and glyphmap.json of the SWERY Localization Tool, *.txt corrections
//                (the text overlay reads them, text_overlay.cpp)
//   textures\    replacement textures, <hash>.dds or <hash>.png (texture_override.cpp)
//   anything else game files by name, right in the mod folder (or in files\ or UPDATA\...): FONTWIDE.XPC, MES_ALL.MES,
//                a texture of an XPC as FONTWIDE.DDS, or a full game path (game_files.cpp)
//
// UltimateFix\mods\mods.txt (UTF-8, written by the F10 page) keeps the order and which mods are on: one line per mod, "+folder"
// on, "-folder" off, the first line wins over the ones below it. A folder not listed there yet is added at the end, switched on.
// Everything is read once at start: the text and the textures are loaded then, so a change in the menu needs a restart (the page
// says so). Without a mods folder nothing changes: the old places (UltimateFix\text\, the texture pack folders) work as before
// and come after the mods.
#include "../base.h"
#include "../modcheck.h"

namespace ufx {

namespace {
// The pictures of a mod for the F10 page, in the order they are looked for, and the files with a long description.
const wchar_t* const kCovers[] = {L"cover.png", L"cover.jpg", L"preview.png", L"preview.jpg", L"image.png"};
const wchar_t* const kDescriptionFiles[] = {L"description.txt", L"опис.txt"};
}  // namespace

// The files of a mod folder that describe it and are never game files (readme.txt too: mods often bring one). The cover is
// one of them: game_files.cpp would otherwise take cover.png for the picture inside a COVER.XPC and log it as unknown.
bool IsModDescription(const wchar_t* name) {
    if (lstrcmpiW(name, L"mod.ini") == 0 || lstrcmpiW(name, L"mod.txt") == 0 || lstrcmpiW(name, L"info.txt") == 0 ||
        lstrcmpiW(name, L"readme.txt") == 0 || lstrcmpiW(name, L"ufx_release.txt") == 0)
        return true;
    for (const wchar_t* cover : kCovers)
        if (lstrcmpiW(name, cover) == 0) return true;
    for (const wchar_t* file : kDescriptionFiles)
        if (lstrcmpiW(name, file) == 0) return true;
    return false;
}

namespace {

ModInfo g_mods[kMaxMods];
int g_count = 0;
int g_textMod = -1;            // the mod whose text folder the overlay reads, -1 = UltimateFix\text\ as before
int g_liveLoaded = -1;         // [Graphics] LiveTextures as this run started with it
wchar_t g_loadedOrder[1200];   // what this run started with ("+a|-b|..."), to tell whether a restart is needed
bool g_scanned = false;

void ModsDir(wchar_t* out) {  // with a trailing backslash
    lstrcpyW(out, g_paths.dataDir);
    lstrcatW(out, L"mods\\");
}

// A whole small file in memory, zero-terminated; null when it is missing or above `cap` bytes.
char* ReadSmall(const wchar_t* path, DWORD cap, DWORD* size) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return nullptr;
    DWORD high = 0, low = GetFileSize(f, &high), got = 0;
    char* data = nullptr;
    if (!high && low <= cap) data = (char*)VirtualAlloc(nullptr, low + 1, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (data && (!ReadFile(f, data, low, &got, nullptr) || got != low)) {
        VirtualFree(data, 0, MEM_RELEASE);
        data = nullptr;
    }
    CloseHandle(f);
    if (data) data[low] = 0;
    *size = low;
    return data;
}

// A text longer than `capacity` is cut at a whole character: MultiByteToWideChar converts nothing at all when the buffer is too
// small, and a long description used to come out empty.
void Utf8ToWide(const char* from, int length, wchar_t* to, int capacity) {
    int need = length > 0 ? MultiByteToWideChar(CP_UTF8, 0, from, length, nullptr, 0) : 0;
    while (need > capacity - 1 && length > 0) {
        length -= need - (capacity - 1);  // every UTF-16 unit takes at least one byte, so this never cuts too little twice
        while (length > 0 && ((u8)from[length] & 0xC0) == 0x80) --length;  // not inside a character
        need = length > 0 ? MultiByteToWideChar(CP_UTF8, 0, from, length, nullptr, 0) : 0;
    }
    int n = need > 0 ? MultiByteToWideChar(CP_UTF8, 0, from, length, to, capacity - 1) : 0;
    if (n < 0) n = 0;
    to[n] = 0;
}

// The description as the page draws it: the two characters \n of a one-line value become a line break, '\r' is dropped and
// the text is trimmed.
void TidyDescription(wchar_t* d) {
    int w = 0;
    for (int r = 0; d[r]; ++r) {
        if (d[r] == L'\\' && d[r + 1] == L'n') {
            d[w++] = L'\n';
            ++r;
        } else if (d[r] != L'\r') {
            d[w++] = d[r] == L'\t' ? L' ' : d[r];
        }
    }
    while (w > 0 && (d[w - 1] == L' ' || d[w - 1] == L'\n')) --w;
    d[w] = 0;
    int lead = 0;
    while (d[lead] == L' ' || d[lead] == L'\n') ++lead;
    if (lead)
        for (int i = 0; i <= w - lead; ++i) d[i] = d[i + lead];
}

// A description file as UTF-8, whatever Notepad saved it as: UTF-16 (with its mark) or the ANSI code page (Windows-1251 on a
// Ukrainian system) are converted, UTF-8 is kept. Returns the buffer to use (the same one or a new one; `data` is freed then).
char* AsUtf8(char* data, DWORD size, const char** encoding) {
    *encoding = "UTF-8";
    const u8* b = (const u8*)data;
    wchar_t* wide = nullptr;
    int chars = 0;
    if (size >= 2 && b[0] == 0xFF && b[1] == 0xFE) {
        *encoding = "UTF-16";
        wide = (wchar_t*)(data + 2);
        chars = (int)(size - 2) / 2;
    } else if (size && !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, data, (int)size, nullptr, 0)) {
        *encoding = "ANSI";
        chars = MultiByteToWideChar(CP_ACP, 0, data, (int)size, nullptr, 0);
        wide = chars > 0 ? (wchar_t*)VirtualAlloc(nullptr, (chars + 1) * 2, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE) : nullptr;
        if (wide) MultiByteToWideChar(CP_ACP, 0, data, (int)size, wide, chars);
    } else {
        return data;
    }
    char* out = nullptr;
    const int bytes = wide && chars > 0 ? WideCharToMultiByte(CP_UTF8, 0, wide, chars, nullptr, 0, nullptr, nullptr) : 0;
    if (bytes > 0) out = (char*)VirtualAlloc(nullptr, bytes + 1, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (out) {
        WideCharToMultiByte(CP_UTF8, 0, wide, chars, out, bytes, nullptr, nullptr);
        out[bytes] = 0;
    }
    if (wide && (char*)wide != data + 2) VirtualFree(wide, 0, MEM_RELEASE);
    VirtualFree(data, 0, MEM_RELEASE);
    return out;
}

bool SameText(const wchar_t* a, const wchar_t* b) { return lstrcmpiW(a, b) == 0; }

// Byte by byte, ASCII letters in any case: a Ukrainian key in UTF-8 has to match as written (Назва, not НАЗВА).
bool SameKey(const char* a, const char* b, int n) {
    for (int i = 0; i < n; ++i) {
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'Z') x = (char)(x + 32);
        if (y >= 'A' && y <= 'Z') y = (char)(y + 32);
        if (x != y) return false;
    }
    return true;
}

// The value of `key` in a UTF-8 ini text ("Key = value" or "Key: value"), trimmed; false when the key is not there.
bool IniValue(const char* text, const char* key, wchar_t* out, int capacity) {
    const int keyLen = lstrlenA(key);
    const char* p = text;
    if ((u8)p[0] == 0xEF && (u8)p[1] == 0xBB && (u8)p[2] == 0xBF) p += 3;  // the UTF-8 mark some editors write
    while (*p) {
        const char* line = p;
        while (*p && *p != '\n') ++p;
        const char* end = p;
        if (*p) ++p;
        while (line < end && (*line == ' ' || *line == '\t')) ++line;
        if (end - line <= keyLen || !SameKey(line, key, keyLen)) continue;
        const char* v = line + keyLen;
        while (v < end && (*v == ' ' || *v == '\t')) ++v;
        if (v >= end || (*v != '=' && *v != ':')) continue;
        ++v;
        while (v < end && (*v == ' ' || *v == '\t')) ++v;
        while (end > v && (end[-1] == '\r' || end[-1] == ' ' || end[-1] == '\t')) --end;
        Utf8ToWide(v, (int)(end - v), out, capacity);
        return true;
    }
    return false;
}

bool Exists(const wchar_t* path) { return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES; }

int CountFiles(const wchar_t* dir, const wchar_t* mask) {
    wchar_t pattern[MAX_PATH + 16];
    lstrcpyW(pattern, dir);
    lstrcatW(pattern, mask);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int n = 0;
    do
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) ++n;
    while (FindNextFileW(h, &fd));
    FindClose(h);
    return n;
}

// The parts of a mod folder that are not game files: its description and the folders of the overlays.
bool NotAGameFile(const wchar_t* name, bool folder) {
    return folder ? (SameText(name, L"text") || SameText(name, L"textures") || SameText(name, L"quests") || SameText(name, L"textfix")) : IsModDescription(name);
}

// The value of the first key that is there: the English one or its Ukrainian twin.
bool Value(const char* text, const char* key, const char* ukKey, wchar_t* out, int capacity) {
    return IniValue(text, key, out, capacity) || IniValue(text, ukKey, out, capacity);
}

int CountTree(const wchar_t* dir, int depth) {
    wchar_t pattern[MAX_PATH + 16];
    if (lstrlenW(dir) + 2 >= MAX_PATH) return 0;
    lstrcpyW(pattern, dir);
    lstrcatW(pattern, L"*");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int n = 0;
    do {
        if (fd.cFileName[0] == L'.') continue;
        if (depth == 0 && NotAGameFile(fd.cFileName, (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)) continue;
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            ++n;
        } else if (depth < 8 && lstrlenW(dir) + lstrlenW(fd.cFileName) + 2 < MAX_PATH) {
            wchar_t sub[MAX_PATH + 16];
            lstrcpyW(sub, dir);
            lstrcatW(sub, fd.cFileName);
            lstrcatW(sub, L"\\");
            n += CountTree(sub, depth + 1);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return n;
}

// Files that are no game data. Nothing of the mod would run them; the page says they are there.
int CountForeign(const wchar_t* dir, int depth, const wchar_t* modFolder) {
    wchar_t pattern[MAX_PATH + 4];
    if (lstrlenW(dir) + 2 >= MAX_PATH) return 0;
    lstrcpyW(pattern, dir);
    lstrcatW(pattern, L"*");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int n = 0;
    do {
        if (fd.cFileName[0] == L'.' && (!fd.cFileName[1] || (fd.cFileName[1] == L'.' && !fd.cFileName[2]))) continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (depth < 8 && !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && lstrlenW(dir) + lstrlenW(fd.cFileName) + 2 < MAX_PATH) {
                wchar_t sub[MAX_PATH];
                lstrcpyW(sub, dir);
                lstrcatW(sub, fd.cFileName);
                lstrcatW(sub, L"\\");
                n += CountForeign(sub, depth + 1, modFolder);
            }
            continue;
        }
        char name[320];
        const int len = WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, name, sizeof name, nullptr, nullptr) - 1;
        if (len > 0 && !modcheck::AllowedKind(name, len)) {
            if (n == 0) Log("mods: %S holds a file that is no game data and is not used: %S", modFolder, fd.cFileName);
            ++n;
        }
    } while (FindNextFileW(h, &fd) && n < 999);
    FindClose(h);
    return n;
}

void Describe(ModInfo& m) {
    wchar_t base[MAX_PATH], path[MAX_PATH + 16];
    ModsDir(base);
    lstrcatW(base, m.folder);
    lstrcatW(base, L"\\");
    lstrcpyW(m.name, m.folder);
    m.foreign = CountForeign(base, 0, m.folder);
    m.author[0] = m.version[0] = m.description[0] = m.cover[0] = m.github[0] = 0;
    m.descriptionUk[0] = m.descriptionEn[0] = 0;
    static const wchar_t* const kDescriptions[] = {L"mod.ini", L"mod.txt", L"info.txt"};  // the first one there is read
    for (const wchar_t* file : kDescriptions) {
        lstrcpyW(path, base);
        lstrcatW(path, file);
        DWORD size = 0;
        char* ini = ReadSmall(path, 64 * 1024, &size);
        if (!ini) continue;
        const char* encoding;
        ini = AsUtf8(ini, size, &encoding);
        if (!ini) continue;
        wchar_t v[64];
        if (Value(ini, "Name", "Назва", v, 64) && v[0]) lstrcpynW(m.name, v, 64);
        if (Value(ini, "Author", "Автор", v, 48)) lstrcpynW(m.author, v, 48);
        if (Value(ini, "Version", "Версія", v, 24)) lstrcpynW(m.version, v, 24);
        if (Value(ini, "Description", "Опис", m.description, 1024)) TidyDescription(m.description);
        if (IniValue(ini, "Description_uk", m.descriptionUk, 1024)) TidyDescription(m.descriptionUk);
        if (IniValue(ini, "Description_en", m.descriptionEn, 1024)) TidyDescription(m.descriptionEn);
        if (IniValue(ini, "GitHub", m.github, 96) && m.github[0]) Log("mods: this mod takes its updates from GitHub %S", m.github);
        VirtualFree(ini, 0, MEM_RELEASE);
        char a[160], f[64], d[160];
        WideCharToMultiByte(CP_UTF8, 0, m.name, -1, a, sizeof a, nullptr, nullptr);
        WideCharToMultiByte(CP_UTF8, 0, file, -1, f, sizeof f, nullptr, nullptr);
        WideCharToMultiByte(CP_UTF8, 0, m.folder, -1, d, sizeof d, nullptr, nullptr);
        Log("mods: %s\\%s (%s): name \"%s\"%s%s%s", d, f, encoding, a,
            m.author[0] ? ", author set" : ", no author", m.version[0] ? ", version set" : ", no version",
            m.description[0] ? ", description set" : ", no description");
        break;
    }
    // A description file holds a text too long for one line of mod.txt: when there is one, it wins.
    char folderUtf8[200];
    WideCharToMultiByte(CP_UTF8, 0, m.folder, -1, folderUtf8, sizeof folderUtf8, nullptr, nullptr);
    for (const wchar_t* file : kDescriptionFiles) {
        lstrcpyW(path, base);
        lstrcatW(path, file);
        DWORD size = 0;
        char* text = ReadSmall(path, 64 * 1024, &size);
        if (!text) continue;
        const char* encoding;
        text = AsUtf8(text, size, &encoding);
        if (!text) continue;
        const char* p = text;
        if ((u8)p[0] == 0xEF && (u8)p[1] == 0xBB && (u8)p[2] == 0xBF) p += 3;
        Utf8ToWide(p, lstrlenA(p), m.description, 1024);
        VirtualFree(text, 0, MEM_RELEASE);
        TidyDescription(m.description);
        char f[64];
        WideCharToMultiByte(CP_UTF8, 0, file, -1, f, sizeof f, nullptr, nullptr);
        Log("mods: %s\\%s (%s): description of %d characters", folderUtf8, f, encoding, lstrlenW(m.description));
        break;
    }
    for (const wchar_t* file : kCovers) {
        if (lstrlenW(base) + lstrlenW(file) >= MAX_PATH) break;
        lstrcpyW(path, base);
        lstrcatW(path, file);
        if (!Exists(path)) continue;
        lstrcpyW(m.cover, path);
        char f[64];
        WideCharToMultiByte(CP_UTF8, 0, file, -1, f, sizeof f, nullptr, nullptr);
        Log("mods: %s: cover %s found", folderUtf8, f);
        break;
    }
    lstrcpyW(path, base);
    lstrcatW(path, L"text\\");
    m.textJson = false;
    m.textFiles = 0;
    if (Exists(path)) {
        wchar_t json[MAX_PATH + 32];
        lstrcpyW(json, path);
        lstrcatW(json, L"mes_all.json");
        m.textJson = Exists(json);
        m.textFiles = CountFiles(path, L"*.txt");
    }
    lstrcpyW(path, base);
    lstrcatW(path, L"textures\\");
    m.textures = Exists(path) ? CountFiles(path, L"*.dds") + CountFiles(path, L"*.png") : 0;
    m.files = CountTree(base, 0);  // game files lie right in the mod folder (or in files\\, the same)
}

int FindMod(const wchar_t* folder) {
    for (int i = 0; i < g_count; ++i)
        if (SameText(g_mods[i].folder, folder)) return i;
    return -1;
}

void OrderString(wchar_t* out, int capacity) {
    out[0] = 0;
    for (int i = 0; i < g_count; ++i) {
        if (lstrlenW(out) + lstrlenW(g_mods[i].folder) + 3 >= capacity) break;
        lstrcatW(out, g_mods[i].enabled ? L"+" : L"-");
        lstrcatW(out, g_mods[i].folder);
        lstrcatW(out, L"|");
    }
}

void Save() {
    wchar_t path[MAX_PATH + 16];
    ModsDir(path);
    CreateDirectoryW(path, nullptr);
    lstrcatW(path, L"mods.txt");
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        Log("mods: UltimateFix\\mods\\mods.txt could not be written: the order and the switches are not kept");
        return;
    }
    static const char head[] = "# UltimateFIXDP mods: one per line, + on, - off; a mod higher up wins over the ones below it.\r\n";
    DWORD w;
    WriteFile(f, head, sizeof(head) - 1, &w, nullptr);
    for (int i = 0; i < g_count; ++i) {
        char line[300];
        line[0] = g_mods[i].enabled ? '+' : '-';
        int n = WideCharToMultiByte(CP_UTF8, 0, g_mods[i].folder, -1, line + 1, (int)sizeof(line) - 4, nullptr, nullptr);
        if (n <= 0) continue;
        line[n] = '\r';  // n counts the terminating zero, and the text starts one byte in: the zero's place is line[n]
        line[n + 1] = '\n';
        WriteFile(f, line, (DWORD)(n + 2), &w, nullptr);
    }
    CloseHandle(f);
}

// The order and the switches from mods.txt: listed mods go first in that order, the rest keep the order they were found in.
void ApplySaved() {
    wchar_t path[MAX_PATH + 16];
    ModsDir(path);
    lstrcatW(path, L"mods.txt");
    DWORD size = 0;
    char* text = ReadSmall(path, 256 * 1024, &size);
    if (!text) return;
    int next = 0;  // where the next listed mod goes
    const char* p = text;
    if ((u8)p[0] == 0xEF && (u8)p[1] == 0xBB && (u8)p[2] == 0xBF) p += 3;
    while (*p) {
        const char* line = p;
        while (*p && *p != '\n') ++p;
        const char* end = p;
        if (*p) ++p;
        while (end > line && (end[-1] == '\r' || end[-1] == ' ' || end[-1] == '\t')) --end;
        if (end - line < 2 || (*line != '+' && *line != '-')) continue;
        wchar_t folder[64];
        Utf8ToWide(line + 1, (int)(end - line - 1), folder, 64);
        const int i = FindMod(folder);
        if (i < next) continue;  // not found (gone), or listed twice
        ModInfo m = g_mods[i];
        m.enabled = *line == '+';
        for (int k = i; k > next; --k) g_mods[k] = g_mods[k - 1];
        g_mods[next++] = m;
    }
    VirtualFree(text, 0, MEM_RELEASE);
}

}  // namespace

void ScanMods() {
    if (g_scanned) return;
    g_scanned = true;
    wchar_t dir[MAX_PATH + 16];
    ModsDir(dir);
    CreateDirectoryW(dir, nullptr);  // so the player finds where mods go
    lstrcatW(dir, L"*");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(dir, &fd);
    bool tooMany = false, tooLong = false;
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
            if (lstrlenW(fd.cFileName) >= 64) { tooLong = true; continue; }
            if (g_count >= kMaxMods) { tooMany = true; continue; }
            ModInfo& m = g_mods[g_count++];
            lstrcpyW(m.folder, fd.cFileName);
            m.enabled = true;
            Describe(m);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    // a stable start before mods.txt reorders: alphabetical, like Explorer shows them
    for (int i = 1; i < g_count; ++i)
        for (int k = i; k > 0 && lstrcmpiW(g_mods[k - 1].folder, g_mods[k].folder) > 0; --k) {
            ModInfo t = g_mods[k];
            g_mods[k] = g_mods[k - 1];
            g_mods[k - 1] = t;
        }
    ApplySaved();
    if (g_count) Save();  // new folders get their line, gone ones lose it
    OrderString(g_loadedOrder, (int)(sizeof(g_loadedOrder) / sizeof(wchar_t)));
    g_liveLoaded = g_cfg.liveTextures;
    g_textMod = -1;
    int texts = 0;
    for (int i = 0; i < g_count; ++i) {
        const ModInfo& m = g_mods[i];
        if (!m.enabled || !(m.textJson || m.textFiles)) continue;
        if (g_textMod < 0) g_textMod = i;
        ++texts;
    }
    int on = 0;
    for (int i = 0; i < g_count; ++i) on += g_mods[i].enabled ? 1 : 0;
    Log("mods: %d found in UltimateFix\\mods, %d on%s", g_count, on, tooMany ? " (only the first 32 are used)" : "");
    for (int i = 0; i < g_count; ++i) {
        const ModInfo& m = g_mods[i];
        // %S would go through the ANSI code page: the log is UTF-8, so the name and version are converted here
        char name[200], version[64];
        WideCharToMultiByte(CP_UTF8, 0, m.name, -1, name, sizeof name, nullptr, nullptr);
        WideCharToMultiByte(CP_UTF8, 0, m.version, -1, version, sizeof version, nullptr, nullptr);
        Log("mods:   %d. %s %s%s%s: text %s, %d texture files, %d game files", i + 1, m.enabled ? "on " : "off", name, m.version[0] ? " " : "",
            version, m.textJson ? "mes_all.json" : (m.textFiles ? "corrections" : "none"), m.textures, m.files);
    }
    if (tooLong) Log("mods: a folder with a name of 64 or more characters was skipped");
    if (texts > 1) Log("mods: %d mods carry text: only the first of them (%S) is used, text is not mixed from several mods", texts, g_mods[g_textMod].name);
}

// The mods folder again, while the game runs: a new folder joins the list (switched on), a folder that is gone leaves it.
// What the game has loaded stays as it is, so ModsChanged says a restart is needed.
void RefreshMods() {
    if (!g_scanned) return;
    bool changed = false;
    wchar_t dir[MAX_PATH + 96];
    for (int i = g_count - 1; i >= 0; --i) {
        ModsDir(dir);
        lstrcatW(dir, g_mods[i].folder);
        const DWORD attributes = GetFileAttributesW(dir);
        if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        Log("mods: %S is gone from UltimateFix\\mods", g_mods[i].folder);
        for (int k = i; k + 1 < g_count; ++k) g_mods[k] = g_mods[k + 1];
        --g_count;
        if (g_textMod == i) g_textMod = -1;
        else if (g_textMod > i) --g_textMod;
        changed = true;
    }
    ModsDir(dir);
    lstrcatW(dir, L"*");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(dir, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.' || lstrlenW(fd.cFileName) >= 64) continue;
            if (g_count >= kMaxMods || FindMod(fd.cFileName) >= 0) continue;
            ModInfo& m = g_mods[g_count++];
            lstrcpyW(m.folder, fd.cFileName);
            m.enabled = true;
            Describe(m);
            Log("mods: %S added while the game runs: used from the next start", m.folder);
            changed = true;
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (changed) Save();
}

int ModCount() { return g_count; }
ModInfo* ModAt(int i) { return i >= 0 && i < g_count ? &g_mods[i] : nullptr; }
int ModTextSource() { return g_textMod; }

// A mod folder that holds nothing but textures\ and its description files: all of it can follow the switch at once.
bool OnlyTextures(const ModInfo& m) {
    if (!m.textures || m.files || m.textJson || m.textFiles) return false;
    wchar_t dir[MAX_PATH + 96];
    ModsDir(dir);
    lstrcatW(dir, m.folder);
    lstrcatW(dir, L"\\*");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(dir, &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool only = true;
    do {
        if (!lstrcmpW(fd.cFileName, L".") || !lstrcmpW(fd.cFileName, L"..")) continue;
        const bool folder = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (folder ? !SameText(fd.cFileName, L"textures") : !IsModDescription(fd.cFileName)) only = false;
    } while (only && FindNextFileW(h, &fd));
    FindClose(h);
    return only;
}

// The switch of this mod as this run uses it now: its sign in g_loadedOrder follows, so no restart is asked for it.
void MarkLoaded(const ModInfo& m) {
    const int n = lstrlenW(m.folder);
    for (wchar_t* p = g_loadedOrder; *p;) {
        wchar_t* end = p;
        while (*end && *end != L'|') ++end;
        if (end - p == n + 1) {
            bool same = true;
            for (int k = 0; k < n && same; ++k) same = p[1 + k] == m.folder[k];
            if (same) {
                *p = m.enabled ? L'+' : L'-';
                return;
            }
        }
        p = *end ? end + 1 : end;
    }
}

void ModToggle(int i) {
    if (i < 0 || i >= g_count) return;
    g_mods[i].enabled = !g_mods[i].enabled;
    Save();
    // LiveTextures: the textures follow at once; a mod of textures alone then needs no restart at all
    const bool live = g_mods[i].textures && TextureModsRefresh();
    const bool whole = live && OnlyTextures(g_mods[i]);
    if (whole) MarkLoaded(g_mods[i]);
    Log("mods: %S switched %s (%s)", g_mods[i].name, g_mods[i].enabled ? "on" : "off",
        whole ? "its textures follow at once" : live ? "its textures follow at once, the rest from the next start" : "from the next start");
}

bool ModIsOn(const wchar_t* folder) {
    const int i = FindMod(folder);
    return i >= 0 && g_mods[i].enabled;
}

void ModMove(int i, int dir) {
    const int j = i + dir;
    if (i < 0 || i >= g_count || j < 0 || j >= g_count) return;
    ModInfo t = g_mods[i];
    g_mods[i] = g_mods[j];
    g_mods[j] = t;
    // the text source of this run moves with its mod: the page tells by it which mod the text comes from now
    if (g_textMod == i) g_textMod = j;
    else if (g_textMod == j) g_textMod = i;
    Save();
}

// The switch of the Mods page. The index of the mods' folders and the pairs of pictures are made while textures load, so
// the new value is used from the next start; until then this run goes on as it began.
void LiveTexturesFlip() {
    g_cfg.liveTextures = g_cfg.liveTextures ? 0 : 1;
    WritePrivateProfileStringW(L"Graphics", L"LiveTextures", g_cfg.liveTextures ? L"1" : L"0", g_paths.iniFile);
    Log("mods: LiveTextures = %d (from the next start)", g_cfg.liveTextures);
}

bool ModsChanged() {
    if (g_liveLoaded >= 0 && g_liveLoaded != g_cfg.liveTextures) return true;
    wchar_t now[1200];
    OrderString(now, (int)(sizeof(now) / sizeof(wchar_t)));
    return lstrcmpW(now, g_loadedOrder) != 0;
}

void ModTextDir(wchar_t* out) {
    if (g_textMod >= 0) {
        ModsDir(out);
        lstrcatW(out, g_mods[g_textMod].folder);
        lstrcatW(out, L"\\text\\");
    } else {
        lstrcpyW(out, g_paths.dataDir);
        lstrcatW(out, L"text\\");
    }
}

int ModTextureDirs(wchar_t (*out)[MAX_PATH], int max) {
    int n = 0;
    for (int i = 0; i < g_count && n < max; ++i) {
        if (!g_mods[i].enabled || !g_mods[i].textures) continue;
        ModsDir(out[n]);
        lstrcatW(out[n], g_mods[i].folder);
        lstrcatW(out[n], L"\\textures\\");
        ++n;
    }
    return n;
}

// Every mod that has textures, on or off, in the list's order: its textures folder, its folder name and its switch.
int ModTextureDirsAll(wchar_t (*out)[MAX_PATH], wchar_t (*folders)[64], bool* on, int max) {
    int n = 0;
    for (int i = 0; i < g_count && n < max; ++i) {
        if (!g_mods[i].textures) continue;
        ModsDir(out[n]);
        lstrcatW(out[n], g_mods[i].folder);
        lstrcatW(out[n], L"\\textures\\");
        lstrcpyW(folders[n], g_mods[i].folder);
        on[n] = g_mods[i].enabled;
        ++n;
    }
    return n;
}

int ModRootDirs(wchar_t (*out)[MAX_PATH], int max) {
    int n = 0;
    for (int i = 0; i < g_count && n < max; ++i) {
        if (!g_mods[i].enabled) continue;
        ModsDir(out[n]);
        lstrcatW(out[n], g_mods[i].folder);
        lstrcatW(out[n], L"\\");
        ++n;
    }
    return n;
}

int ModFileDirs(wchar_t (*out)[MAX_PATH], int max) {
    int n = 0;
    for (int i = 0; i < g_count && n < max; ++i) {
        if (!g_mods[i].enabled || !g_mods[i].files) continue;
        ModsDir(out[n]);
        lstrcatW(out[n], g_mods[i].folder);
        lstrcatW(out[n], L"\\");
        ++n;
    }
    return n;
}

namespace {
// `folder` ends with a backslash and is changed (the backslash goes).
bool OpenInExplorer(wchar_t* folder) {
    wchar_t explorer[MAX_PATH + 16], command[3 * MAX_PATH];
    const UINT n = GetWindowsDirectoryW(explorer, MAX_PATH);
    bool ok = n > 0 && n < MAX_PATH;
    if (ok) {
        lstrcatW(explorer, L"\\explorer.exe");
        folder[lstrlenW(folder) - 1] = 0;  // a backslash in front of the closing quote would swallow it
        wsprintfW(command, L"\"%s\" \"%s\"", explorer, folder);
        STARTUPINFOW si;
        PROCESS_INFORMATION pi;
        for (unsigned i = 0; i < sizeof(si); ++i) ((u8*)&si)[i] = 0;
        si.cb = sizeof(si);
        ok = CreateProcessW(explorer, command, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi) != 0;
        if (ok) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
    }
    return ok;
}
}  // namespace

void OpenModsFolder() {
    wchar_t folder[MAX_PATH + 16];
    ModsDir(folder);
    CreateDirectoryW(folder, nullptr);
    const bool ok = OpenInExplorer(folder);
    Log("mods: the mods folder %s", ok ? "was opened in Explorer" : "could not be opened (Explorer did not start)");
}

void ModOpenFolder(int i) {
    if (i < 0 || i >= g_count) return;
    wchar_t folder[MAX_PATH + 80];
    ModsDir(folder);
    lstrcatW(folder, g_mods[i].folder);
    lstrcatW(folder, L"\\");
    const bool ok = OpenInExplorer(folder);
    char name[200];
    WideCharToMultiByte(CP_UTF8, 0, g_mods[i].folder, -1, name, sizeof name, nullptr, nullptr);
    Log("mods: the folder of %s %s", name, ok ? "was opened in Explorer" : "could not be opened (Explorer did not start)");
}

}  // namespace ufx
