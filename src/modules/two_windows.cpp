// Two windows of the game on one computer, to try the multiplayer alone: this one is played with the pad, the second one with the
// keyboard and the mouse (F10, Multiplayer). A tool for tests.
//
// The second window is the same DP.exe started again with a word in its environment (UFX_SECOND = the process number of the first
// one; Steam's own words are inherited, so nothing asks for a second start through Steam). It keeps its hands off what belongs to
// the first: its settings are a copy (UltimateFix\second.ini, made anew at every start), its log is ufx2.log, and it never writes
// dp.sav. By itself it joins the server of the first window as soon as its main menu is there.
//
// Two copies of the game disturb each other in one place of its code: three of its mutexes have names, and a name is one for the
// whole of Windows. One copy would wait for the other's physics. The second window's names carry its process number.
//
// Who hears what does not depend on which of the two windows is in front: the pad belongs to the first, the keys and the mouse to
// the second while either is in front. While the first one shows the F10 menu the keys are the menu's.
#include "../base.h"
#include "../sites.h"

namespace ufx {

int g_twoRole = 0;  // 0 = one window as ever, 1 = the window of the pad, 2 = the window of the keyboard

namespace {

const wchar_t kWord[] = L"UFX_SECOND", kMenuProp[] = L"UltimateFixMenu";
DWORD g_other = 0;        // the process of the other window
HANDLE g_process = nullptr;  // the second window, as the first one knows it

HANDLE(WINAPI* r_CreateMutexA)(LPSECURITY_ATTRIBUTES, BOOL, LPCSTR) = nullptr;
HWND(WINAPI* r_GetForegroundWindow)() = nullptr;
HWND(WINAPI* r_GetActiveWindow)() = nullptr;

HANDLE WINAPI H_CreateMutexA(LPSECURITY_ATTRIBUTES sa, BOOL own, LPCSTR name) {
    char mine[96];
    if (name && lstrlenA(name) < 70) {
        wsprintfA(mine, "%s.%u", name, (unsigned)GetCurrentProcessId());
        name = mine;
    }
    return r_CreateMutexA(sa, own, name);
}
// The game turns the camera with the mouse only while its window is in front and active.
HWND WINAPI H_GetForegroundWindow() { return TwoInputFront() ? GameWindowHandle() : r_GetForegroundWindow(); }
HWND WINAPI H_GetActiveWindow() { return TwoInputFront() ? GameWindowHandle() : r_GetActiveWindow(); }

struct Screens { RECT r[4]; int n; };
BOOL CALLBACK AddScreen(HMONITOR m, HDC, LPRECT, LPARAM p) {
    Screens& s = *(Screens*)p;
    MONITORINFO mi;
    mi.cbSize = sizeof mi;
    if (s.n < 4 && GetMonitorInfoW(m, &mi)) {
        s.r[s.n] = mi.rcMonitor;
        if ((mi.dwFlags & MONITORINFOF_PRIMARY) && s.n) {  // the main screen first
            const RECT t = s.r[0];
            s.r[0] = s.r[s.n];
            s.r[s.n] = t;
        }
        ++s.n;
    }
    return TRUE;
}

}  // namespace

// In main.cpp, before the log and the settings: is this the second window?
void TwoAtStart() {
    wchar_t text[16];
    const DWORD n = GetEnvironmentVariableW(kWord, text, 16);
    if (!n || n >= 16) return;
    SetEnvironmentVariableW(kWord, nullptr);  // not for what this one starts
    DWORD pid = 0;
    for (const wchar_t* p = text; *p; ++p) {
        if (*p < L'0' || *p > L'9') return;
        pid = pid * 10 + (DWORD)(*p - L'0');
    }
    if (!pid) return;
    g_twoRole = 2;
    g_other = pid;
    wchar_t copy[MAX_PATH];
    lstrcpyW(copy, g_paths.dataDir);
    lstrcatW(copy, L"second.ini");
    CopyFileW(g_paths.iniFile, copy, FALSE);
    lstrcpyW(g_paths.iniFile, copy);
}

// After the settings are read: what differs in the second window, in memory only.
void TwoSettings() {
    if (g_twoRole != 2) return;
    lstrcpyW(g_cfg.netNick, L"York 2");
    g_cfg.borderless = 1;
    g_cfg.scaleToWindow = 1;
    g_cfg.renderScale = 100;  // the first window keeps what it has; two of 300 % would be a slide show
    g_cfg.checkUpdates = 0;
    g_cfg.nativeDualSense = g_cfg.adaptiveTriggers = g_cfg.vibration = g_cfg.synthHaptics = 0;  // the pad is the other window's
    HMODULE exe = GetModuleHandleW(nullptr);
    void** mutex = FindImportSlot(exe, "KERNEL32.dll", "CreateMutexA");
    void** front = FindImportSlot(exe, "USER32.dll", "GetForegroundWindow");
    void** active = FindImportSlot(exe, "USER32.dll", "GetActiveWindow");
    bool ok = mutex && front && active;
    if (ok) {
        r_CreateMutexA = (decltype(r_CreateMutexA))*mutex;
        r_GetForegroundWindow = (decltype(r_GetForegroundWindow))*front;
        r_GetActiveWindow = (decltype(r_GetActiveWindow))*active;
        ok = SwapImport(mutex, (void*)H_CreateMutexA, nullptr) && SwapImport(front, (void*)H_GetForegroundWindow, nullptr) &&
             SwapImport(active, (void*)H_GetActiveWindow, nullptr);
    }
    Log("two windows: this is the second one (keyboard and mouse), the first is process %u; its own names for the game's mutexes: %s", (unsigned)g_other, ok ? "yes" : "NO");
}

bool TwoAlive() { return g_process && WaitForSingleObject(g_process, 0) == WAIT_TIMEOUT; }

// From the page of the multiplayer in the first window. False: Windows did not start it.
bool TwoStart() {
    if (g_twoRole == 2 || TwoAlive()) return false;
    if (g_process) {
        CloseHandle(g_process);
        g_process = nullptr;
    }
    wchar_t exe[MAX_PATH], cmd[MAX_PATH + 4], pid[16];
    const DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (!n || n >= MAX_PATH) return false;
    wsprintfW(cmd, L"\"%s\"", exe);
    wsprintfW(pid, L"%u", (unsigned)GetCurrentProcessId());
    SetEnvironmentVariableW(kWord, pid);
    STARTUPINFOW si = {};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi = {};
    const BOOL ok = CreateProcessW(exe, cmd, nullptr, nullptr, FALSE, 0, nullptr, g_paths.gameDir, &si, &pi);
    const DWORD error = GetLastError();
    SetEnvironmentVariableW(kWord, nullptr);
    if (!ok) {
        Log("two windows: the second one did not start (error %u)", (unsigned)error);
        return false;
    }
    CloseHandle(pi.hThread);
    g_process = pi.hProcess;
    g_other = pi.dwProcessId;
    g_twoRole = 1;
    g_cfg.borderless = 1;  // for this run: the windows are laid side by side
    g_cfg.scaleToWindow = 1;
    Log("two windows: the second one is started (process %u); this one is played with the pad, that one with the keyboard and the mouse", (unsigned)g_other);
    return true;
}

// Each frame of either window.
void TwoFrame() {
    if (!g_twoRole) return;
    HWND w = GameWindowHandle();
    if (g_twoRole == 1) {
        static bool shown = false;
        if (w && ui::IsOpen() != shown) {
            shown = !shown;
            if (shown) SetPropW(w, kMenuProp, (HANDLE)(uintptr_t)1);
            else RemovePropW(w, kMenuProp);
        }
        static DWORD looked = 0;
        const DWORD now = GetTickCount();
        if (now - looked < 1000) return;
        looked = now;
        if (!TwoAlive()) {  // closed: the whole screen and the keyboard are this window's again
            if (w) RemovePropW(w, kMenuProp);
            shown = false;
            g_twoRole = 0;
            Log("two windows: the second one is gone, this one is as ever");
        }
        return;
    }
    // the second one, once its main menu is there: into the first one's server
    static DWORD since = 0;
    static int tries = 0;
    if (!NetTitleShown() || NetMode() != kNetOff || tries >= 3) return;
    const DWORD now = GetTickCount();
    if (since && now - since < 3000) return;
    since = now ? now : 1u;
    ++tries;
    wchar_t address[32];
    wsprintfW(address, L"127.0.0.1:%d", g_cfg.netPort >= 1024 && g_cfg.netPort <= 65535 ? g_cfg.netPort : 47900);
    NetJoin(address, false);
}

// Is one of the two windows in front, so that this one may listen to what is its own? False with one window.
bool TwoInputFront() {
    if (!g_twoRole) return false;
    static DWORD at = 0;
    static bool front = false;
    const DWORD now = GetTickCount();
    if (now == at) return front;
    at = now;
    HWND w = GetForegroundWindow();  // our own import
    DWORD pid = 0;
    front = w && GetWindowThreadProcessId(w, &pid) && (pid == GetCurrentProcessId() || (pid == g_other && !(g_twoRole == 2 && GetPropW(w, kMenuProp))));
    return front;
}

// Where the borderless window belongs: the whole screen; with two windows and one screen a half of it each, with more a screen each.
bool TwoPlace(RECT* out) {
    if (!g_twoRole) return false;
    Screens s;
    s.n = 0;
    EnumDisplayMonitors(nullptr, nullptr, AddScreen, (LPARAM)&s);
    if (!s.n) return false;
    if (s.n > 1) {
        *out = s.r[g_twoRole - 1];
        return true;
    }
    const RECT& r = s.r[0];
    const int half = (r.right - r.left) / 2, all = r.bottom - r.top;
    int h = half * 9 / 16;
    if (h > all) h = all;
    out->left = r.left + (g_twoRole == 2 ? half : 0);
    out->right = out->left + half;
    out->top = r.top + (all - h) / 2;
    out->bottom = out->top + h;
    return true;
}

}  // namespace ufx
