#pragma once

#include "adapters/GameData.h"
#include "cocos2d.h"
#include "ui/CocosGUI.h"

class CardView {
public:
    static cocos2d::ui::Layout* create(const sts::Card& card, const cocos2d::Size& size, bool dimmed = false,
                                       bool selected = false);
};
