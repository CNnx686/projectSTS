#pragma once
#include "Card.h"
#include <memory>
#include <string>
#include <vector>

class Battle;
struct BattlePlayer;

// JSON relic definitions are data, not per-ID C++ branches.
enum class RelicTrigger { BattleStart, TurnStart, TurnEnd, CardPlayed };
enum class RelicEffectKind {
    Block,
    PoisonBonus,
    DamageAll,
    FirstAttackMultiplier,
    RandomEnergy
};

struct RelicDefinition {
    std::string id;
    std::string name;
    std::string description;
    RelicTrigger trigger = RelicTrigger::BattleStart;
    RelicEffectKind effect = RelicEffectKind::Block;
    int value = 0;
    int min = 0;
    int max = 0;
    std::vector<std::string> aliases;
};

class Relic {
public:
    virtual ~Relic() = default;
    virtual std::string id() const = 0;
    virtual void onBattleStart(Battle&, BattlePlayer&) {}
    virtual void onTurnStart(Battle&, BattlePlayer&) {}
    // Return true once to preserve a battle-start shield through the owner's first turn.
    virtual bool preserveOpeningBlockOnTurnStart() { return false; }
    virtual void onTurnEnd(Battle&, BattlePlayer&) {}
    virtual void onCardPlayed(Battle&, BattlePlayer&, const Card&, int) {}
    // 查询倍率不改变状态；成功结算后才标记手套已使用。
    virtual double cardDamageMultiplier(const Card&) const { return 1.0; }
};

class DataRelic final : public Relic {
public:
    explicit DataRelic(const RelicDefinition& definition)
        : definition_(definition) {}
    std::string id() const override { return definition_.id; }
    const RelicDefinition& definition() const { return definition_; }
    void onBattleStart(Battle&, BattlePlayer&) override;
    void onTurnStart(Battle&, BattlePlayer&) override;
    bool preserveOpeningBlockOnTurnStart() override;
    void onTurnEnd(Battle&, BattlePlayer&) override;
    void onCardPlayed(Battle&, BattlePlayer&, const Card&, int) override;
    double cardDamageMultiplier(const Card& card) const override;
private:
    RelicDefinition definition_;
    bool usedThisBattle_ = false;
    bool openingBlockPending_ = false;
};

// CardLibrary installs a scoped provider after all JSON files pass validation.
// The legacy factories below remain available to isolated A-module tests.
struct RelicDefinitionProvider {
    const void* context = nullptr;
    const RelicDefinition* (*find)(const void*, const std::string&) = nullptr;
};
inline RelicDefinitionProvider& relicDefinitionProvider() {
    static RelicDefinitionProvider provider;
    return provider;
}

class IronWallRelic final : public Relic {
public:
    std::string id() const override { return "relic_iron_wall"; }
    void onBattleStart(Battle&, BattlePlayer&) override;
    bool preserveOpeningBlockOnTurnStart() override {
        const bool preserve = openingBlockPending_;
        openingBlockPending_ = false;
        return preserve;
    }
private:
    bool openingBlockPending_ = false;
};
class VenomRelic final : public Relic {
public:
    std::string id() const override { return "relic_poison"; }
    void onCardPlayed(Battle&, BattlePlayer&, const Card&, int) override;
};
class EmberRelic final : public Relic {
public:
    std::string id() const override { return "relic_ember"; }
    void onTurnEnd(Battle&, BattlePlayer&) override;
};
class VeteranGloves final : public Relic {
public:
    std::string id() const override { return "veteran_gloves"; }
    void onBattleStart(Battle&, BattlePlayer&) override { usedThisBattle_ = false; }
    double cardDamageMultiplier(const Card& card) const override {
        return !usedThisBattle_ && card.type == CardType::Attack ? 2.0 : 1.0;
    }
    void onCardPlayed(Battle&, BattlePlayer&, const Card& card, int) override {
        if (card.type == CardType::Attack) usedThisBattle_ = true;
    }
private:
    bool usedThisBattle_ = false;
};
class StarPoker final : public Relic {
public:
    std::string id() const override { return "star_poker"; }
    void onTurnStart(Battle&, BattlePlayer&) override;
};

inline std::unique_ptr<Relic> makeRelic(const std::string& id) {
    if (relicDefinitionProvider().find) {
        const RelicDefinition* definition =
            relicDefinitionProvider().find(relicDefinitionProvider().context, id);
        return definition ? std::unique_ptr<Relic>(new DataRelic(*definition)) : nullptr;
    }
    if (id == "relic_iron_wall" || id == "iron_wall") return std::make_unique<IronWallRelic>();
    if (id == "relic_poison" || id == "poison_coating") return std::make_unique<VenomRelic>();
    if (id == "relic_ember" || id == "embers") return std::make_unique<EmberRelic>();
    if (id == "veteran_gloves") return std::make_unique<VeteranGloves>();
    if (id == "star_poker") return std::make_unique<StarPoker>();
    return nullptr;
}
