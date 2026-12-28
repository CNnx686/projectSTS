#pragma once

#include <algorithm>
#include <array>

namespace sts::potions {
// These indices are also the order in the expedition snapshot and solo save.
using Stock = std::array<int, 2>;
constexpr Stock initial{1, 1};
constexpr int heal = 0, vigor = 1, capacity = 2, recovery = 12, growth = 5;
constexpr int maxDoses = 5; // Initial bottle plus at most four chest floors.
inline bool valid(const Stock& s) {
    return std::all_of(s.begin(), s.end(), [](int n) { return n >= 0 && n <= capacity; });
}

inline bool canDrink(const Stock& s, int kind, int hp, int maximum) {
    return valid(s) && hp > 0 && hp <= maximum && kind >= heal && kind <= vigor && s[kind] > 0 &&
           (kind == heal ? hp < maximum : maximum <= 1000000 - growth);
}

inline bool drink(Stock& s, int kind, int& hp, int& maximum) {
    if (!canDrink(s, kind, hp, maximum))
        return false;
    --s[kind];
    if (kind == vigor)
        maximum += growth;
    hp += std::min(maximum - hp, kind == heal ? recovery : growth);
    return true;
}

inline bool refill(Stock& s, int kind) {
    if (!valid(s) || kind < heal || kind > vigor || s[kind] >= capacity)
        return false;
    ++s[kind];
    return true;
}
} // namespace sts::potions
