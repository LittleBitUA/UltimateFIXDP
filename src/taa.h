// The arithmetic of the temporal smoothing ([Experimental] TemporalAA): the sub-pixel shift of each frame, and where a pixel of
// this frame was on the screen in the frame before. No Windows, no Direct3D: tests/test_taa.cpp runs it on the host.
//
// Matrices are the game's: 16 floats, a point is a row vector, clip[j] = x*m[0+j] + y*m[4+j] + z*m[8+j] + m[12+j] (the
// view-projection at 01481238h). The vertex shaders take it as four registers c245..c248 holding its COLUMNS:
// clip.x = dp4(point, c245), clip.y = dp4(point, c246), clip.z = dp4(point, c247), clip.w = dp4(point, c248).
//
// The depth the game keeps for every pixel (the packed G-buffer the composite reads at stage 4) is clip.w itself: the depth
// and normal vertex shaders hand dp4(point, c248) to the pixel shader, which splits it into bytes. So a pixel at (x, y) in
// normalised device coordinates with that depth w had the clip position (x*w, y*w, z, w), and z follows from w because a
// perspective matrix makes clip.z a straight line of clip.w: z = q*w + b, with q and b read off the matrix (TaaDepthLine).
#pragma once

namespace ufx {

// The shift of a frame in pixels of the scene, each axis in -0.5..0.5: the first eight points of the Halton sequence (bases
// 2 and 3), which cover the pixel evenly whichever few of them the history remembers.
struct TaaShift {
    float x, y;
};
inline float TaaHalton(unsigned index, unsigned base) {
    float f = 1.0f, r = 0.0f;
    while (index) {
        f /= (float)base;
        r += f * (float)(index % base);
        index /= base;
    }
    return r;
}
inline TaaShift TaaShiftOf(unsigned frame) {
    const unsigned i = frame % 8 + 1;
    TaaShift s = {TaaHalton(i, 2) - 0.5f, TaaHalton(i, 3) - 0.5f};
    return s;
}

// The four registers of an upload (c245..c248, 16 floats) moved by (ndcX, ndcY) in normalised device coordinates:
// clip.x += ndcX * clip.w, clip.y += ndcY * clip.w, so after the divide every point lands that much aside.
inline void TaaShiftRegisters(const float* in, float* out, float ndcX, float ndcY) {
    for (int k = 0; k < 4; ++k) {
        out[k] = in[k] + ndcX * in[12 + k];
        out[4 + k] = in[4 + k] + ndcY * in[12 + k];
        out[8 + k] = in[8 + k];
        out[12 + k] = in[12 + k];
    }
}

// Are these four registers (columns) the row-vector matrix `vp`? Compared loosely: the game may have multiplied the same
// two matrices a second time.
inline bool TaaSameMatrix(const float* registers, const float* vp) {
    float worst = 0.0f, scale = 0.0f;
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 4; ++col) {
            const float a = registers[col * 4 + row], b = vp[row * 4 + col];
            const float d = a > b ? a - b : b - a, m = b < 0 ? -b : b;
            if (d > worst) worst = d;
            if (m > scale) scale = m;
        }
    return scale > 0.0f && worst <= scale * 1e-5f;
}

