// Unit tests R1-R8 (including R6b, R8b, R8c) for RunState, Reward, and MockGameData
// (Issue #7: T-CD-06). Pure C++17; zero Cocos2d-x dependencies.

#include "test_runner.h"

#include "adapters/GameData.h"
#include "adapters/MockGameData.h"
#include "adventure/MapGenerator.h"
#include "adventure/Reward.h"
#include "adventure/RunState.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <vector>

namespace {

bool isBattleKind(sts::NodeKind kind) {
    return kind == sts::NodeKind::Fight || kind == sts::NodeKind::Elite;
}

bool findFourBattlePath(std::uint32_t& outSeed, std::vector<int>& outPath) {
    for (std::uint32_t seed = 1; seed <= 500; ++seed) {
        const sts::Map map = sts::MapGenerator::generate(seed);
        for (int n1 : map[0].next) {
            if (!isBattleKind(map[n1].kind))
                continue;
            for (int n2 : map[n1].next) {
                if (!isBattleKind(map[n2].kind))
                    continue;
                for (int n3 : map[n2].next) {
                    if (!isBattleKind(map[n3].kind))
                        continue;
                    for (int n4 : map[n3].next) {
                        if (!isBattleKind(map[n4].kind))
                            continue;
                        outSeed = seed;
                        outPath = {n1, n2, n3, n4};
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

int countCard(const std::vector<sts::CardId>& deck, const sts::CardId& id) {
    return static_cast<int>(std::count(deck.begin(), deck.end(), id));
}

bool containsCard(const std::vector<sts::CardId>& list, const sts::CardId& id) {
    return std::find(list.begin(), list.end(), id) != list.end();
}

bool allUnique(const std::vector<sts::CardId>& list) {
    std::set<sts::CardId> seen(list.begin(), list.end());
    return seen.size() == list.size();
}

bool intentsEqual(const std::optional<sts::Intent>& a, const std::optional<sts::Intent>& b) {
    if (a.has_value() != b.has_value())
        return false;
    if (!a)
        return true;
    return a->kind == b->kind && a->damage == b->damage && a->hits == b->hits && a->block == b->block &&
           a->stacks == b->stacks && a->status == b->status;
}

bool unitsEqual(const sts::Unit& a, const sts::Unit& b) {
    return a.id == b.id && a.hp == b.hp && a.maxHp == b.maxHp && a.block == b.block &&
           a.persistentBlock == b.persistentBlock && a.name == b.name && a.statuses == b.statuses &&
           intentsEqual(a.intent, b.intent);
}

bool outcomesEqual(const std::optional<sts::BattleResult>& a, const std::optional<sts::BattleResult>& b) {
    if (a.has_value() != b.has_value())
        return false;
    if (!a)
        return true;
    return a->battleId == b->battleId && a->won == b->won && a->hp == b->hp;
}

bool viewsEqual(const sts::BattleView& a, const sts::BattleView& b) {
    if (a.battleId != b.battleId || a.revision != b.revision || a.turn != b.turn || a.energy != b.energy ||
        a.playerTurn != b.playerTurn || a.drawCount != b.drawCount || a.discardCount != b.discardCount ||
        a.exhaustCount != b.exhaustCount) {
        return false;
    }
    if (!unitsEqual(a.player, b.player))
        return false;
    if (a.hand.size() != b.hand.size())
        return false;
    for (std::size_t i = 0; i < a.hand.size(); ++i) {
        if (a.hand[i].instance != b.hand[i].instance || a.hand[i].card != b.hand[i].card) {
            return false;
        }
    }
    if (a.enemies.size() != b.enemies.size())
        return false;
    for (std::size_t i = 0; i < a.enemies.size(); ++i) {
        if (!unitsEqual(a.enemies[i], b.enemies[i]))
            return false;
    }
    return true;
}

// Decorator around MockGameData to inject deterministic constrained reward pools
// for end-to-end RunState tests (R6 and R6b).
class CustomPoolsGameData final : public sts::GameData {
public:
    CustomPoolsGameData(std::unique_ptr<sts::MockGameData> inner, sts::Pools overridePools)
        : inner_(std::move(inner)), overridePools_(std::move(overridePools)) {}

    std::vector<sts::Character> characters() const override { return inner_->characters(); }
    std::optional<sts::Card> card(const sts::CardId& id) const override { return inner_->card(id); }
    sts::Pools rewardPools(const std::string&) const override { return overridePools_; }

    sts::Result beginBattle(const sts::BattleInput& input) override { return inner_->beginBattle(input); }
    sts::BattleView battleView() const override { return inner_->battleView(); }
    sts::Result playCard(std::uint64_t battleId, std::uint64_t revision, std::uint64_t instance,
                         std::optional<int> targetId) override {
        return inner_->playCard(battleId, revision, instance, targetId);
    }
    sts::Result endTurn(std::uint64_t battleId, std::uint64_t revision) override {
        return inner_->endTurn(battleId, revision);
    }
    std::optional<sts::BattleResult> outcome() const override { return inner_->outcome(); }

    sts::MockGameData& mock() { return *inner_; }

private:
    std::unique_ptr<sts::MockGameData> inner_;
    sts::Pools overridePools_;
};

void testR1_DualCharacterInitialization() {
    auto mock = sts::makeMock();
    sts::RunState run(*mock);

    // Hayek: 80 HP, 10 starter cards, veteran_gloves
    CHECK_EQ(run.startRun("hayek", 2026u).code, sts::Error::Ok);
    CHECK_EQ(run.phase(), sts::Phase::MapSelect);
    CHECK_EQ(run.hp(), 80);
    CHECK_TRUE(run.character().has_value());
    if (run.character()) {
        CHECK_EQ(run.character()->id, "hayek");
        CHECK_EQ(run.character()->maxHp, 80);
        CHECK_EQ(run.character()->energy, 3);
        CHECK_TRUE(run.character()->relics == std::vector<std::string>({"veteran_gloves"}));
    }
    CHECK_EQ(run.deck().size(), 10);
    CHECK_EQ(countCard(run.deck(), "strike"), 4);
    CHECK_EQ(countCard(run.deck(), "defend"), 3);
    CHECK_EQ(countCard(run.deck(), "battle_spirit"), 1);
    CHECK_EQ(countCard(run.deck(), "break_guard"), 1);
    CHECK_EQ(countCard(run.deck(), "heavy_slash"), 1);
    CHECK_TRUE(run.appearances().empty());

    // Lainly: 65 HP, 9 starter cards (including 3x 0-cost light_strike), star_poker
    CHECK_EQ(run.startRun("lainly", 2026u).code, sts::Error::Ok);
    CHECK_EQ(run.phase(), sts::Phase::MapSelect);
    CHECK_EQ(run.hp(), 65);
    CHECK_TRUE(run.character().has_value());
    if (run.character()) {
        CHECK_EQ(run.character()->id, "lainly");
        CHECK_EQ(run.character()->maxHp, 65);
        CHECK_EQ(run.character()->energy, 3);
        CHECK_TRUE(run.character()->relics == std::vector<std::string>({"star_poker"}));
    }
    CHECK_EQ(run.deck().size(), 9);
    CHECK_EQ(countCard(run.deck(), "light_strike"), 3);
    CHECK_EQ(countCard(run.deck(), "defend"), 3);
    CHECK_EQ(countCard(run.deck(), "spark"), 3);
    const auto lightStrike = mock->card("light_strike");
    CHECK_TRUE(lightStrike.has_value());
    if (lightStrike) {
        CHECK_EQ(lightStrike->cost, 0);
    }

    // Invalid character rejected
    const sts::Result bad = run.startRun("no_such_hero", 2026u);
    CHECK_EQ(bad.code, sts::Error::BadCharacter);
    CHECK_FALSE(bad.message.empty());
}

void testR2_RewardCompositionAndLainlyStrikeToggle() {
    auto defaultMock = sts::makeMock();
    auto includeStrikeMock = sts::makeMock(false);

    const sts::Pools hayekPools = defaultMock->rewardPools("hayek");
    const sts::Pools lainlyDefaultPools = defaultMock->rewardPools("lainly");
    const sts::Pools lainlyIncludePools = includeStrikeMock->rewardPools("lainly");

    CHECK_EQ(hayekPools.common.size(), 13);
    CHECK_EQ(hayekPools.exclusive.size(), 3);
    CHECK_TRUE(containsCard(hayekPools.common, "strike"));

    // Lainly default excludes "strike" (12 common + 4 exclusive)
    CHECK_EQ(lainlyDefaultPools.common.size(), 12);
    CHECK_EQ(lainlyDefaultPools.exclusive.size(), 4);
    CHECK_FALSE(containsCard(lainlyDefaultPools.common, "strike"));

    // Configurable toggle allows including "strike" for Lainly (13 common + 4 exclusive)
    CHECK_EQ(lainlyIncludePools.common.size(), 13);
    CHECK_EQ(lainlyIncludePools.exclusive.size(), 4);
    CHECK_TRUE(containsCard(lainlyIncludePools.common, "strike"));

    // T40: 1 common + 2 own-exclusive, zero opponent exclusives
    for (std::uint32_t seed = 1; seed <= 30; ++seed) {
        std::mt19937 rngH(seed);
        const auto offerH = sts::drawReward(hayekPools, {}, rngH);
        CHECK_EQ(offerH.size(), 3);
        int commonCnt = 0;
        int exclCnt = 0;
        for (const auto& id : offerH) {
            const auto card = defaultMock->card(id);
            CHECK_TRUE(card.has_value());
            if (!card)
                continue;
            CHECK_NE(card->pool, "lainly");
            if (card->pool == "common")
                ++commonCnt;
            if (card->pool == "hayek")
                ++exclCnt;
        }
        CHECK_EQ(commonCnt, 1);
        CHECK_EQ(exclCnt, 2);

        std::mt19937 rngL(seed);
        const auto offerL = sts::drawReward(lainlyDefaultPools, {}, rngL);
        CHECK_EQ(offerL.size(), 3);
        commonCnt = 0;
        exclCnt = 0;
        for (const auto& id : offerL) {
            const auto card = defaultMock->card(id);
            CHECK_TRUE(card.has_value());
            if (!card)
                continue;
            CHECK_NE(card->pool, "hayek");
            CHECK_NE(card->id, "strike");
            if (card->pool == "common")
                ++commonCnt;
            if (card->pool == "lainly")
                ++exclCnt;
        }
        CHECK_EQ(commonCnt, 1);
        CHECK_EQ(exclCnt, 2);
    }
}

void testR3_OfferDeduplication() {
    auto mock = sts::makeMock();
    for (const char* roleCstr : {"hayek", "lainly"}) {
        const std::string role(roleCstr);
        const sts::Pools pools = mock->rewardPools(role);
        for (std::uint32_t seed = 1; seed <= 100; ++seed) {
            std::mt19937 rng(seed);
            sts::Counts counts;
            for (int round = 0; round < 12; ++round) {
                const auto offer = sts::drawReward(pools, counts, rng);
                CHECK_MSG(allUnique(offer), "Duplicate card in single offer for role=" + role + " seed=" +
                                                std::to_string(seed) + " round=" + std::to_string(round));
                for (const auto& id : offer) {
                    ++counts[id];
                }
            }
        }
    }

    // Defensive check: duplicated entries in Pools must still yield unique cards
    const sts::Pools dupPools{{"strike", "strike", "defend"}, {"execute", "execute"}};
    std::mt19937 rng(99u);
    const auto offer = sts::drawReward(dupPools, {}, rng);
    CHECK_TRUE(allUnique(offer));
    CHECK_EQ(offer.size(), 3);
}

void testR4_AppearanceCapAndIdempotentRead() {
    std::uint32_t seed = 0;
    std::vector<int> path;
    CHECK_TRUE(findFourBattlePath(seed, path));
    if (seed == 0)
        return;

    auto mock = sts::makeMock();
    sts::RunState run(*mock);
    CHECK_EQ(run.startRun("hayek", seed).code, sts::Error::Ok);

    std::map<sts::CardId, unsigned> expectedCounts;
    for (int nodeId : path) {
        CHECK_EQ(run.enterNode(nodeId).code, sts::Error::Ok);
        const auto input = run.battleInput();
        CHECK_TRUE(input.has_value());
        if (!input)
            return;
        CHECK_EQ(mock->beginBattle(*input).code, sts::Error::Ok);
        CHECK_EQ(mock->simulateWin().code, sts::Error::Ok);
        const auto out = mock->outcome();
        CHECK_TRUE(out.has_value());
        if (!out)
            return;
        CHECK_EQ(run.finishBattle(*out).code, sts::Error::Ok);

        // First display increments appearances immediately
        const auto offer1 = run.currentOffer();
        CHECK_TRUE(offer1.has_value());
        if (!offer1)
            return;
        CHECK_TRUE(allUnique(offer1->cards));
        for (const auto& id : offer1->cards) {
            CHECK_MSG(expectedCounts[id] < 2u, "Card appeared more than twice: " + id);
            ++expectedCounts[id];
        }
        for (const auto& kv : expectedCounts) {
            const auto it = run.appearances().find(kv.first);
            CHECK_TRUE(it != run.appearances().end());
            if (it != run.appearances().end()) {
                CHECK_EQ(it->second, kv.second);
            }
        }

        // Re-reading currentOffer() (UI redraw) returns identical offerId/cards and does not increment counts
        const auto offer2 = run.currentOffer();
        CHECK_TRUE(offer2.has_value());
        if (offer2) {
            CHECK_EQ(offer2->id, offer1->id);
            CHECK_TRUE(offer2->cards == offer1->cards);
        }
        for (const auto& kv : expectedCounts) {
            CHECK_EQ(run.appearances().at(kv.first), kv.second);
        }

        // Skip does not roll back counts
        CHECK_EQ(run.skipReward(offer1->id).code, sts::Error::Ok);
        for (const auto& kv : expectedCounts) {
            CHECK_EQ(run.appearances().at(kv.first), kv.second);
        }
    }

    // Extended direct drawReward check: across 15 rounds no card ever exceeds 2 appearances
    const sts::Pools pools = mock->rewardPools("hayek");
    sts::Counts counts;
    std::mt19937 rng(42u);
    for (int round = 0; round < 15; ++round) {
        const auto offer = sts::drawReward(pools, counts, rng);
        for (const auto& id : offer) {
            CHECK_TRUE(counts[id] < 2u);
            ++counts[id];
        }
    }
    for (const auto& kv : counts) {
        CHECK_IN_RANGE(kv.second, 1u, 2u);
    }
}

void testR5_WarriorFourthBattleBackfillsWithCommon() {
    std::uint32_t seed = 0;
    std::vector<int> path;
    CHECK_TRUE(findFourBattlePath(seed, path));
    if (seed == 0)
        return;

    auto mock = sts::makeMock();
    sts::RunState run(*mock);
    CHECK_EQ(run.startRun("hayek", seed).code, sts::Error::Ok);

    const sts::Pools hayekPools = mock->rewardPools("hayek");
    int totalCommonAcross4Rounds = 0;
    int totalExclusiveAcross4Rounds = 0;
    bool backfillObserved = false;

    for (std::size_t round = 0; round < 4; ++round) {
        // Count how many distinct exclusive cards are eligible (< 2) before this round.
        int eligibleExclBefore = 0;
        for (const auto& id : hayekPools.exclusive) {
            const auto it = run.appearances().find(id);
            const unsigned cnt = (it == run.appearances().end()) ? 0u : it->second;
            if (cnt < 2u)
                ++eligibleExclBefore;
        }
        const int expectedExcl = std::min(2, eligibleExclBefore);
        const int expectedCommon = 3 - expectedExcl;

        CHECK_EQ(run.enterNode(path[round]).code, sts::Error::Ok);
        const auto input = run.battleInput();
        CHECK_TRUE(input.has_value());
        if (!input)
            return;
        CHECK_EQ(mock->beginBattle(*input).code, sts::Error::Ok);
        CHECK_EQ(mock->simulateWin().code, sts::Error::Ok);
        CHECK_EQ(run.finishBattle(*mock->outcome()).code, sts::Error::Ok);

        const auto offer = run.currentOffer();
        CHECK_TRUE(offer.has_value());
        if (!offer)
            return;
        CHECK_EQ(offer->cards.size(), 3);
        CHECK_TRUE(allUnique(offer->cards));

        int commonCount = 0;
        int exclusiveCount = 0;
        for (const auto& id : offer->cards) {
            const auto card = mock->card(id);
            CHECK_TRUE(card.has_value());
            if (!card)
                continue;
            if (card->pool == "common")
                ++commonCount;
            if (card->pool == "hayek")
                ++exclusiveCount;
        }

        CHECK_EQ(exclusiveCount, expectedExcl);
        CHECK_EQ(commonCount, expectedCommon);
        if (commonCount > 1)
            backfillObserved = true;
        totalCommonAcross4Rounds += commonCount;
        totalExclusiveAcross4Rounds += exclusiveCount;

        CHECK_EQ(run.skipReward(offer->id).code, sts::Error::Ok);
    }

    // Warrior has 3 exclusives * cap 2 = 6 total exclusive slots across 4 battles (12 slots total).
    // Regardless of whether round 2 repeats round 1 (2+2+1+1) or rotates (2+2+2+0),
    // after 4 battles all 3 exclusives hit cap 2 and common backfilled 6 total slots.
    CHECK_TRUE(backfillObserved);
    CHECK_EQ(totalExclusiveAcross4Rounds, 6);
    CHECK_EQ(totalCommonAcross4Rounds, 6);
    CHECK_EQ(run.appearances().at("battle_spirit"), 2u);
    CHECK_EQ(run.appearances().at("break_guard"), 2u);
    CHECK_EQ(run.appearances().at("execute"), 2u);

    // Explicitly verify both direct backfill cases when exclusive pool is partially/fully exhausted:
    // (a) All 3 exclusives at cap 2 -> 0 exclusive + 3 common
    {
        sts::Counts exhaustedExcl{{"battle_spirit", 2u}, {"break_guard", 2u}, {"execute", 2u}};
        std::mt19937 rng(11u);
        const auto offer = sts::drawReward(hayekPools, exhaustedExcl, rng);
        CHECK_EQ(offer.size(), 3);
        CHECK_TRUE(allUnique(offer));
        for (const auto& id : offer) {
            const auto c = mock->card(id);
            CHECK_TRUE(c.has_value() && c->pool == "common");
        }
    }
    // (b) Only 1 exclusive eligible -> 1 exclusive + 2 common
    {
        sts::Counts oneExclLeft{{"battle_spirit", 2u}, {"break_guard", 2u}, {"execute", 1u}};
        std::mt19937 rng(22u);
        const auto offer = sts::drawReward(hayekPools, oneExclLeft, rng);
        CHECK_EQ(offer.size(), 3);
        CHECK_TRUE(allUnique(offer));
        int commonCnt = 0;
        int exclCnt = 0;
        for (const auto& id : offer) {
            const auto c = mock->card(id);
            CHECK_TRUE(c.has_value());
            if (!c)
                continue;
            if (c->pool == "common")
                ++commonCnt;
            if (c->pool == "hayek")
                ++exclCnt;
        }
        CHECK_EQ(exclCnt, 1);
        CHECK_EQ(commonCnt, 2);
        CHECK_TRUE(containsCard(offer, "execute"));
    }
}

void testR6_ExtremePoolExhaustion() {
    auto baseMock = sts::makeMock();
    const sts::Pools fullPools = baseMock->rewardPools("hayek");

    // Direct drawReward exhaustion: drain until 0 cards remain
    sts::Counts counts;
    std::mt19937 rng(7u);
    std::size_t totalDrawn = 0;
    bool sawShortOffer = false;
    bool sawEmptyOffer = false;
    for (int round = 0; round < 20; ++round) {
        const auto offer = sts::drawReward(fullPools, counts, rng);
        CHECK_TRUE(allUnique(offer));
        if (offer.size() < 3 && !offer.empty())
            sawShortOffer = true;
        if (offer.empty())
            sawEmptyOffer = true;
        for (const auto& id : offer) {
            CHECK_TRUE(counts[id] < 2u);
            ++counts[id];
            ++totalDrawn;
        }
    }
    // 13 common + 3 exclusive = 16 cards * 2 max appearances = 32 total cards drawn
    CHECK_EQ(totalDrawn, 32);
    CHECK_TRUE(sawShortOffer);
    CHECK_TRUE(sawEmptyOffer);

    // End-to-end RunState exhaustion with tiny pool (1 common + 1 exclusive -> empty on round 3)
    std::uint32_t seed = 0;
    std::vector<int> path;
    CHECK_TRUE(findFourBattlePath(seed, path));
    if (seed == 0)
        return;

    CustomPoolsGameData customData(sts::makeMock(), sts::Pools{{"heavy_slash"}, {"execute"}});
    sts::RunState run(customData);
    CHECK_EQ(run.startRun("hayek", seed).code, sts::Error::Ok);

    for (std::size_t round = 0; round < 3; ++round) {
        CHECK_EQ(run.enterNode(path[round]).code, sts::Error::Ok);
        CHECK_EQ(customData.beginBattle(*run.battleInput()).code, sts::Error::Ok);
        CHECK_EQ(customData.mock().simulateWin().code, sts::Error::Ok);
        CHECK_EQ(run.finishBattle(*customData.outcome()).code, sts::Error::Ok);

        const auto offer = run.currentOffer();
        CHECK_TRUE(offer.has_value());
        if (!offer)
            return;
        if (round < 2) {
            CHECK_EQ(offer->cards.size(), 2);
        } else {
            CHECK_TRUE(offer->cards.empty());
        }
        // Even an empty offer can be skipped cleanly back to MapSelect
        CHECK_EQ(run.skipReward(offer->id).code, sts::Error::Ok);
        CHECK_EQ(run.phase(), sts::Phase::MapSelect);
    }
}

void testR6b_SingleGenericAndSingleExclusiveRegression() {
    auto mock = sts::makeMock();
    const sts::Pools fullPools = mock->rewardPools("hayek");
    const sts::CardId cardG = "heavy_slash";
    const sts::CardId cardE = "execute";

    // Part 1: Direct drawReward with all other cards saturated at count 2,
    // leaving ONLY unique generic G and unique exclusive E eligible.
    sts::Counts counts;
    for (const auto& id : fullPools.common) {
        counts[id] = (id == cardG) ? 1u : 2u;
    }
    for (const auto& id : fullPools.exclusive) {
        counts[id] = (id == cardE) ? 1u : 2u;
    }

    for (std::uint32_t seed = 1; seed <= 100; ++seed) {
        std::mt19937 rng(seed);
        const auto offer = sts::drawReward(fullPools, counts, rng);
        CHECK_EQ(offer.size(), 2);
        CHECK_TRUE(allUnique(offer));
        CHECK_TRUE(containsCard(offer, cardG));
        CHECK_TRUE(containsCard(offer, cardE));
        CHECK_EQ(countCard(offer, cardG), 1); // Never duplicate G during backfill!
    }

    // Part 2: End-to-end RunState verification (offer creation, redraw idempotency, skip)
    std::uint32_t seed = 0;
    std::vector<int> path;
    CHECK_TRUE(findFourBattlePath(seed, path));
    if (seed == 0)
        return;

    CustomPoolsGameData customData(sts::makeMock(), sts::Pools{{cardG}, {cardE}});
    sts::RunState run(customData);
    CHECK_EQ(run.startRun("hayek", seed).code, sts::Error::Ok);
    const auto initialDeck = run.deck();

    CHECK_EQ(run.enterNode(path[0]).code, sts::Error::Ok);
    CHECK_EQ(customData.beginBattle(*run.battleInput()).code, sts::Error::Ok);
    CHECK_EQ(customData.mock().simulateWin().code, sts::Error::Ok);
    CHECK_EQ(run.finishBattle(*customData.outcome()).code, sts::Error::Ok);

    const auto offer1 = run.currentOffer();
    CHECK_TRUE(offer1.has_value());
    if (!offer1)
        return;
    CHECK_EQ(offer1->cards.size(), 2);
    CHECK_TRUE(allUnique(offer1->cards));
    CHECK_TRUE(containsCard(offer1->cards, cardG));
    CHECK_TRUE(containsCard(offer1->cards, cardE));
    CHECK_EQ(run.appearances().at(cardG), 1u);
    CHECK_EQ(run.appearances().at(cardE), 1u);

    // Re-reading the same offer multiple times must not increment counts
    for (int i = 0; i < 3; ++i) {
        const auto reread = run.currentOffer();
        CHECK_TRUE(reread.has_value());
        if (reread) {
            CHECK_EQ(reread->id, offer1->id);
            CHECK_TRUE(reread->cards == offer1->cards);
        }
        CHECK_EQ(run.appearances().at(cardG), 1u);
        CHECK_EQ(run.appearances().at(cardE), 1u);
    }

    // Skipping does not modify deck and does not roll back counts
    CHECK_EQ(run.skipReward(offer1->id).code, sts::Error::Ok);
    CHECK_EQ(run.phase(), sts::Phase::MapSelect);
    CHECK_TRUE(run.deck() == initialDeck);
    CHECK_EQ(run.appearances().at(cardG), 1u);
    CHECK_EQ(run.appearances().at(cardE), 1u);
}

void testR7_ChooseSkipAndStaleOfferGuards() {
    std::uint32_t seed = 0;
    std::vector<int> path;
    CHECK_TRUE(findFourBattlePath(seed, path));
    if (seed == 0)
        return;

    auto mock = sts::makeMock();
    sts::RunState run(*mock);
    CHECK_EQ(run.startRun("hayek", seed).code, sts::Error::Ok);
    const std::size_t initialDeckSize = run.deck().size();

    // Battle 1: invalid offerId / unoffered card rejected; valid choose adds 1 card; replay rejected
    CHECK_EQ(run.enterNode(path[0]).code, sts::Error::Ok);
    CHECK_EQ(mock->beginBattle(*run.battleInput()).code, sts::Error::Ok);
    CHECK_EQ(mock->simulateWin().code, sts::Error::Ok);
    CHECK_EQ(run.finishBattle(*mock->outcome()).code, sts::Error::Ok);

    const auto offer1 = run.currentOffer();
    CHECK_TRUE(offer1.has_value());
    if (!offer1 || offer1->cards.empty())
        return;
    const sts::CardId picked = offer1->cards.front();

    // Wrong offerId rejected
    CHECK_EQ(run.chooseReward(offer1->id + 999u, picked).code, sts::Error::Stale);
    CHECK_EQ(run.skipReward(offer1->id + 999u).code, sts::Error::Stale);
    CHECK_EQ(run.phase(), sts::Phase::Reward);
    CHECK_EQ(run.deck().size(), initialDeckSize);

    // Card not in current offer rejected
    CHECK_EQ(run.chooseReward(offer1->id, "non_existent_card").code, sts::Error::NotOffered);
    CHECK_EQ(run.phase(), sts::Phase::Reward);
    CHECK_EQ(run.deck().size(), initialDeckSize);

    // Valid selection adds exactly 1 card
    CHECK_EQ(run.chooseReward(offer1->id, picked).code, sts::Error::Ok);
    CHECK_EQ(run.phase(), sts::Phase::MapSelect);
    CHECK_FALSE(run.currentOffer().has_value());
    CHECK_EQ(run.deck().size(), initialDeckSize + 1);
    CHECK_EQ(run.deck().back(), picked);

    // Replaying same offerId for choose or skip must fail without altering deck
    CHECK_EQ(run.chooseReward(offer1->id, picked).code, sts::Error::Stale);
    CHECK_EQ(run.skipReward(offer1->id).code, sts::Error::Stale);
    CHECK_EQ(run.deck().size(), initialDeckSize + 1);

    // Battle 2: skip leaves deck unchanged; replay fails
    CHECK_EQ(run.enterNode(path[1]).code, sts::Error::Ok);
    CHECK_EQ(mock->beginBattle(*run.battleInput()).code, sts::Error::Ok);
    CHECK_EQ(mock->simulateWin().code, sts::Error::Ok);
    CHECK_EQ(run.finishBattle(*mock->outcome()).code, sts::Error::Ok);

    const auto offer2 = run.currentOffer();
    CHECK_TRUE(offer2.has_value());
    if (!offer2)
        return;
    CHECK_NE(offer2->id, offer1->id);
    const auto deckBeforeSkip = run.deck();
    CHECK_EQ(run.skipReward(offer2->id).code, sts::Error::Ok);
    CHECK_EQ(run.phase(), sts::Phase::MapSelect);
    CHECK_TRUE(run.deck() == deckBeforeSkip);
    CHECK_EQ(run.skipReward(offer2->id).code, sts::Error::Stale);
    CHECK_EQ(run.chooseReward(offer2->id, offer2->cards.front()).code, sts::Error::Stale);
}

void testR8_MockGameDataContractCoverage() {
    auto mock = sts::makeMock();

    // 2 characters
    const auto chars = mock->characters();
    CHECK_EQ(chars.size(), 2);

    // 20 cards queryable with accurate types/pools/costs
    const std::array<std::string, 20> allCardIds = {
        "strike",      "heavy_slash",  "double_hit",      "armor_break",   "poison_blade",
        "defend",      "iron_wall",    "insight",         "weaken",        "corrode",
        "metallicize", "blood_rage",   "thousand_blades", "battle_spirit", "break_guard",
        "execute",     "light_strike", "spark",           "chain_boost",   "all_in"};
    int attackCount = 0;
    int skillCount = 0;
    int powerCount = 0;
    for (const auto& id : allCardIds) {
        const auto c = mock->card(id);
        CHECK_MSG(c.has_value(), "Missing card in MockGameData: " + id);
        if (!c)
            continue;
        CHECK_FALSE(c->name.empty());
        CHECK_FALSE(c->text.empty());
        if (c->type == sts::Type::Attack)
            ++attackCount;
        if (c->type == sts::Type::Skill)
            ++skillCount;
        if (c->type == sts::Type::Power)
            ++powerCount;
    }
    CHECK_EQ(attackCount, 8);
    CHECK_EQ(skillCount, 8);
    CHECK_EQ(powerCount, 4);
    CHECK_FALSE(mock->card("unknown_card_id").has_value());

    // Start battle via RunState with presentationHand enabled
    sts::RunState run(*mock);
    CHECK_EQ(run.startRun("hayek", 123u).code, sts::Error::Ok);
    int fightNode = -1;
    for (int id : run.reachableNodes()) {
        if (run.map()[id].kind == sts::NodeKind::Fight) {
            fightNode = id;
            break;
        }
    }
    CHECK_NE(fightNode, -1);
    CHECK_EQ(run.enterNode(fightNode).code, sts::Error::Ok);

    sts::MockCase c0;
    c0.energy = 0;
    c0.presentationHand = true;
    mock->setCase(c0);
    CHECK_EQ(mock->beginBattle(*run.battleInput()).code, sts::Error::Ok);

    const sts::BattleView v0 = mock->battleView();
    CHECK_EQ(v0.energy, 0);
    CHECK_EQ(v0.enemies.size(), 1);
    const int enemyId = v0.enemies.front().id;

    // Locate 0-cost battle_spirit, 2x 1-cost strike, 1-cost Power metallicize, 2-cost heavy_slash
    std::vector<std::uint64_t> strikeInstances;
    std::uint64_t battleSpiritInst = 0;
    std::uint64_t metallicizeInst = 0;
    std::uint64_t heavySlashInst = 0;
    for (const auto& h : v0.hand) {
        if (h.card == "strike")
            strikeInstances.push_back(h.instance);
        if (h.card == "battle_spirit")
            battleSpiritInst = h.instance;
        if (h.card == "metallicize")
            metallicizeInst = h.instance;
        if (h.card == "heavy_slash")
            heavySlashInst = h.instance;
    }
    CHECK_EQ(strikeInstances.size(), 2);
    CHECK_NE(battleSpiritInst, 0u);
    CHECK_NE(metallicizeInst, 0u);
    CHECK_NE(heavySlashInst, 0u);
    if (strikeInstances.size() == 2) {
        CHECK_NE(strikeInstances[0], strikeInstances[1]); // Distinct instance IDs for duplicate names
    }

    // Energy = 0: >=1 cost rejected with reason and unchanged state
    {
        const sts::Result r1 = mock->playCard(v0.battleId, v0.revision, strikeInstances[0], enemyId);
        CHECK_EQ(r1.code, sts::Error::LowEnergy);
        CHECK_FALSE(r1.message.empty());
        CHECK_TRUE(viewsEqual(mock->battleView(), v0));

        const sts::Result r2 = mock->playCard(v0.battleId, v0.revision, heavySlashInst, enemyId);
        CHECK_EQ(r2.code, sts::Error::LowEnergy);
        CHECK_FALSE(r2.message.empty());
        CHECK_TRUE(viewsEqual(mock->battleView(), v0));
    }

    // Energy = 0: 0-cost card succeeds
    {
        const sts::Result r0 = mock->playCard(v0.battleId, v0.revision, battleSpiritInst, v0.player.id);
        CHECK_EQ(r0.code, sts::Error::Ok);
        const sts::BattleView after0 = mock->battleView();
        CHECK_EQ(after0.energy, 0);
        CHECK_EQ(after0.hand.size(), v0.hand.size() - 1);
        CHECK_EQ(after0.discardCount, v0.discardCount + 1);
        CHECK_EQ(after0.revision, v0.revision + 1);
    }

    // Energy = 1: 2-cost rejected; 1-cost Power (metallicize) succeeds and goes to exhaust pile
    sts::MockCase c1 = c0;
    c1.energy = 1;
    mock->setCase(c1);
    {
        const sts::BattleView v1 = mock->battleView();
        const sts::Result lowE = mock->playCard(v1.battleId, v1.revision, heavySlashInst, enemyId);
        CHECK_EQ(lowE.code, sts::Error::LowEnergy);
        CHECK_FALSE(lowE.message.empty());
        CHECK_TRUE(viewsEqual(mock->battleView(), v1));

        const auto powerCard = mock->card("metallicize");
        CHECK_TRUE(powerCard.has_value() && powerCard->type == sts::Type::Power);
        const sts::Result pRes = mock->playCard(v1.battleId, v1.revision, metallicizeInst, v1.player.id);
        CHECK_EQ(pRes.code, sts::Error::Ok);
        const sts::BattleView afterPower = mock->battleView();
        CHECK_EQ(afterPower.energy, 0);
        CHECK_EQ(afterPower.exhaustCount, v1.exhaustCount + 1);
        CHECK_EQ(afterPower.discardCount, v1.discardCount);
    }

    // Duplicate-name cards: playing strikeInstances[0] removes only that instance, leaving strikeInstances[1]
    sts::MockCase c2 = c0;
    c2.energy = 2;
    mock->setCase(c2);
    {
        const sts::BattleView v2 = mock->battleView();
        const sts::Result playFirst = mock->playCard(v2.battleId, v2.revision, strikeInstances[0], enemyId);
        CHECK_EQ(playFirst.code, sts::Error::Ok);
        const sts::BattleView afterFirst = mock->battleView();
        bool foundFirst = false;
        bool foundSecond = false;
        for (const auto& h : afterFirst.hand) {
            if (h.instance == strikeInstances[0])
                foundFirst = true;
            if (h.instance == strikeInstances[1])
                foundSecond = true;
        }
        CHECK_FALSE(foundFirst);
        CHECK_TRUE(foundSecond);
    }

    // Dead target & non-player turn rejections
    {
        sts::MockCase deadCase = c2;
        deadCase.deadTarget = true;
        mock->setCase(deadCase);
        const sts::BattleView vd = mock->battleView();
        const sts::Result badT = mock->playCard(vd.battleId, vd.revision, strikeInstances[1], enemyId);
        CHECK_EQ(badT.code, sts::Error::BadTarget);
        CHECK_FALSE(badT.message.empty());
        CHECK_TRUE(viewsEqual(mock->battleView(), vd));

        sts::MockCase enemyTurnCase = c2;
        enemyTurnCase.playerTurn = false;
        mock->setCase(enemyTurnCase);
        const sts::BattleView ve = mock->battleView();
        const sts::Result wrongActor = mock->playCard(ve.battleId, ve.revision, strikeInstances[1], enemyId);
        CHECK_EQ(wrongActor.code, sts::Error::WrongActor);
        CHECK_FALSE(wrongActor.message.empty());
        CHECK_TRUE(viewsEqual(mock->battleView(), ve));
    }

    // Dual-shield 4 combinations: (0,0), (6,0), (0,8), (6,8)
    const std::array<std::pair<int, int>, 4> shieldCombos = {{{0, 0}, {6, 0}, {0, 8}, {6, 8}}};
    for (const auto& combo : shieldCombos) {
        sts::MockCase sc = c2;
        sc.block = combo.first;
        sc.persistentBlock = combo.second;
        mock->setCase(sc);
        const sts::BattleView vs = mock->battleView();
        CHECK_EQ(vs.player.block, combo.first);
        CHECK_EQ(vs.player.persistentBlock, combo.second);
    }

    // Polymorphic enemy intents with direct numeric fields (including 3x2 Attack)
    const std::array<sts::Intent, 7> intents = {{{sts::IntentKind::Attack, 3, 2, 0, 0, {}},
                                                 {sts::IntentKind::Defend, 0, 0, 11, 0, {}},
                                                 {sts::IntentKind::Buff, 0, 0, 0, 2, "strength"},
                                                 {sts::IntentKind::Debuff, 0, 0, 0, 2, "weak"},
                                                 {sts::IntentKind::Burrow, 0, 0, 8, 0, {}},
                                                 {sts::IntentKind::Stunned, 0, 0, 0, 0, {}},
                                                 {sts::IntentKind::Unknown, 0, 0, 0, 0, {}}}};
    for (const auto& intent : intents) {
        sts::MockCase ic = c2;
        ic.intent = intent;
        mock->setCase(ic);
        const sts::BattleView vi = mock->battleView();
        CHECK_TRUE(vi.enemies[0].intent.has_value());
        if (vi.enemies[0].intent) {
            const auto& got = *vi.enemies[0].intent;
            CHECK_EQ(got.kind, intent.kind);
            CHECK_EQ(got.damage, intent.damage);
            CHECK_EQ(got.hits, intent.hits);
            CHECK_EQ(got.block, intent.block);
            CHECK_EQ(got.stacks, intent.stacks);
            CHECK_EQ(got.status, intent.status);
        }
    }

    // simulateWin feeds cleanly into RunState::finishBattle -> Phase::Reward
    CHECK_EQ(mock->simulateWin().code, sts::Error::Ok);
    const auto out = mock->outcome();
    CHECK_TRUE(out.has_value());
    if (out) {
        CHECK_TRUE(out->won);
        CHECK_EQ(run.finishBattle(*out).code, sts::Error::Ok);
        CHECK_EQ(run.phase(), sts::Phase::Reward);
    }
}

void testR8b_CrossBattleAndOldRevisionStale() {
    auto mock = sts::makeMock();
    const auto chars = mock->characters();
    CHECK_FALSE(chars.empty());
    if (chars.empty())
        return;
    const sts::Character hayek = chars.front();

    // Start Battle A
    sts::BattleInput inputA{1001u,       1,          sts::NodeKind::Fight, hayek,
                            hayek.maxHp, hayek.deck, hayek.relics,         42u};
    CHECK_EQ(mock->beginBattle(inputA).code, sts::Error::Ok);
    const sts::BattleView viewA = mock->battleView();
    CHECK_EQ(viewA.battleId, 1001u);
    CHECK_EQ(viewA.revision, 1u);

    // Finish Battle A and enter Battle B (also at revision 1)
    CHECK_EQ(mock->simulateWin().code, sts::Error::Ok);
    sts::BattleInput inputB{1002u,           6,          sts::NodeKind::Fight, hayek,
                            hayek.maxHp - 5, hayek.deck, hayek.relics,         99u};
    CHECK_EQ(mock->beginBattle(inputB).code, sts::Error::Ok);
    const sts::BattleView viewB = mock->battleView();
    const auto outcomeB = mock->outcome();
    CHECK_EQ(viewB.battleId, 1002u);
    CHECK_EQ(viewB.revision, viewA.revision); // Same revision across different battles
    CHECK_FALSE(viewB.hand.empty());
    CHECK_FALSE(viewB.enemies.empty());
    CHECK_FALSE(outcomeB.has_value());

    // Replay stale Battle A playCard with matching revision -> must return Stale and not mutate Battle B
    {
        const sts::Result stalePlay = mock->playCard(viewA.battleId, viewA.revision,
                                                     viewB.hand.front().instance, viewB.enemies.front().id);
        CHECK_EQ(stalePlay.code, sts::Error::Stale);
        CHECK_FALSE(stalePlay.message.empty());
        CHECK_TRUE(viewsEqual(mock->battleView(), viewB));
        CHECK_TRUE(outcomesEqual(mock->outcome(), outcomeB));
    }

    // Replay stale Battle A endTurn with matching revision -> must return Stale and not mutate Battle B
    {
        const sts::Result staleEnd = mock->endTurn(viewA.battleId, viewA.revision);
        CHECK_EQ(staleEnd.code, sts::Error::Stale);
        CHECK_FALSE(staleEnd.message.empty());
        CHECK_TRUE(viewsEqual(mock->battleView(), viewB));
        CHECK_TRUE(outcomesEqual(mock->outcome(), outcomeB));
    }

    // Same-battle old revision must also return Stale and not mutate state
    CHECK_EQ(mock->endTurn(viewB.battleId, viewB.revision).code, sts::Error::Ok);
    const sts::BattleView viewB2 = mock->battleView();
    const auto outcomeB2 = mock->outcome();
    CHECK_EQ(viewB2.turn, 2);
    CHECK_EQ(viewB2.revision, viewB.revision + 1);
    {
        const sts::Result oldRevPlay = mock->playCard(
            viewB.battleId, viewB.revision, viewB2.hand.front().instance, viewB2.enemies.front().id);
        CHECK_EQ(oldRevPlay.code, sts::Error::Stale);
        CHECK_TRUE(viewsEqual(mock->battleView(), viewB2));
        CHECK_TRUE(outcomesEqual(mock->outcome(), outcomeB2));

        const sts::Result oldRevEnd = mock->endTurn(viewB.battleId, viewB.revision);
        CHECK_EQ(oldRevEnd.code, sts::Error::Stale);
        CHECK_TRUE(viewsEqual(mock->battleView(), viewB2));
        CHECK_TRUE(outcomesEqual(mock->outcome(), outcomeB2));
    }
}

void testR8c_BeginBattleRetryAndIdempotency() {
    auto refMock = sts::makeMock();
    auto retryMock = sts::makeMock();
    const sts::Character hayek = refMock->characters().front();

    const sts::BattleInput input{2001u, 2, sts::NodeKind::Fight, hayek, 72, hayek.deck, hayek.relics, 7777u};

    // Baseline: single clean beginBattle succeeds
    CHECK_EQ(refMock->beginBattle(input).code, sts::Error::Ok);
    const sts::BattleView refView = refMock->battleView();
    const auto refOutcome = refMock->outcome();
    CHECK_FALSE(refOutcome.has_value());

    // Capture pre-failure baseline before injecting beginBattle failure
    const sts::BattleView viewBeforeFail = retryMock->battleView();
    const auto outcomeBeforeFail = retryMock->outcome();
    CHECK_EQ(viewBeforeFail.battleId, 0u);
    CHECK_FALSE(outcomeBeforeFail.has_value());

    // Inject first-attempt initialization failure and immediately verify no partial state/outcome published
    retryMock->failNextBegin();
    const sts::Result failRes = retryMock->beginBattle(input);
    CHECK_NE(failRes.code, sts::Error::Ok);
    CHECK_EQ(failRes.code, sts::Error::BadResult);
    CHECK_FALSE(failRes.message.empty());
    CHECK_TRUE(viewsEqual(retryMock->battleView(), viewBeforeFail));
    CHECK_TRUE(outcomesEqual(retryMock->outcome(), outcomeBeforeFail));
    CHECK_FALSE(retryMock->outcome().has_value());

    // Retry with identical BattleInput -> succeeds with exact same initial state
    const sts::Result retryRes = retryMock->beginBattle(input);
    CHECK_EQ(retryRes.code, sts::Error::Ok);
    const sts::BattleView retryView = retryMock->battleView();
    CHECK_TRUE(viewsEqual(retryView, refView));
    CHECK_TRUE(outcomesEqual(retryMock->outcome(), refOutcome));

    // Advance battle state (endTurn -> turn 2, revision 2)
    CHECK_EQ(retryMock->endTurn(retryView.battleId, retryView.revision).code, sts::Error::Ok);
    const sts::BattleView midView = retryMock->battleView();
    const auto midOutcome = retryMock->outcome();
    CHECK_EQ(midView.turn, 2);
    CHECK_EQ(midView.revision, retryView.revision + 1);

    // Resending same BattleInput while battle is active must be idempotent and NOT reset battle state
    const sts::Result dupBegin = retryMock->beginBattle(input);
    CHECK_EQ(dupBegin.code, sts::Error::Ok);
    CHECK_TRUE(viewsEqual(retryMock->battleView(), midView));
    CHECK_TRUE(outcomesEqual(retryMock->outcome(), midOutcome));

    // Once completed, resending the completed battleId returns Stale without altering settled state
    CHECK_EQ(retryMock->simulateWin().code, sts::Error::Ok);
    const sts::BattleView settledView = retryMock->battleView();
    const auto settledOutcome = retryMock->outcome();
    CHECK_TRUE(settledOutcome.has_value());
    CHECK_EQ(retryMock->beginBattle(input).code, sts::Error::Stale);
    CHECK_TRUE(viewsEqual(retryMock->battleView(), settledView));
    CHECK_TRUE(outcomesEqual(retryMock->outcome(), settledOutcome));

    // Also verify failing a subsequent battle start preserves previous settled BattleView & outcome
    const sts::BattleInput nextInput{2002u, 7,          sts::NodeKind::Fight, hayek,
                                     72,    hayek.deck, hayek.relics,         8888u};
    retryMock->failNextBegin();
    const sts::Result failNextRes = retryMock->beginBattle(nextInput);
    CHECK_EQ(failNextRes.code, sts::Error::BadResult);
    CHECK_TRUE(viewsEqual(retryMock->battleView(), settledView));
    CHECK_TRUE(outcomesEqual(retryMock->outcome(), settledOutcome));
}

} // namespace

void registerRunStateRewardTests() {
    sts_test::registerTest("R1", "dual-character initialization (hayek & lainly)",
                           &testR1_DualCharacterInitialization, "R");
    sts_test::registerTest("R2", "T40: 1 common + 2 exclusive reward composition & lainly strike toggle",
                           &testR2_RewardCompositionAndLainlyStrikeToggle, "R");
    sts_test::registerTest("R3", "boundary 26: deduplication within every single reward offer",
                           &testR3_OfferDeduplication, "R");
    sts_test::registerTest("R4", "T41: first-display counting, cap 2, redraw idempotency, skip keeps count",
                           &testR4_AppearanceCapAndIdempotentRead, "R");
    sts_test::registerTest("R5", "boundary 25: warrior 4th battle backfills with common cards",
                           &testR5_WarriorFourthBattleBackfillsWithCommon, "R");
    sts_test::registerTest("R6", "boundary 25 extreme: both pools near/fully exhausted without crash",
                           &testR6_ExtremePoolExhaustion, "R");
    sts_test::registerTest(
        "R6b", "regression: unique generic G + unique exclusive E returns [G, E] without duplicating G",
        &testR6b_SingleGenericAndSingleExclusiveRegression, "R");
    sts_test::registerTest("R7", "reward choose/skip, duplicate submit rejection, invalid offerId guard",
                           &testR7_ChooseSkipAndStaleOfferGuards, "R");
    sts_test::registerTest(
        "R8", "GameData / MockGameData full contract (2 chars, 20 cards, energy, shields, intents, win)",
        &testR8_MockGameDataContractCoverage, "R");
    sts_test::registerTest("R8b",
                           "cross-battle stale battleId + same revision returns Stale without mutating state",
                           &testR8b_CrossBattleAndOldRevisionStale, "R");
    sts_test::registerTest(
        "R8c", "beginBattle failure retry matches fresh start and duplicate send does not reset state",
        &testR8c_BeginBattleRetryAndIdempotency, "R");
}
