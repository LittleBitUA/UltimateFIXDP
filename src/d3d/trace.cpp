// Diagnostic: records what the game asks Direct3D to create, without changing anything.
//
// Direct3DCreate9 is intercepted through the import table of DP.exe. The IDirect3D9 object it returns
// gets its CreateDevice slot replaced; once the device exists, a few device slots (CreateTexture,
// CreateRenderTarget, CreateDepthStencilSurface, SetViewport, StretchRect) are replaced as well. Every
// replacement calls the original and logs the arguments and where in DP.exe the call came from.
// These vtable swaps are the foundation the later graphics features build on.
#include "../base.h"
#include "../sites.h"
#include "../stubs.h"
#include "../farshadow.h"

namespace ufx {
bool g_usingDxvk = false;
bool g_d3dWrapper = false;
void NoteSmokeMaterial();  // below: the material of the smoke sheets, seen by the slot probe  // a d3d9.dll that is neither DXVK nor the Windows one (DPfix, ReShade, dgVoodoo...)
namespace {

enum { kSetTexture = 65, kSetVertexShaderConstantF = 94, kSetPixelShaderConstantF = 109, kCreateDevice = 16, kCreateTexture = 23, kCreateRenderTarget = 28, kCreateDepthStencil = 29,
       kStretchRect = 34, kSetViewport = 47, kDrawPrimitive = 81, kDrawIndexedPrimitive = 82, kCreatePixelShader = 106, kSetPixelShader = 107, kSetRenderTarget = 37 };

typedef void*(WINAPI* CreateD3dFn)(UINT);
typedef HRESULT(WINAPI* CreateDeviceFn)(void*, UINT, DWORD, HWND, DWORD, void*, void**);
typedef HRESULT(WINAPI* CreateTextureFn)(void*, UINT, UINT, UINT, DWORD, DWORD, DWORD, void**, void*);
typedef HRESULT(WINAPI* CreateSurfaceFn)(void*, UINT, UINT, DWORD, DWORD, DWORD, BOOL, void**, void*);
typedef HRESULT(WINAPI* CreateDepthFn)(void*, UINT, UINT, DWORD, DWORD, DWORD, BOOL, void**, void*);
typedef HRESULT(WINAPI* StretchRectFn)(void*, void*, const RECT*, void*, const RECT*, DWORD);
typedef HRESULT(WINAPI* SetViewportFn)(void*, const void*);
typedef HRESULT(WINAPI* SetPsConstFFn)(void*, UINT, const float*, UINT);

CreateD3dFn r_Direct3DCreate9 = nullptr;
CreateDeviceFn r_CreateDevice = nullptr;
bool g_fullLayer = false;  // the device slots are hooked too (tracing, shadows, icons, output); otherwise only a failed CreateDevice is caught
CreateTextureFn r_CreateTexture = nullptr;
CreateSurfaceFn r_CreateRenderTarget = nullptr;
CreateDepthFn r_CreateDepthStencil = nullptr;
StretchRectFn r_StretchRect = nullptr;
SetViewportFn r_SetViewport = nullptr;
SetPsConstFFn r_SetPsConstF = nullptr;
SetPsConstFFn r_SetVsConstF = nullptr;
typedef HRESULT(WINAPI* SetTextureFn)(void*, DWORD, void*);
SetTextureFn r_SetTexture = nullptr;
u32 g_vpW = 0, g_vpH = 0;  // the last viewport the game set

int g_lines = 0;
constexpr int kMaxLines = 900;

struct Seen {
    u32 x, y, w, h;
};
Seen g_viewports[48];
int g_viewportCount = 0;
Seen g_stretches[48];
int g_stretchCount = 0;

u32 Caller() { return (u32)(uintptr_t)__builtin_return_address(0); }

bool PatchSlot(void** vtable, int index, void* replacement, void** originalOut) {
    if (vtable[index] == replacement) return true;
    DWORD old;
    if (!VirtualProtect(&vtable[index], sizeof(void*), PAGE_READWRITE, &old)) return false;
    *originalOut = vtable[index];
    vtable[index] = replacement;
    DWORD ignored;
    VirtualProtect(&vtable[index], sizeof(void*), old, &ignored);
    return true;
}

HRESULT WINAPI H_CreateTexture(void* dev, UINT w, UINT h, UINT levels, DWORD usage, DWORD fmt, DWORD pool, void** out,
                               void* shared) __attribute__((noinline));
HRESULT WINAPI H_CreateTexture(void* dev, UINT w, UINT h, UINT levels, DWORD usage, DWORD fmt, DWORD pool, void** out,
                               void* shared) {
    u32 from = Caller();
    // Shadow depth precision: the 16-bit depth buffers of the shadow passes become 32-bit float (D3DFMT_D32F_LOCKABLE),
    // which removes the banding of shadow edges. If the device cannot make one, the original format is used.
    HRESULT hr;
    if (g_cfg.shadowPrecision && (usage & 2 /*D3DUSAGE_DEPTHSTENCIL*/) && fmt == 80 /*D3DFMT_D16*/ && w == h && w >= 512 &&
        pool == 0) {
        hr = r_CreateTexture(dev, w, h, levels, usage, 82 /*D3DFMT_D32F_LOCKABLE*/, pool, out, shared);
        static bool said = false;
        if (!said) {
            said = true;
            Log("d3d: shadow depth buffers use 32-bit float (%s)", hr >= 0 ? "ok" : "not supported, kept 16-bit");
        }
        if (hr < 0) hr = r_CreateTexture(dev, w, h, levels, usage, fmt, pool, out, shared);
    } else {
        hr = r_CreateTexture(dev, w, h, levels, usage, fmt, pool, out, shared);
    }
    // The hook also exists for the shadow precision alone: without TraceResources=1 nothing is listed.
    if (!g_cfg.traceResources) return hr;
    // Ordinary textures loaded from the game files (usage 0, managed pool) are only counted: there are
    // thousands and they would push everything interesting out of the log.
    static u32 plain = 0;
    bool interesting = (usage != 0) || pool != 1;
    if (!interesting) {
        if (++plain % 500 == 0) Log("d3d: %u ordinary textures created so far (not listed)", plain);
        return hr;
    }
    if (g_lines < kMaxLines) {
        ++g_lines;
        Log("d3d: CreateTexture %ux%u levels=%u usage=%X format=%u pool=%u -> %08X  from %08X", w, h, levels, usage, fmt,
            pool, (u32)hr, from);
    }
    return hr;
}

HRESULT WINAPI H_CreateRenderTarget(void* dev, UINT w, UINT h, DWORD fmt, DWORD ms, DWORD q, BOOL lockable, void** out,
                                    void* shared) __attribute__((noinline));
HRESULT WINAPI H_CreateRenderTarget(void* dev, UINT w, UINT h, DWORD fmt, DWORD ms, DWORD q, BOOL lockable, void** out,
                                    void* shared) {
    u32 from = Caller();
    HRESULT hr = r_CreateRenderTarget(dev, w, h, fmt, ms, q, lockable, out, shared);
    if (g_lines < kMaxLines) {
        ++g_lines;
        Log("d3d: CreateRenderTarget %ux%u format=%u multisample=%u -> %08X  from %08X", w, h, fmt, ms, (u32)hr, from);
    }
    return hr;
}

HRESULT WINAPI H_CreateDepthStencil(void* dev, UINT w, UINT h, DWORD fmt, DWORD ms, DWORD q, BOOL discard, void** out,
                                    void* shared) __attribute__((noinline));
HRESULT WINAPI H_CreateDepthStencil(void* dev, UINT w, UINT h, DWORD fmt, DWORD ms, DWORD q, BOOL discard, void** out,
                                    void* shared) {
    u32 from = Caller();
    HRESULT hr = r_CreateDepthStencil(dev, w, h, fmt, ms, q, discard, out, shared);
    if (g_lines < kMaxLines) {
        ++g_lines;
        Log("d3d: CreateDepthStencilSurface %ux%u format=%u multisample=%u -> %08X  from %08X", w, h, fmt, ms,
            (u32)hr, from);
    }
    return hr;
}

HRESULT WINAPI H_SetViewport(void* dev, const void* vp) __attribute__((noinline));
HRESULT WINAPI H_SetViewport(void* dev, const void* vp) {
    u32 from = Caller();
    if (vp) {
        g_vpW = ((const u32*)vp)[2];
        g_vpH = ((const u32*)vp)[3];
    }
    if (vp && g_cfg.traceResources && g_viewportCount < 48 && g_lines < kMaxLines) {
        const u32* v = (const u32*)vp;  // X, Y, Width, Height
        bool known = false;
        for (int i = 0; i < g_viewportCount; ++i)
            if (g_viewports[i].x == v[0] && g_viewports[i].y == v[1] && g_viewports[i].w == v[2] &&
                g_viewports[i].h == v[3])
                known = true;
        if (!known) {
            g_viewports[g_viewportCount++] = {v[0], v[1], v[2], v[3]};
            ++g_lines;
            Log("d3d: SetViewport %u,%u %ux%u  from %08X", v[0], v[1], v[2], v[3], from);
        }
    }
    return r_SetViewport(dev, vp);
}

HRESULT WINAPI H_StretchRect(void* dev, void* src, const RECT* sr, void* dst, const RECT* dr, DWORD filter)
    __attribute__((noinline));
HRESULT WINAPI H_StretchRect(void* dev, void* src, const RECT* sr, void* dst, const RECT* dr, DWORD filter) {
    u32 from = Caller();
    if (g_stretchCount < 48 && g_lines < kMaxLines) {
        u32 a = sr ? (u32)(sr->right - sr->left) : 0, b = sr ? (u32)(sr->bottom - sr->top) : 0;
        u32 c = dr ? (u32)(dr->right - dr->left) : 0, d = dr ? (u32)(dr->bottom - dr->top) : 0;
        bool known = false;
        for (int i = 0; i < g_stretchCount; ++i)
            if (g_stretches[i].x == a && g_stretches[i].y == b && g_stretches[i].w == c && g_stretches[i].h == d)
                known = true;
        if (!known) {
            g_stretches[g_stretchCount++] = {a, b, c, d};
            ++g_lines;
            Log("d3d: StretchRect source %ux%u -> destination %ux%u (0 = whole surface) filter=%u  from %08X", a, b, c,
                d, filter, from);
        }
    }
    return r_StretchRect(dev, src, sr, dst, dr, filter);
}


// ---- water diagnostic ([Debug] TraceWater=1) ----
// The water pixel shaders (272 of the 544 in the pack at ADCE20h) are the only ones whose constant table names g_vMirror:
// s0 diffuse, s1 normal map, s5 reflection, s6 refraction; c10 = (distortion, reflection mix, alpha bias, alpha scale),
// c13 = an added colour. The river shows as one flat colour on PC; this lists what each distinct water draw really has bound.
typedef HRESULT(WINAPI* CreatePsFn)(void*, const DWORD*, void**);
typedef HRESULT(WINAPI* SetPsFn)(void*, void*);
typedef HRESULT(WINAPI* DrawIpFn)(void*, DWORD, INT, UINT, UINT, UINT, UINT);
CreatePsFn r_CreatePs = nullptr;
SetPsFn r_SetPs = nullptr;
DrawIpFn r_DrawIp = nullptr;
typedef HRESULT(WINAPI* DrawPFn)(void*, DWORD, UINT, UINT);
DrawPFn r_DrawP = nullptr;
void* g_waterShaders[512];  // the game has 272 of them (index rule (i%272)%16 in 8..15); 64 missed the river
int g_waterShaderCount = 0;
void* g_curPs = nullptr;
void* g_stageTex[8];
float g_psC[16][4];  // c0..c15 as last set
float g_vsC243[4];
u32 g_waterKeys[40];
int g_waterKeyCount = 0;
u32 g_reflKeys[24];   // draws by other shaders that read a render target in s5 or s6 (a reflection)
int g_reflKeyCount = 0;
u32 g_smallKeys[32];  // draws that read a small square render target (64/128/256) in s0..s3: the Xbox fills such targets with an
int g_smallKeyCount = 0;  // animated water/fog picture every frame, a pass the PC port does not have (they stay empty or black)

// Saves a texture as UltimateFix\target_<side>_<shader>_<caller>.png (D3DXSaveTextureToFileW of the game's d3dx9_43), so
// what such a target holds at the moment of the draw can be seen: an empty one is black.
void SaveTargetPng(void* tex, UINT side, u32 shader, u32 from) {
    typedef HRESULT(WINAPI * SaveFn)(const wchar_t*, DWORD, void*, const void*);
    static SaveFn save = nullptr;
    static bool tried = false;
    static int saved = 0;
    if (!tried) {
        tried = true;
        HMODULE d3dx = GetModuleHandleW(L"d3dx9_43.dll");
        save = d3dx ? (SaveFn)(void*)GetProcAddress(d3dx, "D3DXSaveTextureToFileW") : nullptr;
    }
    if (!save || saved >= 16) return;
    wchar_t path[MAX_PATH + 64];
    wsprintfW(path, L"%sUltimateFix\\target_%u_%08X_%08X.png", g_paths.gameDir, side, shader, from);
    const HRESULT hr = save(path, 3 /*D3DXIFF_PNG*/, tex, nullptr);
    ++saved;
    Log("water:   saved as %S (%s)", path, SUCCEEDED(hr) ? "ok" : "failed");
}

// The side of a square render target of 64, 128 or 256, else 0.
UINT SmallSquareTarget(void* tex) {
    if (!tex) return 0;
    void** vt = *(void***)tex;
    typedef DWORD(WINAPI * TypeFn)(void*);
    if (((TypeFn)vt[10])(tex) != 3) return 0;
    u32 desc[8] = {0};
    typedef HRESULT(WINAPI * DescFn)(void*, UINT, void*);
    if (FAILED(((DescFn)vt[17])(tex, 0, desc)) || !(desc[2] & 1) || desc[6] != desc[7]) return 0;
    return (desc[6] == 64 || desc[6] == 128 || desc[6] == 256) ? desc[6] : 0;
}

bool IsTarget(void* tex) {
    if (!tex) return false;
    void** vt = *(void***)tex;
    typedef DWORD(WINAPI * TypeFn)(void*);
    if (((TypeFn)vt[10])(tex) != 3) return false;
    u32 desc[8] = {0};
    typedef HRESULT(WINAPI * DescFn)(void*, UINT, void*);
    return SUCCEEDED(((DescFn)vt[17])(tex, 0, desc)) && (desc[2] & 1);
}

bool NamesMirror(const DWORD* code) {
    // the CTAB comment block comes first: 0xFFFE token with its length in DWORDs
    if (!code || (code[0] & 0xFFFF0000u) != 0xFFFF0000u) return false;
    const DWORD tok = code[1];
    if ((tok & 0xFFFF) != 0xFFFE) return false;
    const DWORD len = (tok >> 16) & 0x7FFF;
    const char* b = (const char*)(code + 2);
    for (DWORD i = 0; i + 9 <= len * 4; ++i)
        if (b[i] == 'g' && b[i + 1] == '_' && b[i + 2] == 'v' && b[i + 3] == 'M' && b[i + 4] == 'i' && b[i + 5] == 'r' &&
            b[i + 6] == 'r' && b[i + 7] == 'o' && b[i + 8] == 'r')
            return true;
    return false;
}

// True when the shader's constant table names `name` (the CTAB comment block that comes first).
bool NamesConstant(const DWORD* code, const char* name) {
    if (!code || (code[0] & 0xFFFF0000u) != 0xFFFF0000u) return false;
    const DWORD tok = code[1];
    if ((tok & 0xFFFF) != 0xFFFE) return false;
    const DWORD len = (tok >> 16) & 0x7FFF;
    const char* b = (const char*)(code + 2);
    int n = 0;
    while (name[n]) ++n;
    for (DWORD i = 0; i + n <= len * 4; ++i) {
        int k = 0;
        while (k < n && b[i + k] == name[k]) ++k;
        if (k == n) return true;
    }
    return false;
}

// Every pixel shader with its bytecode, so one draw can be explained (DumpDraw), and whether it writes a second colour target
// (oC1: the normal of the G-buffer pass).
void* g_psObj[2048];
const DWORD* g_psCode[2048];
bool g_psOC1[2048];
bool g_psSmoke[2048];     // the lit shader family (g_vDensity + g_tShadow): the prologue's black smoke is drawn with it
int g_psCount = 0;

// True when the shader bytecode writes oC1. Instructions are walked by their length field (ps_2_0 and later), and the def
// instructions (their float values could look like register tokens) are skipped.
bool WritesOC1(const DWORD* code) {
    if (!code || (code[0] & 0xFFFF0000u) != 0xFFFF0000u || ((code[0] >> 8) & 0xFF) < 2) return false;
    for (int i = 1; i < 8192;) {
        const DWORD tok = code[i];
        if (tok == 0x0000FFFFu) break;                       // end
        if ((tok & 0xFFFF) == 0xFFFE) { i += 1 + (int)((tok >> 16) & 0x7FFF); continue; }  // comment
        const DWORD op = tok & 0xFFFF, len = (tok >> 24) & 0xF;
        if (op != 0x51 && op != 0x52 && op != 0x53 && len) {
            const DWORD dst = code[i + 1];
            const DWORD type = ((dst >> 28) & 7) | ((dst >> 8) & 0x18);
            if ((dst & 0x80000000u) && type == 8 /*COLOROUT*/ && (dst & 0x7FF) == 1) return true;
        }
        i += 1 + (int)len;
    }
    return false;
}
bool CurrentPsWritesOC1() {
    for (int i = 0; i < g_psCount; ++i) if (g_psObj[i] == g_curPs) return g_psOC1[i];
    return false;
}

// ---- far sun shadow filter ([Graphics] FarShadowFilter=1) ----
// The patched copies (src/farshadow.h has the patch and why). The game always gets its own shader object; H_SetPs binds the
// copy while the option is on, so the toggle works at once and off means exactly the game's shader.
void* g_farOrig[64];
void* g_farCopy[64];      // nullptr: kept as the game's
int g_farCount = 0;       // entries used (some may be free again after the game released a shader)
int g_farLive = 0, g_farPatched = 0;  // sun shadow shaders the game holds now, and how many of them have a copy
bool g_farChanged = false;  // the table changed since the summary line was written
u32 g_farCode[kFarShadowMaxWords];  // the patched bytecode, only while CreatePixelShader copies it

// At creation of any game pixel shader. An address still in the table belongs to a shader the game has released, so that entry
// goes first (or the copy would be bound in place of an unrelated shader). A sun shadow receiver then gets its filtered copy,
// made whether the option is on or not, so the menu row changes at once.
void NoteFarShadowShader(void* dev, const DWORD* code, void* ps) {
    typedef ULONG(WINAPI * RelFn)(void*);
    int slot = -1;
    for (int i = 0; i < g_farCount; ++i) {
        if (g_farOrig[i] == ps) {
            if (g_farCopy[i]) {
                ((RelFn)(*(void***)g_farCopy[i])[2])(g_farCopy[i]);
                --g_farPatched;
            }
            g_farOrig[i] = g_farCopy[i] = nullptr;
            --g_farLive;
        }
        if (!g_farOrig[i] && slot < 0) slot = i;  // a free entry
    }
    if (!NamesConstant(code, "g_vCascade") || !NamesConstant(code, "g_tDepth2")) return;
    if (slot < 0) {
        if (g_farCount >= 64) return;
        slot = g_farCount++;
    }
    const char* why = "";
    void* copy = nullptr;
    const int n = PatchFarCascade((const u32*)code, g_farCode, &why);
    if (n && FAILED(r_CreatePs(dev, (const DWORD*)g_farCode, &copy))) {
        copy = nullptr;
        why = "CreatePixelShader refused the copy";
    }
    if (!copy) Log("shadow: sun shadow shader at %08X kept as the game's (%s)", (u32)(uintptr_t)code, why);
    g_farCopy[slot] = copy;
    g_farPatched += copy ? 1 : 0;
    ++g_farLive;
    g_farOrig[slot] = ps;
    g_farChanged = true;
}

// At SetPixelShader: the filtered copy of a sun shadow receiver while the option is on.
void* FarShadowSwap(void* ps) {
    for (int i = 0; i < g_farCount; ++i) {
        if (g_farOrig[i] != ps) continue;
        if (g_farChanged) {  // the first use after the shaders were created (they all come at load)
            g_farChanged = false;
            Log("shadow: far cascade filtered in %d of %d sun shadow shaders (%d kept as the game's), FarShadowFilter %s", g_farPatched,
                g_farLive, g_farLive - g_farPatched, g_cfg.farShadowFilter ? "on" : "off for now");
        }
        return g_cfg.farShadowFilter && g_farCopy[i] ? g_farCopy[i] : ps;
    }
    return ps;
}

HRESULT WINAPI H_CreatePs(void* dev, const DWORD* code, void** out) {
    HRESULT hr = r_CreatePs(dev, code, out);
    if (SUCCEEDED(hr) && out && *out && g_psCount < 2048) {
        g_psObj[g_psCount] = *out;
        g_psCode[g_psCount] = code;
        g_psSmoke[g_psCount] = NamesConstant(code, "g_vDensity") && NamesConstant(code, "g_tShadow");
        g_psOC1[g_psCount++] = WritesOC1(code);
    }
    if (SUCCEEDED(hr) && out && *out) NoteFarShadowShader(dev, code, *out);
    if (SUCCEEDED(hr) && out && *out && NamesMirror(code) && g_waterShaderCount < 512) {
        g_waterShaders[g_waterShaderCount++] = *out;
        if (g_waterShaderCount == 1) Log("water: water pixel shaders recognised (g_vMirror); the first is from %08X", (u32)(uintptr_t)code);
    }
    return hr;
}

HRESULT WINAPI H_SetPs(void* dev, void* ps) {
    g_curPs = ps;  // always the game's own object: the draw diagnostics and the smoke look it up
    if (g_farCount && ps) ps = FarShadowSwap(ps);
    return r_SetPs(dev, ps);
}

void DescribeTexture(void* tex, char* out) {
    if (!tex) { lstrcpyA(out, "none"); return; }
    void** vt = *(void***)tex;
    typedef DWORD(WINAPI * TypeFn)(void*);
    const DWORD type = ((TypeFn)vt[10])(tex);
    if (type != 3) { wsprintfA(out, "type %u", type); return; }  // not a 2D texture
    u32 desc[8] = {0};
    typedef HRESULT(WINAPI * DescFn)(void*, UINT, void*);
    if (FAILED(((DescFn)vt[17])(tex, 0, desc))) { lstrcpyA(out, "?"); return; }
    wsprintfA(out, "%ux%u fmt %u%s", desc[6], desc[7], desc[0], (desc[2] & 1) ? " target" : "");
}

// A 2D texture whose format carries alpha (DXT2..5, A8R8G8B8).
bool TextureHasAlpha(void* tex) {
    if (!tex) return false;
    void** vt = *(void***)tex;
    typedef DWORD(WINAPI * TypeFn)(void*);
    if (((TypeFn)vt[10])(tex) != 3) return false;
    u32 desc[8] = {0};
    typedef HRESULT(WINAPI * DescFn)(void*, UINT, void*);
    if (FAILED(((DescFn)vt[17])(tex, 0, desc))) return false;
    const u32 f = desc[0];
    return f == 21 || f == 0x32545844 || f == 0x33545844 || f == 0x34545844 || f == 0x35545844;
}

int Milli(float f) { return (int)(f * 1000.f + (f < 0 ? -0.5f : 0.5f)); }

const DWORD* CurrentPsCode();
// Once, with TraceWater: the game's 16 water records (resource 3A11h, a pointer at CGame+835004h, 2Ch bytes each, the name
// at +4). The Xbox builds each water object's animated texture from its record (type +10h picks the source texture, mode +12h
// the layers, +14h..+1Ah the scroll speeds of two layers); the PC port reads only the weight, the mix and the colour.
void DumpWaterRecords() {
    static bool done = false;
    if (done) return;
    u8* game = *(u8**)(uintptr_t)kGameManagerPtrVa;
    if (!game || (uintptr_t)game < 0x10000) return;
    const u8* rec = *(u8* volatile*)(game + 0x835004);
    if (!rec || (uintptr_t)rec < 0x10000 || IsBadReadPtr(rec, 16 * 0x2C)) return;
    done = true;
    Log("water records at %08X (16 x 2Ch): index, name | type mode | speeds +14 +16 +18 +1A | +1C +1E | mix +20 weight +22 | colour +24..+2A | first word", (u32)(uintptr_t)rec);
    for (int i = 0; i < 16; ++i) {
        const u8* r = rec + i * 0x2C;
        char name[13];
        for (int k = 0; k < 12; ++k) {
            const u8 c = r[4 + k];
            name[k] = (c >= 0x20 && c < 0x7F) ? (char)c : (c ? '?' : ' ');
        }
        name[12] = 0;
        const short* w = (const short*)r;
        Log("water record %2d '%s' | %d %d | %d %d %d %d | %d %d | %d %d | %d %d %d %d | %08X", i, name, w[8], w[9], w[10], w[11], w[12], w[13],
            w[14], w[15], w[16], w[17], w[18], w[19], w[20], w[21], *(const u32*)r);
    }
}

bool NoteWaterDraw(UINT count, u32 from) {
    if (!g_curPs) return false;
    bool water = false;
    for (int i = 0; i < g_waterShaderCount && !water; ++i) water = g_waterShaders[i] == g_curPs;
    if (!g_cfg.traceWater) return water;  // the hooks are also in for FogFix: no log lines then
    if (water && g_waterKeyCount < 40) {
        {
            u32 key = (u32)(uintptr_t)g_curPs * 31u + (u32)(uintptr_t)g_stageTex[0] * 7u + (u32)(uintptr_t)g_stageTex[1] * 13u +
                      (u32)(uintptr_t)g_stageTex[5] * 17u + (u32)(uintptr_t)g_stageTex[6] * 19u + (u32)Milli(g_psC[10][2]) * 23u +
                      (u32)Milli(g_psC[10][1]) * 29u;
            bool seen = false;
            for (int i = 0; i < g_waterKeyCount && !seen; ++i) seen = g_waterKeys[i] == key;
            if (!seen) {
                g_waterKeys[g_waterKeyCount++] = key;
                char t0[48], t1[48], t5[48], t6[48];
                DescribeTexture(g_stageTex[0], t0);
                DescribeTexture(g_stageTex[1], t1);
                DescribeTexture(g_stageTex[5], t5);
                DescribeTexture(g_stageTex[6], t6);
                Log("water: draw of %u triangles from %08X: s0 %s | s1 %s | s5 %s | s6 %s", count, from, t0, t1, t5, t6);
                Log("water:   c10 %d %d %d %d  c13 %d %d %d %d  c12 %d %d %d %d  vs c243 %d %d %d %d (thousandths)", Milli(g_psC[10][0]),
                    Milli(g_psC[10][1]), Milli(g_psC[10][2]), Milli(g_psC[10][3]), Milli(g_psC[13][0]), Milli(g_psC[13][1]),
                    Milli(g_psC[13][2]), Milli(g_psC[13][3]), Milli(g_psC[12][0]), Milli(g_psC[12][1]), Milli(g_psC[12][2]),
                    Milli(g_psC[12][3]), Milli(g_vsC243[0]), Milli(g_vsC243[1]), Milli(g_vsC243[2]), Milli(g_vsC243[3]));
                Log("water:   c9 %d %d %d %d  c0 %d %d %d %d  c3 %d %d %d %d (specular, light colour, light direction; thousandths)",
                    Milli(g_psC[9][0]), Milli(g_psC[9][1]), Milli(g_psC[9][2]), Milli(g_psC[9][3]), Milli(g_psC[0][0]), Milli(g_psC[0][1]),
                    Milli(g_psC[0][2]), Milli(g_psC[0][3]), Milli(g_psC[3][0]), Milli(g_psC[3][1]), Milli(g_psC[3][2]), Milli(g_psC[3][3]));
                Log("water:   pixel shader bytecode %08X", (u32)(uintptr_t)CurrentPsCode());
                DumpWaterRecords();
            }
        }
    }
    if (g_smallKeyCount < 32) {
        int stage = -1;
        UINT side = 0;
        for (int st = 0; st < 4 && stage < 0; ++st)
            if ((side = SmallSquareTarget(g_stageTex[st])) != 0) stage = st;
        if (stage >= 0) {
            const u32 key = (u32)(uintptr_t)g_curPs * 31u + (u32)(uintptr_t)g_stageTex[stage] * 7u + (u32)stage;
            bool seen = false;
            for (int i = 0; i < g_smallKeyCount && !seen; ++i) seen = g_smallKeys[i] == key;
            if (!seen) {
                g_smallKeys[g_smallKeyCount++] = key;
                char t0[48], t1[48], t2[48], t3[48];
                DescribeTexture(g_stageTex[0], t0);
                DescribeTexture(g_stageTex[1], t1);
                DescribeTexture(g_stageTex[2], t2);
                DescribeTexture(g_stageTex[3], t3);
                Log("water: a %s draw (shader %08X, %u triangles from %08X) reads a %ux%u target in s%d: s0 %s | s1 %s | s2 %s | s3 %s",
                    water ? "water" : "non-water", (u32)(uintptr_t)g_curPs, count, from, side, side, stage, t0, t1, t2, t3);
                SaveTargetPng(g_stageTex[stage], side, (u32)(uintptr_t)g_curPs, from);
            }
        }
    }
    if (!water && g_reflKeyCount < 24 && (IsTarget(g_stageTex[5]) || IsTarget(g_stageTex[6]))) {
        const u32 key = (u32)(uintptr_t)g_curPs * 31u + (u32)(uintptr_t)g_stageTex[0] * 7u + (u32)(uintptr_t)g_stageTex[5] * 17u;
        bool seen = false;
        for (int i = 0; i < g_reflKeyCount && !seen; ++i) seen = g_reflKeys[i] == key;
        if (!seen) {
            g_reflKeys[g_reflKeyCount++] = key;
            char t0[48], t1[48], t5[48], t6[48];
            DescribeTexture(g_stageTex[0], t0);
            DescribeTexture(g_stageTex[1], t1);
            DescribeTexture(g_stageTex[5], t5);
            DescribeTexture(g_stageTex[6], t6);
            Log("water: a draw by another shader (%08X) reads a target in s5/s6: %u triangles from %08X: s0 %s | s1 %s | s5 %s | s6 %s",
                (u32)(uintptr_t)g_curPs, count, from, t0, t1, t5, t6);
        }
    }
    return water;
}

// [Debug] WaterTest, for the water draw only: c10.z is the bias of the river's own texture over the reflection
// (out = lerp(reflection, s0, saturate(s0.a + c10.z))). The river came with 1.0 (texture only, the flat blue), the rippled
// water with -0.75 at times. 1 = -0.75 (reflection mostly), 2 = 0 (the texture by its own alpha).
// 3 = the river as its own record says. The game keeps a record named "_river" among its 16 water records (mix 1.00, weight
// 1.00, a colour), but the river's draws arrive with the defaults of an object that has no record (c10 = 2, 0, 1, 1: mix 0 and
// the flat texture only), so the reflection, the lighting of the rippled normal map and its specular sparkle (all scaled by
// c10.y in the game's shader) never show. With 3 a water draw that came with mix 0 and bias 1 gets what the record gives an
// object that has it: c10 = (x, mix, 1 - weight, w) and c13 = the record's colour.
bool RiverRecord(float* mix, float* weight, float* colour) {
    u8* game = *(u8**)(uintptr_t)kGameManagerPtrVa;
    if (!game || (uintptr_t)game < 0x10000) return false;
    const u8* rec = *(u8* volatile*)(game + 0x835004);
    if (!rec || (uintptr_t)rec < 0x10000 || IsBadReadPtr(rec, 16 * 0x2C)) return false;
    for (int i = 0; i < 16; ++i) {
        const u8* r = rec + i * 0x2C;
        if (r[4] != '_' || r[5] != 'r' || r[6] != 'i' || r[7] != 'v' || r[8] != 'e' || r[9] != 'r') continue;
        const short* w = (const short*)r;
        *mix = (float)w[16] * 0.01f;
        *weight = (float)w[17] * 0.01f;
        for (int k = 0; k < 4; ++k) colour[k] = (float)w[18 + k] * 0.01f;
        return true;
    }
    return false;
}
// RiverWater ([Fixes] RiverWater=1) is that as an option, plus the scale of the wave map: with the game's UV the map repeats
// below a pixel on the river (white noise instead of waves; on the Xbox the cells are tens of pixels wide), so its UV is
// scaled by 1/16, the value picked by eye in the game against the Xbox pictures (the Xbox's own number is not known yet).
// With TraceWater the river's mesh goes to the log once.
constexpr float kRiverUvScale = 1.f / 16.f;
// RiverWater works only in the scene by the river (the "always" mode was removed in 0.8.10 at the owner's word, after issue #33): "Welcome to Greenvale" (ScnD03: COMMON 0_0614 event 1): a scene runs
// (bit 31 of 008A6074h) and its id at 008A6078h is 3 (0.7.11-test1 log: scene id 3 with events 365/1, 614/29, 614/1).
// Everywhere else the game keeps the port's water.
inline bool InScene() { return *(volatile int*)(uintptr_t)0x8A6074 < 0; }
inline bool InRiverScene() { return InScene() && *(volatile int*)(uintptr_t)0x8A6078 == 3; }
inline int WaterMode() {
    if (g_cfg.waterTest >= 1 && g_cfg.waterTest <= 3) return g_cfg.waterTest;
    return g_cfg.riverWater && InRiverScene() ? 3 : 0;
}
// Which scene and which event scripts run while a record-less water draw (the river) is on screen: one log line per change, to
// tie the fix to one scene by its number. Scene id at 008A6078h; live event threads at 00BDC960h (80 x C4h, +18h in use,
// +14h -> the event's record: u16 script number, u16 event id).
void NoteRiverScene() {
    static int lastScene = 0x7FFFFFFF, lastIn = -1, lines = 0;
    static u32 lastKey = 0;
    const int scene = *(volatile int*)(uintptr_t)0x8A6078, in = InScene() ? 1 : 0;
    char ev[160];
    int n = 0;
    u32 key = 0;
    ev[0] = 0;
    for (int i = 0; i < 80 && n < 130; ++i) {
        const u8* t = (const u8*)(uintptr_t)(0xBDC960 + i * 0xC4);
        if (!*(volatile u32*)(t + 0x18)) continue;
        const u16* rec = *(const u16* volatile*)(t + 0x14);
        if (!rec || (uintptr_t)rec < 0x10000 || IsBadReadPtr(rec, 4)) continue;
        key = key * 31u + rec[0] * 65537u + rec[1];
        n += wsprintfA(ev + n, " %u/%u", rec[0], rec[1]);
    }
    if (scene == lastScene && in == lastIn && key == lastKey) return;
    lastScene = scene;
    lastIn = in;
    lastKey = key;
    if (lines++ >= 80) return;
    Log("water: the river is drawn: scene id %d, scene flag %d, RiverWater %d, live events (script/event):%s", scene, in, g_cfg.riverWater,
        n ? ev : " none");
}
void DumpRiverMesh(void* dev);
// The river itself, among the record-less draws with a water shader: its diffuse texture is a flat 4x4 one (a player's frame
// capture, 0.7.10). The water shaders are half of the game's pixel shaders, and other things drawn with them arrive with the same
// record-less defaults: puddles and wet patches on roads, road markings, hair. Up to 0.8.8 every one of them got the river's
// record with RiverWater "always" (and, inside the river's scene, with the default too): light blue patches on the asphalt, light
// blue hair (issue #33). Now only a draw whose diffuse texture is that small counts as the river. Asked once per texture pointer
// and again after 3 seconds (a pointer can be given to another texture).
bool RiverDiffuse(void* tex) {
    if (!tex) return false;
    struct Seen { void* tex; u32 when; bool river; };
    static Seen seen[32];
    static int next = 0;
    const u32 now = GetTickCount();
    for (Seen& e : seen)
        if (e.tex == tex && now - e.when < 3000) return e.river;
    void** vt = *(void***)tex;
    typedef DWORD(WINAPI * TypeFn)(void*);
    typedef HRESULT(WINAPI * DescFn)(void*, UINT, void*);
    u32 desc[8] = {0};
    const bool river = ((TypeFn)vt[10])(tex) == 3 && SUCCEEDED(((DescFn)vt[17])(tex, 0, desc)) && desc[6] && desc[7] && desc[6] <= 8 && desc[7] <= 8;
    static int said = 0;
    if (said < 12) {
        ++said;
        Log("water: a record-less water draw with a %ux%u diffuse texture: %s", desc[6], desc[7], river ? "the river" : "not the river, left as the game draws it");
    }
    seen[next] = {tex, now, river};
    next = (next + 1) % 32;
    return river;
}
template <typename Draw> HRESULT WaterDraw(void* dev, bool water, Draw draw) {
    if (water && g_cfg.riverWater && g_psC[10][1] == 0.f && g_psC[10][2] == 1.f) NoteRiverScene();
    const int mode = water ? WaterMode() : 0;
    if (!mode || !r_SetPsConstF) return draw();
    float v[4] = {g_psC[10][0], g_psC[10][1], mode == 1 ? -0.75f : 0.0f, g_psC[10][3]};
    float c13[4] = {g_psC[13][0], g_psC[13][1], g_psC[13][2], g_psC[13][3]};
    if (mode == 3) {
        float mix = 0, weight = 0, colour[4];
        if (g_psC[10][1] != 0.f || g_psC[10][2] != 1.f || !RiverDiffuse(g_stageTex[0]) || !RiverRecord(&mix, &weight, colour))
            return draw();  // not a record-less water draw, or not the river
        v[1] = mix;
        v[2] = 1.f - weight;
        for (int k = 0; k < 4; ++k) c13[k] = colour[k];
        static bool told = false;
        if (!told) {
            told = true;
            Log("water: the river drawn as its record says (RiverWater), wave map UV x 1/16: c10 %d %d %d %d, c13 %d %d %d %d (thousandths)", Milli(v[0]), Milli(v[1]), Milli(v[2]),
                Milli(v[3]), Milli(c13[0]), Milli(c13[1]), Milli(c13[2]), Milli(c13[3]));
        }
        r_SetPsConstF(dev, 13, c13, 1);
        if (g_cfg.traceWater) DumpRiverMesh(dev);
    }
    const bool scaled = mode == 3 && r_SetVsConstF;
    if (scaled) {
        const float uv[4] = {g_vsC243[0] * kRiverUvScale, g_vsC243[1] * kRiverUvScale, g_vsC243[2], g_vsC243[3]};
        r_SetVsConstF(dev, 243, uv, 1);
    }
    r_SetPsConstF(dev, 10, v, 1);
    const HRESULT hr = draw();
    if (scaled) r_SetVsConstF(dev, 243, g_vsC243, 1);
    r_SetPsConstF(dev, 10, g_psC[10], 1);
    if (mode == 3) r_SetPsConstF(dev, 13, g_psC[13], 1);
    return hr;
}
// One draw explained, once per caller address of interest (the prologue fog at 006D6E1B): the pixel shader disassembled into
// UltimateFix\draw_<caller>.txt with its constants c0..c31 and the blend, alpha and depth states, to see why it comes out black.
float g_psCx[32][4];
void WriteDrawFile(void* dev, u32 from, const wchar_t* path);
UINT g_drawFirstVertex = 0;  // the draw being explained: its first vertex in stream 0 (base + min index), 0 for DrawPrimitive's start
const DWORD* CurrentPsCode() {
    for (int i = 0; i < g_psCount; ++i) if (g_psObj[i] == g_curPs) return g_psCode[i];
    return nullptr;
}
bool CurrentPsIsSmoke() {
    for (int i = 0; i < g_psCount; ++i) if (g_psObj[i] == g_curPs) return g_psSmoke[i];
    return false;
}
// With TraceWater: each lit particle draw (the prologue's black smoke) explained once per particle texture, at most 8, in
// UltimateFix\smoke_<caller>_<texture>.txt with its vertex shader, the vertices and its texture as PNG.
// SmokeFix, restored from the Xbox 360 (RenderDoc captures of the Xbox build and the mod's FrameCapture of the PC port, read draw by
// draw). The prologue's smoke is two skinned models of sheets. The Xbox draws each model once: its 256x128 sheet at UV1 shifted in V
// by -4.895 (model 1) or +4.895 (model 2), the alpha multiplied by a 128x64 mask read at the model's second UV, lit by the light
// buffer of the deferred pass:  colour = (light buffer + ambient) * sheet.rgb,  alpha = sheet.a * mask.a * vertex alpha.
//   model 1: the black sheet (PC d7a18744, Xbox 11038) x the mask (PC c8c48237, Xbox 11039)
//   model 2: a grey sheet (Xbox 11042, absent from the PC data: both PC models get the black one) x the same mask (Xbox 11043)
// The PC port draws each model as two sheets of one texture each: the mask alone (a draw of its own, twice a frame, once with the
// deferred shader) and the black sheet without the mask, so the black sheets add up to a solid black blob.
// Restored here: the bare mask sheets are left out (the Xbox has no such draw); each 256x128 sheet is drawn the Xbox way, the first
// of the frame as model 1, the second as model 2 (with UltimateFix\smoke\cloud.png, the Xbox texture, when the player put it there;
// Numpad 6 swaps the two). The vertex shader is the game's skinned one with a second UV (A38290) with one swizzle mended: it moves
// tangent.zw (0 and 1 for the PC's two-component element) into texcoord0.zw where the second UV belongs; it now moves tangent.xy.
// The pixel shader is the game's deferred particle shader (AD75D0: the light buffer in s8, shadow, density, fog) with the mask in
// s1; with no light buffer bound in the frame, a copy of the forward one (ABD8D0: the lights the game sets for it).
constexpr u32 kSmokePlainPs = 0x00ABD8D0, kSmokeDeferredPs = 0x00AD75D0, kSmokeUv2Vs = 0x00A38290;
constexpr u32 kSmokeVsWords = 1660 / 4, kSmokeVsUv2Move = 1632 / 4;  // the shader's size and the place of "mov o1.zw, v5", in DWORDs
const char kSmokeForwardPs[] =
    "float4 lit0 : register(c0); float4 lit1 : register(c1); float4 lit2 : register(c2); float4 litDir : register(c3);\n"
    "float4 pos1 : register(c7); float4 pos2 : register(c8); float4 density : register(c12); float4 fogColor : register(c63);\n"
    "sampler2D sheet : register(s0); sampler2D mask : register(s1); sampler2D shadow : register(s7);\n"
    "float4 main(float4 uv : TEXCOORD0, float4 nrm : TEXCOORD1, float3 wp : TEXCOORD2, float4 sp : TEXCOORD5, float4 col : COLOR0) : COLOR {\n"
    "  float3 n = normalize(nrm.xyz);\n"
    "  float3 d1 = pos1.xyz - wp; float3 s1 = d1 * pos1.w; float a1 = saturate(1 - dot(s1, s1));\n"
    "  float3 light = saturate(dot(n, normalize(d1))) * lit1.rgb * a1;\n"
    "  light += lit0.rgb * saturate(dot(n, -litDir.xyz));\n"
    "  float3 d2 = pos2.xyz - wp; float3 s2 = d2 * pos2.w; float a2 = saturate(1 - dot(s2, s2));\n"
    "  light += saturate(dot(n, normalize(d2))) * lit2.rgb * a2;\n"
    "  float lum = dot(light, float3(0.299, 0.587, 0.114));\n"
    "  float4 sh = tex2Dproj(shadow, sp);\n"
    "  float t = saturate((1 - sh.w) * lum * density.z + sh.w);\n"
    "  float2 m = max(t.xx, density.xy);\n"
    "  float3 lighting = light * m.x + m.y * col.rgb;\n"
    "  float4 tex = tex2D(sheet, uv.xy);\n"
    "  float a = tex.a * tex2D(mask, uv.zw).a * col.a;\n"
    "  return float4(nrm.w * (tex.rgb * lighting - fogColor.rgb) + fogColor.rgb, a);\n"
    "}\n";
// AD75D0 as the game has it, but for the mask in s1 and without its specular term (g_vSpecular, c9, is not set for the forward
// draws, and the Xbox shader of the smoke adds none)
const char kSmokeDeferredPsText[] =
    "float4 density : register(c12); float4 fogColor : register(c63);\n"
    "sampler2D sheet : register(s0); sampler2D mask : register(s1); sampler2D shadow : register(s7); sampler2D lightBuf : register(s8);\n"
    "float4 main(float4 uv : TEXCOORD0, float4 fog : TEXCOORD1, float4 sp : TEXCOORD5, float4 col : COLOR0) : COLOR {\n"
    "  float4 l = tex2Dproj(lightBuf, sp) * 2;\n"
    "  float lum = dot(l.rgb, float3(0.299, 0.587, 0.114));\n"
    "  float4 sh = tex2Dproj(shadow, sp);\n"
    "  float t = saturate((1 - sh.w) * lum * density.z + sh.w);\n"
    "  float2 m = max(t.xx, density.xy);\n"
    "  float3 lighting = l.rgb * m.x + m.y * col.rgb;\n"
    "  float4 tex = tex2D(sheet, uv.xy);\n"
    "  float a = tex.a * tex2D(mask, uv.zw).a * col.a;\n"
    "  return float4(fog.w * (tex.rgb * lighting - fogColor.rgb) + fogColor.rgb, a);\n"
    "}\n";

void* g_smokePs = nullptr;     // forward
void* g_smokePsDef = nullptr;  // deferred (the light buffer in s8)
void* g_smokeVs = nullptr;      // A38290 with texcoord0.zw = c250.zw (the second UV, set per draw)
bool g_smokeShadersTried = false;
void* g_smokeMask = nullptr;   // the PC 128x64 smoke texture (c8c48237), seen at its own draw
void* g_smokeCloud = nullptr;  // UltimateFix\smoke\cloud.png (the Xbox texture of layer B), when the player put it there
bool g_smokeCloudTried = false;

void* CompileSmokePs(void* dev, const char* text, UINT size, const char* what) {
    typedef HRESULT(WINAPI * CompileFn)(const char*, UINT, const void*, void*, const char*, const char*, DWORD, void**, void**, void**);
    typedef void*(WINAPI * PtrFn)(void*);
    typedef DWORD(WINAPI * SizeFn)(void*);
    typedef ULONG(WINAPI * RelFn)(void*);
    HMODULE d3dx = GetModuleHandleW(L"d3dx9_43.dll");
    CompileFn compile = d3dx ? (CompileFn)(void*)GetProcAddress(d3dx, "D3DXCompileShader") : nullptr;
    void *code = nullptr, *errors = nullptr;
    const u64 started = TickNow();
    const HRESULT c = compile ? compile(text, size, nullptr, nullptr, "main", "ps_3_0", 0, &code, &errors, nullptr) : E_FAIL;
    char timed[48];
    wsprintfA(timed, "smoke %s", what);
    LogShaderTime(timed, SUCCEEDED(c) && code ? "ps_3_0" : nullptr, started);
    if (errors) {
        char msg[300];
        const char* t = (const char*)((PtrFn)(*(void***)errors)[3])(errors);
        const DWORD n = ((SizeFn)(*(void***)errors)[4])(errors);
        int k = 0;
        for (DWORD i = 0; t && i < n && t[i] && k < 299; ++i) msg[k++] = (t[i] == '\r' || t[i] == '\n') ? ' ' : t[i];
        msg[k] = 0;
        if (FAILED(c)) Log("smoke: the %s smoke shader did not compile: %s", what, msg);
        ((RelFn)(*(void***)errors)[2])(errors);
    }
    void* ps = nullptr;
    if (SUCCEEDED(c) && code) {
        CreatePsFn makePs = r_CreatePs ? r_CreatePs : (CreatePsFn)(*(void***)dev)[kCreatePixelShader];
        if (FAILED(makePs(dev, (const DWORD*)((PtrFn)(*(void***)code)[3])(code), &ps))) ps = nullptr;
        ((RelFn)(*(void***)code)[2])(code);
    }
    return ps;
}

void BuildSmokeShaders(void* dev) {
    if (g_smokeShadersTried) return;
    g_smokeShadersTried = true;
    const DWORD* vs = (const DWORD*)(uintptr_t)kSmokeUv2Vs;
    const DWORD* mv = vs + kSmokeVsUv2Move;
    // vs_3_0; "mov o1.zw, v5" (o1 = texcoord0, v5 = the tangent); the end token
    if (vs[0] != 0xFFFE0300u || mv[0] != 0x02000001u || mv[1] != 0xE00C0001u || mv[2] != 0x90E40005u || vs[kSmokeVsWords - 1] != 0x0000FFFFu) {
        Log("smoke: the game's vertex shader at %08X differs from DP.exe 1.01b, no smoke fix", kSmokeUv2Vs);
        return;
    }
    static DWORD code[kSmokeVsWords];
    for (u32 i = 0; i < kSmokeVsWords; ++i) code[i] = vs[i];
    // texcoord0.zw = c250.zw (a register this shader does not use): the second UV is set per draw. The Xbox second UV (RenderDoc
    // dump of its vertex shader output) takes 0.01..0.13 on every sheet vertex but the lowest ones (0.99): the 128x64 mask only
    // fades the smoke out towards the ground. The PC data have no such field, so the opaque value is used everywhere for now.
    code[kSmokeVsUv2Move + 2] = 0xA0E400FAu;
    typedef HRESULT(WINAPI * MakeFn)(void*, const DWORD*, void**);
    const HRESULT v = ((MakeFn)(*(void***)dev)[91])(dev, code, &g_smokeVs);  // CreateVertexShader
    if (FAILED(v)) g_smokeVs = nullptr;
    g_smokePs = CompileSmokePs(dev, kSmokeForwardPs, sizeof(kSmokeForwardPs) - 1, "forward");
    g_smokePsDef = CompileSmokePs(dev, kSmokeDeferredPsText, sizeof(kSmokeDeferredPsText) - 1, "deferred");
    Log("smoke: shaders for the Xbox smoke: vertex %s, pixel forward %s, deferred %s", g_smokeVs ? "ok" : "failed",
        g_smokePs ? "ok" : "failed", g_smokePsDef ? "ok" : "failed");
}
void LoadSmokeCloud(void* dev) {
    if (g_smokeCloudTried) return;
    g_smokeCloudTried = true;
    typedef HRESULT(WINAPI * FromFileFn)(void*, const wchar_t*, UINT, UINT, UINT, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, void*, void*, void**);
    HMODULE d3dx = GetModuleHandleW(L"d3dx9_43.dll");
    FromFileFn load = d3dx ? (FromFileFn)(void*)GetProcAddress(d3dx, "D3DXCreateTextureFromFileExW") : nullptr;
    wchar_t path[MAX_PATH + 32];
    // shipped as UltimateFix\glyphs\fix\cloud.png; UltimateFix\smoke\ is where the test builds asked for it
    static const wchar_t* const kNames[4] = {L"glyphs\\fix\\cloud.dds", L"glyphs\\fix\\cloud.png", L"smoke\\cloud.dds", L"smoke\\cloud.png"};
    for (int i = 0; i < 4 && load && !g_smokeCloud; ++i) {
        wsprintfW(path, L"%sUltimateFix\\%s", g_paths.gameDir, kNames[i]);
        if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) continue;
        if (SUCCEEDED(load(dev, path, 0, 0, 0, 0, 0, 1 /*MANAGED*/, 0xFFFFFFFFu, 0xFFFFFFFFu, 0, nullptr, nullptr, &g_smokeCloud)) && g_smokeCloud)
            Log("smoke: layer B texture loaded: %S", path);
        else
            Log("smoke: %S could not be loaded", path);
    }
    if (!g_smokeCloud) Log("smoke: no UltimateFix\\glyphs\\fix\\cloud.png (the Xbox texture of the second smoke layer): the grey layer is drawn with the black sheet");
}

// A DXT3 texture whose colour is black wherever its pixels look (decoded per block), cached per texture
struct BlackTex {
    void* tex;
    bool black;
};
BlackTex g_black[64];
int g_blackCount = 0;
bool IsBlackDxt3(void* tex) {
    for (int i = 0; i < g_blackCount; ++i) if (g_black[i].tex == tex) return g_black[i].black;
    bool black = false;
    void** vt = *(void***)tex;
    typedef HRESULT(WINAPI * DescFn)(void*, UINT, u32*);
    typedef HRESULT(WINAPI * LockFn)(void*, UINT, void*, const RECT*, DWORD);
    typedef HRESULT(WINAPI * UnlockFn)(void*, UINT);
    struct Locked {
        INT pitch;
        void* bits;
    } lr = {0, nullptr};
    u32 d[8] = {};
    if (SUCCEEDED(((DescFn)vt[17])(tex, 0, d)) && d[0] == 0x33545844u /*DXT3*/ &&
        SUCCEEDED(((LockFn)vt[19])(tex, 0, &lr, nullptr, 0x10 /*READONLY*/)) && lr.bits) {
        black = true;
        const UINT bw = (d[6] + 3) / 4, bh = (d[7] + 3) / 4;
        auto dark = [](u32 c) { return ((c >> 11) & 31) <= 1 && ((c >> 5) & 63) <= 2 && (c & 31) <= 1; };
        for (UINT y = 0; y < bh && black; ++y)
            for (UINT x = 0; x < bw && black; ++x) {
                const u8* b = (const u8*)lr.bits + y * lr.pitch + x * 16;
                const u32 c0 = b[8] | b[9] << 8, c1 = b[10] | b[11] << 8, idx = b[12] | b[13] << 8 | b[14] << 16 | (u32)b[15] << 24;
                bool uses[4] = {false, false, false, false};
                for (int i = 0; i < 16; ++i) uses[(idx >> (i * 2)) & 3] = true;
                black = (!uses[0] || dark(c0)) && (!uses[1] || dark(c1)) && (!(uses[2] || uses[3]) || (dark(c0) && dark(c1)));
            }
        ((UnlockFn)vt[20])(tex, 0);
    }
    if (g_blackCount < 64) g_black[g_blackCount++] = {tex, black};
    if (black) Log("smoke: a black %ux%u DXT3 smoke texture found; the cloud goes over it", d[6], d[7]);
    return black;
}

const DWORD* CurrentPsCode();

// The texture's size, 0 when not a 2D texture
void TextureSize(void* tex, u32* w, u32* h) {
    *w = *h = 0;
    if (!tex) return;
    typedef DWORD(WINAPI * TypeFn)(void*);
    typedef HRESULT(WINAPI * DescFn)(void*, UINT, u32*);
    void** vt = *(void***)tex;
    u32 d[8] = {};
    if (((TypeFn)vt[10])(tex) != 3 || FAILED(((DescFn)vt[17])(tex, 0, d))) return;
    *w = d[6];
    *h = d[7];
}

u32 g_smokeFrame = 0;             // Present count (WaterFrame)
u32 g_smokeMaskFrame = ~0u;       // the frame the mask sheet was last seen in
bool g_smokeSwap = false;         // Numpad 6: the two models swapped
UINT g_drawStartIndex = 0;        // DrawIndexedPrimitive's start index of the draw being made
UINT g_drawNumVerts = 0;          // DrawIndexedPrimitive's NumVertices of the draw being made

// The mask meshes. The PC port split each smoke model into two meshes of the same vertex count (44): the sheet and a copy that
// carries the 128x64 mask (its own draw, which the Xbox does not have). The copy is NOT the Xbox second UV (test22/23 matched it by
// place: the vertices are 10-12 units apart); the meshes are remembered to tell the models apart and logged once.
struct SmokeMaskMesh {
    void* vb;  // no reference kept: compared and locked only while the game draws from it
    UINT off, stride, first, count;
};
SmokeMaskMesh g_smokeMaskMeshes[4];
int g_smokeMaskMeshCount = 0;
typedef HRESULT(WINAPI* SmokeGetStreamFn)(void*, UINT, void**, UINT*, UINT*);
typedef HRESULT(WINAPI* SmokeVbLockFn)(void*, UINT, UINT, void**, DWORD);
typedef HRESULT(WINAPI* SmokeVbUnlockFn)(void*);
typedef ULONG(WINAPI* SmokeRelFn)(void*);

float HalfToFloat(u16 h);
void DumpSmokeMesh(void* dev, const char* what, UINT first, UINT count);

// At a mask draw: remember where its mesh lies
void NoteSmokeMaskMesh(void* dev) {
    void** dvt = *(void***)dev;
    void* vb = nullptr;
    UINT off = 0, stride = 0;
    ((SmokeGetStreamFn)dvt[101])(dev, 0, &vb, &off, &stride);
    if (vb) ((SmokeRelFn)(*(void***)vb)[2])(vb);
    if (!vb || !g_drawNumVerts || stride < 16) return;
    for (int i = 0; i < g_smokeMaskMeshCount; ++i)
        if (g_smokeMaskMeshes[i].vb == vb && g_smokeMaskMeshes[i].first == g_drawFirstVertex) return;
    if (g_smokeMaskMeshCount >= 4) return;
    g_smokeMaskMeshes[g_smokeMaskMeshCount++] = {vb, off, stride, g_drawFirstVertex, g_drawNumVerts};
    char what[24];
    wsprintfA(what, "mask %d", g_smokeMaskMeshCount);
    DumpSmokeMesh(dev, what, g_drawFirstVertex, g_drawNumVerts);
}

void* g_smokeLight = nullptr;     // the light buffer seen in s8 at a smoke draw of this frame
u32 g_smokeLightFrame = ~0u;
// The game's UV scroll (g_vScrlParam, c243 = scale x, y and offset u, v) at the two mask draws of the frame. The PC port gives the
// models' running scroll to their mask sheets; on the Xbox it moves the sheet (c200 = 1, 1, 0, -t for model 1 and +t for model 2:
// the two layers crawl in opposite directions), so it is taken from there for the sheets.
float g_smokeScroll[4] = {1.f, 1.f, 0.f, -4.89506f};
u32 g_smokeScrollFrame = ~0u;

// IEEE half to float (the PC vertex data keeps the UVs as FLOAT16)
float HalfToFloat(u16 h) {
    const u32 sign = (u32)(h & 0x8000u) << 16, exp = (h >> 10) & 31u, man = h & 0x3FFu;
    u32 bits;
    if (exp == 0) {
        float f = (float)man / 16777216.f;  // subnormal: man * 2^-24
        return sign ? -f : f;
    }
    bits = sign | ((exp == 31 ? 255u : exp + 112u) << 23) | (man << 13);
    float f;
    __builtin_memcpy(&f, &bits, 4);
    return f;
}

// The river's mesh once per mesh in the log: the vertex layout, the range of every element (place, UVs) and the first vertices.
// From the UV range against the size in the world follows how often the wave map repeats.
void DumpRiverMesh(void* dev) {
    struct Seen {
        void* vb;
        UINT first;
    };
    static Seen seen[6];
    static int seenCount = 0;
    typedef HRESULT(WINAPI * GetDeclFn)(void*, void**);
    typedef HRESULT(WINAPI * DeclElemsFn)(void*, void*, UINT*);
    void** dvt = *(void***)dev;
    void* vb[4] = {nullptr, nullptr, nullptr, nullptr};
    UINT off[4] = {0, 0, 0, 0}, stride[4] = {0, 0, 0, 0};
    const u8* ptr[4] = {nullptr, nullptr, nullptr, nullptr};
    ((SmokeGetStreamFn)dvt[101])(dev, 0, &vb[0], &off[0], &stride[0]);
    bool known = seenCount >= 6;
    for (int i = 0; i < seenCount; ++i) known |= seen[i].vb == vb[0] && seen[i].first == g_drawFirstVertex;
    if (known || !vb[0]) {
        if (vb[0]) ((SmokeRelFn)(*(void***)vb[0])[2])(vb[0]);
        return;
    }
    seen[seenCount++] = {vb[0], g_drawFirstVertex};
    for (int st = 1; st < 4; ++st) ((SmokeGetStreamFn)dvt[101])(dev, st, &vb[st], &off[st], &stride[st]);
    UINT count = g_drawNumVerts;
    if (count > 8192) count = 8192;
    for (int st = 0; st < 4; ++st) {
        void* p = nullptr;
        if (vb[st] && stride[st] && stride[st] <= 128 && count &&
            SUCCEEDED(((SmokeVbLockFn)(*(void***)vb[st])[11])(vb[st], off[st] + g_drawFirstVertex * stride[st], count * stride[st], &p, 0x10)))
            ptr[st] = (const u8*)p;
    }
    Log("river mesh %d: first vertex %u, %u vertices (%u read), strides %u %u %u %u, vs c243 %d %d %d %d (thousandths)", seenCount,
        g_drawFirstVertex, g_drawNumVerts, count, stride[0], stride[1], stride[2], stride[3], Milli(g_vsC243[0]), Milli(g_vsC243[1]),
        Milli(g_vsC243[2]), Milli(g_vsC243[3]));
    void* decl = nullptr;
    if (SUCCEEDED(((GetDeclFn)dvt[88])(dev, &decl)) && decl) {
        u8 el[64 * 8];
        UINT elems = 64;
        if (SUCCEEDED(((DeclElemsFn)(*(void***)decl)[4])(decl, el, &elems))) {
            for (UINT i = 0; i < elems && i < 64; ++i) {
                const u16 stream = *(const u16*)(el + i * 8), offset = *(const u16*)(el + i * 8 + 2);
                const u8 type = el[i * 8 + 4], usage = el[i * 8 + 6], index = el[i * 8 + 7];
                if (stream == 0xFF) break;
                // FLOAT1..4 = 0..3, FLOAT16_2 = 15, FLOAT16_4 = 16
                const int comps = type <= 3 ? type + 1 : type == 15 ? 2 : type == 16 ? 4 : 0;
                const bool half = type >= 15;
                if (!comps || stream > 3 || !ptr[stream] || offset + comps * (half ? 2u : 4u) > stride[stream]) {
                    Log("river mesh %d: element stream %u offset %u type %u usage %u index %u (not read)", seenCount, stream, offset, type, usage, index);
                    continue;
                }
                float lo[4] = {0, 0, 0, 0}, hi[4] = {0, 0, 0, 0}, head[3][4] = {};
                for (UINT v = 0; v < count; ++v) {
                    const u8* a = ptr[stream] + v * stride[stream] + offset;
                    for (int c = 0; c < comps; ++c) {
                        float f;
                        if (half)
                            f = HalfToFloat(*(const u16*)(a + c * 2));
                        else
                            __builtin_memcpy(&f, a + c * 4, 4);
                        if (!v || f < lo[c]) lo[c] = f;
                        if (!v || f > hi[c]) hi[c] = f;
                        if (v < 3) head[v][c] = f;
                    }
                }
                Log("river mesh %d: element stream %u offset %u type %u usage %u index %u: min %d %d %d %d, max %d %d %d %d (thousandths)", seenCount,
                    stream, offset, type, usage, index, Milli(lo[0]), Milli(lo[1]), Milli(lo[2]), Milli(lo[3]), Milli(hi[0]), Milli(hi[1]),
                    Milli(hi[2]), Milli(hi[3]));
                Log("river mesh %d:   first vertices %d %d %d %d | %d %d %d %d | %d %d %d %d", seenCount, Milli(head[0][0]), Milli(head[0][1]),
                    Milli(head[0][2]), Milli(head[0][3]), Milli(head[1][0]), Milli(head[1][1]), Milli(head[1][2]), Milli(head[1][3]),
                    Milli(head[2][0]), Milli(head[2][1]), Milli(head[2][2]), Milli(head[2][3]));
            }
        }
        ((SmokeRelFn)(*(void***)decl)[2])(decl);
    }
    for (int st = 0; st < 4; ++st) {
        if (ptr[st]) ((SmokeVbUnlockFn)(*(void***)vb[st])[12])(vb[st]);
        if (vb[st]) ((SmokeRelFn)(*(void***)vb[st])[2])(vb[st]);
    }
}

// Every vertex of a smoke mesh once in the log (place, UV, normal and the FLOAT16_2 tangent slot): the data to rebuild the Xbox
// second UV (the fade towards the ground) from
void DumpSmokeMesh(void* dev, const char* what, UINT first, UINT count) {
    void** dvt = *(void***)dev;
    void* vb[2] = {nullptr, nullptr};
    UINT off[2] = {0, 0}, stride[2] = {0, 0};
    const u8* ptr[2] = {nullptr, nullptr};
    if (count > 256) count = 256;
    for (int st = 0; st < 2; ++st) {
        ((SmokeGetStreamFn)dvt[101])(dev, st, &vb[st], &off[st], &stride[st]);
        void* p = nullptr;
        if (vb[st] && stride[st] && stride[st] <= 64 &&
            SUCCEEDED(((SmokeVbLockFn)(*(void***)vb[st])[11])(vb[st], off[st] + first * stride[st], count * stride[st], &p, 0x10)))
            ptr[st] = (const u8*)p;
    }
    Log("smoke mesh %s: first vertex %u, %u vertices, strides %u %u (place x y z | UV | normal | tangent slot, thousandths)", what,
        first, count, stride[0], stride[1]);
    for (UINT i = 0; i < count && ptr[0] && stride[0] >= 16; ++i) {
        const u8* a = ptr[0] + i * stride[0];
        float pos[3];
        __builtin_memcpy(pos, a, 12);
        const u16* uv = (const u16*)(a + 12);
        int nx = 0, ny = 0, nz = 0, tx = 0, ty = 0;
        if (ptr[1] && stride[1] >= 12) {
            const u16* b = (const u16*)(ptr[1] + i * stride[1]);
            nx = Milli(HalfToFloat(b[0]));
            ny = Milli(HalfToFloat(b[1]));
            nz = Milli(HalfToFloat(b[2]));
            tx = Milli(HalfToFloat(b[4]));
            ty = Milli(HalfToFloat(b[5]));
        }
        Log("smoke mesh %s v%u: %d %d %d | %d %d | %d %d %d | %d %d", what, i, Milli(pos[0]), Milli(pos[1]), Milli(pos[2]),
            Milli(HalfToFloat(uv[0])), Milli(HalfToFloat(uv[1])), nx, ny, nz, tx, ty);
    }
    for (int st = 0; st < 2; ++st) {
        if (ptr[st]) ((SmokeVbUnlockFn)(*(void***)vb[st])[12])(vb[st]);
        if (vb[st]) ((SmokeRelFn)(*(void***)vb[st])[2])(vb[st]);
    }
}

// Which smoke model this sheet draw is: 0 (black) or 1 (grey). The prologue has several smoke objects; each lies in the vertex
// buffer as [black sheet][its mask copy][grey sheet][its mask copy], every mesh of the same vertex count (44). So a sheet is the
// grey one when a sheet of its size lies two meshes before it and a mask mesh right before it. (test19-23 went by the draw order
// or by the first sheet seen: the game sorts translucent draws by distance and draws some sheets twice a frame.)
struct SmokeSheetMesh {
    void* vb;
    UINT first, count;
};
SmokeSheetMesh g_smokeSheets[16];
int g_smokeSheetCount = 0;
int SmokeModelOf(void* dev) {
    void** dvt = *(void***)dev;
    void* vb = nullptr;
    UINT off = 0, stride = 0;
    ((SmokeGetStreamFn)dvt[101])(dev, 0, &vb, &off, &stride);
    if (vb) ((SmokeRelFn)(*(void***)vb)[2])(vb);
    const UINT first = g_drawFirstVertex, n = g_drawNumVerts;
    bool known = false;
    for (int i = 0; i < g_smokeSheetCount; ++i) known |= g_smokeSheets[i].vb == vb && g_smokeSheets[i].first == first;
    if (!known && g_smokeSheetCount < 16) {
        g_smokeSheets[g_smokeSheetCount++] = {vb, first, n};
        char what[24];
        wsprintfA(what, "sheet %d", g_smokeSheetCount);
        DumpSmokeMesh(dev, what, first, n);
    }
    bool sheetBefore = false, maskBefore = false;
    for (int i = 0; i < g_smokeSheetCount; ++i)
        sheetBefore |= g_smokeSheets[i].vb == vb && g_smokeSheets[i].count == n && g_smokeSheets[i].first + 2 * n == first;
    for (int i = 0; i < g_smokeMaskMeshCount; ++i) maskBefore |= g_smokeMaskMeshes[i].vb == vb && g_smokeMaskMeshes[i].first + n == first;
    const int model = sheetBefore && maskBefore ? 1 : 0;
    static u32 told[16];
    static int toldCount = 0;
    const u32 key = first * 2u + (u32)model;
    bool said = false;
    for (int i = 0; i < toldCount; ++i) said |= told[i] == key;
    if (!said && toldCount < 16) {
        told[toldCount++] = key;
        Log("smoke: the sheet at first vertex %u (%u vertices) is model %d (%s)", first, n, model + 1,
            model ? "grey: a sheet and its mask mesh lie right before it" : "black");
    }
    return model;
}

// Draws a smoke sheet the Xbox way when this is one; false when the game draws it as it is
template <typename Draw> bool SmokeDraw(void* dev, Draw draw, HRESULT* hr) {
    if (!g_cfg.smokeFix || !g_stageTex[0]) return false;
    // The lit particle family (g_vDensity + g_tShadow): the game picks a variant by the lights near the smoke (ABD8D0 is one with
    // two point lights), so a fixed bytecode missed the smoke at some camera places and the game's black blob came back.
    const DWORD* code = CurrentPsCode();
    const bool plain = code == (const DWORD*)(uintptr_t)kSmokePlainPs;
    if (!plain && code != (const DWORD*)(uintptr_t)kSmokeDeferredPs && !CurrentPsIsSmoke()) return false;
    typedef HRESULT(WINAPI * GetRsFn)(void*, DWORD, DWORD*);
    typedef ULONG(WINAPI * RelFn)(void*);
    void** dvt = *(void***)dev;
    GetRsFn getRs = (GetRsFn)dvt[58];
    DWORD blend = 0, zwrite = 1;
    getRs(dev, 27 /*ALPHABLENDENABLE*/, &blend);
    getRs(dev, 14 /*ZWRITEENABLE*/, &zwrite);
    if (!blend || zwrite) return false;
    u32 w = 0, h = 0;
    TextureSize(g_stageTex[0], &w, &h);
    const bool sheet = w == 256 && h == 128, maskSheet = w == 128 && h == 64;
    if ((!sheet && !maskSheet) || !IsBlackDxt3(g_stageTex[0])) return false;
    const bool deferred = code == (const DWORD*)(uintptr_t)kSmokeDeferredPs || (code && NamesConstant(code, "g_tDeffered"));
    {
        static const DWORD* seen[16];
        static int seenCount = 0;
        bool known = false;
        for (int i = 0; i < seenCount; ++i) known |= seen[i] == code;
        if (!known && seenCount < 16) {
            seen[seenCount++] = code;
            Log("smoke: a %ux%u smoke sheet drawn by the game with particle shader %08X (%s)", w, h, (u32)(uintptr_t)code,
                deferred ? "deferred, light buffer" : plain ? "forward, the known one" : "forward, another light set");
        }
    }
    BuildSmokeShaders(dev);
    LoadSmokeCloud(dev);
    if (!g_smokeVs || !g_smokePs || !g_smokePsDef || !r_SetPs || !r_SetTexture || !r_SetVsConstF) return false;
    // the light buffer: bound in s8 for the deferred draws; kept for the forward ones of the same frame
    typedef HRESULT(WINAPI * GetTexFn)(void*, DWORD, void**);
    void* bound8 = nullptr;
    ((GetTexFn)dvt[64])(dev, 8, &bound8);  // GetTexture
    if (bound8) {
        ((RelFn)(*(void***)bound8)[2])(bound8);
        if (deferred) {
            if (g_smokeLight != bound8) {
                u32 lw = 0, lh = 0;
                TextureSize(bound8, &lw, &lh);
                Log("smoke: the light buffer of the deferred pass is %ux%u (s8 of the deferred smoke draw)", lw, lh);
            }
            g_smokeLight = bound8;
            g_smokeLightFrame = g_smokeFrame;
        }
    }
    typedef HRESULT(WINAPI * GetCFn)(void*, UINT, float*, UINT);
    if (maskSheet) {  // the Xbox draws no sheet of the bare mask: it is only read by the sheets
        g_smokeMask = g_stageTex[0];
        g_smokeMaskFrame = g_smokeFrame;
        NoteSmokeMaskMesh(dev);
        {
            float sc[4];
            ((GetCFn)dvt[95])(dev, 243, sc, 1);  // GetVertexShaderConstantF: the scroll the game set for this draw
            static int toldScroll = 0;
            static u32 lastTold = 0;
            if (toldScroll < 8 && g_smokeFrame - lastTold >= 120) {  // a few samples to see it run
                lastTold = g_smokeFrame;
                ++toldScroll;
                Log("smoke: the game's scroll at a mask draw (%s shader) of frame %u: %d %d %d %d (thousandths)",
                    deferred ? "deferred" : "forward", g_smokeFrame, Milli(sc[0]), Milli(sc[1]), Milli(sc[2]), Milli(sc[3]));
            }
            if (sc[3] != 0.f) {  // the running scroll (the very first frames give 0)
                for (int k = 0; k < 4; ++k) g_smokeScroll[k] = sc[k];
                g_smokeScrollFrame = g_smokeFrame;
            }
        }
        static bool told[2];
        if (!told[deferred]) {
            told[deferred] = true;
            Log("smoke: the bare 128x64 mask sheet (%s shader) left out, as on the Xbox; the mask is read by the 256x128 sheets",
                deferred ? "deferred" : "forward");
        }
        *hr = 0;
        return true;
    }
    // the mask draws are sorted among the sheets by distance too: a mask seen in the last 10 s of frames stands (the same texture
    // while the prologue lasts; a new level draws no smoke before its own mask is seen)
    if (!g_smokeMask || g_smokeFrame - g_smokeMaskFrame > 600) return false;
    const int model = SmokeModelOf(dev);
    const int no = model;
    const bool modelB = (model == 1) != g_smokeSwap;
    // the light buffer: the one the deferred draws bind in s8 (still bound at the forward draws), or seen in the last frames
    void* light = deferred || (bound8 && bound8 == g_smokeLight) ? bound8
                  : (g_smokeFrame - g_smokeLightFrame <= 2 ? g_smokeLight : nullptr);
    // the forward copy reads the light constants of ABD8D0 only; another forward variant without a light buffer stays the game's
    if (!light && !plain) {
        static bool told = false;
        if (!told) {
            told = true;
            Log("smoke: a sheet drawn with another forward particle shader (%08X) and no light buffer in the frame: left to the game",
                (u32)(uintptr_t)code);
        }
        return false;
    }
    void* diffuse = modelB && g_smokeCloud ? g_smokeCloud : g_stageTex[0];
    typedef HRESULT(WINAPI * GetVsFn)(void*, void**);
    typedef HRESULT(WINAPI * SetVsFn)(void*, void*);
    typedef HRESULT(WINAPI * GetSsFn)(void*, DWORD, DWORD, DWORD*);
    typedef HRESULT(WINAPI * SetSsFn)(void*, DWORD, DWORD, DWORD);
    GetSsFn getSs = (GetSsFn)dvt[68];
    SetSsFn setSs = (SetSsFn)dvt[69];
    // UV1 = UV * scale + offset, the running scroll the game sets at the mask draws (1, 1, 0, -t), as the Xbox c200 has it:
    // -t for model 1, +t for model 2 (the same t: the two layers crawl in opposite directions). The sheet wraps.
    float scroll[4];
    for (int k = 0; k < 4; ++k) scroll[k] = g_smokeScroll[k];
    {
        const float t = scroll[3] < 0.f ? -scroll[3] : scroll[3];
        scroll[3] = modelB ? t : -t;
    }
    float ownVs243[4];
    ((GetCFn)dvt[95])(dev, 243, ownVs243, 1);  // GetVertexShaderConstantF
    void* ownVs = nullptr;
    ((GetVsFn)dvt[93])(dev, &ownVs);
    void* ownPs = g_curPs;
    void* ownTex0 = g_stageTex[0];
    void* ownTex1 = g_stageTex[1];
    static const DWORD kStates[5] = {1 /*ADDRESSU*/, 2 /*ADDRESSV*/, 5 /*MAGFILTER*/, 6 /*MINFILTER*/, 7 /*MIPFILTER*/};
    static const DWORD kValues[5] = {1 /*WRAP*/, 1, 2 /*LINEAR*/, 2, 2 /*LINEAR*/};
    DWORD saved[2][5];
    for (int st = 0; st < 2; ++st)
        for (int i = 0; i < 5; ++i) {
            saved[st][i] = 0;
            getSs(dev, st, kStates[i], &saved[st][i]);
            setSs(dev, st, kStates[i], kValues[i]);
        }
    const bool set8 = light && light != bound8;
    if (set8) r_SetTexture(dev, 8, light);
    // the second UV in c250.zw: the opaque part of the mask (the Xbox value of every vertex above the lowest ones)
    static const float kUv2[4] = {0.f, 0.f, 0.05f, 0.5f};
    float ownVs250[4];
    ((GetCFn)dvt[95])(dev, 250, ownVs250, 1);
    r_SetVsConstF(dev, 250, kUv2, 1);
    ((SetVsFn)dvt[92])(dev, g_smokeVs);
    r_SetPs(dev, light ? g_smokePsDef : g_smokePs);
    r_SetTexture(dev, 0, diffuse);
    r_SetTexture(dev, 1, g_smokeMask);
    r_SetVsConstF(dev, 243, scroll, 1);
    *hr = draw();
    r_SetVsConstF(dev, 243, ownVs243, 1);
    r_SetTexture(dev, 1, TextureShown(ownTex1));  // the game's own objects back: as the hook would bind them
    r_SetTexture(dev, 0, TextureShown(ownTex0));
    r_SetPs(dev, ownPs);
    ((SetVsFn)dvt[92])(dev, ownVs);
    if (ownVs) ((RelFn)(*(void***)ownVs)[2])(ownVs);
    if (set8) r_SetTexture(dev, 8, bound8);
    r_SetVsConstF(dev, 250, ownVs250, 1);
    for (int st = 0; st < 2; ++st)
        for (int i = 0; i < 5; ++i) setSs(dev, st, kStates[i], saved[st][i]);
    static bool told[2][2];
    if (!told[modelB][light != nullptr]) {
        told[modelB][light != nullptr] = true;
        Log("smoke: model %d drawn as Xbox model %d (%s x the 128x64 mask at the second UV, V %s t), lit by %s", no + 1,
            modelB ? 2 : 1, modelB ? (g_smokeCloud ? "the Xbox grey sheet" : "the black sheet, no cloud.png") : "the black sheet",
            modelB ? "+" : "-", light ? "the light buffer (deferred)" : "the game's forward lights (no light buffer in this frame)");
    }
    return true;
}
// With TraceWater: every draw that reads the 256x256 cloud target (the smoke's noise picture) explained once per caller in
// UltimateFix\draw_<caller>.txt, and the other render targets it reads saved as cloud_<caller>_s<stage>.png
void ExplainCloudReader(void* dev, u32 from) {
    int cloud = -1;
    for (int st = 0; st < 4 && cloud < 0; ++st)
        if (SmallSquareTarget(g_stageTex[st]) == 256) cloud = st;
    if (cloud < 0) return;
    static u32 done[12];
    static int count = 0;
    for (int i = 0; i < count; ++i) if (done[i] == from) return;
    if (count >= 12) return;
    done[count++] = from;
    wchar_t path[MAX_PATH + 64];
    wsprintfW(path, L"%sUltimateFix\\draw_%08X.txt", g_paths.gameDir, from);
    WriteDrawFile(dev, from, path);
    char t[8][48];
    for (int st = 0; st < 8; ++st) DescribeTexture(g_stageTex[st], t[st]);
    Log("cloud: a draw from %08X reads the 256x256 cloud in s%d: s0 %s | s1 %s | s2 %s | s3 %s | s4 %s | s5 %s | s6 %s | s7 %s", from, cloud, t[0], t[1],
        t[2], t[3], t[4], t[5], t[6], t[7]);
    typedef HRESULT(WINAPI * SaveFn)(const wchar_t*, DWORD, void*, const void*);
    HMODULE d3dx = GetModuleHandleW(L"d3dx9_43.dll");
    SaveFn save = d3dx ? (SaveFn)(void*)GetProcAddress(d3dx, "D3DXSaveTextureToFileW") : nullptr;
    for (int st = 0; st < 8 && save; ++st) {
        if (!g_stageTex[st]) continue;
        // a full-size target (3840x2160, maybe 16-bit float) takes D3DX seconds to write as PNG: the picture stood still for 8 s
        void** tvt = *(void***)g_stageTex[st];
        typedef DWORD(WINAPI * TypeFn)(void*);
        typedef HRESULT(WINAPI * DescFn)(void*, UINT, void*);
        u32 dd[8] = {0};
        if (((TypeFn)tvt[10])(g_stageTex[st]) != 3 || FAILED(((DescFn)tvt[17])(g_stageTex[st], 0, dd)) || dd[6] > 1024 || dd[7] > 1024) continue;
        wsprintfW(path, L"%sUltimateFix\\cloud_%08X_s%d.png", g_paths.gameDir, from, st);
        const HRESULT hr = save(path, 3 /*PNG*/, g_stageTex[st], nullptr);
        Log("cloud:   s%d saved as %S (%s)", st, path, SUCCEEDED(hr) ? "ok" : "failed");
    }
}

// With TraceWater: the draws that write into a 256x256 A8R8G8B8 render target (where the cloud is made), once per caller and
// pixel shader, in UltimateFix\cloudw_<caller>_<shader>.txt with the textures they read saved as PNG
typedef HRESULT(WINAPI* SetRtFn)(void*, DWORD, void*);
SetRtFn r_SetRt = nullptr;

// ---- MarkerLightFix: the light pillar of an objective (issue 28) -----------------------------------------------------------
// The marker's model has two parts with one 128x128 DXT5 texture whose upper half (the pillar's colour) has alpha 0.46. The
// port draws the pillar itself (90 triangles) in the OPAQUE pass (depth write on, blending off) and its small part (8 triangles)
// in the transparent pass with blending off: a solid white cylinder. Read from a player's frame capture; what the first version
// of this fix blended (0.8.0) was only the small part, which is why nothing changed on screen.
// Now: the model is kept out of the depth pre-pass (FUN_006D69E0's draw at 6D6E1B), the opaque draw is put aside with all its
// device state (a state block) and drawn when the transparent pass begins, blended by its alpha, without writing depth.
// The texture is recognised by its content, checked once in a while per texture pointer.
struct MarkerDraw {
    void* state;  // IDirect3DStateBlock9 holding the device state of the put-aside draw
    DWORD prim;
    INT base;
    UINT minIdx, verts, start, count;
};
MarkerDraw g_markerDraws[4];
int g_markerCount = 0;

// Alpha of the first pixel of a DXT5 block.
static int Dxt5Alpha(const u8* block) {
    const int a0 = block[0], a1 = block[1], code = block[2] & 7;
    if (code == 0) return a0;
    if (code == 1) return a1;
    if (a0 > a1) return ((8 - code) * a0 + (code - 1) * a1) / 7;
    if (code == 6) return 0;
    if (code == 7) return 255;
    return ((6 - code) * a0 + (code - 1) * a1) / 5;
}

// The first lines of what the fix sees go to the log (a player's log is the only way to tell why it does nothing somewhere).
int g_markerSaid = 0;
bool IsMarkerTexture(void* tex) {
    if (!tex) return false;
    struct Seen { void* tex; u32 when; bool marker; };
    static Seen seen[64];
    static int next = 0;
    const u32 now = GetTickCount();
    for (Seen& e : seen)
        if (e.tex == tex && now - e.when < 3000) return e.marker;
    bool marker = false;
    void** vt = *(void***)tex;
    typedef DWORD(WINAPI * TypeFn)(void*);
    typedef HRESULT(WINAPI * DescFn)(void*, UINT, void*);
    typedef HRESULT(WINAPI * LockFn)(void*, UINT, void*, const RECT*, DWORD);
    typedef HRESULT(WINAPI * UnlockFn)(void*, UINT);
    u32 desc[8] = {0};
    // 128x128, DXT5 as the game ships it, or A8R8G8B8 / DXT3 if something re-made the texture
    if (((TypeFn)vt[10])(tex) == 3 && SUCCEEDED(((DescFn)vt[17])(tex, 0, desc)) && desc[6] == 128 && desc[7] == 128 && !(desc[2] & 1) &&
        (desc[0] == 0x35545844 || desc[0] == 0x34545844 || desc[0] == 21)) {
        struct { INT pitch; void* bits; } lock = {0, nullptr};
        const HRESULT hr = ((LockFn)vt[19])(tex, 0, &lock, nullptr, 0x10 /*READONLY*/);
        int a[6] = {-1, -1, -1, -1, -1, -1};
        if (SUCCEEDED(hr) && lock.bits && lock.pitch > 0) {
            const u8* b = (const u8*)lock.bits;
            static const int at[6][2] = {{0, 0}, {15, 7}, {31, 0}, {8, 14}, {0, 20}, {0, 30}};  // in 4x4 blocks
            for (int k = 0; k < 6; ++k) {
                if (desc[0] == 21) a[k] = b[at[k][1] * 4 * lock.pitch + at[k][0] * 16 + 3];
                else if (desc[0] == 0x35545844) a[k] = Dxt5Alpha(b + at[k][1] * lock.pitch + at[k][0] * 16);
                else a[k] = (b[at[k][1] * lock.pitch + at[k][0] * 16] & 0xF) * 17;  // DXT3: explicit 4-bit alpha
            }
            ((UnlockFn)vt[20])(tex, 0);
            // the upper half is the pillar's flat colour at alpha 117; the lower left corner is empty
            marker = a[4] < 24 && a[5] < 24;
            for (int k = 0; k < 4; ++k) marker = marker && a[k] >= 96 && a[k] <= 140;
        }
        if (g_markerSaid < 24) {
            ++g_markerSaid;
            Log("marker: a 128x128 texture %08X format %08X: lock %08X pitch %d, alpha %d %d %d %d | %d %d -> %s", (u32)(uintptr_t)tex, desc[0],
                (u32)hr, lock.pitch, a[0], a[1], a[2], a[3], a[4], a[5], marker ? "the objective's marker" : "not the marker");
        }
    }
    seen[next] = {tex, now, marker};
    next = (next + 1) % 64;
    return marker;
}

// ---- MarkerBrightness: the pillar's own colour, dimmed or raised (issue 28) ---------------------------------------------------
// At night the game's exposure lifts the whole picture and the pillar's green goes past white. The blend states cannot scale a
// colour that is also weighted by its alpha, and the pixel shader is the game's, so the pillar is drawn with a copy of its
// texture whose colours are scaled; the alpha stays. The copy is made again when the game's texture or the number changes, and
// every few seconds (the pointer of a freed texture can come back as another one).
void* g_markerDim = nullptr;
void* g_markerDimOf = nullptr;
int g_markerDimPercent = 0;
u32 g_markerDimWhen = 0;

static u16 Scale565(u16 c, int percent) {
    u32 r = ((c >> 11) & 31u) * (u32)percent / 100u, g = ((c >> 5) & 63u) * (u32)percent / 100u, b = (c & 31u) * (u32)percent / 100u;
    if (r > 31) r = 31;
    if (g > 63) g = 63;
    if (b > 31) b = 31;
    return (u16)((r << 11) | (g << 5) | b);
}

// The texture to draw the pillar with in place of `tex`, or null for `tex` itself (100 %, or the copy could not be made).
void* MarkerDimmed(void* dev, void* tex) {
    const int percent = g_cfg.markerBrightness;
    if (percent == 100 || !tex || tex == g_markerDim) return nullptr;
    const u32 now = GetTickCount();
    if (g_markerDim && g_markerDimOf == tex && g_markerDimPercent == percent && now - g_markerDimWhen < 3000) return g_markerDim;
    typedef ULONG(WINAPI * RelFn)(void*);
    typedef DWORD(WINAPI * CountFn)(void*);
    typedef HRESULT(WINAPI * DescFn)(void*, UINT, void*);
    typedef HRESULT(WINAPI * LockFn)(void*, UINT, void*, const RECT*, DWORD);
    typedef HRESULT(WINAPI * UnlockFn)(void*, UINT);
    if (g_markerDim) ((RelFn)(*(void***)g_markerDim)[2])(g_markerDim);
    g_markerDim = nullptr;
    g_markerDimOf = tex;
    g_markerDimPercent = percent;
    g_markerDimWhen = now;
    void** vt = *(void***)tex;
    u32 desc[8] = {0};
    if (FAILED(((DescFn)vt[17])(tex, 0, desc))) return nullptr;
    const u32 fmt = desc[0];
    const bool blocks = fmt == 0x35545844 || fmt == 0x34545844;  // DXT5, DXT3: the colours sit at byte 8 of a 16-byte block
    if (!blocks && fmt != 21) return nullptr;
    DWORD levels = ((CountFn)vt[13])(tex);
    if (levels < 1 || levels > 12 || !r_CreateTexture) return nullptr;
    void* copy = nullptr;
    if (FAILED(r_CreateTexture(dev, desc[6], desc[7], levels, 0, fmt, 1 /*MANAGED*/, &copy, nullptr)) || !copy) return nullptr;
    void** cvt = *(void***)copy;
    bool good = true;
    for (DWORD level = 0; level < levels && good; ++level) {
        u32 ld[8] = {0};
        struct { INT pitch; void* bits; } from = {0, nullptr}, to = {0, nullptr};
        if (FAILED(((DescFn)vt[17])(tex, level, ld)) || FAILED(((LockFn)vt[19])(tex, level, &from, nullptr, 0x10 /*READONLY*/))) {
            good = false;
            break;
        }
        if (SUCCEEDED(((LockFn)cvt[19])(copy, level, &to, nullptr, 0))) {
            const u32 rows = blocks ? (ld[7] + 3) / 4 : ld[7];
            const u32 rowBytes = blocks ? ((ld[6] + 3) / 4) * 16 : ld[6] * 4;
            if (from.bits && to.bits && from.pitch >= (INT)rowBytes && to.pitch >= (INT)rowBytes) {
                for (u32 y = 0; y < rows; ++y) {
                    const u8* s = (const u8*)from.bits + (size_t)y * from.pitch;
                    u8* d = (u8*)to.bits + (size_t)y * to.pitch;
                    __builtin_memcpy(d, s, rowBytes);
                    if (blocks) {
                        for (u32 x = 0; x + 16 <= rowBytes; x += 16) {
                            const u16 c0 = Scale565((u16)(d[x + 8] | (d[x + 9] << 8)), percent);
                            const u16 c1 = Scale565((u16)(d[x + 10] | (d[x + 11] << 8)), percent);
                            d[x + 8] = (u8)c0; d[x + 9] = (u8)(c0 >> 8);
                            d[x + 10] = (u8)c1; d[x + 11] = (u8)(c1 >> 8);
                        }
                    } else {
                        for (u32 x = 0; x + 4 <= rowBytes; x += 4)
                            for (int ch = 0; ch < 3; ++ch) {
                                const u32 v = (u32)d[x + ch] * (u32)percent / 100u;
                                d[x + ch] = (u8)(v > 255 ? 255 : v);
                            }
                    }
                }
            } else {
                good = false;
            }
            ((UnlockFn)cvt[20])(copy, level);
        } else {
            good = false;
        }
        ((UnlockFn)vt[20])(tex, level);
    }
    static int said = 0;
    if (said < 4) {
        ++said;
        Log("marker: brightness %d%%: a copy of the pillar's texture %08X (format %08X, %ux%u, %u levels) %s", percent, (u32)(uintptr_t)tex, fmt,
            desc[6], desc[7], (u32)levels, good ? "made" : "could not be filled, the game's texture is used");
    }
    if (!good) {
        ((RelFn)cvt[2])(copy);
        return nullptr;
    }
    g_markerDim = copy;
    return copy;
}

// Draws what was put aside, blended, and puts the device back as it was.
void MarkerFlush(void* dev) {
    if (!g_markerCount) return;
    void** dvt = *(void***)dev;
    typedef HRESULT(WINAPI * SetRsFn)(void*, DWORD, DWORD);
    typedef HRESULT(WINAPI * BlockFn)(void*, DWORD, void**);
    typedef HRESULT(WINAPI * ApplyFn)(void*);
    typedef ULONG(WINAPI * RelFn)(void*);
    const SetRsFn set = (SetRsFn)dvt[57];
    // The shader constants as they are now, read one by one. The state block below is meant to put everything back, but in
    // every log with light blue patches (issue #33) this function had run, and in none without them; a frame capture shows the
    // patches are draws of the transparent pass whose fog parameter (vertex constant c252, sent by the game once for the pass)
    // is zero. So after the put-aside draw the constants are written back from these copies as well, and the log says whether
    // the state block had left any of them changed.
    typedef HRESULT(WINAPI * GetCFn)(void*, UINT, float*, UINT);
    typedef HRESULT(WINAPI * SetCFn)(void*, UINT, const float*, UINT);
    static float vsBefore[256 * 4], psBefore[224 * 4], vsAfter[256 * 4], psAfter[224 * 4];  // the picture thread only
    const bool haveVs = SUCCEEDED(((GetCFn)dvt[95])(dev, 0, vsBefore, 256));
    const bool havePs = SUCCEEDED(((GetCFn)dvt[110])(dev, 0, psBefore, 224));
    void* current = nullptr;
    const bool saved = SUCCEEDED(((BlockFn)dvt[59])(dev, 1 /*D3DSBT_ALL*/, &current)) && current;
    {
        static int said = 0;
        if (said < 3) {
            ++said;
            Log("marker: %d put-aside draw(s) made blended (device state kept: %d)", g_markerCount, (int)saved);
        }
    }
    for (int i = 0; i < g_markerCount; ++i) {
        MarkerDraw& m = g_markerDraws[i];
        if (saved && SUCCEEDED(((ApplyFn)(*(void***)m.state)[5])(m.state))) {
            set(dev, 27, 1);   // ALPHABLENDENABLE
            set(dev, 19, 5);   // SRCBLEND = SRCALPHA
            set(dev, 20, 6);   // DESTBLEND = INVSRCALPHA
            set(dev, 14, 0);   // ZWRITEENABLE
            set(dev, 23, 4);   // ZFUNC = LESSEQUAL (the model is no longer in the depth pre-pass)
            {   // the texture of the put-aside draw came back with its state; the block taken above puts the stage back after
                typedef HRESULT(WINAPI * GetTexFn)(void*, DWORD, void**);
                void* own = nullptr;
                if (g_cfg.markerBrightness != 100 && SUCCEEDED(((GetTexFn)dvt[64])(dev, 0, &own)) && own) {
                    void* dim = MarkerDimmed(dev, own);
                    if (dim) r_SetTexture(dev, 0, dim);
                    ((RelFn)(*(void***)own)[2])(own);
                }
            }
            r_DrawIp(dev, m.prim, m.base, m.minIdx, m.verts, m.start, m.count);
        }
        ((RelFn)(*(void***)m.state)[2])(m.state);
        m.state = nullptr;
    }
    g_markerCount = 0;
    if (saved) {
        const HRESULT back = ((ApplyFn)(*(void***)current)[5])(current);
        ((RelFn)(*(void***)current)[2])(current);
        int vsDiff = -1, psDiff = -1;
        if (haveVs && SUCCEEDED(((GetCFn)dvt[95])(dev, 0, vsAfter, 256))) {
            const u32* x = (const u32*)vsBefore;
            const u32* y = (const u32*)vsAfter;
            for (int i = 0; i < 256 * 4 && vsDiff < 0; ++i)
                if (x[i] != y[i]) vsDiff = i / 4;
        }
        if (havePs && SUCCEEDED(((GetCFn)dvt[110])(dev, 0, psAfter, 224))) {
            const u32* x = (const u32*)psBefore;
            const u32* y = (const u32*)psAfter;
            for (int i = 0; i < 224 * 4 && psDiff < 0; ++i)
                if (x[i] != y[i]) psDiff = i / 4;
        }
        // past the mod's own hooks: what was read from the device has been through them already
        if (haveVs) (r_SetVsConstF ? r_SetVsConstF : (SetCFn)dvt[94])(dev, 0, vsBefore, 256);
        if (havePs) (r_SetPsConstF ? r_SetPsConstF : (SetCFn)dvt[109])(dev, 0, psBefore, 224);
        static int told = 0;
        if (told < 6 && (FAILED(back) || vsDiff >= 0 || psDiff >= 0 || told == 0)) {
            ++told;
            Log("marker: after the put-aside draw the state block gave %08X; first vertex constant it left changed: %d, pixel constant: %d "
                "(-1 = none); the constants are written back from copies (read: %d %d); fog parameter c252 was %d %d (thousandths)",
                (u32)back, vsDiff, psDiff, (int)haveVs, (int)havePs, Milli(vsBefore[252 * 4]), Milli(vsBefore[252 * 4 + 1]));
        }
    }
}

// The marker's part of a draw call. Returns true when the call is finished here (*result is what to return).
bool MarkerDrawHook(void* dev, u32 from, DWORD prim, INT base, UINT minIdx, UINT verts, UINT start, UINT count, HRESULT* result) {
    void** dvt = *(void***)dev;
    typedef HRESULT(WINAPI * GetRsFn)(void*, DWORD, DWORD*);
    typedef HRESULT(WINAPI * SetRsFn)(void*, DWORD, DWORD);
    const GetRsFn get = (GetRsFn)dvt[58];
    const SetRsFn set = (SetRsFn)dvt[57];
    const bool model = from == 0x6D7B53u || from == 0x6D6E1Bu;
    const bool marker = model && g_cfg.markerLightFix && IsMarkerTexture(g_stageTex[0]);
    if (!marker) {
        if (g_markerCount) {  // the transparent pass begins, or another kind of draw: what was put aside goes in now
            DWORD zWrite = 1;
            if (from == 0x6D7B53u) get(dev, 14, &zWrite);
            if (from != 0x6D7B53u || !zWrite) MarkerFlush(dev);
        }
        return false;
    }
    static int told = 0;
    if (g_markerSaid < 40) {
        DWORD zw = 9, bl = 9;
        get(dev, 14, &zw);
        get(dev, 27, &bl);
        ++g_markerSaid;
        Log("marker: draw from %08X, %u primitives, depth write %u, blending %u", from, count, zw, bl);
    }
    if (from == 0x6D6E1Bu) {  // the depth pre-pass: a light pillar is not a wall
        *result = 0;
        return true;
    }
    DWORD zWrite = 1, blend = 1, src = 0, dst = 0;
    get(dev, 14, &zWrite);
    get(dev, 27, &blend);
    if (blend) {  // the game blends it itself here
        MarkerFlush(dev);
        get(dev, 19, &src);
        get(dev, 20, &dst);
        static DWORD saidSrc = 0xFFFF, saidDst = 0xFFFF;
        if ((src != saidSrc || dst != saidDst) && g_markerSaid < 60) {  // how the game blends it: the numbers are D3DBLEND values
            saidSrc = src;
            saidDst = dst;
            ++g_markerSaid;
            DWORD atest = 9, aref = 0, cull = 9;
            get(dev, 15, &atest);
            get(dev, 24, &aref);
            get(dev, 22, &cull);
            Log("marker: the game blends it with source %u, destination %u (alpha test %u ref %u, cull %u)%s", src, dst, atest, aref, cull,
                dst == 2 ? ": added to the picture, drawn by its alpha instead" : "");
        }
        // Added to the picture (destination ONE) the pillar's light bands burn out to white where its front and back overlap; on
        // the console they stay yellow-green over a green that lets the wall through (a frame of a player's video, issue #28):
        // plain blending by the texture's alpha. Only the destination factor is changed, and only for this draw.
        void* const dimmed = MarkerDimmed(dev, g_stageTex[0]);
        if (dst != 2 && !dimmed) return false;
        if (dimmed) r_SetTexture(dev, 0, dimmed);
        if (dst == 2) {
            set(dev, 19, 5);  // SRCALPHA
            set(dev, 20, 6);  // INVSRCALPHA
        }
        *result = r_DrawIp(dev, prim, base, minIdx, verts, start, count);
        if (dst == 2) {
            set(dev, 19, src);
            set(dev, 20, dst);
        }
        if (dimmed) r_SetTexture(dev, 0, TextureShown(g_stageTex[0]));
        return true;
    }
    if (zWrite) {  // the opaque pass: put aside
        typedef HRESULT(WINAPI * BlockFn)(void*, DWORD, void**);
        void* state = nullptr;
        const HRESULT made = g_markerCount < 4 ? ((BlockFn)dvt[59])(dev, 1 /*D3DSBT_ALL*/, &state) : (HRESULT)-1;
        if (FAILED(made) && g_markerSaid < 48) {
            ++g_markerSaid;
            Log("marker: no state block (%08X, %d put aside): the game's own draw", (u32)made, g_markerCount);
        }
        if (SUCCEEDED(made) && state) {
            g_markerDraws[g_markerCount++] = {state, prim, base, minIdx, verts, start, count};
            if (!told++) Log("marker: the objective's light pillar (%u triangles) is taken out of the opaque pass and blended by its alpha", count);
            *result = 0;
            return true;
        }
        return false;  // no state block: the game's own draw
    }
    MarkerFlush(dev);  // the pillar first, then this small part of the same model, blended the same way
    get(dev, 19, &src);
    get(dev, 20, &dst);
    set(dev, 27, 1);
    set(dev, 19, 5);
    set(dev, 20, 6);
    void* const dimmed = MarkerDimmed(dev, g_stageTex[0]);
    if (dimmed) r_SetTexture(dev, 0, dimmed);
    *result = r_DrawIp(dev, prim, base, minIdx, verts, start, count);
    if (dimmed) r_SetTexture(dev, 0, TextureShown(g_stageTex[0]));
    set(dev, 27, 0);
    set(dev, 19, src);
    set(dev, 20, dst);
    return true;
}

void* g_rt0 = nullptr;
HRESULT WINAPI H_SetRt(void* dev, DWORD index, void* surface) {
    if (index == 0) {
        if (ProfHere()) ++g_prof.targets;
        if (g_markerCount && surface != g_rt0) MarkerFlush(dev);  // while the scene's target is still bound
        g_rt0 = surface;
    }
    return r_SetRt(dev, index, surface);
}
void ExplainCloudWriter(void* dev, u32 from) {
    if (!g_rt0) return;
    typedef HRESULT(WINAPI * SurfDescFn)(void*, u32*);
    u32 d[8] = {};
    if (FAILED(((SurfDescFn)(*(void***)g_rt0)[12])(g_rt0, d)) || d[6] != 256 || d[7] != 256 || d[0] != 21 /*A8R8G8B8*/) return;
    static u32 done[16];
    static int count = 0;
    const u32 key = from * 31u + (u32)(uintptr_t)g_curPs;
    for (int i = 0; i < count; ++i) if (done[i] == key) return;
    if (count >= 16) return;
    done[count++] = key;
    wchar_t path[MAX_PATH + 64];
    wsprintfW(path, L"%sUltimateFix\\cloudw_%08X_%08X.txt", g_paths.gameDir, from, (u32)(uintptr_t)g_curPs);
    WriteDrawFile(dev, from, path);
    char t[4][48];
    for (int st = 0; st < 4; ++st) DescribeTexture(g_stageTex[st], t[st]);
    Log("cloud: a draw from %08X (shader %08X) writes a 256x256 target (%08X): s0 %s | s1 %s | s2 %s | s3 %s", from, (u32)(uintptr_t)g_curPs,
        (u32)(uintptr_t)g_rt0, t[0], t[1], t[2], t[3]);
    typedef HRESULT(WINAPI * SaveFn)(const wchar_t*, DWORD, void*, const void*);
    HMODULE d3dx = GetModuleHandleW(L"d3dx9_43.dll");
    SaveFn save = d3dx ? (SaveFn)(void*)GetProcAddress(d3dx, "D3DXSaveTextureToFileW") : nullptr;
    for (int st = 0; st < 4 && save; ++st) {
        if (!g_stageTex[st]) continue;
        wsprintfW(path, L"%sUltimateFix\\cloudw_%08X_%08X_s%d.png", g_paths.gameDir, from, (u32)(uintptr_t)g_curPs, st);
        save(path, 3 /*PNG*/, g_stageTex[st], nullptr);
    }
}

void ExplainSmoke(void* dev, u32 from) {
    // the smoke particles only: blended (ALPHABLENDENABLE 1), no depth writes, a DXT3 texture; the same shader family also draws
    // opaque characters, which filled the first list
    typedef HRESULT(WINAPI * GetRsFn)(void*, DWORD, DWORD*);
    GetRsFn getRs = (GetRsFn)(*(void***)dev)[58];
    DWORD blend = 0, zwrite = 1;
    getRs(dev, 27 /*ALPHABLENDENABLE*/, &blend);
    getRs(dev, 14 /*ZWRITEENABLE*/, &zwrite);
    void* t0 = g_stageTex[0];
    if (!blend || zwrite || !t0) return;
    void** vt = *(void***)t0;
    typedef DWORD(WINAPI * TypeFn)(void*);
    typedef HRESULT(WINAPI * DescFn)(void*, UINT, void*);
    u32 desc[8] = {0};
    if (((TypeFn)vt[10])(t0) != 3 || FAILED(((DescFn)vt[17])(t0, 0, desc)) || desc[0] != 0x33545844u /*DXT3*/) return;
    NoteSmokeMaterial();
    static u32 seen[16];
    static int count = 0;
    const u32 tex = (u32)(uintptr_t)t0;
    for (int i = 0; i < count; ++i) if (seen[i] == tex) return;
    if (count >= 16) return;
    seen[count++] = tex;
    wchar_t path[MAX_PATH + 64];
    wsprintfW(path, L"%sUltimateFix\\smoke_%08X_%08X.txt", g_paths.gameDir, from, tex);
    WriteDrawFile(dev, from, path);
    Log("smoke: a particle draw explained (%ux%u DXT3 texture %08X)", desc[6], desc[7], tex);
    typedef HRESULT(WINAPI * SaveFn)(const wchar_t*, DWORD, void*, const void*);
    HMODULE d3dx = GetModuleHandleW(L"d3dx9_43.dll");
    SaveFn save = d3dx ? (SaveFn)(void*)GetProcAddress(d3dx, "D3DXSaveTextureToFileW") : nullptr;
    if (save) {
        wsprintfW(path, L"%sUltimateFix\\smoke_%08X_%08X.png", g_paths.gameDir, from, tex);
        save(path, 3 /*PNG*/, t0, nullptr);
    }
}
void DumpDraw(void* dev, u32 from) {
    static u32 done[8];
    static int doneCount = 0;
    for (int i = 0; i < doneCount; ++i) if (done[i] == from) return;
    if (doneCount >= 8) return;
    done[doneCount++] = from;
    wchar_t path[MAX_PATH + 64];
    wsprintfW(path, L"%sUltimateFix\\draw_%08X.txt", g_paths.gameDir, from);
    WriteDrawFile(dev, from, path);
}
void WriteDrawFile(void* dev, u32 from, const wchar_t* path) {
    const DWORD* code = nullptr;
    for (int i = 0; i < g_psCount && !code; ++i) if (g_psObj[i] == g_curPs) code = g_psCode[i];
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD put;
    char line[256];
    int n = wsprintfA(line, "draw from %08X, pixel shader %08X, bytecode at %08X\r\n\r\n", from, (u32)(uintptr_t)g_curPs, (u32)(uintptr_t)code);
    WriteFile(f, line, n, &put, nullptr);
    typedef HRESULT(WINAPI * DisFn)(const DWORD*, BOOL, const char*, void**);
    HMODULE d3dx = GetModuleHandleW(L"d3dx9_43.dll");
    DisFn dis = d3dx ? (DisFn)(void*)GetProcAddress(d3dx, "D3DXDisassembleShader") : nullptr;
    void* buf = nullptr;
    if (code && dis && SUCCEEDED(dis(code, FALSE, nullptr, &buf)) && buf) {
        void** vt = *(void***)buf;
        typedef void*(WINAPI * PtrFn)(void*);
        typedef DWORD(WINAPI * SizeFn)(void*);
        typedef ULONG(WINAPI * RelFn)(void*);
        const char* text = (const char*)((PtrFn)vt[3])(buf);
        DWORD size = ((SizeFn)vt[4])(buf);
        while (size && text[size - 1] == 0) --size;
        WriteFile(f, text, size, &put, nullptr);
        ((RelFn)vt[2])(buf);
    } else {
        n = wsprintfA(line, "(no disassembly)\r\n");
        WriteFile(f, line, n, &put, nullptr);
    }
    n = wsprintfA(line, "\r\nPS constants (thousandths):\r\n");
    WriteFile(f, line, n, &put, nullptr);
    for (int r = 0; r < 32; ++r) {
        n = wsprintfA(line, "c%d %d %d %d %d\r\n", r, Milli(g_psCx[r][0]), Milli(g_psCx[r][1]), Milli(g_psCx[r][2]), Milli(g_psCx[r][3]));
        WriteFile(f, line, n, &put, nullptr);
    }
    typedef HRESULT(WINAPI * GetRsFn)(void*, DWORD, DWORD*);
    GetRsFn getRs = (GetRsFn)(*(void***)dev)[58];  // IDirect3DDevice9::GetRenderState
    static const struct { DWORD id; const char* name; } states[] = {
        {7, "ZENABLE"}, {14, "ZWRITEENABLE"}, {15, "ALPHATESTENABLE"}, {24, "ALPHAREF"}, {25, "ALPHAFUNC"}, {27, "ALPHABLENDENABLE"},
        {19, "SRCBLEND"}, {20, "DESTBLEND"}, {171, "BLENDOP"}, {206, "SEPARATEALPHABLENDENABLE"}, {207, "SRCBLENDALPHA"},
        {208, "DESTBLENDALPHA"}, {209, "BLENDOPALPHA"}, {168, "COLORWRITEENABLE"}, {22, "CULLMODE"}, {28, "FOGENABLE"}, {194, "SRGBWRITEENABLE"}};
    n = wsprintfA(line, "\r\nrender states:\r\n");
    WriteFile(f, line, n, &put, nullptr);
    for (const auto& st : states) {
        DWORD v = 0;
        getRs(dev, st.id, &v);
        n = wsprintfA(line, "%s = %u\r\n", st.name, v);
        WriteFile(f, line, n, &put, nullptr);
    }
    // the vertex shader (its bytecode from the device), its constants that are not zero, the vertex layout and the first vertices
    typedef HRESULT(WINAPI * GetVsFn)(void*, void**);
    typedef HRESULT(WINAPI * GetFuncFn)(void*, void*, UINT*);
    typedef HRESULT(WINAPI * GetVsConstFn)(void*, UINT, float*, UINT);
    typedef ULONG(WINAPI * RelFn2)(void*);
    void** dvt = *(void***)dev;
    void* vs = nullptr;
    if (SUCCEEDED(((GetVsFn)dvt[93])(dev, &vs)) && vs) {
        UINT size = 0;
        ((GetFuncFn)(*(void***)vs)[4])(vs, nullptr, &size);
        DWORD* vcode = size && size < (1u << 20) ? (DWORD*)VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE) : nullptr;
        if (vcode && SUCCEEDED(((GetFuncFn)(*(void***)vs)[4])(vs, vcode, &size))) {
            n = wsprintfA(line, "\r\nvertex shader %08X:\r\n", (u32)(uintptr_t)vs);
            WriteFile(f, line, n, &put, nullptr);
            void* vbuf = nullptr;
            if (dis && SUCCEEDED(dis(vcode, FALSE, nullptr, &vbuf)) && vbuf) {
                void** bvt = *(void***)vbuf;
                typedef void*(WINAPI * PtrFn2)(void*);
                typedef DWORD(WINAPI * SizeFn2)(void*);
                const char* text = (const char*)((PtrFn2)bvt[3])(vbuf);
                DWORD tsize = ((SizeFn2)bvt[4])(vbuf);
                while (tsize && text[tsize - 1] == 0) --tsize;
                WriteFile(f, text, tsize, &put, nullptr);
                ((RelFn2)bvt[2])(vbuf);
            }
        }
        if (vcode) VirtualFree(vcode, 0, MEM_RELEASE);
        ((RelFn2)(*(void***)vs)[2])(vs);
    }
    static float vc[256][4];
    if (SUCCEEDED(((GetVsConstFn)dvt[95])(dev, 0, &vc[0][0], 256))) {
        n = wsprintfA(line, "\r\nVS constants that are not zero (thousandths):\r\n");
        WriteFile(f, line, n, &put, nullptr);
        for (int r = 0; r < 256; ++r) {
            if (vc[r][0] == 0.f && vc[r][1] == 0.f && vc[r][2] == 0.f && vc[r][3] == 0.f) continue;
            n = wsprintfA(line, "c%d %d %d %d %d\r\n", r, Milli(vc[r][0]), Milli(vc[r][1]), Milli(vc[r][2]), Milli(vc[r][3]));
            WriteFile(f, line, n, &put, nullptr);
        }
    }
    typedef HRESULT(WINAPI * GetDeclFn)(void*, void**);
    typedef HRESULT(WINAPI * DeclElemsFn)(void*, void*, UINT*);
    void* decl = nullptr;
    if (SUCCEEDED(((GetDeclFn)dvt[88])(dev, &decl)) && decl) {
        u8 el[64 * 8];
        UINT count = 64;
        if (SUCCEEDED(((DeclElemsFn)(*(void***)decl)[4])(decl, el, &count))) {
            n = wsprintfA(line, "\r\nvertex layout (stream offset type usage index):\r\n");
            WriteFile(f, line, n, &put, nullptr);
            for (UINT i = 0; i < count && i < 64; ++i) {
                const u16 stream = *(const u16*)(el + i * 8), offset = *(const u16*)(el + i * 8 + 2);
                if (stream == 0xFF) break;
                n = wsprintfA(line, "%u %u %u %u %u\r\n", stream, offset, el[i * 8 + 4], el[i * 8 + 6], el[i * 8 + 7]);
                WriteFile(f, line, n, &put, nullptr);
            }
        }
        ((RelFn2)(*(void***)decl)[2])(decl);
    }
    typedef HRESULT(WINAPI * GetStreamFn)(void*, UINT, void**, UINT*, UINT*);
    typedef HRESULT(WINAPI * VbLockFn)(void*, UINT, UINT, void**, DWORD);
    typedef HRESULT(WINAPI * VbUnlockFn)(void*);
    void* vb = nullptr;
    UINT vbOffset = 0, stride = 0;
    if (SUCCEEDED(((GetStreamFn)dvt[101])(dev, 0, &vb, &vbOffset, &stride)) && vb) {
        const UINT first = vbOffset + g_drawFirstVertex * stride, bytes = stride * 8;
        void* ptr = nullptr;
        if (stride && stride <= 256 && SUCCEEDED(((VbLockFn)(*(void***)vb)[11])(vb, first, bytes, &ptr, 0x10 /*READONLY*/)) && ptr) {
            n = wsprintfA(line, "\r\nfirst 8 vertices of stream 0 (stride %u, as floats in thousandths and as hex):\r\n", stride);
            WriteFile(f, line, n, &put, nullptr);
            for (int v = 0; v < 8; ++v) {
                const u32* w = (const u32*)((const u8*)ptr + v * stride);
                for (UINT k = 0; k < stride / 4; ++k) {
                    float fv;
                    __builtin_memcpy(&fv, &w[k], 4);
                    const bool plain = (fv > -1.0e6f && fv < 1.0e6f);
                    n = plain ? wsprintfA(line, "%d/%08X ", Milli(fv), w[k]) : wsprintfA(line, "-/%08X ", w[k]);
                    WriteFile(f, line, n, &put, nullptr);
                }
                WriteFile(f, "\r\n", 2, &put, nullptr);
            }
            ((VbUnlockFn)(*(void***)vb)[12])(vb);
        } else {
            n = wsprintfA(line, "\r\nstream 0: stride %u, the vertex buffer could not be read\r\n", stride);
            WriteFile(f, line, n, &put, nullptr);
        }
        ((RelFn2)(*(void***)vb)[2])(vb);
    }
    CloseHandle(f);
    Log("water: the draw from %08X explained in %S", from, path);
}

