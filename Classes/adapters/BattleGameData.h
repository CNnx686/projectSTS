#pragma once
#include "adventure/Potions.h"
#include "GameData.h"
#include "../Battle.h"
#include <limits>
#include <algorithm>
#include <utility>
#include <map>
#include <memory>
#include <stdexcept>

namespace sts {

// 临时联调边界：不是 B 已经确认的正式接口。
struct CoreEncounterEnemy {
    std::string name;
    int maxHp = 0;
    std::vector<::CoreEnemyIntent> pattern;
    ::CoreEnemyKind kind = ::CoreEnemyKind::Generic;
    std::string enemyContentId{};
};

// Capture the instance and both presentation fields together at successful spawn.
struct EnemyIdentity {
    int id;
    std::string name, enemyContentId;
};

class BattleContentSource {
public:
    virtual ~BattleContentSource() = default;
    virtual const ::BattleCatalog* battleCatalog() const { return nullptr; }
    virtual std::vector<Character> characters() const = 0;
    virtual std::optional<Card> card(const CardId&) const = 0;
    virtual Pools rewardPools(const std::string&) const = 0;
    virtual std::optional<::Card> coreCard(const CardId&) const = 0;
    virtual std::optional<std::vector<CoreEncounterEnemy>> encounter(const BattleInput&) const = 0;
    virtual std::optional<std::string> relicName(const std::string&) const { return std::nullopt; }
    virtual std::optional<std::string> canonicalRelicId(const std::string& id) const {
        if (id.empty())
            return std::nullopt;
        return id;
    }
};

// 单机基础战斗联调版。支持基础能力、五种遗物和莱恩利连锁；提供战斗日志。
class BattleGameData final : public GameData {
public:
    explicit BattleGameData(std::shared_ptr<const BattleContentSource> source) : source_(std::move(source)) {
        if (!source_)
            throw std::invalid_argument("Missing content source");
    }

    std::shared_ptr<const BattleContentSource> battleContent() const override { return source_; }
    std::vector<Character> characters() const override { return source_->characters(); }
    std::optional<Card> card(const CardId& id) const override { return source_->card(id); }
    Pools rewardPools(const std::string& id) const override { return source_->rewardPools(id); }
    std::optional<std::string> relicName(const std::string& id) const override {
        return source_->relicName(id);
    }
    std::optional<std::string> canonicalRelicId(const std::string& id) const override {
        return source_->canonicalRelicId(id);
    }

