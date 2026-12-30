// 从源码根目录运行。只用内存里的战斗，不接触个人存档。
#include "adapters/DefaultContentSource.h"
#include "adventure/MapGenerator.h"
#include <iostream>
#include <stdexcept>
using namespace sts;
void check(bool ok, const char* msg) {
    if (!ok)
        throw std::runtime_error(msg);
}
void show(const char* step, const BattleView& v, unsigned rev, int energy, int hp, int shield, unsigned hand,
          int discard, IntentKind intent = IntentKind::Attack) {
    const auto& e = v.enemies.at(0);
    std::cout << step << ' ' << v.revision << ' ' << v.energy << ' ' << e.hp << ' ' << e.persistentBlock
              << ' ' << v.hand.size() << ' ' << v.discardCount << ' ' << v.lastEventSeq << '\n';
    check(v.revision == rev && v.energy == energy && v.player.hp == 80 && e.hp == hp &&
              e.persistentBlock == shield && e.intent && e.intent->kind == intent && v.hand.size() == hand &&
              v.discardCount == discard,
          step);
}
void compareOrder(const BattleInput& in) {
    auto data = makeBattleGameData();
    check(data->beginBattle(in).code == Error::Ok, "compare begin");
    for (const char* key : {"strike", "heavy_slash"}) {
        const auto v = data->battleView();
        for (const auto& h : v.hand)
            if (h.card == key) {
                check(data->playCard(v.battleId, v.revision, h.instance, v.enemies.at(0).id).code ==
                          Error::Ok,
                      key);
                break;
            }
    }
    const auto v = data->battleView();
    show("reverse", v, 3, 0, 16, 0, 3, 2);
    const int announced = v.enemies.at(0).intent->damage;
    check(data->endTurn(v.battleId, v.revision).code == Error::Ok, "reverse end");
    const auto after = data->battleView();
    check(announced >= 9 && announced <= 13 && after.player.hp == 80 - announced, "lost hp");
    std::cout << "announced=" << announced << " player_hp=" << after.player.hp << '\n';
}
int main() try {
    // 分别调用地图和战斗入口，两个种子彼此独立。
    const auto map = MapGenerator::generate(7);
    for (const auto& n : map) {
        std::cout << n.id << " " << "SFECRB"[static_cast<int>(n.kind)] << " ->";
        for (int id : n.next)
            std::cout << ' ' << id;
        std::cout << '\n';
    }
    auto data = makeBattleGameData();
    BattleInput in;
    in.battleId = 1;
    in.nodeId = 11;
    in.kind = NodeKind::Fight;
    in.seed = 7;
    for (const auto& c : data->characters())
        if (c.id == "hayek")
            in.character = c;
    in.hp = in.character.maxHp;
    in.relics = in.character.relics;
    // 只改变测试手牌构成，五张牌的费用和效果均来自正式内容。
    in.deck = {"heavy_slash", "strike", "double_hit", "defend", "defend"};
    check(data->beginBattle(in).code == Error::Ok, "begin");
    const auto first = data->battleView();
    const int target = first.enemies.at(0).id;
    check(first.enemyContentId(in.battleId, target) == "rock_beast", "enemy");
    std::cout << "action revision energy hp persistent hand discard event_cursor\n";
    auto play = [&](const BattleView& v, const char* key, int id) {
        for (const auto& h : v.hand)
            if (h.card == key)
                return data->playCard(v.battleId, v.revision, h.instance, id).code;
        throw std::runtime_error("missing card");
    };
    show("begin", first, 1, 3, 40, 0, 5, 0);
    check(play(first, "heavy_slash", 99) == Error::BadTarget, "bad target");
    show("invalid", data->battleView(), 1, 3, 40, 0, 5, 0);
    check(play(first, "heavy_slash", target) == Error::Ok, "heavy");
    const auto second = data->battleView();
    show("heavy", second, 2, 1, 16, 0, 4, 1);
    check(play(first, "heavy_slash", target) == Error::Stale, "stale");
    check(data->battleView().lastEventSeq == second.lastEventSeq, "event duplicated");
    show("replay", data->battleView(), 2, 1, 16, 0, 4, 1);
    check(play(second, "strike", target) == Error::Ok, "strike");
    const auto third = data->battleView();
    show("strike", third, 3, 0, 10, 0, 3, 2, IntentKind::Burrow);
    check(play(third, "double_hit", target) == Error::LowEnergy, "energy");
    show("low", data->battleView(), 3, 0, 10, 0, 3, 2, IntentKind::Burrow);
    check(data->endTurn(third.battleId, third.revision).code == Error::Ok, "end");
    const auto fourth = data->battleView();
    show("burrow", fourth, 4, 3, 10, 8, 5, 0);
    check(play(fourth, "double_hit", target) == Error::Ok, "double");
    show("double", data->battleView(), 5, 2, 10, 0, 4, 1);
    compareOrder(in);
    std::cout << "PASS\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "FAILED: " << e.what() << '\n';
    return 1;
}
