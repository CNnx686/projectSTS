#pragma once

#include "cocos2d.h"
#include "ui/UIButton.h"

#include <functional>

class MainMenuScene : public cocos2d::Scene {
public:
    using Action = std::function<void()>;

    static MainMenuScene* createScene(Action newGame = {}, Action continueGame = {},
        Action openLobby = {});

    void onEnter() override;

private:
    bool init(Action newGame, Action continueGame, Action openLobby);
    void showFeedback(const std::string& message);

    void loadAdventure();
    void refreshSave();

    cocos2d::ui::Button* continue_ = nullptr;
    bool useSaveSlot_ = false;
    cocos2d::Label* feedback_ = nullptr;
};
