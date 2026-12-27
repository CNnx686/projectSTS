#pragma once

#include "adapters/GameData.h"
#include "cocos2d.h"

#include <functional>

namespace BattleUI {
class PanelText;
}

class HandView {
public:
    using Click = std::function<void(const sts::HandCard&)>;

    static cocos2d::Node* create(BattleUI::PanelText& labels, const sts::BattleView& battle,
                                 const sts::GameData& data, std::optional<std::uint64_t> selected,
                                 Click click);
};
