// Unit tests S1-S10 for SaveManager, RunState Rest/Chest/checkpoint/restore,
// Issue #13 cross-run abandonBattle regression, and BattleEvent ordered stream
// (Issues #15, #13, #21). Pure C++17; zero Cocos2d-x dependencies.

#include "test_runner.h"

#include "adapters/MockGameData.h"
#include "adapters/DefaultContentSource.h"
#include "adventure/MapGenerator.h"
#include "adventure/RunState.h"
#include "adventure/Reward.h"
#include "adventure/SaveManager.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;

constexpr int kStartId = 0;
constexpr int kBossId = 26;

// Exact UTF-8 byte sequences (pure ASCII source for MSVC CP936 and /utf-8 parity)
constexpr const char* kUtf8DeckTooThin = "\xE7\x89\x8C\xE7\xBB\x84\xE5\xA4\xAA\xE8\x96\x84";
constexpr const char* kUtf8IronWall = "\xE9\x93\x81\xE5\xA3\x81";
constexpr const char* kUtf8PoisonCoat = "\xE6\xB7\xAC\xE6\xAF\x92";
constexpr const char* kUtf8Embers = "\xE4\xBD\x99\xE7\x83\xAC";

bool isBattleKind(sts::NodeKind kind) {
    return kind == sts::NodeKind::Fight || kind == sts::NodeKind::Elite;
}

bool mapsEqual(const sts::Map& a, const sts::Map& b) {
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].id != b[i].id || a[i].lane != b[i].lane || a[i].row != b[i].row || a[i].kind != b[i].kind ||
            a[i].next != b[i].next) {
            return false;
        }
    }
    return true;
}

// Scoped temporary directory under system temp path; never writes inside repo.
class TempDirGuard {
public:
    explicit TempDirGuard(const std::string& tag) {
        static std::atomic<std::uint64_t> serial{0};
        const auto tick =
            static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
        dir_ = fs::temp_directory_path() / ("projectSTS_w3_" + tag + "_" + std::to_string(tick) + "_" +
                                            std::to_string(serial.fetch_add(1, std::memory_order_relaxed)));
        std::error_code ec;
        fs::create_directories(dir_, ec);
    }

    ~TempDirGuard() {
        std::error_code ec;
        fs::remove_all(dir_, ec);
    }

    TempDirGuard(const TempDirGuard&) = delete;
    TempDirGuard& operator=(const TempDirGuard&) = delete;

    const fs::path& path() const { return dir_; }

private:
    fs::path dir_;
};

void writeRawFile(const fs::path& file, const std::string& content) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.close();
}

std::string readRawFile(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// Find a path: Row1(Chest) -> Row2(Battle) -> Row3(Battle) -> Row4(Battle) -> Row5(Rest)
bool findChestThreeBattlesRestPath(std::uint32_t& outSeed, std::vector<int>& outPath) {
    outPath.clear();
    for (std::uint32_t seed = 1; seed <= 1000; ++seed) {
        const sts::Map map = sts::MapGenerator::generate(seed);
        for (int n1 : map[kStartId].next) {
            if (map[n1].kind != sts::NodeKind::Chest)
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
                        for (int n5 : map[n4].next) {
                            if (map[n5].kind != sts::NodeKind::Rest)
                                continue;
                            outSeed = seed;
                            outPath = {n1, n2, n3, n4, n5};
                            return true;
                        }
                    }
                }
            }
        }
    }
    return false;
}

// Find any valid 4-node path ending at Row 4 with a reachable Row 5 Rest node.
bool findPathToRow5Rest(std::uint32_t& outSeed, std::vector<int>& outPathToRow4, int& outRestId) {
    outPathToRow4.clear();
    outRestId = -1;
    for (std::uint32_t seed = 1; seed <= 500; ++seed) {
        const sts::Map map = sts::MapGenerator::generate(seed);
        const int n1 = map[kStartId].next.front();
        const int n2 = map[n1].next.front();
        const int n3 = map[n2].next.front();
        const int n4 = map[n3].next.front();
        const int n5 = map[n4].next.front();
        if (map[n5].kind == sts::NodeKind::Rest) {
            outSeed = seed;
            outPathToRow4 = {0, n1, n2, n3, n4};
            outRestId = n5;
            return true;
        }
    }
    return false;
}

// Find a seed with a Row 2 Chest reachable from a Row 1 node (so pre-Chest node != 0).
bool findRow2ChestPath(std::uint32_t& outSeed, int& outRow1Node, int& outRow2Chest) {
    for (std::uint32_t seed = 1; seed <= 1000; ++seed) {
        const sts::Map map = sts::MapGenerator::generate(seed);
        for (int n1 : map[kStartId].next) {
            for (int n2 : map[n1].next) {
                if (map[n2].kind == sts::NodeKind::Chest) {
                    outSeed = seed;
                    outRow1Node = n1;
                    outRow2Chest = n2;
                    return true;
                }
            }
        }
    }
    return false;
}

// Helper: win current battle, optionally letting enemy hit player once so hp < maxHp.
void winCurrentBattle(sts::MockGameData& mock, sts::RunState& run, bool takeOneHit) {
    const auto input = run.battleInput();
    CHECK_TRUE(input.has_value());
    if (!input)
        return;
    CHECK_EQ(mock.beginBattle(*input).code, sts::Error::Ok);
    if (takeOneHit) {
        // Ensure player takes damage even if iron_wall granted initial 6 block
        for (int turn = 0; turn < 2; ++turn) {
            const auto view = mock.battleView();
            if (view.player.hp < input->hp)
                break;
            CHECK_EQ(mock.endTurn(view.battleId, view.revision).code, sts::Error::Ok);
        }
    }
    CHECK_EQ(mock.simulateWin().code, sts::Error::Ok);
    const auto out = mock.outcome();
    CHECK_TRUE(out.has_value());
    if (!out)
        return;
    CHECK_EQ(run.finishBattle(*out).code, sts::Error::Ok);
}

// ===========================================================================
// S1 (T28 + rewardAppearCount persistence across save/load)
// ===========================================================================
void testS1_SaveLoadRoundTripAndRewardAppearCount() {
    TempDirGuard temp("s1");
    const fs::path slotPath = temp.path() / "save_slot1.json";

    std::uint32_t seed = 0;
    std::vector<int> path;
    CHECK_TRUE(findChestThreeBattlesRestPath(seed, path));
    if (path.size() != 5)
        return;

    auto mock1 = sts::makeMock();
    sts::RunState run1(*mock1);
    CHECK_EQ(run1.startRun("hayek", seed).code, sts::Error::Ok);

    // 1. Row 1 Chest: claim relic
    CHECK_EQ(run1.enterNode(path[0]).code, sts::Error::Ok);
    CHECK_EQ(run1.phase(), sts::Phase::Chest);
    const auto chestOffer = run1.chestOffer();
    CHECK_TRUE(chestOffer.has_value() && chestOffer->relic.has_value());
    if (!chestOffer || !chestOffer->relic)
        return;
    CHECK_EQ(run1.takeRelic(chestOffer->id, *chestOffer->relic).code, sts::Error::Ok);
    CHECK_EQ(run1.phase(), sts::Phase::MapSelect);

    // 2. Row 2 Battle (take damage) + choose reward card
    CHECK_EQ(run1.enterNode(path[1]).code, sts::Error::Ok);
    winCurrentBattle(*mock1, run1, /*takeOneHit=*/true);
    CHECK_EQ(run1.phase(), sts::Phase::Reward);
    CHECK_TRUE(run1.hp() < run1.character()->maxHp);
    const auto offer1 = run1.currentOffer();
    CHECK_TRUE(offer1.has_value() && !offer1->cards.empty());
    if (!offer1 || offer1->cards.empty())
        return;
    CHECK_EQ(run1.chooseReward(offer1->id, offer1->cards.front()).code, sts::Error::Ok);

    // 3. Row 3 Battle + choose reward card (by pigeonhole over 3 hayek exclusives,
    //    at least one exclusive card has appeared twice -> count == 2)
    CHECK_EQ(run1.enterNode(path[2]).code, sts::Error::Ok);
    winCurrentBattle(*mock1, run1, /*takeOneHit=*/false);
    CHECK_EQ(run1.phase(), sts::Phase::Reward);
    const auto offer2 = run1.currentOffer();
    CHECK_TRUE(offer2.has_value() && !offer2->cards.empty());
    if (!offer2 || offer2->cards.empty())
        return;
    CHECK_EQ(run1.chooseReward(offer2->id, offer2->cards.front()).code, sts::Error::Ok);

    std::set<sts::CardId> cappedCards;
    for (const auto& entry : run1.appearances()) {
        if (entry.second == 2u) {
            cappedCards.insert(entry.first);
        }
    }
    CHECK_FALSE(cappedCards.empty());

    // Capture ground truth and save checkpoint
    const auto cp1 = run1.checkpoint();
    CHECK_TRUE(cp1.has_value());
    if (!cp1)
        return;
    const sts::SaveManager slot(slotPath);
    CHECK_EQ(slot.save(*cp1), sts::SaveStatus::Ok);

    const std::string expectedCharId = run1.character()->id;
    const int expectedHp = run1.hp();
    const int expectedMaxHp = run1.character()->maxHp;
    const auto expectedDeck = run1.deck();
    const auto expectedRelics = run1.relics();
    const auto expectedMap = run1.map();
    const int expectedNode = run1.currentNode();
    const auto expectedVisited = run1.visitedNodes();
    const auto expectedReachable = run1.reachableNodes();
    const auto expectedAppearances = run1.appearances();

    // Rebuild RunState from scratch and restore from disk
    auto mock2 = sts::makeMock();
    sts::RunState run2(*mock2);
    const sts::LoadResult loaded = slot.load();
    CHECK_EQ(loaded.status, sts::SaveStatus::Ok);
    CHECK_TRUE(loaded.snapshot.has_value());
    if (!loaded.snapshot)
        return;
    CHECK_EQ(loaded.snapshot->version, 1);
    CHECK_FALSE(loaded.snapshot->savedAt.empty());
    CHECK_EQ(loaded.snapshot->mapSeed, seed);

    CHECK_EQ(run2.restore(*loaded.snapshot), sts::SaveStatus::Ok);
    CHECK_EQ(run2.phase(), sts::Phase::MapSelect);
    CHECK_TRUE(run2.character().has_value());
    if (run2.character()) {
        CHECK_EQ(run2.character()->id, expectedCharId);
        CHECK_EQ(run2.character()->maxHp, expectedMaxHp);
    }
    CHECK_EQ(run2.hp(), expectedHp);
    CHECK_TRUE(run2.deck() == expectedDeck);
    CHECK_TRUE(run2.relics() == expectedRelics);
    CHECK_TRUE(mapsEqual(run2.map(), expectedMap));
    CHECK_EQ(run2.currentNode(), expectedNode);
    CHECK_TRUE(run2.visitedNodes() == expectedVisited);
    CHECK_TRUE(run2.reachableNodes() == expectedReachable);
    CHECK_TRUE(run2.appearances() == expectedAppearances);

    // 4. After reload, Row 4 Battle reward must NEVER re-offer cards capped at 2
    CHECK_EQ(run2.enterNode(path[3]).code, sts::Error::Ok);
    winCurrentBattle(*mock2, run2, /*takeOneHit=*/false);
    CHECK_EQ(run2.phase(), sts::Phase::Reward);
    const auto offer3 = run2.currentOffer();
    CHECK_TRUE(offer3.has_value());
    if (!offer3)
        return;
    for (const auto& cardId : offer3->cards) {
        CHECK_MSG(cappedCards.count(cardId) == 0,
                  "Reloaded run re-offered card already capped at 2: " + cardId);
    }
    CHECK_EQ(run2.skipReward(offer3->id).code, sts::Error::Ok);

    // 5. Row 5 Rest -> restHeal -> save -> reload into run3
    CHECK_EQ(run2.enterNode(path[4]).code, sts::Error::Ok);
    CHECK_EQ(run2.phase(), sts::Phase::Rest);
    CHECK_EQ(run2.restHeal(run2.nodeActionId()).code, sts::Error::Ok);
    const auto cp2 = run2.checkpoint();
    CHECK_TRUE(cp2.has_value());
    if (!cp2)
        return;
    CHECK_EQ(slot.save(*cp2), sts::SaveStatus::Ok);

    auto mock3 = sts::makeMock();
    sts::RunState run3(*mock3);
    const auto loaded2 = slot.load();
    CHECK_EQ(loaded2.status, sts::SaveStatus::Ok);
    CHECK_TRUE(loaded2.snapshot.has_value());
    if (!loaded2.snapshot)
        return;
    CHECK_EQ(run3.restore(*loaded2.snapshot), sts::SaveStatus::Ok);
    CHECK_EQ(run3.hp(), run2.hp());
    CHECK_EQ(run3.currentNode(), path[4]);
    CHECK_TRUE(run3.visitedNodes() == run2.visitedNodes());
    CHECK_TRUE(run3.reachableNodes() == std::vector<int>({kBossId}));
    CHECK_TRUE(run3.appearances() == run2.appearances());
}

