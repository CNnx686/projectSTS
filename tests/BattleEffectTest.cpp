#include "Battle.h"
#include <cassert>
#include <iostream>

// 构造测试效果
CardEffect makeEffect(EffectKind kind, int value, int times = 1,
                      StatusType status = StatusType::Strength)
{
    CardEffect effect;
    effect.kind = kind;
    effect.value = value;
    effect.times = times;
    effect.status = status;
    return effect;
}

// 构造测试卡牌
Card makeCard(TargetType target, std::vector<CardEffect> effects,
              int cost = 1, CardType type = CardType::Skill)
{
    Card card;
    card.id = "test";
    card.cost = cost;
    card.target = target;
    card.type = type;
    card.effects = effects;
    return card;
}

void testDamage()
{
    Battle battle(42);
    Card card = makeCard(TargetType::Enemy,
        {makeEffect(EffectKind::Damage, 4, 2)}, 1, CardType::Attack);
    assert(battle.addPlayer(80, {card}));
    auto enemy = std::make_unique<Combatant>(40);
    enemy->addBlock(5);
    enemy->addPersistentBlock(1);
    assert(battle.addEnemy(std::move(enemy)));
    assert(battle.startBattle());
    assert(battle.playCard(0, 0, 0) == PlayCardResult::Success);
    assert(battle.getEnemy(0).getHp() == 38);
    assert(battle.getEnemy(0).getBlock() == 0);
    assert(battle.getEnemy(0).getPersistentBlock() == 0);
    assert(battle.getPlayer(0).getEnergy() == 2);
    assert(battle.getPlayer(0).deck.getDiscardPileCount() == 1);
    std::cout << "Multi-hit damage PASS\n";
}

void testPoison()
{
    Battle battle(42);
    Card card = makeCard(TargetType::Enemy,
        {makeEffect(EffectKind::Damage, 4), makeEffect(EffectKind::Poison, 3)});
    assert(battle.addPlayer(80, {card}));
    assert(battle.addEnemy(std::make_unique<Combatant>(40)));
    assert(battle.startBattle());
    assert(battle.playCard(0, 0, 0) == PlayCardResult::Success);
    assert(battle.getEnemy(0).getHp() == 36);
    assert(battle.getEnemy(0).getStatus(StatusType::Poison) == 3);
    std::cout << "Damage and poison PASS\n";
}

void testEffectOrder()
{
    // 先伤害、再脆弱、再伤害：6 + floor(6*1.5) = 15
    Battle battle(42);
    Card card = makeCard(TargetType::Enemy,
        {makeEffect(EffectKind::Damage, 6),
         makeEffect(EffectKind::ApplyStatus, 2, 1, StatusType::Vulnerable),
         makeEffect(EffectKind::Damage, 6)});
    assert(battle.addPlayer(80, {card}));
    assert(battle.addEnemy(std::make_unique<Combatant>(40)));
    assert(battle.startBattle());
    assert(battle.playCard(0, 0, 0) == PlayCardResult::Success);
    assert(battle.getEnemy(0).getHp() == 25);
    assert(battle.getEnemy(0).getStatus(StatusType::Vulnerable) == 2);
    std::cout << "Effect order PASS\n";
}

void testSelfEffects()
{
    Battle battle(42);
    Card card = makeCard(TargetType::Self,
        {makeEffect(EffectKind::Block, 5),
         makeEffect(EffectKind::GainEnergy, 2),
         makeEffect(EffectKind::ApplyStatus, 1)});
    assert(battle.addPlayer(80, {card}));
    assert(battle.addEnemy(std::make_unique<Combatant>(40)));
    assert(battle.startBattle());
    assert(battle.playCard(0, 0) == PlayCardResult::Success);
    assert(battle.getPlayer(0).unit.getBlock() == 5);
    assert(battle.getPlayer(0).getEnergy() == 4);
    assert(battle.getPlayer(0).unit.getStatus(StatusType::Strength) == 1);
    std::cout << "Self effects PASS\n";

    Card cappedEnergy = makeCard(TargetType::None,
        {makeEffect(EffectKind::GainEnergy, 1000000)});
    cappedEnergy.cost = 0;
    Battle capped(43);
    assert(capped.addPlayer(80, {cappedEnergy}));
    assert(capped.addEnemy(std::make_unique<Combatant>(40)));
    assert(capped.startBattle());
    assert(capped.playCard(0, 0) == PlayCardResult::Success);
    assert(capped.getPlayer(0).getEnergy() == 1000000);
    bool foundActualGain = false;
    for (const auto& event : capped.getEventLog().entries()) {
        if (event.detail == "获得能量") {
            assert(event.value == 999997);
            foundActualGain = true;
        }
    }
    assert(foundActualGain);
    std::cout << "Energy event reports actual capped gain PASS\n";
}