// [Debug] TraceWater=1: the draw scan (Numpad 3). The game's draws of a frame are grouped by where in DP.exe they come from and the
// pixel shader they use (a smoke made of many particles is one group). The scan leaves out one group per frame and measures the
// brightness of the middle of the picture (a 64x64 patch read back at Present, before the mod's own filters); every 8th frame
// leaves out nothing, for the baseline. Groups whose absence makes the middle brighter go to the log, the ten strongest are listed
// at the end whatever their size, and the three strongest are explained in UltimateFix\hunt_<caller>_<shader>.txt with their
// textures saved as PNG. Standing still keeps the picture the same from frame to frame.
struct DrawGroup {
    u32 from, shader, tex0, tex1;  // a smoke of many particles shares its textures; the scenery behind it uses other ones
};
struct ScanHit {
    int group, gain, draws;
    u32 from, shader, count, tex0, tex1;
    char tex[4][40];
};
constexpr int kMaxGroups = 4096;
constexpr int kGroupSlots = 8192;  // open hash: group index + 1, 0 empty
u16 g_groupSlot[kGroupSlots];
DrawGroup g_groups[kMaxGroups];
int g_groupCount = 0;
struct DrawScan {
    bool on, survey;       // survey: the coming frame lists the groups
    int next;              // the group to leave out next
    int skipping;          // the group left out in the frame being drawn now, -1 none
    int frames, measured;
    int base, baseCount;   // running baseline (sum of R+G+B, 0..765)
    int first;             // brightness with every draw, -1 unknown
    int allCount;          // groups measured
    int hits;
    int explain[3], explainCount, explainStep;
    DWORD lastNotice;
} g_scan;
ScanHit* g_effect = nullptr;  // per group (VirtualAlloc'd, kMaxGroups): its effect once measured, draws 0 = not measured
ScanHit g_skipInfo;        // the left-out group in this frame: its first draw, and how many were left out
int g_explainGroup = -1;   // explain the first draw of this group in the coming frame (not left out)
int g_huntDraws = 0;       // the game's draws so far in this frame
void* g_huntDev = nullptr;