// ===========================================================================
// S2 (T29-T30 / Boundary 20 / Corrupt, incompatible catalog refs & clearSlot)
// ===========================================================================
void testS2_CorruptIncompatibleFallbacksAndClearSlot() {
    TempDirGuard temp("s2");
    const fs::path slotPath = temp.path() / "save_slot1.json";
    const sts::SaveManager slot(slotPath);

    // 1. Missing file -> Missing (no crash)
    {
        const auto res = slot.load();
        CHECK_EQ(res.status, sts::SaveStatus::Missing);
        CHECK_FALSE(res.snapshot.has_value());
    }

    // 2. Truncated / corrupt JSON -> Corrupt (no crash)
    for (const char* badJson : {"{", "{\"version\":1,", "not json at all", "[1,2,3]"}) {
        writeRawFile(slotPath, badJson);
        const auto res = slot.load();
        CHECK_EQ(res.status, sts::SaveStatus::Corrupt);
        CHECK_FALSE(res.snapshot.has_value());
    }

    // 3. Version mismatch (version = 99) -> Incompatible (no crash)
    {
        writeRawFile(slotPath, "{\"version\":99}");
        const auto res = slot.load();
        CHECK_EQ(res.status, sts::SaveStatus::Incompatible);
        CHECK_FALSE(res.snapshot.has_value());
    }

    // The format discriminator is mandatory; do not silently default a missing
    // version to the current in-memory version.
    {
        writeRawFile(slotPath, "{\"character\":\"hayek\",\"mapSeed\":7,"
                               "\"currentNode\":1,\"visitedNodes\":[0,1]}");
        const auto res = slot.load();
        CHECK_EQ(res.status, sts::SaveStatus::Corrupt);
        CHECK_FALSE(res.snapshot.has_value());
    }

    auto mock = sts::makeMock();
    const auto defaultChar = mock->characters().front();

    // 4. Omitted optional fields -> filled with character defaults
    {
        writeRawFile(slotPath, "{\"version\":1,\"character\":\"hayek\",\"mapSeed\":7,"
                               "\"currentNode\":1,\"visitedNodes\":[0,1]}");
        const auto loaded = slot.load();
        CHECK_EQ(loaded.status, sts::SaveStatus::Ok);
        CHECK_TRUE(loaded.snapshot.has_value());
        if (loaded.snapshot) {
            sts::RunState run(*mock);
            CHECK_EQ(run.restore(*loaded.snapshot), sts::SaveStatus::Ok);
            CHECK_EQ(run.character()->id, "hayek");
            CHECK_EQ(run.character()->maxHp, defaultChar.maxHp);
            CHECK_EQ(run.hp(), defaultChar.maxHp);
            CHECK_TRUE(run.deck() == defaultChar.deck);
            CHECK_TRUE(run.relics() == defaultChar.relics);
            CHECK_EQ(run.currentNode(), 1);
            CHECK_TRUE(run.visitedNodes() == std::vector<int>({0, 1}));
        }
    }

    // 5. Old saves may need fallback defaults, deck filtering and alias resolution.
    {
        sts::RunSnapshot baseline;
        baseline.version = 1;
        baseline.character = defaultChar.id;
        baseline.hp = 60;
        baseline.maxHp = defaultChar.maxHp;
        baseline.deck = defaultChar.deck;
        baseline.relics = defaultChar.relics;
        baseline.mapSeed = 7;
        baseline.currentNode = 1;
        baseline.visitedNodes = {0, 1};

        const auto expectIncompatibleWithoutMutation = [&](const sts::RunSnapshot& bad) {
            sts::RunState run(*mock);
            CHECK_EQ(run.restore(baseline), sts::SaveStatus::Ok);
            CHECK_EQ(run.hp(), 60);
            const auto oldCharacter = run.character();
            const auto oldDeck = run.deck();
            const auto oldRelics = run.relics();
            const auto oldNode = run.currentNode();
            CHECK_EQ(run.restore(bad), sts::SaveStatus::Incompatible);
            CHECK_EQ(run.phase(), sts::Phase::MapSelect);
            CHECK_EQ(run.hp(), 60);
            CHECK_TRUE(run.character().has_value());
            if (oldCharacter && run.character())
                CHECK_EQ(run.character()->id, oldCharacter->id);
            CHECK_TRUE(run.deck() == oldDeck);
            CHECK_TRUE(run.relics() == oldRelics);
            CHECK_EQ(run.currentNode(), oldNode);
        };

        {
            auto old = baseline;
            old.deck.reset();
            old.relics.reset();
            old.hp.reset();
            old.maxHp.reset();
            const auto second = mock->characters().at(1);
            old.character = second.id;
            sts::RunState run(*mock);
            CHECK_EQ(run.restore(old), sts::SaveStatus::Ok);
            CHECK_TRUE(run.deck() == second.deck);
            old.character = "invalid_hero_id";
            CHECK_EQ(run.restore(old), sts::SaveStatus::Ok);
            CHECK_EQ(run.character()->id, defaultChar.id);
            CHECK_TRUE(run.deck() == defaultChar.deck);
            CHECK_TRUE(run.relics() == defaultChar.relics);
        }
        {
            auto old = baseline;
            old.deck = {"strike", "ghost_card_999", "defend", "strike", "defend", "strike"};
            old.relics = {"iron_wall", "poison_coating", "embers"};
            sts::RunState run(*mock);
            CHECK_EQ(run.restore(old), sts::SaveStatus::Ok);
            CHECK_TRUE(run.deck() ==
                       std::vector<sts::CardId>({"strike", "defend", "strike", "defend", "strike"}));
            CHECK_TRUE(run.relics() ==
                       std::vector<std::string>({"relic_iron_wall", "relic_poison", "relic_ember"}));
            old.relics->push_back("relic_iron_wall");
            expectIncompatibleWithoutMutation(old);
        }
        // A card exclusive to another character is not a valid deck entry.
        // The same ownership rule applies to reward appearance history.
        {
            std::string foreignExclusive;
            for (const auto& other : mock->characters()) {
                if (other.id == defaultChar.id)
                    continue;
                const auto pools = mock->rewardPools(other.id);
                if (!pools.exclusive.empty()) {
                    foreignExclusive = pools.exclusive.front();
                    break;
                }
            }
            CHECK_TRUE(!foreignExclusive.empty());
            if (!foreignExclusive.empty()) {
                auto badDeck = baseline;
                badDeck.deck = defaultChar.deck;
                badDeck.deck->push_back(foreignExclusive);
                expectIncompatibleWithoutMutation(badDeck);

                auto badHistory = baseline;
                badHistory.rewardAppearCount[foreignExclusive] = 1;
                expectIncompatibleWithoutMutation(badHistory);
            }
        }
        // Unknown relic: do not restore a partially truncated relic inventory.
        {
            auto bad = baseline;
            bad.relics = defaultChar.relics;
            bad.relics->push_back("ghost_relic_999");
            expectIncompatibleWithoutMutation(bad);
        }
        // Unknown reward-history card: do not silently lose the appearance cap.
        {
            auto bad = baseline;
            bad.rewardAppearCount["ghost_card_999"] = 1;
            expectIncompatibleWithoutMutation(bad);
        }

        auto overMaxHp = baseline;
        overMaxHp.hp = defaultChar.maxHp + 1;
        CHECK_EQ(slot.save(overMaxHp), sts::SaveStatus::Ok);
        const auto loaded = slot.load();
        CHECK_EQ(loaded.status, sts::SaveStatus::Ok);
        CHECK_TRUE(loaded.snapshot.has_value());
        if (loaded.snapshot) {
            sts::RunState run(*mock);
            CHECK_EQ(run.restore(*loaded.snapshot), sts::SaveStatus::Ok);
            CHECK_EQ(run.character()->id, defaultChar.id);
            CHECK_EQ(run.hp(), defaultChar.maxHp);
        }
    }

    // 6. Establish an active valid RunState + valid slot file on disk, then test
    //    rejection of hp=0, hp=-1, currentNode=27, non-edge visitedNodes, and
    //    explicit deck containing an unknown card ID; also verify
    //    SaveManager::save() rejects invalid checkpoints with Corrupt while keeping
    //    the previous valid slot file byte-for-byte identical (PR #22 e67e179).
    sts::RunState liveRun(*mock);
    sts::RunSnapshot validSnap;
    validSnap.version = 1;
    validSnap.character = "hayek";
    validSnap.hp = 60;
    validSnap.maxHp = 80;
    validSnap.deck = defaultChar.deck;
    validSnap.relics = defaultChar.relics;
    validSnap.mapSeed = 7;
    validSnap.currentNode = 1;
    validSnap.visitedNodes = {0, 1};
    CHECK_EQ(slot.save(validSnap), sts::SaveStatus::Ok);
    const std::string savedSlotBytes = readRawFile(slotPath);
    CHECK_FALSE(savedSlotBytes.empty());
    CHECK_EQ(liveRun.restore(validSnap), sts::SaveStatus::Ok);
    CHECK_EQ(liveRun.hp(), 60);
    CHECK_EQ(liveRun.currentNode(), 1);

    auto assertLivePreserved = [&]() {
        CHECK_EQ(liveRun.phase(), sts::Phase::MapSelect);
        CHECK_EQ(liveRun.hp(), 60);
        CHECK_EQ(liveRun.currentNode(), 1);
        CHECK_TRUE(liveRun.visitedNodes() == std::vector<int>({0, 1}));
        CHECK_TRUE(liveRun.deck() == defaultChar.deck);
        // Slot on disk must remain byte-for-byte untouched and loadable
        CHECK_EQ(readRawFile(slotPath), savedSlotBytes);
        const auto diskCheck = slot.load();
        CHECK_EQ(diskCheck.status, sts::SaveStatus::Ok);
        CHECK_TRUE(diskCheck.snapshot.has_value() && diskCheck.snapshot->hp == 60);
    };

    // hp = 0 -> restore & save both return Corrupt and preserve live state + slot bytes
    {
        auto bad = validSnap;
        bad.hp = 0;
        CHECK_EQ(liveRun.restore(bad), sts::SaveStatus::Corrupt);
        CHECK_EQ(slot.save(bad), sts::SaveStatus::Corrupt);
        assertLivePreserved();
    }

    // hp = -1 -> restore & save both return Corrupt and preserve live state + slot bytes
    {
        auto bad = validSnap;
        bad.hp = -1;
        CHECK_EQ(liveRun.restore(bad), sts::SaveStatus::Corrupt);
        CHECK_EQ(slot.save(bad), sts::SaveStatus::Corrupt);
        assertLivePreserved();
    }

    // currentNode = 27 (out of map range) -> restore & save both return Corrupt
    {
        auto bad = validSnap;
        bad.currentNode = 27;
        bad.visitedNodes = {0, 27};
        CHECK_EQ(liveRun.restore(bad), sts::SaveStatus::Corrupt);
        CHECK_EQ(slot.save(bad), sts::SaveStatus::Corrupt);
        assertLivePreserved();
    }
    {
        auto bad = validSnap;
        bad.currentNode = 27;
        CHECK_EQ(liveRun.restore(bad), sts::SaveStatus::Corrupt);
        CHECK_EQ(slot.save(bad), sts::SaveStatus::Corrupt);
        assertLivePreserved();
    }

    // visitedNodes containing non-map edge (skip row or illegal lateral jump) -> Corrupt
    {
        auto bad = validSnap;
        bad.currentNode = 6;
        bad.visitedNodes = {0, 6};
        CHECK_EQ(liveRun.restore(bad), sts::SaveStatus::Corrupt);
        CHECK_EQ(slot.save(bad), sts::SaveStatus::Corrupt);
        assertLivePreserved();
    }
    {
        auto bad = validSnap;
        bad.currentNode = 10;
        bad.visitedNodes = {0, 1, 10};
        CHECK_EQ(liveRun.restore(bad), sts::SaveStatus::Corrupt);
        CHECK_EQ(slot.save(bad), sts::SaveStatus::Corrupt);
        assertLivePreserved();
    }

    // A checkpoint cannot represent the initial start node, omit its character,
    // carry a too-short explicit deck, or store meaningless zero reward counters.
    {
        auto bad = validSnap;
        bad.currentNode = 0;
        bad.visitedNodes = {0};
        CHECK_EQ(liveRun.restore(bad), sts::SaveStatus::Corrupt);
        CHECK_EQ(slot.save(bad), sts::SaveStatus::Corrupt);
        assertLivePreserved();
    }
    {
        auto bad = validSnap;
        bad.character.clear();
        CHECK_EQ(liveRun.restore(bad), sts::SaveStatus::Corrupt);
        CHECK_EQ(slot.save(bad), sts::SaveStatus::Corrupt);
        assertLivePreserved();
    }
    {
        auto bad = validSnap;
        bad.deck = std::vector<sts::CardId>{"strike", "defend", "defend", "strike"};
        CHECK_EQ(liveRun.restore(bad), sts::SaveStatus::Corrupt);
        CHECK_EQ(slot.save(bad), sts::SaveStatus::Corrupt);
        assertLivePreserved();
    }
    {
        auto bad = validSnap;
        bad.rewardAppearCount["strike"] = 0;
        CHECK_EQ(liveRun.restore(bad), sts::SaveStatus::Corrupt);
        CHECK_EQ(slot.save(bad), sts::SaveStatus::Corrupt);
        assertLivePreserved();
    }

    // Explicit deck with 5 IDs including 1 unknown ID:
    // filtering leaves only four cards. Return Corrupt and preserve existing RunState & disk slot without auto-filling.
    {
        auto bad = validSnap;
        bad.deck = std::vector<sts::CardId>{"strike", "strike", "defend", "defend", "unknown_card_id"};
        CHECK_EQ(liveRun.restore(bad), sts::SaveStatus::Corrupt);
        assertLivePreserved();
    }

    // Oversized in-memory path vectors are rejected before traversing map edges.
    {
        auto bad = validSnap;
        bad.visitedNodes.assign(1000, 1);
        bad.visitedNodes.front() = 0;
        bad.visitedNodes.back() = bad.currentNode;
        CHECK_EQ(liveRun.restore(bad), sts::SaveStatus::Corrupt);
        CHECK_EQ(slot.save(bad), sts::SaveStatus::Corrupt);
        assertLivePreserved();
    }

    // Invalid intermediate node IDs are range-checked before any map indexing.
    for (int invalidNode : {-1, 1000000}) {
        auto bad = validSnap;
        bad.visitedNodes = {0, 1, invalidNode, 1};
        bad.currentNode = 1;
        CHECK_EQ(liveRun.restore(bad), sts::SaveStatus::Corrupt);
        CHECK_EQ(slot.save(bad), sts::SaveStatus::Corrupt);
        assertLivePreserved();
    }

    // 7. clearSlot removes existing file -> load returns Missing; repeat clearSlot still Ok
    CHECK_EQ(slot.clearSlot(), sts::SaveStatus::Ok);
    CHECK_EQ(slot.load().status, sts::SaveStatus::Missing);
    CHECK_EQ(slot.clearSlot(), sts::SaveStatus::Ok);
}

