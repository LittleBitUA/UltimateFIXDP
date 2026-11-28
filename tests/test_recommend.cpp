// src/recommend.h on the host.
#include "recommend.h"
#include <stdio.h>

static int g_failed = 0;
#define CHECK(x)                                        \
    do {                                                \
        if (!(x)) {                                     \
            printf("FAIL line %d: %s\n", __LINE__, #x); \
            ++g_failed;                                 \
        }                                               \
    } while (0)

using recommend::Preset;

int main() {
    CHECK(Preset("NVIDIA GeForce RTX 3060", 1920) == 2);
    CHECK(Preset("NVIDIA GeForce RTX 4070", 2560) == 1);
    CHECK(Preset("AMD Radeon RX 6700 XT", 1920) == 2);
    CHECK(Preset("Intel(R) Arc(TM) A770 Graphics", 1920) == -1 || Preset("Intel(R) Arc(TM) A770 Graphics", 1920) >= 1);
    CHECK(Preset("NVIDIA GeForce GTX 1060 6GB", 1920) == 1);
    CHECK(Preset("Radeon RX 580 Series", 1920) == 1);
    CHECK(Preset("Intel(R) UHD Graphics 630", 1920) == 0);
    CHECK(Preset("AMD Radeon(TM) Graphics", 1920) == 0);
    CHECK(Preset("AMD Radeon Vega 8 Graphics", 1920) == 0);
    CHECK(Preset("NVIDIA GeForce MX150", 1920) == 0);
    CHECK(Preset("AMD Custom GPU 0405", 1280) == 1);
    CHECK(Preset("Some Virtual Adapter", 1920) == -1);
    if (g_failed) printf("recommend: %d checks FAILED\n", g_failed);
    else printf("recommend: all checks passed\n");
    return g_failed != 0;
}
