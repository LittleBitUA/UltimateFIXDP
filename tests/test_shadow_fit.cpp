// Host test of src/shadow_fit.h: the steady sun shadow fit. Part of "make test".
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "../src/shadow_fit.h"

using namespace ufx;

static int g_failed = 0;
#define CHECK(cond, ...)                         \
    do {                                         \
        if (!(cond)) {                           \
            ++g_failed;                          \
            printf("FAILED %s: ", #cond);        \
            printf(__VA_ARGS__);                 \
            printf("\n");                        \
        }                                        \
    } while (0)

struct V3 {
    double x, y, z;
};
static V3 Cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static double Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V3 Norm(V3 a) {
    const double l = std::sqrt(Dot(a, a));
    return {a.x / l, a.y / l, a.z / l};
}

// D3DXMatrixLookAtLH and D3DXMatrixPerspectiveFovLH, as floats.
static void LookAt(V3 eye, V3 at, V3 up, float* m) {
    const V3 z = Norm({at.x - eye.x, at.y - eye.y, at.z - eye.z}), x = Norm(Cross(up, z)), y = Cross(z, x);
    const float v[16] = {(float)x.x, (float)y.x, (float)z.x, 0, (float)x.y, (float)y.y, (float)z.y, 0,
                         (float)x.z, (float)y.z, (float)z.z, 0, (float)-Dot(x, eye), (float)-Dot(y, eye), (float)-Dot(z, eye), 1};
    memcpy(m, v, sizeof(v));
}
static void Perspective(double fovY, double aspect, double zn, double zf, float* m) {
    const double ys = 1.0 / std::tan(fovY / 2), xs = ys / aspect;
    const float v[16] = {(float)xs, 0, 0, 0, 0, (float)ys, 0, 0, 0, 0, (float)(zf / (zf - zn)), 1, 0, 0, (float)(-zn * zf / (zf - zn)), 0};
    memcpy(m, v, sizeof(v));
}
// The game's own products are single precision.
static void Mul(const float* a, const float* b, float* out) {
    float r[16];
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            float s = 0.f;
            for (int k = 0; k < 4; ++k) s += a[i * 4 + k] * b[k * 4 + j];
            r[i * 4 + j] = s;
        }
    memcpy(out, r, sizeof(r));
}
static void Apply(const float* m, float x, float y, float z, float* out) {
    for (int j = 0; j < 4; ++j) out[j] = x * m[j] + y * m[4 + j] + z * m[8 + j] + m[12 + j];
}

