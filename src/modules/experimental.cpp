// Experimental ([Experimental], the menu's tab of that name): differences from the Xbox 360 build found by reading both builds'
// code. None of it has been run in the game yet; everything is off (or the game's own value) until the player asks for it.
#include "../base.h"
#include "../carstab.h"
#include "../shadow_fit.h"
#include "../sites.h"
#include "../stubs.h"

namespace ufx {
namespace {

// what the redirected instructions read; the game's own values until ApplyExperimental changes them
alignas(8) double g_lampTown = 200.0, g_lampTownBand = 50.0, g_lampElse = 140.0, g_lampElseBand = 35.0;
float g_lampTownF = 200.f, g_lampElseF = 140.f;
float g_tipLife = 120.f;
// radians the player's steering may move per 1/60 s (the game's 0.04538), scaled by SteerRate
alignas(8) double g_steerRate = 0.045378558337688446;
bool g_steerRateReady = false;
// the port's own factors on the suspension of the car the player boards (kSiteCarSuspension); the console has none of them
float g_carSpring = 1.8f, g_carDamper = 4.0f, g_carHandMass = 1.1f;
bool g_carSetupReady = false;
float g_shadowFar = 1000.f;
// The far plane of the frustum that lets an object into the depth and normal pass (FUN_006D32E0, kSiteSunShadowFar[2]). The
// sun's light is worked out from that pass alone, so an object whose box lies beyond the plane is drawn with ambient light
// only; the plane is measured along the view, so a far hillside goes dark and bright as the camera turns (issue 21). Its own
// value: never nearer than the shadow's reach, farther with SunLightDistance.
float g_lightFar = 1000.f;
float g_itemScale = 0.5f, g_itemStep = 0.f;  // the Xbox 360 loses 1.0 per frame at 30 frames/s: half a delta unit
int g_fadeUnits = 60;
u8 g_replayOn = 1;
bool g_lampReady = false, g_tipReady = false, g_shadowReady = false, g_fadeReady = false;
// degrees to radians for the steering limit of the player's car: the game's pi / 180, less at speed with SteerEase
alignas(8) double g_steerToRad = 0.017453292384743690, g_steerToRadGame = 0.017453292384743690;
bool g_steerReady = false;
// what the wheels of the player's car multiply their drive and brake torque by: the frame delta, scaled by CarEngine / CarBrakes
float g_driveDelta = 1.f, g_brakeDelta = 1.f;
bool g_torqueReady = false;

// ---- Steady sun shadows ([Experimental] StableShadows, shadow_fit.h, issue 39).
// The game's two calls of its cascade fits go through here: the open world's (FUN_007336B0, a trapezoid map) and the other
// stages' (FUN_00735220, a perspective warp). With the option off, or when the mod's arithmetic refuses the input, the
// game's own fit runs as before.
using CascadeFitFn = int(__cdecl*)(float*, float*, const float*, const float*, const float*, float);
using CascadeFitWorldFn = int(__cdecl*)(float*, float*, const float*, const float*, const float*);
inline u32 Bits(float x) {
    union {
        float f;
        u32 u;
    } b = {x};
    return b.u;
}
bool g_stableReady = false;
u32 g_stableCalls[2] = {0, 0};  // calls of the two fits since the game started: [0] the other stages', [1] the open world's
u32 g_stableFits = 0, g_stableRefused = 0, g_stableNoted = 0, g_stableSaid = 0, g_stableSince = 0;
u32 g_stableWhy[16] = {};       // refusals by reason (kShadowFit...)
int g_stableWas = -1;

// One call of a fit as the game makes it.
struct FitCall {
    float* view;
    float* proj;
    const float* eye;
    const float* viewDir;
    const float* light;
    float range;
    bool world;  // the open world's fit (five arguments), else the other stages' (six)
};
int GameFit(const FitCall& c, float* view, float* proj) {
    if (c.world) return ((CascadeFitWorldFn)(uintptr_t)kCascadeFitWorldFn)(view, proj, c.eye, c.viewDir, c.light);
    return ((CascadeFitFn)(uintptr_t)kCascadeFitFn)(view, proj, c.eye, c.viewDir, c.light, c.range);
}
void FitProduct(const float* a, const float* b, float* out) {
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            float t = 0.f;
            for (int k = 0; k < 4; ++k) t += a[i * 4 + k] * b[k * 4 + j];
            out[i * 4 + j] = t;
        }
}
int Thousandths(float x) {
    if (!(x > -2e6f && x < 2e6f)) return x > 0.f ? 2000000000 : -2000000000;  // also a NaN
    return (int)(x * 1000.f + (x < 0.f ? -0.5f : 0.5f));
}
// The numbers of a call exactly as the game gave them, so that the fit can be repeated outside the game.
void LogFitInput(const char* what, const FitCall& c, const float* view, const float* proj) {
    char t[700];
    int n = 0;
    for (int i = 0; i < 16; ++i) n += wsprintfA(t + n, "%08X ", Bits(view[i]));
    n += wsprintfA(t + n, "| ");
    for (int i = 0; i < 16; ++i) n += wsprintfA(t + n, "%08X ", Bits(proj[i]));
    n += wsprintfA(t + n, "| ");
    for (int i = 0; i < 3; ++i) n += wsprintfA(t + n, "%08X ", Bits(c.eye[i]));
    n += wsprintfA(t + n, "| ");
    for (int i = 0; i < 3; ++i) n += wsprintfA(t + n, "%08X ", c.viewDir ? Bits(c.viewDir[i]) : 0u);
    n += wsprintfA(t + n, "| ");
    for (int i = 0; i < 3; ++i) n += wsprintfA(t + n, "%08X ", Bits(c.light[i]));
    Log("stable shadows: %s; the call's view | projection | eye | view direction | light as float bits: %s", what, t);
}
void LogFitRange(const char* whose, const ShadowRange& r) {
    Log("stable shadows: %s puts the slice's corners at x %d..%d, y %d..%d, depth %d..%d thousandths of the map (%d of 8 behind it)",
        whose, Thousandths(r.lo[0]), Thousandths(r.hi[0]), Thousandths(r.lo[1]), Thousandths(r.hi[1]), Thousandths(r.lo[2]),
        Thousandths(r.hi[2]), r.behind);
}

// Fills the two matrices with the mod's fit and returns true; false leaves them for the game's own fit.
bool StableFit(const FitCall& c) {
    ++g_stableCalls[c.world ? 1 : 0];
    const int on = g_cfg.expStableShadows;
    if (on != g_stableWas) {  // the lines below are written again each time the option is switched on
        g_stableWas = on;
        g_stableNoted = 0;
        g_stableSaid = 0;
        g_stableSince = 0;
        g_stableFits = 0;
        g_stableRefused = 0;
        for (u32& w : g_stableWhy) w = 0;
        if (on)
            Log("stable shadows: switched on. Since the game started it has called the open world's fit %u times and the other "
                "stages' fit %u times (three calls a frame while the sun casts shadows; none means no sun shadows are drawn here)",
                g_stableCalls[1], g_stableCalls[0]);
    }
    if (!on || !c.view || !c.proj || !c.eye || !c.light) return false;
    ++g_stableSince;
    ShadowFitInfo info = {};
    float lv[16], lp[16];
    const bool fitted = ShadowFit(c.view, c.proj, c.eye, c.light, (double)g_shadowMapSize, (double)g_cfg.expStableShadowsPad, lv, lp, &info);
    if (!fitted) {
        ++g_stableRefused;
        ++g_stableWhy[info.refused & 15];
        if (g_stableSaid < 3) {
            ++g_stableSaid;
            char what[160];
            wsprintfA(what, "the mod's fit turned this call down (reason %d), the game fits the cascade itself", info.refused);
            LogFitInput(what, c, c.view, c.proj);
        }
    } else {
        ++g_stableFits;
        if (g_stableNoted < 3) {  // the first three calls are the three cascades of one frame
            ++g_stableNoted;
            Log("stable shadows: the mod fitted the slice %d..%d of the view (%s): radius %d units, one texel of the %u map is %d "
                "thousandths of a unit, casters taken %d units towards the sun",
                (int)(info.sliceNear + 0.5), (int)(info.sliceFar + 0.5), c.world ? "the open world's fit" : "the other stages' fit",
                (int)(info.radius + 0.5), g_shadowMapSize, (int)(info.texel * 1000.0 + 0.5), g_cfg.expStableShadowsPad);
            LogFitInput("fitted", c, c.view, c.proj);
            // The same call through the game's own fit, on copies: where each of the two maps puts the slice.
            float gv[16], gp[16], whole[16];
            for (int i = 0; i < 16; ++i) {
                gv[i] = c.view[i];
                gp[i] = c.proj[i];
            }
            ShadowRange range;
            GameFit(c, gv, gp);
            FitProduct(gv, gp, whole);
            ShadowSliceRange(c.view, c.proj, c.eye, whole, &range);
            LogFitRange("the game's own map", range);
            FitProduct(lv, lp, whole);
            ShadowSliceRange(c.view, c.proj, c.eye, whole, &range);
            LogFitRange("the mod's map", range);
        }
    }
    // Every ten seconds or so of sun shadows (three calls a frame), a few times after each switching on.
    if (g_stableSince == 1800 || g_stableSince == 18000 || g_stableSince == 180000)
        Log("stable shadows: of the last %u calls the mod fitted %u and left %u to the game (by reason 1..12: %u %u %u %u %u %u %u %u %u "
            "%u %u %u)", g_stableSince, g_stableFits, g_stableRefused, g_stableWhy[1], g_stableWhy[2], g_stableWhy[3], g_stableWhy[4],
            g_stableWhy[5], g_stableWhy[6], g_stableWhy[7], g_stableWhy[8], g_stableWhy[9], g_stableWhy[10], g_stableWhy[11],
            g_stableWhy[12]);
    if (!fitted) return false;
    if (c.world) {
        ShadowFitWhole(lv, lp, c.view, c.proj);
    } else {
        for (int i = 0; i < 16; ++i) {
            c.view[i] = lv[i];
            c.proj[i] = lp[i];
        }
    }
    return true;
}

int __cdecl CascadeFitHook(float* view, float* proj, const float* eye, const float* viewDir, const float* light, float range) {
    const FitCall c = {view, proj, eye, viewDir, light, range, false};
    if (StableFit(c)) return 1;
    return GameFit(c, view, proj);
}
int __cdecl CascadeFitWorldHook(float* view, float* proj, const float* eye, const float* viewDir, const float* light) {
    const FitCall c = {view, proj, eye, viewDir, light, 0.f, true};
    if (StableFit(c)) return 1;
    return GameFit(c, view, proj);
}

bool Matches(const SiteDef& s) {
    if (BytesMatch(s.va, s.bytes, s.len)) return true;
    Log("experimental: %s at %08X differs from DP.exe 1.01b, skipped", s.name, s.va);
    return false;
}

// Points the address operand (bytes 2..5) of a six-byte instruction at a variable of the mod.
bool Point(const SiteDef& s, const void* variable) {
    u32 at = (u32)(uintptr_t)variable;
    const u8 b[4] = {(u8)at, (u8)(at >> 8), (u8)(at >> 16), (u8)(at >> 24)};
    return WriteCode(s.va + 2, b, 4);
}

}  // namespace