int GroupOf(u32 from, u32 shader, u32 tex0, u32 tex1, bool add) {
    u32 h = (from * 2654435761u) ^ (shader * 40503u) ^ (tex0 * 2246822519u) ^ (tex1 * 3266489917u);
    for (int probe = 0; probe < kGroupSlots; ++probe, ++h) {
        u16& slot = g_groupSlot[h & (kGroupSlots - 1)];
        if (!slot) {
            if (!add || g_groupCount >= kMaxGroups) return -1;
            g_groups[g_groupCount] = {from, shader, tex0, tex1};
            slot = (u16)(++g_groupCount);
            return g_groupCount - 1;
        }
        const DrawGroup& g = g_groups[slot - 1];
        if (g.from == from && g.shader == shader && g.tex0 == tex0 && g.tex1 == tex1) return slot - 1;
    }
    return -1;
}

void SaveStagePng(void* tex, int stage, u32 from) {
    typedef HRESULT(WINAPI * SaveFn)(const wchar_t*, DWORD, void*, const void*);
    HMODULE d3dx = GetModuleHandleW(L"d3dx9_43.dll");
    SaveFn save = d3dx ? (SaveFn)(void*)GetProcAddress(d3dx, "D3DXSaveTextureToFileW") : nullptr;
    if (!save || !tex) return;
    wchar_t path[MAX_PATH + 64];
    wsprintfW(path, L"%sUltimateFix\\hunt_%08X_%08X_s%d.png", g_paths.gameDir, from, (u32)(uintptr_t)g_curPs, stage);
    const HRESULT hr = save(path, 3 /*D3DXIFF_PNG*/, tex, nullptr);
    Log("hunt:   s%d saved as %S (%s)", stage, path, SUCCEEDED(hr) ? "ok" : "failed");
}

