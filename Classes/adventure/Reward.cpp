#include "Reward.h"
#include <algorithm>

namespace sts {

std::vector<CardId> drawReward(const Pools& pools, const Counts& counts, std::mt19937& rng) {
    std::vector<CardId> offer;
    auto pick = [&](const std::vector<CardId>& pool, std::size_t limit) {
        std::vector<CardId> eligible;
        for (const auto& id : pool) {
            const auto count = counts.find(id);
            if (id.empty() || (count != counts.end() && count->second >= 2))
                continue;
            if (std::find(offer.begin(), offer.end(), id) != offer.end())
                continue;
            if (std::find(eligible.begin(), eligible.end(), id) == eligible.end())
                eligible.push_back(id);
        }
        std::shuffle(eligible.begin(), eligible.end(), rng);
        offer.insert(offer.end(), eligible.begin(), eligible.begin() + std::min(limit, eligible.size()));
    };
    pick(pools.common, 1);
    pick(pools.exclusive, 2);
    pick(pools.common, 3 - offer.size());
    return offer;
}
} // namespace sts
