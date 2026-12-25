#include "MapScene.h"

#include "BattleScene.h"
#include "MenuUI.h"
#include "RewardScene.h"
#include "RestScene.h"
#include "ResultScene.h"

#include <algorithm>
#include <exception>
#include <utility>

using namespace cocos2d;

namespace {

Vec2 mapPosition(const sts::Node& node, const Vec2& center)
{
    using Kind = sts::NodeKind;
    if (node.kind == Kind::Start)
    {
        return center + Vec2(0.f, 229.f);
    }
    if (node.kind == Kind::Boss)
    {
        return center + Vec2(0.f, -203.f);
    }
    return center + Vec2((static_cast<float>(node.lane) - 2.f) * 192.f,
        229.f - static_cast<float>(node.row) * 72.f);
}

const char* nodeName(sts::NodeKind type)
{
    using Kind = sts::NodeKind;
    switch (type)
    {
    case Kind::Start: return u8"起点";
    case Kind::Fight: return u8"战斗";
    case Kind::Elite: return u8"精英";
    case Kind::Chest: return u8"宝箱";
    case Kind::Rest: return u8"休息";
    case Kind::Boss: return u8"首领";
    }
    return "";
}

} // namespace

MapScene* MapScene::createScene(std::shared_ptr<AdventureSession> session, std::string message)
{
    auto scene = new MapScene();
    try
    {
        if (!scene->init(std::move(session), std::move(message)))
        {
            delete scene;
            return nullptr;
        }
    }
    catch (...)
    {
        // init() may throw after allocating Cocos children. Release the
        // partially initialized scene before propagating the failure.
        delete scene;
        throw;
    }
    scene->autorelease();
    return scene;
}
bool MapScene::init(std::shared_ptr<AdventureSession> session, std::string message)
{
    if (!session || !Scene::init())
    {
        return false;
    }

    session_ = std::move(session);
    MenuUI::addBackground(*this);
    const auto center = MenuUI::center();
    const auto& run = session_->run;
    const auto& map = run.map();
    const auto reachable = run.reachableNodes();
    const auto& visited = run.visitedNodes();
    MenuUI::addLabel(*this, u8"冒险地图", 30.f, center + Vec2(0.f, 306.f));
    MenuUI::addLabel(*this, u8"生命 " + std::to_string(run.hp()) + u8"　牌组 " +
        std::to_string(run.deck().size()) + u8" 张", 18.f, center + Vec2(0.f, 274.f));

    auto edges = DrawNode::create();
    guide_ = DrawNode::create();
    for (const auto& node : map)
    {
        for (const int next : node.next)
        {
            const auto& destination = map.at(static_cast<std::size_t>(next));
            const auto color = node.id == run.currentNode() ? Color4F(0.56f, 0.77f, 0.78f, 1.f) :
                Color4F(0.27f, 0.38f, 0.44f, 1.f);
            const auto source = mapPosition(node, center);
            const auto target = mapPosition(destination, center);
            edges->drawSegment(source, target, 1.5f, color);
            if (node.id == run.currentNode() &&
                std::find(reachable.begin(), reachable.end(), next) != reachable.end())
            {
                guide_->drawSegment(source, target, 4.f, Color4F(1.f, 0.88f, 0.59f, 1.f));
            }
        }
    }
    addChild(edges);
    guide_->setVisible(false);
    addChild(guide_);

    for (const auto& node : map)
    {
        const bool current = node.id == run.currentNode();
        const bool canEnter = std::find(reachable.begin(), reachable.end(), node.id) != reachable.end();
        const bool cleared = std::find(visited.begin(), visited.end(), node.id) != visited.end();

        auto name = std::string(nodeName(node.kind));
        if (current)
        {
            name += u8" · 当前";
        }
        else if (cleared)
        {
            name += u8" · 已访问";
        }

        else if (canEnter)
        {
            name = u8"↓ " + name + u8" · 可前往";
        }

        auto button = MenuUI::addButton(*this, name, mapPosition(node, center));
        button->setContentSize({144.f, 42.f});
        button->setTitleFontSize(17);
        button->setTitleColor(current ? Color3B(254, 214, 132) :
            (canEnter ? Color3B(220, 250, 245) : Color3B(161, 170, 179)));
        if (!current && !canEnter)
        {
            button->setColor(Color3B(132, 144, 152));
        }
        button->addClickEventListener([this, id = node.id](Ref*) { selectNode(id); });
        nodeButtons_.push_back(button);
    }

    if (message.empty())
    {
        message = reachable.empty() ? u8"暂无可前往的节点。" : u8"请选择标有「↓ 可前往」的节点。";
    }
    if (run.phase() == sts::Phase::Won)
    {
        message = u8"冒险完成。";
    }
    else if (run.phase() == sts::Phase::Lost)
    {
        message = u8"冒险结束。";
    }
    feedback_ = MenuUI::addLabel(*this, message, 17.f, center + Vec2(0.f, -256.f));
    auto back = MenuUI::addButton(*this, u8"返回主菜单", center + Vec2(-412.f, -304.f));
    back->setContentSize({180.f, 44.f});
    back->setTitleFontSize(18);
    back->addClickEventListener([](Ref*) { Director::getInstance()->popScene(); });

    retry_ = MenuUI::addButton(*this, u8"重试进入节点", center + Vec2(0.f, -304.f));
    retry_->setVisible(run.phase() == sts::Phase::Battle || run.phase() == sts::Phase::Rest
        || run.phase() == sts::Phase::Chest);
    retry_->addClickEventListener([this](Ref*) {
        if (!chestResult_.empty() && session_->run.phase() == sts::Phase::MapSelect)
        {
            retryMapAfterChest();
            return;
        }
        openNode();
    });

    retrySave_ = MenuUI::addButton(*this, u8"存档失败 · 重试写档", center + Vec2(405.f, -304.f));
    retrySave_->setContentSize({230.f, 44.f});
    retrySave_->setTitleFontSize(18);
    retrySave_->setVisible(session_->savePending());
    retrySave_->addClickEventListener([this](Ref*) {
        if (session_->retrySave())
        {
            retrySave_->setVisible(false);
            feedback_->setString(u8"进度已保存。");
        }
        else
        {
            feedback_->setString(u8"写档失败，原存档仍保留。");
        }
    });
    return true;
}

