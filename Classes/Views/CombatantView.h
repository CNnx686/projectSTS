#pragma once

#include "adapters/GameData.h"
#include "cocos2d.h"

class CombatantView {
public:
    static cocos2d::Node* create(const sts::Unit& unit);
};
