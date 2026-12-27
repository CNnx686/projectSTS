#include "DefaultContentSource.h"
#include "BattleGameData.h"
#include "content/CardLibrary.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <system_error>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

namespace sts {
namespace {
namespace fs = std::filesystem;
std::string utf8Path(const fs::path& path) {
    return path.u8string();
}
// 数据和校验规则必须来自同一目录，避免混用不同版本的内容包。
bool hasCatalogFiles(const fs::path& directory) {
    static const char* names[] = {
        "cards.json",   "cards.schema.json",   "characters.json", "characters.schema.json",
        "enemies.json", "enemies.schema.json", "relics.json",     "relics.schema.json"};
    std::error_code ec;
    for (const char* name : names) {
        ec.clear();
        if (!fs::is_regular_file(directory / name, ec) || ec)
            return false;
    }
    return true;
}
} // namespace

std::string defaultContentDirectory() {
    std::vector<fs::path> candidates;
#ifdef _MSC_VER
    char* value = nullptr;
    if (_dupenv_s(&value, nullptr, "PROJECTSTS_CONTENT_DIR") != 0)
        throw std::runtime_error("Cannot read PROJECTSTS_CONTENT_DIR");
    std::unique_ptr<char, decltype(&std::free)> configured(value, &std::free);
    if (value && *value)
        return value;
#else
    if (const char* configured = std::getenv("PROJECTSTS_CONTENT_DIR"))
        if (*configured)
            return configured;
#endif
#ifdef _WIN32
    std::vector<wchar_t> executable(32768, wchar_t());
    const DWORD length =
        GetModuleFileNameW(nullptr, executable.data(), static_cast<DWORD>(executable.size()));
    if (length > 0 && length < executable.size()) {
        fs::path cursor = fs::path(std::wstring(executable.data(), length)).parent_path();
        for (int depth = 0; depth < 5 && !cursor.empty(); ++depth) {
            candidates.push_back(cursor / L"Resources");
            const fs::path parent = cursor.parent_path();
            if (parent == cursor)
                break;
            cursor = parent;
        }
    }
#endif
    std::error_code ec;
    fs::path cursor = fs::current_path(ec);
    if (!ec)
        for (int depth = 0; depth < 5 && !cursor.empty(); ++depth) {
            candidates.push_back(cursor / "Resources");
            const fs::path parent = cursor.parent_path();
            if (parent == cursor)
                break;
            cursor = parent;
        }
    for (const auto& candidate : candidates)
        if (hasCatalogFiles(candidate))
            return utf8Path(candidate);
    return candidates.empty() ? std::string("Resources") : utf8Path(candidates.front());
}

namespace {
using Enemy = ::CoreEnemyKind;
using Encounter = std::vector<CoreEncounterEnemy>;

Type displayType(CardType type) {
    switch (type) {
    case CardType::Attack:
        return Type::Attack;
    case CardType::Skill:
        return Type::Skill;
    case CardType::Power:
        return Type::Power;
    }
    return Type::Skill;
}
Target displayTarget(TargetType target) {
    switch (target) {
    case TargetType::Enemy:
        return Target::Enemy;
    case TargetType::Self:
        return Target::Self;
    case TargetType::AllEnemies:
        return Target::AllEnemies;
    case TargetType::None:
        return Target::None;
    }
    return Target::None;
}
Card displayCard(const content::CardDefinition& definition) {
    const ::Card& card = definition.card;
    return Card{card.id,
                card.name,
                definition.description,
                card.cost,
                displayType(card.type),
                displayTarget(card.target),
                definition.pool};
}

class DefaultContentSource final : public BattleContentSource {
public:
    explicit DefaultContentSource(const std::string& directory) {
        std::string error;
        if (!library_.loadDirectory(directory, error))
            throw std::invalid_argument("Content loading failed: " + error);
    }
    const ::BattleCatalog* battleCatalog() const override { return &library_; }