extern "C" IMAGE_DOS_HEADER __ImageBase;

// true: leave this draw out
bool HuntSkips(void* dev, u32 from, UINT count) {
    static u32 selfLo = 0, selfHi = 0;
    if (!selfLo) {
        const u8* volatile base = (const u8*)&__ImageBase;
        selfLo = (u32)(uintptr_t)base;
        selfHi = selfLo + ((const IMAGE_NT_HEADERS*)(base + ((const IMAGE_DOS_HEADER*)base)->e_lfanew))->OptionalHeader.SizeOfImage;
    }
    if (from >= selfLo && from < selfHi) return false;  // the mod's own drawing (menu, filters) is not counted
    if (!g_scan.on && g_explainGroup < 0) return false;
    g_huntDev = dev;
    ++g_huntDraws;
    const u32 shader = (u32)(uintptr_t)g_curPs, tex0 = (u32)(uintptr_t)g_stageTex[0], tex1 = (u32)(uintptr_t)g_stageTex[1];
    if (g_scan.survey) {
        GroupOf(from, shader, tex0, tex1, true);
        return false;
    }
    auto same = [&](const DrawGroup& g) { return g.from == from && g.shader == shader && g.tex0 == tex0 && g.tex1 == tex1; };
    if (g_explainGroup >= 0 && same(g_groups[g_explainGroup])) {
        g_explainGroup = -1;
        char t[4][48];
        for (int st = 0; st < 4; ++st) DescribeTexture(g_stageTex[st], t[st]);
        Log("hunt: explained: %u primitives from %08X, pixel shader %08X: s0 %s | s1 %s | s2 %s | s3 %s", count, from, shader, t[0], t[1], t[2], t[3]);
        wchar_t path[MAX_PATH + 64];
        wsprintfW(path, L"%sUltimateFix\\hunt_%08X_%08X.txt", g_paths.gameDir, from, shader);
        WriteDrawFile(dev, from, path);
        for (int st = 0; st < 4; ++st) SaveStagePng(g_stageTex[st], st, from);
        return false;
    }
    if (!g_scan.on || g_scan.skipping < 0) return false;
    if (!same(g_groups[g_scan.skipping])) return false;
    if (g_skipInfo.draws++ == 0) {
        g_skipInfo.from = from;
        g_skipInfo.shader = shader;
        g_skipInfo.count = count;
        g_skipInfo.tex0 = tex0;
        g_skipInfo.tex1 = tex1;
        for (int st = 0; st < 4; ++st) {
            char t[48];
            DescribeTexture(g_stageTex[st], t);
            lstrcpynA(g_skipInfo.tex[st], t, 40);
        }
    }
    return true;
}

