// Unit tests M1-M7 for MapGenerator and RunState map progression (Issue #7: T-CD-06).
// Pure C++17; zero Cocos2d-x dependencies.

#include "test_runner.h"

#include "adapters/MockGameData.h"
#include "adventure/MapGenerator.h"
#include "adventure/RunState.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

constexpr int kLanes = 5;
constexpr int kRows = 5;
constexpr int kStartId = 0;
constexpr int kBossId = 26;

constexpr int expectedNodeId(int row, int lane) {
    return 1 + kLanes * (row - 1) + lane;
}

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

// Find a valid path of 4 reachable Fight/Elite nodes across rows 1..4 on a generated map.
bool findFourBattlePath(const sts::Map& map, std::vector<int>& outPath) {
    outPath.clear();
    for (int n1 : map[kStartId].next) {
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
                    outPath = {n1, n2, n3, n4};
                    return true;
                }
            }
        }
    }
    return false;
}

void testM1_TopologyAndEndpoints() {
    const std::array<std::uint32_t, 4> seeds = {0u, 1u, 42u, 20261215u};
    for (std::uint32_t seed : seeds) {
        const sts::Map map = sts::MapGenerator::generate(seed);
        CHECK_EQ(map.size(), 27);

        // Start node (0)
        CHECK_EQ(map[kStartId].id, kStartId);
        CHECK_EQ(map[kStartId].row, 0);
        CHECK_EQ(map[kStartId].lane, -1);
        CHECK_EQ(map[kStartId].kind, sts::NodeKind::Start);
        std::vector<int> startNext = map[kStartId].next;
        std::sort(startNext.begin(), startNext.end());
        const std::vector<int> expectedRow1 = {1, 2, 3, 4, 5};
        CHECK_TRUE(startNext == expectedRow1);

        // Intermediate grid 5x5 (IDs 1..25)
        for (int row = 1; row <= kRows; ++row) {
            for (int lane = 0; lane < kLanes; ++lane) {
                const int id = expectedNodeId(row, lane);
                CHECK_EQ(map[id].id, id);
                CHECK_EQ(map[id].row, row);
                CHECK_EQ(map[id].lane, lane);
            }
        }

        // Row 5 (IDs 21..25) all connect exclusively to Boss (26)
        for (int id = 21; id <= 25; ++id) {
            CHECK_EQ(map[id].next.size(), 1);
            if (!map[id].next.empty()) {
                CHECK_EQ(map[id].next[0], kBossId);
            }
        }

        // Boss node (26)
        CHECK_EQ(map[kBossId].id, kBossId);
        CHECK_EQ(map[kBossId].row, 6);
        CHECK_EQ(map[kBossId].lane, -1);
        CHECK_EQ(map[kBossId].kind, sts::NodeKind::Boss);
        CHECK_TRUE(map[kBossId].next.empty());
    }
}

void testM2_Row1AndRow5Distribution() {
    std::array<int, kLanes> chestLaneHits{};
    for (std::uint32_t seed = 1; seed <= 1000; ++seed) {
        const sts::Map map = sts::MapGenerator::generate(seed);
        int row1Fights = 0;
        int row1Chests = 0;
        for (int lane = 0; lane < kLanes; ++lane) {
            const int id = expectedNodeId(1, lane);
            const sts::NodeKind kind = map[id].kind;
            if (kind == sts::NodeKind::Fight) {
                ++row1Fights;
            } else if (kind == sts::NodeKind::Chest) {
                ++row1Chests;
                ++chestLaneHits[static_cast<std::size_t>(lane)];
            } else {
                CHECK_MSG(false, "Row 1 contains invalid node kind at seed=" + std::to_string(seed));
            }
        }
        CHECK_MSG(row1Fights == 4, "Row 1 must have 4 Fight nodes, seed=" + std::to_string(seed));
        CHECK_MSG(row1Chests == 1, "Row 1 must have 1 Chest node, seed=" + std::to_string(seed));

        for (int lane = 0; lane < kLanes; ++lane) {
            const int id = expectedNodeId(5, lane);
            CHECK_MSG(map[id].kind == sts::NodeKind::Rest,
                      "Row 5 must be all Rest, seed=" + std::to_string(seed));
        }
    }

    // Verify row-1 chest is actually randomized across all 5 lanes.
    for (int lane = 0; lane < kLanes; ++lane) {
        CHECK_MSG(chestLaneHits[static_cast<std::size_t>(lane)] > 0,
                  "Row 1 chest never appeared in lane " + std::to_string(lane));
    }
}

