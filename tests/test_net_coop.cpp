// Unit tests N1-N7 for LAN two-player co-op CoopSession and NetProtocol
// (Issues #16, #21). Pure C++17 + WinSock2 loopback; zero Cocos2d-x dependencies.

#include "test_runner.h"

#include "adapters/MockGameData.h"
#include "adventure/RunState.h"
#include "adventure/SaveManager.h"
#include "net/CoopSession.h"
#include "net/NetProtocol.h"
#include "net/TcpClient.h"
#include "net/TcpServer.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace net = sts::net;

// Custom GameData catalog wrapping MockGameData for deterministic co-op tests.
class CoopCatalog final : public sts::GameData {
public:
    CoopCatalog() : base_(sts::makeMock()), chars_(base_->characters()) {}

    void setCharacters(std::vector<sts::Character> custom) {
        chars_ = std::move(custom);
    }

    std::vector<sts::Character> characters() const override { return chars_; }
    std::optional<sts::Card> card(const sts::CardId& id) const override { return base_->card(id); }
    sts::Pools rewardPools(const std::string& id) const override { return base_->rewardPools(id); }
    sts::Result beginBattle(const sts::BattleInput& in) override { return base_->beginBattle(in); }
    sts::BattleView battleView() const override { return base_->battleView(); }
    sts::Result playCard(std::uint64_t b, std::uint64_t r, std::uint64_t inst,
                         std::optional<int> target) override {
        return base_->playCard(b, r, inst, target);
    }
    sts::Result endTurn(std::uint64_t b, std::uint64_t r) override { return base_->endTurn(b, r); }
    std::optional<sts::BattleResult> outcome() const override { return base_->outcome(); }

private:
    std::unique_ptr<sts::MockGameData> base_;
    std::vector<sts::Character> chars_;
};

// Scoped temporary directory under system temp path; never writes inside repo.
class TempDirGuard {
public:
    explicit TempDirGuard(const std::string& tag) {
        static std::atomic<std::uint64_t> serial{0};
        const auto tick = static_cast<std::uint64_t>(
            std::chrono::steady_clock::now().time_since_epoch().count());
        dir_ = fs::temp_directory_path() /
               ("projectSTS_w3_net_" + tag + "_" + std::to_string(tick) + "_" +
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

// RAII guard switching process current working directory and unconditionally
// restoring the original working directory on scope exit.
class ScopedCurrentPath {
public:
    explicit ScopedCurrentPath(const fs::path& targetDir) {
        std::error_code ec;
        original_ = fs::current_path(ec);
        if (!ec) {
            fs::current_path(targetDir, ec);
            switched_ = !ec;
        }
    }

    ~ScopedCurrentPath() {
        if (switched_) {
            std::error_code ec;
            fs::current_path(original_, ec);
        }
    }

    ScopedCurrentPath(const ScopedCurrentPath&) = delete;
    ScopedCurrentPath& operator=(const ScopedCurrentPath&) = delete;

    bool ok() const { return switched_; }

private:
    fs::path original_;
    bool switched_ = false;
};

std::string readRawFile(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)),
                       std::istreambuf_iterator<char>());
}

bool unitsEqual(const sts::Unit& a, const sts::Unit& b) {
    return a.id == b.id && a.hp == b.hp && a.maxHp == b.maxHp &&
           a.block == b.block && a.persistentBlock == b.persistentBlock &&
           a.name == b.name && a.statuses == b.statuses;
}

bool playersEqual(const net::CoopPlayer& a, const net::CoopPlayer& b) {
    if (a.characterId != b.characterId || !unitsEqual(a.unit, b.unit) ||
        a.isDead != b.isDead || a.energy != b.energy ||
        a.drawCount != b.drawCount || a.discardCount != b.discardCount ||
        a.exhaustCount != b.exhaustCount || a.relics != b.relics ||
        a.hand.size() != b.hand.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.hand.size(); ++i) {
        if (a.hand[i].instance != b.hand[i].instance || a.hand[i].card != b.hand[i].card) {
            return false;
        }
    }
    return true;
}

bool snapshotsEqual(const net::CoopSnapshot& a, const net::CoopSnapshot& b) {
    if (a.battleId != b.battleId || a.revision != b.revision || a.seed != b.seed ||
        a.round != b.round || a.activeSlot != b.activeSlot || a.won != b.won ||
        !playersEqual(a.players[0], b.players[0]) ||
        !playersEqual(a.players[1], b.players[1]) ||
        !unitsEqual(a.enemy, b.enemy) ||
        a.enemies.size() != b.enemies.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.enemies.size(); ++i) {
        if (!unitsEqual(a.enemies[i], b.enemies[i])) {
            return false;
        }
    }
    return true;
}

bool eventsEqual(const std::vector<net::CoopEvent>& a, const std::vector<net::CoopEvent>& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].kind != b[i].kind || a[i].source != b[i].source ||
            a[i].target != b[i].target || a[i].amount != b[i].amount ||
            a[i].absorbed != b[i].absorbed || a[i].detail != b[i].detail) {
            return false;
        }
    }
    return true;
}

// Harness managing host & guest CoopSession over real 127.0.0.1 loopback sockets
// with an injectable monotonic clock.
struct CoopPair {
    std::unique_ptr<sts::MockGameData> defaultData;
    const sts::GameData& catalog;
    std::uint64_t nowMs = 1000;
    net::CoopSession host;
    net::CoopSession guest;
    std::vector<net::CoopNotice> hostNotices;
    std::vector<net::CoopNotice> guestNotices;

    explicit CoopPair(const sts::GameData* customCatalog = nullptr, std::uint64_t timeoutMs = 5000)
        : defaultData(customCatalog ? nullptr : sts::makeMock()),
          catalog(customCatalog ? *customCatalog : static_cast<const sts::GameData&>(*defaultData)),
          host(catalog, [this]() { return nowMs; }, timeoutMs),
          guest(catalog, [this]() { return nowMs; }, timeoutMs) {}

    void pumpOnce() {
        for (auto& n : host.poll()) hostNotices.push_back(std::move(n));
        for (auto& n : guest.poll()) guestNotices.push_back(std::move(n));
    }