// The brightness (R+G+B, 0..765) of the 64x64 middle of the back buffer, or -1
int MiddleBrightness(void* dev) {
    if (!dev) return -1;
    void** vt = *(void***)dev;
    typedef HRESULT(WINAPI * GetBbFn)(void*, UINT, UINT, DWORD, void**);
    typedef HRESULT(WINAPI * GetRtDataFn)(void*, void*, void*);
    typedef HRESULT(WINAPI * PlainFn)(void*, UINT, UINT, DWORD, DWORD, void**, void*);
    typedef HRESULT(WINAPI * SurfDescFn)(void*, u32*);
    typedef HRESULT(WINAPI * LockFn)(void*, void*, const RECT*, DWORD);
    typedef HRESULT(WINAPI * UnlockFn)(void*);
    typedef ULONG(WINAPI * RelFn)(void*);
    void *bb = nullptr, *rt = nullptr, *sys = nullptr;
    int result = -1;
    CreateSurfaceFn mkRt = r_CreateRenderTarget ? r_CreateRenderTarget : (CreateSurfaceFn)vt[kCreateRenderTarget];
    StretchRectFn stretch = r_StretchRect ? r_StretchRect : (StretchRectFn)vt[kStretchRect];
    if (SUCCEEDED(((GetBbFn)vt[18])(dev, 0, 0, 0, &bb)) && bb) {
        u32 d[8] = {};
        ((SurfDescFn)(*(void***)bb)[12])(bb, d);  // Format, Type, Usage, Pool, MultiSampleType, Quality, Width, Height
        const LONG w = (LONG)d[6], h = (LONG)d[7];
        const RECT src = {w / 2 - 32, h / 2 - 32, w / 2 + 32, h / 2 + 32};
        if (w > 64 && h > 64 && SUCCEEDED(mkRt(dev, 64, 64, 21 /*A8R8G8B8*/, 0, 0, FALSE, &rt, nullptr)) && rt &&
            SUCCEEDED(stretch(dev, bb, &src, rt, nullptr, 0 /*D3DTEXF_NONE*/)) &&
            SUCCEEDED(((PlainFn)vt[36])(dev, 64, 64, 21, 2 /*SYSTEMMEM*/, &sys, nullptr)) && sys &&
            SUCCEEDED(((GetRtDataFn)vt[32])(dev, rt, sys))) {
            struct { INT pitch; void* bits; } lr = {0, nullptr};
            if (SUCCEEDED(((LockFn)(*(void***)sys)[13])(sys, &lr, nullptr, 0x10 /*READONLY*/)) && lr.bits) {
                u64 sum = 0;
                for (int y = 0; y < 64; ++y) {
                    const u8* row = (const u8*)lr.bits + y * lr.pitch;
                    for (int x = 0; x < 64; ++x) sum += row[x * 4] + row[x * 4 + 1] + row[x * 4 + 2];
                }
                result = (int)(sum / 4096);
                ((UnlockFn)(*(void***)sys)[14])(sys);
            }
        }
    }
    if (sys) ((RelFn)(*(void***)sys)[2])(sys);
    if (rt) ((RelFn)(*(void***)rt)[2])(rt);
    if (bb) ((RelFn)(*(void***)bb)[2])(bb);
    return result;
}

