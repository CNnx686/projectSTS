#ifndef PROJECTSTS_CONTENT_CARD_LIBRARY_H_
#define PROJECTSTS_CONTENT_CARD_LIBRARY_H_

#include "Battle.h"
#include "Relic.h"

#include <string>
#include <vector>

namespace content {

struct CardDefinition {
    ::Card card;
    std::string description;
    std::string pool;
};

struct CharacterDefinition {
    std::string id;
    std::string name;
    std::string description;
    int maxHp = 0;
    int energy = 3;
    double chainChance = 0.0;
    int maxChain = 0;
    std::vector<std::string> initialDeck;
    std::vector<std::string> relics;
    // Common-pool card IDs excluded from this character's reward pool.
    std::vector<std::string> rewardExclusions;
};

struct EnemyDefinition {
    std::string id;
    std::string name;
    CoreEnemyKind kind = CoreEnemyKind::Generic;
    int maxHp = 0;
    int maxHpMax = 0;
    std::vector<CoreEnemyIntent> pattern;
    int maxRoars = 0;
    CoreEnemyIntent roarFallback;
    int burrowAtPercent = 0;
    CoreEnemyIntent burrowIntent;
    std::string burrowText;
    int stunAtPercent = 0;
    CoreEnemyIntent stunIntent;
    std::string stunText;
    std::vector<CoreEnemyIntent> phaseTwoPattern;
};

// Immutable content catalog. Battle instances copy all definitions they use.
class CardLibrary {
public:
    CardLibrary() = default;
    ~CardLibrary();
    CardLibrary(const CardLibrary&) = delete;
    CardLibrary& operator=(const CardLibrary&) = delete;

    // Loading is atomic: failure leaves the previous valid catalog untouched.
    bool loadDirectory(const std::string& directory, std::string& error);
    bool isLoaded() const { return loaded_; }
    const std::string& directory() const { return directory_; }

    // Providers are scoped to this catalog's lifetime and can be replaced by a
    // test catalog. Activation never copies battle state.
    void activate();
    void deactivate();

    const std::vector<CardDefinition>& cards() const { return cards_; }
    const std::vector<CardDefinition>& variants() const { return variants_; }
    const std::vector<CharacterDefinition>& characters() const { return characters_; }
    const std::vector<EnemyDefinition>& enemies() const { return enemies_; }
    const std::vector<RelicDefinition>& relics() const { return relics_; }

    const CardDefinition* findCard(const std::string& id) const;
    const CharacterDefinition* findCharacter(const std::string& id) const;
    const EnemyDefinition* findEnemy(const std::string& id) const;
    const EnemyDefinition* findEnemy(CoreEnemyKind kind) const;
    const RelicDefinition* findRelic(const std::string& id) const;
    std::optional<std::string> canonicalRelicId(const std::string& id) const;

private:
    static const RelicDefinition* relicForProvider(const void* context,
                                                   const std::string& id);
    static bool enemyForProvider(const void* context, CoreEnemyKind kind,
                                 EnemySlot& slot);

    bool loaded_ = false;
    std::string directory_;
    std::vector<CardDefinition> cards_;
    std::vector<CardDefinition> variants_;
    std::vector<CharacterDefinition> characters_;
    std::vector<EnemyDefinition> enemies_;
    std::vector<RelicDefinition> relics_;
    RelicDefinitionProvider previousRelicProvider_;
    RuleEnemyProvider previousEnemyProvider_;
    bool active_ = false;
};

} // namespace content

#endif // PROJECTSTS_CONTENT_CARD_LIBRARY_H_
