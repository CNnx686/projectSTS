#include "RunState.h"
#include <algorithm>
#include <atomic>
#include <utility>

namespace sts {
namespace {
// Scene lifetimes differ from adapter lifetimes. IDs survive a new RunState.
std::uint64_t nextActionId() {
    static std::atomic<std::uint64_t> next{1};
    return next.fetch_add(1, std::memory_order_relaxed);
}
} // namespace

RunState::RunState(GameData& data) : data_(data) {}

Result RunState::startRun(const std::string& characterId, std::uint32_t seed) {
    const auto characters = data_.characters();
    const auto it = std::find_if(characters.begin(), characters.end(),
        [&](const Character& candidate) { return candidate.id == characterId; });
    if (it == characters.end() || it->maxHp <= 0 || it->deck.empty())
        return {Error::BadCharacter, u8"角色或初始牌组无效"};

    character_ = *it;
    deck_ = it->deck;
    hp_ = it->maxHp;
    seed_ = seed;
    map_ = MapGenerator::generate(seed);
    rewardRng_.seed(seed);
    current_ = 0;
    visited_ = {0};
    battle_.reset();
    offer_.reset();
    appearances_.clear();
    phase_ = Phase::MapSelect;
    return {Error::Ok, {}};
}

std::vector<int> RunState::reachableNodes() const {
    if (phase_ != Phase::MapSelect) return {};
    return map_[current_].next;
}

Result RunState::enterNode(int id) {
    if (phase_ != Phase::MapSelect) return {Error::WrongPhase, u8"当前不能选路"};
    const auto& next = map_[current_].next;
    if (std::find(next.begin(), next.end(), id) == next.end())
        return {Error::Unreachable, u8"只能前往连线指向的下一节点"};

    const NodeKind kind = map_[id].kind;
    if (kind == NodeKind::Rest) return {Error::WrongPhase, u8"篝火将在后续版本开放"};
    if (kind == NodeKind::Chest) return {Error::WrongPhase, u8"宝箱将在后续版本开放"};

    // Same run seed and node reproduce the encounter independently of reward draws.
    std::seed_seq source{seed_, static_cast<std::uint32_t>(id)};
    std::uint32_t battleSeed;
    source.generate(&battleSeed, &battleSeed + 1);
    battle_ = BattleInput{nextActionId(), id, kind, *character_, hp_,
                          deck_, character_->relics, battleSeed};
    phase_ = Phase::Battle;
    current_ = id;
    visited_.push_back(id);
    return {Error::Ok, {}};
}

Result RunState::finishBattle(BattleResult result) {
    if (!battle_ || result.battleId != battle_->battleId)
        return {Error::Stale, u8"战斗结果已过期"};
    if (result.hp < 0 || result.hp > character_->maxHp || result.won != (result.hp > 0))
        return {Error::BadResult, u8"战斗结果与剩余生命不符"};

    if (!result.won) {
        phase_ = Phase::Lost;
    } else if (battle_->kind == NodeKind::Boss) {
        phase_ = Phase::Won;
    } else {
        auto cards = drawReward(data_.rewardPools(character_->id), appearances_, rewardRng_);
        for (const auto& id : cards) ++appearances_[id];
        offer_ = Offer{nextActionId(), std::move(cards)};
        phase_ = Phase::Reward;
    }
    hp_ = result.hp;
    battle_.reset();
    return {Error::Ok, {}};
}

Result RunState::chooseReward(OfferId id, const CardId& card) {
    if (!offer_ || offer_->id != id) return {Error::Stale, u8"该奖励已结束"};
    const auto& cards = offer_->cards;
    if (std::find(cards.begin(), cards.end(), card) == cards.end())
        return {Error::NotOffered, u8"请选择本次展示的卡牌"};
    deck_.push_back(card);
    return skipReward(id);
}

Result RunState::skipReward(OfferId id) {
    if (!offer_ || offer_->id != id) return {Error::Stale, u8"该奖励已结束"};
    offer_.reset();
    phase_ = Phase::MapSelect;
    return {Error::Ok, {}};
}
} // namespace sts
