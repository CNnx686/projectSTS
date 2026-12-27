#ifndef PROJECTSTS_BATTLE_H_
#define PROJECTSTS_BATTLE_H_

#include "Card.h"
#include "Combatant.h"
#include "Deck.h"
#include "Power.h"
#include "Relic.h"
#include "BattleEvent.h"
#include <sstream>
#include <random>
#include <cmath>
#include <vector>
#include <memory>
#include <utility>
#include <optional>
#include <limits>
#include <algorithm>

// 战斗阶段
enum class BattlePhase
{
    NotStarted,
    PlayerTurn,
    EnemyTurn,
    Victory,
    Defeat
};

// 战后结果：生命值用于下一场冒险战斗，不修改战斗现场
struct CoreBattleOutcome
{
    bool won = false;
    std::vector<int> playerHp;
};

// 出牌结果
enum class PlayCardResult
{
    Success,
    InvalidPhase,
    InvalidPlayer,
    NotYourTurn,
    InvalidCard,
    NotEnoughEnergy,
    InvalidTarget,
    InvalidCost,
    UnsupportedCard
};

// 内核意图类型，与 sts::IntentKind 由未来适配器转换
// Unknown 仅用作旧测试的无行动占位；特殊敌人机制以后扩展。
enum class CoreIntentKind
{
    Attack, Defend, Buff, Debuff, Stunned, Unknown, Burrow
};

enum class CoreEnemyKind { Generic, RockBeast, SkeletonMage, Slime, Gatekeeper };

struct CoreEnemyIntent
{
    CoreIntentKind kind = CoreIntentKind::Unknown;
    int damage = 0;
    int hits = 1;
    int block = 0;
    int stacks = 0;
    StatusType status = StatusType::Strength;
    int strengthCap = 4; // 测试增益的上限，可由内容配置指定
    int shieldLoss = 0; // Debuff: 仅削减临时护盾；Attack 的 stacks 表示附加脆弱
    // 小于零表示不随机；JSON 可为每项独立指定闭区间。
    int damageMin = -1, damageMax = -1;
    int blockMin = -1, blockMax = -1;
    int stacksMin = -1, stacksMax = -1;
};

// 将敌人及其意图循环保存在一起，避免两个数组下标不一致
struct EnemySlot
{
    std::unique_ptr<Combatant> unit;
    std::vector<CoreEnemyIntent> pattern;
    std::size_t intentIndex = 0;
    CoreEnemyKind kind = CoreEnemyKind::Generic;
    CoreEnemyIntent currentIntent;
    bool hasBurrowed = false;
    bool hasStunned = false;
    // Threshold mechanics may cross on the same damage instance. Keep both
    // pending and execute stun first, then the queued burrow on a later turn.
    bool burrowPending = false;
    bool stunPending = false;
    int roarCount = 0;
    int maxHpMax = 0;
    int maxRoars = 0;
    CoreEnemyIntent roarFallback;
    int burrowAtPercent = 0;
    CoreEnemyIntent burrowIntent;
    std::string burrowText;
    int stunAtPercent = 0;
    CoreEnemyIntent stunIntent;
    std::string stunText;
    std::vector<CoreEnemyIntent> phaseTwoPattern;
};

// A validated CardLibrary can supply complete rule enemies without changing
// the legacy header-only battle tests. All special fields remain data-driven.
struct RuleEnemyProvider {
    const void* context = nullptr;
    bool (*load)(const void*, CoreEnemyKind, EnemySlot&) = nullptr;
};
inline RuleEnemyProvider& ruleEnemyProvider() {
    static RuleEnemyProvider provider;
    return provider;
}

// 玩家在本场战斗中的数据
struct BattlePlayer
{
    Combatant unit;

    Deck deck;

    std::vector<std::unique_ptr<Power>> powers;
    std::vector<std::unique_ptr<Relic>> relics;

    double chainCastChance = 0.0;
    int maxChain = 0;

    // 不为未开启连锁的角色凭空增加连锁。
    double effectiveChainChance() const
    {
        if (maxChain == 0 || chainCastChance <= 0.0) return 0.0;
        double chance = chainCastChance;
        for (const auto& power : powers)
            chance = (std::max)(chance, power->chainChanceFloor());
        return chance;
    }

    BattlePlayer(const BattlePlayer&) = delete;
    BattlePlayer& operator=(const BattlePlayer&) = delete;
    BattlePlayer(BattlePlayer&&) = default;
    BattlePlayer& operator=(BattlePlayer&&) = default;

    // 默认满血初始化，兼容原有接口
    BattlePlayer(int maxHp,
        const std::vector<Card>& initialDeck,
        unsigned int seed,
        CardInstanceId firstInstance = 1)
        : BattlePlayer(maxHp, maxHp, initialDeck, seed, firstInstance)
    {
    }

    // 指定最大生命和当前生命
    BattlePlayer(int maxHp, int currentHp,
        const std::vector<Card>& initialDeck,
        unsigned int seed,
        CardInstanceId firstInstance = 1)
        : unit(maxHp, currentHp)
    {
        deck.initialize(initialDeck, seed, firstInstance);
    }

    // 获取当前能量
    int getEnergy() const
    {
        return energy_;
    }

    // 重置每回合能量
    void resetEnergy()
    {
        energy_ = 3;
    }

    // 清除本回合未使用的能量
    void clearEnergy()
    {
        energy_ = 0;
    }

    // 获得额外能量
    int gainEnergy(int amount)
    {
        if (amount <= 0) return 0;

        // Keep player snapshots inside the same bounded numeric domain as the wire protocol.
        const int before = energy_;
        const int room = 1000000 - energy_;
        if (room > 0) energy_ += (std::min)(amount, room);
        return energy_ - before;
    }

    // 判断是否有足够的能量
    bool canAfford(int cost) const
    {
        return cost >= 0 && energy_ >= cost;
    }

    // 消耗能量
    bool spendEnergy(int cost)
    {
        if (!canAfford(cost))
        {
            return false;
        }

        energy_ -= cost;

        return true;
    }

private:

    // 当前能量
    int energy_ = 0;
};

class Battle
{
public:

    // 创建战斗并保存随机种子
    explicit Battle(unsigned int seed = 0)
        : battleSeed_(seed), powerRng_(seed), relicRng_(seed ^ 0x9e3779b9u),
          chainRng_(seed ^ 0x85ebca6bu), damageRng_(seed ^ 0xc2b2ae35u),
          enemyRng_(seed ^ 0x27d4eb2fu)
    {
    }

    // 适配器为同一个成功请求设置统一版本；非法请求不产生日志。
    void setEventRevision(std::uint64_t revision) { eventRevision_ = revision; }
    const BattleEventLog& getEventLog() const { return eventLog_; }
    bool eventLogExhausted() const { return eventLog_.exhausted(); }

    // 获取当前战斗阶段
    BattlePhase getPhase() const
    {
        return phase_;
    }

    // 获取当前回合数
    int getTurn() const
    {
        return turn_;
    }

    // 判断战斗是否已经结束
    bool isFinished() const
    {
        return phase_ == BattlePhase::Victory ||
            phase_ == BattlePhase::Defeat;
    }

    // Shared intent contract for content loading, battle creation and wire adapters.
    // Keep one semantic validator so an intent cannot pass one boundary and fail another.
    static bool isValidEnemyIntent(const CoreEnemyIntent& intent) {
        return isValidIntent(intent);
    }

    // 纯判定函数：双方同时死亡时优先判负
    static std::optional<BattlePhase> decideOutcome(
        bool anyPlayerAlive, bool anyEnemyAlive)
    {
        if (!anyPlayerAlive) return BattlePhase::Defeat;
        if (!anyEnemyAlive) return BattlePhase::Victory;
        return std::nullopt;
    }

    // 只在战斗结束后提供结果；重复查询不会改变战斗状态
    std::optional<CoreBattleOutcome> getOutcome() const
    {
        if (!isFinished()) return std::nullopt;

        CoreBattleOutcome result;
        result.won = phase_ == BattlePhase::Victory;
        for (const auto& player : players_)
        {
            int hp = player.unit.getHp();
            if (result.won && players_.size() == 2 && hp == 0)
            {
                // 战后复活：整数除法向下取整，至少 1 HP
                hp = (std::max)(1, player.unit.getMaxHp() / 2);
            }
            result.playerHp.push_back(hp);
        }
        return result;
    }

