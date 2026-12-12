#pragma once

#include "Reward.h"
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
};

struct LoadResult {
    SaveStatus status;
    std::optional<RunSnapshot> snapshot;
};

// Shared by save and restore. Version and character-specific defaults are
// handled by the caller; a missing HP is distinct from an explicit zero.
bool validCheckpoint(const RunSnapshot& snapshot);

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
