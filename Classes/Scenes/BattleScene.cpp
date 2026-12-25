#include "BattleScene.h"

#include "MenuUI.h"
#include "Views/CombatantView.h"
#include "Views/EnemyView.h"
#include "Views/HandView.h"
#include "adapters/MockGameData.h"

#include <algorithm>
#include <array>
#include <deque>
#include <utility>

using namespace cocos2d;

class CoopBattleData final : public sts::GameData {
public:
    explicit CoopBattleData(std::shared_ptr<LobbyScene::Room> room)
        : room(std::move(room)), slot(this->room->connection.room().localSlot) {}

    std::vector<sts::Character> characters() const override { return room->catalog->characters(); }
    std::optional<sts::Card> card(const sts::CardId& id) const override { return room->catalog->card(id); }
    sts::Pools rewardPools(const std::string& id) const override { return room->catalog->rewardPools(id); }
    sts::Result beginBattle(const sts::BattleInput&) override { return {sts::Error::WrongPhase, {}}; }

    sts::BattleView battleView() const override
    {
        sts::BattleView view;
        if (!state) return view;
        const auto& player = state->players.at(slot);
        view.battleId = state->battleId;
        view.revision = state->revision;
        view.turn = state->round;
        view.energy = player.energy;
        view.playerTurn = state->activeSlot == slot && !player.isDead && !pending;
        view.player = player.unit;
        view.enemies = state->enemies;
        view.hand = player.hand;
        view.drawCount = player.drawCount;
        view.discardCount = player.discardCount;
        view.exhaustCount = player.exhaustCount;
        view.lastEventSeq = sequence;
        return view;
    }

    sts::Result playCard(std::uint64_t battle, std::uint64_t revision, std::uint64_t instance,
        std::optional<int> target) override
    {
        if (pending) return {sts::Error::WrongPhase, u8"等待房主结算。"};
        const auto result = room->connection.playCard(battle, revision, instance, target);
        pending = result.code == sts::Error::Ok && !room->connection.room().isHost;
        return result;
    }

    sts::Result endTurn(std::uint64_t battle, std::uint64_t revision) override
    {
        if (pending) return {sts::Error::WrongPhase, u8"等待房主结算。"};
        const auto result = room->connection.endTurn(battle, revision);
        pending = result.code == sts::Error::Ok && !room->connection.room().isHost;
        return result;
    }

    std::optional<sts::BattleResult> outcome() const override
    {
        if (!state || !state->won) return std::nullopt;
        return sts::BattleResult{state->battleId, *state->won, state->players.at(slot).unit.hp};
    }

    sts::EventBatch eventsAfter(std::uint64_t id, std::uint64_t cursor) const override
    {
        sts::EventBatch batch;
        if (!state || state->battleId != id) return batch;
        batch.code = sts::Error::Ok;
        batch.battleId = state->battleId;
        batch.revision = state->revision;
        batch.firstAvailable = events.empty() ? 0 : events.front().sequence;
        batch.nextCursor = sequence;
        batch.gap = cursor < reloadCursor || (batch.firstAvailable && cursor < batch.firstAvailable - 1);
        for (const auto& event : events)
        {
            if (event.sequence > cursor) batch.events.push_back(event);
        }
        return batch;
    }

    // Each scene owns one battle. Consume the paired snapshot before accepting
    // another notice, even when one poll delivered several different rounds.
    bool accept(const sts::net::CoopNotice& notice)
    {
        using Notice = sts::net::Notice;
        if (!notice.snapshot || !notice.battleId || !notice.revision ||
            notice.battleId != notice.snapshot->battleId || notice.revision != notice.snapshot->revision)
        {
            return false;
        }
        if (state)
        {
            if (notice.kind != Notice::Updated || notice.battleId != state->battleId ||
                notice.revision <= state->revision || state->won)
                return false;
        }
        else if (notice.kind != Notice::Started)
            return false;

        if (notice.gap || (state && notice.revision != state->revision + 1))
        {
            events.clear();
            // Even an empty window must advance the local cursor and invalidate old effects.
            reloadCursor = ++sequence;
        }
        state = notice.snapshot;
        pending = false;
        for (const auto& entry : notice.events) append(entry, *state);
        return true;
    }

