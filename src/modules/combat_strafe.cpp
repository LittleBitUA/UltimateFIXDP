// Combat strafe, restored. On the console a shoulder button edge during lock-on made York sidestep; the PC code lost it.
// A bridge at the tail of the player update runs a worker with the player object. The worker watches LB and RB of the
// pad data the game is given, and on a new press, when the lock-on flag and the capability allow it, asks the player
// state machine for the strafe state (9 left, 0Ah right). The idea and the addresses come from the ZachFix analysis.
// Known conflict: the edges are not filtered against the bindings, and both shoulder buttons are bound in both layouts (the
// game's: LB aim, RB fire; TriggerFire: L1 run, R1 hold breath and lock-on). So a press of LB/L1 (left) or RB/R1 (right) while
// locked on also sidesteps. Filtering the bound buttons would leave no strafe at all, so the conflict stays (the menu text says so).
#include "../base.h"
#include "../sites.h"
#undef near
#include "../netbody.h"
#include "../stubs.h"
#include "../lab_dsb.h"

namespace ufx {
bool PadIsRawSony(unsigned id);  // sony_layout.cpp
namespace {

typedef unsigned(__stdcall* CapabilityFn)(unsigned capability);
typedef void(__attribute__((thiscall)) * StateChangeFn)(void* player, int state);

unsigned g_prevShoulders = 0;
volatile int g_poseRequest = 0;  // 0 none, n = state n-1
typedef void(__attribute__((thiscall)) * StateChangeFn2)(void* player, int state);
typedef void(__cdecl* DefaultMotionFn)();
typedef void(__attribute__((fastcall)) * ApplyMotionFn)(void* player);

// Puts the player into `state` the way the game itself does it: blend length, state change, default motion, apply.
void PoseTick(void* player) {
    int r = g_poseRequest;
    if (!r) return;
    g_poseRequest = 0;
    u8* mgr = *(u8**)(uintptr_t)kGameManagerPtrVa;
    if (!mgr || (mgr[0x8CA12] != 0 && mgr[0x8CA12] != 4) || mgr[0x8CA12] != mgr[0x8CA13]) { Log("pose: this playable character has no pose change, skipped"); return; }
    int state = r - 1;
    if (r >= 1000) {  // the state of the weapon York holds: the item table is a pointer at CGame+835000h, 0DCh per entry, class at +6Dh
        int item = *(volatile int*)(mgr + 0x98E48);
        u8* items = *(u8**)(mgr + 0x835000);
        if (item < 0 || item > 0x400 || !items || (uintptr_t)items < 0x10000) { Log("pose: no weapon in hand, skipped"); return; }
        int cls = *(volatile u8*)(items + item * 0xDC + 0x6D);
        // weapon class -> player state (FUN_0044D520)
        static const struct { int cls; int state; } map[] = {{1, 0x14}, {2, 0x16}, {3, 0x18}, {4, 0x1A}, {5, 0x1E}, {6, 0x20},
                                                               {7, 0x24}, {8, 0x28}, {9, 0x2A}, {10, 0x2B}, {11, 0x26}};
        state = -1;
        for (const auto& m : map)
            if (m.cls == cls) state = m.state;
        Log("pose: weapon item %d, class %d -> state %d", item, cls, state);
        if (state < 0) return;
    }
    if (state < 0 || state > 0x2B) return;
    if (*(volatile u32*)(uintptr_t)kGameplayModeVa != 3) return;              // open-world gameplay only
    if (*(volatile u32*)(uintptr_t)kActionGateVa & 0x268) return;             // the state handlers must be running
    if (*(volatile u32*)(uintptr_t)kEventModeVa & 0x80000000u) return;        // not in a cutscene
    *(volatile float*)((u8*)player + 0x644) = state == 0 ? 0.0f : 8.0f;       // blend length of the new motion
    ((StateChangeFn2)(uintptr_t)kStateChangeFn)(player, state);
    ((DefaultMotionFn)(uintptr_t)kDefaultMotionFn)();
    ((ApplyMotionFn)(uintptr_t)kApplyMotionFn)(player);
    Log("pose: player state %d requested", state);
}

volatile u32 g_playerObject = 0;  // the player object of the last update

// ---- Photo mode: any body motion with a held frame, and the face on its own (EXPERIMENTAL, from static analysis) ----
// The actor keeps its animators inside itself: the main one at +178h (motion +18Ch, time in frames +194h), the speed of all of
// them at +1F8h. FUN_006C0480 (thiscall, ret 14h) starts a motion given by pointer; FUN_006B2BE0 gives the pointer of a
// resident motion by its resource id (0 when it is not loaded: only sets the game keeps in memory are offered).
// The face is bones driven by 50 weights a frame; the engine hands them to the actor's virtual slot +68h (CPlayer: the pointer
// at 776864h, FUN_00410210, thiscall(float* w, int n), ret 8) before it adds the blink (scaled by w[0], -1 = none) and the eye
// darts (scaled by w[1]). The slot is wrapped: the chosen channels are written there, which leaves the body's motion alone.
constexpr u32 kPlayerVtable = 0x7767FC, kPlayerFaceSlot = 0x776864, kFaceWeightsFn = 0x410210;
constexpr u32 kResourceMgrFn = 0x4051F0, kMotionByIdFn = 0x6B2BE0, kPlayMotionFn = 0x6C0480;
typedef void*(__cdecl* ResourceMgrFn)();
typedef void*(__attribute__((thiscall)) * MotionByIdFn)(void* mgr, int id, int one);
typedef void(__attribute__((thiscall)) * PlayMotionFn)(void* actor, void* motion, float startFrame, float blendFrames, int keepIfSame, int mode);
typedef void(__attribute__((thiscall)) * FaceWeightsFn)(void* actor, float* weights, int count);
const struct { u16 first, last; } kBodySets[4] = {{0x2413, 0x2554}, {0x2557, 0x25DC}, {0x2CD6, 0x2DC9}, {0x2861, 0x2898}};
FaceWeightsFn r_faceWeights = nullptr;
void* g_photoMotion = nullptr;  // the motion the photo mode put on York
int g_photoMotionKey = -1;      // set * 1000 + number it was chosen by
int g_photoReplays = 0;

void PhotoFaceApply(float* w, int n);
void __attribute__((thiscall)) H_FaceWeights(void* actor, float* w, int n) {
    r_faceWeights(actor, w, n);
    static bool told = false;
    if (!told && (u32)(uintptr_t)actor == g_playerObject) {
        told = true;
        Log("photo face: the face weights of York pass the hook (%d channels)", n);
    }
    if ((u32)(uintptr_t)actor != g_playerObject || !w || n < 4 || n > 64) return;
    if (g_cfg.photoFaceTarget != 0) return;  // the page's face goes to the doll
    PhotoFaceApply(w, n);
}
void PhotoFaceApply(float* w, int n) {
    if (!g_cfg.photoFaceOn && !g_cfg.photoNoBlink) return;
    if (g_cfg.photoFaceOn) {
        if (!g_cfg.photoFaceAdd)  // the page's face stands alone: the game's own face of this frame is cleared
            for (int i = 2; i < n; ++i) w[i] = 0.f;
        for (int i = 0; i < 58; ++i)  // the buffer has 64 floats; channels past n reach poses the game's data never use
            if (g_cfg.photoFaceW[i]) w[i + 2] += (float)g_cfg.photoFaceW[i] / 100.f;
    }
    if (g_cfg.photoNoBlink) {
        w[0] = -1.f;
        w[1] = 0.f;
    }
}

// While the photo mode holds a motion on York, the game's own requests to play another are left out. The log of 0.7.10-test5
// showed the idle state putting its motion back every frame (100 times in 0.6 s) and nothing of ours on the screen. The two
// "play" slots of the player's virtual table (+50h by resource id, +54h by pointer; both thiscall with 5 stack words, ret 14h)
// are wrapped; ours goes straight to the engine (FUN_006C0480) and is not affected.
constexpr u32 kPlayerPlayByIdSlot = 0x77684C, kPlayerPlayByPtrSlot = 0x776850, kPlayByIdFn = 0x417650, kPlayByPtrFn = 0x4174C0;
typedef u32(__attribute__((thiscall)) * PlaySlotFn)(void* actor, u32 a, u32 b, u32 c, u32 d, u32 e);
PlaySlotFn r_playById = nullptr, r_playByPtr = nullptr;
int g_photoBlocked = 0;
bool PhotoHoldsMotion(void* actor) { return g_photoMotion && (u32)(uintptr_t)actor == g_playerObject; }
u32 __attribute__((thiscall)) H_PlayById(void* actor, u32 a, u32 b, u32 c, u32 d, u32 e) {
    if (PhotoHoldsMotion(actor)) {
        ++g_photoBlocked;
        return 0;
    }
    return r_playById(actor, a, b, c, d, e);
}
u32 __attribute__((thiscall)) H_PlayByPtr(void* actor, u32 a, u32 b, u32 c, u32 d, u32 e) {
    if (PhotoHoldsMotion(actor)) {
        ++g_photoBlocked;
        return 0;
    }
    return r_playByPtr(actor, a, b, c, d, e);
}

void PhotoAnimTick(void* player) {
    u8* p = (u8*)player;
    if (*(volatile u32*)p != kPlayerVtable) return;  // York, Zach and the others of the player class only
    const int no = g_cfg.photoBodyNo;
    if (!no) {
        if (g_photoMotion) {  // back to the game's own motions
            g_photoMotion = nullptr;
            g_photoMotionKey = -1;
            *(volatile float*)(p + 0x1F8) = 1.f;
            g_poseRequest = 1;  // state 0, calm: PoseTick runs right after this in the next update
            Log("photo motion: off, York's own motions again (%d of the game's own motions left out, %d put back over one)", g_photoBlocked, g_photoReplays);
            g_photoReplays = 0;
            g_photoBlocked = 0;
        }
        return;
    }
    if (*(volatile u32*)(uintptr_t)kGameplayModeVa != 3 || (*(volatile u32*)(uintptr_t)kEventModeVa & 0x80000000u)) return;
    const u32 state = *(volatile u32*)(p + 0x654);
    if (state == 0x87 || state == 0x88) return;  // at the wheel
    const int set = g_cfg.photoBodySet & 3, key = set * 1000 + no;
    if (key != g_photoMotionKey) {
        g_photoMotionKey = key;
        g_photoMotion = nullptr;
        int id = kBodySets[set].first + no - 1;
        if (id > kBodySets[set].last) id = kBodySets[set].last;
        void* mgr = ((ResourceMgrFn)(uintptr_t)kResourceMgrFn)();
        u8* m = mgr ? (u8*)((MotionByIdFn)(uintptr_t)kMotionByIdFn)(mgr, id, 1) : nullptr;
        const u8* cur = *(u8* volatile*)(p + 0x18C);
        if (!m || (uintptr_t)m < 0x10000) {
            Log("photo motion: resource %04X is not in memory here, skipped", id);
            return;
        }
        const int bones = *(const u16*)(m + 8), frames = *(const u16*)(m + 0xA);
        if (cur && (uintptr_t)cur > 0x10000 && *(const u16*)(cur + 8) != bones) {
            Log("photo motion: resource %04X has %d bones, York's motion has %d, skipped", id, bones, *(const u16*)(cur + 8));
            return;
        }
        ((PlayMotionFn)(uintptr_t)kPlayMotionFn)(player, m, 0.f, 0.f, 0, 0);
        g_photoMotion = m;
        Log("photo motion: resource %04X on York (%d frames, %s; player state %u)", id, frames,
            (*(const u16*)(m + 0xC) & 0x8000) ? "loops" : "plays once", state);
    }
    if (!g_photoMotion) return;
    if (*(void* volatile*)(p + 0x18C) != g_photoMotion) {  // a state handler put its own motion back
        ((PlayMotionFn)(uintptr_t)kPlayMotionFn)(player, g_photoMotion, 0.f, 0.f, 0, 0);
        if (++g_photoReplays <= 3 || g_photoReplays == 100) Log("photo motion: the game replaced the motion, put back (%d so far, state %u)", g_photoReplays, state);
    }
    if (g_cfg.photoPlay) {
        *(volatile float*)(p + 0x1F8) = 1.f;
    } else {
        const int frames = *(const u16*)((const u8*)g_photoMotion + 0xA);
        *(volatile float*)(p + 0x194) = frames > 1 ? (float)(frames - 1) * (float)g_cfg.photoFrame / 100.f : 0.f;
        *(volatile float*)(p + 0x1F8) = 0.f;  // nothing advances: the frame of the slider stays
    }
}

// ---- Mission lab ([Debug] MissionLab=1): the first experiment for a mission creator (from static analysis, untested) ----
// The game's event scripts are DSB buffers in 384 slots (0BE06A0h, 10h each; +4 = the buffer). An event is found by the number
// inside the buffer, not by a file name, so a buffer of the mod's own with a free number (900) can be registered with the
// game's loader FUN_0070DD40 (thiscall on CEvCore [0BD9FE8h]: buffer, tag; ret 8; it relocates the name pointers in place, so
// it gets a fresh writable copy that is never freed) and started with CEvent::RunEvent FUN_0043C140 (thiscall on CEvent
// [0BD9E58h]: group 0, script, event, 0, 0, flags; ret 18h). Numpad 7 runs event 3 of that script: fade out, wait, fade in.
constexpr u32 kEvCorePtrVa = 0xBD9FE8, kEventPtrVa = 0xBD9E58, kEvSlotsVa = 0xBE06A0, kEvProcessesVa = 0xBDBEE0;
constexpr u32 kEvLoadFn = 0x70DD40, kRunEventFn = 0x43C140, kMovieFlagVa = 0x8A721C, kEventBlockVa = 0x1470F24;
typedef u32(__attribute__((thiscall)) * EvLoadFn)(void* core, void* buffer, u32 tag);
typedef int(__attribute__((thiscall)) * RunEventFn)(void* event, u32 group, u32 script, u32 id, int a, u32 b, int flags);
u8* g_labBuf = nullptr;
int g_labGiveItem = 100, g_labGiveCount = 1;  // what the first answer gives (Cherry Pie for the lab's own talk)
bool g_labGiftSeen = false;                   // the running event reached its "give" branch
bool g_talkPartnerSet = false;   // CGame+8C57Ch holds the doll for a talk; g_talkPartnerOld is the game's own value
u32 g_talkPartnerOld = 0;
bool g_labCallArmed = false;      // this talk has made a call of its own (the core's last target is no longer the talk before's)
bool g_labGiftWatch = false;                  // the running event is a talk whose first answer gives the item
int g_labPid = -1;
u32 g_labFrames = 0;

bool LabRegistered() {
    if (!g_labBuf) return false;
    for (int i = 0; i < 384; ++i)
        if (*(u8* volatile*)(uintptr_t)(kEvSlotsVa + i * 0x10 + 4) == g_labBuf) return *(const u32*)(g_labBuf + 8) == 11;
    return false;
}
bool LabRegister() {
    static const u8 kLoad[8] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08, 0x89, 0x4D}, kRun[8] = {0x83, 0xEC, 0x18, 0x66, 0x8B, 0x54, 0x24, 0x20};
    if (!BytesMatch(kEvLoadFn, kLoad, 8) || !BytesMatch(kRunEventFn, kRun, 8)) {
        Log("lab: the event functions differ from DP.exe 1.01b, nothing done");
        return false;
    }
    u8* core = *(u8* volatile*)(uintptr_t)kEvCorePtrVa;
    if (!core || *(volatile u32*)(core + 0xAEC) != kEvSlotsVa) {  // the slot table is bound when the game's events start up
        Log("lab: the event system is not ready yet (core %08X)", (u32)(uintptr_t)core);
        return false;
    }
    u8* buf = (u8*)VirtualAlloc(nullptr, kLabDsbSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);  // never freed: threads point into it
    if (!buf) return false;
    for (u32 i = 0; i < kLabDsbSize; ++i) buf[i] = kLabDsb[i];
    const u32 slot = ((EvLoadFn)(uintptr_t)kEvLoadFn)(core, buf, 4) & 0xFFFFu;
    if (slot == 0xFFFFu) {
        Log("lab: the game has no free script slot");
        return false;
    }
    g_labBuf = buf;
    Log("lab: script %u registered in slot %u (buffer %08X, %u bytes, %u events)", kLabDsbNo, slot, (u32)(uintptr_t)buf, kLabDsbSize, kLabDsbEventCount);
    return true;
}
// The process running one of our events, -1 when none: its event record (+48h) lies inside our buffer
int LabProcess() {
    if (!g_labBuf) return -1;
    for (int i = 0; i < 32; ++i) {
        const u8* p = (const u8*)(uintptr_t)(kEvProcessesVa + i * 0x54);
        const u8* rec = *(const u8* volatile*)(p + 0x48);
        if (*(volatile int*)(p + 8) != -1 && rec >= g_labBuf && rec < g_labBuf + kLabDsbSize) return i;
    }
    return -1;
}
void LabTick(void* player) {
    if (!player) return;
    if (g_labPid != -1) {  // one of ours was started: say when it is over
        ++g_labFrames;
        // The item of the first answer: the script's own give command (84h) gave nothing in the mod's events, so the mod
        // watches the game's event threads (00BDC960h, 80 x C4h, +18h in use, +14h -> u16 script, u16 event) for the
        // branch of the first answer and gives the item itself, with the game's give call, when the event is over.
        for (int i = 0; i < 80 && !g_labGiftSeen; ++i) {
            const u8* t = (const u8*)(uintptr_t)(0xBDC960 + i * 0xC4);
            if (!*(volatile u32*)(t + 0x18)) continue;
            const u16* rec = *(const u16* volatile*)(t + 0x14);
            if (rec && (uintptr_t)rec > 0x10000 && !IsBadReadPtr(rec, 4) && rec[0] == kLabDsbNo && (rec[1] == kMsEvYesGift || rec[1] == kLabEvTakeGift))
                g_labGiftSeen = true;
        }
        if (LabProcess() < 0 && g_labGiftWatch) {
            // second sign: the last event a script called (opcode 0Bh keeps its target in the event core, +0Ch..+13h)
            Log("lab: talk over: the first answer's branch %s", g_labGiftSeen ? "was seen" : "was not seen");
            const bool yes = g_labGiftSeen;
            g_labGiftSeen = false;
            g_labGiftWatch = false;
            if (MissionActive()) MissionTalkOver(yes);  // the quest runner gives its own rewards and moves to the next step
            else if (yes && g_labGiveItem > 0) {
                const int r = GiveItemNow(g_labGiveItem, g_labGiveCount);
                Log("lab: the first answer was picked: item %d x %d given by the mod (the game answered %d)", g_labGiveItem, g_labGiveCount, r);
                ShowNotice(r == -3 ? L"Предмет пішов у сховище" : L"Отримано предмет", r == -3 ? L"The item went to the storage" : L"Item obtained",
                           L"Дивіться інвентар.", L"See the inventory.", 4);
            }
        }
        if (LabProcess() < 0 && g_talkPartnerSet) {
            u8* game = *(u8* volatile*)(uintptr_t)kGameManagerPtrVa;
            if (game) *(volatile u32*)(game + 0x8C57C) = g_talkPartnerOld;
            g_talkPartnerSet = false;
        }
        if (LabProcess() < 0) {
            Log("lab: the event is over after %u player updates", g_labFrames);
            if (!MissionActive()) ShowNotice(L"Лабораторія місій: подія завершилась", L"Mission lab: the event is over", L"Власний скрипт мода відпрацював у грі.",
                       L"The mod's own script ran in the game.", 4);
            g_labPid = -1;
        } else if (g_labFrames == 3600) {
            Log("lab: the event is still running after 3600 player updates");
        }
    }
    if (!g_cfg.missionLab) return;  // the Numpad keys are the lab's; the mission editor runs its events itself
    static bool held = false;
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    // Numpad 7 = the smallest event (a fade), Numpad 8 = a line in the game's dialogue window with a yes / no choice,
    // Numpad 9 = a mission banner with its sound. 8 and 9 need the lab texts in the game's messages.
    static const int kKeys[3] = {VK_NUMPAD7, VK_NUMPAD8, VK_NUMPAD9};
    // The dialogue is the event without the talk wrappers of COMMON 0_0003 (events 6 and 74): the wrapper looks up the talk
    // partner (FUN_004AC110 on the NPC manager, result to CEvent+3060h) and reads it without a check, so with no resident
    // to talk to it crashed at 004BA360 (0.7.12-test1). The wrapped event (kLabEvTalk) waits for a spawned partner.
    static const u32 kEvents[3] = {kLabEvMin, kLabEvChoice, kLabEvBanner};
    const bool ours = pid == GetCurrentProcessId() && !ui::IsOpen();
    int pick = -1;
    bool down = false;
    for (int k = 0; k < 3; ++k)
        if (ours && (GetAsyncKeyState(kKeys[k]) & 0x8000)) {
            down = true;
            if (pick < 0) pick = k;
        }
    const bool hit = down && !held;
    held = down;
    if (!hit) return;
    // Ctrl + Numpad 8: the same lines through the game's own talk wrappers (COMMON 0_0003 events 6 and 74: event mode 1, the
    // framed dialogue). The wrapper takes the talk partner from the process's actor (+30h, RunEvent's fifth argument) and
    // crashed on a missing one (004BA360); the actor 7F64h is the game's own "no partner" case (00439A00), so that is given.
    const bool framed = false;  // (0.7.12-test12 tried it on Ctrl: 7F64h without an object in CGame+8C57Ch crashed at 00417F8B)
    const u32 event = framed ? kLabEvTalk : kEvents[pick];
    const u32 actor = framed ? 0x7F64u : 0u;
    if (event != kLabEvMin && !LabTextsIn()) {
        Log("lab: event %u needs the lab texts, and they are not in the game's messages (see the lab: lines at the start)", event);
        ShowNotice(L"Лабораторія місій: немає текстів", L"Mission lab: no texts", L"Тексти лабораторії не додано до повідомлень гри. Деталі в ufx.log.",
                   L"The lab texts were not added to the game's messages. See ufx.log.", 5);
        return;
    }
    if (g_labPid != -1) {
        Log("lab: Numpad 7 while the event still runs, ignored");
        return;
    }
    const u8* ev = *(const u8* volatile*)(uintptr_t)kEventPtrVa;
    const u32 mode = *(volatile u32*)(uintptr_t)kGameplayModeVa;
    if (!ev || mode != 3 || (*(volatile u32*)(ev + 0x44) & 0x40000) || *(volatile u32*)(ev + 0x34) || (*(volatile u32*)(uintptr_t)kEventModeVa & 0x80000000u) ||
        (*(volatile u32*)(uintptr_t)kMovieFlagVa & 0x80000000u) || *(volatile u32*)(uintptr_t)kEventBlockVa) {
        Log("lab: not now (gameplay mode %u, event %08X: needs free play outside any scene or video)", mode, (u32)(uintptr_t)ev);
        ShowNotice(L"Лабораторія місій: не зараз", L"Mission lab: not now", L"Потрібна вільна гра: не сцена, не відео, не меню.",
                   L"It needs free play: no scene, no video, no menu.", 4);
        return;
    }
    if (!LabRegistered() && !LabRegister()) return;
    const int r = ((RunEventFn)(uintptr_t)kRunEventFn)((void*)ev, 0, kLabDsbNo, event, 0, actor, 0);
    Log("lab: RunEvent(script %u, event %u, actor %04X) returned %d; our process slot %d", kLabDsbNo, event, actor, r, LabProcess());
    if (r == -1) {
        ShowNotice(L"Лабораторія місій: гра відмовила", L"Mission lab: the game refused", L"RunEvent повернув -1. Деталі в ufx.log.", L"RunEvent returned -1. See ufx.log.", 5);
        return;
    }
    g_labPid = r;
    g_labFrames = 0;
}

// Logs every change of the player state (Debug.TraceStates=1): the labelled table that static analysis cannot give.
void __cdecl StateTrace(void* player, int newState) {
    if (!g_cfg.traceStates || !player) return;
    static int budget = 600;
    if (budget <= 0) return;
    --budget;
    u8* mgr = *(u8**)(uintptr_t)kGameManagerPtrVa;
    int weapon = mgr ? *(volatile int*)(mgr + 0x98E48) : -1;
    Log("player state: %d -> %d (motion %08X, weapon item %d)", *(volatile int*)((u8*)player + 0x654), newState,
        *(volatile u32*)((u8*)player + 0x628), weapon);
}
volatile int g_suitRequest = 0;
bool g_suitAvailable = false;

typedef void(__attribute__((thiscall)) * SuitChangeFn)(void* manager, int suit, int variant);

// Applies a pending costume request from the game thread, from the player update (esi = the player object).
void SuitTick(void* player) {
    int v = g_suitRequest;
    if (!v || !g_suitAvailable) return;
    g_suitRequest = 0;
    if (v < 1 || v > 10) return;
    if (v == 2) {  // the add-on pack slot: only when an add-on suit is installed, otherwise the loader waits for a file that is not there
        WIN32_FIND_DATAW fd;
        wchar_t pattern[MAX_PATH];
        lstrcpyW(pattern, g_paths.gameDir);
        lstrcatW(pattern, L"ADDON\\SUIT*.DLC");
        HANDLE h = FindFirstFileW(pattern, &fd);
        if (h == INVALID_HANDLE_VALUE) {
            Log("suit: suit 2 is the add-on slot and no add-on suit is installed, skipped");
            return;
        }
        FindClose(h);
    }
    u8* mgr = *(u8**)(uintptr_t)kGameManagerPtrVa;
    if (!mgr) { Log("suit: no game manager yet"); return; }
    int kind = mgr[0x8CA12];
    Log("suit: request %d, playable kind %d/%d, wearing suit %d variant %d, set %d", v, kind, mgr[0x8CA13], mgr[0x8C5E4], mgr[0x8C5E5],
        g_cfg.photoSuitSet);
    if (kind != mgr[0x8CA13] || (kind != 0 && kind != 4)) { Log("suit: this playable character has no costume change, skipped"); return; }
    // the suit digit: York has the sets 1 and 3, Zach (kind 4) the sets 1, 2 and 3 (the third has only its first variant)
    int set = g_cfg.photoSuitSet < 1 ? 1 : g_cfg.photoSuitSet;
    int digit = 1;
    if (kind == 0) digit = set >= 2 ? 3 : 1;
    else digit = set > 3 ? 3 : set;
    if (kind == 4 && digit == 3) v = 1;
    if (mgr[0x8C5E4] == digit && mgr[0x8C5E5] == v) { Log("suit: already wearing it"); return; }
    u8* p = (u8*)player;
    if (*(volatile u32*)(p + 0x1C) & 8) {                         // busy: let the engine apply it when it can
        mgr[0x8C5E6] = (u8)digit;
        mgr[0x8C5E7] = (u8)v;
        *(volatile u32*)(p + 0x1C) |= 0x2000000;
        Log("suit: request %d handed to the engine (the player is busy)", v);
        return;
    }
    ((SuitChangeFn)(uintptr_t)kSuitChangeFn)(mgr, digit, v);
    Log("suit: %s now wears suit %d variant %d", kind == 4 ? "Zach" : "York", digit, v);
}

volatile bool g_triggerLayout = false;  // aim and fire are on the trigger buttons: the trigger axis must not reach the game as well

// The pad layout with aim and fire on the triggers: the four binding globals are rewritten. Behind the wheel the car reads the
// same actions: "aim" (held bit 40h) is its brake and reverse, "attack" (bit 80h) its gas (FUN_0054BFC0 and its two
// sisters; the action functions FUN_0070AAF0 and FUN_0070ABA0 ask for the bindings BE5904h and BE58FCh). With TriggerDrive all
// four move in the car too. Run and hold breath sit on the trigger axis in the game's layout (configJ.cnf: codes 31h and
// 32h), and the axis is kept from the game while the layout is on (stick_profile.cpp), so up to 0.7.20 they were dead behind
// the wheel: a player had no siren / boost (issue #2). They go to L1 and R1, as on foot.
void LayoutTick(void* player) {
    static bool saved = false;
    static u32 orig[4];
    static int applied = 0;  // 0 the game's, 1 on foot, 2 behind the wheel
    static const u32 va[4] = {kBindAim, kBindAttack, kBindRun, kBindBreath};
    static const u32 triggers[4] = {10, 11, 4, 5};  // aim L2, fire R2, run L1, hold breath R1
    if (!saved) {
        for (int i = 0; i < 4; ++i) orig[i] = *(volatile u32*)(uintptr_t)va[i];
        saved = true;
    }
    bool driving = *(volatile u32*)((u8*)player + 0x654) == 0x87;
    bool padMode = *(volatile u8*)(uintptr_t)kUseJoyVa != 0;  // on the keyboard the bindings are the game's own: the keys map to the same codes
    // An unconverted Sony pad (SonyLayout=0) has L3/R3 on the buttons 10 and 11 the layout binds aim and fire to: the game's layout stays.
    const bool can = padMode && !PadIsRawSony(0);
    const int want = !can ? 0 : driving ? (g_cfg.triggerDrive ? 2 : 0) : (g_cfg.triggerFire ? 1 : 0);
    if (want == applied) return;
    for (int i = 0; i < 4; ++i) *(volatile u32*)(uintptr_t)va[i] = want ? triggers[i] : orig[i];
    applied = want;
    g_triggerLayout = want != 0;
    Log("input: pad layout %s", want == 1 ? "aim L2, fire R2, run L1, hold breath R1" : want == 2 ? "car: brake L2, gas R2, the run and hold breath actions (siren / boost) on L1 and R1" : "the game's");
}

volatile DWORD g_playerTickMs = 0;  // when the player object was last updated: the main menu and the title screen have none


bool g_stepRan = false;  // the player's update has run since the last event update (NetHeldTick)
bool g_held = false;     // the players' step runs from there: a script holds York
DWORD g_dollRanAt = 0;   // when the players' step ran last

void __cdecl StrafeWorker(void* player) {
    g_stepRan = true;
    if (player) { g_playerTickMs = GetTickCount(); g_playerObject = (u32)(uintptr_t)player; }
    if (player) { SuitTick(player); PhotoAnimTick(player); MissionTick(player); DollTick(player); NetHealStep((u8*)player); NetPlaceStep((u8*)player); LabTick(player); PoseTick(player); CheatsTick(player); LayoutTick(player); }
    if (!player || !g_cfg.combatStrafe) return;
    unsigned now = PadButtons() & 0x30;  // buttons 4 (LB) and 5 (RB)
    unsigned rising = now & ~g_prevShoulders;
    g_prevShoulders = now;
    if (!rising) return;
    if (!(*(volatile u32*)((u8*)player + 0x638) & 0x10)) return;          // lock-on flag
    if (!((CapabilityFn)(uintptr_t)kCapabilityFn)(0x2000)) return;        // the player may strafe now
    int state = (rising & 0x10) ? 9 : 0x0A;
    ((StateChangeFn)(uintptr_t)kStateChangeFn)(player, state);
}

}  // namespace

