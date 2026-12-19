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

// ---- A record of the car around a sudden turn (CarLog, issue 38). The last steps of the car are kept; when the body's turn
// rate jumps, a few more steps are taken and then the whole stretch is due for the log, so that the steps before and after the
// jump can be read side by side. It only reads the car.
constexpr int kCarRecSteps = 16;        // steps kept
constexpr int kCarRecAfter = 5;         // steps taken after the jump before the record is due
constexpr int kCarRecGap = 120;         // steps after a record in which no new one starts
constexpr int kCarRecWheels = 4;
constexpr float kCarRecJump = 1.0f;     // a change of the turn rate in one step that counts as a jump, radians/s
constexpr float kCarRecFast = 5.0f;     // and a turn rate that counts as one when it is first passed

struct CarRecWheel {
    bool on;       // the wheel reported a contact
    int material;  // the material of what it stands on
    float force, sideSlip, alongSlip, sideImpulse, alongImpulse, travel;  // as the physics library reports them
    float spin;    // the wheel's own turn rate about its axle
};
struct CarRecStep {
    float v[3], w[3];  // the body's velocity and turn rate
    float ratio, units, steer;
    float sideHold;  // the share of the game's sideways tyre force the two-wheel rule left for this step (1 = all of it)
    unsigned flags;
    int wheels;
    CarRecWheel wheel[kCarRecWheels];
};
struct CarRec {
    CarRecStep step[kCarRecSteps];
    int count = 0, next = 0;  // how many are kept, and where the next one goes
    int wait = 0;             // steps still to take before the record is due (0 = no jump seen)
    int quiet = 0;            // steps in which a jump does not start a record
    int jumpAgo = 0;          // when a record is due: how many steps back the jump was
    bool known = false;
    float yaw = 0.f;          // the turn rate of the step before
};

// Adds one step. True when a record is due: then CarRecAt(r, 0..r.count-1) are the kept steps, oldest first, and the jump is
// the step r.count - 1 - r.jumpAgo.
inline bool CarRecAdd(CarRec& r, const CarRecStep& s) {
    const float yaw = s.w[1];
    bool jump = false;
    if (r.known && s.ratio >= kCarStabFrom) {
        float change = yaw - r.yaw;
        if (change < 0.f) change = -change;
        const float now = yaw < 0.f ? -yaw : yaw, was = r.yaw < 0.f ? -r.yaw : r.yaw;
        jump = change >= kCarRecJump || (now >= kCarRecFast && was < kCarRecFast);  // both false for a NaN
    }
    r.known = true;
    r.yaw = yaw;
    r.step[r.next] = s;
    r.next = (r.next + 1) % kCarRecSteps;
    if (r.count < kCarRecSteps) ++r.count;
    if (r.wait > 0) {
        if (--r.wait > 0) return false;
        r.quiet = kCarRecGap;
        r.jumpAgo = kCarRecAfter;
        return true;
    }
    if (r.quiet > 0) {
        --r.quiet;
        return false;
    }
    if (jump) r.wait = kCarRecAfter;
    return false;
}
inline const CarRecStep& CarRecAt(const CarRec& r, int i) {
    return r.step[(r.next - r.count + i + 2 * kCarRecSteps) % kCarRecSteps];
}

// ---- Sideways tyre force while the car is not standing on its wheels (CarTwoWheelGrip, issue 38).
//
// A player's record of ten spins (0.8.28, the game's own settings) shows what goes before each: in nine of ten at least two
// wheels are in the air, the car rides on the outer pair or on one wheel or is tumbling, and the wheel that still touches
// passes on a sideways force far beyond its load. Measured ceiling of that force: about 240 times the load for one pair of
// wheels (five steps of one record with a slip of 166 to 227 units/s give 228 to 276); a wheel that carried a twelfth of the car's weight
// turned the whole car's velocity by 16 units/s in one step. With four wheels on the ground the same grip per load is what
// the game's handling is made of, so it is left alone there. The rule: while fewer than three wheels carry load, the
// sideways force scale of the tyres goes down to a floor in three steps; when three or more carry load again, it comes back
// by a constant factor per step over twenty steps (a third of a second), so a wheel that lands does not grab at once. The
// scale is only ever lowered: the result is between the floor and 1, which the tyre hook multiplies the game's number by.
constexpr int kCarGroundWheels = 3;      // with this many loaded wheels the game's force stands
constexpr int kCarGroundFallSteps = 3;   // steps from the game's force down to the floor
constexpr int kCarGroundRiseSteps = 20;  // steps from the floor back to the game's force
constexpr float kCarGroundFloorLeast = 0.01f;
constexpr float kCarLoadPerMass = 0.5f;  // a wheel carries load when its force is above the car's mass times this (about 4 % of
                                         // its share of the weight: the measured gravity is 49.8 units/s^2)

struct CarGround {
    float k = 1.f;  // the share of the game's sideways force scale in use
};

// The option's levels as the floor in % of the game's force: 0 = off, 1 = mild, 2 = medium, 3 = strong. At the measured ceiling
// (240 and about 430 times the load for the two pairs of wheels) they leave about 24 / 43, 7 / 13 and 2.4 / 4.3 times the load.
inline int CarGroundPercent(int level) {
    return level == 1 ? 10 : level == 2 ? 3 : level == 3 ? 1 : 100;
}

// The n-th root of x (0 < x <= 1) without the C library: bisection on y^n = x.
inline float CarGroundRoot(float x, int n) {
    float lo = 0.f, hi = 1.f;
    for (int i = 0; i < 30; ++i) {
        const float mid = (lo + hi) * 0.5f;
        float p = 1.f;
        for (int j = 0; j < n; ++j) p *= mid;
        if (p < x) lo = mid; else hi = mid;
    }
    return (lo + hi) * 0.5f;
}

