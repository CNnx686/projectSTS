#include "MainMenuScene.h"

#include "Audio/GameAudio.h"
#include "MapScene.h"
#include "MenuUI.h"
#include "SettingsScene.h"

#include <exception>
#include <utility>

using namespace cocos2d;

namespace {

std::shared_ptr<AdventureSession> readAdventure(sts::SaveStatus& status)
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
    try
    {
        auto session = std::make_shared<AdventureSession>();
        status = session->restore(*saved.snapshot);
        return status == sts::SaveStatus::Ok ? session : nullptr;
    }
    catch (const std::exception&)
    {
        // Content loading can fail independently of the save file. Surface it
        // through the existing recoverable menu feedback instead of crashing.
        status = sts::SaveStatus::IoError;
        return nullptr;
    }
}

const char* saveStatusMessage(sts::SaveStatus status)
{
    switch (status)
    {
    case sts::SaveStatus::Missing: return u8"未找到存档。";
    case sts::SaveStatus::Corrupt: return u8"存档损坏，无法继续。";
    case sts::SaveStatus::Incompatible: return u8"存档版本不兼容，无法继续。";
    case sts::SaveStatus::IoError: return u8"无法读取存档或加载游戏内容，请检查文件与 Resources 目录后重试。";
    default: return "";
    }
}

} // namespace

MainMenuScene* MainMenuScene::createScene(Action newGame, Action continueGame, Action openLobby)
{
    auto scene = new MainMenuScene();
    try
    {
        if (!scene->init(std::move(newGame), std::move(continueGame), std::move(openLobby)))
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
    const auto session = readAdventure(status);
    continue_->setEnabled(static_cast<bool>(session));
    continue_->setTitleColor(session ? Color3B(235, 241, 246) : Color3B(164, 176, 185));
    showFeedback(status == sts::SaveStatus::Missing ? "" : saveStatusMessage(status));
}

void MainMenuScene::loadAdventure()
{
    if (Director::getInstance()->getRunningScene() != this || !continue_->isEnabled())
    {
        return;
    }
    sts::SaveStatus status;
    const auto session = readAdventure(status);
    if (!session)
    {
        continue_->setEnabled(false);
        continue_->setTitleColor(Color3B(164, 176, 185));
        showFeedback(saveStatusMessage(status));
        return;
    }
    try
    {
        if (auto map = MapScene::createScene(session, u8"已读取进度，请继续选路。"))
        {
            continue_->setEnabled(false);
            Director::getInstance()->pushScene(map);
            return;
        }
        showFeedback(u8"无法打开存档地图。");
    }
    catch (const std::exception& error)
    {
        showFeedback(std::string(u8"打开存档地图失败：") + error.what());
    }
    catch (...)
    {
        showFeedback(u8"打开存档地图失败，请检查游戏资源后重试。");
    }
}

void MainMenuScene::showFeedback(const std::string& message)
{
    feedback_->setString(message);
}