    // 计算最终伤害
    static int calculateDamage(
        int baseDamage,
        const Combatant& attacker,
        const Combatant& defender,
        double damageMultiplier = 1.0)
    {
        // 第一阶段：基础伤害加上力量
        double damage = baseDamage
            + attacker.getStatus(StatusType::Strength);

        // 第二阶段：攻击方虚弱修正
        if (attacker.getStatus(StatusType::Weak) > 0)
        {
            damage *= 0.75;
        }

        // 第三阶段：防守方脆弱修正
        if (defender.getStatus(StatusType::Vulnerable) > 0)
        {
            damage *= 1.5;
        }

        // 第四阶段：额外伤害倍率
        damage *= damageMultiplier;

        // Clamp before converting to int: floating-to-integer conversion
        // outside the representable range is undefined behavior.
        if (std::isnan(damage)) return 0;
        if (!std::isfinite(damage) || damage >=
            static_cast<double>((std::numeric_limits<int>::max)()))
        {
            return damage < 0.0 ? 0 : (std::numeric_limits<int>::max)();
        }
        if (damage <= 0.0) return 0;

        // Preserve the established floor rule for ordinary damage values.
        return static_cast<int>(std::floor(damage));
    }

    // Check whether a non-zero, battle-wide card-instance range fits.
    // Unlike Deck's local initializer, Battle must also preserve the exhausted
    // state without wrapping its next-ID cursor back to zero.
    static bool canAllocateInstanceRange(CardInstanceId first, std::size_t count)
    {
        if (first == 0) return false;
        const CardInstanceId maxId =
            (std::numeric_limits<CardInstanceId>::max)();
        const CardInstanceId available = maxId - first + 1;
        return static_cast<std::uint64_t>(count) <= available;
    }

    // 添加玩家：默认满血
    bool addPlayer(int maxHp, const std::vector<Card>& initialDeck)
    {
        return addPlayer(maxHp, maxHp, initialDeck);
    }

    // 添加玩家：继承冒险剩余生命
    bool addPlayer(int maxHp, int currentHp,
        const std::vector<Card>& initialDeck)
    {
        if (phase_ != BattlePhase::NotStarted || startupHooksRunning_)
        {
            return false;
        }

        if (players_.size() >= 2 || maxHp <= 0 || maxHp > 1000000 ||
            currentHp <= 0 || currentHp > maxHp || initialDeck.size() > 128)
        {
            return false;
        }

        // Zero is reserved as an invalid instance ID. Once the final valid ID
        // is allocated, never advance the cursor through unsigned wraparound.
        if (!initialDeck.empty() &&
            (instanceIdsExhausted_ ||
             !canAllocateInstanceRange(nextInstanceId_, initialDeck.size())))
        {
            return false;
        }

        unsigned int seed = battleSeed_
            + static_cast<unsigned int>(players_.size());

        players_.emplace_back(maxHp, currentHp,
            initialDeck, seed, nextInstanceId_);

        if (!initialDeck.empty())
        {
            const CardInstanceId maxId =
                (std::numeric_limits<CardInstanceId>::max)();
            const CardInstanceId available = maxId - nextInstanceId_ + 1;
            if (static_cast<std::uint64_t>(initialDeck.size()) == available)
            {
                instanceIdsExhausted_ = true;
            }
            else
            {
                nextInstanceId_ +=
                    static_cast<CardInstanceId>(initialDeck.size());
            }
        }

        return true;
    }

    // 每名玩家独立配置。正式莱恩利使用 0.6、3；默认不连锁。
    bool configureChainCast(int playerIndex, double chance, int maxChain)
    {
        if (phase_ != BattlePhase::NotStarted || startupHooksRunning_ ||
            playerIndex < 0 || playerIndex >= getPlayerCount() || !std::isfinite(chance) ||
            chance < 0.0 || chance > 1.0 || maxChain < 0 || maxChain > 3)
            return false;
        players_[playerIndex].chainCastChance = chance;
        players_[playerIndex].maxChain = maxChain;
        return true;
    }

    // 只能在开战前装备遗物；同一玩家不得重复持有同一遗物。
    bool addRelic(int playerIndex, const std::string& id)
    {
        if (phase_ != BattlePhase::NotStarted || startupHooksRunning_ ||
            playerIndex < 0 || playerIndex >= getPlayerCount()) return false;
        return addRelic(playerIndex, makeRelic(id));
    }

    // 支持内容工厂以外的自定义遗物；仍统一执行容量、ID及重复校验。
    bool addRelic(int playerIndex, std::unique_ptr<Relic> candidate)
    {
        if (phase_ != BattlePhase::NotStarted || startupHooksRunning_ ||
            playerIndex < 0 || playerIndex >= getPlayerCount() || !candidate)
            return false;
        const std::string candidateId = candidate->id();
        if (candidateId.empty() || candidateId.size() > 64) return false;
        auto& relics = players_[playerIndex].relics;
        if (relics.size() >= 16) return false;
        for (const auto& relic : relics)
            if (relic && relic->id() == candidateId) return false;
        relics.push_back(std::move(candidate));
        return true;
    }

    // 兼容原有测试：未配置意图的敌人不主动行动
    bool addEnemy(std::unique_ptr<Combatant> enemy)
    {
        return addEnemy(std::move(enemy), {CoreEnemyIntent{}});
    }

    // 正常测试战斗：传入非空、已确定数值的意图循环
    bool addEnemy(std::unique_ptr<Combatant> enemy,
                  std::vector<CoreEnemyIntent> pattern)
    {
        if (phase_ != BattlePhase::NotStarted || startupHooksRunning_ ||
            enemies_.size() >= 4 || !enemy || !enemy->isAlive() || enemy->getMaxHp() > 1000000 ||
            pattern.empty() || pattern.size() > 64)
        {
            return false;
        }
        for (const auto& intent : pattern)
        {
            if (!isValidIntent(intent)) return false;
        }
        EnemySlot slot;
        slot.unit = std::move(enemy);
        slot.pattern = std::move(pattern);
        enemies_.push_back(std::move(slot));
        return true;
    }

    // 双人生命倍率 1.8，按 D 当前协议向上取整；不改变攻击力或护盾。
    static std::optional<int> coopEnemyHp(int hp) {
        if (hp <= 0) return std::nullopt;
        const long long scaled = (9LL * hp + 4) / 5;
        if (scaled > (std::numeric_limits<int>::max)()) return std::nullopt;
        return static_cast<int>(scaled);
    }

