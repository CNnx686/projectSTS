#pragma once
#include "Combatant.h"
#include <memory>
#include <string>

class Battle;

// 能力对象属于当前战斗；通过虚函数提供不同触发行为。
class Power {
public:
    virtual ~Power() = default;
    virtual void onBattleStart(Battle&, Combatant&) {}
    virtual void onTurnStart(Battle&, Combatant&) {}
    virtual void onCardPlayed(Battle&, Combatant&, const Card&) {}
    virtual void onTurnEnd(Battle&, Combatant&) {}
    // 默认不改变连锁概率；派生类可提供概率下限。
    virtual double chainChanceFloor() const { return 0.0; }
    virtual std::string describe() const = 0;
};

class Metallicize final : public Power {
public:
    explicit Metallicize(int amount) : amount_(amount) {}
    void onTurnEnd(Battle&, Combatant& owner) override {
        owner.addBlock(amount_);
    }
    std::string describe() const override { return "金属化"; }
private:
    int amount_;
};

class BloodRage final : public Power {
public:
    explicit BloodRage(int amount) : amount_(amount) {}
    void onTurnStart(Battle&, Combatant& owner) override {
        owner.addStatus(StatusType::Strength, amount_);
    }
    std::string describe() const override { return "血怒"; }
private:
    int amount_;
};

class ThousandBlades final : public Power {
public:
    explicit ThousandBlades(int amount) : amount_(amount) {}
    // Battle 尚未完整定义，函数体放在 Battle.h 末尾。
    void onCardPlayed(Battle&, Combatant&, const Card&) override;
    std::string describe() const override { return "千刃"; }
private:
    int amount_;
};

class ChainEnhance final : public Power {
public:
    double chainChanceFloor() const override { return 0.8; }
    std::string describe() const override { return "连锁强化"; }
};

// 暂定 ID；除 metallicize 外，需与 B 的数据字典确认。
inline bool isSupportedPower(const std::string& id, int amount) {
    if (id == "chain_enhance") return amount == 80;
    return amount > 0 && (id == "metallicize" || id == "blood_rage" || id == "thousand_blades");
}
inline std::unique_ptr<Power> makePower(const std::string& id, int amount) {
    if (!isSupportedPower(id, amount)) return nullptr;
    if (id == "chain_enhance") return std::make_unique<ChainEnhance>();
    if (id == "metallicize") return std::make_unique<Metallicize>(amount);
    if (id == "blood_rage") return std::make_unique<BloodRage>(amount);
    return std::make_unique<ThousandBlades>(amount);
}
