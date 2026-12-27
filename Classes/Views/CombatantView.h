#pragma once

#include "adapters/GameData.h"
#include "cocos2d.h"

namespace BattleUI {
class PanelText;
}

class CombatantView {
public:
    static std::string statusName(const std::string& id);
    static cocos2d::Node* create(BattleUI::PanelText& labels, const sts::Unit& unit, float width,
                                 const std::string& identity = {}, bool active = false);
};
