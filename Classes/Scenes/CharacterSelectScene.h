#pragma once

#include "AdventureSession.h"
#include "cocos2d.h"
#include "ui/CocosGUI.h"

class CharacterSelectScene : public cocos2d::Scene {
public:
    CREATE_FUNC(CharacterSelectScene);
    bool init() override;

private:
    struct Choice {
        std::string id;
        std::string name;
        cocos2d::DrawNode* frame;
        cocos2d::Label* badge;
    };

    void select(std::size_t index);
    void startRun();

    std::shared_ptr<AdventureSession> session_;
    std::vector<Choice> choices_;
    std::string selected_;
    cocos2d::ui::Button* start_ = nullptr;
    cocos2d::Label* feedback_ = nullptr;
    bool starting_ = false;
};
