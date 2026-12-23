// The multiplayer protocol's portable core: what goes over the wire, the checks of what came in, and the buffer that turns
// twenty states a second into smooth movement. No Windows headers and no sockets here: net_coop.cpp does those, and
// tests/test_netproto.cpp runs everything in this file on the build host (with sanitizers), which is the only place the
// network code can be tried without two running games.
#pragma once
#include <stdint.h>

namespace ufx {

// One York as the other game needs him.
struct NetPeerState {
    float pos[3], yaw;      // York
    uint32_t zone[3];       // CGame+834FE0h, +834FE4h, +834FE8h: the same three mean the same place
    int kind;               // 0 stands, 1 walks, 2 runs, 3 at the wheel
    int motion;             // the resource number of the motion York plays, -1 = not known
    int suit;               // the row of the game's suit tables York wears
    bool inCar;
    int car;                // the car's number (car+2Eh), 0 = it has none
    float carPos[3], carRot[3];  // the car: place, and pitch, heading, roll as the game keeps them (car+78h..+80h)
    int weapon;             // the item York holds in his hand, 0 = none
    int layerMotion;        // the motion of his upper body (aiming, firing, reloading, a swing), -1 = none
    bool layerOn, waistOn;
    uint32_t layerSeq;      // goes up when that motion starts again
    uint32_t shots;         // goes up with every shot
    float waist[4];         // the turn of his waist while he aims (up and down)
    bool passenger;         // he rides in another player's car, on the seat beside the driver (whose: rideWith)
    bool paused;            // his game does not run (the pause, the menu): the state is his last one, kept alive
    float carSpeed;         // the car's signed speed as the game keeps it (car+13E4h): turns the wheels and drives the engine's sound
    float carSteer;         // the steering angle in radians (car+4E0h): front wheels and the steering wheel
    uint32_t carLamps;      // the lamp bits of the car's flags (car+434h), see kCarLampBits
    uint32_t clock;         // his game's clock in seconds of the day; FFFFFFFFh = it does not run now (an interior, a scene, a script)
    uint8_t weather;        // his weather profile of the day (0..15), bit 7 = forced by his story; FFh = not known
    float motionFrame;      // where his motion stands (animator +194h), in frames; below 0 = not known (no keeping in step)
    float motionRate;       // the rate his motion plays at (obj+1F8h); the game sets it every update while he walks
    int rideWith;           // while `passenger`: the number of the player whose car he rides in (net::kMaxPlayers numbers), -1 = not told
};

namespace net {

constexpr uint32_t kStateMark = 0x50584655u, kChatMark = 0x43584655u, kQueryMark = 0x51584655u, kInfoMark = 0x49584655u,
                   kByeMark = 0x42584655u;
// 7: sender's clock and an echo of the other clock in every state (smooth movement, ping), the "paused" flag, the goodbye packet
// 8: more than two players. Every state says whose it is (`who`), the server tells each caller his number (`you`) and who is in
//    the session (`present`), and passes every caller's states and chat lines on to the others; a passenger says whose car he
//    rides in. The datagrams keep their sizes: the new bytes were spare.
constexpr uint16_t kVersion = 8;
// The server's York is player 0, those who joined are 1, 2 and 3 in the order the server took them.
constexpr int kMaxPlayers = 4;
enum ByeReason : uint16_t { kByeLeft = 0, kByeFull = 1 };
// Bits of a car's flags (car+434h) that are shown on the other player's car: winkers 2 and 4, headlights 10h, the back lamp
// 40h, the brake lamp 80h, the siren 40000h. Nothing else of that field is ever written from the network.
constexpr uint32_t kCarLampBits = 0x2u | 0x4u | 0x10u | 0x40u | 0x80u | 0x40000u;

#pragma pack(push, 1)
struct WireState {
    uint32_t mark;     // 'UFXP'
    uint16_t version;
    uint16_t kind;
    uint32_t seq;
    uint32_t zone[3];
    float pos[3];
    float yaw;
    uint32_t flags;    // bit 0: at the wheel, 1: the upper body's motion is on, 2: the waist's turn is given, 3: paused, 4: he rides in our car
    uint32_t car;
    float carPos[3];
    float carRot[3];
    int32_t motion;
    int32_t suit;
    int32_t layerMotion, weapon;
    uint32_t shots, layerSeq;
    uint16_t nick[16];
    float waist[4];
    uint32_t time;     // the sender's clock in milliseconds when this state was read from his game
    uint32_t echo;     // the `time` of the last state he took from us, 0 = none yet
    uint16_t echoAge;  // milliseconds between taking it and sending this (65535 = longer)
    uint8_t rideWith;  // a passenger: 1 + the number of the player whose car he rides in; 0 = no ride
    uint8_t spare;
    float carSpeed, carSteer;
    uint32_t carLamps;
    uint32_t clock;
    uint8_t weather;
    uint8_t who;       // whose state this is: 0 the server's York, 1..3 a caller's (set by the server when it passes a state on)
    uint8_t you;       // from the server: the number of the player this datagram goes to (1..3); 0 from a caller
    uint8_t present;   // from the server: bit n = player n is in the session (bit 0, the server itself, always)
    float motionFrame, motionRate;
};
struct WireChat {
    uint32_t mark;     // 'UFXC'
    uint16_t version;
    uint16_t spare;
    uint32_t id;       // the same line is sent several times; the id tells them apart
    uint16_t text[96];
};
struct WireQuery {
    uint32_t mark;     // 'UFXQ'
    uint16_t version;
    uint16_t spare;
};
struct WireInfo {
    uint32_t mark;     // 'UFXI'
    uint16_t version;
    uint16_t players;  // how many play there, the server's own York counted: 1..kMaxPlayers (kMaxPlayers = full)
    uint16_t name[24];
    uint16_t nick[16];
};
struct WireBye {
    uint32_t mark;     // 'UFXB'
    uint16_t version;
    uint16_t reason;   // ByeReason
};
#pragma pack(pop)
// The datagrams are told apart by their size as well as by their mark: the sizes are part of the protocol.
static_assert(sizeof(WireState) == 184 && sizeof(WireChat) == 204 && sizeof(WireQuery) == 8 && sizeof(WireInfo) == 88 && sizeof(WireBye) == 8, "wire sizes");

// Motion numbers a character may be asked to play: the range the game keeps characters' motions in, without the few numbers
// in it that belong to car models (29D0h..29DFh: doors). Anything else that came over the wire is not played.
inline bool CharacterMotion(int id) { return id >= 0x2400 && id <= 0x2BFF && !(id >= 0x29D0 && id <= 0x29DF); }

// The first eight bytes of every datagram: whose it is and which version wrote it.
inline bool OurMark(uint32_t mark) {
    return mark == kStateMark || mark == kChatMark || mark == kQueryMark || mark == kInfoMark || mark == kByeMark;
}

inline bool Finite(float v, float limit) { return v > -limit && v < limit; }  // also false for what is not a number

// Every value of a state that came in, before anything is done with it.
inline bool ValidState(const WireState& p) {
    if (p.mark != kStateMark || p.version != kVersion) return false;
    if (p.kind > 3 || !Finite(p.yaw, 100.f) || p.car >= 0x10000u) return false;
    if (p.motion < -1 || p.motion >= 0x10000 || p.suit < 0 || p.suit >= 41) return false;
    if (p.weapon < 0 || p.weapon > 0x16D || p.layerMotion < -1 || p.layerMotion > 0xFFFF) return false;
    for (int k = 0; k < 3; ++k)
        if (!Finite(p.pos[k], 1.0e6f) || !Finite(p.carPos[k], 1.0e6f) || !Finite(p.carRot[k], 100.f)) return false;
    for (int k = 0; k < 4; ++k)
        if (!Finite(p.waist[k], 1.01f)) return false;
    if (!Finite(p.carSpeed, 2000.f) || !Finite(p.carSteer, 4.f)) return false;
    if (p.clock != 0xFFFFFFFFu && p.clock >= 86400u) return false;
    if (p.weather != 0xFF && (p.weather & 0x7F) >= 16) return false;
    if (!Finite(p.motionFrame, 1.0e6f) || !Finite(p.motionRate, 100.f)) return false;
    if (p.who >= kMaxPlayers || p.you >= kMaxPlayers || p.rideWith > kMaxPlayers || p.present >= (1u << kMaxPlayers)) return false;
    return true;
}

inline void FromWire(const WireState& p, NetPeerState* s) {
    for (int k = 0; k < 3; ++k) {
        s->zone[k] = p.zone[k];
        s->pos[k] = p.pos[k];
        s->carPos[k] = p.carPos[k];
        s->carRot[k] = p.carRot[k];
    }
    s->yaw = p.yaw;
    s->kind = p.kind;
    s->motion = p.motion;
    s->suit = p.suit;
    s->inCar = (p.flags & 1) != 0;
    s->layerOn = (p.flags & 2) != 0;
    s->waistOn = (p.flags & 4) != 0;
    s->paused = (p.flags & 8) != 0;
    s->passenger = (p.flags & 0x10) != 0;
    s->rideWith = s->passenger && p.rideWith ? (int)p.rideWith - 1 : -1;
    s->car = (int)p.car;
    s->weapon = p.weapon;
    s->layerMotion = p.layerMotion;
    s->layerSeq = p.layerSeq;
    s->shots = p.shots;
    for (int k = 0; k < 4; ++k) s->waist[k] = p.waist[k];
    s->carSpeed = p.carSpeed;
    s->carSteer = p.carSteer;
    s->carLamps = p.carLamps & kCarLampBits;
    s->clock = p.clock;
    s->weather = p.weather;
    s->motionFrame = p.motionFrame;
    s->motionRate = p.motionRate;
    if (!CharacterMotion(s->motion)) s->motion = -1;
    if (!CharacterMotion(s->layerMotion)) { s->layerMotion = -1; s->layerOn = false; }
}

inline void ToWire(const NetPeerState& s, WireState* p) {
    p->mark = kStateMark;
    p->version = kVersion;
    p->kind = (uint16_t)s.kind;
    for (int k = 0; k < 3; ++k) {
        p->zone[k] = s.zone[k];
        p->pos[k] = s.pos[k];
        p->carPos[k] = s.carPos[k];
        p->carRot[k] = s.carRot[k];
    }
    p->yaw = s.yaw;
    p->flags = (s.inCar ? 1u : 0u) | (s.layerOn ? 2u : 0u) | (s.waistOn ? 4u : 0u) | (s.paused ? 8u : 0u) | (s.passenger ? 0x10u : 0u);
    p->car = (uint32_t)s.car;
    p->motion = s.motion;
    p->suit = s.suit;
    p->layerMotion = s.layerMotion;
    p->weapon = s.weapon;
    p->shots = s.shots;
    p->layerSeq = s.layerSeq;
    for (int k = 0; k < 4; ++k) p->waist[k] = s.waist[k];
    p->carSpeed = s.carSpeed;
    p->carSteer = s.carSteer;
    p->carLamps = s.carLamps & kCarLampBits;
    p->clock = s.clock;
    p->weather = s.weather;
    p->motionFrame = s.motionFrame;
    p->motionRate = s.motionRate;
    p->rideWith = (uint8_t)(s.passenger && s.rideWith >= 0 && s.rideWith < kMaxPlayers ? s.rideWith + 1 : 0);
    p->spare = 0;
    p->who = p->you = p->present = 0;  // the sender's part: who sends it and to whom is set where it goes out
}

// Is `seq` newer than the last one taken? A number far behind is the other game started again, and is taken too.
inline bool NewerSeq(uint32_t seq, uint32_t last) {
    if ((int32_t)(seq - last) > 0) return true;
    return last - seq >= 2000u;
}

// The shortest way from angle `a` to angle `b`, in radians.
inline float AngleStep(float a, float b) {
    float d = b - a;
    while (d > 3.14159265f) d -= 6.2831853f;
    while (d < -3.14159265f) d += 6.2831853f;
    return d;
}

// A counter that runs `perSecond` times a second, as milliseconds that wrap like the system's own clock. The game uses it with
// the computer's performance counter: the system's millisecond clock steps by 15.6 ms, so a state read from the game every
// 16.7 ms was stamped up to 15.6 ms wrong, and at a car's speed that is half a metre of shaking on the other screen.
inline uint32_t ClockMs(int64_t count, int64_t perSecond) {
    if (perSecond <= 0 || count < 0) return 0;
    const double ms = (double)count * 1000.0 / (double)perSecond;
    const double wraps = ms / 4294967296.0;
    if (!(wraps < 2.0e9)) return 0;
    const int32_t hi = (int32_t)wraps;
    const double low = ms - (double)hi * 4294967296.0 - 2147483648.0;  // -2^31 .. 2^31
    int32_t i = (int32_t)low;
    if ((double)i > low) --i;  // rounded down, also below zero
    return (uint32_t)i + 0x80000000u;
}

// His game was started again: its numbers begin anew, while the clock of his computer went on. (A datagram that only came late
// carries an older clock value as well.) Without this a restarted game stayed unseen until five seconds of "silence" had passed.
inline bool Restarted(uint32_t seq, uint32_t last, uint32_t time, uint32_t lastTime) {
    return (int32_t)(seq - last) < 0 && (int32_t)(time - lastTime) >= 1000;
}

// How far the sender's frame of a motion is ahead of ours. A looping motion is a circle: his frame 29 and our frame 1 of a
// thirty-frame walk are two frames apart, not twenty-eight. (Compared as plain numbers, every pass through the start of the
// cycle looked like a large difference and the figure's cycle was set back: a stumble once a cycle.)
inline float FrameAhead(float his, float ours, int length, bool loops) {
    float d = his - ours;
    if (!(d > -1.0e6f && d < 1.0e6f)) return 0.f;
    if (loops && length > 2) {
        const float all = (float)length, half = all * 0.5f;
        for (int i = 0; i < 4 && d > half; ++i) d -= all;
        for (int i = 0; i < 4 && d < -half; ++i) d += all;
        if (d > half || d < -half) return 0.f;  // not frames of this motion
    }
    return d;
}

// The states that came in, kept with the sender's clock, and read back a little in the past: between two of them the figure
// moves evenly, whatever the gaps between the datagrams were. When nothing newer has come, the last movement is carried on for
// a quarter of a second and then the figure stands.
//
// How far in the past (Delay): 100 ms while the states come evenly, which is two of them. On a route that delivers them in
// bursts or loses some, the longest gap of the last seconds plus a little room, up to 300 ms: the figure is then a little later
// but still moves between two real states instead of being guessed ahead and pulled back. It changes by a few milliseconds a
// state, so the figure never jumps in time.
class SnapBuffer {
public:
    static constexpr int kCount = 64;
    static constexpr uint32_t kDelayMin = 100, kDelayMax = 300, kDelayRoom = 40;
    static constexpr uint32_t kCarryMs = 250;   // how long the last movement is carried on
    static constexpr float kJump = 40.f;        // farther than this between two states is a jump, not a walk (on foot)
    static constexpr float kCarJump = 120.f;    // the same for a car