    // 规则基准敌人；maxHp=0 采用默认生命，正数允许内容模块指定生命。
    bool addRuleEnemy(CoreEnemyKind kind, int maxHp = 0, bool coopScale = false)
    {
        if (phase_ != BattlePhase::NotStarted || startupHooksRunning_ ||
            enemies_.size() >= 4 || maxHp < 0 || maxHp > 1000000 ||
            (coopScale && getPlayerCount() != 2)) return false;
        switch (kind) {
        case CoreEnemyKind::RockBeast:
        case CoreEnemyKind::SkeletonMage:
        case CoreEnemyKind::Slime:
        case CoreEnemyKind::Gatekeeper:
            break;
        default:
            return false;
        }

        EnemySlot slot;
        slot.kind = kind;
        if (ruleEnemyProvider().load) {
            if (!ruleEnemyProvider().load(ruleEnemyProvider().context, kind, slot)) return false;
        } else {
            CoreEnemyIntent curse;
            curse.kind = CoreIntentKind::Debuff;
            curse.status = StatusType::Strength;
            curse.stacks = -2;
            CoreEnemyIntent roar;
            roar.kind = CoreIntentKind::Buff;
            roar.stacks = 2;
            CoreEnemyIntent corrosion;
            corrosion.kind = CoreIntentKind::Debuff;
            corrosion.shieldLoss = 6;
            int hp = maxHp;
            switch (kind)
            {
            case CoreEnemyKind::RockBeast:
                if (!hp) hp = 40;
                slot.pattern = {attackIntent(9), roar};
                for (auto& intent : slot.pattern)
                    if (intent.kind == CoreIntentKind::Attack) {
                        intent.damageMin = 9; intent.damageMax = 13;
                    }
                slot.maxRoars = 2;
                slot.roarFallback = attackIntent(9);
                slot.roarFallback.damageMin = 9;
                slot.roarFallback.damageMax = 13;
                slot.burrowAtPercent = 30;
                slot.burrowIntent.kind = CoreIntentKind::Burrow;
                slot.burrowIntent.block = 8;
                slot.burrowText = "岩甲兽准备遁地";
                break;
            case CoreEnemyKind::SkeletonMage:
                if (!hp) hp = 24;
                curse.stacksMin = -2; curse.stacksMax = -1;
                slot.pattern = {curse, attackIntent(8), defendIntent(8), attackIntent(8)};
                slot.pattern[2].blockMin = 8; slot.pattern[2].blockMax = 11;
                break;
            case CoreEnemyKind::Slime:
                if (!hp) hp = 17;
                slot.maxHpMax = maxHp ? 0 : 18;
                slot.pattern = {attackIntent(3, 2), attackIntent(3, 2), defendIntent(6),
                                attackIntent(3, 2), corrosion};
                slot.pattern[2].blockMin = 6; slot.pattern[2].blockMax = 9;
                break;
            case CoreEnemyKind::Gatekeeper:
                if (!hp) hp = 120;
                slot.pattern = {attackIntent(10), defendIntent(12), attackIntent(10), curse};
                slot.stunAtPercent = 50;
                slot.stunIntent.kind = CoreIntentKind::Stunned;
                slot.stunText = "首领进入眩晕";
                {
                    CoreEnemyIntent heavy = attackIntent(18);
                    heavy.status = StatusType::Vulnerable;
                    heavy.stacks = 2;
                    slot.phaseTwoPattern = {attackIntent(10), heavy, defendIntent(12),
                                            attackIntent(10), heavy, curse};
                }
                break;
            default: return false;
            }
            slot.unit = std::make_unique<Combatant>(hp);
        }

        const int wireCap = 1000000;
        const bool hasRockMechanic = slot.maxRoars > 0 ||
            slot.roarFallback.kind != CoreIntentKind::Unknown ||
            slot.burrowAtPercent > 0 || slot.burrowIntent.kind != CoreIntentKind::Unknown ||
            !slot.burrowText.empty();
        const bool hasBossMechanic = slot.stunAtPercent > 0 ||
            slot.stunIntent.kind != CoreIntentKind::Unknown ||
            !slot.stunText.empty() || !slot.phaseTwoPattern.empty();
        if (slot.kind != kind || !slot.unit || !slot.unit->isAlive() ||
            slot.pattern.empty() || slot.pattern.size() > 64 ||
            slot.phaseTwoPattern.size() > 64 ||
            !isValidIntent(slot.roarFallback) ||
            !isValidIntent(slot.burrowIntent) ||
            !isValidIntent(slot.stunIntent) ||
            (hasRockMechanic && kind != CoreEnemyKind::RockBeast) ||
            (hasBossMechanic && kind != CoreEnemyKind::Gatekeeper) ||
            (kind == CoreEnemyKind::RockBeast &&
                (slot.roarFallback.kind != CoreIntentKind::Attack ||
                 slot.burrowAtPercent <= 0)) ||
            (kind == CoreEnemyKind::Gatekeeper &&
                (slot.stunAtPercent <= 0 || slot.phaseTwoPattern.empty())) ||
            slot.unit->getMaxHp() > wireCap || maxHp > wireCap ||
            slot.maxHpMax < 0 || slot.maxHpMax > wireCap ||
            (slot.maxHpMax > 0 && slot.maxHpMax < slot.unit->getMaxHp()) ||
            slot.maxRoars < 0 || slot.maxRoars > wireCap ||
            slot.burrowAtPercent < 0 || slot.burrowAtPercent > 100 ||
            slot.stunAtPercent < 0 || slot.stunAtPercent > 100 ||
            slot.burrowText.size() > 256 || slot.stunText.size() > 256)
            return false;
        for (const auto& intent : slot.pattern)
            if (!isValidIntent(intent)) return false;
        if (slot.maxRoars > 0 &&
            (slot.roarFallback.kind != CoreIntentKind::Attack ||
             !isValidIntent(slot.roarFallback))) return false;
        if (slot.burrowAtPercent > 0 &&
            (slot.burrowIntent.kind != CoreIntentKind::Burrow ||
             !isValidIntent(slot.burrowIntent) || slot.burrowText.empty())) return false;
        if (slot.stunAtPercent > 0 &&
            (slot.stunIntent.kind != CoreIntentKind::Stunned ||
             !isValidIntent(slot.stunIntent) || slot.stunText.empty())) return false;
        for (const auto& intent : slot.phaseTwoPattern)
            if (!isValidIntent(intent)) return false;
        int hp = slot.unit->getMaxHp();
        if (maxHp) hp = maxHp;
        else if (slot.maxHpMax > hp) hp = rollEnemy(hp, slot.maxHpMax);
        if (coopScale) {
            const auto scaled = coopEnemyHp(hp);
            if (!scaled) return false;
            hp = *scaled;
        }
        // Cooperative scaling must not escape the same content/wire limit.
        if (hp <= 0 || hp > wireCap) return false;
        if (hp != slot.unit->getMaxHp()) slot.unit = std::make_unique<Combatant>(hp);
        enemies_.push_back(std::move(slot));
        return true;
    }

    // 返回当前已经决定的意图，不重新随机；死亡敌人没有意图
    std::optional<CoreEnemyIntent> getEnemyIntent(int index) const
    {
        const EnemySlot& enemy = enemies_.at(index);
        if (phase_ == BattlePhase::NotStarted || isFinished() ||
            !enemy.unit->isAlive()) return std::nullopt;
        return enemy.currentIntent;
    }

    // 获取玩家数量
    int getPlayerCount() const
    {
        return static_cast<int>(players_.size());
    }

    // 获取敌人数量
    int getEnemyCount() const
    {
        return static_cast<int>(enemies_.size());
    }

    // 获取当前行动玩家下标
    int getCurrentPlayerIndex() const
    {
        return currentPlayerIndex_;
    }

    // 获取指定玩家
    const BattlePlayer& getPlayer(int index) const
    {
        return players_.at(index);
    }

    // 获取指定敌人
    const Combatant& getEnemy(int index) const
    {
        return *enemies_.at(index).unit;
    }

    // 正式开始战斗
    bool startBattle()
    {
        // 防止重复启动战斗
        if (phase_ != BattlePhase::NotStarted || startupHooksRunning_)
        {
            return false;
        }

        // 必须存在玩家和敌人
        if (players_.empty() || enemies_.empty())
        {
            return false;
        }

        // Lock roster/configuration mutation while startup hooks execute.
        // The guard also releases the lock if a user-defined hook throws.
        startupHooksRunning_ = true;
        struct StartupHookGuard {
            bool& active;
            ~StartupHookGuard() { active = false; }
        } startupHookGuard{startupHooksRunning_};

        turn_ = 1;
        // 遗物按获得顺序触发，然后触发已有能力。
        for (auto& player : players_)
            if (player.unit.isAlive())
                for (Relic* relic : snapshotHooks(player.relics))
                    relic->onBattleStart(*this, player);

        // 触发战斗开始钩子（目前能力均由出牌获得）
        for (auto& player : players_)
            if (player.unit.isAlive())
                for (Power* power : snapshotHooks(player.powers))
                    power->onBattleStart(*this, player.unit);

        // 战斗开始确定数值，之后查询不消耗随机数。
        for (auto& enemy : enemies_) refreshEnemyIntent(enemy);

        // 进入第一个完整回合
        turn_ = 1;

        // 寻找第一名能够行动的玩家
        for (int i = 0; i < getPlayerCount(); ++i)
        {
            if (startPlayerTurn(i))
            {
                return true;
            }
        }

        // 如果所有玩家都无法行动，则战斗失败
        phase_ = BattlePhase::Defeat;
        currentPlayerIndex_ = -1;
        emit(CoreEventKind::Defeat, -1, -1, 0, -1, -1, "战斗失败");

        return true;
    }

    // 玩家打出一张卡牌
    PlayCardResult playCard(int playerIndex,
                            int handIndex,
                            int targetIndex = -1)
    {
        // 1-3. 检查战斗阶段、玩家和回合归属
        PlayCardResult result = validateActor(playerIndex);
        if (result != PlayCardResult::Success)
        {
            return result;
        }
        BattlePlayer& player = players_[playerIndex];

        // 4. 检查手牌下标并复制卡牌定义
        if (handIndex < 0 || handIndex >= player.deck.getHandCount())
        {
            return PlayCardResult::InvalidCard;
        }
        Card card = player.deck.getHand()[handIndex].card;

        // 5. 检查费用是否合法
        if (card.cost < 0)
        {
            return PlayCardResult::InvalidCost;
        }

        // 6. 检查能量
        if (!player.canAfford(card.cost))
        {
            return PlayCardResult::NotEnoughEnergy;
        }

        // 7. 检查目标
        if (!isValidTarget(card, targetIndex))
        {
            return PlayCardResult::InvalidTarget;
        }

        // 所有卡牌效果必须在扣能量前完成校验
        if (!canResolveCard(card))
        {
            return PlayCardResult::UnsupportedCard;
        }

        // ======== 所有校验均已通过 ========
        // 8. 将卡牌从手牌移入暂存位置
        if (!player.deck.beginPlay(handIndex))
        {
            return PlayCardResult::InvalidPhase;
        }

        // 9. 扣除能量
        player.spendEnergy(card.cost);
        emit(CoreEventKind::CardPlayed, unitId(player.unit), cardTargetId(player, card, targetIndex),
             card.cost, -1, -1, "打出：" + card.name, card.id + "；消耗能量 " + std::to_string(card.cost));

        // 首次结算一定发生；仅技能牌可额外结算，始终只扣一次能量。
        resolveOnce(player, card, targetIndex);
        if (card.type == CardType::Skill && player.effectiveChainChance() > 0.0)
        {
            for (int chain = 0; chain < player.maxChain; ++chain)
            {
                // 先检查存活与目标，再掷连锁概率；死亡不再消耗随机数。
                if (!player.unit.isAlive() || !hasLivingEnemy() ||
                    !isValidTarget(card, targetIndex))
                    break;
                std::bernoulli_distribution roll(player.effectiveChainChance());
                if (!roll(chainRng_)) break;
                emit(CoreEventKind::ChainCast, unitId(player.unit), cardTargetId(player, card, targetIndex),
                     chain + 1, -1, -1, "连锁施法：" + card.name);
                resolveOnce(player, card, targetIndex);
            }
        }

        // 整个连锁期间保留暂存卡，防止抽牌效果抽回自身。
        player.deck.finishPlay();
        checkBattleOutcome();
        return PlayCardResult::Success;
    }