void testM3_FourConstraintsOver1000Seeds() {
    for (std::uint32_t seed = 1; seed <= 1000; ++seed) {
        const sts::Map map = sts::MapGenerator::generate(seed);
        int totalElites = 0;
        int earlyRests = 0;
        std::array<int, kLanes> laneBattles{};

        for (int row = 1; row <= kRows; ++row) {
            for (int lane = 0; lane < kLanes; ++lane) {
                const int id = expectedNodeId(row, lane);
                const sts::NodeKind kind = map[id].kind;

                CHECK_MSG(kind != sts::NodeKind::Start && kind != sts::NodeKind::Boss,
                          "Intermediate grid has Start/Boss at seed=" + std::to_string(seed));

                if (kind == sts::NodeKind::Elite) {
                    ++totalElites;
                    CHECK_MSG(row == 3 || row == 4, "Elite outside rows 3-4 at seed=" + std::to_string(seed) +
                                                        " row=" + std::to_string(row));
                }
                if (isBattleKind(kind)) {
                    ++laneBattles[static_cast<std::size_t>(lane)];
                }
                if (row < 5 && kind == sts::NodeKind::Rest) {
                    ++earlyRests;
                }
            }
        }

        CHECK_MSG(totalElites <= 2, "Total elites > 2 at seed=" + std::to_string(seed) +
                                        " count=" + std::to_string(totalElites));
        CHECK_MSG(earlyRests <= 1, "Rests outside row 5 > 1 at seed=" + std::to_string(seed) +
                                       " count=" + std::to_string(earlyRests));
        for (int lane = 0; lane < kLanes; ++lane) {
            CHECK_MSG(laneBattles[static_cast<std::size_t>(lane)] >= 2,
                      "Lane battle count < 2 at seed=" + std::to_string(seed) +
                          " lane=" + std::to_string(lane) +
                          " battles=" + std::to_string(laneBattles[static_cast<std::size_t>(lane)]));
        }
    }
}

void testM4_VerticalAndLateralEdgeIntegrity() {
    for (std::uint32_t seed = 1; seed <= 1000; ++seed) {
        const sts::Map map = sts::MapGenerator::generate(seed);
        for (int row = 1; row <= 4; ++row) {
            for (int lane = 0; lane < kLanes; ++lane) {
                const int srcId = expectedNodeId(row, lane);
                const auto& next = map[srcId].next;
                const int verticalDst = expectedNodeId(row + 1, lane);

                // Mandatory vertical edge
                CHECK_MSG(std::find(next.begin(), next.end(), verticalDst) != next.end(),
                          "Missing vertical edge at seed=" + std::to_string(seed) +
                              " src=" + std::to_string(srcId));

                // Unique targets and strict bounds (row + 1, |dst.lane - lane| <= 1)
                std::set<int> seen;
                for (int dst : next) {
                    CHECK_MSG(seen.insert(dst).second, "Duplicate edge at seed=" + std::to_string(seed) +
                                                           " src=" + std::to_string(srcId));
                    CHECK_MSG(dst >= 1 && dst <= 25,
                              "Edge target out of intermediate range at seed=" + std::to_string(seed));
                    if (dst >= 1 && dst <= 25) {
                        CHECK_MSG(map[dst].row == row + 1,
                                  "Non-next-row edge at seed=" + std::to_string(seed) +
                                      " src=" + std::to_string(srcId) + " dst=" + std::to_string(dst));
                        const int laneDiff = std::abs(map[dst].lane - lane);
                        CHECK_MSG(laneDiff <= 1,
                                  "Lateral edge jumps >1 lane at seed=" + std::to_string(seed) +
                                      " src=" + std::to_string(srcId) + " dst=" + std::to_string(dst));
                    }
                }

                // Boundary lanes can have at most 2 outgoing edges (vertical + 1 adjacent)
                const std::size_t maxOut = (lane == 0 || lane == kLanes - 1) ? 2u : 3u;
                CHECK_MSG(next.size() >= 1 && next.size() <= maxOut,
                          "Outgoing degree out of bounds at seed=" + std::to_string(seed) +
                              " src=" + std::to_string(srcId));
            }
        }
    }
}

