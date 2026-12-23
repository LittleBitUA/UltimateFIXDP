// The arithmetic of the steady sun shadows ([Experimental] StableShadows, issue 39): a cascade's shadow map that neither
// turns with the camera nor slides under the ground. No Windows, no Direct3D: tests/test_shadow_fit.cpp runs it on the host.
//
// The game (FUN_007336B0 in the open world, FUN_00735220 in the other stages, both called from FUN_007334C0 for each of the
// three cascades) fits a cascade anew every frame: a light view looking along the sun with its axes taken from the camera's
// direction, a warp along the view, and a box round the slice's eight corners. Nothing keeps a texel of the map on the same spot of the ground, so every edge of a shadow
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
    int refused;                 // 0 when the fit was made, else which check turned the input down (the numbers below)
};
// Why ShadowFit turned its input down (ShadowFitInfo::refused).
enum {
    kShadowFitScale = 1,     // the projection's two scales are zero, huge or not numbers
    kShadowFitDepth = 2,     // its depth terms are not those of a slice with a near and a far plane
    kShadowFitForm = 3,      // it is not a perspective projection (w is not the view's depth)
    kShadowFitCentre = 4,    // its centre is far off the middle of the screen
    kShadowFitSlice = 5,     // the near and far read back from it make no slice
    kShadowFitMap = 6,       // the map's size or the margin is out of range
    kShadowFitView = 7,      // the view matrix has no direction of unit length
    kShadowFitLight = 8,     // the light's direction has no length
    kShadowFitEye = 9,       // the camera's place is not a number or is absurdly far
    kShadowFitSphere = 10,   // the sphere round the slice came out absurd
    kShadowFitAxes = 11,     // no axis across the light could be made
    kShadowFitSnap = 12,     // the map's centre in texels is beyond what can be rounded
};