// ===========================================================================
// S3 (Atomic save, save-failure retry idempotency, pre-Boss save, no battle save)
// ===========================================================================
void testS3_AtomicSaveRetryAndBossBattleSaveRules() {
    TempDirGuard temp("s3");
    const fs::path slotPath = temp.path() / "save_slot1.json";
    const sts::SaveManager slot(slotPath);

    auto mock = sts::makeMock();
    const auto hayek = mock->characters().front();

    // 1. Atomic save: write valid snapshot A, verify unwritable path fails cleanly,
    //    and verify locked-target replacement failure preserves original snapshot A.
    sts::RunSnapshot snapA;
    snapA.version = 1;
    snapA.character = "hayek";
    snapA.hp = 55;
    snapA.maxHp = 80;
    snapA.deck = hayek.deck;
    snapA.relics = hayek.relics;
    snapA.mapSeed = 11;
    snapA.currentNode = 1;
    snapA.visitedNodes = {0, 1};
    CHECK_EQ(slot.save(snapA), sts::SaveStatus::Ok);

    // Unwritable path (non-existent parent directory)
    const sts::SaveManager badPathSlot(temp.path() / "no_such_dir" / "save.json");
    CHECK_EQ(badPathSlot.save(snapA), sts::SaveStatus::IoError);

    // Hold existing slot file open on Windows so rename replacement fails,
    // confirming original valid save file is preserved intact.
    {
        std::ifstream lockFile(slotPath, std::ios::binary);
        CHECK_TRUE(lockFile.is_open());
        sts::RunSnapshot snapB = snapA;
        snapB.hp = 40;
        const sts::SaveStatus replaceStatus = slot.save(snapB);
#ifdef _WIN32
        CHECK_EQ(replaceStatus, sts::SaveStatus::IoError);
#endif
        lockFile.close();

        const auto afterFail = slot.load();
        CHECK_EQ(afterFail.status, sts::SaveStatus::Ok);
        CHECK_TRUE(afterFail.snapshot.has_value());
        if (afterFail.snapshot) {
#ifdef _WIN32
            CHECK_EQ(afterFail.snapshot->hp.value_or(-1), 55);
#endif
        }

        // Verify staging temp directory was cleaned up
        int tmpEntries = 0;
        for (const auto& entry : fs::directory_iterator(temp.path())) {
            const std::string name = entry.path().filename().string();
            if (name.find(".tmp-") != std::string::npos) {
                ++tmpEntries;
            }
        }
        CHECK_EQ(tmpEntries, 0);
    }

    // 2. Node action succeeds -> first save fails -> retry save with same checkpoint:
    //    effect (heal / remove / reward) applies strictly once and reload matches.
    std::uint32_t restSeed = 0;
    std::vector<int> row4Path;
    int restNodeId = -1;
    CHECK_TRUE(findPathToRow5Rest(restSeed, row4Path, restNodeId));
    if (restNodeId == -1)
        return;

    // 2a. Rest heal retry
    {
        sts::RunState run(*mock);
        sts::RunSnapshot preRest;
        preRest.version = 1;
        preRest.character = "hayek";
        preRest.hp = 40;
        preRest.maxHp = 80;
        preRest.deck = hayek.deck;
        preRest.relics = hayek.relics;
        preRest.mapSeed = restSeed;
        preRest.currentNode = row4Path.back();
        preRest.visitedNodes = row4Path;
        CHECK_EQ(run.restore(preRest), sts::SaveStatus::Ok);

        CHECK_EQ(run.enterNode(restNodeId).code, sts::Error::Ok);
        CHECK_FALSE(run.checkpoint().has_value()); // No checkpoint mid-Rest
        const auto actionId = run.nodeActionId();
        CHECK_EQ(run.restHeal(actionId).code, sts::Error::Ok);
        CHECK_EQ(run.hp(), 64); // 40 + floor(80 * 0.3) = 64

        const auto cp = run.checkpoint();
        CHECK_TRUE(cp.has_value());
        if (cp) {
            CHECK_EQ(badPathSlot.save(*cp), sts::SaveStatus::IoError); // First save fails
            CHECK_EQ(slot.save(*cp), sts::SaveStatus::Ok);             // Retry succeeds
        }
        // Re-submitting heal must be rejected so heal never doubles
        CHECK_EQ(run.restHeal(actionId).code, sts::Error::Stale);
        CHECK_EQ(run.hp(), 64);

        sts::RunState reloaded(*mock);
        const auto loaded = slot.load();
        CHECK_EQ(loaded.status, sts::SaveStatus::Ok);
        CHECK_TRUE(loaded.snapshot.has_value());
        if (loaded.snapshot) {
            CHECK_EQ(reloaded.restore(*loaded.snapshot), sts::SaveStatus::Ok);
            CHECK_EQ(reloaded.hp(), 64);
            CHECK_EQ(reloaded.currentNode(), restNodeId);
        }
    }

    // 2b. Rest removeCardAt retry
    {
        sts::RunState run(*mock);
        sts::RunSnapshot preRest;
        preRest.version = 1;
        preRest.character = "hayek";
        preRest.hp = 70;
        preRest.maxHp = 80;
        preRest.deck = hayek.deck;
        preRest.relics = hayek.relics;
        preRest.mapSeed = restSeed;
        preRest.currentNode = row4Path.back();
        preRest.visitedNodes = row4Path;
        CHECK_EQ(run.restore(preRest), sts::SaveStatus::Ok);

        CHECK_EQ(run.enterNode(restNodeId).code, sts::Error::Ok);
        const auto actionId = run.nodeActionId();
        CHECK_EQ(run.removeCardAt(actionId, 0).code, sts::Error::Ok);
        CHECK_EQ(run.deck().size(), 9);

        const auto cp = run.checkpoint();
        CHECK_TRUE(cp.has_value());
        if (cp) {
            CHECK_EQ(badPathSlot.save(*cp), sts::SaveStatus::IoError);
            CHECK_EQ(slot.save(*cp), sts::SaveStatus::Ok);
        }
        CHECK_EQ(run.removeCardAt(actionId, 0).code, sts::Error::Stale);
        CHECK_EQ(run.deck().size(), 9);

        sts::RunState reloaded(*mock);
        const auto loaded = slot.load();
        CHECK_EQ(loaded.status, sts::SaveStatus::Ok);
        CHECK_TRUE(loaded.snapshot.has_value());
        if (loaded.snapshot) {
            CHECK_EQ(reloaded.restore(*loaded.snapshot), sts::SaveStatus::Ok);
            CHECK_EQ(reloaded.deck().size(), 9);
            CHECK_TRUE(reloaded.deck() == run.deck());
        }
    }

    // 2c. Battle reward chooseReward retry + no checkpoint during Battle/Reward/Start/Idle
    {
        auto bMock = sts::makeMock();
        sts::RunState run(*bMock);
        CHECK_FALSE(run.checkpoint().has_value()); // Phase::Idle
        CHECK_EQ(run.startRun("hayek", restSeed).code, sts::Error::Ok);
        CHECK_FALSE(run.checkpoint().has_value()); // Start node (currentNode == 0)

        int fightId = -1;
        for (int id : run.reachableNodes()) {
            if (isBattleKind(run.map()[id].kind)) {
                fightId = id;
                break;
            }
        }
        CHECK_NE(fightId, -1);
        if (fightId != -1) {
            CHECK_EQ(run.enterNode(fightId).code, sts::Error::Ok);
            CHECK_EQ(run.phase(), sts::Phase::Battle);
            CHECK_FALSE(run.checkpoint().has_value()); // Never save during Battle!

            winCurrentBattle(*bMock, run, /*takeOneHit=*/false);
            CHECK_EQ(run.phase(), sts::Phase::Reward);
            CHECK_FALSE(run.checkpoint().has_value()); // Never save mid-Reward

            const auto offer = run.currentOffer();
            CHECK_TRUE(offer.has_value() && !offer->cards.empty());
            if (offer && !offer->cards.empty()) {
                const std::size_t beforeDeck = run.deck().size();
                CHECK_EQ(run.chooseReward(offer->id, offer->cards.front()).code, sts::Error::Ok);
                CHECK_EQ(run.deck().size(), beforeDeck + 1);

                const auto cp = run.checkpoint();
                CHECK_TRUE(cp.has_value());
                if (cp) {
                    CHECK_EQ(badPathSlot.save(*cp), sts::SaveStatus::IoError);
                    CHECK_EQ(slot.save(*cp), sts::SaveStatus::Ok);
                }
                CHECK_EQ(run.chooseReward(offer->id, offer->cards.front()).code, sts::Error::Stale);
                CHECK_EQ(run.deck().size(), beforeDeck + 1);
            }
        }
    }

    // 3. Pre-Boss save keeps last safe Row-5 node; entering Boss forbids checkpoint;
    //    reloading pre-Boss save returns to Row 5 and allows entering Boss without duplicate reward.
    {
        auto bossMock = sts::makeMock();
        sts::RunState run(*bossMock);
        sts::RunSnapshot preBoss;
        preBoss.version = 1;
        preBoss.character = "hayek";
        preBoss.hp = 68;
        preBoss.maxHp = 80;
        preBoss.deck = hayek.deck;
        preBoss.relics = hayek.relics;
        preBoss.mapSeed = restSeed;
        preBoss.currentNode = restNodeId;
        preBoss.visitedNodes = row4Path;
        preBoss.visitedNodes.push_back(restNodeId);
        CHECK_EQ(run.restore(preBoss), sts::SaveStatus::Ok);
        CHECK_TRUE(run.reachableNodes() == std::vector<int>({kBossId}));

        const auto preBossCp = run.checkpoint();
        CHECK_TRUE(preBossCp.has_value());
        if (!preBossCp)
            return;
        CHECK_EQ(slot.save(*preBossCp), sts::SaveStatus::Ok);

        // Enter Boss -> Phase::Battle -> checkpoint must be nullopt
        CHECK_EQ(run.enterNode(kBossId).code, sts::Error::Ok);
        CHECK_EQ(run.phase(), sts::Phase::Battle);
        CHECK_FALSE(run.checkpoint().has_value());
        CHECK_EQ(bossMock->beginBattle(*run.battleInput()).code, sts::Error::Ok);

        // Reload pre-Boss save (simulating exit mid-Boss battle and continue)
        sts::RunState resumed(*bossMock);
        const auto loaded = slot.load();
        CHECK_EQ(loaded.status, sts::SaveStatus::Ok);
        CHECK_TRUE(loaded.snapshot.has_value());
        if (!loaded.snapshot)
            return;
        // Abandon old run before resuming on same mock (or via new RunState + restore)
        CHECK_EQ(bossMock->abandonBattle(run.battleInput()->battleId).code, sts::Error::Ok);
        CHECK_EQ(resumed.restore(*loaded.snapshot), sts::SaveStatus::Ok);
        CHECK_EQ(resumed.phase(), sts::Phase::MapSelect);
        CHECK_EQ(resumed.currentNode(), restNodeId);
        CHECK_TRUE(resumed.reachableNodes() == std::vector<int>({kBossId}));
        CHECK_TRUE(resumed.deck() == hayek.deck);
        CHECK_TRUE(resumed.relics() == hayek.relics);
        CHECK_TRUE(resumed.appearances().empty());

        // Re-enter Boss cleanly and win -> Phase::Won -> no checkpoint
        CHECK_EQ(resumed.enterNode(kBossId).code, sts::Error::Ok);
        CHECK_EQ(resumed.phase(), sts::Phase::Battle);
        CHECK_FALSE(resumed.checkpoint().has_value());
        winCurrentBattle(*bossMock, resumed, /*takeOneHit=*/false);
        CHECK_EQ(resumed.phase(), sts::Phase::Won);
        CHECK_FALSE(resumed.checkpoint().has_value());
    }
}

