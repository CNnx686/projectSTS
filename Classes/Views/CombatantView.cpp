#include "CombatantView.h"

#include "Scenes/MenuUI.h"

#include <algorithm>

using namespace cocos2d;

std::string CombatantView::statusName(const std::string& id)
{
    if (id == "vulnerable") return u8"脆弱";
    if (id == "weak") return u8"虚弱";
    if (id == "strength") return u8"力量";
    if (id == "poison") return u8"中毒";
    return id;
}

Node* CombatantView::create(const sts::Unit& unit)
{
    auto view = Node::create();
    MenuUI::addLabel(*view, unit.name, 23.f, {0.f, 53.f});

    const float health = unit.maxHp > 0 ?
        std::clamp(static_cast<float>(unit.hp) / static_cast<float>(unit.maxHp), 0.f, 1.f) : 0.f;
    auto bar = DrawNode::create();
    bar->drawSolidRect({-90.f, 13.f}, {90.f, 26.f}, Color4F(0.28f, 0.16f, 0.18f, 1.f));
    if (health > 0.f)
    {
        bar->drawSolidRect({-90.f, 13.f}, {-90.f + 180.f * health, 26.f}, Color4F(0.74f, 0.30f, 0.32f, 1.f));
    }
    view->addChild(bar);
    MenuUI::addLabel(*view, std::to_string(unit.hp) + " / " + std::to_string(unit.maxHp), 17.f, {0.f, 0.f});

    if (unit.block > 0)
    {
        auto block = MenuUI::addLabel(*view, u8"临时盾 " + std::to_string(unit.block), 15.f, {-59.f, -28.f});
        block->setTextColor(Color4B(134, 204, 242, 255));
    }
    if (unit.persistentBlock > 0)
    {
        auto block = MenuUI::addLabel(*view, u8"持久盾 " + std::to_string(unit.persistentBlock), 15.f, {59.f, -28.f});
        block->setTextColor(Color4B(245, 199, 128, 255));
    }

    std::vector<std::pair<std::string, int>> statuses(unit.statuses.begin(), unit.statuses.end());
    std::sort(statuses.begin(), statuses.end());
    std::string summary;
    for (const auto& status : statuses)
    {
        if (!summary.empty())
        {
            summary += "  ";
        }
        summary += statusName(status.first) + " " + std::to_string(status.second);
    }
    if (!summary.empty())
    {
        auto label = MenuUI::addLabel(*view, summary, 14.f, {0.f, -51.f});
        label->setDimensions(210.f, 24.f);
        label->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);
        label->setOverflow(Label::Overflow::SHRINK);
    }
    return view;
}
