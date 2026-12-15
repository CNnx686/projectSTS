#pragma once

#include "adapters/GameData.h"
#include <array>
#include <cstdint>
#include <vector>

namespace sts {

struct Node {
    int id, lane, row;
    NodeKind kind;
    std::vector<int> next;
};

using Map = std::array<Node, 27>;

class MapGenerator {
public:
    static Map generate(std::uint32_t seed);
};

} // namespace sts
