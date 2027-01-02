// Stability fixes from docs/crashes (00_REPORT.md, 02, 03, 11):
//
//   NanTrapGuard  The angle normalisation FUN_00409E90 hangs the game for good when an angle is not a number (`jmp $` after
//                 __isnan, 323 calls). It now returns 0.0 and the log names the caller, so the bad value is found instead of
//                 a silent freeze. A number goes through unchanged.
//   PinAudio      XAudio2_7.dll and xactengine3_7.dll are pinned in memory once they are loaded. The game creates its XACT
//                 engine twice and closes COM after every video once more than it opened it; Windows may then unload XAudio2
//                 under a sound thread that still runs (the "XAudio2_7.dll unloaded" crash). A pinned library is never
//                 unloaded. Done from the first frames, not from DllMain (the loader lock is held there).
//   PinFpu        The x87 precision of the game's main thread is kept at 24 bits, as a plain Direct3D 9 device sets it (the game
//                 creates its device without FPU_PRESERVE). Code of the port compares float32 values with x87 registers for
//                 equality (the aim limit), which holds only at 24 bits; another Direct3D (DXVK) or a compatibility mode can
//                 leave 53. The mod's clock does its own 53-bit arithmetic, so it is not affected.
#include "../base.h"
#include "../fpsmotion.h"
#include "../sites.h"
#include "../stubs.h"

namespace ufx {
namespace {

volatile long g_nanCount = 0;
bool g_audioPinned = false;
int g_pinTries = 0;
bool g_fpuSaid = false;
volatile bool g_memLow = false;  // the address space is nearly used up (MemoryLine)

u16 ControlWord() {
    u16 cw = 0;
    __asm__ __volatile__("fnstcw %0" : "=m"(cw));
    return cw;
}

void SetControlWord(u16 cw) { __asm__ __volatile__("fldcw %0" : : "m"(cw)); }

bool Pin(const wchar_t* name) {
    HMODULE h = nullptr;
    return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN, name, &h) && h;
}

}  // namespace

}  // namespace ufx

// Called from the NaN trap guard (stubs.h, BuildNanTrapGuard) with the return address of the normalisation's caller.
extern "C" void __cdecl NanTrapWorker(ufx::u32 caller) {
    using namespace ufx;
    const long n = InterlockedIncrement(&g_nanCount);
    if (n <= 20 || n % 1000 == 0)
        Log("stability: an angle was not a number (NaN) in the call from %08X: returned 0 instead of hanging the game (%ld so far)", caller, n);
}

namespace ufx {

bool MemoryIsLow() { return g_memLow; }

}  // namespace ufx

// ---- the game's worker threads ----------------------------------------------------------------------------------------
// SerialSetThread: at 00401C9D the main thread wakes SetThread and then waits until it has finished its turn, so world objects
// are never built while the next frame updates the world. The game's own wait at 00401C7D then finds nothing to wait for.
// The flag at 00894560 is also SetThread's "go on" sign: the game's wait (0040CC60) clears it BEFORE waiting, and SetThread
// builds queued objects (FUN_0040D0D0, the 4096 requests at 00894570) only while it is set. Calling that wait right after the
// wake cleared the flag before the thread had looked at it: nothing was built unless the thread happened to run first, the
// request queue filled up and the main thread then span for ever looking for a free cell (a player's hang dump: 4096 of 4096
// requests waiting, flag 0; the same starvation leaves the town without buildings). So the flag stays set while we wait for
// the thread's "done" event (it works for the game's own 1 ms), and is cleared afterwards.
extern "C" __attribute__((naked)) void SetThreadSerialStub() {
    asm volatile(
        ".intel_syntax noprefix\n"
        "mov eax, 0x0040CC90\n"
        "call eax\n"                           // sets the flag and the wake event when either queue has something
        "cmp dword ptr ds:[0x00894560], 0\n"
        "je 1f\n"
        "push 1\n"                             // wait without a time limit
        "push 0\n"                             // event 0: SetThread has finished this turn
        "mov ecx, 0x00894540\n"
        "mov eax, 0x00712B40\n"
        "call eax\n"                           // thiscall, takes its two arguments off the stack
        "mov dword ptr ds:[0x00894560], 0\n"
        "1:\n"
        "ret\n"
        ".att_syntax\n");
}