    void Reset() {
        count_ = 0;
        head_ = 0;
        haveDelta_ = false;
        delta_ = windowMin_ = 0;
        windowStart_ = 0;
        delay_ = kDelayMin;
        gapPeak_ = gapWindow_ = 0;
        gapStart_ = lastReceived_ = 0;
        lastPaused_ = true;
    }

    // `sent` is the sender's clock, `received` ours. Out of order or repeated states are dropped.
    void Push(uint32_t sent, uint32_t received, const NetPeerState& s) {
        if (count_ && (int32_t)(sent - At(count_ - 1).t) <= 0) {
            if (At(count_ - 1).t - sent < 60000u) return;  // older than the newest: late
            Reset();                                       // far behind: his game started again
        }
        // how far his clock is from ours: the smallest difference seen is the one with the least delay on the way. It creeps
        // up by a millisecond now and then, so a clock that drifts or a route that got longer is followed.
        // The smallest difference of each 2.5 s is taken, so a route that got longer for good is followed within seconds, and a
        // smaller one at once.
        const int32_t d = (int32_t)(received - sent);
        if (!haveDelta_) {
            delta_ = windowMin_ = d;
            windowStart_ = received;
            haveDelta_ = true;
        } else {
            if ((int32_t)((uint32_t)d - (uint32_t)delta_) < 0) delta_ = d;  // compared as wrapped differences, like the clocks
            if ((int32_t)((uint32_t)d - (uint32_t)windowMin_) < 0) windowMin_ = d;
            if (received - windowStart_ >= 2500u) {
                delta_ = windowMin_;
                windowMin_ = d;
                windowStart_ = received;
            }
        }
        // the longest gap between two arrivals of the last three to six seconds (not while his game stands: it then sends four
        // states a second on purpose)
        if (count_) {
            const uint32_t gap = received - lastReceived_;
            if (!s.paused && !lastPaused_ && gap < 2000u) {
                if (gap > gapPeak_) gapPeak_ = gap;
                if (gap > gapWindow_) gapWindow_ = gap;
            }
            if (received - gapStart_ >= 3000u) {
                gapPeak_ = gapWindow_;
                gapWindow_ = 0;
                gapStart_ = received;
            }
        } else {
            gapStart_ = received;
        }
        lastReceived_ = received;
        lastPaused_ = s.paused;
        uint32_t want = gapPeak_ + kDelayRoom;
        if (want < kDelayMin) want = kDelayMin;
        if (want > kDelayMax) want = kDelayMax;
        if (delay_ < want) delay_ += want - delay_ > 4u ? 4u : want - delay_;
        else if (delay_ > want) --delay_;
        Snap& n = snaps_[(head_ + count_) % kCount];
        if (count_ == kCount) head_ = (head_ + 1) % kCount; else ++count_;
        n.t = sent;
        n.s = s;
    }