int main() {
    // The roots and floors the header carries instead of the C library.
    for (double x : {0.0, 1e-6, 0.25, 1.0, 2.0, 43.7, 845.0, 1e6, 3.3e9}) {
        const double got = ShadowRoot(x), want = std::sqrt(x);
        CHECK(std::fabs(got - want) <= 1e-12 * (want + 1.0), "root of %g: %.15g, expected %.15g", x, got, want);
    }
    for (double x : {-2.5, -2.0, -0.1, 0.0, 0.1, 2.0, 2.9, 1234567.5, -1234567.5})
        CHECK(ShadowFloor(x) == std::floor(x), "floor of %g: %g", x, ShadowFloor(x));

    const V3 sun = Norm({0.35, -0.8, 0.45});
    const float light[4] = {(float)sun.x, (float)sun.y, (float)sun.z, 0.f};
    // the slices of the other stages (mode 0) and of the open world (mode 1)
    const double slices[6][2] = {{1, 50}, {50, 200}, {200, 1000}, {1, 100}, {100, 300}, {300, 1000}};
    const double sizes[3] = {1024, 2048, 4096};

    // 1. A camera that moves and turns for 600 frames. The game's steps are repeated in single precision: light view x light
    //    projection, the eye's translation in front of it, a point relative to the eye through the product.
    double worstShift = 0.0, worstRadiusChange = 0.0;
    int outside = 0, fits = 0;
    for (int which = 0; which < 3; ++which) {
        const double size = sizes[which];
        for (int slice = 0; slice < 6; ++slice) {
            double before[40][2];
            double radiusBefore = 0.0;
            for (int step = 0; step < 600; ++step) {
                const double a = step * 0.013;
                const V3 eye = {1200.0 + 30 * std::sin(a * 3) + step * 0.37, 25.0 + 2 * std::sin(a * 7), -800.0 + step * 0.21};
                const V3 at = {eye.x + std::cos(a), eye.y - 0.2 + 0.1 * std::sin(a * 5), eye.z + std::sin(a)};
                float view[16], proj[16], eyeF[4] = {(float)eye.x, (float)eye.y, (float)eye.z, 1.f};
                LookAt(eye, at, {0, 1, 0}, view);
                Perspective(0.7854, 16.0 / 9.0, slices[slice][0], slices[slice][1], proj);
                const double tanX = 1.0 / proj[0], tanY = 1.0 / proj[5];
                const V3 right = {view[0], view[4], view[8]}, up = {view[1], view[5], view[9]}, fwd = {view[2], view[6], view[10]};

                ShadowFitInfo info;
                const bool ok = ShadowFit(view, proj, eyeF, light, size, slice < 3 ? 1000.0 : 2000.0, view, proj, &info);  // in place, as the hook does
                CHECK(ok, "frame %d slice %d refused", step, slice);
                if (!ok) continue;
                ++fits;
                CHECK(std::fabs(info.sliceNear - slices[slice][0]) < 1e-3 * slices[slice][0] &&
                      std::fabs(info.sliceFar - slices[slice][1]) < 2e-3 * slices[slice][1],
                      "slice read back as %g..%g", info.sliceNear, info.sliceFar);
                if (step && std::fabs(info.radius - radiusBefore) > worstRadiusChange) worstRadiusChange = std::fabs(info.radius - radiusBefore);
                radiusBefore = info.radius;

                float combined[16], shift[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, eyeF[0], eyeF[1], eyeF[2], 1}, fromEye[16];
                Mul(view, proj, combined);
                if (slice >= 3) {  // the open world's form: the whole matrix and the identity; the game multiplies the two again
                    float whole[16], flat[16], again[16];
                    ShadowFitWhole(view, proj, whole, flat);
                    Mul(whole, flat, again);
                    for (int i = 0; i < 16; ++i) {
                        CHECK(again[i] == combined[i], "the open world's pair gives another product at element %d", i);
                        CHECK(flat[i] == (i % 5 == 0 ? 1.f : 0.f), "the second matrix is not the identity");
                    }
                    CHECK(whole[3] == 0.f && whole[7] == 0.f && whole[11] == 0.f && whole[15] == 1.f, "w is not 1");
                }
                Mul(shift, combined, fromEye);

                // The slice's eight corners must be inside the map and inside its depth.
                for (int corner = 0; corner < 8; ++corner) {
                    const double z = corner & 4 ? slices[slice][1] : slices[slice][0];
                    const double sx = corner & 1 ? 1 : -1, sy = corner & 2 ? 1 : -1;
                    const double rx = right.x * sx * z * tanX + up.x * sy * z * tanY + fwd.x * z;
                    const double ry = right.y * sx * z * tanX + up.y * sy * z * tanY + fwd.y * z;
                    const double rz = right.z * sx * z * tanX + up.z * sy * z * tanY + fwd.z * z;
                    float c[4];
                    Apply(fromEye, (float)rx, (float)ry, (float)rz, c);
                    if (!(c[3] == 1.f && c[0] >= -1.f && c[0] <= 1.f && c[1] >= -1.f && c[1] <= 1.f && c[2] >= 0.f && c[2] <= 1.f)) ++outside;
                }
                // Fixed points of the world: their place in the map may change between frames by whole texels only.
                for (int p = 0; p < 40; ++p) {
                    const double wx = 1300.0 + 37.0 * std::sin(p * 1.7), wy = 3.0 + (p % 7) * 4.0, wz = -760.0 + 41.0 * std::cos(p * 2.3);
                    float c[4];
                    Apply(fromEye, (float)(wx - eyeF[0]), (float)(wy - eyeF[1]), (float)(wz - eyeF[2]), c);
                    const double u = (c[0] * 0.5 + 0.5) * size, v = (-c[1] * 0.5 + 0.5) * size;
                    if (step) {
                        const double du = u - before[p][0], dv = v - before[p][1];
                        const double eu = std::fabs(du - std::floor(du + 0.5)), ev = std::fabs(dv - std::floor(dv + 0.5));
                        if (eu > worstShift) worstShift = eu;
                        if (ev > worstShift) worstShift = ev;
                    }
                    before[p][0] = u;
                    before[p][1] = v;
                }
            }
        }
    }
    printf("steady shadow fit: %d fits; slice corners outside the map: %d; largest departure of a fixed point from a whole-texel "
           "move, in the game's single precision: %.4f texel; largest change of a slice's radius between frames: %g\n",
           fits, outside, worstShift, worstRadiusChange);
    CHECK(outside == 0, "%d corners outside", outside);
    CHECK(fits == 3 * 6 * 600, "%d fits", fits);
    CHECK(worstShift < 0.1, "a fixed point moved by a fraction of a texel: %.4f", worstShift);
    CHECK(worstRadiusChange == 0.0, "the radius changed with the camera: %g", worstRadiusChange);

    // 2. The same camera through the game's kind of fit would be compared in the game; here only the sun overhead and the
    //    sun at the horizon, which pick the other reference axis or come close to it.
    for (const V3 raw : {V3{0.0, -1.0, 0.0}, V3{0.05, -0.999, 0.02}, V3{1.0, -0.02, 0.0}, V3{0.0, 1.0, 0.0}}) {
        const V3 l = Norm(raw);
        const float lf[4] = {(float)l.x, (float)l.y, (float)l.z, 0.f};
        float view[16], proj[16], lv[16], lp[16];
        const float eyeF[4] = {10.f, 20.f, 30.f, 1.f};
        LookAt({10, 20, 30}, {11, 20, 30.5}, {0, 1, 0}, view);
        Perspective(0.9, 16.0 / 9.0, 50, 200, proj);
        CHECK(ShadowFit(view, proj, eyeF, lf, 1024, 1000, lv, lp, nullptr), "sun (%g %g %g) refused", raw.x, raw.y, raw.z);
        // The light's view must be a rotation: rows of length 1, at right angles, the third column the light.
        const V3 r0 = {lv[0], lv[1], lv[2]}, r1 = {lv[4], lv[5], lv[6]}, r2 = {lv[8], lv[9], lv[10]};
        CHECK(std::fabs(Dot(r0, r0) - 1) < 1e-5 && std::fabs(Dot(r1, r1) - 1) < 1e-5 && std::fabs(Dot(r2, r2) - 1) < 1e-5 &&
              std::fabs(Dot(r0, r1)) < 1e-5 && std::fabs(Dot(r0, r2)) < 1e-5 && std::fabs(Dot(r1, r2)) < 1e-5,
              "the light's view is not a rotation for sun (%g %g %g)", raw.x, raw.y, raw.z);
        CHECK(std::fabs(lv[2] - lf[0]) < 1e-6 && std::fabs(lv[6] - lf[1]) < 1e-6 && std::fabs(lv[10] - lf[2]) < 1e-6, "depth is not along the light");
        // Left-handed like the game's look-at: X x Y = Z.
        const V3 X = {lv[0], lv[4], lv[8]}, Y = {lv[1], lv[5], lv[9]}, Z = {lv[2], lv[6], lv[10]}, c = Cross(X, Y);
        CHECK(std::fabs(c.x - Z.x) < 1e-5 && std::fabs(c.y - Z.y) < 1e-5 && std::fabs(c.z - Z.z) < 1e-5, "the axes are mirrored");
    }

    // 3. What the arithmetic does not expect is refused and nothing is written.
    {
        float view[16], proj[16], lv[16], lp[16];
        const float eyeF[4] = {0.f, 0.f, 0.f, 1.f};
        LookAt({0, 0, 0}, {0, 0, 1}, {0, 1, 0}, view);
        Perspective(0.8, 16.0 / 9.0, 1, 50, proj);
        for (int i = 0; i < 16; ++i) lv[i] = lp[i] = 77.f;
        float bad[16];
        const auto refused = [&](const float* v, const float* p, const float* e, const float* l, double size, const char* what) {
            CHECK(!ShadowFit(v, p, e, l, size, 1000, lv, lp, nullptr), "%s was accepted", what);
            for (int i = 0; i < 16; ++i) CHECK(lv[i] == 77.f && lp[i] == 77.f, "%s: the output was written", what);
        };
        memcpy(bad, proj, sizeof(bad)); bad[11] = 0.f; bad[15] = 1.f;
        refused(view, bad, eyeF, light, 1024, "an orthographic projection");
        memcpy(bad, proj, sizeof(bad)); bad[8] = 0.3f;
        refused(view, bad, eyeF, light, 1024, "a projection far off the centre");
        memcpy(bad, proj, sizeof(bad)); bad[10] = 1.0f;
        refused(view, bad, eyeF, light, 1024, "a projection with no far plane");
        memcpy(bad, view, sizeof(bad)); bad[2] *= 3.f; bad[6] *= 3.f; bad[10] *= 3.f;
        refused(bad, proj, eyeF, light, 1024, "a scaled view matrix");
        const float noLight[4] = {0.f, 0.f, 0.f, 0.f};
        refused(view, proj, eyeF, noLight, 1024, "a zero light direction");
        const float nanEye[4] = {NAN, 0.f, 0.f, 1.f};
        refused(view, proj, nanEye, light, 1024, "a NaN eye");
        refused(view, proj, eyeF, light, 8, "a map of 8 texels");
        CHECK(ShadowFit(view, proj, eyeF, light, 1024, 1000, lv, lp, nullptr), "the good input was refused");
    }

    // 3a. The game's own camera: FUN_006B62E0 multiplies the projection's first scale by -1 (the picture is a mirror of the
    // world). The slice is the same solid, so the fit must be the same to the last bit; 0.8.34 refused every such call.
    // The reasons of a refusal are told apart, and the slice lands inside the map whichever sign the scale has.
    for (int slice = 0; slice < 6; ++slice) {
        float view[16], proj[16], mirror[16], lvA[16], lpA[16], lvB[16], lpB[16], whole[16];
        const V3 eye = {812.5, 31.0, -455.25};
        const float eyeF[4] = {(float)eye.x, (float)eye.y, (float)eye.z, 1.f};
        LookAt(eye, {eye.x + 0.6, eye.y - 0.2, eye.z + 0.77}, {0, 1, 0}, view);
        Perspective(0.7854, 16.0 / 9.0, slices[slice][0], slices[slice][1], proj);
        memcpy(mirror, proj, sizeof(mirror));
        mirror[0] = -mirror[0];
        ShadowFitInfo a = {}, b = {};
        CHECK(ShadowFit(view, proj, eyeF, light, 2048, 2000, lvA, lpA, &a), "slice %d refused", slice);
        CHECK(ShadowFit(view, mirror, eyeF, light, 2048, 2000, lvB, lpB, &b), "slice %d refused with the game's mirrored projection (reason %d)",
              slice, b.refused);
        CHECK(a.refused == 0 && b.refused == 0, "a reason was left behind by a fit that was made");
        CHECK(memcmp(lvA, lvB, sizeof(lvA)) == 0 && memcmp(lpA, lpB, sizeof(lpA)) == 0, "slice %d: the mirrored projection gives another fit", slice);
        for (const float* pr : {proj, mirror}) {
            ShadowRange r;
            Mul(lvB, lpB, whole);
            ShadowSliceRange(view, pr, eyeF, whole, &r);
            CHECK(r.behind == 0 && r.lo[0] >= -1.f && r.hi[0] <= 1.f && r.lo[1] >= -1.f && r.hi[1] <= 1.f && r.lo[2] > 0.f && r.hi[2] < 1.f,
                  "slice %d: its corners are at x %.3f..%.3f y %.3f..%.3f depth %.3f..%.3f", slice, r.lo[0], r.hi[0], r.lo[1], r.hi[1],
                  r.lo[2], r.hi[2]);
            // the sphere is not wasteful: the slice reaches at least half way to the map's edge along one axis
            CHECK(r.hi[0] - r.lo[0] > 1.0f || r.hi[1] - r.lo[1] > 1.0f, "slice %d fills too little of the map", slice);
        }
        // a centre a little off the middle is taken, and the slice still lies inside the map
        float off[16];
        memcpy(off, mirror, sizeof(off));
        off[8] = 0.02f;
        off[9] = -0.03f;
        ShadowFitInfo c = {};
        CHECK(ShadowFit(view, off, eyeF, light, 2048, 2000, lvB, lpB, &c), "slice %d refused with a centre a little off (reason %d)", slice, c.refused);
        ShadowRange r;
        Mul(lvB, lpB, whole);
        ShadowSliceRange(view, off, eyeF, whole, &r);
        CHECK(r.behind == 0 && r.lo[0] >= -1.f && r.hi[0] <= 1.f && r.lo[1] >= -1.f && r.hi[1] <= 1.f, "slice %d off centre: corners outside", slice);
        CHECK(c.radius >= a.radius && c.radius < a.radius * 1.06, "slice %d off centre: radius %g against %g", slice, c.radius, a.radius);
    }
    {
        float view[16], proj[16], lv[16], lp[16], bad[16];
        const float eyeF[4] = {0.f, 0.f, 0.f, 1.f};
        LookAt({0, 0, 0}, {0, 0, 1}, {0, 1, 0}, view);
        Perspective(0.8, 16.0 / 9.0, 1, 50, proj);
        const auto why = [&](const float* v, const float* p, const float* l, double size) {
            ShadowFitInfo info = {};
            info.refused = -1;
            ShadowFit(v, p, eyeF, l, size, 1000, lv, lp, &info);
            return info.refused;
        };
        CHECK(why(view, proj, light, 1024) == 0, "a good call has a reason");
        memcpy(bad, proj, sizeof(bad)); bad[0] = 0.f;
        CHECK(why(view, bad, light, 1024) == kShadowFitScale, "no scale: reason %d", why(view, bad, light, 1024));
        memcpy(bad, proj, sizeof(bad)); bad[10] = 1.f;
        CHECK(why(view, bad, light, 1024) == kShadowFitDepth, "no far plane: reason %d", why(view, bad, light, 1024));
        memcpy(bad, proj, sizeof(bad)); bad[11] = 0.f; bad[15] = 1.f;
        CHECK(why(view, bad, light, 1024) == kShadowFitForm, "orthographic: reason %d", why(view, bad, light, 1024));
        memcpy(bad, proj, sizeof(bad)); bad[9] = -0.4f;
        CHECK(why(view, bad, light, 1024) == kShadowFitCentre, "off centre: reason %d", why(view, bad, light, 1024));
        CHECK(why(view, proj, light, 8) == kShadowFitMap, "a map of 8 texels: reason %d", why(view, proj, light, 8));
        memcpy(bad, view, sizeof(bad)); bad[2] *= 3.f; bad[6] *= 3.f; bad[10] *= 3.f;
        CHECK(why(bad, proj, light, 1024) == kShadowFitView, "a scaled view: reason %d", why(bad, proj, light, 1024));
        const float noLight[4] = {0.f, 0.f, 0.f, 0.f};
        CHECK(why(view, proj, noLight, 1024) == kShadowFitLight, "no light: reason %d", why(view, proj, noLight, 1024));
    }

    // 4. The numbers quoted in the documentation: radius and texel size of the three slices for a 45 degree view at 16:9.
    for (int slice = 0; slice < 6; ++slice) {
        float view[16], proj[16];
        const float eyeF[4] = {0.f, 0.f, 0.f, 1.f};
        LookAt({0, 0, 0}, {0, 0, 1}, {0, 1, 0}, view);
        Perspective(0.7854, 16.0 / 9.0, slices[slice][0], slices[slice][1], proj);
        ShadowFitInfo info;
        ShadowFit(view, proj, eyeF, light, 1024, 1000, view, proj, &info);
        printf("  slice %g..%g: radius %.2f units, one texel %.3f units at 1024, %.3f at 2048\n", slices[slice][0], slices[slice][1],
               info.radius, info.texel, info.texel * 1024.0 / 2048.0 * (1.0 - 2.0 / 1024.0) / (1.0 - 2.0 / 2048.0));
    }

    if (g_failed) {
        printf("test_shadow_fit: %d checks FAILED\n", g_failed);
        return 1;
    }
    printf("test_shadow_fit: all checks passed\n");
    return 0;
}
