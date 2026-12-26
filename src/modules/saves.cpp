// Protection of savedata\dp.sav.
//
// The game opens dp.sav with CREATE_ALWAYS, which empties it at once, then writes the whole 8 MB in
// one WriteFile. A crash or power loss in between leaves an empty or truncated file, and the loader
// has no integrity check at all (a wrong size is "padded" and, if bigger, overflows the buffer).
//
// What we do, using only the import table of DP.exe (CreateFileA / WriteFile / CloseHandle):
//   * write: the game's handle really points at dp.sav.tmp; on CloseHandle the temporary file is
//     flushed, checked, the current dp.sav is backed up and the temporary file replaces it atomically
//     (a file that is incomplete, or, while RestoreDamaged is on, not of the one size the read side accepts, is kept aside instead);
//   * read: if dp.sav has the wrong size, the newest good backup is restored first;
//   * start-up: an interrupted dp.sav.tmp is moved into the backup folder.
//
// The co-op story has a save file of its own, savedata\dp_coop.sav, with backups of its own (coop_*.sav): what is played together
// never goes into the player's own save, and the other way round. Every opening of dp.sav comes through here, so the file is chosen
// here (SlotNow). The game reads the file once, before its main menu, and keeps all of it at BE5EF0h; when the choice changes while
// the menu is open, the other file is read into that place (SaveTitleStep).
#include "../base.h"
#include "../sites.h"

namespace ufx {
namespace {

HANDLE(WINAPI* r_CreateFileA)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE) = nullptr;
BOOL(WINAPI* r_WriteFile)(HANDLE, LPCVOID, DWORD, LPDWORD, LPOVERLAPPED) = nullptr;
BOOL(WINAPI* r_CloseHandle)(HANDLE) = nullptr;

SRWLOCK g_lock = SRWLOCK_INIT;
HANDLE volatile g_h = nullptr;  // the handle the game believes is dp.sav
wchar_t g_live[MAX_PATH];
wchar_t g_tmp[MAX_PATH];
DWORD g_total = 0;
bool g_bad = false;
// dp.sav opened for writing and not yet closed and committed (the menu's "Restart the game" button must never kill the
// process in between: CREATE_ALWAYS has emptied the file the game writes into). The direct handle is the game's own one,
// when the redirect could not be set up.
volatile LONG g_writes = 0;
bool g_guard = false;         // [Save] Guard: without it only the co-op file is kept apart
bool g_hooked = false;
int g_writeSlot = 0;          // of the file being written
volatile int g_imageSlot = 0; // whose file lies in the game's memory (BE5EF0h)
volatile bool g_worldCoop = false;  // the game in play is a shared one, also after the session ended
volatile DWORD g_titleAt = 0;       // the main menu was there then
volatile DWORD g_writeSince = 0;  // GetTickCount of the last open for writing
HANDLE volatile g_direct = nullptr;

// ---------------------------------------------------------------------------------------------

bool IsSavePath(const char* p) {
    if (!p) return false;
    char b[MAX_PATH];
    size_t n = 0;
    for (; p[n] && n < sizeof(b) - 1; ++n) {
        char c = p[n];
        if (c == '\\') c = '/';
        if (c >= 'A' && c <= 'Z') c += 32;
        b[n] = c;
    }
    b[n] = 0;
    static const char tail[] = "savedata/dp.sav";
    const size_t tl = sizeof(tail) - 1;
    if (n < tl) return false;
    for (size_t i = 0; i < tl; ++i)
        if (b[n - tl + i] != tail[i]) return false;
    return n == tl || b[n - tl - 1] == '/';
}

bool ResolveLive(const char* name, wchar_t* live) {
    wchar_t w[MAX_PATH];
    if (MultiByteToWideChar(CP_ACP, 0, name, -1, w, MAX_PATH) <= 0) return false;
    DWORD r = GetFullPathNameW(w, MAX_PATH, live, nullptr);
    return r > 0 && r < MAX_PATH;
}

// 1 = the co-op save. At the main menu the server that is up decides; in play also what the game in play came from.
int SlotNow() {
    if (NetMode() == kNetHost && NetStoryWanted()) return 1;
    const bool title = g_titleAt && GetTickCount() - g_titleAt < 1500;
    return !title && g_worldCoop ? 1 : 0;
}
const char* NameOf(int slot, const char* own) { return slot ? "savedata/dp_coop.sav" : own; }
const wchar_t* PrefixOf(int slot) { return slot ? L"coop" : L"dp"; }

void Stamp(wchar_t* out) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    wsprintfW(out, L"%04d%02d%02d_%02d%02d%02d_%03d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
              t.wSecond, t.wMilliseconds);
}

