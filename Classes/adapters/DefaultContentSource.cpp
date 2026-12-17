#include "DefaultContentSource.h"
#include "BattleGameData.h"

#include <array>
#include <random>

namespace sts {
namespace {
using Effect = ::EffectKind;
using Enemy = ::CoreEnemyKind;
using Encounter = std::vector<CoreEncounterEnemy>;

struct Definition {
    Card display;
    std::vector<::CardEffect> effects;
};

::CardEffect effect(Effect kind, int value, int times = 1) {
    return {kind, value, times, StatusType::Strength, {}, 0};
}
::CardEffect status(StatusType type, int amount) {
    return {Effect::ApplyStatus, amount, 1, type, {}, 0};
}
::CardEffect power(const char* id, int value) {
    return {Effect::AddPower, value, 1, StatusType::Strength, id, 0};
}

// v1.28 section 17: 13 common + 3 warrior + 4 gambler designs.
// The 4-block starting/reward variant replaces defend for Lainly only.
const std::array<Definition, 21> cards{{
    {{"strike", u8"打击", u8"造成 6 点伤害", 1, Type::Attack, Target::Enemy},
        {effect(Effect::Damage, 6)}},
    {{"heavy_slash", u8"重斩", u8"造成 12 点伤害", 2, Type::Attack, Target::Enemy},
        {effect(Effect::Damage, 12)}},
    {{"double_hit", u8"连击", u8"造成 4 点伤害，共 2 段", 1, Type::Attack, Target::Enemy},
        {effect(Effect::Damage, 4, 2)}},
    {{"armor_break", u8"破甲击", u8"造成 5 点伤害并施加 2 层脆弱", 1, Type::Attack, Target::Enemy},
        {effect(Effect::Damage, 5), status(StatusType::Vulnerable, 2)}},
    {{"poison_blade", u8"毒刃", u8"造成 4 点伤害并施加 3 层中毒", 1, Type::Attack, Target::Enemy},
        {effect(Effect::Damage, 4), effect(Effect::Poison, 3)}},
    {{"defend", u8"防御", u8"获得 5 点临时护盾", 1, Type::Skill, Target::Self},
        {effect(Effect::Block, 5)}},
    {{"lainly_defend", u8"防御", u8"获得 4 点临时护盾，可连锁", 1, Type::Skill, Target::Self},
        {effect(Effect::Block, 4)}},
    {{"iron_wall", u8"铁壁", u8"获得 12 点临时护盾", 2, Type::Skill, Target::Self},
        {effect(Effect::Block, 12)}},
    {{"insight", u8"洞察", u8"抽 2 张牌", 1, Type::Skill, Target::Self},
        {effect(Effect::Draw, 2)}},
    {{"weaken", u8"削弱", u8"施加 2 层虚弱", 1, Type::Skill, Target::Enemy},
        {status(StatusType::Weak, 2)}},
    {{"corrode", u8"腐蚀", u8"施加 4 层中毒", 1, Type::Skill, Target::Enemy},
        {effect(Effect::Poison, 4)}},
    {{"metallicize", u8"金属化", u8"回合结束获得 3 点护盾", 1, Type::Power, Target::Self},
        {power("metallicize", 3)}},
    {{"blood_rage", u8"血怒", u8"回合开始获得 2 点力量", 1, Type::Power, Target::Self},
        {power("blood_rage", 2)}},
    {{"thousand_blades", u8"千刃", u8"每次出牌对随机敌人造成 1 点伤害", 2, Type::Power, Target::Self},
        {power("thousand_blades", 1)}},
    {{"battle_spirit", u8"战意", u8"获得 1 点力量", 0, Type::Skill, Target::Self, "hayek"},
        {status(StatusType::Strength, 1)}},
    {{"break_guard", u8"破防", u8"施加 1 层脆弱", 0, Type::Skill, Target::Enemy, "hayek"},
        {status(StatusType::Vulnerable, 1)}},
    {{"execute", u8"处决", u8"造成 24 点伤害，目标生命低于 30% 时改为 36 点", 3, Type::Attack, Target::Enemy, "hayek"},
        {{Effect::ExecuteDamage, 24, 1, StatusType::Strength, {}, 36}}},
    {{"light_strike", u8"轻击", u8"造成 2 点伤害，随机追加 0–2 点", 0, Type::Attack, Target::Enemy, "lainly"},
        {effect(Effect::Damage, 2), effect(Effect::DamageRandom, 2)}},
    {{"spark", u8"星火", u8"造成 2 点伤害，随机追加 0–3 点，可连锁", 1, Type::Skill, Target::Enemy, "lainly"},
        {effect(Effect::Damage, 2), effect(Effect::DamageRandom, 3)}},
    {{"chain_boost", u8"连锁强化", u8"本场连锁概率从 60% 提升至 80%", 1, Type::Power, Target::Self, "lainly"},
        {power("chain_boost", 80)}},
    {{"all_in", u8"赌命", u8"造成 3 点伤害，随机追加 0–15 点", 2, Type::Attack, Target::Enemy, "lainly"},
        {effect(Effect::Damage, 3), effect(Effect::DamageRandom, 15)}}
}};

const Definition* findCard(const CardId& id) {
    for (const auto& entry : cards)
        if (entry.display.id == id) return &entry;
    return nullptr;
}

class DefaultContentSource final : public BattleContentSource {
public:
    std::vector<Character> characters() const override {
        return {
            {"hayek", u8"战士·哈耶克", u8"用战意与破防强化首次攻击", 80, 3,
             {"strike", "strike", "strike", "strike", "defend", "defend", "defend",
              "battle_spirit", "break_guard", "heavy_slash"}, {"veteran_gloves"}},
            {"lainly", u8"赌徒·莱恩利", u8"技能有 60% 概率连锁，最多追加 3 次", 65, 3,
             {"light_strike", "light_strike", "light_strike", "lainly_defend", "lainly_defend",
              "lainly_defend", "spark", "spark", "spark"}, {"star_poker"}}
        };
    }
    std::optional<Card> card(const CardId& id) const override {
        if (const auto* def = findCard(id)) return def->display;
        return std::nullopt;
    }
    std::optional<::Card> coreCard(const CardId& id) const override {
        const auto* def = findCard(id);
        if (!def) return std::nullopt;
        const auto& c = def->display;
        ::Card result{c.id, c.name, c.cost, CardType::Skill, TargetType::None, def->effects};
        switch (c.type) {
        case Type::Attack: result.type = CardType::Attack; break;
        case Type::Skill: result.type = CardType::Skill; break;
        case Type::Power: result.type = CardType::Power; break;
        }
        switch (c.target) {
        case Target::Enemy: result.target = TargetType::Enemy; break;
        case Target::Self: result.target = TargetType::Self; break;
        case Target::AllEnemies: result.target = TargetType::AllEnemies; break;
        case Target::None: result.target = TargetType::None; break;
        }
        return result;
    }
    Pools rewardPools(const std::string& character) const override {
        Pools pools;
        if (character != "hayek" && character != "lainly") return pools;
        for (const auto& entry : cards) {
            const auto& c = entry.display;
            if (c.pool == character) pools.exclusive.push_back(c.id);
            if (c.pool != "common") continue;
            if (character == "lainly" ? c.id == "strike" || c.id == "defend" : c.id == "lainly_defend")
                continue;
            pools.common.push_back(c.id);
        }
        return pools;
    }
    std::optional<Encounter> encounter(const BattleInput& in) const override {
        // Empty patterns delegate intent cycles, HP rolls and co-op scaling to A.
        const CoreEncounterEnemy slime{u8"史莱姆", 0, {}, Enemy::Slime};
        const CoreEncounterEnemy mage{u8"骷髅法师", 24, {}, Enemy::SkeletonMage};
        const CoreEncounterEnemy beast{u8"岩甲兽", 40, {}, Enemy::RockBeast};
        if (in.kind == NodeKind::Boss) return Encounter{{u8"守门者", 120, {}, Enemy::Gatekeeper}};
        if (in.kind == NodeKind::Elite) return Encounter{beast, slime};
        if (in.kind != NodeKind::Fight) return std::nullopt;
        // MapGenerator assigns five nodes per row. A standalone room uses node 0.
        const bool first = (std::mt19937(in.seed)() & 1u) == 0;
        if (in.nodeId <= 10) return first ? Encounter{slime, slime} : Encounter{mage};
        return first ? Encounter{mage, slime} : Encounter{beast};
    }
    std::optional<std::string> relicName(const std::string& id) const override {
        if (id == "veteran_gloves") return u8"老练手套";
        if (id == "star_poker") return u8"星空扑克牌";
        if (id == "iron_wall" || id == "relic_iron_wall") return u8"铁壁";
        if (id == "poison_coating" || id == "relic_poison") return u8"淬毒";
        if (id == "embers" || id == "relic_ember") return u8"余烬";
        return std::nullopt;
    }
};
} // namespace

std::shared_ptr<const BattleContentSource> makeDefaultContentSource() {
    static const auto source = std::make_shared<const DefaultContentSource>();
    return source;
}

std::shared_ptr<GameData> makeBattleGameData() {
    return std::make_shared<BattleGameData>(makeDefaultContentSource());
}
} // namespace sts
