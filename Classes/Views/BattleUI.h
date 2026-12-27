#pragma once

#include "ArtManifest.h"
#include "Scenes/MenuUI.h"

#include <algorithm>

namespace BattleUI {

inline const cocos2d::Color4B gold{255, 216, 151, 255};
inline const cocos2d::Color4B mint{138, 235, 216, 255};
inline const cocos2d::Color4B ink{244, 240, 222, 255};

// Win32 system labels rasterize at their natural size. Fit the actual glyph
// bitmap, including multiline descriptions, inside its allotted rectangle.
inline cocos2d::Label* label(cocos2d::Node& parent, const std::string& text, float fontSize,
    cocos2d::Vec2 center, cocos2d::Size bounds, cocos2d::Color4B color = ink, bool wrap = false)
{
    using namespace cocos2d;
    auto result = MenuUI::addLabel(parent, text, fontSize, center);
    result->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);
    if (wrap && result->getContentSize().width > bounds.width * 1.28f)
        result->setDimensions(bounds.width, 0.f);
    result->setTextColor(color);
    const auto size = result->getContentSize();
    if (size.width > 0 && size.height > 0)
        result->setScale(std::min({1.f, bounds.width / size.width, bounds.height / size.height}));
    return result;
}

inline cocos2d::DrawNode* plate(cocos2d::Node& parent, cocos2d::Vec2 center, cocos2d::Size size,
    cocos2d::Color4F fill = {0.04f, 0.09f, 0.11f, 0.92f})
{
    using namespace cocos2d;
    auto frame = DrawNode::create();
    Vec2 half(size.width / 2.f, size.height / 2.f);
    frame->drawSolidRect(center - half, center + half, fill);
    frame->drawRect(center - half, center + half, {0.84f, 0.68f, 0.42f, 0.58f});
    parent.addChild(frame);
    return frame;
}

inline void icon(cocos2d::Node& parent, const std::string& key, cocos2d::Vec2 center, float edge)
{
    auto image = ArtManifest::create(ArtManifest::Category::Icon, key, {edge, edge});
    image.node->setPosition(center);
    parent.addChild(image.node);
}

inline cocos2d::Sprite* background(cocos2d::Scene& scene, const std::string& key)
{
    auto art = ArtManifest::create(ArtManifest::Category::Background, key, {1280.f, 720.f});
    art.node->setPosition(MenuUI::center());
    scene.addChild(art.node, -2);
    return art.sprite;
}

} // namespace BattleUI