bool TriggerLayoutActive() { return g_triggerLayout; }

// True while a game world is being played (the player is updated): the main menu and the title screen draw through the same final
// composite, but their depth buffer holds no scene.
bool WorldActive() { return g_playerTickMs && (GetTickCount() - g_playerTickMs) < 300; }
// The player object of the last update, for code that runs between the game's updates (the Present hook). A level change frees
// the object while its update was still "a moment ago": a player's crash on leaving the window peek of the hotel, 0.7.17, read
// York's place from freed memory in WaypointFrame (issue #3). So the memory is looked at before the pointer is given out: mapped
// and readable over the fields the mod reads, and still beginning with a virtual table of DP.exe.
u32 PlayerObjectNow() {
    if (!WorldActive()) return 0;
    const u32 p = g_playerObject;
    MEMORY_BASIC_INFORMATION mbi;
    if (p < 0x10000 || (p & 3) || !VirtualQuery((const void*)(uintptr_t)p, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT ||
        (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) || (uintptr_t)mbi.BaseAddress + mbi.RegionSize < (uintptr_t)p + 0xA10)
        return 0;
    const u32 vt = *(volatile u32*)(uintptr_t)p;
    return vt >= 0x0076E000u && vt < 0x00885000u ? p : 0;  // .rdata of DP.exe 1.01b
}

// The class (1..11) of the weapon York holds, or -1: the item table is a pointer at CGame+835000h, 0DCh per entry, class at +6Dh.
int WeaponClassNow() {
    u8* mgr = *(u8**)(uintptr_t)kGameManagerPtrVa;
    if (!mgr || (uintptr_t)mgr < 0x10000) return -1;
    int item = *(volatile int*)(mgr + 0x98E48);
    u8* items = *(u8**)(mgr + 0x835000);
    if (item < 0 || item > 0x400 || !items || (uintptr_t)items < 0x10000) return -1;
    int cls = *(volatile u8*)(items + item * 0xDC + 0x6D);
    return (cls >= 1 && cls <= 11) ? cls : -1;
}

void RequestSuit(int variant) {
    g_suitRequest = variant;
    Log("suit: request %d queued (waiting for the next player update)", variant);
}
void RequestPose(int stateAndOne) { g_poseRequest = stateAndOne; }


// ---- Photo mode: a resident as a doll ---------------------------------------------------------------------------------
// The game itself makes plain characters (CCharacter, object type 13h: no AI, no schedule, nothing in the save) and gives them a
// model: 004B04BC makes one with the object factory FUN_005E7620 (thiscall on 0143C078h: type, 0; ret 8), sets its model with
// FUN_006BE6E0 (model, textures, nodes, 0; ret 10h), ors +DCh with 100400h and plays a motion through its virtual slot +54h.
// The photo page does the same with the model of a resident from the game's NPC list (models at *(CNpcMain+D84h), a record
// of C0h per resident id: 12 outfits of 10h, each u8 set, u8 variant, 2 pad, then the XMD, XPC and XNV resource ids).
constexpr u32 kFactoryThisVa = 0x143C078, kFactoryFn = 0x5E7620, kResLoadFn = 0x40B330, kResObjectFn = 0x6B2C70, kSetModelFn = 0x6BE6E0,
              kFaceLinkFn = 0x40E780, kResEntryFn = 0x40B2F0, kObjDeleteFn = 0x6C5DA0, kObjLookupFn = 0x6C5FD0, kObjMgrPtrVa = 0xBD7670,
              kNpcMainPtrVa = 0x138A760, kDollVtable = 0x770224, kDollFaceSlot = 0x77028C, kNpcIdleMotion = 0x25AA;
// Animals have their own skeletons and motions. Their models are the files of UPDATA/CHARA/07_AN (resource numbers D79h..DB2h); the
// three dogs among them (CAN011, CAN071, CAN081) come with a node file and stand and move in the dogs' set of UPDATA/MOTION/07_ANI,
// AD01G001..AD08G005 (2A3Eh..2A75h, 47 tracks each; a resident's motion has 71). The game's own dog stands in AD01G001 (004C4642).
// A resident's idle on a dog bends it into a person's pose, so a doll of an animal never gets a resident's or York's motion.
constexpr int kAnimalModelFirst = 0xD79, kAnimalModelLast = 0xDB2, kDogMotionFirst = 0x2A3E, kDogMotionLast = 0x2A75;
int g_dollIdleId = kNpcIdleMotion;  // the idle of the doll that stands now: the residents', the dogs', or 0 for none
typedef void*(__attribute__((thiscall)) * FactoryFn)(void* self, u32 type, u32 spawn);
typedef void(__attribute__((thiscall)) * ResLoadFn)(void* game, u32 id, u32 kind, u32 wait);
typedef void*(__attribute__((thiscall)) * ResObjectFn)(void* res, u32 id, u32 flag);
typedef void(__attribute__((thiscall)) * SetModelFn)(void* obj, void* model, void* textures, void* nodes, u32 zero);
typedef void*(__attribute__((thiscall)) * ResEntryFn)(void* game, u32 id);
typedef void(__attribute__((cdecl)) * FaceLinkFn)(void* entry);
typedef void(__attribute__((thiscall)) * ObjDeleteFn)(void* mgr, void* obj);
typedef void*(__attribute__((thiscall)) * ObjLookupFn)(void* mgr, u32 handle);
typedef void*(__attribute__((cdecl)) * ResMgrFn)();
extern void* g_dollMotion;
extern int g_dollMotionKey;
volatile int g_dollRequest = 0;
int g_dollPendingSet = 0, g_dollPendingMotion = 0;
bool g_dollAtOn = false;   // the next doll goes to g_dollAt (x, y, z, heading) instead of in front of York
float g_dollAt[4];
u32 g_dollTalkEvent = kLabEvGift;  // what the E key near the doll runs
u8* g_doll = nullptr;
u32 g_dollHandle = 0;
float g_dollBase[3], g_dollYaw = 0.f;
FaceWeightsFn r_dollFaceWeights = nullptr;

inline float Sinf(float x) { float r; __asm__("fsin" : "=t"(r) : "0"(x)); return r; }
inline float Cosf(float x) { float r; __asm__("fcos" : "=t"(r) : "0"(x)); return r; }
inline u32 Swap32(u32 v) { return (v >> 24) | ((v >> 8) & 0xFF00u) | ((v << 8) & 0xFF0000u) | (v << 24); }
// The model ids of a resident's first outfit; how the list is laid out is checked on Emily (id 6: XMD BDAh, XPC BDCh, XNV BDBh)
bool DollModel(int id, int* xmd, int* xpc, int* xnv) {
    const u8* main = *(u8* volatile*)(uintptr_t)kNpcMainPtrVa;
    if (!main || IsBadReadPtr(main + 0xD84, 4)) return false;
    const u8* list = *(u8* volatile*)(main + 0xD84);
    if (!list || IsBadReadPtr(list, 50 * 0xC0)) return false;
    static int layout = -1;  // bit 0: ids start at 1 without a record 0; bit 1: big-endian
    if (layout < 0) {
        for (int k = 0; k < 4 && layout < 0; ++k) {
            u32 v = *(const u32*)(list + (6 - (k & 1)) * 0xC0 + 4);
            if (k & 2) v = Swap32(v);
            if (v == 0xBDA) layout = k;
        }
        if (layout < 0) {
            const u32* w = (const u32*)(list + 6 * 0xC0);
            Log("doll: the game's NPC model list is not laid out as expected (record 6: %08X %08X %08X %08X), no doll", w[0], w[1], w[2], w[3]);
            return false;
        }
        Log("doll: NPC model list at %08X, layout %d", (u32)(uintptr_t)list, layout);
    }
    const u32* e = (const u32*)(list + (id - (layout & 1)) * 0xC0);
    u32 v[3] = {e[1], e[2], e[3]};
    if (layout & 2)
        for (u32& x : v) x = Swap32(x);
    *xmd = (int)v[0];
    *xpc = (int)v[1];
    *xnv = (int)v[2];
    return *xmd > 0 && *xmd < 0x8000 && *xpc > 0 && *xpc < 0x8000;
}

int g_netSuitRow = 0;  // net partner: the suit the figure wears (a row of the game's suit tables at 008C3380h)
int g_netSuitFailed = -1;  // a row whose model did not load here: the plain suit stands in for it
u8* DollAlive() {
    if (!g_doll || !g_dollHandle) return nullptr;
    void* mgr = *(void* volatile*)(uintptr_t)kObjMgrPtrVa;
    if (!mgr || ((ObjLookupFn)(uintptr_t)kObjLookupFn)(mgr, g_dollHandle) != g_doll || *(volatile u32*)g_doll != kDollVtable) {
        Log("doll: the doll is gone (the game removed it)");
        g_doll = nullptr;
        g_dollHandle = 0;
    }
    return g_doll;
}

// The weapon in the hand of the friend's figure (net co-op): the game's own item object (type 14h), made by FUN_004DEDA0 as for
// the residents (FUN_00479C70). It reads its owner by a bare pointer every frame, so it goes before the figure does.
u8* g_netWeapon = nullptr;
u32 g_netWeaponHandle = 0;
int g_netWeaponItem = 0;
u8* NetWeaponAlive() {
    if (!g_netWeapon) return nullptr;
    void* mgr = *(void* volatile*)(uintptr_t)kObjMgrPtrVa;
    if (!mgr || ((ObjLookupFn)(uintptr_t)kObjLookupFn)(mgr, g_netWeaponHandle) != g_netWeapon) {
        g_netWeapon = nullptr;
        g_netWeaponItem = 0;
    }
    return g_netWeapon;
}
void NetWeaponDrop(const char* why) {
    if (u8* w = NetWeaponAlive()) {
        typedef void(__attribute__((thiscall)) * DetachFn)(void*, void*, const char*, const float*, const float*, const char*, int);
        typedef void(__attribute__((thiscall)) * DeleteSelfFn)(void*);
        if (*(volatile u32*)(w + 0xDC) & 4) ((DetachFn)(uintptr_t)0x6C2880)(w, nullptr, nullptr, nullptr, nullptr, nullptr, 0);
        ((DeleteSelfFn)(uintptr_t)(*(u32* volatile*)w)[0x30 / 4])(w);  // the game's own deferred delete (FUN_006BAB20)
        Log("net partner: the friend's weapon (item %d) is taken away (%s)", g_netWeaponItem, why);
    }
    g_netWeapon = nullptr;
    g_netWeaponItem = 0;
}

// What the friend's figure holds up in its other hand while he shows his catch (net::CatchOf).
u8* g_netCatch = nullptr;
u32 g_netCatchHandle = 0;
int g_netCatchKind = 0;
u8* NetCatchAlive() {
    if (!g_netCatch) return nullptr;
    void* mgr = *(void* volatile*)(uintptr_t)kObjMgrPtrVa;
    if (!mgr || ((ObjLookupFn)(uintptr_t)kObjLookupFn)(mgr, g_netCatchHandle) != g_netCatch) g_netCatch = nullptr;
    return g_netCatch;
}
void NetCatchDrop() {
    if (u8* c = NetCatchAlive()) {
        typedef void(__attribute__((thiscall)) * DetachFn)(void*, void*, const char*, const float*, const float*, const char*, int);
        typedef void(__attribute__((thiscall)) * DeleteSelfFn)(void*);
        if (*(volatile u32*)(c + 0xDC) & 4) ((DetachFn)(uintptr_t)0x6C2880)(c, nullptr, nullptr, nullptr, nullptr, nullptr, 0);
        ((DeleteSelfFn)(uintptr_t)(*(u32* volatile*)c)[0x30 / 4])(c);
    }
    g_netCatch = nullptr;
    g_netCatchKind = 0;
}
void NetHandsDrop(const char* why) {
    NetWeaponDrop(why);
    NetCatchDrop();
}

void DollRemove(const char* why) {
    NetHandsDrop(why);
    u8* doll = DollAlive();
    if (!doll) return;
    void* mgr = *(void* volatile*)(uintptr_t)kObjMgrPtrVa;
    ((ObjDeleteFn)(uintptr_t)kObjDeleteFn)(mgr, doll);
    g_doll = nullptr;
    g_dollHandle = 0;
    g_cfg.dollMoveX = g_cfg.dollMoveY = g_cfg.dollMoveZ = g_cfg.dollTurn = 0;
    Log("doll: removed (%s)", why);
}

// The wardrobe loads every suit of its list as group 5Eh (5FB8C0, by 40B4C0) and when York leaves it all of that group is let go at once
// (6B29E0), whoever else counts on it. A figure in one of those suits stood there with its model gone, and the game crashed. So what a
// figure wears is moved to the costumes' own group (0Ah), in every update: the wardrobe may have been first or come later.
void NetSuitKeep(int row) {
    if (row < 0 || row > 40) return;
    const u8* res = (const u8*)((ResMgrFn)(uintptr_t)kResourceMgrFn)();
    if (!res) return;
    u8* rows = *(u8* volatile*)(res + 0xC);
    const int count = *(volatile const int*)(res + 4);
    const int id[3] = {((const int*)(uintptr_t)0x8C3380)[row], ((const int*)(uintptr_t)0x8C3428)[row], ((const int*)(uintptr_t)0x8C34D0)[row]};
    for (int i = 0; i < 3; ++i) {
        if (!rows || id[i] <= 0 || id[i] >= count) continue;
        volatile u8* group = rows + id[i] * 0x30 + 0x2E;
        if (*group != 0x5E) continue;
        *group = 0xA;
        static int said = 0;
        if (said < 20 && ++said) Log("net partner: suit file %04X is kept for a figure, the wardrobe would have let it go", id[i]);
    }
}

void DollSpawn(u8* player) {
    static const u8 kFactory[8] = {0x6A, 0xFF, 0x68, 0x64, 0x78, 0x76, 0x00, 0x64}, kLoad[8] = {0x8B, 0x44, 0x24, 0x08, 0x8B, 0x4C, 0x24, 0x04},
                    kSet[8] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF, 0x68, 0x5B, 0x87}, kDel[8] = {0x55, 0x8B, 0xEC, 0x51, 0x89, 0x4D, 0xFC, 0x8B},
                    kLink[8] = {0x81, 0xEC, 0x84, 0x00, 0x00, 0x00, 0xA1, 0xCC}, kEntry[8] = {0x8B, 0x44, 0x24, 0x04, 0x50, 0xE8, 0xA6, 0x5E};
    if (!BytesMatch(kFactoryFn, kFactory, 8) || !BytesMatch(kResLoadFn, kLoad, 8) || !BytesMatch(kSetModelFn, kSet, 8) ||
        !BytesMatch(kObjDeleteFn, kDel, 8) || !BytesMatch(kFaceLinkFn, kLink, 8) || !BytesMatch(kResEntryFn, kEntry, 8)) {
        // (0.7.12-test3 also compared the doll's face slot with the game's function here, and the mod's own hook sits in it)
        Log("doll: the game's functions differ from DP.exe 1.01b, nothing done (%d%d%d%d%d%d)", BytesMatch(kFactoryFn, kFactory, 8),
            BytesMatch(kResLoadFn, kLoad, 8), BytesMatch(kSetModelFn, kSet, 8), BytesMatch(kObjDeleteFn, kDel, 8), BytesMatch(kFaceLinkFn, kLink, 8),
            BytesMatch(kResEntryFn, kEntry, 8));
        return;
    }
    int id = g_cfg.photoDollId;
    int xmd = 0, xpc = 0, xnv = -1;
    u32 group = 0xB;
    if (NetCoopOn()) {
        // The friend's figure is York himself: the model, textures and nodes of a row of the game's suit tables (008C3380h,
        // 008C3428h, 008C34D0h, 41 rows), loaded in the game's own costume group (0Ah: the resources
        // survive a door; the object must not, see NetLevelGoes).
        const int row = g_netSuitRow >= 0 && g_netSuitRow < 41 ? g_netSuitRow : 0;
        xmd = ((const int*)(uintptr_t)0x8C3380)[row];
        xpc = ((const int*)(uintptr_t)0x8C3428)[row];
        xnv = ((const int*)(uintptr_t)0x8C34D0)[row];
        group = 0xA;
        id = 100 + row;
        if (xmd < 0xA00 || xmd > 0xFFFF || xpc < 0xA00 || xpc > 0xFFFF) {
            Log("doll: suit row %d has no model in the game's tables", row);
            return;
        }
    } else if (id < 1 || id > 49 || !DollModel(id, &xmd, &xpc, &xnv)) {
        Log("doll: resident %d has no model in the game's list", id);
        ShowNotice(L"Персонаж: немає моделі", L"Character: no model", L"Для цього номера у грі немає моделі. Виберіть інший.", L"The game has no model for this number. Pick another.", 4);
        return;
    }
    DollRemove("another one is put");
    void* game = *(void* volatile*)(uintptr_t)kGameManagerPtrVa;
    void* res = ((ResMgrFn)(uintptr_t)kResourceMgrFn)();
    if (!game || !res) return;
    const bool animal = !NetCoopOn() && xmd >= kAnimalModelFirst && xmd <= kAnimalModelLast;
    g_dollIdleId = !animal ? (int)kNpcIdleMotion : xnv > 0 ? kDogMotionFirst : 0;
    if (animal && g_dollIdleId) ((ResLoadFn)(uintptr_t)kResLoadFn)(game, (u32)g_dollIdleId, group, 1);  // not in memory unless a dog is near
    Log("doll: resident %d, model %04X, textures %04X, nodes %04X: loading", id, xmd, xpc, xnv & 0xFFFF);
    ((ResLoadFn)(uintptr_t)kResLoadFn)(game, (u32)xmd, group, 1);
    ((ResLoadFn)(uintptr_t)kResLoadFn)(game, (u32)xpc, group, 1);
    if (xnv > 0) ((ResLoadFn)(uintptr_t)kResLoadFn)(game, (u32)xnv, group, 1);
    void* model = ((ResObjectFn)(uintptr_t)kResObjectFn)(res, (u32)xmd, 0);
    void* tex = ((ResObjectFn)(uintptr_t)kResObjectFn)(res, (u32)xpc, 0);
    void* nodes = xnv > 0 ? ((ResObjectFn)(uintptr_t)kMotionByIdFn)(res, (u32)xnv, 1) : nullptr;
    if ((!model || !tex) && NetCoopOn()) {
        Log("doll: suit row %d did not load here (model %08X, textures %08X)%s", g_netSuitRow, (u32)(uintptr_t)model, (u32)(uintptr_t)tex, g_netSuitRow ? ": the plain suit stands in" : "");
        if (g_netSuitRow) {
            g_netSuitFailed = g_netSuitRow;
            g_netSuitRow = 0;
        }
        return;
    }
    if (!model || !tex) {
        Log("doll: the model did not load (model %08X, textures %08X)", (u32)(uintptr_t)model, (u32)(uintptr_t)tex);
        ShowNotice(L"Персонаж: модель не завантажилась", L"Character: the model did not load", L"Деталі в ufx.log.", L"See ufx.log.", 4);
        return;
    }
    u8* obj = (u8*)((FactoryFn)(uintptr_t)kFactoryFn)((void*)(uintptr_t)kFactoryThisVa, 0x13, 0);
    if (!obj || *(volatile u32*)obj != kDollVtable) {
        Log("doll: the factory gave %08X (not a plain character), nothing done", (u32)(uintptr_t)obj);
        return;
    }
    ((SetModelFn)(uintptr_t)kSetModelFn)(obj, model, tex, nodes, 0);
    if (nodes) *(volatile u32*)(obj + 0xDC) |= 0x100400u;  // as the game does at 004B04E9
    void* entry = ((ResEntryFn)(uintptr_t)kResEntryFn)(game, (u32)xmd);
    if (entry) ((FaceLinkFn)(uintptr_t)kFaceLinkFn)(entry);  // the model's face set (<name>.XFE)
    // two units in front of York, facing him; or where a mission wants it
    const float yaw = *(volatile float*)(player + 0x7C);
    g_dollBase[0] = *(volatile float*)(player + 0x58) + Sinf(yaw) * 8.f;
    g_dollBase[1] = *(volatile float*)(player + 0x5C);
    g_dollBase[2] = *(volatile float*)(player + 0x60) + Cosf(yaw) * 8.f;
    g_dollYaw = yaw + 3.14159265f;
    if (g_dollAtOn) {
        for (int i = 0; i < 3; ++i) g_dollBase[i] = g_dollAt[i];
        g_dollYaw = g_dollAt[3];
        g_dollAtOn = false;
    }
    for (int i = 0; i < 3; ++i) *(volatile float*)(obj + 0x58 + 4 * i) = g_dollBase[i];
    *(volatile float*)(obj + 0x64) = 1.f;
    *(volatile float*)(obj + 0x7C) = *(volatile float*)(obj + 0x6C) = g_dollYaw;
    void* idle = g_dollIdleId ? ((ResObjectFn)(uintptr_t)kMotionByIdFn)(res, (u32)g_dollIdleId, 1) : nullptr;
    if (idle) {
        const u32 play = (*(u32* volatile*)obj)[0x54 / 4];
        ((PlayMotionFn)(uintptr_t)play)(obj, idle, 0.f, 0.f, 0, 0);
    }
    g_doll = obj;
    g_dollHandle = *(volatile u32*)(obj + 0x3C);
    g_dollMotion = nullptr;
    g_dollMotionKey = -1;
    g_cfg.dollBodyNo = 0;
    if (g_dollPendingMotion > 0) {  // a mission's pose
        g_cfg.dollBodySet = g_dollPendingSet & 3;
        g_cfg.dollBodyNo = g_dollPendingMotion;
        g_cfg.dollFrame = 0;
        g_cfg.dollPlay = 1;
    }
    g_dollPendingMotion = 0;
    g_cfg.dollMoveX = g_cfg.dollMoveY = g_cfg.dollMoveZ = g_cfg.dollTurn = 0;
    Log("doll: resident %d stands at %d %d %d (object %08X, handle %08X, %s idle %04X %s)", id, (int)g_dollBase[0], (int)g_dollBase[1],
        (int)g_dollBase[2], (u32)(uintptr_t)obj, g_dollHandle, !animal ? "a resident's" : g_dollIdleId ? "a dog's" : "an animal, no", g_dollIdleId,
        idle ? "played" : g_dollIdleId ? "not in memory" : "");
}

