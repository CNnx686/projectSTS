#pragma once

#include "cocos2d.h"
#include "ui/CocosGUI.h"

namespace MenuUI {

inline constexpr auto font = "Microsoft YaHei UI";

inline cocos2d::Vec2 center()
{
    const auto director = cocos2d::Director::getInstance();
    const auto origin = director->getVisibleOrigin();
    const auto size = director->getVisibleSize();
    return {origin.x + size.width / 2.f, origin.y + size.height / 2.f};
}

inline void addBackground(cocos2d::Scene& scene)
{
    using namespace cocos2d;

    const auto director = Director::getInstance();
    const auto origin = director->getVisibleOrigin();
    const auto size = director->getVisibleSize();
    auto background = LayerColor::create(Color4B(17, 24, 33, 255), size.width, size.height);
    background->setPosition(origin);
    scene.addChild(background);

    auto panel = LayerColor::create(Color4B(26, 37, 49, 255), 488.f, 576.f);
    panel->setPosition(center() - Vec2(244.f, 288.f));
    scene.addChild(panel);
}

inline cocos2d::Label* addLabel(cocos2d::Node& parent, const std::string& text,
    float size, const cocos2d::Vec2& position)
{
    auto label = cocos2d::Label::createWithSystemFont(text, font, size);
    label->setTextColor(cocos2d::Color4B(235, 241, 246, 255));
    label->setPosition(position);
    parent.addChild(label);
    return label;
}

inline cocos2d::ui::Button* addButton(cocos2d::Node& parent, const std::string& text,
    const cocos2d::Vec2& position)
{
    using cocos2d::ui::Button;

    auto button = Button::create("ui/button-normal.png", "ui/button-pressed.png",
        "ui/button-disabled.png");
    button->setScale9Enabled(true);
    button->setContentSize({320.f, 52.f});
    button->setTitleFontName(font);
    button->setTitleFontSize(23);
    button->setTitleColor(cocos2d::Color3B(235, 241, 246));
    button->setTitleText(text);
    button->setPosition(position);
    parent.addChild(button);
    return button;
}

} // namespace MenuUI
