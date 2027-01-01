// How a movement the game counts by frames goes by time (stability.cpp, InstallMotionEndFix). Plain C++, tested on the host.
#pragma once

namespace ufx {

// A motion that does not repeat is over when its frame reaches the last one (`end`); the game then sets it one frame back, to end - 1,
// and goes on adding the frame's time. At 60 FPS and below the next step is a whole frame, so every frame ends on end - 1 and the pose
// stands still. Above 60 the step is a part of a frame: the pose creeps from end - 1 towards the end and jumps back, over and over.
// The result is the frame from which the motion counts as over: here it is over as soon as it is past end - 1.
inline float MotionEndLimit(bool running, bool repeats, float frame, float end, float step) {
    if (!running || repeats || !(step > 0.f && step < 1.f) || !(frame > end - 1.f)) return end;
    return frame < end ? frame : end;
}

}  // namespace ufx
