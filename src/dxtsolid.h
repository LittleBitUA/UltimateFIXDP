// A DXT5 picture made opaque in place. Freestanding (no CRT); tested by tests/test_dxtsolid.cpp.
//
// The underside of June Bridge (issue 19): OFE50511.XMD has one, a plane with the texture BRIDGE02_1 (512x256, DXT5), facing down. The
// picture shows crossed girders with a rusty plate painted behind them, but its alpha is zero over a third of it, all of the plate, so
// the PC cuts the plate out and the sky shows between the girders. The Xbox 360 footage of the issue shows a closed underside.
#pragma once
#include <stdint.h>

namespace ufx {

constexpr uint32_t kBridgeDeckHash = 0x68CF7E2Du;
constexpr uint32_t kBridgeDeckSize = 174720;  // the header and five levels

// False, and nothing written, when it is not a whole number of DXT5 blocks behind a DDS header of `w` x `h`.
inline bool DxtSolid(uint8_t* dds, uint32_t size, uint32_t w, uint32_t h) {
    if (!dds || size < 128 + 16 || (size - 128) % 16) return false;
    const uint32_t* head = (const uint32_t*)dds;
    if (head[0] != 0x20534444u || head[3] != h || head[4] != w || head[21] != 0x35545844u /*DXT5*/) return false;
    for (uint32_t at = 128; at < size; at += 16) {
        dds[at] = dds[at + 1] = 0xFF;  // both ends of the block's alpha, and every pixel takes the first
        for (int i = 2; i < 8; ++i) dds[at + i] = 0;
    }
    return true;
}

}  // namespace ufx
