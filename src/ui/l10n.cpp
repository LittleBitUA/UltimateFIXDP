// The community translations of the interface: UltimateFix\lang\<code>.json (see src/l10n.h and lang\README.md).
// [Menu] LanguageFile=<code> chooses one; the code of the menu then writes its English texts and the overlay puts the
// translation in their place. The files are looked for again every time the menu opens, so a new or an edited file is used
// without a restart. Without a chosen file nothing here changes anything.
#include "ui.h"
#include "../l10n.h"

namespace ufx {
namespace ui {
namespace {

constexpr int kMaxLangs = 16, kCodeChars = 12;
constexpr DWORD kMaxFile = 1u << 20;
constexpr int kCache = 256, kCacheKey = 400, kCacheValue = 600;

struct Cached {
    unsigned hash;
    bool known;
    wchar_t key[kCacheKey];
    wchar_t value[kCacheValue];
};

wchar_t g_codes[kMaxLangs][kCodeChars];
constexpr int kTitleChars = 32;
wchar_t g_titles[kMaxLangs][kTitleChars];  // "_name" of each file
int g_codeCount = 0;
wchar_t g_active[kCodeChars];     // the chosen code, empty = the menu's own languages
l10n::Table* g_table = nullptr;   // null while no file is in use
wchar_t* g_pool = nullptr;
Cached* g_cache = nullptr;
int g_cacheNext = 0;
bool g_started = false;

void LangDir(wchar_t* out) {  // with a trailing backslash
    lstrcpyW(out, g_paths.dataDir);
    lstrcatW(out, L"lang\\");
}

void Unload() {
    if (g_table) VirtualFree(g_table, 0, MEM_RELEASE);
    if (g_pool) VirtualFree(g_pool, 0, MEM_RELEASE);
    g_table = nullptr;
    g_pool = nullptr;
    if (g_cache) ZeroMemory(g_cache, sizeof(Cached) * kCache);
    g_cacheNext = 0;
}

bool Load(const wchar_t* code) {
    Unload();
    wchar_t path[MAX_PATH + 32];
    LangDir(path);
    if (lstrlenW(path) + lstrlenW(code) + 6 >= MAX_PATH) return false;
    lstrcatW(path, code);
    lstrcatW(path, L".json");
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        Log("lang: %S.json is not in UltimateFix\\lang", code);
        return false;
    }
    DWORD high = 0, size = GetFileSize(f, &high), got = 0;
    char* data = nullptr;
    if (!high && size && size <= kMaxFile) data = (char*)VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    const bool read = data && ReadFile(f, data, size, &got, nullptr) && got == size;
    CloseHandle(f);
    if (read) {
        g_table = (l10n::Table*)VirtualAlloc(nullptr, sizeof(l10n::Table), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        const size_t chars = (size_t)size + 2;  // no string takes more characters than its bytes
        g_pool = (wchar_t*)VirtualAlloc(nullptr, chars * sizeof(wchar_t), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (g_table && g_pool) {
            const int line = l10n::Parse(*g_table, data, size, g_pool, chars);
            if (line) Log("lang: %S.json: line %d is not understood, the lines before it are used", code, line);
        }
    }
    if (data) VirtualFree(data, 0, MEM_RELEASE);
    if (!g_cache) g_cache = (Cached*)VirtualAlloc(nullptr, sizeof(Cached) * kCache, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!g_table || !g_pool || !g_cache || !g_table->count) {
        Log("lang: %S.json gives no lines", code);
        Unload();
        return false;
    }
    return true;
}

// The "_name" of a file, read from its first bytes.
void ReadTitle(const wchar_t* code, wchar_t* out) {
    out[0] = 0;
    wchar_t path[MAX_PATH + 32];
    LangDir(path);
    if (lstrlenW(path) + lstrlenW(code) + 6 >= MAX_PATH) return;
    lstrcatW(path, code);
    lstrcatW(path, L".json");
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    char head[2048];
    DWORD got = 0;
    ReadFile(f, head, sizeof(head), &got, nullptr);
    CloseHandle(f);
    const char* end = head + got;
    for (const char* p = head; p + 7 < end; ++p) {
        if (p[0] != '"' || p[1] != '_' || p[2] != 'n' || p[3] != 'a' || p[4] != 'm' || p[5] != 'e' || p[6] != '"') continue;
        const char* q = p + 7;
        l10n::SkipSpace(q, end);
        if (q >= end || *q != ':') return;
        ++q;
        l10n::SkipSpace(q, end);
        wchar_t pool[256];
        wchar_t* at = pool;
        if (const wchar_t* name = l10n::ReadString(q, end, at, pool + 256)) lstrcpynW(out, name, kTitleChars);
        return;
    }
}

void Scan() {
    g_codeCount = 0;
    wchar_t pattern[MAX_PATH + 32];
    LangDir(pattern);
    lstrcatW(pattern, L"*.json");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        const int n = lstrlenW(fd.cFileName) - 5;  // ".json"
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY || n < 1 || n >= kCodeChars) continue;
        wchar_t code[kCodeChars];
        lstrcpynW(code, fd.cFileName, n + 1);
        // en.json and uk.json are the template and the reference of the menu's own two languages
        if (lstrcmpiW(code, L"en") == 0 || lstrcmpiW(code, L"uk") == 0) continue;
        if (g_codeCount < kMaxLangs) {
            ReadTitle(code, g_titles[g_codeCount]);
            lstrcpyW(g_codes[g_codeCount++], code);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

}  // namespace

void LangRefresh() {
    if (!g_started) {
        g_started = true;
        GetPrivateProfileStringW(L"Menu", L"LanguageFile", L"", g_active, kCodeChars, g_paths.iniFile);
    }
    Scan();
    if (!g_active[0]) return;
    const bool was = g_table != nullptr;
    if (Load(g_active)) {
        g_cfg.language = 1;  // the code writes English, the overlay translates it
        if (!was) Log("lang: %S.json in use, %d lines", g_active, g_table->count);
    }
}

int LangCount() { return g_codeCount; }
const wchar_t* LangCode(int i) { return i >= 0 && i < g_codeCount ? g_codes[i] : L""; }
const wchar_t* LangTitle(int i) { return i >= 0 && i < g_codeCount && g_titles[i][0] ? g_titles[i] : LangCode(i); }
const wchar_t* LangActive() { return g_table ? g_active : L""; }
const wchar_t* LangName() { return g_table && g_table->name ? g_table->name : g_active; }

void LangSelect(const wchar_t* code) {
    if (code && code[0] && Load(code)) {
        lstrcpynW(g_active, code, kCodeChars);
        g_cfg.language = 1;
        Log("lang: %S.json in use, %d lines", g_active, g_table->count);
    } else {
        g_active[0] = 0;
        Unload();
    }
    WritePrivateProfileStringW(L"Menu", L"LanguageFile", g_active, g_paths.iniFile);
}

const wchar_t* Loc(const wchar_t* s) {
    if (!g_table || !s || !s[0]) return s;
    const int n = lstrlenW(s);
    if (const l10n::Entry* e = l10n::Find(*g_table, s, n)) return e->value;  // lives as long as the file
    if (n >= kCacheKey) return s;
    const unsigned hash = l10n::Hash(s, n);
    for (int i = 0; i < kCache; ++i) {
        Cached& c = g_cache[i];
        if (c.hash != hash || !c.key[0]) continue;
        int k = 0;
        while (k <= n && c.key[k] == s[k]) ++k;
        if (k > n) return c.known ? c.value : s;
    }
    Cached& c = g_cache[g_cacheNext];
    g_cacheNext = (g_cacheNext + 1) % kCache;
    c.hash = hash;
    for (int k = 0; k <= n; ++k) c.key[k] = s[k];
    c.known = l10n::Translate(*g_table, s, c.value, kCacheValue);
    return c.known ? c.value : s;
}

}  // namespace ui
}  // namespace ufx