// Called before the control of each car (phys_freeze.cpp). Only the player's car reads the number, in that same call.
void SteerEaseForCar(const void* car) {
    if (!g_steerReady) return;
    double k = 1.0;
    if (g_cfg.expSteerEase > 0 && car) {
        const float speed = *(const volatile float*)((const u8*)car + kCarSpeedOffset);
        const float top = *(const volatile float*)((const u8*)car + kCarTopSpeedOffset);
        float r = top > 1.f ? (speed < 0.f ? -speed : speed) / top : 0.f;
        if (!(r >= 0.f)) r = 0.f;  // also a NaN
        if (r > 1.f) r = 1.f;
        k = 1.0 - (double)g_cfg.expSteerEase / 100.0 * (double)r;
    }
    g_steerToRad = g_steerToRadGame * k;
}

// Called before the control of each car, after the frame delta that call will read is in place (phys_freeze.cpp).
void CarTorqueForCall() {
    if (!g_torqueReady) return;
    const float dt = *(const volatile float*)(uintptr_t)kFrameDeltaVa;
    g_driveDelta = dt * (float)g_cfg.expCarEngine / 100.f;
    g_brakeDelta = dt * (float)g_cfg.expCarBrakes / 100.f;
}

// ---- Tyre grip of the player's car (CarGrip). The wheel's two "set tyre force curve" functions are hooked in its vtable the
// first time the option is not 100 and a car with wheels is driven; the hook scales the record's last float (the overall force
// scale) only for calls that come from the player's driving function, and passes everything else through untouched.
namespace {
struct TyreCurve {
    u32 vtable;
    float extremumSlip, extremumValue, asymptoteSlip, asymptoteValue, scale;
};
typedef void(__attribute__((thiscall)) * TyreFn)(void* wheel, TyreCurve curve);
typedef int(__attribute__((thiscall)) * BodyIntFn)(void* self);
typedef void**(__attribute__((thiscall)) * BodyShapesFn)(void* self);
TyreFn g_tyreOrig[2] = {nullptr, nullptr};
int g_gripState = 0;  // 0 = not hooked, 1 = hooked, -1 = could not
float g_sideHold = 1.f;  // CarTwoWheelGrip: the share of the sideways force scale for this step (carstab.h), 1 = the game's
u32 g_sideHoldAt = 0;    // GetTickCount when it was worked out: an old one is not used (the car was left meanwhile)

// `side`: the curve goes to the second of the wheel's two functions (+B8h). The physics library names its functions itself
// (PhysXCore.dll 2.8.1: +B4h is NpWheelShape::setLongitudalTireForceFunction, +B8h setLateralTireForceFunction), so +B8h is the
// sideways one; CarSideGrip scales that one alone.
int g_curveLines = 0;
inline int Parts(float x) { return (int)(x * 100000.f); }  // a curve's numbers are small: in 1/100000
inline void ScaleCurve(TyreCurve* c, const void* from, bool side) {
    const u32 at = (u32)(uintptr_t)from;
    const int pct = g_cfg.expCarGrip, sidePct = side ? g_cfg.expCarSideGrip : 100;
    const bool console = g_cfg.expCarSetup == 2;  // the port scales both tyre forces by 15, the console by nothing
    if (at < kPlayerDriveBegin || at >= kPlayerDriveEnd || c->vtable != kTyreCurveVtable) return;
    const float game = c->scale;
    if (pct != 100 || sidePct != 100 || console) c->scale *= (float)pct / 100.f * (float)sidePct / 100.f * (console ? 1.0f / 15.0f : 1.0f);
    const float hold = g_sideHold;
    if (side && hold >= 0.f && hold < 1.f && GetTickCount() - g_sideHoldAt < 500) c->scale *= hold;  // only ever lowers
    if (g_curveLines < 16) {  // the first two frames of the first car: every wheel's two curves, as the game gives them
        ++g_curveLines;
        Log("experimental: tyre: a wheel's %s curve from the game: peak at slip %d with value %d, far end at slip %d with value %d (all in "
            "1/100000), force scale %d; handed on with scale %d",
            side ? "sideways" : "lengthwise", Parts(c->extremumSlip), Parts(c->extremumValue), Parts(c->asymptoteSlip), Parts(c->asymptoteValue),
            (int)game, (int)c->scale);
    }
}
void __attribute__((thiscall)) TyreHook0(void* wheel, TyreCurve curve) {
    ScaleCurve(&curve, __builtin_return_address(0), false);
    g_tyreOrig[0](wheel, curve);
}
void __attribute__((thiscall)) TyreHook1(void* wheel, TyreCurve curve) {
    ScaleCurve(&curve, __builtin_return_address(0), true);
    g_tyreOrig[1](wheel, curve);
}
}  // namespace

// Called before the control of each car (phys_freeze.cpp), on the game's main thread.
void CarGripForCar(const void* car) {
    if (g_gripState != 0 || !car) return;
    if (g_cfg.expCarGrip == 100 && g_cfg.expCarSideGrip == 100 && g_cfg.expCarSetup != 2 && g_cfg.expCarTwoWheelGrip == 0) return;
    const u8* c = (const u8*)car;
    if (*(const u32*)(c + kCarFlagsOffset) & kCarNoBodyFlag) return;
    void** holder = *(void** const*)(c + kCarBodyOffset);
    void* body = holder ? *holder : nullptr;
    if (!body) return;
    void** bodyVt = *(void***)body;
    const int count = ((BodyIntFn)bodyVt[0x4C / 4])(body);
    void** shapes = ((BodyShapesFn)bodyVt[0x50 / 4])(body);
    if (!shapes || count <= 0 || count > 64) return;
    for (int i = 0; i < count; ++i) {
        void* shape = shapes[i];
        if (!shape) continue;
        void** vt = *(void***)shape;
        if (((BodyIntFn)vt[0x5C / 4])(shape) != 4) continue;  // not a wheel
        void** slot = &vt[0xB4 / 4];
        DWORD old = 0;
        if (!slot[0] || !slot[1] || !VirtualProtect(slot, 2 * sizeof(void*), PAGE_READWRITE, &old)) {
            g_gripState = -1;
            Log("experimental: tyre grip: the wheel's functions could not be reached, the option does nothing");
            return;
        }
        g_tyreOrig[0] = (TyreFn)slot[0];
        g_tyreOrig[1] = (TyreFn)slot[1];
        slot[0] = (void*)TyreHook0;
        slot[1] = (void*)TyreHook1;
        VirtualProtect(slot, 2 * sizeof(void*), old, &old);
        g_gripState = 1;
        // +D4h is the wheel's own "which flags" (it only returns a field): bit 40h changes how the library limits the tyre force
        const int wheelFlags = ((BodyIntFn)vt[0xD4 / 4])(shape);
        Log("experimental: tyre grip: the wheel's two tyre curve functions hooked (%08X, %08X), grip %d %%, sideways grip %d %%; wheel flags %X",
            (u32)(uintptr_t)g_tyreOrig[0], (u32)(uintptr_t)g_tyreOrig[1], g_cfg.expCarGrip, g_cfg.expCarSideGrip, (u32)wheelFlags);
        return;
    }
}

