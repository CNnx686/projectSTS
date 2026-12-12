#include "MapScene.h"

#include "BattleScene.h"
#include "MenuUI.h"
#include "RewardScene.h"

#include <algorithm>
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
    if (!scene->init(std::move(session), std::move(message)))
    {
        delete scene;
        return nullptr;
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

    retry_ = MenuUI::addButton(*this, u8"重试进入战斗", center + Vec2(0.f, -304.f));
    retry_->setVisible(run.phase() == sts::Phase::Battle);
    retry_->addClickEventListener([this](Ref*) { openBattle(); });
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
    if (type == sts::NodeKind::Chest || type == sts::NodeKind::Rest)
    {
        showPlaceholder(type);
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
    openBattle();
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
        feedback_->setString(u8"暂无可进入的战斗。");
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
        case sts::Phase::Lost: next = MapScene::createScene(session); break;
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

void MapScene::showPlaceholder(sts::NodeKind type)
{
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
    const char* message = type == sts::NodeKind::Chest ? u8"宝箱暂未开放。" : u8"休息点暂未开放。";
    MenuUI::addLabel(*overlay_, message, 25.f, center + Vec2(0.f, 43.f));
    auto close = MenuUI::addButton(*overlay_, u8"返回地图", center + Vec2(0.f, -41.f));
    close->addClickEventListener([this](Ref*) {
        scheduleOnce([this](float) {
            if (overlay_)
            {
                overlay_->removeFromParent();
                overlay_ = nullptr;
            }
        }, 0.f, "close-placeholder");
    });
}