void testM5_LateralForkProbability40Percent() {
    std::uint64_t candidateLateralEdges = 0;
    std::uint64_t actualLateralEdges = 0;

    for (std::uint32_t seed = 1001; seed <= 2000; ++seed) {
        const sts::Map map = sts::MapGenerator::generate(seed);
        for (int row = 1; row <= 4; ++row) {
            for (int lane = 0; lane < kLanes; ++lane) {
                const int srcId = expectedNodeId(row, lane);
                if (lane > 0)
                    ++candidateLateralEdges;
                if (lane < kLanes - 1)
                    ++candidateLateralEdges;
                for (int dst : map[srcId].next) {
                    if (map[dst].lane != lane) {
                        ++actualLateralEdges;
                    }
                }
            }
        }
    }

    CHECK_EQ(candidateLateralEdges, 32000);
    const double ratio = static_cast<double>(actualLateralEdges) / static_cast<double>(candidateLateralEdges);
    std::cout << "  [INFO] M5 lateral forks: " << actualLateralEdges << " / " << candidateLateralEdges << " ("
              << std::fixed << std::setprecision(2) << (ratio * 100.0) << "%)\n";
    CHECK_IN_RANGE(ratio, 0.37, 0.43);
}

void testM6_SeedDeterminismAndDiversity() {
    const std::array<std::uint32_t, 4> seeds = {0u, 42u, 20261215u, 0xCAFEBABEu};
    for (std::uint32_t seed : seeds) {
        const sts::Map a = sts::MapGenerator::generate(seed);
        const sts::Map b = sts::MapGenerator::generate(seed);
        CHECK_MSG(mapsEqual(a, b), "Same seed produced different maps for seed=" + std::to_string(seed));
    }

    const sts::Map base = sts::MapGenerator::generate(100u);
    int differingMaps = 0;
    for (std::uint32_t seed = 101u; seed <= 120u; ++seed) {
        if (!mapsEqual(base, sts::MapGenerator::generate(seed))) {
            ++differingMaps;
        }
    }
    CHECK_TRUE(differingMaps > 0);
}

