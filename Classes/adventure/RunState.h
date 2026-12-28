#pragma once

#include "MapGenerator.h"
#include "Reward.h"
#include "SaveManager.h"
#include <optional>

namespace sts {

enum class Phase { Idle, MapSelect, Battle, Reward, Chest, Rest, Won, Lost };
struct ChestOffer {
    std::uint64_t id;
    std::optional<std::string> relic;
};

class RunState {
public:
    // The session owns data and must keep it alive across scene changes.
    explicit RunState(GameData& data);
    ~RunState();
    RunState(const RunState&) = delete;
    RunState& operator=(const RunState&) = delete;

    Result startRun(const std::string& characterId, std::uint32_t seed);
    Phase phase() const { return phase_; }
    const Map& map() const { return map_; }
    int currentNode() const { return current_; }
    const std::vector<int>& visitedNodes() const { return visited_; }
    std::vector<int> reachableNodes() const;
    Result enterNode(int id);
    std::optional<BattleInput> battleInput() const { return battle_; }
    Result finishBattle(BattleResult result);
    std::optional<Offer> currentOffer() const { return offer_; }
    Result chooseReward(OfferId id, const CardId& card);
    Result skipReward(OfferId id);
    const std::vector<CardId>& deck() const { return deck_; }
    const Counts& appearances() const { return appearances_; }
    std::optional<Character> character() const { return character_; }
    int hp() const { return hp_; }
    const std::vector<std::string>& relics() const { return relics_; }
    std::optional<RunSnapshot> checkpoint() const;
    SaveStatus restore(const RunSnapshot& saved);
    std::uint64_t nodeActionId() const { return nodeAction_; }
    std::optional<ChestOffer> chestOffer() const { return chest_; }
    Result restHeal(std::uint64_t id);
    Result removeCardAt(std::uint64_t id, std::size_t position);
    Result takeRelic(std::uint64_t id, const std::string& relic);
    Result skipChest(std::uint64_t id);
    const potions::Stock& stock() const { return stock_; }
    Result drink(int kind);
    Result refill(std::uint64_t chestId, int kind);

private:
    GameData& data_;
    Phase phase_ = Phase::Idle;
    Map map_{};
    std::vector<int> visited_;
    int current_ = 0, hp_ = 0;
    std::uint32_t seed_ = 0;
    std::optional<Character> character_;
    std::vector<CardId> deck_;
    std::optional<BattleInput> battle_;
    Counts appearances_;
    std::optional<Offer> offer_;
    std::vector<std::string> relics_;
    std::uint64_t nodeAction_ = 0;
    std::optional<ChestOffer> chest_;
    potions::Stock stock_ = potions::initial;
    int vigorUsed_ = 0;
    void finishNode();
};

} // namespace sts
