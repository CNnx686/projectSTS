#pragma once

#include "ExpeditionUI.h"
#include "Views/EndingPose.h"
#include "Audio/GameAudio.h"

namespace Finale {
using namespace cocos2d;
inline void stage(Scene& scene, const std::string& hero, bool won, Vec2 center) {
    using namespace ExpeditionUI;
    auto ring = Node::create();
    ring->setPosition(center + Vec2(0, 54));
    scene.addChild(ring);
    halo(*ring, {}, 231);
    ring->runAction(RotateBy::create(8, won ? 37.f : -13.f));
    const Color4F tone = won ? Color4F(gold) : Color4F(.95f, .37f, .24f, .8f);
    auto sparks = pen(scene, center);
    sparks->schedule(
        [sparks, won, tone, t = 0.f](float dt) mutable {
            t += dt;
            sparks->clear();
            for (int i = 0; i < 42; ++i) {
                float f = std::fmod(.618f * i + t * (.085f + .013f * (i % 5)), 1.f);
                auto color = tone;
                color.a *= std::sin(3.14159f * f);
                const Vec2 p(-225.f + (i * 137) % 450 + 8 * std::sin(t + i),
                             won ? -194 + 470 * f : 276 - 470 * f);
                sparks->drawSegment(p, p + Vec2(1, 3), .8f + i % 3 * .4f, color);
            }
        },
        "embers");
    if (!EndingPose::play(scene, hero, won, false, center + Vec2(-29, -194), 510))
        portrait(scene, hero, center + Vec2(0, 41), 500);
    const bool knight = hero == "hayek";
    const auto quote = knight ? (won ? u8"城门已开，天也亮了。" : u8"剑还在，路就还在。")
                              : (won ? u8"最后一张，押对了。" : u8"这局算我输。再来。");
    if (knight || hero == "lainly") {
        auto label = text(scene, quote, 23, center + Vec2(0, -222), paper, true);
        label->setOpacity(0);
        label->runAction(Sequence::create(DelayTime::create(2.7f), FadeIn::create(.9f), nullptr));
    }
    scene.setOnEnterCallback([won] {
        GameAudio::environment("");
        GameAudio::cue(won ? "run_victory" : "defeat", 1.f);
    });
}

// The settings preview shares the actual display and sound code, never the
// run, networking, save cleanup or end-of-battle callbacks.
inline Scene* preview(int choice) {
    using namespace ExpeditionUI;
    auto scene = Scene::create();
    if (!scene)
        return nullptr;
    const auto center = MenuUI::center();
    const bool won = choice % 2 == 0;
    backdrop(*scene, won ? 74 : 142);
    stage(*scene, choice < 2 ? "hayek" : "lainly", won, center + Vec2(-274, 0));
    const auto right = center + Vec2(276, 0);
    bevel(*pen(*scene, right), {500, 538}, shade, brass, 24);
    text(*scene, won ? u8"破晓" : u8"余烬", 54, right + Vec2(0, 187), gold, true);
    rule(*scene, right + Vec2(0, 133), 188);
    const char* titles[] = {u8"哈耶克 · 胜", u8"哈耶克 · 败", u8"莱恩利 · 胜", u8"莱恩利 · 败"};
    for (int i = 0; i < 4; ++i) {
        auto b = button(*scene, titles[i], right + Vec2(i % 2 ? 106 : -106, i < 2 ? 66 : -16), {194, 64},
                        choice == i ? Style::Gold : Style::Slate, 23);
        b->addClickEventListener([scene, i](Ref*) {
            auto director = Director::getInstance();
            if (director->getRunningScene() == scene)
                if (auto next = preview(i))
                    director->replaceScene(next);
        });
    }
    text(*scene, u8"再次点击当前场次可重播", 18, right + Vec2(0, -84), quiet);
    auto back = button(*scene, u8"返回设置", right + Vec2(0, -186), {270, 58}, Style::Plain, 23);
    back->addClickEventListener([back](Ref*) {
        if (!back->isEnabled())
            return;
        back->setEnabled(false);
        Director::getInstance()->popScene();
    });
    return scene;
}
} // namespace Finale
