#pragma once

#include "ExpeditionUI.h"

// The atlas stores an open chest and five distinct relics. Canonical content
// IDs select artwork only. Display text comes from the current adventure.
namespace RelicView {
using namespace cocos2d;
using namespace ExpeditionUI;

struct Item {
    std::string id, name, description;
};

inline int cell(const std::string& id) {
    const char* ids[] = {"relic_iron_wall", "relic_poison", "relic_ember", "veteran_gloves", "star_poker"};
    for (int i = 0; i < 5; ++i)
        if (id == ids[i])
            return i + 1;
    return -1;
}

inline Node* illustration(Node& parent, int index, Vec2 at, float size) {
    auto group = Node::create();
    group->setPosition(at);
    parent.addChild(group);
    constexpr auto path = "art/ai/relics/treasures.png";
    if (index >= 0 && FileUtils::getInstance()->isFileExist(path)) {
        auto atlas = Director::getInstance()->getTextureCache()->addImage(path);
        if (atlas && atlas->getPixelsWide() == 1536 && atlas->getPixelsHigh() == 1024) {
            const Rect region(512.f * (index % 3), 512.f * (index / 3), 512, 512);
            if (auto sprite = Sprite::createWithTexture(atlas, region)) {
                sprite->setScale(size / 512);
                group->addChild(sprite);
                return group;
            }
        }
    }
    auto mark = pen(*group, {});
    mark->drawCircle({}, size * .32f, 0, 44, false, brass);
    star(*mark, {}, size * .25f, Color4F(gold));
    return group;
}

inline void showcase(Node& panel, const Item& item, bool owned) {
    const bool empty = item.id.empty();
    const Vec2 origin(-228, 0);
    const auto color = item.id == "relic_ember"       ? Color4F(1, .32f, .08f, 1)
                       : item.id == "relic_poison"    ? Color4F(.57f, .95f, .16f, 1)
                       : item.id == "relic_iron_wall" ? Color4F(.2f, .78f, 1, 1)
                       : item.id == "star_poker"      ? Color4F(.67f, .41f, 1, 1)
                                                      : Color4F(gold);
    const Vec2 light = origin + Vec2(0, owned || empty ? 0 : 88);
    auto glow = pen(panel, light);
    for (int i = 1; i <= 28; ++i)
        glow->drawSolidCircle({}, 5.f * i, 0, 64, {color.r, color.g, color.b, .017f});
    halo(panel, origin, 184);
    auto dust = pen(panel, origin);
    dust->schedule(
        [dust, t = 0.f](float dt) mutable {
            t += dt;
            dust->clear();
            for (int i = 0; i < 24; ++i) {
                const auto f = std::fmod(.618f * i + t * (.12f + .021f * (i % 4)), 1.f);
                const float alpha = std::sin(f * 3.14159f);
                const float x = -155.f + (i * 139) % 310;
                star(*dust, {x + 9 * std::sin(t + i), -134 + f * 305}, (2.f + i % 5) * alpha,
                     {1, .82f, .44f, alpha});
            }
        },
        "treasure-motes");
    if (!owned) {
        illustration(panel, 0, origin + Vec2(0, empty ? 0 : -94), empty ? 259 : 206);
    }
    if (empty)
        return;
    auto prize = illustration(panel, cell(item.id), light, owned ? 241 : 158);
    if (!owned) {
        prize->setPosition(origin + Vec2(0, -68));
        prize->setScale(.09f);
        prize->runAction(EaseBackOut::create(ScaleTo::create(.49f, 1)));
        prize->runAction(EaseSineOut::create(MoveTo::create(.49f, light)));
    }
    prize->runAction(
        Sequence::create(DelayTime::create(.5f), CallFunc::create([prize] {
                             prize->runAction(RepeatForever::create(Sequence::create(
                                 EaseSineInOut::create(MoveBy::create(1.55f, {0, 7})),
                                 EaseSineInOut::create(MoveBy::create(1.55f, {0, -7})), nullptr)));
                         }),
                         nullptr));
}

inline ui::Layout* display(Scene& scene, const Item& item, bool owned) {
    auto screen = Director::getInstance();
    auto layer = ui::Layout::create();
    layer->setContentSize(screen->getVisibleSize());
    layer->setPosition(screen->getVisibleOrigin());
    layer->setTouchEnabled(true);
    layer->setSwallowTouches(true);
    layer->setBackGroundColorType(ui::Layout::BackGroundColorType::SOLID);
    layer->setBackGroundColor({4, 10, 17});
    layer->setBackGroundColorOpacity(196);
    auto panel = Node::create();
    panel->setPosition(layer->getContentSize() / 2);
    layer->addChild(panel);
    auto frame = pen(*panel, {});
    bevel(*frame, {960, 490}, {.026f, .062f, .083f, 1}, brass, 35);
    bevel(*frame, {946, 476}, {.035f, .091f, .107f, 1}, {.59f, .46f, .27f, .6f}, 30);
    for (float sign : {-1.f, 1.f}) {
        frame->drawSegment({-10, sign * 22}, {-10, sign * 181}, .75f, brass);
        star(*frame, {-10, sign * 187}, 5, brass);
        for (float side : {-1.f, 1.f})
            star(*frame, {side * 436, sign * 205}, 9, brass);
    }
    star(*frame, {-10, 0}, 12, Color4F(gold));
    showcase(*panel, item, owned);
    const Vec2 right(220, 0);
    text(*panel, owned ? u8"持有遗物" : u8"宝箱开启", 23, right + Vec2(0, 165), teal);
    auto name = text(*panel, item.name, 52, right + Vec2(0, 96), gold, true);
    constrain(name, 408, 68);
    rule(*panel, right + Vec2(0, 43), 148);
    // Keep the trigger and outcome on separate lines so short suffixes
    // such as the final character of a damage value never wrap alone.
    auto description = item.description;
    const auto comma = description.find(u8"，");
    const auto when = description.find(u8"时");
    if (comma != std::string::npos)
        description.replace(comma, sizeof(u8"，") - 1, "\n");
    else if (when != std::string::npos && when + sizeof(u8"时") - 1 < description.size())
        description.insert(when + sizeof(u8"时") - 1, "\n");
    auto effect = text(*panel, description, 25, right + Vec2(0, -14));
    constrain(effect, 405, 88);
    scene.addChild(layer, 10);
    return layer;
}

inline Vec2 controls(const ui::Layout& layer) {
    return Vec2(layer.getContentSize() / 2) + Vec2(220, -123);
}
} // namespace RelicView
