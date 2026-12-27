#include "CombatantView.h"

#include "BattleUI.h"

#include <algorithm>

using namespace cocos2d;

std::string CombatantView::statusName(const std::string& id) {
    if (id == "vulnerable")
        return u8"脆弱";
    if (id == "weak")
        return u8"虚弱";
    if (id == "strength")
        return u8"力量";
    if (id == "poison")
        return u8"中毒";
    return id;
}

Node* CombatantView::create(BattleUI::PanelText& labels, const sts::Unit& unit, float width,
                            const std::string& identity, bool active) {
    using namespace BattleUI;
    const float middle = width * .5f;
    const float inner = width - 12.f;
    auto view = Node::create();
    view->setContentSize({width, 154.f});
    auto frame = plate(*view, {middle, 77.f}, view->getContentSize());
    if (active)
        frame->drawSolidRect({1.f, 151.f}, {width - 1.f, 154.f}, Color4F(mint));

    const bool player = !identity.empty();
    if (player)
        labels.label(*view, identity, 16.f, {middle, 140.f}, {inner, 19.f}, active ? mint : gold);
    labels.label(*view, unit.name, 20.f, {middle, player ? 116.f : 130.f}, {inner, player ? 21.f : 34.f},
                 unit.hp > 0 ? ink : Color4B(180, 185, 180, 255));

    const float fraction =
        unit.maxHp > 0 ? std::clamp(static_cast<float>(unit.hp) / unit.maxHp, 0.f, 1.f) : 0.f;
    frame->drawSolidRect({6.f, 78.f}, {width - 6.f, 102.f}, {0.22f, 0.10f, 0.12f, 1.f});
    if (fraction > 0)
        frame->drawSolidRect({6.f, 78.f}, {6.f + fraction * inner, 102.f}, {0.63f, 0.16f, 0.18f, 1.f});
    labels.label(*view, std::to_string(unit.hp) + " / " + std::to_string(unit.maxHp), 17.f, {middle, 90.f},
                 {inner - 4.f, 22.f});

    const float cell = middle - 8.f;
    const auto stat = [&](int col, float y, const std::string& text, Color4B color) {
        labels.label(*view, text, 16.f, {middle + (col ? 1.f : -1.f) * middle * .5f, y}, {cell, 21.f}, color);
    };
    stat(0, 65.f, u8"临时盾 " + std::to_string(unit.block), Color4B(152, 216, 255, 255));
    stat(1, 65.f, u8"持久盾 " + std::to_string(unit.persistentBlock), gold);

    std::string summary = unit.name;
    int index = 0;
    for (const auto key : {"strength", "weak", "vulnerable", "poison"}) {
        auto value = unit.statuses.find(key);
        if (value == unit.statuses.end() && std::string(key) == "strength")
            value = unit.statuses.find("Strength");
        if (value == unit.statuses.end() || !value->second)
            continue;
        const float x = 4.f + index % 2 * middle;
        const float y = 41.f - index / 2 * 25.f;
        const float edge = width < 150.f ? 17.f : 22.f;
        icon(*view, key, {x + edge * .5f, y}, edge);
        const auto number = std::to_string(value->second);
        const auto text = width < 150.f || number.size() > 5 ? number : statusName(key) + " " + number;
        labels.label(*view, text, 16.f, {x + (cell + edge) / 2.f, y}, {cell - edge, 21.f});
        summary += "   " + statusName(key) + " " + number;
        ++index;
    }
    view->setName(summary);
    return view;
}