// Cheats: play as another of the game's playable characters. The game has five player kinds with their own models and motion
// sets and switches between them itself with FUN_0044F360 (thiscall on CGame, kind 0..4, ret 4; script command 8Fh/1Eh):
// CGame+8CA13h = the kind wanted, +8CA12h = the kind loaded; when they differ it reloads the player's model through the
// costume function. The row asks once (playAsOn) and then shows whoever the game plays, so a switch the story makes
// itself is never undone. The kind is part of the save.
constexpr u32 kPlayerKindFn = 0x44F360, kKindLoadedOff = 0x8CA12;
typedef void(__attribute__((thiscall)) * PlayerKindFn)(void* game, int kind);
void PlayAsTick(u8* player, bool free) {
    static const u8 kFn[8] = {0xA1, 0xA4, 0x9B, 0x8A, 0x00, 0x53, 0x56, 0x6A};
    u8* game = *(u8* volatile*)(uintptr_t)kGameManagerPtrVa;
    if (!game) return;
    const int loaded = *(volatile signed char*)(game + kKindLoadedOff), wanted = *(volatile signed char*)(game + kKindLoadedOff + 1);
    if (!g_cfg.playAsOn) {
        g_cfg.photoPlayAs = loaded;  // the row shows who the game plays
        return;
    }
    const int want = g_cfg.photoPlayAs;
    if (want == loaded || want < 0 || want > 4 || !BytesMatch(kPlayerKindFn, kFn, 8)) {
        g_cfg.playAsOn = 0;
        return;
    }
    if (wanted == want) return;  // asked already, the game is loading the model
    if (!free || *(volatile u32*)player != kPlayerVtable) return;  // waits for free play on foot
    Log("play as: player kind %d -> %d", loaded, want);
    ((PlayerKindFn)(uintptr_t)kPlayerKindFn)(game, want);
}

// The doll's body motion: the same motion sets as York's rows, played through the doll's own virtual slot +54h
void* g_dollMotion = nullptr;
int g_dollMotionKey = -1;
void DollMotionTick(u8* doll) {
    const int no = g_cfg.dollBodyNo;
    void* mgr = ((ResourceMgrFn)(uintptr_t)kResourceMgrFn)();
    const u32 play = (*(u32* volatile*)doll)[0x54 / 4];
    if (!no) {
        if (g_dollMotion) {  // back to the residents' idle
            g_dollMotion = nullptr;
            g_dollMotionKey = -1;
            *(volatile float*)(doll + 0x1F8) = 1.f;
            void* idle = mgr && g_dollIdleId ? ((MotionByIdFn)(uintptr_t)kMotionByIdFn)(mgr, g_dollIdleId, 1) : nullptr;
            if (idle) ((PlayMotionFn)(uintptr_t)play)(doll, idle, 0.f, 0.f, 0, 0);
        }
        return;
    }
    const bool dog = g_dollIdleId == kDogMotionFirst;
    const int set = dog ? 4 : g_cfg.dollBodySet & 3, key = set * 1000 + no;
    if (key != g_dollMotionKey) {
        g_dollMotionKey = key;
        g_dollMotion = nullptr;
        int id;
        if (dog) {  // a dog takes the dogs' own motions whichever set is picked; they are loaded when asked for
            id = kDogMotionFirst + no - 1;
            if (id > kDogMotionLast) id = kDogMotionLast;
            void* game = *(void* volatile*)(uintptr_t)kGameManagerPtrVa;
            if (game) ((ResLoadFn)(uintptr_t)kResLoadFn)(game, (u32)id, 0xB, 1);
        } else if (g_dollIdleId != (int)kNpcIdleMotion) {
            Log("doll motion: the doll is an animal without the dogs' skeleton, no motion is put on it");
            return;
        } else {
            id = kBodySets[set].first + no - 1;
            if (id > kBodySets[set].last) id = kBodySets[set].last;
        }
        u8* m = mgr ? (u8*)((MotionByIdFn)(uintptr_t)kMotionByIdFn)(mgr, id, 1) : nullptr;
        const u8* cur = *(u8* volatile*)(doll + 0x18C);
        if (!m || (uintptr_t)m < 0x10000) {
            Log("doll motion: resource %04X is not in memory here, skipped", id);
            return;
        }
        const int bones = *(const u16*)(m + 8), frames = *(const u16*)(m + 0xA);
        if (cur && (uintptr_t)cur > 0x10000 && *(const u16*)(cur + 8) != bones) {
            Log("doll motion: resource %04X has %d bones, the doll's motion has %d, skipped", id, bones, *(const u16*)(cur + 8));
            return;
        }
        ((PlayMotionFn)(uintptr_t)play)(doll, m, 0.f, 0.f, 0, 0);
        g_dollMotion = m;
        Log("doll motion: resource %04X on the doll (%d frames)", id, frames);
    }
    if (!g_dollMotion) return;
    if (g_cfg.dollPlay) {
        *(volatile float*)(doll + 0x1F8) = 1.f;
    } else {
        const int frames = *(const u16*)((const u8*)g_dollMotion + 0xA);
        *(volatile float*)(doll + 0x194) = frames > 1 ? (float)(frames - 1) * (float)g_cfg.dollFrame / 100.f : 0.f;
        *(volatile float*)(doll + 0x1F8) = 0.f;
    }
}

// Mission lab, step 3: the character that was put gives something. With [Debug] MissionLab=1, York within a few steps of the
// doll and the E key: the lab's event 7 runs (a line, a yes / no choice, on yes the game's own give-item command and a line).
void DollTalkTick(u8* player, u8* doll, bool free) {
    if (!LabTextsIn() || (!g_cfg.missionLab && !MissionActive())) return;
    if (g_labPid != -1) return;  // an event of ours runs (LabTick says when it is over)
    const float dx = *(volatile float*)(doll + 0x58) - *(volatile float*)(player + 0x58), dz = *(volatile float*)(doll + 0x60) - *(volatile float*)(player + 0x60);
    const bool close = dx * dx + dz * dz < 12.f * 12.f;
    static bool wasClose = false, held = false;
    if (close && !wasClose)
        ShowNotice(L"Натисніть E, щоб заговорити", L"Press E to talk", MissionActive() ? L"" : L"Лабораторія місій: персонаж має для вас дещо.",
                   MissionActive() ? L"" : L"Mission lab: the character has something for you.", 4);
    wasClose = close;
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    const bool down = pid == GetCurrentProcessId() && !ui::IsOpen() && (GetAsyncKeyState('E') & 0x8000);
    const bool hit = down && !held;
    held = down;
    if (!hit || !close || !free) return;
    const u8* ev = *(const u8* volatile*)(uintptr_t)kEventPtrVa;
    if (!ev || (*(volatile u32*)(ev + 0x44) & 0x40000) || *(volatile u32*)(ev + 0x34) || (*(volatile u32*)(uintptr_t)kMovieFlagVa & 0x80000000u) ||
        *(volatile u32*)(uintptr_t)kEventBlockVa) {
        Log("lab: talk not now (an event or a video runs)");
        return;
    }
    if (!LabRegistered() && !LabRegister()) return;
    // The game's talk mode (the frame, York turned to the one he talks to) takes its partner from the process's actor; the
    // actor 7F64h means "the object in CGame+8C57Ch" (00439A00: it is read for its position, +58h, by FUN_00430F20). The
    // doll is put there for the talk and the game's own value comes back when the event is over (the field is in the save).
    u8* game = *(u8* volatile*)(uintptr_t)kGameManagerPtrVa;
    if (!game) return;
    if (!g_talkPartnerSet) {
        g_talkPartnerOld = *(volatile u32*)(game + 0x8C57C);
        g_talkPartnerSet = true;
    }
    *(volatile u32*)(game + 0x8C57C) = (u32)(uintptr_t)doll;
    const int r = ((RunEventFn)(uintptr_t)kRunEventFn)((void*)ev, 0, kLabDsbNo, g_dollTalkEvent, 0, 0x7F64, 0);
    Log("lab: talk with the doll: RunEvent(script %u, event %u, actor 7F64, partner %08X) returned %d", kLabDsbNo, g_dollTalkEvent, (u32)(uintptr_t)doll, r);
    if (r == -1) {
        *(volatile u32*)(game + 0x8C57C) = g_talkPartnerOld;
        g_talkPartnerSet = false;
    }
    if (r != -1) {
        g_labPid = r;
        g_labFrames = 0;
        g_labGiftSeen = false;
        g_labGiftWatch = g_dollTalkEvent == kLabEvGift || g_dollTalkEvent == kMsEvTalkGift || g_dollTalkEvent == kMsEvSay;
        g_labCallArmed = false;
    }
}

// ---- The partner (a try at local co-op): the doll driven by the gamepad while York keeps the keyboard and mouse ----
// It walks where the left stick points, relative to the camera, at York's height (a doll has no physics and the game finds no
// ground for it). Its standing, walking and running motions are learnt from York: whatever motion York has at rest, at a
// walk and at a run is remembered and played on the partner in the same three cases.
void* g_partnerMotion[4];  // York's motion at rest, walking, running, at the wheel
int g_partnerState = -1;
float g_yorkLast[3];
LARGE_INTEGER g_partnerClock;
inline float Atan2f(float y, float x) { float r; __asm__("fpatan" : "=t"(r) : "0"(x), "u"(y) : "st(1)"); return r; }
inline float Sqrtf(float x) { float r; __asm__("fsqrt" : "=t"(r) : "0"(x)); return r; }
// ---- A friend over the network (net_coop.cpp): the figure is a second York, shown where the friend's York is ----
// The car York drives: at the wheel he is attached to it (FUN_004DDDB0: player+DCh bit 4, the parent's handle at player+21Ch).
constexpr u32 kCarVtable = 0x773F74, kNodeIndexFn = 0x417C40, kAttachFn = 0x6C2880, kAttachUpdateFn = 0x6C2B70, kResIdOfFn = 0x6B2D50;
typedef int(__attribute__((thiscall)) * NodeIndexFn)(void* model, const char* name);
typedef void(__attribute__((thiscall)) * AttachFn)(void* child, void* parent, const char* parentNode, const float* pos, const float* rot, const char* childNode, int flags);
typedef void(__attribute__((thiscall)) * AttachUpdateFn)(void* obj, int);
typedef int(__attribute__((thiscall)) * ResIdOfFn)(void* res, void* ptr);
bool g_netSeated = false;   // the figure is attached to the driver's seat of the friend's car
void* g_netMotion = nullptr;  // the friend's motion, found here by its number; nullptr = by the three learnt ones
float g_netFade = 0.f;  // above 0: his game holds the motion at that frame and fades into it for so many frames more
float g_netFrame = -1.f, g_netRate = 1.f;  // where his motion stands and how fast it plays (frame below 0 = not known)
// What the code keeps about ONE figure between updates (function statics while the game had one figure for all the others).
// Every other player has a figure now: the first one lives in the plain globals above and below, as it always did, and the
// figures of a second and a third player keep their copies in g_figMore and are exchanged with the globals around their own
// step (FigSwap, further down), so that one and the same code shows all of them.
struct NetFig {
    // NetArmsShow
    u8* armsDoll = nullptr;
    bool layerOn = false, shotsKnown = false;
    u32 layerSeq = 0, shots = 0;
    int layerId = -1;
    DWORD weaponAsked = 0;
    // NetShowStep
    u8* stepDoll = nullptr;
    bool shown = false, carShown = false, bodiesTaken = false;
    int bodyWait = 3;        // updates the figure stays without bodies of the physics (it is hidden, or it has just jumped)
    DWORD clothesAt = 0;     // when its clothes were measured last
    DWORD clothesLook = 0, clothesBad = 0, clothesMade = 0;  // since when they fly or stand up; when they were made anew
    float carAt[3] = {0.f, 0.f, 0.f}, carRot[3] = {0.f, 0.f, 0.f};
    int who = -1;           // the number of the player it shows
    int shownNumber = -1;   // the number of the game's car that shows his
    u8* seatedIn = nullptr; // the car it is attached to
    DWORD spawnAsked = 0;   // when the game was last asked for the figure's object (the second and third figure)
    // How often another player's game may make this one work: a figure in another suit once in five seconds, another car once
    // in two, the flash and bang of a shot twenty-five times a second.
    DWORD suitAt = 0, numberAt = 0, flashAt = 0;
    void* motionSaid = nullptr;  // the motion and the case the log named last
    int wantSaid = -1;
};
NetFig g_nf;
// A motion of another player's figure, by the number his game sent: only one made for York's skeleton. Every one of York's own
// 323 motion files moves 71 bones; the table of character motions (net::CharacterMotion) also holds those of dogs (47), of
// things (1 to 13) and of the large enemies (up to 110), and those are not for this figure.
constexpr u16 kYorkBones = 71;
// A file a figure needs is not in this game's memory: read now, by the game's own loader, into the costumes' group (0Ah), as the figure's
// suit is. (The other player fishes, dances or holds a weapon this York has never had: his figure stood there with empty hands.)
net::Fetches g_fetches;
bool NetFetch(int id, const char* what) {
    static const u8 kLoad[8] = {0x8B, 0x44, 0x24, 0x08, 0x8B, 0x4C, 0x24, 0x04};
    u8* game = *(u8* volatile*)(uintptr_t)kGameManagerPtrVa;
    if (!game || !BytesMatch(kResLoadFn, kLoad, 8) || !g_fetches.May(id, GetTickCount())) return false;
    ((ResLoadFn)(uintptr_t)kResLoadFn)(game, (u32)id, 0xA, 1);
    static int said = 0;
    if (said < 60 && ++said) Log("net partner: %s %04X was not in memory, read for a figure", what, id);
    return true;
}
void* NetMotionById(void* res, int id) {
    if (!res || !net::CharacterMotion(id)) return nullptr;
    u8* m = (u8*)((ResObjectFn)(uintptr_t)kMotionByIdFn)(res, (u32)id, 1);
    if (!m && NetFetch(id, "motion")) m = (u8*)((ResObjectFn)(uintptr_t)kMotionByIdFn)(res, (u32)id, 1);
    if (!m || (uintptr_t)m < 0x10000) return nullptr;
    if (*(const u16*)(m + 8) == kYorkBones) return m;
    static int said = 0;
    if (said < 8) {
        ++said;
        Log("net partner: motion %04X is for another skeleton (%d bones, York has %d): not played", id, (int)*(const u16*)(m + 8), (int)kYorkBones);
    }
    return nullptr;
}
bool CarReadable(const void* p) {
    MEMORY_BASIC_INFORMATION mbi;
    if ((uintptr_t)p < 0x10000 || ((uintptr_t)p & 3) || !VirtualQuery(p, &mbi, sizeof(mbi))) return false;
    return mbi.State == MEM_COMMIT && (mbi.Protect & (PAGE_READWRITE | PAGE_READONLY | PAGE_EXECUTE_READWRITE | PAGE_WRITECOPY)) && !(mbi.Protect & PAGE_GUARD) &&
           (uintptr_t)mbi.BaseAddress + mbi.RegionSize >= (uintptr_t)p + 0x500;
}
bool NetFnsOk() {
    static const u8 kNode[8] = {0x53, 0x8B, 0x59, 0x04, 0x8B, 0x43, 0x68, 0x55}, kAttach[8] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x0C, 0x89, 0x4D},
                    kUpdate[8] = {0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x30, 0x02, 0x00}, kIdOf[8] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08, 0x89, 0x4D};
    static int ok = -1;
    if (ok < 0) {
        ok = BytesMatch(kNodeIndexFn, kNode, 8) && BytesMatch(kAttachFn, kAttach, 8) && BytesMatch(kAttachUpdateFn, kUpdate, 8) && BytesMatch(kResIdOfFn, kIdOf, 8);
        if (!ok) Log("net partner: the game's attach and motion functions differ from DP.exe 1.01b: no driver in the car, motions by the three learnt ones");
    }
    return ok == 1;
}
u8* DrivenCar(u8* player) {
    if (!(*(volatile u32*)(player + 0xDC) & 4)) return nullptr;
    void* mgr = *(void* volatile*)(uintptr_t)kObjMgrPtrVa;
    u8* car = mgr ? (u8*)((ObjLookupFn)(uintptr_t)kObjLookupFn)(mgr, *(volatile u32*)(player + 0x21C)) : nullptr;
    return car && CarReadable(car) && *(volatile u32*)car == kCarVtable ? car : nullptr;
}
void NetUnseat(u8* doll) {
    if (g_netSeated && doll && NetFnsOk() && (*(volatile u32*)(doll + 0xDC) & 4)) ((AttachFn)(uintptr_t)kAttachFn)(doll, nullptr, nullptr, nullptr, nullptr, nullptr, 0);
    g_netSeated = false;
}
// The figure put on the driver's seat: the game's own attach to the seat node of the car's model (PM_SEAT_ML, or FL), as it seats
// York and the residents. The figure then rides with the car by itself. False when the model has no such node.
// `seat`: -1 the driver's, 0 beside him, 1 behind (the game's models name each seat twice, one of the two is there).
const char* SeatNode(void* model, int seat) {
    static const char* const names[3][2] = {{"PM_SEAT_ML", "PM_SEAT_FL"}, {"PM_SEAT_MR", "PM_SEAT_FR"}, {"PM_SEAT_MB", "PM_SEAT_FB"}};
    const int row = seat < 0 ? 0 : seat == 0 ? 1 : 2;
    for (int i = 0; model && i < 2; ++i)
        if (((NodeIndexFn)(uintptr_t)kNodeIndexFn)(model, names[row][i]) >= 0) return names[row][i];
    return nullptr;
}
bool NetSeat(u8* doll, u8* car, int seat = -1) {
    if (!NetFnsOk()) return false;
    const char* node = SeatNode(*(void* volatile*)(car + 0x160), seat);
    if (!node) return false;
    *(volatile u32*)(doll + 0x24) |= 0x8000u;  // not deleted with the car (006C2FDBh)
    ((AttachFn)(uintptr_t)kAttachFn)(doll, car, node, nullptr, nullptr, nullptr, 0);
    return (*(volatile u32*)(doll + 0xDC) & 4) != 0;
}

// ---- Riding in the friend's car (the G key next to it; G again to get out) -------------------------------------------------
// The game has no passenger state for the player: only residents ride. What it has is the state "at the wheel" (87h), and a
// control mask (CGame+8C5D0h) whose bit 10000000h makes that state's handler return at once in free play: no steering, no
// getting out, no fuel. So York is attached to the seat beside the driver the way the game attaches him to the driver's, put
// into state 87h with that bit set, and the event object is told the friend's car is "York's car" (CEvent+0Ch), because the
// handler takes the car from there every frame without a test. Read in the game's code; the sequence as a whole is new.
//
// What must never happen, and how it is kept from happening:
//  - the handler running without a car (a crash at 004DD1A7h): the ride ends in this update when the car is gone;
//  - York deleted together with the car he is attached to: bit 8000h of player+24h is held during the ride;
//  - the full driving code on the friend's car: the bit idles the handler only in free play, so the ride ends when a scene begins;
//  - the game's own get-out (FUN_004DE1D0): it frees the car's bodies, which are the mod's; getting out is done by hand.
constexpr u32 kSetStateFn = 0x528F40, kPlayerAttachUpdateFn = 0x52DC80, kCarCameraFn = 0x537F10, kEventCarFn = 0x433B10, kStandPointFn = 0x540EA0,
              kToGroundFn = 0x4E3110, kPoseResetFn = 0x40F0C0, kDriveHandlerVa = 0x4DD160, kEventObjPtrVa = 0xBD9E58, kCameraObjPtrVa = 0xBE1EA4,
              kCameraModeFn = 0x534C60;  // thiscall(camera, mode), ret 4: loads the parameters of a camera mode (camera+154h)
typedef void(__attribute__((thiscall)) * CameraModeFn)(void* camera, int mode);
typedef void(__attribute__((thiscall)) * SetStateFn)(void* player, int state);
typedef void(__attribute__((thiscall)) * PlayerAttachUpdateFn)(void* player, int);
typedef void(__attribute__((cdecl)) * CarCameraFn)();
typedef void*(__attribute__((thiscall)) * EventCarFn)(void* event);
typedef void(__attribute__((thiscall)) * StandPointFn)(void* car, float* out, int index);
typedef void(__attribute__((thiscall)) * PlayerFn)(void* player);
struct Ride {
    bool on;
    u8* car;
    u32 eventCar, playerBit, carFilter;  // what the ride changed, as it was before
    int walkCamera;                      // the camera mode York walked with
    int who;                             // the number of the player whose car it is
    int seat;                            // 0 beside the driver, 1 behind
} g_ride;
int g_rideWho = -1;  // whose car this update's RideStep is about (set right before it)

// The control mask bit 10000000h (CGame+8C5D0h). In free play it does two things the mod needs near the friend's car: the game's
// own "get in" prompt is not offered (York would become the DRIVER of a car the mod moves by hand: a crash, seen in
// 0.8.6-test7), and the handler of state 87h idles (the ride). It is held only while York is on foot next to that car or rides
// in it, and put back as it was after.
DWORD g_rideOutAt = 0;  // when York last got out: for three seconds the game's get-in at that car is only left out, no new ride
bool g_maskHeld = false;
u32 g_maskWas = 0;
void MaskHold() {
    u8* gm = *(u8* volatile*)(uintptr_t)kGameManagerPtrVa;
    if (!gm) return;
    if (!g_maskHeld) {
        g_maskWas = *(volatile u32*)(gm + 0x8C5D0) & 0x10000000u;
        g_maskHeld = true;
    }
    *(volatile u32*)(gm + 0x8C5D0) |= 0x10000000u;
}
void MaskRelease() {
    if (!g_maskHeld) return;
    g_maskHeld = false;
    u8* gm = *(u8* volatile*)(uintptr_t)kGameManagerPtrVa;
    if (gm && !g_maskWas) *(volatile u32*)(gm + 0x8C5D0) &= ~0x10000000u;
}

