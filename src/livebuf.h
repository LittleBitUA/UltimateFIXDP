// The sizes of the game's drawing buffers, as its own start-up code makes them (FUN_006D1610 the scene, FUN_006E8930 the
// post-processing), for any scene size. Used to make them again while the game runs (modules/live_buffers.cpp); no Windows and
// no game here, so the table is tested on the build machine (tests/test_livebuf.cpp).
#pragma once
#include <stdint.h>

namespace ufx {
namespace livebuf {

enum Where : uint8_t { kInScene, kInPost, kPostPointer };  // the 20h-byte target object lies in the scene / the post object, or a pointer to it does
enum Rule : uint8_t { kFull, kHalf, kQuarter, kFinalDepth, kShadowSmall, kShadowBig, kStoreBig, kStoreSmall, kPost35, kPost35Half, kPyramid };

struct Role {
    uint8_t where;
    uint16_t offset;
    uint8_t usage, format;  // the indexes FUN_006B5AD0 takes: usage 1 render target, 2 depth; format 0 A8R8G8B8, 1 D24S8, 2 A16B16G16R16F, 3 D16
    uint8_t rule;
};

constexpr int kRoles = 34;
constexpr Role kRole[kRoles] = {
    {kInScene, 0x60A8, 1, 2, kFull}, {kInScene, 0x60C8, 1, 0, kFull}, {kInScene, 0x60E8, 1, 0, kFull}, {kInScene, 0x61E8, 2, 1, kFull},
    {kInScene, 0x5F44, 1, 0, kFull}, {kInScene, 0x5F64, 1, 0, kFull},
    {kInScene, 0x6228, 1, 0, kHalf}, {kInScene, 0x6248, 1, 0, kHalf}, {kInScene, 0x6268, 2, 1, kHalf},
    {kInScene, 0x6288, 1, 0, kQuarter}, {kInScene, 0x62A8, 1, 0, kQuarter}, {kInScene, 0x62C8, 2, 1, kQuarter},
    {kInScene, 0x6208, 2, 1, kFinalDepth},
    {kInScene, 0x62E8, 1, 0, kShadowSmall}, {kInScene, 0x6308, 2, 3, kShadowSmall}, {kInScene, 0x6328, 1, 0, kShadowBig},
    {kInScene, 0x6348, 2, 3, kShadowBig}, {kInScene, 0x6368, 2, 3, kShadowBig}, {kInScene, 0x6388, 2, 3, kShadowBig},
    {kInPost, 0x114, 1, 0, kStoreBig}, {kInPost, 0x134, 1, 0, kStoreSmall},
    {kPostPointer, 0x1C4, 1, 2, kPost35}, {kPostPointer, 0x1C8, 1, 2, kPost35}, {kPostPointer, 0x1CC, 1, 2, kPost35},
    {kPostPointer, 0x1D0, 1, 0, kPost35Half}, {kPostPointer, 0x1D4, 1, 0, kPost35Half},
    {kPostPointer, 0x1D8, 1, 2, kPyramid}, {kPostPointer, 0x1DC, 1, 2, kPyramid}, {kPostPointer, 0x1E0, 1, 2, kPyramid}, {kPostPointer, 0x1E4, 1, 2, kPyramid},
    {kPostPointer, 0x1E8, 1, 2, kPyramid}, {kPostPointer, 0x1EC, 1, 2, kPyramid}, {kPostPointer, 0x1F0, 1, 2, kPyramid}, {kPostPointer, 0x1F4, 1, 2, kPyramid},
};

struct Size {
    int w, h;
};
inline bool Same(const Size& a, const Size& b) { return a.w == b.w && a.h == b.h; }

struct Wanted {
    int sceneW, sceneH;    // the 3D scene
    int finalW, finalH;    // the back buffer
    int shadowPercent;     // 100 = 512 and 1024
    bool bigStores;        // the blur and bloom stores grow with the scene
};

inline bool IsShadow(const Role& r) { return r.rule == kShadowSmall || r.rule == kShadowBig; }
inline bool IsShadowDepth(const Role& r) { return IsShadow(r) && r.usage == 2; }

// The game multiplies by the float 0.35 with the x87 unit left at 24 bits by Direct3D: 1280 gives 448, not 447.
inline int Part35(int v) {
    volatile float f = (float)v * 0.35f;
    return (int)f;
}
inline int PowerFrom(int v) {  // the first power of two that is not less than v
    int p = 1;
    while (p < v) p <<= 1;
    return p;
}

inline Size SizeOf(const Role& r, const Wanted& k) {
    const int w = k.sceneW, h = k.sceneH;
    switch (r.rule) {
        case kFull: return {w, h};
        case kHalf: return {w / 2, h / 2};
        case kQuarter: return {w / 4, h / 4};
        case kFinalDepth: return {w > k.finalW ? w : k.finalW, h > k.finalH ? h : k.finalH};
        case kShadowSmall: return {512 * k.shadowPercent / 100, 512 * k.shadowPercent / 100};
        case kShadowBig: return {1024 * k.shadowPercent / 100, 1024 * k.shadowPercent / 100};
        case kStoreBig: return k.bigStores ? Size{896 * w / 1280, 504 * w / 1280} : Size{896, 504};
        case kStoreSmall: return k.bigStores ? Size{448 * w / 1280, 252 * w / 1280} : Size{448, 252};
        case kPost35: return {Part35(w), Part35(h)};
        case kPost35Half: return {Part35(w) / 2, Part35(h) / 2};
        default: break;
    }
    Size s = {PowerFrom(Part35(w) >> 1), PowerFrom(Part35(h) >> 1)};
    for (int i = (r.offset - 0x1D8) / 4; i > 0; --i) {
        s.w = s.w >> 1 < 2 ? 1 : s.w >> 1;
        s.h = s.h >> 1 < 2 ? 1 : s.h >> 1;
    }
    return s;
}

// Does what the game has now fit the table? One texel of difference is the rounding of the unit; the final depth buffer is
// left out (without the output module it keeps its 1280x720 whatever the scene is).
inline bool Fits(const Role& r, const Size& has, const Wanted& k) {
    if (r.rule == kFinalDepth) return has.w > 0 && has.h > 0;
    const Size s = SizeOf(r, k);
    const int dw = has.w - s.w, dh = has.h - s.h;
    return dw >= -1 && dw <= 1 && dh >= -1 && dh <= 1;
}

// A slider passes through many values on its way: a change is taken once it has stood still for a moment.
struct Settle {
    uint32_t key, since;
    bool Ready(uint32_t k, uint32_t now, uint32_t wait) {
        if (k != key) {
            key = k;
            since = now;
            return false;
        }
        return now - since >= wait;
    }
};

}  // namespace livebuf
}  // namespace ufx