// Note: wsprintfA (Log) has no '+' flag; "%+d" shifted the arguments and a %s read a number as a string (a crash at the end of a scan).
void NoteEffect(const ScanHit& h) {
    if (!g_effect || h.group < 0 || h.group >= kMaxGroups) return;
    g_effect[h.group] = h;
    ++g_scan.allCount;
}

// The back buffer as the scan measures it, with the measured square in the middle, to UltimateFix\hunt_frame.png
void SaveMeasuredFrame(void* dev) {
    typedef HRESULT(WINAPI * SaveSurfFn)(const wchar_t*, DWORD, void*, const void*, const RECT*);
    typedef HRESULT(WINAPI * GetBbFn)(void*, UINT, UINT, DWORD, void**);
    typedef ULONG(WINAPI * RelFn)(void*);
    HMODULE d3dx = GetModuleHandleW(L"d3dx9_43.dll");
    SaveSurfFn save = d3dx ? (SaveSurfFn)(void*)GetProcAddress(d3dx, "D3DXSaveSurfaceToFileW") : nullptr;
    void* bb = nullptr;
    if (!save || !dev || FAILED(((GetBbFn)(*(void***)dev)[18])(dev, 0, 0, 0, &bb)) || !bb) return;
    wchar_t path[MAX_PATH + 32];
    wsprintfW(path, L"%sUltimateFix\\hunt_frame.png", g_paths.gameDir);
    const HRESULT hr = save(path, 3 /*PNG*/, bb, nullptr, nullptr);
    ((RelFn)(*(void***)bb)[2])(bb);
    Log("hunt: the measured picture saved as %S (%s); the measured square is its middle 64x64", path, SUCCEEDED(hr) ? "ok" : "failed");
}

void LogEffect(const char* what, int rank, const ScanHit& h) {
    Log("hunt: %s %d: %d without %d draws from %08X, shader %08X, s0 %08X s1 %08X (first: %u primitives): s0 %s | s1 %s | s2 %s | s3 %s", what, rank,
        h.gain, h.draws, h.from, h.shader, h.tex0, h.tex1, h.count, h.tex[0], h.tex[1], h.tex[2], h.tex[3]);
}

void ScanFinish() {
    g_scan.on = false;
    g_scan.skipping = -1;
    Log("hunt: scan done over %d groups (%d frames, %d measured), middle %d with everything, baseline %d; %d groups make it brighter by 12 or more",
        g_groupCount, g_scan.frames, g_scan.measured, g_scan.first, g_scan.base, g_scan.hits);
    // the ten that brighten the middle most, and the five that darken it most (these show that the measuring works)
    bool used[kMaxGroups];
    __builtin_memset(used, 0, sizeof(used));
    g_scan.explainCount = 0;
    for (int rank = 1; rank <= 10 && g_effect; ++rank) {
        int best = -1;
        for (int k = 0; k < g_groupCount; ++k)
            if (!used[k] && g_effect[k].draws && (best < 0 || g_effect[k].gain > g_effect[best].gain)) best = k;
        if (best < 0) break;
        used[best] = true;
        LogEffect("brighter", rank, g_effect[best]);
        if (g_scan.explainCount < 3 && g_effect[best].gain > 0) g_scan.explain[g_scan.explainCount++] = best;
    }
    for (int rank = 1; rank <= 5 && g_effect; ++rank) {
        int worst = -1;
        for (int k = 0; k < g_groupCount; ++k)
            if (!used[k] && g_effect[k].draws && (worst < 0 || g_effect[k].gain < g_effect[worst].gain)) worst = k;
        if (worst < 0) break;
        used[worst] = true;
        LogEffect("darker", rank, g_effect[worst]);
    }
    g_scan.explainStep = 0;
    wchar_t uk[220], en[220];
    if (g_scan.measured == 0) {
        wsprintfW(uk, L"Яскравість не вдалося виміряти. Пришли ufx.log.");
        wsprintfW(en, L"The brightness could not be measured. Send ufx.log.");
    } else {
        wsprintfW(uk, L"Груп малювань, що темнять центр: %d. Пришли ufx.log і файли UltimateFix\\hunt_*.", g_scan.hits);
        wsprintfW(en, L"Draw groups that darken the middle: %d. Send ufx.log and the UltimateFix\\hunt_* files.", g_scan.hits);
    }
    ShowNotice(L"Сканування завершено", L"Scan finished", uk, en, 12);
}