// `view`: the camera's view matrix; `proj`: the camera's projection already cut to the slice (both as the game hands them to
// its own fit); `eye`: the camera's place; `light`: the direction the sun's light travels; `size`: the map's side in texels;
// `pad`: how far towards the sun and beyond the slice the map still takes casters, world units.
// Writes the light's view to outView and its projection to outProj (they may be the same memory as view and proj) and
// returns true; returns false and writes nothing when the input is not what the arithmetic expects (the caller then lets
// the game fit the cascade itself).
inline bool ShadowFit(const float* view, const float* proj, const float* eye, const float* light, double size, double pad,
                      float* outView, float* outProj, ShadowFitInfo* info) {
    const auto no = [info](int why) {
        if (info) info->refused = why;
        return false;
    };
    if (info) info->refused = 0;
    // A perspective projection with the slice's near and far in its third column. The game's own camera has a NEGATIVE first
    // scale: FUN_006B62E0 multiplies it by -1 for the main view (00401BC2 and 005584C0 pass the flag), the picture is a
    // mirror of the world. A slice is the same solid either way, so only the size of the scale is used. (0.8.34 turned every
    // such projection down here, and the option did nothing in the game.)
    double p00 = proj[0], p11 = proj[5];
    if (p00 < 0.0) p00 = -p00;
    if (p11 < 0.0) p11 = -p11;
    const double p22 = proj[10], p32 = proj[14];
    if (!(p00 > 1e-3 && p00 < 1e3 && p11 > 1e-3 && p11 < 1e3)) return no(kShadowFitScale);
    if (!(p22 > 1.0 && p22 < 1e4 && p32 < 0.0)) return no(kShadowFitDepth);
    if (!(proj[11] > 0.999f && proj[11] < 1.001f && proj[15] > -1e-4f && proj[15] < 1e-4f)) return no(kShadowFitForm);
    // A centre a little off the middle (a half-pixel shift, a jitter) widens the slice by that much; more is not a camera.
    double ox = proj[8], oy = proj[9];
    if (ox < 0.0) ox = -ox;
    if (oy < 0.0) oy = -oy;
    if (!(ox < 0.25 && oy < 0.25)) return no(kShadowFitCentre);
    const double zn = -p32 / p22, zf = -p32 / (p22 - 1.0);
    if (!(zn > 1e-3 && zf > zn && zf < 1e6)) return no(kShadowFitSlice);
    if (!(size >= 64.0 && size <= 16384.0 && pad >= 0.0 && pad <= 1e5)) return no(kShadowFitMap);

    // The camera looks along the third column of its view matrix.
    double fx = view[2], fy = view[6], fz = view[10];
    const double fl = fx * fx + fy * fy + fz * fz;
    if (!(fl > 0.96 && fl < 1.04)) return no(kShadowFitView);
    const double fi = 1.0 / ShadowRoot(fl);
    fx *= fi; fy *= fi; fz *= fi;

    double lx = light[0], ly = light[1], lz = light[2];
    const double ll = lx * lx + ly * ly + lz * lz;
    if (!(ll > 1e-6 && ll < 1e6)) return no(kShadowFitLight);
    const double li = 1.0 / ShadowRoot(ll);
    lx *= li; ly *= li; lz *= li;

    for (int k = 0; k < 3; ++k)
        if (!(eye[k] > -1e7f && eye[k] < 1e7f)) return no(kShadowFitEye);  // also a NaN

    // The smallest sphere through the slice's eight corners with its centre on the view axis.
    const double tx = (1.0 + ox) / p00, ty = (1.0 + oy) / p11, tt = tx * tx + ty * ty;
    double zc = 0.5 * (zn + zf) * (1.0 + tt);
    if (zc > zf) zc = zf;
    double r = ShadowRoot((zf - zc) * (zf - zc) + zf * zf * tt);
    r = -ShadowFloor(-r * 16.0) / 16.0;  // rounded up, so that rounding noise in the camera's numbers cannot change it
    if (!(r > 1e-2 && r < 1e6)) return no(kShadowFitSphere);
    const double cwx = eye[0] + fx * zc, cwy = eye[1] + fy * zc, cwz = eye[2] + fz * zc;

    // The light's axes from the world: Z along the light, X across the world's up axis (or its X axis when the sun stands
    // overhead), Y the third.
    double ax = 0.0, ay = 1.0, az = 0.0;
    if (ly > 0.99 || ly < -0.99) { ax = 1.0; ay = 0.0; }
    double xx = ay * lz - az * ly, xy = az * lx - ax * lz, xz = ax * ly - ay * lx;
    const double xl = xx * xx + xy * xy + xz * xz;
    if (!(xl > 1e-6)) return no(kShadowFitAxes);
    const double xi = 1.0 / ShadowRoot(xl);
    xx *= xi; xy *= xi; xz *= xi;
    const double yx = ly * xz - lz * xy, yy = lz * xx - lx * xz, yz = lx * xy - ly * xx;

    // One texel of margin on each side pays for the rounding of the centre; the centre goes to a whole texel.
    const double half = r / (1.0 - 2.0 / size), texel = 2.0 * half / size;
    const double sx = (cwx * xx + cwy * xy + cwz * xz) / texel, sy = (cwx * yx + cwy * yy + cwz * yz) / texel;
    if (!(sx > -1e9 && sx < 1e9 && sy > -1e9 && sy < 1e9)) return no(kShadowFitSnap);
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

// Where a light matrix puts the slice: the least and the greatest x, y and depth of the slice's eight corners after the
// division by w, and how many of them have no positive w. For the log: the mod's map and the game's own can be compared
// on the same camera without seeing the picture. `whole` is the light's view times its projection.
struct ShadowRange {
    float lo[3], hi[3];
    int behind;
};
inline void ShadowSliceRange(const float* view, const float* proj, const float* eye, const float* whole, ShadowRange* out) {
    for (int k = 0; k < 3; ++k) {
        out->lo[k] = 1e30f;
        out->hi[k] = -1e30f;
    }
    out->behind = 0;
    const double p22 = proj[10], p32 = proj[14];
    const double zs[2] = {-p32 / p22, -p32 / (p22 - 1.0)};
    for (int n = 0; n < 8; ++n) {
        const double z = zs[n & 1];
        const double x = z * ((n & 2 ? 1.0 : -1.0) - proj[8]) / proj[0], y = z * ((n & 4 ? 1.0 : -1.0) - proj[9]) / proj[5];
        // out of the view: the view's rotation is its upper 3x3, a point of the world is eye + x*right + y*up + z*forward
        const double w[3] = {eye[0] + x * view[0] + y * view[1] + z * view[2], eye[1] + x * view[4] + y * view[5] + z * view[6],
                             eye[2] + x * view[8] + y * view[9] + z * view[10]};
        double c[4];
        for (int j = 0; j < 4; ++j) c[j] = w[0] * whole[j] + w[1] * whole[4 + j] + w[2] * whole[8 + j] + whole[12 + j];
        if (!(c[3] > 1e-9)) {
            ++out->behind;
            continue;
        }
        for (int k = 0; k < 3; ++k) {
            const float v = (float)(c[k] / c[3]);
            if (v < out->lo[k]) out->lo[k] = v;
            if (v > out->hi[k]) out->hi[k] = v;
        }
    }
}

}  // namespace ufx
