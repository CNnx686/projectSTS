#include "adapters/DefaultContentSource.h"
#include "net/CoopSession.h"
#include "net/RoomDiscovery.h"
#include "net/TcpClient.h"
#include "net/SocketPlatform.h"
#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>

namespace {
using namespace sts;
using namespace sts::net;

void ok(const Result& result) {
    if (result.code != Error::Ok)
        std::cerr << result.message << std::endl;
    assert(result.code == Error::Ok);
}
struct Pair {
    std::uint64_t now = 100;
    CoopSession host, guest;
    int rejects = 0, restores = 0;
    explicit Pair(const GameData& data)
        : host(data, [this] { return now; }), guest(data, [this] { return now; }) {
        ok(host.host(0));
        ok(guest.join("127.0.0.1", host.room().port, true));
        until([&] { return guest.room().peerConnected; });
        assert(host.room().extended && guest.room().extended);
        ok(host.selectCharacter("hayek"));
        ok(guest.selectCharacter("hayek"));
        ok(host.ready(true));
        ok(guest.ready(true));
        until([&] { return guest.room().ready[0] && guest.room().ready[1]; });
    }
    template <class P> void until(P predicate) {
        for (int n = 0; n < 2500; ++n) {
            ++now;
            host.poll();
            for (const auto& m : guest.poll()) {
                if (m.kind == Notice::Rejected)
                    ++rejects;
                if (m.kind == Notice::Resumed)
                    ++restores;
                if (m.kind == Notice::Started && m.gap)
                    assert(m.events.empty());
            }
            if (predicate())
                return;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        std::cerr << "timeout " << static_cast<int>(host.room().phase) << " "
                  << static_cast<int>(guest.room().phase) << " stages "
                  << static_cast<int>(host.expedition().stage) << " "
                  << static_cast<int>(guest.expedition().stage) << " rev " << host.expedition().revision
                  << " " << guest.expedition().revision << std::endl;
        assert(false);
    }
    void sync() {
        until([&] {
            const auto& a = host.expedition();
            const auto& b = guest.expedition();
            if (a.revision != b.revision || a.id != b.id || a.stage != b.stage ||
                host.room().phase != guest.room().phase)
                return false;
            assert(a.trail == b.trail && a.trail.back() == a.node);
            for (int seat = 0; seat < 2; ++seat)
                assert(a.players[seat].stock == b.players[seat].stock);
            if (a.stage != Stop::Battle)
                return true;
            return guest.snapshot() && guest.snapshot()->battleId == host.snapshot()->battleId &&
                   guest.snapshot()->revision == host.snapshot()->revision;
        });
    }
    void choose(int slot, Choice action, int arg = -1) {
        const auto& e = host.expedition();
        const auto rev = e.revision;
        ok((slot ? guest : host).choose(e.id, rev, action, arg));
        until([&] { return e.revision != rev; });
        sync();
    }
    void reconnect(bool intruder) {
        const auto before = restores;
        const auto rev = host.expedition().revision;
        ok(guest.reconnect());
        until([&] { return host.room().reconnecting; });
        assert(!host.room().peerConnected);
        assert(host.choose(host.expedition().id, rev, Choice::Skip).code == Error::WrongPhase);
        if (intruder) {
            TcpClient outsider;
            assert(outsider.connect("127.0.0.1", host.room().port));
            bool sent = false;
            until([&] {
                std::vector<Message> input;
                const auto link = outsider.poll(input);
                if (link == Link::Connected && !sent) {
                    assert(outsider.send({Msg::Resume, {std::string(32, 'z')}}));
                    sent = true;
                }
                assert(input.empty() && host.room().reconnecting);
                return sent && (link == Link::Closed || link == Link::Error);
            });
        }
        now += 450;
        until([&] { return restores == before + 1 && host.room().peerConnected; });
        sync();
        assert(guest.expedition().revision == rev && !guest.room().reconnecting);
    }
};

void chapter(const GameData& data) {
    Pair p(data);
    const auto& h = p.host.expedition();
    const auto& g = p.guest.expedition();
    assert(p.guest.startExpedition(7).code == Error::WrongActor);
    ok(p.host.startExpedition(7));
    p.sync();
    assert(p.host.startBattle(4).code == Error::WrongPhase);
    const auto map = MapGenerator::generate(h.seed);
    assert(p.host.choose(h.id, h.revision, Choice::Travel, 26).code == Error::Unreachable);
    assert(p.host.choose(h.id, h.revision, Choice::Drink, 0).code == Error::NotOffered);
    ok(p.guest.choose(h.id, h.revision, Choice::Travel, 1));
    p.until([&] { return p.rejects == 1; });
    p.choose(1, Choice::Drink, 1);
    assert(g.players[1].maxHp == 85 && g.players[1].stock[1] == 0 && g.players[0].maxHp == 80);
    p.reconnect(true);
    assert(g.players[1].stock[1] == 0 && g.players[1].hp == 85);
    int chest = 0;
    for (int id : map[0].next)
        if (map[id].kind == NodeKind::Chest)
            chest = id;
    assert(chest != 0);
    p.choose(0, Choice::Travel, chest);
    assert(h.stage == Stop::Chest);
    assert(h.trail.size() == 2 && h.trail[1] == chest);
    assert(p.host.choose(h.id, h.revision, Choice::Drink, 1).code == Error::NotOffered);
    assert(h.players[0].stock[1] == 1);
    const auto before = h.revision;
    ok(p.guest.choose(h.id, before, Choice::Refill, 1));
    ok(p.host.choose(h.id, before, Choice::Pick, 0));
    p.until([&] { return p.rejects == 2; });
    assert(h.players[0].done && !h.players[1].done);
    assert(p.host.choose(h.id, before, Choice::Pick, 0).code == Error::Stale);
    assert(p.host.choose(h.id, h.revision, Choice::Pick, 0).code == Error::WrongPhase);
    p.choose(1, Choice::Refill, 1);
    assert(g.players[1].stock[1] == 1 && g.players[0].relics.size() == 2);
    std::cout << "PASS authority, stale offer, chest, potions, wrong ticket and route recovery" << std::endl;
    int fights = 0, steps = 0;
    while (h.stage == Stop::Route) {
        const int next = map[h.node].next.front();
        p.choose(0, Choice::Travel, next);
        if (h.stage == Stop::Battle) {
            ++fights;
            const auto& seats = p.guest.snapshot()->players;
            assert(seats[0].unit.hp == g.players[0].hp && seats[1].unit.hp == g.players[1].hp);
            assert(seats[0].relics == g.players[0].relics);
            assert(seats[1].unit.maxHp == 85);
            if (fights == 1) {
                const auto id = p.host.snapshot()->battleId;
                ok(p.host.endTurn(id, 1));
                p.sync();
                p.reconnect(false);
                assert(p.guest.snapshot()->revision == 2 && p.guest.snapshot()->battleId == id);
                assert(p.host.endTurn(id, 1).code == Error::Stale);
            }
            while (h.stage == Stop::Battle) {
                assert(++steps < 600);
                const auto b = *p.host.snapshot();
                auto& actor = b.activeSlot ? p.guest : p.host;
                const auto& me = b.players[b.activeSlot];
                const auto target =
                    std::find_if(b.enemies.begin(), b.enemies.end(), [](const Unit& u) { return u.hp > 0; });
                assert(target != b.enemies.end());
                bool played = false;
                for (const auto& hand : me.hand) {
                    auto c = data.card(hand.card);
                    if (!c || c->cost > me.energy || c->type != Type::Attack)
                        continue;
                    ok(actor.playCard(b.battleId, b.revision, hand.instance,
                                      c->target == Target::Enemy ? std::optional<int>(target->id)
                                                                 : std::nullopt));
                    played = true;
                    break;
                }
                if (!played)
                    ok(actor.endTurn(b.battleId, b.revision));
                p.until([&] { return p.host.snapshot()->revision != b.revision; });
                p.sync();
            }
            std::cout << "battle node " << next << " hp " << h.players[0].hp << " / " << h.players[1].hp
                      << std::endl;
        }
        if (h.stage == Stop::Won || h.stage == Stop::Lost)
            break;
        if (h.stage == Stop::Reward) {
            const auto hand = h.players[1].deck.size();
            assert(!g.players[1].offers.empty());
            p.choose(1, Choice::Pick, 0);
            assert(h.players[1].deck.size() == hand + 1);
            p.reconnect(false);
            assert(g.players[1].done && g.players[1].deck.size() == hand + 1);
            p.choose(0, Choice::Skip);
        } else if (h.stage == Stop::Camp) {
            p.choose(0, Choice::Remove, 0);
            p.choose(1, Choice::Heal);
        } else {
            assert(h.stage == Stop::Chest);
            p.choose(0, Choice::Skip);
            p.choose(1, Choice::Skip);
        }
        for (int i = 0; i < 2; ++i)
            if (h.players[i].stock[0] && h.players[i].hp < h.players[i].maxHp)
                p.choose(i, Choice::Drink, 0);
    }
    assert(fights >= 3 && h.stage == Stop::Won && h.node == 26 && g.stage == Stop::Won);
    p.choose(1, Choice::Skip);
    p.choose(0, Choice::Skip);
    assert(!g.active() && !h.active() && !p.host.room().ready[0] && !p.guest.room().ready[1]);
    std::cout << "PASS six floors, combat restore, rewards and return to lobby, actions " << steps
              << std::endl;
}
void teamLoss(const GameData& data) {
    Pair p(data);
    ok(p.host.startExpedition(9));
    p.sync();
    const auto map = MapGenerator::generate(9);
    for (int next : map.front().next) {
        if (map[next].kind != NodeKind::Fight)
            continue;
        p.choose(0, Choice::Travel, next);
        break;
    }
    int turns = 0;
    while (p.host.expedition().stage == Stop::Battle) {
        assert(++turns < 200);
        const auto b = *p.host.snapshot();
        ok((b.activeSlot ? p.guest : p.host).endTurn(b.battleId, b.revision));
        p.until([&] { return p.host.snapshot()->revision != b.revision; });
        p.sync();
    }
    assert(p.guest.expedition().stage == Stop::Lost);
    p.choose(0, Choice::Skip);
    p.reconnect(false);
    assert(p.guest.expedition().players[0].done);
    p.choose(1, Choice::Skip);
    assert(!p.host.expedition().active() && !p.guest.expedition().active());
    ok(p.guest.selectCharacter("lainly"));
    ok(p.guest.ready(true));
    ok(p.host.ready(true));
    p.until([&] { return p.guest.room().ready[1] && p.guest.room().ready[0]; });
    ok(p.host.startExpedition(11));
    p.sync();
    assert(p.guest.expedition().players[1].hp == 65 && p.guest.expedition().node == 0);
    p.guest.leave();
    p.until([&] { return p.host.room().phase == RoomPhase::Offline; });
    std::cout << "PASS loss, final restore, second chapter and voluntary leave" << std::endl;
}

void expiry(const GameData& data) {
    Pair p(data);
    ok(p.host.startBattle(1));
    p.until([&] { return p.guest.room().phase == RoomPhase::Battle; });
    p.reconnect(false);
    assert(p.guest.snapshot()->battleId == p.host.snapshot()->battleId);
    p.now += 5001;
    p.host.poll();
    assert(p.host.room().reconnecting);
    p.now += 30000;
    auto notices = p.host.poll();
    assert(p.host.room().phase == RoomPhase::Offline && notices.back().kind == Notice::Timeout);
    std::cout << "PASS single battle recovery and 30s expiry" << std::endl;
}
}
int main(int argc, char** argv) {
    if (argc > 1) {
        // Do not compete with a running game or advertise a fake game on its port.
        RoomDiscovery browser(0);
        browser.update(0, false, true);
        const auto port = browser.listeningPort();
        assert(port && port != 17854);
        RoomDiscovery sender(port);
        const auto fd = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        assert(fd != sts::net::detail::invalidSocket);
        sockaddr_in dest{};
        dest.sin_family = AF_INET;
        dest.sin_port = htons(port);
        dest.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        constexpr char fake[] = "projectSTS/1 open TCP 17853 extra";
        assert(::sendto(fd, fake, sizeof(fake) - 1, 0, reinterpret_cast<sockaddr*>(&dest), sizeof(dest)) > 0);
        sts::net::detail::closeSocket(fd);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        browser.update(.05f, false, true);
        assert(browser.rooms().empty());
        sender.update(0, true, false);
        for (int i = 0; i < 100 && browser.rooms().empty(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            browser.update(.01f, false, true);
        }
        assert(!browser.rooms().empty());
        if (argc > 2) {
            const auto rooms = browser.rooms();
            assert(sender.hostAddress() == argv[2]);
            assert(std::find(rooms.begin(), rooms.end(), sender.hostAddress()) != rooms.end());
            std::cout << "PASS selected LAN owns the received beacon" << std::endl;
        }
        sender.update(0, false, false);
        assert(sender.hostAddress().empty());
        browser.update(4, false, true);
        assert(browser.rooms().empty());
        std::cout << "PASS UDP advertisement and expiry" << std::endl;
        return 0;
    }
    auto data = makeBattleGameData();
    chapter(*data);
    teamLoss(*data);
    expiry(*data);
}
