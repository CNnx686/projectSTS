#pragma once

#include "adapters/GameData.h"
#include "cocos2d.h"
#include "ui/CocosGUI.h"

class EnemyView {
public:
    static cocos2d::ui::Layout* create(const sts::Unit& enemy, float width, bool canTarget);
};