// ---- Stability of the player's car (CarStability, issue 38): the rule is in carstab.h; here the body is read and written.
namespace {
typedef void*(__attribute__((thiscall)) * BodyGetVecFn)(void* self, float* out);  // the result's address is the one argument
typedef void(__attribute__((thiscall)) * BodySetVecFn)(void* self, const float* v);
CarStab g_stab;
const void* g_stabCar = nullptr;  // the car g_stab belongs to
u32 g_stabHeld = 0;               // GetTickCount of the last correction, for the log
bool g_stabBroken = false;        // the body's answers made no sense: off until the game restarts
int g_stabLines = 0;
// What the car did in the last stretch of driving, for the log: the largest turn rates, slide and speed, and the corrections.
struct CarSeen {
    u32 since;
    float body, path, slide, ratio;
    int steps, held;
    int on[5];      // steps by how many wheels carried load (0 to 4), counted while the wheels are read
    int lowered;    // steps in which the two-wheel rule held the sideways force below the game's
    float least;    // the smallest share it left
    float centreLow, centreHigh;  // the mass centre's height as the game set it, while it is read
    float press;    // the largest push down the mod added
} g_seen = {0, 0.f, 0.f, 0.f, 0.f, 0, 0, {0, 0, 0, 0, 0}, 0, 1.f, 1e9f, -1e9f, 0.f};
int g_seenLines = 0;
inline float Size(float x) { return x < 0.f ? -x : x; }

inline bool Finite(float x, float most) { return x == x && x > -most && x < most; }
inline int Milli(float x) { return (int)(x * 1000.f); }

// ---- The record of the car around a sudden turn (CarLog): reads the body and the wheels, writes only the log.
typedef float(__attribute__((thiscall)) * ShapeFloatFn)(void* self);
typedef void*(__attribute__((thiscall)) * WheelContactFn)(void* wheel, void* record);
struct WheelContact {  // the library's own record of what a wheel stands on (NxWheelContactData)
    float point[3], normal[3], along[3], side[3];
    float force, alongSlip, sideSlip, alongImpulse, sideImpulse;
    u16 material, pad;
    float position;
};
static_assert(sizeof(WheelContact) == 0x4C, "the wheel contact record is 4Ch bytes");
CarRec g_rec;
CarGround g_ground;   // CarTwoWheelGrip: the rule's state for the car g_stab belongs to
int g_groundLines = 0;
u32 g_groundTold = 0;  // GetTickCount of the last "lowered" line
int g_recLines = 0;   // records written
// PhysicsFullWeight: the library's adaptive force parameter. -1 = not looked at yet, 0 = the game's value stands, 1 = the
// mod's zero is in. g_weightGame is what the library held before the mod's first write.
typedef char(__attribute__((thiscall)) * SdkSetFn)(void* self, int number, float value);
typedef float(__attribute__((thiscall)) * SdkGetFn)(void* self, int number);
int g_weightIn = -1;
float g_weightGame = 1.f;
bool g_weightBroken = false;
// The mass centres the mod raised on cars other than the player's while the full weight is on.
struct OtherCar {
    const void* car = nullptr;
    CarCentre centre;
};
constexpr int kOtherCars = 16;
OtherCar g_others[kOtherCars];
int g_otherLines = 0;
CarCentre g_centre;   // CarMassCentre: the state for the car g_centreCar
const void* g_centreCar = nullptr;
bool g_plantBroken = false;  // the body's answers made no sense: both options are off until the game restarts
int g_plantLines = 0;
typedef void(__attribute__((thiscall)) * BodyForceFn)(void* self, const float* force, int mode, int wake);
int g_bodyLines = 0;  // "the car's body" lines written
// The full trace (CarTrace): the file car_trace.csv in the UltimateFix folder, one line per call of the car's control.
HANDLE g_trace = INVALID_HANDLE_VALUE;
bool g_traceTried = false;   // the file was asked for (it is made once a game run)
bool g_traceFull = false;    // the size limit was reached: nothing more is written
u32 g_traceBytes = 0, g_traceRows = 0;
u64 g_traceStart = 0;        // TickNow() of the first line
float g_traceUnits = 0.f;    // the step length the car's control saw in this call
bool g_traceStab = false;    // the stability aid changed the turn rate in this call
constexpr u32 kCarTraceMost = 48u << 20;  // bytes: about a quarter of an hour of driving

// A float as text without %f: four significant digits and a power of ten, "-1234e-2" for -12.34. Returns the length.
int Sci(char* out, float x) {
    if (x != x) return wsprintfA(out, "nan");
    if (x == 0.f) return wsprintfA(out, "0");
    const bool minus = x < 0.f;
    float a = minus ? -x : x;
    if (a > 1e30f) return wsprintfA(out, minus ? "-max" : "max");  // the library marks "nothing" with the largest float
    int e = 0;
    while (a >= 10000.f && e < 40) {
        a /= 10.f;
        ++e;
    }
    while (a < 1000.f && e > -44) {
        a *= 10.f;
        --e;
    }
    int m = (int)(a + 0.5f);
    while (m != 0 && m % 10 == 0) {
        m /= 10;
        ++e;
    }
    if (e == 0) return wsprintfA(out, "%s%d", minus ? "-" : "", m);
    return wsprintfA(out, "%s%de%d", minus ? "-" : "", m, e);
}
// Appends " name value" pairs to a line that is being built.
struct Line {
    char text[1000];
    int n = 0;
    void Put(const char* s) {
        while (*s && n < (int)sizeof(text) - 40) text[n++] = *s++;
        text[n] = 0;
    }
    void Num(const char* name, float x) {
        Put(name);
        if (n < (int)sizeof(text) - 40) n += Sci(text + n, x);
    }
};

// The wheels of a body: the shapes whose type is "wheel", at most four.
int CarWheels(void* body, void** vt, void** wheels) {
    const int count = ((BodyIntFn)vt[kBodyShapeCountSlot / 4])(body);
    void** shapes = ((BodyShapesFn)vt[kBodyShapesSlot / 4])(body);
    int n = 0;
    if (!shapes || count <= 0 || count > 64) return 0;
    for (int i = 0; i < count && n < kCarRecWheels; ++i) {
        void* shape = shapes[i];
        if (!shape) continue;
        void** svt = *(void***)shape;
        if (((BodyIntFn)svt[kShapeTypeSlot / 4])(shape) == (int)kShapeTypeWheel) wheels[n++] = shape;
    }
    return n;
}

// Once for a car: what the game gave its body and its first wheel. These numbers decide how heavy the car feels.
void LogCarBody(void* body, void** vt) {
    if (g_bodyLines >= 6) return;
    ++g_bodyLines;
    float centre[3] = {0.f, 0.f, 0.f}, inertia[3] = {0.f, 0.f, 0.f};
    ((BodyGetVecFn)vt[kBodyMassCentreSlot / 4])(body, centre);
    ((BodyGetVecFn)vt[kBodyInertiaSlot / 4])(body, inertia);
    Line l;
    l.Num("mass ", ((ShapeFloatFn)vt[kBodyMassSlot / 4])(body));
    l.Num(", damping of motion ", ((ShapeFloatFn)vt[kBodyLinearDampingSlot / 4])(body));
    l.Num(" and of turning ", ((ShapeFloatFn)vt[kBodyAngularDampingSlot / 4])(body));
    l.Num(", turn rate limit ", ((ShapeFloatFn)vt[kBodyMaxTurnSlot / 4])(body));
    l.Num(", inertia ", inertia[0]);
    l.Num(" ", inertia[1]);
    l.Num(" ", inertia[2]);
    l.Num(", mass centre ", centre[0]);
    l.Num(" ", centre[1]);
    l.Num(" ", centre[2]);
    void* wheels[kCarRecWheels];
    const int n = CarWheels(body, vt, wheels);
    Log("experimental: car record: the body: %s, solver iterations %d, %d wheels", l.text, ((BodyIntFn)vt[kBodyIterationsSlot / 4])(body), n);
    for (int i = 0; i < n; ++i) {
        void** wvt = *(void***)wheels[i];
        float spring[3] = {0.f, 0.f, 0.f};
        ((BodyGetVecFn)wvt[kWheelSuspensionSlot / 4])(wheels[i], spring);
        Line w;
        w.Num("radius ", ((ShapeFloatFn)wvt[kWheelRadiusSlot / 4])(wheels[i]));
        w.Num(", suspension travel ", ((ShapeFloatFn)wvt[kWheelTravelSlot / 4])(wheels[i]));
        w.Num(", spring ", spring[0]);
        w.Num(", damper ", spring[1]);
        w.Num(", target ", spring[2]);
        w.Num(", inverse wheel mass ", ((ShapeFloatFn)wvt[kWheelInverseMassSlot / 4])(wheels[i]));
        float at[16] = {};  // three floats are expected; the room is for a wrong guess of the slot
        ((BodyGetVecFn)wvt[kShapeLocalPositionSlot / 4])(wheels[i], at);
        w.Num(", at ", at[0]);
        w.Num(" ", at[1]);
        w.Num(" ", at[2]);
        Log("experimental: car record: wheel %d: %s, flags %X", i, w.text, (u32)((BodyIntFn)wvt[kWheelFlagsSlot / 4])(wheels[i]));
    }
}

// How many of the car's wheels carry load now (what the last physics step left in each wheel's contact record). A wheel counts
// when its load is above `least`. `wheels` gets the number of wheels the body has.
int LoadedWheels(void* body, void** vt, float least, int* wheels) {
    void* list[kCarRecWheels];
    const int n = CarWheels(body, vt, list);
    int loaded = 0;
    for (int i = 0; i < n; ++i) {
        void** wvt = *(void***)list[i];
        WheelContact k = {};
        if (((WheelContactFn)wvt[kWheelContactSlot / 4])(list[i], &k) != nullptr && k.force > least && k.force < 1e12f) ++loaded;
    }
    *wheels = n;
    return loaded;
}

// One step of the car into the record; when the record is due, into the log.
void RecordCar(const u8* c, void* body, void** vt, const float* v, const float* w, float ratio, float units) {
    CarRecStep s = {};
    s.sideHold = g_sideHold;
    for (int i = 0; i < 3; ++i) {
        s.v[i] = v[i];
        s.w[i] = w[i];
    }
    s.ratio = ratio;
    s.units = units;
    s.steer = *(const volatile float*)(c + kCarSteerOffset);
    s.flags = *(const volatile u32*)(c + kCarFlagsOffset);
    void* wheels[kCarRecWheels];
    s.wheels = CarWheels(body, vt, wheels);
    for (int i = 0; i < s.wheels; ++i) {
        void** wvt = *(void***)wheels[i];
        WheelContact k = {};
        CarRecWheel& to = s.wheel[i];
        to.on = ((WheelContactFn)wvt[kWheelContactSlot / 4])(wheels[i], &k) != nullptr;
        to.spin = ((ShapeFloatFn)wvt[kWheelAxleSpeedSlot / 4])(wheels[i]);
        if (!to.on) continue;
        to.material = k.material;
        to.force = k.force;
        to.sideSlip = k.sideSlip;
        to.alongSlip = k.alongSlip;
        to.sideImpulse = k.sideImpulse;
        to.alongImpulse = k.alongImpulse;
        to.travel = k.position;
    }
    if (!CarRecAdd(g_rec, s) || g_recLines >= 10) return;
    ++g_recLines;
    const int jump = g_rec.count - 1 - g_rec.jumpAgo;
    Log("experimental: car record %d of 10: the body's turn rate jumped at step 0 below (stability %d, sideways grip %d %%, grip %d %%, car "
        "setup %d, two-wheel grip %d %%, mass centre %d, downforce %d). A number like 1234e-2 is 12.34. Per step: speed in %% of the top speed, the step's length (1 = 1/60 "
        "s), velocity v and turn rate w (x y z, y is the vertical), steering angle, sg = the share of the game's sideways tyre force the "
        "two-wheel rule left, car flags; per wheel: load F, sideways and lengthwise slip ss ls, sideways and lengthwise impulse si li, "
        "suspension position t, axle speed a, material m; 'air' = the wheel stands on nothing",
        g_recLines, g_cfg.expCarStability, g_cfg.expCarSideGrip, g_cfg.expCarGrip, g_cfg.expCarSetup, CarGroundPercent(g_cfg.expCarTwoWheelGrip),
        g_cfg.expCarMassCentre, g_cfg.expCarDownforce);
    for (int i = 0; i < g_rec.count; ++i) {
        const CarRecStep& r = CarRecAt(g_rec, i);
        Line l;
        l.Num("len ", r.units);
        l.Num(" v ", r.v[0]);
        l.Num(" ", r.v[1]);
        l.Num(" ", r.v[2]);
        l.Num(" w ", r.w[0]);
        l.Num(" ", r.w[1]);
        l.Num(" ", r.w[2]);
        l.Num(" steer ", r.steer);
        l.Num(" sg ", r.sideHold);
        for (int k = 0; k < r.wheels; ++k) {
            const CarRecWheel& wh = r.wheel[k];
            if (!wh.on) {
                l.Num(" | air a ", wh.spin);
                continue;
            }
            l.Num(" | F ", wh.force);
            l.Num(" ss ", wh.sideSlip);
            l.Num(" ls ", wh.alongSlip);
            l.Num(" si ", wh.sideImpulse);
            l.Num(" li ", wh.alongImpulse);
            l.Num(" t ", wh.travel);
            l.Num(" a ", wh.spin);
            l.Num(" m ", (float)wh.material);
        }
        Log("experimental: car record: step %d: %d %% flags %X %s", i - jump, (int)(r.ratio * 100.f), r.flags, l.text);
    }
}

// One line of the trace file being built: fields end with a comma, the last one with the line's end.
struct TraceRow {
    char text[4096];
    int n = 0;
    bool Room() const { return n < (int)sizeof(text) - 40; }
    void Num(float x) {
        if (!Room()) return;
        n += CarTraceNum(text + n, x);
        text[n++] = ',';
    }
    void Vec(const float* v, int count) {
        for (int i = 0; i < count; ++i) Num(v[i]);
    }
    void Int(const char* fmt, u32 x) {
        if (!Room()) return;
        n += wsprintfA(text + n, fmt, x);
        text[n++] = ',';
    }
    void Empty(int count) {
        for (int i = 0; i < count && Room(); ++i) text[n++] = ',';
    }
    void Text(const char* s) {
        while (*s && Room()) text[n++] = *s++;
    }
    void End() {
        if (n > 0 && text[n - 1] == ',') --n;
        text[n++] = '\r';
        text[n++] = '\n';
    }
};
bool TraceWrite(const TraceRow& row) {
    DWORD written = 0;
    if (!WriteFile(g_trace, row.text, (DWORD)row.n, &written, nullptr) || written != (DWORD)row.n) return false;
    g_traceBytes += written;
    return true;
}
void TraceStop(const char* why) {
    g_traceFull = true;
    if (g_trace != INVALID_HANDLE_VALUE) CloseHandle(g_trace);
    g_trace = INVALID_HANDLE_VALUE;
    Log("experimental: car trace: %s; UltimateFix\\car_trace.csv holds %u lines, %u KB, and is closed until the game is restarted", why,
        g_traceRows, g_traceBytes / 1024);
}

// One call of the car's control into the trace file, after the game's control and the mod's own rules have run and before
// the physics step. `centre` is the mass centre the body holds now, `press` the push down the mod added for the step.
void TraceCar(const u8* c, void* body, void** vt, float ratio, const float* centre, float press) {
    if (g_traceFull) return;
    float v[4] = {}, w[4] = {}, at[4] = {}, turn[4] = {};
    ((BodyGetVecFn)vt[kBodyGetVelocitySlot / 4])(body, v);
    ((BodyGetVecFn)vt[kBodyGetTurnSlot / 4])(body, w);
    // a car that stands still is not written
    if (Size(v[0]) + Size(v[1]) + Size(v[2]) < 1.f && Size(w[0]) + Size(w[1]) + Size(w[2]) < 0.02f) return;
    ((BodyGetVecFn)vt[kBodyPositionSlot / 4])(body, at);
    ((BodyGetVecFn)vt[kBodyQuatSlot / 4])(body, turn);
    if (g_trace == INVALID_HANDLE_VALUE) {
        if (g_traceTried) return;
        g_traceTried = true;
        wchar_t path[MAX_PATH + 16];
        lstrcpyW(path, g_paths.dataDir);
        lstrcatW(path, L"car_trace.csv");
        g_trace = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (g_trace == INVALID_HANDLE_VALUE) {
            g_traceFull = true;
            Log("experimental: car trace: could not create UltimateFix\\car_trace.csv (error %u), nothing is written", GetLastError());
            return;
        }
        g_traceStart = TickNow();
        TraceRow head;
        head.Text("us,len,speed,flags,steer,loaded,two_wheel_share,stability_set,centre_game_y,press,"
                  "px,py,pz,qx,qy,qz,qw,vx,vy,vz,wx,wy,wz,cx,cy,cz,car_d4c,car_d50,car_d54,car_d58,car_d5c,car_84c,");
        for (int i = 0; i < kCarRecWheels; ++i) {
            char name[400];
            wsprintfA(name, "w%d_on,w%d_F,w%d_px,w%d_py,w%d_pz,w%d_nx,w%d_ny,w%d_nz,w%d_ax,w%d_ay,w%d_az,w%d_sx,w%d_sy,w%d_sz,w%d_along_slip,"
                            "w%d_side_slip,w%d_along_imp,w%d_side_imp,w%d_material,w%d_t,w%d_spin,w%d_steer,w%d_motor,w%d_brake,",
                      i, i, i, i, i, i, i, i, i, i, i, i, i, i, i, i, i, i, i, i, i, i, i, i);
            head.Text(name);
        }
        head.End();
        if (!TraceWrite(head)) {
            TraceStop("could not write");
            return;
        }
        Log("experimental: car trace: writing UltimateFix\\car_trace.csv, one line per call of the control of the car you drive while it "
            "moves (up to %u MB). Columns: us = microseconds since the first line, len = the step's length (1 = 1/60 s), speed = share "
            "of the top speed, flags = the car's flags (hex), steer = steering angle in radians, loaded = wheels that carry load, "
            "two_wheel_share, stability_set and press = what the mod's own rules did, centre_game_y = the mass centre's height as the "
            "game set it", kCarTraceMost >> 20);
        Log("experimental: car trace: p = the body's place, q = its orientation (a quaternion x y z w), v = velocity, w = turn rate, c = "
            "the mass centre in the body as it is now, car_* = the game's own numbers its mass-centre rule is made of; per wheel: on, "
            "load F, the contact's point p, normal n, lengthwise a and sideways s directions (all in the world), slips, impulses, "
            "material, suspension position t, axle speed, steer angle, motor and brake torque");
    }
    TraceRow r;
    r.Int("%u", TickMicros(g_traceStart, TickNow()));
    r.Num(g_traceUnits);
    r.Num(ratio);
    r.Int("%X", *(const volatile u32*)(c + kCarFlagsOffset));
    r.Num(*(const volatile float*)(c + kCarSteerOffset));
    void* wheels[kCarRecWheels];
    const int count = CarWheels(body, vt, wheels);
    WheelContact k[kCarRecWheels] = {};
    bool on[kCarRecWheels] = {};
    const float mass = ((ShapeFloatFn)vt[kBodyMassSlot / 4])(body);
    const float least = Finite(mass, 1e7f) && mass > 1.f ? mass * kCarLoadPerMass : 0.1f;
    int loaded = 0;
    for (int i = 0; i < count; ++i) {
        void** wvt = *(void***)wheels[i];
        on[i] = ((WheelContactFn)wvt[kWheelContactSlot / 4])(wheels[i], &k[i]) != nullptr;
        if (on[i] && k[i].force > least && k[i].force < 1e12f) ++loaded;
    }
    r.Int("%u", (u32)loaded);
    r.Num(g_sideHold);
    r.Int("%u", g_traceStab ? 1u : 0u);
    r.Num(g_centre.game);
    r.Num(press);
    r.Vec(at, 3);
    r.Vec(turn, 4);
    r.Vec(v, 3);
    r.Vec(w, 3);
    r.Vec(centre, 3);
    for (u32 o = kCarCentreTermsOffset; o < kCarCentreTermsOffset + 5 * 4; o += 4) r.Num(*(const volatile float*)(c + o));
    r.Num(*(const volatile float*)(c + kCarHandBrakeShareOffset));
    for (int i = 0; i < kCarRecWheels; ++i) {
        if (i >= count) {
            r.Empty(24);
            continue;
        }
        void** wvt = *(void***)wheels[i];
        r.Int("%u", on[i] ? 1u : 0u);
        if (on[i]) {
            r.Num(k[i].force);
            r.Vec(k[i].point, 3);
            r.Vec(k[i].normal, 3);
            r.Vec(k[i].along, 3);
            r.Vec(k[i].side, 3);
            r.Num(k[i].alongSlip);
            r.Num(k[i].sideSlip);
            r.Num(k[i].alongImpulse);
            r.Num(k[i].sideImpulse);
            r.Int("%u", k[i].material);
            r.Num(k[i].position);
        } else {
            r.Empty(19);
        }
        r.Num(((ShapeFloatFn)wvt[kWheelAxleSpeedSlot / 4])(wheels[i]));
        r.Num(((ShapeFloatFn)wvt[kWheelSteerAngleSlot / 4])(wheels[i]));
        r.Num(((ShapeFloatFn)wvt[kWheelMotorTorqueSlot / 4])(wheels[i]));
        r.Num(((ShapeFloatFn)wvt[kWheelBrakeTorqueSlot / 4])(wheels[i]));
    }
    r.End();
    if (!TraceWrite(r)) {
        TraceStop("could not write");
        return;
    }
    ++g_traceRows;
    if (g_traceBytes >= kCarTraceMost) TraceStop("the size limit is reached");
}
}  // namespace

