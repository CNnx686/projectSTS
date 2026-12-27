#pragma once

#include "adapters/GameData.h"
#include "cocos2d.h"
#include "ui/CocosGUI.h"

namespace BattleUI {
class PanelText;
}

class EnemyView {
public:
    static cocos2d::ui::Layout* create(BattleUI::PanelText& labels, const sts::Unit& enemy, float width,
                                       bool canTarget);
};
