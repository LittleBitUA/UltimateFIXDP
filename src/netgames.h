// Multiplayer: the darts of another player, the lamps of his board, and what he has caught. What goes over the connection and
// how it is narrowed; no game code here, so that it runs in the tests (tests/test_netgames.cpp).
#pragma once
#include <stdint.h>

#include "netstory.h"

namespace ufx {
namespace net {

constexpr uint8_t kStDart = 65;   // a dart of his has stuck: a = heading | pitch << 8 (256 parts of a turn), b c d = where
constexpr uint8_t kStBoard = 66;  // the lamps of the board he plays at: a = state | part << 8, b = area | variant << 8 | room << 16

struct DartAt {
    float pos[3], yaw, pitch;
};
inline uint32_t TurnTo8(float radians) {
    float t = radians * (256.f / 6.28318531f);
    if (!(t > -100000.f && t < 100000.f)) return 0;
    return (uint32_t)(int)(t < 0.f ? t - 0.5f : t + 0.5f) & 0xFFu;
}
inline float TurnFrom8(uint32_t v) { return (float)(int)(int8_t)(uint8_t)v * (6.28318531f / 256.f); }

inline StoryMsg DartMsg(const DartAt& d) {
    StoryMsg m = {};
    m.kind = kStDart;
    m.a = (uint16_t)(TurnTo8(d.yaw) | TurnTo8(d.pitch) << 8);
    m.b = StoryBits(d.pos[0]);
    m.c = StoryBits(d.pos[1]);
    m.d = StoryBits(d.pos[2]);
    return m;
}
constexpr float kDartReach = 600.f;  // no dart sticks further than this from who threw it
// `his` = where the player stands who says he threw it.
inline bool DartFrom(const StoryMsg& m, const float his[3], DartAt* d) {
    if (m.kind != kStDart) return false;
    d->pos[0] = StoryFloat(m.b);
    d->pos[1] = StoryFloat(m.c);
    d->pos[2] = StoryFloat(m.d);
    float far2 = 0.f;
    for (int i = 0; i < 3; ++i) {
        if (!(d->pos[i] > -1.0e6f && d->pos[i] < 1.0e6f)) return false;  // (also what is no number)
        far2 += (d->pos[i] - his[i]) * (d->pos[i] - his[i]);
    }
    if (!(far2 <= kDartReach * kDartReach)) return false;
    d->yaw = TurnFrom8(m.a & 0xFFu);
    d->pitch = TurnFrom8(m.a >> 8 & 0xFFu);
    return true;
}
// How many darts of other players stand here at once. The game lets one go seven seconds after it stuck.
constexpr int kDarts = 24;

// The states the board goes through (+458h): 1 waits, 2 a hit outside a game, 3 the part that was hit, 4..9 the lights of a game.
// The part is the number of a node of its model: 0 = none, 3 and 4 the middle, 9..92 twenty numbers of four parts each. The game
// writes into that node without asking whether the model has it.
inline bool BoardOk(uint32_t state, uint32_t part) {
    if (state < 1 || state > 9) return false;
    return part == 0 || part == 3 || part == 4 || (part >= 9 && part <= 92);
}
inline StoryMsg BoardMsg(uint32_t state, uint32_t part, const uint32_t zone[3]) {
    StoryMsg m = {};
    m.kind = kStBoard;
    m.a = (uint16_t)((state & 0xFFu) | (part & 0xFFu) << 8);
    m.b = (zone[0] & 0xFFu) | (zone[1] & 0xFFu) << 8 | (zone[2] & 0xFFu) << 16;
    return m;
}
inline bool BoardFrom(const StoryMsg& m, const uint32_t zone[3], uint32_t* state, uint32_t* part) {
    if (m.kind != kStBoard) return false;
    for (int i = 0; i < 3; ++i)
        if ((m.b >> (8 * i) & 0xFFu) != (zone[i] & 0xFFu)) return false;
    *state = m.a & 0xFFu;
    *part = m.a >> 8 & 0xFFu;
    if (!BoardOk(*state, *part)) return false;
    if (*state != 3) *part = 0;
    return true;
}
// Is there something new to tell? The same part hit twice in a row is told twice: the flash begins anew (its step goes back).
struct BoardWatch {
    uint32_t state, part, step;
    bool known;
    bool Look(uint32_t nowState, uint32_t nowPart, uint32_t nowStep) {
        if (nowState != 3) nowPart = 0;
        const bool anew = !known || nowState != state || nowPart != part || (nowState == 3 && nowStep < step);
        state = nowState;
        part = nowPart;
        step = nowStep;
        known = true;
        return anew;
    }
};

}  // namespace net
}  // namespace ufx
