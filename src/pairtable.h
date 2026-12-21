// A table from an object's address to its index in a dense array, for the switchable textures of texture_override.cpp.
//
// Open addressing with linear probing over a fixed number of slots. The dense array is the caller's: when an element is
// removed the caller moves its last element into the gap and tells the table the new index (Move). Removed slots are kept as
// marks so that probing still passes over them; when a quarter of the table is marks it is rebuilt in place of itself.
// No allocation, no library calls: the table is plain memory the caller provides zeroed (host test: tests/test_pairtable.cpp).
#pragma once
#include <stdint.h>

namespace ufx {
namespace pairtable {

constexpr int kSlots = 32768;        // a power of two
constexpr int kMaxKeys = kSlots / 2;  // the caller keeps at most this many

struct Slot {
    const void* key;  // nullptr = empty, kGone = a removed one
    int index;
};
struct Table {
    Slot slot[kSlots];
    Slot spare[kSlots];  // the live slots while the table is rebuilt
    int count, gone;
};

inline const void* Gone() { return (const void*)(uintptr_t)1; }

inline uint32_t Home(const void* key) { return (((uint32_t)(uintptr_t)key >> 4) * 2654435761u) >> 17; }  // 15 bits

// The slot that holds the key, or -1.
inline int Find(const Table& t, const void* key) {
    uint32_t s = Home(key);
    for (int n = 0; n < kSlots; ++n, s = (s + 1) & (kSlots - 1)) {
        const void* k = t.slot[s].key;
        if (!k) return -1;
        if (k == key) return (int)s;
    }
    return -1;
}

// The index kept for the key, or -1.
inline int IndexOf(const Table& t, const void* key) {
    const int s = Find(t, key);
    return s < 0 ? -1 : t.slot[s].index;
}

inline void Place(Table& t, const void* key, int index) {
    uint32_t s = Home(key);
    while (t.slot[s].key && t.slot[s].key != Gone()) s = (s + 1) & (kSlots - 1);
    if (t.slot[s].key == Gone()) --t.gone;
    t.slot[s] = {key, index};
}

inline void Rebuild(Table& t) {
    int live = 0;
    for (int i = 0; i < kSlots; ++i) {
        if (t.slot[i].key && t.slot[i].key != Gone()) t.spare[live++] = t.slot[i];
        t.slot[i] = {nullptr, 0};
    }
    t.gone = 0;
    for (int i = 0; i < live; ++i) Place(t, t.spare[i].key, t.spare[i].index);
}

// False when the key is already there, is not a usable address, or the table is full.
inline bool Insert(Table& t, const void* key, int index) {
    if (!key || key == Gone() || t.count >= kMaxKeys || Find(t, key) >= 0) return false;
    Place(t, key, index);
    ++t.count;
    return true;
}

inline bool Remove(Table& t, const void* key) {
    const int s = Find(t, key);
    if (s < 0) return false;
    t.slot[s].key = Gone();
    ++t.gone;
    --t.count;
    if (t.gone > kSlots / 4) Rebuild(t);
    return true;
}

// The key's element now sits at another index of the caller's array.
inline bool Move(Table& t, const void* key, int index) {
    const int s = Find(t, key);
    if (s < 0) return false;
    t.slot[s].index = index;
    return true;
}

}  // namespace pairtable
}  // namespace ufx
