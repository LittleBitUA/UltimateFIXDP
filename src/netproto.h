// The multiplayer protocol's portable core: what goes over the wire, the checks of what came in, and the buffer that turns
// twenty states a second into smooth movement. No Windows headers and no sockets here: net_coop.cpp does those, and
// tests/test_netproto.cpp runs everything in this file on the build host (with sanitizers), which is the only place the
// network code can be tried without two running games.
#pragma once
#include <stdint.h>
#include "netrace.h"
#include "netplace.h"
#include "netstory.h"
#include "netfoe.h"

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
    int health;             // percent of his full health, 1..100; 0 = not known (his game is older)
    bool light;             // his torch is on
    int floor;              // what he walks on, 0..15: the game's own row of step sounds for it (469590)
    int tilt;               // and how far up or down it points: the upright part of its direction, -127..127 (straight up); 0 = level
    bool menu;              // he has a menu open: the game's, the mod's, or the storage (his game may go on behind it, so not only while `paused`)
    int sky;                // the look of his sky as the game numbers it: 1 clear, 2 cloudy, 3 rain, 4 the fourth row of its table; 0 = not told
    bool skyForced;         // ... and a script of the story holds it so
    int busy;               // what holds him where he stands (net::kBusy...), 0 = nothing; not told while his torch is on
    int seat;               // while `passenger`: which seat he took, 0 = beside the driver, 1 = behind (net::kPassengerSeats of them)
};

