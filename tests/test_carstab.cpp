// Host test of the car stability rule (src/carstab.h) on a single-track car model with tyres that saturate. The model is not
// the game's car: it only has the same kind of behaviour (it corners, and it spins when the rear tyres lose grip for a moment),
// which is enough to check the signs, the limits and that a car driven within its grip is left alone.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

#include "carstab.h"

using namespace ufx;

namespace {
int g_failed = 0;
void Check(bool ok, const char* what, double got) {
    if (ok) return;
    ++g_failed;
    std::printf("FAILED: %s (got %g)\n", what, got);
}

struct Car {
    double psi = 0, vy = 0, r = 0;  // heading about +Y, sideways speed in the body's frame, turn rate
};

struct Run {
    int held = 0;         // calls in which the rule changed the turn rate
    double slide = 0;     // largest slide angle, radians
    double peakYaw = 0;   // largest turn rate, radians/s
    double turned = 0;    // heading at the end
    double sumSlide = 0;  // the rule's own estimate at the end
};

constexpr double kMass = 1400, kInertia = 2200, kFront = 1.2, kRear = 1.4, kTop = 33.0;

double Tyre(double slip, double load, double grip) { return grip * load * std::sin(1.4 * std::atan(10.0 * slip)); }

// `steer(t)` in radians, `rearGrip(t)` the rear tyres' grip (1 = full); `mode` 0 = no aid; `units` the frame delta per call.
template <class Steer, class Grip>
Run Drive(int mode, double speed, double seconds, double units, Steer steer, Grip rearGrip, bool mirror = false) {
    Car car;
    CarStab st;
    Run run;
    const double frame = units / 60.0, dt = 1.0 / 600.0;
    const int inner = (int)std::lround(frame / dt);
    for (double t = 0; t < seconds; t += frame) {
        // world velocity: forward (sin psi, cos psi), left (cos psi, -sin psi) in (x, z)
        const double vx = speed * std::sin(car.psi) + car.vy * std::cos(car.psi);
        const double vz = speed * std::cos(car.psi) - car.vy * std::sin(car.psi);
        if (mode) {
            const CarStabOut out = CarStabStep(st, mode, (float)vx, (float)vz, (float)car.r, (float)(speed / kTop), (float)units);
            if (out.set) {
                car.r = out.yaw;
                ++run.held;
            }
            run.sumSlide = out.slide;
        }
        for (int i = 0; i < inner; ++i) {
            const double now = t + i * dt;
            const double d = (mirror ? -1.0 : 1.0) * steer(now);
            const double slipF = d - std::atan2(car.vy + kFront * car.r, speed);
            const double slipR = -std::atan2(car.vy - kRear * car.r, speed);
            const double loadF = kMass * 9.81 * kRear / (kFront + kRear), loadR = kMass * 9.81 * kFront / (kFront + kRear);
            const double forceF = Tyre(slipF, loadF, 1.0), forceR = Tyre(slipR, loadR, rearGrip(now));
            car.vy += ((forceF + forceR) / kMass - speed * car.r) * dt;
            car.r += (kFront * forceF - kRear * forceR) / kInertia * dt;
            car.psi += car.r * dt;
            const double slide = std::fabs(std::atan2(car.vy, speed));
            if (slide > run.slide) run.slide = slide;
            if (std::fabs(car.r) > run.peakYaw) run.peakYaw = std::fabs(car.r);
        }
    }
    run.turned = car.psi;
    return run;
}

double Full(double) { return 1.0; }
}  // namespace

