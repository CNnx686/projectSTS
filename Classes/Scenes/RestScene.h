#pragma once

#include "AdventureSession.h"
#include "cocos2d.h"

#include <functional>
#include <optional>

class RestScene : public cocos2d::Scene {
public:
    static RestScene* createScene(std::shared_ptr<AdventureSession> session);

private:
    bool init(std::shared_ptr<AdventureSession> session);
    void apply(const std::function<sts::Result()>& action, const std::string& message);
    void openMap();

    std::shared_ptr<AdventureSession> session_;
    cocos2d::Label* feedback_ = nullptr;
    std::optional<std::size_t> selected_;
    std::string selectedName_;
    std::string mapMessage_;
    bool committed_ = false;
    bool openingMap_ = false;
};
