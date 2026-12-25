#include "MainMenuScene.h"

#include "Audio/GameAudio.h"
#include "MapScene.h"
#include "MenuUI.h"
#include "SettingsScene.h"

#include <utility>

using namespace cocos2d;

namespace {

std::shared_ptr<AdventureSession> readAdventure(sts::SaveStatus& status, std::string& error)
try
{
    const auto saved = AdventureSession::saveSlot().load();
    status = saved.status;
    if (status != sts::SaveStatus::Ok)
    {
        return nullptr;
    }
    if (!saved.snapshot)
    {
        status = sts::SaveStatus::Corrupt;
        return nullptr;
    }
    // Distinguish invalid content from an incompatible or corrupt save.
    error = u8"游戏内容加载失败，请检查 Resources 中的配置和 Schema 后重试。";
    auto session = std::make_shared<AdventureSession>();
    error.clear();
    status = session->restore(*saved.snapshot);
    return status == sts::SaveStatus::Ok ? session : nullptr;
}
catch (const std::exception& cause)
{
    cocos2d::log("Continue failed: %s", cause.what());
    status = sts::SaveStatus::IoError;
    return nullptr;
}

const char* saveStatusMessage(sts::SaveStatus status)
{
    switch (status)
    {
    case sts::SaveStatus::Missing: return u8"未找到存档。";
    case sts::SaveStatus::Corrupt: return u8"存档损坏，无法继续。";
    case sts::SaveStatus::Incompatible: return u8"存档版本不兼容，无法继续。";
    case sts::SaveStatus::IoError: return u8"无法读取存档，请检查文件权限后重试。";
    default: return "";
    }
}

} // namespace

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

    continue_ = MenuUI::addButton(*this, u8"继续游戏", center + Vec2(0.f, 63.f));
    useSaveSlot_ = !continueGame;
    continue_->setEnabled(!useSaveSlot_);
    continue_->addClickEventListener([this, action = std::move(continueGame)](Ref*) {
        GameAudio::playMenuEffect();
        if (action)
        {
            action();
        }
        else
        {
            loadAdventure();
        }
    });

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

void MainMenuScene::onEnter()
{
    Scene::onEnter();
    if (useSaveSlot_)
    {
        refreshSave();
    }
}

void MainMenuScene::refreshSave()
{
    sts::SaveStatus status;
    std::string error;
    const auto session = readAdventure(status, error);
    continue_->setEnabled(static_cast<bool>(session));
    continue_->setTitleColor(session ? Color3B(235, 241, 246) : Color3B(164, 176, 185));
    showFeedback(status == sts::SaveStatus::Missing ? "" : (error.empty() ? saveStatusMessage(status) : error));
}

void MainMenuScene::loadAdventure()
{
    if (Director::getInstance()->getRunningScene() != this || !continue_->isEnabled())
    {
        return;
    }
    sts::SaveStatus status;
    std::string error;
    const auto session = readAdventure(status, error);
    if (!session)
    {
        continue_->setEnabled(false);
        continue_->setTitleColor(Color3B(164, 176, 185));
        showFeedback(error.empty() ? saveStatusMessage(status) : error);
        return;
    }
    if (auto map = MenuUI::prepareScene([&] {
        return MapScene::createScene(session, u8"已读取进度，请继续选路。");
    }))
    {
        continue_->setEnabled(false);
        Director::getInstance()->pushScene(map);
        return;
    }
    showFeedback(u8"无法打开存档地图，请重试。");
}

void MainMenuScene::showFeedback(const std::string& message)
{
    feedback_->setString(message);
}