    // 根据卡牌实例编号出牌（供适配器调用）
    PlayCardResult playCardByInstance(int playerIndex,
        CardInstanceId instance, int targetIndex = -1)
    {
        PlayCardResult result = validateActor(playerIndex);
        if (result != PlayCardResult::Success)
        {
            return result;
        }

        int handIndex = players_[playerIndex].deck.findHandIndex(instance);
        if (handIndex == -1)
        {
            return PlayCardResult::InvalidCard;
        }

        return playCard(playerIndex, handIndex, targetIndex);
    }

    // 结束指定玩家的子回合
    // 复用行动校验结果，便于适配器统一转换错误码
    PlayCardResult endTurn(int playerIndex)
    {
        PlayCardResult result = validateActor(playerIndex);
        if (result != PlayCardResult::Success)
        {
            return result;
        }

        BattlePlayer& player = players_[playerIndex];
        if (player.deck.isResolving())
        {
            return PlayCardResult::InvalidPhase;
        }

        // 剩余手牌全部弃掉，包括未使用的能力牌
        player.deck.discardHand();
        emit(CoreEventKind::TurnEnd, unitId(player.unit), -1, 0, -1, -1, "玩家回合结束");

        // 每个存活玩家结束自己的子回合时触发其遗物一次。
        for (Relic* relic : snapshotHooks(player.relics))
            relic->onTurnEnd(*this, player);
        // 结束子回合时触发能力，护盾保留至敌人行动。
        for (Power* power : snapshotHooks(player.powers))
            power->onTurnEnd(*this, player.unit);
        player.clearEnergy();

        // 当前子回合已经结束，暂时没有玩家可以操作
        currentPlayerIndex_ = -1;
        phase_ = BattlePhase::EnemyTurn;
        checkBattleOutcome();
        if (isFinished())
        {
            return PlayCardResult::Success;
        }

        // 寻找后续能够行动的玩家（死亡或中毒致死则跳过）
        for (int i = playerIndex + 1; i < getPlayerCount(); ++i)
        {
            if (startPlayerTurn(i))
            {
                return PlayCardResult::Success;
            }
            checkBattleOutcome();
            if (isFinished())
            {
                return PlayCardResult::Success;
            }
        }

        // 没有后续玩家，保持 EnemyTurn；由房主/适配器调用 resolveEnemyTurn
        return PlayCardResult::Success;
    }

    // 完整执行敌人阶段，并自动开启下一轮；仅允许在 EnemyTurn 调用
    bool resolveEnemyTurn()
    {
        if (phase_ != BattlePhase::EnemyTurn) return false;
        checkBattleOutcome();
        if (isFinished()) return true;

        for (auto& enemy : enemies_)
        {
            if (!enemy.unit->isAlive()) continue;

            // 暂定敌人的自身回合开始也遵循清临时盾、结算中毒
            emit(CoreEventKind::TurnStart, unitId(*enemy.unit), -1, 0, -1, -1, "敌人行动开始");
            changeBlock(*enemy.unit, 0, false, -1);
            tickPoison(*enemy.unit);
            updateSpecialIntent(enemy);
            checkBattleOutcome();
            if (isFinished()) return true;
            if (!enemy.unit->isAlive()) continue;

            const auto executed = enemy.currentIntent.kind;
            executeEnemyIntent(enemy);
            emit(CoreEventKind::TurnEnd, unitId(*enemy.unit), -1, 0, -1, -1, "敌人行动结束");
            // 数据配置的眩晕结束才切换下半场；遁地插入不消耗循环位置。
            if (executed == CoreIntentKind::Stunned)
            {
                enemy.stunPending = false;
                if (!enemy.phaseTwoPattern.empty())
                {
                    enemy.pattern = enemy.phaseTwoPattern;
                    enemy.intentIndex = 0;
                }
                else
                    enemy.intentIndex = (enemy.intentIndex + 1) % enemy.pattern.size();
            }
            else if (executed == CoreIntentKind::Burrow && enemy.burrowPending)
            {
                // A threshold-triggered burrow is an inserted action and does
                // not consume the ordinary pattern position.
                enemy.burrowPending = false;
            }
            else
                enemy.intentIndex = (enemy.intentIndex + 1) % enemy.pattern.size();
            refreshEnemyIntent(enemy);
            checkBattleOutcome();
            if (isFinished()) return true;
        }

        // 一个完整回合只清理一次状态
        for (auto& player : players_)
            if (player.unit.isAlive()) decayStatuses(player.unit);
        for (auto& enemy : enemies_)
            if (enemy.unit->isAlive()) decayStatuses(*enemy.unit);

        // Turn is serialized as a signed int. Saturate instead of wrapping
        // the authoritative snapshot to a negative round after extreme uptime.
        if (turn_ < (std::numeric_limits<int>::max)()) ++turn_;
        for (int i = 0; i < getPlayerCount(); ++i)
        {
            if (startPlayerTurn(i)) return true;
            checkBattleOutcome();
            if (isFinished()) return true;
        }
        // 无存活行动者：防御性检查
        checkBattleOutcome();
        return true;
    }

private:

