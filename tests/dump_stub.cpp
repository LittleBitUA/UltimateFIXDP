// Builds every machine-code stub of stubs.h at a made-up address, writes each as a raw binary for objdump (when
// file names are given), and checks for every builder its size, every jump or call to an address outside the stub
// (decoded from the rel32 or the absolute operand and compared with the address it must reach), and the short
// jumps inside the stub. `make test` runs the checks; it does not disassemble the files.
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "sites.h"
#include "stubs.h"
#include "carcam.h"
#include "fpsmotion.h"
using namespace ufx;

static int g_failures = 0;

static void Check(bool ok, const char* stub, const char* what) {
    if (!ok) {
        printf("FAIL  %s: %s\n", stub, what);
        ++g_failures;
    }
}

static uint32_t Rd32(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

// E9 (jmp) / E8 (call) rel32 at `off`, or 0F 8x (jcc) rel32: does it reach `target`?
static bool Rel32To(const uint8_t* b, uint32_t va, size_t off, uint32_t target) {
    if (b[off] == 0xE9 || b[off] == 0xE8) return va + (uint32_t)off + 5 + Rd32(b + off + 1) == target;
    if (b[off] == 0x0F && (b[off + 1] & 0xF0) == 0x80) return va + (uint32_t)off + 6 + Rd32(b + off + 2) == target;
    return false;
}

// Short jump (7x / EB) at `off`: does it land at offset `to` of the same stub?
static bool Rel8To(const uint8_t* b, size_t off, size_t to) {
    if (!((b[off] & 0xF0) == 0x70 || b[off] == 0xEB)) return false;
    return off + 2 + (size_t)(int8_t)b[off + 1] == to;
}

static void Save(int argc, char** argv, int index, const uint8_t* b, size_t n) {
    if (argc <= index) return;
    FILE* f = fopen(argv[index], "wb");
    if (!f) return;
    fwrite(b, 1, n, f);
    fclose(f);
}

int main(int argc, char** argv) {
    // Zero-delta stub: jz over the division, two exits back to the game.
    const uint32_t zVa = 0x10000000;
    uint8_t z[128];
    size_t n = BuildZeroDeltaStub(z, zVa, kFrameDeltaVa, kZeroDeltaReturn);
    printf("zero-delta stub %zu bytes\n", n);
    Save(argc, argv, 1, z, n);
    Check(n == 51, "zero-delta", "size 51");
    Check(Rd32(z + 3) == kFrameDeltaVa, "zero-delta", "mov eax,[frameDelta]");
    Check(Rel8To(z, 9, 34), "zero-delta", "jz zero_case");
    Check(Rel32To(z, zVa, 29, kZeroDeltaReturn), "zero-delta", "jmp back (division)");
    Check(Rel32To(z, zVa, 46, kZeroDeltaReturn), "zero-delta", "jmp back (zero case)");

    // Scale thunk: push of its own `after` address, jmp to the original, jmp [retSave] at the end.
    const uint32_t sVa = 0x20000000, sRet = 0x20001000;
    uint8_t t[128];
    size_t m = BuildScaleThunk(t, sVa, kSceneInitFn, sRet, 0x20001008, 0x2000100C, kLogicalWidthVa, kLogicalHeightVa);
    printf("scale thunk %zu bytes\n", m);
    Save(argc, argv, 2, t, m);
    Check(m == 66, "scale thunk", "size 66");
    Check(t[30] == 0x68 && Rd32(t + 31) == sVa + 40, "scale thunk", "push after");
    Check(Rel32To(t, sVa, 35, kSceneInitFn), "scale thunk", "jmp original");
    Check(t[60] == 0xFF && t[61] == 0x25 && Rd32(t + 62) == sRet, "scale thunk", "jmp [retSave]");

    uint8_t b[96], h[32];
    const uint32_t bVa = 0x30000000, hVa = 0x30000100, hFn = 0x30000200;
    size_t nb = BuildBackbufferThunk(b, bVa, kFullscreenFlagVa, 1920, 1080, kResetParamsVa, kOutPresentParamsReturn);
    size_t nh = BuildHudStub(h, hVa, kHudDepthSlotVa, hFn);
    printf("backbuffer thunk %zu bytes, hud stub %zu bytes\n", nb, nh);
    if (argc > 4) {
        Save(argc, argv, 3, b, nb);
        Save(argc, argv, 4, h, nh);
    }
    Check(nb == 43, "backbuffer thunk", "size 43");
    Check(Rd32(b + 2) == kFullscreenFlagVa, "backbuffer thunk", "cmp [fullscreen]");
    Check(Rel8To(b, 7, 23), "backbuffer thunk", "jne skip");
    Check(Rd32(b + 32) == kResetParamsVa, "backbuffer thunk", "mov edi, Reset parameters");
    Check(Rel32To(b, bVa, 38, kOutPresentParamsReturn), "backbuffer thunk", "jmp back");
    Check(nh == 16, "hud stub", "size 16");
    Check(Rd32(h + 2) == kHudDepthSlotVa, "hud stub", "mov [slot], esi");
    Check(Rel32To(h, hVa, 8, hFn), "hud stub", "call fn");

    uint8_t gd[32], gt[32], ah[96], av[48];
    const uint32_t tVa = 0x40000100, ahVa = 0x40000200, avVa = 0x40000300, eps = 0x40001000;
    size_t nd = BuildDifficultyStore(gd, 0x40000000, kDifficultyOffset);
    size_t nt = BuildTitleDialogStub(gt, tVa, kTitleStateVa, kTitleCursorVa, kDifficultyDialog1Return);
    size_t nah = BuildAimHorizontal(ah, ahVa, eps, kAimHNotEqual, kAimHEqual);
    size_t nav = BuildAimVertical(av, avVa, eps, kAimVExit);
    printf("difficulty store %zu, title dialog %zu, aim H %zu, aim V %zu bytes\n", nd, nt, nah, nav);
    if (argc > 8) {
        Save(argc, argv, 5, gd, nd);
        Save(argc, argv, 6, gt, nt);
        Save(argc, argv, 7, ah, nah);
        Save(argc, argv, 8, av, nav);
    }
    Check(nd == 15, "difficulty store", "size 15");
    Check(Rd32(gd + 9) == kDifficultyOffset, "difficulty store", "mov [eax+offset], cl");
    Check(nt == 25, "title dialog", "size 25");
    Check(Rel32To(gt, tVa, 20, kDifficultyDialog1Return), "title dialog", "jmp back");
    Check(nah == 64, "aim H", "size 64");
    Check(Rel8To(ah, 19, 23) && Rel8To(ah, 21, 55), "aim H", "jp / jbe of the first test");
    Check(Rel8To(ah, 42, 46) && Rel8To(ah, 44, 55), "aim H", "jp / jbe of the second test");
    Check(Rel32To(ah, ahVa, 50, kAimHNotEqual), "aim H", "jmp not equal");
    Check(Rel32To(ah, ahVa, 59, kAimHEqual), "aim H", "jmp equal");
    Check(nav == 32, "aim V", "size 32");
    Check(Rel8To(av, 21, 27) && Rel8To(av, 23, 27), "aim V", "jp / ja done");
    Check(Rel32To(av, avVa, 27, kAimVExit), "aim V", "jmp exit");

    uint8_t so[16], as[128];
    const uint32_t soVa = 0x50000000, asVa = 0x50000100, asRet = 0x50001000;
    size_t nso = BuildStickOriginal(so, soVa, kStickEvalReturn);
    size_t nas = BuildAimShapeThunk(as, asVa, kStickGetterFn, asRet, kUseJoyVa, 0x50001004, 0x50001008, 0x5000100C);
    printf("stick original %zu, aim shape thunk %zu bytes\n", nso, nas);
    if (argc > 10) {
        Save(argc, argv, 9, so, nso);
        Save(argc, argv, 10, as, nas);
    }
    Check(nso == 11 && memcmp(so, kSiteStickEval.bytes, 6) == 0, "stick original", "size 11, replayed prologue");
    Check(Rel32To(so, soVa, 6, kStickEvalReturn), "stick original", "jmp back");
    Check(nas == 88, "aim shape", "size 88");
    Check(as[6] == 0x68 && Rd32(as + 7) == asVa + 16, "aim shape", "push after");
    Check(Rel32To(as, asVa, 11, kStickGetterFn), "aim shape", "jmp original");
    Check(as[nas - 6] == 0xFF && as[nas - 5] == 0x25 && Rd32(as + nas - 4) == asRet, "aim shape", "jmp [retSave] at the end");
    Check(Rel8To(as, 23, nas - 6) && Rel8To(as, 32, nas - 6), "aim shape", "je done (controller mode, profile)");

    uint8_t vb[32];
    const uint32_t vbVa = 0x60000000;
    size_t nvb = BuildVisibilityBridge(vb, vbVa, 0x60001000, 1, kVisibilityTestFn);
    printf("visibility bridge %zu bytes\n", nvb);
    Save(argc, argv, 11, vb, nvb);
    Check(nvb == 19, "visibility bridge", "size 19");
    Check(Rel8To(vb, 7, 14), "visibility bridge", "jz orig");
    Check(Rel32To(vb, vbVa, 14, kVisibilityTestFn), "visibility bridge", "jmp original");

    uint8_t t1[96], t2[96], t3[96];
    const uint32_t t1Va = 0x70000000, t2Va = 0x70000100, t3Va = 0x70000200;
    size_t n1 = BuildTrigStub1(t1, t1Va, kUseJoyVa, 0x70001000, 0x70001004, 0x70001008, kTrig1Keyboard, kTrig1Pad, kTrig1Merge);
    size_t n2 = BuildTrigStub2(t2, t2Va, kUseJoyVa, 0x70001000, 0x70001004, 0x70001008, kTrig2Resume, kTrig2Merge);
    size_t n3 = BuildTrigStub3(t3, t3Va, kUseJoyVa, 0x70001000, 0x70001004, 0x70001008, kTrig3Keyboard, kTrig3Pad, kTrig3Merge);
    printf("trigger stubs %zu %zu %zu bytes\n", n1, n2, n3);
    if (argc > 14) {
        Save(argc, argv, 12, t1, n1);
        Save(argc, argv, 13, t2, n2);
        Save(argc, argv, 14, t3, n3);
    }
    Check(n1 == 51, "trigger stub 1", "size 51");
    Check(Rel32To(t1, t1Va, 7, kTrig1Keyboard), "trigger stub 1", "je keyboard");
    Check(Rel32To(t1, t1Va, 20, kTrig1Pad), "trigger stub 1", "je controller branch");
    Check(Rel32To(t1, t1Va, 46, kTrig1Merge), "trigger stub 1", "jmp merge");
    Check(n2 == 61, "trigger stub 2", "size 61");
    Check(Rel8To(t2, 7, 25), "trigger stub 2", "je back");
    Check(Rel8To(t2, 16, 30), "trigger stub 2", "jne analog");
    Check(Rel32To(t2, t2Va, 25, kTrig2Resume), "trigger stub 2", "jmp resume");
    Check(Rel32To(t2, t2Va, 56, kTrig2Merge), "trigger stub 2", "jmp merge");
    Check(n3 == 53, "trigger stub 3", "size 53");
    Check(Rel32To(t3, t3Va, 7, kTrig3Keyboard), "trigger stub 3", "je keyboard");
    Check(Rel32To(t3, t3Va, 20, kTrig3Pad), "trigger stub 3", "je controller branch");
    Check(Rel32To(t3, t3Va, 48, kTrig3Merge), "trigger stub 3", "jmp merge");

    uint8_t g1[128], g2[32];
    const uint32_t g1Va = 0x80000000, g2Va = 0x80000100;
    size_t ng1 = BuildNavLookupGuard(g1, g1Va, kNavLookupContinue);
    size_t ng2 = BuildNavNullGuard(g2, g2Va, kNavNullContinue);
    printf("nav guards %zu %zu bytes\n", ng1, ng2);
    if (argc > 16) {
        Save(argc, argv, 15, g1, ng1);
        Save(argc, argv, 16, g2, ng2);
    }
    Check(ng1 == 86, "nav lookup guard", "size 86");
    Check(Rel8To(g1, 4, 11), "nav lookup guard", "jne active");
    Check(Rel32To(g1, g1Va, 18, kNavLookupContinue) && g1[19] == 0x82, "nav lookup guard", "jb original (index below the count)");
    Check(Rel32To(g1, g1Va, 29, kNavLookupContinue), "nav lookup guard", "je original (7FFFFEh)");
    Check(Rel32To(g1, g1Va, 40, kNavLookupContinue), "nav lookup guard", "je original (7FFFF7h)");
    Check(Rel8To(g1, 52, 81), "nav lookup guard", "jz noout");
    Check(ng2 == 21, "nav NULL guard", "size 21");
    Check(Rel8To(g2, 2, 14), "nav NULL guard", "jz zero");
    Check(Rel32To(g2, g2Va, 9, kNavNullContinue) && Rel32To(g2, g2Va, 16, kNavNullContinue), "nav NULL guard", "both jmp continue");

    uint8_t cb[32];
    const uint32_t cbVa = 0x90000000, cbWorker = 0x90001000;
    size_t ncb = BuildCameraBridge(cb, cbVa, cbWorker, kCameraBuildFn);
    printf("camera bridge %zu bytes\n", ncb);
    Save(argc, argv, 17, cb, ncb);
    Check(ncb == 16, "camera bridge", "size 16");
    Check(Rel32To(cb, cbVa, 3, cbWorker), "camera bridge", "call worker");
    Check(Rel32To(cb, cbVa, 11, kCameraBuildFn), "camera bridge", "jmp original");

    uint8_t sb[48];
    const uint32_t sbVa = 0xA0000000, sbWorker = 0xA0001000;
    size_t nsb = BuildStrafeBridge(sb, sbVa, sbWorker, kStrafeReturn);
    printf("strafe bridge %zu bytes\n", nsb);
    Save(argc, argv, 18, sb, nsb);
    Check(nsb == 25, "strafe bridge", "size 25");
    Check(Rel32To(sb, sbVa, 3, sbWorker), "strafe bridge", "call worker");
    Check(memcmp(sb + 13, kSiteStrafeTail.bytes, 7) == 0, "strafe bridge", "replayed compare");
    Check(Rel32To(sb, sbVa, 20, kStrafeReturn), "strafe bridge", "jmp back");

    // Quick-turn gate: the worker call, the six replayed bytes, the relocated flag test and both exits.
    uint8_t qt[48];
    const uint32_t qtVa = 0xA8000000, qtWorker = 0xA8001000;
    size_t nqt = BuildQuickTurnGate(qt, qtVa, qtWorker, kFlagTestFn, kQuickTurnResume, kQuickTurnExit);
    printf("quick-turn gate %zu bytes\n", nqt);
    Check(nqt == 34, "quick-turn gate", "size 34");
    Check(Rel32To(qt, qtVa, 1, qtWorker), "quick-turn gate", "call worker");
    Check(Rel8To(qt, 11, 29), "quick-turn gate", "jnz started");
    Check(memcmp(qt + 13, kSiteQuickTurnGate.bytes, 6) == 0, "quick-turn gate", "replayed push 0 / push 4 / mov ecx,esi");
    Check(Rel32To(qt, qtVa, 19, kFlagTestFn), "quick-turn gate", "call flag test");
    Check(kSiteQuickTurnGate.va + 11 + Rd32(kSiteQuickTurnGate.bytes + 7) == kFlagTestFn, "quick-turn gate", "the replaced call was the flag test");
    Check(Rel32To(qt, qtVa, 24, kQuickTurnResume), "quick-turn gate", "jmp resume");
    Check(kQuickTurnResume == kSiteQuickTurnGate.va + kSiteQuickTurnGate.len, "quick-turn gate", "resume right behind the site");
    Check(Rel32To(qt, qtVa, 29, kQuickTurnExit), "quick-turn gate", "jmp exit");
    Check(kQuickTurnExit == kQuickTurnChecks[1].va, "quick-turn gate", "exit is the verified epilogue");

    // The skip of the car's doors: what the gate replays, both answers and both ways on.
    uint8_t cs[48];
    const uint32_t csVa = 0xA9000000, csWorker = 0xA9001000;
    size_t ncs = BuildCarSkipGate(cs, csVa, csWorker, kCarSkipResume, kCarSkipGo);
    Check(ncs == 28, "car skip gate", "size 28");
    Check(memcmp(cs, kSiteCarSkip.bytes, 5) == 0, "car skip gate", "replayed mov ebx,3");
    Check(Rel8To(cs, 7, 23), "car skip gate", "the button pressed: on as the game does");
    Check(Rel32To(cs, csVa, 9, csWorker), "car skip gate", "call worker");
    Check(Rel8To(cs, 16, 23), "car skip gate", "the worker's no: on as the game does");
    Check(Rel32To(cs, csVa, 18, kCarSkipGo), "car skip gate", "the worker's yes: behind the fade");
    Check(Rel32To(cs, csVa, 23, kCarSkipResume), "car skip gate", "jmp resume");
    Check(kCarSkipResume == kSiteCarSkip.va + kSiteCarSkip.len && kCarSkipResume == kCarSkipChecks[0].va, "car skip gate", "resume is the button's test");
    Check(kCarSkipGo + 5 == kCarSkipChecks[1].va, "car skip gate", "the way on is the one that was checked");

    // The driving camera behind the car: the stub, then the camera's angle in a bend at several frame rates (the car turns 60 times a
    // second, the game's easing is 10/fps a frame).
    uint8_t cc[16];
    const uint32_t ccVa = 0xA9100000, ccWorker = 0xA9101000;
    Check(BuildCarCamStub(cc, ccVa, ccWorker) == 11 && cc[0] == 0x57 && cc[1] == 0x56 && cc[10] == 0xC3, "car camera stub", "the arguments, 11 bytes, ret");
    Check(Rel32To(cc, ccVa, 2, ccWorker) && cc[7] == 0x83 && cc[8] == 0xC4 && cc[9] == 8, "car camera stub", "call worker, the arguments off the stack");
    const int ccRates[] = {30, 60, 97, 144, 200};
    const float ccLags[] = {3.f, 10.f, 30.f};
    for (int mode = 0; mode < 15; ++mode) {
        const int fps = ccRates[mode % 5];
        const float lag = ccLags[mode / 5], rate = 1.570796f;  // a quarter turn a second, on past the point where the heading wraps
        ufx::CarCam cam;
        float car = 0.f, angle = 0.f, most = -9.f, least = 9.f, before = 0.f, over = 0.f, sum = 0.f;
        double steps = 0.0;
        int n = 0;
        for (int i = 0; i < 10 * fps; ++i) {
            const bool bend = i < 5 * fps;  // then straight on, and from the seventh second the right stick looks aside
            for (steps += 60.0 / fps; steps >= 0.9999; steps -= 1.0) car = ufx::CarCamWrap(car + (bend ? rate / 60.f : 0.f));
            const float look = i < 7 * fps ? 0.f : 1.f;
            angle += ufx::CarCamTurn(cam, car, 1.f / fps, lag);
            const float aim = car + ufx::CarCamWrap(cam.heading - car) + look;  // what the game aims at with the worker's answer
            angle += ufx::CarCamWrap(aim - angle) * 10.f / fps;
            if (i > 3 * fps && bend) {
                const float speed = (angle - before) * fps / rate;
                if (speed < least) least = speed;
                if (speed > most) most = speed;
                sum += ufx::CarCamWrap(car - angle);
                ++n;
            }
            if (!bend && i < 7 * fps && ufx::CarCamWrap(angle - car) > over) over = ufx::CarCamWrap(angle - car);
            before = angle;
        }
        printf("  car camera, lag %2.0f, at %3d fps: hangs back %.1f degrees in the bend, turning at %.2f..%.2f of the car's rate\n", lag, fps, sum / n * 57.3f, least, most);
        Check(fabsf(sum / n * 57.3f - lag) < 1.f, "car camera", "hangs back by what is set, at any frame rate");
        Check(least > 0.8f && most < 1.2f, "car camera", "the picture turns evenly though the car turns in whole steps");
        Check(over < 0.002f, "car camera", "out of the bend it does not swing past the car");
        Check(fabsf(ufx::CarCamWrap(angle - car) - 1.f) < 0.02f, "car camera", "the right stick still looks aside");
    }
    {
        ufx::CarCam cam;
        cam.stage = cam.heading = 1.f;
        Check(ufx::CarCamTurn(cam, 2.f, 0.f, 10.f) == 0.f && cam.heading == 1.f, "car camera", "no time, no turn");
        volatile float zero = 0.f;
        Check(ufx::CarCamTurn(cam, zero / zero, 0.01f, 10.f) == 0.f && cam.heading == 1.f, "car camera", "a heading that is not a number is passed over");
    }

    uint8_t eh[64];
    const uint32_t ehVa = 0xB0000000, ehWorker = 0xB0001000;
    size_t neh = BuildEntryHook(eh, ehVa, ehWorker, kSiteStateEntry.bytes, kSiteStateEntry.len, kStateEntryReturn);
    printf("entry hook %zu bytes\n", neh);
    Save(argc, argv, 19, eh, neh);
    Check(neh == 29, "entry hook", "size 29");
    Check(Rel32To(eh, ehVa, 7, ehWorker), "entry hook", "call worker");
    Check(memcmp(eh + 17, kSiteStateEntry.bytes, 7) == 0, "entry hook", "replayed entry bytes");
    Check(Rel32To(eh, ehVa, 24, kStateEntryReturn), "entry hook", "jmp back");
    // The waypoint hooks the text draw entry with the same builder and 6 replayed bytes.
    uint8_t th[64];
    const SiteDef& td = kSiteTextDrawEntry;
    size_t nth = BuildEntryHook(th, ehVa, ehWorker, td.bytes, td.len, td.va + td.len);
    Check(nth == 22 + td.len && nth <= 64, "text draw hook", "size 22 + replayed bytes, fits the 64-byte stub");
    Check(Rel32To(th, ehVa, 7, ehWorker), "text draw hook", "call worker");
    Check(memcmp(th + 17, td.bytes, td.len) == 0, "text draw hook", "replayed entry bytes");
    Check(Rel32To(th, ehVa, 17 + td.len, td.va + td.len), "text draw hook", "jmp back");

    // Car tick counters: the frame delta itself outside of a step plan, the plan's ticks inside one; and every site it is called
    // from is `fld dword [frameDelta]` followed by a call (the flags the stub changes are dead there).
    uint8_t ct[32];
    const uint32_t ctSteps = 0xC0001000, ctTicks = 0xC0001004;
    size_t nct = BuildCarTicksStub(ct, ctSteps, ctTicks, kFrameDeltaVa);
    printf("car ticks stub %zu bytes\n", nct);
    Check(nct == 23, "car ticks", "size 23");
    Check(ct[0] == 0x83 && ct[1] == 0x3D && Rd32(ct + 2) == ctSteps && ct[6] == 0, "car ticks", "cmp dword [steps],0");
    Check(ct[7] == 0x7C && Rel8To(ct, 7, 16), "car ticks", "jl own");
    Check(ct[9] == 0xD9 && ct[10] == 0x05 && Rd32(ct + 11) == ctTicks && ct[15] == 0xC3, "car ticks", "fld dword [ticks] / ret");
    Check(ct[16] == 0xD9 && ct[17] == 0x05 && Rd32(ct + 18) == kFrameDeltaVa && ct[22] == 0xC3, "car ticks", "fld dword [frameDelta] / ret");
    for (const SiteDef& s : kSiteGameTicks) {
        Check(memcmp(s.bytes, ct + 16, 6) == 0, s.name, "the site is the fld the stub replays");
        Check(s.len == 11 && Rel32To(s.bytes, s.va, 6, kFtolFn), s.name, "followed by call _ftol2");
    }
    for (const SiteDef& s : kSiteCarTicks) {
        Check(memcmp(s.bytes, ct + 16, 6) == 0, s.name, "the site is the fld the stub replays");
        Check(s.len == 11 && Rel32To(s.bytes, s.va, 6, kFtolFn), s.name, "followed by call _ftol2");
    }

    // The cue matrix sites: the bytes written over each 28-byte run of the game, built at the address of the run itself.
    uint8_t cm[kCueMatrixLen];
    const uint32_t cmHelper = 0xC0001000;
    size_t ncm = BuildCueMatrixCall(cm, kSiteCueMatrix3d.va, cmHelper, kCueMatrix3dDisp, kCueMatrixLen);
    printf("cue matrix call %zu bytes\n", ncm);
    Check(ncm == kCueMatrixLen, "cue matrix (3D)", "fills the 28 bytes of the run");
    Check(cm[0] == 0x8D && cm[1] == 0x45 && cm[2] == 0xE8, "cue matrix (3D)", "lea eax,[ebp-18h]");
    Check(Rel32To(cm, kSiteCueMatrix3d.va, 13, cmHelper), "cue matrix (3D)", "call helper");
    Check(Rel8To(cm, 18, kCueMatrixLen), "cue matrix (3D)", "jmp to the end of the run");
    ncm = BuildCueMatrixCall(cm, kSiteCueMatrix2d.va, cmHelper, kCueMatrix2dDisp, kCueMatrixLen);
    Check(ncm == kCueMatrixLen, "cue matrix (2D)", "fills the 28 bytes of the run");
    Check(cm[0] == 0x8D && cm[1] == 0x45 && cm[2] == 0xAC, "cue matrix (2D)", "lea eax,[ebp-54h]");
    Check(Rel32To(cm, kSiteCueMatrix2d.va, 13, cmHelper), "cue matrix (2D)", "call helper");
    Check(Rel8To(cm, 18, kCueMatrixLen), "cue matrix (2D)", "jmp to the end of the run");

    // Resource read guard: the retry guard with its two ways out, and the stub that sets the output room of inflate().
    uint8_t rg[48], ir[32];
    const uint32_t rgVa = 0xC0000000, rgWorker = 0xC0001000, irVa = 0xC0000100, irWorker = 0xC0001100;
    size_t nrg = BuildRetryGuard(rg, rgVa, rgWorker, kArchiveRetryTarget, kSiteArchiveMissing.va);
    size_t nir = BuildInflateRoomStub(ir, irVa, irWorker, kInflateRoomFirstReturn);
    printf("resource guard stubs %zu %zu bytes\n", nrg, nir);
    Check(nrg == 28, "retry guard", "size 28 (the module allocates 32)");
    Check(Rel32To(rg, rgVa, 3, rgWorker), "retry guard", "call worker");
    Check(Rel8To(rg, 14, 22), "retry guard", "jz giveup");
    Check(Rel32To(rg, rgVa, 17, kArchiveRetryTarget), "retry guard", "jmp retry");
    Check(Rel32To(rg, rgVa, 23, kSiteArchiveMissing.va), "retry guard", "jmp missing exit");
    Check(rg[0] == 0x9C && rg[1] == 0x60 && rg[13] == 0x61 && rg[16] == 0x9D && rg[22] == 0x9D, "retry guard", "pushfd/pushad, popad, popfd on both ways out");
    // the jumps it replaces went where it sends a retry
    Check(Rel32To(kSiteArchiveRetry.bytes, kSiteArchiveRetry.va, 0, kArchiveRetryTarget), "retry guard", "archive reader: the original jump target");
    Check(Rel32To(kSiteLooseRetry.bytes, kSiteLooseRetry.va, 0, kLooseRetryTarget), "retry guard", "loose file reader: the original jump target");
    Check(nir == 21, "inflate room", "size 21 (the module allocates 32)");
    Check(Rel32To(ir, irVa, 3, irWorker), "inflate room", "call worker");
    Check(ir[11] == 0x89 && ir[12] == 0x45 && ir[13] == 0xD4 && ir[14] == 0x61 && ir[15] == 0x9D, "inflate room", "mov [ebp-2Ch],eax / popad / popfd");
    Check(Rel32To(ir, irVa, 16, kInflateRoomFirstReturn), "inflate room", "jmp back");
    // both replaced instructions are `mov dword [ebp-2Ch], 20000h`, and execution continues right behind them
    const SiteDef* const roomSites[2] = {&kSiteInflateRoomFirst, &kSiteInflateRoomRefill};
    for (const SiteDef* s : roomSites)
        Check(s->bytes[0] == 0xC7 && s->bytes[1] == 0x45 && s->bytes[2] == 0xD4 && Rd32(s->bytes + 3) == kInflateRoomStep, "inflate room", "replaced instruction");
    Check(kInflateRoomFirstReturn == kSiteInflateRoomFirst.va + kSiteInflateRoomFirst.len &&
          kInflateRoomRefillReturn == kSiteInflateRoomRefill.va + kSiteInflateRoomRefill.len, "inflate room", "return addresses");
    // the size of the caller's buffer: the displacement of the `mov ecx,[ebp+disp32]` in front of its operator new
    Check((int32_t)Rd32(kSiteArchiveBufferSize.bytes + 2) == kArchiveUnpackedSizeOffset, "inflate room", "archive reader: buffer size offset");
    Check((int32_t)Rd32(kSiteLooseBufferSize.bytes + 2) == kLooseUnpackedSizeOffset, "inflate room", "loose file reader: buffer size offset");

    // NaN trap guard: a number goes back to 00409EA8, a NaN reports the caller and returns 0.0 (fldz / ret)
    {
        uint8_t nt[32];
        const uint32_t ntVa = 0xC0000200, ntWorker = 0xC0001200;
        size_t nnt = BuildNanTrapGuard(nt, ntVa, ntWorker, kNanTrapNumber);
        printf("nan trap guard %zu bytes\n", nnt);
        Check(nnt == 23, "nan trap", "size 23 (the module allocates 32)");
        Check(nt[0] == 0x85 && nt[1] == 0xC0 && nt[2] == 0x74 && Rel8To(nt, 2, 18), "nan trap", "test eax,eax / jz number");
        Check(nt[4] == 0xFF && nt[5] == 0x34 && nt[6] == 0x24, "nan trap", "push dword [esp]");
        Check(Rel32To(nt, ntVa, 7, ntWorker), "nan trap", "call worker");
        Check(nt[12] == 0x83 && nt[13] == 0xC4 && nt[14] == 0x04 && nt[15] == 0xD9 && nt[16] == 0xEE && nt[17] == 0xC3, "nan trap", "add esp,4 / fldz / ret");
        Check(Rel32To(nt, ntVa, 18, kNanTrapNumber), "nan trap", "jmp number");
        Check(kSiteNanTrap.bytes[2] == 0x74 && kSiteNanTrap.va + 4 + (int8_t)kSiteNanTrap.bytes[3] == kNanTrapNumber, "nan trap", "the original jz goes where a number continues");
        Check(kSiteNanTrap.bytes[4] == 0xEB && kSiteNanTrap.bytes[5] == 0xFE, "nan trap", "the replaced jmp $");
    }

    // resident route keep: the lookup is called with copies of both arguments; on AL = 0 the position goes into `out`
    {
        uint8_t rk[96];
        const uint32_t rkVa = 0xC0000400;
        for (int rider = 0; rider < 2; ++rider) {
            size_t n = BuildRouteKeepStub(rk, rkVa, kRouteLookupFn, rider != 0);
            printf("route keep stub (rider %d) %zu bytes\n", rider, n);
            Check(n <= 96, "route keep", "fits in 96 bytes");
            Check(rk[0] == 0xFF && rk[1] == 0x74 && rk[3] == 0x08 && rk[4] == 0xFF && rk[7] == 0x08, "route keep", "push [esp+8] twice");
            Check(Rel32To(rk, rkVa, 8, kRouteLookupFn), "route keep", "call the lookup");
            Check(rk[13] == 0x84 && rk[14] == 0xC0 && rk[15] == 0x75 && Rel8To(rk, 15, n - 3), "route keep", "test al / jnz done");
            Check(rk[n - 3] == 0xC2 && rk[n - 2] == 0x08 && rk[n - 1] == 0x00, "route keep", "ret 8");
            Check(rk[n - 5] == 0x31 && rk[n - 4] == 0xC0, "route keep", "AL stays 0");
        }
        Check(kSiteRouteCall1.va + 5 + Rd32(kSiteRouteCall1.bytes + 1) == kRouteLookupFn &&
              kSiteRouteCall2.va + 5 + Rd32(kSiteRouteCall2.bytes + 1) == kRouteLookupFn, "route keep", "both sites call 004D8980");
    }
    // fly physics bridge
    {
        uint8_t q[32];
        const uint32_t va = 0x10000000;
        size_t n = BuildFlyPhysicsBridge(q, va, 0xC0005000, 0x20000000, kPlayerPhysicsFn);
        printf("fly physics bridge %zu bytes\n", n);
        Check(n == 24 && q[0] == 0x80 && q[1] == 0x3D && Rd32(q + 2) == 0xC0005000 && q[6] == 0 && q[7] == 0x75 && q[8] == 0x05 && q[9] == 0xE9 &&
              Rel32To(q, va, 9, kPlayerPhysicsFn) && q[14] == 0x51 && q[15] == 0xE8 && Rel32To(q, va, 15, 0x20000000) && q[20] == 0x83 &&
              q[21] == 0xC4 && q[22] == 0x04 && q[23] == 0xC3, "fly bridge", "cmp / jne / jmp game / push ecx / call worker / add esp, 4");
        Check(kSitePlayerPhysicsCall.va + 5 + Rd32(kSitePlayerPhysicsCall.bytes + 1) == kPlayerPhysicsFn, "fly bridge", "the site calls 004E3280");
    }
    // special material slot probe
    {
        uint8_t q[48];
        const uint32_t va = 0x10000000;
        size_t n = BuildSlotProbe(q, va, 0x20000000);
        printf("material slot probe %zu bytes\n", n);
        Check(n == 28 && q[0] == 0x51 && q[1] == 0x55 && q[2] == 0xFF && q[3] == 0x74 && q[4] == 0x24 && q[5] == 0x0C && q[6] == 0xFF && q[9] == 0x0C &&
              q[10] == 0xE8 && Rel32To(q, va, 10, 0x20000000) && q[15] == 0x83 && q[16] == 0xC4 && q[17] == 0x0C && q[18] == 0x59 && q[19] == 0x89 &&
              q[20] == 0x81 && Rd32(q + 21) == 0x31C && q[25] == 0xC2 && q[26] == 0x04 && q[27] == 0x00,
              "slot probe", "push ecx / push ebp / push slot / push return / call / add esp, 12 / pop ecx / store the worker's slot / ret 4");
    }
    // reflection probe: three loads from the frame, a counter, the original compare, back
    {
        uint8_t q[64];
        const uint32_t va = 0x10000000;
        size_t n = BuildReflectionProbe(q, va, 0xC0004000, kReflectionChoiceBack);
        printf("reflection probe %zu bytes\n", n);
        Check(n == 53 && q[0] == 0x50 && q[1] == 0x8B && q[2] == 0x85 && Rd32(q + 3) == 0xFFFFE678u && q[7] == 0xA3 && Rd32(q + 8) == 0xC0004000 &&
              Rd32(q + 14) == 0xFFFFEFD0u && Rd32(q + 19) == 0xC0004004 && Rd32(q + 25) == 0xFFFFC210u && Rd32(q + 30) == 0xC0004008 &&
              q[34] == 0xFF && q[35] == 0x05 && Rd32(q + 36) == 0xC000400C && q[40] == 0x58,
              "reflection probe", "push / three copies / inc / pop");
        Check(memcmp(q + 41, kSiteReflectionChoice.bytes, 7) == 0, "reflection probe", "the original compare");
        Check(q[48] == 0xE9 && Rel32To(q, va, 48, kReflectionChoiceBack), "reflection probe", "jmp back after the site");
        Check(kSiteReflectionChoice.va + kSiteReflectionChoice.len == kReflectionChoiceBack, "reflection probe", "back is right after the site");
    }
    // lock-on height: the site's three instructions with fadd [height] in between, then back
    {
        uint8_t q[32];
        const uint32_t va = 0x10000000;
        size_t n = BuildLockOnHeightStub(q, va, 0xC0003000, kLockOnHeightBack);
        printf("lock-on height stub %zu bytes\n", n);
        Check(n == 23 && memcmp(q, kSiteLockOnHeight.bytes, 4) == 0 && q[4] == 0xD8 && q[5] == 0x05 && Rd32(q + 6) == 0xC0003000 &&
              memcmp(q + 10, kSiteLockOnHeight.bytes + 4, 8) == 0 && q[18] == 0xE9 && Rel32To(q, va, 18, kLockOnHeightBack),
              "lock-on", "fld / fadd [height] / fsub / fstp / jmp back");
        Check(kSiteLockOnHeight.va + kSiteLockOnHeight.len == kLockOnHeightBack, "lock-on", "back is right after the site");
        Check(Rd32(kSiteLockOnDrop.bytes + 2) == 0x76F6F8, "lock-on", "the drop site loads 0.1");
    }
    // waggle QTE: travel * max(delta, 1)
    {
        uint8_t q[32];
        size_t n = BuildQteGaugeStub(q, 0x14AFFE0);
        Check(n == 17 && q[0] == 0xD9 && q[1] == 0x05 && Rd32(q + 2) == 0x14AFFE0 && q[6] == 0xD9 && q[7] == 0xE8 && q[8] == 0xDB && q[9] == 0xF1 &&
              q[10] == 0xDA && q[11] == 0xC1 && q[12] == 0xDD && q[13] == 0xD9 && q[14] == 0xDE && q[15] == 0xC9 && q[16] == 0xC3, "qte", "stub bytes");
        Check(Rd32(kSiteQteGauge.bytes + 2) == 0x14AFFE0, "qte", "the site multiplies by the frame delta");
    }
    // the marks of a motion: only the mask of the last test changes, 41h (below or equal) to 5 (below)
    {
        const SiteDef& s = kSiteMotionMark;
        int changed = 0;
        for (int i = 0; i < s.len; ++i) changed += s.bytes[i] != kMotionMarkOnce[i];
        Check(s.len == (int)sizeof(kMotionMarkOnce) && changed == 1 && s.bytes[2] == 0x41 && kMotionMarkOnce[2] == 0x05, s.name, "one byte, the mask");
        // `test ah,mask / jp past`: taken when an even number of the masked bits is set. ah after fcompp: below = 1, equal = 40h, above = 0
        auto takes = [](uint8_t ah, uint8_t mask) { return (__builtin_popcount((unsigned)(ah & mask)) & 1) != 0; };
        Check(takes(0x01, 0x41) && takes(0x40, 0x41) && !takes(0x00, 0x41), s.name, "the game's: below or equal");
        Check(takes(0x01, 0x05) && !takes(0x40, 0x05) && !takes(0x00, 0x05), s.name, "the mod's: below only");
    }
    {
        uint8_t m[64];
        const size_t n = BuildMotionEndStub(m, 0x10000, 0x20000);
        Check(n == 51 && m[34] == 0xE8 && Rel32To(m, 0x10000, 34, 0x20000) && m[50] == 0xC3, "motion end stub", "51 bytes, calls the worker");
        // the animator's end: a motion of `frames` frames, the frame shown from two seconds on
        auto rest = [](float step, float end, bool repeats, bool fixed, float* lo, float* hi, int* over) {
            float t = 0;
            *lo = 1e9f; *hi = -1e9f; *over = 0;
            for (int i = 0; i < 1000; ++i) {
                t += step;
                const float limit = fixed ? ufx::MotionEndLimit(true, repeats, t, end, step) : end;
                const bool done = limit <= t;
                if (done) t = repeats ? fmodf(t, end) : end - 1;
                if (i < 500) continue;
                *lo = fminf(*lo, t); *hi = fmaxf(*hi, t); *over += done;
            }
        };
        float lo, hi; int over;
        rest(0.3f, 6, false, false, &lo, &hi, &over);
        Check(hi - lo > 0.8f && over < 130, "motion end", "the game's: the pose rocks at 200 FPS");
        const float steps[] = {0.25f, 0.3f, 0.5f, 0.99f};
        for (float step : steps) {
            rest(step, 6, false, true, &lo, &hi, &over);
            Check(lo == 5 && hi == 5 && over == 500, "motion end", "the mod's: it stands still and is over in every frame, as at 60");
        }
        rest(0.3f, 6, true, true, &lo, &hi, &over);
        Check(hi > 5.5f && lo < 0.5f, "motion end", "a motion that repeats goes all the way round");
        Check(ufx::MotionEndLimit(true, false, 5.5f, 6, 1.f) == 6 && ufx::MotionEndLimit(true, false, 5.5f, 6, 2.f) == 6, "motion end", "60 FPS and below: the game's own");
        Check(ufx::MotionEndLimit(true, false, 5.f, 6, 0.3f) == 6 && ufx::MotionEndLimit(false, false, 5.5f, 6, 0.3f) == 6 && ufx::MotionEndLimit(true, false, 5.5f, 6, -0.3f) == 6, "motion end", "not over before its time, held, or backwards");
    }
    {
        // ten minutes at each rate: one swing in two seconds, 4.5 degrees to each side
        const int rates[] = {24, 30, 60, 144, 200};
        for (int fps : rates) {
            float a = ufx::kClockAngle, v = ufx::kClockSpeed, most = 0;
            int swings = 0;
            for (int i = 0; i < 600 * fps; ++i) {
                const float old = a;
                ufx::ClockSwing(a, v, 30.f / (float)fps);
                swings += old <= 0 && a > 0;
                most = fmaxf(most, fabsf(a));
            }
            Check(swings >= 299 && swings <= 301 && most > 4.3f && most < 4.52f, "clock", "300 swings in ten minutes at any frame rate");
        }
        float a = 0, v = 0;
        ufx::ClockSwing(a, v, 0.3f);
        Check(a > 2.5f && a < 2.7f, "clock", "one that stands is started");
        a = 1; v = 0.3f;
        ufx::ClockSwing(a, v, 0);
        Check(a == 1 && v == 0.3f, "clock", "no time, no movement");
        Check(ufx::ClockTurned(359, 1, ufx::kWildHour) && ufx::ClockTurned(10, 14.9f, ufx::kWildMinute) && !ufx::ClockTurned(10, 9.7f, ufx::kWildHour), "clock", "the wild hands are told from the others");
    }
    {
        uint8_t t[40];
        const size_t n = BuildTvStaticStub(t, 0x10000, 0x20000, kSiteTvStatic.bytes, kSiteTvStatic.va);
        Check(n == 24 && t[0] == 0x80 && t[1] == 0x3D && Rd32(t + 2) == 0x20000 && t[6] == 0 && t[7] == 0x75 && t[8] == 1 && t[9] == 0xC3, "TV static stub", "not yet: back to the caller");
        Check(memcmp(t + 10, kSiteTvStatic.bytes, 5) == 0 && 0x10000 + 19 + Rd32(t + 15) == kSiteTvStatic.va + 9 + Rd32(kSiteTvStatic.bytes + 5), "TV static stub", "the site's own code and call");
        Check(t[19] == 0xE9 && Rel32To(t, 0x10000, 19, kSiteTvStatic.va + 9), "TV static stub", "goes on behind the site");
        const int rates[] = {15, 24, 30, 60, 144, 200, 400};
        for (int fps : rates) {
            float left = 0;
            int times = 0;
            for (int i = 0; i < 60 * fps; ++i) times += ufx::TimeAgain(left, 60.f / (float)fps, ufx::kStaticEvery);
            const int want = 60 * (fps < 30 ? fps : 30);
            Check(times >= want - 5 && times <= want + 5, "TV static", "30 times a second, every frame below 30 FPS");
        }
        float left = 1;
        Check(!ufx::TimeAgain(left, 0, 2) && left == 1, "TV static", "no time, no change");
    }
    {
        // the picture of a TV: the written code itself, between `fild [arg]` and `fstp [result]`
        const uint8_t* c = kTvFirstPicture;
        Check(kSiteTvPicture.len == 6 && c[0] == 0xD9 && c[1] == 0xEE && c[2] == 0xDE && c[3] == 0xC9 && c[4] == 0x90 && c[5] == 0x90, "TV picture", "fldz / fmulp / nop / nop");
        for (int picture = 0; picture < 2; ++picture) {
            float place = 9;
            __asm__ volatile("fildl %1\n\t.byte 0xD9,0xEE,0xDE,0xC9,0x90,0x90\n\tfstps %0" : "=m"(place) : "m"(picture) : "st", "st(1)");
            Check(place == 0, "TV picture", "always the first");
        }
    }
    {
        // the steps of a height on the stage of the pause menu, York's 20 units included
        const float h = ufx::kMenuStageHeight;
        Check(nextafterf(h - 20, 0) - (h - 20) < 0.001f && nextafterf(-100000.f, 0) + 100000.f > 0.007f, "menu stage", "eight times finer than the game's");
        Check(h + 50 < -10000.f, "menu stage", "stays under the height of things that fell out of the world");
        Check(kSiteMenuStage.len == 6 && kSiteMenuStage.bytes[0] == 0xD9 && kSiteMenuStage.bytes[1] == 0x05 && Rd32(kSiteMenuStage.bytes + 2) == 0x7771E8, "menu stage", "the site loads a float from memory");
    }
    // the flies: the site's own instruction, then x the frame delta
    for (const SiteDef& s : kSiteSuitFlies) {
        uint8_t f[16];
        const size_t n = BuildThenTimesDelta(f, s.bytes, 0x14AFFE0);
        Check(s.len == 6 && s.bytes[1] == 0x05 && (s.bytes[0] == 0xDD || s.bytes[0] == 0xDC), s.name, "one x87 instruction with a double");
        Check(n == 13 && memcmp(f, s.bytes, 6) == 0 && f[6] == 0xD8 && f[7] == 0x0D && Rd32(f + 8) == 0x14AFFE0 && f[12] == 0xC3, s.name, "stub bytes");
    }
    // a dart's flight: two whole `fadd qword [pi/10]` taken out, and 48 bytes in a row that ended with fstp [esp+20h] exchanged for
    // loads of the velocity into the same four places
    {
        for (int i = 0; i < 2; ++i) {
            const SiteDef& s = kSiteDartSpin[i];
            Check(s.len == 6 && s.bytes[0] == 0xDC && s.bytes[1] == 0x05 && Rd32(s.bytes + 2) == Rd32(kSiteDartSpin[0].bytes + 2), s.name, "fadd qword [step]");
        }
        uint8_t was[48], now[48];
        for (int i = 0; i < 3; ++i) {
            const SiteDef& s = kSiteDartSpin[2 + i];
            Check(s.len == 16 && s.va == kSiteDartSpin[2].va + 16u * (uint32_t)i, s.name, "in a row");
            memcpy(was + 16 * i, s.bytes, 16);
            memcpy(now + 16 * i, kDartStraight[2 + i], 16);
        }
        for (int i = 0; i < 4; ++i)  // fld [esp+44h+4i] / fsub [esp+34h+4i] / fstp [esp+14h+4i]
            Check(was[12 * i + 3] == 0x44 + 4 * i && was[12 * i + 7] == 0x34 + 4 * i && was[12 * i + 11] == 0x14 + 4 * i, "dart pitch", "the tip's way");
        const auto load = [&](int at, uint8_t op, uint32_t field) { return now[at] == op && now[at + 1] == 0x86 && Rd32(now + at + 2) == field; };
        const auto store = [&](int at, uint8_t to) { return now[at] == 0xD9 && now[at + 1] == 0x5C && now[at + 2] == 0x24 && now[at + 3] == to; };
        Check(load(0, 0xD9, 0x464) && store(6, 0x14) && load(10, 0xD9, 0x46C) && store(16, 0x1C) && load(20, 0xD9, 0x468) && load(26, 0xD8, 0x484) &&
              store(32, 0x18) && now[36] == 0xD9 && now[37] == 0xEE && store(38, 0x20), "dart pitch", "the velocity");
        for (int i = 42; i < 48; ++i) Check(now[i] == 0x90, "dart pitch", "nop");
    }
    // mouse scale: the original fmul, then ours
    {
        uint8_t ms[16];
        size_t nms = BuildMouseScaleStub(ms, kMouseDxVa, 0xC0002000);
        Check(nms == 13 && ms[0] == 0xD8 && ms[1] == 0x0D && Rd32(ms + 2) == kMouseDxVa && ms[6] == 0xD8 && ms[7] == 0x0D &&
              Rd32(ms + 8) == 0xC0002000 && ms[12] == 0xC3, "mouse", "fmul [dx] / fmul [scale] / ret");
        Check(Rd32(kSiteMouseX.bytes + 2) == kMouseDxVa && Rd32(kSiteMouseY.bytes + 2) == kMouseDyVa, "mouse", "the sites multiply by dx and dy");
    }
    // game files from mods: the loader branch after the CAddon lookup
    {
        uint8_t gf[64];
        const uint32_t gfVa = 0xC0000300, gfWorker = 0xC0001300;
        size_t ngf = BuildGameFileHook(gf, gfVa, gfWorker, kSiteGameFileAddon.va, kSiteGameFileArchive.va, kSiteGameFileHave.va);
        printf("game file hook %zu bytes\n", ngf);
        Check(ngf == 53, "game files", "size 53 (the module allocates 64)");
        Check(gf[0] == 0x60 && gf[26] == 0x61, "game files", "pushad / popad");
        Check(gf[1] == 0x8D && gf[2] == 0x45 && gf[3] == 0xEC && gf[4] == 0x50, "game files", "push &size [ebp-14h]");
        Check(gf[5] == 0xFF && gf[7] == 0xC8 && gf[8] == 0xFF && gf[10] == 0x08 && gf[11] == 0xFF && gf[13] == 0xC0, "game files", "push final id, requested id, CAddon path");
        Check(Rel32To(gf, gfVa, 14, gfWorker), "game files", "call worker");
        Check(gf[19] == 0x83 && gf[21] == 0x10 && gf[22] == 0x89 && gf[25] == 0x1C, "game files", "add esp,10h / eax into the pushad frame");
        Check(gf[27] == 0x83 && gf[28] == 0x7D && gf[29] == 0xC0 && gf[30] == 0x00, "game files", "cmp [ebp-40h],0 as the original");
        Check(Rel32To(gf, gfVa, 31, kSiteGameFileAddon.va), "game files", "jne to the CAddon read");
        Check(gf[37] == 0x85 && gf[38] == 0xC0 && Rel32To(gf, gfVa, 39, kSiteGameFileArchive.va), "game files", "test eax / jz to the archive branch");
        Check(gf[45] == 0x89 && gf[46] == 0x45 && gf[47] == 0xE4, "game files", "data into [ebp-1Ch]");
        Check(Rel32To(gf, gfVa, 48, kSiteGameFileHave.va), "game files", "jmp to the common check");
        // the original: je goes to the archive branch, the next instruction is the CAddon read, which stores at [ebp-1Ch] and jumps to the check
        Check(kSiteGameFileBranch.va + 6 + (int8_t)kSiteGameFileBranch.bytes[5] == kSiteGameFileArchive.va, "game files", "original je target");
        Check(kSiteGameFileBranch.va + 6 == kSiteGameFileAddon.va, "game files", "CAddon read follows the branch");
        Check(kSiteGameFileStore.va + 8 + Rd32(kSiteGameFileStore.bytes + 4) == kSiteGameFileHave.va, "game files", "the CAddon read goes to the common check");
    }

    // ZeroFrameMenus: the side missions list and the map mission view wait at alpha 0 while their speed is positive
    {
        uint8_t zl[32], zm[32];
        const uint32_t zlVa = 0xC0000600, zmVa = 0xC0000700;
        const size_t nzl = BuildSideListHold(zl, zlVa, kSideListSpeedOffset, kSideListCallFn, kSiteSideListResume.va, kSiteMapPageExit.va);
        const size_t nzm = BuildMissionViewHold(zm, zmVa, kMapPanelSpeedOffset, kSiteMissionViewClosed.va, kSiteMapPageExit.va);
        printf("zero-frame menu stubs %zu %zu bytes (at %08X, %08X)\n", nzl, nzm, zlVa, zmVa);
        Save(argc, argv, 20, zl, nzl);
        Save(argc, argv, 21, zm, nzm);
        Check(nzl == 28, "side list hold", "size 28 (the module allocates 32)");
        Check(memcmp(zl, kSiteSideListClose.bytes, 4) == 0, "side list hold", "the two replaced fstp st0 first");
        Check(zl[4] == 0x83 && zl[5] == 0xBE && Rd32(zl + 6) == 0x9524 && zl[10] == 0x00, "side list hold", "cmp dword [esi+9524h],0");
        Check(zl[11] == 0x7F && Rel8To(zl, 11, 23), "side list hold", "jg wait");
        Check(Rel32To(zl, zlVa, 13, kSideListCallFn), "side list hold", "call 00405360");
        Check(Rel32To(kSiteSideListClose.bytes, kSiteSideListClose.va, 4, kSideListCallFn), "side list hold", "the replaced call went to 00405360");
        Check(Rel32To(zl, zlVa, 18, kSiteSideListResume.va), "side list hold", "jmp to the instruction after the replaced call");
        Check(kSiteSideListResume.va == kSiteSideListClose.va + kSiteSideListClose.len, "side list hold", "resume right behind the site");
        Check(Rel32To(zl, zlVa, 23, kSiteMapPageExit.va), "side list hold", "wait: jmp to the common exit");
        Check(nzm == 21, "mission view hold", "size 21 (the module allocates 32)");
        Check(zm[0] == 0x83 && zm[1] == 0xBE && Rd32(zm + 2) == 0x951C && zm[6] == 0x00, "mission view hold", "cmp dword [esi+951Ch],0");
        Check(zm[7] == 0x7F && Rel8To(zm, 7, 14), "mission view hold", "jg wait");
        Check(Rel32To(zm, zmVa, 9, kSiteMissionViewClosed.va), "mission view hold", "jmp to the game's closed branch");
        Check(Rel32To(kSiteMissionViewClose.bytes, kSiteMissionViewClose.va, 0, kSiteMissionViewClosed.va) && kSiteMissionViewClose.bytes[1] == 0x8B,
              "mission view hold", "the patched jnp went to 00658B38");
        Check(zm[14] == 0xDD && zm[15] == 0xD8, "mission view hold", "wait: fstp st0");
        Check(Rel32To(zm, zmVa, 16, kSiteMapPageExit.va), "mission view hold", "wait: jmp to the common exit");
        // the speed the game's branch stores at 00658B38 is the one the stub tests
        Check(Rd32(kSiteMissionViewClosed.bytes + 5) == kMapPanelSpeedOffset, "mission view hold", "00658B38 stores [esi+951Ch]");
        // the fade holds: the two bytes replaced by NOPs are the fmul between the speed load and the compare with 0.0
        Check(memcmp(kSiteToolboxHoldAround.bytes + 7, kSiteToolboxHold.bytes, 2) == 0 && kSiteToolboxHoldAround.va + 7 == kSiteToolboxHold.va,
              "toolbox hold", "fmul st,st(1) inside the checked run");
        Check(memcmp(kSiteMenuHoldAround.bytes + 7, kSiteMenuHold.bytes, 2) == 0 && kSiteMenuHoldAround.va + 7 == kSiteMenuHold.va,
              "pause menu hold", "fmul st,st(1) inside the checked run");
    }

    printf("%s\n", g_failures ? "STUB CHECKS FAILED" : "all stub checks passed");
    return g_failures ? 1 : 0;
}
