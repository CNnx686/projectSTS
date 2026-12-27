#pragma once

#include "MenuUI.h"
#include "Views/ArtManifest.h"
#include <algorithm>
#include <cmath>

// Coordinates use the game's 1280 x 720 design space. Controls retain their
// own hit areas; decoration and focus strokes never receive touches.
namespace ExpeditionUI {
using namespace cocos2d;
using Button = ui::Button;
inline const Color4B paper{251, 239, 210, 255}, gold{248, 204, 127, 255}, teal{130, 236, 218, 255},
    quiet{184, 204, 202, 255};
inline const Color4F brass{.76f, .57f, .31f, .78f}, shade{.038f, .084f, .099f, .91f};

inline Label* text(Node& parent, const std::string& value, float size, Vec2 at, Color4B color = paper,
                   bool serif = false) {
    auto label = Label::createWithSystemFont(value, serif ? "SimSun" : MenuUI::font, size);
    label->setPosition(at);
    label->setTextColor(color);
    label->enableShadow(Color4B(0, 0, 0, 190), Size(1, -2));
    parent.addChild(label);
    return label;
}

inline void constrain(Label* label, float width, float height) {
    label->setDimensions(width, height);
    label->setOverflow(Label::Overflow::SHRINK);
    label->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);
}

inline DrawNode* pen(Node& parent, Vec2 at, int z = 0) {
    auto d = DrawNode::create();
    d->setPosition(at);
    parent.addChild(d, z);
    return d;
}

inline void bevel(DrawNode& d, Size size, Color4F fill, Color4F line, float cut = 9.f) {
    const float w = size.width / 2.f, h = size.height / 2.f;
    const Vec2 p[] = {{-w + cut, -h}, {w - cut, -h}, {w, -h + cut}, {w, h - cut},
                      {w - cut, h},   {-w + cut, h}, {-w, h - cut}, {-w, -h + cut}};
    d.drawSolidPoly(p, 8, fill);
    for (int i = 0; i < 8; ++i)
        d.drawSegment(p[i], p[(i + 1) % 8], 1.05f, line);
}

inline void star(DrawNode& d, Vec2 p, float r, Color4F color) {
    for (int i = 0; i < 4; ++i) {
        const Vec2 v = Vec2::forAngle(i * 1.57079633f);
        d.drawTriangle(p + v * r, p + v.getPerp() * (r * .26f), p - v.getPerp() * (r * .26f), color);
    }
}

inline void rule(Node& parent, Vec2 at, float half) {
    auto d = pen(parent, at);
    for (float side : {-1.f, 1.f}) {
        d->drawSegment({side * 20, 0}, {side * half, 0}, .7f, brass);
        star(*d, {side * (half + 6), 0}, 4, brass);
    }
    star(*d, {}, 11, Color4F(gold));
}

inline void halo(Node& parent, Vec2 at, float radius) {
    auto d = pen(parent, at);
    for (float f : {.94f, 1.f})
        d->drawCircle({}, radius * f, 0, 128, false, Color4F(.95f, .74f, .39f, .55f));
    for (int i = 0; i < 64; ++i) {
        auto v = Vec2::forAngle(i * 6.28318531f / 64.f);
        d->drawSegment(v * (radius * .94f), v * (radius * (i % 4 ? .965f : 1.f)), .65f, brass);
        if (i % 8 == 0)
            star(*d, v * radius, 9, Color4F(gold));
    }
}

inline void backdrop(Scene& scene, unsigned char dim) {
    auto ground = LayerColor::create(Color4B(10, 23, 30, 255), 1280, 720);
    ground->setPosition(MenuUI::center() - Vec2(640, 360));
    scene.addChild(ground, -11);
    auto art = ArtManifest::create(ArtManifest::Category::Background, "ambience", {1280, 720});
    art.node->setPosition(MenuUI::center());
    scene.addChild(art.node, -10);
    auto veil = LayerColor::create(Color4B(5, 14, 20, dim), 1280, 720);
    veil->setPosition(MenuUI::center() - Vec2(640, 360));
    scene.addChild(veil, -9);
}

inline void icon(Node& parent, const std::string& id, Vec2 at, float size) {
    auto art = ArtManifest::create(ArtManifest::Category::Icon, id, {size, size});
    art.node->setPosition(at);
    parent.addChild(art.node);
}

inline void portrait(Node& parent, const std::string& id, Vec2 center, float height) {
    auto art = ArtManifest::create(ArtManifest::Category::Character, id, {height * .7f, height});
    art.node->setPosition(center);
    parent.addChild(art.node);
}

inline void hover(ui::Widget* b, Node* target, std::function<void(bool)> change = {}) {
    auto mouse = EventListenerMouse::create();
    mouse->onMouseMove = [b, target, change](EventMouse* e) {
        bool visible = b->isEnabled();
        for (auto n = static_cast<Node*>(b); n && visible; n = n->getParent())
            visible = n->isVisible();
        const auto p = b->convertToNodeSpace({e->getCursorX(), e->getCursorY()});
        const bool inside = visible && Rect(Vec2::ZERO, b->getContentSize()).containsPoint(p);
        if (inside == target->isVisible())
            return;
        target->setVisible(inside);
        if (change)
            change(inside);
    };
    b->getEventDispatcher()->addEventListenerWithSceneGraphPriority(mouse, b);
}

enum class Style { Gold, Slate, Plain };
inline Button* button(Node& parent, const std::string& caption, Vec2 at, Size size,
                      Style style = Style::Slate, float font = 23.f) {
    auto b = Button::create();
    b->ignoreContentAdaptWithSize(false);
    b->setContentSize(size);
    b->setPosition(at);
    b->setTitleFontName(MenuUI::font);
    b->setTitleFontSize(font);
    b->setTitleText(caption);
    b->setTitleColor(Color3B(paper));
    b->setPressedActionEnabled(false);
    parent.addChild(b);
    const Vec2 mid(size.width / 2, size.height / 2);
    auto plate = pen(*b, mid, -4);
    plate->setName("plate");
    const bool primary = style == Style::Gold;
    const auto edge = primary ? Color4F(gold) : Color4F(.48f, .68f, .66f, .82f);
    if (style != Style::Plain) {
        bevel(*plate, size, primary ? Color4F(.44f, .24f, .086f, .97f) : Color4F(.06f, .17f, .19f, .96f),
              edge);
        if (primary)
            bevel(*plate, {size.width - 10, size.height - 10}, {1, .7f, .22f, .09f}, brass, 6);
        for (float side : {-1.f, 1.f})
            star(*plate, {side * (mid.x - 19), 0}, primary ? 6.f : 4.f, edge);
    } else
        plate->drawSegment({-mid.x + 12, -mid.y + 3}, {mid.x - 12, -mid.y + 3}, .6f, brass);
    auto focus = pen(*b, mid, -3);
    focus->setName("focus");
    bevel(*focus, size, {1, .84f, .45f, .14f}, Color4F(gold));
    focus->setVisible(false);
    hover(b, focus);
    return b;
}

inline void enabled(Button* b, bool active) {
    b->setEnabled(active);
    b->setTitleColor(Color3B(active ? paper : quiet));
    b->getChildByName("plate")->setOpacity(active ? 255 : 95);
    if (!active)
        b->getChildByName("focus")->setVisible(false);
}
} // namespace ExpeditionUI
