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

// Two Yorks at one spot (a scene has put both where it needs its one): the one with the higher number walks out of the other, a
// little in every update, as a wish the walls still decide about. Where he does not get out, he tries another way.
struct StepAside {
    static constexpr float kIn = 5.f, kOut = 8.f, kPace = 24.f;  // units; units a second
    static constexpr uint32_t kTryMs = 1200;
    bool on = false;
    float dir[2] = {};
    uint32_t since = 0;
    // `add` = what to add to York's place in this update of `ms`. False = nothing.
    bool Step(const float me[3], const float his[3], float yawSin, float yawCos, uint32_t now, uint32_t ms, float add[2]) {
        const float x = me[0] - his[0], z = me[2] - his[2], up = me[1] - his[1], d = BodyStop::Flat(me, his);
        const bool level = up < BodyStop::kHigh && up > -BodyStop::kHigh && x * x + z * z < 1.0e6f;  // (false for what is no number)
        if (!level || !(d < (on ? kOut : kIn))) { on = false; return false; }
        if (!on) {
            on = true;
            since = now;
            const bool away = d >= 1.f;  // of two in the very same place there is no "away": to his side then
            dir[0] = away ? x / d : yawCos;
            dir[1] = away ? z / d : -yawSin;
        } else if (now - since > kTryMs) {
            since = now;
            const float was = dir[0];
            dir[0] = dir[1];
            dir[1] = -was;
        }
        const float go = kPace * (float)(ms > 100 ? 100 : ms) / 1000.f;
        add[0] = dir[0] * go;
        add[1] = dir[1] * go;
        return true;
    }
};

// A way that another player's game has barred (it runs his fight, this York stands before it): when York has stood close to it for a
// while and that player is behind it, York is let through to him.
struct BarredWay {
    static constexpr float kClose = 22.f, kFar = 600.f;
    static constexpr uint32_t kStandMs = 1500;
    uint32_t since = 0;
    static bool Behind(const float me[3], const float bar[3], const float his[3]) {  // the bar is between them
        const float a = me[0] - bar[0], b = me[2] - bar[2], c = his[0] - bar[0], d = his[2] - bar[2];
        const float dy = me[1] - bar[1];
        return a * a + b * b < kClose * kClose && dy < 30.f && dy > -30.f && c * c + d * d < kFar * kFar && a * c + b * d < 0.f;
    }
    bool Look(bool behind, uint32_t now) {
        if (!behind) { since = 0; return false; }
        if (!since) { since = now ? now : 1u; return false; }
        return now - since >= kStandMs;
    }
};

}  // namespace net
}  // namespace ufx
