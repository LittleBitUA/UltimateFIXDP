// The arithmetic of the temporal smoothing (src/taa.h) against a direct projection: a point of the world is put through this
// frame's view-projection, turned into what the pixel shader has (its place on the screen and its depth), carried back by the
// four rows of TaaReproject and compared with the same point put through the previous frame's matrix.
#include <initializer_list>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "../src/taa.h"

using namespace ufx;

namespace {

struct V3 { double x, y, z; };
V3 Sub(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 Cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
double Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 Norm(V3 a) { double l = sqrt(Dot(a, a)); return {a.x / l, a.y / l, a.z / l}; }

// D3DXMatrixLookAtLH / RH and D3DXMatrixPerspectiveFovLH / RH, as documented (row vectors)
void LookAt(V3 eye, V3 at, V3 up, bool rh, double* m) {
    V3 z = Norm(rh ? Sub(eye, at) : Sub(at, eye)), x = Norm(Cross(up, z)), y = Cross(z, x);
    const double v[16] = {x.x, y.x, z.x, 0, x.y, y.y, z.y, 0, x.z, y.z, z.z, 0, -Dot(x, eye), -Dot(y, eye), -Dot(z, eye), 1};
    for (int i = 0; i < 16; ++i) m[i] = v[i];
}
void Perspective(double fovY, double aspect, double zn, double zf, bool rh, double* m) {
    const double ys = 1.0 / tan(fovY / 2), xs = ys / aspect;
    for (int i = 0; i < 16; ++i) m[i] = 0;
    m[0] = xs;
    m[5] = ys;
    if (rh) { m[10] = zf / (zn - zf); m[11] = -1; m[14] = zn * zf / (zn - zf); }
    else { m[10] = zf / (zf - zn); m[11] = 1; m[14] = -zn * zf / (zf - zn); }
}
void Mul(const double* a, const double* b, float* out) {
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            double s = 0;
            for (int k = 0; k < 4; ++k) s += a[i * 4 + k] * b[k * 4 + j];
            out[i * 4 + j] = (float)s;
        }
}
void Camera(V3 eye, V3 at, double fovY, bool rh, float* vp) {
    double v[16], p[16];
    LookAt(eye, at, {0, 1, 0}, rh, v);
    Perspective(fovY, 16.0 / 9.0, 1.0, 3000.0, rh, p);
    Mul(v, p, vp);
}
void Clip(const float* vp, V3 p, double* c) {
    for (int j = 0; j < 4; ++j) c[j] = p.x * vp[j] + p.y * vp[4 + j] + p.z * vp[8 + j] + vp[12 + j];
}
double Rand(double lo, double hi) { return lo + (hi - lo) * (double)rand() / RAND_MAX; }

int bad = 0;
void Check(bool ok, const char* what) {
    if (!ok) { printf("FAIL: %s\n", what); ++bad; }
}

}  // namespace

