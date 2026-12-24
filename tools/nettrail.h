// The way of a bot on foot: it knows no walls of the game, so it walks only where the player it follows has walked. The places
// he was at are kept a unit apart, and the bot goes from one to the next, a few steps behind him.
#pragma once
#include <math.h>

struct Trail {
    static constexpr int kPoints = 512;
    static constexpr float kApart = 1.f, kJump = 40.f, kTooFar = 300.f, kFastest = 22.f;
    float point[kPoints][3];
    int first = 0, count = 0;  // the points not walked yet; the last one is where he is now
    float at[3] = {0.f, 0.f, 0.f}, yaw = 0.f, speed = 0.f;
    unsigned zone[3] = {0, 0, 0};
    bool known = false, moves = false, runs = false;

    static float Apart(const float a[3], const float b[3]) {
        const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
        return sqrtf(x * x + y * y + z * z);
    }
    const float* Last() const { return point[(first + count - 1) % kPoints]; }
    void Add(const float p[3]) {
        if (count == kPoints) { first = (first + 1) % kPoints; --count; }
        float* to = point[(first + count++) % kPoints];
        for (int i = 0; i < 3; ++i) to[i] = p[i];
    }
    // He is somewhere else at once (a door, a teleport, he got out of a car): the bot stands `side` units to his right. That
    // short step aside is the only place of the bot he has not been at.
    void Begin(const float p[3], float heading, float side) {
        first = count = 0;
        Add(p);
        at[0] = p[0] + cosf(heading) * side;
        at[1] = p[1];
        at[2] = p[2] - sinf(heading) * side;
        yaw = heading;
        speed = 0.f;
        moves = runs = false;
        known = true;
    }
    // Where he is on foot, with every state of his.
    void Hear(const float p[3], float heading, const unsigned place[3], float side) {
        const bool other = place[0] != zone[0] || place[1] != zone[1] || place[2] != zone[2];
        for (int i = 0; i < 3; ++i) zone[i] = place[i];
        if (!known || other || Apart(p, Last()) > kJump || Behind() > kTooFar) Begin(p, heading, side);
        else if (Apart(p, Last()) >= kApart) Add(p);
    }
    // How long the way to him still is.
    float Behind() const {
        float d = 0.f;
        const float* from = at;
        for (int k = 0; k < count; ++k) {
            const float* to = point[(first + k) % kPoints];
            d += Apart(from, to);
            from = to;
        }
        return d;
    }
    // It keeps out of his body (netbody.h: 7 units from middle to middle).
    static float Room(float gap) { return gap * 0.6f > 7.5f ? gap * 0.6f : gap < 7.5f ? gap : 7.5f; }
    void Step(float dt, float gap) {
        if (!known || dt <= 0.f) { speed = 0.f; return; }
        if (dt > 0.2f) dt = 0.2f;
        const float over = Behind() - gap;
        moves = moves ? over > 0.3f : over > 2.f;
        // He turned round and came back to the bot: it waits, or it would end up inside him.
        const float* next = point[first % kPoints];
        const float straight = Apart(at, Last());
        if (moves && straight < Room(gap) && Apart(next, Last()) < straight) moves = false;
        speed = moves ? over * 2.f : 0.f;
        if (speed > kFastest) speed = kFastest;
        if (moves && speed < 2.f) speed = 2.f;
        runs = moves && speed > (runs ? 8.f : 10.f);
        float left = speed * dt;
        while (left > 0.f) {
            const float* to = point[first % kPoints];
            const float d = Apart(at, to);
            if (d > 0.01f) Turn(atan2f(to[0] - at[0], to[2] - at[2]), dt);
            if (d > left) {
                for (int i = 0; i < 3; ++i) at[i] += (to[i] - at[i]) * (left / d);
                break;
            }
            for (int i = 0; i < 3; ++i) at[i] = to[i];
            left -= d;
            if (count <= 1) break;  // (the last point stays: the next one is measured from it)
            first = (first + 1) % kPoints;
            --count;
        }
    }
    void Turn(float to, float dt) {
        const float d = atan2f(sinf(to - yaw), cosf(to - yaw)), most = 9.f * dt;
        yaw += d > most ? most : d < -most ? -most : d;
        yaw = atan2f(sinf(yaw), cosf(yaw));
    }
};
