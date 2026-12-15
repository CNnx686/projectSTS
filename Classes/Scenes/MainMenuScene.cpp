#include "MainMenuScene.h"

#include "Audio/GameAudio.h"
#include "MenuUI.h"
#include "SettingsScene.h"

#include <utility>

using namespace cocos2d;

MainMenuScene* MainMenuScene::createScene(Action newGame, Action continueGame, Action openLobby)
{
    auto scene = new MainMenuScene();
    if (!scene->init(std::move(newGame), std::move(continueGame), std::move(openLobby)))
    {
        delete scene;
        return nullptr;
    }

    scene->autorelease();
    return scene;
}

bool MainMenuScene::init(Action newGame, Action continueGame, Action openLobby)
{
    if (!Scene::init())
    {
        return false;
    }

    MenuUI::addBackground(*this);
    const auto center = MenuUI::center();
    MenuUI::addLabel(*this, u8"向尽头", 52.f, center + Vec2(0.f, 224.f));

    auto newButton = MenuUI::addButton(*this, u8"新游戏", center + Vec2(0.f, 130.f));
    newButton->addClickEventListener([this, action = std::move(newGame)](Ref*) {
        GameAudio::playMenuEffect();
        if (action)
        {
            action();
        }
        else
        {
            showFeedback(u8"选角暂未开放。");
        }
    });

    auto continueButton = MenuUI::addButton(*this, u8"继续游戏", center + Vec2(0.f, 63.f));
    continueButton->setEnabled(static_cast<bool>(continueGame));
    if (continueGame)
    {
        continueButton->addClickEventListener([action = std::move(continueGame)](Ref*) {
            GameAudio::playMenuEffect();
            action();
        });
    }
    else
    {
        continueButton->setTitleColor(Color3B(164, 176, 185));
    }

    auto lobbyButton = MenuUI::addButton(*this, u8"联机", center + Vec2(0.f, -4.f));
    lobbyButton->addClickEventListener([this, action = std::move(openLobby)](Ref*) {
        GameAudio::playMenuEffect();
        if (action)
        {
            action();
        }
        else
        {
            showFeedback(u8"联机大厅暂未开放。");
        }
    });

    auto settingsButton = MenuUI::addButton(*this, u8"设置", center + Vec2(0.f, -71.f));
    settingsButton->addClickEventListener([this](Ref*) {
        GameAudio::playMenuEffect();
        if (auto settings = SettingsScene::create())
        {
            showFeedback("");
            Director::getInstance()->pushScene(settings);
        }
        else
        {
            showFeedback(u8"无法打开设置。");
        }
    });

    auto exitButton = MenuUI::addButton(*this, u8"退出游戏", center + Vec2(0.f, -138.f));
    exitButton->addClickEventListener([](Ref*) { Director::getInstance()->end(); });

    feedback_ = MenuUI::addLabel(*this, "", 18.f, center + Vec2(0.f, -220.f));
    return true;
}

void MainMenuScene::showFeedback(const std::string& message)
{
    feedback_->setString(message);
}
