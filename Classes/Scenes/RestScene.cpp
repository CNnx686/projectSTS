#include "RestScene.h"

#include "MapScene.h"
#include "MenuUI.h"

#include <algorithm>
#include <exception>
#include <utility>

using namespace cocos2d;

RestScene* RestScene::createScene(std::shared_ptr<AdventureSession> session)
{
    auto scene = new RestScene();
    try
    {
        if (!scene->init(std::move(session)))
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
bool RestScene::init(std::shared_ptr<AdventureSession> session)
{
    if (!session || session->run.phase() != sts::Phase::Rest || !Scene::init())
    {
        return false;
    }
    session_ = std::move(session);
    MenuUI::addBackground(*this);
    const auto center = MenuUI::center();
    const auto& run = session_->run;
    const auto character = run.character();
    const auto health = u8"当前生命 " + std::to_string(run.hp()) + (character ?
        u8" / " + std::to_string(character->maxHp) : "");
    MenuUI::addLabel(*this, u8"篝火", 40.f, center + Vec2(0.f, 269.f));
    MenuUI::addLabel(*this, health, 20.f, center + Vec2(0.f, 216.f));
    MenuUI::addLabel(*this, u8"休息回血，或从牌组移除一张牌。", 18.f, center + Vec2(0.f, 177.f));

    const auto actionId = run.nodeActionId();
    auto heal = MenuUI::addButton(*this, u8"回复 30% 最大生命", center + Vec2(-280.f, 95.f));
    heal->addClickEventListener([this, actionId](Ref*) {
        apply([this, actionId] { return session_->run.restHeal(actionId); }, u8"已在篝火休息。");
    });

    const auto& deck = run.deck();
    const bool canRemove = deck.size() > 5;
    auto remove = MenuUI::addButton(*this, u8"删牌 · 移除一张牌", center + Vec2(-280.f, 25.f));
    auto heading = MenuUI::addLabel(*this, u8"移除一张牌 · 当前 " + std::to_string(deck.size()) + u8" 张",
        20.f, center + Vec2(232.f, 123.f));
    auto list = ui::ScrollView::create();
    list->setDirection(ui::ScrollView::Direction::VERTICAL);
    list->setContentSize({440.f, 294.f});
    list->setPosition(center + Vec2(12.f, -196.f));
    list->setBounceEnabled(true);
    list->setBackGroundColorType(ui::Layout::BackGroundColorType::SOLID);
    list->setBackGroundColor(Color3B(23, 33, 46));
    const auto innerHeight = std::max(294.f, 48.f * static_cast<float>(deck.size()));
    list->setInnerContainerSize({440.f, innerHeight});
    addChild(list);
    heading->setVisible(false);
    list->setVisible(false);
    auto confirm = MenuUI::addButton(*this, u8"确认删牌", center + Vec2(232.f, -235.f));
    confirm->setVisible(false);
    confirm->setEnabled(false);
    remove->addClickEventListener([this, canRemove, list, heading, confirm](Ref*) {
        if (!canRemove)
        {
            feedback_->setString(u8"牌组太薄，至少保留 5 张牌。");
            return;
        }
        heading->setVisible(true);
        list->setVisible(true);
        confirm->setVisible(true);
        feedback_->setString(u8"点选一张牌，然后确认删除。");
    });
    for (std::size_t index = 0; index < deck.size(); ++index)
    {
        const auto card = session_->data->card(deck[index]);
        const auto name = card ? card->name : deck[index];
        auto item = MenuUI::addButton(*list, std::to_string(index + 1) + u8" · " + name,
            {220.f, innerHeight - 24.f - 48.f * static_cast<float>(index)});
        item->setContentSize({400.f, 40.f});
        item->setTitleFontSize(18);
        item->addClickEventListener([this, confirm, index, name](Ref*) {
            selected_ = index;
            selectedName_ = name;
            confirm->setEnabled(true);
            feedback_->setString(u8"已选「" + name + u8"」，请确认。");
        });
    }
    list->jumpToTop();
    confirm->addClickEventListener([this, actionId](Ref*) {
        if (selected_)
        {
            apply([this, actionId] { return session_->run.removeCardAt(actionId, *selected_); },
                u8"已移除「" + selectedName_ + u8"」。");
        }
    });

    feedback_ = MenuUI::addLabel(*this, canRemove ? u8"选定后即完成当前篝火。" :
        u8"牌组须保留至少 5 张牌，可选择回血。", 18.f, center + Vec2(0.f, -300.f));
    return true;
}

void RestScene::apply(const std::function<sts::Result()>& action, const std::string& message)
{
    if (!isRunning() || Director::getInstance()->getRunningScene() != this)
    {
        return;
    }
    if (!committed_)
    {
        const auto result = action();
        if (result.code != sts::Error::Ok)
        {
            feedback_->setString(result.message);
            return;
        }
        committed_ = true;
        mapMessage_ = message;
        try
        {
            session_->saveCheckpoint();
        }
        catch (const std::exception& error)
        {
            feedback_->setString(std::string(u8"篝火操作已完成，但存档失败：") + error.what());
        }
        catch (...)
        {
            feedback_->setString(u8"篝火操作已完成，但存档失败。");
        }
    }
    openMap();
}

void RestScene::openMap()
{
    if (openingMap_ || !isRunning() ||
        Director::getInstance()->getRunningScene() != this)
    {
        return;
    }

    openingMap_ = true;
    try
    {
        if (auto map = MapScene::createScene(session_, mapMessage_))
        {
            Director::getInstance()->replaceScene(map);
            return;
        }
        feedback_->setString(u8"已完成篝火操作，但地图暂时无法打开。可再次点击当前操作重试。");
    }
    catch (const std::exception& error)
    {
        feedback_->setString(std::string(u8"篝火操作已完成，返回地图失败：") + error.what());
    }
    catch (...)
    {
        feedback_->setString(u8"篝火操作已完成，但返回地图失败。可再次点击当前操作重试。");
    }
    openingMap_ = false;
}