void MapScene::selectNode(int id)
{
    const auto reachable = session_->run.reachableNodes();
    if (opening_ || overlay_ || !isRunning() || session_->run.phase() != sts::Phase::MapSelect)
    {
        return;
    }
    if (std::find(reachable.begin(), reachable.end(), id) == reachable.end())
    {
        guide_->setVisible(!reachable.empty());
        feedback_->setString(reachable.empty() ? u8"此处不可达，当前没有可前往的节点。" :
            u8"此处不可达。请沿加粗路线选择标有「↓ 可前往」的节点。");
        return;
    }
    guide_->setVisible(false);

    const auto type = session_->run.map().at(static_cast<std::size_t>(id)).kind;
    if (type == sts::NodeKind::Boss && !session_->saveCheckpoint())
    {
        retrySave_->setVisible(session_->savePending());
        feedback_->setString(u8"未能保存首领战前的进度，请重试。");
        return;
    }

    const auto entered = session_->run.enterNode(id);
    if (entered.code != sts::Error::Ok)
    {
        feedback_->setString(entered.message);
        return;
    }
    for (auto button : nodeButtons_)
    {
        button->setEnabled(false);
    }
    openNode();
}

void MapScene::openNode()
{
    if (opening_ || overlay_ || !isRunning())
    {
        return;
    }
    try
    {
        switch (session_->run.phase())
        {
        case sts::Phase::Battle:
            openBattle();
            break;
        case sts::Phase::Rest:
            if (auto rest = RestScene::createScene(session_))
            {
                opening_ = true;
                Director::getInstance()->replaceScene(rest);
            }
            else
            {
                feedback_->setString(u8"无法打开篝火。");
                retry_->setVisible(true);
            }
            break;
        case sts::Phase::Chest:
            showChest();
            break;
        default:
            break;
        }
    }
    catch (const std::exception& error)
    {
        // Scene construction can fail after a node has already been entered.
        // Keep the map usable so the same node can be opened again.
        if (overlay_)
        {
            overlay_->removeFromParent();
            overlay_ = nullptr;
        }
        chestFeedback_ = nullptr;
        opening_ = false;
        retry_->setVisible(true);
        feedback_->setString(std::string(u8"无法打开当前节点：") + error.what());
    }
    catch (...)
    {
        if (overlay_)
        {
            overlay_->removeFromParent();
            overlay_ = nullptr;
        }
        chestFeedback_ = nullptr;
        opening_ = false;
        retry_->setVisible(true);
        feedback_->setString(u8"无法打开当前节点，请重试或返回主菜单。");
    }
}