    bool localDead() const { return state && state->players.at(slot).isDead; }
    bool peerDead() const { return state && state->players.at(1 - slot).isDead; }
    const sts::Unit& peerUnit() const { return state->players.at(1 - slot).unit; }
    int activeSlot() const { return state ? state->activeSlot : -1; }

    std::shared_ptr<LobbyScene::Room> room;
    const int slot;
    bool pending = false;

private:
    void append(const sts::net::CoopEvent& source, const sts::net::CoopSnapshot& snapshot)
    {
        using Kind = sts::EventKind;
        const auto name = [&](int id) {
            if (id >= 0 && id < 2) return u8"玩家 " + std::to_string(id + 1);
            const auto unit = std::find_if(snapshot.enemies.begin(), snapshot.enemies.end(),
                [id](const sts::Unit& enemy) { return enemy.id == id; });
            return unit != snapshot.enemies.end() ? unit->name : std::string(u8"未知单位");
        };
        const auto actor = name(source.source);
        const auto target = name(source.target);
        const auto amount = std::to_string(source.amount);
        const auto add = [&](Kind kind, int value, const std::string& text, const std::string& detail = {}) {
            events.push_back({kind, snapshot.round, source.source, source.target, value, -1, -1,
                text, detail, snapshot.battleId, snapshot.revision, ++sequence});
            constexpr std::size_t maxEvents = 200;
            if (events.size() > maxEvents) events.pop_front();
        };
        if (source.kind == "damage" || source.kind == "poison")
        {
            auto detail = source.detail;
            if (source.absorbed > 0)
                detail += u8"（护盾已吸收 " + std::to_string(source.absorbed) + u8"）";
            add(Kind::Damage, source.amount, target +
                (source.kind == "poison" ? u8" 中毒失去 " : u8" 失去 ") + amount + u8" 点生命", detail);
        }
        else if (source.kind == "block_loss" || source.kind == "block")
        {
            const bool loss = source.kind == "block_loss";
            add(Kind::Block, loss ? -source.amount : source.amount,
                target + (loss ? u8" 失去 " : u8" 获得 ") + amount +
                (source.detail == "persistentBlock" ? u8" 点持久盾" : u8" 点护盾"));
        }
        else if (source.kind == "turn")
            add(Kind::TurnStart, 0, actor + u8" 开始行动");
        else if (source.kind == "turn_end")
            add(Kind::TurnEnd, 0, actor + u8" 结束行动");
        else if (source.kind == "down")
            add(Kind::Death, 0, target + u8" 已倒下");
        else if (source.kind == "revive")
            add(Kind::Heal, source.amount, target + u8" 复活，生命 " + amount);
        else if (source.kind == "heal")
            add(Kind::Heal, source.amount, target + u8" 恢复 " + amount + u8" 点生命");
        else if (source.kind == "buff" || source.kind == "debuff" || source.kind == "status")
            add(Kind::StatusApplied, source.amount, target + " " + CombatantView::statusName(source.detail)
                + (source.amount > 0 ? " +" : " ") + amount);
        else if (source.kind == "status_tick")
            add(Kind::StatusTick, source.amount, target + " " + CombatantView::statusName(source.detail)
                + u8" 衰减 " + amount);
        else if (source.kind == "card" || source.kind == "chain")
        {
            const auto played = card(source.detail);
            if (source.kind == "chain" && !played)
                add(Kind::ChainCast, source.amount, actor + " " + source.detail);
            else
                add(source.kind == "card" ? Kind::CardPlayed : Kind::ChainCast, source.amount,
                    actor + (source.kind == "card" ? u8" 打出「" : u8" 连锁「") +
                    (played ? played->name : source.detail) + u8"」");
        }
        else if (source.kind == "relic" || source.kind == "power")
        {
            const bool relic = source.kind == "relic";
            const auto id = source.detail.substr(0, source.detail.find(' '));
            const auto ability = card(id == "blades" ? "thousand_blades" : id == "chain_enhance" ? "chain_boost" : id);
            auto label = relic ? room->catalog->relicName(id).value_or(id) : (ability ? ability->name : id);
            label += source.detail.substr(id.size());
            add(relic ? Kind::RelicTriggered : Kind::PowerTriggered, source.amount,
                actor + (relic ? u8" · 遗物 " : u8" · 能力 ") + label + (source.amount ? " " + amount : ""));
        }
        else if (source.kind == "victory")
            add(Kind::Victory, 0, u8"战斗胜利");
        else if (source.kind == "defeat")
            add(Kind::Defeat, 0, u8"战斗失败");
        else
            add(Kind::System, source.amount,
                (source.kind == "system" ? u8"战斗" : u8"事件 " + source.kind) +
                (source.detail.empty() ? "" : u8" · " + source.detail) + (source.amount ? " " + amount : ""));
    }

