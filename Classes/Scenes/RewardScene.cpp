#include "RewardScene.h"

#include "MapScene.h"
#include "MenuUI.h"
#include "Views/CardView.h"

#include <utility>
#include <exception>

using namespace cocos2d;

RewardScene* RewardScene::createScene(std::shared_ptr<AdventureSession> session)
{
    auto scene = new RewardScene();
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
bool RewardScene::init(std::shared_ptr<AdventureSession> session)
{
    if (!session || !Scene::init())
    {
        return false;
    }

    session_ = std::move(session);
    MenuUI::addBackground(*this);
    const auto center = MenuUI::center();
    MenuUI::addLabel(*this, u8"战斗奖励", 40.f, center + Vec2(0.f, 224.f));
    feedback_ = MenuUI::addLabel(*this, "", 18.f, center + Vec2(0.f, -133.f));
    retryMap_ = MenuUI::addButton(*this, u8"重试返回地图", center + Vec2(0.f, -278.f));
    retryMap_->setVisible(false);
    retryMap_->addClickEventListener([this](Ref*) { openMap(); });

    const auto offer = session_->run.currentOffer();
    if (!offer)
    {
        feedback_->setString(u8"无法加载当前奖励。");
        auto retry = MenuUI::addButton(*this, u8"重新读取奖励", center + Vec2(0.f, -213.f));
        retry->addClickEventListener([this](Ref*) {
            if (auto scene = RewardScene::createScene(session_))
            {
                Director::getInstance()->replaceScene(scene);
            }
        });
        return true;
    }

    const float count = static_cast<float>(offer->cards.size());
    MenuUI::addLabel(*this, count == 0 ? u8"暂无可选奖励" : u8"选一张牌加入牌组", 19.f,
        center + Vec2(0.f, 161.f));
    for (std::size_t index = 0; index < offer->cards.size(); ++index)
    {
        const auto& id = offer->cards[index];
        const auto card = session_->data->card(id);
        sts::Card unknown;
        unknown.name = u8"卡牌资料不可用";
        auto view = CardView::create(card.value_or(unknown), {196.f, 237.f}, !card);
        const float x = (static_cast<float>(index) - (count - 1.f) / 2.f) * 220.f;
        view->setPosition(center + Vec2(x, 14.f));
        if (card)
        {
            view->setTouchEnabled(true);
            view->addClickEventListener([this, offerId = offer->id, id](Ref*) {
                resolve(offerId, id);
            });
        }
        addChild(view);
    }

    auto skip = MenuUI::addButton(*this, u8"跳过", center + Vec2(0.f, -215.f));
    skip->addClickEventListener([this, offerId = offer->id](Ref*) { resolve(offerId, std::nullopt); });
    return true;
}

void RewardScene::resolve(sts::OfferId id, const std::optional<sts::CardId>& card)
{
    if (resolving_ || Director::getInstance()->getRunningScene() != this)
    {
        return;
    }

    const auto current = session_->run.currentOffer();
    if (!current || current->id != id)
    {
        feedback_->setString(u8"奖励已经更新，请重新进入。");
        return;
    }

    const auto before = session_->run.deck().size();
    const auto chosen = card ? session_->data->card(*card) : std::nullopt;
    const auto after = std::to_string(before + (card ? 1u : 0u));
    std::string nextMessage = card
        ? u8"已获得「" + (chosen ? chosen->name : *card) + u8"」，牌组 "
            + std::to_string(before) + u8" → " + after + u8" 张。"
        : u8"已跳过奖励，牌组保持 " + after + u8" 张。";

    resolving_ = true;
    try
    {
        const auto result = card ? session_->run.chooseReward(id, *card) : session_->run.skipReward(id);
        if (result.code != sts::Error::Ok)
        {
            resolving_ = false;
            feedback_->setString(result.message);
            return;
        }

        // Move the prebuilt message only after the one-shot reward is committed.
        mapMessage_ = std::move(nextMessage);
        try
        {
            session_->saveCheckpoint();
        }
        catch (const std::exception& error)
        {
            feedback_->setString(std::string(u8"奖励已结算，但存档失败：") + error.what());
        }
        catch (...)
        {
            feedback_->setString(u8"奖励已结算，但存档失败。");
        }
        openMap();
    }
    catch (const std::exception& error)
    {
        resolving_ = false;
        feedback_->setString(std::string(u8"奖励结算失败：") + error.what());
    }
    catch (...)
    {
        resolving_ = false;
        feedback_->setString(u8"奖励结算失败，请重试。");
    }
}

void RewardScene::openMap()
{
    if (Director::getInstance()->getRunningScene() != this)
    {
        return;
    }

    retryMap_->setVisible(false);
    try
    {
        if (auto map = MapScene::createScene(session_, mapMessage_))
        {
            Director::getInstance()->replaceScene(map);
            return;
        }
        feedback_->setString(u8"奖励已结算，无法打开地图。可重试返回地图。");
    }
    catch (const std::exception& error)
    {
        feedback_->setString(std::string(u8"返回地图失败：") + error.what());
    }
    catch (...)
    {
        feedback_->setString(u8"奖励已结算，但返回地图失败。可重试或返回主菜单。");
    }
    retryMap_->setVisible(true);
}