bool RideFnsOk() {
    static const u8 kState[8] = {0x53, 0x55, 0x8B, 0x6C, 0x24, 0x0C, 0x56, 0x57}, kUpdate[8] = {0x83, 0xEC, 0x08, 0x56, 0x8B, 0xF1, 0x8B, 0x86},
                    kCamera[8] = {0x83, 0xEC, 0x60, 0x53, 0x56, 0x8B, 0x35, 0xA4}, kEventCar[8] = {0x56, 0x8B, 0xF1, 0xE8, 0x08, 0x68, 0xFD, 0xFF},
                    kStand[8] = {0x8B, 0x44, 0x24, 0x08, 0x8B, 0x84, 0x81, 0x90}, kGround[8] = {0x83, 0xEC, 0x30, 0xD9, 0xEE, 0x56, 0xD9, 0x54},
                    kPose[8] = {0xD9, 0xEE, 0xD9, 0x51, 0x74, 0xD9, 0x51, 0x70}, kHandler[8] = {0x83, 0xEC, 0x18, 0xA1, 0xA4, 0x9B, 0x8A, 0x00},
                    kMode[8] = {0x51, 0x53, 0x55, 0x8B, 0xE9, 0x8B, 0x85, 0x54};
    static int ok = -1;
    if (ok < 0) {
        // The state setter (00528F40h) is NOT compared: the mod's own state hook has replaced its first bytes with a jump (after
        // checking them at start), so a comparison here always failed, and until 0.8.6-test11 the passenger seat was never
        // offered at all: every "York sat" of the tests was the game's own get-in, as the driver.
        (void)kState;
        struct Check { u32 va; const u8* bytes; const char* name; };
        const Check checks[8] = {{kPlayerAttachUpdateFn, kUpdate, "the player's attach update"}, {kCarCameraFn, kCamera, "the car camera"},
                                 {kEventCarFn, kEventCar, "the event's car"}, {kStandPointFn, kStand, "the stand point"},
                                 {kToGroundFn, kGround, "the player to the ground"}, {kPoseResetFn, kPose, "the pose reset"},
                                 {kDriveHandlerVa, kHandler, "the driving state"}, {kCameraModeFn, kMode, "the camera mode"}};
        ok = NetFnsOk() ? 1 : 0;
        if (!ok) Log("net partner: the attach functions differ: no riding in the friend's car");
        for (const Check& c : checks)
            if (!BytesMatch(c.va, c.bytes, 8)) {
                ok = 0;
                Log("net partner: %s (%08X) differs from DP.exe 1.01b: no riding in the friend's car", c.name, c.va);
            }
        if (ok) Log("net partner: the passenger seat's functions are as expected");
    }
    return ok == 1;
}
u8* EventObject() {
    u8* ev = *(u8* volatile*)(uintptr_t)kEventObjPtrVa;
    return ev && (uintptr_t)ev >= 0x10000 && !IsBadReadPtr(ev, 0x48) ? ev : nullptr;
}
// Free play as the game's own test (0042D010h) sees it: no scene demo, no script scene.
bool RideFreePlay() {
    const u8* ev = EventObject();
    return ev && *(volatile u32*)(uintptr_t)kGameplayModeVa == 3 && *(volatile int*)(uintptr_t)kEventModeVa >= 0 &&
           !(*(volatile u32*)(ev + 0x44) & 0x40000u) && *(volatile u32*)(ev + 0x34) == 0;
}

// Out of the car, by hand (the player's part of the game's own sequence at 004DEBB6h and in FUN_004DE1D0).
void RideExit(u8* player, bool carAlive, const char* why) {
    if (!g_ride.on) return;
    g_ride.on = false;
    u8* gm = *(u8* volatile*)(uintptr_t)kGameManagerPtrVa;
    u8* ev = EventObject();
    u8* cam = *(u8* volatile*)(uintptr_t)kCameraObjPtrVa;
    u8* car = g_ride.car;
    if (*(volatile u32*)(player + 0xDC) & 4) ((AttachFn)(uintptr_t)kAttachFn)(player, nullptr, nullptr, nullptr, nullptr, nullptr, 0);
    if (carAlive && *(volatile int*)(car + 0x1494) >= 0) {  // the stand point beside the right door
        ((StandPointFn)(uintptr_t)kStandPointFn)(car, (float*)(player + 0x58), 1);
        *(volatile float*)(player + 0x7C) = *(volatile float*)(car + 0x7C);
        ((PlayerFn)(uintptr_t)kPoseResetFn)(player);
    }
    for (int i = 0; i < 4; ++i) *(volatile float*)(player + 0x3B0 + 4 * i) = *(volatile float*)(player + 0x58 + 4 * i);
    ((PlayerFn)(uintptr_t)kToGroundFn)(player);
    *(volatile u32*)(player + 0x638) |= 1u;
    if (gm) *(volatile u32*)(gm + 0x8C5C8) &= ~0x400u;
    *(volatile float*)(player + 0x644) = 0.f;
    if (*(volatile u32*)(player + 0x654) == 0x87) ((SetStateFn)(uintptr_t)kSetStateFn)(player, 0);
    *(volatile u32*)(player + 0x20) &= ~0x38u;
    *(volatile u32*)(player + 0xD8) &= 0x7FFFFFFFu;
    if (cam && (uintptr_t)cam >= 0x10000) *(volatile u32*)(cam + 0x11C) |= 4u;
    *(volatile u32*)(player + 0x638) |= 0x8000u;
    *(volatile float*)(player + 0x78) = *(volatile float*)(player + 0x80) = 0.f;
    for (int i = 0; i < 4; ++i) *(volatile float*)(player + 0x68 + 4 * i) = *(volatile float*)(player + 0x78 + 4 * i);
    *(volatile u32*)(player + 0x63C) |= 0x40u;
    // what the ride changed is put back
    if (ev) *(volatile u32*)(ev + 0xC) = g_ride.eventCar;
    MaskRelease();  // (held again in the next update if York still stands by the car)
    if (!g_ride.playerBit) *(volatile u32*)(player + 0x24) &= ~0x8000u;
    if (carAlive) *(volatile u32*)(car + 0x130) = g_ride.carFilter;
    g_rideOutAt = GetTickCount();
    if (!g_rideOutAt) g_rideOutAt = 1;
    Log("net partner: York is out of the friend's car (%s)", why);
}

// The seat a new passenger of player `driver`'s car takes: the first one none of the other players sits on, counted from
// `from` (-1 = the car is full). Two players who ask in the same moment may both get the same seat; RideSeatClash settles it.
int RideFreeSeat(int driver, int from = -1) {
    int taken[net::kMaxPlayers + 1], count = 0;
    bool heard[net::kMaxPlayers];
    NetHeard(heard);
    for (int n = 0; n < net::kMaxPlayers; ++n) {
        NetPeerState s;
        if (heard[n] && NetCoopPlayer(n, &s) && s.passenger && s.rideWith == driver) taken[count++] = s.seat;
    }
    if (from >= 0) taken[count++] = from;
    return net::FreeSeat(taken, count);
}
// Another player sits on York's seat of the same car: the one with the lower number keeps it, the other gets out.
bool RideSeatClash() {
    bool heard[net::kMaxPlayers];
    NetHeard(heard);
    const int me = NetMyNumber();
    for (int n = 0; n < net::kMaxPlayers; ++n) {
        NetPeerState s;
        if (heard[n] && n < me && NetCoopPlayer(n, &s) && s.passenger && s.rideWith == g_ride.who && s.seat == g_ride.seat) return true;
    }
    return false;
}

// Into another player's car, on a passenger's seat (whose car: g_rideWho). False = nothing was changed.
bool RideEnter(u8* player, u8* car) {
    u8* gm = *(u8* volatile*)(uintptr_t)kGameManagerPtrVa;
    u8* ev = EventObject();
    u8* cam = *(u8* volatile*)(uintptr_t)kCameraObjPtrVa;
    void* model = *(void* volatile*)(car + 0x160);
    void* res = ((ResMgrFn)(uintptr_t)kResourceMgrFn)();
    if (!gm || !ev || !cam || (uintptr_t)cam < 0x10000 || !model || !res) return false;
    // Which seat: the first one no other player sits on in this driver's car (beside the driver, then behind), and only one
    // the car's model has a node for.
    int seatNo = RideFreeSeat(g_rideWho);
    const char* seat = seatNo >= 0 ? SeatNode(model, seatNo) : nullptr;
    if (!seat && seatNo == 0 && RideFreeSeat(g_rideWho, 0) == 1) {  // no node beside the driver in this model: the one behind
        seatNo = 1;
        seat = SeatNode(model, 1);
    }
    if (seatNo < 0) {
        Log("net partner: every seat of player %d's car is taken: no ride", g_rideWho);
        ShowNotice(L"У машині немає вільного місця", L"No free seat in the car", L"Обидва місця для пасажирів зайняті.", L"Both passenger seats are taken.", 4);
        return false;
    }
    // the car's camera reads the driver's seat node without a test; the stand point is where York gets out
    if (!seat || ((NodeIndexFn)(uintptr_t)kNodeIndexFn)(model, "PM_SEAT_ML") < 0 || *(volatile int*)(car + 0x1494) < 0) {
        Log("net partner: this car's model has no seat %d for a passenger (or no place to get out): no ride", seatNo);
        return false;
    }
    // The sitting pose: the residents' sitting loop (2A65h) when it is loaded and has York's number of tracks (the game refuses a
    // motion with another count), otherwise York's own at-the-wheel motion (2590h).
    const u8* now = *(u8* volatile*)(player + 0x18C);
    const int tracks = now && (uintptr_t)now >= 0x10000 ? (int)*(const u16*)(now + 8) : -1;
    void* sit = ((ResObjectFn)(uintptr_t)kMotionByIdFn)(res, 0x2A65u, 1);
    if (sit && tracks >= 0 && (int)*(const u16*)((const u8*)sit + 8) != tracks) sit = nullptr;
    if (!sit) sit = ((ResObjectFn)(uintptr_t)kMotionByIdFn)(res, 0x2590u, 1);
    if (!sit) return false;
    // The gauges. A car nobody has driven has no tank and no durability yet: the game loads both when York takes the wheel
    // (FUN_0054E2E0), and its gauges divide by them (fuel * 100 / tank at 005F6330h, the same for the durability at 00631ADAh).
    // Nothing divided by nothing gave the passenger "-2147483648 %" of fuel. Such a car gets a full tank and a whole body for
    // the gauges to show; a car that has its values keeps them.
    {
        volatile float* tank = (volatile float*)(car + 0x11D4);
        volatile float* whole = (volatile float*)(car + 0x11F0);
        const bool noTank = !(tank[0] > 0.f && tank[0] < 1.0e6f), noBody = !(whole[0] > 0.f && whole[0] < 1.0e6f);
        if (noTank) tank[0] = tank[1] = 100.f;
        if (noBody) whole[0] = whole[1] = 100.f;
        if (noTank || noBody) Log("net partner: the friend's car had no %s%s%s for the gauges: set to full", noTank ? "tank" : "", noTank && noBody ? " and no " : "", noBody ? "durability" : "");
    }
    g_ride.car = car;
    g_ride.who = g_rideWho;
    g_ride.seat = seatNo;
    g_ride.walkCamera = *(volatile int*)(cam + 0x154);
    g_ride.eventCar = *(volatile u32*)(ev + 0xC);
    g_ride.playerBit = *(volatile u32*)(player + 0x24) & 0x8000u;
    g_ride.carFilter = *(volatile u32*)(car + 0x130);
    *(volatile u32*)(ev + 0xC) = *(volatile u32*)(car + 0x3C);
    MaskHold();
    *(volatile u32*)(player + 0x24) |= 0x8000u;
    if (((EventCarFn)(uintptr_t)kEventCarFn)(ev) != car) {  // the game would not find this car as "York's": everything back
        *(volatile u32*)(ev + 0xC) = g_ride.eventCar;
        if (!g_ride.playerBit) *(volatile u32*)(player + 0x24) &= ~0x8000u;
        Log("net partner: the game does not take the friend's car as York's here: no ride");
        return false;
    }
    *(volatile float*)(player + 0x644) = 0.f;
    *(void* volatile*)(player + 0x628) = sit;
    *(volatile u32*)(player + 0x630) = 1;
    *(volatile u32*)(gm + 0x8C5CC) &= ~0x4000u;
    *(volatile u32*)(gm + 0x8C5C8) |= 0x400u;
    ((SetStateFn)(uintptr_t)kSetStateFn)(player, 0x87);
    *(volatile u32*)(player + 0x63C) |= 0x40u;
    *(volatile u32*)(player + 0xD8) |= 0x80000000u;
    *(volatile u32*)(player + 0x638) &= ~0x8001u;
    if (g_cfg.netRideCamera == 2) *(volatile u32*)(cam + 0x11C) = (*(volatile u32*)(cam + 0x11C) & ~3u) | 8u;  // as the game does for its car camera
    *(volatile int*)(player + 0x9F4) = -1;
    ((AttachFn)(uintptr_t)kAttachFn)(player, car, seat, nullptr, nullptr, nullptr, 0);
    g_ride.on = true;
    if (!(*(volatile u32*)(player + 0xDC) & 4)) {
        RideExit(player, true, "the attach to the seat failed");
        return false;
    }
    *(volatile u32*)(car + 0x130) = (g_ride.carFilter & ~7u) | 0x1000u;
    // The pose. The idle handler of state 87h plays nothing by itself (in the first real run York STOOD in his seat): the motion
    // is played here the way the game plays York's (mode 800h), and kept as the state's wanted motion (player+628h, with bit 31
    // of +638h, which makes the game's own player code play it).
    {
        const u32 play = (*(u32* volatile*)player)[0x54 / 4];
        ((PlayMotionFn)(uintptr_t)play)(player, sit, 0.f, 8.f, 1, 0x800);
        *(volatile float*)(player + 0x1F8) = 1.f;
        *(volatile u32*)(player + 0x638) |= 0x80000000u;
    }
    Log("net partner: York rides in player %d's car (seat %d, node %s, object %08X, sitting motion %08X with %d tracks, his own had %d)", g_ride.who, seatNo, seat,
        (u32)(uintptr_t)car, (u32)(uintptr_t)sit, (int)*(const u16*)((const u8*)sit + 8), tracks);
    return true;
}

// For the passenger's camera (freecam.cpp): where the car York rides in is and which way it faces. False = no ride.
// (In the pause the game shows a room of its own through the same camera: the mod's view from behind the car stood in its way,
// and the player saw the car in the room's colours instead of the room. The player's own update stands still there, and that
// is the test; a frame's picture follows its update at once, however slow the computer is.)
bool RideCarPose(float* pos, float* heading) {
    if (!g_playerTickMs || GetTickCount() - g_playerTickMs > 60) return false;
    if (!g_ride.on || !g_ride.car || !CarReadable(g_ride.car) || *(volatile u32*)g_ride.car != kCarVtable) return false;
    for (int i = 0; i < 3; ++i) pos[i] = *(volatile float*)(g_ride.car + 0x58 + i * 4);
    *heading = *(volatile float*)(g_ride.car + 0x7C);
    return pos[0] == pos[0] && pos[1] == pos[1] && pos[2] == pos[2] && *heading == *heading;  // no NaN into the camera
}

// The ride ended from outside the figure's own update (the session closed, a scene began, the figure was made again): the car
// may be gone already, so it is looked at before anything of it is touched.
DWORD g_rideSeen = 0;  // when RideStep last ran
DWORD g_rideResumed = 0;  // when the game's update ran again after standing still (the pause)

// The game makes a car see-through while it stands between the camera and York: every update it compares the camera's distance
// to the car's middle with that to York plus one unit, and takes from the car's opacity (car+1344h, 0..1) when the car is the
// nearer one (005468A2..00546A40). A passenger sits farther from the camera behind the car than the car's middle is, so his
// own car faded. Two here stays above one after the update's step and is brought back to exactly one by the game's own limit.
constexpr u32 kCarOpacity = 0x1344;
void RideOpaque(u8* car) { *(volatile float*)(car + kCarOpacity) = 2.f; }
void RideEnd(u8* player, const char* why) {
    if (!g_ride.on) return;
    const bool alive = CarReadable(g_ride.car) && *(volatile u32*)g_ride.car == kCarVtable;
    RideExit(player, alive, why);
}

// The game's own "get in" and "get out" (the action button at a car's door, after its fade), wrapped at their one call site
// each. At the friend's car the game's get-in would make York the DRIVER of a car the mod moves by hand: its driving code then
// reads things such a car does not have and the game crashes (seen in 0.8.6-test7 and test10). There the call is left out and
// the seat beside the driver is asked for instead, so the game's own prompt and button (the pad's too) lead to it.
DWORD g_rideAsked = 0;      // when the game's get-in was turned into a seat request
int g_rideAskedWho = -1;    // and at whose car
bool g_rideOutAsked = false;
bool g_rideHooks = false;
void __attribute__((thiscall)) NetGetInHook(void* player) {
    // Whatever else works or not, York never becomes the driver of the friend's car. Which car the game is about to enter is
    // asked from the game (the event's car) when that function is as expected; otherwise the friend's car counts when York
    // stands within 40 units of it.
    // (every other player has a car of his own here: the question is asked about each of them)
    if (NetCoopOn()) {
        static const u8 kEventCar[8] = {0x56, 0x8B, 0xF1, 0xE8, 0x08, 0x68, 0xFD, 0xFF};
        u8* ev = EventObject();
        const bool byEvent = ev && BytesMatch(kEventCarFn, kEventCar, 8);
        const u8* eventCar = byEvent ? (const u8*)((EventCarFn)(uintptr_t)kEventCarFn)(ev) : nullptr;
        int whose = -1;
        for (int n = 0; n < net::kMaxPlayers && whose < 0; ++n) {
            u8* friendCar = NetCarOf(n);
            if (!friendCar) continue;
            if (byEvent) {
                if (eventCar == friendCar) whose = n;
            } else {
                const float dx = *(volatile float*)(friendCar + 0x58) - *(volatile float*)((u8*)player + 0x58);
                const float dz = *(volatile float*)(friendCar + 0x60) - *(volatile float*)((u8*)player + 0x60);
                if (dx * dx + dz * dz < 40.f * 40.f) whose = n;
            }
        }
        if (whose >= 0) {
            Log("net partner: the game's get-in at player %d's car is left out (York is never its driver); York's state %u", whose, *(volatile u32*)((u8*)player + 0x654));
            const bool justOut = g_rideOutAt && (int)(GetTickCount() - g_rideOutAt) < 3000;
            if (!justOut && !g_ride.on && RideFnsOk() && RideFreePlay()) {
                g_rideAsked = GetTickCount();  // a passenger's seat, in this update's RideStep
                g_rideAskedWho = whose;
                if (!g_rideAsked) g_rideAsked = 1;
            } else if (*(volatile u32*)((u8*)player + 0x654) == 0x38) {
                ((SetStateFn)(uintptr_t)kSetStateFn)(player, 0);  // no seat to offer: York is let go of the door
            }
            return;
        }
    }
    ((PlayerFn)(uintptr_t)kGetInFn)(player);
}
void __attribute__((thiscall)) NetGetOutHook(void* player) {
    if (g_ride.on) {  // (not reached while the ride's mask bit idles the handler; kept in case a script lifts the bit)
        g_rideOutAsked = true;
        return;
    }
    ((PlayerFn)(uintptr_t)kGetOutFn)(player);
}