// ===========================================================================
// S4 (T36-T37 / Boundary 23-24: Rest heal, removeCardAt, and anti-duplicate)
// ===========================================================================
void testS4_RestHealRemoveCardAndAntiDuplicate() {
    auto mock = sts::makeMock();
    std::uint32_t seed = 0;
    std::vector<int> row4Path;
    int restNodeId = -1;
    CHECK_TRUE(findPathToRow5Rest(seed, row4Path, restNodeId));
    if (restNodeId == -1)
        return;

    auto setupAtRest = [&](sts::RunState& run, const std::string& charId, int hp, int maxHp,
                           const std::vector<sts::CardId>& deck) {
        sts::RunSnapshot snap;
        snap.version = 1;
        snap.character = charId;
        snap.hp = hp;
        snap.maxHp = maxHp;
        snap.deck = deck;
        snap.mapSeed = seed;
        snap.currentNode = row4Path.back();
        snap.visitedNodes = row4Path;
        CHECK_EQ(run.restore(snap), sts::SaveStatus::Ok);
        CHECK_EQ(run.enterNode(restNodeId).code, sts::Error::Ok);
        CHECK_EQ(run.phase(), sts::Phase::Rest);
    };

    const auto chars = mock->characters();
    const auto hayek = chars[0];
    const auto lainly = chars[1];

    // 1. Heal formula: floor(maxHp * 0.3) and clamp to maxHp
    {
        sts::RunState run(*mock);
        setupAtRest(run, "hayek", 40, 80, hayek.deck);
        CHECK_EQ(run.restHeal(run.nodeActionId()).code, sts::Error::Ok);
        CHECK_EQ(run.hp(), 64); // 40 + 24
        CHECK_EQ(run.phase(), sts::Phase::MapSelect);

        setupAtRest(run, "hayek", 70, 80, hayek.deck);
        CHECK_EQ(run.restHeal(run.nodeActionId()).code, sts::Error::Ok);
        CHECK_EQ(run.hp(), 80); // Clamped to maxHp

        setupAtRest(run, "lainly", 20, 65, lainly.deck);
        CHECK_EQ(run.restHeal(run.nodeActionId()).code, sts::Error::Ok);
        CHECK_EQ(run.hp(), 39); // 20 + floor(65 * 0.3 = 19.5) = 39

        setupAtRest(run, "lainly", 60, 65, lainly.deck);
        CHECK_EQ(run.restHeal(run.nodeActionId()).code, sts::Error::Ok);
        CHECK_EQ(run.hp(), 65); // Clamped to maxHp
    }

    // 2. T36: 10-card deck removes exact 1 copy at given index -> 9 cards
    {
        sts::RunState run(*mock);
        CHECK_EQ(hayek.deck.size(), 10);
        setupAtRest(run, "hayek", 60, 80, hayek.deck);
        const auto actionId = run.nodeActionId();

        // Out-of-bounds index must be rejected without leaving Phase::Rest
        CHECK_EQ(run.removeCardAt(actionId, 10).code, sts::Error::BadCard);
        CHECK_EQ(run.removeCardAt(actionId, 999).code, sts::Error::BadCard);
        CHECK_EQ(run.phase(), sts::Phase::Rest);
        CHECK_EQ(run.deck().size(), 10);

        // Remove index 0 (one copy of "strike"): 3 copies of "strike" must remain
        std::vector<sts::CardId> expectedDeck = hayek.deck;
        expectedDeck.erase(expectedDeck.begin());
        CHECK_EQ(run.removeCardAt(actionId, 0).code, sts::Error::Ok);
        CHECK_EQ(run.phase(), sts::Phase::MapSelect);
        CHECK_EQ(run.deck().size(), 9);
        CHECK_TRUE(run.deck() == expectedDeck);

        // Boundary 24: after removing a card, restHeal and second removeCardAt are Stale
        CHECK_EQ(run.restHeal(actionId).code, sts::Error::Stale);
        CHECK_EQ(run.removeCardAt(actionId, 0).code, sts::Error::Stale);
        CHECK_EQ(run.deck().size(), 9);
        CHECK_EQ(run.hp(), 60);
    }

    // Also verify removing unique card ("heavy_slash" at index 9) removes it from subsequent battles
    {
        sts::RunState run(*mock);
        setupAtRest(run, "hayek", 60, 80, hayek.deck);
        CHECK_EQ(run.deck()[9], "heavy_slash");
        CHECK_EQ(run.removeCardAt(run.nodeActionId(), 9).code, sts::Error::Ok);
        CHECK_EQ(run.deck().size(), 9);
        CHECK_TRUE(std::find(run.deck().begin(), run.deck().end(), "heavy_slash") == run.deck().end());
        CHECK_EQ(run.enterNode(kBossId).code, sts::Error::Ok);
        const auto bInput = run.battleInput();
        CHECK_TRUE(bInput.has_value());
        if (bInput) {
            CHECK_TRUE(std::find(bInput->deck.begin(), bInput->deck.end(), "heavy_slash") ==
                       bInput->deck.end());
        }
    }

    // 3. T37 / Boundary 23: 5-card deck refuses removal with UTF-8 "牌组太薄"
    {
        sts::RunState run(*mock);
        const std::vector<sts::CardId> thinDeck = {"strike", "strike", "defend", "defend", "heavy_slash"};
        setupAtRest(run, "hayek", 50, 80, thinDeck);
        const auto actionId = run.nodeActionId();

        const sts::Result remRes = run.removeCardAt(actionId, 0);
        CHECK_EQ(remRes.code, sts::Error::BadCard);
        CHECK_TRUE(remRes.message.find(kUtf8DeckTooThin) != std::string::npos);
        CHECK_EQ(run.deck().size(), 5);
        CHECK_TRUE(run.deck() == thinDeck);
        CHECK_EQ(run.phase(), sts::Phase::Rest); // Still allowed to choose restHeal

        // 4. Boundary 24: choose restHeal -> then clicking removeCardAt or restHeal is Stale
        CHECK_EQ(run.restHeal(actionId).code, sts::Error::Ok);
        CHECK_EQ(run.phase(), sts::Phase::MapSelect);
        CHECK_EQ(run.hp(), 74);
        CHECK_EQ(run.removeCardAt(actionId, 0).code, sts::Error::Stale);
        CHECK_EQ(run.restHeal(actionId).code, sts::Error::Stale);
        CHECK_EQ(run.hp(), 74);
        CHECK_EQ(run.deck().size(), 5);
    }
}

