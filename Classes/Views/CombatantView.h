#pragma once

#include "adapters/GameData.h"
#include "cocos2d.h"

class CombatantView {
public:
    enum class Layout { Standard, CoopPlayer };

    static std::string statusName(const std::string& id);
    static cocos2d::Node* create(const sts::Unit& unit, Layout layout = Layout::Standard);
};
