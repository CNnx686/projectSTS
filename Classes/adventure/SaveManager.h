#pragma once

#include "MapGenerator.h"
#include "Reward.h"
#include "Potions.h"
#include <algorithm>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace sts {

enum class SaveStatus { Ok, Missing, Corrupt, Incompatible, IoError };

struct RunSnapshot {
    int version = 1;
    std::string savedAt, character;
    std::optional<int> hp, maxHp;
    std::optional<std::vector<CardId>> deck;
    std::optional<std::vector<std::string>> relics;
    std::uint32_t mapSeed = 0;
    int currentNode = 0;
    std::vector<int> visitedNodes{0};
    Counts rewardAppearCount;
    potions::Stock stock = potions::initial;
    int vigorUsed = 0;
};

struct LoadResult {
    SaveStatus status;
    std::optional<RunSnapshot> snapshot;
};

// Shared by save and restore. Version and character-specific defaults are
// handled by the caller; a missing HP is distinct from an explicit zero.
inline bool validCheckpoint(const RunSnapshot& s) {
    // A checkpoint is a resumable post-node state, never the initial start node.
    // Keep this structural gate independent of the content catalog; RunState
    // performs the catalog-specific checks before applying the snapshot.
    if (s.character.empty() || s.character.size() > 128 || (s.hp && *s.hp <= 0) || (s.maxHp && *s.maxHp <= 0))
        return false;
    if (!potions::valid(s.stock) || s.vigorUsed < 0 || s.vigorUsed > potions::maxDoses ||
        (s.vigorUsed && !s.maxHp))
        return false;
    if (s.deck) {
        if (s.deck->size() < 5)
            return false;
        for (const auto& id : *s.deck) {
            if (id.empty() || id.size() > 128)
                return false;
        }
    }
    if (s.relics) {
        for (const auto& id : *s.relics) {
            if (id.empty() || id.size() > 128)
                return false;
        }
    }
    for (const auto& entry : s.rewardAppearCount) {
        if (entry.first.empty() || entry.first.size() > 128 || entry.second == 0 || entry.second > 2)
            return false;
    }

    const auto& path = s.visitedNodes;
    if (s.currentNode <= 0 || path.size() < 2 || path.front() != 0 || path.back() != s.currentNode)
        return false;
    const auto map = MapGenerator::generate(s.mapSeed);
    // The map is a finite layered DAG. A longer path cannot be valid, and
    // rejecting it here also bounds work for caller-constructed snapshots.
    if (map.empty() || path.size() > map.size())
        return false;
    int previous = path.front();
    for (std::size_t i = 1; i < path.size(); ++i) {
        if (previous < 0 || static_cast<std::size_t>(previous) >= map.size())
            return false;
        const int candidate = path[i];
        if (candidate < 0 || static_cast<std::size_t>(candidate) >= map.size())
            return false;
        // Range-check both endpoints before indexing the map, then verify the
        // directed edge. This keeps the validator safe even if map topology changes.
        const auto& next = map[static_cast<std::size_t>(previous)].next;
        if (std::find(next.begin(), next.end(), candidate) == next.end())
            return false;
        previous = candidate;
    }
    if (previous < 0 || static_cast<std::size_t>(previous) >= map.size())
        return false;
    // Each visited chest pays for at most one refill, shared across both types.
    const auto chests =
        std::count_if(path.begin(), path.end(), [&](int id) { return map[id].kind == NodeKind::Chest; });
    const int refills = std::max(0, s.stock[0] - 1) + std::max(0, s.stock[1] + s.vigorUsed - 1);
    return refills <= chests && map[static_cast<std::size_t>(previous)].kind != NodeKind::Boss;
}

// One injected slot path. RunState resolves omitted character-dependent fields
// and validates gameplay invariants before applying a loaded snapshot.
class SaveManager {
public:
    explicit SaveManager(std::filesystem::path file);
    LoadResult load() const;
    SaveStatus save(const RunSnapshot& snapshot) const;
    SaveStatus clearSlot() const;

private:
    std::filesystem::path file_;
};

} // namespace sts
