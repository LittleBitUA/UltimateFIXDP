// How fast the automatic exposure follows the light (graphics_tweaks.cpp, ExposureSpeed). Plain C++, tested on the host.
#pragma once

namespace ufx {

// The pass that keeps the average luminance (FUN_006E9D10, pixel shader BCE62Ch) goes in every frame by 1 - 0.98^elapsed of the way to
// the luminance of the picture. `elapsed` (c1, g_fElapsed) is a fixed number of SCREEN.PEA, 34 in most places: half of the way in every
// frame, whatever its length. Here it is the same number for 1/30 s, for a frame of `ticks` sixtieths of a second, at `percent` of the speed.
// The shader takes 1 and less for "at once", so a number over 1 never goes under that; 0 percent and no time leave the game's own.
inline float EyeElapsed(float own, float ticks, int percent) {
    const float least = 1.01f;
    if (!(own > 1.f) || percent <= 0 || !(ticks > 0.f)) return own;
    const float v = own * (ticks / 2.f) * (float)percent / 100.f;
    return v > least ? v : own < least ? own : least;
}

}  // namespace ufx
