#pragma once

#include "cocos2d.h"

#include <functional>

class MainMenuScene : public cocos2d::Scene {
public:
    using Action = std::function<void()>;

    static MainMenuScene* createScene(Action newGame = {}, Action continueGame = {},
        Action openLobby = {});

private:
    bool init(Action newGame, Action continueGame, Action openLobby);
    void showFeedback(const std::string& message);

    cocos2d::Label* feedback_ = nullptr;
};
