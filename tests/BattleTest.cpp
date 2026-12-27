#include "Battle.h"
#include <cassert>
#include <iostream>
#include <set>
#include <limits>

void testInitialization()
{
    Battle battle(42);
    std::vector<Card> cards(10);
    assert(battle.addPlayer(80, cards));
    assert(battle.addPlayer(65, cards));
    assert(battle.addEnemy(std::make_unique<Combatant>(40)));
    assert(battle.getPlayerCount() == 2);
    assert(battle.getEnemyCount() == 1);
    assert(battle.getPlayer(0).unit.getHp() == 80);
    assert(battle.getPlayer(1).unit.getHp() == 65);
    assert(battle.getPlayer(0).getEnergy() == 0);
    assert(battle.getPlayer(1).getEnergy() == 0);
    assert(battle.getPlayer(0).deck.getDrawPileCount() == 10);
    assert(battle.getPlayer(1).deck.getDrawPileCount() == 10);
    assert(battle.getEnemy(0).getHp() == 40);
    assert(battle.getPhase() == BattlePhase::NotStarted);
    assert(battle.getTurn() == 0);
    assert(battle.getCurrentPlayerIndex() == -1);
    assert(!battle.addPlayer(80, cards));
    assert(battle.getPlayerCount() == 2);
    std::cout << "Battle initialization PASS\n";
}

void testBattleStart()
{
    Battle battle(42);
    std::vector<Card> cards(10);
    assert(battle.addPlayer(80, cards));
    assert(battle.addPlayer(65, cards));
    assert(battle.addEnemy(std::make_unique<Combatant>(40)));
    assert(battle.startBattle());
    assert(battle.getPhase() == BattlePhase::PlayerTurn);
    assert(battle.getTurn() == 1);
    assert(battle.getCurrentPlayerIndex() == 0);
    assert(!battle.isFinished());
    assert(battle.getPlayer(0).getEnergy() == 3);
    assert(battle.getPlayer(0).deck.getHandCount() == 5);
    assert(battle.getPlayer(0).deck.getDrawPileCount() == 5);
    assert(battle.getPlayer(1).getEnergy() == 0);
    assert(battle.getPlayer(1).deck.getHandCount() == 0);
    assert(battle.getPlayer(1).deck.getDrawPileCount() == 10);
    assert(!battle.startBattle());
    assert(battle.getPlayer(0).deck.getHandCount() == 5);
    assert(battle.getPlayer(0).getEnergy() == 3);
    assert(battle.getTurn() == 1);
    assert(!battle.addPlayer(80, cards));
    assert(!battle.addEnemy(std::make_unique<Combatant>(30)));
    assert(battle.getEnemyCount() == 1);
    Battle emptyBattle(42);
    assert(!emptyBattle.startBattle());
    std::cout << "Battle start PASS\n";
}

void testEnergy()
{
    BattlePlayer player(80, {}, 42);
    assert(player.getEnergy() == 0);
    player.resetEnergy();
    assert(player.getEnergy() == 3);
    assert(player.canAfford(2));
    assert(!player.canAfford(4));
    assert(player.getEnergy() == 3);
    assert(player.spendEnergy(2));
    assert(player.getEnergy() == 1);
    assert(!player.spendEnergy(2));
    assert(player.getEnergy() == 1);
    assert(!player.spendEnergy(-2));
    assert(player.getEnergy() == 1);
    player.gainEnergy(2);
    assert(player.getEnergy() == 3);
    player.gainEnergy(-2);
    assert(player.getEnergy() == 3);
    assert(player.spendEnergy(3));
    assert(player.getEnergy() == 0);
    assert(player.canAfford(0));
    assert(player.spendEnergy(0));
    assert(player.getEnergy() == 0);
    player.gainEnergy(5);
    assert(player.getEnergy() == 5);
    player.resetEnergy();
    assert(player.getEnergy() == 3);
    std::cout << "Energy management PASS\n";
}

Card makeBlockCard(int cost)
{
    Card card;
    card.id = "test_block";
    card.name = "Test Block";
    card.cost = cost;
    card.type = CardType::Skill;
    card.target = TargetType::Self;
    CardEffect effect;
    effect.kind = EffectKind::Block;
    effect.value = 5;
    card.effects.push_back(effect);
    return card;
}

void testPlayCardValidation()
{
    Battle battle(42);
    std::vector<Card> cards(10, makeBlockCard(2));
    assert(battle.addPlayer(80, cards));
    assert(battle.addPlayer(65, cards));
    assert(battle.addEnemy(std::make_unique<Combatant>(40)));
    assert(battle.playCard(0, 0) == PlayCardResult::InvalidPhase);
    assert(battle.startBattle());
    assert(battle.playCard(-1, 0) == PlayCardResult::InvalidPlayer);
    assert(battle.playCard(2, 0) == PlayCardResult::InvalidPlayer);
    assert(battle.playCard(1, 0) == PlayCardResult::NotYourTurn);
    assert(battle.playCard(0, -1) == PlayCardResult::InvalidCard);
    assert(battle.playCard(0, 5) == PlayCardResult::InvalidCard);
    assert(battle.playCard(0, 0, 0) == PlayCardResult::InvalidTarget);
    assert(battle.getPlayer(0).getEnergy() == 3);
    assert(battle.getPlayer(0).deck.getHandCount() == 5);
    assert(battle.getPlayer(0).deck.getDiscardPileCount() == 0);
    assert(battle.getPlayer(0).unit.getBlock() == 0);
    assert(!battle.getPlayer(0).deck.isResolving());
    assert(battle.getPlayer(1).getEnergy() == 0);
    assert(battle.getPlayer(1).deck.getHandCount() == 0);
    std::cout << "PlayCard validation PASS\n";
}

