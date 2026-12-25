#pragma once

#include "GameData.h"
#include <memory>

namespace sts {
class BattleContentSource;

// Common resource lookup for production and standalone content tests.
std::string defaultContentDirectory();
// Each source owns a catalog. An explicit environment override must be complete.
std::shared_ptr<const BattleContentSource> makeDefaultContentSource();
// Explicit directory entry used by content integration tests and tooling.
std::shared_ptr<const BattleContentSource> makeContentSource(const std::string& directory);
std::shared_ptr<GameData> makeBattleGameData();
} // namespace sts
