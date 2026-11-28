// src/modcheck.h on the host: what a mod archive may and may not hold.
#include "modcheck.h"
#include <stdio.h>
#include <string.h>

using namespace modcheck;
static int g_failed = 0;
#define CHECK(x)                                        \
    do {                                                \
        if (!(x)) {                                     \
            printf("FAIL line %d: %s\n", __LINE__, #x); \
            ++g_failed;                                 \
        }                                               \
    } while (0)

static Verdict J(const char* path, const char* data = "DDS ") {
    return Judge(path, (int)strlen(path), (const unsigned char*)data, strlen(data));
}

int main() {
    CHECK(J("mod.ini") == kOk);
    CHECK(J("textures/634c9812.dds") == kOk);
    CHECK(J("UPDATA/eu_us/message/output/mes_all.mes") == kOk);
    CHECK(J("text/mes_all.json") == kOk);
    CHECK(J("FONTWIDE.XPC") == kOk);
    CHECK(J("cover.PNG") == kOk);
    CHECK(J("quests/pie.dpquest", "{\"format\"") == kOk);
    CHECK(J("textures/") == kOk);

    // not a kind a mod may bring
    CHECK(J("setup.exe") == kBadKind);
    CHECK(J("textures/d3d9.dll") == kBadKind);
    CHECK(J("run.bat") == kBadKind);
    CHECK(J("run.cmd") == kBadKind);
    CHECK(J("a.ps1") == kBadKind);
    CHECK(J("a.vbs") == kBadKind);
    CHECK(J("a.js") == kBadKind);
    CHECK(J("a.lnk") == kBadKind);
    CHECK(J("a.scr") == kBadKind);
    CHECK(J("a.asi") == kBadKind);
    CHECK(J("a.reg") == kBadKind);
    CHECK(J("UltimateFix.ini") == kBadKind);
    CHECK(J("noextension") == kBadKind);
    CHECK(J(".dds") == kBadKind);
    CHECK(J("photo.dds.exe") == kBadKind);

    // paths that leave the folder or confuse Windows
    CHECK(J("../x.dds") == kBadPath);
    CHECK(J("textures/../../x.dds") == kBadPath);
    CHECK(J("/x.dds") == kBadPath);
    CHECK(J("a//x.dds") == kBadPath);
    CHECK(J("C:/x.dds") == kBadPath);
    CHECK(J("..\\x.dds") == kBadPath);
    CHECK(J("textures\\x.dds") == kBadPath);
    CHECK(J("x.dds:stream.txt") == kBadPath);
    CHECK(J("con.txt") == kBadPath);
    CHECK(J("textures/NUL.dds") == kBadPath);
    CHECK(J("com1 .txt") == kBadPath);
    CHECK(J("x.dds.") == kBadPath);
    CHECK(J("x.dds ") == kBadPath);
    CHECK(J("a/./x.dds") == kBadPath);

    // a program or an archive under a harmless name
    CHECK(J("textures/photo.dds", "MZ\x90") == kBadContent);
    CHECK(J("readme.txt", "#!/bin/sh") == kBadContent);
    CHECK(J("a.png", "\x7F" "ELF") == kBadContent);
    CHECK(J("a.json", "PK\x03\x04") == kBadContent);
    CHECK(J("a.txt", "Rar!") == kBadContent);
    CHECK(J("a.txt", "PKG notes") == kOk);

    CHECK(TopFolder("HD-Pack/textures/a.dds", 22) == 8);
    CHECK(TopFolder("textures/a.dds", 14) == 0);
    CHECK(TopFolder("mod.ini", 7) == 0);

    CHECK(GoodRepo("LittleBitUA/UltimateFIXDP"));
    CHECK(GoodRepo("a-b/c_d.e"));
    CHECK(!GoodRepo("a/b/c"));
    CHECK(!GoodRepo("abc"));
    CHECK(!GoodRepo("../x"));
    CHECK(!GoodRepo("a/.."));
    CHECK(!GoodRepo("a b/c"));
    CHECK(!GoodRepo("a/b?x=1"));
    CHECK(!GoodRepo("https://github.com/a/b"));

    CHECK(NewerTag("v1.4", "1.3"));
    CHECK(NewerTag("1.10", "1.9"));
    CHECK(!NewerTag("1.3", "1.3"));
    CHECK(!NewerTag("v1.3", "1.3"));
    CHECK(!NewerTag("1.2", "1.3"));
    CHECK(NewerTag("2.0", ""));
    CHECK(NewerTag("release-b", "release-a"));
    CHECK(!NewerTag("", "1.0"));

    if (g_failed) printf("modcheck: %d checks FAILED\n", g_failed);
    else printf("modcheck: all checks passed\n");
    return g_failed != 0;
}