// RouteFlushWait: the queue flush of a level change first lets RouteThread finish the request it is working on, so it never
// writes into a resident that is being cleared, and no new request is lost behind the flag. At most 250 ms.
extern "C" void __cdecl RouteFlushWorker() {
    using namespace ufx;
    HANDLE mutex = *(volatile HANDLE*)(uintptr_t)kRouteMutexVa;
    u32 pending = 0;
    if (mutex && WaitForSingleObject(mutex, 1000) == WAIT_OBJECT_0) {
        pending = (*(volatile u32*)(uintptr_t)kRouteQueueEnd - *(volatile u32*)(uintptr_t)kRouteQueueBegin) >> 3;
        ReleaseMutex(mutex);
    }
    *(volatile u32*)(uintptr_t)kRouteFlushFlag = 1;  // what the game's function does
    if (!pending) return;                            // the thread works on nothing: it removes a request only after it
    ((void(__cdecl*)())(uintptr_t)kRouteWakeFn)();
    const DWORD start = GetTickCount();
    while (*(volatile u32*)(uintptr_t)kRouteFlushFlag) {
        if (GetTickCount() - start > 250) {
            Log("stability: the route thread did not finish its request within 250 ms of a level change (the queue is cleared anyway)");
            return;
        }
        Sleep(1);
    }
    static int said = 0;
    if (++said <= 5) Log("stability: a level change waited for the route thread (%u requests queued, %u ms)", pending, GetTickCount() - start);
}

extern "C" __attribute__((naked)) void RouteFlushStub() {
    asm volatile(
        ".intel_syntax noprefix\n"
        "pushfd\n"
        "pushad\n"
        "call _RouteFlushWorker\n"
        "popad\n"
        "popfd\n"
        "ret\n"
        ".att_syntax\n");
}