    Result beginBattle(const BattleInput& in) override {
        if (!in.battleId || isRetired(in.battleId))
            return {Error::Stale, "战斗编号无效或已结束"};
        if (battle_ && !battle_->isFinished()) {
            if (input_.battleId == in.battleId) {
                if (sameInput(input_, in))
                    return {};
                return {Error::Stale, "同一战斗编号的输入发生变化"};
            }
            return {Error::WrongPhase, "上一场战斗尚未结束或放弃"};
        }
        if (in.kind != NodeKind::Fight && in.kind != NodeKind::Elite && in.kind != NodeKind::Boss)
            return {Error::WrongPhase, "该节点不是战斗节点"};

        // 所有候选对象均在本地构造；失败不覆盖当前战斗。
        try {
            const auto catalog = source_->characters();
            const auto it = std::find_if(catalog.begin(), catalog.end(),
                                         [&](const Character& c) { return c.id == in.character.id; });
            if (it == catalog.end() || in.vigorUsed < 0 || in.vigorUsed > potions::maxDoses ||
                static_cast<long long>(it->maxHp) + in.vigorUsed * potions::growth != in.character.maxHp ||
                it->energy != in.character.energy || it->energy != 3 || in.hp <= 0 ||
                in.hp > in.character.maxHp)
                return {Error::BadCharacter, "角色、生命或能量配置不合法（当前仅支持3点基础能量）"};
            std::vector<::Card> cards;
            for (const auto& id : in.deck) {
                const auto c = source_->coreCard(id);
                const auto display = source_->card(id);
                if (!c || !display || c->id != id || display->id != id ||
                    (display->pool != "common" && display->pool != it->id) || c->cost != display->cost ||
                    !supported(*c) || !sameTypeAndTarget(*c, *display))
                    return {Error::BadCard, "卡牌不存在、显示与结算不一致或效果暂不支持：" + id};
                cards.push_back(*c);
            }
            const auto enemies = source_->encounter(in);
            if (!enemies || enemies->empty())
                return {Error::BadResult, "未找到有效的敌人遭遇"};
            if (enemies->size() > static_cast<std::size_t>((std::numeric_limits<int>::max)() - 1))
                return {Error::BadResult, "敌人数量超出限制"};
            auto candidate = std::make_unique<::Battle>(in.seed);
            if (!candidate->addPlayer(in.character.maxHp, in.hp, cards))
                return {Error::BadCharacter, "无法创建玩家"};
            // Chain behavior comes from characters.json instead of a character-ID branch.
            const double chainChance =
                it->chainConfigured ? it->chainChance : (it->id == "lainly" ? 0.6 : it->chainChance);
            const int maxChain = it->chainConfigured ? it->maxChain : (it->id == "lainly" ? 3 : it->maxChain);
            if (chainChance > 0.0 && !candidate->configureChainCast(0, chainChance, maxChain))
                return {Error::BadCharacter, "无法配置连锁施法"};
            // 以冒险传入的当前遗物列表为准，不重复添加角色初始遗物。
            for (const auto& id : in.relics)
                if (!candidate->addRelic(0, id, source_->battleCatalog()))
                    return {Error::BadResult, "未知或重复遗物：" + id};
            std::vector<EnemyIdentity> identities;
            for (const auto& e : *enemies) {
                const bool added =
                    e.kind == ::CoreEnemyKind::Generic
                        ? (e.maxHp > 0 && !e.pattern.empty() &&
                           candidate->addEnemy(std::make_unique<::Combatant>(e.maxHp), e.pattern))
                        : (e.pattern.empty() &&
                           candidate->addRuleEnemy(e.kind, e.maxHp, false, source_->battleCatalog()));
                if (!added)
                    return {Error::BadResult, "敌人配置非法"};
                identities.push_back({candidate->getEnemyCount(), e.name, e.enemyContentId});
            }
            if (!candidate->startBattle())
                return {Error::BadResult, "开战失败"};
            BattleInput saved = in;
            std::string name = it->name;
            // 允许独立测试直接 beginBattle；正式 RunState 会提前 registerBattleId。
            auto registered = ids_.try_emplace(in.battleId, false).first;
            // 以上可能分配内存的准备工作已完成，以下提交新战斗。
            input_ = std::move(saved);
            playerName_ = std::move(name);
            identities_ = std::move(identities);
            battle_ = std::move(candidate);
            revision_ = 1;
            registered->second = battle_->isFinished();
            return {};
        } catch (const std::exception&) {
            return {Error::BadResult, "初始化异常，未启动新战斗"};
        }
    }

    std::string enemyContentId(std::uint64_t id, int unitId) const override {
        return detail::lookupEnemy(input_.battleId, identities_, id, unitId);
    }

