#pragma once
#include "BattleGameData.h"
#include <array>
#include <set>

namespace sts {
// A 模块本地接口草案，不是 D 的网络消息格式。角色、遭遇与种子由房主确定。
struct CoopBattleInput {
    std::uint64_t battleId = 0;
    int nodeId = 0;
    NodeKind kind = NodeKind::Fight;
    std::array<std::string, 2> characterIds;
    std::uint32_t seed = 0;
    // Empty decks use the original single-battle character loadout.
    std::array<int, 2> currentHp{}, maxHp{};
    std::array<std::vector<std::string>, 2> decks{}, relics{};
};
struct CoopPlayerView {
    int slot = -1; // 联机协议：玩家 slot 与 Unit.id 一致（0/1）
    Unit unit;
    int energy = 0;
    std::vector<HandCard> hand;
    int drawCount = 0, discardCount = 0, exhaustCount = 0;
    std::string characterId;
    std::vector<std::string> relics;
    bool isDead = false;
};
struct CoopBattleSnapshot {
    std::uint64_t battleId = 0, revision = 0, lastEventSeq = 0;
    int turn = 0, activeSlot = -1;
    ::BattlePhase phase = ::BattlePhase::NotStarted;
    std::array<CoopPlayerView, 2> players;
    std::vector<Unit> enemies;
    std::uint32_t seed = 0;
    std::optional<bool> won; // 仅结算时有值
    std::string enemyContentId(std::uint64_t id, int unitId) const {
        return detail::lookupEnemy(battleId, enemies, id, unitId);
    }
};
struct CoopBattleOutcome {
    std::uint64_t battleId = 0;
    bool won = false;
    std::array<int, 2> hp{}; // 战后生命，可能包含复活
};

// 仅房主创建；所有调用必须在同一个房主结算线程串行执行。
class CoopBattleHost final {
public:
    explicit CoopBattleHost(std::shared_ptr<const BattleContentSource> source) : source_(std::move(source)) {
        if (!source_)
            throw std::invalid_argument("Missing content source");
    }
    Result beginBattle(const CoopBattleInput& in) { return beginBattleWithEncounter(in, std::nullopt); }

private:
    friend class CoopNetworkBridge;
    // 与 CoopSession::start、Reader::str 和 unpack 的字段限制一致，长度按字节计。
    static constexpr std::size_t maxWireBytes = 256;
    static constexpr int wireCap = 1'000'000;
    static_assert(maxBaseDamage == wireCap);
    static bool requiredText(const std::string& value) {
        return !value.empty() && value.size() <= maxWireBytes;
    }
    static bool validWireIntent(const ::CoreEnemyIntent& i) {
        const bool signedStrength = i.kind == ::CoreIntentKind::Debuff && i.status == ::StatusType::Strength;
        return i.damage >= 0 && i.damage <= wireCap && i.hits >= 0 && i.hits <= maxAttackHits &&
               i.block >= 0 && i.block <= wireCap && i.shieldLoss >= 0 && i.shieldLoss <= wireCap &&
               i.stacks >= (signedStrength ? -wireCap : 0) && i.stacks <= wireCap;
    }
    // 显式遭遇仅在本次调用生效。两种来源共用下方的校验和提交步骤。
    Result beginBattleWithEncounter(const CoopBattleInput& in,
                                    std::optional<std::vector<CoreEncounterEnemy>> enemies) {
        if (!in.battleId || (usedIds_.count(in.battleId) &&
                             (!battle_ || battle_->isFinished() || input_.battleId != in.battleId)))
            return {Error::Stale, "无效或已结束的战斗编号"};
        if (battle_ && !battle_->isFinished()) {
            if (in.battleId != input_.battleId)
                return {Error::WrongPhase, "上一场尚未结束"};
            return sameInput(in, input_) ? Result{} : Result{Error::Stale, "开战输入已变化"};
        }
        if (in.kind != NodeKind::Fight && in.kind != NodeKind::Elite && in.kind != NodeKind::Boss)
            return {Error::WrongPhase, "不是战斗节点"};
        try {
            const auto defaults = source_->characters();
            std::array<Character, 2> selected;
            auto candidate = std::make_unique<::Battle>(in.seed);
            for (int slot = 0; slot < 2; ++slot) {
                auto catalog = defaults;
                auto it = std::find_if(catalog.begin(), catalog.end(),
                                       [&](const Character& c) { return c.id == in.characterIds[slot]; });
                if (it != catalog.end() && !in.decks[slot].empty()) {
                    if (in.currentHp[slot] <= 0 || in.currentHp[slot] > in.maxHp[slot])
                        return {Error::BadCharacter, "Invalid journey HP"};
                    it->deck = in.decks[slot];
                    it->relics = in.relics[slot];
                    it->maxHp = in.maxHp[slot];
                }
                if (it == catalog.end() || !requiredText(it->id) || !requiredText(it->name) ||
                    it->maxHp <= 0 || it->maxHp > wireCap || it->energy != 3 || it->deck.empty() ||
                    it->deck.size() > 128 || it->relics.size() > 16 ||
                    !std::all_of(it->relics.begin(), it->relics.end(), requiredText))
                    return {Error::BadCharacter, "角色或初始牌组配置错误"};
                selected[slot] = *it;
                std::vector<::Card> deck;
                for (const auto& id : it->deck) {
                    if (!requiredText(id))
                        return {Error::BadCard, "初始牌组卡牌编号无效"};
                    auto c = source_->coreCard(id);
                    auto display = source_->card(id);
                    if (!c || !display || c->id != id || display->id != id || c->cost != display->cost ||
                        !BattleGameData::supported(*c) || !BattleGameData::sameTypeAndTarget(*c, *display))
                        return {Error::BadCard, "初始牌组存在无效卡牌：" + id};
                    deck.push_back(*c);
                }
                if (!candidate->addPlayer(it->maxHp, in.decks[slot].empty() ? it->maxHp : in.currentHp[slot],
                                          deck))
                    return {Error::BadCharacter, "创建玩家失败"};
                const double chainChance =
                    it->chainConfigured ? it->chainChance : (it->id == "lainly" ? 0.6 : it->chainChance);
                const int maxChain =
                    it->chainConfigured ? it->maxChain : (it->id == "lainly" ? 3 : it->maxChain);
                if (chainChance > 0.0 && !candidate->configureChainCast(slot, chainChance, maxChain))
                    return {Error::BadCharacter, "配置连锁失败"};
                for (const auto& id : it->relics)
                    if (!candidate->addRelic(slot, id, source_->battleCatalog()))
                        return {Error::BadResult, "无效或重复遗物：" + id};
            }
            if (!enemies) {
                // 现有内容源是单机输入契约，临时以房主角色查询遭遇。
                BattleInput encounterInput;
                encounterInput.battleId = in.battleId;
                encounterInput.nodeId = in.nodeId;
                encounterInput.kind = in.kind;
                encounterInput.seed = in.seed;
                encounterInput.character = selected[0];
                encounterInput.hp = in.decks[0].empty() ? selected[0].maxHp : in.currentHp[0];
                encounterInput.deck = selected[0].deck;
                encounterInput.relics = selected[0].relics;
                enemies = source_->encounter(encounterInput);
            }
            if (!enemies || enemies->empty() || enemies->size() > 4)
                return {Error::BadResult, "敌人遭遇无效"};
            std::vector<EnemyIdentity> identities;
            for (const auto& e : *enemies) {
                if (!requiredText(e.name) || e.maxHp > wireCap / 2 || e.pattern.size() > 64 ||
                    !std::all_of(e.pattern.begin(), e.pattern.end(), validWireIntent))
                    return {Error::BadResult, "敌人名称、生命或意图超出联机协议范围"};
                bool added = false;
                if (e.kind == ::CoreEnemyKind::Generic) {
                    const auto hp = ::Battle::coopEnemyHp(e.maxHp);
                    added = hp && !e.pattern.empty() &&
                            candidate->addEnemy(std::make_unique<::Combatant>(*hp), e.pattern);
                } else {
                    added = e.pattern.empty() &&
                            candidate->addRuleEnemy(e.kind, e.maxHp, true, source_->battleCatalog());
                }
                if (!added)
                    return {Error::BadResult, "敌人配置错误"};
                identities.push_back({candidate->getEnemyCount() + 1, e.name, e.enemyContentId});
            }
            if (!candidate->startBattle())
                return {Error::BadResult, "开战失败"};
            CoopBattleInput saved = in;
            // 开战成功后才替换旧战斗；已使用 ID 保留，禁止重用。
            usedIds_.insert(in.battleId);
            input_ = std::move(saved);
            selected_ = std::move(selected);
            identities_ = std::move(identities);
            battle_ = std::move(candidate);
            revision_ = 1;
            return {};
        } catch (const std::exception&) {
            return {Error::BadResult, "初始化失败"};
        }
    }

public:
    std::string enemyContentId(std::uint64_t id, int unitId) const {
        return detail::lookupEnemy(input_.battleId, identities_, id, unitId);
    }
    CoopBattleSnapshot snapshot() const {
        CoopBattleSnapshot out;
        if (!battle_)
            return out;
        out.battleId = input_.battleId;
        out.revision = revision_;
        out.turn = battle_->getTurn();
        out.activeSlot = battle_->getCurrentPlayerIndex();
        out.phase = battle_->getPhase();
        out.lastEventSeq = battle_->getEventLog().lastSequence();
        out.seed = input_.seed;
        if (const auto result = battle_->getOutcome())
            out.won = result->won;
        for (int i = 0; i < 2; ++i) {
            auto& view = out.players[i];
            const auto& p = battle_->getPlayer(i);
            view.slot = i;
            view.unit = BattleGameData::toUnit(p.unit, i, selected_[i].name);
            view.characterId = selected_[i].id;
            view.relics = selected_[i].relics;
            view.isDead = !p.unit.isAlive();
            view.energy = p.getEnergy();
            for (const auto& c : p.deck.getHand())
                view.hand.push_back({c.instance, c.card.id});
            view.drawCount = p.deck.getDrawPileCount();
            view.discardCount = p.deck.getDiscardPileCount();
            view.exhaustCount = p.deck.getExhaustPileCount();
        }
        for (int i = 0; i < battle_->getEnemyCount(); ++i) {
            const auto& enemy = identities_.at(i);
            auto u = BattleGameData::toUnit(battle_->getEnemy(i), enemy.id, enemy.name);
            u.enemyContentId = enemy.enemyContentId;
            auto intent = battle_->getEnemyIntent(i);
            if (intent)
                u.intent = BattleGameData::toIntent(*intent);
            out.enemies.push_back(std::move(u));
        }
        return out;
    }
    // slot 必须由 D 根据连接身份传入，不能信任客户端消息中的 slot。
    Result playCard(int slot, std::uint64_t id, std::uint64_t revision, CardInstanceId instance,
                    std::optional<int> targetId) {
        auto check = validate(slot, id, revision);
        if (check.code != Error::Ok)
            return check;
        // D 允许 Self 显式传当前玩家 ID；仅 Self 卡转换为无目标。
        if (targetId == slot && BattleGameData::isSelfCard(battle_->getPlayer(slot).deck, instance))
            targetId.reset();
        if (targetId && (*targetId < 2 || *targetId - 2 >= battle_->getEnemyCount()))
            return {Error::BadTarget, "无效敌人编号"};
        battle_->setEventRevision(revision_ + 1);
        auto result = BattleGameData::translate(
            battle_->playCardByInstance(slot, instance, targetId ? *targetId - 2 : -1));
        if (result.code == Error::Ok)
            ++revision_;
        return result;
    }
    Result endTurn(int slot, std::uint64_t id, std::uint64_t revision) {
        auto check = validate(slot, id, revision);
        if (check.code != Error::Ok)
            return check;
        battle_->setEventRevision(revision_ + 1);
        auto result = BattleGameData::translate(battle_->endTurn(slot));
        if (result.code != Error::Ok)
            return result;
        if (battle_->getPhase() == ::BattlePhase::EnemyTurn)
            battle_->resolveEnemyTurn();
        ++revision_;
        return {};
    }
    EventBatch eventsAfter(std::uint64_t id, std::uint64_t lastSeen) const {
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
            BattleEvent v;
            v.kind = BattleGameData::toEventKind(e.kind);
            v.turn = e.turn;
            v.actor = toNetworkUnitId(e.actor);
            v.target = toNetworkUnitId(e.target);
            v.value = e.value;
            v.before = e.before;
            v.after = e.after;
            v.text = e.text;
            v.detail = e.detail;
            v.battleId = id;
            v.revision = e.revision;
            v.sequence = e.sequence;
            batch.events.push_back(std::move(v));
        }
        return batch;
    }
    std::optional<CoopBattleOutcome> outcome() const {
        if (!battle_)
            return std::nullopt;
        auto result = battle_->getOutcome();
        if (!result)
            return std::nullopt;
        return CoopBattleOutcome{
            input_.battleId, result->won, {result->playerHp.at(0), result->playerHp.at(1)}};
    }
    // 断线/退出：销毁本场战斗，不产生胜负奖励或存档。
    Result abandonBattle(std::uint64_t id) {
        if (!battle_ || input_.battleId != id || battle_->isFinished())
            return {Error::Stale, "无可放弃的战斗"};
        battle_.reset();
        input_ = {};
        selected_ = {};
        revision_ = 0;
        identities_.clear();
        return {};
    }

private:
    // 内核：P1=0，敌人=1..N，P2=N+1。D 协议：P1=0，P2=1，敌人=2..N+1。
    int toNetworkUnitId(int coreId) const {
        const int n = battle_->getEnemyCount();
        if (coreId == 0)
            return 0;
        if (coreId == n + 1)
            return 1;
        if (coreId >= 1 && coreId <= n)
            return coreId + 1;
        return -1;
    }
    static bool sameInput(const CoopBattleInput& a, const CoopBattleInput& b) {
        return a.battleId == b.battleId && a.nodeId == b.nodeId && a.kind == b.kind &&
               a.characterIds == b.characterIds && a.seed == b.seed && a.decks == b.decks &&
               a.relics == b.relics && a.maxHp == b.maxHp && a.currentHp == b.currentHp;
    }
    Result validate(int slot, std::uint64_t id, std::uint64_t revision) const {
        if (!battle_ || id != input_.battleId || revision != revision_)
            return {Error::Stale, "战斗或版本过期"};
        if (battle_->getPhase() != ::BattlePhase::PlayerTurn)
            return {Error::WrongPhase, "当前不能操作"};
        if (slot < 0 || slot >= 2 || slot != battle_->getCurrentPlayerIndex())
            return {Error::WrongActor, "不是你的回合"};
        if (revision_ == (std::numeric_limits<std::uint64_t>::max)())
            return {Error::BadResult, "版本号已达上限"};
        return {};
    }
    std::shared_ptr<const BattleContentSource> source_;
    std::unique_ptr<::Battle> battle_;
    CoopBattleInput input_;
    std::array<Character, 2> selected_;
    std::vector<EnemyIdentity> identities_;
    std::uint64_t revision_ = 0;
    std::set<std::uint64_t> usedIds_; // 保存所有成功开战过的 ID
};
} // namespace sts
