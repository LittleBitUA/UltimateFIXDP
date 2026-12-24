// Multiplayer: the game is not saved while a session runs. The places, the time, a race and the change of the hero move York about
// in ways the story knows nothing of, and one saved step like that would stay in his only save file.
//
// First, the script command that opens the save screen (0C2h, FUN_00439160; a telephone, a bed, the end of a chapter) is passed
// over. The game does that itself in a chapter's replay, by bit 8 of the word at CGame+83500Ch: here the bit is set for the length
// of the call, so the script goes on exactly as it does there. Second, whatever else would write dp.sav gets a handle that leads
// nowhere (saves.cpp): the game believes it has saved, the file stays as it was, and the player is told.
//
// After the session the game can be saved again, unless York was moved by it; then only once a save has been loaded.
#include "../base.h"
#include "../sites.h"

namespace ufx {
bool WorldActive();
namespace {
constexpr u32 kAreaOff = 0x834FE0;
constexpr u32 kSaveScreenVa = 0xBE5970 + 0x160;  // 1 or 4 while the save screen is there
volatile bool g_moved = false;
typedef void(__attribute__((thiscall)) * CommandFn)(void*);

void Told() {
    static DWORD at = 0;
    if (at && GetTickCount() - at < 3000) return;
    at = StampNow();
    if (NetMode() != kNetOff)
        ShowNotice(L"Гру не збережено", L"The game is not saved", L"У мультиплеєрі збереження вимкнено. Ваш файл збереження не змінено.",
                   L"Saving is off in the multiplayer. Your save file has not been changed.", 6);
    else
        ShowNotice(L"Гру не збережено", L"The game is not saved", L"Мультиплеєр змінив місце, час або героя. Завантажте збереження з головного меню, і зберігати знову буде можна.",
                   L"The multiplayer changed the place, the time or the hero. Load a save from the main menu to be able to save again.", 9);
}

void __attribute__((thiscall)) SaveCommandHook(void* script) {
    const CommandFn original = (CommandFn)(uintptr_t)kSaveCommandFn;
    u8* game = *(u8* volatile*)(uintptr_t)kGameManagerPtrVa;
    if (!game || !NetNoSaving()) {
        original(script);
        return;
    }
    volatile u8* bits = game + kAreaOff + 0x2C;
    const u8 was = *bits;
    *bits = (u8)(was | 8u);
    original(script);
    *bits = (u8)((*bits & ~8u) | (was & 8u));
    Log("multiplayer: the script's save is passed over (%s)", NetMode() != kNetOff ? "a session runs" : "the session moved York, no save was loaded since");
    if (!(was & 8u)) Told();
}
}  // namespace

// (the server of a co-op story saves as ever: the story is his own, and the guests' games never write)
bool NetNoSaving() { return g_moved || (NetMode() != kNetOff && !(NetMode() == kNetHost && NetStoryOn())); }
void NetSaveMoved(const char* what) {
    if (!g_moved) Log("multiplayer: %s: no saving until a save is loaded", what);
    g_moved = true;
}
void NetSaveRefused() {
    Log("multiplayer: a write of dp.sav is refused, the file stays as it is");
    Told();
}
// dp.sav is opened for reading. At the title that is a load, and the story is its own again; the save screen reads the file too.
void NetSaveRead() {
    if (!g_moved || (NetMode() != kNetOff && !(NetMode() == kNetHost && NetStoryOn())) || WorldActive() || *(volatile u8*)(uintptr_t)kSaveScreenVa) return;
    g_moved = false;
    Log("multiplayer: a save is loaded, saving is allowed again");
}
const wchar_t* NetSaveText() { return g_cfg.language == 1 ? L"* The game is not saved during the multiplayer" : L"* Під час мультиплеєра гра не зберігається"; }

void InstallNetSave() {
    const bool a = PatchCall(kSiteSaveCommand1.va, kSiteSaveCommand1.bytes, kSiteSaveCommand1.len, (const void*)SaveCommandHook);
    const bool b = PatchCall(kSiteSaveCommand2.va, kSiteSaveCommand2.bytes, kSiteSaveCommand2.len, (const void*)SaveCommandHook);
    Log("multiplayer: no saving during a session (%d of 2 places of the script command)", (int)a + (int)b);
}

}  // namespace ufx