    BattleView battleView() const override {
        if (!battle_)
            return {};
        BattleView view;
        view.battleId = input_.battleId;
        view.revision = revision_;
        view.turn = battle_->getTurn();
        view.playerTurn = battle_->getPhase() == ::BattlePhase::PlayerTurn;
        const auto& p = battle_->getPlayer(0);
        view.energy = p.getEnergy();
        view.player = toUnit(p.unit, playerId, playerName_);
        for (int i = 0; i < battle_->getEnemyCount(); ++i) {
            const auto& enemy = identities_.at(i);
            auto unit = toUnit(battle_->getEnemy(i), enemy.id, enemy.name);
            unit.enemyContentId = enemy.enemyContentId;
            auto intent = battle_->getEnemyIntent(i);
            if (intent)
                unit.intent = toIntent(*intent);
            view.enemies.push_back(std::move(unit));
        }
        for (const auto& instance : p.deck.getHand())
            view.hand.push_back({instance.instance, instance.card.id});
        view.drawCount = p.deck.getDrawPileCount();
        view.discardCount = p.deck.getDiscardPileCount();
        view.exhaustCount = p.deck.getExhaustPileCount();
        view.lastEventSeq = battle_->getEventLog().lastSequence();
        return view;
    }

    Result playCard(std::uint64_t id, std::uint64_t revision, std::uint64_t instance,
                    std::optional<int> targetId) override {
        const auto check = validateRequest(id, revision);
        if (check.code != Error::Ok)
            return check;
        int targetIndex = -1;
        // 仅 Self 卡可显式指向玩家；内核用 -1 表示无敌人目标。
        if (targetId == playerId && isSelfCard(battle_->getPlayer(0).deck, instance))
            targetId.reset();
        // 敌人 ID=1..N；战斗中不删除死亡敌人的槽位。
        if (targetId) {
            if (*targetId <= 0 || *targetId > battle_->getEnemyCount())
                return {Error::BadTarget, "目标编号无效"};
            targetIndex = *targetId - 1;
        }
        battle_->setEventRevision(revision_ + 1);
        const auto result = translate(battle_->playCardByInstance(0, instance, targetIndex));
        if (result.code == Error::Ok)
            commitAction();
        return result;
    }

    Result endTurn(std::uint64_t id, std::uint64_t revision) override {
        const auto check = validateRequest(id, revision);
        if (check.code != Error::Ok)
            return check;
        battle_->setEventRevision(revision_ + 1);
        const auto result = translate(battle_->endTurn(0));
        if (result.code != Error::Ok)
            return result;
        // 单次 UI 请求内完成敌人行动及下一回合的开始。
        if (battle_->getPhase() == ::BattlePhase::EnemyTurn)
            battle_->resolveEnemyTurn();
        commitAction();
        return {};
    }

    std::optional<BattleResult> outcome() const override {
        if (!battle_)
            return std::nullopt;
        auto result = battle_->getOutcome();
        if (!result)
            return std::nullopt;
        return BattleResult{input_.battleId, result->won, result->playerHp.at(0)};
    }

    Result abandonBattle(std::uint64_t id) override {
        auto it = ids_.find(id);
        if (it == ids_.end() || it->second)
            return {Error::Stale, "未知或已退役的战斗编号"};
        it->second = true;
        if (battle_ && input_.battleId == id) {
            battle_.reset();
            input_ = {};
            revision_ = 0;
            playerName_.clear();
            identities_.clear();
        }
        return {};
    }

