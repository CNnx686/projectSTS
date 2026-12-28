#include "RunState.h"
#include <algorithm>
#include <atomic>
#include <set>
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
RunState::~RunState() {
    if (battle_)
        data_.abandonBattle(battle_->battleId);
}

Result RunState::startRun(const std::string& characterId, std::uint32_t seed) {
    const auto characters = data_.characters();
    const auto it = std::find_if(characters.begin(), characters.end(),
                                 [&](const Character& candidate) { return candidate.id == characterId; });
    if (it == characters.end() || it->maxHp <= 0 || it->deck.empty())
        return {Error::BadCharacter, u8"角色或初始牌组无效"};

    if (battle_)
        data_.abandonBattle(battle_->battleId);
    character_ = *it;
    relics_ = it->relics;
    deck_ = it->deck;
    hp_ = it->maxHp;
    stock_ = potions::initial;
    vigorUsed_ = 0;
    seed_ = seed;
    map_ = MapGenerator::generate(seed);
    chest_.reset();
    nodeAction_ = 0;
    current_ = 0;
    visited_ = {0};
    battle_.reset();
    offer_.reset();
    appearances_.clear();
    phase_ = Phase::MapSelect;
    return {Error::Ok, {}};
}

std::vector<int> RunState::reachableNodes() const {
    if (phase_ != Phase::MapSelect)
        return {};
    return map_[current_].next;
}

Result RunState::enterNode(int id) {
    if (phase_ != Phase::MapSelect)
        return {Error::WrongPhase, u8"当前不能选路"};
    const auto& next = map_[current_].next;
    if (std::find(next.begin(), next.end(), id) == next.end())
        return {Error::Unreachable, u8"只能前往连线指向的下一节点"};

    const NodeKind kind = map_[id].kind;
    if (kind == NodeKind::Rest || kind == NodeKind::Chest) {
        nodeAction_ = nextActionId();
        phase_ = kind == NodeKind::Rest ? Phase::Rest : Phase::Chest;
        if (kind == NodeKind::Chest) {
            std::vector<std::string> pool;
            for (const char* relic : {"iron_wall", "poison_coating", "embers"}) {
                const auto canonical = data_.canonicalRelicId(relic);
                if (canonical && std::find(relics_.begin(), relics_.end(), *canonical) == relics_.end())
                    pool.push_back(*canonical);
            }
            chest_ = ChestOffer{nodeAction_, std::nullopt};
            if (!pool.empty()) {
                std::seed_seq source{seed_, static_cast<std::uint32_t>(id), 1u};
                std::mt19937 rng(source);
                std::uniform_int_distribution<std::size_t> pick(0, pool.size() - 1);
                chest_->relic = pool[pick(rng)];
            }
        }
        current_ = id;
        visited_.push_back(id);
        return {};
    }

    // Same run seed and node reproduce the encounter independently of reward draws.
    std::seed_seq source{seed_, static_cast<std::uint32_t>(id)};
    std::uint32_t battleSeed;
    source.generate(&battleSeed, &battleSeed + 1);
    battle_ = BattleInput{nextActionId(), id, kind, *character_, hp_, deck_, relics_, battleSeed, vigorUsed_};
    data_.registerBattleId(battle_->battleId);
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
        // Derive a node-local stream so a checkpoint resumes the same reward sequence.
        std::seed_seq source{seed_, static_cast<std::uint32_t>(current_), 2u};
        std::mt19937 rng(source);
        auto cards = drawReward(data_.rewardPools(character_->id), appearances_, rng);
        for (const auto& id : cards)
            ++appearances_[id];
        offer_ = Offer{nextActionId(), std::move(cards)};
        phase_ = Phase::Reward;
    }
    hp_ = result.hp;
    battle_.reset();
    return {Error::Ok, {}};
}

Result RunState::chooseReward(OfferId id, const CardId& card) {
    if (!offer_ || offer_->id != id)
        return {Error::Stale, u8"该奖励已结束"};
    const auto& cards = offer_->cards;
    if (std::find(cards.begin(), cards.end(), card) == cards.end())
        return {Error::NotOffered, u8"请选择本次展示的卡牌"};
    deck_.push_back(card);
    return skipReward(id);
}

Result RunState::skipReward(OfferId id) {
    if (!offer_ || offer_->id != id)
        return {Error::Stale, u8"该奖励已结束"};
    offer_.reset();
    phase_ = Phase::MapSelect;
    return {Error::Ok, {}};
}
void RunState::finishNode() {
    phase_ = Phase::MapSelect;
    nodeAction_ = 0;
    chest_.reset();
}

Result RunState::restHeal(std::uint64_t id) {
    if (phase_ != Phase::Rest || id != nodeAction_)
        return {Error::Stale, u8"休息操作已过期"};
    const int maxHp = character_->maxHp;
    hp_ += std::min(maxHp - hp_, static_cast<int>(3LL * maxHp / 10));
    finishNode();
    return {};
}

Result RunState::removeCardAt(std::uint64_t id, std::size_t position) {
    if (phase_ != Phase::Rest || id != nodeAction_)
        return {Error::Stale, u8"休息操作已过期"};
    if (position >= deck_.size())
        return {Error::BadCard, u8"请选择牌组中的一张牌"};
    if (deck_.size() <= 5)
        return {Error::BadCard, u8"牌组太薄"};
    deck_.erase(deck_.begin() + static_cast<std::ptrdiff_t>(position));
    finishNode();
    return {};
}

