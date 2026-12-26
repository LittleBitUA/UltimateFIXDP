// The alpha of a DXT5 picture made opaque, its colour untouched (src/dxtsolid.h).
#include <cstdio>
#include <cstring>
#include <vector>
#include "../src/dxtsolid.h"
using namespace ufx;
static int g_n, g_bad;
#define CHECK(x) do { ++g_n; if (!(x)) { ++g_bad; std::printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)

static int Alpha(const uint8_t* b, int px) {   // the rule of the format
    int a[8] = {b[0], b[1]};
    if (a[0] > a[1]) for (int i = 1; i < 7; ++i) a[i + 1] = ((7 - i) * a[0] + i * a[1]) / 7;
    else { for (int i = 1; i < 5; ++i) a[i + 1] = ((5 - i) * a[0] + i * a[1]) / 5; a[6] = 0; a[7] = 255; }
    uint64_t bits = 0;
    for (int i = 0; i < 6; ++i) bits |= (uint64_t)b[2 + i] << (8 * i);
    return a[bits >> (3 * px) & 7];
}

int main() {
    std::vector<uint32_t> store(kBridgeDeckSize / 4);
    uint8_t* d = (uint8_t*)store.data();
    for (uint32_t i = 0; i < kBridgeDeckSize; ++i) d[i] = (uint8_t)(i * 37 + (i >> 8));
    store[0] = 0x20534444u; store[3] = 256; store[4] = 512; store[21] = 0x35545844u;
    std::vector<uint32_t> was = store;
    const uint8_t* w = (const uint8_t*)was.data();
    CHECK(!DxtSolid(d, kBridgeDeckSize, 256, 512) && !DxtSolid(d, kBridgeDeckSize - 4, 512, 256) && !DxtSolid(d, 128, 512, 256) && !DxtSolid(nullptr, kBridgeDeckSize, 512, 256));
    store[21] = 0x31545844u;   // DXT1 has no such alpha
    CHECK(!DxtSolid(d, kBridgeDeckSize, 512, 256));
    store[21] = 0x35545844u;
    CHECK(store == was);
    CHECK(DxtSolid(d, kBridgeDeckSize, 512, 256));
    CHECK(!std::memcmp(d, w, 128));
    int see = 0, colour = 0;
    for (uint32_t at = 128; at < kBridgeDeckSize; at += 16) {
        for (int p = 0; p < 16; ++p) see += Alpha(d + at, p) != 255;
        colour += std::memcmp(d + at + 8, w + at + 8, 8) != 0;
    }
    CHECK(see == 0);
    CHECK(colour == 0);
    std::printf("dxtsolid: %d of %d checks failed\n", g_bad, g_n);
    return g_bad ? 1 : 0;
}
