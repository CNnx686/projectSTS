#pragma once

#include "ArtManifest.h"
#include "Scenes/MenuUI.h"

#include "base/CCRefPtr.h"

#include <algorithm>
#include <map>
#include <tuple>

namespace BattleUI {

inline const cocos2d::Color4B gold{255, 216, 151, 255};
inline const cocos2d::Color4B mint{138, 235, 216, 255};
inline const cocos2d::Color4B ink{244, 240, 222, 255};

// Win32 system labels rasterize at their natural size. Fit the actual glyph
// bitmap, including multiline descriptions, inside its allotted rectangle.
inline void fitLabel(cocos2d::Label* result, cocos2d::Size bounds) {
    const auto size = result->getContentSize();
    if (size.width > 0 && size.height > 0)
        result->setScale(std::min({1.f, bounds.width / size.width, bounds.height / size.height}));
}

inline cocos2d::Label* label(cocos2d::Node& parent, const std::string& text, float fontSize,
                             cocos2d::Vec2 center, cocos2d::Size bounds, cocos2d::Color4B color = ink,
                             bool wrap = false) {
    using namespace cocos2d;
    auto result = MenuUI::addLabel(parent, text, fontSize, center);
    result->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);
    if (wrap && result->getContentSize().width > bounds.width * 1.28f)
        result->setDimensions(bounds.width, 0.f);
    result->setTextColor(color);
    fitLabel(result, bounds);
    return result;
}

// System-font labels own rasterized glyphs. Only carry static panel text across
// adjacent draws of this scene. Buttons, hints in motion and listeners are new.
class PanelText {
    using Key = std::tuple<std::string, float, float, float, bool, unsigned char, unsigned char,
                           unsigned char, unsigned char>;
    using Labels = std::multimap<Key, cocos2d::RefPtr<cocos2d::Label>>;
    Labels previous_, current_;

public:
    void beginRedraw() { previous_.swap(current_); }
    void endRedraw() { previous_.clear(); }

    enum class Height { Fixed, Refit };

    void label(cocos2d::Node& parent, const std::string& text, float fontSize, cocos2d::Vec2 center,
               cocos2d::Size bounds, cocos2d::Color4B color = ink, bool wrap = false,
               Height height = Height::Fixed) {
        // Wrapping depends on width. A card footer changes only the space
        // available for fitting, so the original bitmap can be used again.
        const float keyHeight = height == Height::Refit ? -1.f : bounds.height;
        Key key{text, fontSize, bounds.width, keyHeight, wrap, color.r, color.g, color.b, color.a};
        auto it = previous_.find(key);
        if (it == previous_.end()) {
            current_.emplace(std::move(key),
                             BattleUI::label(parent, text, fontSize, center, bounds, color, wrap));
            return;
        }

        // Each occurrence needs its own node, even for a hand of identical cards.
        auto node = it->second.get();
        node->removeFromParent();
        node->setPosition(center);
        if (height == Height::Refit)
            fitLabel(node, bounds);
        parent.addChild(node);
        current_.insert(previous_.extract(it));
    }
};

inline cocos2d::DrawNode* plate(cocos2d::Node& parent, cocos2d::Vec2 center, cocos2d::Size size,
                                cocos2d::Color4F fill = {0.04f, 0.09f, 0.11f, 0.92f}) {
    using namespace cocos2d;
    auto frame = DrawNode::create();
    Vec2 half(size.width / 2.f, size.height / 2.f);
    frame->drawSolidRect(center - half, center + half, fill);
    frame->drawRect(center - half, center + half, {0.84f, 0.68f, 0.42f, 0.58f});
    parent.addChild(frame);
    return frame;
}

inline void icon(cocos2d::Node& parent, const std::string& key, cocos2d::Vec2 center, float edge) {
    auto image = ArtManifest::create(ArtManifest::Category::Icon, key, {edge, edge});
    image.node->setPosition(center);
    parent.addChild(image.node);
}

inline cocos2d::Sprite* background(cocos2d::Scene& scene, const std::string& key) {
    auto art = ArtManifest::create(ArtManifest::Category::Background, key, {1280.f, 720.f});
    art.node->setPosition(MenuUI::center());
    scene.addChild(art.node, -2);
    return art.sprite;
}

} // namespace BattleUI
