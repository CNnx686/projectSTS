#include "Deck.h"

#include <cassert>
#include <iostream>
#include <limits>
#include <stdexcept>

// T11：弃牌堆洗回
void testT11()
{
    Deck deck;

    // 创建7张测试卡牌
    std::vector<Card> cards(7);
    deck.initialize(cards, 42);

    // 先抽5张
    int drawn = deck.drawCards(5);
    assert(drawn == 5);

    // 将5张手牌全部弃掉
    deck.discardHand();

    assert(deck.getDrawPileCount() == 2);
    assert(deck.getDiscardPileCount() == 5);

    // 再抽5张，触发自动洗回
    drawn = deck.drawCards(5);

    assert(drawn == 5);
    assert(deck.getHandCount() == 5);
    assert(deck.getDiscardPileCount() == 0);
    assert(deck.getDrawPileCount() == 2);
}

// T12：抽牌堆和弃牌堆皆空
void testT12()
{
    Deck deck;
    deck.initialize({}, 42);

    bool success = deck.draw();

    assert(success == false);
    assert(deck.getHandCount() == 0);
}

// T13：手牌上限
void testT13()
{
    Deck deck;

    std::vector<Card> cards(12);
    deck.initialize(cards, 42);

    int drawn = deck.drawCards(10);
    assert(drawn == 10);

    // 手牌已满，尝试继续抽牌
    bool success = deck.draw();

    assert(success == false);
    assert(deck.getHandCount() == 10);
    assert(deck.getDrawPileCount() == 2);
}

// T14：重新初始化必须完整重置所有牌堆和结算状态
void testT14()
{
    Deck deck;
    Card attack; attack.id = "attack"; attack.type = CardType::Attack;
    Card power; power.id = "power"; power.type = CardType::Power;
    deck.initialize({attack, power}, 7, 100);
    assert(deck.draw());
    assert(deck.beginPlay(0));
    assert(deck.isResolving());

    Card replacement; replacement.id = "replacement";
    deck.initialize({replacement}, 99, 500);
    assert(!deck.isResolving());
    assert(deck.getHandCount() == 0);
    assert(deck.getDiscardPileCount() == 0);
    assert(deck.getExhaustPileCount() == 0);
    assert(deck.getDrawPileCount() == 1);
    assert(deck.getDrawPile().front().instance == 500);
    assert(deck.getDrawPile().front().card.id == "replacement");

    bool threw = false;
    try { deck.initialize({}, 1, 0); }
    catch (const std::invalid_argument&) { threw = true; }
    assert(threw);
    assert(deck.getDrawPileCount() == 1);
    assert(deck.getDrawPile().front().instance == 500);
    std::cout << "Deck reinitialization and invalid-input preservation PASS\n";
}

// T16：实例编号区间包含 UINT64_MAX，但不得发生回绕分配
void testT16()
{
    Deck deck;
    Card last; last.id = "last-valid-id";
    const CardInstanceId maxId =
        (std::numeric_limits<CardInstanceId>::max)();

    deck.initialize({last}, 123, maxId);
    assert(deck.getDrawPileCount() == 1);
    assert(deck.getDrawPile().front().instance == maxId);

    Card another; another.id = "out-of-range";
    bool threw = false;
    try { deck.initialize({last, another}, 456, maxId); }
    catch (const std::invalid_argument&) { threw = true; }
    assert(threw);

    // Failed initialization must leave the previous valid deck intact.
    assert(deck.getDrawPileCount() == 1);
    assert(deck.getDrawPile().front().instance == maxId);
    assert(deck.getDrawPile().front().card.id == "last-valid-id");

    // The final two valid IDs form a legal inclusive range. Shuffling may
    // change order, but neither ID may wrap to zero or be duplicated.
    deck.initialize({last, another}, 789, maxId - 1);
    assert(deck.getDrawPileCount() == 2);
    bool sawPenultimate = false;
    bool sawMaximum = false;
    for (const auto& instance : deck.getDrawPile()) {
        assert(instance.instance != 0);
        if (instance.instance == maxId - 1) sawPenultimate = true;
        if (instance.instance == maxId) sawMaximum = true;
    }
    assert(sawPenultimate && sawMaximum);
    std::cout << "Deck UINT64_MAX instance boundary PASS\\n";
}

// T17：跨抽牌、结算、弃牌、消耗和重洗检查实例守恒
void testT17()
{
    Deck deck;
    Card attack; attack.id = "conservation-attack"; attack.type = CardType::Attack;
    Card skill; skill.id = "conservation-skill"; skill.type = CardType::Skill;
    Card power; power.id = "conservation-power"; power.type = CardType::Power;
    deck.initialize({attack, skill, power}, 2026, 900);
    assert(deck.getTotalCardCount() == 3);

    assert(deck.draw());
    assert(deck.getTotalCardCount() == 3);
    assert(deck.beginPlay(0));
    assert(deck.isResolving());
    assert(deck.getTotalCardCount() == 3);
    assert(deck.finishPlay());
    assert(!deck.isResolving());
    assert(deck.getTotalCardCount() == 3);

    deck.discardHand();
    assert(deck.getTotalCardCount() == 3);
    assert(deck.getDiscardPileCount() == 1);

    // Draw through the remaining cards, including the reshuffle boundary.
    assert(deck.drawCards(3) == 3);
    assert(deck.getTotalCardCount() == 3);
    deck.discardHand();
    assert(deck.getTotalCardCount() == 3);

    // A Power moves to exhaust, but must not disappear from the total.
    bool foundPower = false;
    for (int i = 0; i < deck.getHandCount(); ++i) {
        if (deck.getHand()[i].card.type == CardType::Power) {
            foundPower = true;
            assert(deck.movePlayedCard(i));
            break;
        }
    }
    assert(foundPower);
    assert(deck.getExhaustPileCount() == 1);
    assert(deck.getTotalCardCount() == 3);
    std::cout << "Deck card-instance conservation across all zones PASS\\n";
}

// T15：能力牌进入消耗堆
void testT15()
{
    Deck deck;

    Card power;
    power.type = CardType::Power;

    deck.initialize({ power }, 42);

    // 抽取能力牌
    bool drawn = deck.draw();
    assert(drawn == true);

    // 模拟打出能力牌后的转移
    bool moved = deck.movePlayedCard(0);
    assert(moved == true);

    assert(deck.getHandCount() == 0);
    assert(deck.getExhaustPileCount() == 1);
    assert(deck.getDrawPileCount() == 0);
    assert(deck.getDiscardPileCount() == 0);

    // 确认消耗堆中的牌不会被抽到
    drawn = deck.draw();
    assert(drawn == false);
}

int main()
{
    testT11();
    std::cout << "T11 PASS\n";

    testT12();
    std::cout << "T12 PASS\n";

    testT13();
    std::cout << "T13 PASS\n";

    testT14();
    testT16();
    testT17();

    testT15();
    std::cout << "T15 Deck-only PASS\n";

    std::cout << "All Deck tests passed!\n";

    return 0;
}