    static CoreEnemyIntent attackIntent(int damage, int hits = 1)
    {
        CoreEnemyIntent i; i.kind = CoreIntentKind::Attack;
        i.damage = damage; i.hits = hits; return i;
    }
    static CoreEnemyIntent defendIntent(int block)
    {
        CoreEnemyIntent i; i.kind = CoreIntentKind::Defend;
        i.block = block; return i;
    }
    int rollEnemy(int low, int high)
    {
        std::uniform_int_distribution<int> roll(low, high);
        return roll(enemyRng_);
    }
    // 阈值变化只替换特殊意图，不重抽普通随机数值。
    void updateSpecialIntent(EnemySlot& enemy)
    {
        if (!enemy.unit->isAlive()) return;
        if (enemy.burrowAtPercent > 0 && !enemy.hasBurrowed &&
            100LL * enemy.unit->getHp() <=
                static_cast<long long>(enemy.burrowAtPercent) * enemy.unit->getMaxHp())
        {
            enemy.hasBurrowed = true;
            enemy.burrowPending = true;
            emit(CoreEventKind::System, unitId(*enemy.unit), -1, 0, -1, -1, enemy.burrowText);
        }
        if (enemy.stunAtPercent > 0 && !enemy.hasStunned &&
            100LL * enemy.unit->getHp() <=
                static_cast<long long>(enemy.stunAtPercent) * enemy.unit->getMaxHp())
        {
            enemy.hasStunned = true;
            enemy.stunPending = true;
            emit(CoreEventKind::System, unitId(*enemy.unit), -1, 0, -1, -1, enemy.stunText);
        }

        // Stun has priority because it changes the enemy's phase. A burrow
        // crossed by the same hit remains queued and is selected after stun.
        if (enemy.stunPending) enemy.currentIntent = enemy.stunIntent;
        else if (enemy.burrowPending) enemy.currentIntent = enemy.burrowIntent;
    }
    void refreshEnemyIntent(EnemySlot& enemy)
    {
        if (!enemy.unit->isAlive()) return;
        auto i = enemy.pattern[enemy.intentIndex];
        if (enemy.maxRoars > 0 && i.kind == CoreIntentKind::Buff &&
            (enemy.roarCount >= enemy.maxRoars ||
             enemy.unit->getStatus(StatusType::Strength) >= i.strengthCap))
            i = enemy.roarFallback;
        if (i.damageMin >= 0) i.damage = rollEnemy(i.damageMin, i.damageMax);
        if (i.blockMin >= 0) i.block = rollEnemy(i.blockMin, i.blockMax);
        if (i.stacksMin != i.stacksMax)
            i.stacks = rollEnemy(i.stacksMin, i.stacksMax);
        enemy.currentIntent = i;
        updateSpecialIntent(enemy);
    }
    // 所有敌方伤害入口统一通知阈值，包含遗物、能力与随机伤害。
    int unitId(const Combatant& unit) const {
        for (int i = 0; i < getPlayerCount(); ++i)
            if (&players_[i].unit == &unit) return i == 0 ? 0 : getEnemyCount() + i;
        for (int i = 0; i < getEnemyCount(); ++i)
            if (enemies_[i].unit.get() == &unit) return i + 1;
        return -1;
    }
    int cardTargetId(const BattlePlayer& player, const Card& card, int index) const {
        if (card.target == TargetType::Self) return unitId(player.unit);
        return card.target == TargetType::Enemy ? index + 1 : -1;
    }
    void emit(CoreEventKind kind, int actor, int target, int value, int before, int after,
              std::string text, std::string detail = {}) {
        CoreBattleEvent e;
        e.kind = kind; e.turn = turn_; e.actor = actor; e.target = target;
        e.value = value; e.before = before; e.after = after;
        e.text = std::move(text); e.detail = std::move(detail); e.revision = eventRevision_;
        eventLog_.push(std::move(e));
    }
    static std::string statusKey(StatusType type) {
        switch (type) {
        case StatusType::Poison: return "poison";
        case StatusType::Strength: return "strength";
        case StatusType::Weak: return "weak";
        case StatusType::Vulnerable: return "vulnerable";
        } return {};
    }
    void blockEvent(Combatant& target, int actor, int before, int after, bool persistent) {
        if (before != after) emit(CoreEventKind::Block, actor, unitId(target), after-before,
            before, after, persistent ? "持久护盾变化" : "临时护盾变化", persistent ? "persistentBlock" : "block");
    }
    void changeBlock(Combatant& target, int amount, bool add, int actor, bool persistent = false) {
        int before = persistent ? target.getPersistentBlock() : target.getBlock();
        if (persistent) target.addPersistentBlock(amount);
        else if (add) target.addBlock(amount);
        else { target.clearBlock(); target.addBlock(amount); }
        blockEvent(target, actor, before, persistent ? target.getPersistentBlock() : target.getBlock(), persistent);
    }
    void statusEvent(Combatant& target, StatusType type, int before, int actor, CoreEventKind kind) {
        int after = target.getStatus(type);
        if (before != after) emit(kind, actor, unitId(target), after-before, before, after,
            "状态变化：" + statusKey(type), statusKey(type));
    }
    void applyStatus(Combatant& target, StatusType type, int amount, int actor) {
        int before = target.getStatus(type); target.addStatus(type, amount);
        statusEvent(target, type, before, actor, CoreEventKind::StatusApplied);
    }
    void deathEvent(Combatant& target, int before, int actor) {
        if (before > 0 && !target.isAlive()) emit(CoreEventKind::Death, actor, unitId(target), 0, before, 0, "单位死亡");
    }
    void tickPoison(Combatant& target) {
        int before = target.getHp(), stacks = target.getStatus(StatusType::Poison);
        target.applyPoison();
        if (stacks > 0) emit(CoreEventKind::Damage, -1, unitId(target), before-target.getHp(),
            before, target.getHp(), "中毒扣血", "poison; 绕过护盾; 层数 " + std::to_string(stacks));
        statusEvent(target, StatusType::Poison, stacks, -1, CoreEventKind::StatusTick);
        deathEvent(target, before, -1);
    }
    void decayStatuses(Combatant& target) {
        int w = target.getStatus(StatusType::Weak), v = target.getStatus(StatusType::Vulnerable);
        target.reduceTurnEndStatuses();
        statusEvent(target, StatusType::Weak, w, -1, CoreEventKind::StatusTick);
        statusEvent(target, StatusType::Vulnerable, v, -1, CoreEventKind::StatusTick);
    }
    void formulaDamage(int base, const Combatant& attacker, Combatant& target, double multiplier = 1.0) {
        int damage = calculateDamage(base, attacker, target, multiplier);
        std::ostringstream detail;
        detail << "floor((" << base << " + " << attacker.getStatus(StatusType::Strength) << ") * "
               << (attacker.getStatus(StatusType::Weak)>0 ? 0.75 : 1.0) << " * "
               << (target.getStatus(StatusType::Vulnerable)>0 ? 1.5 : 1.0) << " * " << multiplier
               << ") => " << damage << " (扣盾前)";
        dealUnitDamage(target, damage, unitId(attacker), detail.str());
    }
    void dealUnitDamage(Combatant& target, int damage, int actor = -1, std::string detail = {})
    {
        int hp = target.getHp(), block = target.getBlock(), persistent = target.getPersistentBlock();
        target.takeDamage(damage);
        blockEvent(target, actor, block, target.getBlock(), false);
        blockEvent(target, actor, persistent, target.getPersistentBlock(), true);
        emit(CoreEventKind::Damage, actor, unitId(target), hp-target.getHp(), hp, target.getHp(),
            "生命伤害", detail.empty() ? "固定伤害 " + std::to_string(damage) : std::move(detail));
        deathEvent(target, hp, actor);
        for (auto& enemy : enemies_)
            if (enemy.unit.get() == &target) { updateSpecialIntent(enemy); break; }
    }

    // 所有意图来源共用的语义、数值及随机区间校验
    static bool isValidIntent(const CoreEnemyIntent& intent)
    {
        // Keep every intent source inside the same bounded domain. In
        // particular, uniform_int_distribution requires an ordered range.
        const int cap = 1000000;
        const bool validStatus = intent.status == StatusType::Strength ||
            intent.status == StatusType::Weak || intent.status == StatusType::Vulnerable ||
            intent.status == StatusType::Poison;
        const bool signedStrength = intent.kind == CoreIntentKind::Debuff &&
            intent.status == StatusType::Strength;
        const int minStacks = signedStrength ? -cap : 0;
        const auto validRange = [cap](int low, int high, int minimum) {
            return (low == -1 && high == -1) ||
                (low >= minimum && high >= low && high <= cap);
        };
        if (!validStatus || intent.damage < 0 || intent.damage > cap ||
            intent.hits < 0 || intent.hits > 100 ||
            intent.block < 0 || intent.block > cap ||
            intent.stacks < minStacks || intent.stacks > cap ||
            intent.shieldLoss < 0 || intent.shieldLoss > cap ||
            intent.strengthCap < 0 || intent.strengthCap > cap ||
            !validRange(intent.damageMin, intent.damageMax, 0) ||
            !validRange(intent.blockMin, intent.blockMax, 0) ||
            !validRange(intent.stacksMin, intent.stacksMax, minStacks))
            return false;
        if (intent.damageMin >= 0 &&
            (intent.damage < intent.damageMin || intent.damage > intent.damageMax)) return false;
        if (intent.blockMin >= 0 &&
            (intent.block < intent.blockMin || intent.block > intent.blockMax)) return false;
        if (intent.stacksMin != -1 &&
            (intent.stacks < intent.stacksMin || intent.stacks > intent.stacksMax)) return false;

        const bool noDamage = intent.damage == 0 && intent.hits == 1 &&
            intent.damageMin == -1 && intent.damageMax == -1;
        const bool noBlock = intent.block == 0 &&
            intent.blockMin == -1 && intent.blockMax == -1;
        const bool noStacks = intent.stacks == 0 &&
            intent.stacksMin == -1 && intent.stacksMax == -1;
        const bool noStatus = intent.status == StatusType::Strength;
        const bool defaultStrengthCap = intent.strengthCap == 4;

        switch (intent.kind)
        {
        case CoreIntentKind::Attack:
            return intent.damage >= 0 && intent.hits > 0 &&
                intent.shieldLoss == 0 && noBlock && defaultStrengthCap &&
                ((intent.stacks > 0 || intent.stacksMin != -1)
                    ? intent.status == StatusType::Vulnerable
                    : noStatus);
        case CoreIntentKind::Defend:
            return noDamage && noStacks && noStatus && defaultStrengthCap &&
                intent.shieldLoss == 0;
        case CoreIntentKind::Buff:
            return noDamage && noBlock && intent.status == StatusType::Strength &&
                intent.shieldLoss == 0 && intent.stacks >= 0;
        case CoreIntentKind::Debuff:
            if (!noDamage || !noBlock || !defaultStrengthCap) return false;
            if (intent.shieldLoss != 0)
                return intent.shieldLoss > 0 && noStacks && noStatus;
            if (intent.status == StatusType::Strength)
                return intent.stacks <= 0 &&
                    (intent.stacksMin == -1 || intent.stacksMax <= 0);
            return (intent.status == StatusType::Weak ||
                    intent.status == StatusType::Vulnerable ||
                    intent.status == StatusType::Poison) && intent.stacks >= 0;
        case CoreIntentKind::Burrow:
            return noDamage && noStacks && noStatus && defaultStrengthCap &&
                intent.shieldLoss == 0;
        case CoreIntentKind::Stunned:
        case CoreIntentKind::Unknown:
            return noDamage && noBlock && noStacks && noStatus &&
                defaultStrengthCap && intent.shieldLoss == 0;
        default:
            return false;
        }
    }

