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
    void openNode();
    void openBattle();
    void showChest();
    void resolveChest(const sts::ChestOffer& offer, bool claim);
    void retryMapAfterChest();

    std::shared_ptr<AdventureSession> session_;
    cocos2d::DrawNode* guide_ = nullptr;
    cocos2d::Label* feedback_ = nullptr;
    cocos2d::ui::Button* retry_ = nullptr;
    cocos2d::ui::Button* retrySave_ = nullptr;
    cocos2d::Label* chestFeedback_ = nullptr;
    std::string chestResult_;
    cocos2d::ui::Layout* overlay_ = nullptr;
    std::vector<cocos2d::ui::Button*> nodeButtons_;
    bool opening_ = false;
};
