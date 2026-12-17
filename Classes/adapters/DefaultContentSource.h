#pragma once

#include "GameData.h"
#include <memory>

namespace sts {
class BattleContentSource;

// Shared catalog, independent battle state. Keep the core's global types out of UI headers.
std::shared_ptr<const BattleContentSource> makeDefaultContentSource();
std::shared_ptr<GameData> makeBattleGameData();
} // namespace sts