    bool Empty() const { return count_ == 0; }
    // How far in the past the other player is shown now, in milliseconds (see above).
    uint32_t Delay() const { return delay_; }

    // The state `delay` milliseconds ago. False while nothing has come.
    bool Sample(uint32_t now, uint32_t delay, NetPeerState* out) const {
        if (!count_) return false;
        const uint32_t t = now - (uint32_t)delta_ - delay;  // in the sender's clock
        int a = -1;
        for (int i = count_ - 1; i >= 0; --i)
            if ((int32_t)(t - At(i).t) >= 0) { a = i; break; }
        if (a < 0) {  // before everything kept: the oldest
            *out = At(0).s;
            return true;
        }
        const Snap& A = At(a);
        *out = A.s;
        if (a + 1 < count_) {  // between two
            const Snap& B = At(a + 1);
            const uint32_t span = B.t - A.t;
            if (!span || Jump(A.s, B.s)) return true;
            Blend(A.s, B.s, (float)(t - A.t) / (float)span, out);
            return true;
        }
        if (a > 0) {  // past the newest: the last movement carried on
            const Snap& P = At(a - 1);
            const uint32_t span = A.t - P.t;
            uint32_t ahead = t - A.t;
            if (ahead > kCarryMs) ahead = kCarryMs;
            if (span >= 20u && span <= 500u && !Jump(P.s, A.s) && !A.s.paused) Blend(P.s, A.s, 1.f + (float)ahead / (float)span, out, true);
        }
        return true;
    }

