
#include "Combatant.h"

#include <cassert>
#include <iostream>
#include <stdexcept>

// ==================================================
// 测试1：原有的满血初始化
// ==================================================
void testFullHp()
{
    Combatant player(80);

    assert(player.getMaxHp() == 80);
    assert(player.getHp() == 80);
    assert(player.getBlock() == 0);
    assert(player.getPersistentBlock() == 0);
    assert(player.isAlive());

    std::cout << "Full HP initialization PASS\n";
}


// ==================================================
// 测试2：非满血初始化
// ==================================================
void testCurrentHp()
{
    Combatant player(80, 37);

    assert(player.getMaxHp() == 80);
    assert(player.getHp() == 37);
    assert(player.getBlock() == 0);
    assert(player.getPersistentBlock() == 0);
    assert(player.isAlive());

    // 检查新构造方式不影响正常伤害结算
    player.addBlock(5);
    player.takeDamage(8);

    assert(player.getHp() == 34);
    assert(player.getBlock() == 0);
    assert(player.getMaxHp() == 80);

    std::cout << "Current HP initialization PASS\n";
}


// ==================================================
// 辅助函数：检查非法生命是否会抛出异常
// ==================================================
bool rejectsInvalidHp(int maxHp, int currentHp)
{
    try
    {
        Combatant player(maxHp, currentHp);
    }
    catch (const std::invalid_argument&)
    {
        return true;
    }

    return false;
}


// ==================================================
// 测试3：非法生命值
// ==================================================
void testInvalidHp()
{
    assert(rejectsInvalidHp(80, 100));
    assert(rejectsInvalidHp(80, -1));
    assert(rejectsInvalidHp(0, 0));
    assert(rejectsInvalidHp(-80, 0));

    std::cout << "Invalid HP validation PASS\n";
}


// ==================================================
// 测试4：查询所有状态
// ==================================================
void testStatuses()
{
    Combatant player(80);

    // 初始状态容器为空
    assert(player.getStatuses().empty());

    // 添加四种状态
    player.addStatus(StatusType::Poison, 3);
    player.addStatus(StatusType::Strength, -2);
    player.addStatus(StatusType::Weak, 1);
    player.addStatus(StatusType::Vulnerable, 2);

    // 获取所有状态
    const auto& statuses = player.getStatuses();

    assert(statuses.size() == 4);

    assert(statuses.at(StatusType::Poison) == 3);
    assert(statuses.at(StatusType::Strength) == -2);
    assert(statuses.at(StatusType::Weak) == 1);
    assert(statuses.at(StatusType::Vulnerable) == 2);

    // 结算中毒
    player.applyPoison();

    assert(player.getHp() == 77);
    assert(statuses.at(StatusType::Poison) == 2);

    // 回合结束，虚弱和脆弱衰减
    player.reduceTurnEndStatuses();

    // 虚弱变为0，应从容器中移除
    assert(statuses.count(StatusType::Weak) == 0);

    // 脆弱剩余1层
    assert(statuses.at(StatusType::Vulnerable) == 1);

    // 力量不衰减
    assert(statuses.at(StatusType::Strength) == -2);

    // 中毒不会在回合结束时衰减
    assert(statuses.at(StatusType::Poison) == 2);

    assert(statuses.size() == 3);

    std::cout << "Status query PASS\n";
}


// ==================================================
// 测试5：存活与死亡判断
// ==================================================
void testIsAlive()
{
    Combatant player(80, 5);

    assert(player.isAlive());

    player.takeDamage(10);

    assert(player.getHp() == 0);
    assert(!player.isAlive());

    // 允许表示已经死亡的战斗单位
    Combatant deadPlayer(80, 0);

    assert(!deadPlayer.isAlive());

    std::cout << "Alive check PASS\n";
}


// ==================================================
// 主函数
// ==================================================
int main()
{
    testFullHp();
    testCurrentHp();
    testInvalidHp();
    testStatuses();
    testIsAlive();

    std::cout << "\nAll Combatant upgrade tests passed!\n";

    return 0;
}
