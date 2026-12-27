#include "HandView.h"

#include "BattleUI.h"

#include <algorithm>

using namespace cocos2d;

namespace {

ui::Layout* face(BattleUI::PanelText& labels, const sts::Card& card, Size size, bool selected,
                 const std::string& reason) {
    using namespace BattleUI;
    const bool attack = card.type == sts::Type::Attack;
    const bool power = card.type == sts::Type::Power;
    const auto type = attack ? u8"攻击" : power ? u8"能力" : u8"技能";
    const auto frame = attack ? "card_frame_attack" : power ? "card_frame_power" : "card_frame_skill";
    const auto accent = attack ? Color4B(255, 158, 138, 255) : power ? gold : mint;
    const auto fill = attack ? Color3B(56, 28, 31) : power ? Color3B(55, 38, 26) : Color3B(14, 47, 52);
    auto view = ui::Layout::create();
    view->setAnchorPoint(Vec2::ANCHOR_MIDDLE);
    view->setContentSize(size);
    view->setBackGroundColorType(ui::Layout::BackGroundColorType::SOLID);
    view->setBackGroundColor(reason.empty() ? fill : Color3B(32, 37, 43));
    const float x = size.width / 2.f;
    const float h = size.height;
    const float inner = size.width - 14.f;
    auto border = ArtManifest::create(ArtManifest::Category::CardFrame, frame, size);
    border.node->setPosition({x, h / 2.f});
    if (border.sprite) {
        // Only the ornamental border stretches. Icons and portraits retain their aspect.
        border.sprite->setScaleX(size.width / border.sprite->getContentSize().width);
        border.sprite->setScaleY(h / border.sprite->getContentSize().height);
    }
    view->addChild(border.node);
    auto badge = DrawNode::create();
    badge->drawSolidCircle({18.f, h - 18.f}, 15.f, 0.f, 32, Color4F(accent));
    if (selected)
        badge->drawRect({1.f, 1.f}, {size.width - 1.f, h - 1.f}, Color4F(gold));
    view->addChild(badge);
    labels.label(*view, std::to_string(card.cost), 21.f, {18.f, h - 18.f}, {26.f, 26.f}, {15, 26, 27, 255});
    labels.label(*view, type, 16.f, {x + 14.f, h - 21.f}, {size.width - 41.f, 22.f}, accent);
    labels.label(*view, card.name, 21.f, {x, h - 51.f}, {inner, 28.f}, selected ? gold : ink);
    std::string footer = selected ? u8"已选中" : reason;
    if (power)
        footer = footer.empty() ? u8"消耗" : u8"消耗 · " + footer;
    const float bottom = footer.empty() ? 11.f : 35.f;
    labels.label(*view, card.text, 17.f, {x, (h - 68.f + bottom) / 2.f}, {inner, h - 68.f - bottom}, ink,
                 true, PanelText::Height::Refit);
    if (!footer.empty())
        labels.label(*view, footer, 16.f, {x, 21.f}, {inner, 22.f},
                     reason.empty() ? gold : Color4B(255, 168, 143, 255));
    return view;
}

} // namespace

Node* HandView::create(BattleUI::PanelText& labels, const sts::BattleView& battle, const sts::GameData& data,
                       std::optional<std::uint64_t> selected, Click click) {
    auto row = Node::create();
    const auto count = battle.hand.size();
    if (count == 0) {
        MenuUI::addLabel(*row, u8"当前没有手牌", 20.f, Vec2::ZERO);
        return row;
    }

    auto preview = Node::create();
    row->addChild(preview, 1);
#if CC_TARGET_PLATFORM != CC_PLATFORM_ANDROID
    struct Slot {
        ui::Layout* button;
        sts::Card card;
        bool selected;
        std::string reason;
    };
    std::vector<Slot> slots;
#endif
    const float columns = static_cast<float>(count);
    const float gap = count > 6 ? 4.f : 8.f;
    const float width = std::min(116.f, (784.f + gap) / columns - gap);
    int column = 0;
    for (const auto& handCard : battle.hand) {
        auto card = data.card(handCard.card);
        const auto reason = !card                        ? u8"资料不可用"
                            : !battle.playerTurn         ? u8"等待行动"
                            : card->cost > battle.energy ? u8"能量不足"
                                                         : "";
        if (!card) {
            card.emplace();
            card->name = u8"未知卡牌";
        }
        const bool chosen = selected == handCard.instance;
        auto view = face(labels, *card, {width, 160.f}, chosen, reason);
        const float x = (static_cast<float>(column++) - (columns - 1.f) / 2.f) * (width + gap);
        view->setPosition({x, 0.f});
        view->setTouchEnabled(true);
        row->addChild(view);
#if CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID
        MenuUI::holdToInspect(
            view,
            [preview, info = *card, chosen, reason, x](bool active) {
                preview->removeAllChildren();
                if (!active)
                    return;
                BattleUI::PanelText text;
                auto enlarged = face(text, info, {230.f, 290.f}, chosen, reason);
                enlarged->setTouchEnabled(false);
                enlarged->setPosition({std::clamp(x, -270.f, 270.f), 232.f});
                preview->addChild(enlarged);
            },
            [click, handCard] { click(handCard); });
#else
        view->addClickEventListener([click, handCard](Ref*) { click(handCard); });
        slots.push_back({view, *card, chosen, reason});
#endif
    }

    // Preview never moves a button or joins hit testing. A replaced row owns
    // neither a live listener nor a preview from the previous hand.
#if CC_TARGET_PLATFORM != CC_PLATFORM_ANDROID
    auto mouse = EventListenerMouse::create();
    mouse->onMouseMove = [row, slots, preview, hovered = static_cast<Node*>(nullptr)](EventMouse* e) mutable {
        const auto cursor = row->convertToNodeSpace({e->getCursorX(), e->getCursorY()});
        const auto it = std::find_if(slots.rbegin(), slots.rend(), [&](const Slot& slot) {
            return slot.button->getBoundingBox().containsPoint(cursor);
        });
        const auto next = it == slots.rend() ? nullptr : it->button;
        if (hovered == next)
            return;
        hovered = next;
        preview->removeAllChildren();
        if (!next)
            return;
        BattleUI::PanelText previewText;
        auto card = face(previewText, it->card, {166.f, 196.f}, it->selected, it->reason);
        card->setTouchEnabled(false);
        card->setPosition({std::clamp(next->getPositionX(), -309.f, 309.f), 18.f});
        preview->addChild(card);
    };
    row->getEventDispatcher()->addEventListenerWithSceneGraphPriority(mouse, row);
#endif
    return row;
}
