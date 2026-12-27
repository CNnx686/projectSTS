// Standalone stage A checks. Compile separately from the existing C/D runner.
#include "adapters/DefaultContentSource.h"
#include "adapters/BattleGameData.h"
#include "adapters/CoopBattleHost.h"
#include "adventure/RunState.h"
#include "net/CoopSession.h"
#include "net/TcpServer.h"
#include "net/TcpClient.h"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <thread>

#ifdef NDEBUG
#error Enable assertions for the integration tests.
#endif

namespace {
using namespace sts;
using namespace sts::net;
using namespace std::chrono_literals;
using Notices = std::vector<CoopNotice>;
namespace fs = std::filesystem;

void ok(Result r) {
    assert(r.code == Error::Ok);
}

template <class Predicate> void until(Predicate done) {
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (!done()) {
        assert(std::chrono::steady_clock::now() < deadline);
        std::this_thread::sleep_for(1ms);
    }
}

void catalogAndSolo() {
    auto source = makeDefaultContentSource();
    auto data = makeBattleGameData();
    const auto heroes = data->characters();
    assert(heroes.size() == 2 && heroes[0].id == "hayek" && heroes[1].id == "lainly");
    std::set<std::string> all;
    for (const auto& hero : heroes) {
        bool warrior = hero.id == "hayek";
        const std::string guard = warrior ? "defend" : "lainly_defend";
        int block = warrior ? 5 : 4;
        assert(hero.deck.size() == (warrior ? 10u : 9u));
        assert(std::count(hero.deck.begin(), hero.deck.end(), guard) == 3);
        auto pools = data->rewardPools(hero.id);
        assert(pools.common.size() == (warrior ? 13u : 12u));
        assert(pools.exclusive.size() == (warrior ? 3u : 4u));
        assert(std::count(pools.common.begin(), pools.common.end(), "strike") == (warrior ? 1 : 0));
        assert(std::count(pools.common.begin(), pools.common.end(), guard) == 1);
        for (const auto& id : pools.exclusive)
            assert(data->card(id)->pool == hero.id);
        all.insert(pools.common.begin(), pools.common.end());
        all.insert(pools.exclusive.begin(), pools.exclusive.end());
        assert(data->card(guard)->text.find(std::to_string(block)) != std::string::npos);
        assert(source->coreCard(guard)->effects.at(0).value == block);
        BattleInput in;
        in.battleId = warrior ? 111 : 112;
        in.character = hero;
        in.hp = hero.maxHp;
        in.deck.assign(5, guard);
        in.relics = hero.relics;
        ok(data->beginBattle(in));
        auto view = data->battleView();
        ok(data->playCard(in.battleId, 1, view.hand.at(0).instance, 0));
        auto log = data->eventsAfter(in.battleId, 0);
        int casts = 1;
        for (const auto& e : log.events)
            if (e.kind == EventKind::ChainCast)
                ++casts;
        assert(data->battleView().player.block == block * casts);
        assert(data->eventsAfter(in.battleId, log.nextCursor).events.empty());
        ok(data->abandonBattle(in.battleId));
        assert(data->beginBattle(in).code == Error::Stale);
    }
    assert(all.size() == 21 && !source->coreCard("missing") && !data->card("missing"));
    for (const auto& id : all) {
        auto c = source->coreCard(id);
        assert(c && c->id == id && c->cost == data->card(id)->cost && Battle::canResolveCard(*c));
    }
    for (auto id : {"veteran_gloves", "star_poker", "iron_wall", "poison_coating", "embers"})
        assert(data->relicName(id) && !data->relicName(id)->empty());

    std::set<CoreEnemyKind> enemies;
    for (auto kind : {NodeKind::Fight, NodeKind::Elite, NodeKind::Boss}) {
        for (unsigned seed = 0; seed < 16; ++seed) {
            BattleInput in;
            in.kind = kind;
            in.nodeId = seed < 8 ? 1 : 11;
            in.seed = seed;
            auto encounter = source->encounter(in);
            assert(encounter && !encounter->empty());
            for (const auto& e : *encounter) {
                assert(!e.name.empty() && e.pattern.empty() && e.kind != CoreEnemyKind::Generic);
                enemies.insert(e.kind);
            }
        }
    }
    assert(enemies.size() == 4);

    // Exercise RunState's normal ID allocation, battle completion and reward path.
    RunState run(*data);
    ok(run.startRun("hayek", 42));
    for (int node : run.reachableNodes())
        if (run.map()[node].kind == NodeKind::Fight) {
            ok(run.enterNode(node));
            break;
        }
    assert(run.battleInput());
    ok(data->beginBattle(*run.battleInput()));
    for (int i = 0; i < 100 && !data->outcome(); ++i) {
        auto v = data->battleView();
        auto enemy = std::find_if(v.enemies.begin(), v.enemies.end(), [](const Unit& e) { return e.hp > 0; });
        auto card = std::find_if(v.hand.begin(), v.hand.end(), [&](const HandCard& h) {
            auto c = data->card(h.card);
            return c->cost <= v.energy && (c->type == Type::Attack || c->cost == 0);
        });
        if (card == v.hand.end())
            ok(data->endTurn(v.battleId, v.revision));
        else
            ok(data->playCard(v.battleId, v.revision, card->instance,
                              data->card(card->card)->target == Target::Self ? 0 : enemy->id));
    }
    assert(data->outcome() && data->outcome()->won);
    ok(run.finishBattle(*data->outcome()));
    assert(run.currentOffer() && run.currentOffer()->cards.size() == 3);
    ok(run.skipReward(run.currentOffer()->id));
    assert(run.checkpoint());
    assert(SaveManager("save_slot1.json").save(*run.checkpoint()) == SaveStatus::Ok);
    std::cout << "PASS source, 20+1 cards, solo combat, reward and save\n";
}

struct Pair {
    CoopSession host, guest;
    Notices local, remote;