// Once per frame, from WaterFrame (at Present, the game's picture complete)
void HuntFrame(bool k3, bool, bool, bool) {
    const int draws = g_huntDraws;
    g_huntDraws = 0;
    if (g_scan.explainStep < g_scan.explainCount) {  // after a scan: explain the strongest groups, one per frame
        g_explainGroup = g_scan.explain[g_scan.explainStep++];
        return;
    }
    if (k3) {
        if (g_scan.on) {
            Log("hunt: scan stopped at group %d of %d", g_scan.next, g_groupCount);
            ScanFinish();
            return;
        }
        __builtin_memset(&g_scan, 0, sizeof(g_scan));
        __builtin_memset(g_groupSlot, 0, sizeof(g_groupSlot));
        if (!g_effect) g_effect = (ScanHit*)VirtualAlloc(nullptr, sizeof(ScanHit) * kMaxGroups, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (g_effect) __builtin_memset(g_effect, 0, sizeof(ScanHit) * kMaxGroups);
        g_groupCount = 0;
        g_scan.on = true;
        g_scan.survey = true;  // the coming frame lists the groups
        g_scan.skipping = -1;
        g_scan.first = -1;
        g_scan.lastNotice = GetTickCount();
        ShowNotice(L"Сканування", L"Scan", L"Не рухайтеся, туман у центрі екрана. Numpad 3 зупиняє.",
                   L"Do not move, the fog in the middle of the screen. Numpad 3 stops.", 5);
        return;
    }
    if (!g_scan.on) return;
    if (g_scan.survey) {
        g_scan.survey = false;
        Log("hunt: scan started: %d draws of the game in the frame, %d groups (caller + pixel shader + textures s0, s1)", draws, g_groupCount);
    }
    const int m = MiddleBrightness(g_huntDev);
    ++g_scan.frames;
    if (m >= 0) {
        ++g_scan.measured;
        if (g_scan.first < 0) {
            g_scan.first = m;
            Log("hunt: middle brightness %d (0..765) with every draw", m);
            SaveMeasuredFrame(g_huntDev);
        }
        if (g_scan.skipping < 0) {
            g_scan.base = g_scan.baseCount ? (g_scan.base * 3 + m) / 4 : m;
            ++g_scan.baseCount;
        } else if (g_scan.baseCount) {
            ScanHit h = g_skipInfo;
            h.group = g_scan.skipping;
            h.gain = m - g_scan.base;
            if (h.draws > 0) {
                NoteEffect(h);
                if (h.gain >= 12) {
                    ++g_scan.hits;
                    Log("hunt: group %d left out (%d draws): middle %d (baseline %d, brighter by %d): from %08X, shader %08X", h.group, h.draws, m, g_scan.base,
                        h.gain, h.from, h.shader);
                }
            }
        }
    } else if (g_scan.frames == 1) {
        Log("hunt: the middle of the picture could not be read (device %08X)", (u32)(uintptr_t)g_huntDev);
    }
    __builtin_memset(&g_skipInfo, 0, sizeof(g_skipInfo));
    if (g_scan.frames % 8 == 0 || g_scan.baseCount < 4) {
        g_scan.skipping = -1;
    } else {
        if (g_scan.next >= g_groupCount) {
            ScanFinish();
            return;
        }
        g_scan.skipping = g_scan.next++;
    }
    if (GetTickCount() - g_scan.lastNotice > 3000) {
        g_scan.lastNotice = GetTickCount();
        wchar_t uk[160], en[160];
        wsprintfW(uk, L"%d з %d груп, знайдено %d. Не рухайтеся.", g_scan.next, g_groupCount, g_scan.hits);
        wsprintfW(en, L"%d of %d groups, %d found. Do not move.", g_scan.next, g_groupCount, g_scan.hits);
        ShowNotice(L"Сканування", L"Scan", uk, en, 4);
    }
}

// [Debug] FrameCapture: Numpad 0 arms, the next frame (Present to Present) is written draw by draw to UltimateFix\capture_<time>\.
struct FrameCap {
    bool armed, on;
    HANDLE list;
    wchar_t dir[MAX_PATH];
    int draws, pngs;
    void* shaders[512];
    int shaderCount;
    void* textures[512];
    int textureCount;
} g_cap;
void* g_capDev = nullptr;  // the device of the last draw

void CapWrite(const char* text, int n) {
    DWORD put;
    if (g_cap.list != INVALID_HANDLE_VALUE && g_cap.list) WriteFile(g_cap.list, text, (DWORD)n, &put, nullptr);
}

// The disassembly of a shader (bytecode from the device object) into <dir>\<kind>_<ptr>.txt, once
void CapShader(void* shader, const char* kind) {
    if (!shader) return;
    for (int i = 0; i < g_cap.shaderCount; ++i) if (g_cap.shaders[i] == shader) return;
    if (g_cap.shaderCount < 512) g_cap.shaders[g_cap.shaderCount++] = shader;
    typedef HRESULT(WINAPI * GetFuncFn)(void*, void*, UINT*);
    typedef HRESULT(WINAPI * DisFn)(const DWORD*, BOOL, const char*, void**);
    typedef void*(WINAPI * PtrFn)(void*);
    typedef DWORD(WINAPI * SizeFn)(void*);
    typedef ULONG(WINAPI * RelFn)(void*);
    UINT size = 0;
    ((GetFuncFn)(*(void***)shader)[4])(shader, nullptr, &size);
    if (!size || size > (1u << 20)) return;
    DWORD* code = (DWORD*)VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!code) return;
    HMODULE d3dx = GetModuleHandleW(L"d3dx9_43.dll");
    DisFn dis = d3dx ? (DisFn)(void*)GetProcAddress(d3dx, "D3DXDisassembleShader") : nullptr;
    void* buf = nullptr;
    if (SUCCEEDED(((GetFuncFn)(*(void***)shader)[4])(shader, code, &size)) && dis && SUCCEEDED(dis(code, FALSE, nullptr, &buf)) && buf) {
        wchar_t path[MAX_PATH + 64];
        wsprintfW(path, L"%s\\%S_%08X.txt", g_cap.dir, kind, (u32)(uintptr_t)shader);
        HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f != INVALID_HANDLE_VALUE) {
            const char* text = (const char*)((PtrFn)(*(void***)buf)[3])(buf);
            DWORD n = ((SizeFn)(*(void***)buf)[4])(buf), put;
            while (n && text[n - 1] == 0) --n;
            WriteFile(f, text, n, &put, nullptr);
            CloseHandle(f);
        }
        ((RelFn)(*(void***)buf)[2])(buf);
    }
    VirtualFree(code, 0, MEM_RELEASE);
}

// A texture as <dir>\tex_<ptr>.png, once, 2D and at most 1024 on a side (bigger targets take D3DX seconds)
void CapTexture(void* tex) {
    if (!tex || g_cap.pngs >= 400) return;
    for (int i = 0; i < g_cap.textureCount; ++i) if (g_cap.textures[i] == tex) return;
    if (g_cap.textureCount < 512) g_cap.textures[g_cap.textureCount++] = tex;
    typedef DWORD(WINAPI * TypeFn)(void*);
    typedef HRESULT(WINAPI * DescFn)(void*, UINT, void*);
    typedef HRESULT(WINAPI * SaveFn)(const wchar_t*, DWORD, void*, const void*);
    void** vt = *(void***)tex;
    u32 d[8] = {0};
    if (((TypeFn)vt[10])(tex) != 3 || FAILED(((DescFn)vt[17])(tex, 0, d)) || d[6] > 1024 || d[7] > 1024) return;
    HMODULE d3dx = GetModuleHandleW(L"d3dx9_43.dll");
    SaveFn save = d3dx ? (SaveFn)(void*)GetProcAddress(d3dx, "D3DXSaveTextureToFileW") : nullptr;
    if (!save) return;
    wchar_t path[MAX_PATH + 64];
    wsprintfW(path, L"%s\\tex_%08X.png", g_cap.dir, (u32)(uintptr_t)tex);
    save(path, 3 /*PNG*/, tex, nullptr);
    ++g_cap.pngs;
}

void CapDraw(void* dev, u32 from, const char* kind, DWORD prim, UINT count) {
    if (g_cap.draws >= 4000) return;
    void** dvt = *(void***)dev;
    typedef HRESULT(WINAPI * GetVsFn)(void*, void**);
    typedef HRESULT(WINAPI * GetRsFn)(void*, DWORD, DWORD*);
    typedef ULONG(WINAPI * RelFn)(void*);
    void* vs = nullptr;
    ((GetVsFn)dvt[93])(dev, &vs);
    GetRsFn getRs = (GetRsFn)dvt[58];
    DWORD st[9] = {};
    static const DWORD kIds[9] = {7 /*Z*/, 14 /*ZWRITE*/, 27 /*BLEND*/, 19 /*SRC*/, 20 /*DST*/, 15 /*ATEST*/, 24 /*AREF*/, 168 /*CWRITE*/, 22 /*CULL*/};
    for (int i = 0; i < 9; ++i) getRs(dev, kIds[i], &st[i]);
    char rt[48] = "?";
    if (g_rt0) {
        typedef HRESULT(WINAPI * SurfDescFn)(void*, u32*);
        u32 d[8] = {};
        if (SUCCEEDED(((SurfDescFn)(*(void***)g_rt0)[12])(g_rt0, d))) wsprintfA(rt, "%ux%u fmt %u", d[6], d[7], d[0]);
    }
    const DWORD* code = CurrentPsCode();
    char line[900];
    int n = wsprintfA(line, "%4d %s from %08X prim %u count %u | vs %08X ps %08X (bytecode %08X) | rt %08X %s | z %u zw %u blend %u %u/%u atest %u ref %u cw %X cull %u |",
                      g_cap.draws, kind, from, prim, count, (u32)(uintptr_t)vs, (u32)(uintptr_t)g_curPs, (u32)(uintptr_t)code,
                      (u32)(uintptr_t)g_rt0, rt, st[0], st[1], st[2], st[3], st[4], st[5], st[6], st[7], st[8]);
    for (int s = 0; s < 8; ++s) {
        char t[48];
        DescribeTexture(g_stageTex[s], t);
        n += wsprintfA(line + n, " s%d %08X %s;", s, (u32)(uintptr_t)g_stageTex[s], t);
        if (n > 820) break;
    }
    line[n++] = '\r';
    line[n++] = '\n';
    CapWrite(line, n);
    ++g_cap.draws;
    CapShader(vs, "vs");
    CapShader(g_curPs, "ps");
    for (int s = 0; s < 8; ++s) CapTexture(g_stageTex[s]);
    if (vs) ((RelFn)(*(void***)vs)[2])(vs);
}

// From WaterFrame at every Present: Numpad 0 arms; the frame after the arming Present is the one written
void CapFrame(void* dev, bool key) {
    if (g_cap.on) {  // the captured frame ends here: the picture, then close
        g_cap.on = false;
        typedef HRESULT(WINAPI * SaveSurfFn)(const wchar_t*, DWORD, void*, const void*, const RECT*);
        typedef HRESULT(WINAPI * GetBbFn)(void*, UINT, UINT, DWORD, void**);
        typedef ULONG(WINAPI * RelFn)(void*);
        HMODULE d3dx = GetModuleHandleW(L"d3dx9_43.dll");
        SaveSurfFn save = d3dx ? (SaveSurfFn)(void*)GetProcAddress(d3dx, "D3DXSaveSurfaceToFileW") : nullptr;
        void* bb = nullptr;
        if (save && dev && SUCCEEDED(((GetBbFn)(*(void***)dev)[18])(dev, 0, 0, 0, &bb)) && bb) {
            wchar_t path[MAX_PATH + 32];
            wsprintfW(path, L"%s\\frame.png", g_cap.dir);
            save(path, 3, bb, nullptr, nullptr);
            ((RelFn)(*(void***)bb)[2])(bb);
        }
        if (g_cap.list && g_cap.list != INVALID_HANDLE_VALUE) CloseHandle(g_cap.list);
        g_cap.list = nullptr;
        Log("capture: %d draws, %d shaders, %d textures written to %S", g_cap.draws, g_cap.shaderCount, g_cap.pngs, g_cap.dir);
        ShowNotice(L"Кадр записано", L"Frame captured", g_cap.dir, g_cap.dir, 6);
        return;
    }
    if (g_cap.armed) {  // the frame from this Present to the next one
        g_cap.armed = false;
        SYSTEMTIME t;
        GetLocalTime(&t);
        wsprintfW(g_cap.dir, L"%sUltimateFix\\capture_%04u%02u%02u_%02u%02u%02u", g_paths.gameDir, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
                  t.wSecond);
        CreateDirectoryW(g_cap.dir, nullptr);
        wchar_t path[MAX_PATH + 32];
        wsprintfW(path, L"%s\\frame.txt", g_cap.dir);
        g_cap.list = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        g_cap.draws = g_cap.pngs = g_cap.shaderCount = g_cap.textureCount = 0;
        const char head[] = "draws of one frame in order; z/zw/blend etc. are render states; cw = colour write mask; sN = texture stage N\r\n";
        CapWrite(head, (int)sizeof(head) - 1);
        g_cap.on = true;
        return;
    }
    if (key) {
        g_cap.armed = true;
        Log("capture: the next frame will be written (Numpad 0)");
    }
}

HRESULT WINAPI H_DrawIp(void* dev, DWORD prim, INT base, UINT minIdx, UINT verts, UINT start, UINT count) __attribute__((noinline));
HRESULT WINAPI H_DrawIp(void* dev, DWORD prim, INT base, UINT minIdx, UINT verts, UINT start, UINT count) {
    const u32 from = Caller();
    const ProfDraw profiled(count);  // [Debug] FrameProfile
    if (g_cfg.traceWater && from == 0x6D6E1Bu) DumpDraw(dev, from);  // the prologue fog
    // FogFix: the smoke volumes (the prologue's doorways) are drawn by FUN_006D69E0 into the G-buffer like a solid wall: the
    // depth/normal shader (it writes oC1) keeps every pixel whose cloud alpha is 0.953 or more, and the cloud target (256x256)
    // has alpha 1 on PC, so the whole volume becomes a dark surface. That one draw is left out; nothing else is touched.
    if (g_cfg.fogFix && from == 0x6D6E1Bu && SmallSquareTarget(g_stageTex[0]) == 256 && CurrentPsWritesOC1()) {
        static int told = 0;
        if (!told++) Log("fog: a smoke volume left out of the G-buffer (it was drawn there as a solid dark wall)");
        return 0;
    }
    g_drawFirstVertex = (UINT)(base + (INT)minIdx);
    g_drawStartIndex = start;
    g_drawNumVerts = verts;
    g_capDev = dev;
    if (g_cap.on) CapDraw(dev, from, "DIP", prim, count);
    {
        HRESULT hr = 0;
        if ((g_cfg.markerLightFix || g_markerCount) && MarkerDrawHook(dev, from, prim, base, minIdx, verts, start, count, &hr)) return hr;
    }
    if (g_cfg.traceWater && CurrentPsIsSmoke()) ExplainSmoke(dev, from);
    if (g_cfg.traceWater) {
        ExplainCloudReader(dev, from);
        ExplainCloudWriter(dev, from);
    }
    if (g_cfg.traceWater && HuntSkips(dev, from, count)) return 0;
    {
        HRESULT hr = 0;
        if (SmokeDraw(dev, [&] { return r_DrawIp(dev, prim, base, minIdx, verts, start, count); }, &hr)) return hr;
    }
    const bool w = NoteWaterDraw(count, from);
    return WaterDraw(dev, w, [&] { return r_DrawIp(dev, prim, base, minIdx, verts, start, count); });
}
HRESULT WINAPI H_DrawP(void* dev, DWORD prim, UINT start, UINT count) __attribute__((noinline));
HRESULT WINAPI H_DrawP(void* dev, DWORD prim, UINT start, UINT count) {
    const u32 from = Caller();
    const ProfDraw profiled(count);  // [Debug] FrameProfile
    if (g_markerCount) MarkerFlush(dev);  // a draw of another kind: what was put aside goes in first
    g_drawFirstVertex = start;
    g_drawStartIndex = 0;
    g_capDev = dev;
    if (g_cap.on) CapDraw(dev, from, "DP ", prim, count);
    if (g_cfg.traceWater && CurrentPsIsSmoke()) ExplainSmoke(dev, from);
    if (g_cfg.traceWater) {
        ExplainCloudReader(dev, from);
        ExplainCloudWriter(dev, from);
    }
    if (g_cfg.traceWater && HuntSkips(dev, from, count)) return 0;
    {
        HRESULT hr = 0;
        if (SmokeDraw(dev, [&] { return r_DrawP(dev, prim, start, count); }, &hr)) return hr;
    }
    const bool w = NoteWaterDraw(count, from);
    return WaterDraw(dev, w, [&] { return r_DrawP(dev, prim, start, count); });
}

void NotePsConst(UINT start, const float* data, UINT count) {
    if (!data) return;
    for (UINT i = 0; i < count; ++i)
        if (start + i < 32)
            for (int k = 0; k < 4; ++k) g_psCx[start + i][k] = data[i * 4 + k];
    for (UINT i = 0; i < count; ++i)
        if (start + i < 16)
            for (int k = 0; k < 4; ++k) g_psC[start + i][k] = data[i * 4 + k];
}
void NoteVsConst(UINT start, const float* data, UINT count) {
    if (data && start <= 243 && start + count > 243)
        for (int k = 0; k < 4; ++k) g_vsC243[k] = data[(243 - start) * 4 + k];
}

// The shadow pass hands its map size to the pixel shader as register c0 = {512 or 1024, 0, 0, 0}. When the
// maps are enlarged the value has to follow, or the filtering steps no longer match the texels.
HRESULT WINAPI H_SetPsConstF(void* dev, UINT start, const float* data, UINT count) {
    if (ProfHere()) ++g_prof.constants;
    NotePsConst(start, data, count);
    if (start == 0 && count >= 1 && data && g_cfg.shadowScale > 100) {
        const u32* b = (const u32*)data;
        int base = b[0] == 0x44000000u ? 512 : (b[0] == 0x44800000u ? 1024 : 0);  // 512.0f, 1024.0f
        if (base && b[1] == 0 && b[2] == 0 && b[3] == 0) {
            float v[4] = {(float)(base * g_cfg.shadowScale / 100), 0.f, 0.f, 0.f};
            return r_SetPsConstF(dev, start, v, 1);
        }
    }
    return r_SetPsConstF(dev, start, data, count);
}

// The 2D pass hands its vertex shader a half-pixel offset in c0 = {x, y, 0, 0}, made for 1280x720. With the 2D layer
// drawn at the real output resolution the offset has to be half a pixel of THAT viewport, or sprites sample their
// neighbours in the atlas (icons show a strip of the next icon). Only calls made at the output viewport are changed.
HRESULT WINAPI H_SetVsConstF(void* dev, UINT start, const float* data, UINT count) {
    if (ProfHere()) ++g_prof.constants;
    NoteVsConst(start, data, count);
    if (start == 0 && count == 1 && data && g_cfg.pixelOffsetFix && g_outputW && g_vpW == (u32)g_outputW &&
        g_vpH == (u32)g_outputH) {
        const u32* b = (const u32*)data;
        // Only a value that IS a half-pixel offset: half of one over a whole number of pixels, on both axes. Up to 0.8.13 every
        // c0 of the form {x, y, 0, 0} was taken for one. That is right in the 2D pass, but when the 3D scene is drawn at the
        // output's own size (render scale 100 %) the scene's vertex shaders pass the same test, and what they keep in c0 was
        // overwritten: surfaces came out as flat fog colour, light blue patches on roads, bushes and hair (issue #33, read
        // from a player's frame capture: the right textures bound, the fog factor zero).
        const auto halfPixel = [](float v) {
            if (!(v > 0.0001f && v < 0.02f)) return false;       // half a pixel of 25 .. 5000 pixels
            const float n = 0.5f / v, r = (float)(int)(n + 0.5f);
            const float d = n - r;
            return d > -0.02f && d < 0.02f;
        };
        if (b[2] == 0 && b[3] == 0 && !(halfPixel(data[0]) && halfPixel(data[1]))) {
            static int left = 0;
            if (left < 6) {
                ++left;
                Log("d3d: a vertex constant c0 %08X %08X at the output's size is not a half-pixel offset, left as the game set it", b[0], b[1]);
            }
        } else if (b[2] == 0 && b[3] == 0) {
            static int said = 0;
            if (said < 6) {
                ++said;
                Log("d3d: 2D half-pixel constant %08X %08X replaced for the %ux%u viewport", b[0], b[1], g_vpW, g_vpH);
            }
            float v[4] = {0.5f / (float)g_vpW, 0.5f / (float)g_vpH, 0.f, 0.f};
            return r_SetVsConstF(dev, start, v, 1);
        }
    }
    // [Experimental] TemporalAA: the main camera's view-projection (c245..c248) a fraction of a pixel aside, this frame's place
    // of eight. Nothing but a comparison while the option is off or the pass did not run in the frame before.
    static float shifted[32 * 4];  // the render thread only
    data = ui::TaaUpload(start, data, count, g_vpW, g_vpH, shifted, 32);
    return r_SetVsConstF(dev, start, data, count);
}

HRESULT WINAPI H_SetTexture(void* dev, DWORD stage, void* tex) {
    if (ProfHere()) ++g_prof.textures;
    if (stage == 0 && tex && g_cfg.glyphTheme) tex = GlyphAtlasFor(dev, tex);
    if (stage < 8) g_stageTex[stage] = tex;  // the game's own object: what the mod's rules know textures by
    return r_SetTexture(dev, stage, TextureShown(tex));
}

bool g_waterHooked = false;  // the water hooks are on the device: Numpad 1 may switch the test

