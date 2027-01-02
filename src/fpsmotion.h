// How a movement the game counts by frames goes by time (stability.cpp, InstallMotionEndFix and InstallClockFix). Plain C++, tested on
// the host.
#pragma once

namespace ufx {

inline float MotionAbs(float v) { return v < 0.f ? -v : v; }
inline float MotionRoot(float v) { __asm__("fsqrt" : "+t"(v)); return v; }  // no C library in the mod

// A motion that does not repeat is over when its frame reaches the last one (`end`); the game then sets it one frame back, to end - 1,
// and goes on adding the frame's time. At 60 FPS and below the next step is a whole frame, so every frame ends on end - 1 and the pose
// stands still. Above 60 the step is a part of a frame: the pose creeps from end - 1 towards the end and jumps back, over and over.
// The result is the frame from which the motion counts as over: here it is over as soon as it is past end - 1.
inline float MotionEndLimit(bool running, bool repeats, float frame, float end, float step) {
    if (!running || repeats || !(step > 0.f && step < 1.f) || !(frame > end - 1.f)) return end;
    return frame < end ? frame : end;
}

// The pendulum: the game pulls it back to the middle with 0.04 degrees a frame and adds the speed to the angle, both once per frame. From
// its start at 2.5 degrees with 0.4 a frame that is one swing in 60 frames: two seconds at the 30 FPS of the console, as a real
// pendulum clock. The same movement by time, `ticks` frames of 1/30 s on. Both numbers keep their meaning for the game.
constexpr float kClockPull = 0.04f, kClockAngle = 2.5f, kClockSpeed = 0.4f;

inline void ClockSwing(float& angle, float& speed, float ticks) {
    const float whole = kClockSpeed * kClockSpeed / 2 + kClockPull * kClockAngle;  // what stays the same over a swing
    if (!(ticks > 0.f && ticks < 1000.f)) return;
    const float now = speed * speed / 2 + kClockPull * MotionAbs(angle);
    if (!(now > whole / 100 && now < whole * 100)) {
        angle = kClockAngle;
        speed = kClockSpeed;
    } else {  // no slow growth or loss from rounding
        const float k = whole / now;
        angle *= k;
        speed *= MotionRoot(k);
    }
    for (int i = 0; i < 80 && ticks > 0.f; ++i) {
        const float side = angle > 0.f || (angle == 0.f && speed > 0.f) ? 1.f : -1.f;
        const float a = angle * side, v = speed * side;
        const float out = MotionRoot(v * v + 2 * kClockPull * a);       // the speed in the middle
        const float middle = (v + out) / kClockPull;                // when it gets there
        if (ticks < middle) {
            angle = (a + v * ticks - kClockPull * ticks * ticks / 2) * side;
            speed = (v - kClockPull * ticks) * side;
            return;
        }
        angle = 0.f;
        speed = -out * side;
        ticks -= middle;
    }
}

inline float ClockWrap(float degrees) { return degrees < 0.f ? degrees + 360.f : degrees >= 360.f ? degrees - 360.f : degrees; }

// The hands of a clock that runs wild (the other world) turn by 2 and 4.9 degrees a frame. Was this such a frame?
constexpr float kWildHour = 2.f, kWildMinute = 4.9f;
inline bool ClockTurned(float before, float after, float by) { return MotionAbs(ClockWrap(after - before) - by) < 0.01f; }

// Something the game does in every frame, made for 30 frames a second: is it time again? `left` = the ticks (1/60 s) until then.
constexpr float kStaticEvery = 2.f;
inline bool TimeAgain(float& left, float ticks, float every) {
    if (!(ticks > 0.f)) return false;
    left -= ticks;
    if (left > 0.001f) return false;
    left += every;
    if (!(left > 0.001f && left <= every)) left = every;  // a long frame: once, no catching up
    return true;
}

// The height of the pause menu's stage. At the game's -100,000 a float goes in steps of 1/128, which the face and the hands of York close
// to the camera show; here in steps of 1/1024. Still under -10,000, where the game takes things for fallen out of the world.
constexpr float kMenuStageHeight = -16000.f;

}  // namespace ufx
