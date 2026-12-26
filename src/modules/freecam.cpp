// Free camera: fly the render camera around with the mouse and keys, hide the HUD for clean screenshots.
//
// The main tick builds the view matrices of the render camera (a context at BD9648h: eye +4, target +14h, up +24h,
// field of view +54h, all floats) with FUN_006B62E0 right after loading ECX. A bridge in front of that call lets us
// change the camera data first; nothing else of the game's camera logic is touched, so switching the camera off puts
// everything back at once. The idea is the one of the FreeCam mod by Behelit09 (MIT); the code is our own.
//
// Keys (F5 camera, F4 HUD by default): W S A D move, Space / E up, C / Q down, Shift faster, Ctrl slower, mouse looks.
// While it flies the game receives no keyboard, mouse or pad input (the same hooks the F10 menu uses).
#include "../netbody.h"
#include "../base.h"
#include "../menupad.h"
#include "../sites.h"
#include "../stubs.h"

namespace ufx {
void HideFigures();  // below
namespace {

bool g_installed = false;
volatile bool g_active = false;
bool g_init = false;
bool g_hudHidden = false;
u8 g_hudSaved = 1;
float g_pos[3], g_yaw, g_pitch;
bool g_padLeave = false;  // B on the pad: leave the photo mode at the next frame
unsigned g_padHeldCam = 0xFFFFFFFFu;  // the buttons of the last flown frame; all = what is down now is not a press
LARGE_INTEGER g_last;
bool g_keyPrev[4];

// x87 helpers: the module has no C runtime.
float Sin(float x) { float r; __asm__("fsin" : "=t"(r) : "0"(x)); return r; }
float Cos(float x) { float r; __asm__("fcos" : "=t"(r) : "0"(x)); return r; }
float Sqrt(float x) { float r; __asm__("fsqrt" : "=t"(r) : "0"(x)); return r; }
float Atan2(float y, float x) { float r; __asm__("fpatan" : "=t"(r) : "0"(x), "u"(y) : "st(1)"); return r; }
float Asin(float x) { return Atan2(x, Sqrt(1.0f - x * x)); }

constexpr float kPi = 3.14159265f;

bool Down(int vk) {
    if (!vk) return false;
    HWND w = GameWindowHandle();
    return w && GetForegroundWindow() == w && (GetAsyncKeyState(vk) & 0x8000) != 0;  // only while the game has focus
}

bool Pressed(int index, int vk) {
    bool now = Down(vk);
    bool edge = now && !g_keyPrev[index];
    g_keyPrev[index] = now;
    return edge;
}

void FlyFrame(bool menuOpen);  // the fly cheat, below

// The minimap is a task of its own and does not look at the HUD flag: it draws while its "on" byte 8C29F8h is set (the game
// writes that byte only when a scripted "restricted" mode starts or ends, FUN_004FFC40 / FUN_004FFC70, and at its init).
void SetHud(bool hidden) {
    volatile u8* flag = (volatile u8*)(uintptr_t)kHudFlagVa;
    volatile u8* minimap = (volatile u8*)(uintptr_t)0x8C29F8;
    static u8 minimapSaved = 1;
    if (hidden && !g_hudHidden) {
        g_hudSaved = *flag;
        minimapSaved = *minimap;
        g_hudHidden = true;
    }
    if (hidden) {
        *flag = 0;
        *minimap = 0;
    } else if (g_hudHidden) {
        *flag = g_hudSaved ? g_hudSaved : 1;
        *minimap = minimapSaved;
        g_hudHidden = false;
    }
}

bool CenterOfWindow(POINT* centre) {
    HWND w = GameWindowHandle();
    if (!w || GetForegroundWindow() != w) return false;
    RECT rc;
    if (!GetClientRect(w, &rc)) return false;
    centre->x = (rc.right - rc.left) / 2;
    centre->y = (rc.bottom - rc.top) / 2;
    return ClientToScreen(w, centre) != 0;
}

// Field of view in play. The game's camera update (FUN_00535750) eases the angle at 00BD969Ch towards its target from the
// value that is there (0x536BB8..0x536BD6: fov += (target - fov) * dt / time), so a scaled value must never stay there: it
// is written right before the camera matrices are built and the game's own value goes back after the frame was shown
// (GameFovAfterFrame, from the Present hook). If no Present came in between, the value we wrote is still there and is
// recognised as ours.
float g_fovGame = 0.f, g_fovWritten = 0.f;
bool g_fovSwapped = false;

bool InCutscene() {
    if (*(volatile int*)(uintptr_t)kEventModeVa < 0) return true;  // a scene demo
    u32 ev = *(volatile u32*)(uintptr_t)0x00BD9E58;               // CEvent: a script cutscene (the game's own test, 0042D010)
    if (ev < 0x10000 || ev >= UserAddressEnd()) return false;
    return (*(volatile u32*)(uintptr_t)(ev + 0x44) & 0x40000u) != 0 || *(volatile u32*)(uintptr_t)(ev + 0x34) != 0;
}

// The near plane (+64h): the game writes 1.0 every frame in play (005D361A), event cameras their own. A higher one in play only
// (not in cutscenes), put back after the frame like the angle.
float g_nearGame = 0.f, g_nearWritten = 0.f;
bool g_nearSwapped = false;

void GameNearBeforeBuild() {
    volatile float* nearPlane = (volatile float*)(uintptr_t)(kRenderCameraVa + 0x64);
    float v = *nearPlane;
    if (g_nearSwapped && v == g_nearWritten) v = g_nearGame;
    g_nearSwapped = false;
    float want = (float)g_cfg.nearPlane / 10.f;
    // Indoors the game's own plane: 20 units are about two metres, and a wall beside the camera was cut open, a hole at
    // every wall (issue #4; not seen without the mod). Rooms are small, so the depth precision the raised plane is for
    // (the far flicker in the town) is not needed there. CGame+834FE0h: 0 = the town.
    {
        const u8* game = *(const u8* volatile*)(uintptr_t)kGameManagerPtrVa;
        if (game && *(volatile u32*)(game + 0x834FE0) != 0) want = 0.f;
    }
    // On foot a plane of its own (default 2.5): York walks along walls, and a wall beside the camera is cut as soon as the plane
    // is farther than about the wall's distance to the side (the view is wider than it is deep there), a hole in the hotel's or
    // the diner's wall at certain angles (issue #4, outdoors). Behind the wheel the camera sits far back over a road and the
    // full value stays; the far flicker it is for shows most on the long views of a drive.
    {
        u32 state = 0;
        const bool driving = PlayerStateNow(&state) && (state == 0x87 || state == 0x88);
        const float foot = (float)g_cfg.nearPlaneFoot / 10.f;
        if (!driving && want > foot) want = foot;
    }
    // Never farther than 30 % of the way to the point the camera looks at (York, mostly): close cameras (the save phone, a
    // wall behind York, a tight room) pull the plane in with them, so nothing near the camera is cut; far away the
    // precision stays.
    const float* eye = (const float*)(uintptr_t)(kRenderCameraVa + 0x04);
    const float* tgt = (const float*)(uintptr_t)(kRenderCameraVa + 0x14);
    const float dx = tgt[0] - eye[0], dy = tgt[1] - eye[1], dz = tgt[2] - eye[2];
    const float d2 = dx * dx + dy * dy + dz * dz;
    // 30 %: York's back and shoulders are nearer the camera than the point it looks at (running through a door pulls the
    // camera right behind him)
    const float kShare = 0.3f;
    if (d2 > 0.f && d2 * kShare * kShare < want * want) want = Sqrt(d2) * kShare;
    // The same share of the way to York himself, from his feet to above his head: a camera that looks past him at something far
    // (fishing: it looks out over the water with York right in front of it) otherwise cut his face open.
    {
        float place[4];
        if (PlayerPlace(place)) {
            float py = eye[1];
            if (py < place[1]) py = place[1];
            if (py > place[1] + 20.f) py = place[1] + 20.f;
            const float ex = place[0] - eye[0], ey = py - eye[1], ez = place[2] - eye[2];
            const float p2 = ex * ex + ey * ey + ez * ez;
            if (p2 * kShare * kShare < want * want) want = Sqrt(p2) * kShare;
        }
    }
    // the free camera flies close to things on purpose: the game's own plane there
    if (want <= v || v <= 0.f || v > 50.f || InCutscene() || g_active) {
        *nearPlane = v;
        return;
    }
    g_nearGame = v;
    *nearPlane = want;
    g_nearWritten = *nearPlane;
    g_nearSwapped = true;
}

void GameFovBeforeBuild() {
    volatile float* fov = (volatile float*)(uintptr_t)(kRenderCameraVa + 0x54);
    float v = *fov;
    if (g_fovSwapped && v == g_fovWritten) v = g_fovGame;  // the game has not written since: its own value is the saved one
    g_fovSwapped = false;
    const bool use = g_cfg.gameFov != 100 && !g_active && v > 0.05f && v < 3.0f && !InCutscene();
    if (!use) {
        *fov = v;  // the game's own value, in case ours was still there
        return;
    }
    float w = v * (float)g_cfg.gameFov / 100.f;
    if (w > 2.9f) w = 2.9f;  // about 166 degrees: the projection stays finite
    g_fovGame = v;
    *fov = w;
    g_fovWritten = *fov;  // as stored (a float), so the comparison above is exact
    g_fovSwapped = true;
}

// The Milk Barn's storeroom job (the box puzzle). On the Xbox 360 it is played looking straight down; the PC port shows that view
// only while the "Stop / Reset boxes" choice is up. The values are the ones of the game's own script for that view
// (EVENT/SUBEVENT/0_0086.DSB event 32: opcodes 2Ch angle, 2Ah eye, 2Bh target). The puzzle's manager (CSoukobanMng_Mlk, pointer at
// 01472254h) exists exactly while the job's room is set up; the script's player flag 20000000h (CGame+8C5C8h) is on while it is
// being worked. Walking is turned by the camera's yaw (CCamera +70h, read by the walk state at 523D6Ah / 524270h), not by the
// picture, so that is set too: "stick up" then walks up the screen.
constexpr u32 kSoukobanMngPtrVa = 0x01472254, kSoukobanMlkVtable = 0x0078110C, kCameraSingletonVa = 0x00BE1EA4;
float g_jobSaved[4], g_jobWritten;  // field of view and the up vector, put back before the next frame
bool g_jobSwapped = false;
float g_jobYawOffset = 0.f;  // CCamera's yaw minus the direction the picture looks along, measured in ordinary play: 0 or pi

void JobCameraRestore() {
    if (!g_jobSwapped) return;
    volatile float* fov = (volatile float*)(uintptr_t)(kRenderCameraVa + 0x54);
    volatile float* up = (volatile float*)(uintptr_t)(kRenderCameraVa + 0x24);
    if (*fov == g_jobWritten) {  // the game has not written since
        *fov = g_jobSaved[0];
        for (int i = 0; i < 3; ++i) up[i] = g_jobSaved[1 + i];
    }
    g_jobSwapped = false;
}

// In ordinary play (the walking camera, the game's own picture): how CCamera's yaw relates to the direction the picture looks
// along. The fixed views below set the yaw from it, so the stick keeps meaning "up the screen".
void MeasureYawOffset(u32 cam) {
    const float* eye = (const float*)(uintptr_t)(kRenderCameraVa + 0x04);
    const float* tgt = (const float*)(uintptr_t)(kRenderCameraVa + 0x14);
    const float dx = tgt[0] - eye[0], dz = tgt[2] - eye[2];
    if (*(volatile u32*)(uintptr_t)(cam + 0x154) > 1 || dx * dx + dz * dz <= 1.f) return;
    float d = *(volatile float*)(uintptr_t)(cam + 0x70) - Atan2(dx, dz);
    while (d > kPi) d -= 2.f * kPi;
    while (d < -kPi) d += 2.f * kPi;
    g_jobYawOffset = (d > kPi / 2.f || d < -kPi / 2.f) ? kPi : 0.f;
}

void JobCamera() {
    if (!g_cfg.warehouseTopView || g_cfg.safeMode || g_active || InCutscene()) return;
    const u32 cam = *(volatile u32*)(uintptr_t)kCameraSingletonVa;
    if (cam < 0x10000 || cam >= UserAddressEnd()) return;
    volatile float* camYaw = (volatile float*)(uintptr_t)(cam + 0x70);
    float* eye = (float*)(uintptr_t)(kRenderCameraVa + 0x04);
    float* tgt = (float*)(uintptr_t)(kRenderCameraVa + 0x14);

    const u32 mng = *(volatile u32*)(uintptr_t)kSoukobanMngPtrVa;
    const u8* game = *(const u8* volatile*)(uintptr_t)kGameManagerPtrVa;
    const bool job = mng >= 0x10000 && mng < UserAddressEnd() && *(volatile u32*)(uintptr_t)mng == kSoukobanMlkVtable && game &&
                     (*(volatile u32*)(game + 0x8C5C8) & 0x20000000u) != 0;
    static bool was = false;
    if (job != was) {
        was = job;
        Log("camera: storeroom job %s", job ? "on: view from above" : "over: the game's camera");
        if (job) Log("camera: yaw offset %d degrees", (int)(g_jobYawOffset * 180.f / kPi));
    }
    if (!job) {
        MeasureYawOffset(cam);
        return;
    }
    volatile float* fov = (volatile float*)(uintptr_t)(kRenderCameraVa + 0x54);
    float* up = (float*)(uintptr_t)(kRenderCameraVa + 0x24);
    g_jobSaved[0] = *fov;
    for (int i = 0; i < 3; ++i) g_jobSaved[1 + i] = up[i];
    eye[0] = 260.2f, eye[1] = 155.9f, eye[2] = -47.2f;
    tgt[0] = 266.3f, tgt[1] = 83.9f, tgt[2] = -47.2f;
    up[0] = 0.f, up[1] = 1.f, up[2] = 0.f;
    *fov = 0.5236f;  // 30 degrees
    g_jobWritten = *fov;
    g_jobSwapped = true;
    float yaw = kPi / 2.f + g_jobYawOffset;  // the picture looks along +x
    if (yaw > kPi) yaw -= 2.f * kPi;
    *camYaw = yaw;
}

// SceneCameras: the stage's fixed camera areas. On the Xbox 360 the player's tick (Function_823039B0) walks the areas the player
// stands in; for an area whose record starts with 1 (and whose second byte is not 5) it reads the area's child nodes (a point
// that is the eye with a field of view in degrees, a point that is the focus, or rails) and puts the camera there while play goes
// on. The PC twin FUN_005026B0 has the same loop (count at player+3DCh, ids at +3F4h) but its case at 5036F4h only sets a
// player flag: the camera part was cut. The stage's nodes are read here as the game's own accessors read them (FUN_00460540,
// FUN_005E2150, FUN_005E1AE0, FUN_00448F20), and the render camera is set as for the storeroom. Rails are not followed (logged).
bool SceneReadable(const void* p, u32 bytes) { return (u32)(uintptr_t)p >= 0x10000 && !IsBadReadPtr(p, bytes); }
int SceneNodeType(const u8* node) {
    static const int kBase[6] = {0, 6, 9, 0x3E1, 0x758, 0x767};
    const int kind = node[0] & 0xF;
    return (kind < 6 ? kBase[kind] : 0) + *(const u16*)(node + 2) + 1;
}
const u8* SceneNodeRecord(const u8* map, const u8* node) {
    const u8* strings = *(const u8* const*)(map + 0x20);
    const u32 off = *(const u32*)(node + 0x34);
    if (!SceneReadable(strings + off, 1)) return nullptr;
    const u8* rec = strings + off + 1 + strings[off];
    return SceneReadable(rec, 8) ? rec : nullptr;
}

// The passenger's camera ([Coop] NetRideCamera=1). York rides beside the driver of the other player's car, a car the mod
// moves by hand: the game's car camera is nobody's to run for it (it froze the game in the first test), and the walking
// camera sits where it would for a man on foot, inside the car's body, looking through it. So the picture is the mod's own
// while the ride lasts: behind the car and above it, looking at it, turning after the car's heading with a short lag (the
// heading arrives in steps from the network; followed at once the picture would twitch). Written right before the game
// builds its matrices, every frame, like the storeroom's view from above; the game's own camera goes on underneath and is
// back the moment the ride ends.
constexpr float kRideBack = 62.f, kRideUp = 24.f, kRideLook = 11.f;  // world units: a car is about 45 long (10 = a metre)
void RideCamera() {
    static bool was = false;
    static float yaw = 0.f;
    static u64 last = 0;
    static float game[11], ours[11];  // the camera as the game left it, and as it was written here (eye 4, target 4, up 3)
    static bool written = false;
    float* const cam = (float*)(uintptr_t)(kRenderCameraVa + 0x04);
    if (written) {  // still ours: the game has written none since (a menu sets its camera once), so its own goes back first
        bool same = true;
        for (int i = 0; i < 11; ++i) same = same && (i == 3 || i == 7 || cam[i] == ours[i]);
        if (same)
            for (int i = 0; i < 11; ++i) cam[i] = game[i];
        written = false;
    }
    float pos[3], heading = 0.f;
    const bool ride = g_cfg.netRideCamera == 1 && !g_cfg.safeMode && !g_active && !g_jobSwapped && !InCutscene() && RideCarPose(pos, &heading);
    if (!ride) {
        was = false;
        return;
    }
    const u64 now = TickNow();
    float dt = was ? (float)TickMicros(last, now) / 1.0e6f : 0.f;
    last = now;
    if (dt > 0.1f) dt = 0.1f;
    if (!was) {
        yaw = heading;
        Log("camera: riding in the friend's car: the view from behind the car (NetRideCamera=1)");
    } else {
        float d = heading - yaw;
        while (d > kPi) d -= 2.f * kPi;
        while (d < -kPi) d += 2.f * kPi;
        float share = dt * 5.f;  // closes most of a turn in about half a second
        if (share > 1.f) share = 1.f;
        yaw += d * share;
        while (yaw > kPi) yaw -= 2.f * kPi;
        while (yaw < -kPi) yaw += 2.f * kPi;
    }
    was = true;
    for (int i = 0; i < 11; ++i) game[i] = cam[i];
    float *eye = cam, *tgt = cam + 4, *up = cam + 8;
    const float fx = Sin(yaw), fz = Cos(yaw);  // the way the car faces, as York's own heading reads (player+7Ch)
    eye[0] = pos[0] - fx * kRideBack;
    eye[1] = pos[1] + kRideUp;
    eye[2] = pos[2] - fz * kRideBack;
    tgt[0] = pos[0] + fx * 8.f;
    tgt[1] = pos[1] + kRideLook;
    tgt[2] = pos[2] + fz * 8.f;
    up[0] = 0.f, up[1] = 1.f, up[2] = 0.f;
    for (int i = 0; i < 11; ++i) ours[i] = cam[i];
    written = true;
}

void SceneCamera() {
    if (g_jobSwapped || g_cfg.safeMode || g_active || InCutscene()) return;
    if (!g_cfg.sceneCameras && !g_cfg.traceCamera) return;
    const u32 cam = *(volatile u32*)(uintptr_t)kCameraSingletonVa;
    const u32 player = PlayerObjectNow();
    if (cam < 0x10000 || cam >= UserAddressEnd() || !player || !SceneReadable((const void*)(uintptr_t)player, 0x410)) return;
    const u8* p = (const u8*)(uintptr_t)player;
    const u8* map = (const u8*)(uintptr_t)(0x01437A20u + *(const u32*)(p + 0x18) * 0x232Cu);
    if (*(const u32*)(p + 0x18) > 8 || !map[4]) return;
    const int nodes = *(const int*)(map + 8);
    const u8* table = *(const u8* const*)(map + 0x18);
    const u16* kids = *(const u16* const*)(map + 0x1C);
    int count = *(const int*)(p + 0x3DC);
    if (count < 0 || count > 4 || nodes <= 0 || !SceneReadable(table, (u32)nodes * 0x3C)) return;
    static int lastArea = -1;
    int areaNow = -1;
    if (lastArea < 0 && !g_cfg.warehouseTopView) MeasureYawOffset(cam);
    for (int i = 0; i < count; ++i) {
        const int id = *(const int*)(p + 0x3F4 + i * 4);
        if (id < 0) continue;
        const int area = (int)*(const u16*)(map + 0x1182) + id;
        if (area >= nodes) continue;
        const u8* node = table + area * 0x3C;
        const u8* rec = SceneNodeRecord(map, node);
        if (!rec || rec[0] != 1 || rec[1] == 5) continue;
        areaNow = area;
        const bool fresh = area != lastArea;
        float eye[3] = {0.f, 0.f, 0.f}, focus[3] = {*(const float*)(p + 0x58), *(const float*)(p + 0x5C) + 9.0f, *(const float*)(p + 0x60)};
        float fov = 0.f;
        bool haveEye = false, rails = false;
        const u32 index = *(const u32*)(node + 0x30);
        const int n = SceneReadable(kids + index, 2) ? kids[index] : 0;
        if (fresh)
            Log("scene camera: area node %d (record %02X %02X %02X %02X) with %d child nodes; camera mode %u, player state %u", area, rec[0], rec[1],
                rec[2], rec[3], n, *(volatile u32*)(uintptr_t)(cam + 0x154), *(const u32*)(p + 0x654));
        for (int k = 0; k < n && k < 16 && SceneReadable(kids + index + 1 + k, 2); ++k) {
            const int child = kids[index + 1 + k];
            if (child >= nodes) continue;
            const u8* c = table + child * 0x3C;
            const u8* cr = SceneNodeRecord(map, c);
            const int type = SceneNodeType(c);
            const float* at = (const float*)(c + 4);
            if (fresh)
                Log("scene camera:   child %d: node %d kind %u type %d at %d %d %d, record %02X %02X %02X %02X %02X %02X %02X %02X", k, child, c[0] & 0xF,
                    type, (int)at[0], (int)at[1], (int)at[2], cr ? cr[0] : 0, cr ? cr[1] : 0, cr ? cr[2] : 0, cr ? cr[3] : 0, cr ? cr[4] : 0,
                    cr ? cr[5] : 0, cr ? cr[6] : 0, cr ? cr[7] : 0);
            if (!cr) continue;
            if (type == 4 && cr[0] == 1) {  // the eye, and the field of view in whole degrees
                for (int j = 0; j < 3; ++j) eye[j] = at[j];
                fov = (float)(signed char)cr[1] * 0.0174533f;
                haveEye = true;
            } else if (type == 4 && cr[0] == 2) {  // the focus, in place of "the player's chest"
                for (int j = 0; j < 3; ++j) focus[j] = at[j];
            } else if (type == 2) {
                rails = true;
            }
        }
        if (fresh)
            Log("scene camera:   %s", haveEye ? (g_cfg.sceneCameras ? "the camera goes to the area's eye point" : "an eye point is there (SceneCameras is off)")
                                              : rails ? "the area uses rails, which the mod does not follow yet" : "no eye point among the child nodes");
        const u32 mode = *(volatile u32*)(uintptr_t)(cam + 0x154);
        const float dx = focus[0] - eye[0], dy = focus[1] - eye[1], dz = focus[2] - eye[2];
        if (!g_cfg.sceneCameras || !haveEye || mode == 2 || dx * dx + dy * dy + dz * dz < 1.f) break;  // aiming keeps the game's camera
        if (fov < 0.087f || fov > 2.f) fov = 0.43633f;  // none given: 25 degrees, as on the Xbox
        float* renderEye = (float*)(uintptr_t)(kRenderCameraVa + 0x04);
        float* renderTarget = (float*)(uintptr_t)(kRenderCameraVa + 0x14);
        float* up = (float*)(uintptr_t)(kRenderCameraVa + 0x24);
        volatile float* renderFov = (volatile float*)(uintptr_t)(kRenderCameraVa + 0x54);
        g_jobSaved[0] = *renderFov;
        for (int j = 0; j < 3; ++j) g_jobSaved[1 + j] = up[j];
        for (int j = 0; j < 3; ++j) renderEye[j] = eye[j], renderTarget[j] = focus[j];
        up[0] = 0.f, up[1] = 1.f, up[2] = 0.f;
        *renderFov = fov;
        g_jobWritten = fov;
        g_jobSwapped = true;
        {   // walking follows CCamera's yaw, not the picture (see the storeroom above): turn it to the fixed view
            float yaw = Atan2(dx, dz) + g_jobYawOffset;
            while (yaw > kPi) yaw -= 2.f * kPi;
            while (yaw < -kPi) yaw += 2.f * kPi;
            if (fresh) Log("scene camera:   walking turned with the view: yaw %d degrees (the game's %d)", (int)(yaw * 180.f / kPi),
                           (int)(*(volatile float*)(uintptr_t)(cam + 0x70) * 180.f / kPi));
            *(volatile float*)(uintptr_t)(cam + 0x70) = yaw;
        }
        break;
    }
    if (areaNow != lastArea) {
        if (areaNow < 0) Log("scene camera: left the area");
        lastArea = areaNow;
    }
}

// Runs once per frame in the game thread, in front of the camera matrix build.
void __attribute__((cdecl)) CameraWorker() {
    {   // the near plane of the main camera (a float in its context) as the game set it, logged once (NearPlane raises it in play)
        static bool logged = false;
        if (!logged) {
            logged = true;
            float n = *(volatile float*)(uintptr_t)(kRenderCameraVa + 0x64);
            Log("camera: near plane %d.%03d, far plane 200000", (int)n, (int)((n - (float)(int)n) * 1000.f));
        }
    }
    bool menuOpen = ui::IsOpen();
    const bool padLeave = g_padLeave;
    g_padLeave = false;
    {   // Esc while flying leaves the photo mode (F10 only hides its panel)
        static bool was = false;
        const bool esc = Down(VK_ESCAPE);
        if (esc && !was && !menuOpen && !ui::EscapeSwallowed() && g_cfg.photoActive) {
            ui::SwallowEscapeKey();
            PhotoModeLeave();
        }
        was = esc;
    }
    if (g_cfg.freeCam && g_cfg.freeCamHudKey && Pressed(1, g_cfg.freeCamHudKey) && !menuOpen) g_cfg.photoHud = !g_cfg.photoHud;
    if (g_cfg.freeCam && g_cfg.freeCamKey && Pressed(0, g_cfg.freeCamKey) && !menuOpen) g_cfg.photoActive = !g_cfg.photoActive;
    const bool f6 = Pressed(2, 0x75 /*F6*/);
    if ((f6 || padLeave) && !menuOpen) {  // the whole photo mode: camera, frozen time, panel
        bool enter = !(g_cfg.photoActive || g_cfg.photoFreeze);
        g_cfg.photoActive = enter;
        g_cfg.photoFreeze = enter;
        if (!enter) {  // leaving: the interface, the filter, the tilt and the pose go back to normal
            g_cfg.photoHud = 0;
            ui::PhotoLookReset();
            g_cfg.photoRoll = 0;
            g_cfg.photoFovOn = 0;
            g_cfg.photoCostume = 0;
        }
        if (enter) ui::OpenPhotoPage();
        Log("photo mode: %s", enter ? "on" : "off");
    }
    {   // However the photo mode ends (F6, the camera key, the rows of the menu): once neither the camera flies nor the time
        // stands, York gets the game's own motion and face back. The suit stays: it is a thing he wears, not a pose.
        static bool wasPhoto = false;
        const bool photo = g_cfg.photoActive || g_cfg.photoFreeze;
        if (wasPhoto && !photo) {
            if (g_cfg.photoAnim) RequestPose(1);  // state 0: calm
            g_cfg.photoAnim = 0;
            g_cfg.photoBodyNo = g_cfg.photoFaceOn = g_cfg.photoNoBlink = g_cfg.photoPlay = 0;
            g_cfg.photoMoveX = g_cfg.photoMoveY = g_cfg.photoMoveZ = g_cfg.photoTurn = 0;  // FlyFrame puts him back and lands him  // PhotoAnimTick puts York's own motion back
            Log("photo mode: over, York's own motion and face again");
        }
        wasPhoto = photo;
    }
    SetHud(g_cfg.photoHud != 0 || ui::ScreenshotHidesHud());
    if ((g_cfg.photoActive != 0) != g_active) {
        g_active = g_cfg.photoActive != 0;
        g_init = false;
        if (!g_active) {  // the camera went back to the game: the look of the picture goes back too
            // and the time runs again. Frozen time without the camera looked like a stuck York: his motion played on while
            // the physics that moves him stood still (F6 freezes both, F5 or the menu switched only the camera off).
            if (g_cfg.photoFreeze) {
                g_cfg.photoFreeze = 0;
                Log("photo mode: the camera went off, the frozen time runs again");
            }
            ui::PhotoLookReset();
            g_cfg.photoRoll = 0;
            g_cfg.photoFovOn = 0;
        }
        Log("freecam: %s", g_active ? "on" : "off");
    }
    HideFigures();
    FlyFrame(menuOpen);
    JobCameraRestore();
    GameFovBeforeBuild();
    GameNearBeforeBuild();
    JobCamera();
    SceneCamera();
    RideCamera();
    if (!g_active) return;

    float* eye = (float*)(uintptr_t)(kRenderCameraVa + 0x04);
    float* tgt = (float*)(uintptr_t)(kRenderCameraVa + 0x14);
    float* up = (float*)(uintptr_t)(kRenderCameraVa + 0x24);
    float* fov = (float*)(uintptr_t)(kRenderCameraVa + 0x54);

    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    float dt = g_last.QuadPart ? (float)((double)(now.QuadPart - g_last.QuadPart) / (double)freq.QuadPart) : 0.f;
    g_last = now;
    if (dt > 0.1f) dt = 0.1f;
    if (dt < 0.f) dt = 0.f;

    if (!g_init) {  // start from where the game's camera is
        float f[3] = {tgt[0] - eye[0], tgt[1] - eye[1], tgt[2] - eye[2]};
        float len = Sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
        if (len < 1e-4f) {
            f[0] = 0.f; f[1] = 0.f; f[2] = 1.f; len = 1.f;
        }
        for (int i = 0; i < 3; ++i) { f[i] /= len; g_pos[i] = eye[i]; }
        g_yaw = Atan2(f[0], f[2]);
        g_pitch = Asin(f[1]);
        g_init = true;
    }

    POINT centre;
    bool focused = CenterOfWindow(&centre) && !ui::IsOpen();
    if (!focused) g_padHeldCam = 0xFFFFFFFFu;  // the B that closed the menu must not leave the photo mode
    if (focused) {
        POINT cur;
        if (GetCursorPos(&cur)) {
            // the game's world is right-handed as seen on the screen: a larger yaw turns the view to the LEFT, so the mouse to the
            // right must lower it (it was the other way round: the mouse turned the camera the wrong way)
            g_yaw -= (float)(cur.x - centre.x) * 0.003f;
            g_pitch -= (float)(cur.y - centre.y) * 0.003f;
        }
        SetCursorPos(centre.x, centre.y);
        const float lim = 89.f * kPi / 180.f;
        if (g_pitch > lim) g_pitch = lim;
        if (g_pitch < -lim) g_pitch = -lim;
        if (g_yaw > kPi) g_yaw -= 2.f * kPi;
        if (g_yaw < -kPi) g_yaw += 2.f * kPi;

        float speed = (float)g_cfg.freeCamSpeed;
        if (Down(VK_SHIFT)) speed *= 3.f;
        if (Down(VK_CONTROL)) speed *= 0.25f;
        float f[3] = {Cos(g_pitch) * Sin(g_yaw), Sin(g_pitch), Cos(g_pitch) * Cos(g_yaw)};
        float r[3] = {-Cos(g_yaw), 0.f, Sin(g_yaw)};  // screen right (right-handed world: the opposite of cross(up, forward))
        float move[3] = {0.f, 0.f, 0.f};
        float fw = (Down('W') ? 1.f : 0.f) - (Down('S') ? 1.f : 0.f);
        float st = (Down('D') ? 1.f : 0.f) - (Down('A') ? 1.f : 0.f);
        float ud = ((Down(VK_SPACE) || Down('E')) ? 1.f : 0.f) - ((Down('C') || Down('Q')) ? 1.f : 0.f);
        for (int i = 0; i < 3; ++i) move[i] = f[i] * fw + r[i] * st;
        move[1] += ud;
        for (int i = 0; i < 3; ++i) g_pos[i] += move[i] * speed * dt;

        // The same on a gamepad: the left stick flies, the right one looks, the triggers go down and up, the shoulders change
        // the speed; A takes the picture, Y shows or hides the interface, B leaves.
        ui::CameraPadState pad = {};
        if (ui::CameraPad(&pad)) {
            g_yaw -= pad.rx * 2.4f * dt;
            g_pitch += pad.ry * 1.8f * dt;
            if (g_pitch > lim) g_pitch = lim;
            if (g_pitch < -lim) g_pitch = -lim;
            float ps = (float)g_cfg.freeCamSpeed;
            if (pad.buttons & kXbRB) ps *= 3.f;
            if (pad.buttons & kXbLB) ps *= 0.25f;
            for (int i = 0; i < 3; ++i) g_pos[i] += (f[i] * pad.ly + r[i] * pad.lx) * ps * dt;
            g_pos[1] += (pad.rt - pad.lt) * ps * dt;
            const unsigned pressed = pad.buttons & ~g_padHeldCam;
            if (pressed & kXbA) ui::RequestScreenshot();
            if (pressed & kXbY) g_cfg.photoHud = !g_cfg.photoHud;
            if (pressed & kXbB) {
                if (g_cfg.photoFreeze) g_padLeave = true;  // the whole photo mode, as F6
                else g_cfg.photoActive = 0;                // only the camera was flying
            }
            g_padHeldCam = pad.buttons;
        } else {
            g_padHeldCam = 0xFFFFFFFFu;
        }
    }

    float f[3] = {Cos(g_pitch) * Sin(g_yaw), Sin(g_pitch), Cos(g_pitch) * Cos(g_yaw)};
    for (int i = 0; i < 3; ++i) {
        eye[i] = g_pos[i];
        tgt[i] = g_pos[i] + f[i];
    }
    {   // up vector: the pitch derivative of the view direction, turned around the view direction by the roll
        float un[3] = {-Sin(g_pitch) * Sin(g_yaw), Cos(g_pitch), -Sin(g_pitch) * Cos(g_yaw)};
        float rt[3] = {Cos(g_yaw), 0.f, -Sin(g_yaw)};
        float ra = (float)g_cfg.photoRoll * kPi / 180.f;
        float c = Cos(ra), sn = Sin(ra);
        for (int i = 0; i < 3; ++i) up[i] = un[i] * c + rt[i] * sn;
    }
    if (g_cfg.photoFovOn && g_cfg.freeCamFov >= 30) *fov = (float)g_cfg.freeCamFov * kPi / 180.f;
}

// ---- Fly (cheat): York is held where the player steers him; the game's own movement and falling do not apply meanwhile.
// The position (+58h..+60h) is written twice a frame: here, after the game's update and before the camera and the draw, and at
// the start of the player update (FlyHold), so the update starts from it too. The previous-frame position (+3B0h) is kept equal,
// so the frame's movement the game derives from the two is zero.
bool g_flyOn = false;
volatile u8 g_flyBridge = 0;  // read by the physics bridge: York flies (1) or lands this frame (2)
float g_fly[3];
float g_flyYaw = 0.f;  // York's heading while flying (+7Ch, also the target +6Ch): the game's camera follows it
LARGE_INTEGER g_flyLast = {};

// Photo mode: York placed by hand. The rows of the photo page give an offset from where he stood (right, up, forward along
// his own heading at that moment) and a turn; he is held there by the fly cheat's own means (position, physics shapes, no
// ground or fall), and put back and landed by the game's teleport sync when the offsets are zero again or the photo mode ends.
bool g_placing = false;
float g_placeBase[3], g_placeYaw = 0.f;
bool PlaceWanted() { return g_cfg.photoMoveX || g_cfg.photoMoveY || g_cfg.photoMoveZ || g_cfg.photoTurn; }

bool FlyAllowed(u8* p) {
    const u32 state = *(volatile u32*)(p + 0x654);
    return state != 0x87 && state != 0x88 && !InCutscene();  // not behind the wheel, not in a scene
}

void FlyPut(u8* p) {
    for (int i = 0; i < 3; ++i) {
        *(volatile float*)(p + 0x58 + 4 * i) = g_fly[i];
        *(volatile float*)(p + 0x3B0 + 4 * i) = g_fly[i];
    }
}

void FlyFrame(bool menuOpen) {
    if (g_cfg.flyKey && Pressed(3, g_cfg.flyKey) && !menuOpen) {
        g_cfg.cheatFly = !g_cfg.cheatFly;
        ShowNotice(g_cfg.cheatFly ? L"Політ: увімкнено" : L"Політ: вимкнено", g_cfg.cheatFly ? L"Fly: on" : L"Fly: off",
                   g_cfg.cheatFly ? L"WASD, мишка або Q/E поворот, Space вгору, Ctrl вниз, Shift швидше. Вимикайте біля землі."
                                  : L"Йорк упаде звідти, де він зараз.",
                   g_cfg.cheatFly ? L"WASD, the mouse or Q/E turn, Space up, Ctrl down, Shift faster. Turn it off near the ground."
                                  : L"York falls from where he is now.", 3);
    }
    u8* p = (u8*)(uintptr_t)PlayerObjectNow();
    const bool place = !g_cfg.cheatFly && PlaceWanted();
    if (g_placing && !place && g_flyOn && p) {  // the offsets are zero again (or the fly cheat takes over): back where he stood
        for (int i = 0; i < 3; ++i) g_fly[i] = g_placeBase[i];
        g_flyYaw = g_placeYaw;
        *(volatile float*)(p + 0x7C) = g_flyYaw;
        *(volatile float*)(p + 0x6C) = g_flyYaw;
        FlyPut(p);
        Log("photo place: York back where he stood");
    }
    if (!place) g_placing = false;
    if ((!g_cfg.cheatFly && !place) || !p || !FlyAllowed(p)) {
        if (g_flyOn) {
            Log("cheat: fly %s", (g_cfg.cheatFly || place) ? "paused (car or scene)" : "off");
            g_flyBridge = (p && FlyAllowed(p)) ? 2 : 0;  // land through the game's own teleport sync on the next physics call
        }
        g_flyOn = false;
        return;
    }
    LARGE_INTEGER now, freq;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&freq);
    if (!g_flyOn) {
        for (int i = 0; i < 3; ++i) g_fly[i] = *(volatile float*)(p + 0x58 + 4 * i);
        g_flyOn = true;
        g_flyBridge = 1;
        g_flyLast = now;
        g_flyYaw = *(volatile float*)(p + 0x7C);
        POINT c;
        if (CenterOfWindow(&c)) SetCursorPos(c.x, c.y);
        Log("cheat: fly on at %d %d %d", (int)g_fly[0], (int)g_fly[1], (int)g_fly[2]);
    }
    if (place) {
        if (!g_placing) {
            g_placing = true;
            for (int i = 0; i < 3; ++i) g_placeBase[i] = g_fly[i];
            g_placeYaw = g_flyYaw;
            Log("photo place: York held from %d %d %d, heading %d (thousandths of a radian)", (int)g_fly[0], (int)g_fly[1], (int)g_fly[2],
                (int)(g_flyYaw * 1000.f));
        }
        // forward = where he faced when the placing began (sin, cos of the heading), right = a quarter turn from it
        const float s = Sin(g_placeYaw), c = Cos(g_placeYaw);
        const float right = (float)g_cfg.photoMoveX * 0.1f, fwd = (float)g_cfg.photoMoveZ * 0.1f;
        g_fly[0] = g_placeBase[0] + s * fwd + c * right;
        g_fly[2] = g_placeBase[2] + c * fwd - s * right;
        g_fly[1] = g_placeBase[1] + (float)g_cfg.photoMoveY * 0.1f;
        g_flyYaw = g_placeYaw + (float)g_cfg.photoTurn * (kPi / 180.f);
        *(volatile float*)(p + 0x7C) = g_flyYaw;
        *(volatile float*)(p + 0x6C) = g_flyYaw;
        g_flyLast = now;
        FlyPut(p);
        return;
    }
    float dt = (float)((double)(now.QuadPart - g_flyLast.QuadPart) / (double)freq.QuadPart);
    g_flyLast = now;
    if (dt > 0.1f) dt = 0.1f;
    if (dt < 0.f) dt = 0.f;
    if (!menuOpen && !g_active) {  // with the free camera on, WASD flies the camera, York stays
        // turning: the game sees no input while flying (FreeCamBlocksInput), so the mouse and Q/E turn York here, and the
        // game's camera follows his heading as it always does
        POINT centre, cur;
        if (CenterOfWindow(&centre) && GetCursorPos(&cur)) {
            g_flyYaw -= (float)(cur.x - centre.x) * 0.003f;
            SetCursorPos(centre.x, centre.y);
        }
        g_flyYaw += ((Down('Q') ? 1.f : 0.f) - (Down('E') ? 1.f : 0.f)) * 2.0f * dt;
        if (g_flyYaw > kPi) g_flyYaw -= 2.f * kPi;
        if (g_flyYaw < -kPi) g_flyYaw += 2.f * kPi;
        *(volatile float*)(p + 0x7C) = g_flyYaw;
        *(volatile float*)(p + 0x6C) = g_flyYaw;
        volatile float* eye = (volatile float*)(uintptr_t)(kRenderCameraVa + 0x04);
        volatile float* tgt = (volatile float*)(uintptr_t)(kRenderCameraVa + 0x14);
        float fx = tgt[0] - eye[0], fz = tgt[2] - eye[2];
        float len = Sqrt(fx * fx + fz * fz);
        if (len > 1e-4f) { fx /= len; fz /= len; } else { fx = 0.f; fz = 1.f; }
        const float rx = -fz, rz = fx;  // screen right, as for the free camera
        float fw = (Down('W') ? 1.f : 0.f) - (Down('S') ? 1.f : 0.f);
        float st = (Down('D') ? 1.f : 0.f) - (Down('A') ? 1.f : 0.f);
        float ud = (Down(VK_SPACE) ? 1.f : 0.f) - ((Down(VK_CONTROL) || Down('C')) ? 1.f : 0.f);
        float speed = (float)g_cfg.flySpeed * (Down(VK_SHIFT) ? 4.f : 1.f);
        g_fly[0] += (fx * fw + rx * st) * speed * dt;
        g_fly[2] += (fz * fw + rz * st) * speed * dt;
        g_fly[1] += ud * speed * dt;
    }
    FlyPut(p);
}

}  // namespace

