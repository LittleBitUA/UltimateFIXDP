// The line icons of the interface, as strokes in a unit square: no picture files. IconCoverage gives how much of one pixel the
// icon covers; overlay.cpp makes a texture of it at the size it is drawn at.
#pragma once

namespace ufx {
namespace ui {

enum Icon { kIconSearch, kIconLeft, kIconRight, kIconArrow, kIconCheck, kIconClose, kIconUp, kIconDown, kIconBox, kIconCar, kIconSliders, kIconCamera, kIconDownload };

inline float IconRoot(float v) {
    float r;
#if defined(__i386__) || defined(__x86_64__)
    __asm__("fsqrt" : "=t"(r) : "0"(v));
#else
    r = __builtin_sqrtf(v);
#endif
    return r;
}

struct IconStroke {
    float x0, y0, x1, y1;
};

// 0..1: the share of the pixel (px, py) of a size x size picture that the icon covers.
inline float IconCoverage(int icon, int size, int px, int py) {
    static const IconStroke search[] = {{0.68f, 0.68f, 0.93f, 0.93f}};
    static const IconStroke left[] = {{0.68f, 0.08f, 0.30f, 0.50f}, {0.30f, 0.50f, 0.68f, 0.92f}};
    static const IconStroke right[] = {{0.32f, 0.08f, 0.70f, 0.50f}, {0.70f, 0.50f, 0.32f, 0.92f}};
    static const IconStroke arrow[] = {{0.05f, 0.50f, 0.93f, 0.50f}, {0.63f, 0.20f, 0.93f, 0.50f}, {0.93f, 0.50f, 0.63f, 0.80f}};
    static const IconStroke check[] = {{0.06f, 0.52f, 0.36f, 0.82f}, {0.36f, 0.82f, 0.94f, 0.20f}};
    static const IconStroke close[] = {{0.12f, 0.12f, 0.88f, 0.88f}, {0.88f, 0.12f, 0.12f, 0.88f}};
    static const IconStroke up[] = {{0.08f, 0.68f, 0.50f, 0.30f}, {0.50f, 0.30f, 0.92f, 0.68f}};
    static const IconStroke down[] = {{0.08f, 0.32f, 0.50f, 0.70f}, {0.50f, 0.70f, 0.92f, 0.32f}};
    static const IconStroke box[] = {{0.50f, 0.05f, 0.90f, 0.27f}, {0.90f, 0.27f, 0.90f, 0.73f}, {0.90f, 0.73f, 0.50f, 0.95f},
                                     {0.50f, 0.95f, 0.10f, 0.73f}, {0.10f, 0.73f, 0.10f, 0.27f}, {0.10f, 0.27f, 0.50f, 0.05f},
                                     {0.10f, 0.27f, 0.50f, 0.49f}, {0.50f, 0.49f, 0.90f, 0.27f}, {0.50f, 0.49f, 0.50f, 0.95f}};
    static const IconStroke car[] = {{0.040f, 0.720f, 0.040f, 0.520f}, {0.040f, 0.520f, 0.200f, 0.460f}, {0.200f, 0.460f, 0.330f, 0.240f},
                                     {0.330f, 0.240f, 0.680f, 0.240f}, {0.680f, 0.240f, 0.830f, 0.460f}, {0.830f, 0.460f, 0.960f, 0.520f},
                                     {0.960f, 0.520f, 0.960f, 0.720f}, {0.200f, 0.460f, 0.830f, 0.460f}, {0.510f, 0.240f, 0.510f, 0.460f},
                                     {0.040f, 0.720f, 0.160f, 0.720f}, {0.370f, 0.720f, 0.630f, 0.720f}, {0.840f, 0.720f, 0.960f, 0.720f},
                                     {0.370f, 0.720f, 0.350f, 0.782f}, {0.350f, 0.782f, 0.297f, 0.820f}, {0.297f, 0.820f, 0.233f, 0.820f},
                                     {0.233f, 0.820f, 0.180f, 0.782f}, {0.180f, 0.782f, 0.160f, 0.720f}, {0.160f, 0.720f, 0.180f, 0.658f},
                                     {0.180f, 0.658f, 0.233f, 0.620f}, {0.233f, 0.620f, 0.297f, 0.620f}, {0.297f, 0.620f, 0.350f, 0.658f},
                                     {0.350f, 0.658f, 0.370f, 0.720f}, {0.840f, 0.720f, 0.820f, 0.782f}, {0.820f, 0.782f, 0.767f, 0.820f},
                                     {0.767f, 0.820f, 0.703f, 0.820f}, {0.703f, 0.820f, 0.650f, 0.782f}, {0.650f, 0.782f, 0.630f, 0.720f},
                                     {0.630f, 0.720f, 0.650f, 0.658f}, {0.650f, 0.658f, 0.703f, 0.620f}, {0.703f, 0.620f, 0.767f, 0.620f},
                                     {0.767f, 0.620f, 0.820f, 0.658f}, {0.820f, 0.658f, 0.840f, 0.720f}};
    static const IconStroke sliders[] = {{0.125f, 0.292f, 0.500f, 0.292f}, {0.750f, 0.292f, 0.875f, 0.292f}, {0.125f, 0.708f, 0.250f, 0.708f},
                                 {0.500f, 0.708f, 0.875f, 0.708f}};
    static const IconStroke camera[] = {{0.125f, 0.312f, 0.292f, 0.312f}, {0.292f, 0.312f, 0.375f, 0.188f}, {0.375f, 0.188f, 0.625f, 0.188f},
                                 {0.625f, 0.188f, 0.708f, 0.312f}, {0.708f, 0.312f, 0.875f, 0.312f}, {0.875f, 0.312f, 0.875f, 0.812f},
                                 {0.875f, 0.812f, 0.125f, 0.812f}, {0.125f, 0.812f, 0.125f, 0.312f}};
    static const IconStroke download[] = {{0.500f, 0.167f, 0.500f, 0.625f}, {0.312f, 0.458f, 0.500f, 0.646f}, {0.688f, 0.458f, 0.500f, 0.646f},
                                 {0.167f, 0.833f, 0.833f, 0.833f}};
    struct Ring {
        float x, y, r;
    };
    static const Ring searchRing[] = {{0.410f, 0.410f, 0.320f}};
    static const Ring slidersRing[] = {{0.625f, 0.292f, 0.108f}, {0.375f, 0.708f, 0.108f}};
    static const Ring cameraRing[] = {{0.500f, 0.542f, 0.150f}};
    const Ring* ring = nullptr;
    int rings = 0;
    const IconStroke* s = search;
    int n = 1;
    float width = 0.105f;  // of the size
    switch (icon) {
        case kIconSearch: ring = searchRing, rings = 1; break;
        case kIconLeft: s = left, n = 2, width = 0.155f; break;
        case kIconRight: s = right, n = 2, width = 0.155f; break;
        case kIconArrow: s = arrow, n = 3; break;
        case kIconCheck: s = check, n = 2, width = 0.16f; break;
        case kIconClose: s = close, n = 2, width = 0.12f; break;
        case kIconUp: s = up, n = 2, width = 0.14f; break;
        case kIconDown: s = down, n = 2, width = 0.14f; break;
        case kIconBox: s = box, n = 9, width = 0.065f; break;
        case kIconCar: s = car, n = (int)(sizeof car / sizeof car[0]), width = 0.065f; break;
        case kIconSliders: s = sliders, n = 4, width = 0.075f, ring = slidersRing, rings = 2; break;
        case kIconCamera: s = camera, n = 8, width = 0.075f, ring = cameraRing, rings = 1; break;
        case kIconDownload: s = download, n = 4, width = 0.075f; break;
    }
    const float x = ((float)px + 0.5f) / (float)size, y = ((float)py + 0.5f) / (float)size;
    float best = 9.f;
    for (int i = 0; i < rings; ++i) {
        const float dx = x - ring[i].x, dy = y - ring[i].y;
        float d = IconRoot(dx * dx + dy * dy) - ring[i].r;
        if (d < 0.f) d = -d;
        if (d < best) best = d;
    }
    for (int i = 0; i < n; ++i) {
        const float vx = s[i].x1 - s[i].x0, vy = s[i].y1 - s[i].y0, wx = x - s[i].x0, wy = y - s[i].y0;
        float t = (wx * vx + wy * vy) / (vx * vx + vy * vy);
        t = t < 0.f ? 0.f : t > 1.f ? 1.f : t;
        const float dx = wx - vx * t, dy = wy - vy * t, d = IconRoot(dx * dx + dy * dy);
        if (d < best) best = d;
    }
    const float c = (width * 0.5f - best) * (float)size + 0.5f;
    return c < 0.f ? 0.f : c > 1.f ? 1.f : c;
}

}  // namespace ui
}  // namespace ufx
