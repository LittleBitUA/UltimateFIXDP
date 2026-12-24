// The places of the game the players can go to together: the buildings of the town, each with the entry York comes to inside and the one
// in front of its door. A place travels as its number in this table and nothing else (netproto.h, kActGather), so neither a player nor
// a server can name a place that is not here.
//
// Every number is the game's own: the level is a building's area number with variant 0 (variant 1 is the same building in a chapter of
// the story and is not offered), the entries are the records its doors name (UPDATA/XOP, category 0, sub 2 and 3). Checked by a script:
// each entry exists once and stands on the other side of the door that names it.
#pragma once
#include <stdint.h>

namespace ufx {
namespace net {

struct Place {
    uint8_t area;
    uint8_t inside;    // the entry inside, in the building's level
    uint16_t outside;  // the entry before its door, in the town
    int x, z;          // where that is: the building's point on the map
    const wchar_t *uk, *en;
};
constexpr int kPlaces = 20;
constexpr uint32_t kOutside = 100;  // a place's number and this: before its door
inline const Place& PlaceOf(uint32_t value) {
    static const Place places[kPlaces] = {
        {6, 8, 14, -16271, -6079, L"відділок шерифа", L"the sheriff's department"},
        {11, 12, 6, -17161, 3958, L"готель", L"the hotel"},
        {15, 18, 13, -17193, -7430, L"закусочна A&G", L"the A&G Diner"},
        {10, 3, 278, -32046, 2196, L"лікарня", L"the hospital"},
        {4, 5, 29, 16668, 15452, L"галерея", L"the gallery"},
        {12, 4, 24, -12304, -15395, L"театр", L"the playhouse"},
        {13, 8, 25, 4759, -1303, L"крамниця Milk Barn", L"the Milk Barn store"},
        {21, 7, 9, 3074, -880, L"крамниця (Wesley)", L"Wesley's shop"},
        {8, 22, 18, -13415, -4234, L"бар зі сценою (Carol)", L"Carol's bar"},
        {14, 4, 31, 7442, 634, L"бар (Richard)", L"Richard's bar"},
        {5, 1, 30, 34498, -27299, L"маєток (Harry)", L"Harry's mansion"},
        {20, 3, 10872, 7937, 866, L"майстерня (Quint)", L"Quint's workshop"},
        {23, 5, 10873, 4512, 2259, L"дім (Emily)", L"Emily's house"},
        {22, 1, 26, 3988, -3670, L"дім (George)", L"George's house"},
        {7, 10, 21, -26999, -7800, L"дім (Thomas, Carol)", L"Thomas and Carol's house"},
        {3, 2, 32, 1372, 22311, L"дім (Becky)", L"Becky's house"},
        {16, 7, 33, 23585, -26844, L"дім (Jim)", L"Jim's house"},
        {18, 31, 20, -4985, -2216, L"дім (Keith, Lilly)", L"Keith and Lilly's house"},
        {19, 1, 10871, 7673, 954, L"дім (Sallie, Richard)", L"Sallie and Richard's house"},
        {24, 8, 16, -17440, -5561, L"дім (Nick, Olivia)", L"Nick and Olivia's house"},
    };
    const uint32_t i = (value > kOutside ? value - kOutside : value) - 1u;
    return places[i < (uint32_t)kPlaces ? i : 0];
}
// Nobody is taken to number 5, inside or to its door: the place gives the story away. The others keep their numbers (they go over
// the wire, and players know them); whoever is in there is still known to be in a building (PlaceByArea).
constexpr uint32_t kPlaceClosed = 5;
constexpr int kPlacesOpen = kPlaces - 1;
// 1..kPlaces inside, 101..100 + kPlaces before the door
inline bool PlaceOk(uint32_t value) {
    if (value > kOutside) value -= kOutside;
    return value >= 1 && value <= (uint32_t)kPlaces && value != kPlaceClosed;
}
// The number of the building an area is, 0 = none of the table.
inline int PlaceByArea(uint32_t area) {
    for (int i = 1; i <= kPlaces; ++i)
        if (PlaceOf((uint32_t)i).area == area) return i;
    return 0;
}

}  // namespace net
}  // namespace ufx