    // 只执行已经显示的意图，不在执行时重新选择数值
    void executeEnemyIntent(EnemySlot& enemy)
    {
        const CoreEnemyIntent intent = enemy.currentIntent;
        switch (intent.kind)
        {
        case CoreIntentKind::Attack:
            // 每一段分别命中所有存活玩家，各自计算护盾
            for (int hit = 0; hit < intent.hits; ++hit)
            {
                bool anyoneAlive = false;
                for (auto& player : players_)
                {
                    if (!player.unit.isAlive()) continue;
                    formulaDamage(intent.damage, *enemy.unit, player.unit);
                    if (player.unit.isAlive()) anyoneAlive = true;
                }
                if (!anyoneAlive) break;
            }
            // 重击先造成伤害，再给幸存者施加脆弱。
            if (intent.stacks > 0)
                for (auto& player : players_)
                    if (player.unit.isAlive()) applyStatus(player.unit, intent.status, intent.stacks, unitId(*enemy.unit));
            break;
        case CoreIntentKind::Defend:
            changeBlock(*enemy.unit, intent.block, true, unitId(*enemy.unit));
            break;
        case CoreIntentKind::Buff:
        {
            if (enemy.maxRoars > 0) ++enemy.roarCount;
            // 力量增益有上限；不因达到上限而削减已有力量
            const int current = enemy.unit->getStatus(StatusType::Strength);
            const long long room = static_cast<long long>(intent.strengthCap) - current;
            if (room > 0)
                applyStatus(*enemy.unit, StatusType::Strength,
                    static_cast<int>((std::min)(room, static_cast<long long>(intent.stacks))), unitId(*enemy.unit));
            break;
        }
        case CoreIntentKind::Debuff:
            for (auto& player : players_)
                if (player.unit.isAlive())
                {
                    if (intent.shieldLoss > 0)
                    {
                        // 腐蚀不是伤害：只扣临时护盾，不改变 HP。
                        const int remaining = (std::max)(0, player.unit.getBlock() - intent.shieldLoss);
                        changeBlock(player.unit, remaining, false, unitId(*enemy.unit));
                    }
                    else applyStatus(player.unit, intent.status, intent.stacks, unitId(*enemy.unit));
                }
            break;
        case CoreIntentKind::Burrow:
            changeBlock(*enemy.unit, intent.block, true, unitId(*enemy.unit), true);
            break;
        case CoreIntentKind::Stunned:
        case CoreIntentKind::Unknown:
            break;
        }
    }

    // 共用的行动者校验，只读，不修改战斗状态
    PlayCardResult validateActor(int playerIndex) const
    {
        if (phase_ != BattlePhase::PlayerTurn)
        {
            return PlayCardResult::InvalidPhase;
        }
        if (playerIndex < 0 || playerIndex >= getPlayerCount())
        {
            return PlayCardResult::InvalidPlayer;
        }
        if (players_[playerIndex].unit.getHp() <= 0)
        {
            return PlayCardResult::InvalidPlayer;
        }
        if (playerIndex != currentPlayerIndex_)
        {
            return PlayCardResult::NotYourTurn;
        }
        return PlayCardResult::Success;
    }

    // 检查卡牌目标是否合法
    bool isValidTarget(const Card& card, int targetIndex) const
    {
        switch (card.target)
        {
        case TargetType::Enemy:
            if (targetIndex < 0 || targetIndex >= getEnemyCount())
            {
                return false;
            }
            return enemies_[targetIndex].unit->getHp() > 0;

        case TargetType::Self:
        case TargetType::None:
            return targetIndex == -1;

        case TargetType::AllEnemies:
            if (targetIndex != -1)
            {
                return false;
            }
            for (const auto& enemy : enemies_)
            {
                if (enemy.unit->getHp() > 0)
                {
                    return true;
                }
            }
            return false;

        default:
            return false;
        }
    }

    // 检查本阶段支持的卡牌及效果参数（不修改状态）
public:
    // 共用卡牌静态校验，适配器无需重复实现。
    static bool canResolveCard(const Card& card)
    {
        const int contentCap = 1000000;
        if (card.cost < 0 || card.cost > contentCap ||
            (card.type != CardType::Attack && card.type != CardType::Skill &&
             card.type != CardType::Power) || card.effects.empty() || card.effects.size() > 32)
        {
            return false;
        }

        if (card.target != TargetType::Self && card.target != TargetType::None &&
            card.target != TargetType::Enemy && card.target != TargetType::AllEnemies)
            return false;
        bool hasPower = false;
        const bool enemyTarget = card.target == TargetType::Enemy ||
            card.target == TargetType::AllEnemies;

        for (const CardEffect& effect : card.effects)
        {
            if (effect.value < -contentCap || effect.value > contentCap ||
                effect.lowHpDamage < 0 || effect.lowHpDamage > contentCap ||
                effect.times < 1 || effect.times > 100)
                return false;
            const bool defaultStatus = effect.status == StatusType::Strength;
            const bool noPowerId = effect.powerId.empty();
            const bool noLowHpDamage = effect.lowHpDamage == 0;
            switch (effect.kind)
            {
            case EffectKind::Damage:
                if (!enemyTarget || effect.value < 0 || !defaultStatus ||
                    !noPowerId || !noLowHpDamage)
                    return false;
                break;
            case EffectKind::ExecuteDamage:
                if (card.type != CardType::Attack || card.target != TargetType::Enemy ||
                    effect.value <= 0 || effect.lowHpDamage < effect.value || effect.times != 1 ||
                    !defaultStatus || !noPowerId)
                    return false;
                break;
            case EffectKind::DamageRandom:
                // 随机伤害是单段，value 为随机基础伤害上限。
                if (!enemyTarget || effect.value < 0 || effect.times != 1 ||
                    !defaultStatus || !noPowerId || !noLowHpDamage)
                    return false;
                break;
            case EffectKind::Poison:
                if (!enemyTarget || effect.value < 0 || effect.times != 1 ||
                    !defaultStatus || !noPowerId || !noLowHpDamage)
                    return false;
                break;
            case EffectKind::Block:
            case EffectKind::Draw:
            case EffectKind::GainEnergy:
                if (effect.value < 0 || effect.times != 1 ||
                    !defaultStatus || !noPowerId || !noLowHpDamage)
                    return false;
                break;
            case EffectKind::ApplyStatus:
                if (effect.times != 1 || !noPowerId || !noLowHpDamage)
                    return false;
                switch (effect.status)
                {
                case StatusType::Strength:
                    // 力量允许负数
                    break;
                case StatusType::Weak:
                case StatusType::Vulnerable:
                    if (effect.value < 0) return false;
                    break;
                default:
                    // 中毒使用独立的 Poison 效果
                    return false;
                }
                if (!enemyTarget && card.target != TargetType::Self)
                    return false;
                break;
            case EffectKind::AddPower:
                if (card.type != CardType::Power || card.target != TargetType::Self ||
                    effect.times != 1 || !defaultStatus || !noLowHpDamage ||
                    !isSupportedPower(effect.powerId, effect.value)) return false;
                hasPower = true;
                break;
            default:
                // 未知效果暂不支持
                return false;
            }
        }
        return card.type != CardType::Power || hasPower;
    }

private:
    // Hook callbacks may append newly acquired powers/relics through the
    // mutable BattlePlayer accessors. Snapshot stable pointees to avoid
    // invalidating the owning vector's iterators during a trigger pass.
    template <typename T>
    static std::vector<T*> snapshotHooks(
        const std::vector<std::unique_ptr<T>>& hooks)
    {
        std::vector<T*> snapshot;
        snapshot.reserve(hooks.size());
        for (const auto& hook : hooks)
            if (hook) snapshot.push_back(hook.get());
        return snapshot;
    }

