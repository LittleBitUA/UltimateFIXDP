// Updates of mods from GitHub releases. A mod names its repository in mod.ini (GitHub=owner/repository); the mods page asks
// for the latest release and, on the player's word, downloads its .zip.
//
// Nothing of an archive reaches the mods folder unless all of it passes src/modcheck.h: game data only, no programs, no
// libraries, no scripts, no archives inside, no path out of the folder. It is unpacked to UltimateFix\mods_incoming\ and
// only then takes the old folder's place; the old one is moved to UltimateFix\mods_backup\ (nothing is deleted).
// The repository a mod was installed from is remembered (ufx_release.txt in its folder), so a new archive cannot move the
// mod's updates somewhere else.
#include "../base.h"
#include "../modcheck.h"
#include "../inflate.h"

namespace ufx {
namespace {

constexpr int kSlots = 32;
constexpr DWORD kMaxDownload = 256u << 20, kMaxFile = 128u << 20;
constexpr unsigned long long kMaxTotal = 600ull << 20;

struct Slot {
    wchar_t folder[64];
    char repo[96];
    char have[32];  // the installed version or release tag
    ModUpdate info;
    char url[512];
};
Slot g_slots[kSlots];
volatile LONG g_used = 0;
volatile LONG g_busy = 0;  // one worker at a time

void DataPath(wchar_t* out, const wchar_t* sub) {
    lstrcpyW(out, g_paths.dataDir);
    lstrcatW(out, sub);
}

void Narrow(const wchar_t* from, char* to, int cap) {
    if (!WideCharToMultiByte(CP_UTF8, 0, from, -1, to, cap, nullptr, nullptr)) to[0] = 0;
}

// ufx_release.txt of a mod folder: the repository and the release tag it was installed from.
void ReadRelease(const wchar_t* folder, char* repo, char* tag) {
    repo[0] = tag[0] = 0;
    wchar_t path[MAX_PATH + 128];
    DataPath(path, L"mods\\");
    lstrcatW(path, folder);
    lstrcatW(path, L"\\ufx_release.txt");
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    char text[200];
    DWORD got = 0;
    ReadFile(f, text, sizeof(text) - 1, &got, nullptr);
    CloseHandle(f);
    text[got] = 0;
    int i = 0, n = 0;
    while (text[i] && text[i] != '\n' && n < 95) repo[n++] = text[i++];
    repo[n] = 0;
    while (n > 0 && repo[n - 1] == '\r') repo[--n] = 0;
    if (text[i] == '\n') ++i;
    n = 0;
    while (text[i] && text[i] != '\r' && text[i] != '\n' && n < 31) tag[n++] = text[i++];
    tag[n] = 0;
}

Slot* SlotFor(const wchar_t* folder) {
    for (LONG i = 0; i < g_used; ++i)
        if (!lstrcmpiW(g_slots[i].folder, folder)) return &g_slots[i];
    return nullptr;
}

// ---- asking GitHub -----------------------------------------------------------------------------------------
void CheckOne(Slot& s) {
    wchar_t path[256];
    wsprintfW(path, L"/repos/%S/releases/latest", s.repo);
    u8* body = nullptr;
    const DWORD cap = 1u << 20;
    const DWORD n = HttpsGet(L"api.github.com", path, &body, cap);
    if (!n) {
        s.info.state = kModUpdateUnknown;
        Log("mod update: %s: no release answer", s.repo);
        return;
    }
    body[n < cap ? n : cap - 1] = 0;
    const char* json = (const char*)body;
    char tag[32] = "", url[512], prefix[160];
    s.url[0] = 0;
    wsprintfA(prefix, "https://github.com/%s/releases/download/", s.repo);
    const int pl = lstrlenA(prefix);
    JsonString(json, "tag_name", tag, 32, nullptr);
    const char* p = json;
    while (JsonString(p, "browser_download_url", url, 512, &p)) {
        const int len = lstrlenA(url);
        if (len > pl + 4 && lstrcmpiA(url + len - 4, ".zip") == 0 &&
            CompareStringA(LOCALE_INVARIANT, NORM_IGNORECASE, url, pl, prefix, pl) == CSTR_EQUAL) {
            lstrcpynA(s.url, url, 512);
            break;
        }
    }
    VirtualFree(body, 0, MEM_RELEASE);
    int i = 0;
    for (; tag[i] && i < 31; ++i) s.info.tag[i] = (wchar_t)(u8)tag[i];
    s.info.tag[i] = 0;
    const bool newer = s.url[0] && modcheck::NewerTag(tag, s.have);
    s.info.state = newer ? kModUpdateAvailable : kModUpdateCurrent;
    Log("mod update: %s: latest release %s, installed %s%s", s.repo, tag[0] ? tag : "(none)", s.have[0] ? s.have : "(unknown)",
        newer ? ": an update is available" : "");
}

DWORD WINAPI CheckWorker(void*) {
    for (LONG i = 0; i < g_used; ++i)
        if (g_slots[i].info.state == kModUpdateChecking) CheckOne(g_slots[i]);
    InterlockedExchange(&g_busy, 0);
    return 0;
}

// ---- installing --------------------------------------------------------------------------------------------
void Refuse(Slot& s, const ZipEntry& e, const char* why) {
    Log("mod update: %s: refused \"%.*s\": %s", s.repo, e.nameLen > 160 ? 160 : (int)e.nameLen, e.name, why);
    if (s.info.refused < 3) {
        wchar_t* out = s.info.bad[s.info.refused];
        const int w = MultiByteToWideChar(CP_UTF8, 0, e.name, e.nameLen > 90 ? 90 : e.nameLen, out, 95);
        out[w > 0 ? w : 0] = 0;
    }
    ++s.info.refused;
}

bool WriteNew(const wchar_t* path, const u8* data, DWORD size) {
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD put = 0;
    const bool ok = (size == 0 || WriteFile(f, data, size, &put, nullptr)) && put == size;
    CloseHandle(f);
    return ok;
}

void MakeDirs(wchar_t* path) {  // every folder of a file path
    for (wchar_t* p = path; *p; ++p)
        if (*p == L'\\' && p > path && p[-1] != L':') {
            *p = 0;
            CreateDirectoryW(path, nullptr);
            *p = L'\\';
        }
}

// Pass 0 judges every entry, pass 1 writes into `into` (a folder that was just made).
bool Unpack(Slot& s, const u8* zip, DWORD size, const wchar_t* into) {
    int top = -1, files = 0;
    unsigned long long total = 0;
    bool sameTop = true;
    const char* topName = nullptr;
    const bool read = ZipForEach(zip, size, [&](const ZipEntry& e) {
        if (!e.nameLen) return true;
        const int t = modcheck::TopFolder(e.name, e.nameLen);
        if (top < 0) {
            top = t;
            topName = e.name;
        } else if (t != top) {
            sameTop = false;
        } else {
            for (int i = 0; i < t; ++i)
                if (e.name[i] != topName[i]) sameTop = false;
        }
        return true;
    });
    if (!read) {
        Log("mod update: %s: the file is not a zip archive this reads", s.repo);
        return false;
    }
    const int skip = sameTop && top > 0 ? top : 0;
    for (int pass = 0; pass < 2; ++pass) {
        bool ok = true;
        ZipForEach(zip, size, [&](const ZipEntry& e) {
            if (e.nameLen <= skip) return true;
            const char* rel = e.name + skip;
            const int len = e.nameLen - skip;
            if (modcheck::Judge(rel, len, nullptr, 0) != modcheck::kOk) {
                const bool path = !modcheck::GoodPath(rel, len);
                Refuse(s, e, path ? "its path is not allowed" : "not a kind of file a mod may bring");
                ok = false;
                return true;
            }
            if (rel[len - 1] == '/') return true;
            if (e.size > kMaxFile) {
                Refuse(s, e, "too large");
                ok = false;
                return true;
            }
            if (pass == 0) total += e.size;
            u8* data = (u8*)VirtualAlloc(nullptr, e.size + 1, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
            if (!data || (e.size && !ZipExtract(e, data))) {
                Refuse(s, e, data ? "does not unpack or its checksum is wrong" : "no memory");
                ok = false;
            } else if (modcheck::LooksExecutable(data, e.size)) {
                Refuse(s, e, "its content is a program or an archive");
                ok = false;
            } else if (pass == 1) {
                wchar_t target[MAX_PATH * 2];
                lstrcpyW(target, into);
                const int at = lstrlenW(target);
                const int w = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, rel, len, target + at, MAX_PATH - at - 2);
                if (w <= 0) {
                    ok = false;
                } else {
                    target[at + w] = 0;
                    for (wchar_t* p = target + at; *p; ++p)
                        if (*p == L'/') *p = L'\\';
                    MakeDirs(target);
                    if (!WriteNew(target, data, e.size)) ok = false;
                    else ++files;
                }
            }
            if (data) VirtualFree(data, 0, MEM_RELEASE);
            return true;
        });
        if (!ok || total > kMaxTotal) return false;
    }
    return files > 0;
}

DWORD WINAPI InstallWorker(void* parameter) {
    Slot& s = *(Slot*)parameter;
    auto fail = [&](ModUpdateState state) {
        s.info.state = state;
        InterlockedExchange(&g_busy, 0);
        return 0u;
    };
    // https://github.com/<repo>/releases/download/<tag>/<name>.zip (checked when it was read)
    const char* u = s.url + 8;
    wchar_t host[64], path[512];
    int i = 0;
    for (; *u && *u != '/' && i < 63; ++u) host[i++] = (wchar_t)(u8)*u;
    host[i] = 0;
    i = 0;
    for (; *u && i < 511; ++u) path[i++] = (wchar_t)(u8)*u;
    path[i] = 0;
    u8* zip = nullptr;
    const DWORD n = HttpsGet(host, path, &zip, kMaxDownload);
    if (!n) {
        Log("mod update: %s: the archive could not be downloaded (or is over %u MB)", s.repo, kMaxDownload >> 20);
        return fail(kModUpdateFailed);
    }
    s.info.state = kModUpdateChecking;
    wchar_t incoming[MAX_PATH + 128];
    DataPath(incoming, L"mods_incoming\\");
    CreateDirectoryW(incoming, nullptr);
    wsprintfW(incoming + lstrlenW(incoming), L"%s-%u", s.folder, GetTickCount());
    if (!CreateDirectoryW(incoming, nullptr)) {
        VirtualFree(zip, 0, MEM_RELEASE);
        return fail(kModUpdateFailed);
    }
    lstrcatW(incoming, L"\\");
    s.info.refused = 0;
    const bool ok = Unpack(s, zip, n, incoming);
    VirtualFree(zip, 0, MEM_RELEASE);
    if (!ok) {
        Log("mod update: %s: the archive was not installed (%d entries refused)", s.repo, s.info.refused);
        return fail(s.info.refused ? kModUpdateRefused : kModUpdateFailed);
    }
    // what it was installed from; and the old mod.ini when the new archive brings none
    char note[160], tag[32];
    Narrow(s.info.tag, tag, 32);
    wsprintfA(note, "%s\n%s\n", s.repo, tag);
    wchar_t file[MAX_PATH * 2], old[MAX_PATH + 128];
    wsprintfW(file, L"%sufx_release.txt", incoming);
    DeleteFileW(file);
    WriteNew(file, (const u8*)note, (DWORD)lstrlenA(note));
    DataPath(old, L"mods\\");
    lstrcatW(old, s.folder);
    wsprintfW(file, L"%smod.ini", incoming);
    if (GetFileAttributesW(file) == INVALID_FILE_ATTRIBUTES) {
        wchar_t was[MAX_PATH + 160];
        wsprintfW(was, L"%s\\mod.ini", old);
        CopyFileW(was, file, TRUE);
    }
    incoming[lstrlenW(incoming) - 1] = 0;  // without the backslash, for the move
    wchar_t backup[MAX_PATH + 128];
    DataPath(backup, L"mods_backup\\");
    CreateDirectoryW(backup, nullptr);
    wsprintfW(backup + lstrlenW(backup), L"%s-%u", s.folder, GetTickCount());
    if (!MoveFileExW(old, backup, 0)) {
        Log("mod update: %s: the old folder could not be moved away (error %u), nothing changed", s.repo, GetLastError());
        return fail(kModUpdateFailed);
    }
    if (!MoveFileExW(incoming, old, 0)) {
        const DWORD e = GetLastError();
        MoveFileExW(backup, old, 0);
        Log("mod update: %s: the new folder could not take its place (error %u), the old one stays", s.repo, e);
        return fail(kModUpdateFailed);
    }
    lstrcpynA(s.have, tag, 32);
    Log("mod update: %s: release %s installed; the old folder is in UltimateFix\\mods_backup; used from the next start", s.repo, tag);
    s.info.state = kModUpdateInstalled;
    InterlockedExchange(&g_busy, 0);
    return 0;
}

void Start(LPTHREAD_START_ROUTINE worker, void* parameter) {
    HANDLE t = CreateThread(nullptr, 0, worker, parameter, 0, nullptr);
    if (t) CloseHandle(t);
    else InterlockedExchange(&g_busy, 0);
}

}  // namespace

// The mods page, while it is shown: asks about every mod with a repository, once in a run.
void ModUpdatesCheck() {
    if (!g_cfg.checkUpdates || InterlockedCompareExchange(&g_busy, 1, 0) != 0) return;
    int added = 0;
    for (int i = 0; i < ModCount() && g_used < kSlots; ++i) {
        const ModInfo& m = *ModAt(i);
        if (SlotFor(m.folder)) continue;
        char repo[96], tag[32], named[96];
        ReadRelease(m.folder, repo, tag);
        Narrow(m.github, named, 96);
        if (!repo[0]) lstrcpyA(repo, named);
        if (!repo[0] || !modcheck::GoodRepo(repo)) continue;
        Slot& s = g_slots[g_used];
        lstrcpynW(s.folder, m.folder, 64);
        lstrcpynA(s.repo, repo, 96);
        if (tag[0]) lstrcpynA(s.have, tag, 32);
        else Narrow(m.version, s.have, 32);
        s.info.state = kModUpdateChecking;
        int k = 0;
        for (; repo[k] && k < 95; ++k) s.info.repo[k] = (wchar_t)(u8)repo[k];
        s.info.repo[k] = 0;
        InterlockedIncrement(&g_used);
        ++added;
    }
    if (added) Start(CheckWorker, nullptr);
    else InterlockedExchange(&g_busy, 0);
}

const ModUpdate* ModUpdateOf(const wchar_t* folder) {
    const Slot* s = SlotFor(folder);
    return s ? &s->info : nullptr;
}

void ModUpdateInstall(const wchar_t* folder) {
    Slot* s = SlotFor(folder);
    if (!s || !s->url[0] || (s->info.state != kModUpdateAvailable && s->info.state != kModUpdateFailed)) return;
    if (InterlockedCompareExchange(&g_busy, 1, 0) != 0) return;
    s->info.state = kModUpdateDownloading;
    Log("mod update: %s: downloading", s->repo);
    Start(InstallWorker, s);
}

}  // namespace ufx
