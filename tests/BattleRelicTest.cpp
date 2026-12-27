#include "Battle.h"
#include <algorithm>
#include <cassert>
#include <iostream>

Card makeCard(const std::string& id, CardType type, TargetType target, EffectKind kind, int value,
              int hits = 1, int cost = 0) {
    Card c;
    c.id = id;
    c.name = id;
    c.type = type;
    c.target = target;
    c.cost = cost;
    CardEffect e;
    e.kind = kind;
    e.value = value;
    e.times = hits;
    c.effects.push_back(e);
    return c;
}
CardInstanceId findCard(const Battle& b, int p, const std::string& id) {
    for (const auto& h : b.getPlayer(p).deck.getHand())
        if (h.card.id == id)
            return h.instance;
    assert(false && "Missing card");
    return 0;
}
void play(Battle& b, int p, const std::string& id, int t = -1) {
    assert(b.playCardByInstance(p, findCard(b, p, id), t) == PlayCardResult::Success);
}
void next(Battle& b, int p = 0) {
    assert(b.endTurn(p) == PlayCardResult::Success);
    assert(b.resolveEnemyTurn());
}

struct RelicFixture final : BattleCatalog {
    RelicDefinition iron, ordinary;
    const RelicDefinition* findRelic(const std::string& id) const override {
        if (id == ordinary.id)
            return &ordinary;
        if (id == iron.id || std::find(iron.aliases.begin(), iron.aliases.end(), id) != iron.aliases.end())
            return &iron;
        return nullptr;
    }
    bool loadEnemy(CoreEnemyKind, EnemySlot&) const override { return false; }
};

