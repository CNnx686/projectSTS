#pragma once

#include "cocos2d.h"

namespace cocos2d {
namespace ui {
class Button;
}
}

class SettingsScene : public cocos2d::Scene {
public:
    CREATE_FUNC(SettingsScene);
    bool init() override;

private:
    void refreshWindowMode();
    void toggleWindowMode();

    cocos2d::ui::Button* modeButton_ = nullptr;
    cocos2d::Label* feedback_ = nullptr;
};
