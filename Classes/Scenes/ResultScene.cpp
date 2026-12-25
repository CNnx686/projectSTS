#include "ResultScene.h"

#include "MenuUI.h"

#include <exception>
#include <utility>

using namespace cocos2d;

ResultScene* ResultScene::createScene(const Summary& summary, ReturnToMenu onReturn)
{
    auto scene = new ResultScene();
    try
    {
        if (!scene->init(summary, std::move(onReturn)))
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
bool ResultScene::init(const Summary& summary, ReturnToMenu onReturn)
{
    if (!Scene::init())
    {
        return false;
    }

    MenuUI::addBackground(*this);
    const auto center = MenuUI::center();
    MenuUI::addLabel(*this, summary.won ? u8"冒险通关" : u8"战斗失败", 43.f, center + Vec2(0.f, 211.f));
    MenuUI::addLabel(*this, summary.character, 23.f, center + Vec2(0.f, 147.f));
    MenuUI::addLabel(*this, u8"到达节点 " + std::to_string(summary.node) + u8"　胜利 "
        + std::to_string(summary.wins) + u8" 场", 19.f, center + Vec2(0.f, 85.f));
    MenuUI::addLabel(*this, u8"本局牌组 " + std::to_string(summary.deckSize) + u8" 张", 19.f,
        center + Vec2(0.f, 45.f));

    std::string relics = u8"遗物";
    if (summary.relics.empty())
    {
        relics += u8" · 无";
    }
    for (const auto& name : summary.relics)
    {
        relics += u8" · " + name;
    }
    auto relicList = MenuUI::addLabel(*this, relics, 18.f, center + Vec2(0.f, -21.f));
    relicList->setDimensions(406.f, 75.f);
    relicList->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);

    auto feedback = MenuUI::addLabel(*this, "", 18.f, center + Vec2(0.f, -104.f));
    auto back = MenuUI::addButton(*this, u8"返回主菜单", center + Vec2(0.f, -178.f));
    back->addClickEventListener([this, back, feedback, done = !static_cast<bool>(onReturn),
        action = std::move(onReturn)](Ref*) mutable {
        if (Director::getInstance()->getRunningScene() != this || !back->isEnabled())
        {
            return;
        }
        if (!done)
        {
            std::string error;
            try
            {
                error = action();
            }
            catch (const std::exception& exception)
            {
                error = std::string(u8"清理存档失败：") + exception.what();
            }
            catch (...)
            {
                error = u8"清理存档失败，请重试。";
            }
            feedback->setString(error);
            if (!error.empty())
            {
                return;
            }
            done = true;
        }
        back->setEnabled(false);
        Director::getInstance()->popScene();
    });
    return true;
}