// ===========================================================================
// S5 (Chest relic offer, relicName, takeRelic, skipChest, all-owned fallback)
// ===========================================================================
void testS5_ChestRelicOfferSkipAndAllOwnedFallback() {
    auto mock = sts::makeMock();

    // 1. Verify relicName Chinese display names for all 3 chest relics
    CHECK_TRUE(mock->relicName("iron_wall").has_value());
    CHECK_TRUE(mock->relicName("poison_coating").has_value());
    CHECK_TRUE(mock->relicName("embers").has_value());
    if (mock->relicName("iron_wall")) {
        CHECK_EQ(*mock->relicName("iron_wall"), kUtf8IronWall);
    }
    if (mock->relicName("poison_coating")) {
        CHECK_EQ(*mock->relicName("poison_coating"), kUtf8PoisonCoat);
    }
    if (mock->relicName("embers")) {
        CHECK_EQ(*mock->relicName("embers"), kUtf8Embers);
    }
    CHECK_FALSE(mock->relicName("nonexistent_relic_id").has_value());

    const std::set<std::string> chestPool = {"relic_iron_wall", "relic_poison", "relic_ember"};

    // 2. Enter Row 1 Chest, verify offer is unowned from chestPool, takeRelic, and Stale guards
    {
        sts::RunState run(*mock);
        CHECK_EQ(run.startRun("hayek", 17).code, sts::Error::Ok);
        int row1Chest = -1;
        for (int id : run.reachableNodes()) {
            if (run.map()[id].kind == sts::NodeKind::Chest) {
                row1Chest = id;
                break;
            }
        }
        CHECK_NE(row1Chest, -1);
        if (row1Chest == -1)
            return;

        CHECK_EQ(run.enterNode(row1Chest).code, sts::Error::Ok);
        CHECK_EQ(run.phase(), sts::Phase::Chest);
        const auto offer = run.chestOffer();
        CHECK_TRUE(offer.has_value());
        CHECK_TRUE(offer && offer->relic.has_value());
        if (!offer || !offer->relic)
            return;

        CHECK_EQ(offer->id, run.nodeActionId());
        CHECK_TRUE(chestPool.count(*offer->relic) == 1);
        CHECK_TRUE(std::find(run.relics().begin(), run.relics().end(), *offer->relic) == run.relics().end());
        CHECK_TRUE(mock->relicName(*offer->relic).has_value());

        // Wrong relic rejected with NotOffered while staying in Phase::Chest
        CHECK_EQ(run.takeRelic(offer->id, "not_this_relic").code, sts::Error::NotOffered);
        CHECK_EQ(run.phase(), sts::Phase::Chest);

        // Claim offered relic
        const std::size_t relicsBefore = run.relics().size();
        CHECK_EQ(run.takeRelic(offer->id, *offer->relic).code, sts::Error::Ok);
        CHECK_EQ(run.phase(), sts::Phase::MapSelect);
        CHECK_FALSE(run.chestOffer().has_value());
        CHECK_EQ(run.relics().size(), relicsBefore + 1);
        CHECK_EQ(run.relics().back(), *offer->relic);

        // Duplicate submit with same nodeActionId returns Stale
        CHECK_EQ(run.takeRelic(offer->id, *offer->relic).code, sts::Error::Stale);
        CHECK_EQ(run.skipChest(offer->id).code, sts::Error::Stale);
        CHECK_EQ(run.relics().size(), relicsBefore + 1);
    }

    // 3. skipChest completes node without adding relic; duplicate skipChest returns Stale
    {
        sts::RunState run(*mock);
        CHECK_EQ(run.startRun("hayek", 17).code, sts::Error::Ok);
        int row1Chest = -1;
        for (int id : run.reachableNodes()) {
            if (run.map()[id].kind == sts::NodeKind::Chest) {
                row1Chest = id;
                break;
            }
        }
        CHECK_NE(row1Chest, -1);
        if (row1Chest != -1) {
            const auto relicsBefore = run.relics();
            CHECK_EQ(run.enterNode(row1Chest).code, sts::Error::Ok);
            const auto offer = run.chestOffer();
            CHECK_TRUE(offer.has_value());
            if (offer) {
                CHECK_EQ(run.skipChest(offer->id).code, sts::Error::Ok);
                CHECK_EQ(run.phase(), sts::Phase::MapSelect);
                CHECK_TRUE(run.relics() == relicsBefore);
                CHECK_EQ(run.skipChest(offer->id).code, sts::Error::Stale);
            }
        }
    }

    // 4. Already owning 2 of 3 chest relics -> chestOffer must offer ONLY the remaining 1
    //    Already owning all 3 chest relics -> chestOffer has nullopt relic and skips safely
    std::uint32_t chestSeed = 0;
    int r1Node = -1;
    int r2Chest = -1;
    CHECK_TRUE(findRow2ChestPath(chestSeed, r1Node, r2Chest));
    if (r2Chest == -1)
        return;

    const auto hayek = mock->characters().front();
    {
        sts::RunState run(*mock);
        sts::RunSnapshot snap;
        snap.version = 1;
        snap.character = "hayek";
        snap.hp = 80;
        snap.maxHp = 80;
        snap.deck = hayek.deck;
        snap.relics = {"veteran_gloves", "iron_wall", "poison_coating"};
        snap.mapSeed = chestSeed;
        snap.currentNode = r1Node;
        snap.visitedNodes = {0, r1Node};
        CHECK_EQ(run.restore(snap), sts::SaveStatus::Ok);
        CHECK_EQ(run.enterNode(r2Chest).code, sts::Error::Ok);
        const auto offer = run.chestOffer();
        CHECK_TRUE(offer.has_value() && offer->relic.has_value());
        if (offer && offer->relic) {
            CHECK_EQ(*offer->relic, "relic_ember");
        }
    }
    {
        sts::RunState run(*mock);
        sts::RunSnapshot snap;
        snap.version = 1;
        snap.character = "hayek";
        snap.hp = 80;
        snap.maxHp = 80;
        snap.deck = hayek.deck;
        snap.relics = {"veteran_gloves", "iron_wall", "poison_coating", "embers"};
        snap.mapSeed = chestSeed;
        snap.currentNode = r1Node;
        snap.visitedNodes = {0, r1Node};
        CHECK_EQ(run.restore(snap), sts::SaveStatus::Ok);
        CHECK_EQ(run.enterNode(r2Chest).code, sts::Error::Ok);
        CHECK_EQ(run.phase(), sts::Phase::Chest);
        const auto offer = run.chestOffer();
        CHECK_TRUE(offer.has_value());
        if (offer) {
            CHECK_FALSE(offer->relic.has_value());
            CHECK_EQ(run.takeRelic(offer->id, "iron_wall").code, sts::Error::NotOffered);
            CHECK_EQ(run.skipChest(offer->id).code, sts::Error::Ok);
            CHECK_EQ(run.phase(), sts::Phase::MapSelect);
            CHECK_EQ(run.relics().size(), 4);
        }
    }
}

// ===========================================================================
// S6 (Issue #13 regression: abandonBattle & shared MockGameData cross-run)
// ===========================================================================
void testS6_Issue13AbandonBattleAndCrossRunIsolation() {
    auto sharedMock = sts::makeMock();

    auto firstFightOf = [](const sts::RunState& run) -> int {
        for (int id : run.reachableNodes()) {
            if (isBattleKind(run.map()[id].kind))
                return id;
        }
        return -1;
    };

    // 1. Run A starts Battle A (unsettled)
    sts::RunState runA(*sharedMock);
    CHECK_EQ(runA.startRun("hayek", 21).code, sts::Error::Ok);
    const int fightA = firstFightOf(runA);
    CHECK_NE(fightA, -1);
    if (fightA == -1)
        return;
    CHECK_EQ(runA.enterNode(fightA).code, sts::Error::Ok);
    const auto inputA = runA.battleInput();
    CHECK_TRUE(inputA.has_value());
    if (!inputA)
        return;
    CHECK_EQ(sharedMock->beginBattle(*inputA).code, sts::Error::Ok);

    const std::uint64_t battleIdA = inputA->battleId;
    const auto viewA = sharedMock->battleView();
    const std::uint64_t revA = viewA.revision;
    CHECK_FALSE(viewA.hand.empty());
    const std::uint64_t cardInstA = viewA.hand.empty() ? 0u : viewA.hand.front().instance;

    // 2. Abandon Battle A explicitly, then create Run B on SAME MockGameData
    CHECK_EQ(sharedMock->abandonBattle(battleIdA).code, sts::Error::Ok);

    sts::RunState runB(*sharedMock);
    CHECK_EQ(runB.startRun("lainly", 22).code, sts::Error::Ok);
    const int fightB = firstFightOf(runB);
    CHECK_NE(fightB, -1);
    if (fightB == -1)
        return;
    CHECK_EQ(runB.enterNode(fightB).code, sts::Error::Ok);
    const auto inputB = runB.battleInput();
    CHECK_TRUE(inputB.has_value());
    if (!inputB)
        return;

    // Issue #13 core check: beginBattle must return Ok with fresh battleIdB != battleIdA
    CHECK_EQ(sharedMock->beginBattle(*inputB).code, sts::Error::Ok);
    const std::uint64_t battleIdB = inputB->battleId;
    CHECK_NE(battleIdB, battleIdA);

    const auto viewBBefore = sharedMock->battleView();
    CHECK_EQ(viewBBefore.battleId, battleIdB);

    // 3. Replaying Battle A's playCard / endTurn returns Stale and leaves Battle B intact
    CHECK_EQ(sharedMock->playCard(battleIdA, revA, cardInstA, 1).code, sts::Error::Stale);
    CHECK_EQ(sharedMock->endTurn(battleIdA, revA).code, sts::Error::Stale);

    const auto viewBAfterStale = sharedMock->battleView();
    CHECK_EQ(viewBAfterStale.battleId, battleIdB);
    CHECK_EQ(viewBAfterStale.revision, viewBBefore.revision);
    CHECK_EQ(viewBAfterStale.turn, viewBBefore.turn);
    CHECK_EQ(viewBAfterStale.energy, viewBBefore.energy);
    CHECK_EQ(viewBAfterStale.player.hp, viewBBefore.player.hp);
    CHECK_EQ(viewBAfterStale.hand.size(), viewBBefore.hand.size());

    // 4. Late abandonBattle(battleIdA) must return Stale and NOT kill Battle B
    CHECK_EQ(sharedMock->abandonBattle(battleIdA).code, sts::Error::Stale);
    CHECK_EQ(sharedMock->battleView().battleId, battleIdB);
    CHECK_EQ(sharedMock->endTurn(battleIdB, viewBBefore.revision).code, sts::Error::Ok);
    CHECK_EQ(sharedMock->simulateWin().code, sts::Error::Ok);
    CHECK_TRUE(sharedMock->outcome().has_value());
    if (sharedMock->outcome()) {
        CHECK_EQ(sharedMock->outcome()->battleId, battleIdB);
        CHECK_TRUE(sharedMock->outcome()->won);
    }

    // 5. Verify RunState destructor also cleans up an unsettled battle automatically
    {
        sts::RunState ephemeral(*sharedMock);
        CHECK_EQ(ephemeral.startRun("hayek", 23).code, sts::Error::Ok);
        const int f = firstFightOf(ephemeral);
        CHECK_NE(f, -1);
        if (f != -1) {
            CHECK_EQ(ephemeral.enterNode(f).code, sts::Error::Ok);
            CHECK_EQ(sharedMock->beginBattle(*ephemeral.battleInput()).code, sts::Error::Ok);
        }
    }
    sts::RunState runC(*sharedMock);
    CHECK_EQ(runC.startRun("hayek", 24).code, sts::Error::Ok);
    const int fightC = firstFightOf(runC);
    CHECK_NE(fightC, -1);
    if (fightC != -1) {
        CHECK_EQ(runC.enterNode(fightC).code, sts::Error::Ok);
        CHECK_EQ(sharedMock->beginBattle(*runC.battleInput()).code, sts::Error::Ok);
    }

    // 6. Cross-run failed beginBattle replay boundary:
    //    - Same-run retry control: failNextBegin() fails once, same-run retry returns Ok.
    //    - Cross-run boundary: Battle A fails beginBattle, Run A is destroyed, Run B is
    //      created on the same GameData; replaying A's failed BattleInput before B starts
    //      MUST return Stale, then B's own beginBattle returns Ok.
    {
        auto retryMock = sts::makeMock();

        // Same-run retry control
        {
            sts::RunState sameRun(*retryMock);
            CHECK_EQ(sameRun.startRun("hayek", 25).code, sts::Error::Ok);
            const int fSame = firstFightOf(sameRun);
            CHECK_NE(fSame, -1);
            if (fSame != -1) {
                CHECK_EQ(sameRun.enterNode(fSame).code, sts::Error::Ok);
                const auto sameInput = sameRun.battleInput();
                CHECK_TRUE(sameInput.has_value());
                if (sameInput) {
                    retryMock->failNextBegin();
                    CHECK_EQ(retryMock->beginBattle(*sameInput).code, sts::Error::BadResult);
                    CHECK_EQ(retryMock->beginBattle(*sameInput).code, sts::Error::Ok);
                }
            }
        }

        // Cross-run failed beginBattle replay must be rejected as Stale
        std::optional<sts::BattleInput> failedInputA;
        {
            sts::RunState oldRun(*retryMock);
            CHECK_EQ(oldRun.startRun("hayek", 26).code, sts::Error::Ok);
            const int fOld = firstFightOf(oldRun);
            CHECK_NE(fOld, -1);
            if (fOld != -1) {
                CHECK_EQ(oldRun.enterNode(fOld).code, sts::Error::Ok);
                failedInputA = oldRun.battleInput();
                CHECK_TRUE(failedInputA.has_value());
                if (failedInputA) {
                    retryMock->failNextBegin();
                    CHECK_EQ(retryMock->beginBattle(*failedInputA).code, sts::Error::BadResult);
                }
            }
        } // oldRun destroyed -> abandons its battleId

        sts::RunState newRunB(*retryMock);
        CHECK_EQ(newRunB.startRun("lainly", 27).code, sts::Error::Ok);
        const int fNewB = firstFightOf(newRunB);
        CHECK_NE(fNewB, -1);
        if (fNewB != -1) {
            CHECK_EQ(newRunB.enterNode(fNewB).code, sts::Error::Ok);
            const auto inputNewB = newRunB.battleInput();
            CHECK_TRUE(inputNewB.has_value() && failedInputA.has_value());
            if (inputNewB && failedInputA) {
                CHECK_EQ(retryMock->beginBattle(*failedInputA).code, sts::Error::Stale);
                CHECK_EQ(retryMock->beginBattle(*inputNewB).code, sts::Error::Ok);
            }
        }
    }
}

