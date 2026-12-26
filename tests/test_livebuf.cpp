// The buffer table of the live graphics settings (src/livebuf.h).
#include <stdio.h>
#include <string.h>
#include "livebuf.h"
using namespace ufx::livebuf;

static int g_all = 0, g_bad = 0;
static void Check(bool ok, const char* what) {
    ++g_all;
    if (!ok) { ++g_bad; printf("FAILED: %s\n", what); }
}
static Size At(int offset, const Wanted& k, int where) {
    for (const Role& r : kRole)
        if (r.offset == offset && r.where == where) return SizeOf(r, k);
    return {-1, -1};
}

int main() {
    // The PC game as it is: the sizes of its own start-up code and of a recorded list of its CreateTexture calls.
    const Wanted pc = {1280, 720, 1280, 720, 100, false};
    Check(Same(At(0x60A8, pc, kInScene), {1280, 720}), "scene");
    Check(Same(At(0x6228, pc, kInScene), {640, 360}), "half");
    Check(Same(At(0x62C8, pc, kInScene), {320, 180}), "quarter");
    Check(Same(At(0x6208, pc, kInScene), {1280, 720}), "final depth");
    Check(Same(At(0x6308, pc, kInScene), {512, 512}) && Same(At(0x6388, pc, kInScene), {1024, 1024}), "shadows");
    Check(Same(At(0x114, pc, kInPost), {896, 504}) && Same(At(0x134, pc, kInPost), {448, 252}), "stores");
    Check(Same(At(0x1C4, pc, kPostPointer), {448, 252}) && Same(At(0x1D0, pc, kPostPointer), {224, 126}), "0.35 of the scene");
    const Size pyramid[8] = {{256, 128}, {128, 64}, {64, 32}, {32, 16}, {16, 8}, {8, 4}, {4, 2}, {2, 1}};
    for (int i = 0; i < 8; ++i) Check(Same(At(0x1D8 + i * 4, pc, kPostPointer), pyramid[i]), "pyramid");

    const Wanted big = {3840, 2160, 1920, 1080, 200, true};
    Check(Same(At(0x6208, big, kInScene), {3840, 2160}), "the final depth covers the scene");
    Check(Same(At(0x62E8, big, kInScene), {1024, 1024}) && Same(At(0x6348, big, kInScene), {2048, 2048}), "shadows twice");
    Check(Same(At(0x114, big, kInPost), {2688, 1512}), "stores grow");
    const Wanted small = {1280, 720, 1920, 1080, 100, false};
    Check(Same(At(0x6208, small, kInScene), {1920, 1080}), "the final depth covers the output");

    // No role twice, nothing empty at any size the menu offers, and the table knows its own sizes again but not another's.
    for (int i = 0; i < kRoles; ++i)
        for (int j = 0; j < i; ++j) Check(kRole[i].where != kRole[j].where || kRole[i].offset != kRole[j].offset, "one role twice");
    static const int outs[5] = {1280, 1366, 1920, 2560, 3840};
    for (int out : outs)
        for (int percent = 100; percent <= 400; percent += 25)
            for (int shadow = 100; shadow <= 400; shadow += 100) {
                const int outH = out * 9 / 16;
                if (out * percent / 100 > 7680) continue;
                const Wanted k = {out * percent / 100, outH * percent / 100, out, outH, shadow, percent > 200};
                Wanted other = k;
                other.sceneW += 320;
                other.sceneH += 180;
                other.shadowPercent += 100;
                for (const Role& r : kRole) {
                    const Size s = SizeOf(r, k);
                    Check(s.w > 0 && s.h > 0 && s.w <= 7680 && s.h <= 7680, "size in range");
                    Check(Fits(r, s, k), "fits itself");
                    if (r.rule <= kQuarter || IsShadow(r) || r.rule == kPost35) Check(!Fits(r, s, other), "another size is noticed");
                    if (r.rule == kFinalDepth) Check(s.w >= k.sceneW && s.w >= k.finalW && s.h >= k.sceneH && s.h >= k.finalH, "depth covers both");
                }
            }

    Settle s;
    memset(&s, 0, sizeof s);
    Check(!s.Ready(5, 1000, 300) && !s.Ready(5, 1299, 300) && s.Ready(5, 1300, 300), "after a moment");
    Check(!s.Ready(6, 1301, 300) && !s.Ready(7, 1500, 300) && !s.Ready(7, 1799, 300) && s.Ready(7, 1800, 300), "from the last change");
    Check(!s.Ready(8, 0xFFFFFFF0u, 300) && s.Ready(8, 400, 300), "over the clock's end");
    printf("livebuf: %d of %d checks failed\n", g_bad, g_all);
    return g_bad ? 1 : 0;
}