// Each update: the G key, the reasons to end the ride, and what the game needs every frame while it lasts. `car` is the friend's
// car as shown in this update (null = not shown), already placed.
void RideStep(u8* player, u8* car, bool friendDrives, const float yp[3]) {
    static bool wasDown = false, hinted = false;
    const HWND window = *(HWND volatile*)(uintptr_t)kGameWindowVa;
    // Getting in is the game's own prompt and button at the car's door (NetGetInHook), or G near the car. Getting out: E or G
    // (the game's own handler is idle during the ride, so its button does nothing then).
    const bool front = window && (GetForegroundWindow() == window || (g_twoRole == 2 && TwoInputFront())) && !NetChatBlocksInput();
    const bool down = front && ((GetAsyncKeyState('G') | (g_ride.on ? GetAsyncKeyState('E') : 0)) & 0x8000) != 0;
    const bool pressed = down && !wasDown && !g_held;  // (a script holds York: the key is not his now)
    wasDown = down;
    const u32 st = *(volatile u32*)(player + 0x654);
    g_rideSeen = GetTickCount();
    if (g_ride.on) {
        u8* ev = EventObject();
        u8* gm = *(u8* volatile*)(uintptr_t)kGameManagerPtrVa;
        const char* why = nullptr;
        if (!car || car != g_ride.car) why = "the car is gone";
        else if (!friendDrives) why = "the friend got out";
        else if (!RideFreePlay()) why = "a scene began";
        else if (st != 0x87) why = "the game changed York's state";
        else if (!(*(volatile u32*)(player + 0xDC) & 4)) why = "York is no longer attached";
        else if (!ev || !gm || ((EventCarFn)(uintptr_t)kEventCarFn)(ev) != car) why = "the game no longer takes the car as York's";
        else if (pressed || g_rideOutAsked) why = "the key";
        else if (RideSeatClash()) why = "another player took the same seat first";
        if (why) {
            // (the car may be one that this update did not show at all: whether it is still there is asked of the car itself)
            if (car && car == g_ride.car) RideExit(player, true, why);
            else RideEnd(player, why);
            return;
        }
        *(volatile u32*)(ev + 0xC) = *(volatile u32*)(car + 0x3C);  // scripts may rewrite both
        MaskHold();
        RideOpaque(car);
        ((PlayerAttachUpdateFn)(uintptr_t)kPlayerAttachUpdateFn)(player, 0);  // York with the car, this very update
        // The camera. State 87h selects the car camera (mode 9), which nobody runs for a car moved by hand. Running it from
        // here froze the game in the first test (0.8.6-test8: York sat, the car drove off, the game hung), so by default the
        // mode York walked with is put back and the game's own walking camera follows him in his seat.
        u8* cam = *(u8* volatile*)(uintptr_t)kCameraObjPtrVa;
        if (g_cfg.netRideCamera == 2) {
            ((CarCameraFn)(uintptr_t)kCarCameraFn)();
        } else if ((g_cfg.netRideCamera == 1 || g_cfg.netRideCamera == 3) && cam && (uintptr_t)cam >= 0x10000 && *(volatile int*)(cam + 0x154) == 9 && g_ride.walkCamera >= 0 &&
                   g_ride.walkCamera <= 0x10 && g_ride.walkCamera != 9) {
            ((CameraModeFn)(uintptr_t)kCameraModeFn)(cam, g_ride.walkCamera);
            static int told = 0;
            if (told++ < 6) Log("net partner: the passenger's camera: mode %d put back (it is %d now)", g_ride.walkCamera, *(volatile int*)(cam + 0x154));
        }
        return;
    }
    g_rideOutAsked = false;
    // The game's get-in at this car (its own prompt and button) was turned into a request a moment ago: York is at the door.
    bool asked = g_rideAsked && (int)(GetTickCount() - g_rideAsked) < 1000;
    if (g_rideAsked && !asked) g_rideAsked = 0;
    // State 38h plays York getting in through the driver's door, and only its end asks for the seat (NetGetInHook): he was seen
    // taking the wheel and sat beside it a moment later. The game has no motion for the other door, so the seat is taken as soon
    // as the state begins at this car. (After 87h and 88h the same state is getting out of his own car. The car of the state is
    // CGame+8C57Ch.)
    static u32 stateWas = 0;
    static bool fromCar = false;
    if (st != stateWas) fromCar = st == 0x38 && (stateWas == 0x87 || stateWas == 0x88);
    stateWas = st;
    if (!asked && st == 0x38 && !fromCar && car && friendDrives && !(g_rideOutAt && (int)(GetTickCount() - g_rideOutAt) < 3000) && RideFnsOk() && RideFreePlay()) {
        u8* gm = *(u8* volatile*)(uintptr_t)kGameManagerPtrVa;
        u8* ev = EventObject();
        if (gm && ev && *(u8* volatile*)(gm + 0x8C57C) == car) {
            asked = true;
            // what the state may have set by now and takes back itself at its end (004DE840..004DE8BE)
            *(volatile u32*)(ev + 4) &= ~0x100000u;
            *(volatile u32*)(gm + 0x8C5CC) &= ~0x4004000u;
            *(volatile u8*)(player + 0xA8C) = 0;
        }
    }
    const bool onFoot = st != 0x87 && st != 0x88;
    float d2 = 1.0e12f;
    if (car) {
        const float dx = *(volatile float*)(car + 0x58) - yp[0], dz = *(volatile float*)(car + 0x60) - yp[2];
        d2 = dx * dx + dz * dz;
    }
    MaskRelease();  // the mask bit is the ride's only
    if (!car || !friendDrives || !onFoot || d2 > 32.f * 32.f) {
        hinted = false;
        if (asked) {  // the game's get-in was left out but there is no seat to take: York is let go of the door
            g_rideAsked = 0;
            if (st == 0x38) ((SetStateFn)(uintptr_t)kSetStateFn)(player, 0);
        }
        return;
    }
    const bool can = RideFnsOk() && RideFreePlay();
    if (!hinted) {
        hinted = true;
        Log("net partner: York stands by the friend's car (state %u, %d units): the seat beside the driver is %s", st, (int)Sqrtf(d2),
            can ? "offered" : "not offered (not free play, or the game's functions differ)");
        if (can) ShowNotice(L"Сісти поруч із водієм", L"The seat beside the driver", L"Кнопка гри «сісти в машину» біля дверей, або G. Вийти: E або G.",
                            L"The game's own \"get in\" button at the door, or G. To get out: E or G.", 5);
    }
    if ((pressed || asked) && can) {
        g_rideAsked = 0;
        Log("net partner: the seat is asked for (%s), York's state %u", asked ? "the game's get-in" : "the G key", st);
        stateWas = 0x87;
        if (!RideEnter(player, car) && *(volatile u32*)(player + 0x654) == 0x38) ((SetStateFn)(uintptr_t)kSetStateFn)(player, 0);  // not left at the door
    }
}
// ---- The friend's weapon, aiming and shots (all from reading the game's code, see docs of 0.7.17-test12) ----
// Aiming, firing and reloading never reach the main motion: the game plays them on layer 0 of the actor, over the upper body
// (the subtree of N_BODY1): obj->vtbl[58h](layer, motion, 0, 0, 1) then obj->vtbl[5Ch](layer, "N_BODY1", blend), a negative blend
// takes it off. The layer's animator is at obj+280h (motion +14h, time +1Ch), bit 0 of the word at obj+288h = it is on. Up and
// down the game turns the node PM_WAIST by hand: a quaternion in the node's record, [obj+1E4h] + index * A0h, index at obj+5FEh.
// The flash and the bang of a shot are FUN_0044D710 at the weapon's node PN_MUZZLE; no bullet is made, so nothing is hurt.
constexpr u32 kWeaponMakeFn = 0x4DEDA0, kShotFxFn = 0x44D710, kNodeMatrixFn = 0x6C3B80, kResByNameFn = 0x6B2C30, kLayerPlayFn = 0x416E80, kLayerBlendFn = 0x40FCF0;
typedef void*(__attribute__((cdecl)) * WeaponMakeFn)(void* owner, int item, int hand, int flag);
typedef void(__attribute__((stdcall)) * ShotFxFn)(int fx, float* matrix, int* sound, int mode, void*, void*);
typedef float*(__attribute__((thiscall)) * NodeMatrixFn)(void* obj, int node, int);
typedef void*(__attribute__((thiscall)) * ResByNameFn)(void* res, const char* name, int);
typedef void(__attribute__((thiscall)) * LayerPlayFn)(void* obj, int layer, void* motion, float start, float blend, int keep);
typedef void(__attribute__((thiscall)) * LayerBlendFn)(void* obj, int layer, const char* node, float blend);
bool NetArmsOk(u8* doll) {
    static const u8 kMake[8] = {0x83, 0xEC, 0x0C, 0x8B, 0x54, 0x24, 0x1C, 0x8B}, kFx[8] = {0x83, 0xEC, 0x20, 0x56, 0x8B, 0x74, 0x24, 0x28},
                    kMatrix[8] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x10, 0x89, 0x4D}, kByName[8] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08, 0x89, 0x4D};
    static int ok = -1;
    if (ok < 0) {
        ok = BytesMatch(kWeaponMakeFn, kMake, 8) && BytesMatch(kShotFxFn, kFx, 8) && BytesMatch(kNodeMatrixFn, kMatrix, 8) && BytesMatch(kResByNameFn, kByName, 8);
        if (!ok) Log("net partner: the game's weapon functions differ from DP.exe 1.01b: the friend has no weapon and no shots");
    }
    const u32* vt = *(u32* volatile*)doll;
    return ok == 1 && g_cfg.netWeapons && NetFnsOk() && vt[0x58 / 4] == kLayerPlayFn && vt[0x5C / 4] == kLayerBlendFn;
}
// What this York holds and does with it, for the friend.
void NetArmsMine(u8* player, u8* gm, void* res, NetPeerState* me) {
    static void* lastMotion = nullptr;
    static float lastTime = 0.f, lastClip = 0.f;
    static int lastItem = -1;
    static u32 seq = 0, shots = 0;
    me->layerMotion = -1;
    void* mgr = *(void* volatile*)(uintptr_t)kObjMgrPtrVa;
    u8* w = mgr ? (u8*)((ObjLookupFn)(uintptr_t)kObjLookupFn)(mgr, *(volatile u32*)(player + 0x864)) : nullptr;
    if (w && CarReadable(w)) me->weapon = *(volatile int*)(w + 0x4A8);
    if (me->weapon < 0 || me->weapon > 0x16D) me->weapon = 0;
    u8* layer = *(u8* volatile*)(player + 0x280);
    const bool on = layer && CarReadable(layer) && (*(volatile u16*)(player + 0x288) & 1);
    void* motion = on ? *(void* volatile*)(layer + 0x14) : nullptr;
    if (motion && res) {
        const int id = ((ResIdOfFn)(uintptr_t)kResIdOfFn)(res, motion);
        const float t = *(volatile float*)(layer + 0x1C);
        if (id > 0 && id <= 0xFFFF) {
            me->layerMotion = id;
            me->layerOn = true;
            if (motion != lastMotion || t < lastTime - 0.5f) ++seq;  // another one, or the same one from its start (the next shot)
            lastTime = t;
        }
    }
    lastMotion = motion;
    me->layerSeq = seq;
    const int waist = *(volatile short*)(player + 0x5FE);
    u8* nodes = *(u8* volatile*)(player + 0x1E4);
    if (me->layerOn && waist >= 0 && waist < 256 && nodes && CarReadable(nodes + waist * 0xA0)) {
        for (int i = 0; i < 4; ++i) me->waist[i] = *(volatile float*)(nodes + waist * 0xA0 + 4 * i);
        me->waistOn = true;
    }
    // a shot: the clip of the weapon in hand went down (FUN_004FE190 takes one for every shot, the endless pistol too)
    const int item = *(volatile int*)(gm + 0x98E48);
    if (item > 0 && item <= 0x16D) {
        const float clip = *(volatile float*)(gm + 0x98E50 + item * 4);
        if (item == lastItem && clip < lastClip && lastClip - clip < 50.f) ++shots;
        lastClip = clip;
    }
    lastItem = item;
    me->shots = shots;
}
// The friend's figure: his weapon in its right hand, the motion of his upper body, the turn of his waist, the flash of his shots.
void NetArmsShow(u8* doll, u8* gm, void* res, const NetPeerState* peer, bool shown) {
    u8*& lastDoll = g_nf.armsDoll;  // (what was kept in statics while there was one figure is this figure's now)
    bool& layerOn = g_nf.layerOn;
    bool& shotsKnown = g_nf.shotsKnown;
    u32& layerSeq = g_nf.layerSeq;
    u32& shots = g_nf.shots;
    int& layerId = g_nf.layerId;
    DWORD& askedAt = g_nf.weaponAsked;
    if (doll != lastDoll) { lastDoll = doll; layerOn = false; layerId = -1; }
    if (!NetArmsOk(doll)) return;
    const int item = shown && net::FigureItem(peer->weapon) ? peer->weapon : 0;
    u8* w = NetWeaponAlive();
    if (w && item != g_netWeaponItem) { NetWeaponDrop(item ? "another one" : "put away or not seen"); w = nullptr; }
    u8* items = *(u8* volatile*)(gm + 0x835000);
    if (!w && item > 0 && items && CarReadable(items + item * 0xDC) && GetTickCount() - askedAt > 2000) {
        askedAt = GetTickCount();
        // its model and texture by the item's name, as the item object itself asks for them; without them nothing is made
        char xmd[40], xpc[40];
        const char* name = (const char*)(items + item * 0xDC);
        int len = 0;
        while (len < 24 && name[len] > 32 && name[len] < 127) ++len;
        if (len > 0 && len < 24 && name[len] == 0) {
            wsprintfA(xmd, "%s.XMD", name);
            wsprintfA(xpc, "%s.XPC", name);
            const char* const files[2] = {xpc, xmd};
            for (const char* file : files) {
                if (!res || ((ResByNameFn)(uintptr_t)kResByNameFn)(res, file, 1)) continue;
                static const u8 kNumber[8] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08, 0x89, 0x4D};
                typedef int(__attribute__((thiscall)) * NumberFn)(void*, const char*, int, int);
                const int id = BytesMatch(0x6B2AD0, kNumber, 8) ? ((NumberFn)(uintptr_t)0x6B2AD0)(res, file, 1, 0) : -1;
                if ((id >= 0x14B9 && id <= 0x1540) || (id >= 0xE39 && id <= 0xE3D)) NetFetch(id, "the weapon's file");  // (the weapons' folders and the rods')
            }
            if (res && ((ResByNameFn)(uintptr_t)kResByNameFn)(res, xpc, 1) && ((ResByNameFn)(uintptr_t)kResByNameFn)(res, xmd, 1)) {
                u8* made = (u8*)((WeaponMakeFn)(uintptr_t)kWeaponMakeFn)(doll, item, 1, 1);
                if (made && CarReadable(made)) {
                    g_netWeapon = w = made;
                    g_netWeaponHandle = *(volatile u32*)(made + 0x3C);
                    g_netWeaponItem = item;
                    if (!NetWeaponAlive()) w = nullptr;
                }
                Log("net partner: the friend's weapon, item %d (%s): %s (object %08X)", item, name, w ? "in the figure's hand" : "the game made none", (u32)(uintptr_t)made);
            } else {
                Log("net partner: the friend's weapon, item %d (%s): its model is not in memory here, not shown", item, name);
            }
        }
    }
    // a rod bends as its angler moves
    if (w && net::RodItem(g_netWeaponItem) && res) {
        const int rod = net::RodMotion(peer->motion);
        if (rod) {
            void* m = ((ResObjectFn)(uintptr_t)kMotionByIdFn)(res, (u32)rod, 1);
            if (!m && NetFetch(rod, "a rod's motion")) m = ((ResObjectFn)(uintptr_t)kMotionByIdFn)(res, (u32)rod, 1);
            if (m && *(void* volatile*)(w + 0x18C) != m) ((PlayMotionFn)(uintptr_t)(*(u32* volatile*)w)[0x54 / 4])(w, m, 0.f, 4.f, 1, 0);
        }
    }
    // the upper body
    const bool wantLayer = shown && peer->layerOn && peer->layerMotion > 0;
    if (wantLayer && res) {
        if (!layerOn || peer->layerMotion != layerId || peer->layerSeq != layerSeq) {
            if (void* m = NetMotionById(res, peer->layerMotion)) {
                ((LayerPlayFn)(uintptr_t)kLayerPlayFn)(doll, 0, m, 0.f, 0.f, 1);
                ((LayerBlendFn)(uintptr_t)kLayerBlendFn)(doll, 0, "N_BODY1", layerOn ? 0.f : 5.f);
                if (!layerOn) Log("net partner: the figure's upper body plays motion %04X (aiming or a blow)", peer->layerMotion);
                layerOn = true;
            }
            layerId = peer->layerMotion;
            layerSeq = peer->layerSeq;
        }
    } else if (layerOn) {
        ((LayerBlendFn)(uintptr_t)kLayerBlendFn)(doll, 0, "N_BODY1", -5.f);
        layerOn = false;
    }
    const int waist = *(volatile short*)(doll + 0x5FE);
    u8* nodes = *(u8* volatile*)(doll + 0x1E4);
    if (layerOn && peer->waistOn && waist >= 0 && waist < 256 && nodes && CarReadable(nodes + waist * 0xA0))
        for (int i = 0; i < 4; ++i) *(volatile float*)(nodes + waist * 0xA0 + 4 * i) = peer->waist[i];
    // a shot: the flash and the sound at the muzzle of the figure's weapon
    u32 fired = 0;
    if (shown) {
        fired = shotsKnown ? peer->shots - shots : 0;
        shots = peer->shots;
    }
    shotsKnown = shown;
    if (fired && fired < 8 && shown && w && items && GetTickCount() - g_nf.flashAt >= 40) {
        g_nf.flashAt = GetTickCount();
        const int fx = *(volatile short*)(items + g_netWeaponItem * 0xDC + 0xCC);
        void* model = *(void* volatile*)(w + 0x160);
        const int node = model ? ((NodeIndexFn)(uintptr_t)kNodeIndexFn)(model, "PN_MUZZLE") : -1;
        static bool told = false;
        if (fx >= 0 && fx < 256 && node >= 0) {
            float* m = ((NodeMatrixFn)(uintptr_t)kNodeMatrixFn)(w, node, 0);
            const int it = g_netWeaponItem, mode = it == 0x18 || it == 0x39 || it == 0x19 || it == 0x3A ? -1 : 0;
            if (m && CarReadable(m)) ((ShotFxFn)(uintptr_t)kShotFxFn)(fx, m, nullptr, mode, nullptr, nullptr);
        }
        if (!told) {
            told = true;
            Log("net partner: the friend fired (item %d, flash %d, muzzle node %d)", g_netWeaponItem, fx, node);
        }
    }
}
float FRoot(float v) { __asm__("fsqrt" : "+t"(v)); return v; }
// ---- The friend's fishing: what he holds up, and his line ----
// The catch is an object made and hung into the hand as the game does it for its angler (614555..614A72), without the mind of its own
// a fish there has (612BA0) and without the bodies of the physics.
void NetCatchShow(u8* doll, void* res, int busy) {
    const net::Catch* c = net::CatchOf(busy);
    if (NetCatchAlive() && (!c || g_netCatchKind != busy)) NetCatchDrop();
    static DWORD asked = 0;
    if (!c || g_netCatch || !res || !NetFnsOk() || (asked && GetTickCount() - asked < 1000)) return;
    static const u8 kMake[8] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF, 0x68, 0x62, 0x88}, kModel[8] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF, 0x68, 0x5B, 0x87};
    void* mgr = *(void* volatile*)(uintptr_t)kObjMgrPtrVa;
    void* body = *(void* volatile*)(doll + 0x160);
    if (!mgr || !body || !BytesMatch(0x6C5930, kMake, 8) || !BytesMatch(kSetModelFn, kModel, 8)) return;
    asked = StampNow();
    if (((NodeIndexFn)(uintptr_t)kNodeIndexFn)(body, "PN_HANDL") < 0) return;
    const auto file = [res](int id) {
        void* f = ((ResObjectFn)(uintptr_t)kResObjectFn)(res, (u32)id, 1);
        return f || !NetFetch(id, "what he caught") ? f : ((ResObjectFn)(uintptr_t)kResObjectFn)(res, (u32)id, 1);
    };
    void* model = file(c->model);
    void* textures = file(c->textures);
    if (!model || !textures) return;
    typedef void*(__attribute__((thiscall)) * MakeFn)(void*, u32, u32, u32, u32);
    u8* o = (u8*)((MakeFn)(uintptr_t)0x6C5930)(mgr, 1, 0, 0, 1);
    if (!o) return;
    *(volatile u16*)(o + 0x2C) = 0x18;
    *(volatile u16*)(o + 0x30) = 0x45;
    ((SetModelFn)(uintptr_t)kSetModelFn)(o, model, textures, nullptr, 0);
    const float at[4] = {c->at[0], c->at[1], c->at[2], 0.f};
    ((AttachFn)(uintptr_t)kAttachFn)(o, doll, "PN_HANDL", at, nullptr, nullptr, 0);
    g_netCatch = o;
    g_netCatchHandle = *(volatile u32*)(o + 0x3C);
    g_netCatchKind = busy;
    static int said = 0;
    if (said < 12 && ++said) Log("net partner: the figure holds up a catch (%04X)%s", c->model, NetCatchAlive() ? "" : ", which the game does not know");
}
// The line. A thing that has the bit 8000h at +D8h is asked by the game, late in the picture of the scene, to draw what is its own
// (message 0Fh, 6D52F7); the game's angler has it and draws his line then, piece by piece (6127B0). The figure gets the bit while its
// player's line is in the water, and the question is answered here in its place.
struct NetLine {
    u8* doll;
    u8* rod;
    u32 dollHandle, rodHandle;
    int item;
    float water[3];
    DWORD at;
} g_lines[net::kMaxPlayers];
bool g_lineReady = false;
void NetLineShow(u8* doll, int who, const NetPeerState& peer, bool shown) {
    if (who < 0 || who >= net::kMaxPlayers || !g_lineReady) return;
    NetLine& l = g_lines[who];
    u8* rod = shown && peer.busy == net::kBusyLine && net::RodItem(g_netWeaponItem) ? NetWeaponAlive() : nullptr;
    if (rod && net::LineOk(peer.pos, peer.carPos)) {
        l.doll = doll;
        l.dollHandle = *(volatile u32*)(doll + 0x3C);
        l.rod = rod;
        l.rodHandle = g_netWeaponHandle;
        l.item = g_netWeaponItem;
        for (int i = 0; i < 3; ++i) l.water[i] = peer.carPos[i];
        l.at = StampNow();
        *(volatile u32*)(doll + 0xD8) |= 0x8000u;
    } else if (l.doll) {
        if (l.doll == doll) *(volatile u32*)(doll + 0xD8) &= ~0x8000u;
        l = NetLine();
    }
}
void LinePiece(const float* a, const float* b, float clear) {
    float p[4] = {a[0], a[1], a[2], 1.f}, q[4] = {b[0], b[1], b[2], 1.f}, c1[4] = {1.f, 1.f, 1.f, clear}, c2[4] = {1.f, 1.f, 1.f, clear};
    ((void(__cdecl*)(float*, float*, float*, float*))(uintptr_t)0x6127B0)(p, q, c1, c2);
}
void LineDraw(const NetLine& l) {
    void* mgr = *(void* volatile*)(uintptr_t)kObjMgrPtrVa;
    if (!mgr || ((ObjLookupFn)(uintptr_t)kObjLookupFn)(mgr, l.rodHandle) != l.rod) return;
    void* model = *(void* volatile*)(l.rod + 0x160);
    if (!model) return;
    // along the rod, from ring to ring (the good rod has fourteen, the plain one eight)
    float from[3] = {0.f, 0.f, 0.f};
    bool have = false;
    for (int i = 1; i <= (l.item == 0xA0 ? 14 : 8); ++i) {
        char name[16];
        wsprintfA(name, "PN_STRING%d", i);
        const int node = ((NodeIndexFn)(uintptr_t)kNodeIndexFn)(model, name);
        const float* m = node >= 0 ? ((NodeMatrixFn)(uintptr_t)kNodeMatrixFn)(l.rod, node, 0) : nullptr;
        if (!m || !CarReadable(m)) continue;
        const float to[3] = {m[12], m[13], m[14]};
        if (have) LinePiece(from, to, 0.5f);
        for (int k = 0; k < 3; ++k) from[k] = to[k];
        have = true;
    }
    if (!have || !net::LineOk(from, l.water)) return;
    // and from its tip to the water, a little slack
    constexpr int kPieces = 12;
    const float x = l.water[0] - from[0], z = l.water[2] - from[2], slack = FRoot(x * x + z * z) * 0.05f;
    float a[3] = {from[0], from[1], from[2]};
    for (int i = 1; i <= kPieces; ++i) {
        const float t = (float)i / (float)kPieces;
        float b[3];
        for (int k = 0; k < 3; ++k) b[k] = from[k] + (l.water[k] - from[k]) * t;
        b[1] -= 4.f * slack * t * (1.f - t);
        if (b[1] < l.water[1]) b[1] = l.water[1];
        LinePiece(a, b, 0.4f);
        for (int k = 0; k < 3; ++k) a[k] = b[k];
    }
}
void __attribute__((thiscall)) DrawAskedHook(void* self, u8* thing, u32 message, void* arg) {
    for (NetLine& l : g_lines) {
        if (!l.doll || l.doll != thing || message != 0xF || l.dollHandle != *(volatile u32*)(thing + 0x3C)) continue;
        if (GetTickCount() - l.at < 500 && !*(volatile u8*)(uintptr_t)0x1476A1E) LineDraw(l);
        return;
    }
    ((void(__attribute__((thiscall)) *)(void*, void*, u32, void*))(uintptr_t)0x402870)(self, thing, message, arg);
}
void InstallNetLine() {
    static const u8 kPiece[8] = {0x83, 0xEC, 0x18, 0x53, 0x8B, 0x5C, 0x24, 0x28}, kSend[8] = {0xA1, 0x2C, 0x13, 0x48, 0x01, 0x53, 0x8B, 0x5C};
    g_lineReady = BytesMatch(0x6127B0, kPiece, 8) && BytesMatch(0x402870, kSend, 8) && PatchCall(kSiteDrawAsked.va, kSiteDrawAsked.bytes, kSiteDrawAsked.len, (const void*)DrawAskedHook);
    Log("net partner: another player's fishing line is %s", g_lineReady ? "ready" : "not ready, the game's code differs");
}
// ---- One update of the multiplayer's figures ---------------------------------------------------------------------------------
// This York's state goes out once (NetMineStep); then every other player's state comes in and is shown on his own figure
// (NetShowStep, once for each figure); then the ride, which is about one car at most (NetFiguresStep).
net::PaceWatch g_yorkPace;  // stands, walks or runs (all zero bytes to begin with)
struct NetMine {        // what the figures' steps need to know about this York in this update
    u32 st;             // his state (player+654h)
    u8* myCar;          // the car he drives, null on foot and as a passenger
    u32 zone[3];
    bool withCar;       // he is getting in, at the wheel or getting out
};
int g_mineNumber = -1;  // the number of the car this York drove last
DWORD g_mineAt = 0;     // and when he was last seen in it
// Whose car York may get into in this update: every figure's step says what it showed.
struct RideCand {
    u8* car;
    bool drives;
} g_rideCand[net::kMaxPlayers];
// Which player each figure shows: figure 0 is the one in the plain globals, the others are g_figMore[0..].
constexpr int kNetFigures = net::kMaxPlayers - 1;
int g_figWho[kNetFigures] = {-1, -1, -1};
// ---- The torch of another player's York. This York's own is two light objects of the game (player+848h and +84Ch, made in his
// constructor at 507EEB and 50812A, led along the node PN_LIGHT of his model by 4FFF40 every update). A player whose torch is on
// gets a pair of his own, with the numbers of this York's: the two Yorks carry the same torch. A light nobody asked for in the
// last few updates goes: with its figure, with the session, before the level is taken down.
constexpr u32 kObjMakeFn = 0x6C5930, kObjHandleFn = 0x6C5FB0;
struct Torch { u8* obj[2]; u32 handle[2]; int idle; bool lit; float tilt; } g_torch[net::kMaxPlayers];
u8* TorchLight(Torch& t, int i) {
    void* mgr = *(void* volatile*)(uintptr_t)kObjMgrPtrVa;
    if (!t.obj[i]) return nullptr;
    if (!mgr || ((ObjLookupFn)(uintptr_t)kObjLookupFn)(mgr, t.handle[i]) != t.obj[i]) t.obj[i] = nullptr;
    return t.obj[i];
}
void TorchDrop(Torch& t) {
    for (int i = 0; i < 2; ++i)
        if (u8* l = TorchLight(t, i)) {
            typedef void(__attribute__((thiscall)) * DeleteSelfFn)(void*);
            ((DeleteSelfFn)(uintptr_t)(*(u32* volatile*)l)[0x30 / 4])(l);  // the game's own deferred delete
        }
    t = Torch();
}
void TorchGuard() {  // once an update, before the figures' step
    for (Torch& t : g_torch)
        if ((t.obj[0] || t.obj[1]) && ++t.idle > 3) TorchDrop(t);
}
u8* YorkLight(const u8* player, int i) {
    void* mgr = *(void* volatile*)(uintptr_t)kObjMgrPtrVa;
    const u32 handle = *(volatile const u32*)(player + (i ? 0x84C : 0x848));
    return mgr && handle && handle != 0xFFFFFFFFu ? (u8*)((ObjLookupFn)(uintptr_t)kObjLookupFn)(mgr, handle) : nullptr;
}
// The torch is on when its light is not hidden: the game's last word on it, after the car, the scenes and the players without one.
bool YorkTorchOn(const u8* player) {
    const u8* l = YorkLight(player, 1);
    return l && !(*(volatile const u32*)(l + 0xD8) & 0x40000000u);
}
int YorkTorchTilt(const u8* player) {  // where the camera points it, as the state carries it
    const u8* l = YorkLight(player, 1);
    const volatile float* d = (const volatile float*)(l + 0x168);
    if (!l) return 0;
    const float x = d[0], y = d[1], z = d[2], all = x * x + y * y + z * z;
    if (!(all > 0.01f && all < 100.f)) return 0;
    const float up = y / FRoot(all) * 127.f;
    return up > 127.f ? 127 : up < -127.f ? -127 : (int)up;
}
void TorchStep(const u8* player, u8* doll, int who, bool on, int tilt) {
    static const u8 kMake[8] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF, 0x68, 0x62, 0x88}, kHandle[8] = {0x55, 0x8B, 0xEC, 0x51, 0x89, 0x4D, 0xFC, 0x83},
                    kNode[8] = {0x53, 0x8B, 0x59, 0x04, 0x8B, 0x43, 0x68, 0x55}, kMatrix[8] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x10, 0x89, 0x4D};
    if (who < 0 || who >= net::kMaxPlayers) return;
    Torch& t = g_torch[who];
    t.idle = 0;
    if (on != t.lit) {
        t.lit = on;
        static int said = 0;
        if (said < 20) {
            ++said;
            Log("net partner: the torch of player %d is %s", who, on ? "on" : "off");
        }
    }
    if (!on) {
        for (int i = 0; i < 2; ++i)
            if (u8* l = TorchLight(t, i)) *(volatile u32*)(l + 0xD8) |= 0x40000000u;
        return;
    }
    void* mgr = *(void* volatile*)(uintptr_t)kObjMgrPtrVa;
    if (!mgr || !BytesMatch(kObjMakeFn, kMake, 8) || !BytesMatch(kObjHandleFn, kHandle, 8) || !BytesMatch(kNodeIndexFn, kNode, 8) || !BytesMatch(kNodeMatrixFn, kMatrix, 8)) return;
    // where he holds it: the node of the figure's own model, as the last update left it
    float at[3] = {g_dollBase[0], g_dollBase[1] + 13.f, g_dollBase[2]};
    if (void* model = *(void* volatile*)(doll + 0x160)) {
        const int node = ((NodeIndexFn)(uintptr_t)kNodeIndexFn)(model, "PN_LIGHT");
        const float* m = node >= 0 ? ((NodeMatrixFn)(uintptr_t)kNodeMatrixFn)(doll, node, 0) : nullptr;
        if (m && CarReadable(m)) {
            const float dx = m[12] - at[0], dy = m[13] - at[1], dz = m[14] - at[2];
            if (dx * dx + dy * dy + dz * dz < 30.f * 30.f)  // (a figure just moved: the node is still where it was)
                for (int i = 0; i < 3; ++i) at[i] = m[12 + i];
        }
    }
    t.tilt += ((float)tilt / 127.f - t.tilt) * 0.25f;  // (the states come less often than the pictures)
    const float up = t.tilt > 1.f ? 1.f : t.tilt < -1.f ? -1.f : t.tilt, flat = FRoot(1.f - up * up);
    const float dir[4] = {Sinf(g_dollYaw) * flat, up, Cosf(g_dollYaw) * flat, 0.f};
    for (int i = 0; i < 2; ++i) {
        const u8* own = YorkLight(player, i);
        u8* l = TorchLight(t, i);
        if (!l) {
            if (!own || g_held) continue;
            typedef void*(__attribute__((thiscall)) * MakeFn)(void*, u32, u32, u32, u32);
            typedef u32(__attribute__((thiscall)) * HandleFn)(void*, void*);
            l = (u8*)((MakeFn)(uintptr_t)kObjMakeFn)(mgr, 2, 0, 0, 1);  // what York's constructor asks for
            if (!l) continue;
            t.obj[i] = l;
            t.handle[i] = ((HandleFn)(uintptr_t)kObjHandleFn)(mgr, l);
            *(volatile u32*)(l + 0x130) = (*(volatile u32*)(l + 0x130) & 0xFFFFFFF8u) | (*(volatile const u32*)(own + 0x130) & 7u);
            *(volatile u16*)(l + 0x2C) = *(volatile const u16*)(own + 0x2C);
            *(volatile u32*)(l + 0xD8) |= 0x2180u;
            *(volatile u32*)(l + 0xDC) |= 0x10u;
            *(volatile u32*)(l + 0x138) |= *(volatile const u32*)(own + 0x138) & 0x60000000u;
        }
        if (own) {  // the numbers of the lamp: its kind, reach, cone and colour
            static const u16 kSame[] = {0xF0, 0x160, 0x164, 0x178, 0x17C, 0x180, 0x184, 0x274, 0x278, 0x27C, 0x280, 0x284};
            for (const u16 o : kSame) *(volatile u32*)(l + o) = *(volatile const u32*)(own + o);
        }
        for (int k = 0; k < 3; ++k) *(volatile float*)(l + 0x58 + 4 * k) = at[k];
        *(volatile float*)(l + 0x64) = 1.f;
        for (int k = 0; k < 4; ++k) *(volatile float*)(l + 0x168 + 4 * k) = dir[k];
        *(volatile u32*)(l + 0xD8) &= ~0x40000000u;
        typedef void(__attribute__((thiscall)) * MovedFn)(void*, int);
        ((MovedFn)(uintptr_t)(*(u32* volatile*)l)[0x10 / 4])(l, 3);  // as 4FFF40 does after it moved York's own
    }
}