    std::shared_ptr<const sts::net::CoopSnapshot> state;
    std::deque<sts::BattleEvent> events;
    std::uint64_t sequence = 0;
    std::uint64_t reloadCursor = 0;
};

BattleScene* BattleScene::createScene(std::shared_ptr<sts::GameData> data, Complete onComplete)
{
    auto scene = new BattleScene();
    try
    {
        if (!scene->init(std::move(data), std::move(onComplete)))
        {
            delete scene;
            return nullptr;
        }
    }
    catch (...)
    {
        // init() can allocate child nodes before a later operation throws.
        // Release the partially initialized scene, then preserve the caller's
        // existing exception/recovery path.
        delete scene;
        throw;
    }
    scene->autorelease();
    return scene;
}
BattleScene* BattleScene::createCoopScene(std::shared_ptr<LobbyScene::Room> room,
    const std::vector<sts::net::CoopNotice>& initialNotices)
{
    if (!room)
    {
        return nullptr;
    }

    const auto current = room->connection.snapshot();
    const auto localSlot = room->connection.room().localSlot;
    if (!current || localSlot < 0 || localSlot > 1)
    {
        return nullptr;
    }

    try
    {
        auto data = std::make_shared<CoopBattleData>(room);
        // Only use the connection to identify the current battle, never to decode a batch.
        const auto id = current->battleId;
        const auto opening = std::find_if(initialNotices.begin(), initialNotices.end(),
            [id](const sts::net::CoopNotice& notice) {
                return notice.kind == sts::net::Notice::Started && notice.battleId == id &&
                    notice.snapshot && notice.snapshot->battleId == id &&
                    notice.snapshot->revision == notice.revision;
            });
        if (opening == initialNotices.end() || !data->accept(*opening))
        {
            return nullptr;
        }

        auto scene = createScene(data, [room](const sts::BattleResult& result) {
            if (auto lobby = LobbyScene::createScene(room))
            {
                lobby->showResult(result.won);
                Director::getInstance()->replaceScene(lobby);
                return sts::Result{};
            }
            return sts::Result{sts::Error::BadResult, u8"无法返回联机大厅。"};
        });
        if (!scene)
        {
            return nullptr;
        }

        // A later notice can be malformed or fail while rendering. Keep the
        // partially prepared scene out of the director and let the lobby
        // perform its existing failure/leave recovery.
        for (auto next = opening + 1; next != initialNotices.end(); ++next)
        {
            scene->applyNotice(*next);
        }
        scene->scheduleUpdate();
        return scene;
    }
    catch (...)
    {
        return nullptr;
    }
}

bool BattleScene::init(std::shared_ptr<sts::GameData> data, Complete onComplete)
{
    if (!data || !Scene::init())
    {
        return false;
    }

    data_ = std::move(data);
    coop_ = std::dynamic_pointer_cast<CoopBattleData>(data_);
    onComplete_ = std::move(onComplete);
    MenuUI::addBackground(*this);
    effects_ = Node::create();
    addChild(effects_, 1);
    log_ = BattleLogView::create();
    log_->setPosition(MenuUI::center() + Vec2(300.f, 245.f));
    addChild(log_, 2);
    if (dynamic_cast<sts::MockGameData*>(data_.get()))
    {
        auto keyboard = EventListenerKeyboard::create();
        keyboard->onKeyReleased = [this](EventKeyboard::KeyCode key, Event*) {
            applyMockCase(key);
        };
        getEventDispatcher()->addEventListenerWithSceneGraphPriority(keyboard, this);
    }
    render();
    return true;
}