// Called before the control of each car (phys_freeze.cpp), on the game's main thread. `units` is the frame delta that control
// and the physics step after it will see (1.0 = 1/60 s).
void CarStabilityForCar(const void* car, float units) {
    if (!car) return;
    const u8* c = (const u8*)car;
    const u32 flags = *(const volatile u32*)(c + kCarFlagsOffset);
    if (!*(const volatile u8*)(c + kCarDrivenOffset) || !(flags & kCarPlayerFlag)) return;  // not the car the player drives
    const int mode = g_cfg.expCarStability;
    void** holder = *(void** const*)(c + kCarBodyOffset);
    void* body = holder ? *holder : nullptr;
    const bool record = g_cfg.expCarLog != 0;
    const int twoWheel = CarGroundPercent(g_cfg.expCarTwoWheelGrip);  // the floor in % of the game's sideways force, 100 = off
    const bool plant = g_cfg.expCarMassCentre != 0 || g_cfg.expCarDownforce != 0;
    const bool trace = g_cfg.expCarTrace != 0 && !g_traceFull;
    const bool watch = mode > 0 || g_cfg.expCarSideGrip != 100 || record || twoWheel != 100 || plant || trace;  // with any of them the car's motion is measured
    g_traceUnits = units;
    g_traceStab = false;
    if (!watch || g_stabBroken || (flags & kCarNoBodyFlag) || !body || !(units > 0.f)) {
        g_stabCar = nullptr;
        g_sideHold = 1.f;
        return;
    }
    void** vt = *(void***)body;
    float v[3] = {0.f, 0.f, 0.f}, w[3] = {0.f, 0.f, 0.f};
    ((BodyGetVecFn)vt[kBodyGetVelocitySlot / 4])(body, v);
    ((BodyGetVecFn)vt[kBodyGetTurnSlot / 4])(body, w);
    if (!Finite(v[0], 1e6f) || !Finite(v[1], 1e6f) || !Finite(v[2], 1e6f) || !Finite(w[0], 100.f) || !Finite(w[1], 100.f) || !Finite(w[2], 100.f)) {
        g_stabBroken = true;
        g_stabCar = nullptr;
        g_sideHold = 1.f;
        Log("experimental: car stability: the body answered with numbers that cannot be a speed (%08X %08X %08X, turn %08X %08X %08X), "
            "the option is off until the game is restarted",
            Bits(v[0]), Bits(v[1]), Bits(v[2]), Bits(w[0]), Bits(w[1]), Bits(w[2]));
        return;
    }
    const float speed = *(const volatile float*)(c + kCarSpeedOffset);
    const float top = *(const volatile float*)(c + kCarTopSpeedOffset);
    float ratio = top > 1.f ? (speed < 0.f ? -speed : speed) / top : 0.f;
    if (!(ratio >= 0.f)) ratio = 0.f;  // also a NaN
    if (ratio > 4.f) ratio = 4.f;
    if (g_stabCar != car) {
        g_stabCar = car;
        g_stab = CarStab();
        g_rec = CarRec();
        g_ground = CarGround();
        if (record || trace) LogCarBody(body, vt);
        if (g_stabLines < 12) {
            ++g_stabLines;
            Log("experimental: car stability: watching the car you drive (mode %d): %d %% of its top speed, the body turns at %d mrad/s", mode,
                (int)(ratio * 100.f), Milli(w[1]));
        }
    }
    const u32 tick = GetTickCount();
    // The wheels that carry load, and from them the share of the sideways tyre force for the step that follows (the game hands the
    // wheels their tyre curves inside the control this call precedes, and the tyre hook multiplies the sideways one by the share).
    int loaded = -1, wheelCount = 0;
    if (record || twoWheel != 100 || plant || trace) {
        const float mass = ((ShapeFloatFn)vt[kBodyMassSlot / 4])(body);
        loaded = LoadedWheels(body, vt, Finite(mass, 1e7f) && mass > 1.f ? mass * kCarLoadPerMass : 0.1f, &wheelCount);
    }
    const float holdBefore = g_sideHold;
    g_sideHold = twoWheel != 100 && loaded >= 0 ? CarGroundStep(g_ground, loaded, wheelCount, (float)twoWheel / 100.f, units) : 1.f;
    g_sideHoldAt = tick;
    if (g_sideHold < 1.f && holdBefore >= 1.f && tick - g_groundTold > 2000 && g_groundLines < 40) {  // the start of a lowering
        ++g_groundLines;
        g_groundTold = tick;
        Log("experimental: car two-wheel grip: %d of %d wheels carry the car at %d %% of its top speed (the body turns at %d mrad/s): the "
            "sideways tyre force goes down to %d %% of the game's until three wheels carry it again",
            loaded, wheelCount, (int)(ratio * 100.f), Milli(w[1]), twoWheel);
    }
    if (record) RecordCar(c, body, vt, v, w, ratio, units);
    const CarStabOut out = CarStabStep(g_stab, mode, v[0], v[2], w[1], ratio, units);
    if (ratio >= kCarStabFrom) {
        if (g_seen.steps == 0) g_seen.since = tick;
        ++g_seen.steps;
        if (Size(w[1]) > g_seen.body) g_seen.body = Size(w[1]);
        if (Size(out.path) > g_seen.path) g_seen.path = Size(out.path);
        if (Size(out.slide) > g_seen.slide) g_seen.slide = Size(out.slide);
        if (ratio > g_seen.ratio) g_seen.ratio = ratio;
        if (out.set) ++g_seen.held;
        if (loaded >= 0 && wheelCount == 4) ++g_seen.on[loaded > 4 ? 4 : loaded];
        if (g_sideHold < 1.f) {
            ++g_seen.lowered;
            if (g_sideHold < g_seen.least) g_seen.least = g_sideHold;
        }
    }
    if (g_seen.steps > 0 && tick - g_seen.since > 10000) {
        if (g_seenLines < 60) {
            ++g_seenLines;
            Log("experimental: car: %d physics steps at speed in the last %u s, up to %d %% of the top speed: the body turned at up to %d mrad/s, "
                "its path at up to %d, the slide reached %d mrad; stability %d (took rotation off in %d steps), sideways grip %d %%, grip %d %%, "
                "car setup %d; wheels carrying load: four in %d steps, three in %d, two in %d, one in %d, none in %d; two-wheel grip %d %% "
                "(lowered in %d steps, down to %d %%); mass centre %d (the game set its height between %d and %d thousandths of a unit), "
                "downforce %d (up to %d)",
                g_seen.steps, (tick - g_seen.since) / 1000, (int)(g_seen.ratio * 100.f), Milli(g_seen.body), Milli(g_seen.path), Milli(g_seen.slide),
                mode, g_seen.held, g_cfg.expCarSideGrip, g_cfg.expCarGrip, g_cfg.expCarSetup, g_seen.on[4], g_seen.on[3], g_seen.on[2],
                g_seen.on[1], g_seen.on[0], twoWheel, g_seen.lowered, (int)(g_seen.least * 100.f + 0.5f), g_cfg.expCarMassCentre,
                g_seen.centreLow <= g_seen.centreHigh ? Milli(g_seen.centreLow) : 0, g_seen.centreLow <= g_seen.centreHigh ? Milli(g_seen.centreHigh) : 0,
                g_cfg.expCarDownforce, (int)g_seen.press);
        }
        g_seen = CarSeen{tick, 0.f, 0.f, 0.f, 0.f, 0, 0, {0, 0, 0, 0, 0}, 0, 1.f, 1e9f, -1e9f, 0.f};
    }
    if (!out.set) return;
    g_traceStab = true;
    const float before = w[1];
    w[1] = out.yaw;
    ((BodySetVecFn)vt[kBodySetTurnSlot / 4])(body, w);
    const u32 now = tick;
    if (now - g_stabHeld > 2000 && g_stabLines < 40) {  // the first frame of a correction, not every frame of it
        ++g_stabLines;
        Log("experimental: car stability: held a spin at %d %% of the top speed: the body turned at %d mrad/s, the path at %d, now %d "
            "(slide %d mrad of %d)",
            (int)(ratio * 100.f), Milli(before), Milli(out.path), Milli(out.yaw), Milli(out.slide), Milli(out.most));
    }
    g_stabHeld = now;
}