    // Milliseconds since the newest state was sent, by our reading of his clock.
    uint32_t Age(uint32_t now) const { return count_ ? now - (uint32_t)delta_ - At(count_ - 1).t : 0xFFFFFFFFu; }

private:
    struct Snap {
        uint32_t t;
        NetPeerState s;
    };
    const Snap& At(int i) const { return snaps_[(head_ + i) % kCount]; }
    static bool Jump(const NetPeerState& a, const NetPeerState& b) {
        if (a.inCar != b.inCar || a.zone[0] != b.zone[0] || a.zone[1] != b.zone[1] || a.zone[2] != b.zone[2]) return true;
        const float* p = a.inCar ? a.carPos : a.pos;
        const float* q = b.inCar ? b.carPos : b.pos;
        const float dx = q[0] - p[0], dz = q[2] - p[2], lim = a.inCar ? kCarJump : kJump;
        return dx * dx + dz * dz > lim * lim;
    }
    // `out` holds A's other values already; places and angles are set between A and B (k in 0..1), or past B (k > 1).
    static void Blend(const NetPeerState& a, const NetPeerState& b, float k, NetPeerState* out, bool placesOnly = false) {
        for (int i = 0; i < 3; ++i) {
            out->pos[i] = a.pos[i] + (b.pos[i] - a.pos[i]) * k;
            out->carPos[i] = a.carPos[i] + (b.carPos[i] - a.carPos[i]) * k;
        }
        const float turn = placesOnly ? 1.f : k;  // a turn is not carried on past the newest state
        out->yaw = a.yaw + AngleStep(a.yaw, b.yaw) * turn;
        for (int i = 0; i < 3; ++i) out->carRot[i] = a.carRot[i] + AngleStep(a.carRot[i], b.carRot[i]) * turn;
        if (!placesOnly) {
            // what turns the wheels and the steering wheel, and the turn of his waist while he aims: in twenty steps a second
            // they ticked
            out->carSpeed = a.carSpeed + (b.carSpeed - a.carSpeed) * k;
            out->carSteer = a.carSteer + (b.carSteer - a.carSteer) * k;
            float dot = 0.f;
            for (int i = 0; i < 4; ++i) dot += a.waist[i] * b.waist[i];
            if (a.waistOn && b.waistOn && dot > 0.9f && dot < 1.1f) {  // two turns close to each other: the one between them
                float q[4], n2 = 0.f;
                for (int i = 0; i < 4; ++i) {
                    q[i] = a.waist[i] + (b.waist[i] - a.waist[i]) * k;
                    n2 += q[i] * q[i];
                }
                const float fix = 1.5f - 0.5f * n2;  // back to length one (one step of Newton's rule; n2 is within a few per cent of 1)
                for (int i = 0; i < 4; ++i) out->waist[i] = q[i] * fix;
            }
        }
        if (placesOnly) {  // everything else is the newest state's
            const float pos[3] = {out->pos[0], out->pos[1], out->pos[2]}, car[3] = {out->carPos[0], out->carPos[1], out->carPos[2]};
            const float yaw = out->yaw, rot[3] = {out->carRot[0], out->carRot[1], out->carRot[2]};
            *out = b;
            for (int i = 0; i < 3; ++i) {
                out->pos[i] = pos[i];
                out->carPos[i] = car[i];
                out->carRot[i] = rot[i];
            }
            out->yaw = yaw;
        }
    }
    Snap snaps_[kCount];
    int count_ = 0, head_ = 0;
    int32_t delta_ = 0, windowMin_ = 0;
    uint32_t windowStart_ = 0;
    bool haveDelta_ = false;
    uint32_t delay_ = kDelayMin, gapPeak_ = 0, gapWindow_ = 0, gapStart_ = 0, lastReceived_ = 0;
    bool lastPaused_ = true;
};

// How many of the other game's states never arrived, counted from the gaps in their numbers over the last hundred or so.
class LossMeter {
public:
    void Reset() { have_ = false; expected_ = got_ = 0; percent_ = 0; }
    void Took(uint32_t seq) {
        if (have_) {
            const uint32_t step = seq - last_;
            expected_ += step > 0 && step < 1000u ? step : 1u;
        } else {
            expected_ += 1;
        }
        ++got_;
        have_ = true;
        last_ = seq;
        if (expected_ >= 100u) {
            percent_ = (int)((expected_ - got_) * 100u / expected_);
            expected_ = got_ = 0;
        }
    }
    int Percent() const { return percent_; }

private:
    bool have_ = false;
    uint32_t last_ = 0, expected_ = 0, got_ = 0;
    int percent_ = 0;
};

// The time a state takes there and back: our clock when his answer came, less the clock value he echoes, less the time he held it.
// -1 = cannot be told from this state.
inline int RoundTrip(uint32_t now, uint32_t echo, uint16_t echoAge) {
    if (!echo || echoAge == 0xFFFF) return -1;
    const int32_t rt = (int32_t)(now - echo) - (int32_t)echoAge;
    return rt >= 0 && rt < 5000 ? rt : -1;
}

// One other player as this game knows him: the last state taken, the buffer he is shown from, the numbers of his link. The
// server keeps one for every caller, a caller one for the server and one for each of the other callers (whose states the
// server passes on). The game and the bot both take states through this, so what is tried with bots on the build host is the
// game's own bookkeeping.
struct PeerView {
    enum Took { kOld = 0, kTaken = 1, kFirst = 2, kRestarted = 3 };
    bool heard = false;        // a state of his has been taken, and he has not left or fallen silent since
    uint32_t seq = 0;          // the number of the last state taken
    uint32_t time = 0;         // his clock in it (never 0 once heard), echoed back to him for his ping
    uint32_t timeAt = 0;       // our precise clock when it came
    uint32_t heardAt = 0;      // our coarse clock when it came (for the silence test)
    int ping = -1;             // milliseconds there and back, smoothed; -1 = not measured (always so for a player heard through the server)
    NetPeerState last = NetPeerState();
    SnapBuffer snaps;
    LossMeter loss;
    uint16_t nick[16] = {0};

