#ifndef PROJECTSTS_COMBATANT_H_
#define PROJECTSTS_COMBATANT_H_

#include "Card.h"
#include <stdexcept>
#include <map>
#include <limits>
#include <algorithm>

class Combatant
{
public:

    // 构造函数：默认满血
    Combatant(int maxHp)
        : Combatant(maxHp, maxHp)
    {
    }

    // 构造函数：指定最大生命和当前生命
    Combatant(int maxHp, int currentHp)
        : maxHp_(maxHp),
        hp_(currentHp),
        block_(0),
        persistentBlock_(0)
    {
        // 检查生命值是否合法
        if (maxHp <= 0 ||
            currentHp < 0 ||
            currentHp > maxHp)
        {
            throw std::invalid_argument("Invalid HP");
        }
    }

    // 虚析构函数
    virtual ~Combatant() = default;

    // 获取当前生命值
    int getHp() const
    {
        return hp_;
    }

    // 获取最大生命值
    int getMaxHp() const
    {
        return maxHp_;
    }

    // 获取临时护盾
    int getBlock() const
    {
        return block_;
    }

    // 获取持久护盾
    int getPersistentBlock() const
    {
        return persistentBlock_;
    }

    // 增加临时护盾
    void addBlock(int amount)
    {
        if (amount <= 0)
        {
            return;
        }

        const long long total = static_cast<long long>(block_) + amount;
        block_ = static_cast<int>((std::min)(total,
            static_cast<long long>((std::numeric_limits<int>::max)())));
    }

    // 增加持久护盾
    void addPersistentBlock(int amount)
    {
        if (amount <= 0)
        {
            return;
        }

        const long long total = static_cast<long long>(persistentBlock_) + amount;
        persistentBlock_ = static_cast<int>((std::min)(total,
            static_cast<long long>((std::numeric_limits<int>::max)())));
    }

    // 受到伤害
    void takeDamage(int damage)
    {
        if (damage <= 0)
        {
            return;
        }

        int remainingDamage = damage;

        // 第一阶段：扣除临时护盾
        if (block_ >= remainingDamage)
        {
            block_ -= remainingDamage;
            remainingDamage = 0;
        }
        else
        {
            remainingDamage -= block_;
            block_ = 0;
        }

        // 第二阶段：扣除持久护盾
        if (persistentBlock_ >= remainingDamage)
        {
            persistentBlock_ -= remainingDamage;
            remainingDamage = 0;
        }
        else
        {
            remainingDamage -= persistentBlock_;
            persistentBlock_ = 0;
        }

        // 第三阶段：扣除生命值
        hp_ -= remainingDamage;

        if (hp_ < 0)
        {
            hp_ = 0;
        }
    }

    // 添加状态
    void addStatus(StatusType type, int amount)
    {
        if (amount == 0)
        {
            return;
        }

        // 力量以外的状态不允许减少层数
        if (type != StatusType::Strength && amount < 0)
        {
            return;
        }

        // Use a wider intermediate so extreme custom effects cannot overflow
        // the signed status counter before the Strength lower bound is applied.
        int& current = statuses_[type];
        const long long total = static_cast<long long>(current) + amount;
        const long long bounded = (std::max)(
            static_cast<long long>((std::numeric_limits<int>::min)()),
            (std::min)(total,
                static_cast<long long>((std::numeric_limits<int>::max)())));
        current = static_cast<int>(bounded);

        // 力量最低不能低于 -3
        if (type == StatusType::Strength && current < -3)
        {
            current = -3;
        }

        // 层数为 0 时移除状态
        if (current == 0)
        {
            statuses_.erase(type);
        }
    }

    // 获取指定状态的层数
    int getStatus(StatusType type) const
    {
        // 在状态表中查找指定状态
        auto it = statuses_.find(type);

        // 如果找到了
        if (it != statuses_.end())
        {
            return it->second;
        }

        // 如果没有找到，返回0
        return 0;
    }

    // 获取所有状态
    const std::map<StatusType, int>& getStatuses() const
    {
        return statuses_;
    }

    // 回合结束时减少状态层数
    void reduceTurnEndStatuses()
    {
        auto it = statuses_.begin();

        while (it != statuses_.end())
        {
            // 只处理虚弱和脆弱
            if (it->first == StatusType::Weak ||
                it->first == StatusType::Vulnerable)
            {
                // 减少一层
                --it->second;

                // 如果层数变成0，删除状态
                if (it->second <= 0)
                {
                    it = statuses_.erase(it);
                }
                else
                {
                    ++it;
                }
            }
            else
            {
                // 其他状态不处理，继续遍历
                ++it;
            }
        }
    }

    // 回合开始时结算中毒
    int applyPoison()
    {
        // 查找中毒状态
        auto it = statuses_.find(StatusType::Poison);

        // 如果没有中毒，返回0
        if (it == statuses_.end())
        {
            return 0;
        }

        // 记录当前中毒层数
        int damage = it->second;

        // 中毒直接扣除生命，绕过护盾
        hp_ -= damage;

        if (hp_ < 0)
        {
            hp_ = 0;
        }

        // 中毒层数减少1
        --it->second;

        // 如果中毒层数变成0，删除状态
        if (it->second <= 0)
        {
            statuses_.erase(it);
        }

        // 返回本次中毒伤害
        return damage;
    }

    // 清除临时护盾
    void clearBlock()
    {
        block_ = 0;
    }

    // 判断战斗单位是否存活
    bool isAlive() const
    {
        return hp_ > 0;
    }
protected:

    int maxHp_;
    int hp_;

    int block_;
    int persistentBlock_;

    std::map<StatusType, int> statuses_;
};

#endif