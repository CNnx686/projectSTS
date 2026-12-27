#pragma once

#include "cocos2d.h"
#include "ui/CocosGUI.h"

#include <exception>
#include <functional>
#include <memory>

namespace MenuUI {

#if CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID
inline constexpr auto font = "sans-serif";

// 抬手后 Cocos 仍会派发 click。长按只预览，抬手和取消均不执行操作。
inline void holdToInspect(cocos2d::ui::Widget* button, std::function<void(bool)> inspect,
                          std::function<void()> activate) {
    using Touch = cocos2d::ui::Widget::TouchEventType;
    auto held = std::make_shared<bool>(false);
    button->addTouchEventListener([button, held, inspect](cocos2d::Ref*, Touch phase) {
        constexpr auto key = "cardOrRoutePreview";
        if (phase == Touch::BEGAN) {
            *held = false;
            button->scheduleOnce(
                [button, held, inspect](float) {
                    if (button->isHighlighted()) {
                        *held = true;
                        inspect(true);
                    }
                },
                .38f, key);
        } else if (phase == Touch::CANCELED || phase == Touch::ENDED) {
            button->unschedule(key);
            if (*held)
                inspect(false);
        }
    });
    button->addClickEventListener([held, activate](cocos2d::Ref*) {
        if (!*held)
            activate();
    });
}
#else
inline constexpr auto font = "Microsoft YaHei UI";
#endif

inline cocos2d::Vec2 center() {
    const auto director = cocos2d::Director::getInstance();
    const auto origin = director->getVisibleOrigin();
    const auto size = director->getVisibleSize();
    return {origin.x + size.width / 2.f, origin.y + size.height / 2.f};
}

inline void addBackground(cocos2d::Scene& scene) {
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

inline cocos2d::Label* addLabel(cocos2d::Node& parent, const std::string& text, float size,
                                const cocos2d::Vec2& position) {
    auto label = cocos2d::Label::createWithSystemFont(text, font, size);
    label->setTextColor(cocos2d::Color4B(235, 241, 246, 255));
    label->setPosition(position);
    parent.addChild(label);
    return label;
}

inline cocos2d::ui::Button* addButton(cocos2d::Node& parent, const std::string& text,
                                      const cocos2d::Vec2& position) {
    using cocos2d::ui::Button;

    auto button = Button::create("ui/button-normal.png", "ui/button-pressed.png", "ui/button-disabled.png");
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

// Normalize failed factories to the SDK's null result. Queue transitions only on success.
template <class Factory> auto prepareScene(Factory create) -> decltype(create()) {
    try {
        return create();
    } catch (const std::exception& error) {
        cocos2d::log("Scene creation failed: %s", error.what());
    } catch (...) {
        cocos2d::log("Scene creation failed");
    }
    return nullptr;
}

// A failed content load must leave a way back without starting a session.
inline void showContentError(cocos2d::Scene& scene, const std::string& title, const std::string& detail) {
    using namespace cocos2d;
    addBackground(scene);
    addLabel(scene, title, 30.f, center() + Vec2(0.f, 118.f));
    addLabel(scene, u8"请检查 Resources 中的配置和 Schema 后重试。", 17.f, center() + Vec2(0.f, 68.f));
    auto reason = addLabel(scene, detail, 15.f, center() + Vec2(0.f, -12.f));
    reason->setDimensions(450.f, 108.f);
    reason->setOverflow(Label::Overflow::SHRINK);
    reason->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);
    auto back = addButton(scene, u8"返回主菜单", center() + Vec2(0.f, -126.f));
    back->addClickEventListener([&scene, back](Ref*) {
        if (back->isEnabled() && Director::getInstance()->getRunningScene() == &scene) {
            back->setEnabled(false);
            Director::getInstance()->popScene();
        }
    });
}

} // namespace MenuUI