typedef void(__attribute__((thiscall)) * ShapesToFn)(void* player, float lift);
typedef void(__attribute__((thiscall)) * LandFn)(void* player);

// In place of the player's physics (kSitePlayerPhysicsCall) while the bridge byte is set: flying, York and his two physics shapes
// are put where the cheat holds him and the game's ground, fall and collisions are skipped; landing, the game's own teleport sync
// sweeps the shape down onto the ground once.
void __attribute__((cdecl)) FlyPhysicsWorker(void* player) {
    u8* p = (u8*)player;
    if (g_flyBridge == 2) {
        g_flyBridge = 0;
        if (p) {
            ((LandFn)(uintptr_t)kPlayerLandFn)(player);
            Log("cheat: fly landed at %d %d %d", (int)*(volatile float*)(p + 0x58), (int)*(volatile float*)(p + 0x5C), (int)*(volatile float*)(p + 0x60));
        }
        return;
    }
    if (!p || !g_flyOn) { g_flyBridge = 0; return; }
    FlyPut(p);
    ((ShapesToFn)(uintptr_t)kPlayerShapesToFn)(player, 0.f);
}

// The player's physics on the ground. It takes York's step of this update as his place against the one of the update before (+3B0h)
// and lets the walls decide how much of it holds; the other players are asked first, so that a wall still has the last word.
void __attribute__((thiscall)) GroundPhysics(void* player) {
    static net::BodyStop stop;
    static DWORD before = 0;
    static int said = 0;
    u8* p = (u8*)player;
    float body[8][3];
    const int count = p && !(*(volatile u32*)(p + 0xDC) & 4u) ? NetBodies(body, 8) : 0;  // (not while he sits in a car)
    const DWORD now = GetTickCount();
    static net::StepAside aside;
    float other[3], add[2];
    if (count && NetGivesWay(other)) {
        const float yaw = *(volatile float*)(p + 0x7C), me[3] = {*(volatile float*)(p + 0x58), *(volatile float*)(p + 0x5C), *(volatile float*)(p + 0x60)};
        if (aside.Step(me, other, Sin(yaw), Cos(yaw), now, now - before, add)) {
            *(volatile float*)(p + 0x58) = me[0] + add[0];
            *(volatile float*)(p + 0x60) = me[2] + add[1];
        }
    } else aside.on = false;
    if (count && !aside.on) {
        float from[3], to[3];
        for (int i = 0; i < 3; ++i) {
            from[i] = *(volatile float*)(p + 0x3B0 + 4 * i);
            to[i] = *(volatile float*)(p + 0x58 + 4 * i);
        }
        const bool wasThrough = stop.through;
        if (stop.Step(from, to, body, count, now - before)) {
            *(volatile float*)(p + 0x58) = to[0];
            *(volatile float*)(p + 0x60) = to[2];
            if (!said++) Log("multiplayer: York stops at another player's figure (NetBodies=1)");
        }
        if (stop.through && !wasThrough && said < 20) {
            ++said;
            Log("multiplayer: York pressed against another player for a while and goes through");
        }
    } else {
        stop.pressed = 0;
        stop.through = false;
    }
    before = now;
    ((LandFn)(uintptr_t)kPlayerPhysicsFn)(player);
}