    friend class ThousandBlades;
    friend class Metallicize;
    friend class BloodRage;
    friend class IronWallRelic;
    friend class VenomRelic;
    friend class EmberRelic;
    friend class StarPoker;
    friend class DataRelic;
    // 固定附加伤害：仍经过护盾，不重复套用攻击牌倍率。
    void dealPowerDamage(int amount, int actor)
    {
        std::vector<std::size_t> alive;
        for (std::size_t i = 0; i < enemies_.size(); ++i)
            if (enemies_[i].unit->isAlive()) alive.push_back(i);
        if (alive.empty()) return;
        std::uniform_int_distribution<std::size_t> pick(0, alive.size() - 1);
        dealUnitDamage(*enemies_[alive[pick(powerRng_)]].unit, amount, actor);
    }

    bool hasLivingEnemy() const
    {
        for (const auto& enemy : enemies_)
            if (enemy.unit->isAlive()) return true;
        return false;
    }

    // 一次完整结算：卡面顺序 + 遗物 + 能力。不得在这里扣费或移动牌堆。
    void resolveOnce(BattlePlayer& player, const Card& card, int targetIndex)
    {
        double multiplier = 1.0;
        for (const auto& relic : player.relics) {
            const double m = relic->cardDamageMultiplier(card);
            if (m != 1.0) emit(CoreEventKind::RelicTriggered, unitId(player.unit), -1,
                0, -1, -1, "老练手套触发", relic->id() + " x" + std::to_string(m));
            multiplier *= m;
        }
        for (const auto& effect : card.effects)
            resolveEffect(player, card.target, targetIndex, effect, multiplier);
        if (player.unit.isAlive())
            for (Relic* relic : snapshotHooks(player.relics))
                relic->onCardPlayed(*this, player, card, targetIndex);
        if (player.unit.isAlive())
            for (Power* power : snapshotHooks(player.powers))
                power->onCardPlayed(*this, player.unit, card);

    }

    // 对一个存活目标结算伤害或状态效果
    void resolveTargetEffect(const Combatant& attacker,
                             Combatant& target,
                             const CardEffect& effect, double multiplier)
    {
        if (!target.isAlive()) return;

        switch (effect.kind)
        {
        case EffectKind::Damage:
            for (int i = 0; i < effect.times && target.isAlive(); ++i)
            {
                formulaDamage(effect.value, attacker, target, multiplier);
            }
            break;
        case EffectKind::ExecuteDamage:
        {
            // 整数比较避免浮点误差和 int 乘法溢出；恰好30%不强化。
            const bool lowHp = 10LL * target.getHp() < 3LL * target.getMaxHp();
            const int base = lowHp ? effect.lowHpDamage : effect.value;
            formulaDamage(base, attacker, target, multiplier);
            break;
        }
        case EffectKind::DamageRandom:
        {
            // 暂定：随机基础伤害使用普通伤害公式，每次结算独立抽取。
            std::uniform_int_distribution<int> roll(0, effect.value);
            int base = roll(damageRng_);
            formulaDamage(base, attacker, target, multiplier);
            break;
        }
        case EffectKind::Poison:
            applyStatus(target, StatusType::Poison, effect.value, unitId(attacker));
            break;
        case EffectKind::ApplyStatus:
            applyStatus(target, effect.status, effect.value, unitId(attacker));
            break;
        default:
            break; // 其他效果由 resolveEffect 处理
        }
    }

    // 结算单个效果：自身资源与目标效果分开处理
    void resolveEffect(BattlePlayer& player, TargetType targetType,
                       int targetIndex, const CardEffect& effect, double multiplier)
    {
        switch (effect.kind)
        {
        case EffectKind::Block:
            changeBlock(player.unit, effect.value, true, unitId(player.unit));
            return;
        case EffectKind::Draw: {
            // The network snapshot contract caps a hand at ten cards. Enforce
            // that invariant in the core so oversized draw effects cannot make
            // a valid battle impossible to publish.
            const int room = (std::max)(0, 10 - player.deck.getHandCount());
            const int drawn = player.deck.drawCards((std::min)(effect.value, room));
            emit(CoreEventKind::System, unitId(player.unit), -1, drawn, -1, -1, "抽牌");
            return;
        }
        case EffectKind::GainEnergy: {
            const int gained = player.gainEnergy(effect.value);
            emit(CoreEventKind::System, unitId(player.unit), -1, gained, -1, -1, "获得能量");
            return;
        }
        case EffectKind::AddPower:
            player.powers.push_back(makePower(effect.powerId, effect.value));
            emit(CoreEventKind::PowerTriggered, unitId(player.unit), unitId(player.unit), effect.value, -1, -1, "获得能力", effect.powerId);
            return;
        case EffectKind::Damage:
        case EffectKind::ExecuteDamage:
        case EffectKind::DamageRandom:
        case EffectKind::Poison:
        case EffectKind::ApplyStatus:
            break; // 继续处理目标
        default:
            return; // 入口校验已拒绝未支持的效果
        }

        switch (targetType)
        {
        case TargetType::Self:
            resolveTargetEffect(player.unit, player.unit, effect, multiplier);
            break;
        case TargetType::Enemy:
            resolveTargetEffect(player.unit, *enemies_[targetIndex].unit, effect, multiplier);
            break;
        case TargetType::AllEnemies:
            for (auto& enemy : enemies_)
            {
                resolveTargetEffect(player.unit, *enemy.unit, effect, multiplier);
            }
            break;
        default:
            break;
        }
    }

    // 基础胜负检查：双方同时死亡时优先判负
    void checkBattleOutcome()
    {
        if (phase_ == BattlePhase::NotStarted || isFinished()) return;
        bool anyPlayerAlive = false;
        for (const auto& player : players_)
        {
            if (player.unit.isAlive()) anyPlayerAlive = true;
        }
        bool anyEnemyAlive = false;
        for (const auto& enemy : enemies_)
        {
            if (enemy.unit->isAlive()) anyEnemyAlive = true;
        }
        const auto outcome = decideOutcome(anyPlayerAlive, anyEnemyAlive);
        if (outcome)
        {
            phase_ = *outcome;
            currentPlayerIndex_ = -1;
            emit(phase_ == BattlePhase::Victory ? CoreEventKind::Victory : CoreEventKind::Defeat,
                 -1, -1, 0, -1, -1, phase_ == BattlePhase::Victory ? "战斗胜利" : "战斗失败");
        }
    }

    // 开始指定玩家的回合
    bool startPlayerTurn(int playerIndex)
    {
        // 检查玩家下标是否合法
        if (playerIndex < 0 ||
            playerIndex >= static_cast<int>(players_.size()))
        {
            return false;
        }

        // 获取当前玩家
        BattlePlayer& player = players_[playerIndex];

        // 已经死亡的玩家不能行动
        if (player.unit.getHp() <= 0)
        {
            return false;
        }

        // 1. Clear temporary block, except for Iron Wall's one-time opening shield.
        // The relic hook is evaluated per owner, so co-op players retain their own
        // opening shield until their second personal turn.
        emit(CoreEventKind::TurnStart, unitId(player.unit), -1, 0, -1, -1, "玩家回合开始");
        bool preserveOpeningBlock = false;
        for (Relic* relic : snapshotHooks(player.relics))
            if (relic->preserveOpeningBlockOnTurnStart()) preserveOpeningBlock = true;
        if (!preserveOpeningBlock) changeBlock(player.unit, 0, false, -1);

        // 2. 中毒扣血
        // 3. 中毒层数减1
        tickPoison(player.unit);

        // 检查是否因中毒死亡
        if (player.unit.getHp() <= 0)
        {
            return false;
        }

        // 4. 重置能量
        player.resetEnergy();
        emit(CoreEventKind::System, unitId(player.unit), -1, player.getEnergy(), -1, -1, "能量重置");

        // 5. 触发 onTurnStart 钩子
        for (Relic* relic : snapshotHooks(player.relics))
            relic->onTurnStart(*this, player);
        for (Power* power : snapshotHooks(player.powers))
            power->onTurnStart(*this, player.unit);

        // 6. 抽取5张卡牌；手牌上限与快照协议保持一致。
        const int handRoom = (std::max)(0, 10 - player.deck.getHandCount());
        emit(CoreEventKind::System, unitId(player.unit), -1,
            player.deck.drawCards((std::min)(5, handRoom)), -1, -1, "抽牌");

        // 更新当前行动玩家
        currentPlayerIndex_ = playerIndex;

        // 进入玩家出牌阶段
        phase_ = BattlePhase::PlayerTurn;

        return true;
    }

    BattleEventLog eventLog_;
    std::uint64_t eventRevision_ = 1;

    // 当前战斗阶段
    BattlePhase phase_ = BattlePhase::NotStarted;
    // Prevent callbacks from changing the participant/enemy roster while
    // startBattle is traversing it; RAII restores this flag on every exit.