void testM7_RunStateMovementGuardsAndNodeTransitions() {
    auto mock = sts::makeMock();
    sts::RunState run(*mock);

    // Find a deterministic seed with a 4-battle path (rows 1..4) so we can also
    // reach row 4 and test entering a reachable Rest node on row 5.
    std::uint32_t chosenSeed = 0;
    std::vector<int> battlePath;
    for (std::uint32_t seed = 1; seed <= 500; ++seed) {
        const sts::Map candidate = sts::MapGenerator::generate(seed);
        if (findFourBattlePath(candidate, battlePath)) {
            chosenSeed = seed;
            break;
        }
    }
    CHECK_TRUE(chosenSeed != 0);
    CHECK_EQ(battlePath.size(), 4);
    if (chosenSeed == 0 || battlePath.size() != 4)
        return;

    const sts::Result startRes = run.startRun("hayek", chosenSeed);
    CHECK_EQ(startRes.code, sts::Error::Ok);
    CHECK_EQ(run.phase(), sts::Phase::MapSelect);
    CHECK_EQ(run.currentNode(), kStartId);
    CHECK_TRUE(run.visitedNodes() == std::vector<int>({0}));
    std::vector<int> initialReachable = run.reachableNodes();
    std::sort(initialReachable.begin(), initialReachable.end());
    CHECK_TRUE(initialReachable == std::vector<int>({1, 2, 3, 4, 5}));

    // Illegal jumps from Start (0): self, skip-row, Boss, out-of-range
    for (int badId : {0, 6, 15, 26, -1, 99}) {
        const sts::Result r = run.enterNode(badId);
        CHECK_EQ(r.code, sts::Error::Unreachable);
        CHECK_FALSE(r.message.empty());
        CHECK_EQ(run.phase(), sts::Phase::MapSelect);
        CHECK_EQ(run.currentNode(), kStartId);
        CHECK_TRUE(run.visitedNodes() == std::vector<int>({0}));
        CHECK_EQ(run.reachableNodes().size(), 5);
    }

    // M2-W3 formal Chest entry: row 1 always has 1 reachable Chest node.
    // Verify entering it on an independent RunState transitions into Phase::Chest
    // and rejects double-click enterNode during Phase::Chest.
    int row1ChestId = -1;
    for (int id = 1; id <= 5; ++id) {
        if (run.map()[id].kind == sts::NodeKind::Chest) {
            row1ChestId = id;
            break;
        }
    }
    CHECK_NE(row1ChestId, -1);
    if (row1ChestId != -1) {
        auto chestMock = sts::makeMock();
        sts::RunState chestRun(*chestMock);
        CHECK_EQ(chestRun.startRun("hayek", chosenSeed).code, sts::Error::Ok);
        const sts::Result chestRes = chestRun.enterNode(row1ChestId);
        CHECK_EQ(chestRes.code, sts::Error::Ok);
        CHECK_EQ(chestRun.phase(), sts::Phase::Chest);
        CHECK_EQ(chestRun.currentNode(), row1ChestId);
        CHECK_TRUE(chestRun.visitedNodes() == std::vector<int>({0, row1ChestId}));
        CHECK_TRUE(chestRun.reachableNodes().empty());
        CHECK_NE(chestRun.nodeActionId(), 0u);
        CHECK_TRUE(chestRun.chestOffer().has_value());

        // Anti-double-click guard while already inside Chest
        const sts::Result dupChestClick = chestRun.enterNode(row1ChestId);
        CHECK_EQ(dupChestClick.code, sts::Error::WrongPhase);
        CHECK_EQ(chestRun.phase(), sts::Phase::Chest);
        CHECK_EQ(chestRun.currentNode(), row1ChestId);
        CHECK_TRUE(chestRun.visitedNodes() == std::vector<int>({0, row1ChestId}));
    }

    // Legal move to row 1 Fight node + double-click guard
    const int n1 = battlePath[0];
    const sts::Result enter1 = run.enterNode(n1);
    CHECK_EQ(enter1.code, sts::Error::Ok);
    CHECK_EQ(run.phase(), sts::Phase::Battle);
    CHECK_EQ(run.currentNode(), n1);
    CHECK_TRUE(run.visitedNodes() == std::vector<int>({0, n1}));
    CHECK_TRUE(run.reachableNodes().empty());
    CHECK_TRUE(run.battleInput().has_value());

    // Rapid second click on same node or another node during Battle must not advance
    {
        const sts::Result dupClick = run.enterNode(n1);
        CHECK_EQ(dupClick.code, sts::Error::WrongPhase);
        CHECK_EQ(run.phase(), sts::Phase::Battle);
        CHECK_EQ(run.currentNode(), n1);
        CHECK_TRUE(run.visitedNodes() == std::vector<int>({0, n1}));
    }

    // Helper to finish current battle and skip reward cleanly
    auto winAndSkip = [&]() {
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
        CHECK_EQ(run.phase(), sts::Phase::Reward);
        const auto offer = run.currentOffer();
        CHECK_TRUE(offer.has_value());
        if (!offer)
            return;
        CHECK_EQ(run.skipReward(offer->id).code, sts::Error::Ok);
        CHECK_EQ(run.phase(), sts::Phase::MapSelect);
    };

    winAndSkip();

    // From row 1 (n1): backward (0), self (n1), same-row sibling, skip-row (row 3) must fail
    const int sameRowSibling = (n1 == 1) ? 2 : 1;
    const int skipRowNode = expectedNodeId(3, run.map()[n1].lane);
    const auto reachableAtN1 = run.reachableNodes();
    const auto visitedAtN1 = run.visitedNodes();
    for (int badId : {0, n1, sameRowSibling, skipRowNode, kBossId}) {
        const sts::Result r = run.enterNode(badId);
        CHECK_EQ(r.code, sts::Error::Unreachable);
        CHECK_EQ(run.phase(), sts::Phase::MapSelect);
        CHECK_EQ(run.currentNode(), n1);
        CHECK_TRUE(run.visitedNodes() == visitedAtN1);
        CHECK_TRUE(run.reachableNodes() == reachableAtN1);
    }

    // Advance through rows 2, 3, 4 battle nodes to reach row 4
    for (std::size_t idx = 1; idx < battlePath.size(); ++idx) {
        const int nextBattle = battlePath[idx];
        CHECK_EQ(run.enterNode(nextBattle).code, sts::Error::Ok);
        CHECK_EQ(run.currentNode(), nextBattle);
        winAndSkip();
    }

    // At row 4, all reachable next nodes are on row 5 (Rest nodes).
    // M2-W3 formal Rest entry: transitions into Phase::Rest and blocks double-click.
    const auto reachableAtRow4 = run.reachableNodes();
    const auto visitedAtRow4 = run.visitedNodes();
    CHECK_FALSE(reachableAtRow4.empty());
    if (!reachableAtRow4.empty()) {
        const int restId = reachableAtRow4.front();
        CHECK_EQ(run.map()[restId].kind, sts::NodeKind::Rest);
        const sts::Result restRes = run.enterNode(restId);
        CHECK_EQ(restRes.code, sts::Error::Ok);
        CHECK_EQ(run.phase(), sts::Phase::Rest);
        CHECK_EQ(run.currentNode(), restId);
        auto expectedVisited = visitedAtRow4;
        expectedVisited.push_back(restId);
        CHECK_TRUE(run.visitedNodes() == expectedVisited);
        CHECK_TRUE(run.reachableNodes().empty());
        CHECK_NE(run.nodeActionId(), 0u);

        // Anti-double-click guard while already inside Rest
        const sts::Result dupRestClick = run.enterNode(restId);
        CHECK_EQ(dupRestClick.code, sts::Error::WrongPhase);
        CHECK_EQ(run.phase(), sts::Phase::Rest);
        CHECK_EQ(run.currentNode(), restId);
        CHECK_TRUE(run.visitedNodes() == expectedVisited);
    }
}

} // namespace