// One call of the car's control. `loaded`: wheels that carry load, of `wheels`; `floor`: the share kept on two wheels or fewer
// (1 = the rule is off); `units`: the length of the step (1 = 1/60 s). Returns the share to use, always in [floor, 1].
inline float CarGroundStep(CarGround& g, int loaded, int wheels, float floor, float units) {
    if (!(floor < 1.f) || wheels != 4) {  // off (also a NaN), or not a four-wheeled car
        g.k = 1.f;
        return 1.f;
    }
    if (floor < kCarGroundFloorLeast) floor = kCarGroundFloorLeast;
    int steps = units > 0.f && units < 100.f ? (int)(units + 0.5f) : 1;
    if (steps < 1) steps = 1;
    if (steps > 4) steps = 4;
    if (!(g.k >= floor && g.k <= 1.f)) g.k = 1.f;  // also a NaN
    const float fall = CarGroundRoot(floor, kCarGroundFallSteps), rise = 1.f / CarGroundRoot(floor, kCarGroundRiseSteps);
    for (int i = 0; i < steps; ++i) g.k *= loaded >= kCarGroundWheels ? rise : fall;
    if (g.k < floor) g.k = floor;
    if (g.k > 1.f) g.k = 1.f;
    return g.k;
}

// ---- Keeping the car on its wheels: a lower mass centre and a push down (CarMassCentre, CarDownforce, issue 38).
//
// A player's log of 0.8.29 counted the wheels that carry load in every step of ordinary driving: all four in only 63 to 72 %
// of the steps, three in 10 to 15 %, two or fewer in the rest. His ten records add what follows: the car corners on the outer
// pair with the inner pair in the air, leaves the road with all four in the air, and three of the ten sudden turns are the car
// hitting something while it is in that state (the velocity changes by 128 to 426 units/s within one step, where its wheels
// could have given 3 to 18 at their measured ceiling). So the trouble starts before any tyre rule can act: the car does not
// stay on its wheels.
// The game has two levers of its own against that, both in the player's driving function (FUN_00555B50), and these options
// add to them with the same library calls:
//  - It sets the height of the body's mass centre in every call (00556F9D in ordinary driving, 00556B63 and 00556DB7 with
//    the hand brake): the model's height minus 0.006 for each unit/s of speed, so up to 3.3 units lower at the top speed of
//    550. CarMassCentre puts it a fixed distance lower still, right after the game has set its own, so the tyres' sideways
//    force leans the car less and the inner wheels keep their load longer.
//  - It pushes the body down with 10000 (a fifth of the weight) while the hand brake is on (00556BCB, 00556E1F), and not at
//    all in ordinary driving. CarDownforce adds a push straight down that grows with the square of the speed and is a set
//    share of the car's weight at the top speed: nothing at rest, so the car stands as the game left it.
// Both are constants of the option's level: nothing is fed back from the car's motion.
constexpr float kCarGravity = 49.8f;  // units/s^2, measured in the player's records (0.83 units/s per step of 1/60 s)

// CarMassCentre's levels in world units (about ten to a metre): 0 = the game's height.
inline float CarCentreDrop(int level) {
    return level == 1 ? 1.f : level == 2 ? 2.f : level == 3 ? 3.f : 0.f;
}

struct CarCentre {
    bool has = false;  // the body holds a height the mod set
    float mine = 0.f;  // that height (the caller stores what the body reports after the set)
    float game = 0.f;  // the height the game set last
    float drop = 0.f;  // the distance `mine` was made with
};

// After the game's control of the car. `now`: the mass centre's height the body reports. The game sets its own height in
// every call, so a height that is not the mod's last one is the game's, and the result is that minus `drop`. A height that
// still is the mod's last one means the game did not set it in this call: nothing is done then (the drop is never applied
// twice), unless the option's level changed or went off, in which case the result is made from the game's last height again
// (with the option off that gives the game's height back). Returns whether `*set` is to be given to the body.
inline bool CarCentreStep(CarCentre& s, float now, float drop, float* set) {
    if (!(now > -1000.f && now < 1000.f)) {  // not a height (also a NaN)
        s.has = false;
        return false;
    }
    if (!(drop > 0.f)) drop = 0.f;  // off (also a NaN)
    if (drop > 3.f) drop = 3.f;
    const bool mine = s.has && now == s.mine;
    if (mine && drop == s.drop) return false;
    if (!mine) s.game = now;
    if (drop == 0.f) {
        s.has = false;
        if (!mine) return false;  // the game's height is in the body already
        *set = s.game;
        return true;
    }
    *set = s.game - drop;
    s.mine = *set;
    s.drop = drop;
    s.has = true;
    return true;
}

// CarDownforce's levels as the share of the car's weight pushed down at the top speed: 0 = off.
inline float CarPressShare(int level) {
    return level == 1 ? 0.25f : level == 2 ? 0.5f : level == 3 ? 1.f : 0.f;
}

// The push down in the library's force units for a car of `mass` at `ratio` of its top speed: never negative, never above
// `share` of the weight, zero for numbers that cannot be a car's.
inline float CarPressForce(float share, float mass, float ratio) {
    if (!(share > 0.f) || !(mass > 1.f && mass < 1e7f) || !(ratio > 0.f)) return 0.f;
    if (share > 1.f) share = 1.f;
    if (ratio > 1.f) ratio = 1.f;
    return share * mass * kCarGravity * ratio * ratio;
}

}  // namespace ufx