int main() {
    // 1. A steady turn within the grip: the body and the path turn together, the rule has nothing to do. A wrong sign anywhere
    //    would read the turn as a slide twice its size and hold it at once.
    for (int mode = 1; mode <= 2; ++mode)
        for (double units : {0.5, 1.0, 2.0}) {
            const Run a = Drive(mode, 25.0, 6.0, units, [](double) { return 0.03; }, Full);
            const Run free = Drive(0, 25.0, 6.0, units, [](double) { return 0.03; }, Full);
            Check(a.held == 0, "a steady turn is left alone", a.held);
            Check(std::fabs(a.turned - free.turned) < 1e-6, "a steady turn ends at the same heading", a.turned - free.turned);
            Check(free.turned > 1.0, "the model does turn", free.turned);
        }
    // 2. A quick lane change within the grip (the wheel swung both ways in a second): left alone in the mild mode, and in the
    //    strong mode the car still turns as hard.
    {
        auto swing = [](double t) { return t < 1.0 ? 0.05 * std::sin(6.2831853 * t) : 0.0; };
        const Run free = Drive(0, 25.0, 3.0, 1.0, swing, Full);
        const Run mild = Drive(1, 25.0, 3.0, 1.0, swing, Full);
        const Run strong = Drive(2, 25.0, 3.0, 1.0, swing, Full);
        Check(free.slide < 0.1, "the lane change is within the grip", free.slide);
        Check(mild.held == 0, "mild leaves a lane change alone", mild.held);
        Check(strong.peakYaw > 0.9 * free.peakYaw, "strong still lets the car turn in a lane change", strong.peakYaw / free.peakYaw);
    }
    // 3. The spin: in a turn the rear tyres lose three quarters of their grip for 0.4 s (a bump). Without the aid the car
    //    comes round; with it the slide stays near the mode's angle, to either side, at any frame rate.
    for (double units : {0.5, 1.0, 2.0})
        for (int side = 0; side < 2; ++side) {
            auto turn = [](double) { return 0.04; };
            auto bump = [](double t) { return t > 2.0 && t < 2.4 ? 0.25 : 1.0; };
            const Run free = Drive(0, 28.0, 6.0, units, turn, bump, side == 1);
            const Run mild = Drive(1, 28.0, 6.0, units, turn, bump, side == 1);
            const Run strong = Drive(2, 28.0, 6.0, units, turn, bump, side == 1);
            Check(free.slide > 1.2, "without the aid the model spins", free.slide);
            Check(mild.held > 0 && strong.held > 0, "the aid acts on a spin", mild.held);
            std::printf("  spin, delta %.1f, side %d: slide without the aid %.2f rad, mild %.2f, strong %.2f\n", units, side, free.slide, mild.slide,
                        strong.slide);
            Check(mild.slide < 0.75, "mild holds the slide (limit 0.52 plus the fade)", mild.slide);
            Check(strong.slide < 0.45, "strong holds the slide (limit 0.26 plus the fade)", strong.slide);
            Check(strong.slide < mild.slide, "strong holds tighter than mild", strong.slide - mild.slide);
        }
    // 4. Below the speed threshold nothing is done, whatever the car does.
    {
        auto bump = [](double t) { return t > 1.0 && t < 1.6 ? 0.1 : 1.0; };
        const Run slow = Drive(2, 4.0, 4.0, 1.0, [](double) { return 0.5; }, bump);
        Check(slow.held == 0, "nothing below 15 % of the top speed", slow.held);
    }
    // 5. The rule itself: a first call, a standing car and a jump of the velocity never write; the sum starts again.
    {
        CarStab s;
        CarStabOut o = CarStabStep(s, 2, 0.f, 20.f, 5.f, 0.8f, 1.f);
        Check(!o.set && s.slide == 0.f, "the first call writes nothing", o.set);
        float yaw = 5.f;  // a straight path, and the tyres keep adding 0.1 rad/s to the body's turn in every step (6 rad/s2)
        for (int i = 0; i < 240; ++i) {
            o = CarStabStep(s, 2, 0.f, 20.f, yaw, 0.8f, 1.f);
            yaw = o.yaw + 0.1f;
        }
        Check(o.set && o.yaw == 0.f, "a body spinning on a straight path is stopped, not turned the other way", o.yaw);
        // the rule cannot turn the body back, so what the tyres add in each step still counts: 0.1 rad/s for 4 s, less the fade
        Check(s.slide > 0.2f && s.slide < 0.5f, "past the limit the slide grows only by what the tyres add in a step", s.slide);
        o = CarStabStep(s, 2, 0.f, 20.f, -5.f, 0.8f, 1.f);
        Check(!o.set, "turning back towards the path is never held", o.set);
        o = CarStabStep(s, 2, 20.f, 0.f, 5.f, 0.8f, 1.f);  // the velocity turned 90 degrees in one call: a hit
        Check(!o.set && s.slide == 0.f, "a jump of the velocity starts the sum again", s.slide);
        o = CarStabStep(s, 2, 0.f, 0.f, 5.f, 0.8f, 1.f);
        o = CarStabStep(s, 2, 0.f, 0.f, 5.f, 0.8f, 1.f);
        Check(!o.set && s.slide == 0.f, "a standing body is left alone", o.set);
        const float nan = std::nanf("");
        o = CarStabStep(s, 2, 0.f, 20.f, 5.f, nan, 1.f);
        Check(!o.set, "a speed that is not a number is left alone", o.set);
    }
    // 6. Both sides alike: the mirrored call gives the mirrored answer.
    {
        CarStab a, b;
        CarStabOut oa = {}, ob = {};
        for (int i = 0; i < 20; ++i) {
            const float ang = 0.01f * (float)i;
            oa = CarStabStep(a, 1, 20.f * std::sin(ang), 20.f * std::cos(ang), 4.f, 0.9f, 1.f);
            ob = CarStabStep(b, 1, -20.f * std::sin(ang), 20.f * std::cos(ang), -4.f, 0.9f, 1.f);
        }
        Check(oa.set && ob.set && std::fabs(oa.yaw + ob.yaw) < 1e-4f, "left and right are treated alike", oa.yaw + ob.yaw);
        Check(std::fabs(oa.path - 0.6f) < 0.01f, "the path's turn rate is read right (0.01 rad per 1/60 s)", oa.path);
    }
    // 7. The fault of 0.8.26, from a player's log: the path turned at 6.3 rad/s, the body at 1.2 the same way, and the rule sent
    //    the body to 5.3. A path that turns faster than the body is not a spin: nothing may be written.
    {
        CarStab s;
        CarStabOut o = CarStabStep(s, 1, 0.f, 20.f, 1.233f, 0.54f, 1.f);
        const float ang = 6.305f / 60.f;
        o = CarStabStep(s, 1, 20.f * std::sin(ang), 20.f * std::cos(ang), 1.233f, 0.54f, 1.f);
        Check(std::fabs(o.path - 6.305f) < 0.05f, "the logged path rate is reproduced", o.path);
        Check(!o.set, "a path turning faster than the body is left alone", o.yaw);
    }
    //    And with mode 0 the rule only measures: the same spin as in 5 is summed up and nothing is written.
    {
        CarStab s;
        CarStabOut o = {};
        for (int i = 0; i < 60; ++i) o = CarStabStep(s, 0, 0.f, 20.f, 5.f, 0.8f, 1.f);
        Check(!o.set && o.slide > 1.4f, "mode 0 measures and never writes", o.slide);
    }
    // 8. Whatever comes in, the rate written is between the body's own and zero.
    {
        unsigned seed = 12345;
        auto next = [&seed]() {
            seed = seed * 1664525u + 1013904223u;
            return (float)(seed >> 8) / 16777216.0f * 2.f - 1.f;  // -1..1
        };
        CarStab s;
        float heading = 0.f;
        int written = 0;
        for (int i = 0; i < 200000; ++i) {
            heading += next() * 0.12f;
            const float yaw = next() * 6.f, ratio = 0.1f + (next() + 1.f) * 0.5f;
            const CarStabOut o = CarStabStep(s, 1 + (i & 1), 20.f * std::sin(heading), 20.f * std::cos(heading), yaw, ratio, (i % 3) ? 1.f : 2.f);
            if (!o.set) continue;
            ++written;
            const bool inside = yaw >= 0.f ? (o.yaw >= 0.f && o.yaw < yaw) : (o.yaw <= 0.f && o.yaw > yaw);
            if (!inside) {
                Check(false, "the rule only takes rotation off", o.yaw);
                break;
            }
        }
        Check(written > 1000, "the random run does exercise the rule", written);
    }
    // 9. The record around a jump of the turn rate: nothing for smooth driving, one record five steps after a jump with the
    // jump at its place, the steps oldest first, no second record straight after, nothing at low speed.
    {
        auto step = [](float yaw, float ratio, float mark) {
            CarRecStep s = {};
            s.w[1] = yaw;
            s.ratio = ratio;
            s.units = mark;  // only a label here
            return s;
        };
        CarRec r;
        int due = 0;
        for (int i = 0; i < 400; ++i) due += CarRecAdd(r, step(2.5f * std::sin(i * 0.05f), 0.6f, (float)i)) ? 1 : 0;
        Check(due == 0, "a slalom's turn rate starts no record", (float)due);
        CarRec one;
        int at = -1;
        for (int i = 380; i < 420; ++i) {
            const float yaw = i < 405 ? 0.5f : 6.0f;  // the jump is step 405
            if (CarRecAdd(one, step(yaw, 0.6f, (float)i)) && at < 0) at = i;
        }
        Check(at == 410, "the record is due five steps after the jump", (float)at);
        // (the ring has moved on since: take a fresh one to look inside)
        CarRec q;
        bool got = false;
        for (int i = 0; i < 40 && !got; ++i) got = CarRecAdd(q, step(i < 30 ? 0.2f : -4.0f, 0.5f, (float)i));
        Check(got && q.count == kCarRecSteps, "a record holds the kept steps", (float)q.count);
        Check(CarRecAt(q, 0).units == 20.f && CarRecAt(q, q.count - 1).units == 35.f, "oldest first, newest last", CarRecAt(q, 0).units);
        Check(CarRecAt(q, q.count - 1 - q.jumpAgo).units == 30.f, "the jump is where the record says", CarRecAt(q, q.count - 1 - q.jumpAgo).units);
        int more = 0;
        for (int i = 40; i < 40 + kCarRecGap - 10; ++i) more += CarRecAdd(q, step((i & 1) ? 7.f : -7.f, 0.5f, (float)i)) ? 1 : 0;
        Check(more == 0, "no second record straight after the first", (float)more);
        for (int i = 0; i < 40; ++i) more += CarRecAdd(q, step((i & 1) ? 7.f : -7.f, 0.5f, 0.f)) ? 1 : 0;
        Check(more == 1, "and one again after the gap", (float)more);
        CarRec slow;
        int low = 0;
        for (int i = 0; i < 60; ++i) low += CarRecAdd(slow, step((i & 1) ? 7.f : -7.f, 0.05f, 0.f)) ? 1 : 0;
        Check(low == 0, "nothing below the speed limit", (float)low);
        CarRec few;
        bool early = false;
        early = CarRecAdd(few, step(0.f, 0.5f, 0.f));
        early = CarRecAdd(few, step(6.f, 0.5f, 1.f)) || early;
        int n = 0;
        for (int i = 2; i < 8 && !early; ++i) {
            early = CarRecAdd(few, step(6.f, 0.5f, (float)i));
            n = few.count;
        }
        Check(early && n == 7 && CarRecAt(few, 0).units == 0.f, "a record right after the start holds only what was seen", (float)n);
        const float nan = std::nanf("");
        CarRec bad;
        int nans = 0;
        for (int i = 0; i < 40; ++i) nans += CarRecAdd(bad, step(nan, 0.5f, 0.f)) ? 1 : 0;
        Check(nans == 0, "a NaN turn rate starts nothing", (float)nans);
    }
    // 10. The sideways force while the car is off its wheels: untouched on four or three wheels, down to the floor in three
    // steps on two, back over twenty steps and never at once, never outside [floor, 1], off for anything but four wheels.
    {
        for (int level = 1; level <= 3; ++level) {
            const float floor = (float)CarGroundPercent(level) / 100.f;
            CarGround g;
            float least = 1.f;
            for (int i = 0; i < 300; ++i) least = std::fmin(least, CarGroundStep(g, (i % 7) ? 4 : 3, 4, floor, 1.f));
            Check(least == 1.f, "four and three loaded wheels keep the game's force", least);
            float k = 1.f;
            for (int i = 0; i < kCarGroundFallSteps; ++i) k = CarGroundStep(g, 2, 4, floor, 1.f);
            Check(k <= floor * 1.02f && k >= floor, "on two wheels the force is at the floor after three steps", k);
            for (int i = 0; i < 200; ++i) k = std::fmin(k, CarGroundStep(g, i % 3, 4, floor, 1.f));
            Check(k >= floor, "and never under the floor", k);
            float prev = CarGroundStep(g, 0, 4, floor, 1.f), after1 = 0.f, after10 = 0.f;
            bool rising = true;
            int back = -1;
            for (int i = 1; i <= 40; ++i) {
                const float now = CarGroundStep(g, 4, 4, floor, 1.f);
                if (now < prev || now > 1.f) rising = false;
                if (i == 1) after1 = now;
                if (i == 10) after10 = now;
                if (now >= 1.f && back < 0) back = i;
                prev = now;
            }
            Check(rising, "the force comes back without a step down and never above the game's", prev);
            Check(after1 < floor * 1.6f, "a wheel that lands does not get the game's force at once", after1);
            Check(after10 < 0.35f, "half way back the force is still well below the game's", after10);
            Check(back >= kCarGroundRiseSteps - 1 && back <= kCarGroundRiseSteps + 1, "and is the game's again after twenty steps", (float)back);
        }
        CarGround f;
        float most = 0.f;
        for (int i = 0; i < 200; ++i) most = std::fmax(most, CarGroundStep(f, (i & 1) ? 4 : 2, 4, 0.03f, 1.f));
        float late = 0.f;
        for (int i = 0; i < 20; ++i) late = std::fmax(late, CarGroundStep(f, (i & 1) ? 4 : 2, 4, 0.03f, 1.f));
        Check(late < 0.05f, "wheels that touch every other step do not bring the force back", late);
        CarGround off;
        Check(CarGroundStep(off, 0, 4, 1.f, 1.f) == 1.f && CarGroundStep(off, 0, 4, 1.5f, 1.f) == 1.f, "floor 100 % is off", off.k);
        Check(CarGroundStep(off, 0, 2, 0.01f, 1.f) == 1.f && CarGroundStep(off, 0, 6, 0.01f, 1.f) == 1.f, "not a four-wheeled car: off", off.k);
        const float nan = std::nanf("");
        Check(CarGroundStep(off, 0, 4, nan, 1.f) == 1.f, "a NaN floor is off", off.k);
        CarGround odd;
        bool sane = true;
        const float lens[6] = {nan, -1.f, 0.f, 1e9f, 0.3f, 2.f};
        for (int i = 0; i < 60; ++i) {
            const float k = CarGroundStep(odd, i % 5, 4, 0.01f, lens[i % 6]);
            if (!(k >= 0.01f && k <= 1.f)) sane = false;
        }
        Check(sane, "odd step lengths keep the share inside its bounds", odd.k);
        odd.k = nan;
        const float fixed = CarGroundStep(odd, 4, 4, 0.01f, 1.f);
        Check(fixed == 1.f, "a NaN state is the game's force again", fixed);
        CarGround two;
        const float one = CarGroundStep(two, 1, 4, 0.01f, 2.f);
        CarGround ref;
        CarGroundStep(ref, 1, 4, 0.01f, 1.f);
        const float twice = CarGroundStep(ref, 1, 4, 0.01f, 1.f);
        Check(std::fabs(one - twice) < 1e-5f, "a step of two units counts as two steps", one);
        Check(CarGroundPercent(0) == 100 && CarGroundPercent(1) == 10 && CarGroundPercent(2) == 3 && CarGroundPercent(3) == 1 && CarGroundPercent(9) == 100,
              "the levels are 100, 10, 3 and 1 %", (float)CarGroundPercent(2));
        // The player's record: a wheel with a twelfth of the car's weight passed on up to 240 times its load. What is left of that.
        const float ceiling = 240.f;
        Check(ceiling * 0.01f < 3.f && ceiling * 0.03f < 8.f, "at the strong and medium floors the ceiling is a few times the load", ceiling * 0.03f);
    }
    // 11. The mass centre above the game's height: the lift is added to the game's height once, however often the rule runs;
    // the game's height comes back when the option goes off; a new level starts from the game's last height; numbers that are
    // no height do nothing.
    {
        CarCentre c;
        float set = 99.f;
        Check(!CarCentreStep(c, 0.4f, 0.f, &set) && !c.has, "centre: off does nothing", set);
        Check(CarCentreStep(c, 0.4f, 2.f, &set) && set == 0.4f + 2.f && c.has, "centre: the game's height plus the lift", set);
        const float mine = set;
        for (int i = 0; i < 50; ++i) Check(!CarCentreStep(c, mine, 2.f, &set), "centre: the mod's own height is not raised again", set);
        // the game sets a new height in every call (it falls with the speed): each time the lift is added to that one
        float highest = -1e9f;
        for (int i = 0; i < 600; ++i) {
            const float game = 0.4f - 0.006f * (float)i;
            Check(CarCentreStep(c, game, 2.f, &set) && set == game + 2.f, "centre: follows the game's height", set);
            if (set > highest) highest = set;
            Check(!CarCentreStep(c, set, 2.f, &set), "centre: twice in a call is once", set);
        }
        Check(highest < 0.4f + 2.001f, "centre: never more than the lift above the game's", highest);
        // a change of level while the body still holds the mod's height: counted from the game's height, not from the mod's
        CarCentre d;
        CarCentreStep(d, 1.f, 1.f, &set);
        Check(CarCentreStep(d, set, 3.f, &set) && set == 1.f + 3.f, "centre: a new level starts from the game's height", set);
        // off while the body still holds the mod's height: the game's height is given back, once
        Check(CarCentreStep(d, set, 0.f, &set) && set == 1.f && !d.has, "centre: off gives the game's height back", set);
        Check(!CarCentreStep(d, 1.f, 0.f, &set), "centre: off and already the game's does nothing", set);
        // a level above the table and a lift above the limit stay within 3 units; nothing ever goes below the game's height
        Check(CarCentreLift(0) == 0.f && CarCentreLift(1) == 1.f && CarCentreLift(2) == 2.f && CarCentreLift(3) == 3.f && CarCentreLift(7) == 0.f &&
              CarCentreLift(-1) == 0.f, "centre: the levels", CarCentreLift(3));
        CarCentre e;
        Check(CarCentreStep(e, 0.f, 50.f, &set) && set == 3.f, "centre: the lift is at most 3 units", set);
        CarCentre g;
        Check(!CarCentreStep(g, 0.5f, -2.f, &set) && !g.has, "centre: a negative lift is off", set);
        const float nan = std::nanf("");
        CarCentre f;
        Check(!CarCentreStep(f, nan, 2.f, &set) && !CarCentreStep(f, 1e9f, 2.f, &set) && !f.has, "centre: no height, no change", set);
        Check(!CarCentreStep(f, 0.5f, nan, &set) && !f.has, "centre: a lift that is no number is off", set);
    }
    // 12. The push down: nothing when off, at rest, in the air or for a car that has not four wheels; on four wheels the set
    // multiple of the weight less one; with fewer wheels touching what reaches each of them stays the same; within its bound.
    {
        const float weight = 1100.f * kCarGravity;
        Check(weight == 110000.f, "press: the car's weight", weight);
        Check(CarPressForce(1.f, 1100.f, 1.f, 4, 4) == 0.f && CarPressForce(2.f, 1100.f, 0.f, 4, 4) == 0.f && CarPressForce(2.f, 1100.f, 1.f, 0, 4) == 0.f &&
              CarPressForce(2.f, 1100.f, kCarPressFrom, 4, 4) == 0.f, "press: off, at rest or in the air is nothing", 0);
        Check(CarPressForce(2.f, 1100.f, 1.f, 2, 2) == 0.f && CarPressForce(2.f, 1100.f, 1.f, 6, 6) == 0.f && CarPressForce(2.f, 1100.f, 1.f, 3, 3) == 0.f,
              "press: only a car with four wheels", 0);
        Check(std::fabs(CarPressForce(2.f, 1100.f, 1.f, 4, 4) - weight) < 1.f, "press: twice the load on four wheels is one weight",
              CarPressForce(2.f, 1100.f, 1.f, 4, 4));
        Check(std::fabs(CarPressForce(1.5f, 1100.f, 0.5f, 4, 4) - 0.5f * weight) < 1.f, "press: one and a half is half a weight",
              CarPressForce(1.5f, 1100.f, 0.5f, 4, 4));
        // What reaches one touching wheel is the push divided by the number touching (the measured law) and by that number
        // again (they share it): it must not depend on how many touch.
        const float each = CarPressForce(3.f, 1100.f, 1.f, 4, 4) / 16.f;
        Check(std::fabs(each - 2.f * weight / 16.f) < 1.f, "press: a wheel gets twice its standing load on top", each);
        for (int n = 1; n <= 4; ++n) {
            const float got = CarPressForce(3.f, 1100.f, 1.f, n, 4) / (float)(n * n);
            Check(std::fabs(got - each) < 1.f, "press: the same for a wheel whatever the number touching", got);
        }
        Check(CarPressForce(3.f, 1100.f, 1.f, 9, 4) == CarPressForce(3.f, 1100.f, 1.f, 4, 4), "press: no more wheels than the car has", 0);
        Check(CarPressForce(3.f, 1100.f, 4.f, 4, 4) == CarPressForce(3.f, 1100.f, 1.f, 4, 4), "press: no more above the top speed", 0);
        Check(CarPressForce(99.f, 1100.f, 1.f, 4, 4) <= (kCarPressMost - 1.f) * weight + 1.f, "press: never above its bound", CarPressForce(99.f, 1100.f, 1.f, 4, 4));
        const float nan = std::nanf("");
        Check(CarPressForce(nan, 1100.f, 1.f, 4, 4) == 0.f && CarPressForce(2.f, nan, 1.f, 4, 4) == 0.f && CarPressForce(2.f, 1100.f, nan, 4, 4) == 0.f &&
              CarPressForce(2.f, -5.f, 1.f, 4, 4) == 0.f && CarPressForce(2.f, 1e9f, 1.f, 4, 4) == 0.f && CarPressForce(-1.f, 1100.f, 1.f, 4, 4) == 0.f &&
              CarPressForce(2.f, 1100.f, -1.f, 4, 4) == 0.f && CarPressForce(2.f, 1100.f, 1.f, -3, 4) == 0.f,
              "press: numbers that cannot be a car's give nothing", 0);
        float last = 0.f;
        for (int i = 0; i <= 100; ++i) {
            const float f = CarPressForce(3.f, 1100.f, (float)i / 100.f, 4, 4);
            Check(f >= last && f >= 0.f && f <= 2.f * weight + 1.f, "press: grows with the speed and stays within its bound", f);
            Check(f - last <= 2.f * weight * 0.0401f, "press: comes in gradually", f - last);
            last = f;
        }
        Check(CarPressRamp(0.f) == 0.f && CarPressRamp(kCarPressFull) == 1.f && CarPressRamp(2.f) == 1.f && CarPressRamp(nan) == 0.f &&
              std::fabs(CarPressRamp(0.175f) - 0.5f) < 1e-4f, "press: the ramp", CarPressRamp(0.175f));
        Check(CarPressFactor(0) == 1.f && CarPressFactor(1) == 1.5f && CarPressFactor(2) == 2.f && CarPressFactor(3) == 3.f && CarPressFactor(4) == 1.f,
              "press: the levels", CarPressFactor(3));
        // How far the push presses the body down: the extra load of a wheel over 0.7 x spring.
        Check(std::fabs(CarPressSink(2.f, 1100.f, 1.f, 12600.f) - 6875.f / 8820.f) < 1e-3f, "sink: twice the load", CarPressSink(2.f, 1100.f, 1.f, 12600.f));
        Check(std::fabs(CarPressSink(3.f, 1100.f, 1.f, 12600.f) - 2.f * 6875.f / 8820.f) < 1e-3f, "sink: three times", CarPressSink(3.f, 1100.f, 1.f, 12600.f));
        Check(CarPressSink(2.f, 1100.f, 0.f, 12600.f) == 0.f && CarPressSink(1.f, 1100.f, 1.f, 12600.f) == 0.f && CarPressSink(2.f, 1100.f, 1.f, 0.f) == 0.f &&
              CarPressSink(2.f, 1100.f, 1.f, nan) == 0.f && CarPressSink(2.f, nan, 1.f, 12600.f) == 0.f && CarPressSink(nan, 1100.f, 1.f, 12600.f) == 0.f &&
              CarPressSink(2.f, 1100.f, nan, 12600.f) == 0.f && CarPressSink(2.f, 1100.f, 1.f, 1e9f) == 0.f, "sink: nothing for what cannot be a car", 0);
        Check(CarPressSink(3.f, 1e6f, 1.f, 200.f) == kCarPressSinkMost, "sink: within its bound", CarPressSink(3.f, 1e6f, 1.f, 200.f));
        for (int i = 0; i <= 100; ++i) {
            const float k = CarPressSink(3.f, 1100.f, (float)i / 100.f, 12600.f);
            Check(k >= 0.f && k <= kCarPressSinkMost, "sink: within its bound at every speed", k);
        }
        // The full weight (the library's division off): a wheel carries a quarter of the weight instead of a sixteenth.
        Check(std::fabs(CarWeightSink(1100.f, 12600.f) - 3.f * 6875.f / 8820.f) < 1e-3f, "weight: the sink of the whole weight", CarWeightSink(1100.f, 12600.f));
        Check(CarWeightSink(1100.f, 0.f) == 0.f && CarWeightSink(nan, 12600.f) == 0.f && CarWeightSink(1100.f, nan) == 0.f && CarWeightSink(-1.f, 12600.f) == 0.f,
              "weight: nothing for what cannot be a car", 0);
        Check(CarWeightSink(1e6f, 200.f) == kCarCentreMost, "weight: within its bound", CarWeightSink(1e6f, 200.f));
        // A model of roll and heave on the measured laws (two sides, two wheels a side): a wheel pushes with
        // 8820 x (compression + 0.35) + 1810 x closing speed while it has a contact, gravity and the push are divided by the
        // number of wheels touching, the tyres' sideways force acts at the road, roll inertia 80490. The sideways acceleration
        // comes in over a quarter of a second and is held; the answer is the largest one with every wheel still down.
        // It is a model: it says which of the designs can work, not what the game will do.
        struct Roll {
            static int Lost(double A, double factor, double lift, double h0) {
                const double M = 1100.0, G = 100.0, I = 80490.0, Y = 11.5, KS = 8820.0, C0 = 0.35, DS = 1810.0, TRAVEL = 4.0;
                const double xg = M * G / 16.0 / KS - C0;
                const double xr = (M * G + (factor - 1.0) * M * G) / 16.0 / KS - C0;
                double z = -(xr - xg), phi = 0.0, vz = 0.0, w = 0.0;
                int lost = 0;
                for (int s = 0; s < 105; ++s) {
                    const double t = s / 60.0, a = A * (t < 0.25 ? t / 0.25 : 1.0);
                    int n = 0;
                    for (int u = 0; u < 8; ++u) {
                        const double h = 1.0 / 480.0;
                        double F[2];
                        n = 0;
                        for (int side = 0; side < 2; ++side) {
                            const double sg = side ? 1.0 : -1.0;
                            const double x = xg - (z + sg * Y * phi), v = -(vz + sg * Y * w);
                            F[side] = 0.0;
                            if (x < 0.0) continue;
                            double f = KS * ((x < TRAVEL ? x : TRAVEL) + C0) + DS * v;
                            if (x > TRAVEL) f += 20.0 * KS * (x - TRAVEL);
                            F[side] = f > 0.0 ? f : 0.0;
                            n += 2;
                        }
                        const double P = CarPressForce((float)factor, (float)M, 1.f, n, 4);
                        const double az = 2.0 * (F[0] + F[1]) / M - (G + P / M) / (n > 1 ? n : 1);
                        const double aw = (2.0 * (F[1] - F[0]) * Y - M * a * (h0 + z + lift)) / I;
                        vz += az * h;
                        w += aw * h;
                        z += vz * h;
                        phi += w * h;
                    }
                    if (n < 4) ++lost;
                }
                return lost;
            }
            static double Most(double factor, double lift, double h0) {
                double lo = 0.0, hi = 20000.0;
                for (int i = 0; i < 40; ++i) {
                    const double mid = (lo + hi) / 2;
                    if (Lost(mid, factor, lift, h0) == 0) lo = mid; else hi = mid;
                }
                return lo;
            }
        };
        const double game = Roll::Most(1.0, 0.0, 0.2);
        std::printf("  roll model, mass centre 0.2 over the road: the game holds %.0f units/s^2", game);
        Check(game > 600.0 && game < 1000.0, "roll model: the game is at the edge in the trace's hard turns (about 750)", (float)game);
        // The reporter's mass centre tests come out in the order his drives gave (49, 39, 14 and 20 % of the steps on four wheels).
        const double low1 = Roll::Most(1.0, -1.0, 0.2), high1 = Roll::Most(1.0, 1.0, 0.2), low3 = Roll::Most(1.0, -3.0, 0.2), high3 = Roll::Most(1.0, 3.0, 0.2);
        Check(low1 < game / 2 && high1 < low1 && low3 < high1 && high3 < high1, "roll model: the mass centre off the road's height is worse both ways", (float)low1);
        double before = game;
        for (int level = 1; level <= 3; ++level) {
            const double f = CarPressFactor(level);
            const double alone = Roll::Most(f, 0.0, 0.2);
            const double with = Roll::Most(f, CarPressSink((float)f, 1100.f, 1.f, 12600.f), 0.2);
            std::printf("; x%.1f alone %.0f, with the mass centre raised %.0f", f, alone, with);
            Check(with > 1.6 * game && with > before, "roll model: the push with the rise holds more at every level", (float)with);
            if (level >= 2) Check(alone < 1.2 * game, "roll model: the push alone gains nothing from twice the load on", (float)alone);
            before = with;
        }
        std::printf("\n");
    }
    // 13. The trace's numbers: what is written reads back as the same float to seven digits, never longer than 15 characters,
    // and the special values have their own words.
    {
        char text[16];
        const float exact[] = {0.f, 1.f, -1.f, 0.5f, 12.34f, -12.34f, 1100.f, 49.8f, 0.006f, 1e-4f, 123456.7f, -9999999.f, 1e20f, 1e-20f, 3.4e-38f, 1e-44f, 0.63f};
        for (float x : exact) {
            const int n = CarTraceNum(text, x);
            Check(n > 0 && n <= 15 && (int)std::strlen(text) == n, "trace number: the length", (float)n);
            const double back = std::strtod(text, nullptr);
            const double err = std::fabs(back - (double)x);
            Check(err <= std::fabs((double)x) * 1e-6 + 1e-44, "trace number: reads back", (float)back);
        }
        unsigned seed = 12345u;
        for (int i = 0; i < 20000; ++i) {
            seed = seed * 1664525u + 1013904223u;
            const float mant = (float)(seed >> 8) / 16777216.f * 2.f - 1.f;
            seed = seed * 1664525u + 1013904223u;
            const float x = mant * std::pow(10.f, (float)((int)(seed >> 24) % 24 - 12));
            const int n = CarTraceNum(text, x);
            const double back = std::strtod(text, nullptr);
            Check(n > 0 && n <= 15 && std::fabs(back - (double)x) <= std::fabs((double)x) * 1e-6, "trace number: random values read back", x);
        }
        CarTraceNum(text, 0.f);
        Check(std::strcmp(text, "0") == 0, "trace number: zero", 0);
        CarTraceNum(text, 12.34f);
        Check(std::strcmp(text, "1234e-2") == 0, "trace number: 12.34", 0);
        CarTraceNum(text, -1100.f);
        Check(std::strcmp(text, "-11e2") == 0, "trace number: -1100", 0);
        CarTraceNum(text, std::nanf(""));
        Check(std::strcmp(text, "nan") == 0, "trace number: not a number", 0);
        CarTraceNum(text, 3.4e38f);
        Check(std::strcmp(text, "inf") == 0, "trace number: the largest float", 0);
        CarTraceNum(text, -3.4e38f);
        Check(std::strcmp(text, "-inf") == 0, "trace number: the largest float, negative", 0);
    }
    if (g_failed) {
        std::printf("carstab: %d checks FAILED\n", g_failed);
        return 1;
    }
    std::printf("carstab: all checks passed\n");
    return 0;
}