void BattleScene::render()
{
    if (panel_)
    {
        panel_->removeFromParent();
    }
    panel_ = Node::create();
    addChild(panel_);

    units_.clear();
    const auto battle = data_->battleView();
    const TurnStamp stamp{battle.battleId, battle.revision};
    if (target_ && (target_->stamp.battleId != stamp.battleId || target_->stamp.revision != stamp.revision))
    {
        target_.reset();
    }

    const auto center = MenuUI::center();
    auto turn = u8"回合 " + std::to_string(battle.turn);
    if (coop_)
    {
        turn += coop_->activeSlot() < 0 ? u8" · 战斗结束" :
            u8" · 玩家 " + std::to_string(coop_->activeSlot() + 1) + u8" 行动";
        MenuUI::addLabel(*panel_, u8"你是玩家 " + std::to_string(coop_->slot + 1), 18.f,
            center + Vec2(-489.f, 270.f));
        if (coop_->peerDead())
        {
            MenuUI::addLabel(*panel_, u8"队友已倒下", 20.f, center + Vec2(-23.f, 199.f));
        }
        if (coop_->localDead() && !data_->outcome())
        {
            const auto director = Director::getInstance();
            const auto size = director->getVisibleSize();
            auto shade = LayerColor::create(Color4B(130, 130, 130, 110), size.width, size.height);
            shade->setPosition(director->getVisibleOrigin());
            panel_->addChild(shade, 2);
            auto status = MenuUI::addLabel(*panel_, u8"你已倒下，等待队友", 25.f, center + Vec2(0.f, 233.f));
            status->setLocalZOrder(3);
        }
    }
    else
    {
        turn += battle.playerTurn ? u8" · 玩家" : u8" · 敌方";
    }
    MenuUI::addLabel(*panel_, turn, 28.f, center + Vec2(0.f, 309.f))->setLocalZOrder(3);
    auto player = CombatantView::create(battle.player);
    player->setPosition(center + Vec2(-500.f, coop_ ? 162.f : 119.f));
    panel_->addChild(player);
    units_.emplace(battle.player.id, player);
    if (coop_)
    {
        auto peer = CombatantView::create(coop_->peerUnit());
        peer->setPosition(center + Vec2(-500.f, 49.f));
        panel_->addChild(peer);
        units_.emplace(coop_->peerUnit().id, peer);
    }

    const auto enemyCount = static_cast<float>(battle.enemies.size());
    for (std::size_t index = 0; index < battle.enemies.size(); ++index)
    {
        const auto& enemy = battle.enemies[index];
        const bool canTarget = target_ && enemy.hp > 0;
        auto view = EnemyView::create(enemy, canTarget);
        const float span = enemyCount > 1.f ? std::min(225.f, 432.f / (enemyCount - 1.f)) : 0.f;
        view->setPosition(center + Vec2(-23.f + (static_cast<float>(index) - (enemyCount - 1.f) / 2.f) * span,
            133.f));
        if (enemyCount > 3.f)
        {
            view->setScale(span / 222.f);
        }
        if (canTarget)
        {
            view->addClickEventListener([this, generation = target_->generation, id = enemy.id](Ref*) {
                confirmTarget(generation, id);
            });
        }
        panel_->addChild(view);
        units_.emplace(enemy.id, view);
    }

    auto energy = u8"能量 " + std::to_string(battle.energy);
    MenuUI::addLabel(*panel_, energy, 22.f, center + Vec2(-502.f, -22.f));
    auto piles = u8"抽牌 " + std::to_string(battle.drawCount) + u8"   弃牌 "
        + std::to_string(battle.discardCount) + u8"   消耗 " + std::to_string(battle.exhaustCount);
    MenuUI::addLabel(*panel_, piles, 17.f, center + Vec2(-325.f, -22.f));

    const bool hasOutcome = data_->outcome().has_value();
    auto end = MenuUI::addButton(*panel_, hasOutcome ?
        (completionFailed_ ? (coop_ ? u8"重试返回大厅" : u8"重试结算") : u8"继续结算") :
        u8"结束回合",
        center + Vec2(480.f, -22.f));
    end->setContentSize({192.f, 42.f});
    end->setEnabled((battle.playerTurn || hasOutcome) && !finished_ && !settling_);
    end->addClickEventListener([this, stamp, hasOutcome](Ref*) {
        if (isCurrent(stamp))
        {
            target_.reset();
            if (hasOutcome)
            {
                completeBattle();
            }
            else
            {
                handleResult(data_->endTurn(stamp.battleId, stamp.revision));
            }
        }
    });

    const auto selected = target_ ? std::optional<std::uint64_t>(target_->instance) : std::nullopt;
    auto hand = HandView::create(battle, *data_, selected, [this, stamp](const sts::HandCard& card) {
        pickCard(stamp, card);
    });
    hand->setPosition(center + Vec2(0.f, -176.f));
    panel_->addChild(hand);

    MenuUI::addLabel(*panel_, message_, 18.f, center + Vec2(0.f, -61.f));
    if (dynamic_cast<sts::MockGameData*>(data_.get()))
    {
        MenuUI::addLabel(*panel_, u8"样例战斗　F2 能量　F3 护盾　F4 意图　F5 模拟胜利",
            16.f, center + Vec2(0.f, -319.f));
    }
    consumeEvents(battle);
}

