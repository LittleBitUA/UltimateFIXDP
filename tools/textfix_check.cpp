// Host tool: holds a textfix file against a MES_ALL.MES the way the mod does: every "?" line must be what the record says,
// every "=" line must encode. Exit code 1 when a pair would not be used.
//   c++ -std=c++17 -Isrc -o build/textfix_check tools/textfix_check.cpp && build/textfix_check mes_all.mes textfix/english.txt
#include "mes.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace ufx;

static std::vector<uint8_t> ReadAll(const char* path) {
    std::vector<uint8_t> out;
    FILE* fp = std::fopen(path, "rb");
    if (!fp) return out;
    uint8_t buf[65536];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, fp)) > 0;) out.insert(out.end(), buf, buf + n);
    std::fclose(fp);
    return out;
}

static GlyphMap g_map;
static uint8_t g_encoded[kMesMaxWords * 2], g_normalised[kMesMaxWords * 2];

int main(int argc, char** argv) {
    if (argc < 3) return std::fprintf(stderr, "usage: textfix_check MES_ALL.MES fixes.txt\n"), 2;
    const std::vector<uint8_t> file = ReadAll(argv[1]), fixes = ReadAll(argv[2]);
    MesFile f;
    if (!MesOpen(file.data(), (uint32_t)file.size(), &f)) return std::fprintf(stderr, "not a MES file\n"), 2;
    std::vector<uint32_t> order(f.count), spanEnd(f.count);
    const uint32_t n = MesPhysicalOrder(f, order.data());
    if (n == 0xFFFFFFFF || !n) return 2;
    uint8_t icons[32] = {};
    MesIndex(f, order.data(), n, spanEnd.data(), icons);
    GlyphMapDefault(g_map);
    GlyphMapToolDefaults(g_map);
    int bad = 0, good = 0;
    uint32_t expectId = 0xFFFFFFFF;
    std::string expect;
    const char* p = (const char*)fixes.data();
    const char* end = p + fixes.size();
    while (p < end) {
        const char* e = p;
        while (e < end && *e != '\n') ++e;
        const char *q = p, *le = e;
        p = e < end ? e + 1 : end;
        while (le > q && le[-1] == '\r') --le;
        MesSkipBlank(q, le);
        if (q == le || *q == ';') continue;
        uint32_t id = 0;
        if (le - q < 3 || q[0] != '0' || !MesParseNumber(q, le, &id)) { ++bad; std::printf("bad line\n"); continue; }
        MesSkipBlank(q, le);
        if (q == le || (*q != '?' && *q != '=')) { ++bad; std::printf("0x%04X: neither ? nor =\n", id); continue; }
        const bool question = *q == '?';
        ++q;
        if (q < le && *q == ' ') ++q;
        if (question) { expectId = id; expect.assign(q, le); continue; }
        uint32_t words = 0;
        bool same = false;
        MesErrorInfo info = {0, 0, 0, 0};
        if (id != expectId) { ++bad; std::printf("0x%04X: no ? line before it\n", id); continue; }
        MesError err = MesEncodeFor(f, spanEnd.data(), id, expect.data(), expect.data() + expect.size(), g_map, icons, g_encoded, g_normalised, &words, &same, &info);
        if (err != kMesOk || !same) { ++bad; std::printf("0x%04X: the ? line is not what the record says (error %d)\n", id, (int)err); continue; }
        err = MesEncodeFor(f, spanEnd.data(), id, q, le, g_map, icons, g_encoded, g_normalised, &words, &same, &info);
        if (err != kMesOk || same) { ++bad; std::printf("0x%04X: the correction %s (error %d, value %u)\n", id, same ? "changes nothing" : "does not encode", (int)err, info.value); continue; }
        ++good;
        std::printf("0x%04X: ok (%u words)\n", id, words);
    }
    std::printf("%d corrections would be used, %d would not\n", good, bad);
    return bad ? 1 : 0;
}