// At the start of the player update (CheatsTick): the update begins from the held position.
void FlyHold(void* player) {
    if (g_flyOn && player && FlyAllowed((u8*)player)) FlyPut((u8*)player);
}

// Photo mode: York or the others not drawn. Bit 1000h of the object's word at +30h is the game's own "not drawn" (tested
// by its scene passes, 006D57B0 and 006DA560). Only bits set here are cleared again: one the game set itself stays.
void HideFigures() {
    static u32 hidden[130];
    static int count = 0;
    const bool photo = g_cfg.photoActive || g_cfg.photoFreeze;
    const bool york = photo && g_cfg.photoHideYork, others = photo && g_cfg.photoHideOthers;
    if (!photo) g_cfg.photoHideYork = g_cfg.photoHideOthers = 0;
    u32 now[130];
    int n = 0;
    const u32 player = PlayerObjectNow();
    if (player) now[n++] = player;
    const int firstOther = n;
    n += CharacterObjects(now + n, 128);
    for (int i = count - 1; i >= 0; --i) {  // shown again: no longer wanted hidden, or gone from the world
        bool live = false, want = false;
        for (int k = 0; k < n; ++k)
            if (now[k] == hidden[i]) live = true, want = k < firstOther ? york : others;
        if (live && want) continue;
        if (live) *(volatile u32*)(uintptr_t)(hidden[i] + 0x30) &= ~0x1000u;
        hidden[i] = hidden[--count];
    }
    for (int k = 0; k < n && count < 130; ++k) {
        if (!(k < firstOther ? york : others)) continue;
        volatile u32* flags = (volatile u32*)(uintptr_t)(now[k] + 0x30);
        if (*flags & 0x1000u) continue;  // ours already, or the game's own
        *flags |= 0x1000u;
        hidden[count++] = now[k];
    }
}

