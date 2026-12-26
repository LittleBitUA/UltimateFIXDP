// Another player's darts and the lamps of his board (src/netgames.h): what comes over the connection is narrowed.
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include "../src/netgames.h"
using namespace ufx::net;
static int g_bad = 0, g_all = 0;
#define CHECK(c) do { ++g_all; if (!(c)) { ++g_bad; std::printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)

int main() {
    const float his[3] = {1000.f, 10.f, -2000.f};
    {   // a dart there and back
        for (int i = 0; i < 64; ++i) {
            const DartAt d = {{1010.f + (float)i, 25.f, -1990.f}, -3.1f + 0.0984f * (float)i, 0.6f - 0.02f * (float)i};
            DartAt b = {};
            CHECK(DartFrom(DartMsg(d), his, &b));
            CHECK(b.pos[0] == d.pos[0] && b.pos[1] == d.pos[1] && b.pos[2] == d.pos[2]);
            CHECK(std::fabs(std::remainder(b.yaw - d.yaw, 6.28318531f)) < 0.0125f && std::fabs(b.pitch - d.pitch) < 0.0125f);
        }
        DartAt odd = {{1000.f, 10.f, -2000.f}, NAN, INFINITY}, b = {};
        CHECK(DartFrom(DartMsg(odd), his, &b) && b.yaw == 0.f && b.pitch == 0.f);
    }
    {   // what is no place, or too far from who threw it
        DartAt b;
        for (int i = 0; i < 3; ++i)
            for (float v : {NAN, INFINITY, -INFINITY, 1.0e30f, 5000.f}) {
                DartAt d = {{his[0], his[1], his[2]}, 0.f, 0.f};
                d.pos[i] = v;
                CHECK(!DartFrom(DartMsg(d), his, &b));
            }
        StoryMsg m = DartMsg({{his[0], his[1], his[2]}, 0.f, 0.f});
        CHECK(DartFrom(m, his, &b));
        m.kind = kStBoard;
        CHECK(!DartFrom(m, his, &b));
        const float nowhere[3] = {NAN, 0.f, 0.f};
        CHECK(!DartFrom(DartMsg({{0.f, 0.f, 0.f}, 0.f, 0.f}), nowhere, &b));
    }
    {   // the board: every number that can come
        const uint32_t zone[3] = {3, 1, 40}, other[3] = {3, 1, 41};
        int taken = 0;
        for (uint32_t a = 0; a < 65536; ++a) {
            StoryMsg m = BoardMsg(1, 0, zone);
            m.a = (uint16_t)a;
            uint32_t state = 99, part = 99999;
            if (!BoardFrom(m, zone, &state, &part)) continue;
            ++taken;
            CHECK(state >= 1 && state <= 9 && (part == 0 || part == 3 || part == 4 || (part >= 9 && part <= 92)) && (state == 3 || part == 0));
        }
        CHECK(taken == 9 * 87);
        uint32_t state = 0, part = 0;
        CHECK(BoardFrom(BoardMsg(3, 57, zone), zone, &state, &part) && state == 3 && part == 57);
        CHECK(!BoardFrom(BoardMsg(3, 57, zone), other, &state, &part) && !BoardFrom(DartMsg({{0, 0, 0}, 0, 0}), zone, &state, &part));
    }
    {   // when it is told
        BoardWatch w = {};
        CHECK(w.Look(4, 12, 0) && !w.Look(4, 13, 0) && !w.Look(4, 13, 0));  // (the part means nothing outside state 3)
        CHECK(w.Look(3, 20, 0) && !w.Look(3, 20, 1) && !w.Look(3, 20, 2) && w.Look(3, 20, 1) && w.Look(3, 21, 1));
        CHECK(w.Look(7, 21, 1) && !w.Look(7, 21, 2) && !w.Look(7, 21, 1) && w.Look(1, 0, 0));
    }
    std::printf("test_netgames: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
