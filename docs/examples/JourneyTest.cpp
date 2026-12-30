#include "adapters/DefaultContentSource.h"
#include "adventure/RunState.h"
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <filesystem>
using namespace sts;
namespace fs = std::filesystem;

void require(bool ok, const char* step) {
    if (!ok)
        throw std::runtime_error(step);
}
void ok(Result result) {
    require(result.code == Error::Ok, result.message.c_str());
}

// 固定出牌策略便于重放。只通过公开接口做动作，不写入生命、牌堆或随机数。
void fight(GameData& game, RunState& run, bool passive) {
    auto input = run.battleInput().value();
    ok(game.beginBattle(input));
    std::cout << "battle " << input.nodeId << " seed " << input.seed << " hp " << input.hp << " cards "
              << input.deck.size() << " enemies";
    for (auto& enemy : game.battleView().enemies)
        std::cout << ' ' << enemy.enemyContentId << '/' << enemy.hp;
    std::cout << '\n';
    for (int i = 0; !game.outcome() && i < 260; ++i) {
        auto view = game.battleView();
        const auto victim =
            std::find_if(view.enemies.begin(), view.enemies.end(), [](const Unit& e) { return e.hp > 0; });
        require(victim != view.enemies.end(), "no target");
        const char* priorities[] = {"battle_spirit", "break_guard", "heavy_slash", "poison_blade",
                                    "double_hit",    "strike",      "iron_wall",   "defend"};
        bool played = false;
        if (!passive)
            for (auto key : priorities) {
                auto h = std::find_if(view.hand.begin(), view.hand.end(),
                                      [&](const HandCard& c) { return c.card == key; });
                if (h == view.hand.end())
                    continue;
                const auto card = game.card(key).value();
                if (card.cost > view.energy)
                    continue;
                std::optional<int> target;
                if (card.target == Target::Enemy)
                    target = victim->id;
                ok(game.playCard(view.battleId, view.revision, h->instance, target));
                std::cout << "  r" << view.revision << " t" << view.turn << ' ' << key << " energy "
                          << view.energy << " -> " << game.battleView().energy << '\n';
                played = true;
                break;
            }
        if (!played) {
            ok(game.endTurn(view.battleId, view.revision));
            std::cout << "  end " << view.turn << " hp " << game.battleView().player.hp << '\n';
        }
    }
    auto result = game.outcome().value();
    ok(run.finishBattle(result));
    require(run.finishBattle(result).code == Error::Stale, "duplicate result");
    std::cout << "result " << (result.won ? "win" : "loss") << " hp " << run.hp() << " duplicate=Stale\n";
}

// 只在调用者指定的全新目录中创建实验槽位，保留样本供课后查看。
int main(int argc, char** argv) try {
    require(argc == 2 && fs::create_directory(argv[1]), "pass a new directory");
    auto source = makeBattleGameData();
    RunState first(*source);
    ok(first.startRun("hayek", 7));
    require(first.enterNode(26).code == Error::Unreachable && first.currentNode() == 0, "jump");
    ok(first.enterNode(1));
    require(!first.checkpoint(), "open chest");
    const auto chest = first.chestOffer().value();
    ok(first.takeRelic(chest.id, chest.relic.value()));
    require(first.skipChest(chest.id).code == Error::Stale, "duplicate chest");
    std::cout << "jump=Unreachable chest 1 " << *chest.relic << " duplicate=Stale\n";
    ok(first.enterNode(6));
    fight(*source, first, false);
    require(!first.checkpoint(), "unclaimed reward");
    auto offer = first.currentOffer().value();
    require(first.chooseReward(offer.id, "missing").code == Error::NotOffered, "outside pool");
    std::cout << "offer";
    for (const auto& c : offer.cards)
        std::cout << ' ' << c;
    auto pick = offer.cards.at(0);
    ok(first.chooseReward(offer.id, pick));
    require(first.chooseReward(offer.id, pick).code == Error::Stale, "duplicate reward");
    std::cout << " pick " << pick << " outside=NotOffered duplicate=Stale\n";
    SaveManager file(fs::path(argv[1]) / "lab.json");
    auto saved = first.checkpoint().value();
    require(file.save(saved) == SaveStatus::Ok, "write");
    auto loaded = file.load();
    require(loaded.status == SaveStatus::Ok, "load");
    auto other = makeBattleGameData();
    RunState next(*other);
    require(next.restore(loaded.snapshot.value()) == SaveStatus::Ok, "restore");
    require(next.deck() == first.deck() && next.hp() == first.hp() && next.relics() == first.relics() &&
                next.visitedNodes() == first.visitedNodes() && next.appearances() == first.appearances(),
            "mismatch");
    auto forged = loaded.snapshot.value();
    forged.visitedNodes = {0, 6};
    require(next.restore(forged) == SaveStatus::Corrupt && next.currentNode() == 6 &&
                next.visitedNodes() == first.visitedNodes(),
            "broken path");
    std::cout << "restore 0-1-6 hp " << next.hp() << " cards " << next.deck().size() << " relics "
              << next.relics().size() << " forged=Corrupt\n";
    ok(next.enterNode(12));
    auto second = next.chestOffer().value();
    ok(next.takeRelic(second.id, second.relic.value()));
    std::cout << "chest 12 " << *second.relic << '\n';
    ok(next.enterNode(18));
    fight(*other, next, false);
    ok(next.skipReward(next.currentOffer().value().id));
    ok(next.enterNode(23));
    auto token = next.nodeActionId();
    int before = next.hp();
    ok(next.restHeal(token));
    require(next.hp() == std::min(80, before + 24) && next.removeCardAt(token, 0).code == Error::Stale,
            "rest");
    std::cout << "rest 23 hp " << before << " -> " << next.hp() << " duplicate=Stale\n";
    auto fork = next.checkpoint().value();
    for (bool passive : {false, true}) {
        auto data = makeBattleGameData();
        RunState branch(*data);
        require(branch.restore(fork) == SaveStatus::Ok, "branch restore");
        std::cout << (passive ? "passive" : "active") << '\n';
        ok(branch.enterNode(26));
        fight(*data, branch, passive);
        require(branch.phase() == (passive ? Phase::Lost : Phase::Won) && !branch.currentOffer() &&
                    !branch.checkpoint(),
                "ending");
    }
    std::cout << "PASS\n";
} catch (const std::exception& err) {
    std::cerr << "FAIL " << err.what() << '\n';
    return 1;
}