// ---- The steps of the other players. The game sounds a step when a foot of the model comes within half a unit of the ground
// (417020), and the sound follows what is underfoot (4154D0: 50h + twice the row 469590 gives). It leaves the figures' kind out
// (4761B8), and knows no ground for them: so the row comes with the player's state and the rest is done here as there.
int YorkFloor(const u8* player) {
    const u64 on = ((u64(__attribute__((thiscall)) *)(const void*))(uintptr_t)0x413F90)(player);  // (rain on open ground included)
    if (!on) return 3;
    void* sounds = ((void*(__cdecl*)())(uintptr_t)0x4183D0)();
    return (int)(((u32(__attribute__((thiscall)) *)(void*, u32, u32))(uintptr_t)0x469590)(sounds, (u32)on, (u32)(on >> 32)) & 15u);
}
void StepsStep(u8* doll, int who, bool walks, int floor) {
    struct Feet { bool up[2]; DWORD at; };
    static Feet feet[net::kMaxPlayers];
    if (who < 0 || who >= net::kMaxPlayers) return;
    Feet& f = feet[who];
    void* model = walks ? *(void* volatile*)(doll + 0x160) : nullptr;
    if (!model) {
        f.up[0] = f.up[1] = false;
        return;
    }
    static const char* const kFoot[2] = {"N_FOOTL2", "N_FOOTR2"};
    for (int i = 0; i < 2; ++i) {
        const int node = ((NodeIndexFn)(uintptr_t)kNodeIndexFn)(model, kFoot[i]);
        const float* m = node >= 0 ? ((NodeMatrixFn)(uintptr_t)kNodeMatrixFn)(doll, node, 0) : nullptr;
        if (!m || !CarReadable(m)) continue;
        const float dx = m[12] - g_dollBase[0], dz = m[14] - g_dollBase[2], high = m[13] - g_dollBase[1];
        if (dx * dx + dz * dz > 15.f * 15.f || high > 10.f || high < -10.f) continue;  // (a figure just moved: the node is still where it was)
        if (high > 0.5f || high < -0.5f) {
            f.up[i] = true;
            continue;
        }
        if (!f.up[i]) continue;
        f.up[i] = false;
        const DWORD now = GetTickCount();
        if (now - f.at < 120) continue;
        f.at = now;
        ((u32(__attribute__((thiscall)) *)(void*, u32, u32))(uintptr_t)0x4608C0)(doll, 0x50u + 2u * ((u32)floor & 15u), 9);
    }
}

struct FigKeep {  // the plain globals of one figure while another one has them
    u8* doll = nullptr;
    u32 handle = 0;
    float base[3] = {0.f, 0.f, 0.f}, yaw = 0.f;
    int idleId = (int)kNpcIdleMotion, partnerState = -1;
    int suitRow = 0, suitFailed = -1;
    u8* weapon = nullptr;
    u32 weaponHandle = 0;
    int weaponItem = 0;
    u8* held = nullptr;
    u32 heldHandle = 0;
    int heldKind = 0;
    bool seated = false;
    void* motion = nullptr;
    float frame = -1.f, rate = 1.f;
    NetFig nf;
};
FigKeep g_figMore[kNetFigures - 1];
template <class T> inline void Exchange(T& a, T& b) {
    const T t = a;
    a = b;
    b = t;
}
// The figure kept in `k` and the one in the globals change places. Called in pairs round one figure's step.
void FigSwap(FigKeep& k) {
    Exchange(k.doll, g_doll);
    Exchange(k.handle, g_dollHandle);
    for (int i = 0; i < 3; ++i) Exchange(k.base[i], g_dollBase[i]);
    Exchange(k.yaw, g_dollYaw);
    Exchange(k.idleId, g_dollIdleId);
    Exchange(k.partnerState, g_partnerState);
    Exchange(k.suitRow, g_netSuitRow);
    Exchange(k.suitFailed, g_netSuitFailed);
    Exchange(k.weapon, g_netWeapon);
    Exchange(k.weaponHandle, g_netWeaponHandle);
    Exchange(k.weaponItem, g_netWeaponItem);
    Exchange(k.held, g_netCatch);
    Exchange(k.heldHandle, g_netCatchHandle);
    Exchange(k.heldKind, g_netCatchKind);
    Exchange(k.seated, g_netSeated);
    Exchange(k.motion, g_netMotion);
    Exchange(k.frame, g_netFrame);
    Exchange(k.rate, g_netRate);
    Exchange(k.nf, g_nf);
}

// The game's fishing puts York out of sight and lets a copy of him fish, an object of its own (type 43h, made by 60E310, held at 1470684h
// until it is done). His place and his motions are the copy's then, and in its hand is the rod.
constexpr u32 kAnglerVtable = 0x7802A4;
u8* NetAngler() {
    u8* a = *(u8* volatile*)(uintptr_t)0x1470684;
    void* mgr = *(void* volatile*)(uintptr_t)kObjMgrPtrVa;
    if (!a || !mgr || IsBadReadPtr(a, 0x840) || *(volatile u32*)a != kAnglerVtable || *(volatile u32*)(a + 0x81C)) return nullptr;
    return ((ObjLookupFn)(uintptr_t)kObjLookupFn)(mgr, *(volatile u32*)(a + 0x3C)) == a ? a : nullptr;
}

// This York's state for the other players, and what the figures' steps need of it. `doll` is the first figure (only asked
// whether the game's weapon functions are as expected).
void NetMineStep(u8* player, u8* doll, const float yp[3], NetMine* mine) {
    u8* gm = *(u8* volatile*)(uintptr_t)kGameManagerPtrVa;
    void* res = ((ResMgrFn)(uintptr_t)kResourceMgrFn)();
    const u32 st = *(volatile u32*)(player + 0x654);
    const int mineKind = g_yorkPace.kind;  // (kept by PartnerTick)
    NetPeerState me = {};
    for (int i = 0; i < 3; ++i) {
        me.pos[i] = me.carPos[i] = yp[i];
        me.zone[i] = gm ? *(volatile u32*)(gm + 0x834FE0 + 4 * i) : 0;
    }
    me.yaw = *(volatile float*)(player + 0x7C);
    me.carRot[1] = me.yaw;
    const bool riding = g_ride.on;  // a passenger of another player's car: in state 87h too, but the car is not this York's
    u8* myCar = !riding && (st == 0x87 || st == 0x88) ? DrivenCar(player) : nullptr;
    me.inCar = !riding && (st == 0x87 || st == 0x88);
    me.passenger = riding;
    me.rideWith = riding ? g_ride.who : -1;  // whose car, and on which seat
    me.seat = riding ? g_ride.seat : 0;
    me.kind = me.inCar ? 3 : mineKind;
    me.motion = -1;
    u8* const angler = NetAngler();
    u8* const body = angler ? angler : player;
    if (angler) {
        me.kind = 0;
        me.yaw = *(volatile float*)(angler + 0x7C);
        for (int i = 0; i < 3; ++i) me.pos[i] = *(volatile float*)(angler + 0x58 + 4 * i);
    }
    void* playing = *(void* volatile*)(body + 0x18C);
    if (res && playing && NetFnsOk()) me.motion = ((ResIdOfFn)(uintptr_t)kResIdOfFn)(res, playing);
    if (me.motion < -1 || me.motion > 0xFFFF) me.motion = -1;
    // where the motion stands and how fast it plays: the game sets the rate every update while York walks (its parameter table),
    // and the frame keeps the other game's copy of the cycle in step with this one
    me.motionFrame = *(volatile float*)(body + 0x194);
    me.motionRate = *(volatile float*)(body + 0x1F8);
    if (!(me.motionFrame >= 0.f && me.motionFrame < 1.0e6f)) me.motionFrame = -1.f;
    if (!(me.motionRate > 0.f && me.motionRate < 100.f)) me.motionRate = 1.f;
    // While the animator is in state 1 of play mode 0 it holds the motion at its start frame (+19Ch) and +194h counts the fade
    // instead (up to +1A4h; the game's own step, 006B8A34): York stopping after a run. The figure ran ahead by the length of
    // the fade and was set back by twenty frames each time.
    if (*(volatile u16*)(body + 0x1A8) == 1 && *(volatile u32*)(body + 0x1AC) == 0) {
        const float left = *(volatile float*)(body + 0x1A4) - *(volatile float*)(body + 0x194), start = *(volatile float*)(body + 0x19C);
        if (left > 0.01f && start >= 0.f && start < 1.0e6f) {
            me.motionFrame = start;
            me.motionRate = left < 99.f ? -left : -99.f;
        }
    }
    // the suit: the row the game itself takes for York's costume (FUN_005FB4D0)
    if (gm) {
        int row = *(volatile int*)(gm + 0xCED48);
        if (*(volatile u8*)(gm + 0x8CA12) == 4) row += 10;
        if (*(volatile u8*)(gm + 0x8C5E4) != 1) row += 20;  // a byte (0.7.17-test12 read four: always "not 1", York stood without his jacket)
        if (*(volatile u8*)(gm + 0x8CA12) == 4 && *(volatile u8*)(gm + 0x8C5E4) == 3) row = 40;
        me.suit = row >= 0 && row < 41 ? row : 0;
    }
    if (gm) {
        const int who = *(volatile signed char*)(gm + 0x8CA12);
        if (who >= 0 && who <= 4) {
            const float have = *(volatile float*)(gm + 0xCEB88 + who * 4), full = *(volatile float*)(gm + 0xCEB74 + who * 4);
            if (full >= 1.f && full < 30000.f && have >= 0.f) {
                const int percent = (int)(have / full * 100.f + 0.99f);
                me.health = percent < 1 ? 1 : percent > 100 ? 100 : percent;
            }
        }
    }
    if (myCar) {
        // The car's own place and its three angles. (Up to 0.7.17-test11 the height sent was York's in the seat, 3.3 units under
        // the car's own in the log of test11: the friend's car drove half in the road.)
        me.carPos[0] = *(volatile float*)(myCar + 0x58);
        me.carPos[1] = *(volatile float*)(myCar + 0x5C);
        me.carPos[2] = *(volatile float*)(myCar + 0x60);
        for (int i = 0; i < 3; ++i) me.carRot[i] = *(volatile float*)(myCar + 0x78 + 4 * i);
        me.car = (int)*(volatile u16*)(myCar + 0x2E);
        me.carSpeed = *(volatile float*)(myCar + 0x13E4);
        me.carSteer = *(volatile float*)(myCar + 0x4E0);
        if (!(me.carSpeed > -2000.f && me.carSpeed < 2000.f)) me.carSpeed = 0.f;
        if (!(me.carSteer > -4.f && me.carSteer < 4.f)) me.carSteer = 0.f;
        me.carLamps = *(volatile u32*)(myCar + 0x434) & net::kCarLampBits;
        g_mineNumber = me.car;
        g_mineAt = GetTickCount();
        static u8* told = nullptr;
        if (told != myCar) {
            told = myCar;
            Log("net partner: York's car is %08X: number %d, subtype %d, its place %d %d %d and York's in the seat %d %d %d (thousandths), angles %d %d %d", (u32)(uintptr_t)myCar, me.car,
                (int)*(volatile signed char*)(myCar + 0x474), (int)(*(volatile float*)(myCar + 0x58) * 1000.f), (int)(*(volatile float*)(myCar + 0x5C) * 1000.f),
                (int)(*(volatile float*)(myCar + 0x60) * 1000.f), (int)(yp[0] * 1000.f), (int)(yp[1] * 1000.f), (int)(yp[2] * 1000.f), (int)(me.carRot[0] * 1000.f),
                (int)(me.carRot[1] * 1000.f), (int)(me.carRot[2] * 1000.f));
        }
    }
    me.light = YorkTorchOn(player);
    me.tilt = me.light ? YorkTorchTilt(player) : 0;
    me.floor = YorkFloor(player);
    if (gm && !me.inCar && NetArmsOk(doll)) NetArmsMine(player, gm, res, &me);
    if (angler) {
        const u8* rod = *(u8* volatile*)(angler + 0x7E0);
        me.weapon = rod && CarReadable(rod) ? *(const volatile int*)(rod + 0x4A8) : 0;
        if (!net::RodItem(me.weapon)) me.weapon = 0;
        me.layerOn = me.waistOn = me.light = false;
        me.layerMotion = -1;
        me.busy = net::kBusyFishing;
        const u8* line = *(u8* volatile*)(angler + 0x83C);
        const u8* catchNow = *(u8* volatile*)(angler + 0x7E8);
        if (catchNow && CarReadable(catchNow)) {
            const int kind = net::BusyOfCatch(*(volatile int*)(angler + 0x64C), *(volatile int*)(angler + 0x648));
            if (kind) me.busy = kind;
        } else if (line && !IsBadReadPtr(line, 0xA04)) {
            // the line is in the water in these three of its modes (611250): it waits, a fish has it, it bites
            const int mode = *(const volatile int*)(line + 0x9CC);
            float water[3];
            for (int i = 0; i < 3; ++i) water[i] = *(const volatile float*)(line + 0x9E4 + 4 * i);
            if ((mode == 6 || mode == 7 || mode == 10) && net::LineOk(me.pos, water)) {
                me.busy = net::kBusyLine;
                for (int i = 0; i < 3; ++i) me.carPos[i] = water[i];
            }
        }
    } else if (*(volatile u8*)(player + 0x673)) {  // the step of a game of darts (4E6010), 0 = none is played; the darts are his item 1Eh
        me.busy = net::kBusyDarts;
        if (!me.weapon) me.weapon = 0x1E;
    }
    static int busySaid = 0;
    if (net::BusyKind(me.busy) != busySaid) {
        busySaid = net::BusyKind(me.busy);
        Log("net partner: York %s", busySaid == net::kBusyFishing ? "fishes" : me.busy == net::kBusyDarts ? "plays darts" : "has done with fishing or darts");
    }
    NetWorldMine(&me);
    NetCoopExchange(me);
    {
        NetPeerState server;
        if (NetCoopServer(&server)) NetWorldFollow(server);  // the day is the server's, whoever the figures show
        NetCoopPeer(&server);  // keeps "the main other player" decided (the link's numbers, /tp, the minimap point)
    }
    mine->st = st;
    mine->myCar = myCar;
    for (int i = 0; i < 3; ++i) mine->zone[i] = me.zone[i];
    mine->withCar = st == 0x38 || st == 0x87 || st == 0x88;
}

// The figure's bodies of the physics (its clothes and hair) go, by the game's own function, and its flag that asks for them.
void NetBodiesAway(u8* doll, const char* why) {
    static const u8 kFree[8] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x44, 0x89, 0x4D};
    volatile u32* bits = (volatile u32*)(doll + 0xDC);
    if (!(*bits & 0x100000u) || !BytesMatch(0x718F00, kFree, 8)) return;
    *bits &= ~0x100000u;
    typedef void(__thiscall* FreeFn)(void*);
    if (*(void* volatile*)(doll + 0x264)) ((FreeFn)(uintptr_t)0x718F00)(doll);
    static int said = 0;
    if (!g_nf.bodiesTaken && said < 30) {
        ++said;
        Log("net partner: the figure's physics bodies are put away (%s)", why);
    }
    g_nf.bodiesTaken = true;
}

// How far the clothes' bones are from the figure's first bone, in tenths of a unit; -1 = it has no bodies now. Reads only what
// the game's own FUN_007184F0 reads for every object with bodies: the list at +264h, the bone's number behind each body.
int ClothesReach(const u8* obj) {
    const u8* const* body = *(const u8* const* volatile*)(obj + 0x264);
    const u8* bones = *(const u8* volatile*)(obj + 0x1E8);
    const u8* nodes = *(const u8* volatile*)(obj + 0x1E4);
    if (!body || !bones || !nodes) return -1;
    float most = 0.f;
    for (int k = 0; k < 64 && body[k]; ++k) {
        const u32* tied = *(const u32* const*)(body[k] + 4);
        if (!tied || *tied >= 256) continue;
        if (!(*(const u32*)(nodes + *tied * 0xA0 + 0x70) & 0x10)) continue;  // led by its bone, not free
        const float* a = (const float*)(bones + *tied * 0x40 + 0x30);
        const float* b = (const float*)(bones + 0x30);
        const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2], d = x * x + y * y + z * z;
        if (d > most) most = d;
    }
    if (!(most < 1.0e6f)) return 10000;
    float root = most > 1.f ? most : 1.f;
    for (int i = 0; i < 16; ++i) root = 0.5f * (root + most / root);
    return (int)(root * 10.f);
}