// Brings the library's adaptive force in line with PhysicsFullWeight. Called with every car's control (the game's thread,
// where the game itself adds forces, so no scene is locked). Nothing is touched until the option is switched on for the
// first time; switching it off puts back the value the library held. Returns whether the full weight is in force.
bool PhysicsWeightStep() {
    const bool want = g_cfg.expFullWeight != 0;
    if (g_weightBroken || (!want && g_weightIn <= 0)) return false;
    void* sdk = *(void* const volatile*)(uintptr_t)kPhysicsSdkAddr;
    if (!sdk) return false;
    void** vt = *(void***)sdk;
    const SdkGetFn get = (SdkGetFn)vt[kSdkGetParameterSlot / 4];
    const SdkSetFn set = (SdkSetFn)vt[kSdkSetParameterSlot / 4];
    // Already in: one read confirms it (the game makes the library's object anew in places, and a new one starts at its default).
    if (want && g_weightIn == 1 && get(sdk, kSdkAdaptiveForce) == 0.f) return true;
    if (g_weightIn < 0) {
        const float game = get(sdk, kSdkAdaptiveForce);
        if (!(game >= 0.f && game <= 1000.f)) {  // not a parameter's value (also a NaN): leave the library alone
            g_weightBroken = true;
            Log("experimental: full weight: the library answered %08X for its parameter %d, which is no value of it; the option is off "
                "until the game is restarted", Bits(game), kSdkAdaptiveForce);
            return false;
        }
        g_weightGame = game;
    }
    const float value = want ? 0.f : g_weightGame;
    const char took = set(sdk, kSdkAdaptiveForce, value);
    const float now = get(sdk, kSdkAdaptiveForce);
    if (now != value) {
        g_weightBroken = true;
        Log("experimental: full weight: asked the library for %d thousandths in its parameter %d (it answered %d) and it holds %d; the "
            "option is off until the game is restarted", Milli(value), kSdkAdaptiveForce, (int)took, Milli(now));
        return false;
    }
    g_weightIn = want ? 1 : 0;
    Log("experimental: full weight %s: the library's parameter %d (adaptive force) was %d thousandths and is %d now. With it at zero "
        "the library no longer divides gravity and added forces by the number of shapes a body touches; every body of the game is "
        "affected", want ? "on" : "off", kSdkAdaptiveForce, Milli(want ? g_weightGame : 0.f), Milli(now));
    return want;
}