int main() {
    srand(7);
    // 1. the reprojection, for both handednesses and for a camera that turned, moved and changed its angle of view
    double worst = 0;
    int tried = 0;
    for (int rh = 0; rh < 2; ++rh)
        for (int n = 0; n < 200; ++n) {
            V3 eye = {Rand(-500, 500), Rand(5, 80), Rand(-500, 500)};
            V3 at = {eye.x + Rand(-1, 1), eye.y + Rand(-0.4, 0.4), eye.z + Rand(-1, 1)};
            V3 eye0 = {eye.x + Rand(-3, 3), eye.y + Rand(-1, 1), eye.z + Rand(-3, 3)};
            V3 at0 = {at.x + Rand(-0.1, 0.1) + (eye0.x - eye.x), at.y + Rand(-0.05, 0.05) + (eye0.y - eye.y), at.z + Rand(-0.1, 0.1) + (eye0.z - eye.z)};
            float now[16], before[16], rows[16];
            Camera(eye, at, 0.785, rh != 0, now);
            Camera(eye0, at0, 0.785 + Rand(-0.05, 0.05), rh != 0, before);
            Check(TaaReproject(now, before, rows), "TaaReproject refused a perspective matrix");
            for (int k = 0; k < 20; ++k) {
                V3 dir = Norm(Sub(at, eye));
                V3 p = {eye.x + dir.x * Rand(3, 900) + Rand(-40, 40), eye.y + dir.y * Rand(3, 900) + Rand(-20, 20), eye.z + dir.z * Rand(3, 900) + Rand(-40, 40)};
                double c[4], c0[4];
                Clip(now, p, c);
                Clip(before, p, c0);
                if (c[3] < 1.5 || c0[3] < 1.5) continue;
                const double x = c[0] / c[3], y = c[1] / c[3], w = c[3];
                if (fabs(x) > 1 || fabs(y) > 1) continue;
                double r[4];
                for (int j = 0; j < 4; ++j) r[j] = w * (x * rows[j] + y * rows[4 + j] + rows[8 + j]) + rows[12 + j];
                const double ex = fabs(r[0] / r[3] - c0[0] / c0[3]), ey = fabs(r[1] / r[3] - c0[1] / c0[3]);
                if (ex > worst) worst = ex;
                if (ey > worst) worst = ey;
                ++tried;
            }
        }
    // normalised device units: 2 is the whole screen, so 1e-3 is about one pixel of a 1920 screen
    printf("reprojection: %d points, worst error %.2e of the half screen (a pixel of 3840 is 5.2e-4)\n", tried, worst);
    Check(tried > 2000, "too few points landed on the screen");
    Check(worst < 2.5e-4, "the reprojection is off by more than half a pixel of a 3840 screen");

    // 2. a camera that did not move: every pixel stays where it is, whatever its depth
    {
        float vp[16], rows[16];
        Camera({10, 20, 30}, {40, 18, 90}, 0.785, false, vp);
        TaaReproject(vp, vp, rows);
        double w0 = 0;
        for (double w : {2.0, 50.0, 1000.0, 40000.0}) {
            const double x = 0.37, y = -0.81;
            double r[4];
            for (int j = 0; j < 4; ++j) r[j] = w * (x * rows[j] + y * rows[4 + j] + rows[8 + j]) + rows[12 + j];
            const double e = fabs(r[0] / r[3] - x) + fabs(r[1] / r[3] - y);
            if (e > w0) w0 = e;
        }
        printf("still camera: worst drift %.2e\n", w0);
        Check(w0 < 2e-5, "a still camera moves the history");
    }

    // 3. the shift: the registers are the columns; a shifted upload moves every point by exactly the shift
    {
        float vp[16], reg[16], moved[16];
        Camera({0, 10, 0}, {30, 8, 100}, 0.785, false, vp);
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c) reg[c * 4 + r] = vp[r * 4 + c];
        Check(TaaSameMatrix(reg, vp), "the columns of a matrix are not recognised as that matrix");
        Check(!TaaSameMatrix(vp, vp), "the rows of a matrix pass for its columns");
        const float sx = 0.3f * 2.0f / 1920.0f, sy = -0.2f * 2.0f / 1080.0f;
        TaaShiftRegisters(reg, moved, sx, sy);
        V3 p = {20, 12, 70};
        double a[4], b[4];
        for (int k = 0; k < 4; ++k) {
            a[k] = p.x * reg[k * 4] + p.y * reg[k * 4 + 1] + p.z * reg[k * 4 + 2] + reg[k * 4 + 3];
            b[k] = p.x * moved[k * 4] + p.y * moved[k * 4 + 1] + p.z * moved[k * 4 + 2] + moved[k * 4 + 3];
        }
        Check(fabs((b[0] / b[3] - a[0] / a[3]) - sx) < 1e-6 && fabs((b[1] / b[3] - a[1] / a[3]) - sy) < 1e-6, "the shift does not move a point by the shift");
        Check(a[3] == b[3] && a[2] == b[2], "the shift changed the depth");
    }

    // 4. the eight shifts stay inside the pixel, differ from one another and average out near its centre
    {
        double mx = 0, my = 0;
        for (unsigned f = 0; f < 8; ++f) {
            const TaaShift s = TaaShiftOf(f);
            Check(s.x > -0.5f && s.x < 0.5f && s.y > -0.5f && s.y < 0.5f, "a shift leaves the pixel");
            for (unsigned g = 0; g < f; ++g) Check(TaaShiftOf(g).x != s.x || TaaShiftOf(g).y != s.y, "two frames share a shift");
            mx += s.x;
            my += s.y;
        }
        Check(TaaShiftOf(8).x == TaaShiftOf(0).x, "the sequence does not repeat after eight frames");
        printf("shifts: mean %.3f %.3f of a pixel\n", mx / 8, my / 8);
        Check(fabs(mx / 8) < 0.08 && fabs(my / 8) < 0.08, "the shifts lean to one side");
    }

    // 5. a matrix without perspective is refused
    {
        float ortho[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0.01f, 0, 0, 0, 0, 1}, rows[16];
        Check(!TaaReproject(ortho, ortho, rows), "an orthographic matrix was taken for a camera");
    }
    if (bad) { printf("%d check(s) failed\n", bad); return 1; }
    printf("taa: all checks passed\n");
    return 0;
}
