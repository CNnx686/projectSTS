// Stage A regression tests A1-A7 for A->C+D real battle integration and
// CoopSession <-> CoopNetworkBridge TCP loopback (Issues #20, #21).
// Pure C++17 + WinSock2 loopback; zero Cocos2d-x dependencies.

#include "test_runner.h"

#include "adapters/BattleGameData.h"
#include "adapters/CoopBattleHost.h"
#include "adapters/CoopNetworkBridge.h"
#include "adapters/DefaultContentSource.h"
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
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace net = sts::net;

// Custom GameData catalog delegating card/reward/relic metadata to
// DefaultContentSource (via makeBattleGameData) while allowing test-specific
// character rosters/decks for deterministic co-op scenarios.
class StageACatalog final : public sts::GameData {
public:
    StageACatalog() : base_(sts::makeBattleGameData()), chars_(base_->characters()) {}

    void setCharacters(std::vector<sts::Character> custom) { chars_ = std::move(custom); }

    std::vector<sts::Character> characters() const override { return chars_; }
    std::optional<sts::Card> card(const sts::CardId& id) const override { return base_->card(id); }
    sts::Pools rewardPools(const std::string& id) const override { return base_->rewardPools(id); }
    std::optional<std::string> relicName(const std::string& id) const override {
        return base_->relicName(id);
    }
    sts::Result beginBattle(const sts::BattleInput& in) override { return base_->beginBattle(in); }
    sts::BattleView battleView() const override { return base_->battleView(); }
    sts::Result playCard(std::uint64_t b, std::uint64_t r, std::uint64_t inst,
                         std::optional<int> target) override {
        return base_->playCard(b, r, inst, target);
    }
    sts::Result endTurn(std::uint64_t b, std::uint64_t r) override { return base_->endTurn(b, r); }
    std::optional<sts::BattleResult> outcome() const override { return base_->outcome(); }
    sts::Result abandonBattle(std::uint64_t id) override { return base_->abandonBattle(id); }
    sts::EventBatch eventsAfter(std::uint64_t id, std::uint64_t lastSeen) const override {
        return base_->eventsAfter(id, lastSeen);
    }

private:
    std::shared_ptr<sts::GameData> base_;
    std::vector<sts::Character> chars_;
};

