// The races of the multiplayer: the three circuits the game itself has, run by the server for everybody. The portable part (no
// Windows, no sockets): netproto.h uses it, tests/test_netproto.cpp runs it.
//
// The server judges alone. It is told where every car is twenty times a second anyway, so nobody's game says "I passed the
// fifth point": the server sees it, and what goes to the others is where the race stands, in numbers.
//
// The places are the game's: the start of its race scripts (events 0689, 0696 and 0168 of the town) and its own destination
// markers, in the order those scripts ask for them. The scripts are never started, so nothing of a race gets into a save.
#pragma once
#include <stdint.h>

namespace ufx {
namespace net {

constexpr int kRacers = 4, kCourses = 3, kRacePoints = 15;
constexpr float kRaceReach = 150.f;  // a point is passed within fifteen metres of it
constexpr uint32_t kRaceGatherMs = 20000, kRaceGridMs = 8000, kRaceOverMs = 15000, kRaceLastMs = 90000, kRaceLimitMs = 600000;

struct RaceCourse {
    float x, y, z, yaw;  // where the game puts the car, and the way it looks: (sin yaw, cos yaw)
    struct Point {
        int32_t x, y, z;
    } point[kRacePoints];  // the last one is the finish
};
inline const RaceCourse& CourseOf(int course) {  // 1..3
    static const RaceCourse kCourse[kCourses] = {
    {4156.8f, 77.5f, -28916.5f, 0.7116f,
     {{4932, 81, -28341}, {5374, 81, -27576}, {4827, 0, -26706}, {4266, 0, -26066}, {3606, 0, -26470}, {3036, 0, -26820},
      {2309, 0, -26875}, {1477, 0, -27466}, {1339, 0, -28568}, {2359, 0, -28968}, {3123, 0, -28009}, {4080, 0, -28291},
      {4943, 81, -27440}, {4634, 82, -28181}, {4568, 81, -28777}}},
    {-30927.8f, 246.9f, 3348.6f, -0.4487f,
     {{-31961, 330, 4351}, {-33526, 546, 3186}, {-33528, 541, 946}, {-31593, 399, 492}, {-31194, 387, 1334},
      {-30729, 287, 1839}, {-31326, 378, 2065}, {-31830, 400, 1588}, {-32147, 400, 788}, {-32762, 400, 1726},
      {-32859, 419, 2053}, {-33336, 550, 2056}, {-33526, 550, 2947}, {-32358, 376, 4415}, {-30947, 250, 3388}}},
    {-15609.2f, 0.0f, -5165.8f, 2.7082f,
     {{-13903, 0, -5369}, {-14561, 0, -6940}, {-16360, 0, -7324}, {-16757, 0, -8273}, {-14214, 0, -8311}, {-14292, 0, -7329},
      {-18538, 0, -7329}, {-17940, 2, -6817}, {-16872, 0, -6357}, {-15839, 0, -5366}, {-15848, 0, -3409}, {-18092, 0, -4390},
      {-18731, 0, -5299}, {-16770, 0, -5374}, {-15319, 2, -5042}}},
    };
    return kCourse[course >= 1 && course <= kCourses ? course - 1 : 0];
}

// The numbers of the game's own destinations at those points (CObjectTarget+494h).
inline int RaceTarget(int course, int point) {
    static const uint8_t kTarget[kCourses][kRacePoints] = {
    {0x56, 0x57, 0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x5D, 0x5E, 0x5F, 0x60, 0x61, 0x64, 0x65, 0x62},
    {0x68, 0x69, 0x6A, 0x6B, 0x6C, 0x6D, 0x6E, 0x6F, 0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76},
    {0x7A, 0x7B, 0x7C, 0x7D, 0x7E, 0x7F, 0x80, 0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88}};
    return course >= 1 && course <= kCourses && point >= 0 && point < kRacePoints ? kTarget[course - 1][point] : -1;
}

// The place on the grid: two cars side by side, the next two behind them. `sine`, `cosine` of the course's heading.
inline void RaceGrid(int course, int slot, float sine, float cosine, float out[3]) {
    const RaceCourse& c = CourseOf(course);
    const float back = slot >= 2 ? 65.f : 0.f, side = (slot & 1) ? 13.f : -13.f;
    out[0] = c.x - sine * back + cosine * side;
    out[1] = c.y;
    out[2] = c.z - cosine * back - sine * side;
}
// Which place of the grid player `n` has: the drivers stand in the order of their numbers.
inline int RaceSlot(uint8_t entrants, int n) {
    int slot = 0;
    for (int i = 0; i < n; ++i) slot += (entrants >> i) & 1;
    return slot;
}

enum RacePhase : uint8_t {
    kRaceNone,
    kRaceGather,  // called: whoever is at the wheel in the town when this ends takes part
    kRaceGrid,    // the cars stand at the start, the count runs down
    kRaceRun,
    kRaceOver     // the results stand for a while
};
// Where a race stands. Every field is a number the receiver checks (RaceViewOk).
struct RaceView {
    uint8_t id;        // of the race, 0 = there was none yet
    uint8_t course;    // 1..3
    uint8_t phase;
    uint8_t entrants;  // bit n = player n takes part
    uint8_t gone;      // bit n = he left the session on the way
    uint8_t passed[kRacers];
    uint32_t took[kRacers];  // milliseconds to the finish, 0 = not there (yet)
};
inline bool RaceIn(const RaceView& v, int n) { return n >= 0 && n < kRacers && ((v.entrants >> n) & 1); }
inline bool RaceViewOk(const RaceView& v) {
    if (!v.id || v.course < 1 || v.course > kCourses || v.phase > kRaceOver || v.entrants > 15 || v.gone > 15) return false;
    for (int n = 0; n < kRacers; ++n) {
        if (v.passed[n] > kRacePoints || v.took[n] > kRaceLimitMs) return false;
        if ((v.took[n] != 0) != (v.passed[n] == kRacePoints)) return false;
        if (!RaceIn(v, n) && v.passed[n]) return false;
    }
    return true;
}

// The drivers from the first to the last: who finished by his time, the others by the points behind them and then by how near the
// next one is (`x`, `z` = where they are; `known` = that is known). Returns how many there are.
inline int RaceOrder(const RaceView& v, const float* x, const float* z, const bool* known, int* order) {
    int count = 0;
    float left[kRacers] = {};
    for (int n = 0; n < kRacers; ++n) {
        if (!RaceIn(v, n)) continue;
        left[n] = 1e12f;
        if (known[n] && v.passed[n] < kRacePoints) {
            const RaceCourse::Point& p = CourseOf(v.course).point[v.passed[n]];
            const float dx = (float)p.x - x[n], dz = (float)p.z - z[n];
            left[n] = dx * dx + dz * dz;
        }
        int at = count++;
        for (; at > 0; --at) {
            const int o = order[at - 1];
            const bool mine = v.took[n] != 0, his = v.took[o] != 0;
            const bool before = mine != his               ? mine
                                : mine                    ? v.took[n] < v.took[o]
                                : v.passed[n] != v.passed[o] ? v.passed[n] > v.passed[o]
                                                             : left[n] < left[o];
            if (!before) break;
            order[at] = o;
        }
        order[at] = n;
    }
    return count;
}

// The server's side: one race at a time. All zero bytes are "no race".
class RaceRun {
public:
    void Reset() {
        view_ = RaceView();
        for (int n = 0; n < kRacers; ++n) ready_[n] = have_[n] = false;
        startAt_ = endAt_ = firstAt_ = 0;
        first_ = false;
    }
    const RaceView& View() const { return view_; }
    bool On() const { return view_.phase != kRaceNone; }
    // Milliseconds since the start (below zero: until it).
    int32_t Clock(uint32_t now) const { return (int32_t)(now - startAt_); }

