// Host test of src/spray.h: the console's spray of the shadows rebuilt from the PC game's green set (issue 41).
#include <stdio.h>
#include <string.h>
#include "spray.h"

using namespace ufx::spray;

static int g_failed = 0;
#define CHECK(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); ++g_failed; } } while (0)

static int IdOf(const char* name) {
    if (!strcmp(name, "BLOOD_ANI01.XPC")) return 6082;
    if (!strcmp(name, "BLOOD_SP08.XPC")) return 6100;
    if (!strcmp(name, "DROP_B03.XPC")) return 16611;
    return -1;
}
static void Name(uint8_t* xwp, int slot, const char* name, uint32_t id) {
    uint8_t* s = xwp + kSlotsAt + (size_t)slot * kSlotSize;
    memset(s + kSlotName, 0, kNameLen);
    memcpy(s + kSlotName, name, strlen(name) < (size_t)kNameLen ? strlen(name) : (size_t)kNameLen);
    memcpy(s + kSlotId, &id, 4);
}

int main() {
    // ---- names
    char plain[kNameLen + 1];
    CHECK(PlainName("BLOOD_GSP08.XPC", plain) && !strcmp(plain, "BLOOD_SP08.XPC"));
    CHECK(PlainName("BLOOD_GANI01.XPC", plain) && !strcmp(plain, "BLOOD_ANI01.XPC"));  // sixteen characters: the whole field
    CHECK(PlainName("DROP_GB03.XPC", plain) && !strcmp(plain, "DROP_B03.XPC"));
    CHECK(!PlainName("BLOOD_SP08.XPC", plain) && !PlainName("DROP_B03.XPC", plain) && !PlainName("SMOKE01.XPC", plain) && !PlainName("", plain));
    CHECK(!PlainName("BLOOD_G", plain) && !PlainName("DROP_G", plain));  // nothing after the letter

    // ---- a description
    static uint8_t xwp[kXwpSize];
    memset(xwp, 0, sizeof xwp);
    Name(xwp, 0, "BLOOD_GANI01.XPC", 17589);
    Name(xwp, 1, "BLOOD_GSP08.XPC", 17592);
    Name(xwp, 2, "SMOKE01.XPC", 700);   // not of the green set: left alone
    Name(xwp, 15, "DROP_GB03.XPC", 17595);
    xwp[kSlotsAt + kSlotSize] = 7;      // the field after slot 0's sixteen-character name
    CHECK(Rewrite(xwp, sizeof xwp, IdOf) == 3);
    const uint8_t* s0 = xwp + kSlotsAt;
    CHECK(!memcmp(s0 + kSlotName, "BLOOD_ANI01.XPC\0", 16) && s0[kSlotId] == (6082 & 255) && s0[kSlotId + 1] == (6082 >> 8) && s0[kSlotId + 2] == 0);
    CHECK(xwp[kSlotsAt + kSlotSize] == 7);
    const uint8_t* s2 = xwp + kSlotsAt + 2 * kSlotSize;
    CHECK(!memcmp(s2 + kSlotName, "SMOKE01.XPC", 12) && s2[kSlotId] == (700 & 255) && s2[kSlotId + 1] == (700 >> 8));
    const uint8_t* s15 = xwp + kSlotsAt + 15 * kSlotSize;
    CHECK(!memcmp(s15 + kSlotName, "DROP_B03.XPC\0\0\0\0", 16) && s15[kSlotId] == (16611 & 255) && s15[kSlotId + 1] == (16611 >> 8));
    CHECK(Rewrite(xwp, sizeof xwp, IdOf) == 0);                 // a second pass finds nothing to do
    CHECK(Rewrite(xwp, sizeof xwp - 1, IdOf) == -1);            // not a description
    Name(xwp, 3, "BLOOD_GSP09.XPC", 17593);                     // a picture the game does not have under its plain name
    CHECK(Rewrite(xwp, sizeof xwp, IdOf) == -1);
    Name(xwp, 3, "BLOOD_G\x01", 1);                             // not text
    CHECK(Rewrite(xwp, sizeof xwp, IdOf) == -1);

    // ---- colours: red and blue from green, green from red
    CHECK(Recolour565(0x07E0) == 0xF81F);                       // pure green -> magenta
    CHECK(Recolour565(0xF800) == 0x07E0);                       // pure red -> green
    CHECK(Recolour565(0x001F) == 0x0000);                       // blue is dropped
    CHECK(Recolour565(0xFFFF) == 0xFFFF && Recolour565(0) == 0);
    CHECK(Recolour565((uint16_t)((3u << 11) | (40u << 5) | 9u)) == (uint16_t)((20u << 11) | (6u << 5) | 20u));
    static uint8_t dds[128 + 16 * 3 + 5];
    memset(dds, 0, sizeof dds);
    memcpy(dds, "DDS ", 4);
    memcpy(dds + 84, "DXT5", 4);
    for (int b = 0; b < 3; ++b) {
        uint8_t* blk = dds + 128 + 16 * b;
        memset(blk, 0xAA, 8);                                   // alpha: must stay
        blk[8] = 0xE0; blk[9] = 0x07; blk[10] = 0x00; blk[11] = 0xF8;
        memset(blk + 12, 0x1B, 4);                              // the texels' choices: must stay
    }
    memset(dds + 128 + 48, 0x5C, 5);                            // a tail shorter than a block: must stay
    CHECK(GreenToMagenta(dds, sizeof dds));
    for (int b = 0; b < 3; ++b) {
        const uint8_t* blk = dds + 128 + 16 * b;
        CHECK(blk[0] == 0xAA && blk[7] == 0xAA && blk[8] == 0x1F && blk[9] == 0xF8 && blk[10] == 0xE0 && blk[11] == 0x07 && blk[12] == 0x1B && blk[15] == 0x1B);
    }
    CHECK(dds[128 + 48] == 0x5C && dds[128 + 52] == 0x5C);
    memcpy(dds + 84, "DXT1", 4);                                // its blocks have a second mode that depends on the colours' order
    CHECK(!GreenToMagenta(dds, sizeof dds) && dds[128 + 8] == 0x1F);
    memcpy(dds + 84, "DXT3", 4);
    CHECK(GreenToMagenta(dds, sizeof dds) && !GreenToMagenta(dds, 100) && !GreenToMagenta(dds + 1, sizeof dds - 1));

    if (g_failed) { printf("spray: %d checks failed\n", g_failed); return 1; }
    printf("spray: all checks passed\n");
    return 0;
}