namespace ufx {

bool InstallFasterLoading() {
    const SiteDef& s = kSiteLoaderSleep;
    static const u8 one = 0x01;
    if (BytesMatch(s.va, s.bytes, s.len) && WriteCode(s.va + 5, &one, 1)) {
        Log("stability: the loader thread waits 1 ms instead of 16 between requests");
        return true;
    }
    Log("stability: the loader wait at %08X differs from DP.exe 1.01b, left as it is", s.va);
    return false;
}

bool InstallQteFix() {
    const SiteDef& s = kSiteQteGauge;
    u8* stub = BytesMatch(s.va, s.bytes, s.len) ? AllocStub(32) : nullptr;
    if (!stub) {
        Log("stability: the waggle QTE site at %08X differs from DP.exe 1.01b, left as it is", s.va);
        return false;
    }
    BuildQteGaugeStub(stub, 0x14AFFE0);
    if (!PatchCall(s.va, s.bytes, s.len, stub)) return false;
    Log("stability: the stick-waggle QTE gauge no longer shrinks above 60 FPS");
    return true;
}

bool InstallMotionMarkFix() {
    const SiteDef& s = kSiteMotionMark;
    if (!BytesMatch(s.va, s.bytes, s.len)) {
        Log("stability: the motion marks at %08X differ from DP.exe 1.01b, left as they are", s.va);
        return false;
    }
    if (!WriteCode(s.va, kMotionMarkOnce, s.len)) return false;
    Log("stability: a step or another sound of a motion starts once, not again in every frame above 60 FPS");
    return true;
}

namespace {
float __cdecl MotionEndWorker(const u8* animator, float frame, float end, float step) {
    const u8* motion = *(const u8* const*)(animator + 0x14);
    return MotionEndLimit(*(const u32*)(animator + 0x38) != 0, (*(const u16*)(motion + 0xC) & 0x8000) != 0, frame, end, step);
}

void __attribute__((thiscall)) ClockStepHook(u8* clock) {
    float &speed = *(float*)(clock + 0x47C), &angle = *(float*)(clock + 0x480);
    float &hour = *(float*)(clock + 0x488), &minute = *(float*)(clock + 0x490);
    const float speed0 = speed, angle0 = angle, hour0 = hour, minute0 = minute;
    ((void(__attribute__((thiscall)) *)(u8*))(uintptr_t)kClockStepFn)(clock);
    const float ticks = *(const volatile float*)(uintptr_t)kFrameDeltaVa / 2.0f;  // frames of 1/30 s
    if (!(ticks >= 0.0f && ticks < 30.0f)) return;
    if (*(const u32*)(clock + 0x424) == 1) {
        speed = speed0;
        angle = angle0;
        ClockSwing(angle, speed, ticks);
    }
    if (*(const u32*)(clock + 0x458) != 0 && ClockTurned(hour0, hour, kWildHour) && ClockTurned(minute0, minute, kWildMinute)) {
        hour = ClockWrap(hour0 + kWildHour * ticks);
        minute = ClockWrap(minute0 + kWildMinute * ticks);
    }
}
}  // namespace

bool InstallMotionEndFix() {
    for (const SiteDef& s : kSiteMotionEnd)
        if (!BytesMatch(s.va, s.bytes, s.len)) {
            Log("stability: the end of a motion at %08X differs from DP.exe 1.01b, left as it is", s.va);
            return false;
        }
    u8* stub = AllocStub(64);
    if (!stub) return false;
    BuildMotionEndStub(stub, (u32)(uintptr_t)stub, (u32)(uintptr_t)MotionEndWorker);
    for (const SiteDef& s : kSiteMotionEnd)
        if (!PatchCall(s.va, s.bytes, s.len, stub)) return false;
    Log("stability: a motion that is over holds its pose, no trembling above 60 FPS");
    return true;
}

bool InstallClockFix() {
    const SiteDef& s = kSiteClockStep;
    if (!BytesMatch(s.va, s.bytes, s.len)) {
        Log("stability: the step of a clock at %08X differs from DP.exe 1.01b, left as it is", s.va);
        return false;
    }
    if (!PatchCall(s.va, s.bytes, s.len, (const void*)ClockStepHook)) return false;
    Log("stability: the pendulums of clocks swing by time, once in two seconds");
    return true;
}

namespace {
volatile u8 g_tvStaticDue = 1;  // read by the stub: the broken TVs take new static in this frame
float g_tvStaticLeft = 0;
}

bool InstallTvStaticFix() {
    const SiteDef& s = kSiteTvStatic;
    if (!BytesMatch(s.va, s.bytes, s.len)) {
        Log("stability: the static of a broken TV at %08X differs from DP.exe 1.01b, left as it is", s.va);
        return false;
    }
    u8* stub = AllocStub(32);
    if (!stub) return false;
    BuildTvStaticStub(stub, (u32)(uintptr_t)stub, (u32)(uintptr_t)&g_tvStaticDue, s.bytes, s.va);
    if (!PatchJump(s.va, s.bytes, s.len, stub)) return false;
    Log("stability: the static of a broken TV changes 30 times a second");
    return true;
}

namespace {
volatile float g_menuStageHeight = kMenuStageHeight;  // read by the game's own instruction
}

bool InstallMenuStageFix() {
    const SiteDef& s = kSiteMenuStage;
    if (!BytesMatch(s.va, s.bytes, s.len)) {
        Log("stability: the stage of the pause menu at %08X differs from DP.exe 1.01b, left as it is", s.va);
        return false;
    }
    u8 code[6] = {0xD9, 0x05};
    const u32 at = (u32)(uintptr_t)&g_menuStageHeight;
    for (int i = 0; i < 4; ++i) code[2 + i] = (u8)(at >> (8 * i));
    if (!WriteCode(s.va, code, s.len)) return false;
    Log("stability: the stage of the pause menu stands nearer to zero, York does not tremble on it");
    return true;
}

bool InstallSteadyTv() {
    const SiteDef& s = kSiteTvPicture;
    if (!BytesMatch(s.va, s.bytes, s.len)) {
        Log("stability: the picture of a TV at %08X differs from DP.exe 1.01b, left as it is", s.va);
        return false;
    }
    if (!WriteCode(s.va, kTvFirstPicture, s.len)) return false;
    Log("stability: the picture of a TV stands still");
    return true;
}

bool InstallSuitFliesFix() {
    for (const SiteDef& s : kSiteSuitFlies)
        if (!BytesMatch(s.va, s.bytes, s.len)) {
            Log("stability: the flies' step at %08X differs from DP.exe 1.01b, left as it is", s.va);
            return false;
        }
    u8* stub[2] = {AllocStub(16), AllocStub(16)};
    if (!stub[0] || !stub[1]) return false;
    for (int i = 0; i < 2; ++i) {
        const SiteDef& s = kSiteSuitFlies[i];
        BuildThenTimesDelta(stub[i], s.bytes, 0x14AFFE0);
        if (!PatchCall(s.va, s.bytes, s.len, stub[i])) return false;
    }
    Log("stability: the flies round a dirty suit fly by time, as at 60 FPS");
    return true;
}

bool InstallDartSpinFix() {
    for (const SiteDef& s : kSiteDartSpin)
        if (!BytesMatch(s.va, s.bytes, s.len)) {
            Log("stability: the dart's spin at %08X differs from DP.exe 1.01b, left as it is", s.va);
            return false;
        }
    for (int i = 0; i < 5; ++i)
        if (!WriteCode(kSiteDartSpin[i].va, kDartStraight[i], kSiteDartSpin[i].len)) return false;
    Log("stability: a dart in flight points where it flies: it does not tumble above 60 FPS and does not spin about its own axis");
    return true;
}

bool InstallStability() {
    bool any = false;
    if (g_cfg.fasterLoading) any = InstallFasterLoading() || any;
    if (g_cfg.serialSetThread) {
        const SiteDef& s = kSiteSetThreadWake;
        if (PatchCall(s.va, s.bytes, s.len, (const void*)SetThreadSerialStub)) {
            Log("stability: the main thread waits for SetThread's turn right after waking it (objects are built in that turn, not during the update)");
            any = true;
        } else {
            Log("stability: the SetThread wake at %08X differs from DP.exe 1.01b, left as it is", s.va);
        }
    }
    if (g_cfg.routeFlushWait && BytesMatch(kSiteRouteFlushFn.va, kSiteRouteFlushFn.bytes, kSiteRouteFlushFn.len)) {
        const bool a = PatchCall(kSiteRouteFlush1.va, kSiteRouteFlush1.bytes, kSiteRouteFlush1.len, (const void*)RouteFlushStub);
        const bool b = PatchCall(kSiteRouteFlush2.va, kSiteRouteFlush2.bytes, kSiteRouteFlush2.len, (const void*)RouteFlushStub);
        Log("stability: a level change waits for the route thread (%d of 2 places)", (int)a + (int)b);
        any = any || a || b;
    }
    // the stick-waggle QTE counts each swap as at 60 FPS (above 60 the frame delta made every swap count less)
    if (g_cfg.qteFix) any = InstallQteFix() || any;
    if (g_cfg.dartSpinFix) any = InstallDartSpinFix() || any;
    if (g_cfg.suitFliesFix) any = InstallSuitFliesFix() || any;
    if (g_cfg.motionMarkFix) any = InstallMotionMarkFix() || any;
    if (g_cfg.motionEndFix) any = InstallMotionEndFix() || any;
    if (g_cfg.clockFix) any = InstallClockFix() || any;
    if (g_cfg.tvStaticFix) any = InstallTvStaticFix() || any;
    if (g_cfg.menuStageFix) any = InstallMenuStageFix() || any;
    if (g_cfg.steadyTv) any = InstallSteadyTv() || any;
    // The window is not swapped for a white "not responding" ghost while a long load keeps the game thread busy.
    typedef void(WINAPI * GhostFn)();
    if (GhostFn ghost = (GhostFn)(void*)GetProcAddress(GetModuleHandleW(L"user32.dll"), "DisableProcessWindowsGhosting")) ghost();
    if (g_cfg.nanTrapGuard) {
        const SiteDef& s = kSiteNanTrap;
        if (!BytesMatch(s.va, s.bytes, s.len)) {
            Log("stability: the NaN trap at %08X differs from DP.exe 1.01b (already patched by another mod?), not guarded", s.va);
        } else if (u8* stub = AllocStub(32)) {
            BuildNanTrapGuard(stub, (u32)(uintptr_t)stub, (u32)(uintptr_t)NanTrapWorker, kNanTrapNumber);
            if (PatchJump(s.va, s.bytes, s.len, stub)) {
                Log("stability: NaN trap guarded (an angle that is not a number gives 0 and a log line instead of a freeze)");
                any = true;
            }
        }
    }
    if (g_cfg.pinAudio || g_cfg.pinFpu) any = true;  // done per frame (StabilityFrame)
    return any;
}

// Once a minute: free address space and its largest block. A 32-bit game runs out of address space long before RAM; the
// line shows whether a crash late in a session was memory (docs/crashes/05).
void MemoryLine() {
    static DWORD last = 0;
    const DWORD now = GetTickCount();
    if (last && now - last < 60000) return;
    last = now ? now : 1;
    MEMORYSTATUSEX ms;
    ms.dwLength = sizeof(ms);
    if (!GlobalMemoryStatusEx(&ms)) return;
    SIZE_T largest = 0;
    MEMORY_BASIC_INFORMATION mbi;
    for (uintptr_t a = 0x10000; a < (uintptr_t)UserAddressEnd() && VirtualQuery((const void*)a, &mbi, sizeof(mbi)) == sizeof(mbi);) {
        if (mbi.State == MEM_FREE && mbi.RegionSize > largest) largest = mbi.RegionSize;
        const uintptr_t next = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
        if (next <= a) break;
        a = next;
    }
    Log("memory: %u MB of %u MB address space free, largest block %u MB", (unsigned)(ms.ullAvailVirtual >> 20),
        (unsigned)(ms.ullTotalVirtual >> 20), (unsigned)(largest >> 20));
    // below these the next big allocation (a texture, a level) can fail: the game then crashes or loops without a word
    const bool low = (ms.ullAvailVirtual >> 20) < 300 || (largest >> 20) < 64;
    if (low && !g_memLow) Log("memory: running low; the player is asked to save and restart");
    g_memLow = low;
}

void StabilityFrame() {
    MemoryLine();
    LargeAddressFrame();
    g_tvStaticDue = TimeAgain(g_tvStaticLeft, *(const volatile float*)(uintptr_t)kFrameDeltaVa, kStaticEvery);
    if (g_cfg.pinAudio && !g_audioPinned && g_pinTries < 600) {  // the sound engine exists by the first frame; ten seconds of tries at most
        ++g_pinTries;
        const bool x2 = Pin(L"XAudio2_7.dll"), xact = Pin(L"xactengine3_7.dll");
        if (x2 || g_pinTries == 600) {
            g_audioPinned = true;
            Log("stability: sound libraries pinned in memory: XAudio2_7.dll %s, xactengine3_7.dll %s", x2 ? "yes" : "not loaded",
                xact ? "yes" : "not loaded");
        }
    }
    if (g_cfg.pinFpu) {
        const u16 cw = ControlWord();
        if (cw & 0x0300) {  // precision control other than 24 bits
            if (!g_fpuSaid) {
                g_fpuSaid = true;
                Log("stability: the main thread's x87 precision was %s (control word %04X): set to 24 bits as Direct3D 9 does",
                    (cw & 0x0300) == 0x0300 ? "64 bits" : "53 bits", cw);
            }
            SetControlWord((u16)(cw & ~0x0300));
        }
    }
}

}  // namespace ufx
