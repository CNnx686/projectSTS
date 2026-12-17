
#ifndef PROJECTSTS_CARD_H_
#define PROJECTSTS_CARD_H_

#include <string>
#include <vector>
#include <cstdint>

// 三种卡牌类型
enum class CardType
{
    Attack,     // 打击牌
    Skill,      // 技能牌
    Power       // 能力牌
};

// 九种卡牌效果
enum class EffectKind
{
    Damage,         // 造成伤害
    Block,          // 获得护盾
    Poison,         // 施加中毒
    Draw,           // 抽牌
    GainEnergy,     // 获得能量
    ApplyStatus,    // 施加力量、虚弱、脆弱
    AddPower,       // 添加能力
    DamageRandom,   // 随机伤害：0 ~ value
    ExecuteDamage   // 目标生命严格低于30%时使用 lowHpDamage
};

// 状态类型
enum class StatusType
{
    Poison,         // 中毒
    Strength,       // 力量
    Weak,           // 虚弱
    Vulnerable      // 脆弱
};

// 卡牌目标类型
enum class TargetType
{
    Enemy,          // 单个敌人
    Self,           // 自己
    AllEnemies,     // 所有敌人
    None            // 不需要目标
};

// 一条卡牌效果
struct CardEffect
{
    EffectKind kind = EffectKind::Damage;

    int value = 0;

    // Damage 的攻击段数，默认一次
    int times = 1;

    // ApplyStatus 使用
    StatusType status = StatusType::Strength;

    // AddPower 使用
    std::string powerId;

    // ExecuteDamage 使用；普通效果忽略此字段。
    int lowHpDamage = 0;
};

// 一张卡牌的数据
struct Card
{
    std::string id;
    std::string name;

    int cost = 0;

    CardType type = CardType::Attack;
    TargetType target = TargetType::None;

    // 按照 vector 中的顺序依次结算效果
    std::vector<CardEffect> effects;
};

using CardInstanceId = std::uint64_t;
struct CardInstance { CardInstanceId instance = 0; Card card; };
#endif  // PROJECTSTS_CARD_H_