Result RunState::takeRelic(std::uint64_t id, const std::string& relic) {
    if (!chest_ || id != chest_->id)
        return {Error::Stale, u8"宝箱操作已过期"};
    const auto canonical = data_.canonicalRelicId(relic);
    std::optional<std::string> offered;
    if (chest_->relic)
        offered = data_.canonicalRelicId(*chest_->relic);
    if (!canonical || !offered || *canonical != *offered)
        return {Error::NotOffered, u8"请选择当前宝箱中的遗物"};
    if (std::find(relics_.begin(), relics_.end(), *canonical) != relics_.end())
        return {Error::BadResult, u8"不能重复获得同一遗物"};
    relics_.push_back(*canonical);
    finishNode();
    return {};
}

Result RunState::drink(int kind) {
    if (phase_ != Phase::MapSelect || !character_)
        return {Error::WrongPhase, u8"请回到地图后再使用药剂"};
    if (!potions::drink(stock_, kind, hp_, character_->maxHp))
        return {Error::NotOffered, u8"药剂不足或生命已满"};
    if (kind == potions::vigor)
        ++vigorUsed_;
    return {};
}

Result RunState::refill(std::uint64_t chestId, int kind) {
    if (phase_ != Phase::Chest || !chest_ || chest_->id != chestId)
        return {Error::Stale, u8"宝箱操作已过期"};
    if (!potions::refill(stock_, kind))
        return {Error::NotOffered, u8"无法补充，每种限两瓶"};
    finishNode();
    return {};
}

Result RunState::skipChest(std::uint64_t id) {
    if (!chest_ || id != chest_->id)
        return {Error::Stale, u8"宝箱操作已过期"};
    finishNode();
    return {};
}

std::optional<RunSnapshot> RunState::checkpoint() const {
    if (phase_ != Phase::MapSelect || current_ == 0)
        return std::nullopt;
    RunSnapshot saved;
    saved.character = character_->id;
    saved.hp = hp_;
    saved.maxHp = character_->maxHp;
    saved.stock = stock_;
    saved.vigorUsed = vigorUsed_;
    saved.deck = deck_;
    saved.relics = relics_;
    saved.mapSeed = seed_;
    saved.currentNode = current_;
    saved.visitedNodes = visited_;
    saved.rewardAppearCount = appearances_;
    return saved;
}

SaveStatus RunState::restore(const RunSnapshot& saved) {
    if (saved.version != 1)
        return SaveStatus::Incompatible;
    if (!validCheckpoint(saved))
        return SaveStatus::Corrupt;
    const auto characters = data_.characters();
    if (characters.empty())
        return SaveStatus::Corrupt;
    const auto chosen = std::find_if(characters.begin(), characters.end(),
                                     [&](const Character& c) { return c.id == saved.character; });
    // §9.2: old saves may reference a retired hero or cards.
    Character character = chosen == characters.end() ? characters.front() : *chosen;
    // Match beginBattle even for zero doses. Legacy v1 slots may omit the base maximum.
    const int maximum = saved.maxHp.value_or(character.maxHp);
    const auto expected = static_cast<long long>(character.maxHp) + saved.vigorUsed * potions::growth;
    if (maximum != expected || maximum > 1000000 || (saved.vigorUsed && chosen == characters.end()))
        return SaveStatus::Corrupt;
    // The initial vigor bottle can leave the bag only by being used.
    if (!saved.vigorUsed && saved.stock[potions::vigor] == 0)
        return SaveStatus::Corrupt;
    character.maxHp = maximum;
    const int hp = saved.hp.value_or(character.maxHp);
    if (character.maxHp <= 0 || hp <= 0)
        return SaveStatus::Corrupt;

    std::vector<CardId> deck;
    for (const auto& id : saved.deck ? *saved.deck : character.deck) {
        const auto card = data_.card(id);
        if (!card && saved.deck)
            continue;
        if (!card || (card->pool != "common" && card->pool != character.id))
            return SaveStatus::Incompatible;
        deck.push_back(id);
    }
    if (saved.deck && deck.size() < 5)
        return SaveStatus::Corrupt;

    auto relics = saved.relics.value_or(character.relics);
    std::set<std::string> canonicalRelics;
    for (auto& id : relics) {
        const auto canonical = data_.canonicalRelicId(id);
        if (!canonical || !canonicalRelics.insert(*canonical).second)
            return SaveStatus::Incompatible;
        id = *canonical;
    }

    Counts counts;
    for (const auto& entry : saved.rewardAppearCount) {
        const auto card = data_.card(entry.first);
        if (!card || (card->pool != "common" && card->pool != character.id))
            return SaveStatus::Incompatible;
        counts.insert(entry);
    }

    // Apply only after the entire snapshot has passed catalog validation.
    // This keeps the current live run untouched when a save is incompatible.
    if (battle_)
        data_.abandonBattle(battle_->battleId);
    battle_.reset();
    offer_.reset();
    stock_ = saved.stock;
    vigorUsed_ = saved.vigorUsed;
    seed_ = saved.mapSeed;
    current_ = saved.currentNode;
    map_ = MapGenerator::generate(seed_);
    visited_ = saved.visitedNodes;
    relics_ = std::move(relics);
    character_ = std::move(character);
    hp_ = std::min(character_->maxHp, hp);
    deck_ = std::move(deck);
    appearances_ = std::move(counts);
    finishNode();
    return SaveStatus::Ok;
}
} // namespace sts