void PatchDevice(void* dev) {
    void** vt = *(void***)dev;
    void* ignored;
    (void)ignored;
    if (g_cfg.shadowScale > 100) {
        bool f = PatchSlot(vt, kSetPixelShaderConstantF, (void*)H_SetPsConstF, (void**)&r_SetPsConstF);
        Log("d3d: shadow size constant hooked (%d)", f);
    }
    // Hooked whenever the output resolution is active, not only when the fix is on at start: H_SetVsConstF reads
    // the setting on every call, so switching it in the menu works at once in both directions.
    if (g_outputW) {
        bool v = PatchSlot(vt, kSetVertexShaderConstantF, (void*)H_SetVsConstF, (void**)&r_SetVsConstF);
        bool w = PatchSlot(vt, kSetViewport, (void*)H_SetViewport, (void**)&r_SetViewport);
        Log("d3d: 2D half-pixel fix hooked (%d%d), %s", v, w, g_cfg.pixelOffsetFix ? "on" : "off for now");
    }
    if (g_cfg.glyphTheme) {
        bool t = PatchSlot(vt, kSetTexture, (void*)H_SetTexture, (void**)&r_SetTexture);
        Log("d3d: icon atlas swap hooked (%d)", t);
    }
    // The far shadow filter: the filtered copies are made as the game creates its shaders (at load) and bound in their place.
    // Hooked whenever the device layer is in, not only when the filter is on at start: H_SetPs reads the setting on every call,
    // so switching it in the menu works at once in both directions (with the option off both hooks only pass the calls on).
    {
        const bool d = PatchSlot(vt, kCreatePixelShader, (void*)H_CreatePs, (void**)&r_CreatePs);
        const bool e = PatchSlot(vt, kSetPixelShader, (void*)H_SetPs, (void**)&r_SetPs);
        Log("d3d: far shadow filter hooked (%d%d), %s", d, e, g_cfg.farShadowFilter ? "on" : "off for now");
    }
    {   // always: RiverWater is switched in the menu at once (with everything off the hooks only pass the calls on)
        const bool a = PatchSlot(vt, kSetPixelShaderConstantF, (void*)H_SetPsConstF, (void**)&r_SetPsConstF);
        const bool b = PatchSlot(vt, kSetVertexShaderConstantF, (void*)H_SetVsConstF, (void**)&r_SetVsConstF);
        const bool c = PatchSlot(vt, kSetTexture, (void*)H_SetTexture, (void**)&r_SetTexture);
        const bool d = PatchSlot(vt, kCreatePixelShader, (void*)H_CreatePs, (void**)&r_CreatePs);
        const bool e = PatchSlot(vt, kSetPixelShader, (void*)H_SetPs, (void**)&r_SetPs);
        const bool f = PatchSlot(vt, kDrawIndexedPrimitive, (void*)H_DrawIp, (void**)&r_DrawIp);
        const bool g = PatchSlot(vt, kDrawPrimitive, (void*)H_DrawP, (void**)&r_DrawP);
        PatchSlot(vt, kSetRenderTarget, (void*)H_SetRt, (void**)&r_SetRt);  // also ends MarkerLightFix's put-aside draw in time
        g_waterHooked = a && f && g;
        if (g_cfg.traceWater || g_cfg.waterTest)
            Log("water: diagnostic hooked (%d%d%d%d%d%d%d): each distinct water draw goes to the log once", a, b,
                c, d, e, f, g);
        else
            Log("fog: draw hooks in (%d%d%d): %s%s", c, d && e, f, g_cfg.smokeFix ? "the smoke is drawn the Xbox way (SmokeFix)" : "",
                g_cfg.fogFix ? (g_cfg.smokeFix ? ", smoke volumes kept out of the G-buffer" : "smoke volumes kept out of the G-buffer") : "");
    }
    if (g_cfg.shadowPrecision && !g_cfg.traceResources)
        PatchSlot(vt, kCreateTexture, (void*)H_CreateTexture, (void**)&r_CreateTexture);
    if (!g_cfg.traceResources) return;
    bool a = PatchSlot(vt, kCreateTexture, (void*)H_CreateTexture, (void**)&r_CreateTexture);
    bool b = PatchSlot(vt, kCreateRenderTarget, (void*)H_CreateRenderTarget, (void**)&r_CreateRenderTarget);
    bool c = PatchSlot(vt, kCreateDepthStencil, (void*)H_CreateDepthStencil, (void**)&r_CreateDepthStencil);
    bool d = PatchSlot(vt, kSetViewport, (void*)H_SetViewport, (void**)&r_SetViewport);  // already ours when the half-pixel fix is on
    bool e = PatchSlot(vt, kStretchRect, (void*)H_StretchRect, (void**)&r_StretchRect);
    Log("d3d: device methods hooked for tracing (%d%d%d%d%d)", a, b, c, d, e);
}

HRESULT WINAPI H_CreateDevice(void* d3d, UINT adapter, DWORD type, HWND focus, DWORD flags, void* pp, void** dev) {
    if (pp && g_cfg.traceResources) {
        const u32* p = (const u32*)pp;
        Log("d3d: CreateDevice adapter=%u type=%u flags=%X; back buffer %ux%u format=%u count=%u swap=%u windowed=%u "
            "refresh=%u interval=%u",
            adapter, type, flags, p[0], p[1], p[2], p[3], p[6], p[8], p[12], p[13]);
    }
    HRESULT hr = r_CreateDevice(d3d, adapter, type, focus, flags, pp, dev);
    if (g_cfg.traceResources) Log("d3d: CreateDevice -> %08X", (u32)hr);
    if (SUCCEEDED(hr) && dev && *dev) {
        if (g_fullLayer) PatchDevice(*dev);
        return hr;
    }
    // The game throws the result away (0x6CC597) and crashes on the first use of the device (0x6E1F47) with no word to the player.
    // Say what happened instead, in the log and in a window, and end the game cleanly.
    const u32* p = (const u32*)pp;
    Log("d3d: CreateDevice FAILED with %08X (adapter %u, back buffer %ux%u format %u, windowed %u, refresh %u): the game cannot run",
        (u32)hr, adapter, p ? p[0] : 0, p ? p[1] : 0, p ? p[2] : 0, p ? p[8] : 0, p ? p[12] : 0);
    wchar_t text[900];
    if (g_cfg.language == 1)
        wsprintfW(text, L"Deadly Premonition could not create its Direct3D 9 device (error %08X), so the game cannot start.\n\n"
                        L"Try: restart the PC; update the video driver; if DXVK or another d3d9.dll is in the game folder, remove it; "
                        L"set [Graphics] OutputWidth=0 and RenderScale=100 in UltimateFix.ini.\n\nDetails are in UltimateFix\\ufx.log.", (u32)hr);
    else
        wsprintfW(text, L"Deadly Premonition не змогла створити графічний пристрій Direct3D 9 (помилка %08X), тому гра не запуститься.\n\n"
                        L"Спробуйте: перезапустити ПК; оновити драйвер відеокарти; якщо в теці гри є DXVK чи інший d3d9.dll, приберіть його; "
                        L"поставте в UltimateFix.ini [Graphics] OutputWidth=0 і RenderScale=100.\n\nПодробиці в UltimateFix\\ufx.log.", (u32)hr);
    MessageBoxW(focus, text, L"UltimateFIXDP", MB_OK | MB_ICONERROR | MB_TOPMOST);
    ExitProcess(1);
    return hr;
}

bool HasText(const wchar_t* hay, const wchar_t* needle) {
    for (; *hay; ++hay) {
        const wchar_t *a = hay, *b = needle;
        while (*a && *b && *a == *b) ++a, ++b;
        if (!*b) return true;
    }
    return false;
}

// True if [p, p + size) holds the ASCII text. Only the parts that VirtualQuery reports as committed and readable are
// read: a packed or protected wrapper may leave pages of a data section without access, as guard pages or decommitted.
bool ReadableHasText(const u8* p, DWORD size, const char* text, int len) {
    const u8* end = p + size;
    while (p < end) {
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery(p, &mbi, sizeof mbi)) return false;
        const u8* regionEnd = (const u8*)mbi.BaseAddress + mbi.RegionSize;
        if (regionEnd <= p) return false;
        if (regionEnd > end) regionEnd = end;
        const DWORD prot = mbi.Protect;
        const bool readable = mbi.State == MEM_COMMIT && !(prot & (PAGE_GUARD | PAGE_NOACCESS)) &&
                              (prot & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ |
                                       PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
        if (readable) {
            const DWORD n = (DWORD)(regionEnd - p);
            for (DWORD k = 0; k + (DWORD)len <= n; ++k) {
                if (p[k] != (u8)text[0]) continue;
                int j = 1;
                while (j < len && p[k + j] == (u8)text[j]) ++j;
                if (j == len) return true;
            }
        }
        p = regionEnd;
    }
    return false;
}

// True if one of the readable data sections of a loaded module holds the ASCII text (up to their VirtualSize, and only
// the pages that are committed and readable). Code sections are skipped.
bool ImageHasText(HMODULE m, const char* text) {
    const u8* base = (const u8*)m;
    const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    const IMAGE_NT_HEADERS32* nt = (const IMAGE_NT_HEADERS32*)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
    int len = 0;
    while (text[len]) ++len;
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        const DWORD c = sec->Characteristics;
        if (!(c & IMAGE_SCN_MEM_READ) || (c & IMAGE_SCN_MEM_EXECUTE) || !(c & IMAGE_SCN_CNT_INITIALIZED_DATA)) continue;
        if (sec->VirtualAddress >= nt->OptionalHeader.SizeOfImage) continue;
        DWORD size = sec->Misc.VirtualSize;
        if (size > nt->OptionalHeader.SizeOfImage - sec->VirtualAddress) size = nt->OptionalHeader.SizeOfImage - sec->VirtualAddress;
        if (ReadableHasText(base + sec->VirtualAddress, size, text, len)) return true;
    }
    return false;
}

// Which Direct3D 9 library the game uses. The folder alone does not tell: DPfix, ReShade or dgVoodoo also sit next to
// DP.exe as d3d9.dll, and under Wine/Proton DXVK sits in the prefix's system32. DXVK is recognised by its own texts in
// the d3d9.dll image (its DXVK_LOG_PATH variable name; DXVK 3.1.1 has no export of its own that GetProcAddress could find)
// or by its DXVK_RegisterAnnotation export in the builds that have one. A loaded Vulkan loader (vulkan-1.dll,
// winevulkan.dll) is no proof: wined3d's Vulkan renderer and overlays load it too. Called after Direct3DCreate9 and at the
// first Present; logs only when the answer changes.
void NameD3dLibrary() {
    HMODULE h = GetModuleHandleW(L"d3d9.dll");
    wchar_t path[MAX_PATH] = L"";
    if (!h || !GetModuleFileNameW(h, path, MAX_PATH)) return;
    wchar_t lower[MAX_PATH];
    int i = 0;
    for (; path[i] && i < MAX_PATH - 1; ++i) lower[i] = (wchar_t)((path[i] >= L'A' && path[i] <= L'Z') ? path[i] + 32 : path[i]);
    lower[i] = 0;
    bool system = HasText(lower, L"\\windows\\system32\\") || HasText(lower, L"\\windows\\syswow64\\");
    static HMODULE scanned = nullptr;  // the image is searched once per module
    static bool scannedDxvk = false;
    if (scanned != h) {
        scanned = h;
        scannedDxvk = GetProcAddress(h, "DXVK_RegisterAnnotation") != nullptr || ImageHasText(h, "DXVK_LOG_PATH");
    }
    const bool dxvk = scannedDxvk;
    g_usingDxvk = dxvk;
    g_d3dWrapper = !dxvk && !system;
    const char* label = dxvk ? "DXVK, Direct3D 9 on Vulkan"
                             : system ? "the system library" : "a wrapper in the game folder, not recognised as DXVK";
    static const char* said = nullptr;
    if (label != said) {
        said = label;
        Log("d3d: Direct3D 9 comes from %S (%s)", path, label);
    }
}

void* WINAPI H_Direct3DCreate9(UINT sdk) {
    void* d3d = r_Direct3DCreate9(sdk);
    NameD3dLibrary();
    if (g_cfg.traceResources) Log("d3d: Direct3DCreate9(%u) -> %08X", sdk, (u32)(uintptr_t)d3d);
    if (d3d) {
        void** vt = *(void***)d3d;
        PatchSlot(vt, kCreateDevice, (void*)H_CreateDevice, (void**)&r_CreateDevice);
    }
    return d3d;
}

}  // namespace

void DetectD3dLibrary() { NameD3dLibrary(); }

// The device's own setters of shader constants, past the mod's hooks on them. Code that writes back what it read from the
// device must use these: the hooks change some of the game's values on the way in (the shadow map size in pixel constant c0,
// the half-pixel offset in vertex constant c0), and a value that already went through them would be changed twice.
void RawSetVsConstF(void* dev, u32 start, const float* data, u32 count) {
    if (r_SetVsConstF) r_SetVsConstF(dev, start, data, count);
    else ((SetPsConstFFn)(*(void***)dev)[94])(dev, start, data, count);
}
void RawSetPsConstF(void* dev, u32 start, const float* data, u32 count) {
    if (r_SetPsConstF) r_SetPsConstF(dev, start, data, count);
    else ((SetPsConstFFn)(*(void***)dev)[109])(dev, start, data, count);
}

// The reflection probe (kSiteReflectionChoice): kind (-1 none, 0 mirror, 1 water), weight and blend of the frame's reflection
// source, and a frame counter. WaterFrame turns them into log lines.
volatile u32 g_reflRec[4];

// TraceWater: which draws get a special material slot (FUN_006E10F0; slot 0 of the table at A000A0 carries the smoke cloud), each
// distinct (caller, slot) once in the log. The mesh draw FUN_006D6E70 (the call returning to 006D73E1) keeps its material at
// [ebp-0BCh]: id at +0Eh (u16), flags at +14h, texture bytes at +44h/+45h, slot+1 at +46h. On PC no material asks for slot 0, so
// the smoke sheets never get the cloud. As a test (Numpad 6 switches it), the material seen right before the smoke sheet draws
// gets slot 0, and the game binds the cloud and picks its own shader for it.
struct MatInfo {
    u32 id, flags;
    int tex0, tex1, slotByte;
    bool valid;
} g_lastMat;
u32 g_smokeMatIds[8];
int g_smokeMatCount = 0;
bool g_forceSmokeSlot = false;  // test13: the game's shader for the slot is the deferred one, which does not read the cloud

extern "C" int __cdecl MaterialSlotWorker(u32 caller, int slot, u32 ebp) {
    if (caller == 0x6D73E1u && ebp) {
        const u8* mat = *(const u8* const*)(uintptr_t)(ebp - 0xBC);
        if (mat) {
            g_lastMat.id = *(const u16*)(mat + 0x0E);
            g_lastMat.flags = *(const u32*)(mat + 0x14);
            g_lastMat.tex0 = (signed char)mat[0x44];
            g_lastMat.tex1 = (signed char)mat[0x45];
            g_lastMat.slotByte = (signed char)mat[0x46];
            g_lastMat.valid = true;
            if (g_forceSmokeSlot)
                for (int i = 0; i < g_smokeMatCount; ++i)
                    if (g_smokeMatIds[i] == g_lastMat.id) {
                        static u32 told[8];
                        static int toldCount = 0;
                        bool seen = false;
                        for (int k = 0; k < toldCount; ++k) seen |= told[k] == g_lastMat.id;
                        if (!seen && toldCount < 8) {
                            told[toldCount++] = g_lastMat.id;
                            Log("smoke: material %u gets the cloud slot 0 (was %d)", g_lastMat.id, slot);
                        }
                        slot = 0;
                    }
        }
    } else if (caller == 0x6D73E1u) {
        g_lastMat.valid = false;
    }
    static u32 seen[48];
    static int count = 0;
    const u32 key = caller * 7u + (u32)(slot + 1);
    bool known = false;
    for (int i = 0; i < count; ++i) known |= seen[i] == key;
    if (!known && count < 48) {
        seen[count++] = key;
        Log("material slot: %d set from %08X%s", slot, caller, slot == 0 ? " (slot 0 = the smoke cloud material)" : "");
    }
    return slot;
}

// At a smoke sheet draw (TraceWater): the material set last is the sheets' one
void NoteSmokeMaterial() {
    if (!g_lastMat.valid) return;
    for (int i = 0; i < g_smokeMatCount; ++i) if (g_smokeMatIds[i] == g_lastMat.id) return;
    if (g_smokeMatCount >= 8) return;
    g_smokeMatIds[g_smokeMatCount++] = g_lastMat.id;
    Log("smoke: the sheets' material is %u (flags %08X, textures %d %d, slot byte %d)", g_lastMat.id, g_lastMat.flags, g_lastMat.tex0,
        g_lastMat.tex1, g_lastMat.slotByte);
}

void InstallMaterialSlotProbe() {
    const SiteDef& s = kSiteMaterialSlot;
    if (!BytesMatch(s.va, s.bytes, s.len)) {
        Log("material slot: the setter at %08X differs from DP.exe 1.01b, no probe", s.va);
        return;
    }
    u8* stub = AllocStub(48);
    if (!stub) return;
    BuildSlotProbe(stub, (u32)(uintptr_t)stub, (u32)(uintptr_t)&MaterialSlotWorker);
    if (PatchJump(s.va, s.bytes, s.len, stub)) Log("material slot: probe installed (which draws get a special material)");
}

void InstallReflectionProbe() {
    const SiteDef& s = kSiteReflectionChoice;
    if (!BytesMatch(s.va, s.bytes, s.len)) {
        Log("water: the reflection source check at %08X differs from DP.exe 1.01b, no reflection probe", s.va);
        return;
    }
    u8* stub = AllocStub(64);
    if (!stub) return;
    BuildReflectionProbe(stub, (u32)(uintptr_t)stub, (u32)(uintptr_t)g_reflRec, kReflectionChoiceBack);
    if (PatchJump(s.va, s.bytes, s.len, stub)) Log("water: reflection probe installed (which reflection passes the frame runs)");
}

// Once per frame (display.cpp): with the water hooks on, Numpad 1 switches the water test, so the same view can be compared.
void WaterFrame() {
    if (!g_waterHooked) return;
    ++g_smokeFrame;
    if (g_cfg.frameCapture) {
        static bool held0 = false;
        DWORD pid0 = 0;
        HWND fg0 = GetForegroundWindow();
        if (fg0) GetWindowThreadProcessId(fg0, &pid0);
        const bool down = pid0 == GetCurrentProcessId() && !ui::IsOpen() && (GetAsyncKeyState(VK_NUMPAD0) & 0x8000);
        CapFrame(g_huntDev ? g_huntDev : g_capDev, down && !held0);
        held0 = down;
    }
    static DWORD s_start = 0;
    static bool s_counted = false;
    if (!s_start) s_start = GetTickCount();
    if (!s_counted && GetTickCount() - s_start > 10000) {
        s_counted = true;
        Log("water: %d water pixel shaders recognised (the game has 272); %d distinct water draws so far", g_waterShaderCount, g_waterKeyCount);
    }
    {   // the reflection source of the frame, every 2 s when it changed (at most 80 lines)
        static DWORD s_last = 0;
        static int s_lines = 0, s_prevKind = -2, s_prevFar = -1, s_prevNear = -1;
        static u32 s_prevCount = 0;
        const DWORD t = GetTickCount();
        if (s_lines < 80 && t - s_last > 2000 && g_reflRec[3] != s_prevCount) {
            s_last = t;
            s_prevCount = g_reflRec[3];
            const int kind = (int)g_reflRec[0];
            float weight, blend;
            u32 w = g_reflRec[1], b = g_reflRec[2];
            __builtin_memcpy(&weight, &w, 4);
            __builtin_memcpy(&blend, &b, 4);
            const int farPass = kind != -1 && weight > 0.f && blend > 0.01f;
            const int nearPass = kind != -1 && weight > 0.f && blend < 0.99f;
            if (kind != s_prevKind || farPass != s_prevFar || nearPass != s_prevNear) {
                ++s_lines;
                s_prevKind = kind; s_prevFar = farPass; s_prevNear = nearPass;
                Log("water: reflection source %s, weight %d, blend %d (thousandths): far pass %s, near pass %s",
                    kind == -1 ? "none" : kind == 1 ? "water" : "mirror", Milli(weight), Milli(blend), farPass ? "runs" : "no", nearPass ? "runs" : "no");
            }
        }
    }
    DWORD pid = 0;
    HWND fg = GetForegroundWindow();
    if (fg) GetWindowThreadProcessId(fg, &pid);
    const bool ours = pid == GetCurrentProcessId() && !ui::IsOpen();  // not while typing a number in F10
    if (g_cfg.traceWater) {
        static bool held[4];
        bool hit[4];
        for (int k = 0; k < 4; ++k) {
            const bool d = ours && (GetAsyncKeyState(VK_NUMPAD3 + k) & 0x8000);
            hit[k] = d && !held[k];
            held[k] = d;
        }
        HuntFrame(hit[0], hit[1], hit[2], hit[3]);
    }
    if (g_cfg.smokeFix && g_cfg.traceWater) {  // Numpad 6 (TraceWater): which of the frame's two smoke sheets is the Xbox model 2 (the grey one)
        static bool held6 = false;
        const bool d6 = ours && (GetAsyncKeyState(VK_NUMPAD6) & 0x8000);
        if (d6 && !held6) {
            g_smokeSwap = !g_smokeSwap;
            Log("smoke: model 2 (the grey sheet) is now the %s 256x128 sheet of the frame (Numpad 6)", g_smokeSwap ? "first" : "second");
            ShowNotice(g_smokeSwap ? L"Дим: шари обміняно" : L"Дим: шари як спершу",
                       g_smokeSwap ? L"Smoke: layers swapped" : L"Smoke: layers as at first",
                       L"Numpad 6 обмінює, який із двох листів сірий. Порівняйте з Xbox.",
                       L"Numpad 6 swaps which of the two sheets is the grey one. Compare with the Xbox.", 4);
        }
        held6 = d6;
    }
}  // display.cpp, at the first Present

bool InstallD3dTrace(bool full) {
    if (g_cfg.traceWater) {
        InstallReflectionProbe();
        InstallMaterialSlotProbe();
    }
    g_fullLayer = full;
    void** slot = FindImportSlot(GetModuleHandleW(nullptr), "d3d9.dll", "Direct3DCreate9");
    if (!slot) {
        Log("d3d: Direct3DCreate9 import not found, device layer skipped");
        return false;
    }
    r_Direct3DCreate9 = (CreateD3dFn)*slot;
    if (!SwapImport(slot, (void*)H_Direct3DCreate9, nullptr)) {
        Log("d3d: could not patch the import table, device layer skipped");
        return false;
    }
    if (full)
        Log("d3d: device layer installed (tracing %s, shadow constant %s)", g_cfg.traceResources ? "on" : "off", g_cfg.shadowScale > 100 ? "on" : "off");
    else
        Log("d3d: device creation watched (a failed CreateDevice is reported instead of a crash); the device layer is not needed");
    return true;
}

}  // namespace ufx
