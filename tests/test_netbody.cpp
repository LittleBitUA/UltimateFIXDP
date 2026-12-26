// The players' bodies (src/netbody.h).
#include <math.h>
#include <stdio.h>
#include "netbody.h"
using ufx::net::BarredWay;
using ufx::net::BodyStop;
using ufx::net::StepAside;

static int g_all = 0, g_bad = 0;
static void Check(bool ok, const char* what) {
    ++g_all;
    if (!ok) { ++g_bad; printf("FAILED: %s\n", what); }
}
static float Off(const float a[3], const float b[3]) { return hypotf(a[0] - b[0], a[2] - b[2]); }

int main() {
    const float base[3] = {7417.f, 225.f, 714.f};
    static const int rates[3] = {30, 60, 180};
    for (int fps : rates) {
        for (int k = 0; k < 24; ++k) {  // from every side, a little past the middle: never nearer than the room, and he gets round
            const float a = k * 0.2618f, aside = 2.f + (k % 3);
            BodyStop s;
            float at[3] = {base[0] + 30.f * cosf(a) - aside * sinf(a), 225.f, base[2] + 30.f * sinf(a) + aside * cosf(a)};
            float least = 100.f;
            for (int i = 0; i < 2 * fps; ++i) {
                float to[3] = {at[0] - cosf(a) * 29.f / fps, 225.f, at[2] - sinf(a) * 29.f / fps};
                s.Step(at, to, &base, 1, 1000 / fps);
                least = fminf(least, Off(to, base));
                Check(Off(at, to) < 4.f * 29.f / fps + 0.1f, "no leap along the edge");
                for (int j = 0; j < 3; ++j) at[j] = to[j];
            }
            Check(least > BodyStop::kRoom - 0.05f, "never inside");
            Check((at[0] - base[0]) * cosf(a) + (at[2] - base[2]) * sinf(a) < 0.f, "round the other one");
        }
        {  // straight at him: held, then let through after the time of pressing, and solid again afterwards
            BodyStop s;
            float at[3] = {base[0] - 10.f, 225.f, base[2]};
            int held = 0;
            for (int i = 0; i < 4 * fps; ++i) {
                float to[3] = {at[0] + 29.f / fps, 225.f, base[2]};
                if (s.Step(at, to, &base, 1, 1000 / fps)) ++held;
                for (int j = 0; j < 3; ++j) at[j] = to[j];
            }
            const float ms = held * 1000.f / fps;
            Check(ms > 1400.f && ms < 1800.f, "pressing takes a second and a half");
            Check(at[0] > base[0] + BodyStop::kRoom && !s.through, "through, and solid again");
        }
    }
    {  // he stands and the other one walks through him: he is never moved
        BodyStop s;
        bool moved = false;
        for (int i = 0; i < 200; ++i) {
            const float other[1][3] = {{base[0] - 10.f + i * 0.1f, 225.f, base[2] + 0.3f}};
            float to[3] = {base[0], base[1], base[2]};
            moved = moved || s.Step(base, to, other, 1, 16) || to[0] != base[0] || to[2] != base[2];
        }
        Check(!moved, "a standing York is not pushed");
    }
    {  // inside: out in any direction, not deeper
        BodyStop s;
        const float from[3] = {base[0] + 3.f, 225.f, base[2]};
        float out[3] = {base[0] + 4.f, 225.f, base[2]}, in[3] = {base[0] + 2.f, 225.f, base[2]};
        Check(!s.Step(from, out, &base, 1, 16) && out[0] == base[0] + 4.f, "out of the other one freely");
        Check(s.Step(from, in, &base, 1, 16) && fabsf(in[0] - from[0]) < 0.02f, "not deeper");
    }
    {  // another floor, a teleport, nobody, nonsense
        BodyStop s;
        const float from[3] = {base[0] + 8.f, 245.f, base[2]};
        float to[3] = {base[0] + 5.f, 245.f, base[2]};
        Check(!s.Step(from, to, &base, 1, 16), "another floor");
        const float far1[3] = {base[0] + 50.f, 225.f, base[2]};
        float on[3] = {base[0], 225.f, base[2]};
        Check(!s.Step(far1, on, &base, 1, 16) && on[0] == base[0], "a teleport is left alone");
        const float near1[3] = {base[0] + 8.f, 225.f, base[2]};
        float step[3] = {base[0] + 5.f, 225.f, base[2]};
        Check(!s.Step(near1, step, &base, 0, 16), "nobody there");
        const float nan1[1][3] = {{NAN, 225.f, base[2]}};
        Check(!s.Step(near1, step, nan1, 1, 16) && step[0] == base[0] + 5.f, "a place that is no number");
    }
    {  // between two who stand side by side: he does not squeeze through, and is not thrown about
        BodyStop s;
        const float two[2][3] = {{base[0], 225.f, base[2] - 5.f}, {base[0], 225.f, base[2] + 5.f}};
        float at[3] = {base[0] - 12.f, 225.f, base[2]};
        for (int i = 0; i < 60; ++i) {
            float to[3] = {at[0] + 0.48f, 225.f, base[2]};
            s.Step(at, to, two, 2, 16);
            Check(Off(to, two[0]) > 6.9f && Off(to, two[1]) > 6.9f && Off(at, to) < 0.6f, "two side by side");
            for (int j = 0; j < 3; ++j) at[j] = to[j];
        }
    }
    for (int ms = 4; ms <= 40; ms += 12) {  // two in one another part, at any frame rate, and then stay as they are
        StepAside a;
        float me[3] = {base[0], 225.f, base[2]}, add[2];
        uint32_t now = 1000;
        for (int i = 0; i < 1000 / ms; ++i, now += (uint32_t)ms)
            if (a.Step(me, base, 0.6f, 0.8f, now, (uint32_t)ms, add)) {
                Check(fabsf(add[0]) + fabsf(add[1]) < 0.0245f * 1.5f * (float)ms, "a walk, no jump");
                me[0] += add[0], me[2] += add[1];
            }
        Check(Off(me, base) >= StepAside::kOut && Off(me, base) < StepAside::kOut + 1.5f, "they have parted");
        Check(!a.Step(me, base, 0.6f, 0.8f, now, (uint32_t)ms, add), "and he stands");
    }
    {  // a wall on that side: he gets out by the other
        StepAside a;
        float me[3] = {base[0], 225.f, base[2]}, add[2];
        uint32_t now = 1000;
        for (int i = 0; i < 400; ++i, now += 16)
            if (a.Step(me, base, 0.f, 1.f, now, 16, add)) {
                me[0] += add[0], me[2] += add[1];
                if (me[0] > base[0] + 2.f) me[0] = base[0] + 2.f;
            }
        Check(Off(me, base) >= StepAside::kOut, "round the wall");
    }
    {
        StepAside a;
        float add[2];
        const float over[3] = {base[0], 245.f, base[2]}, by[3] = {base[0] + 6.f, 225.f, base[2]}, bad[3] = {NAN, 225.f, base[2]};
        Check(!a.Step(over, base, 0, 1, 1000, 16, add), "another floor");
        Check(!a.Step(by, base, 0, 1, 1000, 16, add), "side by side is well");
        Check(!a.Step(bad, base, 0, 1, 1000, 16, add), "no number");
    }
    {  // the barred way
        BarredWay w;
        const float bar[3] = {0, 0, 0}, me[3] = {10, 0, 3}, in[3] = {-60, 0, 10}, out[3] = {40, 0, 0}, away[3] = {40, 0, 3}, far1[3] = {-900, 0, 0};
        Check(BarredWay::Behind(me, bar, in), "he is behind it");
        Check(!BarredWay::Behind(me, bar, out), "both are before it");
        Check(!BarredWay::Behind(away, bar, in), "not close to it");
        Check(!BarredWay::Behind(me, bar, far1), "somewhere else");
        Check(!w.Look(true, 0) && !w.Look(true, 1400) && w.Look(true, 1600), "after a while");
        Check(!w.Look(false, 1700) && !w.Look(true, 1800), "from the beginning");
    }
    printf("netbody: %d of %d checks failed\n", g_bad, g_all);
    return g_bad ? 1 : 0;
}