// ===========================================================================
// S7 (BattleEvent ordered stream, shield vs actual damage, 200-cap & gap)
// ===========================================================================
void testS7_BattleEventStreamCapAndCursorGap() {
    auto mock = sts::makeMock();
    sts::RunState run(*mock);
    CHECK_EQ(run.startRun("hayek", 31).code, sts::Error::Ok);

    int fightId = -1;
    for (int id : run.reachableNodes()) {
        if (isBattleKind(run.map()[id].kind)) {
            fightId = id;
            break;
        }
    }
    CHECK_NE(fightId, -1);
    if (fightId == -1)
        return;

    CHECK_EQ(run.enterNode(fightId).code, sts::Error::Ok);
    const auto inputA = run.battleInput();
    CHECK_TRUE(inputA.has_value());
    if (!inputA)
        return;
    CHECK_EQ(mock->beginBattle(*inputA).code, sts::Error::Ok);
    const std::uint64_t battleIdA = inputA->battleId;

    // 1. Initial pull from cursor 0: monotonic sequence aligned with BattleView::lastEventSeq
    const auto view1 = mock->battleView();
    const auto batch1 = mock->eventsAfter(battleIdA, 0);
    CHECK_EQ(batch1.code, sts::Error::Ok);
    CHECK_EQ(batch1.battleId, battleIdA);
    CHECK_EQ(batch1.revision, view1.revision);
    CHECK_FALSE(batch1.gap);
    CHECK_FALSE(batch1.events.empty());
    CHECK_EQ(batch1.firstAvailable, 1u);
    CHECK_EQ(batch1.nextCursor, view1.lastEventSeq);
    if (!batch1.events.empty()) {
        CHECK_EQ(batch1.events.front().sequence, 1u);
        CHECK_EQ(batch1.events.back().sequence, batch1.nextCursor);
        std::uint64_t prevSeq = 0;
        for (const auto& ev : batch1.events) {
            CHECK_TRUE(ev.sequence > prevSeq);
            CHECK_EQ(ev.battleId, battleIdA);
            CHECK_TRUE(ev.turn >= 1);
            CHECK_FALSE(ev.text.empty());
            prevSeq = ev.sequence;
        }
    }

    // 2. Polling with latest cursor returns empty events and Ok
    const auto batchEmpty = mock->eventsAfter(battleIdA, batch1.nextCursor);
    CHECK_EQ(batchEmpty.code, sts::Error::Ok);
    CHECK_FALSE(batchEmpty.gap);
    CHECK_TRUE(batchEmpty.events.empty());
    CHECK_EQ(batchEmpty.nextCursor, view1.lastEventSeq);

    // 3a. Shield absorption vs actual HP loss + non-empty detail (single hit 6)
    //     Incoming 6 * 1 = 6; temp block = 2, persistentBlock = 2 -> actual HP lost = 2.
    sts::MockCase shieldCase;
    shieldCase.energy = 3;
    shieldCase.block = 2;
    shieldCase.persistentBlock = 2;
    shieldCase.intent = sts::Intent{sts::IntentKind::Attack, 6, 1, 0, 0, {}};
    shieldCase.playerTurn = true;
    mock->setCase(shieldCase);

    const auto viewBeforeEnd = mock->battleView();
    const std::uint64_t cursorBeforeEnd = viewBeforeEnd.lastEventSeq;
    const int hpBeforeEnd = viewBeforeEnd.player.hp;

    CHECK_EQ(mock->endTurn(battleIdA, viewBeforeEnd.revision).code, sts::Error::Ok);
    const auto batchInc = mock->eventsAfter(battleIdA, cursorBeforeEnd);
    CHECK_EQ(batchInc.code, sts::Error::Ok);
    CHECK_FALSE(batchInc.gap);
    CHECK_FALSE(batchInc.events.empty());
    CHECK_EQ(batchInc.nextCursor, mock->battleView().lastEventSeq);

    bool sawTempShieldAbsorb = false;
    bool sawPersistentShieldAbsorb = false;
    bool sawActualDamage = false;
    std::uint64_t lastSeq = cursorBeforeEnd;
    for (const auto& ev : batchInc.events) {
        CHECK_TRUE(ev.sequence > lastSeq);
        lastSeq = ev.sequence;
        if (ev.kind == sts::EventKind::Block && ev.target == viewBeforeEnd.player.id && ev.value == -2 &&
            ev.before == 2 && ev.after == 0) {
            if (!sawTempShieldAbsorb) {
                sawTempShieldAbsorb = true;
            } else {
                sawPersistentShieldAbsorb = true;
            }
        }
        if (ev.kind == sts::EventKind::Damage && ev.target == viewBeforeEnd.player.id) {
            sawActualDamage = true;
            CHECK_EQ(ev.value, 2); // Actual HP lost = 6 - 2(temp) - 2(persistent)
            CHECK_EQ(ev.before, hpBeforeEnd);
            CHECK_EQ(ev.after, hpBeforeEnd - 2);
            CHECK_FALSE(ev.detail.empty());
        }
    }
    CHECK_TRUE(sawTempShieldAbsorb);
    CHECK_TRUE(sawPersistentShieldAbsorb);
    CHECK_TRUE(sawActualDamage);

    // 3b. Multi-hit 3x2 regression: 80 HP, 0 shield vs default slime (3x2) MUST emit
    //     two separate Damage events (80->77 and 77->74), never merged into one 6-dmg hit.
    {
        auto multiMock = sts::makeMock();
        sts::RunState mRun(*multiMock);
        CHECK_EQ(mRun.startRun("hayek", 33).code, sts::Error::Ok);
        int fId = -1;
        for (int id : mRun.reachableNodes()) {
            if (isBattleKind(mRun.map()[id].kind)) {
                fId = id;
                break;
            }
        }
        CHECK_NE(fId, -1);
        if (fId != -1) {
            CHECK_EQ(mRun.enterNode(fId).code, sts::Error::Ok);
            const auto mIn = mRun.battleInput();
            CHECK_TRUE(mIn.has_value());
            if (mIn) {
                CHECK_EQ(multiMock->beginBattle(*mIn).code, sts::Error::Ok);
                const auto v0 = multiMock->battleView();
                CHECK_EQ(v0.player.hp, 80);
                CHECK_EQ(v0.player.block, 0);
                const std::uint64_t c0 = v0.lastEventSeq;
                CHECK_EQ(multiMock->endTurn(mIn->battleId, v0.revision).code, sts::Error::Ok);
                const auto bMulti = multiMock->eventsAfter(mIn->battleId, c0);
                CHECK_EQ(bMulti.code, sts::Error::Ok);
                std::vector<sts::BattleEvent> dmgEvents;
                for (const auto& ev : bMulti.events) {
                    if (ev.kind == sts::EventKind::Damage && ev.target == v0.player.id) {
                        dmgEvents.push_back(ev);
                    }
                }
                CHECK_EQ(dmgEvents.size(), 2);
                if (dmgEvents.size() == 2) {
                    CHECK_EQ(dmgEvents[0].value, 3);
                    CHECK_EQ(dmgEvents[0].before, 80);
                    CHECK_EQ(dmgEvents[0].after, 77);
                    CHECK_EQ(dmgEvents[1].value, 3);
                    CHECK_EQ(dmgEvents[1].before, 77);
                    CHECK_EQ(dmgEvents[1].after, 74);
                }
            }
        }
    }

    // 3c. TurnStart(2) ordering regression: initial 10 temp shield vs default slime (3x2)
    //     entering Turn 2 -> TurnStart(turn=2).sequence MUST be strictly < temp-shield
    //     clear Block(4->0).sequence.
    {
        auto ordMock = sts::makeMock();
        sts::RunState oRun(*ordMock);
        CHECK_EQ(oRun.startRun("hayek", 34).code, sts::Error::Ok);
        int fId = -1;
        for (int id : oRun.reachableNodes()) {
            if (isBattleKind(oRun.map()[id].kind)) {
                fId = id;
                break;
            }
        }
        CHECK_NE(fId, -1);
        if (fId != -1) {
            CHECK_EQ(oRun.enterNode(fId).code, sts::Error::Ok);
            const auto oIn = oRun.battleInput();
            CHECK_TRUE(oIn.has_value());
            if (oIn) {
                CHECK_EQ(ordMock->beginBattle(*oIn).code, sts::Error::Ok);
                sts::MockCase c10;
                c10.energy = 3;
                c10.block = 10;
                c10.persistentBlock = 0;
                c10.intent = sts::Intent{sts::IntentKind::Attack, 3, 2, 0, 0, {}};
                c10.playerTurn = true;
                ordMock->setCase(c10);

                const auto v0 = ordMock->battleView();
                const std::uint64_t c0 = v0.lastEventSeq;
                CHECK_EQ(ordMock->endTurn(oIn->battleId, v0.revision).code, sts::Error::Ok);
                const auto bOrd = ordMock->eventsAfter(oIn->battleId, c0);
                CHECK_EQ(bOrd.code, sts::Error::Ok);

                std::uint64_t turn2StartSeq = 0;
                std::uint64_t shieldClearSeq = 0;
                for (const auto& ev : bOrd.events) {
                    if (ev.kind == sts::EventKind::TurnStart && ev.turn == 2) {
                        turn2StartSeq = ev.sequence;
                    }
                    if (ev.kind == sts::EventKind::Block && ev.target == v0.player.id && ev.before == 4 &&
                        ev.after == 0 && ev.value == -4) {
                        shieldClearSeq = ev.sequence;
                    }
                }
                CHECK_TRUE(turn2StartSeq > 0u);
                CHECK_TRUE(shieldClearSeq > 0u);
                CHECK_TRUE(turn2StartSeq < shieldClearSeq);
            }
        }
    }

    // 4. Cross-battle query with old battleId returns Stale (battle switched) and empty events
    CHECK_EQ(mock->abandonBattle(battleIdA).code, sts::Error::Ok);
    sts::RunState runB(*mock);
    CHECK_EQ(runB.startRun("hayek", 32).code, sts::Error::Ok);
    int fightB = -1;
    for (int id : runB.reachableNodes()) {
        if (isBattleKind(runB.map()[id].kind)) {
            fightB = id;
            break;
        }
    }
    CHECK_NE(fightB, -1);
    if (fightB == -1)
        return;
    CHECK_EQ(runB.enterNode(fightB).code, sts::Error::Ok);
    const auto inputB = runB.battleInput();
    CHECK_TRUE(inputB.has_value());
    if (!inputB)
        return;
    CHECK_EQ(mock->beginBattle(*inputB).code, sts::Error::Ok);
    const std::uint64_t battleIdB = inputB->battleId;
    CHECK_NE(battleIdB, battleIdA);

    const auto crossBatch = mock->eventsAfter(battleIdA, 0);
    CHECK_EQ(crossBatch.code, sts::Error::Stale);
    CHECK_EQ(crossBatch.battleId, battleIdB);
    CHECK_TRUE(crossBatch.events.empty());

    // 5. >200 events ring-buffer cap (<= 200) and expired cursor gap detection
    for (int i = 0; i < 210; ++i) {
        mock->setCase(sts::MockCase{});
    }
    const auto viewOver = mock->battleView();
    CHECK_TRUE(viewOver.lastEventSeq > 200u);

    // Expired cursor 0 -> gap = true, full 200-event retained window
    const auto gapFromZero = mock->eventsAfter(battleIdB, 0);
    CHECK_EQ(gapFromZero.code, sts::Error::Ok);
    CHECK_TRUE(gapFromZero.gap);
    CHECK_EQ(gapFromZero.events.size(), 200);
    CHECK_EQ(gapFromZero.nextCursor, viewOver.lastEventSeq);
    CHECK_TRUE(gapFromZero.firstAvailable > 1u);
    CHECK_EQ(gapFromZero.nextCursor - gapFromZero.firstAvailable + 1u, 200u);
    if (gapFromZero.events.size() == 200) {
        CHECK_EQ(gapFromZero.events.front().sequence, gapFromZero.firstAvailable);
        CHECK_EQ(gapFromZero.events.back().sequence, gapFromZero.nextCursor);
        for (std::size_t idx = 1; idx < gapFromZero.events.size(); ++idx) {
            CHECK_EQ(gapFromZero.events[idx].sequence, gapFromZero.events[idx - 1].sequence + 1u);
        }
    }

    // Expired cursor (firstAvailable - 2) -> gap = true
    if (gapFromZero.firstAvailable >= 2u) {
        const auto gapExpired = mock->eventsAfter(battleIdB, gapFromZero.firstAvailable - 2u);
        CHECK_EQ(gapExpired.code, sts::Error::Ok);
        CHECK_TRUE(gapExpired.gap);
        CHECK_EQ(gapExpired.events.size(), 200);
    }

    // Exact retention boundary (firstAvailable - 1) -> gap = false, all 200 events delivered
    const auto boundaryNoGap = mock->eventsAfter(battleIdB, gapFromZero.firstAvailable - 1u);
    CHECK_EQ(boundaryNoGap.code, sts::Error::Ok);
    CHECK_FALSE(boundaryNoGap.gap);
    CHECK_EQ(boundaryNoGap.events.size(), 200);

    // Up-to-date cursor -> gap = false, 0 events; 1 new event -> incremental delta of 1
    const auto caughtUp = mock->eventsAfter(battleIdB, gapFromZero.nextCursor);
    CHECK_EQ(caughtUp.code, sts::Error::Ok);
    CHECK_FALSE(caughtUp.gap);
    CHECK_TRUE(caughtUp.events.empty());

    mock->setCase(sts::MockCase{});
    const auto deltaOne = mock->eventsAfter(battleIdB, caughtUp.nextCursor);
    CHECK_EQ(deltaOne.code, sts::Error::Ok);
    CHECK_FALSE(deltaOne.gap);
    CHECK_EQ(deltaOne.events.size(), 1);
    if (deltaOne.events.size() == 1) {
        CHECK_EQ(deltaOne.events[0].sequence, caughtUp.nextCursor + 1u);
    }
}

