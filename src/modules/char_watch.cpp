// [Debug] CharacterWatch: who is where and doing what, for reports about characters that float, sink or jump. Read only.
//
// Over every character near the camera: name or number, kind, the motion's size and the position. In the log: a full list
// when it is switched on (and on Numpad 5), and a line whenever one moves in a way people do not: far in one frame, or
// steadily upwards while hardly moving over the ground.
//
// The data (DP.exe 1.01b): CNpcMain (pointer at 0138A760h) holds the live NPCs at +114h, 128 object pointers (the insert is
// FUN_004ABF90). An object: type id +30h (2 resident, 3 enemy, 4 crowd, 5-7 animals), position +58h/+5Ch/+60h, heading
// +7Ch, the current motion's record +18Ch (u16 bones +8, u16 frames +0Ah). World units: York is about 17 tall.
#include "../base.h"
#include "../ui/ui.h"
#include "../ui/theme.h"

namespace ufx {
bool NpcNameOf(u32 object, char* out, int capacity);  // npc_map.cpp: the resident's name, false for others
u32 PlayerObjectNow();
namespace {

constexpr u32 kNpcMainPtrVa = 0x0138A760, kViewProjVa = 0x01481238;
constexpr u32 kRegistryOff = 0x114;
constexpr int kSlots = 128, kActors = kSlots + 1;  // the last one is York
constexpr u32 kSpan = 0x618;                       // CCharacter

struct Actor {
    u32 object;
    float x, y, z;
    float baseY, baseX, baseZ;  // where it was when the current two-second watch began
    DWORD baseAt, lastLog, flagged;
};
Actor g_actors[kActors];
int g_logs = 0;
bool g_was = false;

bool Readable(u32 p, u32 size) {
    MEMORY_BASIC_INFORMATION mbi;
    if (p < 0x10000 || (p & 3) || p + size < p || !VirtualQuery((const void*)(uintptr_t)p, &mbi, sizeof(mbi))) return false;
    if (mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
    return (uintptr_t)mbi.BaseAddress + mbi.RegionSize >= (uintptr_t)p + size;
}
u32 U(u32 a) { return *(volatile const u32*)(uintptr_t)a; }
float F(u32 a) { return *(volatile const float*)(uintptr_t)a; }

bool IsObject(u32 p) {
    if (!Readable(p, kSpan)) return false;
    const u32 vt = U(p);
    return vt >= 0x0076E000u && vt < 0x00885000u;  // .rdata of DP.exe 1.01b
}

const char* KindName(u32 type) {
    switch (type) {
        case 1: return "player";
        case 2: return "resident";
        case 3: return "enemy";
        case 4: return "crowd";
        case 5: return "animal";
        case 6: return "dog";
        case 7: return "bird";
        case 8: return "killer";
        case 9: return "car";
        default: return "object";
    }
}

void Name(u32 object, char* out, int capacity) {
    const u32 type = U(object + 0x30) & 0xFF;  // the bits above the id are draw flags
    if (type == 1) lstrcpynA(out, "York", capacity);
    else if (!NpcNameOf(object, out, capacity)) wsprintfA(out, "%s %02X", KindName(type), type);
}

void Motion(u32 object, int* bones, int* frames, u32* record) {
    *bones = *frames = 0;
    *record = U(object + 0x18C);
    if (Readable(*record, 12)) {
        *bones = *(volatile const u16*)(uintptr_t)(*record + 8);
        *frames = *(volatile const u16*)(uintptr_t)(*record + 10);
    }
}

// One line of the log about one character, in whole world units.
void Report(const char* what, int slot, u32 object) {
    char name[24];
    Name(object, name, sizeof(name));
    int bones, frames;
    u32 record;
    Motion(object, &bones, &frames, &record);
    Log("characters: %s: slot %d %s (%s) at %d %d %d, heading %d, motion %08X (%d bones, %d frames)", what, slot, name,
        KindName(U(object + 0x30) & 0xFF), (int)F(object + 0x58), (int)F(object + 0x5C), (int)F(object + 0x60), (int)(F(object + 0x7C) * 57.3f), record,
        bones, frames);
}

u32 ActorObject(int slot) {
    if (slot == kSlots) return PlayerObjectNow();
    const u32 main = Readable(kNpcMainPtrVa, 4) ? U(kNpcMainPtrVa) : 0;
    if (!Readable(main + kRegistryOff, kSlots * 4)) return 0;
    const u32 p = U(main + kRegistryOff + (u32)slot * 4);
    return p && IsObject(p) ? p : 0;
}

void Dump(const char* why) {
    int n = 0;
    for (int i = 0; i < kActors; ++i)
        if (const u32 p = ActorObject(i)) {
            Report(why, i, p);
            ++n;
        }
    Log("characters: %d listed", n);
}

float Abs(float v) { return v < 0 ? -v : v; }

void Watch(int slot, u32 p, DWORD now) {
    Actor& a = g_actors[slot];
    const float x = F(p + 0x58), y = F(p + 0x5C), z = F(p + 0x60);
    const bool finite = x == x && y == y && z == z && Abs(x) < 1e7f && Abs(y) < 1e7f && Abs(z) < 1e7f;
    if (a.object != p) {  // a new character in this slot
        a = {p, x, y, z, y, x, z, now, 0, 0};
        return;
    }
    const char* what = nullptr;
    if (!finite) {
        what = "the position is not a number";
    } else if (Abs(y - a.y) > 30.f || Abs(x - a.x) + Abs(z - a.z) > 150.f) {
        what = "moved far in one frame";
    } else if (now - a.baseAt >= 2000) {
        if (y - a.baseY > 25.f && Abs(x - a.baseX) + Abs(z - a.baseZ) < 100.f) what = "rising while hardly moving";
        else if (a.baseY - y > 80.f && Abs(x - a.baseX) + Abs(z - a.baseZ) < 100.f) what = "falling while hardly moving";
        a.baseX = x, a.baseY = y, a.baseZ = z, a.baseAt = now;
    }
    if (what) {
        a.flagged = now | 1;
        if (g_logs < 300 && now - a.lastLog > 2000) {
            a.lastLog = now;
            ++g_logs;
            Log("characters: before: slot %d at %d %d %d", slot, (int)a.x, (int)a.y, (int)a.z);
            Report(what, slot, p);
        }
    }
    a.x = x, a.y = y, a.z = z;
}

// World to layout units by the matrix the game draws with (row vector times matrix, as net_chat's names over heads).
bool Project(float x, float y, float z, float* sx, float* sy, float* depth) {
    const float* m = (const float*)(uintptr_t)kViewProjVa;
    float c[4];
    for (int j = 0; j < 4; ++j) c[j] = x * m[j] + y * m[4 + j] + z * m[8 + j] + m[12 + j];
    if (!(c[3] > 0.5f && c[3] < 1500.f)) return false;  // about 150 metres
    *sx = (c[0] / c[3] * 0.5f + 0.5f) * 1280.f;
    *sy = (-c[1] / c[3] * 0.5f + 0.5f) * 720.f;
    *depth = c[3];
    return *sx > -60.f && *sx < 1340.f && *sy > 0.f && *sy < 720.f;
}

}  // namespace

int CharacterObjects(u32* out, int max) {
    int n = 0;
    for (int i = 0; i < kSlots && n < max; ++i)
        if (const u32 p = ActorObject(i)) out[n++] = p;
    return n;
}

// Once per shown frame.
void CharacterWatchFrame(void* device) {
    if (!g_cfg.charWatch) {
        g_was = false;
        return;
    }
    const DWORD now = GetTickCount();
    if (!g_was) {
        g_was = true;
        for (Actor& a : g_actors) a = {};
        Dump("list");
    }
    static bool key = false;
    const HWND w = GameWindowHandle();
    const bool down = w && GetForegroundWindow() == w && (GetAsyncKeyState(VK_NUMPAD5) & 0x8000) != 0;
    if (down && !key) Dump("list asked for");
    key = down;
    if (!PlayerObjectNow()) return;  // no world: the menus, a loading screen

    for (int i = 0; i < kActors; ++i)
        if (const u32 p = ActorObject(i)) Watch(i, p, now);
        else g_actors[i].object = 0;

    if (ui::IsOpen() || !ui::OverlayBegin(device)) return;  // the panel is not covered with labels
    int shown = 0;
    for (int i = 0; i < kActors && shown < 24; ++i) {
        const Actor& a = g_actors[i];
        float sx, sy, depth;
        if (!a.object || !IsObject(a.object) || !Project(a.x, a.y + 22.f, a.z, &sx, &sy, &depth)) continue;
        ++shown;
        char name[24];
        Name(a.object, name, sizeof(name));
        int bones, frames;
        u32 record;
        Motion(a.object, &bones, &frames, &record);
        wchar_t top[64], below[96];
        wsprintfW(top, L"%S  #%d", name, i);
        wsprintfW(below, L"%d %d %d  ·  anim %d/%d", (int)a.x, (int)a.y, (int)a.z, frames, bones);
        const bool bad = a.flagged && now - a.flagged < 5000;
        const float wTop = ui::TextWidth(top, 13, ui::kSemibold), wBelow = ui::TextWidth(below, 11);
        const float width = (wTop > wBelow ? wTop : wBelow) + 12;
        ui::FillRound(sx - width / 2, sy - 36, width, 32, 5, bad ? 0xD0C4192B : 0xB00B0B0C);
        ui::DrawText(top, sx - wTop / 2, sy - 35, ui::theme::kWhite, 13, ui::kSemibold);
        ui::DrawText(below, sx - wBelow / 2, sy - 18, bad ? ui::theme::kWhite : ui::theme::kMuted, 11);
    }
    ui::OverlayEnd();
}

}  // namespace ufx
