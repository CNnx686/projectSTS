
#include "Card.h"

#include <cassert>
#include <iostream>

// 辅助函数：创建测试卡牌
Card makeStrike()
{
    Card card;

    card.id = "strike";
    card.name = "Strike";
    card.cost = 1;
    card.type = CardType::Attack;
    card.target = TargetType::Enemy;

    CardEffect effect;

    effect.kind = EffectKind::Damage;
    effect.value = 6;

    card.effects.push_back(effect);

    return card;
}


// ==================================================
// 测试1：默认实例编号
// ==================================================
void testDefaultInstance()
{
    CardInstance instance;

    assert(instance.instance == 0);

    std::cout << "Default instance PASS\n";
}


// ==================================================
// 测试2：相同卡牌定义，不同实例编号
// ==================================================
void testDifferentInstances()
{
    Card strike = makeStrike();

    CardInstance a;
    a.instance = 1001;
    a.card = strike;

    CardInstance b;
    b.instance = 1002;
    b.card = strike;

    // 卡牌种类相同
    assert(a.card.id == b.card.id);

    // 卡牌实例编号不同
    assert(a.instance != b.instance);

    // 卡牌效果仍然完整
    assert(a.card.cost == 1);
    assert(a.card.effects.size() == 1);
    assert(a.card.effects[0].value == 6);

    std::cout << "Different instances PASS\n";
}


// ==================================================
// 测试3：复制实例后保留编号和数据
// ==================================================
void testInstanceCopy()
{
    CardInstance original;

    original.instance = 1001;
    original.card = makeStrike();

    CardInstance copied = original;

    assert(copied.instance == original.instance);
    assert(copied.card.id == original.card.id);
    assert(copied.card.cost == original.card.cost);
    assert(copied.card.effects[0].value == 6);

    std::cout << "Instance copy PASS\n";
}


// ==================================================
// 测试4：卡牌数据相互独立
// ==================================================
void testIndependentData()
{
    Card strike = makeStrike();

    CardInstance a;
    a.instance = 1001;
    a.card = strike;

    CardInstance b;
    b.instance = 1002;
    b.card = strike;

    // 修改a的卡牌数据
    a.card.cost = 0;
    a.card.effects[0].value = 10;

    // 不应影响b和原始卡牌定义
    assert(a.card.cost == 0);
    assert(a.card.effects[0].value == 10);

    assert(b.card.cost == 1);
    assert(b.card.effects[0].value == 6);

    assert(strike.cost == 1);
    assert(strike.effects[0].value == 6);

    std::cout << "Independent data PASS\n";
}


// ==================================================
// 测试5：实例编号类型
// ==================================================
void testInstanceId()
{
    CardInstanceId id = 1;

    ++id;

    assert(id == 2);
    assert(sizeof(CardInstanceId) == 8);

    std::cout << "Instance ID type PASS\n";
}


// ==================================================
// 主函数
// ==================================================
int main()
{
    testDefaultInstance();
    testDifferentInstances();
    testInstanceCopy();
    testIndependentData();
    testInstanceId();

    std::cout << "\nAll CardInstance tests passed!\n";

    return 0;
}