void BackupName(const wchar_t* prefix, wchar_t* out) {
    wchar_t stamp[32];
    Stamp(stamp);
    wsprintfW(out, L"%s\\%s_%s.sav", g_paths.saveBackupDir, prefix, stamp);
}

bool FileSizeOf(const wchar_t* path, DWORD* size, bool* tooBig) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &d)) return false;
    *tooBig = d.nFileSizeHigh != 0;
    *size = d.nFileSizeLow;
    return true;
}

void Notify(const wchar_t* text) {
    if (!g_cfg.saveWarnings) return;
    MessageBoxW(nullptr, text, L"UltimateFIXDP", MB_OK | MB_ICONWARNING | MB_TOPMOST | MB_SETFOREGROUND);
}

// Moves a file we do not want to overwrite or delete into the backup folder under a tagged name.
void Preserve(const wchar_t* path, const wchar_t* tag) {
    wchar_t dest[MAX_PATH];
    BackupName(tag, dest);
    if (!MoveFileExW(path, dest, MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED))
        Log("save: could not preserve %S as %S (error %d)", path, dest, (int)GetLastError());
    else
        Log("save: kept %S", dest);
}

// ---- the content check ----------------------------------------------------------------------------------------------
// A save of the right size can still be broken (a half-written page, a bad disk). The game keeps a few values twice, in the
// header and in record 0 (the state it was in when it wrote the file), and they must agree (the rules are ZachFix's
// save_diag, checked on a real dp.sav): the money (+20h / rec+88h), the story word (+3Ch / rec+A0h), 16 bytes (+110h /
// rec+439B4h), and the play time (hours, minutes, seconds at +30h.. against the seconds at rec+42800h). A mismatch is
// reported; nothing is refused for it, since the previous file is in the backups anyway.
bool ReadAt(HANDLE f, DWORD at, void* out, DWORD n) {
    DWORD got = 0;
    return SetFilePointer(f, (LONG)at, nullptr, FILE_BEGIN) != INVALID_SET_FILE_POINTER && ReadFile(f, out, n, &got, nullptr) && got == n;
}

bool SaveContentLooksRight(const wchar_t* path, const char** why) {
    *why = "cannot be read";
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    const DWORD rec = 0x120;
    u32 money[2] = {}, story[2] = {}, hms[3] = {};
    u8 a[16] = {}, b[16] = {};
    unsigned long long secs = 0;
    bool ok = ReadAt(f, 0x20, &money[0], 4) && ReadAt(f, rec + 0x88, &money[1], 4) && ReadAt(f, 0x3C, &story[0], 4) &&
              ReadAt(f, rec + 0xA0, &story[1], 4) && ReadAt(f, 0x110, a, 16) && ReadAt(f, rec + 0x439B4, b, 16) &&
              ReadAt(f, 0x30, hms, 12) && ReadAt(f, rec + 0x42800, &secs, 8);
    CloseHandle(f);
    if (!ok) return false;
    if (money[0] != money[1]) { *why = "the money differs between the header and the record"; return false; }
    if (story[0] != story[1]) { *why = "the story position differs between the header and the record"; return false; }
    for (int i = 0; i < 16; ++i)
        if (a[i] != b[i]) { *why = "the header copy of the record differs"; return false; }
    if (hms[1] >= 60 || hms[2] >= 60 || (unsigned long long)hms[0] * 3600 + hms[1] * 60 + hms[2] != secs) {
        *why = "the play time differs between the header and the record";
        return false;
    }
    *why = "";
    return true;
}

// ---- compressed backups ---------------------------------------------------------------------------------------------
// 60 copies of 8 MB are about 480 MB. The backup folder is marked compressed (NTFS), so the copies take a fraction of that;
// reading them is unchanged. On a drive without NTFS compression nothing happens.
constexpr DWORD kFsctlSetCompression = 0x9C040;  // FSCTL_SET_COMPRESSION
constexpr USHORT kCompressionDefault = 1;        // COMPRESSION_FORMAT_DEFAULT