void PhotoModeLeave() {
    if (!g_cfg.photoActive && !g_cfg.photoFreeze) return;
    g_cfg.photoActive = 0;
    g_cfg.photoFreeze = 0;
    g_cfg.photoHud = 0;
    ui::PhotoLookReset();
    g_cfg.photoRoll = 0;
    g_cfg.photoFovOn = 0;
    g_cfg.photoCostume = 0;
    Log("photo mode: off");
}

bool FreeCamBlocksInput() { return (g_active && g_cfg.freeCamFreeze) || g_flyOn; }  // flying: York must not walk or turn by the game's input

void GameFovAfterFrame() {
    if (g_nearSwapped) {
        volatile float* nearPlane = (volatile float*)(uintptr_t)(kRenderCameraVa + 0x64);
        if (*nearPlane == g_nearWritten) *nearPlane = g_nearGame;
        g_nearSwapped = false;
    }
    if (!g_fovSwapped) return;
    volatile float* fov = (volatile float*)(uintptr_t)(kRenderCameraVa + 0x54);
    if (*fov == g_fovWritten) *fov = g_fovGame;  // the game's next camera update eases from its own angle
    g_fovSwapped = false;
}

bool InstallFreeCam() {
    const SiteDef& s = kSiteCameraCall;
    if (!BytesMatch(s.va, s.bytes, s.len)) {
        Log("freecam: the camera call at %08X differs from DP.exe 1.01b, skipped", s.va);
        return false;
    }
    u8* stub = AllocStub(32);
    if (!stub) return false;
    BuildCameraBridge(stub, (u32)(uintptr_t)stub, (u32)(uintptr_t)CameraWorker, kCameraBuildFn);
    if (!PatchCall(s.va, s.bytes, s.len, stub)) {
        Log("freecam: could not patch the camera call");
        return false;
    }
    g_installed = true;
    {   // the fly cheat's physics bridge
        const SiteDef& f = kSitePlayerPhysicsCall;
        u8* bridge = BytesMatch(f.va, f.bytes, f.len) ? AllocStub(32) : nullptr;
        if (bridge) {
            BuildFlyPhysicsBridge(bridge, (u32)(uintptr_t)bridge, (u32)(uintptr_t)&g_flyBridge, (u32)(uintptr_t)FlyPhysicsWorker, (u32)(uintptr_t)GroundPhysics);
            if (!PatchCall(f.va, f.bytes, f.len, bridge)) Log("freecam: the player physics call could not be patched (the fly cheat is rough, the players walk through each other)");
        } else {
            Log("freecam: the player physics call at %08X differs from DP.exe 1.01b (the fly cheat is rough)", f.va);
        }
    }
    if (g_cfg.flyKey && (g_cfg.flyKey == g_cfg.freeCamKey || g_cfg.flyKey == g_cfg.freeCamHudKey || g_cfg.flyKey == 0x75))
        Log("freecam: FlyKey %d is also a free camera / photo mode key: the fly cheat will not move York while the camera is free", g_cfg.flyKey);
    Log("freecam: ready (key %d switches the camera, key %d the HUD, speed %d)", g_cfg.freeCamKey, g_cfg.freeCamHudKey,
        g_cfg.freeCamSpeed);
    return true;
}

bool YorkSpot(float* pos, float* yaw) {
    const u8* p = (const u8*)(uintptr_t)PlayerObjectNow();
    if (!p) return false;
    for (int k = 0; k < 3; ++k) pos[k] = *(volatile const float*)(p + 0x58 + 4 * k);
    *yaw = g_placing ? g_placeYaw : *(volatile const float*)(p + 0x7C);
    return true;
}

}  // namespace ufx