void MapScene::openBattle()
{
    if (opening_ || !isRunning())
    {
        return;
    }

    opening_ = true;
    retry_->setVisible(false);
    const auto input = session_->run.battleInput();
    if (!input)
    {
        feedback_->setString(u8"暂无可进入的战斗，请重试或返回主菜单。");
        retry_->setVisible(true);
        opening_ = false;
        return;
    }

    const auto begun = session_->data->beginBattle(*input);
    if (begun.code != sts::Error::Ok)
    {
        feedback_->setString(begun.message);
        retry_->setVisible(true);
        opening_ = false;
        return;
    }

    auto battle = BattleScene::createScene(session_->data, [session = session_](const sts::BattleResult& result) {
        if (session->run.phase() == sts::Phase::Battle)
        {
            const auto finished = session->run.finishBattle(result);
            if (finished.code != sts::Error::Ok)
            {
                return finished;
            }
        }

        Scene* next = nullptr;
        switch (session->run.phase())
        {
        case sts::Phase::Reward: next = RewardScene::createScene(session); break;
        case sts::Phase::Won:
        case sts::Phase::Lost:
        {
            const auto& run = session->run;
            const auto won = run.phase() == sts::Phase::Won;
            const auto character = run.character();
            ResultScene::Summary summary{won, character ? character->name : u8"未知角色",
                run.currentNode(), 0, run.deck().size(), {}};
            for (const auto nodeId : run.visitedNodes())
            {
                const auto kind = run.map().at(static_cast<std::size_t>(nodeId)).kind;
                if ((kind == sts::NodeKind::Fight || kind == sts::NodeKind::Elite || kind == sts::NodeKind::Boss) &&
                    (won || nodeId != run.currentNode()))
                {
                    ++summary.wins;
                }
            }
            for (const auto& relic : run.relics())
            {
                summary.relics.push_back(session->data->relicName(relic).value_or(relic));
            }
            next = ResultScene::createScene(summary, [session] {
                return session->clearOwnedSave() ?
                    std::string{} : std::string(u8"无法清除已结束对局的存档，请重试。");
            });
            break;
        }
        default: break;
        }
        if (!next)
        {
            return sts::Result{sts::Error::BadResult, u8"无法打开战斗后续场景。"};
        }
        Director::getInstance()->replaceScene(next);
        return sts::Result{};
    });
    if (battle)
    {
        Director::getInstance()->replaceScene(battle);
    }
    else
    {
        feedback_->setString(u8"无法打开战斗界面。");
        retry_->setVisible(true);
        opening_ = false;
    }
}

