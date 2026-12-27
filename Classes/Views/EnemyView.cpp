#include "EnemyView.h"

#include "CombatantView.h"
#include "Scenes/MenuUI.h"

using namespace cocos2d;

namespace {

std::string intentText(const sts::Intent& intent) {
    using Kind = sts::IntentKind;
    const auto status = CombatantView::statusName(intent.status) + " " + std::to_string(intent.stacks);
    switch (intent.kind) {
    case Kind::Attack:
        return u8"⚔ 攻击 " + std::to_string(intent.damage) + u8"×" + std::to_string(intent.hits) +
               (intent.status.empty() || !intent.stacks ? "" : u8" · " + status);
    case Kind::Defend:
        return u8"◆ 防御 " + std::to_string(intent.block);
    case Kind::Buff:
        return u8"↑ 增益 " + status;
    case Kind::Debuff:
        if ((intent.status == "block" && intent.stacks < 0) || intent.status == "corrosion") {
            const auto loss =
                intent.status == "block" ? -static_cast<long long>(intent.stacks) : intent.stacks;
            return u8"腐蚀 · 护盾 −" + std::to_string(loss);
        }
        return u8"↓ 减益 " + status;
    case Kind::Burrow:
        return u8"▣ 遁地 " + std::to_string(intent.block);
    case Kind::Stunned:
        return u8"✧ 眩晕";
    case Kind::Unknown:
        return u8"? 未知意图";
    }
    return u8"? 未知意图";
}

} // namespace

ui::Layout* EnemyView::create(const sts::Unit& enemy, bool canTarget) {
    auto view = ui::Layout::create();
    view->setAnchorPoint(Vec2::ANCHOR_MIDDLE);
    view->setContentSize({214.f, 184.f});
    view->setBackGroundColorType(ui::Layout::BackGroundColorType::SOLID);
    view->setBackGroundColor(canTarget ? Color3B(63, 81, 77)
                                       : (enemy.hp > 0 ? Color3B(37, 53, 63) : Color3B(45, 48, 54)));
    view->setTouchEnabled(canTarget);

    auto combatant = CombatantView::create(enemy);
    combatant->setPosition({107.f, 70.f});
    view->addChild(combatant);

    const auto text =
        enemy.hp <= 0 ? u8"已击败" : (enemy.intent ? intentText(*enemy.intent) : u8"? 未知意图");
    auto label = MenuUI::addLabel(*view, text, 17.f, {107.f, 148.f});
    label->setTextColor(Color4B(247, 211, 143, 255));
    label->setDimensions(204.f, 25.f);
    label->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);
    label->setOverflow(Label::Overflow::SHRINK);
    return view;
}
