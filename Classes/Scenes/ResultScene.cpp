#include "ResultScene.h"

#include "ExpeditionUI.h"

#include <utility>

using namespace cocos2d;

ResultScene* ResultScene::createScene(const Summary& summary, ReturnToMenu onReturn) {
    auto scene = new ResultScene();
    if (!scene->init(summary, std::move(onReturn))) {
        delete scene;
        return nullptr;
    }
    scene->autorelease();
    return scene;
}

bool ResultScene::init(const Summary& summary, ReturnToMenu onReturn) {
    if (!Scene::init()) {
        return false;
    }

    using namespace ExpeditionUI;
    backdrop(*this, summary.won ? 64 : 150);
    const auto center = MenuUI::center();
    const auto left = center + Vec2(-290, 0);
    const auto right = center + Vec2(271, 0);
    const auto accent = summary.won ? gold : Color4B(247, 157, 131, 255);
    halo(*this, left + Vec2(0, 54), 234);
    portrait(*this, summary.characterId, left + Vec2(0, 41), 526);
    bevel(*pen(*this, left + Vec2(0, -267)), {284, 57}, shade, brass);
    constrain(text(*this, summary.character, 25, left + Vec2(0, -267)), 254, 44);
    bevel(*pen(*this, right), {584, 606}, shade, brass, 23);
    text(*this, summary.won ? u8"冒险通关" : u8"战斗失败", 59, right + Vec2(0, 206), accent, true);
    rule(*this, right + Vec2(0, 145), 195);
    const auto stat = [&](float x, const char* label, std::size_t value) {
        text(*this, std::to_string(value), 45, right + Vec2(x, 75));
        text(*this, label, 20, right + Vec2(x, 23), quiet);
    };
    stat(-170, u8"到达节点", summary.node);
    stat(0, u8"胜利场次", summary.wins);
    stat(170, u8"牌组张数", summary.deckSize);
    text(*this, u8"收集的遗物", 20, right + Vec2(0, -47), teal);
    std::string relics;
    for (const auto& name : summary.relics) {
        if (!relics.empty())
            relics += u8"  ·  ";
        relics += name;
    }
    constrain(text(*this, relics.empty() ? u8"本次未获得遗物" : relics, 22, right + Vec2(0, -103)), 500, 73);
    const auto initialError = onReturn ? onReturn() : std::string{};
    auto feedback = text(*this, initialError, 19, right + Vec2(0, -170), gold);
    constrain(feedback, 514, 48);
    auto back = button(*this, u8"返回主菜单", right + Vec2(0, -234), {302, 58}, Style::Gold);
    back->addClickEventListener(
        [this, back, feedback, done = initialError.empty(), action = std::move(onReturn)](Ref*) mutable {
            if (Director::getInstance()->getRunningScene() != this || !back->isEnabled()) {
                return;
            }
            if (!done) {
                const auto error = action();
                feedback->setString(error);
                if (!error.empty()) {
                    return;
                }
                done = true;
            }
            back->setEnabled(false);
            Director::getInstance()->popScene();
        });
    return true;
}
