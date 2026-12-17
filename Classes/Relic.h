#pragma once
#include "Card.h"
#include <memory>
#include <string>

class Battle;
struct BattlePlayer;

class Relic {
public:
    virtual ~Relic() = default;
    virtual std::string id() const = 0;
    virtual void onBattleStart(Battle&, BattlePlayer&) {}
    virtual void onTurnStart(Battle&, BattlePlayer&) {}
    virtual void onTurnEnd(Battle&, BattlePlayer&) {}
    virtual void onCardPlayed(Battle&, BattlePlayer&, const Card&, int) {}
    // 查询倍率不改变状态；成功结算后才标记手套已使用。
    virtual double cardDamageMultiplier(const Card&) const { return 1.0; }
};

class IronWallRelic final : public Relic {
public:
    std::string id() const override { return "relic_iron_wall"; }
    void onBattleStart(Battle&, BattlePlayer&) override;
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

// 通用遗物 ID 暂定，待 B 确认；两个角色专属 ID 沿用交接文档。
inline std::unique_ptr<Relic> makeRelic(const std::string& id) {
    if (id == "relic_iron_wall" || id == "iron_wall") return std::make_unique<IronWallRelic>();
    if (id == "relic_poison" || id == "poison_coating") return std::make_unique<VenomRelic>();
    if (id == "relic_ember" || id == "embers") return std::make_unique<EmberRelic>();
    if (id == "veteran_gloves") return std::make_unique<VeteranGloves>();
    if (id == "star_poker") return std::make_unique<StarPoker>();
    return nullptr;
}
