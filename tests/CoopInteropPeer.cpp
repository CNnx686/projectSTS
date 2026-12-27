// Build this driver twice, linking against separate old and new production trees.
// tests/coop_interop.py runs each endpoint in its own process on loopback.
#include "adapters/DefaultContentSource.h"
#include "net/CoopSession.h"

#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>

using namespace sts;
using namespace sts::net;

static void check(bool condition) {
    if (!condition)
        throw std::runtime_error("interop check failed");
}
static void ok(Result result) {
    if (result.code != Error::Ok)
        throw std::runtime_error(result.message);
}

// Drive the same old and new production endpoints. In the rejection cases the
// guest must observe transport closure, never an unsupported frame.
static int boundary(CoopSession& peer, bool host, const std::string& mode) {
    const bool hp = mode.find("hp-") == 0;
    const bool overflow = mode.find("-over") != std::string::npos;
    const unsigned last = hp ? (overflow ? 0 : 1) : (overflow ? 4 : 5);
    unsigned received = 0;
    bool ready = false, started = false;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    while (std::chrono::steady_clock::now() < deadline) {
        for (const auto& n : peer.poll()) {
            if (n.kind == Notice::Disconnected) {
                check(n.result.message != "Invalid peer message");
                if (overflow && host)
                    check(n.result.message == "Battle batch exceeds protocol limits");
            }
            if (!n.snapshot)
                continue;
            const auto& s = *n.snapshot;
            check(s.revision == ++received && received <= last && !n.gap);
            if (hp) {
                check(s.enemies.size() == 2);
                for (const auto& enemy : s.enemies)
                    check(enemy.maxHp == 999998 || enemy.maxHp == 999999);
            } else {
                if (received == 4)
                    check(s.enemy.persistentBlock == 500000);
                if (received == 5)
                    check(s.enemy.persistentBlock == 1000000);
                if (received < 5 && s.activeSlot == (host ? 0 : 1))
                    ok(peer.endTurn(s.battleId, s.revision));
            }
        }
        if ((!host && !overflow && received == last) || peer.room().phase == RoomPhase::Offline) {
            check(received == last && (host ? started : true));
            check(last ? (peer.snapshot() && peer.snapshot()->revision == last) : !peer.snapshot());
            if (overflow && last)
                check(peer.snapshot()->enemy.persistentBlock == 500000);
            std::cout << "PASS " << (host ? "host " : "guest ") << mode << " rev=" << last << '\n';
            return 0;
        }
        if (!ready && peer.room().peerConnected) {
            ok(peer.selectCharacter(host ? "hayek" : "lainly"));
            ok(peer.ready(true));
            ready = true;
        }
        if (host && !started && peer.room().ready[0] && peer.room().ready[1]) {
            CoopEncounter fixed;
            fixed.pattern = {{IntentKind::Burrow, 0, 1, 500000, 0, {}},
                             {IntentKind::Burrow, 0, 1, overflow ? 500001 : 500000, 0, {}}};
            auto result = hp ? peer.startBattle(0) : peer.startBattle(0, fixed);
            if (hp && overflow)
                check(result.code == Error::BadResult);
            else
                ok(result);
            started = true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    throw std::runtime_error("boundary timeout");
}

int main(int argc, char** argv) try {
    check(argc == 4);
    const bool host = std::string(argv[1]) == "host";
    const auto seed = static_cast<std::uint32_t>(std::stoul(argv[3]));
    const auto data = makeBattleGameData();
    CoopSession peer(*data);
    if (host) {
        ok(peer.host(0));
        std::cout << peer.room().port << std::endl;
    } else {
        ok(peer.join("127.0.0.1", static_cast<std::uint16_t>(std::stoul(argv[1]))));
    }
    if (std::string(argv[2]).find('-') != std::string::npos)
        return boundary(peer, host, argv[2]);
    bool ready = false, started = false;
    unsigned received = 0;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(12);
    while (std::chrono::steady_clock::now() < deadline) {
        for (const auto& notice : peer.poll()) {
            if (std::string(argv[2]) == "reject" && notice.kind == Notice::Disconnected &&
                notice.result.message == "Invalid peer message" && !peer.snapshot()) {
                std::cout << "PASS rejected malformed packet before publication\n";
                return 0;
            }
            if (!notice.snapshot)
                continue;
            const auto& s = *notice.snapshot;
            check(s.revision == ++received && s.seed == seed && s.enemies.size() == (seed ? 1u : 2u));
#ifndef LEGACY_PEER
            const std::string key = std::string(argv[2]) == "ids" ? (seed ? "skeleton_mage" : "slime") : "";
            for (const auto& e : s.enemies) {
                check(s.enemyContentId(s.battleId, e.id) == key);
                check(peer.enemyContentId(s.battleId, e.id) == key);
            }
#endif
            if ((host && received == 1) || (!host && received == 2))
                ok(peer.endTurn(s.battleId, s.revision));
        }
        if (received == 3 && (!host || peer.room().phase == RoomPhase::Offline)) {
            std::cout << "PASS " << (host ? "host" : "guest") << " revisions=3 " << argv[2] << '\n';
            return 0;
        }
        check(peer.room().phase != RoomPhase::Offline);
        if (!ready && peer.room().peerConnected) {
            ok(peer.selectCharacter(host ? "hayek" : "lainly"));
            ok(peer.ready(true));
            ready = true;
        }
        if (host && !started && peer.room().ready[0] && peer.room().ready[1]) {
            ok(peer.startBattle(seed));
            started = true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    throw std::runtime_error("interop timeout");
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
