#include "Battle.h"
#include <cassert>
#include <iostream>
#include <set>

Card makeGuard()
{
    Card card;
    card.id = "test_guard";
    card.cost = 1;
    card.type = CardType::Skill;
    card.target = TargetType::Self;
    CardEffect effect;
    effect.kind = EffectKind::Block;
    effect.value = 5;
    card.effects.push_back(effect);
    return card;
}

void testSinglePlayer()
{
    Battle battle(42);
    assert(battle.addPlayer(80, std::vector<Card>(10, makeGuard())));
    assert(battle.addEnemy(std::make_unique<Combatant>(40)));
    assert(battle.startBattle());
    assert(battle.playCard(0, 0) == PlayCardResult::Success);
    assert(battle.getPlayer(0).getEnergy() == 2);
    assert(battle.endTurn(0) == PlayCardResult::Success);
    const auto& player = battle.getPlayer(0);
    assert(player.deck.getHandCount() == 0);
    assert(player.deck.getDiscardPileCount() == 5);
    assert(player.deck.getDrawPileCount() == 5);
    assert(player.getEnergy() == 0);
    assert(player.unit.getBlock() == 5);
    assert(battle.getPhase() == BattlePhase::EnemyTurn);
    assert(battle.getCurrentPlayerIndex() == -1);
    assert(battle.getTurn() == 1);
    assert(battle.getEnemy(0).getHp() == 40);
    std::cout << "Single player end turn PASS\n";
}

void testTwoPlayers()
{
    Battle battle(42);
    std::vector<Card> cards(10, makeGuard());
    assert(battle.addPlayer(80, cards));
    assert(battle.addPlayer(65, cards));
    assert(battle.addEnemy(std::make_unique<Combatant>(40)));
    assert(battle.startBattle());
    assert(battle.endTurn(0) == PlayCardResult::Success);
    assert(battle.getPhase() == BattlePhase::PlayerTurn);
    assert(battle.getCurrentPlayerIndex() == 1);
    assert(battle.getTurn() == 1);
    assert(battle.getPlayer(0).deck.getHandCount() == 0);
    assert(battle.getPlayer(0).deck.getDiscardPileCount() == 5);
    assert(battle.getPlayer(0).getEnergy() == 0);
    assert(battle.getPlayer(1).deck.getHandCount() == 5);
    assert(battle.getPlayer(1).getEnergy() == 3);
    assert(battle.endTurn(0) == PlayCardResult::NotYourTurn);
    assert(battle.playCard(1, 0) == PlayCardResult::Success);
    assert(battle.endTurn(1) == PlayCardResult::Success);
    assert(battle.getPhase() == BattlePhase::EnemyTurn);
    assert(battle.getCurrentPlayerIndex() == -1);
    assert(battle.getTurn() == 1);
    assert(battle.getPlayer(1).deck.getDiscardPileCount() == 5);
    std::cout << "Two player turn order PASS\n";
}

void testInvalidActions()
{
    Battle battle(42);
    std::vector<Card> cards(10, makeGuard());
    assert(battle.addPlayer(80, cards));
    assert(battle.addPlayer(65, cards));
    assert(battle.addEnemy(std::make_unique<Combatant>(40)));
    assert(battle.endTurn(0) == PlayCardResult::InvalidPhase);
    assert(battle.startBattle());
    assert(battle.endTurn(-1) == PlayCardResult::InvalidPlayer);
    assert(battle.endTurn(2) == PlayCardResult::InvalidPlayer);
    assert(battle.endTurn(1) == PlayCardResult::NotYourTurn);
    assert(battle.getPlayer(0).deck.getHandCount() == 5);
    assert(battle.getPlayer(0).deck.getDiscardPileCount() == 0);
    assert(battle.getPlayer(0).getEnergy() == 3);
    assert(battle.getPlayer(1).deck.getHandCount() == 0);
    assert(battle.getPlayer(1).getEnergy() == 0);
    assert(battle.getCurrentPlayerIndex() == 0);
    assert(battle.endTurn(0) == PlayCardResult::Success);
    assert(battle.endTurn(1) == PlayCardResult::Success);
    assert(battle.endTurn(1) == PlayCardResult::InvalidPhase);
    assert(battle.playCard(0, 0) == PlayCardResult::InvalidPhase);
    assert(battle.getPlayer(1).deck.getDiscardPileCount() == 5);
    std::cout << "Invalid end turn PASS\n";
}

void testUnplayedPower()
{
    Card power;
    power.id = "test_power";
    power.type = CardType::Power;
    Battle battle(42);
    assert(battle.addPlayer(80, {power}));
    assert(battle.addEnemy(std::make_unique<Combatant>(40)));
    assert(battle.startBattle());
    auto id = battle.getPlayer(0).deck.getHand()[0].instance;
    assert(battle.endTurn(0) == PlayCardResult::Success);
    const auto& deck = battle.getPlayer(0).deck;
    assert(deck.getHandCount() == 0);
    assert(deck.getDiscardPileCount() == 1);
    assert(deck.getExhaustPileCount() == 0);
    assert(deck.getDiscardPile()[0].instance == id);
    std::cout << "Unplayed power discard PASS\n";
}

void testNoEarlyDecay()
{
    Battle battle(42);
    Card card = makeGuard();
    card.effects.push_back({EffectKind::ApplyStatus, 2, 1, StatusType::Weak, {}});
    card.effects.push_back({EffectKind::ApplyStatus, 2, 1, StatusType::Vulnerable, {}});
    assert(battle.addPlayer(80, {card}));
    auto enemy = std::make_unique<Combatant>(40);
    enemy->addStatus(StatusType::Poison, 3);
    enemy->addStatus(StatusType::Weak, 2);
    assert(battle.addEnemy(std::move(enemy)));
    assert(battle.startBattle());
    assert(battle.playCard(0, 0) == PlayCardResult::Success);
    assert(battle.endTurn(0) == PlayCardResult::Success);
    assert(battle.getPlayer(0).unit.getStatus(StatusType::Weak) == 2);
    assert(battle.getPlayer(0).unit.getStatus(StatusType::Vulnerable) == 2);
    assert(battle.getEnemy(0).getStatus(StatusType::Poison) == 3);
    assert(battle.getEnemy(0).getStatus(StatusType::Weak) == 2);
    assert(battle.getPlayer(0).unit.getBlock() == 5);
    std::cout << "No premature status decay PASS\n";
}

void testVictoryGuard()
{
    Card attack;
    attack.type = CardType::Attack;
    attack.target = TargetType::Enemy;
    attack.effects.push_back({EffectKind::Damage, 10, 1, StatusType::Strength, {}});
    Battle battle(42);
    assert(battle.addPlayer(80, {attack}));
    assert(battle.addEnemy(std::make_unique<Combatant>(5)));
    assert(battle.startBattle());
    assert(battle.playCard(0, 0, 0) == PlayCardResult::Success);
    assert(battle.getPhase() == BattlePhase::Victory);
    assert(battle.endTurn(0) == PlayCardResult::InvalidPhase);
    assert(battle.getPhase() == BattlePhase::Victory);
    std::cout << "Finished battle guard PASS\n";
}

int main()
{
    testSinglePlayer();
    testTwoPlayers();
    testInvalidActions();
    testUnplayedPower();
    testNoEarlyDecay();
    testVictoryGuard();
    std::cout << "\nAll Battle turn tests passed!\n";
}