// With the full weight on, a car that is not the player's gets its mass centre raised by the distance its springs give way,
// like the player's (carstab.h). `on`: whether the full weight is in force. When it goes off, the game's height is put back.
void CarWeightForOther(const void* car, void* body, void** vt, bool on) {
    OtherCar* e = nullptr;
    OtherCar* spare = nullptr;
    for (OtherCar& o : g_others) {
        if (o.car == car) e = &o;
        else if (!o.car && !spare) spare = &o;
    }
    if (!e) {
        if (!on || !spare) return;
        e = spare;
        e->car = car;
        e->centre = CarCentre();
    }
    float at[3] = {0.f, 0.f, 0.f};
    ((BodyGetVecFn)vt[kBodyMassCentreSlot / 4])(body, at);
    float sink = 0.f;
    void* wheels[kCarRecWheels];
    if (on && Finite(at[0], 1000.f) && Finite(at[1], 1000.f) && Finite(at[2], 1000.f) && CarWheels(body, vt, wheels) == kCarPressWheels) {
        float spring[3] = {0.f, 0.f, 0.f};
        ((BodyGetVecFn)(*(void***)wheels[0])[kWheelSuspensionSlot / 4])(wheels[0], spring);
        sink = CarWeightSink(((ShapeFloatFn)vt[kBodyMassSlot / 4])(body), spring[0]);
    }
    float set = 0.f;
    const bool had = e->centre.has;
    if (CarCentreStep(e->centre, at[1], sink, &set)) {
        at[1] = set;
        ((BodySetVecFn)vt[kBodySetMassCentreSlot / 4])(body, at);
        float got[3] = {0.f, 0.f, 0.f};
        ((BodyGetVecFn)vt[kBodyMassCentreSlot / 4])(body, got);
        if (e->centre.has) e->centre.mine = got[1];
        if (!had && e->centre.has && g_otherLines < 8) {
            ++g_otherLines;
            Log("experimental: full weight: another car's mass centre goes %d thousandths of a unit up from the game's %d", Milli(sink),
                Milli(e->centre.game));
        }
    }
    if (!e->centre.has) e->car = nullptr;  // nothing of the mod's is in this car any more
}