void BattleScene::update(float)
{
    if (!coop_ || disconnected_ || finished_)
    {
        return;
    }

    const auto leaveBattle = [this](const std::string& message) {
        disconnected_ = true;
        unschedule("battle-complete");
        unschedule("battle-render");
        if (effects_)
        {
            effects_->removeAllChildren();
        }
        LobbyScene::leaveWithMessage(*this, coop_->room, message);
    };

    std::vector<sts::net::CoopNotice> notices;
    try
    {
        notices = coop_->room->connection.poll();
    }
    catch (...)
    {
        leaveBattle(u8"读取联机状态失败，已退出本场战斗。");
        return;
    }

    using Notice = sts::net::Notice;
    for (const auto& notice : notices)
    {
        if (notice.kind == Notice::Timeout || notice.kind == Notice::Disconnected)
        {
            leaveBattle(notice.kind == Notice::Timeout ? u8"对方连接超时。" : u8"与队友的连接已断开。");
            return;
        }

        try
        {
            applyNotice(notice);
        }
        catch (...)
        {
            // Rendering a received revision may allocate Cocos nodes. Never
            // let a malformed/incomplete view or allocation failure escape
            // the scheduler callback and terminate the application.
            leaveBattle(u8"处理联机战斗数据失败，已退出本场战斗。");
            return;
        }
    }
}

void BattleScene::applyNotice(const sts::net::CoopNotice& notice)
{
    if (coop_->accept(notice))
    {
        // Poll runs outside the click dispatch. Drain this revision now, before
        // the next snapshot can replace a gap or mask a later incremental hit.
        unschedule("battle-render");
        message_.clear();
        checkOutcome();
        render();
    }
    else if (notice.kind == sts::net::Notice::Rejected && notice.battleId == logBattle_ &&
        notice.revision == coop_->battleView().revision)
    {
        coop_->pending = false;
        message_ = notice.result.message.empty() ? u8"房主拒绝了当前操作。" : notice.result.message;
        redraw();
    }
}

