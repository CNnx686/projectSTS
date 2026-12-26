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
    if (!condition) throw std::runtime_error("interop check failed");
}
static void ok(Result result) {
    if (result.code != Error::Ok) throw std::runtime_error(result.message);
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
            if (!notice.snapshot) continue;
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
