#include "BattleScene.h"

#include "MenuUI.h"
#include "Views/CombatantView.h"
#include "Views/EnemyView.h"
#include "Views/HandView.h"
#include "adapters/MockGameData.h"

#include <algorithm>
#include <array>
#include <utility>

using namespace cocos2d;

BattleScene* BattleScene::createScene(std::shared_ptr<sts::GameData> data, Complete onComplete)
{
    auto scene = new BattleScene();
    if (!scene->init(std::move(data), std::move(onComplete)))
    {
        delete scene;
        return nullptr;
    }
    scene->autorelease();
    return scene;
}

bool BattleScene::init(std::shared_ptr<sts::GameData> data, Complete onComplete)
{
    if (!data || !Scene::init())
    {
        return false;
    }

    data_ = std::move(data);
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
    const auto turn = u8"回合 " + std::to_string(battle.turn) + (battle.playerTurn ? u8" · 玩家" : u8" · 敌方");
    MenuUI::addLabel(*panel_, turn, 28.f, center + Vec2(0.f, 309.f));
    auto player = CombatantView::create(battle.player);
    player->setPosition(center + Vec2(-500.f, 119.f));
    panel_->addChild(player);
    units_.emplace(battle.player.id, player);

    const auto enemyCount = static_cast<float>(battle.enemies.size());
    for (std::size_t index = 0; index < battle.enemies.size(); ++index)
    {
        const auto& enemy = battle.enemies[index];
        const bool canTarget = target_ && enemy.hp > 0;
        auto view = EnemyView::create(enemy, canTarget);
        const float span = enemyCount > 1.f ? std::min(186.f, 384.f / (enemyCount - 1.f)) : 0.f;
        view->setPosition(center + Vec2(-23.f + (static_cast<float>(index) - (enemyCount - 1.f) / 2.f) * span,
            133.f));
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
    auto end = MenuUI::addButton(*panel_, hasOutcome ? u8"继续结算" : u8"结束回合",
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

void BattleScene::consumeEvents(const sts::BattleView& battle)
{
    const bool newBattle = logBattle_ != battle.battleId;
    if (newBattle)
    {
        logBattle_ = battle.battleId;
        lastSeen_ = 0;
    }
    const auto batch = data_->eventsAfter(battle.battleId, lastSeen_);
    if (batch.code != sts::Error::Ok || batch.battleId != battle.battleId)
    {
        if (newBattle)
        {
            log_->showEvents({}, true);
        }
        return;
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
    if (finished_ || settling_ || !isRunning() || Director::getInstance()->getRunningScene() != this)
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
        if (!now.playerTurn)
        {
            message_ = u8"当前不是玩家回合。";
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

    message_.clear();
    if (data_->outcome() && !settling_)
    {
        settling_ = true;
        scheduleOnce([this](float) { completeBattle(); }, .46f, "battle-complete");
    }
    redraw();
}

void BattleScene::completeBattle()
{
    settling_ = false;
    if (finished_ || Director::getInstance()->getRunningScene() != this)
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
        const auto completed = onComplete_(*outcome);
        if (completed.code == sts::Error::Ok)
        {
            return;
        }
        finished_ = false;
        message_ = completed.message;
    }
    else
    {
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