    EventBatch eventsAfter(std::uint64_t id, std::uint64_t lastSeen) const override {
        EventBatch batch;
        if (!battle_)
            return batch;
        batch.battleId = input_.battleId;
        batch.revision = revision_;
        if (id != input_.battleId)
            return batch;
        batch.code = Error::Ok;
        const auto& log = battle_->getEventLog();
        const auto& entries = log.entries();
        batch.nextCursor = log.lastSequence();
        batch.firstAvailable = entries.empty() ? 0 : entries.front().sequence;
        batch.gap =
            lastSeen > batch.nextCursor || (batch.firstAvailable > 0 && lastSeen < batch.firstAvailable - 1);
        for (const auto& e : entries) {
            if (!batch.gap && e.sequence <= lastSeen)
                continue;
            BattleEvent out;
            out.kind = toEventKind(e.kind);
            out.turn = e.turn;
            out.actor = e.actor;
            out.target = e.target;
            out.value = e.value;
            out.before = e.before;
            out.after = e.after;
            out.text = e.text;
            out.detail = e.detail;
            out.battleId = id;
            out.revision = e.revision;
            out.sequence = e.sequence;
            batch.events.push_back(std::move(out));
        }
        return batch;
    }

private:
    friend class CoopBattleHost; // 共用纯转换函数，不访问单机战斗实例
    static constexpr int playerId = 0;
    static bool isSelfCard(const ::Deck& deck, CardInstanceId instance) {
        const int index = deck.findHandIndex(instance);
        return index >= 0 && deck.getHand()[index].card.target == ::TargetType::Self;
    }
    static EventKind toEventKind(::CoreEventKind kind) {
        switch (kind) {
        case ::CoreEventKind::TurnStart:
            return EventKind::TurnStart;
        case ::CoreEventKind::TurnEnd:
            return EventKind::TurnEnd;
        case ::CoreEventKind::CardPlayed:
            return EventKind::CardPlayed;
        case ::CoreEventKind::Damage:
            return EventKind::Damage;
        case ::CoreEventKind::Block:
            return EventKind::Block;
        case ::CoreEventKind::Heal:
            return EventKind::Heal;
        case ::CoreEventKind::StatusApplied:
            return EventKind::StatusApplied;
        case ::CoreEventKind::StatusTick:
            return EventKind::StatusTick;
        case ::CoreEventKind::RelicTriggered:
            return EventKind::RelicTriggered;
        case ::CoreEventKind::PowerTriggered:
            return EventKind::PowerTriggered;
        case ::CoreEventKind::ChainCast:
            return EventKind::ChainCast;
        case ::CoreEventKind::Death:
            return EventKind::Death;
        case ::CoreEventKind::Victory:
            return EventKind::Victory;
        case ::CoreEventKind::Defeat:
            return EventKind::Defeat;
        case ::CoreEventKind::System:
            return EventKind::System;
        }
        return EventKind::System;
    }
    void registerBattleId(std::uint64_t id) override {
        if (id)
            ids_.try_emplace(id, false);
    }
    bool isRetired(std::uint64_t id) const {
        const auto it = ids_.find(id);
        return it != ids_.end() && it->second;
    }
    Result validateRequest(std::uint64_t id, std::uint64_t revision) const {
        if (!battle_ || id != input_.battleId || revision != revision_)
            return {Error::Stale, "战斗编号或状态版本已过期，请刷新"};
        if (battle_->isFinished() || battle_->getPhase() != ::BattlePhase::PlayerTurn)
            return {Error::WrongPhase, "当前不能操作"};
        if (revision_ == (std::numeric_limits<std::uint64_t>::max)())
            return {Error::BadResult, "状态版本已达上限"};
        return {};
    }
    void commitAction() {
        ++revision_;
        if (battle_->isFinished())
            ids_.at(input_.battleId) = true;
    }
    static bool sameInput(const BattleInput& a, const BattleInput& b) {
        const auto& x = a.character;
        const auto& y = b.character;
        return a.battleId == b.battleId && a.nodeId == b.nodeId && a.kind == b.kind && a.hp == b.hp &&
               a.deck == b.deck && a.relics == b.relics && a.seed == b.seed && a.vigorUsed == b.vigorUsed &&
               x.id == y.id && x.name == y.name && x.text == y.text && x.maxHp == y.maxHp &&
               x.energy == y.energy && x.deck == y.deck && x.relics == y.relics &&
               x.chainChance == y.chainChance && x.maxChain == y.maxChain &&
               x.chainConfigured == y.chainConfigured;
    }
    static bool sameTypeAndTarget(const ::Card& a, const Card& b) {
        const bool type = (a.type == ::CardType::Attack && b.type == Type::Attack) ||
                          (a.type == ::CardType::Skill && b.type == Type::Skill) ||
                          (a.type == ::CardType::Power && b.type == Type::Power);
        const bool target = (a.target == ::TargetType::Enemy && b.target == Target::Enemy) ||
                            (a.target == ::TargetType::Self && b.target == Target::Self) ||
                            (a.target == ::TargetType::AllEnemies && b.target == Target::AllEnemies) ||
                            (a.target == ::TargetType::None && b.target == Target::None);
        return type && target;
    }
    // 共用内核的卡牌校验规则。
    static bool supported(const ::Card& c) { return ::Battle::canResolveCard(c); }
    static Result translate(::PlayCardResult r) {
        switch (r) {
        case ::PlayCardResult::Success:
            return {};
        case ::PlayCardResult::InvalidPhase:
            return {Error::WrongPhase, "当前阶段不可操作"};
        case ::PlayCardResult::InvalidPlayer:
        case ::PlayCardResult::NotYourTurn:
            return {Error::WrongActor, "不是该玩家的回合"};
        case ::PlayCardResult::InvalidCard:
        case ::PlayCardResult::InvalidCost:
        case ::PlayCardResult::UnsupportedCard:
            return {Error::BadCard, "卡牌无效或效果暂不支持"};
        case ::PlayCardResult::NotEnoughEnergy:
            return {Error::LowEnergy, "能量不足"};
        case ::PlayCardResult::InvalidTarget:
            return {Error::BadTarget, "目标不合法"};
        }
        return {Error::BadResult, "未知战斗结果"};
    }
    static std::string statusName(::StatusType type) {
        switch (type) {
        case ::StatusType::Poison:
            return "poison";
        case ::StatusType::Strength:
            return "strength";
        case ::StatusType::Weak:
            return "weak";
        case ::StatusType::Vulnerable:
            return "vulnerable";
        }
        return {};
    }
    static Unit toUnit(const ::Combatant& c, int id, const std::string& name) {
        Unit u;
        u.id = id;
        u.name = name;
        u.hp = c.getHp();
        u.maxHp = c.getMaxHp();
        u.block = c.getBlock();
        u.persistentBlock = c.getPersistentBlock();
        for (const auto& s : c.getStatuses())
            u.statuses.emplace(statusName(s.first), s.second);
        return u;
    }
    static Intent toIntent(const ::CoreEnemyIntent& c) {
        Intent result;
        switch (c.kind) {
        case ::CoreIntentKind::Attack:
            result.kind = IntentKind::Attack;
            result.damage = c.damage;
            result.hits = c.hits;
            if (c.stacks > 0) {
                result.status = statusName(c.status);
                result.stacks = c.stacks;
            }
            break;
        case ::CoreIntentKind::Defend:
            result.kind = IntentKind::Defend;
            result.block = c.block;
            break;
        case ::CoreIntentKind::Buff:
            result.kind = IntentKind::Buff;
            result.status = statusName(c.status);
            result.stacks = c.stacks;
            break;
        case ::CoreIntentKind::Debuff:
            result.kind = IntentKind::Debuff;
            result.status = c.shieldLoss > 0 ? "block" : statusName(c.status);
            result.stacks = c.shieldLoss > 0 ? -c.shieldLoss : c.stacks;
            break;
        case ::CoreIntentKind::Burrow:
            result.kind = IntentKind::Burrow;
            result.block = c.block;
            break;
        case ::CoreIntentKind::Stunned:
            result.kind = IntentKind::Stunned;
            break;
        case ::CoreIntentKind::Unknown:
            result.kind = IntentKind::Unknown;
            break;
        }
        return result;
    }
    std::shared_ptr<const BattleContentSource> source_;
    std::unique_ptr<::Battle> battle_;
    BattleInput input_;
    std::string playerName_;
    std::vector<EnemyIdentity> identities_;
    std::uint64_t revision_ = 0;
    // false: 已登记、尚未退役；true: 已完成或放弃（永不复用）
    std::map<std::uint64_t, bool> ids_;
};
} // namespace sts