    std::vector<Character> characters() const override {
        std::vector<Character> result;
        for (const auto& source : library_.characters()) {
            Character character;
            character.id = source.id;
            character.name = source.name;
            character.text = source.description;
            character.maxHp = source.maxHp;
            character.energy = source.energy;
            character.deck = source.initialDeck;
            character.relics = source.relics;
            character.chainChance = source.chainChance;
            character.maxChain = source.maxChain;
            character.chainConfigured = true;
            result.push_back(std::move(character));
        }
        return result;
    }

    std::optional<Card> card(const CardId& id) const override {
        const auto* definition = library_.findCard(id);
        return definition ? std::optional<Card>(displayCard(*definition)) : std::nullopt;
    }

    std::optional<::Card> coreCard(const CardId& id) const override {
        const auto* definition = library_.findCard(id);
        return definition ? std::optional<::Card>(definition->card) : std::nullopt;
    }

    Pools rewardPools(const std::string& character) const override {
        Pools pools;
        const auto* definition = library_.findCharacter(character);
        if (!definition)
            return pools;
        const auto excluded = [&](const std::string& id) {
            const auto& exclusions = definition->rewardExclusions;
            return std::find(exclusions.begin(), exclusions.end(), id) != exclusions.end();
        };
        const auto append = [&](const content::CardDefinition& card) {
            if (card.pool == character) {
                pools.exclusive.push_back(card.card.id);
                return;
            }
            if (card.pool != "common" || excluded(card.card.id))
                return;
            pools.common.push_back(card.card.id);
        };
        for (const auto& entry : library_.cards())
            append(entry);
        for (const auto& entry : library_.variants())
            append(entry);
        return pools;
    }

    std::optional<Encounter> encounter(const BattleInput& in) const override {
        const auto slime = configuredEnemy(Enemy::Slime);
        const auto mage = configuredEnemy(Enemy::SkeletonMage);
        const auto beast = configuredEnemy(Enemy::RockBeast);
        if (in.kind == NodeKind::Boss)
            return Encounter{{configuredEnemy(Enemy::Gatekeeper)}};
        if (in.kind == NodeKind::Elite)
            return Encounter{beast, slime};
        if (in.kind != NodeKind::Fight)
            return std::nullopt;
        const bool first = (std::mt19937(in.seed)() & 1u) == 0;
        if (in.nodeId <= 10)
            return first ? Encounter{slime, slime} : Encounter{mage};
        return first ? Encounter{mage, slime} : Encounter{beast};
    }

    std::optional<std::string> relicName(const std::string& id) const override {
        const auto* definition = library_.findRelic(id);
        return definition ? std::optional<std::string>(definition->name) : std::nullopt;
    }
    std::optional<std::string> canonicalRelicId(const std::string& id) const override {
        return library_.canonicalRelicId(id);
    }

private:
    CoreEncounterEnemy configuredEnemy(Enemy kind) const {
        const auto* definition = library_.findEnemy(kind);
        if (!definition)
            throw std::invalid_argument("Missing enemy in content catalog");
        // A ranged HP value must be resolved by Battle's seeded RNG, not here.
        const int hp = definition->maxHpMax > definition->maxHp ? 0 : definition->maxHp;
        return CoreEncounterEnemy{definition->name, hp, {}, definition->kind, definition->id};
    }

    content::CardLibrary library_;
};
} // namespace

std::shared_ptr<const BattleContentSource> makeDefaultContentSource() {
    // Resolve on each request so a changed or incomplete override cannot reuse a stale catalog.
    return makeContentSource(defaultContentDirectory());
}
std::shared_ptr<const BattleContentSource> makeContentSource(const std::string& directory) {
    return std::make_shared<const DefaultContentSource>(directory);
}
std::shared_ptr<GameData> makeBattleGameData() {
    return std::make_shared<BattleGameData>(makeDefaultContentSource());
}
} // namespace sts
