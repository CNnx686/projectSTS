#pragma once

#include "AdventureSession.h"
#include "cocos2d.h"
#include "ui/CocosGUI.h"

class CharacterSelectScene : public cocos2d::Scene {
public:
    CREATE_FUNC(CharacterSelectScene);
    bool init() override;

private:
    void startRun();

    std::shared_ptr<AdventureSession> session_;
    std::string selected_;
    cocos2d::ui::Button* start_ = nullptr;
    cocos2d::Label* feedback_ = nullptr;
};