// Called right after the control of each car (phys_freeze.cpp), before the physics step. For the car the player drives: the
// mass centre goes a set distance above the height the game has just given it (CarMassCentre), a push straight down made
// from the number of wheels on the road is added for the step, with its own rise of the mass centre (CarDownforce), and the
// call is written into the trace file
// (CarTrace). With all of them off and the record off nothing is read.
void CarPlantForCar(const void* car) {
    if (!car) return;
    const int level = g_cfg.expCarMassCentre, press = g_cfg.expCarDownforce;
    const bool trace = g_cfg.expCarTrace != 0 && !g_traceFull;
    const bool heavy = PhysicsWeightStep();
    const bool weight = heavy || g_weightIn == 0;  // on, or just switched off: the raised mass centres are put back
    if ((level == 0 && press == 0 && g_cfg.expCarLog == 0 && !trace && !weight) || g_plantBroken) return;
    const u8* c = (const u8*)car;
    const u32 flags = *(const volatile u32*)(c + kCarFlagsOffset);
    if (flags & kCarNoBodyFlag) return;
    void** holder = *(void** const*)(c + kCarBodyOffset);
    void* body = holder ? *holder : nullptr;
    if (!body) return;
    void** vt = *(void***)body;
    if (!*(const volatile u8*)(c + kCarDrivenOffset) || !(flags & kCarPlayerFlag)) {
        if (weight) CarWeightForOther(car, body, vt, heavy);
        return;
    }
    const float speed = *(const volatile float*)(c + kCarSpeedOffset);
    const float top = *(const volatile float*)(c + kCarTopSpeedOffset);
    float ratio = top > 1.f ? (speed < 0.f ? -speed : speed) / top : 0.f;
    if (!(ratio >= 0.f)) ratio = 0.f;  // also a NaN
    if (g_centreCar != car) {
        g_centreCar = car;
        g_centre = CarCentre();
    }
    float at[3] = {0.f, 0.f, 0.f};
    ((BodyGetVecFn)vt[kBodyMassCentreSlot / 4])(body, at);
    if (!Finite(at[0], 1000.f) || !Finite(at[1], 1000.f) || !Finite(at[2], 1000.f)) {
        g_plantBroken = true;
        Log("experimental: car mass centre: the body answered with numbers that cannot be a place (%08X %08X %08X), the mass centre and "
            "downforce options are off until the game is restarted", Bits(at[0]), Bits(at[1]), Bits(at[2]));
        return;
    }
    // The push down and how far it presses the body onto its springs: the mass centre is raised by that much with it, so it
    // stays at the height above the road where the game put it (carstab.h).
    const float factor = heavy ? 1.f : CarPressFactor(press);  // the push's law holds only while the library divides
    float force = 0.f, sink = 0.f;
    if (heavy) {
        void* list[kCarRecWheels];
        if (CarWheels(body, vt, list) == kCarPressWheels) {
            float spring[3] = {0.f, 0.f, 0.f};
            ((BodyGetVecFn)(*(void***)list[0])[kWheelSuspensionSlot / 4])(list[0], spring);
            sink = CarWeightSink(((ShapeFloatFn)vt[kBodyMassSlot / 4])(body), spring[0]);
        }
    }
    if (factor > 1.f) {
        int wheels = 0;
        const int touching = LoadedWheels(body, vt, -1.f, &wheels);  // every wheel with a contact, whatever it carries
        const float mass = ((ShapeFloatFn)vt[kBodyMassSlot / 4])(body);
        force = CarPressForce(factor, mass, ratio, touching, wheels);
        void* list[kCarRecWheels];
        if (wheels == kCarPressWheels && CarWheels(body, vt, list) == kCarPressWheels) {
            float spring[3] = {0.f, 0.f, 0.f};
            ((BodyGetVecFn)(*(void***)list[0])[kWheelSuspensionSlot / 4])(list[0], spring);
            sink = CarPressSink(factor, mass, ratio, spring[0]);
        }
        if (!(sink > 0.f)) force = 0.f;  // no push without the rise that goes with it
    }
    float set = 0.f;
    const float lift = CarCentreLift(level) + sink;
    const bool had = g_centre.has;
    if (CarCentreStep(g_centre, at[1], lift, &set)) {
        const float game = g_centre.game;
        at[1] = set;
        ((BodySetVecFn)vt[kBodySetMassCentreSlot / 4])(body, at);
        float got[3] = {0.f, 0.f, 0.f};
        ((BodyGetVecFn)vt[kBodyMassCentreSlot / 4])(body, got);
        if (!(got[1] > set - 0.01f && got[1] < set + 0.01f)) {  // the body did not take the height: stop, and say so
            g_plantBroken = true;
            g_centre.has = false;
            at[1] = game;
            ((BodySetVecFn)vt[kBodySetMassCentreSlot / 4])(body, at);
            Log("experimental: car mass centre: asked for a height of %d thousandths of a unit and the body reports %d, the option is off "
                "until the game is restarted", Milli(set), Milli(got[1]));
            return;
        }
        if (g_centre.has) g_centre.mine = got[1];
        if (!had && g_centre.has && g_plantLines < 12) {
            ++g_plantLines;
            Log("experimental: car mass centre %d, downforce %d: the game set the height %d thousandths of a unit at %d %% of the top speed, "
                "the mod puts it %d higher after each call of the car's control (%d of that for the downforce, which changes with the speed)",
                level, press, Milli(game), (int)(ratio * 100.f), Milli(lift), Milli(sink));
        }
    }
    if (ratio >= kCarStabFrom && g_seen.steps > 0) {  // for the ten-second line: the game's own height, with or without the option
        const float game = g_centre.game;
        if (game < g_seen.centreLow) g_seen.centreLow = game;
        if (game > g_seen.centreHigh) g_seen.centreHigh = game;
    }
    if (force > 0.f && !g_plantBroken) {
        const float down[3] = {0.f, -force, 0.f};
        ((BodyForceFn)vt[kBodyAddForceSlot / 4])(body, down, 0, 1);  // as the game's own push down: a force for the step, the body kept awake
        if (force > g_seen.press) g_seen.press = force;
    }
    if (trace) TraceCar(c, body, vt, ratio, at, force > 0.f ? force : 0.f);
}

void ApplyExperimental() {
    if (g_lampReady) {
        const double k = (double)g_cfg.expLampLight / 100.0;
        g_lampTown = 200.0 * k;
        g_lampTownBand = 50.0 * k;
        g_lampElse = 140.0 * k;
        g_lampElseBand = 35.0 * k;
        g_lampTownF = (float)g_lampTown;
        g_lampElseF = (float)g_lampElse;
    }
    if (g_tipReady) g_tipLife = 120.f * (float)g_cfg.expTipTime / 100.f;
    if (g_shadowReady) {
        g_shadowFar = (float)g_cfg.expSunShadow;
        g_lightFar = (float)(g_cfg.expSunLight > g_cfg.expSunShadow ? g_cfg.expSunLight : g_cfg.expSunShadow);
    }
    if (g_fadeReady) g_fadeUnits = g_cfg.expEventFade * 60;
    if (g_steerRateReady) g_steerRate = 0.045378558337688446 * (double)g_cfg.expSteerRate / 100.0;
    if (g_carSetupReady) {  // read when the player gets into a car: 2.0 and 1/3 cancel the game's x 0.5 and x 3.0 next to them
        const bool console = g_cfg.expCarSetup != 0;
        g_carSpring = console ? 2.0f : 1.8f;
        g_carDamper = console ? 1.0f / 3.0f : 4.0f;
        g_carHandMass = console ? 1.0f : 1.1f;
    }
}

// The stub the difficulty code (gameplay.cpp) puts over the clear after loading a slot, or null when ReplayBalance is off.
const void* ReplayDifficultyStub(bool clearElse) {
    if (!g_cfg.expReplayBalance) return nullptr;
    u8* st = AllocStub(48);
    if (!st) return nullptr;
    BuildReplayDifficultyStub(st, (u32)(uintptr_t)&g_replayOn, kReplayFlagsOffset, kReplayDifficultyOffset, kDifficultyOffset, clearElse);
    return st;
}

// In place of the game's call to its "cull clockwise" setter (both setters take nothing and return nothing).
void __cdecl CullDefault() {
    ((void(__cdecl*)())(uintptr_t)(g_cfg.expTwoSided ? kCullNoneFn : kCullClockwiseFn))();
}

// In place of the message window's "is the voice of this line still playing?" (see kSiteVoiceWait). The game's answer is
// passed on; a wait that goes past two seconds is written to the log (once a second, a few lines), and with VoiceWaitLimit set
// the voice is stopped and the window let go after that many seconds. The wait only begins when the page is already due to
// close, so this is time on top of the text's own.
u32 __stdcall VoiceWait(u32 handle) {
    static u32 waiting = 0xFFFFFFFFu, since = 0, last = 0, told = 0;
    static int lines = 0;
    const u32 playing = ((u32(__stdcall*)(u32))(uintptr_t)kVoicePlayingFn)(handle);
    if (!playing) {
        waiting = 0xFFFFFFFFu;
        return 0;
    }
    const u32 now = GetTickCount();
    if (handle != waiting || now - last > 500) {  // another line, or the same handle asked about again after a pause
        waiting = handle;
        since = now;
        told = 1;
    }
    last = now;
    const u32 seconds = (now - since) / 1000;
    if (seconds > told && lines < 40) {
        told = seconds;
        ++lines;
        Log("voice wait: the message window has waited %u s for voice %08X to end after its text was over (limit %d s, 0 = none)", seconds, handle,
            g_cfg.expVoiceWait);
    }
    if (g_cfg.expVoiceWait > 0 && seconds >= (u32)g_cfg.expVoiceWait) {
        ((void(__stdcall*)(u32, u32))(uintptr_t)kVoiceStopFn)(handle, 0);
        Log("voice wait: voice %08X stopped after %u s, the talk goes on", handle, seconds);
        waiting = 0xFFFFFFFFu;
        return 0;
    }
    return playing;
}

bool InstallItemTimers() {
    if (!Matches(kSiteItemTimers[0]) || !Matches(kSiteItemTimers[1])) return false;
    u8* st = AllocStub(32);
    if (!st) return false;
    BuildItemTimerStub(st, kFrameDeltaVa, (u32)(uintptr_t)&g_itemScale, (u32)(uintptr_t)&g_itemStep);
    int n = 0;
    for (const SiteDef& s : kSiteItemTimers)
        if (PatchCall(s.va, s.bytes, s.len, st)) ++n;
    Log("experimental: item effects on hunger and sleep count game time, not frames (%d of 2 timers)", n);
    return n > 0;
}

