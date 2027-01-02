// The markers of the three psychic spots stay on the town's map when their side missions are done (InstallSpotMarks,
// modules/gameplay.cpp). Plain C++, tested on the host.
#pragma once
#include <stdint.h>

namespace ufx {

// A spot: its destination in the town, and two flags of the scripts, "its map was bought" and "cleared". Entering the town puts the
// marker up while the first is on (script 14). Script 85 switches the first off once the spot is cleared, and nobody takes the marker down.
struct PsychicSpot {
    int number;
    uint32_t bought, cleared;
};
constexpr PsychicSpot kPsychicSpots[3] = {{102, 5942, 5945}, {74, 5943, 5946}, {73, 5944, 5947}};  // Cope's Tunnel, the train, the substation
constexpr uint32_t kSpotFlagBytes = (5947 >> 3) + 1;

// Is this destination of the town the one of a spot that is done? `flags`: the scripts' flags, a bit each.
inline bool SpotIsDone(int number, const uint8_t* flags) {
    for (const PsychicSpot& s : kPsychicSpots)
        if (s.number == number)
            return ((flags[s.cleared >> 3] >> (s.cleared & 7)) & 1) && !((flags[s.bought >> 3] >> (s.bought & 7)) & 1);
    return false;
}

}  // namespace ufx
