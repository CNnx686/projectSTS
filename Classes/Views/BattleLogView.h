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
    // One row per retained event. The scroll view owns the nodes.
    struct Row {
        cocos2d::Node* node = nullptr;
        float height = 0;
        cocos2d::Label* detail = nullptr;
        float detailHeight = 0;
    };
    struct RowTitles;
    Row createRow(const sts::BattleEvent& event, bool opened, RowTitles& titles);
    void rebuild(std::optional<std::uint64_t> keepVisible = std::nullopt);
    void toggleDetail(std::uint64_t sequence);

    std::vector<sts::BattleEvent> events_;
    std::vector<Row> rows_;
    std::optional<std::uint64_t> expanded_;
    cocos2d::ui::ScrollView* log_ = nullptr;
    cocos2d::ui::Button* toggle_ = nullptr;
};
