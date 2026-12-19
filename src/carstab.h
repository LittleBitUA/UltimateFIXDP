// The stability aid of the player's car (CarStability, issue 38), without any Windows dependency, so the host can test it.
//
// A car spins when its body turns faster than its path does: the difference of the two rates is how fast the slide angle (the
// angle between where the car points and where it goes) grows. Both rates come from the physics body before every step: the
// body's turn rate about the world's vertical, and the turn of the path from the change of the horizontal velocity between two
// calls. The slide angle is the sum of the difference over time; the sum fades (kCarStabFade), so an error cannot stay in it.
// The rate at which the slide may still grow shrinks to nothing as the angle nears the mode's limit, and turning back towards
// the path is never held. Only the body's turn rate is changed, only while it is over the allowed one, and only downwards: the rule never adds
// rotation and never turns it the other way.
//
// Lengths cancel out (the path's turn is a ratio of velocities), so the unit of the world does not matter. Both rates are about
// the same +Y axis with the same handedness: for a velocity turning about +Y at a rate w, dv/dt = (w * vz, 0, -w * vx).
#pragma once

namespace ufx {

constexpr float kCarStabFade = 8.0f;   // seconds for the summed slide angle to fade
constexpr float kCarStabFrom = 0.15f;  // share of the car's top speed below which nothing is done
constexpr float kCarStabFull = 0.35f;  // and from which the limits are the mode's own; looser in between
constexpr float kCarStabAngle[2] = {0.52f, 0.26f};  // mild, strong: the slide angle the body is held near, radians (30 and 15 degrees)
constexpr float kCarStabRate[2] = {1.2f, 0.7f};     // how fast the slide may grow while the angle is still small, radians/s

struct CarStab {
    bool known = false;  // the three numbers below are of the last call for the same car
    float vx = 0.f, vz = 0.f;  // the horizontal velocity then
    float units = 0.f;         // the frame delta that call ran with (1.0 = 1/60 s): how long the body has moved since
    float slide = 0.f;         // the summed slide angle, radians
};

struct CarStabOut {
    bool set;     // the body's turn rate has to be written
    float yaw;    // the rate to write
    float path;   // the path's turn rate, radians/s (0 when it could not be told)
    float slide;  // the summed slide angle after this call
    float most;   // the angle limit in force
};

// One call before a physics step. `mode` 0 = only measure (nothing is ever written), 1 = mild, 2 = strong; `vx`, `vz` the body's horizontal velocity, `yaw` its turn rate
// about +Y in radians/s, `ratio` the car's speed as a share of its top speed, `units` the frame delta of the coming step.
inline CarStabOut CarStabStep(CarStab& s, int mode, float vx, float vz, float yaw, float ratio, float units) {
    CarStabOut out = {false, yaw, 0.f, 0.f, 0.f};
    const bool known = s.known && s.units > 0.f;
    const float wasX = s.vx, wasZ = s.vz, since = s.units / 60.f;
    s.known = true;
    s.vx = vx;
    s.vz = vz;
    s.units = units;
    if (!known || !(ratio >= kCarStabFrom)) {  // the first call, too slow, or not a number
        s.slide = 0.f;
        return out;
    }
    const float dot = wasX * vx + wasZ * vz;
    const float cross = wasZ * vx - wasX * vz;
    const float size = cross < 0.f ? -cross : cross;
    if (!(dot > 1e-4f) || size > 0.25f * dot) {  // standing, or the velocity jumped (a hit): the sum starts again
        s.slide = 0.f;
        return out;
    }
    out.path = cross / dot / since;  // the tangent is the angle for anything this small
    const float growth = yaw - out.path;
    float keep = 1.f - since / kCarStabFade;
    if (keep < 0.f) keep = 0.f;
    float slide = s.slide * keep + growth * since;
    if (slide > 1.5f) slide = 1.5f;
    if (slide < -1.5f) slide = -1.5f;
    s.slide = out.slide = slide;
    if (mode <= 0) return out;
    float in = (ratio - kCarStabFrom) / (kCarStabFull - kCarStabFrom);  // the aid comes in gradually over the low speeds
    if (in > 1.f) in = 1.f;
    if (in < 0.05f) in = 0.05f;
    const int m = mode >= 2 ? 1 : 0;
    out.most = kCarStabAngle[m] / in;
    const float away = slide < 0.f ? -slide : slide;
    float room = 1.f - away / out.most;  // below zero past the limit: the body may then be slowed to a little under the path's rate
    if (room < -0.25f) room = -0.25f;
    const float allowed = kCarStabRate[m] / in * room;
    float wanted = growth;
    if (slide >= 0.f && wanted > allowed) wanted = allowed;
    if (slide <= 0.f && wanted < -allowed) wanted = -allowed;
    if (wanted == growth) return out;
    // The aid only ever takes rotation off the body: the rate it writes lies between the body's own and zero. Without this
    // the rule made the body chase a path that turned faster than the body did (0.8.26: a player's log shows a body turning
    // at 1.2 rad/s sent to 5.3 because its path turned at 6.3), which is the opposite of holding it.
    float to = out.path + wanted;
    if (yaw >= 0.f) {
        if (to > yaw) to = yaw;
        if (to < 0.f) to = 0.f;
    } else {
        if (to < yaw) to = yaw;
        if (to > 0.f) to = 0.f;
    }
    if (to == yaw) return out;
    out.set = true;
    out.yaw = to;
    return out;
}

}  // namespace ufx