    template <typename Pred>
    bool pumpUntil(Pred&& pred, int maxMillis = 2000) {
        for (int i = 0; i < maxMillis; ++i) {
            pumpOnce();
            if (pred()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return pred();
    }

    bool connectAndReady(const std::string& hostChar, const std::string& guestChar) {
        if (host.host(0).code != sts::Error::Ok) return false;
        const std::uint16_t port = host.room().port;
        if (port == 0) return false;
        if (guest.join("127.0.0.1", port).code != sts::Error::Ok) return false;
        const bool linked = pumpUntil([&]() {
            return host.room().peerConnected && guest.room().peerConnected &&
                   host.room().phase == net::RoomPhase::Lobby &&
                   guest.room().phase == net::RoomPhase::Lobby;
        });
        if (!linked) return false;

        if (host.selectCharacter(hostChar).code != sts::Error::Ok) return false;
        if (guest.selectCharacter(guestChar).code != sts::Error::Ok) return false;
        if (!pumpUntil([&]() {
                return host.room().characters[0] == hostChar &&
                       host.room().characters[1] == guestChar &&
                       guest.room().characters[0] == hostChar &&
                       guest.room().characters[1] == guestChar;
            })) {
            return false;
        }

        if (host.ready(true).code != sts::Error::Ok) return false;
        if (guest.ready(true).code != sts::Error::Ok) return false;
        return pumpUntil([&]() {
            return host.room().ready[0] && host.room().ready[1] &&
                   guest.room().ready[0] && guest.room().ready[1];
        });
    }

    bool syncSnapshots() {
        return pumpUntil([&]() {
            return host.snapshot().has_value() && guest.snapshot().has_value() &&
                   host.snapshot()->battleId == guest.snapshot()->battleId &&
                   host.snapshot()->revision == guest.snapshot()->revision;
        });
    }

    bool syncRevision(std::uint64_t targetRev) {
        return pumpUntil([&]() {
            return host.snapshot().has_value() && guest.snapshot().has_value() &&
                   host.snapshot()->revision >= targetRev &&
                   guest.snapshot()->revision == host.snapshot()->revision;
        });
    }

    const net::CoopNotice* findNotice(const std::vector<net::CoopNotice>& list,
                                      net::Notice kind,
                                      std::uint64_t rev) const {
        for (const auto& n : list) {
            if (n.kind == kind && n.revision == rev) return &n;
        }
        return nullptr;
    }
};

// Raw WinSock2 helper for N7 wire-framing boundary tests (fragmented, sticky, invalid frames)
void putBigEndian(std::string& out, std::uint32_t value, unsigned bytes) {
    while (bytes > 0) {
        --bytes;
        out.push_back(static_cast<char>((value >> (bytes * 8)) & 0xFFu));
    }
}

std::string buildValidWireFrame(net::Msg type, const std::vector<std::string>& fields) {
    std::size_t payloadSize = 3;
    for (const auto& f : fields) {
        payloadSize += 4 + f.size();
    }
    std::string frame;
    frame.reserve(4 + payloadSize);
    putBigEndian(frame, static_cast<std::uint32_t>(payloadSize), 4);
    putBigEndian(frame, static_cast<std::uint32_t>(type), 1);
    putBigEndian(frame, static_cast<std::uint32_t>(fields.size()), 2);
    for (const auto& f : fields) {
        putBigEndian(frame, static_cast<std::uint32_t>(f.size()), 4);
        frame.append(f);
    }
    return frame;
}

class RawLoopbackSocket {
public:
    RawLoopbackSocket() {
        WSADATA data{};
        wsaOk_ = (WSAStartup(MAKEWORD(2, 2), &data) == 0);
    }

    ~RawLoopbackSocket() {
        close();
        if (wsaOk_) WSACleanup();
    }

    RawLoopbackSocket(const RawLoopbackSocket&) = delete;
    RawLoopbackSocket& operator=(const RawLoopbackSocket&) = delete;

    bool connectLoopback(std::uint16_t port) {
        close();
        if (!wsaOk_) return false;
        sock_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (sock_ == INVALID_SOCKET) return false;
        BOOL nodelay = TRUE;
        setsockopt(sock_, IPPROTO_TCP, TCP_NODELAY,
                   reinterpret_cast<const char*>(&nodelay), sizeof(nodelay));
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        if (inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr) != 1) {
            close();
            return false;
        }
        if (::connect(sock_, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) {
            close();
            return false;
        }
        return true;
    }

    bool sendAll(const char* data, std::size_t len) {
        std::size_t sent = 0;
        while (sent < len) {
            const int n = ::send(sock_, data + sent, static_cast<int>(len - sent), 0);
            if (n <= 0) return false;
            sent += static_cast<std::size_t>(n);
        }
        return true;
    }

    void close() {
        if (sock_ != INVALID_SOCKET) {
            closesocket(sock_);
            sock_ = INVALID_SOCKET;
        }
    }

private:
    bool wsaOk_ = false;
    SOCKET sock_ = INVALID_SOCKET;
};

// ===========================================================================
// N1 (Loopback host/join/same-character/ready/start + enemy HP ceil(HP * 1.8))
// ===========================================================================
void testN1_LoopbackSameCharStartAndEnemyHpScaling() {
    // Part A: Same character ("hayek" & "hayek") + 4-enemy ceil(x1.8) scaling:
    // 17->31, 18->33, 24->44, 40->72
    {
        CoopPair pair;
        CHECK_TRUE(pair.connectAndReady("hayek", "hayek"));
        CHECK_EQ(pair.host.room().localSlot, 0);
        CHECK_EQ(pair.guest.room().localSlot, 1);
        CHECK_TRUE(pair.host.room().isHost);
        CHECK_FALSE(pair.guest.room().isHost);
        CHECK_NE(pair.host.room().port, 0u);
        CHECK_EQ(pair.host.room().characters[0], "hayek");
        CHECK_EQ(pair.host.room().characters[1], "hayek");

        net::CoopEncounter enc;
        enc.enemies = {
            {17, "Slime17", {{sts::IntentKind::Attack, 3, 2, 0, 0, {}}}},
            {18, "Slime18", {{sts::IntentKind::Attack, 3, 2, 0, 0, {}}}},
            {24, "Slime24", {{sts::IntentKind::Attack, 4, 1, 0, 0, {}}}},
            {40, "Elite40", {{sts::IntentKind::Attack, 6, 100, 0, 0, {}}}}
        };

        const std::uint32_t seed = 20261215u;
        CHECK_EQ(pair.host.startBattle(seed, enc).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncSnapshots());

        const auto& hSnap = pair.host.snapshot();
        const auto& gSnap = pair.guest.snapshot();
        CHECK_TRUE(hSnap.has_value() && gSnap.has_value());
        if (!hSnap || !gSnap) return;

        CHECK_TRUE(snapshotsEqual(*hSnap, *gSnap));
        CHECK_EQ(hSnap->seed, seed);
        CHECK_EQ(gSnap->seed, seed);
        CHECK_EQ(hSnap->revision, 1u);
        CHECK_EQ(hSnap->players[0].characterId, "hayek");
        CHECK_EQ(hSnap->players[1].characterId, "hayek");
        CHECK_EQ(hSnap->enemies.size(), 4);
        if (hSnap->enemies.size() == 4) {
            CHECK_EQ(hSnap->enemies[0].hp, 31);
            CHECK_EQ(hSnap->enemies[0].maxHp, 31);
            CHECK_EQ(hSnap->enemies[1].hp, 33);
            CHECK_EQ(hSnap->enemies[1].maxHp, 33);
            CHECK_EQ(hSnap->enemies[2].hp, 44);
            CHECK_EQ(hSnap->enemies[2].maxHp, 44);
            CHECK_EQ(hSnap->enemies[3].hp, 72);
            CHECK_EQ(hSnap->enemies[3].maxHp, 72);
            CHECK_TRUE(hSnap->enemies[3].intent.has_value());
            CHECK_TRUE(gSnap->enemies[3].intent.has_value());
            if (hSnap->enemies[3].intent && gSnap->enemies[3].intent) {
                CHECK_EQ(hSnap->enemies[3].intent->hits, 100);
                CHECK_EQ(gSnap->enemies[3].intent->hits, 100);
            }
        }
        CHECK_TRUE(pair.findNotice(pair.hostNotices, net::Notice::Started, 1u) != nullptr);
        CHECK_TRUE(pair.findNotice(pair.guestNotices, net::Notice::Started, 1u) != nullptr);
    }

    // Part A2: The upper supported multi-hit boundary must survive the wire.
    {
        CoopPair pair;
        CHECK_TRUE(pair.connectAndReady("hayek", "hayek"));
        net::CoopEncounter enc;
        enc.pattern = {{sts::IntentKind::Attack, 1, 101, 0, 0, {}}};
        CHECK_EQ(pair.host.startBattle(100u, enc).code, sts::Error::BadResult);
        CHECK_FALSE(pair.host.snapshot().has_value());
        CHECK_EQ(pair.host.room().phase, net::RoomPhase::Lobby);
    }

    // Part B: Legacy single-enemy Boss HP scaling 120 -> 216
    {
        CoopPair pair;
        CHECK_TRUE(pair.connectAndReady("lainly", "lainly"));
        net::CoopEncounter bossEnc;
        bossEnc.baseHp = 120;
        bossEnc.name = "Gatekeeper";
        bossEnc.pattern = {{sts::IntentKind::Attack, 8, 1, 0, 0, {}}};

        CHECK_EQ(pair.host.startBattle(99u, bossEnc).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncSnapshots());
        const auto& hSnap = pair.host.snapshot();
        const auto& gSnap = pair.guest.snapshot();
        CHECK_TRUE(hSnap.has_value() && gSnap.has_value());
        if (!hSnap || !gSnap) return;
        CHECK_TRUE(snapshotsEqual(*hSnap, *gSnap));
        CHECK_EQ(hSnap->enemies.size(), 1);
        CHECK_EQ(hSnap->enemy.hp, 216);
        CHECK_EQ(hSnap->enemy.maxHp, 216);
        CHECK_EQ(hSnap->enemies[0].hp, 216);
        CHECK_EQ(hSnap->enemies[0].maxHp, 216);
    }
}

// ===========================================================================
// N2 (Turn-based authority WrongActor, Snapshot/EventList sync, 2..4 enemies 2+i)
// ===========================================================================
void testN2_TurnAuthoritySyncAndMultiEnemyIds() {
    CoopCatalog cat;
    sts::Character pChar{"hayek", "Hayek", "Test", 80, 3,
                         {"strike", "strike", "strike", "strike", "strike"}, {}};
    cat.setCharacters({pChar});

    // Test 3 enemies (IDs 2, 3, 4; baseHp=3 -> ceil(3*1.8)=6 HP each)
    {
        CoopPair pair(&cat);
        CHECK_TRUE(pair.connectAndReady("hayek", "hayek"));

        net::CoopEncounter enc;
        enc.enemies = {
            {3, "EnemyA", {{sts::IntentKind::Stunned, 0, 0, 0, 0, {}}}},
            {3, "EnemyB", {{sts::IntentKind::Stunned, 0, 0, 0, 0, {}}}},
            {3, "EnemyC", {{sts::IntentKind::Stunned, 0, 0, 0, 0, {}}}}
        };

        CHECK_EQ(pair.host.startBattle(101u, enc).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncSnapshots());
        const auto snap1 = *pair.host.snapshot();
        CHECK_EQ(snap1.activeSlot, 0);
        CHECK_EQ(snap1.enemies.size(), 3);
        if (snap1.enemies.size() == 3) {
            CHECK_EQ(snap1.enemies[0].id, 2);
            CHECK_EQ(snap1.enemies[1].id, 3);
            CHECK_EQ(snap1.enemies[2].id, 4);
        }

        // While it is Player 1's turn (slot 0), Player 2's playCard & endTurn -> WrongActor
        const std::size_t guestNoticesBefore = pair.guestNotices.size();
        const auto gHand = pair.guest.snapshot()->players[1].hand;
        CHECK_EQ(pair.guest.playCard(snap1.battleId, snap1.revision,
                                     gHand.empty() ? 1u : gHand.front().instance, 2).code,
                 sts::Error::Ok);
        CHECK_EQ(pair.guest.endTurn(snap1.battleId, snap1.revision).code, sts::Error::Ok);

        CHECK_TRUE(pair.pumpUntil([&]() {
            int rejected = 0;
            for (std::size_t i = guestNoticesBefore; i < pair.guestNotices.size(); ++i) {
                if (pair.guestNotices[i].kind == net::Notice::Rejected &&
                    pair.guestNotices[i].result.code == sts::Error::WrongActor) {
                    ++rejected;
                }
            }
            return rejected >= 2;
        }));
        // State unchanged on both sides
        CHECK_TRUE(snapshotsEqual(*pair.host.snapshot(), snap1));
        CHECK_TRUE(snapshotsEqual(*pair.guest.snapshot(), snap1));

        // Player 1 plays Strike targeting Enemy 1 (id = 3): kills Enemy 1, NOT victory yet
        const auto p0Card1 = pair.host.snapshot()->players[0].hand.front().instance;
        CHECK_EQ(pair.host.playCard(snap1.battleId, snap1.revision, p0Card1, 3).code,
                 sts::Error::Ok);
        CHECK_TRUE(pair.syncRevision(2u));
        CHECK_TRUE(snapshotsEqual(*pair.host.snapshot(), *pair.guest.snapshot()));

        const auto* hostUpd2 = pair.findNotice(pair.hostNotices, net::Notice::Updated, 2u);
        const auto* guestUpd2 = pair.findNotice(pair.guestNotices, net::Notice::Updated, 2u);
        CHECK_TRUE(hostUpd2 != nullptr && guestUpd2 != nullptr);
        if (hostUpd2 && guestUpd2) {
            CHECK_TRUE(eventsEqual(hostUpd2->events, guestUpd2->events));
            CHECK_FALSE(hostUpd2->events.empty());
        }
        CHECK_EQ(pair.host.snapshot()->enemies[0].hp, 6);
        CHECK_EQ(pair.host.snapshot()->enemies[1].hp, 0);
        CHECK_EQ(pair.host.snapshot()->enemies[2].hp, 6);
        CHECK_FALSE(pair.host.snapshot()->won.has_value());

        // Targeting already-dead Enemy 1 (id = 3) must fail with BadTarget
        const auto p0Card2 = pair.host.snapshot()->players[0].hand.front().instance;
        CHECK_EQ(pair.host.playCard(snap1.battleId, 2u, p0Card2, 3).code, sts::Error::BadTarget);

        // Player 1 kills Enemy 0 (id = 2): still NOT victory while Enemy 2 (id = 4) lives
        CHECK_EQ(pair.host.playCard(snap1.battleId, 2u, p0Card2, 2).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncRevision(3u));
        CHECK_EQ(pair.host.snapshot()->enemies[0].hp, 0);
        CHECK_EQ(pair.host.snapshot()->enemies[2].hp, 6);
        CHECK_FALSE(pair.host.snapshot()->won.has_value());

        // Player 1 ends turn -> activeSlot becomes 1 (Player 2)
        CHECK_EQ(pair.host.endTurn(snap1.battleId, 3u).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncRevision(4u));
        CHECK_EQ(pair.host.snapshot()->activeSlot, 1);
        CHECK_EQ(pair.guest.snapshot()->activeSlot, 1);
        CHECK_EQ(pair.host.endTurn(snap1.battleId, 4u).code, sts::Error::WrongActor);

        // Player 2 kills final Enemy 2 (id = 4) -> victory on BOTH sides & return to lobby
        const auto p1Card = pair.guest.snapshot()->players[1].hand.front().instance;
        CHECK_EQ(pair.guest.playCard(snap1.battleId, 4u, p1Card, 4).code, sts::Error::Ok);
        CHECK_TRUE(pair.pumpUntil([&]() {
            return pair.host.snapshot()->won == std::optional<bool>(true) &&
                   pair.guest.snapshot()->won == std::optional<bool>(true) &&
                   pair.host.room().phase == net::RoomPhase::Lobby &&
                   pair.guest.room().phase == net::RoomPhase::Lobby;
        }));
        CHECK_TRUE(snapshotsEqual(*pair.host.snapshot(), *pair.guest.snapshot()));
        CHECK_EQ(pair.host.snapshot()->activeSlot, -1);
        CHECK_TRUE(pair.findNotice(pair.hostNotices, net::Notice::Ended, 5u) != nullptr);
        CHECK_TRUE(pair.findNotice(pair.guestNotices, net::Notice::Ended, 5u) != nullptr);
    }

    // Verify 2-enemy and 4-enemy stable IDs 2+i
    for (int enemyCount : {2, 4}) {
        CoopPair pair(&cat);
        CHECK_TRUE(pair.connectAndReady("hayek", "hayek"));
        net::CoopEncounter enc;
        for (int i = 0; i < enemyCount; ++i) {
            enc.enemies.push_back({10, "E" + std::to_string(i),
                                   {{sts::IntentKind::Stunned, 0, 0, 0, 0, {}}}});
        }
        CHECK_EQ(pair.host.startBattle(200u + static_cast<std::uint32_t>(enemyCount), enc).code,
                 sts::Error::Ok);
        CHECK_TRUE(pair.syncSnapshots());
        CHECK_EQ(pair.host.snapshot()->enemies.size(), static_cast<std::size_t>(enemyCount));
        for (int i = 0; i < enemyCount; ++i) {
            CHECK_EQ(pair.host.snapshot()->enemies[static_cast<std::size_t>(i)].id, 2 + i);
            CHECK_EQ(pair.guest.snapshot()->enemies[static_cast<std::size_t>(i)].id, 2 + i);
        }
    }
}

// ===========================================================================
// N3 (T31 + T32: Simultaneous enemy attack on both players + independent shields)
// ===========================================================================
void testN3_SimultaneousEnemyHitAndIndependentShields() {
    CoopCatalog cat;
    sts::Character defender{"hayek", "Hayek", "Test", 80, 3,
                            {"defend", "defend", "defend", "defend", "defend"}, {}};
    cat.setCharacters({defender});

    CoopPair pair(&cat);
    CHECK_TRUE(pair.connectAndReady("hayek", "hayek"));

    net::CoopEncounter enc;
    enc.baseHp = 50;
    enc.name = "Crusher";
    enc.pattern = {{sts::IntentKind::Attack, 10, 1, 0, 0, {}}};

    CHECK_EQ(pair.host.startBattle(301u, enc).code, sts::Error::Ok);
    CHECK_TRUE(pair.syncSnapshots());
    const auto battleId = pair.host.snapshot()->battleId;

    // Player 1 plays Defend (+5 temp block), then ends turn
    const auto p0Def = pair.host.snapshot()->players[0].hand.front().instance;
    CHECK_EQ(pair.host.playCard(battleId, 1u, p0Def, 0).code, sts::Error::Ok);
    CHECK_TRUE(pair.syncRevision(2u));
    CHECK_EQ(pair.host.snapshot()->players[0].unit.block, 5);
    CHECK_EQ(pair.host.snapshot()->players[1].unit.block, 0);

    CHECK_EQ(pair.host.endTurn(battleId, 2u).code, sts::Error::Ok);
    CHECK_TRUE(pair.syncRevision(3u));
    CHECK_EQ(pair.host.snapshot()->activeSlot, 1);

    // Player 2 keeps 0 shield and ends turn -> enemy hits both players for 10
    CHECK_EQ(pair.guest.endTurn(battleId, 3u).code, sts::Error::Ok);
    CHECK_TRUE(pair.syncRevision(4u));

    const auto& hSnap = *pair.host.snapshot();
    const auto& gSnap = *pair.guest.snapshot();
    CHECK_TRUE(snapshotsEqual(hSnap, gSnap));
    // Player 1: 5 shield absorbed + 5 HP lost (80 -> 75)
    CHECK_EQ(hSnap.players[0].unit.hp, 75);
    CHECK_EQ(hSnap.players[0].unit.block, 0);
    // Player 2: 0 shield absorbed + 10 HP lost (80 -> 70)
    CHECK_EQ(hSnap.players[1].unit.hp, 70);
    CHECK_EQ(hSnap.players[1].unit.block, 0);

    // Verify independent damage/absorption events on both host and guest
    const auto* hNotice = pair.findNotice(pair.hostNotices, net::Notice::Updated, 4u);
    const auto* gNotice = pair.findNotice(pair.guestNotices, net::Notice::Updated, 4u);
    CHECK_TRUE(hNotice != nullptr && gNotice != nullptr);
    if (hNotice && gNotice) {
        CHECK_TRUE(eventsEqual(hNotice->events, gNotice->events));
        bool sawP0 = false;
        bool sawP1 = false;
        for (const auto& ev : hNotice->events) {
            if (ev.kind == "damage" && ev.target == 0) {
                sawP0 = true;
                CHECK_EQ(ev.absorbed, 5);
                CHECK_EQ(ev.amount, 5);
            }
            if (ev.kind == "damage" && ev.target == 1) {
                sawP1 = true;
                CHECK_EQ(ev.absorbed, 0);
                CHECK_EQ(ev.amount, 10);
            }
        }
        CHECK_TRUE(sawP0);
        CHECK_TRUE(sawP1);
    }
}

// ===========================================================================
// N4 (T33 + T34 + T35 + B22: Spectator death, revive max(1,maxHp/2), team wipe)
// ===========================================================================
void testN4_DeathSpectatorReviveWipeAndLobbyReset() {
    CoopCatalog cat;
    cat.setCharacters({
        {"hero80", "Hero80", "Test", 80, 3,
         {"strike", "strike", "strike", "strike", "strike"}, {}},
        {"hero65", "Hero65", "Test", 65, 3,
         {"strike", "strike", "strike", "strike", "strike"}, {}},
        {"hero1", "Hero1", "Test", 1, 3,
         {"strike", "strike", "strike", "strike", "strike"}, {}},
        {"hero10", "Hero10", "Test", 10, 3,
         {"strike", "strike", "strike", "strike", "strike"}, {}},
        {"survivor", "Survivor", "Test", 200, 3,
         {"strike", "strike", "strike", "strike", "strike"}, {}}
    });

    // Helper: run a battle where Player 1 (victimChar, maxHp) dies on round 1 while
    // Player 2 ("survivor") lives, verify spectator rules (T33) and post-win revive (T34).
    auto runReviveCase = [&](const std::string& victimChar,
                             int enemyAtk,
                             int expectedReviveHp,
                             bool checkFullSpectatorRound) {
        CoopPair pair(&cat);
        CHECK_TRUE(pair.connectAndReady(victimChar, "survivor"));

        net::CoopEncounter enc;
        enc.baseHp = 3;  // ceil(3 * 1.8) = 6 HP (one Strike kills)
        enc.name = "Executioner";
        enc.pattern = {{sts::IntentKind::Attack, enemyAtk, 1, 0, 0, {}}};

        CHECK_EQ(pair.host.startBattle(401u, enc).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncSnapshots());
        const auto battleId = pair.host.snapshot()->battleId;

        // Round 1: both end turn -> enemy kills Player 1 (slot 0), damages Player 2 (slot 1)
        CHECK_EQ(pair.host.endTurn(battleId, 1u).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncRevision(2u));
        CHECK_EQ(pair.guest.endTurn(battleId, 2u).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncRevision(3u));

        const auto& afterDown = *pair.host.snapshot();
        CHECK_TRUE(snapshotsEqual(afterDown, *pair.guest.snapshot()));
        CHECK_TRUE(afterDown.players[0].isDead);
        CHECK_EQ(afterDown.players[0].unit.hp, 0);
        CHECK_FALSE(afterDown.players[1].isDead);
        CHECK_TRUE(afterDown.players[1].unit.hp > 0);
        // T33: dead Player 1's turn is skipped -> activeSlot jumps directly to 1
        CHECK_EQ(afterDown.activeSlot, 1);
        CHECK_FALSE(afterDown.won.has_value());

        // T33: dead Player 1 attempting playCard or endTurn is rejected (WrongActor)
        CHECK_EQ(pair.host.endTurn(battleId, 3u).code, sts::Error::WrongActor);
        CHECK_EQ(pair.host.playCard(battleId, 3u, 1u, 2).code, sts::Error::WrongActor);

        std::uint64_t curRev = 3u;
        if (checkFullSpectatorRound) {
            // T33: Player 2 ends turn without killing enemy -> enemy attacks ONLY Player 2
            CHECK_EQ(pair.guest.endTurn(battleId, curRev).code, sts::Error::Ok);
            ++curRev;
            CHECK_TRUE(pair.syncRevision(curRev));
            const auto* upd = pair.findNotice(pair.hostNotices, net::Notice::Updated, curRev);
            CHECK_TRUE(upd != nullptr);
            if (upd) {
                bool hitLiving = false;
                bool hitDead = false;
                for (const auto& ev : upd->events) {
                    if (ev.kind == "damage" && ev.target == 1) hitLiving = true;
                    if (ev.kind == "damage" && ev.target == 0) hitDead = true;
                }
                CHECK_TRUE(hitLiving);
                CHECK_FALSE(hitDead);
            }
            // Still skips dead Player 1 on next round
            CHECK_EQ(pair.host.snapshot()->activeSlot, 1);
        }

        // Player 2 kills enemy -> Victory + T34 revive max(1, maxHp/2) + Lobby reset
        const auto strikeInst = pair.guest.snapshot()->players[1].hand.front().instance;
        CHECK_EQ(pair.guest.playCard(battleId, curRev, strikeInst, 2).code, sts::Error::Ok);
        ++curRev;
        CHECK_TRUE(pair.pumpUntil([&]() {
            return pair.host.snapshot()->won == std::optional<bool>(true) &&
                   pair.guest.snapshot()->won == std::optional<bool>(true) &&
                   pair.host.room().phase == net::RoomPhase::Lobby &&
                   pair.guest.room().phase == net::RoomPhase::Lobby;
        }));
        const auto& endSnap = *pair.host.snapshot();
        CHECK_TRUE(snapshotsEqual(endSnap, *pair.guest.snapshot()));
        CHECK_FALSE(endSnap.players[0].isDead);
        CHECK_EQ(endSnap.players[0].unit.hp, expectedReviveHp);
        CHECK_EQ(endSnap.activeSlot, -1);

        // Lobby retains character selections and clears both ready flags
        CHECK_EQ(pair.host.room().characters[0], victimChar);
        CHECK_EQ(pair.host.room().characters[1], "survivor");
        CHECK_EQ(pair.guest.room().characters[0], victimChar);
        CHECK_EQ(pair.guest.room().characters[1], "survivor");
        CHECK_FALSE(pair.host.room().ready[0]);
        CHECK_FALSE(pair.host.room().ready[1]);
        CHECK_FALSE(pair.guest.room().ready[0]);
        CHECK_FALSE(pair.guest.room().ready[1]);
    };

    // T33 + T34: maxHp=80 -> 40, maxHp=65 -> 32, maxHp=1 -> 1
    runReviveCase("hero80", 80, 40, /*checkFullSpectatorRound=*/true);
    runReviveCase("hero65", 65, 32, /*checkFullSpectatorRound=*/false);
    runReviveCase("hero1", 5, 1, /*checkFullSpectatorRound=*/false);

    // T35 / Boundary 22: Both players die -> full team defeat (won == false)
    {
        CoopPair pair(&cat);
        CHECK_TRUE(pair.connectAndReady("hero10", "hero10"));
        net::CoopEncounter enc;
        enc.baseHp = 20;
        enc.name = "Wiper";
        enc.pattern = {{sts::IntentKind::Attack, 15, 1, 0, 0, {}}};

        CHECK_EQ(pair.host.startBattle(402u, enc).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncSnapshots());
        const auto battleId = pair.host.snapshot()->battleId;

        CHECK_EQ(pair.host.endTurn(battleId, 1u).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncRevision(2u));
        CHECK_EQ(pair.guest.endTurn(battleId, 2u).code, sts::Error::Ok);
        CHECK_TRUE(pair.pumpUntil([&]() {
            return pair.host.snapshot()->won == std::optional<bool>(false) &&
                   pair.guest.snapshot()->won == std::optional<bool>(false) &&
                   pair.host.room().phase == net::RoomPhase::Lobby &&
                   pair.guest.room().phase == net::RoomPhase::Lobby;
        }));
        const auto& wipeSnap = *pair.host.snapshot();
        CHECK_TRUE(snapshotsEqual(wipeSnap, *pair.guest.snapshot()));
        CHECK_TRUE(wipeSnap.players[0].isDead);
        CHECK_TRUE(wipeSnap.players[1].isDead);
        CHECK_EQ(wipeSnap.players[0].unit.hp, 0);
        CHECK_EQ(wipeSnap.players[1].unit.hp, 0);
        CHECK_EQ(wipeSnap.activeSlot, -1);
        CHECK_FALSE(pair.host.room().ready[0]);
        CHECK_FALSE(pair.host.room().ready[1]);
        CHECK_FALSE(pair.guest.room().ready[0]);
        CHECK_FALSE(pair.guest.room().ready[1]);
    }
}

// ===========================================================================
// N5 (Boundary 21: Injected monotonic clock 4999ms/5000ms timeout & heartbeat)
// ===========================================================================
void testN5_InjectedClockTimeoutBoundaryAndHeartbeatReset() {
    CoopPair pair(/*customCatalog=*/nullptr, /*timeoutMs=*/5000);
    pair.nowMs = 1000;
    CHECK_TRUE(pair.connectAndReady("hayek", "lainly"));

    // Clear initial lobby notices
    pair.hostNotices.clear();
    pair.guestNotices.clear();

    // 1. Freeze guest (stop polling guest) and advance clock by +4999ms -> STILL connected
    pair.nowMs = 1000 + 4999;  // 5999
    auto h1 = pair.host.poll();
    CHECK_EQ(pair.host.room().phase, net::RoomPhase::Lobby);
    CHECK_TRUE(pair.host.room().peerConnected);
    for (const auto& n : h1) {
        CHECK_NE(n.kind, net::Notice::Timeout);
    }

    // 2. Host just emitted a Ping at 5999ms. Let guest reply Pong and host receive it
    //    at nowMs = 5999ms (resetting host's lastRx to 5999ms).
    for (int i = 0; i < 40; ++i) {
        pair.pumpOnce();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK_EQ(pair.host.room().phase, net::RoomPhase::Lobby);
    CHECK_TRUE(pair.host.room().peerConnected);

    // 3. Freeze guest again and advance clock another +4999ms after heartbeat (10998ms).
    //    Because 10998 - 1000 = 9998 >= 5000, staying connected proves heartbeat reset timer!
    pair.nowMs = 5999 + 4999;  // 10998
    auto h2 = pair.host.poll();
    CHECK_EQ(pair.host.room().phase, net::RoomPhase::Lobby);
    CHECK_TRUE(pair.host.room().peerConnected);
    for (const auto& n : h2) {
        CHECK_NE(n.kind, net::Notice::Timeout);
    }

    // 4. Advance 1 more ms to exactly +5000ms since heartbeat (10999ms) ->
    //    triggers Timeout ONCE and moves to Offline.
    pair.nowMs = 5999 + 5000;  // 10999
    auto h3 = pair.host.poll();
    int timeoutCount = 0;
    for (const auto& n : h3) {
        if (n.kind == net::Notice::Timeout) ++timeoutCount;
    }
    CHECK_EQ(timeoutCount, 1);
    CHECK_EQ(pair.host.room().phase, net::RoomPhase::Offline);
    CHECK_FALSE(pair.host.room().peerConnected);

    // 5. Subsequent poll() calls (even advancing clock) MUST NOT emit duplicate Timeout
    pair.nowMs = 25000;
    for (int i = 0; i < 3; ++i) {
        CHECK_TRUE(pair.host.poll().empty());
    }
}

// ===========================================================================
// N6 (Active disconnect, leave() idempotency & zero impact on single-player save)
// ===========================================================================
void testN6_DisconnectLeaveIdempotencyAndSaveSlotIsolation() {
    // Declare ScopedCurrentPath AFTER TempDirGuard so cwd is restored BEFORE dir removal.
    TempDirGuard temp("n6");
    ScopedCurrentPath cwdGuard(temp.path());
    CHECK_TRUE(cwdGuard.ok());
    if (!cwdGuard.ok()) return;

    const fs::path slotPath = temp.path() / "save_slot1.json";
    const fs::path relativeSlot("save_slot1.json");
    const sts::SaveManager saveSlot(slotPath);

    // 1. Write a valid single-player save_slot1.json in the isolated cwd and verify
    //    that relative "save_slot1.json" and slotPath refer to the exact same file.
    auto spMock = sts::makeMock();
    const auto hayek = spMock->characters().front();
    sts::RunSnapshot spSnap;
    spSnap.version = 1;
    spSnap.character = "hayek";
    spSnap.hp = 63;
    spSnap.maxHp = 80;
    spSnap.deck = hayek.deck;
    spSnap.relics = hayek.relics;
    spSnap.mapSeed = 42u;
    spSnap.currentNode = 1;
    spSnap.visitedNodes = {0, 1};
    spSnap.rewardAppearCount["heavy_slash"] = 1u;
    CHECK_EQ(saveSlot.save(spSnap), sts::SaveStatus::Ok);

    std::error_code eqEc;
    CHECK_TRUE(fs::equivalent(relativeSlot, slotPath, eqEc) && !eqEc);

    const std::string expectedBytes = readRawFile(relativeSlot);
    CHECK_FALSE(expectedBytes.empty());
    CHECK_EQ(readRawFile(slotPath), expectedBytes);

    auto assertSaveUntouched = [&](const char* stage) {
        CHECK_MSG(readRawFile(relativeSlot) == expectedBytes,
                  std::string("relative save_slot1.json modified at stage: ") + stage);
        CHECK_MSG(readRawFile(slotPath) == expectedBytes,
                  std::string("slotPath save_slot1.json modified at stage: ") + stage);
        const sts::SaveManager relSlot(relativeSlot);
        const auto loaded = relSlot.load();
        CHECK_EQ(loaded.status, sts::SaveStatus::Ok);
        CHECK_TRUE(loaded.snapshot.has_value());
        if (loaded.snapshot) {
            sts::RunState spRun(*spMock);
            CHECK_EQ(spRun.restore(*loaded.snapshot), sts::SaveStatus::Ok);
            CHECK_EQ(spRun.hp(), 63);
            CHECK_EQ(spRun.currentNode(), 1);
            CHECK_TRUE(spRun.deck() == hayek.deck);
            CHECK_TRUE(spRun.visitedNodes() == std::vector<int>({0, 1}));
            CHECK_EQ(spRun.appearances().at("heavy_slash"), 1u);
        }
    };

    // 2. Stage 1 (after co-op startBattle) + Stage 2a (after normal victory & leave)
    {
        CoopCatalog cat;
        cat.setCharacters({
            {"hayek", "Hayek", "Test", 80, 3,
             {"strike", "strike", "strike", "strike", "strike"}, {}}
        });
        CoopPair pair(&cat);
        CHECK_TRUE(pair.connectAndReady("hayek", "hayek"));
        net::CoopEncounter quickEnc;
        quickEnc.baseHp = 3;  // ceil(3 * 1.8) = 6 HP (1 Strike wins)
        quickEnc.name = "Slime";
        quickEnc.pattern = {{sts::IntentKind::Stunned, 0, 0, 0, 0, {}}};

        CHECK_EQ(pair.host.startBattle(600u, quickEnc).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncSnapshots());
        assertSaveUntouched("after startBattle");

        // Win battle cleanly -> return to lobby -> idempotent leave()
        const auto battleId = pair.host.snapshot()->battleId;
        const auto strikeInst = pair.host.snapshot()->players[0].hand.front().instance;
        CHECK_EQ(pair.host.playCard(battleId, 1u, strikeInst, 2).code, sts::Error::Ok);
        CHECK_TRUE(pair.pumpUntil([&]() {
            return pair.host.snapshot()->won == std::optional<bool>(true) &&
                   pair.guest.snapshot()->won == std::optional<bool>(true) &&
                   pair.host.room().phase == net::RoomPhase::Lobby &&
                   pair.guest.room().phase == net::RoomPhase::Lobby;
        }));
        for (int i = 0; i < 3; ++i) {
            pair.guest.leave();
            pair.host.leave();
        }
        assertSaveUntouched("after victory settlement and leave()");
    }

    // 3. Stage 2b (active disconnect during battle + repeated idempotent leave())
    {
        CoopPair pair;
        CHECK_TRUE(pair.connectAndReady("hayek", "lainly"));
        CHECK_EQ(pair.host.startBattle(601u).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncSnapshots());
        assertSaveUntouched("after second startBattle");

        // Guest actively leaves -> Host receives Disconnected
        pair.guest.leave();
        CHECK_EQ(pair.guest.room().phase, net::RoomPhase::Offline);
        CHECK_FALSE(pair.guest.snapshot().has_value());

        CHECK_TRUE(pair.pumpUntil([&]() {
            return pair.host.room().phase == net::RoomPhase::Offline;
        }));
        bool sawDisconnected = false;
        for (const auto& n : pair.hostNotices) {
            if (n.kind == net::Notice::Disconnected) sawDisconnected = true;
        }
        CHECK_TRUE(sawDisconnected);

        // Multiple leave() calls are safe and idempotent on both sides
        for (int i = 0; i < 3; ++i) {
            pair.guest.leave();
            pair.host.leave();
        }
        CHECK_EQ(pair.host.room().phase, net::RoomPhase::Offline);
        CHECK_EQ(pair.guest.room().phase, net::RoomPhase::Offline);
        CHECK_FALSE(pair.host.snapshot().has_value());
        CHECK_FALSE(pair.guest.snapshot().has_value());
        CHECK_TRUE(pair.host.poll().empty());
        CHECK_TRUE(pair.guest.poll().empty());
        assertSaveUntouched("after active disconnect and leave()");
    }

    // 4. Stage 3 (5000ms timeout + disconnect + leave())
    {
        CoopPair pair(/*customCatalog=*/nullptr, /*timeoutMs=*/5000);
        pair.nowMs = 1000;
        CHECK_TRUE(pair.connectAndReady("hayek", "hayek"));
        pair.nowMs = 6000;
        const auto notices = pair.host.poll();
        bool sawTimeout = false;
        for (const auto& n : notices) {
            if (n.kind == net::Notice::Timeout) sawTimeout = true;
        }
        CHECK_TRUE(sawTimeout);
        pair.host.leave();
        pair.host.leave();
        pair.guest.leave();
        pair.guest.leave();
        assertSaveUntouched("after 5000ms timeout and leave()");
    }
}

// ===========================================================================
// N8 (Guest rejects non-empty event payloads marked as a gap)
// ===========================================================================
void testN8_GuestGapPayloadMustBeEmpty() {
    auto runCase = [](bool includeInvalidEvent) {
        auto catalog = sts::makeMock();
        net::TcpServer fakeHost;
        CHECK_TRUE(fakeHost.listen(0));
        if (fakeHost.port() == 0) return;

        net::CoopSession guest(*catalog);
        CHECK_EQ(guest.join("127.0.0.1", fakeHost.port()).code, sts::Error::Ok);

        std::vector<net::Message> hostIncoming;
        bool accepted = false;
        for (int i = 0; i < 500; ++i) {
            fakeHost.poll(hostIncoming);
            guest.poll();
            for (const auto& message : hostIncoming) {
                if (message.type == net::Msg::Hello) accepted = true;
            }
            if (accepted) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_TRUE(accepted);
        if (!accepted) return;

        CHECK_TRUE(fakeHost.send({net::Msg::Room, {"hayek", "hayek", "0", "0"}}));
        bool inLobby = false;
        for (int i = 0; i < 500; ++i) {
            fakeHost.poll(hostIncoming);
            guest.poll();
            if (guest.room().phase == net::RoomPhase::Lobby &&
                guest.room().peerConnected) {
                inLobby = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_TRUE(inLobby);
        if (!inLobby) return;

        // Minimal but structurally valid full snapshot, matching CoopSession::unpack.
        std::vector<std::string> snapshot{
            "77", "1", "123", "1", "0", "-1",
            "hayek", "0", u8"战士·哈耶克", "80", "80", "0", "0", "0",
            "3", "10", "0", "0", "0", "1", "veteran_gloves",
            "hayek", "1", u8"战士·哈耶克", "80", "80", "0", "0", "0",
            "3", "10", "0", "0", "0", "1", "veteran_gloves",
            "2", "Enemy", "31", "31", "0", "0", "0",
            "0", "3", "1", "0", "0", ""
        };
        CHECK_TRUE(fakeHost.send({net::Msg::StartBattle, snapshot}));
        CHECK_TRUE(fakeHost.send({net::Msg::EventList, {"77", "1", "0"}}));

        bool sawStarted = false;
        for (int i = 0; i < 500 && !sawStarted; ++i) {
            fakeHost.poll(hostIncoming);
            const auto notices = guest.poll();
            for (const auto& notice : notices) {
                if (notice.kind == net::Notice::Started) sawStarted = true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_TRUE(sawStarted);
        CHECK_TRUE(guest.snapshot().has_value());
        if (!sawStarted || !guest.snapshot()) return;
        CHECK_EQ(guest.snapshot()->revision, 1u);

        // A later snapshot jumps from revision 1 to 3 and therefore requires
        // gap=true. The snapshot itself is complete and must replace revision 1.
        snapshot[1] = "3";
        CHECK_TRUE(fakeHost.send({net::Msg::Snapshot, snapshot}));
        std::vector<std::string> events{"77", "3", includeInvalidEvent ? "1" : "0"};
        if (includeInvalidEvent) {
            events.insert(events.end(), {"damage", "2", "0", "1", "0", ""});
        }
        events.push_back("1");
        CHECK_TRUE(fakeHost.send({net::Msg::EventList, events}));

        bool sawUpdatedGap = false;
        bool sawDisconnected = false;
        for (int i = 0; i < 500; ++i) {
            fakeHost.poll(hostIncoming);
            const auto notices = guest.poll();
            for (const auto& notice : notices) {
                if (notice.kind == net::Notice::Updated) {
                    sawUpdatedGap = notice.gap && notice.events.empty() &&
                                    notice.snapshot != nullptr;
                }
                if (notice.kind == net::Notice::Disconnected) sawDisconnected = true;
            }
            if (guest.room().phase == net::RoomPhase::Offline || sawUpdatedGap) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        if (includeInvalidEvent) {
            CHECK_FALSE(sawUpdatedGap);
            CHECK_TRUE(sawDisconnected);
            CHECK_EQ(guest.room().phase, net::RoomPhase::Offline);
            // A malformed replacement must not overwrite the last good snapshot.
            CHECK_TRUE(guest.snapshot().has_value());
            if (guest.snapshot()) CHECK_EQ(guest.snapshot()->revision, 1u);
        } else {
            CHECK_TRUE(sawUpdatedGap);
            CHECK_EQ(guest.room().phase, net::RoomPhase::Battle);
            CHECK_TRUE(guest.snapshot().has_value());
            if (guest.snapshot()) {
                CHECK_EQ(guest.snapshot()->battleId, 77u);
                CHECK_EQ(guest.snapshot()->revision, 3u);
            }
        }
        guest.leave();
        fakeHost.close();
    };

    runCase(false); // Empty gap batch: accept snapshot replacement.
    runCase(true);  // Non-empty gap batch: reject and preserve last good snapshot.
}

// ===========================================================================
// N7 (NetProtocol framing encode/decode: normal, fragmented, sticky, invalid)
// ===========================================================================
void testN7_NetProtocolFramingBoundaries() {
    // 1. Normal messages across TcpServer <-> TcpClient (including empty & binary fields)
    {
        net::TcpServer server;
        net::TcpClient client;
        CHECK_TRUE(server.listen(0));
        const std::uint16_t port = server.port();
        CHECK_NE(port, 0u);
        CHECK_TRUE(client.connect("127.0.0.1", port));

        std::vector<net::Message> sIn, cIn;
        bool connected = false;
        for (int i = 0; i < 500; ++i) {
            const auto sl = server.poll(sIn);
            const auto cl = client.poll(cIn);
            if (sl == net::Link::Connected && cl == net::Link::Connected) {
                connected = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_TRUE(connected);

        const std::string binField("A\0B\xFF", 4);
        CHECK_TRUE(client.send({net::Msg::Hello, {u8"战士·哈耶克"}}));
        CHECK_TRUE(client.send({net::Msg::Snapshot, {"", binField, "rev1"}}));
        CHECK_TRUE(server.send({net::Msg::Pong, {}}));

        for (int i = 0; i < 500 && (sIn.size() < 2 || cIn.size() < 1); ++i) {
            server.poll(sIn);
            client.poll(cIn);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_EQ(sIn.size(), 2);
        if (sIn.size() == 2) {
            CHECK_EQ(sIn[0].type, net::Msg::Hello);
            CHECK_TRUE(sIn[0].fields == std::vector<std::string>({u8"战士·哈耶克"}));
            CHECK_EQ(sIn[1].type, net::Msg::Snapshot);
            CHECK_EQ(sIn[1].fields.size(), 3);
            if (sIn[1].fields.size() == 3) {
                CHECK_EQ(sIn[1].fields[0], "");
                CHECK_EQ(sIn[1].fields[1], binField);
                CHECK_EQ(sIn[1].fields[2], "rev1");
            }
        }
        CHECK_EQ(cIn.size(), 1);
        if (cIn.size() == 1) {
            CHECK_EQ(cIn[0].type, net::Msg::Pong);
            CHECK_TRUE(cIn[0].fields.empty());
        }
    }

    // 2. Fragmented (1 byte at a time) + Sticky packet (3 frames in 1 send)
    {
        net::TcpServer server;
        CHECK_TRUE(server.listen(0));
        RawLoopbackSocket raw;
        CHECK_TRUE(raw.connectLoopback(server.port()));

        std::vector<net::Message> sIn;
        bool accepted = false;
        for (int i = 0; i < 500; ++i) {
            if (server.poll(sIn) == net::Link::Connected) {
                accepted = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_TRUE(accepted);

        // Fragmented frame: send 1 byte per send() with polls in between
        const std::string frag = buildValidWireFrame(net::Msg::SelectCharacter, {"hayek"});
        for (std::size_t idx = 0; idx < frag.size(); ++idx) {
            CHECK_TRUE(raw.sendAll(&frag[idx], 1));
            server.poll(sIn);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        for (int i = 0; i < 300 && sIn.size() < 1; ++i) {
            server.poll(sIn);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_EQ(sIn.size(), 1);
        if (sIn.size() == 1) {
            CHECK_EQ(sIn[0].type, net::Msg::SelectCharacter);
            CHECK_TRUE(sIn[0].fields == std::vector<std::string>({"hayek"}));
        }

        // Sticky packet: 3 frames concatenated in a single send()
        sIn.clear();
        const std::string sticky =
            buildValidWireFrame(net::Msg::Ready, {"1"}) +
            buildValidWireFrame(net::Msg::Ping, {}) +
            buildValidWireFrame(net::Msg::EndTurn, {"10", "2"});
        CHECK_TRUE(raw.sendAll(sticky.data(), sticky.size()));
        for (int i = 0; i < 300 && sIn.size() < 3; ++i) {
            server.poll(sIn);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_EQ(sIn.size(), 3);
        if (sIn.size() == 3) {
            CHECK_EQ(sIn[0].type, net::Msg::Ready);
            CHECK_TRUE(sIn[0].fields == std::vector<std::string>({"1"}));
            CHECK_EQ(sIn[1].type, net::Msg::Ping);
            CHECK_TRUE(sIn[1].fields.empty());
            CHECK_EQ(sIn[2].type, net::Msg::EndTurn);
            CHECK_TRUE(sIn[2].fields == std::vector<std::string>({"10", "2"}));
        }
    }

    // 3. Invalid & truncated frames must be rejected with Link::Error without crash
    auto expectBadFrameRejected = [](const std::string& wireBytes, bool closeAfterSend) {
        net::TcpServer server;
        CHECK_TRUE(server.listen(0));
        RawLoopbackSocket raw;
        CHECK_TRUE(raw.connectLoopback(server.port()));

        std::vector<net::Message> sIn;
        bool accepted = false;
        for (int i = 0; i < 500; ++i) {
            if (server.poll(sIn) == net::Link::Connected) {
                accepted = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_TRUE(accepted);
        CHECK_TRUE(raw.sendAll(wireBytes.data(), wireBytes.size()));
        if (closeAfterSend) raw.close();

        net::Link finalState = net::Link::Connected;
        for (int i = 0; i < 500; ++i) {
            finalState = server.poll(sIn);
            if (finalState != net::Link::Connected) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_EQ(finalState, net::Link::Error);
        CHECK_TRUE(sIn.empty());
    };

    // 3a. Payload length < 3 (length = 2)
    {
        std::string bad;
        putBigEndian(bad, 2u, 4);
        bad.append("xx");
        expectBadFrameRejected(bad, false);
    }
    // 3b. Payload length > 1MB (length = 2MB)
    {
        std::string bad;
        putBigEndian(bad, 2u * 1024u * 1024u, 4);
        expectBadFrameRejected(bad, false);
    }
    // 3c. Invalid Msg type (0xFF)
    {
        std::string bad;
        putBigEndian(bad, 3u, 4);
        putBigEndian(bad, 0xFFu, 1);
        putBigEndian(bad, 0u, 2);
        expectBadFrameRejected(bad, false);
    }
    // 3d. Trailing garbage byte inside payload (length=4, type=Ping, fieldCount=0, +1 extra byte)
    {
        std::string bad;
        putBigEndian(bad, 4u, 4);
        putBigEndian(bad, static_cast<std::uint32_t>(net::Msg::Ping), 1);
        putBigEndian(bad, 0u, 2);
        bad.push_back('Z');
        expectBadFrameRejected(bad, false);
    }
    // 3e. Truncated frame followed by EOF -> Link::Error (never silent Closed)
    {
        const std::string full = buildValidWireFrame(net::Msg::Hello, {"truncated_payload"});
        const std::string cut = full.substr(0, full.size() - 5);
        expectBadFrameRejected(cut, true);
    }
    // 3f. Field count above the protocol ceiling.
    {
        std::string bad;
        putBigEndian(bad, 3u, 4);
        putBigEndian(bad, static_cast<std::uint32_t>(net::Msg::Ping), 1);
        putBigEndian(bad, 4097u, 2);
        expectBadFrameRejected(bad, false);
    }
    // 3g. A field declares bytes that are not present in the frame.
    {
        std::string bad;
        putBigEndian(bad, 7u, 4);
        putBigEndian(bad, static_cast<std::uint32_t>(net::Msg::Ping), 1);
        putBigEndian(bad, 1u, 2);
        putBigEndian(bad, 1u, 4);
        expectBadFrameRejected(bad, false);
    }
}

// ===========================================================================
// N27 (Send queue rejects overflow and accepts messages again after draining)
// ===========================================================================
void testN27_SendQueueBoundedAndRecoversAfterDrain() {
    net::TcpServer server;
    net::TcpClient client;
    CHECK_TRUE(server.listen(0));
    const auto port = server.port();
    CHECK_NE(port, 0u);
    CHECK_TRUE(client.connect("127.0.0.1", port));

    std::vector<net::Message> serverIncoming, clientIncoming;
    bool connected = false;
    for (int i = 0; i < 500; ++i) {
        const auto serverLink = server.poll(serverIncoming);
        const auto clientLink = client.poll(clientIncoming);
        if (serverLink == net::Link::Connected &&
            clientLink == net::Link::Connected) {
            connected = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK_TRUE(connected);
    if (!connected) return;

    // Each frame is small enough that the byte limit is not reached first;
    // this exercises the independent frame-count ceiling (2048).
    const std::string payload(256, 'q');
    for (int i = 0; i < 2048; ++i)
        CHECK_TRUE(client.send({net::Msg::Ping, {payload}}));
    CHECK_FALSE(client.send({net::Msg::Ping, {payload}}));

    for (int i = 0; i < 1500 && serverIncoming.size() < 2048; ++i) {
        client.poll(clientIncoming);
        server.poll(serverIncoming);
        if (serverIncoming.size() < 2048)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK_EQ(serverIncoming.size(), 2048u);
    if (serverIncoming.size() == 2048) {
        CHECK_EQ(serverIncoming.front().type, net::Msg::Ping);
        CHECK_EQ(serverIncoming.back().fields.size(), 1u);
        if (!serverIncoming.back().fields.empty())
            CHECK_EQ(serverIncoming.back().fields.front(), payload);
    }

    // Once poll() has flushed the bounded queue, the endpoint must recover
    // instead of remaining permanently wedged after one rejected send.
    CHECK_TRUE(client.send({net::Msg::Pong, {"after-drain"}}));
    for (int i = 0; i < 500 && serverIncoming.size() < 2049; ++i) {
        client.poll(clientIncoming);
        server.poll(serverIncoming);
        if (serverIncoming.size() < 2049)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK_EQ(serverIncoming.size(), 2049u);
    if (serverIncoming.size() == 2049) {
        CHECK_EQ(serverIncoming.back().type, net::Msg::Pong);
        CHECK_TRUE(serverIncoming.back().fields ==
                   std::vector<std::string>({"after-drain"}));
    }
}

// ===========================================================================
// N28 (Send queue enforces the byte ceiling independently of frame count)
// ===========================================================================
void testN28_SendQueueByteLimit() {
    net::TcpServer server;
    net::TcpClient client;
    CHECK_TRUE(server.listen(0));
    CHECK_TRUE(client.connect("127.0.0.1", server.port()));

    std::vector<net::Message> serverIncoming, clientIncoming;
    bool connected = false;
    for (int i = 0; i < 500; ++i) {
        const auto serverLink = server.poll(serverIncoming);
        const auto clientLink = client.poll(clientIncoming);
        if (serverLink == net::Link::Connected &&
            clientLink == net::Link::Connected) {
            connected = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK_TRUE(connected);
    if (!connected) return;

    // A full-size legal payload occupies maxPayload + the 4-byte prefix.
    // Three such frames fit in the 4 MiB queue; the fourth exceeds it by 16.
    const std::string payload(1024u * 1024u - 7u, 'b');
    const net::Message large{net::Msg::Snapshot, {payload}};
    CHECK_TRUE(client.send(large));
    CHECK_TRUE(client.send(large));
    CHECK_TRUE(client.send(large));
    CHECK_FALSE(client.send(large));

    // Byte-limit rejection is backpressure, not a transport failure. Drain the
    // three accepted frames, then prove a small frame can be queued again.
    for (int i = 0; i < 1000 && serverIncoming.size() < 3; ++i) {
        client.poll(clientIncoming);
        server.poll(serverIncoming);
        if (serverIncoming.size() < 3)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK_EQ(serverIncoming.size(), 3u);
    CHECK_TRUE(client.send({net::Msg::Pong, {"after-byte-drain"}}));
    for (int i = 0; i < 500 && serverIncoming.size() < 4; ++i) {
        client.poll(clientIncoming);
        server.poll(serverIncoming);
        if (serverIncoming.size() < 4)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK_EQ(serverIncoming.size(), 4u);
    if (serverIncoming.size() == 4) {
        CHECK_EQ(serverIncoming.back().type, net::Msg::Pong);
        CHECK_TRUE(serverIncoming.back().fields ==
                   std::vector<std::string>({"after-byte-drain"}));
    }

    client.close();
    server.close();
}

// ===========================================================================
// N9 (A CoopSession can be reused after leave without stale battle/lobby state)
// ===========================================================================
void testN9_RehostAndRejoinAfterLeave() {
    CoopPair pair;
    CHECK_TRUE(pair.connectAndReady("hayek", "lainly"));
    CHECK_EQ(pair.host.startBattle(909u).code, sts::Error::Ok);
    CHECK_TRUE(pair.syncSnapshots());
    CHECK_TRUE(pair.host.snapshot().has_value());
    CHECK_TRUE(pair.guest.snapshot().has_value());

    // Explicit leave must discard the previous battle publication and room state.
    pair.guest.leave();
    pair.host.leave();
    CHECK_EQ(pair.host.room().phase, net::RoomPhase::Offline);
    CHECK_EQ(pair.guest.room().phase, net::RoomPhase::Offline);
    CHECK_FALSE(pair.host.snapshot().has_value());
    CHECK_FALSE(pair.guest.snapshot().has_value());

    // Reuse the same session objects and transport wrappers for another room.
    CHECK_EQ(pair.host.host(0).code, sts::Error::Ok);
    const auto newPort = pair.host.room().port;
    CHECK_NE(newPort, 0u);
    CHECK_EQ(pair.guest.join("127.0.0.1", newPort).code, sts::Error::Ok);
    CHECK_TRUE(pair.pumpUntil([&]() {
        return pair.host.room().peerConnected && pair.guest.room().peerConnected &&
            pair.host.room().phase == net::RoomPhase::Lobby &&
            pair.guest.room().phase == net::RoomPhase::Lobby;
    }));

    CHECK_FALSE(pair.host.snapshot().has_value());
    CHECK_FALSE(pair.guest.snapshot().has_value());
    CHECK_TRUE(pair.host.room().characters[0].empty());
    CHECK_TRUE(pair.host.room().characters[1].empty());
    CHECK_FALSE(pair.host.room().ready[0]);
    CHECK_FALSE(pair.host.room().ready[1]);

    CHECK_EQ(pair.host.selectCharacter("hayek").code, sts::Error::Ok);
    CHECK_EQ(pair.guest.selectCharacter("lainly").code, sts::Error::Ok);
    CHECK_EQ(pair.host.ready(true).code, sts::Error::Ok);
    CHECK_EQ(pair.guest.ready(true).code, sts::Error::Ok);
    CHECK_TRUE(pair.pumpUntil([&]() {
        return pair.host.room().ready[0] && pair.host.room().ready[1] &&
            pair.guest.room().ready[0] && pair.guest.room().ready[1];
    }));
    std::cout << "Co-op session rehost/rejoin after leave without stale state PASS\n";
}


 
// ===========================================================================
// N10 (A session can be rehosted/rejoined after an unexpected peer disconnect)
// ===========================================================================
void testN10_RehostAfterUnexpectedDisconnect() {
    CoopPair pair;
    CHECK_TRUE(pair.connectAndReady("hayek", "lainly"));
    CHECK_EQ(pair.host.startBattle(910u).code, sts::Error::Ok);
    CHECK_TRUE(pair.syncSnapshots());

    // Simulate an abrupt peer exit while the battle is active.
    pair.guest.leave();
    CHECK_TRUE(pair.pumpUntil([&]() {
        return pair.host.room().phase == net::RoomPhase::Offline;
    }));
    CHECK_FALSE(pair.host.room().peerConnected);
    // lost() retains the last complete snapshot for display. A new host()
    // must clear that old publication before the same object is reused.
    CHECK_TRUE(pair.host.snapshot().has_value());

    CHECK_EQ(pair.host.host(0).code, sts::Error::Ok);
    const auto port = pair.host.room().port;
    CHECK_NE(port, 0u);
    CHECK_EQ(pair.guest.join("127.0.0.1", port).code, sts::Error::Ok);
    CHECK_TRUE(pair.pumpUntil([&]() {
        return pair.host.room().peerConnected && pair.guest.room().peerConnected &&
            pair.host.room().phase == net::RoomPhase::Lobby &&
            pair.guest.room().phase == net::RoomPhase::Lobby;
    }));

    CHECK_FALSE(pair.host.snapshot().has_value());
    CHECK_FALSE(pair.guest.snapshot().has_value());
    CHECK_TRUE(pair.host.room().characters[0].empty());
    CHECK_TRUE(pair.host.room().characters[1].empty());
    CHECK_FALSE(pair.host.room().ready[0]);
    CHECK_FALSE(pair.host.room().ready[1]);

    CHECK_EQ(pair.host.selectCharacter("hayek").code, sts::Error::Ok);
    CHECK_EQ(pair.guest.selectCharacter("lainly").code, sts::Error::Ok);
    CHECK_TRUE(pair.pumpUntil([&]() {
        return pair.host.room().characters[0] == "hayek" &&
            pair.host.room().characters[1] == "lainly" &&
            pair.guest.room().characters[0] == "hayek" &&
            pair.guest.room().characters[1] == "lainly";
    }));
    CHECK_EQ(pair.host.ready(true).code, sts::Error::Ok);
    CHECK_EQ(pair.guest.ready(true).code, sts::Error::Ok);
    CHECK_TRUE(pair.pumpUntil([&]() {
        return pair.host.room().ready[0] && pair.host.room().ready[1] &&
            pair.guest.room().ready[0] && pair.guest.room().ready[1];
    }));
    std::cout << "Co-op session rehost/rejoin after unexpected disconnect PASS\n";
}


 
// ===========================================================================
// N11 (Unexpected exceptions during tick close the session deterministically)
// ===========================================================================
void testN11_TickExceptionClosesSession() {
    CoopCatalog catalog;
    net::CoopSession session(catalog, []() -> std::uint64_t {
        throw std::runtime_error("injected clock failure");
    });
    CHECK_EQ(session.host(0).code, sts::Error::Ok);
    CHECK_EQ(session.room().phase, net::RoomPhase::Lobby);

    std::vector<net::CoopNotice> notices;
    bool escaped = false;
    try {
        notices = session.poll();
    } catch (...) {
        escaped = true;
    }
    CHECK_FALSE(escaped);
    CHECK_EQ(session.room().phase, net::RoomPhase::Offline);
    CHECK_FALSE(session.room().peerConnected);
    bool disconnected = false;
    for (const auto& notice : notices) {
        if (notice.kind == net::Notice::Disconnected) {
            disconnected = true;
            CHECK_EQ(notice.result.code, sts::Error::BadResult);
        }
    }
    CHECK_TRUE(disconnected);
    session.leave();
    CHECK_EQ(session.room().phase, net::RoomPhase::Offline);
}


 
// ===========================================================================
// N12 (A clock failure during join rolls back the connecting transport)
// ===========================================================================
void testN12_JoinClockExceptionRollsBack() {
    net::TcpServer fakeHost;
    CHECK_TRUE(fakeHost.listen(0));
    if (fakeHost.port() == 0) return;

    CoopCatalog catalog;
    net::CoopSession session(catalog, []() -> std::uint64_t {
        throw std::runtime_error("injected join clock failure");
    });
    sts::Result result;
    bool escaped = false;
    try {
        result = session.join("127.0.0.1", fakeHost.port());
    } catch (...) {
        escaped = true;
    }
    CHECK_FALSE(escaped);
    CHECK_EQ(result.code, sts::Error::BadResult);
    CHECK_EQ(session.room().phase, net::RoomPhase::Offline);
    CHECK_FALSE(session.room().peerConnected);
    session.leave();
    fakeHost.close();
}

// ===========================================================================
// N13 (A backwards clock closes the session before elapsed-time underflow)
// ===========================================================================
void testN13_BackwardsClockClosesSession() {
    net::TcpServer fakeHost;
    CHECK_TRUE(fakeHost.listen(0));
    if (fakeHost.port() == 0) return;

    CoopCatalog catalog;
    int clockCalls = 0;
    net::CoopSession session(catalog, [&clockCalls]() -> std::uint64_t {
        return clockCalls++ == 0 ? 100 : 99;
    });
    CHECK_EQ(session.join("127.0.0.1", fakeHost.port()).code, sts::Error::Ok);

    std::vector<net::CoopNotice> notices;
    bool escaped = false;
    try {
        notices = session.poll();
    } catch (...) {
        escaped = true;
    }
    CHECK_FALSE(escaped);
    CHECK_EQ(session.room().phase, net::RoomPhase::Offline);
    CHECK_FALSE(session.room().peerConnected);
    bool disconnected = false;
    for (const auto& notice : notices) {
        if (notice.kind == net::Notice::Disconnected) {
            disconnected = true;
            CHECK_EQ(notice.result.code, sts::Error::BadResult);
        }
    }
    CHECK_TRUE(disconnected);
    session.leave();
    fakeHost.close();
}

// ===========================================================================
// N14 (Guest rejects unpaired/duplicate battle notifications and clears staged state)
// ===========================================================================
void testN14_GuestRejectsInvalidSnapshotEventPairing() {
    const std::vector<std::string> snapshot{
        "77", "1", "123", "1", "0", "-1",
        "hayek", "0", u8"战士·哈耶克", "80", "80", "0", "0", "0",
        "3", "10", "0", "0", "0", "1", "veteran_gloves",
        "hayek", "1", u8"战士·哈耶克", "80", "80", "0", "0", "0",
        "3", "10", "0", "0", "0", "1", "veteran_gloves",
        "2", "Enemy", "31", "31", "0", "0", "0",
        "0", "3", "1", "0", "0", ""
    };
    const net::Message eventList{net::Msg::EventList, {"77", "1", "0"}};
    // 0: EventList without Snapshot; 1: duplicate Snapshot while pairing;
    // 2: duplicate EventList after a successful pair; 3: disconnect mid-pair.
    for (int scenario = 0; scenario != 4; ++scenario) {
        auto catalog = sts::makeMock();
        net::TcpServer fakeHost;
        CHECK_TRUE(fakeHost.listen(0));
        if (fakeHost.port() == 0) continue;
        net::CoopSession guest(*catalog);
        CHECK_EQ(guest.join("127.0.0.1", fakeHost.port()).code, sts::Error::Ok);
        std::vector<net::Message> hostIncoming;
        auto pump = [&]() { fakeHost.poll(hostIncoming); return guest.poll(); };
        bool gotHello = false;
        for (int i = 0; i < 500 && !gotHello; ++i) {
            pump();
            for (const auto& message : hostIncoming)
                if (message.type == net::Msg::Hello) gotHello = true;
            if (!gotHello) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_TRUE(gotHello);
        if (!gotHello) continue;
        CHECK_TRUE(fakeHost.send({net::Msg::Room, {"hayek", "hayek", "0", "0"}}));
        bool inLobby = false;
        for (int i = 0; i < 500 && !inLobby; ++i) {
            pump();
            inLobby = guest.room().phase == net::RoomPhase::Lobby && guest.room().peerConnected;
            if (!inLobby) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_TRUE(inLobby);
        if (!inLobby) continue;

        bool started = false, disconnected = false;
        auto collect = [&](const std::vector<net::CoopNotice>& notices) {
            for (const auto& notice : notices) {
                started = started || notice.kind == net::Notice::Started;
                disconnected = disconnected || notice.kind == net::Notice::Disconnected;
            }
        };
        if (scenario == 0) {
            CHECK_TRUE(fakeHost.send(eventList));
            for (int i = 0; i < 500 && !disconnected; ++i) {
                collect(pump());
                if (!disconnected) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            CHECK_TRUE(disconnected);
            CHECK_FALSE(guest.snapshot().has_value());
            CHECK_EQ(guest.room().phase, net::RoomPhase::Offline);
        } else if (scenario == 1) {
            CHECK_TRUE(fakeHost.send({net::Msg::StartBattle, snapshot}));
            CHECK_TRUE(fakeHost.send({net::Msg::Snapshot, snapshot}));
            for (int i = 0; i < 500 && !disconnected; ++i) {
                collect(pump());
                if (!disconnected) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            CHECK_TRUE(disconnected);
            CHECK_FALSE(started);
            CHECK_FALSE(guest.snapshot().has_value());
            CHECK_EQ(guest.room().phase, net::RoomPhase::Offline);
        } else if (scenario == 2) {
            CHECK_TRUE(fakeHost.send({net::Msg::StartBattle, snapshot}));
            CHECK_TRUE(fakeHost.send(eventList));
            for (int i = 0; i < 500 && !started; ++i) {
                collect(pump());
                if (!started) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            CHECK_TRUE(started);
            CHECK_TRUE(guest.snapshot().has_value());
            if (guest.snapshot()) CHECK_EQ(guest.snapshot()->revision, 1u);
            CHECK_TRUE(fakeHost.send(eventList));
            for (int i = 0; i < 500 && !disconnected; ++i) {
                collect(pump());
                if (!disconnected) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            CHECK_TRUE(disconnected);
            CHECK_TRUE(guest.snapshot().has_value());
            if (guest.snapshot()) CHECK_EQ(guest.snapshot()->revision, 1u);
            CHECK_EQ(guest.room().phase, net::RoomPhase::Offline);
        } else {
            CHECK_TRUE(fakeHost.send({net::Msg::StartBattle, snapshot}));
            for (int i = 0; i < 500 && !guest.snapshot().has_value() &&
                 guest.room().phase == net::RoomPhase::Lobby; ++i) {
                collect(pump());
                if (!guest.snapshot().has_value() && guest.room().phase == net::RoomPhase::Lobby)
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            CHECK_FALSE(started);
            CHECK_FALSE(guest.snapshot().has_value());
            CHECK_EQ(guest.room().phase, net::RoomPhase::Lobby);
            fakeHost.close();
            for (int i = 0; i < 500 && !disconnected; ++i) {
                collect(guest.poll());
                if (!disconnected) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            CHECK_TRUE(disconnected);
            CHECK_FALSE(guest.snapshot().has_value());
            CHECK_EQ(guest.room().phase, net::RoomPhase::Offline);
        }
        guest.leave();
        fakeHost.close();
    }
}


// ===========================================================================
// N15 (A completed battle can return to lobby and start a fresh battle on the same TCP pair)
// ===========================================================================
void testN15_RestartBattleAfterTerminalRoomTransition() {
    CoopCatalog catalog;
    sts::Character striker{"hayek", "Hayek", "Test", 80, 3,
                            {"strike", "strike", "strike", "strike", "strike"}, {}};
    catalog.setCharacters({striker});

    CoopPair pair(&catalog);
    CHECK_TRUE(pair.connectAndReady("hayek", "hayek"));

    net::CoopEncounter encounter;
    encounter.baseHp = 3; // Co-op scaling produces 6 HP; one Strike is lethal.
    encounter.name = "Restart Sentinel";
    encounter.pattern = {{sts::IntentKind::Stunned, 0, 0, 0, 0, {}}};

    CHECK_EQ(pair.host.startBattle(1501u, encounter).code, sts::Error::Ok);
    CHECK_TRUE(pair.syncSnapshots());
    if (!pair.host.snapshot() || !pair.guest.snapshot()) return;
    const std::uint64_t firstBattleId = pair.host.snapshot()->battleId;
    CHECK_EQ(pair.host.snapshot()->revision, 1u);
    CHECK_EQ(pair.guest.snapshot()->battleId, firstBattleId);

    const auto firstStrike = pair.host.snapshot()->players[0].hand.front().instance;
    CHECK_EQ(pair.host.playCard(firstBattleId, 1u, firstStrike, 2).code, sts::Error::Ok);
    CHECK_TRUE(pair.pumpUntil([&]() {
        return pair.host.snapshot() && pair.guest.snapshot() &&
               pair.host.snapshot()->won == std::optional<bool>(true) &&
               pair.guest.snapshot()->won == std::optional<bool>(true) &&
               pair.host.room().phase == net::RoomPhase::Lobby &&
               pair.guest.room().phase == net::RoomPhase::Lobby;
    }));
    CHECK_TRUE(snapshotsEqual(*pair.host.snapshot(), *pair.guest.snapshot()));
    CHECK_FALSE(pair.host.room().ready[0]);
    CHECK_FALSE(pair.host.room().ready[1]);
    CHECK_FALSE(pair.guest.room().ready[0]);
    CHECK_FALSE(pair.guest.room().ready[1]);

    // Re-arm both players only after both peers have consumed the terminal
    // BattleEnd + Room transition from the first battle.
    CHECK_EQ(pair.host.ready(true).code, sts::Error::Ok);
    CHECK_EQ(pair.guest.ready(true).code, sts::Error::Ok);
    CHECK_TRUE(pair.pumpUntil([&]() {
        return pair.host.room().phase == net::RoomPhase::Lobby &&
               pair.guest.room().phase == net::RoomPhase::Lobby &&
               pair.host.room().ready[0] && pair.host.room().ready[1] &&
               pair.guest.room().ready[0] && pair.guest.room().ready[1];
    }));

    CHECK_EQ(pair.host.startBattle(1502u, encounter).code, sts::Error::Ok);
    const auto secondHost = pair.host.snapshot();
    CHECK_TRUE(secondHost.has_value());
    if (!secondHost) return;
    const std::uint64_t secondBattleId = secondHost->battleId;
    CHECK_NE(secondBattleId, firstBattleId);
    CHECK_TRUE(secondBattleId > firstBattleId);
    CHECK_EQ(secondHost->revision, 1u);
    CHECK_FALSE(secondHost->won.has_value());
    CHECK_EQ(pair.host.room().phase, net::RoomPhase::Battle);

    CHECK_TRUE(pair.pumpUntil([&]() {
        return pair.guest.snapshot() &&
               pair.guest.snapshot()->battleId == secondBattleId &&
               pair.guest.snapshot()->revision == 1u &&
               pair.guest.room().phase == net::RoomPhase::Battle;
    }));
    CHECK_TRUE(snapshotsEqual(*pair.host.snapshot(), *pair.guest.snapshot()));
    CHECK_FALSE(pair.guest.snapshot()->won.has_value());
    CHECK_EQ(pair.guest.snapshot()->activeSlot, 0);

    auto sawSecondStart = [&](const std::vector<net::CoopNotice>& notices) {
        for (const auto& notice : notices) {
            if (notice.kind == net::Notice::Started && notice.battleId == secondBattleId &&
                notice.revision == 1u) return true;
        }
        return false;
    };
    CHECK_TRUE(sawSecondStart(pair.hostNotices));
    CHECK_TRUE(sawSecondStart(pair.guestNotices));
}


// ===========================================================================
// N16 (A delayed terminal notification from the previous battle cannot end the new battle)
// ===========================================================================
void testN16_RejectsStaleBattleEndAfterRestart() {
    const std::vector<std::string> firstTerminalSnapshot{
        "77", "1", "123", "1", "-1", "1",
        "hayek", "0", u8"战士·哈耶克", "80", "80", "0", "0", "0",
        "3", "10", "0", "0", "0", "1", "veteran_gloves",
        "hayek", "1", u8"战士·哈耶克", "80", "80", "0", "0", "0",
        "3", "10", "0", "0", "0", "1", "veteran_gloves",
        "2", "Enemy", "31", "0", "0", "0", "0",
        "0", "3", "1", "0", "0", ""
    };
    auto secondSnapshot = firstTerminalSnapshot;
    secondSnapshot[0] = "78";
    secondSnapshot[4] = "0";
    secondSnapshot[5] = "-1";
    secondSnapshot[39] = "31";
    const net::Message firstEvents{net::Msg::EventList, {"77", "1", "0"}};
    const net::Message secondEvents{net::Msg::EventList, {"78", "1", "0"}};

    auto catalog = sts::makeMock();
    net::TcpServer fakeHost;
    CHECK_TRUE(fakeHost.listen(0));
    if (fakeHost.port() == 0) return;

    net::CoopSession guest(*catalog);
    CHECK_EQ(guest.join("127.0.0.1", fakeHost.port()).code, sts::Error::Ok);
    std::vector<net::Message> hostIncoming;
    auto pump = [&]() {
        fakeHost.poll(hostIncoming);
        return guest.poll();
    };
    auto waitFor = [&](const std::function<bool()>& condition) {
        for (int i = 0; i < 500 && !condition(); ++i) {
            pump();
            if (!condition()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return condition();
    };

    CHECK_TRUE(waitFor([&]() {
        return std::any_of(hostIncoming.begin(), hostIncoming.end(),
            [](const net::Message& m) { return m.type == net::Msg::Hello; });
    }));
    CHECK_TRUE(fakeHost.send({net::Msg::Room, {"hayek", "hayek", "0", "0"}}));
    CHECK_TRUE(waitFor([&]() {
        return guest.room().phase == net::RoomPhase::Lobby && guest.room().peerConnected;
    }));

    // Complete battle 77, including its terminal snapshot/event pair and room reset.
    CHECK_TRUE(fakeHost.send({net::Msg::StartBattle, firstTerminalSnapshot}));
    CHECK_TRUE(fakeHost.send(firstEvents));
    CHECK_TRUE(waitFor([&]() {
        return guest.snapshot() && guest.snapshot()->battleId == 77u &&
               guest.snapshot()->won == std::optional<bool>(true);
    }));
    CHECK_TRUE(fakeHost.send({net::Msg::BattleEnd, {"77", "1", "1"}}));
    CHECK_TRUE(fakeHost.send({net::Msg::Room, {"hayek", "hayek", "0", "0"}}));
    CHECK_TRUE(waitFor([&]() {
        return guest.room().phase == net::RoomPhase::Lobby;
    }));

    // Start battle 78 and let the guest commit its complete first revision.
    CHECK_TRUE(fakeHost.send({net::Msg::StartBattle, secondSnapshot}));
    CHECK_TRUE(fakeHost.send(secondEvents));
    CHECK_TRUE(waitFor([&]() {
        return guest.room().phase == net::RoomPhase::Battle &&
               guest.snapshot() && guest.snapshot()->battleId == 78u &&
               guest.snapshot()->revision == 1u;
    }));
    CHECK_FALSE(guest.snapshot()->won.has_value());

    // A delayed rejection for battle 77 must not be displayed as a verdict
    // for the now-active battle 78. A matching rejection for 78 remains visible.
    CHECK_TRUE(fakeHost.send({net::Msg::ActionRejected, {
        std::to_string(static_cast<int>(sts::Error::Stale)), "old battle request", "77", "1"
    }}));
    bool sawOldRejection = false;
    for (int i = 0; i < 50; ++i) {
        for (const auto& notice : guest.poll())
            sawOldRejection = sawOldRejection || notice.kind == net::Notice::Rejected;
        if (sawOldRejection) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK_FALSE(sawOldRejection);
    CHECK_TRUE(fakeHost.send({net::Msg::ActionRejected, {
        std::to_string(static_cast<int>(sts::Error::Stale)), "current battle request", "78", "1"
    }}));
    bool sawCurrentRejection = false;
    for (int i = 0; i < 500 && !sawCurrentRejection; ++i) {
        for (const auto& notice : guest.poll()) {
            if (notice.kind == net::Notice::Rejected &&
                notice.battleId == 78u && notice.revision == 1u &&
                notice.result.message == "current battle request")
                sawCurrentRejection = true;
        }
        if (!sawCurrentRejection) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK_TRUE(sawCurrentRejection);

    // A late BattleEnd from battle 77 is a protocol violation, not a command
    // that may terminate battle 78. close() must retain the last good snapshot.
    CHECK_TRUE(fakeHost.send({net::Msg::BattleEnd, {"77", "1", "1"}}));
    bool disconnected = false;
    for (int i = 0; i < 500 && !disconnected; ++i) {
        for (const auto& notice : pump())
            disconnected = disconnected || notice.kind == net::Notice::Disconnected;
        if (!disconnected) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK_TRUE(disconnected);
    CHECK_EQ(guest.room().phase, net::RoomPhase::Offline);
    CHECK_FALSE(guest.room().peerConnected);
    CHECK_TRUE(guest.snapshot().has_value());
    if (guest.snapshot()) {
        CHECK_EQ(guest.snapshot()->battleId, 78u);
        CHECK_EQ(guest.snapshot()->revision, 1u);
        CHECK_FALSE(guest.snapshot()->won.has_value());
    }
    guest.leave();
    fakeHost.close();
}

// ===========================================================================
// N24 (Guest accepts every supported wire enemy-intent variant)
// ===========================================================================
void testN24_GuestAcceptsSupportedIntentVariants() {
    const std::vector<std::string> baseSnapshot{
        "77", "1", "123", "1", "0", "-1",
        "hayek", "0", u8"战士·哈耶克", "80", "80", "0", "0", "0",
        "3", "10", "0", "0", "0", "1", "veteran_gloves",
        "hayek", "1", u8"战士·哈耶克", "80", "80", "0", "0", "0",
        "3", "10", "0", "0", "0", "1", "veteran_gloves",
        "2", "Enemy", "31", "31", "0", "0", "0",
        "0", "3", "1", "0", "0", ""
    };
    for (int scenario = 0; scenario != 10; ++scenario) {
        auto catalog = sts::makeMock();
        net::TcpServer fakeHost;
        CHECK_TRUE(fakeHost.listen(0));
        if (fakeHost.port() == 0) continue;

        net::CoopSession guest(*catalog);
        CHECK_EQ(guest.join("127.0.0.1", fakeHost.port()).code, sts::Error::Ok);
        std::vector<net::Message> hostIncoming;
        auto pump = [&]() {
            fakeHost.poll(hostIncoming);
            return guest.poll();
        };
        auto waitFor = [&](const std::function<bool()>& condition) {
            for (int i = 0; i < 500 && !condition(); ++i) {
                pump();
                if (!condition()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            return condition();
        };
        CHECK_TRUE(waitFor([&]() {
            return std::any_of(hostIncoming.begin(), hostIncoming.end(),
                [](const net::Message& m) { return m.type == net::Msg::Hello; });
        }));
        CHECK_TRUE(fakeHost.send({net::Msg::Room, {"hayek", "hayek", "0", "0"}}));
        CHECK_TRUE(waitFor([&]() {
            return guest.room().phase == net::RoomPhase::Lobby &&
                   guest.room().peerConnected;
        }));

        auto snapshot = baseSnapshot;
        if (scenario == 0) {
            snapshot[13] = "4";
            snapshot.insert(snapshot.begin() + 14,
                {"strength", "-3", "weak", "1", "vulnerable", "2", "poison", "3"});
        }
        const auto intent = snapshot.size() - 6;
        switch (scenario) {
        case 0: break; // Attack plus all valid unit status keys
        case 1:
            snapshot[intent] = "1"; snapshot[intent + 1] = "0";
            snapshot[intent + 2] = "0"; snapshot[intent + 3] = "5";
            break; // Defend
        case 2:
            snapshot[intent] = "2"; snapshot[intent + 1] = "0";
            snapshot[intent + 2] = "0"; snapshot[intent + 4] = "2";
            snapshot[intent + 5] = "strength";
            break; // Buff strength
        case 3:
            snapshot[intent] = "3"; snapshot[intent + 1] = "0";
            snapshot[intent + 2] = "0"; snapshot[intent + 4] = "-1";
            snapshot[intent + 5] = "strength";
            break; // Debuff strength
        case 4:
            snapshot[intent] = "3"; snapshot[intent + 1] = "0";
            snapshot[intent + 2] = "0"; snapshot[intent + 4] = "3";
            snapshot[intent + 5] = "corrosion";
            break; // Debuff shield loss
        case 5:
            snapshot[intent] = "3"; snapshot[intent + 1] = "0";
            snapshot[intent + 2] = "0"; snapshot[intent + 4] = "2";
            snapshot[intent + 5] = "weak";
            break; // Debuff weak
        case 6:
            snapshot[intent] = "4"; snapshot[intent + 1] = "0";
            snapshot[intent + 2] = "0"; snapshot[intent + 3] = "5";
            break; // Burrow
        case 7:
            snapshot[intent] = "5"; snapshot[intent + 1] = "0";
            snapshot[intent + 2] = "0";
            break; // Stunned
        case 8:
            snapshot[intent] = "6"; snapshot[intent + 1] = "0";
            snapshot[intent + 2] = "0";
            break; // Unknown placeholder
        }
        CHECK_TRUE(fakeHost.send({net::Msg::StartBattle, snapshot}));
        CHECK_TRUE(fakeHost.send({net::Msg::EventList, {"77", "1", "0"}}));
        CHECK_TRUE(waitFor([&]() {
            return guest.room().phase == net::RoomPhase::Battle &&
                   guest.snapshot() && guest.snapshot()->battleId == 77u &&
                   guest.snapshot()->revision == 1u;
        }));
        CHECK_FALSE(guest.snapshot()->won.has_value());
        guest.leave();
        fakeHost.close();
    }
}

// ===========================================================================
// N29 (Guest rejects event IDs that do not match the event kind)
// ===========================================================================
void testN29_GuestRejectsInvalidEventActorsAndTargets() {
    const std::vector<std::string> liveSnapshot{
        "77", "1", "123", "1", "0", "-1",
        "hayek", "0", u8"战士·哈耶克", "80", "80", "0", "0", "0",
        "3", "10", "0", "0", "0", "1", "veteran_gloves",
        "hayek", "1", u8"战士·哈耶克", "80", "80", "0", "0", "0",
        "3", "10", "0", "0", "0", "1", "veteran_gloves",
        "2", "Enemy", "31", "31", "0", "0", "0",
        "0", "3", "1", "0", "0", ""
    };
    const std::vector<net::Message> malformed{
        {net::Msg::EventList, {"77", "1", "1", "card", "2", "2", "1", "0", "strike"}},
        {net::Msg::EventList, {"77", "1", "1", "turn", "0", "0", "0", "0", "turn"}},
        {net::Msg::EventList, {"77", "1", "1", "poison", "0", "2", "1", "0", "poison"}}
    };
    for (const auto& eventList : malformed) {
        auto catalog = sts::makeMock();
        net::TcpServer fakeHost;
        CHECK_TRUE(fakeHost.listen(0));
        if (fakeHost.port() == 0) continue;
        net::CoopSession guest(*catalog);
        CHECK_EQ(guest.join("127.0.0.1", fakeHost.port()).code, sts::Error::Ok);
        std::vector<net::Message> hostIncoming;
        auto pump = [&]() { fakeHost.poll(hostIncoming); return guest.poll(); };
        auto waitFor = [&](const std::function<bool()>& condition) {
            for (int i = 0; i < 500 && !condition(); ++i) {
                pump();
                if (!condition()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            return condition();
        };
        CHECK_TRUE(waitFor([&]() {
            return std::any_of(hostIncoming.begin(), hostIncoming.end(),
                [](const net::Message& m) { return m.type == net::Msg::Hello; });
        }));
        CHECK_TRUE(fakeHost.send({net::Msg::Room, {"hayek", "hayek", "0", "0"}}));
        CHECK_TRUE(waitFor([&]() {
            return guest.room().phase == net::RoomPhase::Lobby && guest.room().peerConnected;
        }));
        CHECK_TRUE(fakeHost.send({net::Msg::StartBattle, liveSnapshot}));
        CHECK_TRUE(fakeHost.send(eventList));
        bool disconnected = false;
        for (int i = 0; i < 500 && !disconnected; ++i) {
            for (const auto& notice : pump())
                disconnected = disconnected || notice.kind == net::Notice::Disconnected;
            if (!disconnected) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_TRUE(disconnected);
        CHECK_EQ(guest.room().phase, net::RoomPhase::Offline);
        CHECK_FALSE(guest.snapshot().has_value());
        guest.leave();
        fakeHost.close();
    }
}

// ===========================================================================
// N26 (Guest rejects outcome events that contradict their paired snapshot)
// ===========================================================================
void testN26_GuestRejectsContradictoryOutcomeEvents() {
    const std::vector<std::string> liveSnapshot{
        "77", "1", "123", "1", "0", "-1",
        "hayek", "0", u8"战士·哈耶克", "80", "80", "0", "0", "0",
        "3", "10", "0", "0", "0", "1", "veteran_gloves",
        "hayek", "1", u8"战士·哈耶克", "80", "80", "0", "0", "0",
        "3", "10", "0", "0", "0", "1", "veteran_gloves",
        "2", "Enemy", "31", "31", "0", "0", "0",
        "0", "3", "1", "0", "0", ""
    };
    // Scenario 10 covers the real post-victory revive contract; scenario 11
    // rejects a revive amount that contradicts the terminal snapshot.
    for (int scenario = 0; scenario != 12; ++scenario) {
        auto catalog = sts::makeMock();
        net::TcpServer fakeHost;
        CHECK_TRUE(fakeHost.listen(0));
        if (fakeHost.port() == 0) continue;

        net::CoopSession guest(*catalog);
        CHECK_EQ(guest.join("127.0.0.1", fakeHost.port()).code, sts::Error::Ok);
        std::vector<net::Message> hostIncoming;
        auto pump = [&]() {
            fakeHost.poll(hostIncoming);
            return guest.poll();
        };
        auto waitFor = [&](const std::function<bool()>& condition) {
            for (int i = 0; i < 500 && !condition(); ++i) {
                pump();
                if (!condition()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            return condition();
        };
        CHECK_TRUE(waitFor([&]() {
            return std::any_of(hostIncoming.begin(), hostIncoming.end(),
                [](const net::Message& m) { return m.type == net::Msg::Hello; });
        }));
        CHECK_TRUE(fakeHost.send({net::Msg::Room, {"hayek", "hayek", "0", "0"}}));
        CHECK_TRUE(waitFor([&]() {
            return guest.room().phase == net::RoomPhase::Lobby &&
                   guest.room().peerConnected;
        }));

        auto snapshot = liveSnapshot;
        std::string kind = "victory";
        if (scenario == 1) {
            snapshot[4] = "-1";
            snapshot[5] = "1";
            snapshot[39] = "0";
            kind = "defeat";
        } else if (scenario == 2) {
            kind = "revive";
        } else if (scenario >= 3) {
            snapshot[4] = "-1";
            snapshot[5] = "1";
            snapshot[39] = "0";
            if (scenario == 4 || scenario == 10 || scenario == 11)
                snapshot[10] = "40"; // Post-battle HP after revival.
        }
        CHECK_TRUE(fakeHost.send({net::Msg::StartBattle, snapshot}));
        if (scenario == 7) {
            // A terminal snapshot without an outcome event is invalid unless
            // the batch explicitly carries gap=true.
            CHECK_TRUE(fakeHost.send({net::Msg::EventList, {"77", "1", "0"}}));
        } else if (scenario == 8) {
            // An explicit empty gap batch may replace the missing terminal log.
            CHECK_TRUE(fakeHost.send({net::Msg::EventList, {"77", "1", "0", "1"}}));
            CHECK_TRUE(fakeHost.send({net::Msg::BattleEnd, {"77", "1", "1"}}));
            CHECK_TRUE(fakeHost.send({net::Msg::Room, {"hayek", "hayek", "0", "0"}}));
        } else if (scenario == 9) {
            // The outcome is the core's final event; no ordinary event may follow it.
            CHECK_TRUE(fakeHost.send({net::Msg::EventList, {
                "77", "1", "2",
                "victory", "-1", "-1", "0", "0", "战斗胜利",
                "system", "0", "-1", "1", "0", "unexpected-after-outcome"
            }}));
        } else if (scenario == 10) {
            // The wire snapshot already contains post-battle HP (80 / 2 = 40).
            CHECK_TRUE(fakeHost.send({net::Msg::EventList, {
                "77", "1", "2",
                "victory", "-1", "-1", "0", "0", "战斗胜利",
                "revive", "0", "0", "40", "0", ""
            }}));
            CHECK_TRUE(fakeHost.send({net::Msg::BattleEnd, {"77", "1", "1"}}));
            CHECK_TRUE(fakeHost.send({net::Msg::Room, {"hayek", "hayek", "0", "0"}}));
        } else if (scenario == 11) {
            // A revive event must report the same post-battle HP as the
            // terminal snapshot and the core's half-max-HP carry-over rule.
            CHECK_TRUE(fakeHost.send({net::Msg::EventList, {
                "77", "1", "2",
                "victory", "-1", "-1", "0", "0", "战斗胜利",
                "revive", "0", "0", "39", "0", ""
            }}));
        } else if (scenario == 5) {
            CHECK_TRUE(fakeHost.send({net::Msg::EventList, {
                "77", "1", "1",
                "victory", "0", "-1", "0", "0", "战斗胜利"
            }}));
        } else if (scenario == 6) {
            CHECK_TRUE(fakeHost.send({net::Msg::EventList, {
                "77", "1", "2",
                "victory", "-1", "-1", "0", "0", "战斗胜利",
                "victory", "-1", "-1", "0", "0", "战斗胜利"
            }}));
        } else if (scenario == 3) {
            CHECK_TRUE(fakeHost.send({net::Msg::EventList, {
                "77", "1", "2",
                "victory", "-1", "-1", "0", "0", "战斗胜利",
                "revive", "0", "0", "1", "0", ""
            }}));
        } else if (scenario == 4) {
            CHECK_TRUE(fakeHost.send({net::Msg::EventList, {
                "77", "1", "3",
                "victory", "-1", "-1", "0", "0", "战斗胜利",
                "revive", "0", "0", "40", "0", "",
                "revive", "0", "0", "40", "0", ""
            }}));
        } else {
            CHECK_TRUE(fakeHost.send({net::Msg::EventList,
                {"77", "1", "1", kind, scenario == 2 ? "0" : "-1",
                 scenario == 2 ? "0" : "-1", "0", "0", ""}}));
        }
        bool disconnected = false;
        bool acceptedTerminalGap = false;
        bool sawReviveNotice = false;
        bool acceptedTerminalRevive = false;
        for (int i = 0; i < 500 && !disconnected &&
             !acceptedTerminalGap && !acceptedTerminalRevive; ++i) {
            for (const auto& notice : pump()) {
                disconnected = disconnected || notice.kind == net::Notice::Disconnected;
                if (notice.kind == net::Notice::Started || notice.kind == net::Notice::Updated)
                    sawReviveNotice = sawReviveNotice ||
                        std::any_of(notice.events.begin(), notice.events.end(),
                            [](const net::CoopEvent& event) {
                                return event.kind == "revive" && event.source == 0 &&
                                       event.target == 0 && event.amount == 40;
                            });
            }
            acceptedTerminalGap = scenario == 8 &&
                guest.room().phase == net::RoomPhase::Lobby &&
                guest.snapshot() && guest.snapshot()->won == std::optional<bool>(true);
            acceptedTerminalRevive = scenario == 10 && sawReviveNotice &&
                guest.room().phase == net::RoomPhase::Lobby &&
                guest.snapshot() && guest.snapshot()->won == std::optional<bool>(true);
            if (!disconnected && !acceptedTerminalGap && !acceptedTerminalRevive)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (scenario == 8 || scenario == 10) {
            CHECK_TRUE(scenario == 8 ? acceptedTerminalGap : acceptedTerminalRevive);
            CHECK_FALSE(disconnected);
            CHECK_EQ(guest.room().phase, net::RoomPhase::Lobby);
            CHECK_TRUE(guest.snapshot() && guest.snapshot()->won == std::optional<bool>(true));
            if (scenario == 10) {
                CHECK_EQ(guest.snapshot()->players[0].unit.hp, 40);
                CHECK_EQ(guest.snapshot()->players[0].unit.maxHp, 80);
                CHECK_FALSE(guest.snapshot()->players[0].isDead);
            }
        } else {
            CHECK_TRUE(disconnected);
            CHECK_EQ(guest.room().phase, net::RoomPhase::Offline);
            CHECK_FALSE(guest.snapshot().has_value());
        }
        guest.leave();
        fakeHost.close();
    }
}

// ===========================================================================
// N25 (Guest rejects unknown, negative, and duplicate unit statuses)
// ===========================================================================
void testN25_GuestRejectsInvalidUnitStatuses() {
    const std::vector<std::string> baseSnapshot{
        "77", "1", "123", "1", "0", "-1",
        "hayek", "0", u8"战士·哈耶克", "80", "80", "0", "0", "0",
        "3", "10", "0", "0", "0", "1", "veteran_gloves",
        "hayek", "1", u8"战士·哈耶克", "80", "80", "0", "0", "0",
        "3", "10", "0", "0", "0", "1", "veteran_gloves",
        "2", "Enemy", "31", "31", "0", "0", "0",
        "0", "3", "1", "0", "0", ""
    };
    for (int scenario = 0; scenario != 6; ++scenario) {
        auto catalog = sts::makeMock();
        net::TcpServer fakeHost;
        CHECK_TRUE(fakeHost.listen(0));
        if (fakeHost.port() == 0) continue;

        net::CoopSession guest(*catalog);
        CHECK_EQ(guest.join("127.0.0.1", fakeHost.port()).code, sts::Error::Ok);
        std::vector<net::Message> hostIncoming;
        auto pump = [&]() {
            fakeHost.poll(hostIncoming);
            return guest.poll();
        };
        auto waitFor = [&](const std::function<bool()>& condition) {
            for (int i = 0; i < 500 && !condition(); ++i) {
                pump();
                if (!condition()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            return condition();
        };
        CHECK_TRUE(waitFor([&]() {
            return std::any_of(hostIncoming.begin(), hostIncoming.end(),
                [](const net::Message& m) { return m.type == net::Msg::Hello; });
        }));
        CHECK_TRUE(fakeHost.send({net::Msg::Room, {"hayek", "hayek", "0", "0"}}));
        CHECK_TRUE(waitFor([&]() {
            return guest.room().phase == net::RoomPhase::Lobby &&
                   guest.room().peerConnected;
        }));

        auto forged = baseSnapshot;
        if (scenario == 0) {
            forged[13] = "1";
            forged.insert(forged.begin() + 14, {"not_a_status", "1"});
        } else if (scenario == 1) {
            forged[13] = "1";
            forged.insert(forged.begin() + 14, {"weak", "-1"});
        } else if (scenario == 2) {
            forged[13] = "1";
            forged.insert(forged.begin() + 14, {"strength", "-4"});
        } else if (scenario == 3) {
            forged[13] = "2";
            forged.insert(forged.begin() + 14,
                          {"strength", "1", "strength", "2"});
        } else if (scenario == 4) {
            forged[13] = "1";
            forged.insert(forged.begin() + 14, {"weak", "0"});
        } else {
            forged[13] = "5";
            forged.insert(forged.begin() + 14,
                {"strength", "1", "weak", "1", "vulnerable", "1",
                 "poison", "1", "strength", "2"});
        }
        CHECK_TRUE(fakeHost.send({net::Msg::StartBattle, forged}));
        bool disconnected = false;
        for (int i = 0; i < 500 && !disconnected; ++i) {
            for (const auto& notice : pump())
                disconnected = disconnected || notice.kind == net::Notice::Disconnected;
            if (!disconnected) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_TRUE(disconnected);
        CHECK_EQ(guest.room().phase, net::RoomPhase::Offline);
        CHECK_FALSE(guest.snapshot().has_value());
        guest.leave();
        fakeHost.close();
    }
}

// ===========================================================================
// N23 (Guest validates enemy-intent variants and snapshot battle-state invariants)
// ===========================================================================
void testN23_GuestRejectsMalformedIntentAndBattleState() {
    const std::vector<std::string> validSnapshot{
        "77", "1", "123", "1", "0", "-1",
        "hayek", "0", u8"战士·哈耶克", "80", "80", "0", "0", "0",
        "3", "10", "0", "0", "0", "1", "veteran_gloves",
        "hayek", "1", u8"战士·哈耶克", "80", "80", "0", "0", "0",
        "3", "10", "0", "0", "0", "1", "veteran_gloves",
        "2", "Enemy", "31", "31", "0", "0", "0",
        "0", "3", "1", "0", "0", ""
    };
    // Every mutation is syntactically valid. It must still be rejected because
    // its intent tag/fields or battle outcome cannot occur in the authoritative core.
    for (int scenario = 0; scenario != 10; ++scenario) {
        auto catalog = sts::makeMock();
        net::TcpServer fakeHost;
        CHECK_TRUE(fakeHost.listen(0));
        if (fakeHost.port() == 0) continue;

        net::CoopSession guest(*catalog);
        CHECK_EQ(guest.join("127.0.0.1", fakeHost.port()).code, sts::Error::Ok);
        std::vector<net::Message> hostIncoming;
        auto pump = [&]() {
            fakeHost.poll(hostIncoming);
            return guest.poll();
        };
        auto waitFor = [&](const std::function<bool()>& condition) {
            for (int i = 0; i < 500 && !condition(); ++i) {
                pump();
                if (!condition()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            return condition();
        };
        CHECK_TRUE(waitFor([&]() {
            return std::any_of(hostIncoming.begin(), hostIncoming.end(),
                [](const net::Message& m) { return m.type == net::Msg::Hello; });
        }));
        CHECK_TRUE(fakeHost.send({net::Msg::Room, {"hayek", "hayek", "0", "0"}}));
        CHECK_TRUE(waitFor([&]() {
            return guest.room().phase == net::RoomPhase::Lobby &&
                   guest.room().peerConnected;
        }));

        auto forged = validSnapshot;
        const auto intent = forged.size() - 6;
        switch (scenario) {
        case 0: forged[intent + 2] = "0"; break; // Attack must have at least one hit.
        case 1: forged[intent + 4] = "1"; forged[intent + 5] = "poison"; break;
        case 2: forged[intent] = "1"; forged[intent + 3] = "3"; break; // Defend cannot carry damage.
        case 3: forged[intent] = "2"; forged[intent + 4] = "-1"; forged[intent + 5] = "strength"; break;
        case 4: forged[intent] = "3"; forged[intent + 4] = "1"; forged[intent + 5] = "not_a_status"; break;
        case 5: forged[intent] = "5"; forged[intent + 3] = "1"; break; // Stunned has no payload.
        case 6: forged[4] = "-1"; forged[5] = "1"; break; // Victory while an enemy remains alive.
        case 7: forged[4] = "-1"; forged[5] = "0"; break; // Defeat while both players remain alive.
        case 8: forged[39] = "0"; break; // Nonterminal battle with no living enemy.
        case 9: forged[4] = "1"; forged[25] = "0"; break; // Active player is dead.
        }
        CHECK_TRUE(fakeHost.send({net::Msg::StartBattle, forged}));
        bool disconnected = false;
        for (int i = 0; i < 500 && !disconnected; ++i) {
            for (const auto& notice : pump())
                disconnected = disconnected || notice.kind == net::Notice::Disconnected;
            if (!disconnected) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_TRUE(disconnected);
        CHECK_EQ(guest.room().phase, net::RoomPhase::Offline);
        CHECK_FALSE(guest.snapshot().has_value());
        guest.leave();
        fakeHost.close();
    }
}

// ===========================================================================
// N21 (Guest rejects unknown hand cards, duplicate instances, and foreign relics)
// ===========================================================================
void testN21_GuestRejectsInvalidSnapshotContent() {
    const std::vector<std::string> validSnapshot{
        "77", "1", "123", "1", "0", "-1",
        "hayek", "0", u8"战士·哈耶克", "80", "80", "0", "0", "0",
        "3", "10", "0", "0", "0", "1", "veteran_gloves",
        "hayek", "1", u8"战士·哈耶克", "80", "80", "0", "0", "0",
        "3", "10", "0", "0", "0", "1", "veteran_gloves",
        "2", "Enemy", "31", "31", "0", "0", "0",
        "0", "3", "1", "0", "0", ""
    };
    // Unknown cards, duplicate hand instances, missing/duplicate/foreign relics,
    // and another character's exclusive cards must not enter a published snapshot.
    for (int scenario = 0; scenario != 10; ++scenario) {
        auto catalog = sts::makeMock();
        net::TcpServer fakeHost;
        CHECK_TRUE(fakeHost.listen(0));
        if (fakeHost.port() == 0) continue;

        net::CoopSession guest(*catalog);
        CHECK_EQ(guest.join("127.0.0.1", fakeHost.port()).code, sts::Error::Ok);
        std::vector<net::Message> hostIncoming;
        auto pump = [&]() {
            fakeHost.poll(hostIncoming);
            return guest.poll();
        };
        auto waitFor = [&](const std::function<bool()>& condition) {
            for (int i = 0; i < 500 && !condition(); ++i) {
                pump();
                if (!condition()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            return condition();
        };

        CHECK_TRUE(waitFor([&]() {
            return std::any_of(hostIncoming.begin(), hostIncoming.end(),
                [](const net::Message& m) { return m.type == net::Msg::Hello; });
        }));
        CHECK_TRUE(fakeHost.send({net::Msg::Room, {"hayek", "hayek", "0", "0"}}));
        CHECK_TRUE(waitFor([&]() {
            return guest.room().phase == net::RoomPhase::Lobby &&
                   guest.room().peerConnected;
        }));

        auto forged = validSnapshot;
        if (scenario == 0) {
            forged[18] = "1"; forged[15] = "9"; // one hand card
            forged.insert(forged.begin() + 19, {"1", "not_a_real_card"});
        } else if (scenario == 1) {
            forged[18] = "2"; forged[15] = "8";
            forged.insert(forged.begin() + 19,
                          {"1", "strike", "1", "defend"});
        } else if (scenario == 2) {
            forged[20] = "star_poker"; // replace the expected relic with a foreign one
        } else if (scenario == 3) {
            forged[18] = "1"; forged[15] = "9";
            forged.insert(forged.begin() + 19, {"1", "light_strike"});
        } else if (scenario == 4) {
            forged[19] = "0";
            forged.erase(forged.begin() + 20); // Omit the required equipped relic.
        } else if (scenario == 5) {
            forged[19] = "2";
            forged.insert(forged.begin() + 21, "veteran_gloves"); // Duplicate the relic.
        } else if (scenario == 6) {
            forged[9] = "81"; // Character max HP is fixed by the catalog.
        } else if (scenario == 7) {
            forged[8] = "Forged Player"; // Display identity is catalog-owned too.
        } else if (scenario == 8) {
            forged[15] = "9"; // One card has vanished from all four piles.
        } else {
            // Each player's hand contains one card, but forged peers reuse the
            // same battle-wide instance ID. Per-player uniqueness is not enough.
            forged[15] = "9"; forged[18] = "1";
            forged.insert(forged.begin() + 19, {"9001", "strike"});
            // Slot 1 now starts two fields later; keep total deck cardinality.
            forged[32] = "9"; forged[35] = "1";
            forged.insert(forged.begin() + 36, {"9001", "strike"});
        }
        CHECK_TRUE(fakeHost.send({net::Msg::StartBattle, forged}));
        bool disconnected = false;
        for (int i = 0; i < 500 && !disconnected; ++i) {
            for (const auto& notice : pump())
                disconnected = disconnected || notice.kind == net::Notice::Disconnected;
            if (!disconnected) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_TRUE(disconnected);
        CHECK_EQ(guest.room().phase, net::RoomPhase::Offline);
        CHECK_FALSE(guest.snapshot().has_value());
        guest.leave();
        fakeHost.close();
    }
}

// ===========================================================================
// N22 (Guest requires the post-BattleEnd Room reset and rejects unknown event kinds)
// ===========================================================================
void testN22_GuestRequiresTerminalRoomResetAndKnownEvents() {
    const std::vector<std::string> baseSnapshot{
        "77", "1", "123", "1", "-1", "1",
        "hayek", "0", u8"战士·哈耶克", "80", "80", "0", "0", "0",
        "3", "10", "0", "0", "0", "1", "veteran_gloves",
        "hayek", "1", u8"战士·哈耶克", "80", "80", "0", "0", "0",
        "3", "10", "0", "0", "0", "1", "veteran_gloves",
        "2", "Enemy", "31", "0", "0", "0", "0",
        "0", "3", "1", "0", "0", ""
    };

    for (int scenario = 0; scenario != 3; ++scenario) {
        auto catalog = sts::makeMock();
        net::TcpServer fakeHost;
        CHECK_TRUE(fakeHost.listen(0));
        if (fakeHost.port() == 0) continue;

        net::CoopSession guest(*catalog);
        CHECK_EQ(guest.join("127.0.0.1", fakeHost.port()).code, sts::Error::Ok);
        std::vector<net::Message> hostIncoming;
        auto pump = [&]() {
            fakeHost.poll(hostIncoming);
            return guest.poll();
        };
        auto waitFor = [&](const std::function<bool()>& condition) {
            for (int i = 0; i < 500 && !condition(); ++i) {
                pump();
                if (!condition()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            return condition();
        };
        CHECK_TRUE(waitFor([&]() {
            return std::any_of(hostIncoming.begin(), hostIncoming.end(),
                [](const net::Message& m) { return m.type == net::Msg::Hello; });
        }));
        CHECK_TRUE(fakeHost.send({net::Msg::Room, {"hayek", "hayek", "1", "1"}}));
        CHECK_TRUE(waitFor([&]() {
            return guest.room().phase == net::RoomPhase::Lobby &&
                   guest.room().peerConnected && guest.room().ready[0] &&
                   guest.room().ready[1];
        }));

        auto terminal = baseSnapshot;
        if (scenario == 2) { terminal[4] = "0"; terminal[5] = "-1"; terminal[39] = "31"; }
        CHECK_TRUE(fakeHost.send({net::Msg::StartBattle, terminal}));
        if (scenario == 2) {
            CHECK_TRUE(fakeHost.send({net::Msg::EventList,
                {"77", "1", "1", "not_a_real_event", "0", "1", "0", "0", ""}}));
        } else {
            CHECK_TRUE(fakeHost.send({net::Msg::EventList, {"77", "1", "0"}}));
            CHECK_TRUE(fakeHost.send({net::Msg::BattleEnd, {"77", "1", "1"}}));
        }

        bool disconnected = false;
        if (scenario != 2) {
            CHECK_TRUE(waitFor([&]() {
                return guest.room().phase == net::RoomPhase::Lobby &&
                       !guest.room().ready[0] && !guest.room().ready[1] &&
                       guest.snapshot() && guest.snapshot()->won == std::optional<bool>(true);
            }));
            if (scenario == 0) {
                CHECK_EQ(guest.ready(true).code, sts::Error::WrongPhase);
                CHECK_EQ(guest.selectCharacter("hayek").code, sts::Error::WrongPhase);
                auto next = baseSnapshot;
                next[0] = "78";
                next[4] = "0";
                next[5] = "-1";
                next[39] = "31";
                CHECK_TRUE(fakeHost.send({net::Msg::StartBattle, next}));
            } else {
                CHECK_TRUE(fakeHost.send({net::Msg::Room, {"hayek", "hayek", "0", "0"}}));
                CHECK_TRUE(waitFor([&]() {
                    return guest.room().phase == net::RoomPhase::Lobby &&
                           !guest.room().ready[0] && !guest.room().ready[1];
                }));
                auto next = baseSnapshot;
                next[0] = "78";
                next[4] = "0";
                next[5] = "-1";
                next[39] = "31";
                CHECK_TRUE(fakeHost.send({net::Msg::StartBattle, next}));
                CHECK_TRUE(fakeHost.send({net::Msg::EventList, {"78", "1", "0"}}));
                CHECK_TRUE(waitFor([&]() {
                    return guest.room().phase == net::RoomPhase::Battle &&
                           guest.snapshot() && guest.snapshot()->battleId == 78u &&
                           guest.snapshot()->revision == 1u;
                }));
            }
        }

        for (int i = 0; i < 500 && !disconnected; ++i) {
            for (const auto& notice : pump())
                disconnected = disconnected || notice.kind == net::Notice::Disconnected;
            if (!disconnected) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (scenario == 2) {
            CHECK_TRUE(disconnected);
            CHECK_EQ(guest.room().phase, net::RoomPhase::Offline);
            CHECK_FALSE(guest.snapshot().has_value());
        } else if (scenario == 0) {
            CHECK_TRUE(disconnected);
            CHECK_EQ(guest.room().phase, net::RoomPhase::Offline);
            CHECK_TRUE(guest.snapshot().has_value());
            if (guest.snapshot()) {
                CHECK_EQ(guest.snapshot()->battleId, 77u);
                CHECK_TRUE(guest.snapshot()->won == std::optional<bool>(true));
            }
        } else {
            CHECK_FALSE(disconnected);
            CHECK_EQ(guest.room().phase, net::RoomPhase::Battle);
            CHECK_TRUE(guest.snapshot() && guest.snapshot()->battleId == 78u);
        }
        guest.leave();
        fakeHost.close();
    }
}

// ===========================================================================
// N20 (Guest rejects snapshots that change player identity outside the room roster)
// ===========================================================================
void testN20_GuestRejectsSnapshotRosterMutation() {
    const std::vector<std::string> validSnapshot{
        "77", "1", "123", "1", "0", "-1",
        "hayek", "0", u8"战士·哈耶克", "80", "80", "0", "0", "0",
        "3", "10", "0", "0", "0", "1", "veteran_gloves",
        "hayek", "1", u8"战士·哈耶克", "80", "80", "0", "0", "0",
        "3", "10", "0", "0", "0", "1", "veteran_gloves",
        "2", "Enemy", "31", "31", "0", "0", "0",
        "0", "3", "1", "0", "0", ""
    };
    const net::Message firstEvents{net::Msg::EventList, {"77", "1", "0"}};

    // Scenario 0: first StartBattle claims a different, otherwise valid character.
    // Scenario 1: after revision 1 is committed, revision 2 changes that identity.
    for (int scenario = 0; scenario != 2; ++scenario) {
        auto catalog = sts::makeMock();
        net::TcpServer fakeHost;
        CHECK_TRUE(fakeHost.listen(0));
        if (fakeHost.port() == 0) continue;

        net::CoopSession guest(*catalog);
        CHECK_EQ(guest.join("127.0.0.1", fakeHost.port()).code, sts::Error::Ok);
        std::vector<net::Message> hostIncoming;
        auto pump = [&]() {
            fakeHost.poll(hostIncoming);
            return guest.poll();
        };
        auto waitFor = [&](const std::function<bool()>& condition) {
            for (int i = 0; i < 500 && !condition(); ++i) {
                pump();
                if (!condition()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            return condition();
        };

        CHECK_TRUE(waitFor([&]() {
            return std::any_of(hostIncoming.begin(), hostIncoming.end(),
                [](const net::Message& m) { return m.type == net::Msg::Hello; });
        }));
        CHECK_TRUE(fakeHost.send({net::Msg::Room, {"hayek", "hayek", "0", "0"}}));
        CHECK_TRUE(waitFor([&]() {
            return guest.room().phase == net::RoomPhase::Lobby &&
                   guest.room().peerConnected;
        }));

        bool disconnected = false;
        if (scenario == 0) {
            auto forgedStart = validSnapshot;
            forgedStart[6] = "lainly"; // Valid catalog ID, but not the lobby selection.
            forgedStart[8] = u8"赌徒·莱恩利";
            forgedStart[9] = "65"; forgedStart[10] = "65";
            forgedStart[15] = "9"; forgedStart[20] = "star_poker"; // Match Lainly metadata.
            CHECK_TRUE(fakeHost.send({net::Msg::StartBattle, forgedStart}));
        } else {
            CHECK_TRUE(fakeHost.send({net::Msg::StartBattle, validSnapshot}));
            CHECK_TRUE(fakeHost.send(firstEvents));
            CHECK_TRUE(waitFor([&]() {
                return guest.snapshot() && guest.snapshot()->battleId == 77u &&
                       guest.snapshot()->revision == 1u;
            }));
            auto forgedUpdate = validSnapshot;
            forgedUpdate[1] = "2";
            forgedUpdate[6] = "lainly"; // A battle snapshot cannot rewrite the roster.
            forgedUpdate[8] = u8"赌徒·莱恩利";
            forgedUpdate[9] = "65"; forgedUpdate[10] = "65";
            forgedUpdate[15] = "9"; forgedUpdate[20] = "star_poker"; // Pass content validation first.
            CHECK_TRUE(fakeHost.send({net::Msg::Snapshot, forgedUpdate}));
        }

        for (int i = 0; i < 500 && !disconnected; ++i) {
            for (const auto& notice : pump())
                disconnected = disconnected || notice.kind == net::Notice::Disconnected;
            if (!disconnected) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_TRUE(disconnected);
        CHECK_EQ(guest.room().phase, net::RoomPhase::Offline);
        CHECK_FALSE(guest.room().peerConnected);
        if (scenario == 0) {
            CHECK_FALSE(guest.snapshot().has_value());
        } else {
            CHECK_TRUE(guest.snapshot().has_value());
            if (guest.snapshot()) {
                CHECK_EQ(guest.snapshot()->battleId, 77u);
                CHECK_EQ(guest.snapshot()->revision, 1u);
                CHECK_EQ(guest.snapshot()->players[0].characterId, "hayek");
            }
        }
        guest.leave();
        fakeHost.close();
    }
}

// ===========================================================================
// N19 (Two queued commands with one revision: first commits, duplicate is stale)
// ===========================================================================
void testN19_SequentialGuestActionsRejectDuplicateRevision() {
    CoopPair pair;
    CHECK_TRUE(pair.connectAndReady("hayek", "hayek"));
    if (pair.host.room().phase != net::RoomPhase::Lobby) return;

    net::CoopEncounter encounter;
    encounter.baseHp = 80;
    encounter.pattern = {{sts::IntentKind::Stunned, 0, 0, 0, 0, {}}};
    CHECK_EQ(pair.host.startBattle(1901u, encounter).code, sts::Error::Ok);
    CHECK_TRUE(pair.syncSnapshots());
    if (!pair.host.snapshot() || !pair.guest.snapshot()) return;

    const auto battleId = pair.host.snapshot()->battleId;
    CHECK_EQ(pair.host.snapshot()->revision, 1u);

    // Give the guest the active turn, then queue two commands before polling
    // either peer. Both carry the same revision by construction.
    CHECK_EQ(pair.host.endTurn(battleId, 1u).code, sts::Error::Ok);
    CHECK_TRUE(pair.syncRevision(2u));
    if (!pair.guest.snapshot()) return;
    CHECK_EQ(pair.guest.snapshot()->activeSlot, 1);

    const auto requestRevision = pair.guest.snapshot()->revision;
    CHECK_EQ(requestRevision, 2u);
    const auto guestNoticeStart = pair.guestNotices.size();
    CHECK_EQ(pair.guest.endTurn(battleId, requestRevision).code, sts::Error::Ok);
    CHECK_EQ(pair.guest.endTurn(battleId, requestRevision).code, sts::Error::Ok);

    // Flush both queued frames before the host processes its incoming batch.
    (void)pair.guest.poll();
    CHECK_TRUE(pair.pumpUntil([&]() {
        if (!pair.host.snapshot() || pair.host.snapshot()->revision <= requestRevision)
            return false;
        for (std::size_t i = guestNoticeStart; i < pair.guestNotices.size(); ++i) {
            const auto& n = pair.guestNotices[i];
            if (n.kind == net::Notice::Rejected &&
                n.result.code == sts::Error::Stale &&
                n.battleId == battleId && n.revision == requestRevision)
                return true;
        }
        return false;
    }));

    CHECK_EQ(pair.host.snapshot()->revision, requestRevision + 1);
    CHECK_EQ(pair.host.snapshot()->activeSlot, 0);
    CHECK_TRUE(pair.guest.snapshot().has_value());
    if (pair.guest.snapshot()) {
        CHECK_EQ(pair.guest.snapshot()->battleId, battleId);
        CHECK_EQ(pair.guest.snapshot()->revision, requestRevision + 1);
        CHECK_EQ(pair.guest.snapshot()->activeSlot, 0);
    }

    int staleRejections = 0;
    for (std::size_t i = guestNoticeStart; i < pair.guestNotices.size(); ++i) {
        const auto& n = pair.guestNotices[i];
        if (n.kind == net::Notice::Rejected && n.result.code == sts::Error::Stale &&
            n.battleId == battleId && n.revision == requestRevision)
            ++staleRejections;
    }
    CHECK_EQ(staleRejections, 1);
}

// ===========================================================================
// N18 (Guest API rejects commands outside their authoritative room phase)
// ===========================================================================
void testN18_GuestCommandsRespectRoomPhaseAndRevision() {
    CoopPair pair;
    CHECK_TRUE(pair.connectAndReady("hayek", "hayek"));
    if (pair.guest.room().phase != net::RoomPhase::Lobby) return;

    // Lobby accepts roster/ready commands, but never battle commands.
    CHECK_EQ(pair.guest.endTurn(1, 1).code, sts::Error::WrongPhase);
    CHECK_EQ(pair.guest.playCard(1, 1, 1, 2).code, sts::Error::WrongPhase);

    net::CoopEncounter encounter;
    encounter.baseHp = 40;
    encounter.pattern = {{sts::IntentKind::Stunned, 0, 0, 0, 0, {}}};
    CHECK_EQ(pair.host.startBattle(1801u, encounter).code, sts::Error::Ok);
    CHECK_TRUE(pair.syncSnapshots());
    if (!pair.guest.snapshot()) return;

    const auto battleId = pair.guest.snapshot()->battleId;
    const auto revision = pair.guest.snapshot()->revision;
    CHECK_EQ(pair.guest.selectCharacter("hayek").code, sts::Error::WrongPhase);
    CHECK_EQ(pair.guest.ready(true).code, sts::Error::WrongPhase);
    CHECK_EQ(pair.guest.endTurn(battleId, revision + 1).code, sts::Error::Stale);
    CHECK_EQ(pair.guest.playCard(battleId + 1, revision, 1, 2).code, sts::Error::Stale);

    // Rejected local calls must not mutate the host's authoritative state.
    CHECK_EQ(pair.host.room().phase, net::RoomPhase::Battle);
    CHECK_EQ(pair.host.snapshot()->battleId, battleId);
    CHECK_EQ(pair.host.snapshot()->revision, revision);
}


// ===========================================================================
// N17 (Guest rejects semantically invalid Room roster state)
// ===========================================================================
void testN17_GuestRejectsInvalidRoomRoster() {
    for (int scenario = 0; scenario != 2; ++scenario) {
        auto catalog = sts::makeMock();
        net::TcpServer fakeHost;
        CHECK_TRUE(fakeHost.listen(0));
        if (fakeHost.port() == 0) continue;

        net::CoopSession guest(*catalog);
        CHECK_EQ(guest.join("127.0.0.1", fakeHost.port()).code, sts::Error::Ok);
        std::vector<net::Message> hostIncoming;
        auto pump = [&]() { fakeHost.poll(hostIncoming); return guest.poll(); };
        bool gotHello = false;
        for (int i = 0; i < 500 && !gotHello; ++i) {
            pump();
            gotHello = std::any_of(hostIncoming.begin(), hostIncoming.end(),
                [](const net::Message& m) { return m.type == net::Msg::Hello; });
            if (!gotHello) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_TRUE(gotHello);
        if (!gotHello) {
            guest.leave();
            fakeHost.close();
            continue;
        }

        // Unknown character ID, or a ready flag attached to an empty slot.
        const net::Message invalidRoom = scenario == 0
            ? net::Message{net::Msg::Room, {"not-a-character", "hayek", "0", "0"}}
            : net::Message{net::Msg::Room, {"hayek", "", "1", "0"}};
        CHECK_TRUE(fakeHost.send(invalidRoom));

        bool disconnected = false;
        for (int i = 0; i < 500 && !disconnected; ++i) {
            for (const auto& notice : pump())
                disconnected = disconnected || notice.kind == net::Notice::Disconnected;
            if (!disconnected) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_TRUE(disconnected);
        CHECK_EQ(guest.room().phase, net::RoomPhase::Offline);
        CHECK_FALSE(guest.room().peerConnected);
        CHECK_FALSE(guest.snapshot().has_value());
        guest.leave();
        fakeHost.close();
    }
}


}  // namespace

void registerNetCoopTests() {
    sts_test::registerTest("N1", "LAN loopback host/join/same-char/ready/start & enemy HP ceil(x1.8)", &testN1_LoopbackSameCharStartAndEnemyHpScaling, "N");
    sts_test::registerTest("N2", "turn authority WrongActor, Snapshot/EventList sync & 2-4 enemy IDs 2+i", &testN2_TurnAuthoritySyncAndMultiEnemyIds, "N");
    sts_test::registerTest("N3", "T31-T32: simultaneous enemy hit on both players & independent shields", &testN3_SimultaneousEnemyHitAndIndependentShields, "N");
    sts_test::registerTest("N4", "T33-T35/B22: death spectator, revive max(1,maxHp/2), team wipe & lobby reset", &testN4_DeathSpectatorReviveWipeAndLobbyReset, "N");
    sts_test::registerTest("N5", "B21: injected monotonic clock 4999ms/5000ms timeout & heartbeat reset", &testN5_InjectedClockTimeoutBoundaryAndHeartbeatReset, "N");
    sts_test::registerTest("N6", "active disconnect, leave() idempotency & single-player save slot isolation", &testN6_DisconnectLeaveIdempotencyAndSaveSlotIsolation, "N");
    sts_test::registerTest("N7", "NetProtocol framing: normal, 1-byte fragmented, sticky & invalid/truncated frames", &testN7_NetProtocolFramingBoundaries, "N");
    sts_test::registerTest("N27", "send queue rejects overflow and recovers after draining", &testN27_SendQueueBoundedAndRecoversAfterDrain, "N");
    sts_test::registerTest("N28", "send queue enforces byte limit independently of frame count", &testN28_SendQueueByteLimit, "N");
    sts_test::registerTest("N8", "guest rejects non-empty EventList payloads marked as a gap", &testN8_GuestGapPayloadMustBeEmpty, "N");
    sts_test::registerTest("N9", "session rehost/rejoin after leave without stale battle/lobby state", &testN9_RehostAndRejoinAfterLeave, "N");
    sts_test::registerTest("N10", "session rehost/rejoin after unexpected peer disconnect without stale state", &testN10_RehostAfterUnexpectedDisconnect, "N");
    sts_test::registerTest("N11", "unexpected tick exception closes session and emits disconnect notice", &testN11_TickExceptionClosesSession, "N");
    sts_test::registerTest("N12", "clock exception during join rolls back connecting transport", &testN12_JoinClockExceptionRollsBack, "N");
    sts_test::registerTest("N13", "backwards injected clock closes session before unsigned elapsed-time underflow", &testN13_BackwardsClockClosesSession, "N");
    sts_test::registerTest("N14", "guest rejects unpaired/duplicate snapshot-event notifications and disconnects mid-pair safely", &testN14_GuestRejectsInvalidSnapshotEventPairing, "N");
    sts_test::registerTest("N15", "completed battle returns to lobby and restarts cleanly on the same TCP pair", &testN15_RestartBattleAfterTerminalRoomTransition, "N");
    sts_test::registerTest("N16", "stale BattleEnd from previous battle is rejected after restart", &testN16_RejectsStaleBattleEndAfterRestart, "N");
    sts_test::registerTest("N17", "guest rejects unknown room characters and ready empty slots", &testN17_GuestRejectsInvalidRoomRoster, "N");
    sts_test::registerTest("N18", "guest rejects lobby/battle commands in the wrong phase and stale revisions", &testN18_GuestCommandsRespectRoomPhaseAndRevision, "N");
    sts_test::registerTest("N19", "sequential duplicate guest actions commit once and reject the reused revision", &testN19_SequentialGuestActionsRejectDuplicateRevision, "N");
    sts_test::registerTest("N24", "guest accepts all supported enemy intent variants", &testN24_GuestAcceptsSupportedIntentVariants, "N");
    sts_test::registerTest("N29", "guest rejects event actor/target IDs inconsistent with event kind", &testN29_GuestRejectsInvalidEventActorsAndTargets, "N");
    sts_test::registerTest("N26", "guest validates terminal outcome events and accepts explicit event-log gaps", &testN26_GuestRejectsContradictoryOutcomeEvents, "N");
    sts_test::registerTest("N25", "guest rejects unknown, negative, and duplicate unit statuses", &testN25_GuestRejectsInvalidUnitStatuses, "N");
    sts_test::registerTest("N23", "guest rejects malformed enemy intents and inconsistent battle states", &testN23_GuestRejectsMalformedIntentAndBattleState, "N");
    sts_test::registerTest("N21", "guest rejects unknown cards, duplicate instances across both players, foreign relics, and foreign character cards", &testN21_GuestRejectsInvalidSnapshotContent, "N");
    sts_test::registerTest("N22", "guest requires terminal room reset and rejects unknown event kinds", &testN22_GuestRequiresTerminalRoomResetAndKnownEvents, "N");
    sts_test::registerTest("N20", "guest rejects start and update snapshots that mutate the lobby player roster", &testN20_GuestRejectsSnapshotRosterMutation, "N");
}