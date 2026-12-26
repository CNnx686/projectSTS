
// CombatantTest.cpp
#include "Battle.h"

#include <cassert>
#include <iostream>
#include <limits>

// ==================================================
// T1：基础伤害与力量
// ==================================================
void testT1()
{
    Combatant attacker(80);
    Combatant defender(40);

    attacker.addStatus(StatusType::Strength, 3);

    int damage = Battle::calculateDamage(
        6, attacker, defender);

    assert(damage == 9);
}


// ==================================================
// T2：虚弱修正
// ==================================================
void testT2()
{
    Combatant attacker(80);
    Combatant defender(40);

    attacker.addStatus(StatusType::Strength, 3);
    attacker.addStatus(StatusType::Weak, 1);

    int damage = Battle::calculateDamage(
        6, attacker, defender);

    assert(damage == 6);
}


// ==================================================
// T3：脆弱修正
// ==================================================
void testT3()
{
    Combatant attacker(80);
    Combatant defender(40);

    defender.addStatus(StatusType::Vulnerable, 1);

    int damage = Battle::calculateDamage(
        6, attacker, defender);

    assert(damage == 9);
}


// ==================================================
// T4：负力量
// ==================================================
void testT4()
{
    Combatant attacker(80);
    Combatant defender(40);

    attacker.addStatus(StatusType::Strength, -2);

    int damage = Battle::calculateDamage(
        6, attacker, defender);

    assert(damage == 4);
}


// ==================================================
// T5：负力量下限
// ==================================================
void testT5()
{
    Combatant attacker(80);
    Combatant defender(40);

    attacker.addStatus(StatusType::Strength, -5);

    // 力量最低为-3
    assert(attacker.getStatus(
        StatusType::Strength) == -3);

    int damage = Battle::calculateDamage(
        6, attacker, defender);

    assert(damage == 3);
}


// ==================================================
// T6：临时护盾吸收
// ==================================================
void testT6()
{
    Combatant defender(40);

    defender.addBlock(5);
    defender.takeDamage(8);

    // 临时护盾吸收5点伤害
    assert(defender.getBlock() == 0);

    // 剩余3点伤害扣除生命
    assert(defender.getHp() == 37);
}


// ==================================================
// T7：两种护盾的吸收顺序
// ==================================================
void testT7()
{
    Combatant defender(40);

    defender.addBlock(5);
    defender.addPersistentBlock(8);

    defender.takeDamage(10);

    // 优先扣除临时护盾
    assert(defender.getBlock() == 0);

    // 再扣除持久护盾
    assert(defender.getPersistentBlock() == 3);

    // 生命值不变
    assert(defender.getHp() == 40);
}


// ==================================================
// T8：中毒绕过两种护盾
// ==================================================
void testT8()
{
    Combatant defender(40);

    defender.addBlock(6);
    defender.addPersistentBlock(4);
    defender.addStatus(StatusType::Poison, 3);

    // 单独进行中毒结算
    defender.applyPoison();

    // 中毒直接扣除生命
    assert(defender.getHp() == 37);

    // 两种护盾均不受影响
    assert(defender.getBlock() == 6);
    assert(defender.getPersistentBlock() == 4);
}


// ==================================================
// T9：中毒层数衰减
// ==================================================
void testT9()
{
    Combatant defender(40);

    defender.addStatus(StatusType::Poison, 3);

    defender.applyPoison();

    // 扣除3点生命
    assert(defender.getHp() == 37);

    // 中毒层数减少1
    assert(defender.getStatus(
        StatusType::Poison) == 2);
}


// ==================================================
// T10：伤害最低为0
// ==================================================
void testT10()
{
    Combatant attacker(80);
    Combatant defender(40);

    attacker.addStatus(StatusType::Strength, -3);

    int damage = Battle::calculateDamage(
        2, attacker, defender);

    // 最终伤害不能为负数
    assert(damage == 0);

    defender.takeDamage(damage);

    // 生命值不变
    assert(defender.getHp() == 40);
}


// ==================================================
// T11：整数边界下的护盾、状态与中毒结算
// ==================================================
void testIntegerBoundarySafety()
{
    const int maxInt = (std::numeric_limits<int>::max)();
    const int minInt = (std::numeric_limits<int>::min)();

    Combatant defender(80);
    defender.addBlock(maxInt);
    defender.addBlock(maxInt);
    defender.addPersistentBlock(maxInt);
    defender.addPersistentBlock(maxInt);
    assert(defender.getBlock() == 1000000);
    assert(defender.getPersistentBlock() == 1000000);

    // 先耗尽临时护盾，再耗尽持久护盾，最后才扣生命。
    defender.takeDamage(500000);
    assert(defender.getBlock() == 500000);
    assert(defender.getPersistentBlock() == 1000000);
    assert(defender.getHp() == 80);

    defender.takeDamage(1000000);
    assert(defender.getBlock() == 0);
    assert(defender.getPersistentBlock() == 500000);
    assert(defender.getHp() == 80);

    defender.takeDamage(1000000);
    assert(defender.getPersistentBlock() == 0);
    assert(defender.getHp() == 0);

    Combatant statuses(80);
    statuses.addStatus(StatusType::Strength, minInt);
    assert(statuses.getStatus(StatusType::Strength) == -3);

    statuses.addStatus(StatusType::Weak, maxInt);
    statuses.addStatus(StatusType::Weak, maxInt);
    assert(statuses.getStatus(StatusType::Weak) == 1000000);
    statuses.reduceTurnEndStatuses();
    assert(statuses.getStatus(StatusType::Weak) == 999999);

    statuses.addStatus(StatusType::Poison, maxInt);
    assert(statuses.applyPoison() == 1000000);
    assert(statuses.getHp() == 0);
    assert(statuses.getStatus(StatusType::Poison) == 999999);

    Combatant attacker(80);
    Combatant target(80);
    assert(Battle::calculateDamage(maxInt, attacker, target) == maxInt);

    // Invalid enum values must never poison the status map or snapshots.
    const auto invalidStatus = static_cast<StatusType>(999);
    const std::size_t beforeInvalid = statuses.getStatuses().size();
    statuses.addStatus(invalidStatus, 5);
    assert(statuses.getStatus(invalidStatus) == 0);
    assert(statuses.getStatuses().size() == beforeInvalid);
}

// ==================================================
// 主函数：执行所有测试
// ==================================================
int main()
{
    testT1();
    std::cout << "T1 PASS\n";

    testT2();
    std::cout << "T2 PASS\n";

    testT3();
    std::cout << "T3 PASS\n";

    testT4();
    std::cout << "T4 PASS\n";

    testT5();
    std::cout << "T5 PASS\n";

    testT6();
    std::cout << "T6 PASS\n";

    testT7();
    std::cout << "T7 PASS\n";

    testT8();
    std::cout << "T8 PASS\n";

    testT9();
    std::cout << "T9 PASS\n";

    testT10();
    std::cout << "T10 PASS\n";

    testIntegerBoundarySafety();
    std::cout << "T11 PASS\n";

    std::cout << "\nAll Combatant tests passed!\n";

    return 0;
}
