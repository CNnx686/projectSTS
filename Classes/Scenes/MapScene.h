#pragma once

#include "AdventureSession.h"
#include "cocos2d.h"
#include "ui/CocosGUI.h"

class MapScene : public cocos2d::Scene {
public:
    static MapScene* createScene(std::shared_ptr<AdventureSession> session, std::string message = {});

private:
    bool init(std::shared_ptr<AdventureSession> session, std::string message);
    void selectNode(int id);
    void openBattle();
    void showPlaceholder(sts::NodeKind type);

    std::shared_ptr<AdventureSession> session_;
    cocos2d::DrawNode* guide_ = nullptr;
    cocos2d::Label* feedback_ = nullptr;
    cocos2d::ui::Button* retry_ = nullptr;
    cocos2d::ui::Layout* overlay_ = nullptr;
    std::vector<cocos2d::ui::Button*> nodeButtons_;
    bool opening_ = false;
};
