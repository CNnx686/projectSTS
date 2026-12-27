#pragma once

#include "cocos2d.h"
#include <algorithm>
#include <string>

// Six columns of transparent, articulated poses. All frames use the same
// ground anchor, including the kneel. Input and combat bounds never change.
namespace EndingPose {
inline cocos2d::Sprite* play(cocos2d::Node& parent, const std::string& hero, bool won, bool brief,
                             cocos2d::Vec2 feet, float size) {
    using namespace cocos2d;
    if (hero != "hayek" && hero != "lainly")
        return nullptr;
    const auto file = "art/ai/endings/" + hero + (won ? "_won.png" : "_lost.png");
    if (!FileUtils::getInstance()->isFileExist(file))
        return nullptr;
    auto texture = Director::getInstance()->getTextureCache()->addImage(file);
    if (!texture || texture->getPixelsWide() != 1920 || texture->getPixelsHigh() != 1920)
        return nullptr;
    auto sprite = Sprite::createWithTexture(texture, Rect(0, 0, 320, 320));
    if (!sprite)
        return nullptr;
    sprite->setAnchorPoint({125.f / 320.f, 15.f / 320.f});
    sprite->setPosition(feet);
    sprite->setScale(size / 320.f);
    parent.addChild(sprite, 1);
    // Keep only the active sprite's texture reference. Four full RGBA sheets
    // would otherwise stay pinned between consecutive runs on small devices.
    Director::getInstance()->getTextureCache()->removeTexture(texture);
    const float movement = brief ? (won ? 2.1f : 1.77f) : (won ? 4.7f : 2.4f);
    sprite->schedule(
        [sprite, movement, elapsed = 0.f, previous = 0](float dt) mutable {
            elapsed += dt;
            const int frame = std::min(35, static_cast<int>(elapsed * 35.f / movement));
            if (frame != previous) {
                sprite->setTextureRect({320.f * (frame % 6), 320.f * (frame / 6), 320, 320});
                previous = frame;
            }
            if (frame == 35)
                sprite->unschedule("ending-pose");
        },
        "ending-pose");
    return sprite;
}
} // namespace EndingPose
