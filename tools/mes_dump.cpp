// Host tool: every record of a MES_ALL.MES as a line "0x1234 = text" (the form of UltimateFix\text\*.txt and of textfix files).
//   c++ -std=c++17 -Isrc -o build/mes_dump tools/mes_dump.cpp && build/mes_dump mes_all.mes > mes_all.txt
#include "mes.h"

#include <cstdio>
#include <vector>

using namespace ufx;

int main(int argc, char** argv) {
    if (argc < 2) return std::fprintf(stderr, "usage: mes_dump MES_ALL.MES\n"), 2;
    FILE* fp = std::fopen(argv[1], "rb");
    if (!fp) return std::fprintf(stderr, "cannot open %s\n", argv[1]), 1;
    std::vector<uint8_t> file;
    uint8_t buf[65536];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, fp)) > 0;) file.insert(file.end(), buf, buf + n);
    std::fclose(fp);
    MesFile f;
    if (!MesOpen(file.data(), (uint32_t)file.size(), &f)) return std::fprintf(stderr, "not a MES file\n"), 1;
    std::vector<uint32_t> order(f.count), spanEnd(f.count);
    const uint32_t n = MesPhysicalOrder(f, order.data());
    if (n == 0xFFFFFFFF || !n) return std::fprintf(stderr, "offset table not as expected\n"), 1;
    uint8_t icons[32] = {};
    MesIndex(f, order.data(), n, spanEnd.data(), icons);
    std::vector<char> text(1 << 16);
    for (uint32_t id = 0; id < f.count; ++id) {
        const uint32_t off = MesOffset(f, id);
        if (!off) continue;
        MesOriginal orig;
        MesErrorInfo info = {0, 0, 0, 0};
        if (MesOriginalOf(f, spanEnd.data(), id, &orig, &info) != kMesOk) continue;
        const uint32_t len = MesDecode(orig.rec, orig.words, text.data(), (uint32_t)text.size());
        std::printf("0x%04X = %.*s\n", id, (int)len, text.data());
    }
    return 0;
}
