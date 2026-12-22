// The arithmetic of the steady sun shadows ([Experimental] StableShadows, issue 39): a cascade's shadow map that neither
// turns with the camera nor slides under the ground. No Windows, no Direct3D: tests/test_shadow_fit.cpp runs it on the host.
//
// The game (FUN_00735220, called at 00733639 for each of the three cascades outdoors) fits a cascade anew every frame: a light
// view looking along the sun with its axes taken from the camera's direction, a perspective warp along the view, and a box
// round the slice's eight corners. Nothing keeps a texel of the map on the same spot of the ground, so every edge of a shadow
// crawls while the camera moves or turns.
//
// Here the slice is wrapped in a sphere (its size does not depend on where the camera looks), the light's axes are taken from
// the world (they do not depend on the camera at all) and the map's centre moves in whole texels. A point of the world then
// lands on the same place inside a texel in every frame, whatever the camera does.
//
// Matrices are the game's: 16 floats, a point is a row vector, out[j] = x*m[0+j] + y*m[4+j] + z*m[8+j] + m[12+j].
#pragma once

namespace ufx {

// A square root without the C library (Newton's steps from above; x >= 0).
inline double ShadowRoot(double x) {
    if (!(x > 0.0)) return 0.0;
    double g = x > 1.0 ? x : 1.0;
    for (int i = 0; i < 64; ++i) {
        const double next = 0.5 * (g + x / g);
        if (!(next < g)) break;
        g = next;
    }
    return g;
}
// The whole number at or below v; v must be within +-2e9 (the callers check).
inline double ShadowFloor(double v) {
    int i = (int)v;
    if ((double)i > v) --i;
    return (double)i;
}

struct ShadowFitInfo {
    double sliceNear, sliceFar;  // the slice of the camera's view this cascade covers, read back from its projection
    double radius;               // of the sphere round the slice, world units
    double texel;                // one texel of the map on the ground, world units
};

// `view`: the camera's view matrix; `proj`: the camera's projection already cut to the slice (both as the game hands them to
// its own fit); `eye`: the camera's place; `light`: the direction the sun's light travels; `size`: the map's side in texels;
// `pad`: how far towards the sun and beyond the slice the map still takes casters, world units.
// Writes the light's view to outView and its projection to outProj (they may be the same memory as view and proj) and
// returns true; returns false and writes nothing when the input is not what the arithmetic expects (the caller then lets
// the game fit the cascade itself).
inline bool ShadowFit(const float* view, const float* proj, const float* eye, const float* light, double size, double pad,
                      float* outView, float* outProj, ShadowFitInfo* info) {
    // A symmetric perspective projection with the slice's near and far in its third column.
    const double p00 = proj[0], p11 = proj[5], p22 = proj[10], p32 = proj[14];
    if (!(p00 > 1e-3 && p00 < 1e3 && p11 > 1e-3 && p11 < 1e3)) return false;
    if (!(p22 > 1.0 && p22 < 1e4 && p32 < 0.0)) return false;
    if (!(proj[11] > 0.999f && proj[11] < 1.001f && proj[15] > -1e-4f && proj[15] < 1e-4f)) return false;
    if (!(proj[8] > -1e-4f && proj[8] < 1e-4f && proj[9] > -1e-4f && proj[9] < 1e-4f)) return false;
    const double zn = -p32 / p22, zf = -p32 / (p22 - 1.0);
    if (!(zn > 1e-3 && zf > zn && zf < 1e6)) return false;
    if (!(size >= 64.0 && size <= 16384.0 && pad >= 0.0 && pad <= 1e5)) return false;

    // The camera looks along the third column of its view matrix.
    double fx = view[2], fy = view[6], fz = view[10];
    const double fl = fx * fx + fy * fy + fz * fz;
    if (!(fl > 0.96 && fl < 1.04)) return false;
    const double fi = 1.0 / ShadowRoot(fl);
    fx *= fi; fy *= fi; fz *= fi;

    double lx = light[0], ly = light[1], lz = light[2];
    const double ll = lx * lx + ly * ly + lz * lz;
    if (!(ll > 1e-6 && ll < 1e6)) return false;
    const double li = 1.0 / ShadowRoot(ll);
    lx *= li; ly *= li; lz *= li;

    for (int k = 0; k < 3; ++k)
        if (!(eye[k] > -1e7f && eye[k] < 1e7f)) return false;  // also a NaN

    // The smallest sphere through the slice's eight corners with its centre on the view axis.
    const double tx = 1.0 / p00, ty = 1.0 / p11, tt = tx * tx + ty * ty;
    double zc = 0.5 * (zn + zf) * (1.0 + tt);
    if (zc > zf) zc = zf;
    double r = ShadowRoot((zf - zc) * (zf - zc) + zf * zf * tt);
    r = -ShadowFloor(-r * 16.0) / 16.0;  // rounded up, so that rounding noise in the camera's numbers cannot change it
    if (!(r > 1e-2 && r < 1e6)) return false;
    const double cwx = eye[0] + fx * zc, cwy = eye[1] + fy * zc, cwz = eye[2] + fz * zc;

    // The light's axes from the world: Z along the light, X across the world's up axis (or its X axis when the sun stands
    // overhead), Y the third.
    double ax = 0.0, ay = 1.0, az = 0.0;
    if (ly > 0.99 || ly < -0.99) { ax = 1.0; ay = 0.0; }
    double xx = ay * lz - az * ly, xy = az * lx - ax * lz, xz = ax * ly - ay * lx;
    const double xl = xx * xx + xy * xy + xz * xz;
    if (!(xl > 1e-6)) return false;
    const double xi = 1.0 / ShadowRoot(xl);
    xx *= xi; xy *= xi; xz *= xi;
    const double yx = ly * xz - lz * xy, yy = lz * xx - lx * xz, yz = lx * xy - ly * xx;

    // One texel of margin on each side pays for the rounding of the centre; the centre goes to a whole texel.
    const double half = r / (1.0 - 2.0 / size), texel = 2.0 * half / size;
    const double sx = (cwx * xx + cwy * xy + cwz * xz) / texel, sy = (cwx * yx + cwy * yy + cwz * yz) / texel;
    if (!(sx > -1e9 && sx < 1e9 && sy > -1e9 && sy < 1e9)) return false;
    const double kx = ShadowFloor(sx + 0.5), ky = ShadowFloor(sy + 0.5);
    const double cz = cwx * lx + cwy * ly + cwz * lz;
    const double dn = cz - r - pad, df = cz + r + pad;

    for (int i = 0; i < 16; ++i) outView[i] = 0.f;
    outView[0] = (float)xx; outView[1] = (float)yx; outView[2] = (float)lx;
    outView[4] = (float)xy; outView[5] = (float)yy; outView[6] = (float)ly;
    outView[8] = (float)xz; outView[9] = (float)yz; outView[10] = (float)lz;
    outView[15] = 1.f;

    // An orthographic projection of the square [centre - half, centre + half] and the depth dn..df. The centre is kx texels,
    // a texel is 2/size of the map's width, so the offsets are whole multiples of 2/size: exact in a float.
    for (int i = 0; i < 16; ++i) outProj[i] = 0.f;
    outProj[0] = (float)(1.0 / half);
    outProj[5] = (float)(1.0 / half);
    outProj[10] = (float)(1.0 / (df - dn));
    outProj[12] = (float)(-2.0 * kx / size);
    outProj[13] = (float)(-2.0 * ky / size);
    outProj[14] = (float)(-dn / (df - dn));
    outProj[15] = 1.f;

    if (info) {
        info->sliceNear = zn;
        info->sliceFar = zf;
        info->radius = r;
        info->texel = texel;
    }
    return true;
}

// The open world's fit (FUN_007336B0) hands back another pair: the light's whole matrix (view times an orthographic
// projection, depth 0..1 along the light, w = 1) in the first, and a flat map of that square onto the texture in the second
// (the game's trapezoid). The steady fit needs no second map, so its pair is the product and the identity.
// `lightView` and `lightProj` are what ShadowFit wrote; `outWhole` may be either of them.
inline void ShadowFitWhole(const float* lightView, const float* lightProj, float* outWhole, float* outFlat) {
    float m[16];
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            float s = 0.f;
            for (int k = 0; k < 4; ++k) s += lightView[i * 4 + k] * lightProj[k * 4 + j];
            m[i * 4 + j] = s;
        }
    for (int i = 0; i < 16; ++i) {
        outWhole[i] = m[i];
        outFlat[i] = (i % 5 == 0) ? 1.f : 0.f;
    }
}

}  // namespace ufx
