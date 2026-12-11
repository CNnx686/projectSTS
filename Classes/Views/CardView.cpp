#include "CardView.h"

#include "Scenes/MenuUI.h"

using namespace cocos2d;

namespace {

const char* typeName(sts::Type type)
{
    switch (type)
    {
    case sts::Type::Attack: return u8"打击";
    case sts::Type::Skill: return u8"技能";
    case sts::Type::Power: return u8"能力";
    }
    return "";
}

} // namespace

ui::Layout* CardView::create(const sts::Card& card, const Size& size, bool dimmed, bool selected)
{
    auto view = ui::Layout::create();
    view->ignoreAnchorPointForPosition(false);
    view->setAnchorPoint(Vec2::ANCHOR_MIDDLE);
    view->setContentSize(size);
    view->setBackGroundColorType(ui::Layout::BackGroundColorType::SOLID);
    view->setBackGroundColor(selected ? Color3B(50, 89, 98) :
        (dimmed ? Color3B(47, 54, 62) : Color3B(39, 65, 80)));

    const auto ink = dimmed ? Color4B(185, 195, 199, 255) : Color4B(245, 247, 242, 255);
    auto cost = MenuUI::addLabel(*view, std::to_string(card.cost), 22.f, {20.f, size.height - 23.f});
    cost->setTextColor(ink);
    const float centerX = size.width / 2.f;
    auto title = MenuUI::addLabel(*view, card.name, 18.f, {centerX, size.height - 58.f});
    title->setDimensions(size.width - 12.f, 25.f);
    title->setOverflow(Label::Overflow::SHRINK);
    title->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);
    title->setTextColor(ink);

    auto type = MenuUI::addLabel(*view, typeName(card.type), 13.f, {centerX, size.height - 85.f});
    type->setTextColor(ink);
    auto details = MenuUI::addLabel(*view, card.text, 14.f, {centerX, size.height / 2.f - 32.f});
    details->setDimensions(size.width - 14.f, size.height - 109.f);
    details->setOverflow(Label::Overflow::SHRINK);
    details->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);
    details->setTextColor(ink);

    if (card.type == sts::Type::Power)
    {
        auto exhaust = MenuUI::addLabel(*view, u8"消耗", 14.f, {centerX, 14.f});
        exhaust->setTextColor(Color4B(249, 210, 123, 255));
    }
    return view;
}
