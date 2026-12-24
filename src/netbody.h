// The players do not walk through each other. Portable, tested by tests/test_netbody.cpp.
//
// Each game stops only its own York, at the figures it shows; it never pushes him. So a figure that comes up to him (it is shown a
// little late, and its own game stops it at this York) moves nothing here, and nobody is pressed into a wall. A figure that stands
// in a doorway must not lock anybody in: York gets through after a second and a half of pressing against it.
#pragma once
#include <stdint.h>

namespace ufx {
namespace net {

struct BodyStop {
    static constexpr float kRoom = 7.f;      // between two middles; 10 units are about a metre
    static constexpr float kHigh = 14.f;     // one above the other by more than that: another floor
    static constexpr float kStride = 20.f;   // more in one update is no step: a teleport, a script
    static constexpr uint32_t kPressMs = 1500;
    uint32_t pressed = 0;
    bool through = false;

    static float Root(float v) {
        if (!(v > 1e-12f)) return 0.f;
        float r = v > 1.f ? v : 1.f;
        for (int i = 0; i < 24; ++i) r = 0.5f * (r + v / r);
        return r;
    }
    static float Flat(const float a[3], const float b[3]) {
        const float x = a[0] - b[0], z = a[2] - b[2];
        return Root(x * x + z * z);
    }
    // York goes from `from` to `to` in this update of `ms`; `to` is held back at the bodies (the height is never touched).
    // True = it was changed.
    bool Step(const float from[3], float to[3], const float (*body)[3], int count, uint32_t ms) {
        if (!(Flat(from, to) < kStride)) { pressed = 0; through = false; return false; }  // (also a place that is no number)
        bool near = false, held = false;
        const float wanted[2] = {to[0], to[2]};
        for (int pass = 0; pass < 3; ++pass) {
            bool again = false;
            for (int i = 0; i < count; ++i) {
                const float up = to[1] - body[i][1];
                if (!(up < kHigh && up > -kHigh)) continue;
                const float is = Flat(to, body[i]), was = Flat(from, body[i]);
                near = near || is < kRoom || was < kRoom;
                const float room = was < kRoom ? was : kRoom;  // inside already: any way but deeper
                if (!(is < room - 0.01f)) continue;
                held = again = true;
                if (pass == 2 || is < 0.05f) {  // between two of them, or straight at the middle: he stands
                    to[0] = from[0];
                    to[2] = from[2];
                } else {  // along the edge
                    to[0] = body[i][0] + (to[0] - body[i][0]) * (room / is);
                    to[2] = body[i][2] + (to[2] - body[i][2]) * (room / is);
                }
            }
            if (!again) break;
        }
        if (ms > 100) ms = 100;
        if (held) pressed += ms;
        else pressed = pressed > ms ? pressed - ms : 0;
        if (pressed >= kPressMs) through = true;
        if (!near) through = false;
        if (through) {
            to[0] = wanted[0];
            to[2] = wanted[1];
            pressed = 0;
            return false;
        }
        return held;
    }
};

}  // namespace net
}  // namespace ufx
