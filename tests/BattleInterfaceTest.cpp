#include "Battle.h"
#include <cassert>
#include <iostream>

Card makeBlockCard(int cost = 1)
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

// 1. 非满血初始化与旧接口兼容
void testCurrentHp()
{
    Battle battle(42);
    std::vector<Card> cards(5, makeBlockCard());
    assert(battle.addPlayer(80, 37, cards));
    assert(battle.addPlayer(65, cards));
    assert(battle.addEnemy(std::make_unique<Combatant>(40)));
    assert(battle.startBattle());
    assert(battle.getPlayer(0).unit.getMaxHp() == 80);
    assert(battle.getPlayer(0).unit.getHp() == 37);
    assert(battle.getPlayer(1).unit.getHp() == 65);
    assert(battle.getPlayer(0).getEnergy() == 3);
    assert(battle.getPlayer(0).deck.getHandCount() == 5);
    std::cout << "Current HP battle PASS\n";
}

// 2. 非法生命不改变玩家数量或消耗实例编号
void testInvalidHp()
{
    Battle battle(42);
    std::vector<Card> cards(5, makeBlockCard());
    assert(!battle.addPlayer(80, 81, cards));
    assert(!battle.addPlayer(80, -1, cards));
    assert(!battle.addPlayer(80, 0, cards));
    assert(!battle.addPlayer(0, 0, cards));
    assert(battle.getPlayerCount() == 0);
    assert(battle.addPlayer(80, 37, cards));
    for (const auto& entry : battle.getPlayer(0).deck.getDrawPile())
    {
        assert(entry.instance >= 1 && entry.instance <= 5);
    }
    std::cout << "Invalid battle HP PASS\n";
}

// 3. 下标发生变化后，仍能按实例准确出牌
void testPlayByInstance()
{
    Battle battle(42);
    std::vector<Card> cards(5, makeBlockCard());
    assert(battle.addPlayer(80, cards));
    assert(battle.addEnemy(std::make_unique<Combatant>(40)));
    assert(battle.startBattle());

    CardInstanceId first = battle.getPlayer(0).deck.getHand()[0].instance;
    CardInstanceId second = battle.getPlayer(0).deck.getHand()[1].instance;
    assert(first != second);
    assert(battle.playCardByInstance(0, first) == PlayCardResult::Success);
    assert(battle.getPlayer(0).deck.findHandIndex(second) == 0);
    assert(battle.playCardByInstance(0, second) == PlayCardResult::Success);
    const auto& discard = battle.getPlayer(0).deck.getDiscardPile();
    assert(discard.size() == 2);
    assert(discard[0].instance == first);
    assert(discard[1].instance == second);
    assert(battle.getPlayer(0).getEnergy() == 1);
    assert(battle.getPlayer(0).unit.getBlock() == 10);
    assert(battle.getPlayer(0).deck.getHandCount() == 3);
    assert(battle.playCardByInstance(0, first) == PlayCardResult::InvalidCard);
    assert(battle.getPlayer(0).getEnergy() == 1);
    assert(battle.getPlayer(0).deck.getHandCount() == 3);
    assert(discard.size() == 2);
    std::cout << "Play by instance PASS\n";
}

// 4. 非法操作必须保持状态不变
void testInstanceValidation()
{
    Battle battle(42);
    std::vector<Card> cards(5, makeBlockCard(2));
    assert(battle.addPlayer(80, cards));
    assert(battle.addPlayer(65, cards));
    assert(battle.addEnemy(std::make_unique<Combatant>(40)));
    assert(battle.playCardByInstance(0, 1) == PlayCardResult::InvalidPhase);
    assert(battle.startBattle());
    CardInstanceId id = battle.getPlayer(0).deck.getHand()[0].instance;
    CardInstanceId other = battle.getPlayer(1).deck.getDrawPile()[0].instance;
    assert(battle.playCardByInstance(-1, id) == PlayCardResult::InvalidPlayer);
    assert(battle.playCardByInstance(1, other) == PlayCardResult::NotYourTurn);
    assert(battle.playCardByInstance(0, other) == PlayCardResult::InvalidCard);
    assert(battle.playCardByInstance(0, 0) == PlayCardResult::InvalidCard);
    assert(battle.playCardByInstance(0, id, 0) == PlayCardResult::InvalidTarget);
    assert(battle.getPlayer(0).getEnergy() == 3);
    assert(battle.getPlayer(0).deck.getHandCount() == 5);
    assert(battle.getPlayer(0).deck.getDiscardPileCount() == 0);
    assert(battle.getPlayer(0).unit.getBlock() == 0);
    assert(battle.playCardByInstance(0, id) == PlayCardResult::Success);
    CardInstanceId next = battle.getPlayer(0).deck.getHand()[0].instance;
    assert(battle.playCardByInstance(0, next) == PlayCardResult::NotEnoughEnergy);
    assert(battle.getPlayer(0).getEnergy() == 1);
    assert(battle.getPlayer(0).deck.getHandCount() == 4);
    assert(battle.getPlayer(0).deck.getDiscardPileCount() == 1);
    assert(battle.getPlayer(0).unit.getBlock() == 5);
    assert(!battle.getPlayer(0).deck.isResolving());
    assert(battle.getPlayer(1).getEnergy() == 0);
    assert(battle.getPlayer(1).deck.getDrawPileCount() == 5);
    std::cout << "Instance validation PASS\n";
}

int main()
{
    testCurrentHp();
    testInvalidHp();
    testPlayByInstance();
    testInstanceValidation();
    std::cout << "\nAll Battle interface tests passed!\n";
    return 0;
}