void BattleScene::consumeEvents(const sts::BattleView& battle)
{
    const bool newBattle = logBattle_ != battle.battleId;
    if (newBattle)
    {
        logBattle_ = battle.battleId;
        lastSeen_ = 0;
        effects_->removeAllChildren();
    }
    auto batch = data_->eventsAfter(battle.battleId, lastSeen_);
    if (batch.code != sts::Error::Ok || batch.battleId != battle.battleId || batch.revision != battle.revision)
    {
        if (newBattle)
        {
            log_->showEvents({}, true);
        }
        return;
    }
    if (batch.gap)
    {
        effects_->removeAllChildren();
        target_.reset();
    }
    if (!coop_ && !dynamic_cast<sts::MockGameData*>(data_.get()))
    {
        for (auto& event : batch.events)
        {
            using Kind = sts::EventKind;
            if (event.kind == Kind::PowerTriggered && !event.detail.empty())
            {
                const auto ability = data_->card(event.detail);
                event.text += u8" · " + (ability ? ability->name : event.detail);
            }
            else if (event.kind == Kind::Block || event.kind == Kind::Damage ||
                event.kind == Kind::StatusApplied || event.kind == Kind::StatusTick)
            {
                const auto unit = std::find_if(battle.enemies.begin(), battle.enemies.end(),
                    [&](const sts::Unit& enemy) { return enemy.id == event.target; });
                const auto name = unit == battle.enemies.end() ? battle.player.name : unit->name;
                const auto label = event.kind == Kind::StatusApplied || event.kind == Kind::StatusTick ?
                    CombatantView::statusName(event.detail) : event.text;
                event.text = name + " · " + label + " " + std::to_string(event.value);
            }
        }
    }
    log_->showEvents(batch.events, newBattle || batch.gap);
    if (!newBattle && !batch.gap)
    {
        std::unordered_map<int, int> impacts;
        for (const auto& event : batch.events)
        {
            if (event.kind == sts::EventKind::Damage && event.value > 0)
            {
                showHit(event, impacts[event.target]++);
            }
        }
    }
    lastSeen_ = batch.nextCursor;
}

void BattleScene::showHit(const sts::BattleEvent& event, int impactIndex)
{
    const auto unit = units_.find(event.target);
    if (unit == units_.end())
    {
        return;
    }
    auto node = unit->second;
    constexpr int shakeTag = 1820;
    if (!node->getActionByTag(shakeTag))
    {
        auto shake = Sequence::create(MoveBy::create(.04f, {7.f, 0.f}),
            MoveBy::create(.07f, {-14.f, 0.f}), MoveBy::create(.04f, {7.f, 0.f}), nullptr);
        shake->setTag(shakeTag);
        node->runAction(shake);
    }
    const float x = static_cast<float>(impactIndex % 3) * 43.f;
    const float y = 53.f + static_cast<float>(impactIndex / 3) * 24.f;
    auto number = MenuUI::addLabel(*effects_, "-" + std::to_string(event.value), 30.f,
        node->getPosition() + Vec2(x, y));
    number->setTextColor(Color4B(255, 132, 127, 255));
    number->enableOutline(Color4B(38, 15, 18, 255), 2);
    number->runAction(Sequence::create(Spawn::create(
        MoveBy::create(.42f, {0.f, 42.f}), FadeOut::create(.42f), nullptr), RemoveSelf::create(), nullptr));
}

void BattleScene::redraw()
{
    // A widget can still be dispatching its click while the action mutates state.
    scheduleOnce([this](float) { render(); }, 0.f, "battle-render");
}

bool BattleScene::isCurrent(TurnStamp stamp)
{
    if (finished_ || settling_ || disconnected_ || !isRunning() || Director::getInstance()->getRunningScene() != this)
    {
        return false;
    }
    const auto now = data_->battleView();
    if (now.battleId != stamp.battleId || now.revision != stamp.revision)
    {
        target_.reset();
        message_ = u8"战斗状态已更新，请重新选择。";
        redraw();
        return false;
    }
    return true;
}

void BattleScene::pickCard(TurnStamp stamp, const sts::HandCard& handCard)
{
    if (!isCurrent(stamp))
    {
        return;
    }
    const auto now = data_->battleView();
    const auto card = data_->card(handCard.card);
    if (!now.playerTurn || !card || card->cost > now.energy)
    {
        target_.reset();
        if (coop_ && coop_->localDead())
        {
            message_ = u8"你已倒下，等待队友。";
        }
        else if (coop_ && coop_->pending)
        {
            message_ = u8"等待房主结算。";
        }
        else if (!now.playerTurn)
        {
            message_ = coop_ ? u8"当前是队友回合。" : u8"当前不是玩家回合。";
        }
        else if (!card)
        {
            message_ = u8"卡牌资料不可用。";
        }
        else
        {
            message_ = u8"能量不足，需要 " + std::to_string(card->cost) + u8"，当前 " + std::to_string(now.energy);
        }
        redraw();
        return;
    }

    if (card->target == sts::Target::Enemy)
    {
        target_ = TargetSelection{stamp, handCard.instance, ++selectionGeneration_};
        message_ = u8"请选择一个敌人。";
        redraw();
        return;
    }
    playCard(stamp, handCard.instance, std::nullopt);
}

