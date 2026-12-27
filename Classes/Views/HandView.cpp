#include "HandView.h"

#include "CardView.h"
#include "Scenes/MenuUI.h"

#include <algorithm>

using namespace cocos2d;

Node* HandView::create(const sts::BattleView& battle, const sts::GameData& data,
                       std::optional<std::uint64_t> selected, Click click) {
    auto row = Node::create();
    const auto count = battle.hand.size();
    if (count == 0) {
        MenuUI::addLabel(*row, u8"当前没有手牌", 20.f, Vec2::ZERO);
        return row;
    }

    constexpr float gap = 8.f;
    const auto columns = static_cast<float>(count);
    const auto width = std::min(154.f, (1160.f - (columns - 1.f) * gap) / columns);
    for (std::size_t index = 0; index < count; ++index) {
        const auto handCard = battle.hand[index];
        const auto card = data.card(handCard.card);
        sts::Card unknown;
        unknown.name = u8"未知卡牌";
        const bool dimmed = !card || !battle.playerTurn || card->cost > battle.energy;
        auto view =
            CardView::create(card.value_or(unknown), {width, 192.f}, dimmed, selected == handCard.instance);
        const float x = (static_cast<float>(index) - (columns - 1.f) / 2.f) * (width + gap);
        view->setPosition({x, 0.f});
        view->setTouchEnabled(true);
        view->addClickEventListener([click, handCard](Ref*) { click(handCard); });
        row->addChild(view);
    }
    return row;
}