void testT14()
{
    Battle battle(42);
    std::vector<Card> cards(10, makeBlockCard(2));
    assert(battle.addPlayer(80, cards));
    assert(battle.addEnemy(std::make_unique<Combatant>(40)));
    assert(battle.startBattle());
    assert(battle.getPlayer(0).getEnergy() == 3);
    assert(battle.getPlayer(0).deck.getHandCount() == 5);
    CardInstanceId id = battle.getPlayer(0).deck.getHand()[0].instance;
    assert(battle.playCard(0, 0) == PlayCardResult::Success);
    assert(battle.getPlayer(0).getEnergy() == 1);
    assert(battle.getPlayer(0).deck.getHandCount() == 4);
    assert(battle.getPlayer(0).deck.getDiscardPileCount() == 1);
    assert(battle.getPlayer(0).unit.getBlock() == 5);
    assert(battle.getPlayer(0).deck.getDiscardPile()[0].instance == id);
    assert(!battle.getPlayer(0).deck.isResolving());
    assert(battle.playCard(0, 0) == PlayCardResult::NotEnoughEnergy);
    assert(battle.getPlayer(0).getEnergy() == 1);
    assert(battle.getPlayer(0).deck.getHandCount() == 4);
    assert(battle.getPlayer(0).deck.getDiscardPileCount() == 1);
    assert(battle.getPlayer(0).unit.getBlock() == 5);
    assert(!battle.getPlayer(0).deck.isResolving());
    std::cout << "T14 PASS\n";
}

void testZeroCostCard()
{
    Battle battle(42);
    assert(battle.addPlayer(80, {makeBlockCard(0), makeBlockCard(3)}));
    assert(battle.addEnemy(std::make_unique<Combatant>(40)));
    assert(battle.startBattle());
    int index = -1;
    const auto& hand = battle.getPlayer(0).deck.getHand();
    for (int i = 0; i < static_cast<int>(hand.size()); ++i)
    {
        if (hand[i].card.cost == 3) { index = i; break; }
    }
    assert(index != -1);
    assert(battle.playCard(0, index) == PlayCardResult::Success);
    assert(battle.getPlayer(0).getEnergy() == 0);
    assert(battle.playCard(0, 0) == PlayCardResult::Success);
    assert(battle.getPlayer(0).getEnergy() == 0);
    assert(battle.getPlayer(0).deck.getHandCount() == 0);
    assert(battle.getPlayer(0).deck.getDiscardPileCount() == 2);
    assert(battle.getPlayer(0).unit.getBlock() == 10);
    std::cout << "Zero cost card PASS\n";
}

void testEnemyTarget()
{
    Battle battle(42);
    Card attack;
    attack.cost = 1;
    attack.type = CardType::Attack;
    attack.target = TargetType::Enemy;
    CardEffect effect;
    effect.kind = EffectKind::Damage;
    effect.value = 6;
    attack.effects.push_back(effect);
    assert(battle.addPlayer(80, {attack}));
    assert(battle.addEnemy(std::make_unique<Combatant>(40)));
    assert(battle.startBattle());
    assert(battle.playCard(0, 0, -1) == PlayCardResult::InvalidTarget);
    assert(battle.playCard(0, 0, 1) == PlayCardResult::InvalidTarget);
    assert(battle.getPlayer(0).getEnergy() == 3);
    assert(battle.getPlayer(0).deck.getHandCount() == 1);
    assert(battle.getEnemy(0).getHp() == 40);
    // 第30步：合法攻击现在必须成功，而不是 UnsupportedCard。
    assert(battle.playCard(0, 0, 0) == PlayCardResult::Success);
    assert(battle.getPlayer(0).getEnergy() == 2);
    assert(battle.getPlayer(0).deck.getHandCount() == 0);
    assert(battle.getPlayer(0).deck.getDiscardPileCount() == 1);
    assert(battle.getEnemy(0).getHp() == 34);
    std::cout << "Enemy target validation PASS\n";
}

void testGlobalInstanceIds()
{
    const CardInstanceId maxId =
        (std::numeric_limits<CardInstanceId>::max)();
    assert(Battle::canAllocateInstanceRange(maxId, 1));
    assert(!Battle::canAllocateInstanceRange(maxId, 2));
    assert(Battle::canAllocateInstanceRange(maxId - 1, 2));
    assert(!Battle::canAllocateInstanceRange(0, 0));
    assert(Battle::canAllocateInstanceRange(1, 0));

    Battle battle(42);
    assert(battle.addPlayer(80, std::vector<Card>(10, makeBlockCard(1))));
    assert(battle.addPlayer(65, std::vector<Card>(9, makeBlockCard(1))));
    std::set<CardInstanceId> ids;
    for (const auto& card : battle.getPlayer(0).deck.getDrawPile())
    {
        assert(card.instance >= 1 && card.instance <= 10);
        assert(ids.insert(card.instance).second);
    }
    for (const auto& card : battle.getPlayer(1).deck.getDrawPile())
    {
        assert(card.instance >= 11 && card.instance <= 19);
        assert(ids.insert(card.instance).second);
    }
    assert(ids.size() == 19);
    std::cout << "Global instance IDs PASS\n";
}

int main()
{
    testInitialization();
    testBattleStart();
    testEnergy();
    testPlayCardValidation();
    testT14();
    testZeroCostCard();
    testEnemyTarget();
    testGlobalInstanceIds();
    std::cout << "\nAll Battle tests passed!\n";
    return 0;
}
