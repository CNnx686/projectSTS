
#ifndef PROJECTSTS_DECK_H_
#define PROJECTSTS_DECK_H_

#include "Card.h"

#include <vector>
#include <algorithm>
#include <random>
#include <optional>
#include <limits>
#include <stdexcept>

class Deck
{
public:

    Deck() = default;

    // 初始化本场战斗的牌组
    void initialize(const std::vector<Card>& initialDeck,
        unsigned int seed,
        CardInstanceId firstInstance = 1)
    {
        // 检查编号范围是否合法
        const CardInstanceId maxInstance =
            (std::numeric_limits<CardInstanceId>::max)();
        // The inclusive range contains maxInstance - firstInstance + 1 IDs.
        // firstInstance is non-zero, so this addition cannot overflow.
        const CardInstanceId available =
            firstInstance == 0 ? 0 : maxInstance - firstInstance + 1;
        if (firstInstance == 0 ||
            initialDeck.size() > available)
        {
            throw std::invalid_argument("Invalid instance range");
        }

        // Build replacement state off to the side. Copying card definitions
        // can allocate; preserve the current deck until preparation succeeds.
        std::mt19937 candidateRng(seed);
        std::vector<CardInstance> candidateDrawPile;
        candidateDrawPile.reserve(initialDeck.size());

        CardInstanceId nextInstance = firstInstance;
        for (std::size_t i = 0; i < initialDeck.size(); ++i)
        {
            CardInstance instance;
            instance.instance = nextInstance;
            instance.card = initialDeck[i];
            candidateDrawPile.push_back(std::move(instance));

            // Do not advance after assigning the final ID: when the range
            // ends at UINT64_MAX, even an otherwise-unused increment wraps.
            if (i + 1 < initialDeck.size()) ++nextInstance;
        }

        std::shuffle(candidateDrawPile.begin(), candidateDrawPile.end(), candidateRng);

        // Commit only after every potentially throwing preparation step.
        drawPile_.swap(candidateDrawPile);
        hand_.clear();
        discardPile_.clear();
        exhaustPile_.clear();
        resolvingCard_.reset();
        rng_ = candidateRng;
    }

    // 洗牌
    void shuffle()
    {
        std::shuffle(
            drawPile_.begin(),
            drawPile_.end(),
            rng_);
    }

    // 抽取一张卡牌
    bool draw()
    {
        // 手牌上限为10张
        if (hand_.size() >= 10)
        {
            return false;
        }

        // 抽牌堆为空时，尝试洗回弃牌堆
        if (drawPile_.empty())
        {
            reshuffle();
        }

        // 两个牌堆都为空
        if (drawPile_.empty())
        {
            return false;
        }

        // 将抽牌堆最后一个实例移入手牌
        hand_.push_back(drawPile_.back());

        drawPile_.pop_back();

        return true;
    }

    // 连续抽取指定数量的卡牌
    int drawCards(int count)
    {
        int drawn = 0;

        for (int i = 0; i < count; ++i)
        {
            if (!draw())
            {
                break;
            }

            ++drawn;
        }

        return drawn;
    }

    // 根据实例编号查找手牌下标
    int findHandIndex(CardInstanceId instance) const
    {
        for (int i = 0;
            i < static_cast<int>(hand_.size());
            ++i)
        {
            if (hand_[i].instance == instance)
            {
                return i;
            }
        }

        // 未找到对应卡牌
        return -1;
    }

    // 开始结算一张卡牌
    bool beginPlay(int index)
    {
        // 不允许同时结算两张不同的牌
        if (resolvingCard_.has_value())
        {
            return false;
        }

        // 检查手牌下标
        if (index < 0 ||
            index >= static_cast<int>(hand_.size()))
        {
            return false;
        }

        // 暂存正在结算的卡牌
        resolvingCard_ = hand_[index];

        // 从手牌中移除
        hand_.erase(hand_.begin() + index);

        return true;
    }

    // 完成卡牌结算
    bool finishPlay()
    {
        // 没有正在结算的卡牌
        if (!resolvingCard_.has_value())
        {
            return false;
        }

        const CardInstance& instance = resolvingCard_.value();

        // 能力牌进入消耗堆
        if (instance.card.type == CardType::Power)
        {
            exhaustPile_.push_back(instance);
        }
        else
        {
            // 攻击牌和技能牌进入弃牌堆
            discardPile_.push_back(instance);
        }

        // 清除暂存的卡牌
        resolvingCard_.reset();

        return true;
    }

    // 查询是否有卡牌正在结算
    bool isResolving() const
    {
        return resolvingCard_.has_value();
    }

    // 保留原有接口，兼容旧测试
    bool movePlayedCard(int index)
    {
        if (!beginPlay(index))
        {
            return false;
        }

        return finishPlay();
    }

    // 将剩余手牌全部放入弃牌堆
    void discardHand()
    {
        discardPile_.insert(
            discardPile_.end(),
            hand_.begin(),
            hand_.end());

        hand_.clear();
    }

    // 查询当前牌组中的卡牌总数；正在结算的卡牌也计入总数。
    // 用于检查抽牌、弃牌、消耗和重洗过程中的实例守恒。
    std::size_t getTotalCardCount() const noexcept
    {
        return drawPile_.size() + hand_.size() + discardPile_.size() +
            exhaustPile_.size() + (resolvingCard_.has_value() ? 1u : 0u);
    }

    // 获取各牌堆数量
    int getDrawPileCount() const
    {
        return static_cast<int>(drawPile_.size());
    }

    int getHandCount() const
    {
        return static_cast<int>(hand_.size());
    }

    int getDiscardPileCount() const
    {
        return static_cast<int>(discardPile_.size());
    }

    int getExhaustPileCount() const
    {
        return static_cast<int>(exhaustPile_.size());
    }

    // 获取各牌堆的只读引用
    const std::vector<CardInstance>& getHand() const
    {
        return hand_;
    }

    const std::vector<CardInstance>& getDrawPile() const
    {
        return drawPile_;
    }

    const std::vector<CardInstance>& getDiscardPile() const
    {
        return discardPile_;
    }

    const std::vector<CardInstance>& getExhaustPile() const
    {
        return exhaustPile_;
    }

private:

    // 将弃牌堆洗回抽牌堆
    void reshuffle()
    {
        if (!drawPile_.empty() ||
            discardPile_.empty())
        {
            return;
        }

        drawPile_.swap(discardPile_);

        shuffle();
    }

    // 四个牌堆
    std::vector<CardInstance> drawPile_;
    std::vector<CardInstance> hand_;
    std::vector<CardInstance> discardPile_;
    std::vector<CardInstance> exhaustPile_;

    // 正在结算的卡牌
    std::optional<CardInstance> resolvingCard_;

    // 随机数生成器
    std::mt19937 rng_;
};

#endif  // PROJECTSTS_DECK_H_
