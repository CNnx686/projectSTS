#pragma once

#include "AdventureSession.h"
#include "cocos2d.h"
#include "ui/UIButton.h"

#include <string>

class RewardScene : public cocos2d::Scene {
public:
    static RewardScene* createScene(std::shared_ptr<AdventureSession> session);

private:
    bool init(std::shared_ptr<AdventureSession> session);
    void resolve(sts::OfferId id, const std::optional<sts::CardId>& card);
    void openMap();

    std::shared_ptr<AdventureSession> session_;
    cocos2d::Label* feedback_ = nullptr;
    cocos2d::ui::Button* retryMap_ = nullptr;
    std::string mapMessage_;
    bool resolving_ = false;
    bool openingMap_ = false;
};
