#include "EnemyView.h"

#include "BattleUI.h"
#include "CombatantView.h"

using namespace cocos2d;

namespace {

struct Forecast {
    std::string icon, headline, extra;
};

Forecast forecast(const sts::Unit& enemy) {
    using Kind = sts::IntentKind;
    if (enemy.hp <= 0)
        return {"", u8"已击败", ""};
    const auto intent = enemy.intent.value_or(sts::Intent{});
    const auto status = CombatantView::statusName(intent.status) + (intent.stacks > 0 ? " +" : " ") +
                        std::to_string(intent.stacks);
    switch (intent.kind) {
    case Kind::Attack:
        return {"attack",
                u8"攻击 " + std::to_string(intent.damage) +
                    (intent.hits > 1 ? u8"×" + std::to_string(intent.hits) : ""),
                intent.status.empty() || !intent.stacks ? "" : status};
    case Kind::Defend:
        return {"defend", u8"防御 " + std::to_string(intent.block), ""};
    case Kind::Buff:
        return {"buff", u8"增益", status};
    case Kind::Debuff:
        if ((intent.status == "block" && intent.stacks < 0) || intent.status == "corrosion") {
            const auto loss =
                intent.status == "block" ? -static_cast<long long>(intent.stacks) : intent.stacks;
            return {"corrosion", u8"腐蚀", u8"护盾 −" + std::to_string(loss)};
        }
        return {"debuff", u8"减益", status};
    case Kind::Burrow:
        return {"burrow", u8"遁地", u8"护盾 +" + std::to_string(intent.block)};
    case Kind::Stunned:
        return {"stun", u8"眩晕", ""};
    default:
        return {"unknown", u8"未知意图", ""};
    }
}

} // namespace

ui::Layout* EnemyView::create(BattleUI::PanelText& labels, const sts::Unit& enemy, float width,
                              bool canTarget) {
    auto view = ui::Layout::create();
    view->setAnchorPoint(Vec2::ANCHOR_MIDDLE_BOTTOM);
    view->setContentSize({width, 408.f});
    view->setTouchEnabled(canTarget);
    auto stats = CombatantView::create(labels, enemy, width);
    view->addChild(stats);

    const auto info = forecast(enemy);
    view->setName(stats->getName() + "   " + info.headline + " " + info.extra);
    const float middle = width * .5f;
    const float header = std::min(width, 208.f);
    const float edge = info.icon.empty() ? 0.f : std::min(44.f, header * .28f);
    auto frame = BattleUI::plate(*view, {middle, 379.f}, {header, 58.f});
    if (edge)
        BattleUI::icon(*view, info.icon, {middle - header / 2.f + edge / 2.f + 3.f, 379.f}, edge);
    labels.label(*view, info.headline, 20.f, {middle + edge / 2.f, info.extra.empty() ? 379.f : 392.f},
                 {header - edge - 7.f, 24.f}, BattleUI::gold);
    if (!info.extra.empty())
        labels.label(*view, info.extra, 17.f, {middle + edge / 2.f, 365.f}, {header - edge - 7.f, 23.f});
    if (canTarget) {
        frame->drawRect({0, 0}, {width, 408.f}, Color4F(BattleUI::mint));
        frame->drawRect({2, 2}, {width - 2.f, 406.f}, Color4F(BattleUI::mint));
    }
    return view;
}
