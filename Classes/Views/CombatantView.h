#pragma once

#include "adapters/GameData.h"
#include "cocos2d.h"

class CombatantView {
public:
    static std::string statusName(const std::string& id);
    static cocos2d::Node* create(const sts::Unit& unit, float width,
        const std::string& identity = {}, bool active = false);
};