int main() {
    const auto strike = makeCard("strike", CardType::Attack, TargetType::Enemy, EffectKind::Damage, 6);
    const auto multi = makeCard("multi", CardType::Attack, TargetType::Enemy, EffectKind::Damage, 4, 2);
    const auto guard = makeCard("guard", CardType::Skill, TargetType::Self, EffectKind::Block, 5);
    {
        Battle b;
        assert(b.addPlayer(80, {strike, multi, guard}));
        assert(b.addRelic(0, "veteran_gloves"));
        assert(b.addEnemy(std::make_unique<Combatant>(100)));
        assert(b.startBattle());
        play(b, 0, "guard");
        assert(b.playCardByInstance(0, findCard(b, 0, "multi"), 99) == PlayCardResult::InvalidTarget);
        assert(b.getEnemy(0).getHp() == 100);
        play(b, 0, "multi", 0);
        assert(b.getEnemy(0).getHp() == 84);
        play(b, 0, "strike", 0);
        assert(b.getEnemy(0).getHp() == 78);
        next(b);
        play(b, 0, "strike", 0);
        assert(b.getEnemy(0).getHp() == 72);
        std::cout << "Gloves multi-hit, skill and failed action PASS\n";
    }
    {
        Battle b;
        auto strength = makeCard("str", CardType::Skill, TargetType::Self, EffectKind::ApplyStatus, 2);
        auto vuln = makeCard("vuln", CardType::Skill, TargetType::Enemy, EffectKind::ApplyStatus, 2);
        vuln.effects[0].status = StatusType::Vulnerable;
        auto heavy = makeCard("heavy", CardType::Attack, TargetType::Enemy, EffectKind::Damage, 12);
        assert(b.addPlayer(80, {strength, vuln, heavy}));
        assert(b.addRelic(0, "veteran_gloves"));
        assert(b.addEnemy(std::make_unique<Combatant>(100)));
        assert(b.startBattle());
        play(b, 0, "str");
        play(b, 0, "vuln", 0);
        play(b, 0, "heavy", 0);
        assert(b.getEnemy(0).getHp() == 58);
        std::cout << "Gloves formula PASS\n";
    }
    {
        auto poison = makeCard("poison", CardType::Skill, TargetType::Enemy, EffectKind::Poison, 3);
        auto area = makeCard("area", CardType::Skill, TargetType::AllEnemies, EffectKind::Poison, 2);
        area.effects.push_back(area.effects[0]);
        Battle b;
        assert(b.addPlayer(80, {poison, poison, area}));
        assert(b.addRelic(0, "relic_poison"));
        assert(b.addEnemy(std::make_unique<Combatant>(40)));
        assert(b.addEnemy(std::make_unique<Combatant>(40)));
        assert(b.startBattle());
        play(b, 0, "poison", 0);
        play(b, 0, "poison", 0);
        assert(b.getEnemy(0).getStatus(StatusType::Poison) == 8);
        assert(b.getEnemy(1).getStatus(StatusType::Poison) == 0);
        play(b, 0, "area");
        assert(b.getEnemy(0).getStatus(StatusType::Poison) == 13);
        assert(b.getEnemy(1).getStatus(StatusType::Poison) == 5);
        std::cout << "Venom once per card per target PASS\n";
    }
    {
        Battle b;
        assert(b.addPlayer(80, {}));
        assert(b.addRelic(0, "relic_ember"));
        auto a = std::make_unique<Combatant>(10);
        a->addPersistentBlock(1);
        assert(b.addEnemy(std::move(a)));
        assert(b.addEnemy(std::make_unique<Combatant>(2)));
        assert(b.startBattle());
        assert(b.endTurn(0) == PlayCardResult::Success);
        assert(b.getEnemy(0).getHp() == 9);
        assert(!b.getEnemy(1).isAlive());
        assert(b.resolveEnemyTurn());
        for (int i = 0; i < 4; ++i)
            next(b);
        assert(b.endTurn(0) == PlayCardResult::Success);
        assert(b.getPhase() == BattlePhase::Victory);
        std::cout << "Ember shield, area and victory PASS\n";
    }
    {
        Battle a(42), b(42);
        bool seen[3] = {false, false, false};
        for (auto* p : {&a, &b}) {
            assert(p->addPlayer(80, {}));
            assert(p->addRelic(0, "star_poker"));
            assert(p->addEnemy(std::make_unique<Combatant>(100)));
            assert(p->startBattle());
        }
        for (int i = 0; i < 30; ++i) {
            int e = a.getPlayer(0).getEnergy();
            assert(e >= 3 && e <= 5);
            assert(e == b.getPlayer(0).getEnergy());
            seen[e - 3] = true;
            next(a);
            next(b);
        }
        assert(seen[0] && seen[1] && seen[2]);
        std::cout << "Star poker range and seed PASS\n";
    }
    {
        Battle b;
        BattlePlayer p(80, {}, 42);
        IronWallRelic iron;
        iron.onBattleStart(b, p);
        assert(p.unit.getBlock() == 6);
        assert(b.addPlayer(80, {}));
        assert(b.addRelic(0, "relic_iron_wall"));
        assert(b.addEnemy(std::make_unique<Combatant>(40)));
        assert(b.startBattle());
        // R-1: keep the six opening block through the first personal turn;
        // it is cleared at the start of the owner's second personal turn.
        assert(b.getPlayer(0).unit.getBlock() == 6);
        next(b);
        assert(b.getPlayer(0).unit.getBlock() == 0);
        assert(!b.addRelic(0, "star_poker"));
        std::cout << "Iron wall first-owner-turn lifecycle PASS\n";
    }
    {
        // Exercise the production JSON-backed DataRelic path, not only the
        // legacy fallback factory used by isolated A tests.
        RelicFixture catalog;
        auto& definition = catalog.iron;
        definition.id = "relic_iron_wall";
        definition.name = "Iron Wall";
        definition.trigger = RelicTrigger::BattleStart;
        definition.effect = RelicEffectKind::Block;
        definition.value = 6;
        definition.aliases = {"iron_wall"};
        catalog.ordinary.id = "opening_block";
        catalog.ordinary.value = 3;
        Battle b;
        assert(b.addPlayer(80, {}));
        assert(b.addPlayer(65, {}));
        assert(b.addRelic(0, "opening_block", &catalog));
        assert(b.addRelic(0, "iron_wall", &catalog));
        assert(b.addRelic(1, "iron_wall", &catalog));
        assert(b.addRelic(1, "opening_block", &catalog));
        assert(b.addEnemy(std::make_unique<Combatant>(40)));
        assert(b.startBattle());
        assert(b.getPlayer(0).unit.getBlock() == 6);
        assert(b.getPlayer(1).unit.getBlock() == 9); // Both grants until this owner's turn.
        // Player 1's first personal turn must not clear player 0's opening shield.
        assert(b.endTurn(0) == PlayCardResult::Success);
        assert(b.getPlayer(0).unit.getBlock() == 6);
        assert(b.getPlayer(1).unit.getBlock() == 6);
        // The enemy phase begins after player 1 ends; only player 0's second
        // personal turn clears player 0's remaining opening shield.
        assert(b.endTurn(1) == PlayCardResult::Success);
        assert(b.resolveEnemyTurn());
        assert(b.getPlayer(0).unit.getBlock() == 0);
        assert(b.getPlayer(1).unit.getBlock() == 6);
        // Player 1's own second personal turn clears its shield independently.
        assert(b.endTurn(0) == PlayCardResult::Success);
        assert(b.getPlayer(1).unit.getBlock() == 0);
        std::cout << "Iron wall data-backed per-player first-turn lifecycle PASS\n";
    }
    {
        Battle b;
        assert(b.addPlayer(80, {strike}));
        assert(b.addPlayer(65, {strike}));
        assert(!b.addRelic(-1, "star_poker"));
        assert(!b.addRelic(1, "unknown"));
        assert(b.addRelic(0, "veteran_gloves"));
        assert(!b.addRelic(0, "veteran_gloves"));
        assert(b.addRelic(1, "veteran_gloves"));
        assert(b.addEnemy(std::make_unique<Combatant>(100)));
        assert(b.startBattle());
        play(b, 0, "strike", 0);
        assert(b.endTurn(0) == PlayCardResult::Success);
        play(b, 1, "strike", 0);
        assert(b.getEnemy(0).getHp() == 76);
        assert(b.endTurn(1) == PlayCardResult::Success);
        assert(b.resolveEnemyTurn());
        play(b, 0, "strike", 0);
        assert(b.getEnemy(0).getHp() == 70);
        std::cout << "Relic ownership and duplicate rejection PASS\n";
    }
    std::cout << "All Battle relic tests passed!\n";
}