// How many free bones of the clothes stand up instead of hanging: the way from the led bone they hang on is longer than 2.5 units (a
// tie, a coat's tail; not the hair), and the bone is above that one. A bone's parent is in its model: byte +0Fh of its record there, 90h
// bytes each (592070), FFh = none.
int ClothesStand(const u8* obj) {
    const u8* const* body = *(const u8* const* volatile*)(obj + 0x264);
    const u8* bones = *(const u8* volatile*)(obj + 0x1E8);
    const u8* nodes = *(const u8* volatile*)(obj + 0x1E4);
    const u8* model = *(const u8* volatile*)(obj + 0x160);
    const u8* data = model ? *(const u8* volatile*)(model + 4) : nullptr;
    if (!body || !bones || !nodes || !data || !*(const int*)(data + 0x68)) return 0;
    const u8* tree = data + *(const int*)(data + 0x68);
    int most = 0;
    for (int k = 0; k < 64 && body[k]; ++k) {
        const u32* tied = *(const u32* const*)(body[k] + 4);
        if (!tied || *tied >= 255 || !(*(const u32*)(nodes + *tied * 0xA0 + 0x70) & 0x10)) continue;
        float way = 0.f;
        u32 at = *tied;
        const float* tip = (const float*)(bones + at * 0x40 + 0x30);
        const float* a = tip;
        for (int up = 0; up < 24 && (*(const u32*)(nodes + at * 0xA0 + 0x70) & 0x10); ++up) {
            const u32 next = tree[at * 0x90 + 0xF];
            if (next == 0xFF || next == at) break;
            const float* b = (const float*)(bones + next * 0x40 + 0x30);
            way += net::BodyStop::Root((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
            a = b;
            at = next;
        }
        if (way > 2.5f && tip[1] > a[1] + 0.1f * way) ++most;
    }
    return most;
}

// Clothes that fly show in the log: the figure's reach against York's own, once in five seconds and when it is out of measure.
void NetClothesWatch(const u8* player, const u8* doll, int who) {
    static int lines = 0;
    const DWORD now = GetTickCount();
    if (now - g_nf.clothesLook < 200) return;
    g_nf.clothesLook = now;
    const int his = ClothesReach(doll), own = ClothesReach(player);
    if (his < 0) return;
    const bool flies = own > 0 && his > own * 3 / 2 + 10;
    // They fly, or the tie stands up: the bodies are made anew at the bones (as after a jump), once in five seconds at most.
    const int up = ClothesStand(doll);
    const bool stands = up > 0 && !ClothesStand(player);
    if (!flies && !stands) g_nf.clothesBad = 0;
    else if (!g_nf.clothesBad) g_nf.clothesBad = StampNow();
    else if (now - g_nf.clothesBad > 1500 && now - g_nf.clothesMade > 5000) {
        g_nf.clothesBad = 0;
        g_nf.clothesMade = StampNow();
        g_nf.bodyWait = 3;
        static int said = 0;
        if (said < 20 && ++said) Log("net partner: the clothes of player %d are made anew (%s, %d bones stand up)", who, flies ? "they fly" : "they do not hang", up);
    }
    if (lines >= 60 || now - g_nf.clothesAt < (flies ? 500u : 5000u)) return;
    g_nf.clothesAt = now;
    ++lines;
    Log("net partner: clothes of player %d reach %d tenths of a unit from his root, York's %d%s", who, his, own, flies ? " (they fly)" : "");
}

// Where the players on foot are shown, for their bodies (freecam.cpp stops York at them). A place not told again is no longer one.
struct { float pos[3]; DWORD at; } g_bodyOf[net::kMaxPlayers];

// One figure shows player `who` (-1 = nobody: it is put out of sight). The plain globals are this figure's while this runs.
// `want` = the learnt motion to fall back on. False = the figure was removed (it is made again in another suit).
bool NetShowStep(u8* player, u8* doll, int who, const NetMine& mine, const float yp[3], float dt, int* want) {
    NetFig& f = g_nf;
    if (doll != f.stepDoll) { f.stepDoll = doll; g_netSeated = false; }
    if (g_netSeated && !(*(volatile u32*)(doll + 0xDC) & 4)) g_netSeated = false;
    u8* gm = *(u8* volatile*)(uintptr_t)kGameManagerPtrVa;
    void* res = ((ResMgrFn)(uintptr_t)kResourceMgrFn)();
    const u32 st = mine.st;
    u8* myCar = mine.myCar;
    // While this York drives, the figure has no bodies of the physics: tied to its bones, they shove his real car (the figure of
    // a friend who walks up to it), and the pushed car's place is what gets sent. On foot they are given back.
    {
        volatile u32* bits = (volatile u32*)(doll + 0xDC);
        const bool driving = st == 0x87 || st == 0x88;
        // Nor while it is hidden, or for a moment after it was put somewhere else at once. The coat and the hair are bodies held
        // to its bones: carried over by a jump (from 400 units under York to its player, or through a door) the bones are at the
        // new place and the bodies still at the old one, and the clothes fly until they have come after. The game builds them
        // anew (006BCF10) at the bones once bit 100000h is back.
        const bool jumped = f.bodyWait > 0;
        if (f.bodyWait > 0) --f.bodyWait;
        if (driving || jumped) {
            NetBodiesAway(doll, driving ? "York drives" : "it is hidden, or was just moved at once");
        } else if (!driving && !jumped && f.bodiesTaken) {
            *bits |= 0x100000u;
            f.bodiesTaken = false;
        }
    }
    // The figure as a character of the scene (read in the game's code, not yet seen in play):
    //  - shots pass through it (objects with bit 10h of +DCh are left out of the hit test; without it this York's bullets stop
    //    on the friend), unless the players may hurt each other (NetFightFigure at the end of this step);
    //  - its shadow bits are York's own (he rewrites his every update; the figure kept the constructor's);
    //  - the sound, voice and effect events of its motions run (bit 10000000h of +5D0h: the game's own clone in the smoking
    //    scene sets it; without it a character of type 13h is silent).
    *(volatile u32*)(doll + 0xDC) |= 0x10u;
    *(volatile u8*)(doll + 0x2E3) = *(volatile u8*)(player + 0x2E3);
    if (g_cfg.netFigureSounds) *(volatile u32*)(doll + 0x5D0) |= 0x10000000u;
    // ---- the player it shows
    // When a figure turns to another player (its own left the session), it is not seen for this one update, and everything
    // kept from the first player goes: his car here and now, under his number; his weapon and his count of shots by the same
    // code that lets them go when a player walks out of sight.
    const bool turned = who != f.who;
    if (turned) {
        if (f.who >= 0) {
            if (g_ride.on && g_ride.who == f.who) RideEnd(player, "its driver's figure shows another player");
            NetCarUse(f.who);
            NetCarRelease("the figure shows another player");
            Log("multiplayer: the figure of player %d (%S) shows player %d now", f.who, NetNickOf(f.who), who);
        }
        f.carShown = false;
        f.shownNumber = -1;
        f.who = who;
    }
    NetCarUse(who);  // his car is the one the car calls below are about
    NetPeerState peer = {};
    const bool heardPeer = who >= 0 && NetCoopPlayer(who, &peer);
    NetSuitKeep(g_netSuitRow);
    // A scene of the story everybody sees plays with one York, this game's own: the others' would stand in the middle of him.
    const bool inScene = NetStoryScene() && !peer.inCar && !peer.passenger;
    const bool see = heardPeer && !turned && !inScene && net::SamePlace(peer.zone, mine.zone);
    const bool ridingThis = g_ride.on && g_ride.who == who;  // York sits in this player's car
    if (see && peer.paused && !peer.inCar) {
        // His game stands: his last motion would be held at one frame, and the figure's own blending would tug at it. It stands and
        // breathes instead until his next step.
        peer.kind = 0;
        peer.motion = peer.layerMotion = -1;
        peer.motionFrame = -1.f;
        peer.motionRate = 1.f;
        peer.layerOn = peer.waistOn = false;
        peer.carSpeed = 0.f;
    }
    const int suitWanted = see ? (peer.suit == g_netSuitFailed ? 0 : peer.suit) : g_netSuitRow;
    if (suitWanted != g_netSuitRow && (!f.suitAt || GetTickCount() - f.suitAt > 5000)) {  // another suit: the figure is made again in it
        f.suitAt = GetTickCount() | 1u;
        Log("net partner: player %d wears suit row %d, his figure is made again", who, suitWanted);
        g_netSuitRow = suitWanted;
        NetUnseat(doll);
        if (ridingThis) RideEnd(player, "the figure is made again");
        NetCarRelease("the figure is made again");
        DollRemove("the friend's suit");
        f.shown = f.carShown = false;
        f.spawnAsked = 0;
        return false;
    }
    g_netMotion = nullptr;
    if (see) g_netMotion = NetMotionById(res, peer.motion);
    g_netFrame = see ? peer.motionFrame : -1.f;
    g_netRate = see && peer.motionRate > 0.05f && peer.motionRate < 5.f ? peer.motionRate : 1.f;
    g_netFade = see && peer.motionRate < 0.f && !peer.paused ? -peer.motionRate : 0.f;
    bool onFoot = false;
    float labelAt[3] = {g_dollBase[0], g_dollBase[1], g_dollBase[2]};
    if (see && peer.inCar) {
        // Which of the game's numbered cars shows his. Never the car this York sits in: the game would put it back at its place,
        // and that holds from the moment he starts getting in until three seconds after he is out (states 38h and 88h are the
        // getting in and out, when the car is no longer or not yet "driven"): asking for it in between took his own car from
        // under him. And never a number that shows another player's car already.
        int used[net::kMaxPlayers], usedCount = 0;
        for (int n = 0; n < net::kMaxPlayers; ++n) {
            const int number = n == who ? -1 : NetCarNumberOf(n);
            if (number > 0) used[usedCount++] = number;
        }
        const bool mineStill = g_mineNumber >= 0 && (myCar || mine.withCar || (int)(GetTickCount() - g_mineAt) < 3000);
        int n = net::CarNumberFor(peer.car, mineStill ? g_mineNumber : -1, used, usedCount);
        // while York rides in this car, or is busy with any car, the car shown is not exchanged for another
        if ((ridingThis || (mine.withCar && !myCar)) && f.shownNumber >= 0) n = f.shownNumber;
        if (n != f.shownNumber) {
            // (his number changed: at most once in two seconds, unless the car shown is the one this York is taking)
            if (f.carShown && f.shownNumber > 0 && GetTickCount() - f.numberAt < 2000 && !(mineStill && f.shownNumber == g_mineNumber)) n = f.shownNumber;
            else f.numberAt = GetTickCount();
        }
        f.shownNumber = n;
        const float ex = peer.carPos[0] - f.carAt[0], ey = peer.carPos[1] - f.carAt[1], ez = peer.carPos[2] - f.carAt[2];
        const bool jump = !f.carShown || ex * ex + ez * ez > 60.f * 60.f || dt <= 0.f;
        const float k = jump ? 1.f : (dt * 30.f > 1.f ? 1.f : dt * 30.f);  // the place comes smoothed already (netproto.h)
        // A car that is suddenly somewhere else altogether (its driver used the map, or his game sends nonsense) does not take
        // this York along: he is let out where it was.
        // (After a pause of this game the friend is simply farther along his road, up to three hundred metres are taken as that.)
        const bool resumed = g_rideResumed && GetTickCount() - g_rideResumed < 300;
        const float maxAway = resumed ? 3000.f : 300.f, maxUp = resumed ? 600.f : 100.f;
        const bool ride = ridingThis && !(f.carShown && (ex * ex + ez * ez > maxAway * maxAway || ey > maxUp || ey < -maxUp));
        if (ridingThis && !ride) RideEnd(player, "the car is suddenly somewhere else");
        f.carAt[0] += ex * k;
        f.carAt[1] += ey * k;
        f.carAt[2] += ez * k;
        for (int i = 0; i < 3; ++i) {  // the angles eased the short way round
            float d = peer.carRot[i] - f.carRot[i];
            while (d > 3.14159265f) d -= 6.2831853f;
            while (d < -3.14159265f) d += 6.2831853f;
            f.carRot[i] += d * k;
        }
        // never onto this York: a car put on top of him throws him under the ground (seen in 0.7.17-test9)
        const float nx = f.carAt[0] - yp[0], nz = f.carAt[2] - yp[2];
        const bool clear = ride || nx * nx + nz * nz > 22.f * 22.f;  // (a passenger sits in it: the rule is for York on foot)
        // Too close: the car is not moved (see above) but it stays, with its driver; it used to be dropped for that update, and
        // the driver vanished whenever York walked up to the car.
        u8* car = n < 0 ? nullptr : clear ? NetCarAt(n, f.carAt, f.carRot, myCar, yp) : NetCarObject();
        if ((car != nullptr) != f.carShown)
            Log("net partner: player %d's car is %s", who, car ? "shown" : clear ? "not shown (needs free play outdoors in Greenvale)" : "not moved (too close to York)");
        f.carShown = car != nullptr;
        if (car) NetCarDrive(peer.carSpeed, peer.carSteer, peer.carLamps);
        // York may ride in it: said to the ride's own step, which runs once after all the figures (also for an update that
        // does not move the car, York standing next to it)
        g_rideCand[who].car = car ? car : NetCarObject();
        g_rideCand[who].drives = true;
        if (g_netSeated && f.seatedIn != car) NetUnseat(doll);  // (he sat in somebody's car a moment ago and drives his own now)
        if (car && !g_netSeated) {
            g_netSeated = NetSeat(doll, car);
            f.seatedIn = g_netSeated ? car : nullptr;
            Log("net partner: the figure of player %d is %s", who, g_netSeated ? "on the driver's seat of his car" : "not seated (the car's model has no seat node): hidden");
        }
        if (car && g_netSeated) {
            ((AttachUpdateFn)(uintptr_t)kAttachUpdateFn)(doll, 0);  // with the car, this very update
            *want = 3;
        } else {
            NetUnseat(doll);
            g_dollBase[0] = yp[0];
            g_dollBase[1] = yp[1] - 400.f;
            g_dollBase[2] = yp[2];
        }
        for (int i = 0; i < 3; ++i) labelAt[i] = f.carAt[i];
    } else {
        // York out of this player's car before the car is let go (the driver got out, or went out of sight)
        if (ridingThis) RideEnd(player, see ? "the driver got out" : "the driver is not seen");
        // He rides as a passenger: in THIS York's car (his figure on a seat of the real car), or in another player's car as it
        // is shown here (his figure on a seat of that car).
        u8* rideCar = nullptr;
        if (see && peer.passenger && peer.rideWith >= 0 && peer.rideWith != who && NetFnsOk())
            rideCar = peer.rideWith == NetMyNumber() ? myCar : NetCarOf(peer.rideWith);
        if (g_netSeated && (!rideCar || f.seatedIn != rideCar)) NetUnseat(doll);
        if (f.carShown) NetCarRelease(see ? "its driver got out" : "its driver is not seen");
        f.carShown = false;
        if (rideCar && !g_netSeated) {
            g_netSeated = NetSeat(doll, rideCar, peer.seat);
            f.seatedIn = g_netSeated ? rideCar : nullptr;
            Log("net partner: player %d %s (seat %d of %s car)", who, g_netSeated ? "sits as a passenger" : "could not be seated (no seat node)", peer.seat,
                peer.rideWith == NetMyNumber() ? "York's" : "another player's");
        }
        if (rideCar && g_netSeated) {
            ((AttachUpdateFn)(uintptr_t)kAttachUpdateFn)(doll, 0);
            *want = 3;
            for (int i = 0; i < 3; ++i) labelAt[i] = *(volatile float*)(rideCar + 0x58 + 4 * i);
        } else if (see) {
            const float ex = peer.pos[0] - g_dollBase[0], ey = peer.pos[1] - g_dollBase[1], ez = peer.pos[2] - g_dollBase[2];
            if (!f.shown || ex * ex + ez * ez > 40.f * 40.f || ey * ey > 20.f * 20.f) {
                f.bodyWait = 3;
                NetBodiesAway(doll, "it is moved at once");  // before this very update carries them over
            }
            const float k = !f.shown || ex * ex + ez * ez > 40.f * 40.f || dt <= 0.f ? 1.f : (dt * 30.f > 1.f ? 1.f : dt * 30.f);  // a jump at once; otherwise close behind the smoothed place
            g_dollBase[0] += ex * k;
            g_dollBase[1] += ey * k;
            g_dollBase[2] += ez * k;
            g_dollYaw = peer.yaw;
            *want = peer.kind > 2 ? 0 : peer.kind;
            onFoot = true;
            for (int i = 0; i < 3; ++i) labelAt[i] = g_dollBase[i];
        } else {
            g_dollBase[0] = yp[0];
            g_dollBase[1] = yp[1] - 400.f;  // far under the ground
            g_dollBase[2] = yp[2];
        }
    }
    if (!onFoot && !g_netSeated) f.bodyWait = 3;
    else NetClothesWatch(player, doll, who);
    if (gm) NetArmsShow(doll, gm, res, &peer, onFoot);
    NetCatchShow(doll, res, onFoot ? peer.busy : 0);
    NetLineShow(doll, who, peer, onFoot);
    NetFightFigure(doll, who, onFoot && !peer.paused && !mine.withCar);
    TorchStep(player, doll, who, onFoot && peer.light, peer.tilt);
    StepsStep(doll, who, onFoot && !peer.paused, peer.floor);
    if (who >= 0) NetFigureAt(who, labelAt, onFoot || g_netSeated);
    if (who >= 0 && who < net::kMaxPlayers) {
        g_bodyOf[who].at = onFoot ? GetTickCount() | 1u : 0;
        for (int i = 0; i < 3; ++i) g_bodyOf[who].pos[i] = g_dollBase[i];
    }
    if (onFoot != f.shown) Log("net partner: the figure of player %d is %s", who, onFoot ? "shown on foot" : see ? "with a car" : "hidden (another place, a shared scene or nothing heard)");
    f.shown = onFoot;
    return true;
}

// The figure's place and its motion of this update, written into its object. `want` = which of the learnt motions fits
// (0 stands, 1 walks, 2 runs, 3 sits at the wheel); `net` = it shows another player (false: the gamepad partner).
void FigureApply(u8* doll, int want, bool net) {
    if (!(net && g_netSeated)) {  // on the seat the car carries the figure
        for (int i = 0; i < 3; ++i) *(volatile float*)(doll + 0x58 + 4 * i) = g_dollBase[i];
        *(volatile float*)(doll + 0x7C) = *(volatile float*)(doll + 0x6C) = g_dollYaw;
    }
    // the motion of the case
    void* m = g_partnerMotion[want] ? g_partnerMotion[want] : g_partnerMotion[want == 2 ? 1 : 0];
    if (want == 3) m = g_partnerMotion[3];
    if (net && g_netMotion) m = g_netMotion;  // the very motion the friend's York plays
    if (net && !m) {  // nothing sent and nothing learnt yet: York's own standing and at-the-wheel motions by their numbers
        void* res = ((ResMgrFn)(uintptr_t)kResourceMgrFn)();
        if (res) m = ((ResObjectFn)(uintptr_t)kMotionByIdFn)(res, want == 3 ? 0x2590u : 0x2471u, 1);
    }
    if (net) {  // what was asked for and what the figure got, each time it changes (a player's log is the only witness)
        static int said = 0;
        if ((m != g_nf.motionSaid || want != g_nf.wantSaid) && said < 60) {
            ++said;
            g_nf.motionSaid = m;
            g_nf.wantSaid = want;
            const u8* cur = *(u8* volatile*)(doll + 0x18C);
            Log("net partner: figure motion (player %d): case %d, %s, motion %08X (bones %d), the figure plays %08X (bones %d)", g_nf.who, want,
                g_netMotion ? "the friend's own by its number" : "a stand-in", (u32)(uintptr_t)m, m ? (int)*(const u16*)((const u8*)m + 8) : -1,
                (u32)(uintptr_t)cur, cur && (uintptr_t)cur >= 0x10000 ? (int)*(const u16*)(cur + 8) : -1);
        }
    }
    if (m && (want != g_partnerState || *(void* volatile*)(doll + 0x18C) != m)) {
        const u8* cur = *(u8* volatile*)(doll + 0x18C);
        if (!cur || (uintptr_t)cur < 0x10000 || *(const u16*)(cur + 8) == *(const u16*)((const u8*)m + 8)) {
            const u32 play = (*(u32* volatile*)doll)[0x54 / 4];
            // Play(motion, start frame, blend frames, keep if the same, mode). The game plays York's motions with mode 800h: the
            // motion runs from the start frame at once while the poses cross-fade. With mode 0 (used here before) the pose only
            // blends towards the first frame for the blend time and the motion starts after it.
            // (his frame only when the motion is that long)
            const bool inside = g_netMotion && g_netFrame >= 0.f && g_netFrame < (float)*(const u16*)((const u8*)m + 0xA) - 1.f;
            if (net && inside && g_netFade > 0.f) ((PlayMotionFn)(uintptr_t)play)(doll, m, g_netFrame, g_netFade, 1, 0);  // held as long as his
            else if (net) ((PlayMotionFn)(uintptr_t)play)(doll, m, inside ? g_netFrame : 0.f, 10.f, 1, 0x800);
            else ((PlayMotionFn)(uintptr_t)play)(doll, m, 0.f, 6.f, 1, 0);
            *(volatile float*)(doll + 0x1F8) = 1.f;
        }
        g_partnerState = want;
    }
    if (net && m && *(void* volatile*)(doll + 0x18C) == m) {
        // every update, as the game does for York: the rate; and the frame, when the figure's copy of the cycle has drifted
        *(volatile float*)(doll + 0x1F8) = g_netMotion ? g_netRate : 1.f;
        const int length = (int)*(const u16*)((const u8*)m + 0xA);
        if (g_netMotion && g_netFrame >= 0.f && g_netFade <= 0.f && *(volatile u16*)(doll + 0x1A8) == 0 && length > 2 && g_netFrame < (float)(length - 1)) {
            // the difference the short way round the cycle (net::FrameAhead): compared as plain numbers, his frame 29 against the
            // figure's frame 1 of a thirty-frame walk read as 28 apart, and the figure's cycle was set back once a cycle
            const bool loops = (*(const u16*)((const u8*)m + 0xC) & 0x8000) != 0;
            const float d = net::FrameAhead(g_netFrame, *(volatile float*)(doll + 0x194), length, loops);
            float pace = 1.f;
            const bool jump = net::CycleJump(d, &pace);
            if (!jump) *(volatile float*)(doll + 0x1F8) = g_netRate * pace;
            else {
                *(volatile float*)(doll + 0x194) = g_netFrame;
                static int said = 0;
                if (said < 12) {
                    ++said;
                    Log("net partner: the figure's cycle is put in step with his (it was %d thousandths of a frame %s; motion of %d frames, %s)",
                        (int)((d < 0.f ? -d : d) * 1000.f), d < 0.f ? "ahead" : "behind", length, loops ? "a loop" : "played once");
                }
            }
        }
        // once a second while the figure is asked to move: what its animator really does
        static DWORD told = 0;
        static int lines = 0;
        const DWORD now = GetTickCount();
        if (want >= 1 && want <= 2 && lines < 40 && now - told >= 1000) {
            told = now;
            ++lines;
            Log("net partner: figure animator: frame %d of %d, state %u, rate %d/1000, tick flags %08X, loop %s, object flags %08X %08X, his frame %d rate %d/1000",
                (int)*(volatile float*)(doll + 0x194), length, (unsigned)*(volatile u16*)(doll + 0x1A8), (int)(*(volatile float*)(doll + 0x1F8) * 1000.f),
                *(volatile u32*)(doll + 0x1FC), (*(const u16*)((const u8*)m + 0xC) & 0x8000) ? "yes" : "NO", *(volatile u32*)(doll + 0xDC),
                *(volatile u32*)(doll + 0x138), (int)g_netFrame, (int)(g_netRate * 1000.f));
        }
    }
}

// The step of a second or third figure. Its plain globals are swapped in while this runs (the caller swaps). The first
// figure's object is asked for by the doll's own update (DollTick); these ask for theirs here, one object an update at most,
// because the first of a suit makes the game load its model.
void NetMoreStep(u8* player, int who, const NetMine& mine, const float yp[3], float dt, bool* madeOne) {
    if ((g_netWeapon || g_netCatch) && !DollAlive()) NetHandsDrop("the figure is gone");  // it reads its owner by a bare pointer
    u8* doll = DollAlive();
    if (who < 0) {  // its player left: the figure goes, with what it had
        if (g_nf.who >= 0) {
            if (g_ride.on && g_ride.who == g_nf.who) RideEnd(player, "the driver left the game");
            NetCarUse(g_nf.who);
            NetCarRelease("its driver left the game");
        }
        if (doll) {
            NetUnseat(doll);
            DollRemove("its player left the game");
        }
        g_nf = NetFig();
        return;
    }
    if (!doll) {
        const bool free = !g_held && *(volatile u32*)(uintptr_t)kGameplayModeVa == 3 && !(*(volatile u32*)(uintptr_t)kEventModeVa & 0x80000000u);
        const DWORD now = GetTickCount();
        NetPeerState s;  // in the suit he wears, so that the figure is not made twice; and not before he is in this place
        if (!NetCoopPlayer(who, &s) || !net::SamePlace(s.zone, mine.zone)) return;
        if (*madeOne || !free || *(volatile u32*)player != kPlayerVtable || (g_nf.spawnAsked && now - g_nf.spawnAsked < 3000)) return;
        g_nf.spawnAsked = now ? now : 1;
        *madeOne = true;
        if (s.suit != g_netSuitFailed && s.suit >= 0 && s.suit < 41) g_netSuitRow = s.suit;
        g_partnerState = -1;
        Log("multiplayer: a figure for player %d (%S), suit row %d", who, NetNickOf(who), g_netSuitRow);
        DollSpawn(player);
        doll = DollAlive();
        if (!doll) return;
    }
    int want = 0;
    if (NetShowStep(player, doll, who, mine, yp, dt, &want)) FigureApply(doll, want, true);
}

// All the figures of this update, then the ride.
void NetFiguresStep(u8* player, u8* doll, const NetMine& mine, const float yp[3], float dt) {
    bool heard[net::kMaxPlayers];
    NetHeard(heard);
    net::FigureSlots(g_figWho, kNetFigures, heard);
    for (RideCand& c : g_rideCand) {
        c.car = nullptr;
        c.drives = false;
    }
    bool firstStays = true;
    {
        int want = 0;
        firstStays = NetShowStep(player, doll, g_figWho[0], mine, yp, dt, &want);
        if (firstStays) FigureApply(doll, want, true);
    }
    bool madeOne = false;
    for (int k = 1; k < kNetFigures; ++k) {
        FigKeep& keep = g_figMore[k - 1];
        if (g_figWho[k] < 0 && !keep.doll && keep.nf.who < 0) continue;  // nobody to show and nothing kept
        FigSwap(keep);
        NetMoreStep(player, g_figWho[k], mine, yp, dt, &madeOne);
        FigSwap(keep);
    }
    // The ride is about one car: the one York sits in; otherwise the one whose door the game's own "get in" was pressed at a
    // moment ago; otherwise the nearest one that somebody drives.
    int whose = -1;
    if (g_ride.on) {
        whose = g_ride.who;
    } else {
        const bool asked = g_rideAsked && (int)(GetTickCount() - g_rideAsked) < 1000;
        if (asked && g_rideAskedWho >= 0 && g_rideAskedWho < net::kMaxPlayers && g_rideCand[g_rideAskedWho].car) whose = g_rideAskedWho;
        float best = 1.0e12f;
        for (int n = 0; n < net::kMaxPlayers && !(asked && whose >= 0); ++n) {
            const u8* car = g_rideCand[n].car;
            if (!car || !g_rideCand[n].drives) continue;
            const float dx = *(volatile float*)(car + 0x58) - yp[0], dz = *(volatile float*)(car + 0x60) - yp[2], d2 = dx * dx + dz * dz;
            if (d2 < best) {
                best = d2;
                whose = n;
            }
        }
    }
    const bool known = whose >= 0 && whose < net::kMaxPlayers;
    g_rideWho = known ? whose : -1;
    RideStep(player, known ? g_rideCand[whose].car : nullptr, known && g_rideCand[whose].drives, yp);
    (void)firstStays;
}

// The figures of a second and a third player go (a scene began, the session ended): each with its weapon; their cars are let
// go by the caller, all at once.
void NetMoreRemove(const char* why) {
    for (FigKeep& keep : g_figMore) {
        if (!keep.doll && keep.nf.who < 0) continue;
        FigSwap(keep);
        if (u8* doll = DollAlive()) {
            NetUnseat(doll);
            DollRemove(why);
        } else {
            NetHandsDrop(why);
        }
        g_nf = NetFig();
        g_netSeated = false;
        FigSwap(keep);
    }
}
// Every update, also while the figures' own step does not run: a weapon never outlives the figure that holds it.
void NetMoreGuard() {
    for (FigKeep& keep : g_figMore) {
        if (!keep.weapon && !keep.held) continue;
        FigSwap(keep);
        if (!DollAlive()) NetHandsDrop("the figure is gone");
        FigSwap(keep);
    }
}

void PartnerTick(u8* player, u8* doll) {
    LARGE_INTEGER now, freq;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&freq);
    float dt = g_partnerClock.QuadPart ? (float)((double)(now.QuadPart - g_partnerClock.QuadPart) / (double)freq.QuadPart) : 0.f;
    g_partnerClock = now;
    if (dt <= 0.f || dt > 0.2f) dt = 0.f;
    // learn from York: his speed over the ground this update tells which of the three his motion is
    float yp[3];
    for (int i = 0; i < 3; ++i) yp[i] = *(volatile float*)(player + 0x58 + 4 * i);
    g_yorkPace.Step(yp[0] - g_yorkLast[0], yp[2] - g_yorkLast[2], dt);
    if (dt > 0.f && !g_photoMotion) {
        const float v = Sqrtf(g_yorkPace.speedSq);
        void* m = *(void* volatile*)(player + 0x18C);
        const int kind = v < 40.f ? g_yorkPace.kind : -1;  // faster than a run is a teleport
        const u32 state = *(volatile u32*)(player + 0x654);
        // Each of the three is learnt once, from a motion York kept for half a second at that speed. (0.7.12 took whatever
        // York had every update: his turns, aiming and door motions at rest became the partner's "standing", so the
        // partner seemed to answer the keyboard and its motions fell apart.)
        static void* cand[3];
        static float held[3];
        static void* candDrive;
        static float heldDrive;
        if (state == 0x87 && m && !g_partnerMotion[3]) {  // at the wheel: the sitting motion, kept for a second
            if (candDrive != m) { candDrive = m; heldDrive = 0.f; }
            else if ((heldDrive += dt) >= 1.f) { g_partnerMotion[3] = m; Log("partner: learnt York's motion at the wheel (%08X)", (u32)(uintptr_t)m); }
        }
        if (kind >= 0 && m && state != 0x38 && state != 0x87 && state != 0x88 && !g_partnerMotion[kind]) {  // (38h: getting into a car)
            if (cand[kind] != m) {
                cand[kind] = m;
                held[kind] = 0.f;
            } else if ((held[kind] += dt) >= 0.5f) {
                g_partnerMotion[kind] = m;
                Log("partner: learnt York's %s motion (%08X, York at %d thousandths of a unit a second)",
                    kind == 0 ? "standing" : kind == 1 ? "walking" : "running", (u32)(uintptr_t)m, (int)(v * 1000.f));
            }
        }
    }
    const float yorkWas[3] = {g_yorkLast[0], g_yorkLast[1], g_yorkLast[2]};
    for (int i = 0; i < 3; ++i) g_yorkLast[i] = yp[i];
    if (NetCoopOn()) {
        NetMine mine;
        NetMineStep(player, doll, yp, &mine);
        NetFiguresStep(player, doll, mine, yp, dt);
        if (!g_held) NetFightStep(player);
        return;
    }
    int want = 0;
    // the pad
    float sx = 0.f, sy = 0.f;
    u32 buttons = 0;
    static bool padSeen = false, padTold = false;
    const bool pad = PartnerPad(&sx, &sy, &buttons);
    if (pad != padSeen || !padTold) {
        padTold = true;
        padSeen = pad;
        Log("partner: the gamepad is %s", pad ? "read" : "not found (the partner stands)");
    }
    float mag = Sqrtf(sx * sx + sy * sy);
    if (mag > 1.f) { sx /= mag; sy /= mag; mag = 1.f; }
    // camera forward on the ground
    volatile float* eye = (volatile float*)(uintptr_t)(kRenderCameraVa + 0x04);
    volatile float* tgt = (volatile float*)(uintptr_t)(kRenderCameraVa + 0x14);
    float fx = tgt[0] - eye[0], fz = tgt[2] - eye[2];
    const float len = Sqrtf(fx * fx + fz * fz);
    if (len > 1e-4f) { fx /= len; fz /= len; } else { fx = 0.f; fz = 1.f; }
    const float rx = -fz, rz = fx;  // screen right, as for the free camera and the fly cheat
    const bool run = mag > 0.85f;
    const float speed = mag > 0.f ? (run ? 15.f : 5.5f) : 0.f;
    const float dx = (fx * sy + rx * sx), dz = (fz * sy + rz * sx);
    if (mag > 0.f && dt > 0.f) {
        const float dl = Sqrtf(dx * dx + dz * dz);
        if (dl > 1e-4f) {
            g_dollBase[0] += dx / dl * speed * dt;
            g_dollBase[2] += dz / dl * speed * dt;
            g_dollYaw = Atan2f(dx, dz);  // forward = (sin, cos) of the heading
        }
    }
    // York's height, eased; Y / Triangle (WinMM button 4) or a long way off: back next to York
    g_dollBase[1] += (yp[1] - g_dollBase[1]) * (dt > 0.f ? (dt * 6.f > 1.f ? 1.f : dt * 6.f) : 0.f);
    const float ox = g_dollBase[0] - yp[0], oz = g_dollBase[2] - yp[2];
    // York went somewhere at once (another location: the zone number at CGame+834FE0h changed; or a jump of more than 30
    // units in one update: a door, a car, a script): the partner comes along
    static u32 lastZone = 0xFFFFFFFFu;
    const u8* game = *(const u8* volatile*)(uintptr_t)kGameManagerPtrVa;
    const u32 zone = game ? *(volatile u32*)(game + 0x834FE0) : 0;
    const float jx = yp[0] - yorkWas[0], jz = yp[2] - yorkWas[2];
    const bool moved = zone != lastZone || jx * jx + jz * jz > 30.f * 30.f;
    if (moved && lastZone != 0xFFFFFFFFu) Log("partner: York went elsewhere (zone %u -> %u), the partner comes along", lastZone, zone);
    lastZone = zone;
    if (moved || (buttons & 8u) || ox * ox + oz * oz > 400.f * 400.f) {
        const float yaw = *(volatile float*)(player + 0x7C);
        g_dollBase[0] = yp[0] + Cosf(yaw) * 6.f;
        g_dollBase[1] = yp[1];
        g_dollBase[2] = yp[2] - Sinf(yaw) * 6.f;
    }
    want = mag <= 0.f ? 0 : run ? 2 : 1;
    FigureApply(doll, want, false);
}

void NetPutYork(u8* player, const float pos[3], float yaw) {  // (the steps of RideEnd, for a York who walks)
    for (int i = 0; i < 3; ++i) *(volatile float*)(player + 0x58 + 4 * i) = *(volatile float*)(player + 0x3B0 + 4 * i) = pos[i];
    *(volatile float*)(player + 0x7C) = *(volatile float*)(player + 0x6C) = yaw;
    ((PlayerFn)(uintptr_t)kPoseResetFn)(player);
    ((PlayerFn)(uintptr_t)kToGroundFn)(player);
    u8* cam = *(u8* volatile*)(uintptr_t)kCameraObjPtrVa;
    if (cam && (uintptr_t)cam >= 0x10000) {
        *(volatile float*)(cam + 0x70) = yaw;
        *(volatile u32*)(cam + 0x11C) |= 4u;  // at once, not by degrees (536D33)
    }
}
bool NetFreePlay() { return RideFreePlay(); }
// Two Yorks stand in one another (a scene has put both to its one place): the higher number steps out. `other` = the nearest of those
// this one gives way to.
bool NetGivesWay(float other[3]) {
    const u8* player = (const u8*)(uintptr_t)PlayerObjectNow();
    if (!player || !RideFreePlay()) return false;
    float best = net::StepAside::kOut * net::StepAside::kOut;
    bool any = false;
    for (int n = 0; n < net::kMaxPlayers && n < NetMyNumber(); ++n) {
        const auto& b = g_bodyOf[n];
        if (!b.at || GetTickCount() - (b.at & ~1u) >= 250) continue;
        const float x = b.pos[0] - *(const volatile float*)(player + 0x58), z = b.pos[2] - *(const volatile float*)(player + 0x60);
        if (!(x * x + z * z < best)) continue;
        best = x * x + z * z;
        any = true;
        for (int i = 0; i < 3; ++i) other[i] = b.pos[i];
    }
    return any;
}
int NetBodies(float (*out)[3], int max) {
    if (!g_cfg.netBodies || NetMode() < kNetHost || !RideFreePlay()) return 0;  // (a scene moves York as it likes)
    int count = 0;
    for (const auto& b : g_bodyOf)
        if (b.at && GetTickCount() - (b.at & ~1u) < 250 && count < max) {
            for (int i = 0; i < 3; ++i) out[count][i] = b.pos[i];
            ++count;
        }
    return count;
}

// The level is about to go. The game deletes the old level's objects by a list of types, and the figures' type (13h) is not on
// it: a figure lived on with its hair and clothes still tied to the physics scene that was taken down, and the game crashed at
// 00718859 half a second later (seen twice in 0.8.38-test28). So whatever the mod put into the level goes first; free play in the
// new level brings the figures back. Everything here may be called twice.
void NetLevelGoes(const char* why) {
    if (u8* player = (u8*)(uintptr_t)PlayerObjectNow()) RideEnd(player, why);
    if (NetCoopOn()) NetCarReleaseAll(why);
    NetMoreRemove(why);
    for (Torch& t : g_torch) TorchDrop(t);
    if (u8* doll = DollAlive()) {
        NetUnseat(doll);
        DollRemove(why);
    } else {
        NetHandsDrop(why);
    }
    for (void*& m : g_partnerMotion) m = nullptr;  // (bare pointers into motions that are loaded anew)
    g_partnerState = -1;
}
// A scene of the game's own (8A6074h below zero) has no place for the other players' figures. DollTick would send them away, but it
// hangs on the part of York's update that is not run in a scene at all (42D010, asked at 52F116): they stood in the picture, frozen,
// with their torches lit. So this is asked around the event update. Free play makes them again.
void NetSceneClears() {
    static bool was = false;
    const bool scene = (*(volatile u32*)(uintptr_t)kEventModeVa & 0x80000000u) != 0;
    if (scene && NetCoopOn() && (!was || DollAlive())) NetLevelGoes("a scene began");
    was = scene;
}
void __cdecl LevelClearHook() {
    NetLevelGoes("the level changes");
    typedef void(__attribute__((thiscall)) * ClearFn)(void*);
    ((ClearFn)(uintptr_t)kLevelClearFn)((void*)(uintptr_t)0x13936F0);
}

void DollTick(void* playerPtr) {
    u8* player = (u8*)playerPtr;
    const bool scene = (*(volatile u32*)(uintptr_t)kEventModeVa & 0x80000000u) != 0;
    const bool free = *(volatile u32*)(uintptr_t)kGameplayModeVa == 3 && !scene;
    static bool wasPhoto = false;
    const bool photo = g_cfg.photoActive || g_cfg.photoFreeze;
    // (with the mission lab on the doll stays after the photo mode: it is the one York talks to)
    if (scene) {  // the figures of the other players and their cars are not part of the game's scenes
        NetMoreRemove("a scene began");
        if (NetCoopOn()) NetCarReleaseAll("a scene began");
    }
    if (g_doll && (scene || (wasPhoto && !photo && !g_cfg.missionLab && !MissionActive() && !g_cfg.coopPartner && !NetCoopOn()))) DollRemove(scene ? "a scene began" : "the photo mode ended");
    wasPhoto = photo;
    {
        static bool wasNet = false;
        const bool net = NetCoopOn();
        // The pause stops this whole update: that time is not the ride's. (Every pause of more than half a second put the
        // passenger out on the road.)
        DWORD& ranAt = g_dollRanAt;
        const DWORD now = GetTickCount();
        if (ranAt && now - ranAt > 250) {
            if (g_ride.on) {
                g_rideSeen += now - ranAt;
                Log("net partner: the game stood for %u ms, the ride goes on", now - ranAt);
            }
            g_rideResumed = now;
        }
        ranAt = now;
        // A ride never outlives what carries it: the session, free play, or the figure's update itself (which runs RideStep and
        // has stood still for half a second when the figure is gone for any other reason).
        if (g_ride.on && (!net || !free || (int)(GetTickCount() - g_rideSeen) > 500))
            RideEnd(player, !net ? "multiplayer off" : !free ? "a scene began" : "the figure's update stopped");
        if (g_maskHeld && !g_ride.on && (!net || (int)(GetTickCount() - g_rideSeen) > 500)) MaskRelease();
        if (wasNet && !net) {  // the session ended: the other players' figures and cars go
            NetCarReleaseAll("multiplayer off");
            NetMoreRemove("multiplayer off");
            DollRemove("multiplayer off");
            g_nf = NetFig();
            for (int& w : g_figWho) w = -1;
        }
        wasNet = net;
    }
    if ((g_netWeapon || g_netCatch) && !DollAlive()) NetHandsDrop("the figure is gone");  // it reads its owner by a bare pointer
    NetMoreGuard();
    TorchGuard();
    // (here and not in the figure's step: a car on the grid must be let go when the session ends or no figure is there)
    if (*(volatile u32*)player == kPlayerVtable) NetRaceStep(!g_ride.on && *(volatile u32*)(player + 0x654) == 0x87 ? DrivenCar(player) : nullptr);
    PlayAsTick(player, free);
    const int req = g_dollRequest;
    if (req) {
        g_dollRequest = 0;
        if (req == 2) DollRemove("asked");
        else if (!free || *(volatile u32*)player != kPlayerVtable) Log("doll: not now (needs free play on foot outside any scene)");
        else DollSpawn(player);
    }
    {   // the partner: there while its switch is on, gone when it goes off
        static bool wasPartner = false;
        static DWORD asked = 0;
        if ((g_cfg.coopPartner || NetCoopOn()) && !g_doll && free && *(volatile u32*)player == kPlayerVtable && GetTickCount() - asked > 3000) {
            asked = GetTickCount();
            g_partnerState = -1;
            g_dollRequest = 1;
        }
        if (!(g_cfg.coopPartner || NetCoopOn()) && wasPartner && g_doll) DollRemove("the partner was switched off");
        wasPartner = g_cfg.coopPartner != 0 || NetCoopOn();
    }
    u8* doll = DollAlive();
    if (!doll) return;
    if (g_cfg.coopPartner || NetCoopOn()) {
        PartnerTick(player, doll);
        return;
    }
    const float s = Sinf(g_dollYaw), c = Cosf(g_dollYaw);  // forward = where the doll faced when it was put
    const float right = (float)g_cfg.dollMoveX * 0.1f, fwd = (float)g_cfg.dollMoveZ * 0.1f;
    *(volatile float*)(doll + 0x58) = g_dollBase[0] + s * fwd + c * right;
    *(volatile float*)(doll + 0x5C) = g_dollBase[1] + (float)g_cfg.dollMoveY * 0.1f;
    *(volatile float*)(doll + 0x60) = g_dollBase[2] + c * fwd - s * right;
    *(volatile float*)(doll + 0x7C) = *(volatile float*)(doll + 0x6C) = g_dollYaw + (float)g_cfg.dollTurn * (3.14159265f / 180.f);
    DollMotionTick(doll);
    DollTalkTick(player, doll, free);
}

// The game's update of its events, once a frame (net_story.cpp). While a script holds York - he picks something up, looks at
// something, talks - the part of his update this mod works from (kSiteStrafeTail, called at 52F4BB only while the player leads him)
// does not run: nothing was sent, and in the other games his figure froze for the length of the gesture. So the players' step runs
// from here then. Not in the pause menu (the state "he is in the menu" goes out from the picture's frame) and not in a scene.
void NetHeldTick() {
    if (g_stepRan) {
        g_stepRan = false;
        return;
    }
    if (!NetCoopOn() || *(volatile u8*)(uintptr_t)kMenuOpenVa || *(volatile u32*)(uintptr_t)kGameplayModeVa != 3 ||
        (*(volatile u32*)(uintptr_t)kEventModeVa & 0x80000000u))
        return;
    void* mgr = *(void* volatile*)(uintptr_t)kObjMgrPtrVa;
    const u32 handle = *(volatile u32*)(uintptr_t)kPlayerHandleVa;
    u8* player = mgr && handle != 0xFFFFFFFFu ? (u8*)((ObjLookupFn)(uintptr_t)kObjLookupFn)(mgr, handle) : nullptr;
    if (!player || *(volatile u32*)player != kPlayerVtable) return;
    if ((g_netWeapon || g_netCatch) && !DollAlive()) NetHandsDrop("the figure is gone");
    NetMoreGuard();
    TorchGuard();
    u8* doll = DollAlive();
    if (!doll) return;
    static int said = 0;
    static DWORD last = 0;
    const DWORD now = GetTickCount();
    if ((!last || now - last > 1000) && said < 30) {
        ++said;
        Log("net partner: a script holds York (state %X): his gestures are sent from the event update", *(volatile u32*)(player + 0x654));
    }
    last = now;
    g_dollRanAt = now;
    g_held = true;
    PartnerTick(player, doll);
    g_held = false;
}

void __attribute__((thiscall)) H_DollFaceWeights(void* actor, float* w, int n) {
    r_dollFaceWeights(actor, w, n);
    if (!actor || actor != g_doll || g_cfg.photoFaceTarget != 1 || !w || n < 4 || n > 64) return;
    PhotoFaceApply(w, n);
}

bool InstallCombatStrafe() {
    g_suitAvailable = BytesMatch(kSiteSuitChange.va, kSiteSuitChange.bytes, kSiteSuitChange.len);
    if (!g_suitAvailable) Log("suit: the costume function differs from DP.exe 1.01b, costume change off");
    const SiteDef& s = kSiteStrafeTail;
    if (!BytesMatch(s.va, s.bytes, s.len)) {
        Log("strafe: the player update tail at %08X differs from DP.exe 1.01b, skipped", s.va);
        return false;
    }
    // the face: CPlayer's virtual slot +68h, only when it holds the game's own function
    if (*(volatile u32*)(uintptr_t)kPlayerFaceSlot == kFaceWeightsFn &&
        SwapImport((void**)(uintptr_t)kPlayerFaceSlot, (void*)H_FaceWeights, (void**)&r_faceWeights))
        Log("photo face: the player's face weights hooked (expressions in the photo mode)");
    else
        Log("photo face: the player's virtual table differs from DP.exe 1.01b, no expressions");
    if (*(volatile u32*)(uintptr_t)kDollFaceSlot == kFaceWeightsFn)
        SwapImport((void**)(uintptr_t)kDollFaceSlot, (void*)H_DollFaceWeights, (void**)&r_dollFaceWeights);
    if (*(volatile u32*)(uintptr_t)kPlayerPlayByIdSlot == kPlayByIdFn && *(volatile u32*)(uintptr_t)kPlayerPlayByPtrSlot == kPlayByPtrFn &&
        SwapImport((void**)(uintptr_t)kPlayerPlayByIdSlot, (void*)H_PlayById, (void**)&r_playById) &&
        SwapImport((void**)(uintptr_t)kPlayerPlayByPtrSlot, (void*)H_PlayByPtr, (void**)&r_playByPtr))
        Log("photo motion: the player's play slots wrapped (the game's own motions wait while the photo mode holds one)");
    else
        Log("photo motion: the player's play slots differ from DP.exe 1.01b: the game may put its own motion back");
    u8* stub = AllocStub(48);
    if (!stub) return false;
    BuildStrafeBridge(stub, (u32)(uintptr_t)stub, (u32)(uintptr_t)StrafeWorker, kStrafeReturn);
    if (!PatchJump(s.va, s.bytes, s.len, stub)) {
        Log("strafe: could not patch the player update tail");
        return false;
    }
    if (BytesMatch(kSiteStateEntry.va, kSiteStateEntry.bytes, kSiteStateEntry.len)) {
        u8* hook = AllocStub(64);
        if (hook) {
            BuildEntryHook(hook, (u32)(uintptr_t)hook, (u32)(uintptr_t)StateTrace, kSiteStateEntry.bytes, kSiteStateEntry.len,
                           kStateEntryReturn);
            if (PatchJump(kSiteStateEntry.va, kSiteStateEntry.bytes, kSiteStateEntry.len, hook))
                Log("pose: state change hook ready (tracing %s)", g_cfg.traceStates ? "on" : "off");
        }
    }
    {   // before a level is taken down the mod's figures go (see NetLevelGoes)
        const bool a = PatchCall(kSiteLevelClear1.va, kSiteLevelClear1.bytes, kSiteLevelClear1.len, (const void*)LevelClearHook);
        const bool b = PatchCall(kSiteLevelClear2.va, kSiteLevelClear2.bytes, kSiteLevelClear2.len, (const void*)LevelClearHook);
        Log("doll: the figures are taken away before a level change (%d of 2 places)", (int)a + (int)b);
    }
    InstallNetSave();
    InstallNetStory();
    InstallNetTitle();
    InstallNetFoe();
    InstallNetGames();
    InstallNetLine();
    {   // multiplayer: the game's get-in and get-out calls (see NetGetInHook)
        const bool in = PatchCall(kSiteGetInCall.va, kSiteGetInCall.bytes, kSiteGetInCall.len, (const void*)NetGetInHook);
        const bool out = PatchCall(kSiteGetOutCall.va, kSiteGetOutCall.bytes, kSiteGetOutCall.len, (const void*)NetGetOutHook);
        const bool in2 = PatchJump(kSiteGetInJump.va, kSiteGetInJump.bytes, kSiteGetInJump.len, (const void*)NetGetInHook);
        const bool out2 = PatchCall(kSiteGetOutCall2.va, kSiteGetOutCall2.bytes, kSiteGetOutCall2.len, (const void*)NetGetOutHook);
        g_rideHooks = in && out && in2 && out2;
        Log("net partner: the game's get-in and get-out are wrapped (%d%d%d%d): at the other player's car York takes the seat beside the driver", in, out, in2, out2);
    }
    Log("strafe: combat strafe bridge ready (%s)", g_cfg.combatStrafe ? "on" : "off, switch on in the menu");
    return true;
}

void DollRebase(const float* pos, float yaw) {
    for (int k = 0; k < 3; ++k) g_dollBase[k] = pos[k];
    g_dollYaw = yaw;
}

bool DollSpot(float* pos, float* yaw) {
    const u8* doll = DollAlive();
    if (!doll || g_cfg.coopPartner) return false;
    for (int k = 0; k < 3; ++k) pos[k] = *(volatile const float*)(doll + 0x58 + 4 * k);
    *yaw = g_dollYaw;
    return true;
}

}  // namespace ufx

