// Host test of the alpha-weighted mipmaps in src/mipgen.h (issue #33): c++ -std=c++17 -O2 -I src tests/mipgen_alpha_test.cpp -o /tmp/t && /tmp/t
// A cut-out picture (dark strands over a light blue transparent key) must not get the key colour into its smaller levels.
#include "mipgen.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
using namespace ufx::mip;
static void* A(u32 n) { return malloc(n); }
static void R(void* p) { free(p); }
// a 64x64 picture: thin dark strands (alpha 255) every third column over a light blue transparent key
static int Run(int kind) {
    const u32 w = 64, h = 64;
    std::vector<u8> px(w * h * 4);
    for (u32 y = 0; y < h; ++y) for (u32 x = 0; x < w; ++x) {
        u8* p = &px[(y * w + x) * 4];
        const bool strand = x % 3 == 0;
        // DDS A8R8G8B8 byte order: B G R A
        if (strand) { p[0] = 20; p[1] = 30; p[2] = 40; p[3] = 255; } else { p[0] = 255; p[1] = 170; p[2] = 90; p[3] = 0; }
    }
    std::vector<u8> dds(128 + (kind == kRgb32 ? w * h * 4 : w * h));
    u32* hd = (u32*)dds.data();
    hd[0] = 0x20534444; hd[1] = 124; hd[2] = 0x1007; hd[3] = h; hd[4] = w; hd[19] = 32;
    if (kind == kRgb32) { hd[20] = 0x41; hd[22] = 32; memcpy(&dds[128], px.data(), px.size()); }
    else {
        hd[20] = 4; hd[21] = 0x35545844;
        u8* blk = &dds[128];
        for (u32 by = 0; by < h / 4; ++by) for (u32 bx = 0; bx < w / 4; ++bx, blk += 16) {
            u8 b[16][4];
            for (int i = 0; i < 16; ++i) memcpy(b[i], &px[((by * 4 + (i >> 2)) * w + bx * 4 + (i & 3)) * 4], 4);
            EncodeAlpha5(b, blk); EncodeColor(b, false, blk + 8);
        }
    }
    u32 size = 0;
    u8* out = BuildChain(dds.data(), (u32)dds.size(), &size, A, R);
    if (!out) { printf("kind %d: no chain\n", kind); return 1; }
    int bad = 0; u32 off = 128 + LevelBytes(kind, w, h);
    for (u32 lw = w / 2, lh = h / 2, lvl = 1; lw >= 4; lw /= 2, lh /= 2, ++lvl) {
        int worst = 0, visible = 0;
        const u8* lv = out + off;
        for (u32 by = 0; by < lh / 4; ++by) for (u32 bx = 0; bx < lw / 4; ++bx) {
            u8 b[16][4];
            if (kind == kRgb32) { for (int i = 0; i < 16; ++i) memcpy(b[i], lv + ((by * 4 + (i >> 2)) * lw + bx * 4 + (i & 3)) * 4, 4); }
            else { const u8* blk = lv + (by * (lw / 4) + bx) * 16; DecodeColor(blk + 8, false, b); DecodeAlpha5(blk, b); }
            for (int i = 0; i < 16; ++i) { if (b[i][3] > 8) ++visible; if (b[i][0] > worst) worst = b[i][0]; }
        }
        printf("kind %d level %u (%ux%u): visible %d, largest blue byte %d\n", kind, lvl, lw, lh, visible, worst);
        if (worst > 60) bad = 1;  // strands are 20; the key is 255
        off += LevelBytes(kind, lw, lh);
    }
    free(out);
    return bad;
}
int main() { int r = Run(kRgb32) | Run(kDxt5); printf(r ? "FAILED\n" : "ok\n"); return r; }