    bool startupHooksRunning_ = false;

    // 当前回合数
    int turn_ = 0;

    // 所有玩家
    std::vector<BattlePlayer> players_;

    // 所有敌人
    std::vector<EnemySlot> enemies_;

    // 当前行动的玩家下标
    int currentPlayerIndex_ = -1;

    // 本场战斗的随机种子
    unsigned int battleSeed_ = 0;
    std::mt19937 powerRng_;
    std::mt19937 relicRng_;
    std::mt19937 chainRng_;
    std::mt19937 damageRng_;
    std::mt19937 enemyRng_;

    // 下一张卡牌的实例编号
    CardInstanceId nextInstanceId_ = 1;
    bool instanceIdsExhausted_ = false;
};

inline void ThousandBlades::onCardPlayed(Battle& battle, Combatant& owner, const Card&)
{
    if (owner.isAlive() && battle.hasLivingEnemy()) {
        battle.emit(CoreEventKind::PowerTriggered, battle.unitId(owner), -1, amount_, -1, -1, "千刃触发");
        battle.dealPowerDamage(amount_, battle.unitId(owner));
    }
}

// 依赖 BattlePlayer/Battle 完整定义的遗物函数放在此处。
inline void IronWallRelic::onBattleStart(Battle& battle, BattlePlayer& owner)
{
    openingBlockPending_ = owner.unit.isAlive();
    if (owner.unit.isAlive()) {
        int actor = battle.unitId(owner.unit);
        battle.emit(CoreEventKind::RelicTriggered, actor, actor, 6, -1, -1, "铁壁触发", id());
        battle.changeBlock(owner.unit, 6, true, actor);
    }
}
inline void StarPoker::onTurnStart(Battle& battle, BattlePlayer& owner)
{
    if (!owner.unit.isAlive()) return;
    std::uniform_int_distribution<int> roll(0, 2);
    int bonus = roll(battle.relicRng_);
    const int gained = owner.gainEnergy(bonus);
    battle.emit(CoreEventKind::RelicTriggered, battle.unitId(owner.unit), battle.unitId(owner.unit), gained, -1, -1, "星空扑克牌触发", id());
}
inline void VenomRelic::onCardPlayed(Battle& battle, BattlePlayer& owner,
                                    const Card& card, int targetIndex)
{
    if (!owner.unit.isAlive()) return;
    bool hasPoison = false;
    for (const auto& effect : card.effects)
        if (effect.kind == EffectKind::Poison) hasPoison = true;
    if (!hasPoison) return;
    // 每次出牌结算只加一次；群体中毒给每个存活目标加一层。
    if (card.target == TargetType::Enemy && targetIndex >= 0 &&
        targetIndex < battle.getEnemyCount()) {
        auto& unit = *battle.enemies_[targetIndex].unit;
        if (unit.isAlive()) {
            battle.emit(CoreEventKind::RelicTriggered, battle.unitId(owner.unit), battle.unitId(unit), 1, -1, -1, "淬毒触发", id());
            battle.applyStatus(unit, StatusType::Poison, 1, battle.unitId(owner.unit));
        }
    } else if (card.target == TargetType::AllEnemies) {
        for (auto& enemy : battle.enemies_)
            if (enemy.unit->isAlive()) {
                battle.emit(CoreEventKind::RelicTriggered, battle.unitId(owner.unit), battle.unitId(*enemy.unit), 1, -1, -1, "淬毒触发", id());
                battle.applyStatus(*enemy.unit, StatusType::Poison, 1, battle.unitId(owner.unit));
            }
    }
}
inline void EmberRelic::onTurnEnd(Battle& battle, BattlePlayer& owner)
{
    if (!owner.unit.isAlive()) return;
    // 固定伤害经过两类护盾，不受力量/虚弱/脆弱或手套倍率影响。
    if (!battle.hasLivingEnemy()) return;
    battle.emit(CoreEventKind::RelicTriggered, battle.unitId(owner.unit), -1, 2, -1, -1, "余烬触发", id());
    for (auto& enemy : battle.enemies_)
        if (enemy.unit->isAlive()) battle.dealUnitDamage(*enemy.unit, 2, battle.unitId(owner.unit));
}

inline double DataRelic::cardDamageMultiplier(const Card& card) const
{
    if (definition_.effect == RelicEffectKind::FirstAttackMultiplier &&
        !usedThisBattle_ && card.type == CardType::Attack)
        return definition_.value;
    return 1.0;
}
inline void DataRelic::onBattleStart(Battle& battle, BattlePlayer& owner)
{
    usedThisBattle_ = false;
    openingBlockPending_ = definition_.id == "relic_iron_wall" &&
        definition_.trigger == RelicTrigger::BattleStart &&
        definition_.effect == RelicEffectKind::Block && owner.unit.isAlive();
    if (definition_.trigger != RelicTrigger::BattleStart ||
        definition_.effect != RelicEffectKind::Block || !owner.unit.isAlive()) return;
    const int actor = battle.unitId(owner.unit);
    battle.emit(CoreEventKind::RelicTriggered, actor, actor, definition_.value,
        -1, -1, definition_.name + "触发", id());
    battle.changeBlock(owner.unit, definition_.value, true, actor);
}
inline bool DataRelic::preserveOpeningBlockOnTurnStart()
{
    const bool preserve = openingBlockPending_;
    openingBlockPending_ = false;
    return preserve;
}
inline void DataRelic::onTurnStart(Battle& battle, BattlePlayer& owner)
{
    if (definition_.trigger != RelicTrigger::TurnStart ||
        definition_.effect != RelicEffectKind::RandomEnergy || !owner.unit.isAlive()) return;
    std::uniform_int_distribution<int> roll(definition_.min, definition_.max);
    const int bonus = roll(battle.relicRng_);
    const int gained = owner.gainEnergy(bonus);
    battle.emit(CoreEventKind::RelicTriggered, battle.unitId(owner.unit),
        battle.unitId(owner.unit), gained, -1, -1, definition_.name + "触发", id());
}
inline void DataRelic::onTurnEnd(Battle& battle, BattlePlayer& owner)
{
    if (definition_.trigger != RelicTrigger::TurnEnd ||
        definition_.effect != RelicEffectKind::DamageAll ||
        !owner.unit.isAlive() || !battle.hasLivingEnemy()) return;
    battle.emit(CoreEventKind::RelicTriggered, battle.unitId(owner.unit), -1,
        definition_.value, -1, -1, definition_.name + "触发", id());
    for (auto& enemy : battle.enemies_)
        if (enemy.unit->isAlive())
            battle.dealUnitDamage(*enemy.unit, definition_.value, battle.unitId(owner.unit));
}
inline void DataRelic::onCardPlayed(Battle& battle, BattlePlayer& owner,
                                    const Card& card, int targetIndex)
{
    if (definition_.trigger != RelicTrigger::CardPlayed || !owner.unit.isAlive()) return;
    if (definition_.effect == RelicEffectKind::FirstAttackMultiplier) {
        if (card.type == CardType::Attack) usedThisBattle_ = true;
        return;
    }
    if (definition_.effect != RelicEffectKind::PoisonBonus) return;
    bool hasPoison = false;
    for (const auto& effect : card.effects)
        if (effect.kind == EffectKind::Poison) hasPoison = true;
    if (!hasPoison) return;
    const auto applyBonus = [&](Combatant& target) {
        if (!target.isAlive()) return;
        battle.emit(CoreEventKind::RelicTriggered, battle.unitId(owner.unit),
            battle.unitId(target), definition_.value, -1, -1,
            definition_.name + "触发", id());
        battle.applyStatus(target, StatusType::Poison, definition_.value,
            battle.unitId(owner.unit));
    };
    if (card.target == TargetType::Enemy && targetIndex >= 0 &&
        targetIndex < battle.getEnemyCount())
        applyBonus(*battle.enemies_[targetIndex].unit);
    else if (card.target == TargetType::AllEnemies)
        for (auto& enemy : battle.enemies_) applyBonus(*enemy.unit);
}

inline void Metallicize::onTurnEnd(Battle& battle, Combatant& owner) {
    int actor = battle.unitId(owner);
    battle.emit(CoreEventKind::PowerTriggered, actor, actor, amount_, -1, -1, "金属化触发");
    battle.changeBlock(owner, amount_, true, actor);
}
inline void BloodRage::onTurnStart(Battle& battle, Combatant& owner) {
    int actor = battle.unitId(owner);
    battle.emit(CoreEventKind::PowerTriggered, actor, actor, amount_, -1, -1, "血怒触发");
    battle.applyStatus(owner, StatusType::Strength, amount_, actor);
}
#endif  // PROJECTSTS_BATTLE_H_