void ufx::RequestDoll(int what) { g_dollRequest = what; }
bool ufx::DollName(int id, char* out16) {
    const u8* main = *(u8* volatile*)(uintptr_t)kNpcMainPtrVa;
    if (id < 1 || id > 49 || !main || IsBadReadPtr(main + 0xD4C, 4)) return false;
    const char* rec = *(const char* volatile*)(main + 0xD4C);
    if (!rec || IsBadReadPtr(rec + id * 0xA8, 16)) return false;
    rec += id * 0xA8;
    int n = 0;
    for (; n < 15 && rec[n] >= 0x20 && rec[n] < 0x7F; ++n) out16[n] = rec[n];
    out16[n] = 0;
    return n > 0;
}

// ---- for the mission editor (missions.cpp) ----
bool ufx::PlayerPlace(float out[4]) {
    u8* p = (u8*)(uintptr_t)g_playerObject;
    if (!p || IsBadReadPtr(p, 0x80) || *(volatile u32*)p != kPlayerVtable) return false;
    for (int i = 0; i < 3; ++i) out[i] = *(volatile float*)(p + 0x58 + 4 * i);
    out[3] = *(volatile float*)(p + 0x7C);
    return true;
}
void ufx::DollPutAt(int resident, const float place[4], int motionSet, int motion, u32 talkEvent) {
    g_cfg.photoDollId = resident;
    for (int i = 0; i < 4; ++i) g_dollAt[i] = place[i];
    g_dollAtOn = true;
    g_dollTalkEvent = talkEvent;
    g_dollRequest = 1;
    g_dollPendingSet = motionSet;
    g_dollPendingMotion = motion;
}
void ufx::DollTalkDefault() { g_dollTalkEvent = kLabEvGift; }
void ufx::LabSetGiveItem(int id, int count) {
    g_labGiveItem = id;
    g_labGiveCount = count < 1 ? 1 : count;
}
// Runs an event of the mod's script on the game thread; -1 when the game cannot take it now
int ufx::LabRunEvent(u32 event) {
    const u8* ev = *(const u8* volatile*)(uintptr_t)kEventPtrVa;
    if (g_labPid != -1 || !ev || *(volatile u32*)(uintptr_t)kGameplayModeVa != 3 || (*(volatile u32*)(ev + 0x44) & 0x40000) || *(volatile u32*)(ev + 0x34) ||
        (*(volatile u32*)(uintptr_t)kEventModeVa & 0x80000000u) || (*(volatile u32*)(uintptr_t)kMovieFlagVa & 0x80000000u) ||
        *(volatile u32*)(uintptr_t)kEventBlockVa)
        return -1;
    if (!LabRegistered() && !LabRegister()) return -1;
    const int r = ((RunEventFn)(uintptr_t)kRunEventFn)((void*)ev, 0, kLabDsbNo, event, 0, 0, 0);
    Log("lab: RunEvent(script %u, event %u) returned %d", kLabDsbNo, event, r);
    if (r != -1) {
        g_labPid = r;
        g_labFrames = 0;
        g_labGiftSeen = false;
    }
    return r;
}
bool ufx::DollStands() { return g_doll != nullptr; }

// Once a frame (the player's update hardly runs while an event holds the game): the branch of the first answer shows as an
// event thread of script 900, event 22 or 13 (00BDC960h, 80 x C4h, +18h in use, +14h -> u16 script, u16 event), or as the
// target of the last call a script made (the event core, +0Ch..+13h).
void ufx::LabWatchFrame() {
    if (g_labPid == -1 || !g_labGiftWatch || g_labGiftSeen) return;
    for (int i = 0; i < 80; ++i) {
        const u8* t = (const u8*)(uintptr_t)(0xBDC960 + i * 0xC4);
        if (!*(volatile u32*)(t + 0x18)) continue;
        const u16* rec = *(const u16* volatile*)(t + 0x14);
        if (rec && (uintptr_t)rec > 0x10000 && !IsBadReadPtr(rec, 4) && rec[0] == kLabDsbNo && (rec[1] == kMsEvYesGift || rec[1] == kLabEvTakeGift)) {
            g_labGiftSeen = true;
            Log("lab: the first answer's branch seen as an event thread (event %u)", rec[1]);
            return;
        }
    }
    const u8* core = *(const u8* volatile*)(uintptr_t)kEvCorePtrVa;
    if (core && !IsBadReadPtr(core + 0xC, 8)) {
        const u16* w = (const u16*)(core + 0xC);
        bool match = false;
        for (int i = 0; i < 3; ++i) match |= w[i] == kLabDsbNo && (w[i + 1] == kMsEvYesGift || w[i + 1] == kLabEvTakeGift);
        if (!match) {
            g_labCallArmed = true;  // (the talk's first call is the talk wrapper, COMMON 3 / 6)
        } else if (g_labCallArmed) {
            g_labGiftSeen = true;
            Log("lab: the first answer's branch seen as the last called event (%04X %04X %04X %04X)", w[0], w[1], w[2], w[3]);
        }
    }
}