    Pair(const GameData& data, const char* p0, const char* p1) : host(data), guest(data) { connect(p0, p1); }
    void connect(const char* p0, const char* p1) {
        ok(host.host(0));
        ok(guest.join("127.0.0.1", host.room().port));
        until([&] {
            pump();
            return guest.room().peerConnected;
        });
        ok(host.selectCharacter(p0));
        ok(guest.selectCharacter(p1));
        ready();
    }
    void ready() {
        ok(host.ready(true));
        ok(guest.ready(true));
        until([&] {
            pump();
            return guest.room().ready[0] && guest.room().ready[1];
        });
    }
    void pump() {
        auto add = [](Notices& dst, Notices batch) {
            for (auto& n : batch) {
                if (n.kind != Notice::Started && n.kind != Notice::Updated)
                    continue;
                assert(n.snapshot && n.snapshot->battleId == n.battleId &&
                       n.snapshot->revision == n.revision);
                dst.push_back(std::move(n));
            }
        };
        add(local, host.poll());
        add(remote, guest.poll());
    }
    const CoopNotice& sync(std::uint64_t revision) {
        until([&] {
            pump();
            return !remote.empty() && remote.back().revision == revision &&
                   remote.back().battleId == host.snapshot()->battleId;
        });
        auto& h = local.back();
        auto& g = remote.back();
        assert(h.gap == g.gap && h.revision == g.revision && h.battleId == g.battleId);
        assert(h.events.size() == g.events.size());
        for (std::size_t i = 0; i < h.events.size(); ++i) {
            const auto& a = h.events[i];
            const auto& b = g.events[i];
            assert(a.kind == b.kind && a.amount == b.amount && a.absorbed == b.absorbed &&
                   a.detail == b.detail && a.source == b.source && a.target == b.target);
        }
        return g;
    }
    const CoopNotice& end() {
        const auto& s = *host.snapshot();
        auto revision = s.revision;
        ok((s.activeSlot == 0 ? host : guest).endTurn(s.battleId, revision));
        return sync(revision + 1);
    }
};

void contentFromJson() {
    // main() owns an isolated working directory. Change only copies, without art.
    const auto root = fs::current_path() / "catalog";
    assert(fs::create_directory(root));
    for (const auto& entry : fs::directory_iterator(defaultContentDirectory()))
        if (entry.path().extension() == ".json")
            fs::copy_file(entry, root / entry.path().filename());
    const auto file = root / "enemies.json";
    std::ifstream input(file, std::ios::binary);
    std::string json{std::istreambuf_iterator<char>(input), {}};
    input.close();
    for (const std::string name : {"史莱姆", "岩甲兽", "骷髅法师"}) {
        const auto pos = json.find(name);
        assert(pos != std::string::npos);
        json.replace(pos, name.size(), "same");
    }
    std::ofstream(file, std::ios::binary) << json;
    const auto source = makeContentSource(root.u8string());
    BattleGameData data(source);
    const GameData& api = data;
    CoopBattleHost host(source);
    assert(api.enemyContentId(0, 1).empty() && host.enemyContentId(1, 2).empty());
    BattleInput in;
    in.character = data.characters().front();
    in.hp = in.character.maxHp;
    in.deck = in.character.deck;
    in.battleId = 42;
    in.kind = NodeKind::Elite;
    CoopBattleInput coop{42, 0, NodeKind::Elite, {"hayek", "lainly"}, 0};
    ok(data.beginBattle(in));
    ok(host.beginBattle(coop));
    const auto solo = api.battleView();
    const auto duo = host.snapshot();
    assert(solo.enemies.at(0).name == "same" && solo.enemies.at(1).name == "same");
    assert(duo.enemies.at(0).name == "same" && duo.enemies.at(1).name == "same");
    assert(api.enemyContentId(42, 1) == "rock_beast" && api.enemyContentId(42, 2) == "slime");
    assert(host.enemyContentId(42, 2) == "rock_beast" && host.enemyContentId(42, 3) == "slime");
    for (int id : {-1, 0, 99}) {
        assert(api.enemyContentId(42, id).empty());
        assert(host.enemyContentId(42, id).empty());
    }
    assert(host.enemyContentId(42, 1).empty() && api.enemyContentId(0, 1).empty());
    ok(data.abandonBattle(42));
    ok(host.abandonBattle(42));
    assert(api.enemyContentId(42, 1).empty() && host.enemyContentId(42, 2).empty());
    in.battleId = coop.battleId = 43;
    in.kind = coop.kind = NodeKind::Boss;
    ok(data.beginBattle(in));
    ok(host.beginBattle(coop));
    assert(api.enemyContentId(43, 1) == "gatekeeper" && host.enemyContentId(43, 2) == "gatekeeper");
    assert(api.enemyContentId(42, 1).empty() && host.enemyContentId(42, 2).empty());
    assert(solo.enemyContentId(42, 1) == "rock_beast" && duo.enemyContentId(42, 3) == "slime");
    assert(solo.enemyContentId(43, 1).empty() && duo.enemyContentId(43, 3).empty());
    Pair pair(data, "hayek", "lainly");
    ok(pair.host.startBattle(1));
    const auto notice = pair.sync(1);
    assert(notice.snapshot->enemy.name == "same");
    assert(notice.snapshot->enemyContentId(notice.battleId, 2) == "skeleton_mage");
    std::cout << "PASS ID1 renamed same-name JSON, solo, host, guest, abandoned and replaced battles\n";

    // Ranged catalog enemies enter the adapter with maxHp=0. Only the resolved
    // and scaled values tell whether this roll is representable on the wire.
    for (int low : {555554, 555556}) {
        auto ranged = json;
        for (const auto& change :
             {std::make_pair("\"maxHp\": 17", low), std::make_pair("\"maxHpMax\": 18", low + 1)}) {
            const std::string key = change.first;
            const auto pos = ranged.find(key);
            assert(pos != std::string::npos);
            ranged.replace(pos + key.size() - 2, 2, std::to_string(change.second));
        }
        std::ofstream(file, std::ios::binary) << ranged;
        BattleGameData rules(makeContentSource(root.u8string()));
        Pair edge(rules, "hayek", "lainly");
        auto result = edge.host.startBattle(0);
        if (low == 555554) {
            ok(result);
            const auto& initial = *edge.sync(1).snapshot;
            assert(initial.enemies.size() == 2);
            for (const auto& u : initial.enemies)
                assert(u.maxHp == 999998 || u.maxHp == 999999);
        } else {
            assert(result.code == Error::BadResult);
            until([&] {
                edge.pump();
                return edge.guest.room().phase == RoomPhase::Offline;
            });
            assert(edge.host.room().phase == RoomPhase::Offline);
            assert(!edge.guest.snapshot() && !edge.host.snapshot());
            assert(edge.local.empty() && edge.remote.empty());
            edge.connect("hayek", "lainly");
            ok(edge.host.startBattle(1));
            const auto& first = edge.sync(1);
            assert(!first.gap && !first.events.empty() && first.snapshot->enemy.name == "same");
        }
    }
    fs::remove_all(root);
    std::cout
        << "PASS wire bounds: rolled HP 999998..999999 accepted, 1000001..1000003 refused, restart rev1\n";
}

class CustomSource final : public BattleContentSource {
    const std::shared_ptr<const BattleContentSource> base = makeDefaultContentSource();

public:
    std::vector<Character> characters() const override { return base->characters(); }
    std::optional<sts::Card> card(const CardId& id) const override { return base->card(id); }
    Pools rewardPools(const std::string& id) const override { return base->rewardPools(id); }
    std::optional<::Card> coreCard(const CardId& id) const override { return base->coreCard(id); }
    const BattleCatalog* battleCatalog() const override { return base->battleCatalog(); }
    std::optional<std::vector<CoreEncounterEnemy>> encounter(const BattleInput&) const override {
        std::vector<CoreEncounterEnemy> out(4, {"slime", 20, {CoreEnemyIntent{}}});
        out[0].enemyContentId = "addon_b";
        out[2].enemyContentId = std::string(256, 'a');
        out[3].enemyContentId = std::string(257, 'b');
        return out;
    }
};

void contentOnWire() {
    BattleGameData data(std::make_shared<CustomSource>());
    Pair pair(data, "hayek", "lainly");
    assert(pair.guest.enemyContentId(1, 2).empty());
    ok(pair.host.startBattle(0));
    const auto first = pair.sync(1);
    const auto id = first.battleId;
    assert(pair.host.enemyContentId(id, 5).size() == 257);
    assert(first.snapshot->enemy.enemyContentId == "addon_b");
    assert(pair.guest.enemyContentId(id, 3).empty());
    assert(pair.guest.enemyContentId(id, 4) == std::string(256, 'a'));
    assert(pair.guest.enemyContentId(id, 5).empty());
    assert(pair.guest.enemyContentId(id, 1).empty() && pair.guest.enemyContentId(id, 6).empty());
    assert(first.snapshot->enemyContentId(id + 1, 2).empty());
    assert(pair.end().snapshot->enemyContentId(id, 2) == "addon_b");
    pair.host.leave();
    pair.guest.leave();
    assert(pair.guest.enemyContentId(id, 2).empty() && pair.host.enemyContentId(id, 2).empty());
    assert(first.snapshot->enemyContentId(id, 2) == "addon_b");
    Pair fixed(data, "hayek", "lainly");
    ok(fixed.host.startBattle(0, CoopEncounter{}));
    const auto n = fixed.sync(1);
    assert(n.snapshot->enemyContentId(n.battleId, 2).empty());
    assert(fixed.host.enemyContentId(n.battleId, 2).empty());
    std::cout << "PASS ID2 custom IDs, 4 enemies, mixed missing keys, byte limits, fixed encounter\n";
}

void publicationLimits() {
    auto data = makeBattleGameData();
    for (int extra : {0, 1}) {
        Pair pair(*data, "hayek", "lainly");
        CoopEncounter fixed;
        fixed.pattern = {{IntentKind::Burrow, 0, 1, 500000, 0, {}},
                         {IntentKind::Burrow, 0, 1, 500000 + extra, 0, {}}};
        ok(pair.host.startBattle(0, fixed));
        const auto id = pair.sync(1).battleId;
        for (int i = 0; i < 3; ++i)
            pair.end();
        assert(pair.guest.snapshot()->enemy.persistentBlock == 500000);
        if (!extra) {
            const auto& fifth = pair.end();
            assert(fifth.revision == 5 && fifth.snapshot->enemy.persistentBlock == 1000000);
            assert(pair.host.snapshot()->enemy.persistentBlock == 1000000);
            continue;
        }
        ok(pair.guest.endTurn(id, 4));
        until([&] {
            pair.pump();
            return pair.host.room().phase == RoomPhase::Offline &&
                   pair.guest.room().phase == RoomPhase::Offline;
        });
        for (auto* peer : {&pair.host, &pair.guest}) {
            assert(peer->snapshot()->battleId == id && peer->snapshot()->revision == 4);
            assert(peer->snapshot()->enemy.persistentBlock == 500000);
            assert(peer->endTurn(id, 4).code != Error::Ok);
        }
        assert(pair.local.size() == 4 && pair.remote.size() == 4);
        // Reuse these exact session objects. A stale active battle or event
        // cursor would prevent a fresh complete start after the failed action.
        pair.connect("hayek", "lainly");
        ok(pair.host.startBattle(0, fixed));
        const auto& restart = pair.sync(1);
        assert(restart.battleId != id && !restart.gap && !restart.events.empty());
        assert(restart.events.size() == pair.remote.front().events.size());
        assert(pair.end().revision == 2);
    }
    std::cout << "PASS wire bounds: shield 1000000 commits, 1000001 retains both rev4, restart rev1+2\n";
}

void ruleAndDisconnect() {
    auto data = makeBattleGameData();
    Pair pair(*data, "hayek", "lainly");
    assert(pair.guest.startBattle(0).code == Error::WrongActor);
    ok(pair.host.startBattle(0));
    auto first = pair.sync(1).snapshot;
    assert(first->enemies.size() == 2 && first->enemy.intent->hits == 2);
    assert(pair.host.playCard(first->battleId, 1, 0, {}).code == Error::BadCard);
    assert(pair.host.snapshot()->revision == 1);
    for (int i = 0; i < 8; ++i)
        pair.end();
    auto& last = pair.remote.back();
    assert(first->round == 1 && first->revision == 1);
    assert(last.snapshot->enemy.intent->status == "corrosion" && last.snapshot->enemy.intent->stacks == 6);
    pair.guest.leave();
    until([&] {
        pair.host.poll();
        return pair.host.room().phase == RoomPhase::Offline;
    });
    assert(pair.host.snapshot()->revision == last.revision && !pair.host.snapshot()->won);
    std::cout << "PASS rule enemies, rejected input, immutable snapshots, corrosion and disconnect\n";
}

// Substitute only starting decks. All card definitions, actions and TCP are real.
class FixedDeck final : public GameData {
    std::shared_ptr<GameData> base = makeBattleGameData();

public:
    std::vector<Character> characters() const override {
        auto heroes = base->characters();
        heroes[0].deck.assign(5, "defend");
        heroes[1].deck.assign(5, "iron_wall");
        return heroes;
    }
    std::optional<sts::Card> card(const CardId& id) const override { return base->card(id); }
    Pools rewardPools(const std::string& id) const override { return base->rewardPools(id); }
    Result beginBattle(const BattleInput& in) override { return base->beginBattle(in); }
    BattleView battleView() const override { return base->battleView(); }
    Result playCard(std::uint64_t b, std::uint64_t r, std::uint64_t c, std::optional<int> t) override {
        return base->playCard(b, r, c, t);
    }
    Result endTurn(std::uint64_t b, std::uint64_t r) override { return base->endTurn(b, r); }
    std::optional<BattleResult> outcome() const override { return base->outcome(); }
};

void absorptionAndGap() {
    FixedDeck data;
    {
        Pair pair(data, "hayek", "hayek");
        CoopEncounter enc;
        enc.pattern = {{IntentKind::Attack, 8, 1, 0, 0, {}}};
        ok(pair.host.startBattle(0, enc));
        auto first = pair.sync(1).snapshot;
        ok(pair.host.playCard(first->battleId, 1, first->players[0].hand.at(0).instance, 0));
        assert(pair.sync(2).snapshot->players[0].unit.block == 5);
        pair.end();
        const auto& batch = pair.end();
        int losses = 0, hits = 0;
        for (const auto& e : batch.events)
            if (e.target == 0) {
                if (e.kind == "block_loss") {
                    assert(e.amount == 5);
                    ++losses;
                }
                if (e.kind == "damage") {
                    assert(e.amount == 3 && e.absorbed == 5);
                    ++hits;
                }
            }
        assert(losses == 1 && hits == 1 && batch.snapshot->players[0].unit.hp == 77);
    }
    // Four 16-hit attacks against two shielded players exceed the 200-entry
    // window in one action. Chain RNG differs across standard libraries.
    CoopEncounter enc;
    enc.enemies.assign(4, CoopEnemy{20, "swarm", {{IntentKind::Attack, 1, 16, 0, 0, {}}}});
    for (unsigned seed = 0; seed < 64; ++seed) {
        Pair pair(data, "lainly", "lainly");
        ok(pair.host.startBattle(seed, enc));
        auto id = pair.sync(1).battleId;
        for (int slot = 0; slot < 2; ++slot) {
            auto& owner = slot == 0 ? pair.host : pair.guest;
            while (owner.snapshot()->players[slot].energy >= 2) {
                auto rev = owner.snapshot()->revision;
                auto card = owner.snapshot()->players[slot].hand.at(0).instance;
                ok(owner.playCard(id, rev, card, slot));
                pair.sync(rev + 1);
            }
            pair.end();
        }
        const auto& batch = pair.remote.back();
        if (!batch.gap)
            continue;
        assert(batch.events.size() == 200 && batch.snapshot->round == 2);
        const auto& next = pair.end();
        assert(!next.gap && !next.events.empty() && next.events.size() < 200);
        std::cout << "PASS block_loss + absorbed, real 200-event gap and recovery, seed " << seed << '\n';
        return;
    }
    assert(false && "no overflow seed");
}

void reviveAndRollback() {
    auto data = makeBattleGameData();
    Pair pair(*data, "hayek", "lainly");
    CoopEncounter enc;
    enc.baseHp = 1;
    enc.pattern = {{IntentKind::Attack, 70, 1, 0, 0, {}}, {IntentKind::Stunned, 0, 0, 0, 0, {}}};
    ok(pair.host.startBattle(15, enc));
    const auto id = pair.sync(1).battleId;
    pair.end();
    assert(pair.end().snapshot->players[1].isDead);
    auto s = *pair.host.snapshot();
    while (s.round < 4) {
        auto& hand = s.players[0].hand;
        auto it = std::find_if(hand.begin(), hand.end(),
                               [&](const HandCard& h) { return data->card(h.card)->type == Type::Attack; });
        if (it != hand.end()) {
            ok(pair.host.playCard(id, s.revision, it->instance, 2));
            break;
        }
        s = *pair.end().snapshot;
    }
    const auto& last = pair.sync(s.revision + 1);
    assert(last.snapshot->won == true && last.snapshot->players[1].unit.hp == 32);
    assert(std::count_if(last.events.begin(), last.events.end(), [](const CoopEvent& e) {
               return e.kind == "revive" && e.target == 1 && e.amount == 32;
           }) == 1);
    until([&] {
        pair.pump();
        return pair.guest.room().phase == RoomPhase::Lobby;
    });
    pair.ready();
    // Leave one frame free. StartBattle fits, its EventList must fail. No pump in between.
    for (int i = 0; i < 2047; ++i)
        ok(pair.host.ready(true));
    assert(pair.host.startBattle(77).code == Error::BadResult);
    assert(pair.host.room().phase == RoomPhase::Offline && pair.host.snapshot()->battleId == id);
    until([&] {
        pair.pump();
        return pair.guest.room().phase == RoomPhase::Offline;
    });
    assert(pair.guest.snapshot()->battleId == id && pair.remote.back().battleId == id);
    std::cout << "PASS revive, queue refusal retains published state and closes before partial delivery\n";
}

void deliveryBoundary() {
    auto data = makeBattleGameData();
    CoopSession host(*data);
    TcpClient client;
    std::vector<Message> received;
    ok(host.host(0));
    assert(client.connect("127.0.0.1", host.room().port));
    until([&] {
        host.poll();
        return client.poll(received) == Link::Connected;
    });
    assert(client.send({Msg::Hello, {"guest"}}));
    assert(client.send({Msg::SelectCharacter, {"lainly"}}));
    assert(client.send({Msg::Ready, {"1"}}));
    until([&] {
        client.poll(received);
        host.poll();
        return host.room().ready[1];
    });
    ok(host.selectCharacter("hayek"));
    ok(host.ready(true));
    ok(host.startBattle(0));
    const auto id = host.snapshot()->battleId;
    auto readPair = [&](Msg type, int rev) {
        until([&] {
            host.poll();
            client.poll(received);
            return !received.empty() && received.back().type == Msg::EventList;
        });
        const auto& state = received.at(received.size() - 2);
        const auto& fields = received.back().fields;
        assert(state.type == type && state.fields.at(0) == std::to_string(id));
        assert(state.fields.at(1) == std::to_string(rev));
        assert(fields.at(0) == state.fields[0] && fields.at(1) == state.fields[1]);
        assert(fields.size() == 3u + 6u * std::stoul(fields.at(2))); // no gap suffix
        received.clear();
    };
    readPair(Msg::StartBattle, 1);
    auto hand = host.snapshot()->players[0].hand;
    const auto& c = hand.front();
    ok(host.playCard(id, 1, c.instance, data->card(c.card)->target == Target::Self ? 0 : 2));
    readPair(Msg::Snapshot, 2);
    ok(host.endTurn(id, 2));
    client.close(); // after local commit and before the pump
    until([&] {
        host.poll();
        return host.room().phase == RoomPhase::Offline;
    });
    assert(host.snapshot()->battleId == id && host.snapshot()->revision == 3 && !host.snapshot()->won);
    std::cout << "PASS ordinary wire pairs without suffix, disconnect after queue commit\n";
}

Message snapshotFrame(int revision) {
    const char* hp = revision == 2 ? "77" : "76";
    return {revision == 1 ? Msg::StartBattle : Msg::Snapshot, {"99",    std::to_string(revision),
                                                               "1",     "1",
                                                               "0",     "-1",
                                                               "hayek", "0",
                                                               "P1",    "80",
                                                               hp,      "0",
                                                               "0",     "0",
                                                               "3",     "0",
                                                               "0",     "0",
                                                               "0",     "0",
                                                               "hayek", "1",
                                                               "P2",    "80",
                                                               "80",    "0",
                                                               "0",     "0",
                                                               "3",     "0",
                                                               "0",     "0",
                                                               "0",     "0",
                                                               "2",     "slime",
                                                               "31",    "31",
                                                               "0",     "0",
                                                               "0",     "0",
                                                               "3",     "2",
                                                               "0",     "0",
                                                               ""}};
}

void emptyGap(bool withKey = false) {
    auto data = makeBattleGameData();
    TcpServer server;
    CoopSession guest(*data);
    assert(server.listen(0));
    ok(guest.join("127.0.0.1", server.port()));
    std::vector<Message> incoming;
    until([&] {
        guest.poll();
        server.poll(incoming);
        return !incoming.empty();
    });
    assert(incoming.front().type == Msg::Hello);
    assert(server.send({Msg::Room, {"hayek", "hayek", "1", "1"}}));
    assert(server.send(snapshotFrame(1)));
    assert(server.send({Msg::EventList, {"99", "1", "0"}}));
    until([&] {
        server.poll(incoming);
        for (auto& n : guest.poll())
            if (n.kind == Notice::Started) {
                assert(!n.gap && n.snapshot->revision == 1);
                return true;
            }
        return false;
    });
    auto keyed = snapshotFrame(2);
    if (withKey)
        keyed.fields.insert(keyed.fields.end(), {"enemyContentId/1", "addon"});
    assert(server.send(keyed));
    server.poll(incoming);
    std::this_thread::sleep_for(80ms);
    assert(guest.poll().empty() && guest.snapshot()->revision == 1);
    assert(guest.enemyContentId(99, 2).empty());
    assert(server.send({Msg::EventList, {"99", "2", "0", "1"}}));
    assert(server.send(snapshotFrame(3)));
    assert(server.send({Msg::EventList, {"99", "3", "1", "damage", "2", "0", "1", "0", "hit"}}));
    server.poll(incoming);
    std::this_thread::sleep_for(250ms);
    const auto batches = guest.poll();
    assert(batches.size() == 2);
    assert(batches[0].gap && batches[0].events.empty() && batches[0].snapshot->revision == 2);
    assert(batches[0].snapshot->players[0].unit.hp == 77);
    assert(!batches[1].gap && batches[1].events.size() == 1 && batches[1].snapshot->revision == 3);
    assert(batches[1].snapshot->players[0].unit.hp == 76);
    assert(batches[0].snapshot->enemyContentId(99, 2) == (withKey ? "addon" : ""));
    assert(batches[1].snapshot->enemyContentId(99, 2).empty());
    assert(guest.enemyContentId(99, 2).empty());
    assert(server.send(snapshotFrame(4)));
    assert(server.send({Msg::EventList, {"99", "5", "0", "1"}}));
    until([&] {
        server.poll(incoming);
        guest.poll();
        return guest.room().phase == RoomPhase::Offline;
    });
    assert(guest.snapshot()->revision == 3);
    if (withKey)
        std::cout << "PASS ID3 pending key hidden, paired gap, later legacy snapshot has no key\n";
    else
        std::cout
            << "PASS legacy EventList, staged snapshot, empty gap + increment in one poll, revision mismatch\n";
}

std::string slot() {
    std::ifstream input("save_slot1.json", std::ios::binary);
    return {std::istreambuf_iterator<char>(input), {}};
}
} // namespace

int main() {
    std::cout << std::unitbuf;
    const auto previous = fs::current_path();
    const auto tmp = fs::temp_directory_path() /
                     ("sts20-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(fs::create_directory(tmp));
    fs::current_path(tmp);
    catalogAndSolo();
    auto saved = slot();
    assert(!saved.empty());
    ruleAndDisconnect();
    assert(slot() == saved);
    absorptionAndGap();
    reviveAndRollback();
    deliveryBoundary();
    emptyGap();
    contentFromJson();
    contentOnWire();
    emptyGap(true);
    publicationLimits();
    assert(slot() == saved);
    fs::current_path(previous);
    fs::remove(tmp / "save_slot1.json");
    fs::remove(tmp);
    std::cout << "PASS isolated single-player save unchanged\n";
}
