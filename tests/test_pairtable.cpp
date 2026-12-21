// Host test of src/pairtable.h: the table is driven the way texture_override.cpp drives it (a dense array with the last
// element moved into a removed one's place) against std::unordered_map, with addresses that collide on purpose.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <vector>

#include "pairtable.h"

using namespace ufx::pairtable;

static int g_failed = 0;
#define CHECK(x)                                                    \
    do {                                                            \
        if (!(x)) {                                                 \
            ++g_failed;                                             \
            if (g_failed < 20) std::printf("fail: %s (line %d)\n", #x, __LINE__); \
        }                                                           \
    } while (0)

static uint32_t g_seed = 12345;
static uint32_t Rand() {
    g_seed = g_seed * 1664525u + 1013904223u;
    return g_seed >> 8;
}

int main() {
    Table* t = (Table*)std::calloc(1, sizeof(Table));
    std::vector<const void*> dense;                 // the caller's array: element i has key dense[i]
    std::unordered_map<const void*, int> expected;  // key -> index

    CHECK(!Insert(*t, nullptr, 0));
    CHECK(!Insert(*t, Gone(), 0));
    CHECK(Find(*t, (const void*)0x1000) == -1);

    // texture objects are heap blocks: addresses 16 bytes apart in a few clusters, so many share a home slot
    auto address = [](uint32_t n) { return (const void*)(uintptr_t)(0x10000000u + (n % 8) * 0x08000000u + (n / 8) * 16u); };

    int rebuiltSeen = 0;
    for (int step = 0; step < 600000; ++step) {
        const uint32_t r = Rand() % 100;
        if (r < 55 && (int)dense.size() < kMaxKeys) {
            const void* key = address(Rand() % 60000);
            const bool had = expected.count(key) != 0;
            const bool ok = Insert(*t, key, (int)dense.size());
            CHECK(ok == !had);
            if (ok) {
                expected[key] = (int)dense.size();
                dense.push_back(key);
            }
        } else if (!dense.empty()) {
            // remove a random element the way PairDrop does: mark it, then the last element takes its place
            const int index = (int)(Rand() % dense.size());
            const void* key = dense[index];
            const int goneBefore = t->gone;
            CHECK(Remove(*t, key));
            if (t->gone < goneBefore) ++rebuiltSeen;
            expected.erase(key);
            const int last = (int)dense.size() - 1;
            if (index != last) {
                dense[index] = dense[last];
                CHECK(Move(*t, dense[index], index));
                expected[dense[index]] = index;
            }
            dense.pop_back();
            CHECK(Find(*t, key) == -1);
        }
        CHECK(t->count == (int)dense.size());
        if (step % 5000 == 0 || step > 599000) {
            for (const auto& e : expected) CHECK(IndexOf(*t, e.first) == e.second);
            for (int i = 0; i < (int)dense.size(); ++i) CHECK(IndexOf(*t, dense[i]) == i);
            CHECK(IndexOf(*t, address(70000 + (uint32_t)step)) == -1);
        }
    }
    CHECK(rebuiltSeen > 0);  // the rebuild ran and nothing was lost over it

    // a full table refuses more and still finds everything
    while ((int)dense.size() < kMaxKeys) {
        const void* key = address(100000 + (uint32_t)dense.size());
        if (Insert(*t, key, (int)dense.size())) {
            expected[key] = (int)dense.size();
            dense.push_back(key);
        }
    }
    CHECK(!Insert(*t, address(900000), 0));
    for (int i = 0; i < (int)dense.size(); ++i) CHECK(IndexOf(*t, dense[i]) == i);
    // emptied again
    while (!dense.empty()) {
        CHECK(Remove(*t, dense.back()));
        dense.pop_back();
    }
    CHECK(t->count == 0);
    CHECK(Find(*t, address(5)) == -1);

    std::free(t);
    if (g_failed) {
        std::printf("pairtable: %d check(s) failed\n", g_failed);
        return 1;
    }
    std::printf("pairtable: all checks passed (rebuilds seen: %d)\n", rebuiltSeen);
    return 0;
}