void MapScene::showChest()
{
    const auto offer = session_->run.chestOffer();
    if (!offer)
    {
        feedback_->setString(u8"无法加载宝箱。");
        retry_->setVisible(true);
        return;
    }

    retry_->setVisible(false);
    const auto director = Director::getInstance();
    const auto area = director->getVisibleSize();
    const auto center = Vec2(area.width / 2.f, area.height / 2.f);
    overlay_ = ui::Layout::create();
    overlay_->setContentSize(area);
    overlay_->setPosition(director->getVisibleOrigin());
    overlay_->setTouchEnabled(true);
    overlay_->setSwallowTouches(true);
    overlay_->setBackGroundColorType(ui::Layout::BackGroundColorType::SOLID);
    overlay_->setBackGroundColor(Color3B(20, 29, 40));
    overlay_->setBackGroundColorOpacity(238);
    addChild(overlay_, 10);
    MenuUI::addLabel(*overlay_, u8"宝箱", 34.f, center + Vec2(0.f, 110.f));
    const auto name = offer->relic ? session_->data->relicName(*offer->relic).value_or(*offer->relic)
        : std::string(u8"没有可领取的新遗物。");
    MenuUI::addLabel(*overlay_, name, 23.f, center + Vec2(0.f, 47.f));
    if (offer->relic)
    {
        auto claim = MenuUI::addButton(*overlay_, u8"领取遗物", center + Vec2(0.f, -15.f));
        claim->addClickEventListener([this, offer = *offer](Ref*) { resolveChest(offer, true); });
    }
    auto close = MenuUI::addButton(*overlay_, offer->relic ? u8"跳过" : u8"返回地图",
        center + Vec2(0.f, -78.f));
    close->addClickEventListener([this, offer = *offer](Ref*) { resolveChest(offer, false); });
    chestFeedback_ = MenuUI::addLabel(*overlay_, "", 18.f, center + Vec2(0.f, -134.f));
}

void MapScene::resolveChest(const sts::ChestOffer& offer, bool claim)
{
    if (opening_ || !isRunning() || Director::getInstance()->getRunningScene() != this)
    {
        return;
    }
    if (chestResult_.empty())
    {
        try
        {
            // Build all display text before committing the one-shot chest action.
            std::string resultMessage = claim && offer.relic ?
                u8"已领取遗物「" + session_->data->relicName(*offer.relic).value_or(*offer.relic) + u8"」。" :
                std::string(u8"已离开宝箱。");
            const auto result = claim && offer.relic ? session_->run.takeRelic(offer.id, *offer.relic)
                : session_->run.skipChest(offer.id);
            if (result.code != sts::Error::Ok)
            {
                chestFeedback_->setString(result.message);
                return;
            }
            chestResult_ = std::move(resultMessage);
            session_->saveCheckpoint();
        }
        catch (const std::exception& error)
        {
            // If the action was not committed, keep the offer open for retry.
            // If it was committed, chestResult_ prevents a second claim/skip.
            if (chestResult_.empty())
            {
                chestFeedback_->setString(std::string(u8"宝箱操作失败：") + error.what());
                return;
            }
        }
        catch (...)
        {
            if (chestResult_.empty())
            {
                chestFeedback_->setString(u8"宝箱操作失败，请重试。");
                return;
            }
        }
    }
    // The chest action is already committed. Guard the transition and keep
    // a reachable map-level retry if scene construction throws or returns null.
    opening_ = true;
    std::string failure;
    try
    {
        if (auto map = MapScene::createScene(session_, chestResult_))
        {
            Director::getInstance()->replaceScene(map);
            return;
        }
        failure = u8"宝箱已结算，但地图暂时无法打开。可重试返回地图。";
    }
    catch (const std::exception& error)
    {
        failure = std::string(u8"宝箱已结算，返回地图失败：") + error.what();
    }
    catch (...)
    {
        failure = u8"宝箱已结算，但返回地图失败。可重试或返回主菜单。";
    }

    opening_ = false;
    if (overlay_)
    {
        overlay_->removeFromParent();
        overlay_ = nullptr;
    }
    chestFeedback_ = nullptr;
    feedback_->setString(failure);
    retry_->setVisible(true);
}

void MapScene::retryMapAfterChest()
{
    if (opening_ || chestResult_.empty() || !isRunning() ||
        session_->run.phase() != sts::Phase::MapSelect)
    {
        return;
    }

    opening_ = true;
    retry_->setVisible(false);
    try
    {
        if (auto map = MapScene::createScene(session_, chestResult_))
        {
            Director::getInstance()->replaceScene(map);
            return;
        }
        feedback_->setString(u8"地图创建失败，请再次重试或返回主菜单。");
    }
    catch (const std::exception& error)
    {
        feedback_->setString(std::string(u8"返回地图失败：") + error.what());
    }
    catch (...)
    {
        feedback_->setString(u8"返回地图失败，请再次重试或返回主菜单。");
    }
    opening_ = false;
    retry_->setVisible(true);
}