// The inverse of a 4x4 matrix by cofactors, in double. False when it has none.
inline bool TaaInvert(const float* m, double* out) {
    double a[16];
    for (int i = 0; i < 16; ++i) a[i] = (double)m[i];
    double inv[16];
    inv[0] = a[5] * a[10] * a[15] - a[5] * a[11] * a[14] - a[9] * a[6] * a[15] + a[9] * a[7] * a[14] + a[13] * a[6] * a[11] - a[13] * a[7] * a[10];
    inv[4] = -a[4] * a[10] * a[15] + a[4] * a[11] * a[14] + a[8] * a[6] * a[15] - a[8] * a[7] * a[14] - a[12] * a[6] * a[11] + a[12] * a[7] * a[10];
    inv[8] = a[4] * a[9] * a[15] - a[4] * a[11] * a[13] - a[8] * a[5] * a[15] + a[8] * a[7] * a[13] + a[12] * a[5] * a[11] - a[12] * a[7] * a[9];
    inv[12] = -a[4] * a[9] * a[14] + a[4] * a[10] * a[13] + a[8] * a[5] * a[14] - a[8] * a[6] * a[13] - a[12] * a[5] * a[10] + a[12] * a[6] * a[9];
    inv[1] = -a[1] * a[10] * a[15] + a[1] * a[11] * a[14] + a[9] * a[2] * a[15] - a[9] * a[3] * a[14] - a[13] * a[2] * a[11] + a[13] * a[3] * a[10];
    inv[5] = a[0] * a[10] * a[15] - a[0] * a[11] * a[14] - a[8] * a[2] * a[15] + a[8] * a[3] * a[14] + a[12] * a[2] * a[11] - a[12] * a[3] * a[10];
    inv[9] = -a[0] * a[9] * a[15] + a[0] * a[11] * a[13] + a[8] * a[1] * a[15] - a[8] * a[3] * a[13] - a[12] * a[1] * a[11] + a[12] * a[3] * a[9];
    inv[13] = a[0] * a[9] * a[14] - a[0] * a[10] * a[13] - a[8] * a[1] * a[14] + a[8] * a[2] * a[13] + a[12] * a[1] * a[10] - a[12] * a[2] * a[9];
    inv[2] = a[1] * a[6] * a[15] - a[1] * a[7] * a[14] - a[5] * a[2] * a[15] + a[5] * a[3] * a[14] + a[13] * a[2] * a[7] - a[13] * a[3] * a[6];
    inv[6] = -a[0] * a[6] * a[15] + a[0] * a[7] * a[14] + a[4] * a[2] * a[15] - a[4] * a[3] * a[14] - a[12] * a[2] * a[7] + a[12] * a[3] * a[6];
    inv[10] = a[0] * a[5] * a[15] - a[0] * a[7] * a[13] - a[4] * a[1] * a[15] + a[4] * a[3] * a[13] + a[12] * a[1] * a[7] - a[12] * a[3] * a[5];
    inv[14] = -a[0] * a[5] * a[14] + a[0] * a[6] * a[13] + a[4] * a[1] * a[14] - a[4] * a[2] * a[13] - a[12] * a[1] * a[6] + a[12] * a[2] * a[5];
    inv[3] = -a[1] * a[6] * a[11] + a[1] * a[7] * a[10] + a[5] * a[2] * a[11] - a[5] * a[3] * a[10] - a[9] * a[2] * a[7] + a[9] * a[3] * a[6];
    inv[7] = a[0] * a[6] * a[11] - a[0] * a[7] * a[10] - a[4] * a[2] * a[11] + a[4] * a[3] * a[10] + a[8] * a[2] * a[7] - a[8] * a[3] * a[6];
    inv[11] = -a[0] * a[5] * a[11] + a[0] * a[7] * a[9] + a[4] * a[1] * a[11] - a[4] * a[3] * a[9] - a[8] * a[1] * a[7] + a[8] * a[3] * a[5];
    inv[15] = a[0] * a[5] * a[10] - a[0] * a[6] * a[9] - a[4] * a[1] * a[10] + a[4] * a[2] * a[9] + a[8] * a[1] * a[6] - a[8] * a[2] * a[5];
    const double det = a[0] * inv[0] + a[1] * inv[4] + a[2] * inv[8] + a[3] * inv[12];
    if (det > -1e-30 && det < 1e-30) return false;
    for (int i = 0; i < 16; ++i) out[i] = inv[i] / det;
    return true;
}

// clip.z as a line of clip.w for this view-projection: z = q*w + b. The z and w columns of the matrix differ by the factor q in
// the three rows of the axes (the camera's translation is only in the fourth row), and the fourth row gives b. False when the
// w column is empty in those rows (not a perspective matrix).
inline bool TaaDepthLine(const float* vp, double* q, double* b) {
    int best = 0;
    double size = 0.0;
    for (int i = 0; i < 3; ++i) {
        const double w = (double)vp[i * 4 + 3], m = w < 0 ? -w : w;
        if (m > size) {
            size = m;
            best = i;
        }
    }
    if (size < 1e-12) return false;
    *q = (double)vp[best * 4 + 2] / (double)vp[best * 4 + 3];
    *b = (double)vp[14] - *q * (double)vp[15];
    return true;
}

// Four rows for the pixel shader: a pixel at (x, y) in normalised device coordinates whose depth is w was, in the frame
// before, at the clip position  w * (x*A + y*B + C) + D  with A = out[0..3], B = out[4..7], C = out[8..11], D = out[12..15].
// (clip now = w*(x, y, q, 1) + (0, 0, b, 0); world = clip now * inverse(vpNow); clip before = world * vpBefore.)
// False when this frame's matrix cannot be inverted or is not a perspective one: the frame then takes no history.
inline bool TaaReproject(const float* vpNow, const float* vpBefore, float* out) {
    double inv[16], q = 0.0, b = 0.0;
    if (!TaaInvert(vpNow, inv) || !TaaDepthLine(vpNow, &q, &b)) return false;
    double m[16];
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            double s = 0.0;
            for (int k = 0; k < 4; ++k) s += inv[i * 4 + k] * (double)vpBefore[k * 4 + j];
            m[i * 4 + j] = s;
        }
    for (int j = 0; j < 4; ++j) {
        out[j] = (float)m[j];
        out[4 + j] = (float)m[4 + j];
        out[8 + j] = (float)(q * m[8 + j] + m[12 + j]);
        out[12 + j] = (float)(b * m[8 + j]);
    }
    return true;
}

}  // namespace ufx