    void Reset() {
        heard = false;
        seq = time = timeAt = heardAt = 0;
        ping = -1;
        snaps.Reset();
        loss.Reset();
        nick[0] = 0;
    }
    // A state of his that passed ValidState. `clock` = our precise clock, `now` = our coarse one. `direct`: it came from him
    // himself and not through the server, so its echo of our clock is an answer to us and gives the ping.
    Took Take(const WireState& p, uint32_t clock, uint32_t now, bool direct) {
        Took result = heard ? kTaken : kFirst;
        if (heard && !NewerSeq(p.seq, seq)) {
            if (!Restarted(p.seq, seq, p.time, time)) return kOld;
            snaps.Reset();
            loss.Reset();
            ping = -1;
            result = kRestarted;
        }
        seq = p.seq;
        FromWire(p, &last);
        snaps.Push(p.time, clock, last);
        loss.Took(p.seq);
        time = p.time ? p.time : 1;
        timeAt = clock;
        if (direct) {
            const int rt = RoundTrip(clock, p.echo, p.echoAge);
            if (rt >= 0) ping = ping < 0 ? rt : (ping * 7 + rt) / 8;
        }
        for (int i = 0; i < 15; ++i) nick[i] = p.nick[i];
        nick[15] = 0;
        heard = true;
        heardAt = now;
        return result;
    }
    // What goes into a state sent to him: his clock back, and how long it was held here.
    void Echo(uint32_t clock, WireState* p) const {
        const uint32_t held = clock - timeAt;
        p->echo = heard ? time : 0;
        p->echoAge = (uint16_t)(heard && held < 0xFFFFu ? held : 0xFFFFu);
    }
};

// A state as the server passes it on to the other callers: whose it is, and no echo (the clock it echoes is the server's, not
// the receiver's, so nothing can be measured from it).
inline void Relayed(const WireState& from, int who, int you, uint8_t present, WireState* to) {
    *to = from;
    to->who = (uint8_t)who;
    to->you = (uint8_t)you;
    to->present = present;
    to->echo = 0;
    to->echoAge = 0xFFFF;
}

// The server's seats: which address plays as which number. Addresses are whatever the caller compares them by (the IPv4 address
// and the port as the socket gives them).
class Roster {
public:
    struct Seat {
        bool used;
        uint32_t ip;
        uint16_t port;
        uint32_t heardAt;
    };
    void Reset() {
        for (Seat& s : seats_) s = Seat();
    }
    int Find(uint32_t ip, uint16_t port) const {  // the number of the player at this address, 0 = nobody
        for (int i = 1; i < kMaxPlayers; ++i)
            if (seats_[i].used && seats_[i].ip == ip && seats_[i].port == port) return i;
        return 0;
    }
    // A state came from an address nobody plays at. Returns the number it gets, or 0 when every seat is taken. `moved`: it is a
    // player the server already had, from another port: the same computer while its old port has been silent for a second
    // means his game was started again (or his router gave the route a new port), not one more player.
    int Admit(uint32_t ip, uint16_t port, uint32_t now, bool* moved) {
        *moved = false;
        for (int i = 1; i < kMaxPlayers; ++i)
            if (seats_[i].used && seats_[i].ip == ip && (int32_t)(now - seats_[i].heardAt) > 1000) {
                seats_[i].port = port;
                seats_[i].heardAt = now;
                *moved = true;
                return i;
            }
        for (int i = 1; i < kMaxPlayers; ++i)
            if (!seats_[i].used) {
                seats_[i].used = true;
                seats_[i].ip = ip;
                seats_[i].port = port;
                seats_[i].heardAt = now;
                return i;
            }
        return 0;
    }
    void Heard(int seat, uint32_t now) {
        if (seat > 0 && seat < kMaxPlayers) seats_[seat].heardAt = now;
    }
    void Free(int seat) {
        if (seat > 0 && seat < kMaxPlayers) seats_[seat] = Seat();
    }
    // A seat nothing has come from for `ms`, 0 = none.
    int Silent(uint32_t now, uint32_t ms) const {
        for (int i = 1; i < kMaxPlayers; ++i)
            if (seats_[i].used && (int32_t)(now - seats_[i].heardAt) > (int32_t)ms) return i;
        return 0;
    }
    bool Used(int seat) const { return seat > 0 && seat < kMaxPlayers && seats_[seat].used; }
    const Seat& At(int seat) const { return seats_[seat > 0 && seat < kMaxPlayers ? seat : 0]; }
    uint8_t Present() const {  // bit n = player n is here; the server itself is bit 0
        uint8_t bits = 1;
        for (int i = 1; i < kMaxPlayers; ++i)
            if (seats_[i].used) bits |= (uint8_t)(1u << i);
        return bits;
    }
    int Count() const {  // players, the server's own York counted
        int n = 1;
        for (int i = 1; i < kMaxPlayers; ++i) n += seats_[i].used ? 1 : 0;
        return n;
    }

private:
    Seat seats_[kMaxPlayers] = {};
};

// Whose figure a game shows while it has one figure for the other players: the one it shows already, as long as he is heard and
// in this York's place; otherwise the first player heard who is in this place; otherwise the one it had, or the first heard.
// `heard[n]` and `here[n]` (he is in the same place as this York) for each player number; `now` = the one shown, -1 = none.
inline int FigurePlayer(int now, const bool* heard, const bool* here) {
    if (now >= 0 && now < kMaxPlayers && heard[now] && here[now]) return now;
    for (int i = 0; i < kMaxPlayers; ++i)
        if (heard[i] && here[i]) return i;
    if (now >= 0 && now < kMaxPlayers && heard[now]) return now;
    for (int i = 0; i < kMaxPlayers; ++i)
        if (heard[i]) return i;
    return -1;
}

}  // namespace net
}  // namespace ufx
