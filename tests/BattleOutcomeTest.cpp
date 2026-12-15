#include "Battle.h"
#include <cassert>
#include <iostream>

Card makeAttack(int damage)
{
    Card c;
    c.id = "test_attack";
    c.name = "Test attack";
    c.cost = 1;
    c.type = CardType::Attack;
    c.target = TargetType::Enemy;
    CardEffect e;
    e.kind = EffectKind::Damage;
    e.value = damage;
    c.effects.push_back(e);
    return c;
}

CoreEnemyIntent makeEnemyAttack(int damage)
{
    CoreEnemyIntent i;
    i.kind = CoreIntentKind::Attack;
    i.damage = damage;
    return i;
}

void testOutcomeTruthTable()
{
    assert(!Battle::decideOutcome(true, true));
    assert(Battle::decideOutcome(true, false) == BattlePhase::Victory);
    assert(Battle::decideOutcome(false, true) == BattlePhase::Defeat);
    assert(Battle::decideOutcome(false, false) == BattlePhase::Defeat);
    std::cout << "Outcome truth table PASS\n";
}

void testSingleVictory()
{
    Battle b(42);
    assert(!b.getOutcome());
    assert(b.addPlayer(80, 37, {makeAttack(10)}));
    assert(b.addEnemy(std::make_unique<Combatant>(10)));
    assert(b.startBattle());
    assert(!b.getOutcome());
    assert(b.playCard(0, 0, 0) == PlayCardResult::Success);
    auto result = b.getOutcome();
    assert(result && result->won && result->playerHp.size() == 1);
    assert(result->playerHp[0] == 37);
    assert(b.getCurrentPlayerIndex() == -1);
    assert(b.playCard(0, 0, 0) == PlayCardResult::InvalidPhase);
    assert(b.endTurn(0) == PlayCardResult::InvalidPhase);
    assert(!b.resolveEnemyTurn());
    assert(!b.startBattle());
    assert(b.getOutcome()->playerHp[0] == 37);
    std::cout << "Single victory and terminal guard PASS\n";
}

void testSingleDefeat()
{
    Battle b(42);
    assert(b.addPlayer(80, 3, {makeAttack(1)}));
    assert(b.addEnemy(std::make_unique<Combatant>(40), {makeEnemyAttack(4)}));
    assert(b.startBattle());
    assert(b.endTurn(0) == PlayCardResult::Success);
    assert(b.resolveEnemyTurn());
    const auto result = b.getOutcome();
    assert(result && !result->won && result->playerHp[0] == 0);
    assert(b.getPhase() == BattlePhase::Defeat);
    assert(b.getCurrentPlayerIndex() == -1);
    std::cout << "Single defeat PASS\n";
}

void testCoopRecovery()
{
    Battle b(42);
    assert(b.addPlayer(65, 2, {makeAttack(10)}));
    assert(b.addPlayer(80, 60, {makeAttack(10)}));
    assert(b.addEnemy(std::make_unique<Combatant>(10), {makeEnemyAttack(3)}));
    assert(b.startBattle());
    assert(b.endTurn(0) == PlayCardResult::Success);
    assert(b.endTurn(1) == PlayCardResult::Success);
    assert(b.resolveEnemyTurn());
    assert(b.getCurrentPlayerIndex() == 1);
    assert(b.getPlayer(0).unit.getHp() == 0);
    assert(b.getPlayer(0).deck.getHandCount() == 0);
    assert(!b.getOutcome());
    assert(b.playCard(1, 0, 0) == PlayCardResult::Success);
    const auto result = b.getOutcome();
    assert(result && result->won && result->playerHp.size() == 2);
    assert(result->playerHp[0] == 32); // 65 / 2, round down
    assert(result->playerHp[1] == 57);
    assert(b.getPlayer(0).unit.getHp() == 0); // final battle snapshot is unchanged
    assert(b.getOutcome()->playerHp == result->playerHp);
    Battle next(43);
    assert(next.addPlayer(65, result->playerHp[0], {makeAttack(10)}));
    assert(next.getPlayer(0).unit.getHp() == 32);
    std::cout << "Coop post-victory recovery PASS\n";
}

void testTeamDefeat()
{
    Battle b(42);
    assert(b.addPlayer(80, 2, {}));
    assert(b.addPlayer(65, 2, {}));
    assert(b.addEnemy(std::make_unique<Combatant>(40), {makeEnemyAttack(3)}));
    assert(b.startBattle());
    assert(b.endTurn(0) == PlayCardResult::Success);
    assert(b.endTurn(1) == PlayCardResult::Success);
    assert(b.resolveEnemyTurn());
    const auto result = b.getOutcome();
    assert(result && !result->won && result->playerHp.size() == 2);
    assert(result->playerHp[0] == 0 && result->playerHp[1] == 0);
    std::cout << "Team defeat without recovery PASS\n";
}

int main()
{
    testOutcomeTruthTable();
    testSingleVictory();
    testSingleDefeat();
    testCoopRecovery();
    testTeamDefeat();
    std::cout << "\nAll Battle outcome tests passed!\n";
}