namespace net {

constexpr uint32_t kStateMark = 0x50584655u, kChatMark = 0x43584655u, kQueryMark = 0x51584655u, kInfoMark = 0x49584655u,
                   kByeMark = 0x42584655u, kKeyMark = 0x4B584655u, kAdminMark = 0x41584655u, kListMark = 0x4C584655u,
                   kHitMark = 0x48584655u, kRaceMark = 0x52584655u;
// 7: sender's clock and an echo of the other clock in every state (smooth movement, ping), the "paused" flag, the goodbye packet
// 8: more than two players. Every state says whose it is (`who`), the server tells each caller his number (`you`) and who is in
//    the session (`present`), and passes every caller's states and chat lines on to the others; a passenger says whose car he
//    rides in. The datagrams keep their sizes: the new bytes were spare. (Never in a release or a test build.)
// 9: the connection is guarded (see "What the connection is guarded against" below). Every datagram of a session carries a key
//    the other side gave, so one written by somebody who only knows the addresses is not taken; a chat line carries the number
//    of the player who said it, set by the server, and no longer his name; the question of the server list carries a number its
//    answer must repeat; a passenger says which seat he took. All the sizes changed.
constexpr uint16_t kVersion = 9;
// The server's York is player 0, those who joined are 1, 2 and 3 in the order the server took them.
constexpr int kMaxPlayers = 4;
static_assert(kRacers == kMaxPlayers, "a race has room for everybody");
// The seats a car has for passengers: beside the driver (the model's node PM_SEAT_MR or FR) and behind (PM_SEAT_MB or FB).
constexpr int kPassengerSeats = 2;
// (2 to 4 came after 0.8.38, with the datagrams of the administrators, of the players' list and of a hit; a game of 0.8.38 leaves all
// of them alone, so the version did not have to change.)
enum ByeReason : uint16_t { kByeLeft = 0, kByeFull = 1, kByeKicked = 2, kByeBanned = 3, kByeLocked = 4 };
// What an administrator may do, all there is: a number from this list about a player's number. Nothing else can be asked for
// over the wire, and the server alone decides (Session::DoAct).
enum AdminAct : uint8_t { kActNone = 0, kActKick = 1, kActBan = 2, kActMute = 3, kActUnmute = 4, kActLock = 5, kActUnlock = 6,
                          kActFireOn = 7, kActFireOff = 8, kActTime = 9, kActWeather = 10, kActRace = 11, kActGather = 12 };
constexpr uint8_t kLastAct = kActGather;
// kActTime: the minute of the day to set, or one of these two. kActWeather: 1 clear, 2 cloudy, 3 rain, 4 the game's own.
// kActRace: the circuit 1..3, 0 = the race is called off. kActGather: a place of netplace.h everybody goes to.
constexpr uint32_t kTimeStop = 1440, kTimeGo = 1441;
inline bool ActOnPlayer(uint8_t act) { return act >= kActKick && act <= kActUnmute; }
inline bool ActValueOk(uint8_t act, uint32_t value) {
    return act == kActTime ? value <= kTimeGo : act == kActWeather ? value >= 1 && value <= 4 : act == kActRace ? value <= (uint32_t)kCourses :
           act == kActGather ? PlaceOk(value) : value == 0;
}
enum PlayerFlag : uint8_t { kIsAdmin = 1, kIsMuted = 2 };
// Bits of a car's flags (car+434h) that are shown on the other player's car: winkers 2 and 4, headlights 10h, the back lamp
// 40h, the brake lamp 80h, the siren 40000h. Nothing else of that field is ever written from the network.
constexpr uint32_t kCarLampBits = 0x2u | 0x4u | 0x10u | 0x40u | 0x80u | 0x40000u;

// ---- What the connection is guarded against -------------------------------------------------------------------------------------
// What goes over the wire is numbers and short texts in datagrams of fixed sizes: no file, no script and nothing that is ever
// loaded or run. So the question is only what a datagram written by somebody hostile can make the receiving game do, and the
// answer is built here, where it can be tried on the build host:
//  - every number is checked before use (ValidState), and what reaches the game is narrowed further to what a player's own game
//    can send (FromWire): a motion is one of the game's motion files, a weapon is a weapon, a turn is a turn;
//  - every text is cleaned (CleanText): nothing invisible, nothing that breaks a line of the log or turns the line's direction;
//  - a datagram is taken only with the key the receiver handed to that address (Session): somebody who knows the addresses of a
//    session but cannot read its traffic can neither speak for a player nor end the session;
//  - a chat line is shown under the name the receiver knows for the player's number, which the server sets: a line cannot
//    pretend to come from somebody else;
//  - every source has a budget (Meter): a flood of datagrams, of chat lines or of changes that make the game work (another suit,
//    another car) is cut off, and a player who keeps it up is not shown for a while (PeerView::Muted);
//  - the players themselves can put somebody out: the server's player, and those he makes administrators, can remove a player,
//    ban his address, silence his chat, close the door, let the players hurt each other, set the time and the weather. A caller
//    asks with a number out of a list; the server checks that the asker is an administrator now, and nobody can touch the
//    server's player or another administrator;
//  - a hit is taken only while the server's player allows hits, only from a player who stands where he can reach the other one,
//    and says a weapon's number and never a strength: what it does is worked out by the game of the one who is hit, which also
//    limits how often it happens and never lets a player's hit end his game (combat_strafe.cpp);
//  - what a server sends to an address outside its session is never heavier than what came from there (the question of the
//    list is padded for that), and the list is answered eight times a second at most: a server cannot be used to flood a third
//    computer.
// Not guarded: the traffic is not encrypted, so whoever can read it (the same wireless network, the provider) can read the chat
// and can interfere like a player of the session. Even that is limited to what is listed above.

#pragma pack(push, 1)
struct WireState {
    uint32_t mark;     // 'UFXP'
    uint16_t version;
    uint16_t kind;
    uint32_t key;      // the key the receiver gave the sender (0 = none yet): a server takes a state only with the key it gave
    uint32_t give;     // the sender's key for the receiver: what the receiver puts into `key` of everything it sends back
    uint32_t seq;
    uint32_t zone[3];
    float pos[3];
    float yaw;
    uint32_t flags;    // bit 0: at the wheel, 1: the upper body's motion is on, 2: the waist's turn is given, 3: paused, 4: he rides in our car; bits 8..15: health in percent, 0 = not said; 24..31: the torch's tilt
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
    uint8_t seat;      // a passenger: the seat he took (0 beside the driver, 1 behind)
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
    uint8_t who;       // the number of the player who said it, set by the server when it passes the line on (0 = the server's York)
    uint8_t spare;
    uint32_t key;      // as in a state
    uint32_t id;       // the same line is sent several times; the id tells them apart
    uint16_t text[96]; // the line alone: the name is the receiver's own knowledge of that player
};
struct WireQuery {
    uint32_t mark;     // 'UFXQ'
    uint16_t version;
    uint16_t spare;
    uint32_t nonce;    // a number the answer must repeat: an answer nobody asked for, or to another question, is not taken
    uint8_t pad[84];   // nothing: the question is made heavier than its answer, so that asking in somebody else's name gains nothing
};
struct WireInfo {
    uint32_t mark;     // 'UFXI'
    uint16_t version;
    uint16_t players;  // how many play there, the server's own York counted: 1..kMaxPlayers (kMaxPlayers = full)
    uint32_t nonce;
    uint16_t name[24];
    uint16_t nick[16];
};
struct WireBye {
    uint32_t mark;     // 'UFXB'
    uint16_t version;
    uint16_t reason;   // ByeReason
    uint32_t key;      // as in a state (a server's "full" to a caller it has not let in: the key that caller gave)
    uint32_t spare;
};
struct WireKey {       // a server's answer to a state that came without its key: the key to send from that address
    uint32_t mark;     // 'UFXK'
    uint16_t version;
    uint16_t spare;
    uint32_t key;      // the `give` of the state it answers, so the caller knows the answer is the server's
    uint32_t give;     // the server's key for this address
    uint32_t spare2[2];
};
struct WireAdmin {     // a caller whom the server made an administrator asks for one of AdminAct
    uint32_t mark;     // 'UFXA'
    uint16_t version;
    uint8_t act;
    uint8_t target;    // the player's number (0 when the act is about nobody)
    uint32_t key;      // as in a state
    uint32_t id;       // sent several times, done once
    uint32_t value;    // of the acts that have one (ActValueOk), otherwise 0
};
struct WireList {      // once a second from the server to each caller: what only the server knows about the players
    uint32_t mark;     // 'UFXL'
    uint16_t version;
    uint8_t locked;    // 1 = nobody new is let in
    uint8_t fire;      // 1 = the players can hurt each other
    uint32_t key;      // as in a state
    uint16_t ping[4];  // milliseconds between the server and the player, FFFFh = not measured
    uint16_t minutes[4];  // how long he has been in the session
    uint8_t loss[4];   // percent of his states that did not reach the server
    uint8_t flags[4];  // PlayerFlag
    uint8_t wins[4], falls[4];  // fights: how often he beat somebody, and was beaten
    uint8_t dayId;     // goes up when an administrator sets the time
    uint8_t weather;   // what an administrator chose (1..3), 0 = the game's own
    uint16_t minute;   // the minute of the day he set
    uint8_t placeId;   // goes up when an administrator calls everybody to a place
    uint8_t place;     // which (netplace.h)
    uint16_t spare;
};
// Friendly fire. The game of the player who hits says whom, with which weapon and how many of a shot's rays; never how much it
// hurts: that is worked out by the game of the one who is hit (HitPercent). A server checks what can be checked and passes it on.
struct WireHit {
    uint32_t mark;     // 'UFXH'
    uint16_t version;
    uint8_t kind;      // HitKind
    uint8_t who;       // kHitOne: the player who is hit; kHitDown: the one who was beaten
    uint32_t key;      // as in a state
    uint32_t id;       // sent several times, taken once
    uint16_t item;     // the weapon (an item of the game, 0 = bare hands)
    uint8_t count;     // rays of the shot that hit
    uint8_t by;        // who did it (from a server; from a caller with kHitDown: who beat him)
    uint32_t spare[2];
};
#pragma pack(pop)
struct WireRace {      // four times a second from the server to each caller while there is a race: where it stands
    uint32_t mark;     // 'UFXR'
    uint16_t version;
    uint8_t id, course;
    uint32_t key;
    int32_t clock;     // milliseconds since the start, below zero until it
    uint8_t phase, entrants, gone, spare;
    uint8_t passed[4];
    uint32_t took[4];
};
enum HitKind : uint8_t { kHitOne = 1, kHitDown = 2 };
// The datagrams are told apart by their size as well as by their mark: the sizes are part of the protocol.
static_assert(sizeof(WireState) == 192 && sizeof(WireChat) == 208 && sizeof(WireQuery) == 96 && sizeof(WireInfo) == 92 && sizeof(WireBye) == 16 &&
              sizeof(WireKey) == 24 && sizeof(WireAdmin) == 20 && sizeof(WireList) == 52 && sizeof(WireHit) == 28 && sizeof(WireRace) == 40 && kMaxPlayers == 4, "wire sizes");
// What a server sends to an address it has not taken into the session is never heavier than what came from there.
static_assert(sizeof(WireInfo) <= sizeof(WireQuery) && sizeof(WireKey) <= sizeof(WireState) && sizeof(WireBye) <= sizeof(WireState), "no answer outweighs its question");

// Motion numbers a character may be asked to play: exactly the motion files (.XAM) of the game's character folders,
// UPDATA/MOTION/01_PLY to 08_PD, by their numbers in the game's resource index (the same in the Steam and the GOG edition),
// without the car models' door motions (29D0h..29DFh). The range taken until protocol 8, 2400h..2BFFh, also held 45 numbers
// that are no motions at all: the game's text file, two textures, eleven screen layouts and the folders themselves. Asking the
// game for one of those as a motion is asking for trouble, so anything outside this table is not played.
inline bool CharacterMotion(int id) {
    static const uint16_t kRuns[][2] = {
        {0x2413, 0x2554}, {0x2557, 0x25DC}, {0x25DE, 0x27C2}, {0x27C4, 0x285E}, {0x2861, 0x2898}, {0x289A, 0x28F0}, {0x28F2, 0x2906},
        {0x2908, 0x295D}, {0x295F, 0x29C5}, {0x29C7, 0x29CF}, {0x29E0, 0x2A2E}, {0x2A30, 0x2A84}, {0x2A87, 0x2AF7}, {0x2AF9, 0x2AF9},
        {0x2AFB, 0x2B11}, {0x2B13, 0x2B1B}, {0x2B1D, 0x2B42}, {0x2B44, 0x2B5B}, {0x2B5D, 0x2B7B}, {0x2B7D, 0x2B7F}, {0x2B81, 0x2B8B},
        {0x2B8D, 0x2BA0}, {0x2BA2, 0x2BCB}, {0x2BCD, 0x2BF0}, {0x2BF2, 0x2C3B}, {0x2C3D, 0x2C44}, {0x2C46, 0x2C5E}, {0x2C60, 0x2C63},
        {0x2C65, 0x2C7F}, {0x2C81, 0x2C9D}, {0x2C9F, 0x2CA3}, {0x2CA5, 0x2CAD}, {0x2CAF, 0x2CC2}, {0x2CC4, 0x2CD4}, {0x2CD6, 0x2DC9},
        {0x4107, 0x4112},
    };
    if (id < 0x2413 || id > 0x4112) return false;
    for (const uint16_t* run : kRuns)
        if (id >= run[0] && id <= run[1]) return true;
    return false;
}

// An item a figure may hold: the game's weapons (1..30) and their endless doubles (34..63). Every other item number is a thing
// York carries in a pocket; the game's weapon code is not asked to make one of those.
inline bool WeaponItem(int id) { return (id >= 1 && id <= 30) || (id >= 34 && id <= 63); }

// The two fishing rods (9Fh the plain one, A0h the good one): held by a figure, never a weapon.
inline bool RodItem(int id) { return id == 0x9F || id == 0xA0; }
inline bool FigureItem(int id) { return WeaponItem(id) || RodItem(id); }
// What the rod does while its angler plays a motion of his (the game's table at 8C427Ch: thirteen pairs), 0 = not a motion of an angler.
inline int RodMotion(int angler) {
    static const uint16_t kPairs[][2] = {{0x2DA2, 0x2D99}, {0x2DA3, 0x2D9A}, {0x2DA4, 0x2D9B}, {0x2DA5, 0x2D9C}, {0x2DA6, 0x2D9D}, {0x2DA7, 0x2D98}, {0x2DB1, 0x2D9E},
                                         {0x2DA9, 0x2DA0}, {0x2DAA, 0x2DA1}, {0x2DAB, 0x2D98}, {0x2DAC, 0x2D98}, {0x2DAD, 0x2DA0}, {0x2DAE, 0x2D98}};
    for (const auto& p : kPairs)
        if (p[0] == angler) return p[1];
    return 0;
}
// Fishing has more to say: 4..12 = he holds up what he caught (its number below), 13 = his line is in the water, and `carPos` (he
// sits in no car) is where it meets it. A game that does not know these takes them for 0.
constexpr int kBusyFishing = 1, kBusyDarts = 2, kBusyShop = 3, kBusyCatch = 4, kBusyLine = 13;
inline int BusyKind(int busy) { return busy >= kBusyCatch && busy <= kBusyLine ? kBusyFishing : busy; }
// What an angler can hold up: the three things that lie in the water, and the six fishes. The files' numbers and the place in his
// hand are the game's own (614555..614A72). The fishes' third file, for their slack bodies, is left out.
struct Catch {
    uint16_t model, textures;
    float at[3];
};
constexpr int kCatches = 9;
inline const Catch* CatchOf(int busy) {
    static const Catch kList[kCatches] = {{0xDA1, 0xDA2, {0.1f, -0.2f, -0.05f}}, {0xDA4, 0xDA5, {0.f, 0.f, 0.f}}, {0xDA7, 0xDA8, {0.25f, -0.25f, 0.08f}},
                                          {0xEC9, 0xECB, {0.f, 0.f, 0.f}}, {0xECD, 0xECF, {0.f, 0.f, 0.f}}, {0xED1, 0xED3, {0.f, 0.f, 0.f}},
                                          {0xED5, 0xED7, {0.f, 0.f, 0.f}}, {0xED9, 0xEDB, {0.f, 0.f, 0.f}}, {0xEC5, 0xEC7, {0.f, 0.f, 0.f}}};
    const int n = busy - kBusyCatch;
    return n >= 0 && n < kCatches ? &kList[n] : nullptr;
}
// The same from the angler's side: `item` = the thing on his hook (75h..77h), else `fish` = 2..7. 0 = nothing known.
inline int BusyOfCatch(int item, int fish) {
    if (item >= 0x75 && item <= 0x77) return kBusyCatch + item - 0x75;
    return fish >= 2 && fish <= 7 ? kBusyCatch + 3 + fish - 2 : 0;
}
// Where the line of an angler who stands at `his` may meet the water.
inline bool LineOk(const float his[3], const float water[3]) {
    const float x = water[0] - his[0], y = water[1] - his[1], z = water[2] - his[2], d = x * x + y * y + z * z;
    return d > 1.f && d < 500.f * 500.f;
}

// Files a figure needs and this game has not in memory (a motion, a weapon's model): each is asked for once a minute at most, and no more
// than so many different ones in a session, whatever numbers come from the other side.
struct Fetches {
    enum { kMax = 96 };
    struct Row { int id; uint32_t at; } row[kMax];
    int count;
    bool May(int id, uint32_t now) {
        if (id <= 0) return false;
        for (int i = 0; i < count; ++i) {
            if (row[i].id != id) continue;
            if (now - row[i].at < 60000u) return false;
            row[i].at = now;
            return true;
        }
        if (count >= kMax) return false;
        row[count].id = id;
        row[count++].at = now;
        return true;
    }
};

// What a hit of another player takes from York, in percent of his full health. The game's own numbers are made for enemies, and
// some of them would end a fight with one shot; these let two players fight: three to twenty hits.
constexpr int kHitCap = 60, kMaxRays = 16;
constexpr int kShotgun = 27, kFirstGun = 22;
inline int HitPercent(int item, int rays) {
    static const uint8_t kTable[31] = {6,  12, 12, 12, 14, 10, 14, 16, 16, 16, 16, 18, 16, 16, 20, 16,
                                       20, 22, 25, 8,  8,  25, 10, 10, 5,  8,  34, 9,  20, 60, 4};
    if (item >= 34 && item <= 63) item -= 33;  // the endless double of a weapon
    if (item < 0 || item > 30 || rays < 1) return 0;
    const int most = item == kShotgun ? 45 : kHitCap, all = kTable[item] * (rays > kMaxRays ? kMaxRays : rays);
    return all < most ? all : most;
}
// How far a weapon reaches, in the game's units (ten to a metre). A hand-held one gets room for the way both walked while the
// states were under way.
inline float HitReach(int item) {
    if (item >= 34) item -= 33;
    return item >= kFirstGun ? 1500.0f : 60.0f;
}

// The first eight bytes of every datagram: whose it is and which version wrote it.
inline bool OurMark(uint32_t mark) {
    return mark == kStateMark || mark == kChatMark || mark == kQueryMark || mark == kInfoMark || mark == kByeMark || mark == kKeyMark || mark == kAdminMark ||
           mark == kListMark || mark == kHitMark || mark == kRaceMark || mark == kStoryMark || mark == kFoesMark;
}

// ---- Texts ---------------------------------------------------------------------------------------------------------------------
// A name, a chat line, a server's name: each is drawn on the screen of every other game and written to its log. What stays is
// what a plain line consists of. Out go: control characters (a line break in a name would write lines of its own into a log);
// characters that draw nothing or draw a blank (a name nobody can see, or two names that look the same and are not); the marks
// that turn the direction of a line round (a text that reads one way and is another); halves of characters outside the font's
// reach and the private range (the mod's own font keeps its symbols there). Spaces of every kind become the plain one, runs of
// them one, and none stays at either end. Marks that sit on a letter are kept two deep, which every real spelling fits in;
// a hundred of them on one letter draw a column across the screen.
inline uint16_t CleanChar(uint16_t c) {
    if (c < 0x20 || (c >= 0x7F && c <= 0xA0)) return ' ';
    if (c == 0xAD || c == 0x34F || c == 0x61C || c == 0x115F || c == 0x1160 || c == 0x1680 || c == 0x17B4 || c == 0x17B5 || (c >= 0x180B && c <= 0x180E)) return ' ';
    if ((c >= 0x2000 && c <= 0x200F) || (c >= 0x2028 && c <= 0x202F) || (c >= 0x205F && c <= 0x206F) || c == 0x2800 || c == 0x3000 || c == 0x3164) return ' ';
    if ((c >= 0xFE00 && c <= 0xFE0F) || c == 0xFEFF || c == 0xFFA0 || c >= 0xFFF0) return ' ';
    if (c >= 0xD800 && c <= 0xF8FF) return '?';
    return c;
}
inline bool CombiningMark(uint16_t c) {
    return (c >= 0x300 && c <= 0x36F) || (c >= 0x483 && c <= 0x489) || (c >= 0x591 && c <= 0x5C7) || (c >= 0x610 && c <= 0x61A) || (c >= 0x64B && c <= 0x65F) ||
           (c >= 0xE31 && c <= 0xE4E) || (c >= 0x1AB0 && c <= 0x1AFF) || (c >= 0x1DC0 && c <= 0x1DFF) || (c >= 0x20D0 && c <= 0x20FF) || (c >= 0xFE20 && c <= 0xFE2F);
}
// Cleans `text` where it stands, `max` characters of room with the end included; it is ended always. Returns its length.
inline int CleanText(uint16_t* text, int max) {
    if (max <= 0) return 0;
    int out = 0, marks = 0;
    bool space = true;  // (true at the start: a space there is dropped, and a mark has nothing to sit on)
    for (int i = 0; i < max - 1 && text[i]; ++i) {
        const uint16_t c = CleanChar(text[i]);
        if (CombiningMark(c)) {
            if (space || ++marks > 2) continue;
        } else {
            marks = 0;
            if (c == ' ') {
                if (space) continue;
                space = true;
            } else {
                space = false;
            }
        }
        text[out++] = c;
    }
    if (out && text[out - 1] == ' ') --out;
    text[out] = 0;
    return out;
}
inline int CleanCopy(uint16_t* to, const uint16_t* from, int max) {
    if (max <= 0) return 0;
    int n = 0;
    for (; n < max - 1 && from[n]; ++n) to[n] = from[n];
    to[n] = 0;
    return CleanText(to, max);
}
inline bool SameText(const uint16_t* a, const uint16_t* b) {
    for (;; ++a, ++b) {
        if (*a != *b) return false;
        if (!*a) return true;
    }
}

// ---- Keys ----------------------------------------------------------------------------------------------------------------------
// SipHash-2-4 (Aumasson and Bernstein): a keyed hash of 64 bits, made for exactly this, a short message and a secret key. The
// tests run it against the vectors of its reference code.
inline uint64_t SipHash(const uint8_t key[16], const void* message, int size) {
    const uint8_t* data = (const uint8_t*)message;
    const auto word = [](const uint8_t* p) {
        uint64_t v = 0;
        for (int i = 7; i >= 0; --i) v = (v << 8) | p[i];
        return v;
    };
    const auto turn = [](uint64_t x, int by) { return (x << by) | (x >> (64 - by)); };
    const uint64_t k0 = word(key), k1 = word(key + 8);
    uint64_t v0 = 0x736F6D6570736575ull ^ k0, v1 = 0x646F72616E646F6Dull ^ k1, v2 = 0x6C7967656E657261ull ^ k0, v3 = 0x7465646279746573ull ^ k1;
    const auto round = [&]() {
        v0 += v1; v1 = turn(v1, 13); v1 ^= v0; v0 = turn(v0, 32);
        v2 += v3; v3 = turn(v3, 16); v3 ^= v2;
        v0 += v3; v3 = turn(v3, 21); v3 ^= v0;
        v2 += v1; v1 = turn(v1, 17); v1 ^= v2; v2 = turn(v2, 32);
    };
    if (size < 0) size = 0;
    const int whole = size & ~7;
    for (int i = 0; i < whole; i += 8) {
        const uint64_t m = word(data + i);
        v3 ^= m;
        round();
        round();
        v0 ^= m;
    }
    uint64_t last = (uint64_t)(uint8_t)size << 56;
    for (int i = size - 1; i >= whole; --i) last = last | ((uint64_t)data[i] << (8 * (i - whole)));
    v3 ^= last;
    round();
    round();
    v0 ^= last;
    v2 ^= 0xFF;
    round();
    round();
    round();
    round();
    return v0 ^ v1 ^ v2 ^ v3;
}

// Numbers nobody outside can guess, for the keys: the hash of a counter under a key made of whatever the system's own source
// of random bytes gave (Add). Without any Add it still gives numbers, but ones that can be worked out.
class Mixer {
public:
    void Add(const void* bytes, int size) {
        const uint64_t a = SipHash(key_, bytes, size);
        key_[0] ^= 0x5A;  // a second hash of the same bytes under another key
        const uint64_t b = SipHash(key_, bytes, size);
        for (int i = 0; i < 8; ++i) {
            key_[i] = (uint8_t)(a >> (8 * i));
            key_[8 + i] = (uint8_t)(b >> (8 * i));
        }
        seeded_ = true;
    }
    bool Seeded() const { return seeded_; }
    uint64_t Next() {
        uint8_t m[8];
        for (int i = 0; i < 8; ++i) m[i] = (uint8_t)(counter_ >> (8 * i));
        ++counter_;
        return SipHash(key_, m, 8);
    }
    uint32_t NonZero() {
        for (int i = 0; i < 64; ++i)
            if (const uint32_t v = (uint32_t)Next()) return v;
        return 1;
    }

private:
    uint8_t key_[16] = {0};
    uint64_t counter_ = 0;
    bool seeded_ = false;
};

// A budget: `perSecondMilli` thousandths of one come back each second, `burst` at most are kept; Take spends one. What a
// source may do in a second is set by the rate, what it may do at once by the burst. `now` is a clock in milliseconds.
struct Meter {
    uint64_t micro = 0;
    uint32_t at = 0;
    bool on = false;
    void Reset() { on = false; }
    bool Take(uint32_t now, uint32_t perSecondMilli, uint32_t burst) {
        const uint64_t full = (uint64_t)burst * 1000000u;
        if (!on) {
            on = true;
            micro = full;
            at = now;
        }
        uint32_t dt = now - at;
        if (dt > 600000u) dt = 600000u;  // (also a clock that stepped back: taken as a long time)
        at = now;
        micro += (uint64_t)dt * perSecondMilli;
        if (micro > full) micro = full;
        if (micro < 1000000u) return false;
        micro -= 1000000u;
        return true;
    }
};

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
    if (p.seat >= kPassengerSeats) return false;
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
    s->light = (p.flags & 0x20) != 0;
    s->tilt = s->light ? (int)(int8_t)(p.flags >> 24) : 0;
    if (s->tilt < -127) s->tilt = -127;
    s->busy = s->light ? 0 : (int)(p.flags >> 24 & 15u);
    if (s->busy > kBusyLine || (s->busy == kBusyLine && s->inCar)) s->busy = 0;
    s->menu = (p.flags & 0x40) != 0;
    s->sky = (int)(p.flags >> 16 & 7u);
    if (s->sky > 4) s->sky = 0;
    s->floor = (int)(p.flags >> 20 & 15u);
    s->skyForced = s->sky && (p.flags & 0x80000u) != 0;
    s->rideWith = s->passenger && p.rideWith ? (int)p.rideWith - 1 : -1;
    s->seat = s->passenger ? (int)p.seat : 0;
    s->health = (int)(p.flags >> 8 & 0xFFu);
    if (s->health > 100) s->health = 0;
    s->car = (int)p.car;
    s->weapon = FigureItem(p.weapon) ? p.weapon : 0;
    s->layerMotion = p.layerMotion;
    s->layerSeq = p.layerSeq;
    s->shots = p.shots;
    float turn = 0.f;
    for (int k = 0; k < 4; ++k) {
        s->waist[k] = p.waist[k];
        turn += p.waist[k] * p.waist[k];
    }
    if (!(turn > 0.81f && turn < 1.21f)) s->waistOn = false;  // not a turn at all (a turn's four numbers have length one)
    s->carSpeed = p.carSpeed;
    s->carSteer = p.carSteer;
    s->carLamps = p.carLamps & kCarLampBits;
    s->clock = p.clock;
    s->weather = p.weather;
    // a motion's length is a 16-bit count of frames; the game's own rates stay within a few times the plain one
    s->motionFrame = p.motionFrame >= 0.f && p.motionFrame < 65536.f ? p.motionFrame : -1.f;
    s->motionRate = p.motionRate > 0.05f && p.motionRate < 5.f ? p.motionRate : 1.f;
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
    p->flags = (s.inCar ? 1u : 0u) | (s.layerOn ? 2u : 0u) | (s.waistOn ? 4u : 0u) | (s.paused ? 8u : 0u) | (s.passenger ? 0x10u : 0u) |
               (s.light ? 0x20u | (uint32_t)(uint8_t)(int8_t)(s.tilt < -127 ? -127 : s.tilt > 127 ? 127 : s.tilt) << 24 : ((uint32_t)s.busy & 15u) << 24) | (s.menu ? 0x40u : 0u) | (s.health >= 1 && s.health <= 100 ? (uint32_t)s.health << 8 : 0u) |
               (s.sky >= 1 && s.sky <= 4 ? (uint32_t)s.sky << 16 | (s.skyForced ? 0x80000u : 0u) : 0u) | ((uint32_t)s.floor & 15u) << 20;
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
    p->seat = (uint8_t)(s.passenger && s.seat > 0 && s.seat < kPassengerSeats ? s.seat : 0);
    p->who = p->you = p->present = 0;  // the sender's part: who sends it and to whom is set where it goes out
    p->key = p->give = 0;              // ... and the keys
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
//
// Whole numbers only. Direct3D 9 sets the processor's floating point to 24 bits, "double" included, and the counter runs since
// the computer was switched on: worked out in doubles, the clock moved in steps of 64 ms after six days and of 128 ms after
// twelve. A player's computer was in that state: his game sent eight states a second instead of twenty.
inline uint64_t DivideU64(uint64_t a, uint64_t b, uint64_t* rest) {  // (the DLL has no library function for it)
    uint64_t q = 0, r = 0;
    for (int i = 63; i >= 0; --i) {
        r = (r << 1) | ((a >> i) & 1u);
        q <<= 1;
        if (r >= b) {
            r -= b;
            q |= 1u;
        }
    }
    *rest = r;
    return q;
}
inline uint32_t ClockMs(int64_t count, int64_t perSecond) {
    if (perSecond <= 0 || count < 0 || perSecond > 0x10000000000ll) return 0;
    uint64_t part = 0, rest = 0;
    const uint64_t seconds = DivideU64((uint64_t)count, (uint64_t)perSecond, &part);
    return (uint32_t)(seconds * 1000u + DivideU64(part * 1000u, (uint64_t)perSecond, &rest));
}

// The same place: the open town (area 0) is one place with one set of coordinates, and its other two numbers change while one
// drives through it (all three were compared: a friend's car went out of sight at such a border until he had crossed it too).
// Elsewhere the first two are the level (the building and its variant), and the third only says in which room of it York is, or by
// which door he came: the rooms are parts of one level with one set of coordinates. (It counted too until test28: two players in
// different rooms of one building, or in one room by different doors, neither saw nor could hurt each other.)
inline bool SamePlace(const uint32_t* a, const uint32_t* b) {
    if (a[0] != b[0]) return false;
    return a[0] == 0 || a[1] == b[1];
}

// How York moves, from his place: 0 stands, 1 walks, 2 runs. Over a tenth of a second at least: with more than sixty frames a
// second the game moves him in some frames and not in others, and his speed from one frame to the next came out as nothing and
// as twice the real one by turns. All zero bytes are a valid start.
struct PaceWatch {
    float dx, dz, time, speedSq;
    int kind;
    // `dt` in seconds, 0 = this step tells nothing. True: a new speed was worked out.
    bool Step(float x, float z, float dt) {
        if (!(dt > 0.f)) {
            dx = dz = time = 0.f;
            return false;
        }
        dx += x;
        dz += z;
        time += dt;
        if (time < 0.1f) return false;
        speedSq = (dx * dx + dz * dz) / (time * time);
        dx = dz = time = 0.f;
        if (speedSq < 60.f * 60.f) kind = speedSq < 0.5f * 0.5f ? 0 : speedSq < 9.f * 9.f ? 1 : 2;  // (faster is a teleport)
        return true;
    }
};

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

// How a figure's copy of a motion is kept in step with the original, `ahead` = how many frames the original is ahead
// (FrameAhead). A small difference is made good by playing a little faster or slower, a fifth at most, which nobody sees; only
// one past twelve frames (a fifth of a second) is jumped over. True = jump; otherwise *rate is what the rate is multiplied by.
// (Every difference past four frames was jumped over before: a figure that stood still twitched ten times a second.)
inline bool CycleJump(float ahead, float* rate) {
    *rate = 1.f;
    if (ahead > 12.f || ahead < -12.f) return true;
    if (ahead > 1.f || ahead < -1.f) {
        const float r = ahead * 0.02f;
        *rate = 1.f + (r > 0.2f ? 0.2f : r < -0.2f ? -0.2f : r);
    }
    return false;
}

// Tells a motion that goes round (standing, a walk, a run) from one played once (getting into a car, a door): true at the
// state where the same motion, in the same case, has begun again. For whoever learns another York's motions from his states.
struct CycleWatch {
    int motion = -1, kind = -1;
    float frame = -1.f;
    bool Step(int m, int k, float f) {
        const bool again = m > 0 && m == motion && k == kind && f >= 0.f && frame >= 0.f && f < frame - 5.f;
        motion = m;
        kind = k;
        frame = f;
        return again;
    }
};

// The place of a game that has no York to show yet (it joined from the menu, or a bot has not heard anybody): no game is ever
// there, so nobody makes a figure for him. (Zeros, sent before, are the open town.)
constexpr uint32_t kNowhere = 0xFFFFFFFFu;
inline void NowhereYet(NetPeerState* s) {
    *s = NetPeerState();
    for (uint32_t& z : s->zone) z = kNowhere;
    s->motion = s->layerMotion = -1;
    s->rideWith = -1;
    s->clock = 0xFFFFFFFFu;
    s->weather = 0xFF;
    s->motionFrame = -1.f;
    s->motionRate = 1.f;
    s->paused = true;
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
    static constexpr float kFramesPerMs = 0.06f;  // a motion at rate 1 plays sixty frames a second (measured in the game's log)
    // Where a motion is `ms` milliseconds after a state. A rate below zero: the game fades into the motion and holds it at that
    // frame meanwhile (its play mode 0), and -rate frames of the fade are left; then it runs at rate 1.
    static void CarryMotion(float* frame, float* rate, uint32_t ms) {
        const float went = (float)ms * kFramesPerMs;
        if (*rate >= 0.f) {
            *frame += went * *rate;
        } else if (-*rate > went) {
            *rate += went;
        } else {
            *frame += went + *rate;
            *rate = 1.f;
        }
    }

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
        if (!Place(t, out)) return true;
        // His motion went on since the state it is read from: twenty states a second are three frames apart, and the figure's
        // copy is compared with this. (Past the end of a cycle it is a frame of the next one: FrameAhead takes it round.)
        const Snap& from = At(Before(t));
        if (from.s.motionFrame >= 0.f && !from.s.paused) {
            uint32_t since = t - from.t;
            if (since > kCarryMs) since = kCarryMs;
            out->motionFrame = from.s.motionFrame;
            out->motionRate = from.s.motionRate;
            CarryMotion(&out->motionFrame, &out->motionRate, since);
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
    // The newest state that is not later than `t` (his clock), -1 = all are later.
    int Before(uint32_t t) const {
        for (int i = count_ - 1; i >= 0; --i)
            if ((int32_t)(t - At(i).t) >= 0) return i;
        return -1;
    }
    // His place at `t`. False: `t` is before everything kept, and `out` is the oldest state as it is.
    bool Place(uint32_t t, NetPeerState* out) const {
        const int a = Before(t);
        if (a < 0) {
            *out = At(0).s;
            return false;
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

    const Snap& At(int i) const { return snaps_[(head_ + i) % kCount]; }
    static bool Jump(const NetPeerState& a, const NetPeerState& b) {
        if (a.inCar != b.inCar || !SamePlace(a.zone, b.zone)) return true;
        const float* p = a.inCar ? a.carPos : a.pos;
        const float* q = b.inCar ? b.carPos : b.pos;
        // (the height counts as well: a state far above or below the last one is not a movement to draw out or to carry on)
        const float dx = q[0] - p[0], dy = q[1] - p[1], dz = q[2] - p[2], lim = a.inCar ? kCarJump : kJump;
        return dx * dx + dy * dy + dz * dz > lim * lim;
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
    // Changes that make the receiving game work: another suit (the figure is made again), into a car and out of it, another
    // car, another seat, another place of the game, a jump. A player's own game makes them seconds apart. His budget is ten at
    // once and one more each second; when it is spent he is not shown for a while (ten seconds, then thirty, then a minute),
    // so a game that sends such changes in every state costs the others nothing.
    static constexpr uint32_t kChangeRateMilli = 1000, kChangeBurst = 10;
    Meter changes;
    bool muted = false;
    uint32_t mutedUntil = 0, mutedAt = 0, mutedSeconds = 0;
    uint8_t muteLevel = 0;

    void Reset() {
        heard = false;
        seq = time = timeAt = heardAt = 0;
        ping = -1;
        snaps.Reset();
        loss.Reset();
        nick[0] = 0;
        changes.Reset();
        muted = false;
        mutedUntil = mutedAt = mutedSeconds = 0;
        muteLevel = 0;
    }
    // He is not shown now (see `changes`). `now` = our coarse clock.
    bool Muted(uint32_t now) {
        if (muted && (int32_t)(now - mutedUntil) >= 0) muted = false;
        return muted;
    }
    // How many of those changes lie between two of his states.
    static int Changes(const NetPeerState& a, const NetPeerState& b) {
        int n = 0;
        if (a.suit != b.suit) ++n;
        if (a.inCar != b.inCar) ++n;
        if (a.passenger != b.passenger) ++n;
        if (a.inCar && b.inCar && a.car != b.car) ++n;
        if (a.passenger && b.passenger && (a.rideWith != b.rideWith || a.seat != b.seat)) ++n;
        if (!SamePlace(a.zone, b.zone)) {
            ++n;
        } else if (a.inCar == b.inCar) {
            const float* p = a.inCar ? a.carPos : a.pos;
            const float* q = b.inCar ? b.carPos : b.pos;
            const float dx = q[0] - p[0], dy = q[1] - p[1], dz = q[2] - p[2], lim = a.inCar ? SnapBuffer::kCarJump : SnapBuffer::kJump;
            if (dx * dx + dy * dy + dz * dz > lim * lim) ++n;
        }
        return n;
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
        NetPeerState next = NetPeerState();
        FromWire(p, &next);
        // (a first state, or the first of a game started again, is where he is and not a change; and nothing is counted
        // while he is not shown, so that his budget comes back)
        if (result == kTaken && !Muted(now)) {
            for (int n = Changes(last, next); n > 0; --n) {
                if (changes.Take(now, kChangeRateMilli, kChangeBurst)) continue;
                if (muteLevel && now - mutedAt > 300000u) muteLevel = 0;  // five quiet minutes: forgiven
                mutedSeconds = muteLevel == 0 ? 10u : muteLevel == 1 ? 30u : 60u;
                if (muteLevel < 2) ++muteLevel;
                muted = true;
                mutedAt = now;
                mutedUntil = now + mutedSeconds * 1000u;
                break;
            }
        }
        last = next;
        snaps.Push(p.time, clock, last);
        loss.Took(p.seq);
        time = p.time ? p.time : 1;
        timeAt = clock;
        if (direct) {
            const int rt = RoundTrip(clock, p.echo, p.echoAge);
            if (rt >= 0) ping = ping < 0 ? rt : (ping * 7 + rt) / 8;
        }
        CleanCopy(nick, p.nick, 16);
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
// the receiver's, so nothing can be measured from it). `key` and `give` are the server's own for the caller it goes to (the
// keys the state came with were between its sender and the server), and the name is cleaned by the server as well as by
// whoever receives it.
inline void Relayed(const WireState& from, int who, int you, uint8_t present, uint32_t key, uint32_t give, WireState* to) {
    *to = from;
    to->who = (uint8_t)who;
    to->you = (uint8_t)you;
    to->present = present;
    to->echo = 0;
    to->echoAge = 0xFFFF;
    to->key = key;
    to->give = give;
    to->flags &= 0x1Fu;  // the bits that mean something; nothing rides along in the others
    for (int i = CleanText(to->nick, 16); i < 16; ++i) to->nick[i] = 0;  // ... nor after the end of the name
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

// ---- Several figures: every other player has his own figure and his own car in this game ------------------------------------

// The cars of the game that may stand in for another player's car: the two police cars and the residents' range. These are
// the numbers the mod has always asked the game for; a number from the wire outside them is answered with car 7.
inline bool CarNumberAllowed(int n) { return n == 7 || n == 8 || (n >= 77 && n <= 90); }

// Which of the game's numbered cars shows a player's car here. `wanted` is the number his own game gave; `mine` is the car
// this York sits in or has just left (-1 = none): the game would take it from under him. `used` are the numbers that show
// the other players' cars now: two players in the same model each need a car of their own here, so the second one gets the
// next free number. -1 only when every allowed number is taken, which four players cannot do.
inline int CarNumberFor(int wanted, int mine, const int* used, int usedCount) {
    const auto free = [&](int n) {
        if (n == mine) return false;
        for (int i = 0; i < usedCount; ++i)
            if (used[i] == n) return false;
        return true;
    };
    if (CarNumberAllowed(wanted) && free(wanted)) return wanted;
    if (free(7)) return 7;
    if (free(8)) return 8;
    for (int n = 77; n <= 90; ++n)
        if (free(n)) return n;
    return -1;
}

// The seat a new passenger takes in a driver's car: the first one nobody sits on. `taken[i]` = the seat of the i-th player who
// rides with the same driver already (anything outside the seats is ignored). -1 = the car is full.
inline int FreeSeat(const int* taken, int count) {
    for (int seat = 0; seat < kPassengerSeats; ++seat) {
        bool busy = false;
        for (int i = 0; i < count; ++i) busy = busy || taken[i] == seat;
        if (!busy) return seat;
    }
    return -1;
}

// Which player each figure of this game shows. A figure keeps its player for as long as he is heard, so that nothing he has
// here (his car, his weapon, the suit his figure was made in) is thrown away because somebody else came or went; a player who
// has no figure yet takes the first free one, in the order of the numbers. `slots[i]` = the player figure i shows, -1 = nobody;
// `heard[n]` for each player number. Returns how many figures show somebody.
inline int FigureSlots(int* slots, int slotCount, const bool* heard) {
    for (int i = 0; i < slotCount; ++i)
        if (slots[i] < 0 || slots[i] >= kMaxPlayers || !heard[slots[i]]) slots[i] = -1;
    for (int i = 0; i < slotCount; ++i)  // one player, one figure
        for (int k = 0; k < i; ++k)
            if (slots[i] >= 0 && slots[i] == slots[k]) slots[i] = -1;
    for (int n = 0; n < kMaxPlayers; ++n) {
        if (!heard[n]) continue;
        bool has = false;
        for (int i = 0; i < slotCount; ++i) has = has || slots[i] == n;
        if (has) continue;
        for (int i = 0; i < slotCount; ++i)
            if (slots[i] < 0) { slots[i] = n; break; }
    }
    int shown = 0;
    for (int i = 0; i < slotCount; ++i) shown += slots[i] >= 0 ? 1 : 0;
    return shown;
}

// ---- A session ------------------------------------------------------------------------------------------------------------------
// Everything a game decides about a datagram that came in, and everything it sends. The game (net_coop.cpp) and the bot
// (tools/netbot.cpp) only move bytes between this and their sockets, so what is tried on the build host, bots against bots and
// the tests' hostile datagrams against both sides, is the game's own code.
//
// The keys. A server has a secret of 128 bits, new with every start. Its key for an address is the hash of that address under
// the secret, so it keeps nothing about an address that has not shown it can receive there. A caller's first states come
// without the key; the server answers each with a small datagram (WireKey) that carries the key, and takes the caller in when
// a state comes back with it. Every state, chat line and goodbye of the caller carries it from then on. The other way round a
// caller picks a key when it joins and says it in every state (`give`); the server puts it into everything it sends him.
// Somebody who sends datagrams under a made-up sender address never sees either key.
//
// What a session tells its game comes out as events (Next). All zero bytes are a valid idle session: the game's DLL runs no
// constructors of global objects.
struct NetEvent {
    enum Kind : uint8_t {
        kNone,
        kHeard,         // who: the first state of that player was taken (a = 1: through the server; ip, port: where it came from)
        kRestarted,     // who: his game was started again (a = the number its states count from)
        kGone,          // who: he is no longer there (a = Why); name = his name
        kNumber,        // who = this game's number in the session now
        kMoved,         // who: a caller the server had came from another port and is taken as the same player (a = new port, b = old)
        kFull,          // the server has no free place: this game is in no session any more
        kClosed,        // the server closed the session
        kServerLost,    // nothing from the server for five seconds
        kNoAnswer,      // the server has not answered for six seconds since this game began to call
        kOtherVersion,  // a datagram of ours written by another version of the protocol came (a = that version)
        kChat,          // who said `text`; name = his name as known here ("" = not known)
        kInfo,          // a server answered the list's question: ip, port, a = players, name = its name, text = its player's name
        kMuted,         // who is not shown for `a` seconds: his game sends changes faster than a player makes them
        kFlood,         // who (a caller's number; 0 = the server): `a` datagrams of his were dropped for their number
        kOut,           // this game was put out of the session or not let in (a = ByeReason: kicked, banned, locked)
        kAct,           // a server: who (0 = its own player) did `a` (AdminAct) to player `b`; name = that player's name
        kHit,           // who hit this game's player: a = the weapon (0 = bare hands), b = how many rays of the shot
        kDown,          // who was beaten by player `a`; name = the beaten player's name
        kFire,          // a caller: the players can hurt each other now (a = 1) or no longer (a = 0)
        kDaySet,        // a caller: an administrator set the time of the day to minute `a`
        kSky,           // a caller: an administrator chose the weather `a` (1..3), 0 = the game's own again
        kRace,          // a race moved on: a = RaceNews, b = the circuit (kRaceCalled) or the time in ms (kRaceDone; who = the driver)
        kGather,        // a caller: an administrator calls everybody to place `a` (netplace.h)
        kStoryLost,     // the story's channel with player `who` begins anew: he has to be told everything again
        kRights,        // this game's player became an administrator (a = 1) or is one no longer (a = 0)
    };
    enum RaceNews : uint8_t { kRaceCalled, kRaceLined, kRaceGo, kRaceDone, kRaceEnded, kRaceOff };
    enum Why : uint8_t { kLeft, kSilent, kNotNamed, kSeatSilent, kPutOut };
    Kind kind = kNone;
    int who = -1;
    int a = 0, b = 0;
    uint32_t ip = 0;
    uint16_t port = 0;
    uint16_t text[96] = {0};
    uint16_t name[24] = {0};
};

// One line of the players' list.
struct PlayerLine {
    int ping;       // -1 = not known
    int loss;       // percent, -1 = not known
    int minutes;    // -1 = not known
    bool admin, muted;
    int wins, falls;  // fights: how often he beat somebody, and was beaten
};

class Session {
public:
    static constexpr int kMaxBans = 32;
    static constexpr uint32_t kKickHoldMs = 30000, kListEveryMs = 1000, kListFreshMs = 5000;
    static constexpr uint32_t kActsMilli = 1000, kActsBurst = 5, kActDataMilli = 20000, kActDataBurst = 40;
    // A hit goes out three times. A player's game makes at most some ten a second (a gun that fires fast); a server passes on
    // those of all the others.
    static constexpr uint32_t kHitCopies = 3, kHitGapMs = 60, kHitsMilli = 15000, kHitsBurst = 20, kHitDataMilli = 60000, kHitDataBurst = 90;
    static constexpr uint32_t kDaysMilli = 500, kDaysBurst = 6;  // the time or the weather set by a server
    static constexpr uint32_t kRaceEveryMs = 250, kRaceSilentMs = 4000, kRaceMilli = 10000, kRaceBurst = 20;
    static constexpr int kFoesKept = 8;
    static constexpr uint32_t kFoesMilli = 15000, kFoesBurst = 30;  // the enemies: ten datagrams a second from each who leads some
    static constexpr uint32_t kStoryMilli = 200000, kStoryBurst = 200;  // datagrams of the story's channel
    static constexpr uint32_t kDownMemoryMs = 10000, kDownGapMs = 3000;
    enum ActResult : uint8_t { kActDone, kActSent, kActNoRight, kActNoPlayer, kActProtected };
    enum Mode : uint8_t { kIdle = 0, kHost = 1, kClient = 2 };
    // Addresses are whatever the socket gives (an IPv4 address and a port, both as they come): they are only compared, hashed
    // and handed back.
    typedef void (*SendFn)(void* ctx, const void* data, int size, uint32_t ip, uint16_t port);
    static constexpr uint32_t kSilentMs = 5000, kNoAnswerMs = 6000, kInfoWindowMs = 3000, kNumberHoldMs = 2000;
    // Budgets of a source, in thousandths a second and at once. A player's game sends about 20 states a second (a server passes
    // on those of two more), a chat line six times.
    static constexpr uint32_t kStatesMilli = 100000, kStatesBurst = 60, kServerStatesMilli = 300000, kServerStatesBurst = 180;
    static constexpr uint32_t kChatDataMilli = 40000, kChatDataBurst = 60, kServerChatDataMilli = 120000, kServerChatDataBurst = 180;
    static constexpr uint32_t kLinesMilli = 1500, kLinesBurst = 5, kServerLinesMilli = 4000, kServerLinesBurst = 12;
    static constexpr uint32_t kInfoMilli = 8000, kInfoBurst = 8, kKeysMilli = 64000, kKeysBurst = 64, kFullMilli = 2000, kFullBurst = 2;
    static constexpr uint32_t kAnswersMilli = 64000, kAnswersBurst = 64;

    void Bind(SendFn send, void* ctx) {
        send_ = send;
        ctx_ = ctx;
    }
    // Random bytes from the system, before a session starts (and whenever there are more).
    void Seed(const void* bytes, int size) { mixer_.Add(bytes, size); }
    bool Seeded() const { return mixer_.Seeded(); }
    // What a server says about itself in the list.
    void SetNames(const uint16_t* server, const uint16_t* nick) {
        CleanCopy(name_, server, 24);
        CleanCopy(nick_, nick, 16);
    }

    void Host(uint32_t now) {
        Forget(now);
        eventCount_ = 0;
        mode_ = kHost;
        me_ = 0;
        since_[0] = now;
        for (int i = 0; i < 2; ++i) {
            const uint64_t v = mixer_.Next();
            for (int k = 0; k < 8; ++k) secret_[i * 8 + k] = (uint8_t)(v >> (8 * k));
        }
    }
    void Join(uint32_t ip, uint16_t port, uint32_t now) {
        Forget(now);
        eventCount_ = 0;
        mode_ = kClient;
        serverIp_ = ip;
        serverPort_ = port;
        mine_ = mixer_.NonZero();
    }
    // The session ends: a goodbye goes out three times (one may be lost, and nothing confirms it).
    void Leave(uint32_t now) {
        if (HaveTarget())
            for (int i = 0; i < 3; ++i) Bye(kByeLeft);
        Forget(now);
        eventCount_ = 0;
        mode_ = kIdle;
    }

    Mode mode() const { return (Mode)mode_; }
    int me() const { return me_; }  // this game's number: 0 a server; a caller learns it from the server (-1 until then)
    PeerView& View(int n) { return view_[n >= 0 && n < kMaxPlayers ? n : 0]; }
    const PeerView& View(int n) const { return view_[n >= 0 && n < kMaxPlayers ? n : 0]; }
    const Roster& roster() const { return roster_; }
    bool Heard(int n) const { return n >= 0 && n < kMaxPlayers && n != me_ && view_[n].heard; }
    bool AnyHeard() const {
        for (int n = 0; n < kMaxPlayers; ++n)
            if (Heard(n)) return true;
        return false;
    }
    // There is somebody to send to: a server has a caller, a caller has its server's address.
    bool HaveTarget() const { return mode_ == kHost ? roster_.Count() > 1 : mode_ == kClient; }
    bool Server(uint32_t* ip, uint16_t* port) const {
        if (mode_ != kClient) return false;
        *ip = serverIp_;
        *port = serverPort_;
        return true;
    }
    bool SeatAddress(int n, uint32_t* ip, uint16_t* port) const {
        if (mode_ != kHost || !roster_.Used(n)) return false;
        *ip = seatIp_[n];
        *port = seatPort_[n];
        return true;
    }
    // ---- the administrators
    // This game's player may use AdminAct: a server's always, a caller's while the server says so.
    bool AmAdmin() const { return mode_ == kHost || (mode_ == kClient && me_ > 0 && (listFlags_[me_] & kIsAdmin)); }
    bool Locked() const { return mode_ == kHost ? locked_ : mode_ == kClient && listLocked_; }
    // A server's player gives and takes the right; nobody can ask for it over the wire.
    bool SetAdmin(int n, bool on) {
        if (mode_ != kHost || !roster_.Used(n) || !told_[n]) return false;
        admin_[n] = on;
        listNow_ = true;
        return true;
    }
    // One act of this game's player. A server does it at once; a caller asks its server four times over (Tick).
    ActResult Act(AdminAct act, int target, uint32_t now, uint32_t value = 0) {
        if (!AmAdmin()) return kActNoRight;
        if (!ActValueOk(act, value)) return kActNoRight;
        if (mode_ == kHost) return DoAct(0, act, target, value, now);
        if (ActOnPlayer(act)) {
            if (target == 0 || target == me_) return kActProtected;
            if (!Heard(target)) return kActNoPlayer;
            if (listFlags_[target] & kIsAdmin) return kActProtected;
        }
        ask_.act = act;
        ask_.target = (uint8_t)(ActOnPlayer(act) ? target : 0);
        ask_.value = value;
        ask_.id = mixer_.NonZero();
        ask_.left = 4;
        ask_.next = now;
        return kActSent;
    }
    // ---- the fights
    // The players can hurt each other (the server's player or an administrator allows it; off when a session starts).
    bool Fire() const { return mode_ == kHost ? fire_ : mode_ == kClient && listFire_; }
    // This game's player hit player `n` with `item` (0 = bare hands), `rays` rays of the shot. False: it does not count.
    bool Strike(int n, int item, int rays, uint32_t now) {
        if (!Fire() || !Heard(n) || !HitShape(item, rays)) return false;
        WireHit h = {};
        h.kind = kHitOne;
        h.who = (uint8_t)n;
        h.by = (uint8_t)(me_ > 0 ? me_ : 0);
        h.item = (uint16_t)item;
        h.count = (uint8_t)rays;
        h.id = mixer_.NonZero();
        if (mode_ == kClient) return Queue(h, 1u, now);
        return HitAllowed(0, h, now) && Queue(h, (uint8_t)(1u << n), now);
    }
    // This game's player was beaten by player `by`: the server counts it and tells the others.
    void Down(int by, uint32_t now) {
        if (!Fire() || by < 0 || by >= kMaxPlayers || by == me_) return;
        WireHit h = {};
        h.kind = kHitDown;
        h.who = (uint8_t)(me_ > 0 ? me_ : 0);
        h.by = (uint8_t)by;
        h.id = mixer_.NonZero();
        if (mode_ == kClient) Queue(h, 1u, now);
        else CountDown(0, h, now);
    }
    // ---- the race (netrace.h). False: none is on, or the server has not spoken of it for four seconds.
    // `clock` = milliseconds since the start, below zero until it.
    bool Race(RaceView* out, int32_t* clock, uint32_t now) const {
        const RaceView& v = mode_ == kHost ? race_.View() : raceSeen_;
        if (mode_ == kIdle || v.phase == kRaceNone) return false;
        *out = v;
        *clock = mode_ == kHost ? race_.Clock(now) : (int32_t)(now - raceZero_);
        return true;
    }
    // The drivers of the race from the first to the last, by where this game knows them to be; returns how many.
    int RacePlaces(const RaceView& v, int* order) const {
        float x[kMaxPlayers] = {}, z[kMaxPlayers] = {};
        bool known[kMaxPlayers] = {};
        for (int n = 0; n < kMaxPlayers; ++n) {
            const NetPeerState* s = n == me_ ? (ownSent_ ? &own_ : nullptr) : Heard(n) ? &view_[n].last : nullptr;
            if (!s) continue;
            known[n] = true;
            x[n] = s->inCar ? s->carPos[0] : s->pos[0];
            z[n] = s->inCar ? s->carPos[2] : s->pos[2];
        }
        return RaceOrder(v, x, z, known, order);
    }
    // What an administrator chose for everybody: 1..3 a weather, 0 = the game's own.
    int Sky() const { return mode_ == kHost ? sky_ : mode_ == kClient ? listSky_ : 0; }
    // The banned addresses (a server's; the game keeps them in its settings, so they are not part of what a new session forgets).
    void ClearBans() { banCount_ = 0; }
    bool AddBan(uint32_t ip) {
        if (!ip || Banned(ip)) return false;
        if (banCount_ == kMaxBans) {  // the oldest makes room
            for (int i = 1; i < kMaxBans; ++i) bans_[i - 1] = bans_[i];
            --banCount_;
        }
        bans_[banCount_++] = ip;
        return true;
    }
    bool RemoveBan(int i) {
        if (i < 0 || i >= banCount_) return false;
        for (--banCount_; i < banCount_; ++i) bans_[i] = bans_[i + 1];
        return true;
    }
    int BanCount() const { return banCount_; }
    uint32_t BanAt(int i) const { return i >= 0 && i < banCount_ ? bans_[i] : 0; }
    bool Banned(uint32_t ip) const {
        for (int i = 0; i < banCount_; ++i)
            if (bans_[i] == ip) return true;
        return false;
    }
    // What the list of players says about player `n` (this game's own number too). False: he is not in the session.
    bool Line(int n, uint32_t now, PlayerLine* out) const {
        *out = PlayerLine{-1, -1, -1, false, false, 0, 0};
        if (mode_ == kIdle || n < 0 || n >= kMaxPlayers || (n != me_ && !Heard(n))) return false;
        if (mode_ == kHost) {
            if (n) {
                out->ping = view_[n].ping;
                out->loss = view_[n].loss.Percent();
            }
            out->minutes = (int)((now - since_[n]) / 60000u);
            out->admin = n == 0 || admin_[n];
            out->muted = silenced_[n];
            out->wins = wins_[n];
            out->falls = falls_[n];
            return true;
        }
        out->admin = n == 0;
        if (n == 0) {  // this game's own link to the server, measured here
            out->ping = view_[0].ping;
            out->loss = view_[0].loss.Percent();
        }
        if (!haveList_ || now - listAt_ > kListFreshMs) return true;  // (a server of 0.8.38 sends no list)
        if (n) {
            out->ping = listPing_[n] == 0xFFFFu ? -1 : (int)listPing_[n];
            out->loss = listLoss_[n];
            out->admin = (listFlags_[n] & kIsAdmin) != 0;
            out->muted = (listFlags_[n] & kIsMuted) != 0;
        } else {
            out->ping = out->loss = -1;  // the server has no way to itself; the caller's own way to it stands in the caller's line
        }
        out->minutes = listMinutes_[n];
        out->wins = wins_[n];
        out->falls = falls_[n];
        return true;
    }
    // ---- the co-op story (netstory.h). A server that plays one opens the channel; a caller's game answers when it hears it.
    void SetStory(bool on, uint32_t now) {
        if (storyOn_ == on) return;
        storyOn_ = on;
        for (int n = 0; n < kMaxPlayers; ++n) StoryAnew(n, now);
    }
    // The other game speaks the channel: a server asks about a caller, a caller about its server (n = 0).
    bool StoryWith(int n) const { return StoryPeer(n) && story_[n].Heard(); }
    bool TellStory(int n, const StoryMsg& m) { return StoryPeer(n) && story_[n].Tell(m); }
    uint32_t StoryWaiting(int n) const { return StoryPeer(n) ? story_[n].Waiting() : 0; }
    // The next record that came: from the server's callers in turn, each one's in his order. `from` = the caller (a caller's
    // game: 0). On a server `who` in the record is the caller's number, whatever the record said.
    bool NextStory(int* from, StoryMsg* m) {
        for (int n = 0; n < kMaxPlayers; ++n) {
            if (!StoryPeer(n) || !story_[n].Next(m)) continue;
            *from = n;
            if (mode_ == kHost) m->who = (uint8_t)n;
            else if (m->who >= kMaxPlayers) continue;
            return true;
        }
        return false;
    }
    // The enemies this game leads (netfoe.h): to everybody in the story, unanswered; the next one says it better.
    void SendFoes(WireFoes& p) {
        if (me_ < 0 || p.count > kFoesPerPacket) return;
        p.mark = kFoesMark;
        p.version = kVersion;
        p.who = (uint8_t)me_;
        PassFoes(p, me_);
    }
    bool NextFoes(WireFoes* out) {
        if (!foesCount_) return false;
        *out = foes_[foesHead_];
        foesHead_ = (foesHead_ + 1) % kFoesKept;
        --foesCount_;
        return true;
    }
    // Begins the channel with that player anew (its queue ran full, or he lost the thread).
    void StoryAnew(int n, uint32_t now) {
        (void)now;
        if (n < 0 || n >= kMaxPlayers) return;
        story_[n].Reset(mixer_.NonZero());
        storyData_[n].Reset();
        foesData_[n].Reset();
    }
    bool HelloSent() const { return helloSent_; }
    uint32_t Sent() const { return bytesOut_; }  // bytes handed to the socket so far (the tests weigh answers against questions)

    // One datagram as it came from the socket. `now` = a coarse clock in milliseconds, `clock` = the precise one (ClockMs).
    void Receive(const void* data, int size, uint32_t ip, uint16_t port, uint32_t now, uint32_t clock) {
        if (!data || size < 8) return;
        struct {
            uint32_t mark;
            uint16_t version, rest;
        } head;
        Bytes(&head, data, 8);
        if (!OurMark(head.mark)) return;
        if (head.version != kVersion) {
            // ours, but written by another version of the mod: the two cannot play together, and the player should know why
            const bool tells = head.mark != kQueryMark && head.mark != kInfoMark && (mode_ == kHost || (mode_ == kClient && FromServer(ip, port)));
            if (tells && (!versionSaid_ || now - versionSaidAt_ > 60000u)) {
                versionSaid_ = true;
                versionSaidAt_ = now;
                Push(NetEvent::kOtherVersion).a = head.version;
            }
            return;
        }
        if (head.mark == kQueryMark) OnQuery(data, size, ip, port, now);
        else if (head.mark == kInfoMark) OnInfo(data, size, ip, port, now);
        else if (head.mark == kKeyMark) OnKey(data, size, ip, port);
        else if (head.mark == kByeMark) OnBye(data, size, ip, port, now);
        else if (head.mark == kChatMark) OnChat(data, size, ip, port, now);
        else if (head.mark == kAdminMark) OnAdmin(data, size, ip, port, now);
        else if (head.mark == kListMark) OnList(data, size, ip, port, now);
        else if (head.mark == kHitMark) OnHit(data, size, ip, port, now);
        else if (head.mark == kRaceMark) OnRace(data, size, ip, port, now);
        else if (head.mark == kStoryMark) OnStory(data, size, ip, port, now);
        else if (head.mark == kFoesMark) OnFoes(data, size, ip, port, now);
        else if (head.mark == kStateMark) OnState(data, size, ip, port, now, clock);
    }

    // This game's York goes out: a server sends him to each caller (with the caller's number and with who is in the session),
    // a caller to the server, which passes him on.
    void SendState(const NetPeerState& mine, const uint16_t* nick, uint32_t now, uint32_t clock) {
        if (mode_ == kIdle) return;
        if (!helloSent_) {
            helloSent_ = true;
            joinAt_ = now;
        }
        WireState p = {};
        ToWire(mine, &p);
        own_ = mine;  // (a server measures from here how far its own player can reach)
        ownSent_ = true;
        p.seq = ++seqOut_;
        p.time = clock;
        CleanCopy(p.nick, nick, 16);
        if (mode_ == kHost) {
            race_.Move(0, AtTheWheel(mine), mine.carPos[0], mine.carPos[2], now, 0);
            p.present = roster_.Present();
            for (int n = 1; n < kMaxPlayers; ++n) {
                if (!roster_.Used(n)) continue;
                p.you = (uint8_t)n;
                p.key = theirs_[n];
                p.give = KeyFor(seatIp_[n], seatPort_[n]);
                view_[n].Echo(clock, &p);
                Send(&p, sizeof p, seatIp_[n], seatPort_[n]);
            }
        } else {
            p.who = (uint8_t)(me_ > 0 ? me_ : 0);  // (the server knows a caller by his address; this is for whoever reads a capture)
            p.key = theirs_[0];
            p.give = mine_;
            view_[0].Echo(clock, &p);
            Send(&p, sizeof p, serverIp_, serverPort_);
        }
    }

    // A chat line of this game's player: it goes out six times, 150 ms apart (Tick). False: nothing left of it after cleaning.
    bool Say(const uint16_t* text, uint32_t now) {
        if (mode_ == kIdle) return false;
        Out* slot = &out_[0];
        for (Out& o : out_)
            if (!o.left) {
                slot = &o;
                break;
            }
        if (!CleanCopy(slot->text, text, 96)) {
            slot->left = 0;
            return false;
        }
        slot->id = mixer_.NonZero();
        slot->left = 6;
        slot->next = now;
        return true;
    }

    // What time alone brings: the chat copies that are due, players who fell silent, a server that never answered.
    void Tick(uint32_t now) {
        if (mode_ == kIdle) return;
        if (HaveTarget())
            for (Out& o : out_)
                if (o.left && (int32_t)(now - o.next) >= 0) {
                    --o.left;
                    o.next = now + 150;
                    WireChat c = {};
                    c.mark = kChatMark;
                    c.version = kVersion;
                    c.who = (uint8_t)(me_ > 0 ? me_ : 0);
                    c.id = o.id;
                    CleanCopy(c.text, o.text, 96);
                    if (mode_ == kHost) {
                        for (int n = 1; n < kMaxPlayers; ++n)
                            if (roster_.Used(n)) {
                                c.key = theirs_[n];
                                Send(&c, sizeof c, seatIp_[n], seatPort_[n]);
                            }
                    } else {
                        c.key = theirs_[0];
                        Send(&c, sizeof c, serverIp_, serverPort_);
                    }
                }
        if (HaveTarget()) SendHits(now);
        SendStory(now);
        if (mode_ == kHost) RaceTick(now);
        if (mode_ == kClient && raceSeen_.phase != kRaceNone && now - raceHeard_ > kRaceSilentMs) {  // the server speaks of it no more
            raceSeen_.phase = kRaceNone;
            RaceNews(raceSeen_);
        }
        if (mode_ == kHost && (listNow_ || now - listAt_ >= kListEveryMs)) SendList(now);
        if (mode_ == kClient && ask_.left && (int32_t)(now - ask_.next) >= 0) {
            --ask_.left;
            ask_.next = now + 150;
            const WireAdmin a = {kAdminMark, kVersion, ask_.act, ask_.target, theirs_[0], ask_.id, ask_.value};
            Send(&a, sizeof a, serverIp_, serverPort_);
        }
        if (mode_ == kClient && helloSent_ && !view_[0].heard && !told_[0] && !noAnswerSaid_ && (int32_t)(now - joinAt_) > (int32_t)kNoAnswerMs) {
            noAnswerSaid_ = true;
            Push(NetEvent::kNoAnswer);
        }
        for (int n = 0; n < kMaxPlayers; ++n) {
            if (!Heard(n) || (int32_t)(now - view_[n].heardAt) <= (int32_t)kSilentMs) continue;
            if (mode_ == kClient && n == 0) {
                Push(NetEvent::kServerLost);
                ServerGone();
                break;
            }
            // (a caller hears the other callers through the server, which says itself when one of them is gone)
            Gone(n, NetEvent::kSilent);
        }
        if (mode_ == kHost)  // a seat taken by an address that never sent a state worth taking
            for (int seat = roster_.Silent(now, kSilentMs); seat; seat = roster_.Silent(now, kSilentMs)) Gone(seat, NetEvent::kSeatSilent);
        if (now - floodSaidAt_ >= 10000u) {
            floodSaidAt_ = now;
            for (int n = 0; n < kMaxPlayers; ++n)
                if (dropped_[n]) {
                    NetEvent& e = Push(NetEvent::kFlood);
                    e.who = n;
                    e.a = (int)dropped_[n];
                    dropped_[n] = 0;
                }
        }
    }

    // The question of the server list: `q` goes to the local network's broadcast address and to the servers known by address.
    // Answers are taken for three seconds, and only those that repeat the number of this question.
    void Ask(uint32_t now, WireQuery* q) {
        nonce_ = mixer_.NonZero();
        asked_ = true;
        askedAt_ = now;
        *q = WireQuery();
        q->mark = kQueryMark;
        q->version = kVersion;
        q->nonce = nonce_;
    }

    bool Next(NetEvent* out) {
        if (!eventCount_) return false;
        *out = events_[eventHead_];
        eventHead_ = (eventHead_ + 1) % kEvents;
        --eventCount_;
        return true;
    }

private:
    static constexpr int kEvents = 16, kSeen = 24, kHitSeen = 48, kHitsOut = 16;
    struct Out {
        uint32_t id;
        int left;
        uint32_t next;
        uint16_t text[96];
    };

    static void Bytes(void* to, const void* from, int size) {
        for (int i = 0; i < size; ++i) ((uint8_t*)to)[i] = ((const uint8_t*)from)[i];
    }
    template <class T> static bool As(const void* data, int size, T* out) {
        if (size != (int)sizeof(T)) return false;
        Bytes(out, data, (int)sizeof(T));
        return true;
    }
    void Send(const void* data, int size, uint32_t ip, uint16_t port) {
        bytesOut_ += (uint32_t)size;
        if (send_) send_(ctx_, data, size, ip, port);
    }
    bool FromServer(uint32_t ip, uint16_t port) const { return mode_ == kClient && ip == serverIp_ && port == serverPort_; }
    // The server's key for an address: the hash of the address under the server's secret (never 0, which means "none").
    uint32_t KeyFor(uint32_t ip, uint16_t port) const {
        uint8_t m[6];
        for (int i = 0; i < 4; ++i) m[i] = (uint8_t)(ip >> (8 * i));
        m[4] = (uint8_t)port;
        m[5] = (uint8_t)(port >> 8);
        const uint32_t key = (uint32_t)SipHash(secret_, m, 6);
        return key ? key : 1u;
    }
    NetEvent& Push(NetEvent::Kind kind) {
        if (eventCount_ == kEvents) {  // nobody takes them: the newest is not kept
            spare_ = NetEvent();
            return spare_;
        }
        NetEvent& e = events_[(eventHead_ + eventCount_) % kEvents];
        ++eventCount_;
        e = NetEvent();
        e.kind = kind;
        return e;
    }
    void NameOf(int n, uint16_t* to) const {
        for (int i = 0; i < 16; ++i) to[i] = view_[n].nick[i];
        to[15] = 0;
    }
    // A new session, or none: nothing of the one before is kept (the numbers nobody can guess go on, and so does a question
    // of the server list that waits for its answers).
    void Forget(uint32_t now) {
        roster_.Reset();
        for (int n = 0; n < kMaxPlayers; ++n) {
            view_[n].Reset();
            told_[n] = false;
            seatIp_[n] = 0;
            seatPort_[n] = 0;
            theirs_[n] = 0;
            states_[n].Reset();
            chatData_[n].Reset();
            lines_[n].Reset();
            dropped_[n] = 0;
            acts_[n].Reset();
            actData_[n].Reset();
            admin_[n] = silenced_[n] = false;
            hits_[n].Reset();
            hitData_[n].Reset();
            ClearScore(n);
            since_[n] = now;
            actSeen_[n] = 0;
            listPing_[n] = 0xFFFFu;
            listMinutes_[n] = 0;
            listLoss_[n] = listFlags_[n] = 0;
            held_[n].ip = 0;
        }
        locked_ = listLocked_ = haveList_ = listNow_ = false;
        fire_ = listFire_ = ownSent_ = false;
        race_.Reset();
        raceSeen_ = raceSaid_ = RaceView();
        raceData_.Reset();
        raceZero_ = raceHeard_ = 0;
        raceLast_ = 0;
        raceSent_ = now;
        dayId_ = listDayId_ = sky_ = listSky_ = 0;
        placeId_ = listPlaceId_ = place_ = 0;
        dayMinute_ = 0;
        storyOn_ = false;
        foesHead_ = foesCount_ = 0;
        for (int n = 0; n < kMaxPlayers; ++n) StoryAnew(n, now);
        for (HitOut& o : hitOut_) o.left = 0;
        for (uint32_t& id : hitSeen_) id = 0;
        hitSeenAt_ = 0;
        listAt_ = now;
        ask_.left = 0;
        linesAll_.Reset();
        keys_.Reset();
        full_.Reset();
        info_.Reset();
        for (Out& o : out_) o.left = 0;
        for (int i = 0; i < kSeen; ++i) seenId_[i] = 0;
        seenAt_ = 0;
        me_ = -1;
        meAt_ = 0;
        seqOut_ = 0;
        mine_ = 0;
        serverIp_ = 0;
        serverPort_ = 0;
        helloSent_ = noAnswerSaid_ = false;
        joinAt_ = now;
        floodSaidAt_ = now;
        for (uint8_t& b : secret_) b = 0;
    }
    void Bye(uint16_t reason) {
        WireBye b = {kByeMark, kVersion, reason, 0, 0};
        if (mode_ == kHost) {
            for (int n = 1; n < kMaxPlayers; ++n)
                if (roster_.Used(n)) {
                    b.key = theirs_[n];
                    Send(&b, sizeof b, seatIp_[n], seatPort_[n]);
                }
        } else if (mode_ == kClient) {
            b.key = theirs_[0];
            Send(&b, sizeof b, serverIp_, serverPort_);
        }
    }
    // A player is no longer there (he said goodbye, fell silent, or the server no longer names him).
    void Gone(int n, NetEvent::Why why) {
        if (n < 0 || n >= kMaxPlayers) return;
        if (told_[n]) {
            NetEvent& e = Push(NetEvent::kGone);
            e.who = n;
            e.a = why;
            NameOf(n, e.name);
        }
        view_[n].Reset();
        told_[n] = false;
        if (mode_ == kHost) StoryAnew(n, 0);
        if (mode_ == kHost) {  // the place is free for the next caller
            roster_.Free(n);
            theirs_[n] = 0;
            admin_[n] = silenced_[n] = false;  // (the right was his, not the place's)
            ClearScore(n);
            race_.Gone(n);
        }
    }
    // A caller lost its server: nobody is heard any more. It keeps calling the server's address. (Its player has just been told
    // that the server is gone: "it does not answer" is not said on top of that.)
    void ServerGone() {
        for (int n = 0; n < kMaxPlayers; ++n) {
            view_[n].Reset();
            told_[n] = false;
        }
        noAnswerSaid_ = true;
        StoryAnew(0, 0);
        Push(NetEvent::kStoryLost).who = 0;
    }
    bool Seen(int who, uint32_t id) const {
        for (int i = 0; i < kSeen; ++i)
            if (seenId_[i] == id && seenWho_[i] == who) return true;
        return false;
    }

    // Player `n` of a server is told why and put out. His address is not let in again for half a minute (a ban: until it is lifted).
    void PutOut(int n, uint16_t reason, uint32_t now) {
        const WireBye b = {kByeMark, kVersion, reason, theirs_[n], 0};
        for (int i = 0; i < 3; ++i) Send(&b, sizeof b, seatIp_[n], seatPort_[n]);
        Held* slot = &held_[0];
        for (Held& h : held_) {
            if (!h.ip || h.ip == seatIp_[n] || (int32_t)(now - h.until) >= 0) {
                slot = &h;
                break;
            }
            if ((int32_t)(slot->until - h.until) > 0) slot = &h;
        }
        slot->ip = seatIp_[n];
        slot->until = now + kKickHoldMs;
        Gone(n, NetEvent::kPutOut);
    }
    bool HeldOut(uint32_t ip, uint32_t now) const {
        for (const Held& h : held_)
            if (h.ip == ip && (int32_t)(now - h.until) < 0) return true;
        return false;
    }
    // The one place where an act is done, for the server's own player (by = 0) and for an administrator among the callers.
    ActResult DoAct(int by, uint8_t act, int target, uint32_t value, uint32_t now) {
        if (mode_ != kHost || by < 0 || by >= kMaxPlayers || (by && !admin_[by])) return kActNoRight;
        if (act < kActKick || act > kLastAct || !ActValueOk(act, value)) return kActNoRight;
        if (!ActOnPlayer(act)) {
            target = 0;
            if (act == kActLock || act == kActUnlock) locked_ = act == kActLock;
            if (act == kActFireOn || act == kActFireOff) fire_ = act == kActFireOn;
            if (act == kActTime && value < kTimeStop) {
                dayMinute_ = (uint16_t)value;
                if (!++dayId_) dayId_ = 1;  // (0 = never set)
            }
            if (act == kActWeather) sky_ = (uint8_t)(value & 3u);
            if (act == kActGather) {
                place_ = (uint8_t)value;
                if (!++placeId_) placeId_ = 1;
            }
            if (act == kActRace && value) race_.Start((int)value, now);
            if (act == kActRace && !value) race_.Stop();
        } else {
            if (target == 0 || target == by) return kActProtected;
            if (!roster_.Used(target) || !told_[target]) return kActNoPlayer;
            if (by && admin_[target]) return kActProtected;
        }
        NetEvent& e = Push(NetEvent::kAct);
        e.who = by;
        e.a = act;
        e.b = ActOnPlayer(act) ? target : (int)value;
        if (target) {
            NameOf(target, e.name);
            e.ip = seatIp_[target];
        }
        if (act == kActMute || act == kActUnmute) silenced_[target] = act == kActMute;
        if (act == kActBan) AddBan(seatIp_[target]);
        if (act == kActKick || act == kActBan) PutOut(target, act == kActBan ? kByeBanned : kByeKicked, now);
        listNow_ = true;
        return kActDone;
    }
    void OnAdmin(const void* data, int size, uint32_t ip, uint16_t port, uint32_t now) {
        WireAdmin a;
        if (mode_ != kHost || !As(data, size, &a) || !a.id) return;
        const int who = roster_.Find(ip, port);
        if (!who || a.key != KeyFor(ip, port)) return;
        if (!actData_[who].Take(now, kActDataMilli, kActDataBurst)) {
            ++dropped_[who];
            return;
        }
        if (a.id == actSeen_[who] || !admin_[who]) return;
        if (!acts_[who].Take(now, kActsMilli, kActsBurst)) return;
        actSeen_[who] = a.id;
        DoAct(who, a.act, a.target < kMaxPlayers ? a.target : 0, a.value, now);
    }
    void SendList(uint32_t now) {
        listAt_ = now;
        listNow_ = false;
        WireList l = {};
        l.mark = kListMark;
        l.version = kVersion;
        l.locked = locked_ ? 1 : 0;
        l.fire = fire_ ? 1 : 0;
        l.dayId = dayId_;
        l.minute = dayMinute_;
        l.weather = sky_;
        l.placeId = placeId_;
        l.place = place_;
        for (int n = 0; n < kMaxPlayers; ++n) {
            PlayerLine line;
            const bool here = Line(n, now, &line);
            l.ping[n] = (uint16_t)(here && line.ping >= 0 ? line.ping : 0xFFFF);
            l.minutes[n] = (uint16_t)(here && line.minutes < 0xFFFF ? line.minutes : 0);
            l.loss[n] = (uint8_t)(here && line.loss > 0 ? line.loss : 0);
            l.wins[n] = (uint8_t)(here ? line.wins : 0);
            l.falls[n] = (uint8_t)(here ? line.falls : 0);
            l.flags[n] = (uint8_t)(here ? (line.admin ? kIsAdmin : 0) | (line.muted ? kIsMuted : 0) : 0);
        }
        for (int n = 1; n < kMaxPlayers; ++n)
            if (roster_.Used(n)) {
                l.key = theirs_[n];
                Send(&l, sizeof l, seatIp_[n], seatPort_[n]);
            }
    }
    void OnList(const void* data, int size, uint32_t ip, uint16_t port, uint32_t now) {
        WireList l;
        if (!As(data, size, &l) || !FromServer(ip, port) || l.key != mine_) return;
        if (!acts_[0].Take(now, kActDataMilli, kActDataBurst)) return;
        const bool was = AmAdmin(), first = !haveList_;
        haveList_ = true;
        listAt_ = now;
        listLocked_ = l.locked == 1;
        for (int n = 0; n < kMaxPlayers; ++n) {
            listPing_[n] = l.ping[n] < 5000 ? l.ping[n] : (uint16_t)0xFFFF;
            listMinutes_[n] = l.minutes[n];
            listLoss_[n] = l.loss[n] <= 100 ? l.loss[n] : (uint8_t)100;
            listFlags_[n] = l.flags[n] & (kIsAdmin | kIsMuted);
            wins_[n] = l.wins[n];
            falls_[n] = l.falls[n];
        }
        if (listFire_ != (l.fire == 1)) {
            listFire_ = l.fire == 1;
            Push(NetEvent::kFire).a = listFire_ ? 1 : 0;
        }
        // (a time set before this game came is not set again: the server's clock is what everybody follows)
        if (l.dayId != listDayId_ && !first && l.minute < kTimeStop && days_.Take(now, kDaysMilli, kDaysBurst)) Push(NetEvent::kDaySet).a = l.minute;
        listDayId_ = l.dayId;
        // (nor is a call followed that was made before this game came)
        if (l.placeId != listPlaceId_ && !first && PlaceOk(l.place) && days_.Take(now, kDaysMilli, kDaysBurst)) Push(NetEvent::kGather).a = l.place;
        listPlaceId_ = l.placeId;
        if (l.weather <= 3 && l.weather != listSky_ && days_.Take(now, kDaysMilli, kDaysBurst)) {
            listSky_ = l.weather;
            Push(NetEvent::kSky).a = listSky_;
        }
        if (AmAdmin() != was) Push(NetEvent::kRights).a = was ? 0 : 1;
    }

    // ---- the co-op story
    bool StoryPeer(int n) const {
        if (n < 0 || n >= kMaxPlayers) return false;
        return mode_ == kHost ? storyOn_ && n > 0 && roster_.Used(n) && told_[n] : mode_ == kClient && n == 0 && told_[0];
    }
    void SendStory(uint32_t now) {
        for (int n = 0; n < kMaxPlayers; ++n) {
            if (!StoryPeer(n) || (mode_ == kClient && !story_[0].Heard())) continue;  // (a caller waits until its server speaks of it)
            WireStory p;
            for (int k = 0; k < 6 && story_[n].Due(now, &p); ++k) {
                p.mark = kStoryMark;
                p.version = kVersion;
                p.key = theirs_[n];
                // (what is not used stays at home: a datagram as long as its records)
                Send(&p, (int)(sizeof p - sizeof p.msg + (unsigned)p.count * sizeof(StoryMsg)), mode_ == kHost ? seatIp_[n] : serverIp_, mode_ == kHost ? seatPort_[n] : serverPort_);
            }
            if (story_[n].TakeRestart()) {
                StoryAnew(n, now);
                Push(NetEvent::kStoryLost).who = n;
            }
        }
    }
    void OnStory(const void* data, int size, uint32_t ip, uint16_t port, uint32_t now) {
        WireStory p = WireStory();
        const int head = (int)(sizeof p - sizeof p.msg);
        if (mode_ == kIdle || size < head || size > (int)sizeof p) return;
        Bytes(&p, data, size);
        if (p.count > kStoryPerPacket || size != head + (int)(p.count * sizeof(StoryMsg))) return;
        int from = 0;
        if (mode_ == kHost) {
            from = roster_.Find(ip, port);
            if (!from || p.key != KeyFor(ip, port)) return;
        } else if (!FromServer(ip, port) || p.key != mine_) {
            return;
        }
        if (!StoryPeer(from)) return;
        if (!storyData_[from].Take(now, kStoryMilli, kStoryBurst)) {
            ++dropped_[from];
            return;
        }
        story_[from].Take(p);
    }

    // To everybody but `from`: a server to its callers, a caller to his server.
    void PassFoes(WireFoes& p, int from) {
        for (int n = 0; n < kMaxPlayers; ++n) {
            if (n == from || !StoryWith(n)) continue;
            p.key = theirs_[n];
            Send(&p, FoesSize(p.count), mode_ == kHost ? seatIp_[n] : serverIp_, mode_ == kHost ? seatPort_[n] : serverPort_);
        }
    }
    void OnFoes(const void* data, int size, uint32_t ip, uint16_t port, uint32_t now) {
        WireFoes p = WireFoes();
        if (mode_ == kIdle || size < FoesSize(0) || size > (int)sizeof p) return;
        Bytes(&p, data, size);
        int from = 0;
        if (mode_ == kHost) {
            from = roster_.Find(ip, port);
            if (!from || p.key != KeyFor(ip, port)) return;
            p.who = (uint8_t)from;  // (whatever it said)
        } else if (!FromServer(ip, port) || p.key != mine_) {
            return;
        }
        if (!StoryPeer(from) || !FoesOk(p, size) || p.who == me_) return;
        if (!foesData_[from].Take(now, mode_ == kHost ? kFoesMilli : 3 * kFoesMilli, kFoesBurst)) {
            ++dropped_[from];
            return;
        }
        if (mode_ == kHost) PassFoes(p, from);
        if (foesCount_ == kFoesKept) {  // nobody takes them: the oldest goes
            foesHead_ = (foesHead_ + 1) % kFoesKept;
            --foesCount_;
        }
        foes_[(foesHead_ + foesCount_++) % kFoesKept] = p;
    }

    // ---- hits
    static bool HitShape(int item, int rays) { return (item == 0 || WeaponItem(item)) && rays >= 1 && rays <= kMaxRays; }
    void ClearScore(int n) {
        wins_[n] = falls_[n] = 0;
        downAt_[n] = 0;
        downYet_[n] = false;
        for (int k = 0; k < kMaxPlayers; ++k) hitYet_[n][k] = hitYet_[k][n] = false;
    }
    // Goes out to the players in `to` (a caller: to its server), three times over. False: no room, which takes sixteen hits
    // within an eighth of a second.
    bool Queue(const WireHit& h, uint8_t to, uint32_t now) {
        for (HitOut& o : hitOut_)
            if (!o.left) {
                o.hit = h;
                o.hit.mark = kHitMark;
                o.hit.version = kVersion;
                o.to = to;
                o.left = kHitCopies;
                o.next = now;
                return true;
            }
        return false;
    }
    void SendHits(uint32_t now) {
        for (HitOut& o : hitOut_) {
            if (!o.left || (int32_t)(now - o.next) < 0) continue;
            --o.left;
            o.next = now + kHitGapMs;
            WireHit h = o.hit;
            if (mode_ == kClient) {
                h.key = theirs_[0];
                Send(&h, sizeof h, serverIp_, serverPort_);
                continue;
            }
            for (int n = 1; n < kMaxPlayers; ++n)
                if ((o.to & (1u << n)) && roster_.Used(n)) {
                    h.key = theirs_[n];
                    Send(&h, sizeof h, seatIp_[n], seatPort_[n]);
                }
        }
    }
    bool HitSeen(uint32_t id) const {
        for (uint32_t s : hitSeen_)
            if (s == id) return true;
        return false;
    }
    const NetPeerState* Stand(int n) const { return n ? (Heard(n) ? &view_[n].last : nullptr) : ownSent_ ? &own_ : nullptr; }
    // The server's judgement of one hit: `by` can reach the one he says he hit. It is remembered for the count of the fights.
    bool HitAllowed(int by, const WireHit& h, uint32_t now) {
        const int n = h.who;
        if (!fire_ || n >= kMaxPlayers || n == by || !HitShape(h.item, h.count)) return false;
        const NetPeerState *a = Stand(by), *b = Stand(n);
        if (!a || !b || a->paused || b->paused || a->inCar || b->inCar || a->passenger || b->passenger || !SamePlace(a->zone, b->zone)) return false;
        const float dx = a->pos[0] - b->pos[0], dy = a->pos[1] - b->pos[1], dz = a->pos[2] - b->pos[2], reach = HitReach(h.item);
        if (!(dx * dx + dy * dy + dz * dz <= reach * reach)) return false;
        hitAt_[n][by] = now;
        hitYet_[n][by] = true;
        return true;
    }
    // Player `n` says he was beaten. The server believes it when the one he names hit him in the last ten seconds.
    void CountDown(int n, const WireHit& h, uint32_t now) {
        const int by = h.by;
        if (!fire_ || by >= kMaxPlayers || by == n || !hitYet_[n][by] || now - hitAt_[n][by] > kDownMemoryMs) return;
        if (downYet_[n] && now - downAt_[n] < kDownGapMs) return;
        downYet_[n] = true;
        downAt_[n] = now;
        for (int k = 0; k < kMaxPlayers; ++k) hitYet_[n][k] = false;
        if (falls_[n] < 255) ++falls_[n];
        if (wins_[by] < 255) ++wins_[by];
        listNow_ = true;
        WireHit out = {};
        out.kind = kHitDown;
        out.who = (uint8_t)n;
        out.by = (uint8_t)by;
        out.id = mixer_.NonZero();
        Queue(out, 0x0E, now);
        TellDown(n, by);
    }
    void TellDown(int n, int by) {
        NetEvent& e = Push(NetEvent::kDown);
        e.who = n;
        e.a = by;
        if (n != me_) NameOf(n, e.name);
    }
    void OnHit(const void* data, int size, uint32_t ip, uint16_t port, uint32_t now) {
        WireHit h;
        if (mode_ == kIdle || !As(data, size, &h) || !h.id || (h.kind != kHitOne && h.kind != kHitDown)) return;
        int from = 0;
        if (mode_ == kHost) {
            from = roster_.Find(ip, port);
            if (!from || h.key != KeyFor(ip, port)) return;
        } else if (!FromServer(ip, port) || h.key != mine_) {
            return;
        }
        const uint32_t many = mode_ == kHost ? 1u : 3u;
        if (!hitData_[from].Take(now, kHitDataMilli * many, kHitDataBurst * many)) {
            ++dropped_[from];
            return;
        }
        if (HitSeen(h.id)) return;
        if (!hits_[from].Take(now, kHitsMilli * many, kHitsBurst * many)) return;
        hitSeen_[hitSeenAt_++ % kHitSeen] = h.id;
        if (mode_ == kHost) {  // whose datagram it is says the address, not the datagram
            if (h.kind == kHitDown) {
                CountDown(from, h, now);
                return;
            }
            if (!HitAllowed(from, h, now)) return;
            if (h.who == 0) {
                TellHit(from, h);
                return;
            }
            WireHit out = {};
            out.kind = kHitOne;
            out.who = h.who;
            out.by = (uint8_t)from;
            out.item = h.item;
            out.count = h.count;
            out.id = mixer_.NonZero();
            Queue(out, (uint8_t)(1u << h.who), now);
            return;
        }
        if (h.who >= kMaxPlayers || h.by >= kMaxPlayers || h.who == h.by) return;
        if (h.kind == kHitDown) {
            TellDown(h.who, h.by);
            return;
        }
        if (!listFire_ || h.who != me_ || !Heard(h.by) || !HitShape(h.item, h.count)) return;
        TellHit(h.by, h);
    }
    void TellHit(int by, const WireHit& h) {
        NetEvent& e = Push(NetEvent::kHit);
        e.who = by;
        e.a = h.item;
        e.b = h.count;
    }

    void OnQuery(const void* data, int size, uint32_t ip, uint16_t port, uint32_t now) {
        WireQuery q;
        if (mode_ != kHost || !As(data, size, &q)) return;
        // at most eight answers a second: a server's port may be open to the whole internet, and an answer is larger than a question
        if (!info_.Take(now, kInfoMilli, kInfoBurst)) return;
        WireInfo info = {};
        info.mark = kInfoMark;
        info.version = kVersion;
        info.players = (uint16_t)roster_.Count();
        info.nonce = q.nonce;
        for (int i = 0; i < 24; ++i) info.name[i] = name_[i];
        for (int i = 0; i < 16; ++i) info.nick[i] = nick_[i];
        Send(&info, sizeof info, ip, port);
    }
    void OnInfo(const void* data, int size, uint32_t ip, uint16_t port, uint32_t now) {
        WireInfo info;
        if (!As(data, size, &info)) return;
        if (!asked_ || now - askedAt_ > kInfoWindowMs || info.nonce != nonce_) return;  // an answer nobody asked for
        if (!answers_.Take(now, kAnswersMilli, kAnswersBurst)) return;
        NetEvent& e = Push(NetEvent::kInfo);
        e.ip = ip;
        e.port = port;
        e.a = info.players >= 1 && info.players <= kMaxPlayers ? info.players : 1;
        CleanCopy(e.name, info.name, 24);
        CleanCopy(e.text, info.nick, 16);
    }
    void OnKey(const void* data, int size, uint32_t ip, uint16_t port) {
        WireKey k;
        if (mode_ != kClient || !As(data, size, &k) || !FromServer(ip, port)) return;
        if (k.key != mine_ || !k.give) return;  // not an answer to a state of this session
        theirs_[0] = k.give;
    }
    void OnBye(const void* data, int size, uint32_t ip, uint16_t port, uint32_t now) {
        WireBye b;
        if (!As(data, size, &b)) return;
        if (mode_ == kClient) {
            if (!FromServer(ip, port) || b.key != mine_) return;
            if (b.reason == kByeFull) {
                // only a game that has not been let in yet takes "full": a guest whose address changed on the way is not
                // thrown out by the answer meant for a stranger
                if (view_[0].heard || told_[0]) return;
                Push(NetEvent::kFull);
                Forget(now);
                mode_ = kIdle;
                return;
            }
            if (b.reason == kByeKicked || b.reason == kByeBanned || (b.reason == kByeLocked && !view_[0].heard && !told_[0])) {
                Push(NetEvent::kOut).a = b.reason;
                Forget(now);
                mode_ = kIdle;
                return;
            }
            if (b.reason != kByeLeft) return;
            if (told_[0]) Push(NetEvent::kClosed);
            ServerGone();
            return;
        }
        if (mode_ != kHost || b.reason != kByeLeft) return;  // (a server is not switched off by its guest)
        const int seat = roster_.Find(ip, port);
        if (seat && b.key == KeyFor(ip, port)) Gone(seat, NetEvent::kLeft);
    }
    void OnChat(const void* data, int size, uint32_t ip, uint16_t port, uint32_t now) {
        WireChat c;
        if (!As(data, size, &c) || !c.id) return;
        int who = 0;
        if (mode_ == kHost) {
            who = roster_.Find(ip, port);
            if (!who || c.key != KeyFor(ip, port)) return;
            if (!chatData_[who].Take(now, kChatDataMilli, kChatDataBurst)) {
                ++dropped_[who];
                return;
            }
            if (silenced_[who]) return;  // an administrator took his voice: neither shown nor passed on
        } else if (mode_ == kClient) {
            if (!FromServer(ip, port) || c.key != mine_) return;
            if (!chatData_[0].Take(now, kServerChatDataMilli, kServerChatDataBurst)) {
                ++dropped_[0];
                return;
            }
            who = c.who;  // the server says whose line it is
            if (who >= kMaxPlayers || who == me_) return;
        } else {
            return;
        }
        c.text[95] = 0;
        const int length = CleanText(c.text, 96);
        for (int i = length; i < 96; ++i) c.text[i] = 0;  // (nothing after the end of the line is passed on)
        if (!Seen(who, c.id)) {
            // a new line: each player may say one and a half a second (five at once). A line that is refused is neither shown
            // nor passed on (a later copy of it may still find room)
            if (!lines_[who].Take(now, kLinesMilli, kLinesBurst) || (mode_ == kClient && !linesAll_.Take(now, kServerLinesMilli, kServerLinesBurst))) {
                ++dropped_[mode_ == kHost ? who : 0];
                return;
            }
            seenId_[seenAt_ % kSeen] = c.id;
            seenWho_[seenAt_ % kSeen] = (uint8_t)who;
            ++seenAt_;
            if (length) {
                NetEvent& e = Push(NetEvent::kChat);
                e.who = who;
                for (int i = 0; i < 96; ++i) e.text[i] = c.text[i];
                NameOf(who, e.name);
            }
        }
        // a server passes a caller's line on to the other callers (every copy: they tell copies apart by the id), under the
        // number of the caller it came from, whatever the datagram itself said
        if (mode_ == kHost && length) {
            c.who = (uint8_t)who;
            c.spare = 0;
            for (int n = 1; n < kMaxPlayers; ++n)
                if (n != who && roster_.Used(n)) {
                    c.key = theirs_[n];
                    Send(&c, sizeof c, seatIp_[n], seatPort_[n]);
                }
        }
    }
    // ---- the race
    // He can take part: at the wheel of a car of his own, outdoors in the town (all three circuits are there).
    static bool AtTheWheel(const NetPeerState& s) { return s.inCar && !s.passenger && s.zone[0] == 0; }
    void RaceTick(uint32_t now) {
        race_.Tick(now);
        const RaceView& v = race_.View();
        const bool moved = RaceNews(v);
        // (after the last word of a race four more say that it is over)
        if (v.phase != kRaceNone) raceLast_ = 4;
        else if (!raceLast_) return;
        if (!moved && now - raceSent_ < kRaceEveryMs) return;
        if (v.phase == kRaceNone) --raceLast_;
        raceSent_ = now;
        WireRace w = {};
        w.mark = kRaceMark;
        w.version = kVersion;
        w.id = v.id;
        w.course = v.course;
        w.clock = race_.Clock(now);
        w.phase = v.phase;
        w.entrants = v.entrants;
        w.gone = v.gone;
        for (int n = 0; n < kMaxPlayers; ++n) {
            w.passed[n] = v.passed[n];
            w.took[n] = v.took[n];
        }
        for (int n = 1; n < kMaxPlayers; ++n)
            if (roster_.Used(n)) {
                w.key = theirs_[n];
                Send(&w, sizeof w, seatIp_[n], seatPort_[n]);
            }
    }
    void OnRace(const void* data, int size, uint32_t ip, uint16_t port, uint32_t now) {
        WireRace w;
        if (!As(data, size, &w) || !FromServer(ip, port) || w.key != mine_) return;
        if (!raceData_.Take(now, kRaceMilli, kRaceBurst)) return;
        RaceView v = {};
        v.id = w.id;
        v.course = w.course;
        v.phase = w.phase;
        v.entrants = w.entrants;
        v.gone = w.gone;
        for (int n = 0; n < kMaxPlayers; ++n) {
            v.passed[n] = w.passed[n];
            v.took[n] = w.took[n];
        }
        if (!RaceViewOk(v) || w.clock < -(int32_t)(kRaceGatherMs + kRaceGridMs) || w.clock > (int32_t)(kRaceLimitMs + kRaceOverMs + 1000u)) return;
        // The moment of the start on this game's clock: the datagram that was the shortest on its way knows it best.
        const uint32_t zero = now - (uint32_t)w.clock;
        if (v.id != raceSeen_.id || raceSeen_.phase == kRaceNone || (int32_t)(raceZero_ - zero) > 0) raceZero_ = zero;
        // (one that was overtaken on the way takes nothing back)
        if (v.id == raceSeen_.id && raceSeen_.phase != kRaceNone && v.phase != kRaceNone) {
            if (v.phase < raceSeen_.phase) return;
            for (int n = 0; n < kMaxPlayers; ++n)
                if (v.passed[n] < raceSeen_.passed[n]) return;
        }
        raceHeard_ = now;
        raceSeen_ = v;
        RaceNews(v);
    }
    // Tells this game's player what is new in the race. True: something is.
    bool RaceNews(const RaceView& v) {
        RaceView was = raceSaid_;
        raceSaid_ = v;
        if (v.id != was.id) {
            was = RaceView();
            if (v.phase == kRaceGather) Tell(NetEvent::kRaceCalled, v.course);
            if (v.phase != kRaceGather) was.phase = v.phase;  // (joined in the middle: what went before is not told)
            if (v.phase != kRaceGather)
                for (int n = 0; n < kMaxPlayers; ++n) was.took[n] = v.took[n];
        }
        for (int n = 0; n < kMaxPlayers; ++n)
            if (v.took[n] && !was.took[n]) {
                NetEvent& e = Tell(NetEvent::kRaceDone, (int)v.took[n]);
                e.who = n;
                if (n != me_) NameOf(n, e.name);
            }
        if (v.phase != was.phase) {
            if (v.phase == kRaceGrid) Tell(NetEvent::kRaceLined, 0);
            if (v.phase == kRaceRun) Tell(NetEvent::kRaceGo, 0);
            if (v.phase == kRaceOver) Tell(NetEvent::kRaceEnded, 0);
            if (v.phase == kRaceNone && was.phase != kRaceOver && was.phase != kRaceNone) Tell(NetEvent::kRaceOff, 0);
        }
        return v.id != was.id || v.phase != was.phase;
    }
    NetEvent& Tell(NetEvent::RaceNews news, int value) {
        NetEvent& e = Push(NetEvent::kRace);
        e.a = news;
        e.b = value;
        return e;
    }

    void OnState(const void* data, int size, uint32_t ip, uint16_t port, uint32_t now, uint32_t clock) {
        WireState p;
        if (mode_ == kIdle || !As(data, size, &p) || !ValidState(p)) return;
        int who = 0;
        if (mode_ == kHost) {
            const uint32_t key = KeyFor(ip, port);
            if (p.key != key) {
                // No key, or not this server's: the address gets the key (a datagram an eighth of the state's weight, so
                // nothing is gained by asking in somebody else's name), and nothing of the state is used. A caller that was
                // started again asks this way too.
                if (keys_.Take(now, kKeysMilli, kKeysBurst)) {
                    const WireKey k = {kKeyMark, kVersion, 0, p.give, key, {0, 0}};
                    Send(&k, sizeof k, ip, port);
                }
                return;
            }
            who = roster_.Find(ip, port);
            if (!who) {  // a new caller, or one the server has from another port
                bool moved = false;
                const uint16_t shut = Banned(ip) ? kByeBanned : HeldOut(ip, now) ? kByeKicked : locked_ ? kByeLocked : kByeLeft;
                if (shut != kByeLeft) {
                    if (full_.Take(now, kFullMilli, kFullBurst)) {
                        const WireBye b = {kByeMark, kVersion, shut, p.give, 0};
                        Send(&b, sizeof b, ip, port);
                    }
                    return;
                }
                who = roster_.Admit(ip, port, now, &moved);
                if (!who) {  // every place is taken: told so (twice a second at most), so his game can say it
                    if (full_.Take(now, kFullMilli, kFullBurst)) {
                        const WireBye b = {kByeMark, kVersion, kByeFull, p.give, 0};
                        Send(&b, sizeof b, ip, port);
                    }
                    return;
                }
                if (moved) {
                    NetEvent& e = Push(NetEvent::kMoved);
                    e.who = who;
                    e.a = port;
                    e.b = seatPort_[who];
                } else {
                    told_[who] = false;
                    since_[who] = now;
                }
                // Known by his address alone here, and several people can be behind one address: the right to put others out is
                // not carried over to whoever calls from there now. That he was silenced is.
                admin_[who] = false;
                if (!moved) silenced_[who] = false;
                actSeen_[who] = 0;
                hits_[who].Reset();
                hitData_[who].Reset();
                seatIp_[who] = ip;
                seatPort_[who] = port;
                view_[who].Reset();
                states_[who].Reset();
                chatData_[who].Reset();
                lines_[who].Reset();
            }
            theirs_[who] = p.give;
            if (!states_[who].Take(now, kStatesMilli, kStatesBurst)) {
                ++dropped_[who];
                return;
            }
            roster_.Heard(who, now);
        } else {
            if (!FromServer(ip, port) || p.key != mine_) return;
            if (!states_[0].Take(now, kServerStatesMilli, kServerStatesBurst)) {
                ++dropped_[0];
                return;
            }
            if (p.give) theirs_[0] = p.give;
            if (p.you > 0 && p.you != me_) {
                // the server gives a caller his number once; another one is taken (a place lost and found again), but not
                // more often than every two seconds
                if (me_ >= 0 && now - meAt_ < kNumberHoldMs) return;
                me_ = p.you;
                meAt_ = now;
                view_[me_].Reset();
                told_[me_] = false;
                Push(NetEvent::kNumber).who = me_;
            }
            who = p.who;
            if (who == me_) return;  // this game's own state (the server sends none back; whatever did is not followed)
        }
        PeerView& v = view_[who];
        const bool wasMuted = v.Muted(now);
        const PeerView::Took took = v.Take(p, clock, now, mode_ == kHost || who == 0);
        if (took == PeerView::kOld) return;
        if (took == PeerView::kRestarted) {
            NetEvent& e = Push(NetEvent::kRestarted);
            e.who = who;
            e.a = (int)p.seq;
        }
        if (mode_ == kHost) {  // passed on to the other callers
            race_.Move(who, AtTheWheel(v.last), v.last.carPos[0], v.last.carPos[2], now, v.ping);
            WireState q;
            const uint8_t present = roster_.Present();
            for (int n = 1; n < kMaxPlayers; ++n)
                if (n != who && roster_.Used(n)) {
                    Relayed(p, who, n, present, theirs_[n], KeyFor(seatIp_[n], seatPort_[n]), &q);
                    Send(&q, sizeof q, seatIp_[n], seatPort_[n]);
                }
        } else if (who == 0) {  // a caller the server no longer names has left
            for (int n = 1; n < kMaxPlayers; ++n)
                if (n != me_ && view_[n].heard && !(p.present & (1u << n))) Gone(n, NetEvent::kNotNamed);
        }
        if (!told_[who]) {
            told_[who] = true;
            NetEvent& e = Push(NetEvent::kHeard);
            e.who = who;
            e.a = mode_ == kClient && who ? 1 : 0;
            e.ip = ip;
            e.port = port;
            NameOf(who, e.name);
        }
        if (!wasMuted && v.Muted(now)) {
            NetEvent& e = Push(NetEvent::kMuted);
            e.who = who;
            e.a = (int)v.mutedSeconds;
            NameOf(who, e.name);
        }
    }

    SendFn send_;
    void* ctx_;
    Mixer mixer_;
    uint8_t mode_;
    int me_;
    uint32_t meAt_;
    Roster roster_;
    uint32_t seatIp_[kMaxPlayers];    // a server: where each caller is
    uint16_t seatPort_[kMaxPlayers];
    uint32_t theirs_[kMaxPlayers];    // the key each of them gave, to send back (a caller: [0] = the server's key for it)
    uint8_t secret_[16];              // a server's secret
    uint32_t mine_;                   // a caller: the key it gives the server
    uint32_t serverIp_;
    uint16_t serverPort_;
    PeerView view_[kMaxPlayers];      // the other players by their numbers (this game's own number is never used)
    bool told_[kMaxPlayers];          // "he is in the game" was said for that player
    uint32_t seqOut_;
    bool helloSent_, noAnswerSaid_;   // the first state of this session went out (the "no answer" clock starts there)
    uint32_t joinAt_;
    bool versionSaid_;
    uint32_t versionSaidAt_;
    Meter states_[kMaxPlayers], chatData_[kMaxPlayers], lines_[kMaxPlayers], linesAll_, keys_, full_, info_, answers_;
    uint32_t dropped_[kMaxPlayers], floodSaidAt_;
    Out out_[4];                      // chat lines that go out
    uint32_t seenId_[kSeen];          // chat lines taken already: whose, and the line's id
    uint8_t seenWho_[kSeen];
    uint32_t seenAt_;
    bool asked_;                      // the list's question: when it went out and the number its answers must repeat
    uint32_t askedAt_, nonce_;
    uint16_t name_[24], nick_[16];    // a server: what it says about itself in the list
    // the administrators and the players' list
    struct Held {
        uint32_t ip, until;
    } held_[kMaxPlayers];             // addresses put out a moment ago
    uint32_t bans_[kMaxBans];
    int banCount_;
    bool admin_[kMaxPlayers], silenced_[kMaxPlayers], locked_;
    uint32_t since_[kMaxPlayers], actSeen_[kMaxPlayers];
    Meter acts_[kMaxPlayers], actData_[kMaxPlayers];
    struct {
        uint8_t act, target;
        int left;
        uint32_t id, next, value;
    } ask_;                           // a caller: the act that goes out
    bool haveList_, listLocked_, listNow_;
    uint32_t listAt_;                 // a server: when the list last went out; a caller: when it came
    uint16_t listPing_[kMaxPlayers], listMinutes_[kMaxPlayers];
    uint8_t listLoss_[kMaxPlayers], listFlags_[kMaxPlayers];
    // the fights
    struct HitOut {
        WireHit hit;
        uint8_t to;                   // a server: bit n = goes to player n
        int left;
        uint32_t next;
    } hitOut_[kHitsOut];
    Meter hits_[kMaxPlayers], hitData_[kMaxPlayers], days_;
    uint32_t hitSeen_[kHitSeen], hitSeenAt_;
    bool fire_, listFire_, ownSent_;
    NetPeerState own_;                // this game's York as he last went out
    uint32_t hitAt_[kMaxPlayers][kMaxPlayers];  // [n][by]: when `by` last hit player n
    bool hitYet_[kMaxPlayers][kMaxPlayers];
    uint32_t downAt_[kMaxPlayers];
    bool downYet_[kMaxPlayers];
    uint8_t wins_[kMaxPlayers], falls_[kMaxPlayers];
    // the race: the server's own, and what a caller was told of it
    RaceRun race_;
    RaceView raceSeen_, raceSaid_;
    uint32_t raceZero_, raceHeard_, raceSent_;
    int raceLast_;
    Meter raceData_;
    // the time and the weather an administrator chose
    uint8_t dayId_, listDayId_, sky_, listSky_;
    uint16_t dayMinute_;
    uint8_t placeId_, listPlaceId_, place_;  // where an administrator called everybody to
    // the co-op story: a server's channels with its callers; a caller's with its server is [0]
    bool storyOn_;
    StoryLink story_[kMaxPlayers];
    Meter storyData_[kMaxPlayers];
    Meter foesData_[kMaxPlayers];
    WireFoes foes_[kFoesKept];
    int foesHead_, foesCount_;
    NetEvent events_[kEvents], spare_;
    int eventHead_, eventCount_;
    uint32_t bytesOut_;
};

}  // namespace net
}  // namespace ufx