void BattleScene::confirmTarget(std::uint64_t generation, int target)
{
    if (target_ && target_->generation == generation)
    {
        playCard(target_->stamp, target_->instance, target);
    }
}

void BattleScene::playCard(TurnStamp stamp, std::uint64_t instance, std::optional<int> target)
{
    if (isCurrent(stamp))
    {
        target_.reset();
        handleResult(data_->playCard(stamp.battleId, stamp.revision, instance, target));
    }
}

void BattleScene::handleResult(const sts::Result& result)
{
    if (result.code != sts::Error::Ok)
    {
        message_ = result.message.empty() ? u8"当前无法完成操作。" : result.message;
        redraw();
        return;
    }

    message_ = coop_ && coop_->pending ? u8"等待房主结算。" : "";
    checkOutcome();
    redraw();
}

void BattleScene::checkOutcome()
{
    if (data_->outcome() && !settling_)
    {
        settling_ = true;
        scheduleOnce([this](float) { completeBattle(); }, .46f, "battle-complete");
    }
}

void BattleScene::completeBattle()
{
    settling_ = false;
    if (finished_ || disconnected_ || Director::getInstance()->getRunningScene() != this)
    {
        return;
    }
    const auto outcome = data_->outcome();
    if (!outcome)
    {
        redraw();
        return;
    }
    finished_ = true;
    if (onComplete_)
    {
        try
        {
            const auto completed = onComplete_(*outcome);
            if (completed.code == sts::Error::Ok)
            {
                completionFailed_ = false;
                return;
            }
            finished_ = false;
            completionFailed_ = true;
            message_ = completed.message;
        }
        catch (...)
        {
            // Returning to the lobby constructs and replaces another Cocos
            // scene. Keep the completed battle visible if that transition
            // cannot be prepared; the player can retry instead of escaping
            // the scheduled completion callback.
            finished_ = false;
            completionFailed_ = true;
            message_ = u8"返回联机大厅失败，请重试。";
        }
    }
    else
    {
        completionFailed_ = false;
        message_ = u8"战斗已结束。";
    }
    redraw();
}

void BattleScene::applyMockCase(EventKeyboard::KeyCode key)
{
    auto mock = dynamic_cast<sts::MockGameData*>(data_.get());
    if (!mock || finished_ || settling_ || Director::getInstance()->getRunningScene() != this)
    {
        return;
    }

    using Key = EventKeyboard::KeyCode;
    using Kind = sts::IntentKind;
    static const std::array<sts::Intent, 8> intents{{
        {Kind::Attack, 3, 2, 0, 0, {}}, {Kind::Attack, 7, 1, 0, 0, {}},
        {Kind::Defend, 0, 0, 5, 0, {}}, {Kind::Buff, 0, 0, 0, 2, u8"力量"},
        {Kind::Debuff, 0, 0, 0, 1, u8"虚弱"}, {Kind::Burrow, 0, 0, 8, 0, {}},
        {Kind::Stunned, 0, 0, 0, 0, {}}, {Kind::Unknown, 0, 0, 0, 0, {}}
    }};

    switch (key)
    {
    case Key::KEY_F2: mockEnergy_ = 1 - mockEnergy_; break;
    case Key::KEY_F3: mockShield_ = (mockShield_ + 1) % 4; break;
    case Key::KEY_F4: mockIntent_ = (mockIntent_ + 1) % intents.size(); break;
    case Key::KEY_F5:
        target_.reset();
        handleResult(mock->simulateWin());
        return;
    default: return;
    }

    sts::MockCase fixture;
    fixture.energy = mockEnergy_;
    fixture.block = (mockShield_ & 1) ? 5 : 0;
    fixture.persistentBlock = (mockShield_ & 2) ? 8 : 0;
    fixture.intent = intents[mockIntent_];
    fixture.presentationHand = true;
    mock->setCase(fixture);
    target_.reset();
    message_.clear();
    redraw();
}
