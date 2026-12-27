#include "MapGenerator.h"
#include <random>

namespace sts {
namespace {

constexpr int lanes = 5;
constexpr int nodeId(int row, int lane) {
    return 1 + lanes * (row - 1) + lane;
}

// Uniform bounded draw with a fixed implementation for MSVC/MinGW replays.
unsigned below(std::mt19937& rng, unsigned bound) {
    const auto threshold = static_cast<std::uint32_t>(0u - bound) % bound;
    std::uint32_t value;
    do {
        value = static_cast<std::uint32_t>(rng());
    } while (value < threshold);
    return value % bound;
}

NodeKind chooseKind(std::mt19937& rng, int row, int fights, int elites, int rests) {
    // If every remaining slot must be a battle, retain the eligible elite weight.
    const bool mustFight = fights + (4 - row) < 2;
    const unsigned chestWeight = mustFight ? 0u : 20u;
    const unsigned eliteWeight = row >= 3 && elites < 2 ? 15u : 0u;
    const unsigned restWeight = !mustFight && rests == 0 ? 10u : 0u;
    const unsigned roll = below(rng, 55 + chestWeight + eliteWeight + restWeight);
    if (roll < 55)
        return NodeKind::Fight;
    if (roll < 55 + chestWeight)
        return NodeKind::Chest;
    if (roll < 55 + chestWeight + eliteWeight)
        return NodeKind::Elite;
    return NodeKind::Rest;
}
} // namespace

Map MapGenerator::generate(std::uint32_t seed) {
    std::mt19937 rng(seed);
    Map map{};
    map.front() = {0, -1, 0, NodeKind::Start, {}};
    map.back() = {26, -1, 6, NodeKind::Boss, {}};
    const int chestLane = static_cast<int>(below(rng, lanes));
    std::array<int, lanes> fights{};
    int elites = 0, rests = 0;
    for (int row = 1; row <= 5; ++row) {
        for (int lane = 0; lane < lanes; ++lane) {
            const int id = nodeId(row, lane);
            NodeKind kind = NodeKind::Rest;
            if (row == 1) {
                kind = lane == chestLane ? NodeKind::Chest : NodeKind::Fight;
                map.front().next.push_back(id);
            } else if (row < 5) {
                kind = chooseKind(rng, row, fights[lane], elites, rests);
            }
            fights[lane] += kind == NodeKind::Fight || kind == NodeKind::Elite;
            elites += kind == NodeKind::Elite;
            rests += kind == NodeKind::Rest;
            map[id] = {id, lane, row, kind, {}};
        }
    }
    for (int row = 1; row <= 5; ++row) {
        for (int lane = 0; lane < lanes; ++lane) {
            auto& next = map[nodeId(row, lane)].next;
            next.push_back(row == 5 ? 26 : nodeId(row + 1, lane));
            if (row == 5)
                continue;
            for (int other : {lane - 1, lane + 1}) {
                if (other >= 0 && other < lanes && below(rng, 100) < 40)
                    next.push_back(nodeId(row + 1, other));
            }
        }
    }
    return map;
}
} // namespace sts
