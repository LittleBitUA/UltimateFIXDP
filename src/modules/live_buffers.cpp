// 3D resolution, blur stores, shadow maps and shadow depth changed while the game runs.
//
// The game can make a drawing buffer again in its place: FUN_006B5AD0, called once more on the same target object, lets the old
// texture go, takes it off the list the game restores after a lost device, makes the new one, lists it and stores the new size
// in the object. Everything that draws asks the object for its texture and size each time, so between two frames nothing of the
// old buffer is remembered. The place for it is the game's own: right after a frame its main loop calls FUN_004011B0, which on
// the consoles changed the size of the scene there (the PC game never sets the flag). The mod does the same from that call, for
// the buffers whose size differs from what the settings ask for (table in livebuf.h).
//
// Three gaussian tables are kept by the game until their strength changes and do not know of a new size: they are made invalid.
// When a buffer cannot be made (video memory), everything goes back to the sizes that worked, and so do the settings.
#include "../base.h"
#include "../livebuf.h"
#include "../sites.h"
#include "../ui/d3d9.h"

namespace ufx {

extern bool g_postBuffersScaled;       // render_scale.cpp
extern bool g_dpfixPresent;            // main.cpp: the buffers are DPfix's business
int RenderScalePercent(int baseW);     // render_scale.cpp
void TickLiveOptions();                // live_options.cpp
void InitLiveOptions();
bool D3dLayerFull();                   // d3d/trace.cpp: the hooks of the shadow constant and the shadow depth are on the device

namespace {

using namespace livebuf;

struct Target {  // the game's 20h-byte object of a drawing buffer
    u32 vtable, magic, usage;
    u16 w, h;
    void* surface;
    void* texture;
    void *cube, *volume;
};
constexpr u32 kMadeMagic = 0xA00D;

typedef void(__attribute__((thiscall)) * MakeFn)(Target*, int, int, int, int, int, int, int);
typedef HRESULT(WINAPI* TestFn)(void*);
typedef HRESULT(WINAPI* LevelFn)(void*, UINT, void**);
typedef HRESULT(WINAPI* FillFn)(void*, void*, const RECT*, u32);
typedef ULONG(WINAPI* DropFn)(void*);

struct Chosen {  // the settings the buffers are made from
    int render, stores, shadow, precision, blurLook;
};

bool g_allowed = false, g_checked = false, g_buffersLive = false;
Chosen g_runs;       // what the buffers are made for now
Settle g_settle;
DWORD g_holdUntil = 0;  // after a failure: no new try at once

Chosen Asked() { return {g_cfg.renderScale, g_cfg.scalePostBuffers ? 1 : 0, g_cfg.shadowScale, g_cfg.shadowPrecision ? 1 : 0, g_cfg.keepBlurLook ? 1 : 0}; }
bool Equal(const Chosen& a, const Chosen& b) {
    return a.render == b.render && a.stores == b.stores && a.shadow == b.shadow && a.precision == b.precision && a.blurLook == b.blurLook;
}
u32 Key(const Chosen& c) { return (u32)c.render | (u32)c.shadow << 10 | (u32)c.stores << 20 | (u32)c.precision << 21 | (u32)c.blurLook << 22; }

Wanted WantedNow() {
    const int w = g_outputW ? g_outputW : 1280, h = g_outputH ? g_outputH : 720;
    const int percent = RenderScalePercent(w);
    return {w * percent / 100, h * percent / 100, w, h, g_cfg.shadowScale < 100 ? 100 : g_cfg.shadowScale, g_cfg.scalePostBuffers != 0};
}

Target* ObjectOf(const Role& r) {
    u8* scene = *(u8* volatile*)(uintptr_t)kSceneObjectVa;
    u8* post = *(u8* volatile*)(uintptr_t)kPostObjectVa;
    if (!scene || !post) return nullptr;
    if (r.where == kInScene) return (Target*)(scene + r.offset);
    if (r.where == kInPost) return (Target*)(post + r.offset);
    return *(Target* volatile*)(post + r.offset);
}

void* Device() { return *(void* volatile*)(uintptr_t)kDeviceVa; }
bool DeviceReady(void* dev) { return SUCCEEDED(d3d::Method<TestFn>(dev, 3)(dev)); }

// A new render target holds whatever the memory held: black instead, for the one frame that might show it.
void Blacken(void* dev, void* texture) {
    void* surface = nullptr;
    if (FAILED(d3d::Method<LevelFn>(texture, 18)(texture, 0, &surface)) || !surface) return;
    d3d::Method<FillFn>(dev, 35)(dev, surface, nullptr, 0xFF000000);
    d3d::Method<DropFn>(surface, d3d::kRelease)(surface);
}

// The game takes a buffer off its list by the texture, so one that could not be made (no texture) would stay there and be
// listed a second time by the next try, and a Reset would make both. A stand-in for the texture names it to the game's own code.
void Unlist(Target* t) {
    if (t->texture || t->magic != kMadeMagic) return;
    t->texture = t;
    ((void(__cdecl*)(void*))(uintptr_t)kTargetUnlistFn)(t);
    t->texture = nullptr;
    t->magic = 0;
}

bool Make(void* dev, Target* t, const Role& r, const Size& s) {
    Unlist(t);
    ((MakeFn)(uintptr_t)kTargetMakeFn)(t, s.w, s.h, 1, r.usage, r.format, 0, 0);
    if (!t->texture) return false;
    if (r.usage == 1) Blacken(dev, t->texture);
    return true;
}

// The game's gaussian tables: the first is made once behind a flag, the other two again when their strength differs from the
// kept one, so the kept one becomes a strength no caller passes.
void ForgetBlurTables() {
    *(volatile u32*)(uintptr_t)kGaussDoneVa = 0;
    *(volatile u32*)(uintptr_t)kGaussSigma1Va = 0xC640E400u;  // -12345.0f
    *(volatile u32*)(uintptr_t)kGaussSigma2Va = 0xC640E400u;
}

// Are the buffers of this run the ones of the table? Only then the mod touches them.
bool CheckOnce() {
    const Wanted k = WantedNow();
    for (int i = 0; i < kRoles; ++i) {
        const Target* t = ObjectOf(kRole[i]);
        if (t && t->magic == kMadeMagic && t->usage == kRole[i].usage && t->texture && Fits(kRole[i], {t->w, t->h}, k)) continue;
        Log("live buffers: buffer %d (%d:%X) is not what the table says (%dx%d, expected %dx%d): resolution and shadows change after a restart",
            i, kRole[i].where, kRole[i].offset, t ? t->w : 0, t ? t->h : 0, SizeOf(kRole[i], k).w, SizeOf(kRole[i], k).h);
        return false;
    }
    Log("live buffers: %d buffers known, the scene is %dx%d: resolution and shadows change at once", kRoles, k.sceneW, k.sceneH);
    return true;
}

void SaveInt(const wchar_t* key, int v) {
    wchar_t text[16];
    wsprintfW(text, L"%d", v);
    WritePrivateProfileStringW(L"Graphics", key, text, g_paths.iniFile);
}

// The values other modules read, from the settings in force.
void Publish(const Wanted& k) {
    g_sceneWidth = k.sceneW;
    g_postBuffersScaled = k.bigStores;
    g_shadowMapSize = 1024u * (u32)k.shadowPercent / 100;
    g_runs = Asked();
    ForgetBlurTables();
}

void Rebuild(void* dev) {
    const DWORD start = GetTickCount();
    const Wanted k = WantedNow();
    const bool format = g_runs.precision != (g_cfg.shadowPrecision ? 1 : 0);
    Size old[kRoles];
    bool touched[kRoles];
    int made = 0, failed = -1;
    for (int i = 0; i < kRoles; ++i) {
        const Target* t = ObjectOf(kRole[i]);
        old[i] = {t->w, t->h};
        touched[i] = false;
    }
    for (int i = 0; i < kRoles; ++i) {
        const Size s = SizeOf(kRole[i], k);
        if (Same(s, old[i]) && !(format && IsShadowDepth(kRole[i]))) continue;
        touched[i] = true;
        if (!Make(dev, ObjectOf(kRole[i]), kRole[i], s)) {
            failed = i;
            break;
        }
        ++made;
    }
    // A device lost in this very moment refuses every buffer: the game makes them all from its list after the Reset, already
    // in the new sizes, and draws nothing until then.
    if (failed >= 0 && !DeviceReady(dev)) {
        for (int i = failed + 1; i < kRoles; ++i) {
            const Size s = SizeOf(kRole[i], k);
            if (!Same(s, old[i]) || (format && IsShadowDepth(kRole[i]))) Make(dev, ObjectOf(kRole[i]), kRole[i], s);
        }
        Log("live buffers: the device was lost meanwhile, the game makes the new sizes after its Reset");
        failed = -1;
    }
    if (failed < 0) {
        Publish(k);
        Log("live buffers: %d buffers made again in %u ms: scene %dx%d, shadow maps %u, blur stores %s, shadow depth %s", made, GetTickCount() - start,
            k.sceneW, k.sceneH, g_shadowMapSize, k.bigStores ? "with the scene" : "as in the game", g_cfg.shadowPrecision ? "32-bit" : "16-bit");
        return;
    }
    const Size s = SizeOf(kRole[failed], k);
    // The settings first: the shadow depth takes its format from them.
    g_cfg.renderScale = g_runs.render;
    g_cfg.scalePostBuffers = g_runs.stores;
    g_cfg.shadowScale = g_runs.shadow;
    g_cfg.shadowPrecision = g_runs.precision;
    // Everything new goes first, so that there is room for the old sizes; the smallest size there is stands in meanwhile.
    for (int i = 0; i < kRoles; ++i)
        if (touched[i]) Make(dev, ObjectOf(kRole[i]), kRole[i], {16, 16});
    int lost = 0;
    for (int i = 0; i < kRoles; ++i)
        if (touched[i] && !Make(dev, ObjectOf(kRole[i]), kRole[i], old[i])) ++lost;
    Publish(WantedNow());
    SaveInt(L"RenderScale", g_runs.render);
    SaveInt(L"ScalePostBuffers", g_runs.stores);
    SaveInt(L"ShadowScale", g_runs.shadow);
    SaveInt(L"ShadowPrecision", g_runs.precision);
    g_holdUntil = StampNow() + 1000;
    Log("live buffers: a buffer of %dx%d could not be made (video memory?), back to the scene of %d wide, %d buffers missing", s.w, s.h, g_sceneWidth, lost);
    ShowNotice(L"Не вистачило відеопам'яті", L"Not enough video memory", L"Повернуто попередні роздільність і тіні.",
               L"The previous resolution and shadows are back.", 6);
}

// In place of the game's own FUN_004011B0 in its main loop: a frame has ended, the next has not begun.
void __cdecl FrameTail() {
    TickLiveOptions();
    void* dev = g_allowed ? Device() : nullptr;
    if (dev) {
        if (!g_checked && *(void* volatile*)(uintptr_t)kPostObjectVa) {
            g_checked = true;
            g_runs = Asked();
            g_buffersLive = CheckOnce();
        }
        const DWORD now = GetTickCount();
        if (g_buffersLive && !Equal(Asked(), g_runs)) {
            const bool held = g_holdUntil && (int)(g_holdUntil - now) > 0;
            if (g_settle.Ready(Key(Asked()), now, 300) && !held && DeviceReady(dev)) Rebuild(dev);
        }
    }
    ((void(__cdecl*)())(uintptr_t)kFrameTailFn)();
}

}  // namespace

bool LiveBuffers() { return g_buffersLive; }

bool InstallLiveBuffers() {
    const SiteDef& call = kSiteFrameTailCall;
    if (!PatchCall(call.va, call.bytes, call.len, (const void*)FrameTail)) {
        Log("live: the main loop's call differs from DP.exe 1.01b, no setting that needs it changes without a restart");
        return false;
    }
    InitLiveOptions();
    if (g_dpfixPresent || !D3dLayerFull()) return true;  // the buffers are left alone
    const SiteDef& make = kSiteTargetMake;
    const SiteDef& unlist = kSiteTargetUnlist;
    if (!BytesMatch(make.va, make.bytes, make.len) || !BytesMatch(unlist.va, unlist.bytes, unlist.len)) {
        Log("live buffers: the code differs from DP.exe 1.01b, resolution and shadows change after a restart");
        return true;
    }
    g_allowed = true;
    return true;
}

}  // namespace ufx
