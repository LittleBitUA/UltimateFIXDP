// The shadows' spray as the Xbox 360 game has it (issue 41), rebuilt from the PC game's own files. Portable: no Windows
// headers; tests/test_spray.cpp runs it on the build host.
//
// What differs (read from the PC archives and from a dump of the console's effect data):
//  - The effect descriptions W0SPL008 .. W0SPL012. On the console they are five different sprays whose pictures are bright
//    magenta (BLOOD_ANI01, BLOOD_ANI05, BLOOD_SP08, BLOOD_SP09, DROP_B03). The PC game has ONE description under all five names,
//    with other pictures. The console's five are still in the PC archives as the "green" set (XWP/GREEN/W0SPL008 ..), which the
//    PC game never loads under these names: byte for byte the console's files, except that every picture is the green twin
//    (BLOOD_GANI01, .., DROP_GB03) and carries the twin's resource number.
//  - The pictures BLOOD_SP08 and BLOOD_SP07. On PC the packs of those names hold dark pictures (PURPLE02, PURPLE01). The
//    console's are the green twins BLOOD_GSP08 / BLOOD_GSP07 with other colours: red and blue from the twin's green, green from
//    its red (the largest difference found between such a copy and the console's picture was 13 of 255 in one texel).
// So the console's data is: the green descriptions with the plain picture names and numbers, and the two green pictures
// recoloured. Nothing of the console's is needed or shipped.
//
// An effect description (XWP) is 11A0h bytes: a 20h header and sixteen slots of 118h; a slot's picture is the resource number
// at +C8h (asked first by the loader at 0067896Fh) and the pack's file name at +108h, sixteen characters with no end mark when
// the name is that long.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace ufx {
namespace spray {

constexpr size_t kXwpSize = 0x11A0, kSlotsAt = 0x20, kSlotSize = 0x118, kSlotId = 0xC8, kSlotName = 0x108;
constexpr int kSlots = 16, kNameLen = 16;
constexpr int kFirst = 8, kLast = 12;  // W0SPL008 .. W0SPL012

// The plain name of a green picture pack: "BLOOD_GSP08.XPC" -> "BLOOD_SP08.XPC", "DROP_GB03.XPC" -> "DROP_B03.XPC".
// `green` is ended; `plain` takes kNameLen + 1 characters. False = not a name of the green set (left as it is).
inline bool PlainName(const char* green, char* plain) {
    static const char* const heads[2] = {"BLOOD_G", "DROP_G"};
    for (const char* head : heads) {
        int n = 0;
        while (head[n] && green[n] == head[n]) ++n;
        if (head[n]) continue;
        int o = 0;
        for (int i = 0; i < n - 1; ++i) plain[o++] = green[i];           // without the G
        for (int i = n; green[i] && o < kNameLen; ++i) plain[o++] = green[i];
        plain[o] = 0;
        return o > n - 1;
    }
    return false;
}

// A green description becomes the console's: every slot that names a green picture gets the plain one, with the number
// `idOf(name)` gives for it (the resource number of the pack of that file name; below 0 = the game has none). Returns how many
// slots were rewritten; -1 when the data is not such a description or a picture is missing (the data may then be half
// rewritten: the caller drops it).
template <class IdOf>
inline int Rewrite(uint8_t* xwp, size_t size, IdOf idOf) {
    if (size != kXwpSize) return -1;
    int done = 0;
    for (int i = 0; i < kSlots; ++i) {
        uint8_t* slot = xwp + kSlotsAt + (size_t)i * kSlotSize;
        char name[kNameLen + 1], plain[kNameLen + 1];
        int n = 0;
        for (; n < kNameLen && slot[kSlotName + n]; ++n) {
            const uint8_t c = slot[kSlotName + n];
            if (c < 0x20 || c > 0x7E) return -1;
            name[n] = (char)c;
        }
        name[n] = 0;
        if (!n || !PlainName(name, plain)) continue;
        const int id = idOf((const char*)plain);
        if (id < 0 || id > 0xFFFF) return -1;
        slot[kSlotId] = (uint8_t)id;
        slot[kSlotId + 1] = (uint8_t)(id >> 8);
        slot[kSlotId + 2] = slot[kSlotId + 3] = 0;
        int o = 0;
        for (; plain[o]; ++o) slot[kSlotName + o] = (uint8_t)plain[o];
        for (; o < kNameLen; ++o) slot[kSlotName + o] = 0;
        ++done;
    }
    return done;
}

// One colour of a DXT block (5 bits red, 6 green, 5 blue): red and blue from its green, green from its red.
inline uint16_t Recolour565(uint16_t c) {
    const uint32_t r = c >> 11, g = (c >> 5) & 63u;
    return (uint16_t)(((g >> 1) << 11) | (((r << 1) | (r >> 4)) << 5) | (g >> 1));
}

// A DDS file of the DXT3 or DXT5 kind, every level: the two colours of each block are recoloured (the blocks of those kinds
// always blend between their two colours, so which of them is the larger number does not matter), alpha is left alone.
// False = not such a file; nothing was changed.
inline bool GreenToMagenta(uint8_t* dds, size_t size) {
    if (size < 128 + 16 || dds[0] != 'D' || dds[1] != 'D' || dds[2] != 'S' || dds[3] != ' ') return false;
    if (dds[84] != 'D' || dds[85] != 'X' || dds[86] != 'T' || (dds[87] != '3' && dds[87] != '5')) return false;
    for (size_t at = 128; at + 16 <= size; at += 16) {
        uint8_t* c = dds + at + 8;
        for (int k = 0; k < 2; ++k) {
            const uint16_t v = Recolour565((uint16_t)(c[k * 2] | (c[k * 2 + 1] << 8)));
            c[k * 2] = (uint8_t)v;
            c[k * 2 + 1] = (uint8_t)(v >> 8);
        }
    }
    return true;
}

}  // namespace spray
}  // namespace ufx