// Scoped temporary directory under system temp path; never writes inside repo.
class TempDirGuard {
public:
    explicit TempDirGuard(const std::string& tag) {
        static std::atomic<std::uint64_t> serial{0};
        const auto tick =
            static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
        dir_ = fs::temp_directory_path() / ("projectSTS_stageA_" + tag + "_" + std::to_string(tick) + "_" +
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
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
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

bool playersEqual(const net::CoopPlayer& a, const net::CoopPlayer& b) {
    if (a.characterId != b.characterId || !unitsEqual(a.unit, b.unit) || a.isDead != b.isDead ||
        a.energy != b.energy || a.drawCount != b.drawCount || a.discardCount != b.discardCount ||
        a.exhaustCount != b.exhaustCount || a.relics != b.relics || a.hand.size() != b.hand.size()) {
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
    if (a.battleId != b.battleId || a.revision != b.revision || a.seed != b.seed || a.round != b.round ||
        a.activeSlot != b.activeSlot || a.won != b.won || !playersEqual(a.players[0], b.players[0]) ||
        !playersEqual(a.players[1], b.players[1]) || !unitsEqual(a.enemy, b.enemy) ||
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
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].kind != b[i].kind || a[i].source != b[i].source || a[i].target != b[i].target ||
            a[i].amount != b[i].amount || a[i].absorbed != b[i].absorbed || a[i].detail != b[i].detail) {
            return false;
        }
    }
    return true;
}

std::optional<std::uint64_t> findHandCard(const std::vector<sts::HandCard>& hand, const std::string& cardId) {
    for (const auto& c : hand) {
        if (c.card == cardId)
            return c.instance;
    }
    return std::nullopt;
}

// Harness managing host & guest CoopSession over 127.0.0.1 loopback sockets.
struct StageACoopPair {
    std::shared_ptr<sts::GameData> defaultData;
    const sts::GameData& catalog;
    std::uint64_t nowMs = 1000;
    net::CoopSession host;
    net::CoopSession guest;
    std::vector<net::CoopNotice> hostNotices;
    std::vector<net::CoopNotice> guestNotices;

    explicit StageACoopPair(const sts::GameData* customCatalog = nullptr, std::uint64_t timeoutMs = 5000)
        : defaultData(customCatalog ? nullptr : sts::makeBattleGameData()),
          catalog(customCatalog ? *customCatalog : *defaultData),
          host(
              catalog, [this]() { return nowMs; }, timeoutMs),
          guest(catalog, [this]() { return nowMs; }, timeoutMs) {}

    void pumpOnce() {
        for (auto& n : host.poll())
            hostNotices.push_back(std::move(n));
        for (auto& n : guest.poll())
            guestNotices.push_back(std::move(n));
    }

    template <typename Pred> bool pumpUntil(Pred&& pred, int maxMillis = 2000) {
        for (int i = 0; i < maxMillis; ++i) {
            pumpOnce();
            if (pred())
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return pred();
    }

    bool connectAndReady(const std::string& hostChar, const std::string& guestChar) {
        if (host.host(0).code != sts::Error::Ok)
            return false;
        const std::uint16_t port = host.room().port;
        if (port == 0)
            return false;
        if (guest.join("127.0.0.1", port).code != sts::Error::Ok)
            return false;
        const bool linked = pumpUntil([&]() {
            return host.room().peerConnected && guest.room().peerConnected &&
                   host.room().phase == net::RoomPhase::Lobby && guest.room().phase == net::RoomPhase::Lobby;
        });
        if (!linked)
            return false;

        if (host.selectCharacter(hostChar).code != sts::Error::Ok)
            return false;
        if (guest.selectCharacter(guestChar).code != sts::Error::Ok)
            return false;
        if (!pumpUntil([&]() {
                return host.room().characters[0] == hostChar && host.room().characters[1] == guestChar &&
                       guest.room().characters[0] == hostChar && guest.room().characters[1] == guestChar;
            })) {
            return false;
        }

        if (host.ready(true).code != sts::Error::Ok)
            return false;
        if (guest.ready(true).code != sts::Error::Ok)
            return false;
        return pumpUntil([&]() {
            return host.room().ready[0] && host.room().ready[1] && guest.room().ready[0] &&
                   guest.room().ready[1];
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

    const net::CoopNotice* findNotice(const std::vector<net::CoopNotice>& list, net::Notice kind,
                                      std::uint64_t rev) const {
        for (const auto& n : list) {
            if (n.kind == kind && n.revision == rev)
                return &n;
        }
        return nullptr;
    }
};

// Raw wire helpers matching NetProtocol.cpp & CoopSession.cpp framing.
void putBigEndian(std::string& out, std::uint32_t value, unsigned bytes) {
    while (bytes > 0) {
        --bytes;
        out.push_back(static_cast<char>((value >> (bytes * 8)) & 0xFFu));
    }
}

std::string buildWireFrame(net::Msg type, const std::vector<std::string>& fields) {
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

void packUnitFields(std::vector<std::string>& f, const sts::Unit& u) {
    f.insert(f.end(),
             {std::to_string(u.id), u.name, std::to_string(u.maxHp), std::to_string(u.hp),
              std::to_string(u.block), std::to_string(u.persistentBlock), std::to_string(u.statuses.size())});
    for (const auto& kv : u.statuses) {
        f.insert(f.end(), {kv.first, std::to_string(kv.second)});
    }
}

void packEnemyFields(std::vector<std::string>& f, const sts::Unit& enemy) {
    packUnitFields(f, enemy);
    const sts::Intent intent = enemy.intent.value_or(sts::Intent{});
    f.insert(f.end(), {std::to_string(static_cast<int>(intent.kind)), std::to_string(intent.damage),
                       std::to_string(intent.hits), std::to_string(intent.block),
                       std::to_string(intent.stacks), intent.status});
}

std::vector<std::string> packSnapshotFields(const net::CoopSnapshot& s) {
    std::vector<std::string> f{std::to_string(s.battleId),   std::to_string(s.revision),
                               std::to_string(s.seed),       std::to_string(s.round),
                               std::to_string(s.activeSlot), s.won ? (*s.won ? "1" : "0") : "-1"};
    for (const auto& p : s.players) {
        f.push_back(p.characterId);
        packUnitFields(f, p.unit);
        f.insert(f.end(),
                 {std::to_string(p.energy), std::to_string(p.drawCount), std::to_string(p.discardCount),
                  std::to_string(p.exhaustCount), std::to_string(p.hand.size())});
        for (const auto& c : p.hand) {
            f.insert(f.end(), {std::to_string(c.instance), c.card});
        }
        f.push_back(std::to_string(p.relics.size()));
        f.insert(f.end(), p.relics.begin(), p.relics.end());
    }
    packEnemyFields(f, s.enemies.front());
    if (s.enemies.size() > 1) {
        f.push_back(std::to_string(s.enemies.size() - 1));
        for (std::size_t i = 1; i < s.enemies.size(); ++i) {
            packEnemyFields(f, s.enemies[i]);
        }
    }
    return f;
}

net::CoopSnapshot makeWireSnapshot(std::uint64_t battleId, std::uint64_t revision, int p0Hp, int enemyHp) {
    net::CoopSnapshot s;
    s.battleId = battleId;
    s.revision = revision;
    s.seed = 42u;
    s.round = 1;
    s.activeSlot = 0;

    s.players[0].characterId = "hayek";
    s.players[0].unit = {0, p0Hp, 80, 0, 0, "Hayek", {}, std::nullopt};
    s.players[0].energy = 3;
    s.players[0].hand = {{1u, "strike"}};

    s.players[1].characterId = "hayek";
    s.players[1].unit = {1, 80, 80, 0, 0, "Hayek", {}, std::nullopt};
    s.players[1].energy = 3;

    sts::Unit enemy{2, enemyHp, 40, 0, 0, "Slime", {}, sts::Intent{sts::IntentKind::Attack, 6, 1, 0, 0, {}}};
    s.enemy = enemy;
    s.enemies = {enemy};
    return s;
}

// Raw loopback TCP server for wire-level guest protocol tests (A4 & A6).
class RawLoopbackServer {
public:
    RawLoopbackServer() {
        WSADATA data{};
        wsaOk_ = (WSAStartup(MAKEWORD(2, 2), &data) == 0);
    }

    ~RawLoopbackServer() {
        closeClient();
        closeListener();
        if (wsaOk_)
            WSACleanup();
    }

    RawLoopbackServer(const RawLoopbackServer&) = delete;
    RawLoopbackServer& operator=(const RawLoopbackServer&) = delete;

    bool listenLoopback() {
        closeClient();
        closeListener();
        if (!wsaOk_)
            return false;
        listenSock_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (listenSock_ == INVALID_SOCKET)
            return false;
        u_long nb = 1;
        if (ioctlsocket(listenSock_, FIONBIO, &nb) != 0) {
            closeListener();
            return false;
        }
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(0);
        if (inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr) != 1) {
            closeListener();
            return false;
        }
        if (::bind(listenSock_, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0 ||
            ::listen(listenSock_, 1) != 0) {
            closeListener();
            return false;
        }
        int len = sizeof(addr);
        if (::getsockname(listenSock_, reinterpret_cast<sockaddr*>(&addr), &len) != 0) {
            closeListener();
            return false;
        }
        port_ = ntohs(addr.sin_port);
        return port_ != 0;
    }

    std::uint16_t port() const { return port_; }

    bool acceptNonBlocking() {
        if (clientSock_ != INVALID_SOCKET)
            return true;
        if (listenSock_ == INVALID_SOCKET)
            return false;
        SOCKET s = ::accept(listenSock_, nullptr, nullptr);
        if (s == INVALID_SOCKET)
            return false;
        BOOL nodelay = TRUE;
        setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&nodelay), sizeof(nodelay));
        u_long nb = 1;
        ioctlsocket(s, FIONBIO, &nb);
        clientSock_ = s;
        return true;
    }

    bool sendAll(const std::string& bytes) {
        if (clientSock_ == INVALID_SOCKET)
            return false;
        std::size_t sent = 0;
        for (int tries = 0; sent < bytes.size() && tries < 200; ++tries) {
            const int n = ::send(clientSock_, bytes.data() + sent, static_cast<int>(bytes.size() - sent), 0);
            if (n > 0) {
                sent += static_cast<std::size_t>(n);
            } else if (n == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            } else {
                return false;
            }
        }
        return sent == bytes.size();
    }

    void drainIncoming() {
        if (clientSock_ == INVALID_SOCKET)
            return;
        char buf[1024];
        while (::recv(clientSock_, buf, sizeof(buf), 0) > 0) {
        }
    }

    void closeClient() {
        if (clientSock_ != INVALID_SOCKET) {
            closesocket(clientSock_);
            clientSock_ = INVALID_SOCKET;
        }
    }

    void closeListener() {
        if (listenSock_ != INVALID_SOCKET) {
            closesocket(listenSock_);
            listenSock_ = INVALID_SOCKET;
        }
        port_ = 0;
    }

private:
    bool wsaOk_ = false;
    SOCKET listenSock_ = INVALID_SOCKET;
    SOCKET clientSock_ = INVALID_SOCKET;
    std::uint16_t port_ = 0;
};

class RawLoopbackClient {
public:
    RawLoopbackClient() {
        WSADATA data{};
        wsaOk_ = (WSAStartup(MAKEWORD(2, 2), &data) == 0);
    }

    ~RawLoopbackClient() {
        close();
        if (wsaOk_)
            WSACleanup();
    }

    RawLoopbackClient(const RawLoopbackClient&) = delete;
    RawLoopbackClient& operator=(const RawLoopbackClient&) = delete;

    bool connectLoopback(std::uint16_t port) {
        close();
        if (!wsaOk_)
            return false;
        sock_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (sock_ == INVALID_SOCKET)
            return false;
        BOOL nodelay = TRUE;
        setsockopt(sock_, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&nodelay), sizeof(nodelay));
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

    bool sendAll(const std::string& bytes) {
        std::size_t sent = 0;
        while (sent < bytes.size()) {
            const int n = ::send(sock_, bytes.data() + sent, static_cast<int>(bytes.size() - sent), 0);
            if (n <= 0)
                return false;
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
// A1: Corrosion intent ("corrosion"/6), positive block_loss & signed strength
// ===========================================================================
void testA1_CorrosionAndPositiveBlockLoss() {
    // #58：同一房间里两轮衰弱后由客端出轻击，核对房主结算及回传的两段日志。
    {
        StageACatalog cat;
        cat.setCharacters({{"hayek", "Hayek", "Test", 80, 3, {"defend"}, {}},
                           {"lainly", "Lainly", "Test", 65, 3, {"light_strike"}, {}}});
        StageACoopPair pair(&cat);
        CHECK_TRUE(pair.connectAndReady("hayek", "lainly"));
        net::CoopEncounter enc;
        enc.enemies = {{31, "Curser", {{sts::IntentKind::Debuff, 0, 0, 0, -2, "strength"}}}};
        CHECK_EQ(pair.host.startBattle(58u, enc).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncSnapshots());
        const auto id = pair.host.snapshot()->battleId;
        for (unsigned rev = 1; rev <= 5; ++rev) {
            auto& active = rev % 2 ? pair.host : pair.guest;
            CHECK_EQ(active.endTurn(id, rev).code, sts::Error::Ok);
            CHECK_TRUE(pair.syncRevision(rev + 1));
        }
        const auto before = *pair.guest.snapshot();
        CHECK_EQ(before.players[1].unit.statuses.at("strength"), -3);
        const auto inst = findHandCard(before.players[1].hand, "light_strike");
        CHECK_TRUE(inst.has_value());
        if (!inst)
            return;
        CHECK_EQ(pair.guest.playCard(id, 6u, *inst, before.enemies.front().id).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncRevision(7u));
        CHECK_TRUE(snapshotsEqual(*pair.host.snapshot(), *pair.guest.snapshot()));
        CHECK_EQ(pair.host.snapshot()->enemies.front().hp, before.enemies.front().hp - 1);
        const auto* host = pair.findNotice(pair.hostNotices, net::Notice::Updated, 7u);
        const auto* guest = pair.findNotice(pair.guestNotices, net::Notice::Updated, 7u);
        CHECK_TRUE(host && guest);
        if (host && guest) {
            CHECK_TRUE(eventsEqual(host->events, guest->events));
            int hits = 0;
            for (const auto& e : guest->events) {
                if (e.kind != "damage")
                    continue;
                CHECK_EQ(e.amount, hits == 0 ? 1 : 0);
                CHECK_TRUE((e.detail.find(u8"保底") != std::string::npos) == (hits == 0));
                ++hits;
            }
            CHECK_EQ(hits, 2);
        }
    }

    // Part 1: Real TCP CoopSession loopback with corrosion=6 & strength=-2 enemies
    {
        StageACatalog cat;
        sts::Character p0{"hayek", "Hayek", "Test", 80, 3, {"defend", "defend", "defend", "defend", "defend"},
                          {}};
        sts::Character p1{"lainly", "Lainly",
                          "Test",   65,
                          3,        {"iron_wall", "iron_wall", "iron_wall", "iron_wall", "iron_wall"},
                          {}};
        cat.setCharacters({p0, p1});

        StageACoopPair pair(&cat);
        CHECK_TRUE(pair.connectAndReady("hayek", "lainly"));

        net::CoopEncounter enc;
        enc.enemies = {{20, "Corroder", {{sts::IntentKind::Debuff, 0, 0, 0, 6, "corrosion"}}},
                       {20, "Curser", {{sts::IntentKind::Debuff, 0, 0, 0, -2, "strength"}}}};

        CHECK_EQ(pair.host.startBattle(1001u, enc).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncSnapshots());

        const auto snap1 = *pair.host.snapshot();
        CHECK_TRUE(snapshotsEqual(snap1, *pair.guest.snapshot()));
        CHECK_EQ(snap1.enemies.size(), 2);
        if (snap1.enemies.size() == 2) {
            CHECK_TRUE(snap1.enemies[0].intent.has_value());
            if (snap1.enemies[0].intent) {
                CHECK_EQ(snap1.enemies[0].intent->kind, sts::IntentKind::Debuff);
                CHECK_EQ(snap1.enemies[0].intent->status, "corrosion");
                CHECK_EQ(snap1.enemies[0].intent->stacks, 6);
            }
            CHECK_TRUE(snap1.enemies[1].intent.has_value());
            if (snap1.enemies[1].intent) {
                CHECK_EQ(snap1.enemies[1].intent->kind, sts::IntentKind::Debuff);
                CHECK_EQ(snap1.enemies[1].intent->status, "strength");
                CHECK_EQ(snap1.enemies[1].intent->stacks, -2);
            }
        }

        // P0 plays Defend (+5 temp block), ends turn
        const auto p0Def = findHandCard(snap1.players[0].hand, "defend");
        CHECK_TRUE(p0Def.has_value());
        if (!p0Def)
            return;
        CHECK_EQ(pair.host.playCard(snap1.battleId, 1u, *p0Def, 0).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncRevision(2u));
        CHECK_EQ(pair.host.snapshot()->players[0].unit.block, 5);
        CHECK_EQ(pair.host.endTurn(snap1.battleId, 2u).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncRevision(3u));

        // P1 plays Iron Wall (+12 temp block; Lainly may chain -> >=12), ends turn
        const auto p1Wall = findHandCard(pair.guest.snapshot()->players[1].hand, "iron_wall");
        CHECK_TRUE(p1Wall.has_value());
        if (!p1Wall)
            return;
        CHECK_EQ(pair.guest.playCard(snap1.battleId, 3u, *p1Wall, 1).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncRevision(4u));
        const int p1BlockBefore = pair.host.snapshot()->players[1].unit.block;
        CHECK_TRUE(p1BlockBefore >= 12);

        CHECK_EQ(pair.guest.endTurn(snap1.battleId, 4u).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncRevision(5u));

        const auto snap5 = *pair.host.snapshot();
        CHECK_TRUE(snapshotsEqual(snap5, *pair.guest.snapshot()));
        // Neither player lost HP to corrosion or curse
        CHECK_EQ(snap5.players[0].unit.hp, 80);
        CHECK_EQ(snap5.players[1].unit.hp, 65);
        // P0 temp block was cleared by corrosion (5 -> 0) and turn-2 start;
        // P1 still holds (p1BlockBefore - 6) because turn-2 start only cleared P0 so far
        CHECK_EQ(snap5.players[0].unit.block, 0);
        CHECK_EQ(snap5.players[1].unit.block, p1BlockBefore - 6);
        CHECK_EQ(snap5.players[0].unit.statuses.count("strength"), 1u);
        CHECK_EQ(snap5.players[1].unit.statuses.count("strength"), 1u);
        if (snap5.players[0].unit.statuses.count("strength")) {
            CHECK_EQ(snap5.players[0].unit.statuses.at("strength"), -2);
        }
        if (snap5.players[1].unit.statuses.count("strength")) {
            CHECK_EQ(snap5.players[1].unit.statuses.at("strength"), -2);
        }

        // Verify wire EventList on both host & guest
        const auto* hNotice = pair.findNotice(pair.hostNotices, net::Notice::Updated, 5u);
        const auto* gNotice = pair.findNotice(pair.guestNotices, net::Notice::Updated, 5u);
        CHECK_TRUE(hNotice != nullptr && gNotice != nullptr);
        if (hNotice && gNotice) {
            CHECK_TRUE(eventsEqual(hNotice->events, gNotice->events));
            bool sawP0BlockLoss = false;
            bool sawP1BlockLoss = false;
            bool sawP0StrDebuff = false;
            bool sawP1StrDebuff = false;
            for (const auto& e : gNotice->events) {
                // Wire invariant: only strength debuff may carry negative amount
                CHECK_TRUE(e.amount >= 0 || (e.kind == "debuff" && e.detail == "strength"));
                if (e.kind == "block_loss" && e.source == 2 && e.target == 0 && e.amount == 5) {
                    sawP0BlockLoss = true;
                }
                if (e.kind == "block_loss" && e.source == 2 && e.target == 1 && e.amount == 6) {
                    sawP1BlockLoss = true;
                }
                if (e.kind == "debuff" && e.source == 3 && e.target == 0 && e.detail == "strength" &&
                    e.amount == -2) {
                    sawP0StrDebuff = true;
                }
                if (e.kind == "debuff" && e.source == 3 && e.target == 1 && e.detail == "strength" &&
                    e.amount == -2) {
                    sawP1StrDebuff = true;
                }
            }
            CHECK_TRUE(sawP0BlockLoss);
            CHECK_TRUE(sawP1BlockLoss);
            CHECK_TRUE(sawP0StrDebuff);
            CHECK_TRUE(sawP1StrDebuff);
        }
    }

    // Part 2: Core Battle check that corrosion with temp + persistent block
    // only reduces temporary block, leaving persistent block and HP untouched.
    {
        ::Battle b(7u);
        ::Card guard{"defend",
                     "Defend",
                     1,
                     ::CardType::Skill,
                     ::TargetType::Self,
                     {{::EffectKind::Block, 4, 1, ::StatusType::Strength, {}, 0}}};
        CHECK_TRUE(b.addPlayer(80, {guard}));
        ::CoreEnemyIntent corrosion;
        corrosion.kind = ::CoreIntentKind::Debuff;
        corrosion.shieldLoss = 6;
        CHECK_TRUE(b.addEnemy(std::make_unique<::Combatant>(30), {corrosion}));
        CHECK_TRUE(b.startBattle());
        // Grant temporary block via card (4) and persistent block directly (5)
        CHECK_EQ(b.playCard(0, 0, -1), ::PlayCardResult::Success);
        const_cast<::Combatant&>(b.getPlayer(0).unit).addPersistentBlock(5);
        CHECK_EQ(b.getPlayer(0).unit.getBlock(), 4);
        CHECK_EQ(b.getPlayer(0).unit.getPersistentBlock(), 5);

        CHECK_EQ(b.endTurn(0), ::PlayCardResult::Success);
        CHECK_TRUE(b.resolveEnemyTurn());
        // Temp block dropped 4->0 by corrosion; persistent block remains 5; HP remains 80
        CHECK_EQ(b.getPlayer(0).unit.getHp(), 80);
        CHECK_EQ(b.getPlayer(0).unit.getBlock(), 0);
        CHECK_EQ(b.getPlayer(0).unit.getPersistentBlock(), 5);
    }
}

// ===========================================================================
// A2: Damage absorbed without double-deduction, multi-hit, poison & cursor
// ===========================================================================
void testA2_AbsorbedDamageMultiHitPoisonAndCursor() {
    // Part 1: Real TCP CoopSession loopback covering temp+persistent shields,
    // partial absorption, breakthrough, multi-hit, and poison bypassing shields.
    {
        StageACatalog cat;
        sts::Character attacker{
            "hayek", "Hayek", "Test", 80, 3, {"strike", "heavy_slash", "double_hit", "corrode", "defend"},
            {}};
        sts::Character partner{
            "hayek2", "Partner", "Test", 80, 3, {"defend", "defend", "defend", "defend", "defend"}, {}};
        cat.setCharacters({attacker, partner});

        StageACoopPair pair(&cat);
        CHECK_TRUE(pair.connectAndReady("hayek", "hayek2"));

        // Enemy 0 (id=2): Turn1 Burrow(+4 persistent) -> Turn2 Defend(+5 temp) -> Turn3 Stunned
        // Enemy 1 (id=3): Turn1 Stunned -> Turn2 Defend(+5 temp) -> Turn3 Stunned
        net::CoopEncounter enc;
        enc.enemies = {{30,
                        "Burrower",
                        {{sts::IntentKind::Burrow, 0, 0, 4, 0, {}},
                         {sts::IntentKind::Defend, 0, 0, 5, 0, {}},
                         {sts::IntentKind::Stunned, 0, 0, 0, 0, {}}}},
                       {30,
                        "Defender",
                        {{sts::IntentKind::Stunned, 0, 0, 0, 0, {}},
                         {sts::IntentKind::Defend, 0, 0, 5, 0, {}},
                         {sts::IntentKind::Stunned, 0, 0, 0, 0, {}}}}};

        CHECK_EQ(pair.host.startBattle(2002u, enc).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncSnapshots());
        const auto bid = pair.host.snapshot()->battleId;
        const int e0MaxHp = pair.host.snapshot()->enemies[0].hp; // ceil(30*1.8) = 54
        const int e1MaxHp = pair.host.snapshot()->enemies[1].hp; // 54
        CHECK_EQ(e0MaxHp, 54);
        CHECK_EQ(e1MaxHp, 54);

        // Turn 1: pass both players so E0 gets +4 persistent block
        CHECK_EQ(pair.host.endTurn(bid, 1u).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncRevision(2u));
        CHECK_EQ(pair.guest.endTurn(bid, 2u).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncRevision(3u));
        CHECK_EQ(pair.host.snapshot()->enemies[0].persistentBlock, 4);
        CHECK_EQ(pair.host.snapshot()->enemies[0].block, 0);

        // Turn 2: pass both players so E0 gets +5 temp block (now 5 temp + 4 persistent = 9)
        // and E1 gets +5 temp block (5 temp + 0 persistent)
        CHECK_EQ(pair.host.endTurn(bid, 3u).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncRevision(4u));
        CHECK_EQ(pair.guest.endTurn(bid, 4u).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncRevision(5u));
        CHECK_EQ(pair.host.snapshot()->enemies[0].block, 5);
        CHECK_EQ(pair.host.snapshot()->enemies[0].persistentBlock, 4);
        CHECK_EQ(pair.host.snapshot()->enemies[1].block, 5);

        // Turn 3 (rev 5): P0 plays Strike (6 dmg) on E0 (5 temp + 4 persistent)
        // Expected: 5 temp + 1 persistent absorbed = 6 absorbed, 0 HP lost -> block=0, persistent=3
        const auto strikeId = findHandCard(pair.host.snapshot()->players[0].hand, "strike");
        CHECK_TRUE(strikeId.has_value());
        if (!strikeId)
            return;
        CHECK_EQ(pair.host.playCard(bid, 5u, *strikeId, 2).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncRevision(6u));
        {
            const auto& snap = *pair.guest.snapshot();
            CHECK_TRUE(snapshotsEqual(*pair.host.snapshot(), snap));
            CHECK_EQ(snap.enemies[0].block, 0);
            CHECK_EQ(snap.enemies[0].persistentBlock, 3);
            CHECK_EQ(snap.enemies[0].hp, e0MaxHp);

            const auto* hUpd = pair.findNotice(pair.hostNotices, net::Notice::Updated, 6u);
            const auto* upd = pair.findNotice(pair.guestNotices, net::Notice::Updated, 6u);
            CHECK_TRUE(hUpd != nullptr && upd != nullptr);
            if (hUpd && upd) {
                CHECK_TRUE(eventsEqual(hUpd->events, upd->events));
                int blockLossSum = 0;
                int dmgCount = 0;
                int dmgSum = 0;
                for (const auto& e : upd->events) {
                    if (e.kind == "block_loss" && e.target == 2)
                        blockLossSum += e.amount;
                    if (e.kind == "damage" && e.target == 2) {
                        ++dmgCount;
                        dmgSum += e.amount;
                        CHECK_EQ(e.amount, 0);
                        CHECK_EQ(e.absorbed, 6);
                    }
                }
                CHECK_EQ(dmgCount, 1);
                CHECK_EQ(dmgSum, e0MaxHp - snap.enemies[0].hp);
                // Applying block_loss only (NOT subtracting damage.absorbed again) matches snapshot:
                CHECK_EQ(blockLossSum, 6);
                CHECK_EQ(5 + 4 - blockLossSum, snap.enemies[0].block + snap.enemies[0].persistentBlock);
            }
        }

        // Turn 3 (rev 6): P0 plays Heavy Slash (12 dmg) on E0 (0 temp + 3 persistent)
        // Expected: 3 absorbed, 9 HP lost -> persistent=0, hp = e0MaxHp - 9
        const auto heavyId = findHandCard(pair.host.snapshot()->players[0].hand, "heavy_slash");
        CHECK_TRUE(heavyId.has_value());
        if (!heavyId)
            return;
        CHECK_EQ(pair.host.playCard(bid, 6u, *heavyId, 2).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncRevision(7u));
        {
            const auto& snap = *pair.guest.snapshot();
            CHECK_EQ(snap.enemies[0].block, 0);
            CHECK_EQ(snap.enemies[0].persistentBlock, 0);
            CHECK_EQ(snap.enemies[0].hp, e0MaxHp - 9);

            const auto* hUpd = pair.findNotice(pair.hostNotices, net::Notice::Updated, 7u);
            const auto* upd = pair.findNotice(pair.guestNotices, net::Notice::Updated, 7u);
            CHECK_TRUE(hUpd != nullptr && upd != nullptr);
            if (hUpd && upd) {
                CHECK_TRUE(eventsEqual(hUpd->events, upd->events));
                int dmgCount = 0;
                int dmgSum = 0;
                int blockLossCount = 0;
                int blockLossSum = 0;
                for (const auto& e : upd->events) {
                    if (e.kind == "block_loss" && e.target == 2) {
                        ++blockLossCount;
                        blockLossSum += e.amount;
                    }
                    if (e.kind == "damage" && e.target == 2) {
                        ++dmgCount;
                        dmgSum += e.amount;
                        CHECK_EQ(e.amount, 9);
                        CHECK_EQ(e.absorbed, 3);
                    }
                }
                CHECK_EQ(dmgCount, 1);
                CHECK_EQ(dmgSum, e0MaxHp - snap.enemies[0].hp);
                CHECK_EQ(blockLossCount, 1);
                CHECK_EQ(blockLossSum, 3);
                CHECK_EQ(3 - blockLossSum, snap.enemies[0].persistentBlock);
            }
        }

        // Advance to Turn 4 so P0 has fresh 3 energy and E1 still has temp block?
        // Wait: E1 clears temp block at enemy turn start, so test multi-hit & poison on Turn 4
        // after E0/E1 cycle back (Turn 4: E0 has Burrow(+4), E1 has Stunned -> let's test
        // double_hit on E1 during Turn 3? P0 has 0 energy left in Turn 3. Let's run a small
        // second battle for multi-hit & poison to keep energy & shield setup crystal clear!)
    }

    // Part 2: Multi-hit (double_hit 4x2 against 5 block) + Poison (corrode 4) bypassing Burrow shield
    {
        StageACatalog cat;
        sts::Character p0{
            "hayek", "Hayek", "Test", 80, 3, {"double_hit", "corrode", "defend", "defend", "defend"}, {}};
        sts::Character p1{
            "hayek2", "Partner", "Test", 80, 3, {"defend", "defend", "defend", "defend", "defend"}, {}};
        cat.setCharacters({p0, p1});

        StageACoopPair pair(&cat);
        CHECK_TRUE(pair.connectAndReady("hayek", "hayek2"));

        net::CoopEncounter enc;
        enc.enemies = {
            {30,
             "Shielder",
             {{sts::IntentKind::Defend, 0, 0, 5, 0, {}}, {sts::IntentKind::Stunned, 0, 0, 0, 0, {}}}},
            {30,
             "Burrower",
             {{sts::IntentKind::Burrow, 0, 0, 8, 0, {}}, {sts::IntentKind::Stunned, 0, 0, 0, 0, {}}}}};

        CHECK_EQ(pair.host.startBattle(2003u, enc).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncSnapshots());
        const auto bid = pair.host.snapshot()->battleId;
        const int maxHp = pair.host.snapshot()->enemies[0].hp;

        // End turn 1 so E0 gets 5 temp block and E1 gets 8 persistent block
        CHECK_EQ(pair.host.endTurn(bid, 1u).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncRevision(2u));
        CHECK_EQ(pair.guest.endTurn(bid, 2u).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncRevision(3u));
        CHECK_EQ(pair.host.snapshot()->enemies[0].block, 5);
        CHECK_EQ(pair.host.snapshot()->enemies[1].persistentBlock, 8);

        // Turn 2: P0 plays double_hit (4x2) on E0 (5 block):
        // Hit 1: absorbed=4, amount=0 (block 5->1)
        // Hit 2: absorbed=1, amount=3 (block 1->0, hp -3)
        const auto dblId = findHandCard(pair.host.snapshot()->players[0].hand, "double_hit");
        CHECK_TRUE(dblId.has_value());
        if (!dblId)
            return;
        CHECK_EQ(pair.host.playCard(bid, 3u, *dblId, 2).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncRevision(4u));
        {
            const auto& snap = *pair.guest.snapshot();
            CHECK_EQ(snap.enemies[0].block, 0);
            CHECK_EQ(snap.enemies[0].hp, maxHp - 3);
            const auto* hUpd = pair.findNotice(pair.hostNotices, net::Notice::Updated, 4u);
            const auto* upd = pair.findNotice(pair.guestNotices, net::Notice::Updated, 4u);
            CHECK_TRUE(hUpd != nullptr && upd != nullptr);
            if (hUpd && upd) {
                CHECK_TRUE(eventsEqual(hUpd->events, upd->events));
                std::vector<std::pair<int, int>> hits;
                std::vector<int> blockLosses;
                std::vector<std::string> targetKinds;
                for (const auto& e : upd->events) {
                    if (e.target != 2)
                        continue;
                    if (e.kind == "block_loss") {
                        blockLosses.push_back(e.amount);
                        targetKinds.push_back(e.kind);
                    } else if (e.kind == "damage") {
                        hits.push_back({e.amount, e.absorbed});
                        targetKinds.push_back(e.kind);
                    }
                }
                CHECK_EQ(hits.size(), 2);
                CHECK_EQ(blockLosses.size(), 2);
                CHECK_EQ(targetKinds.size(), 4);
                if (hits.size() == 2 && blockLosses.size() == 2 && targetKinds.size() == 4) {
                    // Exact per-hit sequence: block_loss(4) -> damage(0, absorbed=4) ->
                    // block_loss(1) -> damage(3, absorbed=1)
                    CHECK_EQ(targetKinds[0], "block_loss");
                    CHECK_EQ(targetKinds[1], "damage");
                    CHECK_EQ(targetKinds[2], "block_loss");
                    CHECK_EQ(targetKinds[3], "damage");
                    CHECK_EQ(blockLosses[0], 4);
                    CHECK_EQ(hits[0].first, 0);
                    CHECK_EQ(hits[0].second, 4);
                    CHECK_EQ(blockLosses[1], 1);
                    CHECK_EQ(hits[1].first, 3);
                    CHECK_EQ(hits[1].second, 1);
                    CHECK_EQ(blockLosses[0] + blockLosses[1], 5 - snap.enemies[0].block);
                    CHECK_EQ(hits[0].first + hits[1].first, maxHp - snap.enemies[0].hp);
                }
            }
        }

        // Turn 2: P0 plays corrode (+4 poison) on E1 (holding 8 persistent block)
        const auto corrodeId = findHandCard(pair.host.snapshot()->players[0].hand, "corrode");
        CHECK_TRUE(corrodeId.has_value());
        if (!corrodeId)
            return;
        CHECK_EQ(pair.host.playCard(bid, 4u, *corrodeId, 3).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncRevision(5u));
        CHECK_EQ(pair.host.endTurn(bid, 5u).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncRevision(6u));
        CHECK_EQ(pair.guest.endTurn(bid, 6u).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncRevision(7u));
        {
            const auto& snap = *pair.guest.snapshot();
            // Poison bypassed E1's 8 persistent block: HP -4, persistent block still 8!
            CHECK_EQ(snap.enemies[1].hp, maxHp - 4);
            CHECK_EQ(snap.enemies[1].persistentBlock, 8);
            CHECK_EQ(snap.enemies[1].statuses.at("poison"), 3);

            const auto* upd = pair.findNotice(pair.guestNotices, net::Notice::Updated, 7u);
            CHECK_TRUE(upd != nullptr);
            if (upd) {
                bool sawPoison = false;
                for (const auto& e : upd->events) {
                    if (e.kind == "poison" && e.target == 3) {
                        sawPoison = true;
                        CHECK_EQ(e.amount, 4);
                        CHECK_EQ(e.absorbed, 0);
                    }
                }
                CHECK_TRUE(sawPoison);
            }
        }
    }

    // Part 3: Step-by-step CoopNetworkBridge cursor advancement & idempotency
    {
        sts::CoopNetworkBridge bridge(sts::makeDefaultContentSource());
        sts::CoopBattleInput in;
        in.battleId = 9001u;
        in.characterIds = {"hayek", "hayek"};
        in.seed = 123u;
        net::CoopEncounter enc;
        enc.baseHp = 30;
        enc.name = "Dummy";
        enc.pattern = {{sts::IntentKind::Defend, 0, 0, 5, 0, {}}};
        CHECK_EQ(bridge.start(in, enc).code, sts::Error::Ok);

        const auto b1 = bridge.eventsAfter(in.battleId, 0u);
        CHECK_EQ(b1.core.code, sts::Error::Ok);
        CHECK_FALSE(b1.core.gap);
        CHECK_TRUE(b1.core.nextCursor > 0u);
        // Same cursor returns identical batch; advanced cursor returns empty
        const auto b1Again = bridge.eventsAfter(in.battleId, 0u);
        CHECK_TRUE(eventsEqual(b1.events, b1Again.events));
        const auto bEmpty = bridge.eventsAfter(in.battleId, b1.core.nextCursor);
        CHECK_EQ(bEmpty.core.code, sts::Error::Ok);
        CHECK_FALSE(bEmpty.core.gap);
        CHECK_TRUE(bEmpty.events.empty());
    }
}

// ===========================================================================
// A3: Co-op victory revive HP, single revive event & dead/settlement Unknown intent
// ===========================================================================
void testA3_VictoryReviveAndUnknownIntent() {
    StageACatalog cat;
    sts::Character fragile{
        "small", "Fragile", "Test", 5, 3, {"defend", "defend", "defend", "defend", "defend"}, {}};
    sts::Character slayer{
        "hayek", "Slayer", "Test", 80, 3, {"heavy_slash", "strike", "strike", "strike", "strike"}, {}};
    cat.setCharacters({fragile, slayer});

    StageACoopPair pair(&cat);
    CHECK_TRUE(pair.connectAndReady("small", "hayek"));

    // Two enemies: baseHp=3 -> ceil(3*1.8)=6 HP each; E0 attacks for 8 (kills P0 maxHp=5)
    net::CoopEncounter enc;
    enc.enemies = {{3, "KillerA", {{sts::IntentKind::Attack, 8, 1, 0, 0, {}}}},
                   {3, "KillerB", {{sts::IntentKind::Attack, 4, 1, 0, 0, {}}}}};

    CHECK_EQ(pair.host.startBattle(3001u, enc).code, sts::Error::Ok);
    CHECK_TRUE(pair.syncSnapshots());
    const auto bid = pair.host.snapshot()->battleId;

    // Turn 1: P0 & P1 pass -> enemies hit both -> P0 dies (hp=0, isDead=true), P1 survives (68 HP)
    CHECK_EQ(pair.host.endTurn(bid, 1u).code, sts::Error::Ok);
    CHECK_TRUE(pair.syncRevision(2u));
    CHECK_EQ(pair.guest.endTurn(bid, 2u).code, sts::Error::Ok);
    CHECK_TRUE(pair.syncRevision(3u));

    const auto snap3 = *pair.host.snapshot();
    CHECK_TRUE(snapshotsEqual(snap3, *pair.guest.snapshot()));
    CHECK_EQ(snap3.players[0].unit.hp, 0);
    CHECK_TRUE(snap3.players[0].isDead);
    CHECK_EQ(snap3.activeSlot, 1); // Dead P0 skipped

    // Dead P0 cannot act -> WrongActor
    CHECK_EQ(pair.host.endTurn(bid, 3u).code, sts::Error::WrongActor);
    CHECK_EQ(pair.host.playCard(bid, 3u, 1u, 2).code, sts::Error::WrongActor);

    // P1 kills Enemy 0 (id=2, 6 HP) first; Enemy 1 (id=3) still alive
    const auto strike1 = findHandCard(pair.guest.snapshot()->players[1].hand, "strike");
    CHECK_TRUE(strike1.has_value());
    if (!strike1)
        return;
    CHECK_EQ(pair.guest.playCard(bid, 3u, *strike1, 2).code, sts::Error::Ok);
    CHECK_TRUE(pair.syncRevision(4u));

    const auto snap4 = *pair.guest.snapshot();
    CHECK_TRUE(snapshotsEqual(*pair.host.snapshot(), snap4));
    CHECK_FALSE(snap4.won.has_value());
    CHECK_EQ(snap4.enemies[0].hp, 0);
    CHECK_TRUE(snap4.enemies[0].intent.has_value());
    if (snap4.enemies[0].intent) {
        CHECK_EQ(snap4.enemies[0].intent->kind, sts::IntentKind::Unknown);
    }
    CHECK_EQ(snap4.enemies[1].hp, 6);
    CHECK_TRUE(snap4.enemies[1].intent.has_value());
    if (snap4.enemies[1].intent) {
        CHECK_EQ(snap4.enemies[1].intent->kind, sts::IntentKind::Attack);
    }

    // P1 kills final Enemy 1 (id=3, 6 HP) -> Victory!
    const auto strike2 = findHandCard(snap4.players[1].hand, "strike");
    CHECK_TRUE(strike2.has_value());
    if (!strike2)
        return;
    CHECK_EQ(pair.guest.playCard(bid, 4u, *strike2, 3).code, sts::Error::Ok);
    CHECK_TRUE(pair.pumpUntil([&]() {
        return pair.host.snapshot().has_value() && pair.guest.snapshot().has_value() &&
               pair.host.snapshot()->won == std::optional<bool>(true) &&
               pair.guest.snapshot()->won == std::optional<bool>(true) &&
               pair.host.room().phase == net::RoomPhase::Lobby &&
               pair.guest.room().phase == net::RoomPhase::Lobby;
    }));

    const auto snap5 = *pair.guest.snapshot();
    CHECK_TRUE(snapshotsEqual(*pair.host.snapshot(), snap5));
    CHECK_EQ(snap5.activeSlot, -1);
    // P0 revived to max(1, 5 / 2) = 2 HP and isDead == false
    CHECK_EQ(snap5.players[0].unit.hp, 2);
    CHECK_FALSE(snap5.players[0].isDead);
    // All enemies at settlement carry Unknown intent
    for (const auto& enemy : snap5.enemies) {
        CHECK_TRUE(enemy.intent.has_value());
        if (enemy.intent) {
            CHECK_EQ(enemy.intent->kind, sts::IntentKind::Unknown);
        }
    }
    CHECK_TRUE(snap5.enemy.intent.has_value());
    if (snap5.enemy.intent) {
        CHECK_EQ(snap5.enemy.intent->kind, sts::IntentKind::Unknown);
    }

    // Exactly 1 revive event in the winning batch, none in earlier batches
    int totalReviveAcrossAllNotices = 0;
    for (const auto& n : pair.guestNotices) {
        for (const auto& e : n.events) {
            if (e.kind == "revive") {
                ++totalReviveAcrossAllNotices;
                CHECK_EQ(n.revision, 5u);
                CHECK_EQ(e.source, 0);
                CHECK_EQ(e.target, 0);
                CHECK_EQ(e.amount, 2);
            }
        }
    }
    CHECK_EQ(totalReviveAcrossAllNotices, 1);
    CHECK_TRUE(pair.findNotice(pair.hostNotices, net::Notice::Ended, 5u) != nullptr);
    CHECK_TRUE(pair.findNotice(pair.guestNotices, net::Notice::Ended, 5u) != nullptr);

    // Edge case: maxHp=1 dead player revives to max(1, 1/2) == 1 (never 0)
    {
        StageACatalog minCat;
        sts::Character oneHp{"tiny", "Tiny", "Test", 1, 3, {"defend", "defend", "defend", "defend", "defend"},
                             {}};
        minCat.setCharacters({oneHp, slayer});
        StageACoopPair p(&minCat);
        CHECK_TRUE(p.connectAndReady("tiny", "hayek"));
        net::CoopEncounter e;
        e.baseHp = 3;
        e.name = "Poke";
        e.pattern = {{sts::IntentKind::Attack, 2, 1, 0, 0, {}}};
        CHECK_EQ(p.host.startBattle(3002u, e).code, sts::Error::Ok);
        CHECK_TRUE(p.syncSnapshots());
        const auto id2 = p.host.snapshot()->battleId;
        CHECK_EQ(p.host.endTurn(id2, 1u).code, sts::Error::Ok);
        CHECK_TRUE(p.syncRevision(2u));
        CHECK_EQ(p.guest.endTurn(id2, 2u).code, sts::Error::Ok);
        CHECK_TRUE(p.syncRevision(3u));
        const auto sCard = findHandCard(p.guest.snapshot()->players[1].hand, "strike");
        CHECK_TRUE(sCard.has_value());
        if (sCard) {
            CHECK_EQ(p.guest.playCard(id2, 3u, *sCard, 2).code, sts::Error::Ok);
            CHECK_TRUE(p.pumpUntil([&]() {
                return p.guest.snapshot() && p.guest.snapshot()->won == std::optional<bool>(true);
            }));
            CHECK_EQ(p.guest.snapshot()->players[0].unit.hp, 1);
            CHECK_FALSE(p.guest.snapshot()->players[0].isDead);
        }
    }
}

// ===========================================================================
// A4: EventList.gap legacy default compat + single-poll empty gap then normal batch
// ===========================================================================
void testA4_EventListGapCompatAndSinglePollOrdering() {
    // Part 1: Wire-level loopback server driving a real CoopSession guest:
    //   (a) Legacy EventList without trailing gap field -> parses cleanly with gap==false
    //   (b) Single poll() receiving empty gap=true batch (rev 5, jumping 1->5) followed
    //       immediately by normal gap=false batch (rev 6) -> two ordered notices, each
    //       carrying its own immutable paired notice.snapshot, without disconnect
    //   (c) Explicit trailing "0" -> parses cleanly with gap==false
    {
        auto catalog = sts::makeBattleGameData();
        RawLoopbackServer srv;
        CHECK_TRUE(srv.listenLoopback());

        std::uint64_t nowMs = 1000;
        net::CoopSession guest(*catalog, [&]() { return nowMs; }, 5000);
        CHECK_EQ(guest.join("127.0.0.1", srv.port()).code, sts::Error::Ok);

        bool accepted = false;
        for (int i = 0; i < 500; ++i) {
            guest.poll();
            if (srv.acceptNonBlocking()) {
                accepted = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_TRUE(accepted);
        if (!accepted)
            return;

        // Let guest send Hello, then send Room
        for (int i = 0; i < 30; ++i) {
            guest.poll();
            srv.drainIncoming();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_TRUE(srv.sendAll(buildWireFrame(net::Msg::Room, {"hayek", "hayek", "1", "1"})));
        bool inLobby = false;
        for (int i = 0; i < 500; ++i) {
            guest.poll();
            if (guest.room().phase == net::RoomPhase::Lobby && guest.room().peerConnected) {
                inLobby = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_TRUE(inLobby);

        // (a) Send StartBattle (rev=1, p0 hp=80) + LEGACY EventList (NO gap field!)
        const std::uint64_t bid = 7777u;
        const auto snap1 = makeWireSnapshot(bid, 1u, 80, 40);
        const std::string legacyStart = buildWireFrame(net::Msg::StartBattle, packSnapshotFields(snap1)) +
                                        buildWireFrame(net::Msg::EventList, {std::to_string(bid), "1", "1",
                                                                             "turn", "0", "0", "0", "0", ""});
        CHECK_TRUE(srv.sendAll(legacyStart));

        std::vector<net::CoopNotice> startNotices;
        for (int i = 0; i < 500 && startNotices.empty(); ++i) {
            startNotices = guest.poll();
            if (startNotices.empty())
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_EQ(startNotices.size(), 1);
        if (startNotices.size() == 1) {
            CHECK_EQ(startNotices[0].kind, net::Notice::Started);
            CHECK_EQ(startNotices[0].battleId, bid);
            CHECK_EQ(startNotices[0].revision, 1u);
            CHECK_FALSE(startNotices[0].gap);
            CHECK_EQ(startNotices[0].events.size(), 1);
            CHECK_TRUE(startNotices[0].snapshot != nullptr);
            if (startNotices[0].snapshot) {
                CHECK_EQ(startNotices[0].snapshot->revision, 1u);
                CHECK_EQ(startNotices[0].snapshot->players[0].unit.hp, 80);
            }
        }
        CHECK_EQ(guest.room().phase, net::RoomPhase::Battle);

        // (b) Send BOTH batches back-to-back in ONE TCP send so a single guest.poll()
        // reads and commits both notices in order:
        //   Batch 1: Snapshot(rev=5, p0 hp=70) + EventList(rev=5, count=0, gap="1")
        //   Batch 2: Snapshot(rev=6, p0 hp=64) + EventList(rev=6, count=1 damage 6, omitted gap)
        const auto snap5 = makeWireSnapshot(bid, 5u, 70, 34);
        const auto snap6 = makeWireSnapshot(bid, 6u, 64, 34);
        const std::string stickyBatches =
            buildWireFrame(net::Msg::Snapshot, packSnapshotFields(snap5)) +
            buildWireFrame(net::Msg::EventList, {std::to_string(bid), "5", "0", "1"}) +
            buildWireFrame(net::Msg::Snapshot, packSnapshotFields(snap6)) +
            buildWireFrame(net::Msg::EventList,
                           {std::to_string(bid), "6", "1", "damage", "2", "0", "6", "0", ""});
        CHECK_TRUE(srv.sendAll(stickyBatches));
        // Brief pause so loopback kernel delivers the single write completely before ONE poll()
        std::this_thread::sleep_for(std::chrono::milliseconds(30));

        const auto singlePollNotices = guest.poll();
        CHECK_EQ(singlePollNotices.size(), 2);
        if (singlePollNotices.size() == 2) {
            const auto& nGap = singlePollNotices[0];
            const auto& nNorm = singlePollNotices[1];

            CHECK_EQ(nGap.kind, net::Notice::Updated);
            CHECK_EQ(nGap.battleId, bid);
            CHECK_EQ(nGap.revision, 5u);
            CHECK_TRUE(nGap.gap);
            CHECK_TRUE(nGap.events.empty());
            CHECK_TRUE(nGap.snapshot != nullptr);
            if (nGap.snapshot) {
                CHECK_EQ(nGap.snapshot->revision, 5u);
                CHECK_EQ(nGap.snapshot->players[0].unit.hp, 70);
                CHECK_EQ(nGap.snapshot->enemies[0].hp, 34);
            }

            CHECK_EQ(nNorm.kind, net::Notice::Updated);
            CHECK_EQ(nNorm.battleId, bid);
            CHECK_EQ(nNorm.revision, 6u);
            CHECK_FALSE(nNorm.gap);
            CHECK_EQ(nNorm.events.size(), 1);
            if (nNorm.events.size() == 1) {
                CHECK_EQ(nNorm.events[0].kind, "damage");
                CHECK_EQ(nNorm.events[0].amount, 6);
            }
            CHECK_TRUE(nNorm.snapshot != nullptr);
            if (nNorm.snapshot) {
                CHECK_EQ(nNorm.snapshot->revision, 6u);
                CHECK_EQ(nNorm.snapshot->players[0].unit.hp, 64);
            }
        }
        CHECK_EQ(guest.room().phase, net::RoomPhase::Battle);
        CHECK_TRUE(guest.snapshot().has_value());
        if (guest.snapshot()) {
            CHECK_EQ(guest.snapshot()->revision, 6u);
            CHECK_EQ(guest.snapshot()->players[0].unit.hp, 64);
        }

        // (c) Explicit trailing "0" in EventList -> decoded cleanly as gap == false
        const auto snap7 = makeWireSnapshot(bid, 7u, 64, 28);
        const std::string explicitZero =
            buildWireFrame(net::Msg::Snapshot, packSnapshotFields(snap7)) +
            buildWireFrame(net::Msg::EventList,
                           {std::to_string(bid), "7", "1", "damage", "0", "2", "6", "0", "", "0"});
        CHECK_TRUE(srv.sendAll(explicitZero));
        std::vector<net::CoopNotice> rev7Notices;
        for (int i = 0; i < 500 && rev7Notices.empty(); ++i) {
            rev7Notices = guest.poll();
            if (rev7Notices.empty())
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_EQ(rev7Notices.size(), 1);
        if (rev7Notices.size() == 1) {
            CHECK_EQ(rev7Notices[0].kind, net::Notice::Updated);
            CHECK_EQ(rev7Notices[0].revision, 7u);
            CHECK_FALSE(rev7Notices[0].gap);
            CHECK_TRUE(rev7Notices[0].snapshot != nullptr);
            if (rev7Notices[0].snapshot) {
                CHECK_EQ(rev7Notices[0].snapshot->revision, 7u);
            }
        }
    }

    // Part 2: Real CoopSession loopback genuine >200-event window overflow
    // (gap==true carrying full 200-event window), followed by normal incremental
    // recovery (gap==false) without disconnect, plus direct bridge overflow check.
    {
        StageACatalog cat;
        // Use lainly for both slots so 60% skill chain-casting on iron_wall reliably
        // builds enough shield to push 4 enemies x 16 hits x 2 players over 200 events
        // in one enemy-turn action on both libstdc++ (GCC) and MSVC STL.
        sts::Character chainTank{"lainly",
                                 "LainlyTank",
                                 "Test",
                                 500,
                                 3,
                                 {"iron_wall", "iron_wall", "iron_wall", "iron_wall", "iron_wall"},
                                 {"star_poker"}};
        cat.setCharacters({chainTank});

        net::CoopEncounter swarm;
        swarm.enemies.assign(4, net::CoopEnemy{20, "Swarm", {{sts::IntentKind::Attack, 1, 16, 0, 0, {}}}});

        bool observedRealOverflow = false;
        for (std::uint32_t seed = 0u; seed < 64u && !observedRealOverflow; ++seed) {
            StageACoopPair pair(&cat);
            CHECK_TRUE(pair.connectAndReady("lainly", "lainly"));
            CHECK_EQ(pair.host.startBattle(seed, swarm).code, sts::Error::Ok);
            CHECK_TRUE(pair.syncSnapshots());
            const auto bid = pair.host.snapshot()->battleId;

            const auto* hStart = pair.findNotice(pair.hostNotices, net::Notice::Started, 1u);
            const auto* gStart = pair.findNotice(pair.guestNotices, net::Notice::Started, 1u);
            CHECK_TRUE(hStart != nullptr && gStart != nullptr);
            if (!hStart || !gStart)
                return;
            CHECK_FALSE(hStart->gap);
            CHECK_FALSE(gStart->gap);

            std::uint64_t rev = 1u;
            while (pair.host.snapshot()->players[0].energy >= 2) {
                const auto cardId = findHandCard(pair.host.snapshot()->players[0].hand, "iron_wall");
                if (!cardId)
                    break;
                CHECK_EQ(pair.host.playCard(bid, rev, *cardId, 0).code, sts::Error::Ok);
                ++rev;
                CHECK_TRUE(pair.syncRevision(rev));
            }
            CHECK_EQ(pair.host.endTurn(bid, rev).code, sts::Error::Ok);
            ++rev;
            CHECK_TRUE(pair.syncRevision(rev));

            while (pair.guest.snapshot()->players[1].energy >= 2) {
                const auto cardId = findHandCard(pair.guest.snapshot()->players[1].hand, "iron_wall");
                if (!cardId)
                    break;
                CHECK_EQ(pair.guest.playCard(bid, rev, *cardId, 1).code, sts::Error::Ok);
                ++rev;
                CHECK_TRUE(pair.syncRevision(rev));
            }
            CHECK_EQ(pair.guest.endTurn(bid, rev).code, sts::Error::Ok);
            ++rev;
            CHECK_TRUE(pair.syncRevision(rev));

            const auto* hOv = pair.findNotice(pair.hostNotices, net::Notice::Updated, rev);
            const auto* gOv = pair.findNotice(pair.guestNotices, net::Notice::Updated, rev);
            CHECK_TRUE(hOv != nullptr && gOv != nullptr);
            if (!hOv || !gOv)
                return;
            if (!gOv->gap)
                continue;

            observedRealOverflow = true;
            // Both host & guest must observe genuine gap==true with full non-empty 200-event window
            CHECK_TRUE(hOv->gap);
            CHECK_TRUE(gOv->gap);
            CHECK_EQ(hOv->events.size(), 200u);
            CHECK_EQ(gOv->events.size(), 200u);
            CHECK_TRUE(eventsEqual(hOv->events, gOv->events));
            CHECK_TRUE(hOv->snapshot != nullptr && gOv->snapshot != nullptr);
            if (hOv->snapshot && gOv->snapshot) {
                CHECK_TRUE(snapshotsEqual(*hOv->snapshot, *gOv->snapshot));
                CHECK_EQ(gOv->snapshot->round, 2);
                CHECK_EQ(gOv->snapshot->activeSlot, 0);
            }
            // Verify window contents are real battle events consistent with enemy multi-hit + round-2 start
            int damageEvents = 0;
            int blockLossEvents = 0;
            bool sawRound2Turn = false;
            for (const auto& e : gOv->events) {
                if (e.kind == "damage" && (e.target == 0 || e.target == 1))
                    ++damageEvents;
                if (e.kind == "block_loss" && (e.target == 0 || e.target == 1))
                    ++blockLossEvents;
                if (e.kind == "turn" && e.source == 0)
                    sawRound2Turn = true;
            }
            CHECK_TRUE(damageEvents > 0);
            CHECK_TRUE(blockLossEvents > 0);
            CHECK_TRUE(sawRound2Turn);

            // Immediate subsequent normal action must recover with gap==false and matching snapshot
            CHECK_EQ(pair.host.endTurn(bid, rev).code, sts::Error::Ok);
            ++rev;
            CHECK_TRUE(pair.syncRevision(rev));
            const auto* hNext = pair.findNotice(pair.hostNotices, net::Notice::Updated, rev);
            const auto* gNext = pair.findNotice(pair.guestNotices, net::Notice::Updated, rev);
            CHECK_TRUE(hNext != nullptr && gNext != nullptr);
            if (hNext && gNext) {
                CHECK_FALSE(hNext->gap);
                CHECK_FALSE(gNext->gap);
                CHECK_FALSE(gNext->events.empty());
                CHECK_TRUE(gNext->events.size() < 200u);
                CHECK_TRUE(eventsEqual(hNext->events, gNext->events));
                CHECK_TRUE(hNext->snapshot != nullptr && gNext->snapshot != nullptr);
                if (hNext->snapshot && gNext->snapshot) {
                    CHECK_TRUE(snapshotsEqual(*hNext->snapshot, *gNext->snapshot));
                    CHECK_EQ(gNext->snapshot->round, 2);
                    CHECK_EQ(gNext->snapshot->activeSlot, 1);
                }
            }
            CHECK_EQ(pair.host.room().phase, net::RoomPhase::Battle);
            CHECK_EQ(pair.guest.room().phase, net::RoomPhase::Battle);
        }
        CHECK_TRUE(observedRealOverflow);

        // Direct CoopNetworkBridge check: overflow 200-event ring buffer -> core.gap == true
        // with full non-empty 200-event window in strict sequence order
        sts::CoopNetworkBridge bridge(sts::makeDefaultContentSource());
        sts::CoopBattleInput in;
        in.battleId = 4005u;
        in.characterIds = {"hayek", "hayek"};
        in.seed = 42u;
        net::CoopEncounter dummy;
        dummy.baseHp = 500;
        dummy.name = "Target";
        dummy.pattern = {{sts::IntentKind::Stunned, 0, 0, 0, 0, {}}};
        CHECK_EQ(bridge.start(in, dummy).code, sts::Error::Ok);
        std::uint64_t bRev = 1u;
        for (int round = 0; round < 20; ++round) {
            CHECK_EQ(bridge.endTurn(0, in.battleId, bRev++).code, sts::Error::Ok);
            CHECK_EQ(bridge.endTurn(1, in.battleId, bRev++).code, sts::Error::Ok);
        }
        const auto staleBatch = bridge.eventsAfter(in.battleId, 0u);
        CHECK_EQ(staleBatch.core.code, sts::Error::Ok);
        CHECK_TRUE(staleBatch.core.gap);
        CHECK_TRUE(staleBatch.core.firstAvailable > 1u);
        CHECK_EQ(staleBatch.core.events.size(), 200u);
        CHECK_EQ(staleBatch.events.size(), 200u);
        if (!staleBatch.core.events.empty()) {
            CHECK_EQ(staleBatch.core.events.front().sequence, staleBatch.core.firstAvailable);
            CHECK_EQ(staleBatch.core.events.back().sequence, staleBatch.core.nextCursor);
            std::uint64_t prevSeq = 0u;
            for (const auto& ce : staleBatch.core.events) {
                CHECK_TRUE(ce.sequence > prevSeq);
                prevSeq = ce.sequence;
            }
        }
        // Advancing cursor to nextCursor clears gap
        const auto freshBatch = bridge.eventsAfter(in.battleId, staleBatch.core.nextCursor);
        CHECK_EQ(freshBatch.core.code, sts::Error::Ok);
        CHECK_FALSE(freshBatch.core.gap);
        CHECK_TRUE(freshBatch.events.empty());
    }
}

// ===========================================================================
// A5: Disconnect/leave abandonBattle, keep published snapshot, no reward &
//     save_slot1.json preserved byte-for-byte + reloadable
// ===========================================================================
void testA5_AbandonKeepSnapshotAndSaveSlotIsolation() {
    TempDirGuard tmp("a5_save");
    ScopedCurrentPath cwdGuard(tmp.path());
    CHECK_TRUE(cwdGuard.ok());
    if (!cwdGuard.ok())
        return;

    // 1. Seed a real single-player save_slot1.json using makeBattleGameData + RunState
    //    (checkpoint requires currentNode != 0 and Phase::MapSelect)
    const fs::path slotRel = fs::path("save_slot1.json");
    const fs::path slotAbs = tmp.path() / "save_slot1.json";
    int savedHp = 0;
    std::size_t savedDeckSize = 0;
    {
        auto spData = sts::makeBattleGameData();
        sts::RunState run(*spData);
        CHECK_EQ(run.startRun("hayek", 5050u).code, sts::Error::Ok);
        // Advance past start node 0 to obtain a valid MapSelect checkpoint
        const auto firstNodes = run.reachableNodes();
        CHECK_FALSE(firstNodes.empty());
        if (firstNodes.empty())
            return;
        int chosenNode = firstNodes.front();
        for (int nid : firstNodes) {
            const auto k = run.map()[static_cast<std::size_t>(nid)].kind;
            if (k == sts::NodeKind::Chest || k == sts::NodeKind::Rest) {
                chosenNode = nid;
                break;
            }
        }
        CHECK_EQ(run.enterNode(chosenNode).code, sts::Error::Ok);
        if (run.phase() == sts::Phase::Chest) {
            CHECK_EQ(run.skipChest(run.nodeActionId()).code, sts::Error::Ok);
        } else if (run.phase() == sts::Phase::Rest) {
            CHECK_EQ(run.restHeal(run.nodeActionId()).code, sts::Error::Ok);
        } else if (run.phase() == sts::Phase::Battle) {
            const auto bIn = run.battleInput();
            CHECK_TRUE(bIn.has_value());
            if (!bIn)
                return;
            CHECK_EQ(run.finishBattle({bIn->battleId, true, 75}).code, sts::Error::Ok);
            CHECK_EQ(run.skipReward(run.currentOffer()->id).code, sts::Error::Ok);
        }
        CHECK_EQ(run.phase(), sts::Phase::MapSelect);
        savedHp = run.hp();
        savedDeckSize = run.deck().size();
        const auto cp = run.checkpoint();
        CHECK_TRUE(cp.has_value());
        if (!cp)
            return;
        sts::SaveManager sm(slotRel);
        CHECK_EQ(sm.save(*cp), sts::SaveStatus::Ok);
    }
    CHECK_TRUE(fs::exists(slotAbs));
    const std::string rawBefore = readRawFile(slotAbs);
    CHECK_FALSE(rawBefore.empty());

    // 2. Subcase (a): Mid-battle peer leave -> host retains published snapshot,
    //    abandons active battle, and reusing the SAME host CoopSession starts a new battleId.
    {
        StageACoopPair pair(nullptr, 2000);
        CHECK_TRUE(pair.connectAndReady("hayek", "lainly"));
        net::CoopEncounter enc;
        enc.baseHp = 50;
        enc.name = "Guardian";
        enc.pattern = {{sts::IntentKind::Defend, 0, 0, 5, 0, {}}};
        CHECK_EQ(pair.host.startBattle(5001u, enc).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncSnapshots());
        const auto preDisconnectSnap = *pair.host.snapshot();

        // Client leaves abruptly mid-battle
        pair.guest.leave();
        CHECK_TRUE(pair.pumpUntil([&]() { return pair.host.room().phase == net::RoomPhase::Offline; }));

        // Host must retain last published snapshot for display, emit Disconnected, NO Ended
        CHECK_TRUE(pair.host.snapshot().has_value());
        if (pair.host.snapshot()) {
            CHECK_TRUE(snapshotsEqual(*pair.host.snapshot(), preDisconnectSnap));
        }
        bool sawHostDisc = false;
        bool sawHostEnded = false;
        for (const auto& n : pair.hostNotices) {
            if (n.kind == net::Notice::Disconnected)
                sawHostDisc = true;
            if (n.kind == net::Notice::Ended)
                sawHostEnded = true;
        }
        CHECK_TRUE(sawHostDisc);
        CHECK_FALSE(sawHostEnded);
        CHECK_EQ(readRawFile(slotAbs), rawBefore);

        // Reuse the exact SAME host CoopSession to re-host, accept peer, and start a fresh battle
        pair.hostNotices.clear();
        pair.guestNotices.clear();
        CHECK_TRUE(pair.connectAndReady("hayek", "lainly"));
        CHECK_EQ(pair.host.startBattle(5006u, enc).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncSnapshots());
        CHECK_TRUE(pair.host.snapshot().has_value() && pair.guest.snapshot().has_value());
        if (pair.host.snapshot() && pair.guest.snapshot()) {
            CHECK_NE(pair.host.snapshot()->battleId, preDisconnectSnap.battleId);
            CHECK_EQ(pair.guest.snapshot()->battleId, pair.host.snapshot()->battleId);
            CHECK_EQ(pair.host.snapshot()->revision, 1u);
        }
        CHECK_EQ(readRawFile(slotAbs), rawBefore);
    }

    // 3. Subcase (b): Mid-battle 5000ms heartbeat timeout on host -> host retains published snapshot,
    //    abandons active battle, and reusing the SAME host CoopSession starts a new battleId.
    {
        auto cat = sts::makeBattleGameData();
        std::uint64_t hostNow = 1000;
        std::uint64_t guestNow = 1000;
        net::CoopSession host(*cat, [&]() { return hostNow; }, 5000);
        net::CoopSession guest(*cat, [&]() { return guestNow; }, 5000);

        CHECK_EQ(host.host(0).code, sts::Error::Ok);
        CHECK_EQ(guest.join("127.0.0.1", host.room().port).code, sts::Error::Ok);
        auto pumpPair = [&](net::CoopSession& h, net::CoopSession& g) {
            h.poll();
            g.poll();
        };
        for (int i = 0; i < 500 && !(host.room().peerConnected && guest.room().peerConnected); ++i) {
            pumpPair(host, guest);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_TRUE(host.room().peerConnected);
        CHECK_EQ(host.selectCharacter("hayek").code, sts::Error::Ok);
        CHECK_EQ(guest.selectCharacter("lainly").code, sts::Error::Ok);
        for (int i = 0; i < 500 && host.room().characters[1] != "lainly"; ++i) {
            pumpPair(host, guest);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_EQ(host.ready(true).code, sts::Error::Ok);
        CHECK_EQ(guest.ready(true).code, sts::Error::Ok);
        for (int i = 0; i < 500 && !(host.room().ready[0] && host.room().ready[1]); ++i) {
            pumpPair(host, guest);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_EQ(host.startBattle(5002u).code, sts::Error::Ok);
        for (int i = 0; i < 500 && !guest.snapshot().has_value(); ++i) {
            pumpPair(host, guest);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_TRUE(host.snapshot().has_value());
        const auto snapBeforeTimeout = *host.snapshot();

        // Advance host clock past 5000ms timeout without polling guest -> Timeout
        hostNow += 5000;
        const auto timeoutNotices = host.poll();
        bool sawTimeout = false;
        bool sawEnded = false;
        for (const auto& n : timeoutNotices) {
            if (n.kind == net::Notice::Timeout)
                sawTimeout = true;
            if (n.kind == net::Notice::Ended)
                sawEnded = true;
        }
        CHECK_TRUE(sawTimeout);
        CHECK_FALSE(sawEnded);
        CHECK_EQ(host.room().phase, net::RoomPhase::Offline);
        CHECK_TRUE(host.snapshot().has_value());
        if (host.snapshot()) {
            CHECK_TRUE(snapshotsEqual(*host.snapshot(), snapBeforeTimeout));
        }
        CHECK_EQ(readRawFile(slotAbs), rawBefore);

        // Reuse the exact SAME host CoopSession after 5000ms timeout to open a new room & start a new battle
        guest.leave();
        net::CoopSession guest2(*cat, [&]() { return guestNow; }, 5000);
        CHECK_EQ(host.host(0).code, sts::Error::Ok);
        CHECK_EQ(guest2.join("127.0.0.1", host.room().port).code, sts::Error::Ok);
        for (int i = 0; i < 500 && !(host.room().peerConnected && guest2.room().peerConnected); ++i) {
            pumpPair(host, guest2);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_TRUE(host.room().peerConnected && guest2.room().peerConnected);
        CHECK_EQ(host.selectCharacter("hayek").code, sts::Error::Ok);
        CHECK_EQ(guest2.selectCharacter("lainly").code, sts::Error::Ok);
        for (int i = 0; i < 500 && host.room().characters[1] != "lainly"; ++i) {
            pumpPair(host, guest2);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_EQ(host.ready(true).code, sts::Error::Ok);
        CHECK_EQ(guest2.ready(true).code, sts::Error::Ok);
        for (int i = 0; i < 500 && !(host.room().ready[0] && host.room().ready[1]); ++i) {
            pumpPair(host, guest2);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_EQ(host.startBattle(5005u).code, sts::Error::Ok);
        for (int i = 0; i < 500 && !guest2.snapshot().has_value(); ++i) {
            pumpPair(host, guest2);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK_TRUE(host.snapshot().has_value() && guest2.snapshot().has_value());
        if (host.snapshot() && guest2.snapshot()) {
            CHECK_NE(host.snapshot()->battleId, snapBeforeTimeout.battleId);
            CHECK_EQ(guest2.snapshot()->battleId, host.snapshot()->battleId);
            CHECK_EQ(host.snapshot()->revision, 1u);
        }
        CHECK_EQ(readRawFile(slotAbs), rawBefore);
    }

    // 4. Subcase (c): Host active leave() + CoopNetworkBridge::abandonBattle retirement
    {
        StageACoopPair pair;
        CHECK_TRUE(pair.connectAndReady("hayek", "hayek"));
        CHECK_EQ(pair.host.startBattle(5003u).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncSnapshots());
        const auto oldBid = pair.host.snapshot()->battleId;

        pair.host.leave();
        CHECK_EQ(pair.host.room().phase, net::RoomPhase::Offline);
        CHECK_FALSE(pair.host.snapshot().has_value());
        CHECK_TRUE(pair.pumpUntil([&]() { return pair.guest.room().phase == net::RoomPhase::Offline; }));
        bool guestEnded = false;
        for (const auto& n : pair.guestNotices) {
            if (n.kind == net::Notice::Ended)
                guestEnded = true;
        }
        CHECK_FALSE(guestEnded);

        // Re-host and start a fresh battle cleanly with a new battleId
        CHECK_TRUE(pair.connectAndReady("hayek", "lainly"));
        CHECK_EQ(pair.host.startBattle(5004u).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncSnapshots());
        CHECK_NE(pair.host.snapshot()->battleId, oldBid);

        // Direct bridge abandonBattle verifies active battle destruction & ID retirement
        sts::CoopNetworkBridge bridge(sts::makeDefaultContentSource());
        sts::CoopBattleInput in;
        in.battleId = 5555u;
        in.characterIds = {"hayek", "lainly"};
        in.seed = 99u;
        CHECK_EQ(bridge.start(in).code, sts::Error::Ok);
        CHECK_EQ(bridge.abandonBattle(5555u).code, sts::Error::Ok);
        CHECK_FALSE(bridge.snapshot().has_value());
        CHECK_FALSE(bridge.outcome().has_value());
        CHECK_EQ(bridge.start(in).code, sts::Error::Stale);
    }

    // 5. Verify save_slot1.json is byte-for-byte identical AND loadable + restorable
    CHECK_EQ(readRawFile(slotAbs), rawBefore);
    {
        sts::SaveManager sm(slotRel);
        const auto loaded = sm.load();
        CHECK_EQ(loaded.status, sts::SaveStatus::Ok);
        CHECK_TRUE(loaded.snapshot.has_value());
        if (loaded.snapshot) {
            auto spData = sts::makeBattleGameData();
            sts::RunState restored(*spData);
            CHECK_EQ(restored.restore(*loaded.snapshot), sts::SaveStatus::Ok);
            CHECK_EQ(restored.phase(), sts::Phase::MapSelect);
            CHECK_EQ(restored.hp(), savedHp);
            CHECK_EQ(restored.deck().size(), savedDeckSize);
        }
    }
}

// ===========================================================================
// A6: Protocol size limits, >256 detail truncation & malformed encounter guards
// ===========================================================================
void testA6_ProtocolLimitsAndMalformedInputs() {
    // Part 1: (a) Oversized card ID (>256 bytes) rejected at beginBattle with BadCard;
    //         (b) Event detail/text > 256 bytes (via Lainly ChainCast on long card name)
    //             truncated by CoopNetworkBridge to "See core event log" while preserved in core.
    {
        class LongNameContent final : public sts::BattleContentSource {
        public:
            bool useBadLongId = false;
            std::string badLongId = std::string(270, 'x');
            std::string longCardName = std::string(270, 'N');
            std::vector<sts::Character> characters() const override {
                const std::string cid = useBadLongId ? badLongId : std::string("long_skill");
                sts::Character c{"lainly", "Lainly", "Test", 65, 3, {cid, cid, cid, cid, cid}, {}};
                return {c};
            }
            std::optional<::Card> coreCard(const sts::CardId& id) const override {
                if (id != "long_skill" && id != badLongId)
                    return std::nullopt;
                ::Card c;
                c.id = id;
                c.name = longCardName;
                c.cost = 0;
                c.type = ::CardType::Skill;
                c.target = ::TargetType::Self;
                c.effects = {{::EffectKind::Block, 3, 1, ::StatusType::Strength, {}, 0}};
                return c;
            }
            std::optional<sts::Card> card(const sts::CardId& id) const override {
                if (id != "long_skill" && id != badLongId)
                    return std::nullopt;
                return sts::Card{id, longCardName, "Block 3", 0, sts::Type::Skill, sts::Target::Self};
            }
            sts::Pools rewardPools(const std::string&) const override { return {}; }
            std::optional<std::vector<sts::CoreEncounterEnemy>>
            encounter(const sts::BattleInput&) const override {
                ::CoreEnemyIntent atk;
                atk.kind = ::CoreIntentKind::Attack;
                atk.damage = 5;
                return std::vector<sts::CoreEncounterEnemy>{{"Dummy", 30, {atk}}};
            }
        };

        auto src = std::make_shared<LongNameContent>();
        // (a) Card ID > 256 bytes rejected cleanly by CoopBattleHost wire check
        src->useBadLongId = true;
        {
            sts::CoopNetworkBridge bridge(src);
            sts::CoopBattleInput in;
            in.battleId = 6000u;
            in.characterIds = {"lainly", "lainly"};
            in.seed = 42u;
            CHECK_EQ(bridge.start(in).code, sts::Error::BadCard);
            CHECK_FALSE(bridge.snapshot().has_value());
        }

        // (b) Legal short card ID + >256-byte card name -> ChainCast text > 256 bytes
        //     gets truncated on wire to "See core event log" and kept intact in core.
        src->useBadLongId = false;
        bool sawTruncatedWire = false;
        bool sawFullCore = false;
        for (std::uint32_t seed = 0; seed < 32 && !sawTruncatedWire; ++seed) {
            sts::CoopNetworkBridge bridge(src);
            sts::CoopBattleInput in;
            in.battleId = 6001u + seed;
            in.characterIds = {"lainly", "lainly"};
            in.seed = seed;
            CHECK_EQ(bridge.start(in).code, sts::Error::Ok);
            const auto snapOpt = bridge.snapshot();
            CHECK_TRUE(snapOpt.has_value());
            if (!snapOpt || snapOpt->players[0].hand.empty())
                continue;
            const auto cursor0 = bridge.eventsAfter(in.battleId, 0u).core.nextCursor;
            CHECK_EQ(bridge.playCard(0, in.battleId, 1u, snapOpt->players[0].hand[0].instance, 0).code,
                     sts::Error::Ok);
            const auto batch = bridge.eventsAfter(in.battleId, cursor0);
            CHECK_EQ(batch.core.code, sts::Error::Ok);
            for (const auto& e : batch.events) {
                CHECK_TRUE(e.detail.size() <= 256u);
                if (e.kind == "chain" && e.detail == "See core event log") {
                    sawTruncatedWire = true;
                }
            }
            for (const auto& ce : batch.core.events) {
                if (ce.kind == sts::EventKind::ChainCast && ce.text.size() > 256u) {
                    sawFullCore = true;
                }
            }
        }
        CHECK_TRUE(sawTruncatedWire);
        CHECK_TRUE(sawFullCore);
    }

    // Part 2: NetProtocol maxPayload (> 1 MiB) and maxFields (> 4096) rejected cleanly
    {
        auto cat = sts::makeBattleGameData();
        // (a) Oversized payload length (> 1024*1024)
        {
            net::CoopSession host(*cat);
            CHECK_EQ(host.host(0).code, sts::Error::Ok);
            RawLoopbackClient client;
            CHECK_TRUE(client.connectLoopback(host.room().port));
            for (int i = 0; i < 200; ++i) {
                host.poll();
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            std::string badPayload;
            putBigEndian(badPayload, 1024u * 1024u + 1u, 4);
            putBigEndian(badPayload, static_cast<std::uint32_t>(net::Msg::Hello), 1);
            putBigEndian(badPayload, 0u, 2);
            CHECK_TRUE(client.sendAll(badPayload));

            bool hostClosed = false;
            for (int i = 0; i < 500; ++i) {
                for (const auto& n : host.poll()) {
                    if (n.kind == net::Notice::Disconnected)
                        hostClosed = true;
                }
                if (hostClosed)
                    break;
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            CHECK_TRUE(hostClosed);
            CHECK_EQ(host.room().phase, net::RoomPhase::Offline);
        }

        // (b) Combined malformed frame rejection on CoopSession (Msg::Hello with
        //     4097 empty fields > maxFields 4096). Note: at CoopSession boundary this
        //     observes disconnect on the combined invalid frame rather than isolating
        //     maxFields as a single factor independently of Hello arity validation.
        {
            net::CoopSession host(*cat);
            CHECK_EQ(host.host(0).code, sts::Error::Ok);
            RawLoopbackClient client;
            CHECK_TRUE(client.connectLoopback(host.room().port));
            for (int i = 0; i < 200; ++i) {
                host.poll();
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            std::string badFields;
            const std::uint32_t fieldCount = 4097u;
            const std::uint32_t payloadLen = 3u + fieldCount * 4u;
            putBigEndian(badFields, payloadLen, 4);
            putBigEndian(badFields, static_cast<std::uint32_t>(net::Msg::Hello), 1);
            putBigEndian(badFields, fieldCount, 2);
            for (std::uint32_t k = 0; k < fieldCount; ++k) {
                putBigEndian(badFields, 0u, 4);
            }
            CHECK_TRUE(client.sendAll(badFields));

            bool hostClosed = false;
            for (int i = 0; i < 500; ++i) {
                for (const auto& n : host.poll()) {
                    if (n.kind == net::Notice::Disconnected)
                        hostClosed = true;
                }
                if (hostClosed)
                    break;
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            CHECK_TRUE(hostClosed);
            CHECK_EQ(host.room().phase, net::RoomPhase::Offline);
        }

        // (c) Guest rejects EventList with count > 256 (257) and non-strength negative amount
        for (int badCase = 0; badCase < 2; ++badCase) {
            RawLoopbackServer srv;
            CHECK_TRUE(srv.listenLoopback());
            net::CoopSession guest(*cat);
            CHECK_EQ(guest.join("127.0.0.1", srv.port()).code, sts::Error::Ok);
            bool accepted = false;
            for (int i = 0; i < 500; ++i) {
                guest.poll();
                if (srv.acceptNonBlocking()) {
                    accepted = true;
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            CHECK_TRUE(accepted);
            if (!accepted)
                continue;
            for (int i = 0; i < 20; ++i) {
                guest.poll();
                srv.drainIncoming();
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            CHECK_TRUE(srv.sendAll(buildWireFrame(net::Msg::Room, {"hayek", "hayek", "1", "1"})));
            for (int i = 0; i < 500 && !guest.room().peerConnected; ++i) {
                guest.poll();
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            const auto s1 = makeWireSnapshot(6002u, 1u, 80, 40);
            std::vector<std::string> evFields;
            if (badCase == 0) {
                evFields = {"6002", "1", "257"};
                for (int k = 0; k < 257; ++k) {
                    evFields.insert(evFields.end(), {"system", "-1", "-1", "0", "0", ""});
                }
            } else {
                evFields = {"6002", "1", "1", "damage", "2", "0", "-5", "0", ""};
            }
            CHECK_TRUE(srv.sendAll(buildWireFrame(net::Msg::StartBattle, packSnapshotFields(s1)) +
                                   buildWireFrame(net::Msg::EventList, evFields)));
            bool guestDisconnected = false;
            for (int i = 0; i < 500; ++i) {
                for (const auto& n : guest.poll()) {
                    if (n.kind == net::Notice::Disconnected)
                        guestDisconnected = true;
                }
                if (guestDisconnected)
                    break;
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            CHECK_TRUE(guestDisconnected);
            CHECK_EQ(guest.room().phase, net::RoomPhase::Offline);
        }
    }

    // Part 3: Malformed CoopEncounter rejected atomically without polluting room/snapshot state
    {
        StageACoopPair pair;
        CHECK_TRUE(pair.connectAndReady("hayek", "lainly"));

        std::vector<net::CoopEncounter> badEncounters;
        {
            net::CoopEncounter e;
            e.baseHp = 0;
            badEncounters.push_back(e);
        }
        {
            net::CoopEncounter e;
            e.baseHp = 500001;
            badEncounters.push_back(e);
        }
        {
            net::CoopEncounter e;
            e.name = "";
            badEncounters.push_back(e);
        }
        {
            net::CoopEncounter e;
            e.name = std::string(257, 'A');
            badEncounters.push_back(e);
        }
        {
            net::CoopEncounter e;
            e.pattern.clear();
            badEncounters.push_back(e);
        }
        {
            net::CoopEncounter e;
            e.pattern = {{sts::IntentKind::Attack, 5, 101, 0, 0, {}}};
            badEncounters.push_back(e);
        }
        {
            net::CoopEncounter e;
            e.pattern = {{sts::IntentKind::Attack, 1000001, 1, 0, 0, {}}};
            badEncounters.push_back(e);
        }
        {
            net::CoopEncounter e;
            e.pattern = {{sts::IntentKind::Attack, 5, 0, 0, 0, {}}};
            badEncounters.push_back(e);
        }
        {
            net::CoopEncounter e;
            e.pattern = {{sts::IntentKind::Debuff, 0, 0, 0, -6, "corrosion"}};
            badEncounters.push_back(e);
        }
        {
            net::CoopEncounter e;
            e.pattern = {{sts::IntentKind::Debuff, 0, 0, 0, 0, "corrosion"}};
            badEncounters.push_back(e);
        }
        {
            net::CoopEncounter e;
            for (int i = 0; i < 5; ++i) {
                e.enemies.push_back(
                    {10, "E" + std::to_string(i), {{sts::IntentKind::Stunned, 0, 0, 0, 0, {}}}});
            }
            badEncounters.push_back(e);
        }

        for (const auto& bad : badEncounters) {
            CHECK_EQ(pair.host.startBattle(6010u, bad).code, sts::Error::BadResult);
            CHECK_EQ(pair.host.room().phase, net::RoomPhase::Lobby);
            CHECK_FALSE(pair.host.snapshot().has_value());
        }

        // The exact upper bounds must survive a real TCP snapshot round trip.
        net::CoopEncounter limit;
        limit.pattern = {{sts::IntentKind::Attack, 1000000, 100, 0, 0, {}}};
        CHECK_EQ(pair.host.startBattle(6011u, limit).code, sts::Error::Ok);
        CHECK_TRUE(pair.syncSnapshots());
        CHECK_EQ(pair.guest.snapshot()->enemies.at(0).intent->damage, 1000000);
        CHECK_EQ(pair.guest.snapshot()->enemies.at(0).intent->hits, 100);
        CHECK_EQ(pair.host.room().phase, net::RoomPhase::Battle);
    }
}

// ===========================================================================
// A7: DefaultContentSource catalog + makeBattleGameData() single-player +
//     1-arg vs 2-arg CoopSession::startBattle
// ===========================================================================
void testA7_DefaultContentSourceAndRealBattleFlow() {
    // Part 1: DefaultContentSource completeness audit
    {
        const auto src = sts::makeDefaultContentSource();
        CHECK_TRUE(src != nullptr);
        if (!src)
            return;

        // 2 characters: hayek (80 HP, 3 energy, 10 cards w/ defend) & lainly (65 HP, 3 energy, 9 cards w/ lainly_defend)
        const auto chars = src->characters();
        CHECK_EQ(chars.size(), 2);
        if (chars.size() == 2) {
            CHECK_EQ(chars[0].id, "hayek");
            CHECK_EQ(chars[0].maxHp, 80);
            CHECK_EQ(chars[0].energy, 3);
            CHECK_EQ(chars[0].deck.size(), 10);
            CHECK_EQ(chars[0].relics.size(), 1);
            CHECK_EQ(chars[0].relics[0], "veteran_gloves");
            CHECK_EQ(std::count(chars[0].deck.begin(), chars[0].deck.end(), "defend"), 3);

            CHECK_EQ(chars[1].id, "lainly");
            CHECK_EQ(chars[1].maxHp, 65);
            CHECK_EQ(chars[1].energy, 3);
            CHECK_EQ(chars[1].deck.size(), 9);
            CHECK_EQ(chars[1].relics.size(), 1);
            CHECK_EQ(chars[1].relics[0], "star_poker");
            CHECK_EQ(std::count(chars[1].deck.begin(), chars[1].deck.end(), "lainly_defend"), 3);
        }

        // defend == 5 block, lainly_defend == 4 block
        const auto defCore = src->coreCard("defend");
        const auto lainlyDefCore = src->coreCard("lainly_defend");
        CHECK_TRUE(defCore.has_value() && lainlyDefCore.has_value());
        if (defCore && lainlyDefCore) {
            CHECK_EQ(defCore->effects.size(), 1);
            CHECK_EQ(defCore->effects[0].kind, ::EffectKind::Block);
            CHECK_EQ(defCore->effects[0].value, 5);
            CHECK_EQ(lainlyDefCore->effects.size(), 1);
            CHECK_EQ(lainlyDefCore->effects[0].kind, ::EffectKind::Block);
            CHECK_EQ(lainlyDefCore->effects[0].value, 4);
        }

        // All 21 catalog cards (20 designs + lainly_defend) valid & resolvable by Battle core
        const std::vector<std::string> expectedCards = {
            "strike",      "heavy_slash",   "double_hit",   "armor_break",     "poison_blade",
            "defend",      "lainly_defend", "iron_wall",    "insight",         "weaken",
            "corrode",     "metallicize",   "blood_rage",   "thousand_blades", "battle_spirit",
            "break_guard", "execute",       "light_strike", "spark",           "chain_boost",
            "all_in"};
        for (const auto& cid : expectedCards) {
            const auto disp = src->card(cid);
            const auto core = src->coreCard(cid);
            CHECK_TRUE(disp.has_value());
            CHECK_TRUE(core.has_value());
            if (disp && core) {
                CHECK_EQ(disp->id, cid);
                CHECK_EQ(core->id, cid);
                CHECK_EQ(disp->cost, core->cost);
                CHECK_TRUE(::Battle::canResolveCard(*core));
            }
        }
        CHECK_FALSE(src->card("nonexistent_card").has_value());
        CHECK_FALSE(src->coreCard("nonexistent_card").has_value());

        // Reward pools: hayek vs lainly exclusions
        const auto hayekPools = src->rewardPools("hayek");
        const auto lainlyPools = src->rewardPools("lainly");
        CHECK_EQ(hayekPools.exclusive.size(), 3);
        CHECK_EQ(hayekPools.common.size(), 13);
        CHECK_TRUE(std::find(hayekPools.common.begin(), hayekPools.common.end(), "defend") !=
                   hayekPools.common.end());
        CHECK_TRUE(std::find(hayekPools.common.begin(), hayekPools.common.end(), "lainly_defend") ==
                   hayekPools.common.end());

        CHECK_EQ(lainlyPools.exclusive.size(), 4);
        CHECK_EQ(lainlyPools.common.size(), 12);
        CHECK_TRUE(std::find(lainlyPools.common.begin(), lainlyPools.common.end(), "strike") ==
                   lainlyPools.common.end());
        CHECK_TRUE(std::find(lainlyPools.common.begin(), lainlyPools.common.end(), "defend") ==
                   lainlyPools.common.end());
        CHECK_TRUE(std::find(lainlyPools.common.begin(), lainlyPools.common.end(), "lainly_defend") !=
                   lainlyPools.common.end());

        // All 5 relics (+ aliases) have display names
        for (const char* rid : {"veteran_gloves", "star_poker", "iron_wall", "relic_iron_wall",
                                "poison_coating", "relic_poison", "embers", "relic_ember"}) {
            const auto name = src->relicName(rid);
            CHECK_TRUE(name.has_value() && !name->empty());
        }
        CHECK_FALSE(src->relicName("unknown_relic").has_value());

        // Encounters cover all 4 rule enemies (Slime, SkeletonMage, RockBeast, Gatekeeper)
        std::set<::CoreEnemyKind> seenKinds;
        sts::BattleInput probe;
        probe.battleId = 1u;
        probe.character = chars[0];
        probe.hp = 80;
        probe.deck = chars[0].deck;
        for (int nodeId : {1, 15}) {
            for (std::uint32_t seed = 0; seed < 16; ++seed) {
                probe.kind = sts::NodeKind::Fight;
                probe.nodeId = nodeId;
                probe.seed = seed;
                const auto enc = src->encounter(probe);
                CHECK_TRUE(enc.has_value() && !enc->empty());
                if (enc) {
                    for (const auto& e : *enc)
                        seenKinds.insert(e.kind);
                }
            }
        }
        probe.kind = sts::NodeKind::Elite;
        if (const auto enc = src->encounter(probe)) {
            for (const auto& e : *enc)
                seenKinds.insert(e.kind);
        }
        probe.kind = sts::NodeKind::Boss;
        if (const auto enc = src->encounter(probe)) {
            for (const auto& e : *enc)
                seenKinds.insert(e.kind);
        }
        CHECK_TRUE(seenKinds.count(::CoreEnemyKind::Slime) == 1u);
        CHECK_TRUE(seenKinds.count(::CoreEnemyKind::SkeletonMage) == 1u);
        CHECK_TRUE(seenKinds.count(::CoreEnemyKind::RockBeast) == 1u);
        CHECK_TRUE(seenKinds.count(::CoreEnemyKind::Gatekeeper) == 1u);

        probe.kind = sts::NodeKind::Rest;
        CHECK_FALSE(src->encounter(probe).has_value());
    }

    // Helper: strictly validate non-empty incremental EventBatch and monotonic sequence bounds
    const auto verifyIncrementalBatch = [](const sts::EventBatch& batch, std::uint64_t prevCursor,
                                           std::uint64_t expectedNextCursor) {
        CHECK_EQ(batch.code, sts::Error::Ok);
        CHECK_FALSE(batch.gap);
        CHECK_EQ(batch.nextCursor, expectedNextCursor);
        CHECK_TRUE(batch.nextCursor > prevCursor);
        CHECK_FALSE(batch.events.empty());
        std::uint64_t prevSeq = prevCursor;
        for (const auto& e : batch.events) {
            CHECK_TRUE(e.sequence > prevSeq);
            CHECK_TRUE(e.sequence <= batch.nextCursor);
            prevSeq = e.sequence;
        }
        if (!batch.events.empty()) {
            CHECK_EQ(batch.events.back().sequence, batch.nextCursor);
        }
    };

    // Part 1b: Public GameData contract via makeBattleGameData() — kills Mock fallback
    // (Hayek defend +5 vs Lainly lainly_defend +4) and kills empty-events regression
    {
        auto data = sts::makeBattleGameData();
        CHECK_TRUE(data != nullptr);
        if (!data)
            return;

        // Public catalog exposed by makeBattleGameData() must distinguish defend vs lainly_defend
        const auto chars = data->characters();
        CHECK_EQ(chars.size(), 2);
        if (chars.size() != 2)
            return;
        CHECK_EQ(chars[0].id, "hayek");
        CHECK_EQ(std::count(chars[0].deck.begin(), chars[0].deck.end(), "defend"), 3);
        CHECK_EQ(chars[1].id, "lainly");
        CHECK_EQ(std::count(chars[1].deck.begin(), chars[1].deck.end(), "lainly_defend"), 3);
        CHECK_EQ(std::count(chars[1].deck.begin(), chars[1].deck.end(), "defend"), 0);
        CHECK_TRUE(data->card("defend").has_value());
        CHECK_TRUE(data->card("lainly_defend").has_value());

        // (a) Hayek live battle via public GameData: defend (+5 block) & strike (actual HP damage)
        {
            sts::BattleInput in;
            in.battleId = 7101u;
            in.nodeId = 1;
            in.kind = sts::NodeKind::Fight;
            in.character = chars[0];
            in.hp = chars[0].maxHp;
            in.deck = {"defend", "defend", "defend", "strike", "strike"};
            in.relics = chars[0].relics;
            in.seed = 7101u;

            CHECK_EQ(data->beginBattle(in).code, sts::Error::Ok);
            const auto v0 = data->battleView();
            CHECK_EQ(v0.battleId, in.battleId);
            CHECK_EQ(v0.revision, 1u);
            CHECK_EQ(v0.player.block, 0);
            CHECK_FALSE(v0.enemies.empty());

            const auto initEv = data->eventsAfter(v0.battleId, 0u);
            verifyIncrementalBatch(initEv, 0u, v0.lastEventSeq);
            std::uint64_t cursor = initEv.nextCursor;

            // Play Hayek's defend -> exact +5 temporary block and matching Block + CardPlayed events
            const auto defInst = findHandCard(v0.hand, "defend");
            CHECK_TRUE(defInst.has_value());
            if (!defInst)
                return;
            CHECK_EQ(data->playCard(v0.battleId, v0.revision, *defInst, std::nullopt).code, sts::Error::Ok);
            const auto v1 = data->battleView();
            CHECK_EQ(v1.revision, v0.revision + 1u);
            CHECK_EQ(v1.energy, v0.energy - 1);
            CHECK_EQ(v1.player.block - v0.player.block, 5);

            const auto evDef = data->eventsAfter(v1.battleId, cursor);
            verifyIncrementalBatch(evDef, cursor, v1.lastEventSeq);
            int cardPlayedCount = 0;
            int blockEventCount = 0;
            int blockGainSum = 0;
            for (const auto& e : evDef.events) {
                if (e.kind == sts::EventKind::CardPlayed)
                    ++cardPlayedCount;
                if (e.kind == sts::EventKind::Block && e.target == v1.player.id && e.value > 0) {
                    ++blockEventCount;
                    CHECK_EQ(e.value, 5);
                    blockGainSum += e.value;
                }
            }
            CHECK_EQ(cardPlayedCount, 1);
            CHECK_EQ(blockEventCount, 1);
            CHECK_EQ(blockGainSum, v1.player.block - v0.player.block);
            cursor = evDef.nextCursor;

            // Play Hayek's strike against enemy 0 -> veteran_gloves doubles 6 to 12 real HP loss
            const auto atkInst = findHandCard(v1.hand, "strike");
            CHECK_TRUE(atkInst.has_value());
            if (!atkInst || v1.enemies.empty())
                return;
            const int targetId = v1.enemies[0].id;
            const int prevEnemyHp = v1.enemies[0].hp;
            CHECK_EQ(data->playCard(v1.battleId, v1.revision, *atkInst, targetId).code, sts::Error::Ok);
            const auto v2 = data->battleView();
            CHECK_EQ(v2.revision, v1.revision + 1u);
            const auto enemyIt = std::find_if(v2.enemies.begin(), v2.enemies.end(),
                                              [targetId](const sts::Unit& u) { return u.id == targetId; });
            CHECK_TRUE(enemyIt != v2.enemies.end());
            if (enemyIt != v2.enemies.end()) {
                const int hpLost = prevEnemyHp - enemyIt->hp;
                CHECK_EQ(hpLost, 12);

                const auto evAtk = data->eventsAfter(v2.battleId, cursor);
                verifyIncrementalBatch(evAtk, cursor, v2.lastEventSeq);
                int atkCardCount = 0;
                int dmgEventCount = 0;
                int dmgSum = 0;
                for (const auto& e : evAtk.events) {
                    if (e.kind == sts::EventKind::CardPlayed)
                        ++atkCardCount;
                    if (e.kind == sts::EventKind::Damage && e.target == targetId) {
                        ++dmgEventCount;
                        CHECK_TRUE(e.value > 0);
                        dmgSum += e.value;
                    }
                }
                CHECK_EQ(atkCardCount, 1);
                CHECK_TRUE(dmgEventCount >= 1);
                CHECK_EQ(dmgSum, hpLost);
                cursor = evAtk.nextCursor;
            }
            CHECK_EQ(data->abandonBattle(in.battleId).code, sts::Error::Ok);
        }

        // (b) Lainly live battle via public GameData: lainly_defend (+4 single cast) & light_strike
        // Seed 30u yields mt19937(30u ^ 0x85ebca6bu) words (0xf3dbdd58, 0xf789847e), both > 0.95*2^32,
        // guaranteeing bernoulli_distribution(0.6) == false across both libstdc++ and MSVC STL.
        {
            sts::BattleInput in;
            in.battleId = 7102u;
            in.nodeId = 1;
            in.kind = sts::NodeKind::Fight;
            in.character = chars[1];
            in.hp = chars[1].maxHp;
            in.deck = {"lainly_defend", "lainly_defend", "lainly_defend", "light_strike", "light_strike"};
            in.relics = chars[1].relics;
            in.seed = 30u;

            CHECK_EQ(data->beginBattle(in).code, sts::Error::Ok);
            const auto v0 = data->battleView();
            CHECK_EQ(v0.battleId, in.battleId);
            CHECK_EQ(v0.revision, 1u);
            CHECK_EQ(v0.player.block, 0);
            CHECK_FALSE(v0.enemies.empty());

            const auto initEv = data->eventsAfter(v0.battleId, 0u);
            verifyIncrementalBatch(initEv, 0u, v0.lastEventSeq);
            std::uint64_t cursor = initEv.nextCursor;

            // Play Lainly's lainly_defend -> exact +4 temporary block (single cast, 0 ChainCast)
            const auto defInst = findHandCard(v0.hand, "lainly_defend");
            CHECK_TRUE(defInst.has_value());
            if (!defInst)
                return;
            CHECK_EQ(data->playCard(v0.battleId, v0.revision, *defInst, std::nullopt).code, sts::Error::Ok);
            const auto v1 = data->battleView();
            CHECK_EQ(v1.revision, v0.revision + 1u);
            CHECK_EQ(v1.energy, v0.energy - 1);
            CHECK_EQ(v1.player.block - v0.player.block, 4);

            const auto evDef = data->eventsAfter(v1.battleId, cursor);
            verifyIncrementalBatch(evDef, cursor, v1.lastEventSeq);
            int cardPlayedCount = 0;
            int chainCount = 0;
            int blockEventCount = 0;
            int blockGainSum = 0;
            for (const auto& e : evDef.events) {
                if (e.kind == sts::EventKind::CardPlayed)
                    ++cardPlayedCount;
                if (e.kind == sts::EventKind::ChainCast)
                    ++chainCount;
                if (e.kind == sts::EventKind::Block && e.target == v1.player.id && e.value > 0) {
                    ++blockEventCount;
                    CHECK_EQ(e.value, 4);
                    blockGainSum += e.value;
                }
            }
            CHECK_EQ(cardPlayedCount, 1);
            CHECK_EQ(chainCount, 0);
            CHECK_EQ(blockEventCount, 1);
            CHECK_EQ(blockGainSum, v1.player.block - v0.player.block);
            cursor = evDef.nextCursor;

            // Play Lainly's light_strike (0-cost, 2 + random 0..2 dmg) against enemy 0
            const auto atkInst = findHandCard(v1.hand, "light_strike");
            CHECK_TRUE(atkInst.has_value());
            if (!atkInst || v1.enemies.empty())
                return;
            const int targetId = v1.enemies[0].id;
            const int prevEnemyHp = v1.enemies[0].hp;
            CHECK_EQ(data->playCard(v1.battleId, v1.revision, *atkInst, targetId).code, sts::Error::Ok);
            const auto v2 = data->battleView();
            CHECK_EQ(v2.revision, v1.revision + 1u);
            const auto enemyIt = std::find_if(v2.enemies.begin(), v2.enemies.end(),
                                              [targetId](const sts::Unit& u) { return u.id == targetId; });
            CHECK_TRUE(enemyIt != v2.enemies.end());
            if (enemyIt != v2.enemies.end()) {
                const int hpLost = prevEnemyHp - enemyIt->hp;
                CHECK_IN_RANGE(hpLost, 2, 4);

                const auto evAtk = data->eventsAfter(v2.battleId, cursor);
                verifyIncrementalBatch(evAtk, cursor, v2.lastEventSeq);
                int atkCardCount = 0;
                int dmgEventCount = 0;
                int dmgSum = 0;
                for (const auto& e : evAtk.events) {
                    if (e.kind == sts::EventKind::CardPlayed)
                        ++atkCardCount;
                    if (e.kind == sts::EventKind::Damage && e.target == targetId) {
                        ++dmgEventCount;
                        dmgSum += e.value;
                    }
                }
                CHECK_EQ(atkCardCount, 1);
                CHECK_TRUE(dmgEventCount >= 1);
                CHECK_EQ(dmgSum, hpLost);
                cursor = evAtk.nextCursor;
            }
            CHECK_EQ(data->abandonBattle(in.battleId).code, sts::Error::Ok);
        }
    }

    // Part 2: Real single-player makeBattleGameData() + RunState end-to-end battle,
    // event cursor sync, victory->reward transition & abandonBattle retirement
    {
        auto data = sts::makeBattleGameData();
        sts::RunState run(*data);
        CHECK_EQ(run.startRun("hayek", 7007u).code, sts::Error::Ok);
        const auto nextNodes = run.reachableNodes();
        CHECK_FALSE(nextNodes.empty());
        if (nextNodes.empty())
            return;
        int fightNode = -1;
        for (int nid : nextNodes) {
            if (run.map()[static_cast<std::size_t>(nid)].kind == sts::NodeKind::Fight) {
                fightNode = nid;
                break;
            }
        }
        CHECK_TRUE(fightNode >= 0);
        if (fightNode < 0)
            return;

        CHECK_EQ(run.enterNode(fightNode).code, sts::Error::Ok);
        CHECK_EQ(run.phase(), sts::Phase::Battle);
        const auto bIn = run.battleInput();
        CHECK_TRUE(bIn.has_value());
        if (!bIn)
            return;

        CHECK_EQ(data->beginBattle(*bIn).code, sts::Error::Ok);
        auto view = data->battleView();
        CHECK_EQ(view.battleId, bIn->battleId);
        CHECK_EQ(view.revision, 1u);
        CHECK_EQ(view.turn, 1);
        CHECK_TRUE(view.playerTurn);
        CHECK_EQ(view.energy, 3);
        CHECK_EQ(view.hand.size(), 5);
        CHECK_FALSE(view.enemies.empty());

        std::uint64_t cursor = 0u;
        const auto initBatch = data->eventsAfter(view.battleId, cursor);
        verifyIncrementalBatch(initBatch, cursor, view.lastEventSeq);
        cursor = initBatch.nextCursor;

        // Play multiple turns cleanly until battle finishes (Hayek beats floor-1 Fight)
        int maxTurns = 30;
        while (!data->outcome().has_value() && maxTurns-- > 0) {
            view = data->battleView();
            // Greedily play 0-cost buffs/debuffs, then attacks, then defend
            bool playedAny = true;
            while (playedAny && !data->outcome().has_value()) {
                playedAny = false;
                view = data->battleView();
                int targetEnemyId = -1;
                int targetPrevHp = 0;
                for (const auto& e : view.enemies) {
                    if (e.hp > 0) {
                        targetEnemyId = e.id;
                        targetPrevHp = e.hp;
                        break;
                    }
                }
                if (targetEnemyId < 0)
                    break;

                for (const auto& hc : view.hand) {
                    const auto def = data->card(hc.card);
                    if (!def || def->cost > view.energy)
                        continue;
                    std::optional<int> target;
                    if (def->target == sts::Target::Enemy)
                        target = targetEnemyId;
                    const auto res = data->playCard(view.battleId, view.revision, hc.instance, target);
                    if (res.code == sts::Error::Ok) {
                        const auto after = data->battleView();
                        CHECK_EQ(after.revision, view.revision + 1u);
                        const auto ev = data->eventsAfter(after.battleId, cursor);
                        verifyIncrementalBatch(ev, cursor, after.lastEventSeq);
                        bool sawCardPlayed = false;
                        int targetDmgSum = 0;
                        int playerBlockDelta = 0;
                        for (const auto& item : ev.events) {
                            if (item.kind == sts::EventKind::CardPlayed)
                                sawCardPlayed = true;
                            if (item.kind == sts::EventKind::Damage && item.target == targetEnemyId) {
                                targetDmgSum += item.value;
                            }
                            if (item.kind == sts::EventKind::Block && item.target == after.player.id) {
                                playerBlockDelta += item.value;
                            }
                        }
                        CHECK_TRUE(sawCardPlayed);
                        CHECK_EQ(playerBlockDelta, (after.player.block + after.player.persistentBlock) -
                                                       (view.player.block + view.player.persistentBlock));
                        if (target.has_value()) {
                            const auto it = std::find_if(
                                after.enemies.begin(), after.enemies.end(),
                                [targetEnemyId](const sts::Unit& u) { return u.id == targetEnemyId; });
                            if (it != after.enemies.end()) {
                                CHECK_EQ(targetDmgSum, targetPrevHp - it->hp);
                            }
                        }
                        cursor = ev.nextCursor;
                        playedAny = true;
                        break;
                    }
                }
            }
            if (!data->outcome().has_value()) {
                view = data->battleView();
                CHECK_EQ(data->endTurn(view.battleId, view.revision).code, sts::Error::Ok);
                const auto after = data->battleView();
                const auto ev = data->eventsAfter(after.battleId, cursor);
                verifyIncrementalBatch(ev, cursor, after.lastEventSeq);
                cursor = ev.nextCursor;
            }
        }

        const auto outcome = data->outcome();
        CHECK_TRUE(outcome.has_value());
        if (outcome) {
            CHECK_EQ(outcome->battleId, bIn->battleId);
            CHECK_TRUE(outcome->won);
            CHECK_TRUE(outcome->hp > 0);
            CHECK_EQ(run.finishBattle(*outcome).code, sts::Error::Ok);
            CHECK_EQ(run.phase(), sts::Phase::Reward);
            const auto offer = run.currentOffer();
            CHECK_TRUE(offer.has_value() && !offer->cards.empty());
            if (offer && !offer->cards.empty()) {
                CHECK_EQ(run.chooseReward(offer->id, offer->cards.front()).code, sts::Error::Ok);
                CHECK_EQ(run.phase(), sts::Phase::MapSelect);
            }
        }

        // Cross-run abandonBattle retirement: old battleId permanently returns Stale
        const auto nextRow = run.reachableNodes();
        CHECK_FALSE(nextRow.empty());
        if (!nextRow.empty()) {
            // Find any Fight node or start a new run to enter a guaranteed Fight node
            sts::RunState run2(*data);
            CHECK_EQ(run2.startRun("lainly", 7008u).code, sts::Error::Ok);
            int fightNode2 = -1;
            for (int nid : run2.reachableNodes()) {
                if (run2.map()[static_cast<std::size_t>(nid)].kind == sts::NodeKind::Fight) {
                    fightNode2 = nid;
                    break;
                }
            }
            CHECK_TRUE(fightNode2 >= 0);
            if (fightNode2 >= 0) {
                CHECK_EQ(run2.enterNode(fightNode2).code, sts::Error::Ok);
                const auto bIn2 = run2.battleInput();
                CHECK_TRUE(bIn2.has_value());
                if (bIn2) {
                    CHECK_EQ(data->beginBattle(*bIn2).code, sts::Error::Ok);
                    CHECK_EQ(data->abandonBattle(bIn2->battleId).code, sts::Error::Ok);
                    CHECK_EQ(data->battleView().revision, 0u);
                    CHECK_EQ(data->beginBattle(*bIn2).code, sts::Error::Stale);
                    CHECK_EQ(data->eventsAfter(bIn2->battleId, 0u).code, sts::Error::Stale);
                }
            }
        }
    }

    // Part 3: 1-arg startBattle(seed) (formal rule enemies) vs 2-arg startBattle(seed, config)
    {
        // (a) 1-arg startBattle(seed) delegates to DefaultContentSource rule enemies
        StageACoopPair pair1;
        CHECK_TRUE(pair1.connectAndReady("hayek", "lainly"));
        CHECK_EQ(pair1.host.startBattle(7010u).code, sts::Error::Ok);
        CHECK_TRUE(pair1.syncSnapshots());
        const auto s1 = *pair1.guest.snapshot();
        CHECK_TRUE(snapshotsEqual(*pair1.host.snapshot(), s1));
        CHECK_FALSE(s1.enemies.empty());
        // Node 0 <= 10: either 2 Slimes (coop HP 31 or 33 each) or 1 SkeletonMage (coop HP 44)
        const bool validRuleEncounter =
            (s1.enemies.size() == 2 && (s1.enemies[0].hp == 31 || s1.enemies[0].hp == 33) &&
             (s1.enemies[1].hp == 31 || s1.enemies[1].hp == 33)) ||
            (s1.enemies.size() == 1 && s1.enemies[0].hp == 44);
        CHECK_TRUE(validRuleEncounter);
        CHECK_EQ(pair1.host.endTurn(s1.battleId, 1u).code, sts::Error::Ok);
        CHECK_TRUE(pair1.syncRevision(2u));
        pair1.host.leave();
        pair1.guest.leave();

        // (b) 2-arg startBattle(seed, config) preserves deterministic fixed-intent encounter
        StageACoopPair pair2;
        CHECK_TRUE(pair2.connectAndReady("hayek", "lainly"));
        net::CoopEncounter fixed;
        fixed.baseHp = 25; // ceil(25*1.8) = 45
        fixed.name = "FixedDummy";
        fixed.pattern = {{sts::IntentKind::Defend, 0, 0, 7, 0, {}}};
        CHECK_EQ(pair2.host.startBattle(7011u, fixed).code, sts::Error::Ok);
        CHECK_TRUE(pair2.syncSnapshots());
        const auto s2 = *pair2.guest.snapshot();
        CHECK_TRUE(snapshotsEqual(*pair2.host.snapshot(), s2));
        CHECK_EQ(s2.enemies.size(), 1);
        CHECK_EQ(s2.enemies[0].name, "FixedDummy");
        CHECK_EQ(s2.enemies[0].hp, 45);
        CHECK_TRUE(s2.enemies[0].intent.has_value());
        if (s2.enemies[0].intent) {
            CHECK_EQ(s2.enemies[0].intent->kind, sts::IntentKind::Defend);
            CHECK_EQ(s2.enemies[0].intent->block, 7);
        }
    }
}

} // namespace

void registerStageABridgeTests() {
    sts_test::registerTest("A1", "corrosion intent (corrosion/6), positive block_loss & signed strength",
                           &testA1_CorrosionAndPositiveBlockLoss, "A");
    sts_test::registerTest("A2", "damage absorbed no double-deduction, multi-hit, poison & cursor",
                           &testA2_AbsorbedDamageMultiHitPoisonAndCursor, "A");
    sts_test::registerTest("A3",
                           "co-op victory revive HP, single revive event & dead/settlement Unknown intent",
                           &testA3_VictoryReviveAndUnknownIntent, "A");
    sts_test::registerTest("A4", "EventList.gap legacy compat + single-poll empty gap then normal batch",
                           &testA4_EventListGapCompatAndSinglePollOrdering, "A");
    sts_test::registerTest(
        "A5", "disconnect/leave abandonBattle, keep published snapshot & save_slot1.json isolation",
        &testA5_AbandonKeepSnapshotAndSaveSlotIsolation, "A");
    sts_test::registerTest("A6",
                           "protocol payload/detail>256 limits, combined malformed frame & encounter guards",
                           &testA6_ProtocolLimitsAndMalformedInputs, "A");
    sts_test::registerTest(
        "A7", "DefaultContentSource (defend=5/lainly_defend=4), makeBattleGameData & 1/2-arg startBattle",
        &testA7_DefaultContentSourceAndRealBattleFlow, "A");
}
