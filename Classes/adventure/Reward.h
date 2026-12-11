#pragma once

#include "adapters/GameData.h"
#include <cstdint>
#include <random>
#include <unordered_map>

namespace sts {

using OfferId = std::uint64_t;
using Counts = std::unordered_map<CardId, unsigned>;

struct Offer {
    OfferId id;
    std::vector<CardId> cards;
};

std::vector<CardId> drawReward(const Pools& pools, const Counts& counts, std::mt19937& rng);

} // namespace sts
