#pragma once

#include "adapters/GameData.h"
#include "cocos2d.h"
#include "ui/CocosGUI.h"

class BattleLogView : public cocos2d::Node {
public:
    CREATE_FUNC(BattleLogView);
    bool init() override;
    void showEvents(const std::vector<sts::BattleEvent>& events, bool replace);

private:
    void rebuild(std::optional<std::uint64_t> keepVisible = std::nullopt);
    void toggleDetail(std::uint64_t sequence);

    std::vector<sts::BattleEvent> events_;
    std::optional<std::uint64_t> expanded_;
    cocos2d::ui::ScrollView* log_ = nullptr;
    cocos2d::ui::Button* toggle_ = nullptr;
};