void testDraw()
{
    Card card = makeCard(TargetType::None, {makeEffect(EffectKind::Draw, 2)});
    Battle battle(42);
    assert(battle.addPlayer(80, std::vector<Card>(10, card)));
    assert(battle.addEnemy(std::make_unique<Combatant>(40)));
    assert(battle.startBattle());
    CardInstanceId id = battle.getPlayer(0).deck.getHand()[0].instance;
    assert(battle.playCardByInstance(0, id) == PlayCardResult::Success);
    const auto& deck = battle.getPlayer(0).deck;
    assert(deck.getHandCount() == 6);
    assert(deck.getDrawPileCount() == 3);
    assert(deck.getDiscardPileCount() == 1);
    assert(deck.getDiscardPile()[0].instance == id);
    assert(deck.findHandIndex(id) == -1);
    assert(!deck.isResolving());

    // Large draw effects are bounded by the battle-wide ten-card hand cap.
    Card excessiveDraw = makeCard(TargetType::None,
        {makeEffect(EffectKind::Draw, 1000000)});
    Battle capped(43);
    assert(capped.addPlayer(80, std::vector<Card>(20, excessiveDraw)));
    assert(capped.addEnemy(std::make_unique<Combatant>(40)));
    assert(capped.startBattle());
    const auto drawId = capped.getPlayer(0).deck.getHand()[0].instance;
    assert(capped.playCardByInstance(0, drawId) == PlayCardResult::Success);
    assert(capped.getPlayer(0).deck.getHandCount() == 10);
    assert(capped.getPlayer(0).deck.getDrawPileCount() == 9);

    // 只有一张抽牌卡时，不得把正在使用的牌抽回来
    Battle single(42);
    assert(single.addPlayer(80, {card}));
    assert(single.addEnemy(std::make_unique<Combatant>(40)));
    assert(single.startBattle());
    assert(single.playCard(0, 0) == PlayCardResult::Success);
    assert(single.getPlayer(0).deck.getHandCount() == 0);
    assert(single.getPlayer(0).deck.getDiscardPileCount() == 1);
    std::cout << "Draw effect PASS\n";
}

void testAllEnemies()
{
    Battle battle(42);
    Card card = makeCard(TargetType::AllEnemies,
        {makeEffect(EffectKind::Damage, 6), makeEffect(EffectKind::Poison, 2)});
    assert(battle.addPlayer(80, {card}));
    assert(battle.addEnemy(std::make_unique<Combatant>(4)));
    assert(battle.addEnemy(std::make_unique<Combatant>(40)));
    assert(battle.startBattle());
    assert(battle.playCard(0, 0) == PlayCardResult::Success);
    assert(battle.getEnemy(0).getHp() == 0);
    assert(battle.getEnemy(0).getStatus(StatusType::Poison) == 0);
    assert(battle.getEnemy(1).getHp() == 34);
    assert(battle.getEnemy(1).getStatus(StatusType::Poison) == 2);
    assert(!battle.isFinished());
    std::cout << "All enemies PASS\n";
}

void testUnsupportedCard()
{
    Battle battle(42);
    Card card = makeCard(TargetType::Enemy,
        {makeEffect(EffectKind::Damage, 6), makeEffect(EffectKind::DamageRandom, -1)});
    assert(battle.addPlayer(80, {card}));
    assert(battle.addEnemy(std::make_unique<Combatant>(40)));
    assert(battle.startBattle());
    assert(battle.playCard(0, 0, 0) == PlayCardResult::UnsupportedCard);
    assert(battle.getEnemy(0).getHp() == 40);
    assert(battle.getPlayer(0).getEnergy() == 3);
    assert(battle.getPlayer(0).deck.getHandCount() == 1);
    assert(battle.getPlayer(0).deck.getDiscardPileCount() == 0);
    assert(!battle.getPlayer(0).deck.isResolving());
    std::cout << "Unsupported effect protection PASS\n";
}

void testVictory()
{
    Battle battle(42);
    Card card = makeCard(TargetType::Enemy,
        {makeEffect(EffectKind::Damage, 6, 2)}, 0);
    assert(battle.addPlayer(80, {card, card}));
    assert(battle.addEnemy(std::make_unique<Combatant>(5)));
    assert(battle.startBattle());
    assert(battle.playCard(0, 0, 0) == PlayCardResult::Success);
    assert(battle.getEnemy(0).getHp() == 0);
    assert(battle.getPhase() == BattlePhase::Victory);
    assert(battle.getCurrentPlayerIndex() == -1);
    assert(battle.getPlayer(0).deck.getDiscardPileCount() == 1);
    assert(battle.playCard(0, 0, 0) == PlayCardResult::InvalidPhase);
    std::cout << "Victory guard PASS\n";
}

int main()
{
    testDamage();
    testPoison();
    testEffectOrder();
    testSelfEffects();
    testDraw();
    testAllEnemies();
    testUnsupportedCard();
    testVictory();
    std::cout << "\nAll Battle effect tests passed!\n";
    return 0;
}