// ===========================================================================
// S11: Solo backpack, v1 compatibility and consistent battle entry.
// ===========================================================================
void testS11_Backpack() {
    TempDirGuard temp("backpack");
    const auto file = temp.path() / "slot.json";
    sts::SaveManager slot(file);
    auto data = sts::makeBattleGameData();
    sts::RunState run(*data);
    std::uint32_t seed = 0;
    std::vector<int> path;
    CHECK_TRUE(findChestThreeBattlesRestPath(seed, path));
    CHECK_TRUE(run.startRun("hayek", seed).code == sts::Error::Ok);
    CHECK_TRUE(run.stock() == sts::potions::initial);
    CHECK_TRUE(run.drink(0).code == sts::Error::NotOffered);
    CHECK_TRUE(run.drink(-1).code == sts::Error::NotOffered);
    CHECK_TRUE(run.drink(1).code == sts::Error::Ok);
    CHECK_EQ(run.hp(), 85);
    CHECK_TRUE(run.drink(1).code == sts::Error::NotOffered);
    CHECK_TRUE(run.enterNode(path[0]).code == sts::Error::Ok);
    CHECK_TRUE(run.drink(0).code == sts::Error::WrongPhase);
    const auto id = run.chestOffer()->id;
    CHECK_TRUE(run.refill(id, 2).code == sts::Error::NotOffered);
    CHECK_TRUE(run.refill(id, 1).code == sts::Error::Ok);
    CHECK_TRUE(run.skipChest(id).code == sts::Error::Stale);
    CHECK_TRUE(run.refill(id, 1).code == sts::Error::Stale);
    CHECK_TRUE(run.drink(1).code == sts::Error::Ok);
    auto snapshot = run.checkpoint().value();
    snapshot.hp = 84;
    CHECK_TRUE(slot.save(snapshot) == sts::SaveStatus::Ok);
    const auto loaded = slot.load();
    CHECK_TRUE(loaded.status == sts::SaveStatus::Ok);
    sts::RunState resumed(*data);
    CHECK_TRUE(resumed.restore(loaded.snapshot.value()) == sts::SaveStatus::Ok);
    CHECK_EQ(resumed.stock()[1], 0);
    CHECK_EQ(resumed.character()->maxHp, 90);
    CHECK_TRUE(resumed.drink(0).code == sts::Error::Ok);
    CHECK_EQ(resumed.hp(), 90);
    CHECK_EQ(resumed.stock()[0], 0);
    // A damaged slot must not replace the active map and fail only at the next battle.
    auto zero = snapshot;
    zero.stock = sts::potions::initial;
    zero.vigorUsed = 0;
    zero.hp = 52;
    zero.maxHp = 80;
    for (int wrong : {79, 85, 95, 1000001}) {
        auto damaged = zero;
        damaged.maxHp = wrong;
        CHECK_TRUE(slot.save(damaged) == sts::SaveStatus::Ok);
        const auto parsed = slot.load();
        CHECK_TRUE(parsed.snapshot.has_value());
        CHECK_TRUE(resumed.restore(parsed.snapshot.value()) == sts::SaveStatus::Corrupt);
        CHECK_EQ(resumed.hp(), 90);
        CHECK_EQ(resumed.character()->maxHp, 90);
        CHECK_EQ(resumed.stock()[1], 0);
        CHECK_EQ(resumed.currentNode(), path[0]);
    }
    auto missingBottle = zero;
    missingBottle.stock[1] = 0;
    CHECK_TRUE(resumed.restore(missingBottle) == sts::SaveStatus::Corrupt);

    // Both pre-backpack v1 records and current records must reach a real fight.
    for (int doses : {0, 1}) {
        auto valid = zero;
        valid.vigorUsed = doses;
        valid.stock[1] = 1 - doses;
        valid.maxHp = 80 + doses * 5;
        auto catalog = sts::makeBattleGameData();
        sts::RunState example(*catalog);
        CHECK_TRUE(example.restore(valid) == sts::SaveStatus::Ok);
        CHECK_TRUE(example.enterNode(path[1]).code == sts::Error::Ok);
        CHECK_TRUE(catalog->beginBattle(example.battleInput().value()).code == sts::Error::Ok);
        CHECK_EQ(catalog->battleView().player.maxHp, 80 + doses * 5);
        CHECK_EQ(catalog->battleView().player.hp, 52);
    }
    auto bad = snapshot;
    bad.stock[1] = 1; // Would require two different rewards from one chest.
    CHECK_TRUE(resumed.restore(bad) == sts::SaveStatus::Corrupt);
    bad = snapshot;
    bad.maxHp = 95;
    CHECK_TRUE(resumed.restore(bad) == sts::SaveStatus::Corrupt);
    CHECK_EQ(resumed.hp(), 90);
    for (auto values : {"[1,2]", "[-1,1,0]", "[0,3,0]", "[1,true,0]", "[0,0,6]"}) {
        writeRawFile(file, std::string("{\"version\":1,\"potions\":") + values + "}");
        CHECK_TRUE(slot.load().status == sts::SaveStatus::Corrupt);
    }
    const std::string oldSlot = "{\"version\":1,\"character\":\"hayek\",\"mapSeed\":" + std::to_string(seed) +
                                ",\"currentNode\":" + std::to_string(path[0]) + ",\"visitedNodes\":[0," +
                                std::to_string(path[0]) + "]";
    for (const std::string suffix : {"}", ",\"maxHp\":80}", ",\"maxHp\":95}"}) {
        writeRawFile(file, oldSlot + suffix);
        const auto legacy = slot.load();
        CHECK_TRUE(legacy.snapshot.has_value());
        CHECK_TRUE(legacy.snapshot.value().stock == sts::potions::initial);
        auto catalog = sts::makeBattleGameData();
        sts::RunState example(*catalog);
        if (suffix == ",\"maxHp\":95}") {
            CHECK_TRUE(example.restore(*legacy.snapshot) == sts::SaveStatus::Corrupt);
            continue;
        }
        CHECK_TRUE(example.restore(*legacy.snapshot) == sts::SaveStatus::Ok);
        CHECK_EQ(example.character()->maxHp, 80);
        CHECK_TRUE(example.enterNode(path[1]).code == sts::Error::Ok);
        CHECK_TRUE(catalog->beginBattle(example.battleInput().value()).code == sts::Error::Ok);
    }
    CHECK_TRUE(resumed.enterNode(path[1]).code == sts::Error::Ok);
    const auto input = resumed.battleInput().value();
    auto forged = input;
    forged.vigorUsed = 0;
    CHECK_TRUE(data->beginBattle(forged).code == sts::Error::BadCharacter);
    CHECK_TRUE(data->beginBattle(input).code == sts::Error::Ok);
    CHECK_EQ(data->battleView().player.maxHp, 90);
    CHECK_EQ(data->battleView().player.hp, 90);
    CHECK_TRUE(resumed.drink(1).code == sts::Error::WrongPhase);
    CHECK_TRUE(resumed.startRun("hayek", seed).code == sts::Error::Ok);
    CHECK_EQ(resumed.hp(), 80);
    CHECK_TRUE(resumed.stock() == sts::potions::initial);
    auto full = sts::potions::initial;
    CHECK_TRUE(sts::potions::refill(full, 0) && !sts::potions::refill(full, 0));
    int hp = 50, maxHp = 80;
    CHECK_TRUE(sts::potions::drink(full, 0, hp, maxHp));
    CHECK_EQ(hp, 62);
}