bool CompressPath(const wchar_t* path, bool folder) {
    HANDLE h = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                           folder ? FILE_FLAG_BACKUP_SEMANTICS : FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    USHORT format = kCompressionDefault;
    DWORD ret = 0;
    const BOOL ok = DeviceIoControl(h, kFsctlSetCompression, &format, sizeof(format), nullptr, 0, &ret, nullptr);
    CloseHandle(h);
    return ok != 0;
}

void CompressBackup(const wchar_t* path) {
    if (g_cfg.compressBackups) CompressPath(path, false);
}

// Once at start, on its own thread: the folder for the copies to come, and the copies already there.
DWORD WINAPI CompressExisting(void*) {
    if (!CompressPath(g_paths.saveBackupDir, true)) {
        Log("save: the backup folder cannot be compressed here (not NTFS?), copies stay full size");
        return 0;
    }
    wchar_t pattern[MAX_PATH];
    wsprintfW(pattern, L"%s\\*.sav", g_paths.saveBackupDir);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    int n = 0;
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_COMPRESSED)) continue;
            wchar_t path[MAX_PATH];
            wsprintfW(path, L"%s\\%s", g_paths.saveBackupDir, fd.cFileName);
            if (CompressPath(path, false)) ++n;
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    Log("save: backup folder compressed (%d earlier copies compressed now)", n);
    return 0;
}

struct BackupEntry {
    FILETIME time;
    wchar_t name[112];
};
BackupEntry g_entries[260];

int ListBackups(bool onlyGoodSize, int slot) {
    wchar_t pattern[MAX_PATH];
    wsprintfW(pattern, L"%s\\%s_*.sav", g_paths.saveBackupDir, PrefixOf(slot));
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int n = 0;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (onlyGoodSize && (fd.nFileSizeHigh != 0 || fd.nFileSizeLow != kSaveFileSize)) continue;
        if (n >= 260) break;
        int len = lstrlenW(fd.cFileName);
        if (len >= 112) continue;
        lstrcpyW(g_entries[n].name, fd.cFileName);
        g_entries[n].time = fd.ftLastWriteTime;
        ++n;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return n;
}

void Rotate(int keep, int slot) {
    int n = ListBackups(false, slot);
    while (n > keep) {
        int oldest = 0;
        for (int i = 1; i < n; ++i)
            if (CompareFileTime(&g_entries[i].time, &g_entries[oldest].time) < 0) oldest = i;
        wchar_t path[MAX_PATH];
        wsprintfW(path, L"%s\\%s", g_paths.saveBackupDir, g_entries[oldest].name);
        DeleteFileW(path);
        g_entries[oldest] = g_entries[n - 1];
        --n;
    }
}

bool NewestGoodBackup(wchar_t* out, int slot) {
    int n = ListBackups(true, slot);
    if (n == 0) return false;
    int newest = 0;
    for (int i = 1; i < n; ++i)
        if (CompareFileTime(&g_entries[i].time, &g_entries[newest].time) > 0) newest = i;
    wsprintfW(out, L"%s\\%s", g_paths.saveBackupDir, g_entries[newest].name);
    return true;
}