    void Start(int course, uint32_t now) {
        const uint8_t id = (uint8_t)(view_.id == 255 ? 1 : view_.id + 1);
        view_ = RaceView();
        view_.id = id;
        view_.course = (uint8_t)course;
        view_.phase = kRaceGather;
        startAt_ = now + kRaceGatherMs + kRaceGridMs;
        first_ = false;
        for (bool& h : have_) h = false;
    }
    void Stop() { view_.phase = kRaceNone; }

    // Where player `n` is now; `ready` = at the wheel of his car in the town. `ping` = his way to the server and back: he saw the
    // start that much later than the server, and the server sees his finish later.
    void Move(int n, bool ready, float x, float z, uint32_t now, int ping) {
        if (n < 0 || n >= kRacers) return;
        ready_[n] = ready;
        if (view_.phase != kRaceRun || !RaceIn(view_, n) || (view_.gone >> n & 1) || view_.took[n]) return;
        if (!ready) {  // on foot no point is passed, and the way back to the car is no way driven
            have_[n] = false;
            return;
        }
        float fx = x, fz = z, dx = 0.f, dz = 0.f, along = 0.f;
        uint32_t from = now;
        if (have_[n]) {
            dx = x - x_[n];
            dz = z - z_[n];
            if (dx * dx + dz * dz < 600.f * 600.f) {  // (further in one step is no driving: only the place itself counts)
                fx = x_[n];
                fz = z_[n];
                from = at_[n];
            } else {
                dx = dz = 0.f;
            }
        }
        const float length = dx * dx + dz * dz;
        while (view_.passed[n] < kRacePoints) {
            const RaceCourse::Point& p = CourseOf(view_.course).point[view_.passed[n]];
            float t = length > 0.f ? (((float)p.x - fx) * dx + ((float)p.z - fz) * dz) / length : 0.f;
            t = t > 1.f ? 1.f : t > along ? t : along;  // (never back behind the point before it)
            const float ex = fx + dx * t - (float)p.x, ez = fz + dz * t - (float)p.z;
            if (!(ex * ex + ez * ez <= kRaceReach * kRaceReach)) break;
            along = t;
            if (++view_.passed[n] == kRacePoints) {
                int32_t took = (int32_t)(from - startAt_) + (int32_t)((float)(now - from) * t) - (ping > 0 ? (ping < 500 ? ping : 500) : 0);
                view_.took[n] = took < 1 ? 1u : took > (int32_t)kRaceLimitMs ? kRaceLimitMs : (uint32_t)took;
                if (!first_) firstAt_ = now;
                first_ = true;
            }
        }
        x_[n] = x;
        z_[n] = z;
        at_[n] = now;
        have_[n] = true;
    }
    void Gone(int n) {
        if (n < 0 || n >= kRacers) return;
        ready_[n] = false;
        if (RaceIn(view_, n)) view_.gone |= (uint8_t)(1u << n);
    }
    void Tick(uint32_t now) {
        const int32_t clock = Clock(now);
        if (view_.phase == kRaceGather && clock >= -(int32_t)kRaceGridMs) {
            view_.entrants = 0;
            for (int n = 0; n < kRacers; ++n)
                if (ready_[n]) view_.entrants |= (uint8_t)(1u << n);
            view_.gone = 0;
            view_.phase = view_.entrants ? kRaceGrid : kRaceNone;
        }
        if (view_.phase == kRaceGrid && clock >= 0) view_.phase = kRaceRun;
        if (view_.phase == kRaceGrid || view_.phase == kRaceRun) {
            bool open = false;
            for (int n = 0; n < kRacers; ++n) open = open || (RaceIn(view_, n) && !(view_.gone >> n & 1) && !view_.took[n]);
            if (!open || (first_ && now - firstAt_ >= kRaceLastMs) || clock >= (int32_t)kRaceLimitMs) {
                view_.phase = kRaceOver;
                endAt_ = now;
            }
        }
        if (view_.phase == kRaceOver && now - endAt_ >= kRaceOverMs) view_.phase = kRaceNone;
    }

private:
    RaceView view_;
    uint32_t startAt_, endAt_, firstAt_;
    bool first_, ready_[kRacers], have_[kRacers];
    float x_[kRacers], z_[kRacers];
    uint32_t at_[kRacers];
};

}  // namespace net
}  // namespace ufx