bool InstallEventFade() {
    if (!Matches(kSiteEventSoundFade[0]) || !Matches(kSiteEventSoundFade[1])) return false;
    u8* st = AllocStub(16);
    if (!st) return false;
    BuildEventFadeStub(st, (u32)(uintptr_t)&g_fadeUnits);
    g_fadeUnits = g_cfg.expEventFade * 60;
    g_fadeReady = PatchCall(kSiteEventSoundFade[0].va, kSiteEventSoundFade[0].bytes, 7, st) &&
                  PatchCall(kSiteEventSoundFade[1].va, kSiteEventSoundFade[1].bytes, 7, st);
    return g_fadeReady;
}

bool InstallExperimental() {
    int on = 0;
    {   // lamp lights: all six operands or none
        bool ok = true;
        for (const SiteDef& s : kSiteLampLight) ok = ok && Matches(s);
        const void* slots[6] = {&g_lampTown, &g_lampTownF, &g_lampTownBand, &g_lampElse, &g_lampElseF, &g_lampElseBand};
        if (ok) {
            for (int i = 0; i < 6; ++i) ok = Point(kSiteLampLight[i], slots[i]) && ok;
            g_lampReady = ok;
        }
    }
    if (Matches(kSiteTipLife)) g_tipReady = Point(kSiteTipLife, &g_tipLife);
    if (Matches(kSiteSteerLimit)) {
        const double* game = *(const double* const*)(uintptr_t)(kSiteSteerLimit.va + 2);  // the game's own constant, read where it lives
        if (game && *game > 0.017 && *game < 0.018) {
            g_steerToRadGame = g_steerToRad = *game;
            g_steerReady = Point(kSiteSteerLimit, &g_steerToRad);
        }
    }
    {   // the torques of the player's car: all eleven operands or none
        bool ok = true;
        for (const SiteDef& s : kSiteCarTorque) ok = ok && Matches(s);
        if (ok) {
            g_driveDelta = g_brakeDelta = *(const volatile float*)(uintptr_t)kFrameDeltaVa;
            for (int i = 0; i < 11; ++i) ok = Point(kSiteCarTorque[i], i < kCarDriveTorqueSites ? &g_driveDelta : &g_brakeDelta) && ok;
            g_torqueReady = ok;
        }
    }
    if (Matches(kSiteSteerRate)) g_steerRateReady = Point(kSiteSteerRate, &g_steerRate);
    Log("experimental: steering rate %d %% (%s)", g_cfg.expSteerRate, g_steerRateReady ? "ready" : "not available");
    {   // the suspension factors of the boarded car: all five reads or none
        bool ok = true;
        for (const SiteDef& s : kSiteCarSuspension) ok = ok && Matches(s);
        if (ok) {
            const float* to[5] = {&g_carSpring, &g_carDamper, &g_carSpring, &g_carDamper, &g_carHandMass};
            for (int i = 0; i < 5; ++i) ok = Point(kSiteCarSuspension[i], to[i]) && ok;
            g_carSetupReady = ok;
        }
        Log("experimental: car setup %d (0 = the port's, 1 = the console's suspension, 2 = and the console's tyre force) (%s)", g_cfg.expCarSetup,
            g_carSetupReady ? "ready" : "not available");
        Log("experimental: car two-wheel grip %d (0 = off, 1 to 3: the sideways tyre force goes down to %d %% while fewer than three wheels "
            "carry the car)", g_cfg.expCarTwoWheelGrip, CarGroundPercent(g_cfg.expCarTwoWheelGrip));
        Log("experimental: car mass centre %d (0 = the game's height, 1 to 3: %d thousandths of a unit higher), downforce %d (0 = off, 1 to 3: "
            "a push down that gives every wheel on the road %d %% of what it carries when the car stands, with the mass centre raised by "
            "as much as the push presses the body down; nothing in the air, nothing below %d %% of the top speed, all of it from %d %%)", g_cfg.expCarMassCentre, Milli(CarCentreLift(g_cfg.expCarMassCentre)),
            g_cfg.expCarDownforce, (int)(CarPressFactor(g_cfg.expCarDownforce) * 100.f + 0.5f), (int)(kCarPressFrom * 100.f + 0.5f),
            (int)(kCarPressFull * 100.f + 0.5f));
        Log("experimental: car stability %d (0 = off, 1 = mild, 2 = strong), sideways tyre grip %d %%, car record %d, car trace %d, full "
            "weight of bodies %d (1 = the physics library's adaptive force is switched off once a car is driven)",
            g_cfg.expCarStability, g_cfg.expCarSideGrip, g_cfg.expCarLog, g_cfg.expCarTrace, g_cfg.expFullWeight);
    }
    {   // the far end of the sun shadow: all seven or none
        bool ok = true;
        for (const SiteDef& s : kSiteSunShadowFar) ok = ok && Matches(s);
        if (ok) {
            for (int i = 0; i < 7; ++i) ok = Point(kSiteSunShadowFar[i], i == 2 ? &g_lightFar : &g_shadowFar) && ok;
            g_shadowReady = ok;
        }
    }
    // The two cascade fits' calls: always redirected, so that the option can be switched while looking at a shadow.
    if (Matches(kSiteCascadeFitCall) && Matches(kSiteCascadeFitCallWorld)) {
        const bool a = PatchCall(kSiteCascadeFitCall.va, kSiteCascadeFitCall.bytes, kSiteCascadeFitCall.len, (const void*)CascadeFitHook);
        const bool b = PatchCall(kSiteCascadeFitCallWorld.va, kSiteCascadeFitCallWorld.bytes, kSiteCascadeFitCallWorld.len,
                                 (const void*)CascadeFitWorldHook);
        g_stableReady = a && b;
        Log("experimental: steady sun shadows %d (%s; maps of %u texels, margin towards the sun %d units)", g_cfg.expStableShadows,
            g_stableReady ? "both fits' calls go through the mod" : "could not be hooked", g_shadowMapSize, g_cfg.expStableShadowsPad);
    }
    // The three below put a stub of the mod into the game's code, so they go in only when asked for; the first two also later,
    // when they are switched on in the menu (live_options.cpp).
    if (g_cfg.expItemTimers && InstallItemTimers()) ++on;
    if (g_cfg.expEventFade > 1 && InstallEventFade()) ++on;
    if (g_cfg.expReplayBalance && Matches(kSiteBalanceChapter)) {
        if (u8* st = AllocStub(48)) {
            BuildBalanceChapterStub(st, (u32)(uintptr_t)&g_replayOn, kLiveChapterOffset, kReplayFlagsOffset, kSavedChapterOffset);
            if (PatchCall(kSiteBalanceChapter.va, kSiteBalanceChapter.bytes, kSiteBalanceChapter.len, st)) {
                Log("experimental: in a chapter replay the balance follows the chapter of the real save");
                ++on;
            }
        }
    }
    if (Matches(kSiteCullDefault)) {  // always hooked, so the row works at once; off = the game's own call
        const bool ok = PatchCall(kSiteCullDefault.va, kSiteCullDefault.bytes, kSiteCullDefault.len, (const void*)CullDefault);
        Log("experimental: the default cull mode of model parts %s (two-sided check: %d)", ok ? "goes through the mod" : "could not be hooked",
            g_cfg.expTwoSided);
    }
    if (Matches(kSiteVoiceWait)) {  // always hooked: the log line is what tells a stuck voice from another kind of hang
        const bool ok = PatchCall(kSiteVoiceWait.va, kSiteVoiceWait.bytes, kSiteVoiceWait.len, (const void*)VoiceWait);
        Log("experimental: the message window's wait for a line's voice %s (limit %d s, 0 = none)", ok ? "is watched" : "could not be hooked",
            g_cfg.expVoiceWait);
    }
    ApplyExperimental();
    Log("experimental: lamp light distance %d %% (%s), tip time %d %% (%s), sun shadow reach %d (%s), event sound fade %d s (%s), "
        "item timers %d, replay balance %d, more tick counters %d, steering ease %d %% (%s), "
        "car engine %d %% and brakes %d %% (%s)",
        g_cfg.expLampLight, g_lampReady ? "ready" : "not available", g_cfg.expTipTime, g_tipReady ? "ready" : "not available",
        g_cfg.expSunShadow, g_shadowReady ? "ready" : "not available", g_cfg.expEventFade,
        g_fadeReady ? "hooked" : g_cfg.expEventFade > 1 ? "not available" : "the game's own", g_cfg.expItemTimers,
        g_cfg.expReplayBalance, g_cfg.expMoreTicks, g_cfg.expSteerEase, g_steerReady ? "ready" : "not available",
        g_cfg.expCarEngine, g_cfg.expCarBrakes, g_torqueReady ? "ready" : "not available");
    return on > 0 || g_lampReady || g_tipReady || g_shadowReady;
}

}  // namespace ufx
