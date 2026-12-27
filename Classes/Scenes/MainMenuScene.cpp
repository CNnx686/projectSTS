#include "MainMenuScene.h"

#include "Audio/GameAudio.h"
#include "MapScene.h"
#include "ExpeditionUI.h"
#include "SettingsScene.h"

#include <array>
#include <utility>

using namespace cocos2d;

namespace {

std::shared_ptr<AdventureSession> readAdventure(sts::SaveStatus& status, std::string& error) try {
    const auto saved = AdventureSession::saveSlot().load();
    status = saved.status;
    if (status != sts::SaveStatus::Ok) {
        return nullptr;
    }
    if (!saved.snapshot) {
        status = sts::SaveStatus::Corrupt;
        return nullptr;
    }
    // Distinguish invalid content from an incompatible or corrupt save.
    error = u8"游戏内容加载失败，请检查 Resources 中的配置和 Schema 后重试。";
    auto session = std::make_shared<AdventureSession>();
    error.clear();
    status = session->restore(*saved.snapshot);
    return status == sts::SaveStatus::Ok ? session : nullptr;
} catch (const std::exception& cause) {
    cocos2d::log("Continue failed: %s", cause.what());
    status = sts::SaveStatus::IoError;
    return nullptr;
}

const char* saveStatusMessage(sts::SaveStatus status) {
    switch (status) {
    case sts::SaveStatus::Missing:
        return u8"未找到存档。";
    case sts::SaveStatus::Corrupt:
        return u8"存档损坏，无法继续。";
    case sts::SaveStatus::Incompatible:
        return u8"存档版本不兼容，无法继续。";
    case sts::SaveStatus::IoError:
        return u8"无法读取存档，请检查文件权限后重试。";
    default:
        return "";
    }
}

} // namespace

MainMenuScene* MainMenuScene::createScene(Action newGame, Action continueGame, Action openLobby) {
    auto scene = new MainMenuScene();
    if (!scene->init(std::move(newGame), std::move(continueGame), std::move(openLobby))) {
        delete scene;
        return nullptr;
    }

    scene->autorelease();
    return scene;
}

bool MainMenuScene::init(Action newGame, Action continueGame, Action openLobby) {
    if (!Scene::init()) {
        return false;
    }

    using namespace ExpeditionUI;
    backdrop(*this, 28);
    const auto center = MenuUI::center();
    const Vec2 axis = center + Vec2(-275, 0);
    halo(*this, center + Vec2(293, 10), 246);
    portrait(*this, "lainly", center + Vec2(345, -82), 688);
    portrait(*this, "hayek", center + Vec2(189, -107), 792);
    auto mist = LayerGradient::create(Color4B(6, 14, 16, 0), Color4B(6, 14, 16, 235));
    mist->setContentSize({1280, 174});
    mist->setPosition(center - Vec2(640, 360));
    addChild(mist);
    for (int i = 0; i < 3; ++i) {
        auto letter = text(*this, std::array<const char*, 3>{u8"向", u8"尽", u8"头"}[i], 103,
                           axis + Vec2((i - 1) * 115.f, 184), paper, true);
        letter->enableBold();
    }
    rule(*this, axis + Vec2(0, 104), 164);
    auto newButton = button(*this, u8"新游戏", axis + Vec2(0, 38), {334, 64}, Style::Gold, 28);
    newButton->addClickEventListener([this, action = std::move(newGame)](Ref*) {
        GameAudio::playMenuEffect();
        if (action) {
            action();
        } else {
            showFeedback(u8"选角暂未开放。");
        }
    });

    continue_ = button(*this, u8"继续游戏", axis + Vec2(0, -42), {334, 58});
    useSaveSlot_ = !continueGame;
    continue_->setEnabled(!useSaveSlot_);
    continue_->addClickEventListener([this, action = std::move(continueGame)](Ref*) {
        GameAudio::playMenuEffect();
        if (action) {
            action();
        } else {
            loadAdventure();
        }
    });

    auto lobbyButton = button(*this, u8"联机", axis + Vec2(0, -116), {334, 58});
    lobbyButton->addClickEventListener([this, action = std::move(openLobby)](Ref*) {
        GameAudio::playMenuEffect();
        if (action) {
            action();
        } else {
            showFeedback(u8"联机大厅暂未开放。");
        }
    });

    auto settingsButton = button(*this, u8"设置", axis + Vec2(-88, -195), {152, 48}, Style::Plain, 21);
    settingsButton->addClickEventListener([this](Ref*) {
        GameAudio::playMenuEffect();
        if (auto settings = SettingsScene::create()) {
            showFeedback("");
            Director::getInstance()->pushScene(settings);
        } else {
            showFeedback(u8"无法打开设置。");
        }
    });

    auto exitButton = button(*this, u8"退出游戏", axis + Vec2(88, -195), {152, 48}, Style::Plain, 21);
    exitButton->addClickEventListener([](Ref*) { Director::getInstance()->end(); });

    feedback_ = text(*this, "", 19, axis + Vec2(0, -265), gold);
    constrain(feedback_, 510, 62);
    return true;
}

void MainMenuScene::onEnter() {
    Scene::onEnter();
    GameAudio::playMenuMusic();
    if (useSaveSlot_) {
        refreshSave();
    }
}

void MainMenuScene::refreshSave() {
    sts::SaveStatus status;
    std::string error;
    const auto session = readAdventure(status, error);
    ExpeditionUI::enabled(continue_, static_cast<bool>(session));
    showFeedback(status == sts::SaveStatus::Missing ? u8"暂无存档，开始一段新冒险吧。"
                                                    : (error.empty() ? saveStatusMessage(status) : error));
}

void MainMenuScene::loadAdventure() {
    if (Director::getInstance()->getRunningScene() != this || !continue_->isEnabled()) {
        return;
    }
    sts::SaveStatus status;
    std::string error;
    const auto session = readAdventure(status, error);
    if (!session) {
        ExpeditionUI::enabled(continue_, false);
        showFeedback(error.empty() ? saveStatusMessage(status) : error);
        return;
    }
    if (auto map = MenuUI::prepareScene(
            [&] { return MapScene::createScene(session, u8"已读取进度，请继续选路。"); })) {
        continue_->setEnabled(false);
        Director::getInstance()->pushScene(map);
        return;
    }
    showFeedback(u8"无法打开存档地图，请重试。");
}

void MainMenuScene::showFeedback(const std::string& message) {
    feedback_->setString(message);
}