// Where the story stood in a save file: record 0 (the state the game was in when it wrote the file) gives the episode (+A0h),
// the chapter (+A1h) and the play time in seconds (+42800h), as in docs/engine/06. They go into the backup's name:
// "dp_<date>_епізод 8, розділ 25, 19 год 30 хв.sav". A file that cannot be read keeps the plain name.
void LabelBackup(const wchar_t* live, wchar_t* dest) {
    HANDLE f = CreateFileW(live, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    u8 story[2] = {};
    u32 seconds = 0;
    DWORD got1 = 0, got2 = 0;
    const bool ok = SetFilePointer(f, 0x120 + 0xA0, nullptr, FILE_BEGIN) != INVALID_SET_FILE_POINTER && ReadFile(f, story, 2, &got1, nullptr) &&
                    SetFilePointer(f, 0x120 + 0x42800, nullptr, FILE_BEGIN) != INVALID_SET_FILE_POINTER &&
                    ReadFile(f, &seconds, 4, &got2, nullptr) && got1 == 2 && got2 == 4;
    CloseHandle(f);
    if (!ok || story[0] > 20 || seconds > 3600u * 9999u) return;
    const int len = lstrlenW(dest);
    if (len < 4 || len > MAX_PATH - 64) return;
    dest[len - 4] = 0;  // drop ".sav"
    wchar_t tail[64];
    if (g_cfg.language == 1)
        wsprintfW(tail, L"_episode %d, chapter %d, %u h %02u min.sav", story[0], story[1], seconds / 3600, seconds / 60 % 60);
    else
        wsprintfW(tail, L"_епізод %d, розділ %d, %u год %02u хв.sav", story[0], story[1], seconds / 3600, seconds / 60 % 60);
    lstrcatW(dest, tail);
}

void BackupLive(const wchar_t* live, int slot) {
    DWORD size;
    bool big;
    if (!FileSizeOf(live, &size, &big)) return;  // first save ever
    if (big || size != kSaveFileSize) {
        Preserve(live, L"odd");  // keep what is there, the new file replaces it anyway
        return;
    }
    wchar_t dest[MAX_PATH];
    BackupName(PrefixOf(slot), dest);
    LabelBackup(live, dest);
    if (CopyFileW(live, dest, FALSE)) {
        CompressBackup(dest);
        Log("save: backup %S", dest);
    }
    else
        Log("save: backup failed (error %d)", (int)GetLastError());
    Rotate(g_cfg.saveBackups, slot);
}

// ---------------------------------------------------------------------------------------------

HANDLE BeginWrite(const char* name, int slot, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD flags,
                  HANDLE tmpl) {
    AcquireSRWLockExclusive(&g_lock);
    if (g_h) {
        Log("save: a second write open arrived while one is active, not redirected");
        ReleaseSRWLockExclusive(&g_lock);
        return INVALID_HANDLE_VALUE;
    }
    if (!ResolveLive(name, g_live)) {
        ReleaseSRWLockExclusive(&g_lock);
        return INVALID_HANDLE_VALUE;
    }
    lstrcpyW(g_tmp, g_live);
    lstrcatW(g_tmp, L".tmp");
    HANDLE h = CreateFileW(g_tmp, access, share | FILE_SHARE_READ, sa, CREATE_ALWAYS, flags, tmpl);
    if (h == INVALID_HANDLE_VALUE) {
        Log("save: cannot create %S (error %d), writing directly", g_tmp, (int)GetLastError());
        ReleaseSRWLockExclusive(&g_lock);
        return INVALID_HANDLE_VALUE;
    }
    g_total = 0;
    g_bad = false;
    g_writeSlot = slot;
    g_h = h;
    ReleaseSRWLockExclusive(&g_lock);
    Log("save: write redirected to %S", g_tmp);
    return h;
}

BOOL EndWrite(HANDLE h) {
    AcquireSRWLockExclusive(&g_lock);
    g_h = nullptr;
    wchar_t live[MAX_PATH], tmp[MAX_PATH];
    lstrcpyW(live, g_live);
    lstrcpyW(tmp, g_tmp);
    DWORD total = g_total;
    bool bad = g_bad;
    const int slot = g_writeSlot;
    ReleaseSRWLockExclusive(&g_lock);

    FlushFileBuffers(h);
    DWORD size = GetFileSize(h, nullptr);
    BOOL closed = CloseHandle(h);

    bool ok = !bad && size != INVALID_FILE_SIZE && size == total && size != 0;
    if (!ok) {
        Log("save: write was incomplete (size %d, written %d, failed %d), dp.sav left untouched",
            (int)size, (int)total, (int)bad);
        Preserve(tmp, L"rejected");
        return closed;
    }
    // One rule for both sides: with RestoreDamaged on, PrepareRead takes a dp.sav of another size for damaged and puts the newest
    // backup over it, so a file of another size committed here would be lost at the next load anyway. It is kept aside, and the
    // player is told. With RestoreDamaged off the read side keeps such a file, so it is committed as before.
    if (size != kSaveFileSize && !g_cfg.saveRestoreDamaged)
        Log("save: written size %d differs from the usual %d, committing anyway (RestoreDamaged=0)", (int)size, (int)kSaveFileSize);
    if (size != kSaveFileSize && g_cfg.saveRestoreDamaged) {
        Log("save: written size %d differs from the expected %d, dp.sav left untouched", (int)size, (int)kSaveFileSize);
        Preserve(tmp, L"rejected");
        Notify(L"Гра записала збереження незвичного розміру, тож файл збереження лишився без змін. Новий запис лежить у UltimateFix\\savebackups.\n"
               L"The game wrote a save of an unusual size, so the save file was left unchanged. The new write is in UltimateFix\\savebackups.");
        return closed;
    }
    const char* why = "";
    if (size == kSaveFileSize && !SaveContentLooksRight(tmp, &why)) {
        Log("save: the new save looks damaged (%s); committed anyway, the previous one is the newest backup", why);
        Notify(L"Нове збереження виглядає пошкодженим. Воно записане, а попереднє лежить у UltimateFix\\savebackups (найновіша копія).\n"
               L"The new save looks damaged. It was written, and the previous one is in UltimateFix\\savebackups (the newest copy).");
    }
    BackupLive(live, slot);
    if (MoveFileExW(tmp, live, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        Log("save: committed %S (%d bytes)", live, (int)size);
    } else {
        Log("save: replace failed (error %d), new data kept in the backup folder", (int)GetLastError());
        Preserve(tmp, L"uncommitted");
        Notify(L"Не вдалося замінити файл збереження. Нові дані лежать у UltimateFix\\savebackups.\n"
               L"Could not replace the save file. The new data is in UltimateFix\\savebackups.");
    }
    return closed;
}

void PrepareRead(const char* name, int slot) {
    wchar_t live[MAX_PATH];
    if (!ResolveLive(name, live)) return;
    DWORD size;
    bool big;
    if (!FileSizeOf(live, &size, &big)) return;  // no save yet
    if (!big && size == kSaveFileSize) {
        const char* why = "";
        if (!SaveContentLooksRight(live, &why)) Log("save: %S has the right size but looks damaged (%s); the backups are in %S", live, why, g_paths.saveBackupDir);
        return;
    }
    Log("save: %S has size %d (expected %d)", live, (int)size, (int)kSaveFileSize);
    if (!g_cfg.saveRestoreDamaged) return;
    wchar_t backup[MAX_PATH];
    if (!NewestGoodBackup(backup, slot)) {
        Log("save: no good backup to restore from");
        return;
    }
    Preserve(live, L"damaged");
    if (CopyFileW(backup, live, FALSE)) {
        Log("save: restored from %S", backup);
        Notify(L"Файл збереження був пошкоджений. Відновлено останню резервну копію.\n"
               L"The save file was damaged. The newest backup has been restored.");
    } else {
        Log("save: restore failed (error %d)", (int)GetLastError());
    }
}

// ---------------------------------------------------------------------------------------------

HANDLE WINAPI H_CreateFileA(LPCSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp,
                            DWORD flags, HANDLE tmpl) {
    if (IsSavePath(name)) {
        const int slot = SlotNow();
        name = NameOf(slot, name);
        if (slot) Log("save: the co-op save, dp_coop.sav, is opened for %s", access & GENERIC_WRITE ? "writing" : "reading");
        if ((access & GENERIC_WRITE) && (NetNoSaving() || g_twoRole == 2)) {  // the multiplayer: whatever way the game came here, the file is not touched
            HANDLE nowhere = r_CreateFileA("NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            NetSaveRefused();
            return nowhere;
        }
        g_imageSlot = slot;
        if ((access & GENERIC_WRITE) && disp == CREATE_ALWAYS) {
            g_writeSince = GetTickCount();
            InterlockedIncrement(&g_writes);
            HANDLE h = !g_guard ? INVALID_HANDLE_VALUE : BeginWrite(name, slot, access, share, sa, flags, tmpl);
            if (h != INVALID_HANDLE_VALUE) return h;
            h = r_CreateFileA(name, access, share, sa, disp, flags, tmpl);
            if (h == INVALID_HANDLE_VALUE || InterlockedCompareExchangePointer((void* volatile*)&g_direct, h, nullptr) != nullptr)
                InterlockedDecrement(&g_writes);  // nothing to wait for, or a second direct write the first one's close does not cover
            return h;
        } else if ((access & GENERIC_READ) && !(access & GENERIC_WRITE)) {
            if (g_guard) PrepareRead(name, slot);
            NetSaveRead();
        }
    }
    if (g_twoRole && !(access & GENERIC_WRITE)) share |= FILE_SHARE_READ;  // two windows read the same files
    return r_CreateFileA(name, access, share, sa, disp, flags, tmpl);
}

BOOL WINAPI H_WriteFile(HANDLE h, LPCVOID buf, DWORD n, LPDWORD written, LPOVERLAPPED ov) {
    if (h == g_h && h) {
        BOOL ok = r_WriteFile(h, buf, n, written, ov);
        DWORD w = written ? *written : 0;
        if (!ok || ov || w != n)
            g_bad = true;
        else
            g_total += w;
        return ok;
    }
    return r_WriteFile(h, buf, n, written, ov);
}

BOOL WINAPI H_CloseHandle(HANDLE h) {
    if (h == g_h && h) {
        const BOOL closed = EndWrite(h);  // the backup and the replace of dp.sav are done by now
        InterlockedDecrement(&g_writes);
        return closed;
    }
    if (h && InterlockedCompareExchangePointer((void* volatile*)&g_direct, nullptr, h) == h) {
        const BOOL closed = r_CloseHandle(h);
        InterlockedDecrement(&g_writes);
        return closed;
    }
    return r_CloseHandle(h);
}

}  // namespace

// A write of 8 MB takes well under a second: a count still up a minute after the open is a handle the game never closed, and
// must not keep the menu's restart refused for the rest of the session.
bool SaveWriteInFlight() { return g_writes > 0 && GetTickCount() - g_writeSince < 60000; }

bool ReadWhole(const wchar_t* path, u8* to) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD got = 0;
    const bool ok = GetFileSize(f, nullptr) == kSaveFileSize && ReadFile(f, to, kSaveFileSize, &got, nullptr) && got == kSaveFileSize;
    CloseHandle(f);
    return ok;
}
void PathOf(int slot, wchar_t* out) { wsprintfW(out, slot ? L"%ssavedata\\dp_coop.sav" : L"%ssavedata\\dp.sav", g_paths.gameDir); }

// A game begins or is loaded (net_story.cpp): is it a shared one? `again` = the game's own restart, which goes on with the same one.
void SaveWorldIs(bool coop, bool again) {
    if (again && !coop) return;
    if (g_worldCoop != coop) Log("save: the game in play %s", coop ? "is the co-op story's, it is saved in dp_coop.sav" : "is this player's own, it is saved in dp.sav");
    g_worldCoop = coop;
}
// ... from what lies in the game's memory: a co-op save stays one, also when it is loaded after the session.
void SaveWorldLoaded(bool shared, bool again) { SaveWorldIs(shared || (g_hooked && g_imageSlot == 1), again); }
bool SaveCoopThere() {
    if (!g_hooked) return true;  // (nothing to offer)
    static DWORD at = 0;
    static bool there = false;
    if (at && GetTickCount() - at < 1000) return there;
    at = StampNow();
    wchar_t path[MAX_PATH + 32];
    PathOf(1, path);
    DWORD size = 0;
    bool big = false;
    return there = FileSizeOf(path, &size, &big) && !big && size == kSaveFileSize;
}
// The player's own save becomes the beginning of the co-op one. Only when there is none: nothing is ever overwritten here.
bool SaveCoopFromOwn() {
    if (!g_hooked) return false;
    wchar_t own[MAX_PATH + 32], coop[MAX_PATH + 32];
    PathOf(0, own);
    PathOf(1, coop);
    DWORD size = 0;
    bool big = false;
    if (!FileSizeOf(own, &size, &big) || big || size != kSaveFileSize) return false;
    if (FileSizeOf(coop, &size, &big) && size != kSaveFileSize) Preserve(coop, L"odd");
    const BOOL ok = CopyFileW(own, coop, TRUE);
    Log(ok ? "save: dp.sav is copied to dp_coop.sav, the co-op story goes on from there" : "save: dp.sav could not be copied to dp_coop.sav (error %d)", (int)GetLastError());
    if (ok && g_imageSlot == 1) g_imageSlot = -1;  // (read it)
    return ok != 0;
}
// Every update of the main menu; `idle` = its first list is open and nothing is being loaded or faded. True: another file was read,
// `*has` = it holds a game. What 464590 does after the game's own reading is done here, but for the settings: those are the player's
// and stay as they are.
bool SaveTitleStep(bool idle, bool* has) {
    g_titleAt = StampNow();
    if (!g_hooked || !idle || g_writes > 0) return false;
    const int slot = SlotNow();
    if (slot == g_imageSlot) return false;
    u8* g = *(u8* volatile*)(uintptr_t)kGameManagerPtrVa;
    if (!g) return false;
    u8* const image = (u8*)(uintptr_t)0xBE5EF0;
    u8* const head = (u8*)(uintptr_t)0x1388510;
    wchar_t path[MAX_PATH + 32];
    PathOf(slot, path);
    if (g_guard) PrepareRead(NameOf(slot, "savedata/dp.sav"), slot);
    *has = ReadWhole(path, image);
    if (!*has)
        for (u32 i = 0; i < kSaveFileSize / 4; ++i) ((u32*)image)[i] = 0;
    for (u32 i = 0; i < 0x21C0 / 4; ++i) ((u32*)head)[i] = 0;
    for (int i = 0; i < 13; ++i) ((u32*)(image + 0x40))[i] = ((const u32*)(g + 0x82EB08))[i];
    for (int i = 0; i < 0x120 / 4; ++i) ((u32*)head)[i] = ((const u32*)image)[i];
    *(volatile u32*)(uintptr_t)0xBE596C = 0;
    g[0x8C608] = head[0x3C];
    for (int i = 0; i < 39; ++i) ((u32*)(g + 0x82EB3C))[i] = ((const u32*)(head + 0x74))[i];
    for (int i = 0; i < 4; ++i) ((u32*)(g + 0xCFF1C))[i] = ((const u32*)(head + 0x110))[i];
    if (!*has)  // (the chapters' snapshots; a load brings them with it, a new game would save the other file's)
        for (u32 i = 0; i < 27 * 0x45CC0 / 4; ++i) ((u32*)(g + 0xD2228))[i] = 0;
    *(volatile u8*)(uintptr_t)0xBE5BDE = *has ? 1 : 0;
    g_imageSlot = slot;
    Log("save: the main menu shows %s now%s", slot ? "the co-op save, dp_coop.sav" : "the player's own save, dp.sav", *has ? "" : " (there is none yet)");
    return true;
}

bool InstallSaveGuard() {
    g_guard = g_cfg.saveGuard != 0;
    // From the game's folder, not the current one: WinMain changes to the exe folder only later, and a shortcut or a launcher may
    // start the game in another folder.
    wchar_t tmp[MAX_PATH + 32];
    wsprintfW(tmp, L"%ssavedata\\dp.sav.tmp", g_paths.gameDir);
    if (GetFileAttributesW(tmp) != INVALID_FILE_ATTRIBUTES) {
        Log("save: found an interrupted write from a previous session");
        Preserve(tmp, L"interrupted");
    }
    wsprintfW(tmp, L"%ssavedata\\dp_coop.sav.tmp", g_paths.gameDir);
    if (GetFileAttributesW(tmp) != INVALID_FILE_ATTRIBUTES) {
        Log("save: found an interrupted write of the co-op save");
        Preserve(tmp, L"interrupted");
    }
    HMODULE exe = GetModuleHandleW(nullptr);
    void** sCreate = FindImportSlot(exe, "KERNEL32.dll", "CreateFileA");
    void** sWrite = FindImportSlot(exe, "KERNEL32.dll", "WriteFile");
    void** sClose = FindImportSlot(exe, "KERNEL32.dll", "CloseHandle");
    if (!sCreate || !sWrite || !sClose) {
        Log("save: import slots not found, skipped");
        return false;
    }
    r_CreateFileA = (decltype(r_CreateFileA))*sCreate;
    r_WriteFile = (decltype(r_WriteFile))*sWrite;
    r_CloseHandle = (decltype(r_CloseHandle))*sClose;
    if (!SwapImport(sCreate, (void*)H_CreateFileA, nullptr) || !SwapImport(sWrite, (void*)H_WriteFile, nullptr) ||
        !SwapImport(sClose, (void*)H_CloseHandle, nullptr)) {
        // Put back whatever was replaced; the originals are still in r_*.
        SwapImport(sCreate, (void*)r_CreateFileA, nullptr);
        SwapImport(sWrite, (void*)r_WriteFile, nullptr);
        SwapImport(sClose, (void*)r_CloseHandle, nullptr);
        Log("save: could not patch the import table, skipped");
        return false;
    }
    g_hooked = true;
    if (!g_guard) {
        Log("save: the guard is off, only the co-op save is kept apart");
        return true;
    }
    if (g_cfg.compressBackups) {
        HANDLE t = CreateThread(nullptr, 0, CompressExisting, nullptr, 0, nullptr);
        if (t) CloseHandle(t);
    }
    Log("save: guard installed (keeping %d backups%s)", g_cfg.saveBackups, g_cfg.compressBackups ? ", compressed" : "");
    return true;
}

}  // namespace ufx
