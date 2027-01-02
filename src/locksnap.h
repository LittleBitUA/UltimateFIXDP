// A press of R3 swings the aim onto the nearest enemy and lets go again (InstallLockSnap, modules/gameplay.cpp). Plain C++, tested on
// the host.
#pragma once
#include <stdint.h>

namespace ufx {

constexpr uint32_t kSnapMs = 500;      // the longest it holds the lock-on
constexpr uint32_t kSnapFindMs = 120;  // nobody found in this time: over
constexpr uint32_t kSnapGapMs = 250;   // the game has not asked for this long (a pause, a scene): over
constexpr int kSnapSeen = 3;           // updates with a target before the camera's angles are its own

enum SnapEnd { kSnapNone, kSnapDone, kSnapNobody, kSnapLost, kSnapLate, kSnapStopped };

struct LockSnap {
    bool on = false, down = false;
    int seen = 0;
    uint32_t asked = 0, began = 0;
    SnapEnd end = kSnapNone;  // why the last one ended
};

// Once per update of the player. `button`: R3 is down; `ready`: he aims and the lock-on is not held anyway; `target`: the game has a
// target from the update before; `dead`: it says that target has died; `settled`: the view is on it. Returns whether to ask for the lock-on.
inline bool LockSnapStep(LockSnap& l, uint32_t now, bool button, bool ready, bool target, bool dead, bool settled) {
    const bool gap = now - l.asked > kSnapGapMs;
    const bool press = button && !l.down && !gap;
    l.asked = now;
    l.down = button;
    if (l.on) {
        if (target) ++l.seen;
        const uint32_t ms = now - l.began;
        l.end = gap || !ready || dead                    ? kSnapStopped
                : l.seen && !target                      ? kSnapLost
                : !l.seen && ms > kSnapFindMs            ? kSnapNobody
                : l.seen >= kSnapSeen && settled         ? kSnapDone
                : ms > kSnapMs                           ? kSnapLate
                                                         : kSnapNone;
        if (l.end != kSnapNone) l.on = false;
    } else if (press && ready && !dead) {
        l.on = true;
        l.seen = 0;
        l.began = now;
        l.end = kSnapNone;
    }
    return l.on;
}

// The short way from one angle to another, in -pi..pi; 0 when either is not a sane number.
inline float SnapTurn(float from, float to) {
    float d = to - from;
    if (!(d > -100.f && d < 100.f)) return 0.f;
    while (d > 3.14159265f) d -= 6.28318531f;
    while (d < -3.14159265f) d += 6.28318531f;
    return d;
}

// The part of the way the view goes in one update of `dt` sixtieths of a second.
inline float SnapShare(float dt) { return !(dt > 0.f) ? 0.f : dt * 0.25f > 1.f ? 1.f : dt * 0.25f; }

}  // namespace ufx