// S8: Restore against the production JSON-backed catalog.
void testS8_ProductionJsonCatalogRestore() {
    auto data = sts::makeBattleGameData();
    CHECK_TRUE(data != nullptr);
    if (!data)
        return;

    const auto characters = data->characters();
    CHECK_TRUE(!characters.empty());
    const auto heroIt = std::find_if(characters.begin(), characters.end(),
                                     [](const sts::Character& c) { return c.id == "hayek"; });
    CHECK_TRUE(heroIt != characters.end());
    if (heroIt == characters.end())
        return;

    // Build a structurally valid checkpoint that references real production IDs.
    sts::RunSnapshot saved;
    saved.version = 1;
    saved.character = heroIt->id;
    saved.hp = 57;
    saved.maxHp = heroIt->maxHp;
    saved.deck = heroIt->deck;
    saved.deck->push_back("strike"); // Simulate a card acquired during the run.
    saved.relics = heroIt->relics;
    saved.relics->push_back("iron_wall"); // Simulate a relic acquired during the run.
    saved.mapSeed = 7;
    saved.currentNode = 1;
    saved.visitedNodes = {0, 1};
    saved.rewardAppearCount["strike"] = 1;

    CHECK_TRUE(sts::validCheckpoint(saved));
    CHECK_TRUE(data->card("strike").has_value());
    CHECK_TRUE(data->relicName("iron_wall").has_value());

    // Restore using a second production GameData instance, not MockGameData.
    auto restoredData = sts::makeBattleGameData();
    sts::RunState restored(*restoredData);
    CHECK_EQ(restored.restore(saved), sts::SaveStatus::Ok);
    CHECK_TRUE(restored.character().has_value());
    if (restored.character())
        CHECK_EQ(restored.character()->id, "hayek");
    CHECK_EQ(restored.hp(), 57);
    if (restored.character())
        CHECK_EQ(restored.character()->maxHp, heroIt->maxHp);
    CHECK_TRUE(restored.deck() == *saved.deck);
    auto canonical = heroIt->relics;
    canonical.push_back("relic_iron_wall");
    CHECK_TRUE(restored.relics() == canonical);
    CHECK_TRUE(restored.checkpoint()->relics == canonical);
    CHECK_EQ(restored.currentNode(), 1);
    CHECK_TRUE(restored.visitedNodes() == saved.visitedNodes);
    CHECK_EQ(restored.appearances().at("strike"), 1u);

    const auto expectRejectedWithoutMutation = [&](const sts::RunSnapshot& invalid,
                                                   sts::SaveStatus expected = sts::SaveStatus::Incompatible) {
        sts::RunState live(*restoredData);
        CHECK_EQ(live.restore(saved), sts::SaveStatus::Ok);
        const auto oldCharacter = live.character();
        const auto oldDeck = live.deck();
        const auto oldRelics = live.relics();
        const auto oldHp = live.hp();
        const auto oldNode = live.currentNode();
        const auto oldVisited = live.visitedNodes();
        const auto oldAppearances = live.appearances();

        CHECK_EQ(live.restore(invalid), expected);
        CHECK_EQ(live.hp(), oldHp);
        CHECK_EQ(live.currentNode(), oldNode);
        CHECK_TRUE(live.visitedNodes() == oldVisited);
        CHECK_TRUE(live.deck() == oldDeck);
        CHECK_TRUE(live.relics() == oldRelics);
        CHECK_TRUE(live.appearances() == oldAppearances);
        CHECK_TRUE(live.character().has_value() == oldCharacter.has_value());
        if (oldCharacter && live.character()) {
            CHECK_EQ(live.character()->id, oldCharacter->id);
        }
    };

    {
        auto old = saved;
        old.character = "missing_production_character";
        old.rewardAppearCount["execute"] = 1; // belongs to the fallback hero
        old.deck.reset();
        CHECK_EQ(restored.restore(old), sts::SaveStatus::Ok);
        CHECK_EQ(restored.character()->id, characters.front().id);
        CHECK_TRUE(restored.deck() == characters.front().deck);
        CHECK_EQ(restored.appearances().at("execute"), 1u);
        old.deck = {"strike", "defend", "missing_production_card", "strike", "defend", "strike"};
        CHECK_EQ(restored.restore(old), sts::SaveStatus::Ok);
        CHECK_TRUE(restored.deck() ==
                   std::vector<sts::CardId>({"strike", "defend", "strike", "defend", "strike"}));
        old.deck->pop_back();
        expectRejectedWithoutMutation(old, sts::SaveStatus::Corrupt);
    }
    {
        auto foreign = saved;
        foreign.deck->push_back("spark");
        expectRejectedWithoutMutation(foreign);
    }
    {
        auto duplicate = saved;
        duplicate.relics->push_back("relic_iron_wall");
        expectRejectedWithoutMutation(duplicate);
    }
    {
        auto invalid = saved;
        invalid.relics->push_back("missing_production_relic");
        expectRejectedWithoutMutation(invalid);
    }
    {
        auto invalid = saved;
        invalid.rewardAppearCount["missing_production_card"] = 1;
        expectRejectedWithoutMutation(invalid);
    }
}

// ===========================================================================
// S9: Production catalog ID consistency across decks, relics and reward pools
// ===========================================================================
void testS9_ProductionCatalogRewardIdConsistency() {
    auto data = sts::makeBattleGameData();
    CHECK_TRUE(data != nullptr);
    if (!data)
        return;

    const auto characters = data->characters();
    CHECK_EQ(characters.size(), 2);
    if (characters.empty())
        return;

    for (const auto& character : characters) {
        CHECK_TRUE(!character.id.empty());
        CHECK_TRUE(character.maxHp > 0);
        CHECK_TRUE(!character.deck.empty());

        // Every initial-deck ID and starting relic must resolve in the same catalog.
        for (const auto& cardId : character.deck) {
            const auto card = data->card(cardId);
            CHECK_TRUE(card.has_value());
            if (card && card->pool != "common")
                CHECK_EQ(card->pool, character.id);
        }
        for (const auto& relicId : character.relics) {
            const auto name = data->relicName(relicId);
            CHECK_TRUE(name.has_value() && !name->empty());
        }

        const auto pools = data->rewardPools(character.id);
        CHECK_TRUE(!pools.common.empty());
        CHECK_TRUE(!pools.exclusive.empty());

        std::set<std::string> commonIds;
        std::set<std::string> exclusiveIds;
        for (const auto& cardId : pools.common) {
            CHECK_TRUE(commonIds.insert(cardId).second);
            const auto card = data->card(cardId);
            CHECK_TRUE(card.has_value());
            if (card)
                CHECK_EQ(card->pool, "common");
        }
        for (const auto& cardId : pools.exclusive) {
            CHECK_TRUE(exclusiveIds.insert(cardId).second);
            CHECK_TRUE(commonIds.count(cardId) == 0u);
            const auto card = data->card(cardId);
            CHECK_TRUE(card.has_value());
            if (card)
                CHECK_EQ(card->pool, character.id);
        }

        // Exercise the actual reward sampler over multiple deterministic seeds.
        for (std::uint32_t seed = 0; seed < 64; ++seed) {
            std::mt19937 rng(seed);
            const auto offer = sts::drawReward(pools, {}, rng);
            CHECK_EQ(offer.size(), 3u);
            std::set<std::string> offered;
            for (const auto& cardId : offer) {
                CHECK_TRUE(offered.insert(cardId).second);
                CHECK_TRUE(data->card(cardId).has_value());
                CHECK_TRUE(commonIds.count(cardId) == 1u || exclusiveIds.count(cardId) == 1u);
            }
        }

        // Cards reaching the two-copy cap must not be offered again.
        sts::Counts capped;
        for (const auto& cardId : pools.common)
            capped[cardId] = 2;
        for (const auto& cardId : pools.exclusive)
            capped[cardId] = 2;
        std::mt19937 cappedRng(9001u);
        CHECK_TRUE(sts::drawReward(pools, capped, cappedRng).empty());
    }

    // Unknown character IDs must not silently receive another character's pool.
    const auto unknown = data->rewardPools("missing_character");
    CHECK_TRUE(unknown.common.empty());
    CHECK_TRUE(unknown.exclusive.empty());
}

// ===========================================================================
// S10: Save slots must be regular files; never follow filesystem symlinks
// ===========================================================================
void testS10_RejectNonRegularSaveSlotTargets() {
    TempDirGuard temp("s10");
    sts::RunSnapshot snapshot;
    snapshot.version = 1;
    snapshot.character = "hayek";
    snapshot.hp = 60;
    snapshot.maxHp = 80;
    snapshot.mapSeed = 7;
    snapshot.currentNode = 1;
    snapshot.visitedNodes = {0, 1};

    const fs::path directoryPath = temp.path() / "directory-slot";
    std::error_code ec;
    fs::create_directory(directoryPath, ec);
    CHECK_FALSE(static_cast<bool>(ec));
    if (!ec) {
        const sts::SaveManager directorySlot(directoryPath);
        CHECK_EQ(directorySlot.load().status, sts::SaveStatus::IoError);
        CHECK_EQ(directorySlot.save(snapshot), sts::SaveStatus::IoError);
        CHECK_EQ(directorySlot.clearSlot(), sts::SaveStatus::IoError);
    }

#ifndef _WIN32
    // Symlink creation is permission-gated on Windows; exercise it on POSIX,
    // while the directory-target checks above remain cross-platform.
    const fs::path targetPath = temp.path() / "real-save.json";
    const fs::path linkPath = temp.path() / "linked-save.json";
    const sts::SaveManager targetSlot(targetPath);
    CHECK_EQ(targetSlot.save(snapshot), sts::SaveStatus::Ok);
    fs::create_symlink(targetPath, linkPath, ec);
    CHECK_FALSE(static_cast<bool>(ec));
    if (!ec) {
        const sts::SaveManager linkedSlot(linkPath);
        CHECK_EQ(linkedSlot.load().status, sts::SaveStatus::IoError);
        CHECK_EQ(linkedSlot.save(snapshot), sts::SaveStatus::IoError);
        CHECK_EQ(linkedSlot.clearSlot(), sts::SaveStatus::IoError);
        CHECK_EQ(targetSlot.load().status, sts::SaveStatus::Ok);
        fs::remove(linkPath, ec);
    }
#endif
}

} // namespace

void registerSaveRestTests() {
    sts_test::registerTest("S11", "Backpack, refill, legacy save and real battle bonus", &testS11_Backpack,
                           "S");
    sts_test::registerTest("S1",
                           "T28: SaveManager save/load round-trip and rewardAppearCount cap restoration",
                           &testS1_SaveLoadRoundTripAndRewardAppearCount, "S");
    sts_test::registerTest(
        "S2", "T29-T30/B20: missing/corrupt/incompatible saves, fallbacks, rejection & clearSlot",
        &testS2_CorruptIncompatibleFallbacksAndClearSlot, "S");
    sts_test::registerTest("S3",
                           "atomic save, failure retry idempotency, pre-Boss save & no battle checkpoint",
                           &testS3_AtomicSaveRetryAndBossBattleSaveRules, "S");
    sts_test::registerTest(
        "S4", "T36-T37/B23-B24: Rest heal/clamp, removeCardAt 10->9 / 5-card guard & anti-duplicate",
        &testS4_RestHealRemoveCardAndAntiDuplicate, "S");
    sts_test::registerTest(
        "S5", "Chest unowned relic offer, relicName, take/skip, Stale guard & all-owned fallback",
        &testS5_ChestRelicOfferSkipAndAllOwnedFallback, "S");
    sts_test::registerTest("S6",
                           "Issue #13 regression: abandonBattle & shared MockGameData cross-run isolation",
                           &testS6_Issue13AbandonBattleAndCrossRunIsolation, "S");
    sts_test::registerTest("S7", "BattleEvent ordered stream, shield vs damage detail, 200-cap & cursor gap",
                           &testS7_BattleEventStreamCapAndCursorGap, "S");
    sts_test::registerTest(
        "S8", "production JSON restore: fallback, filtered deck, canonical relics and atomic rejection",
        &testS8_ProductionJsonCatalogRestore, "S");
    sts_test::registerTest("S9", "production catalog deck/relic/reward ID consistency and reward sampling",
                           &testS9_ProductionCatalogRewardIdConsistency, "S");
    sts_test::registerTest("S10", "save slot regular-file policy and symlink rejection",
                           &testS10_RejectNonRegularSaveSlotTargets, "S");
}
