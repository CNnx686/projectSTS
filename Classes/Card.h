
#ifndef PROJECTSTS_CARD_H_
#define PROJECTSTS_CARD_H_

#include <string>
#include <vector>
#include <cstdint>

// 卡牌类型
enum class CardType
{
    Attack,
    Skill,
    Power
};

// 卡牌效果类型
enum class EffectKind
{
    Damage,
    Block,
    Poison,
    Draw,
    GainEnergy,
    ApplyStatus,
    AddPower,
    DamageRandom
};

// 状态类型
enum class StatusType
{
    Poison,
    Strength,
    Weak,
    Vulnerable
};

// 卡牌目标类型
enum class TargetType
{
    Enemy,
    Self,
    AllEnemies,
    None
};

// 单个卡牌效果
struct CardEffect
{
    EffectKind kind = EffectKind::Damage;

    int value = 0;

    int times = 1;

    StatusType status = StatusType::Strength;

    std::string powerId;
};

// 卡牌定义
struct Card
{
    std::string id;

    std::string name;

    int cost = 0;

    CardType type = CardType::Attack;

    TargetType target = TargetType::None;

    std::vector<CardEffect> effects;
};

// 卡牌实例编号类型
using CardInstanceId = std::uint64_t;

// 战斗中的实际卡牌
struct CardInstance
{
    // 唯一实例编号
    // 0表示尚未分配
    CardInstanceId instance = 0;

    // 卡牌定义
    Card card;
};

#endif  // PROJECTSTS_CARD_H_