void registerMapGeneratorTests() {
    sts_test::registerTest("M1", "27-node topology, IDs, start/row5/boss edges", &testM1_TopologyAndEndpoints,
                           "M");
    sts_test::registerTest("M2", "1000 seeds: row 1 is 4 Fight + 1 Chest, row 5 is 5 Rest",
                           &testM2_Row1AndRow5Distribution, "M");
    sts_test::registerTest("M3", "1000 seeds: all 4 generation constraints 100% satisfied",
                           &testM3_FourConstraintsOver1000Seeds, "M");
    sts_test::registerTest("M4", "1000 seeds: vertical edges mandatory and lateral edges in-bounds",
                           &testM4_VerticalAndLateralEdgeIntegrity, "M");
    sts_test::registerTest("M5", "1000 seeds (32000 candidates): lateral fork ratio in [37%, 43%]",
                           &testM5_LateralForkProbability40Percent, "M");
    sts_test::registerTest("M6", "same-seed determinism and cross-seed diversity",
                           &testM6_SeedDeterminismAndDiversity, "M");
    sts_test::registerTest("M7",
                           "RunState legal/illegal moves, anti-double-click, M2-W3 Chest/Rest transitions",
                           &testM7_RunStateMovementGuardsAndNodeTransitions, "M");
}
