#include "SettingsScene.h"

#include "Audio/GameAudio.h"
#include "ExpeditionUI.h"
#include "Finale.h"

#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
#include "platform/desktop/CCGLViewImpl-desktop.h"
#endif

using namespace cocos2d;

#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
namespace {

Size lastWindowSize(1280.f, 720.f);

} // namespace
#endif

bool SettingsScene::init() {
    if (!Scene::init()) {
        return false;
    }

    using namespace ExpeditionUI;
    backdrop(*this, 93);
    const auto center = MenuUI::center();
    halo(*this, center, 330);
    bevel(*pen(*this, center), {672, 560}, shade, brass, 28);
    text(*this, u8"游戏设置", 46, center + Vec2(0, 202), paper, true);
    rule(*this, center + Vec2(0, 151), 241);
    text(*this, u8"游戏音量", 24, center + Vec2(-188, 91));
    auto volumeLabel =
        text(*this, std::to_string(GameAudio::volumePercent()) + "%", 26, center + Vec2(198, 91), teal);
    for (int i = -2; i <= 2; ++i)
        star(*pen(*this, center + Vec2(114.f * i, 6)), {}, 4, brass);
    auto slider = ui::Slider::create();
    slider->loadBarTexture("ui/slider-track.png");
    slider->loadProgressBarTexture("ui/slider-fill.png");
    slider->loadSlidBallTextures("ui/slider-thumb.png", "ui/slider-thumb.png", "ui/slider-thumb.png");
    slider->setScale9Enabled(true);
    slider->setContentSize({456.f, 26.f});
    slider->setMaxPercent(100);
    slider->setPercent(GameAudio::volumePercent());
    slider->setPosition(center + Vec2(0, 41));
    slider->addEventListener([slider, volumeLabel](Ref*, ui::Slider::EventType event) {
        if (event == ui::Slider::EventType::ON_PERCENTAGE_CHANGED) {
            const int percent = slider->getPercent();
            GameAudio::setVolumePercent(percent);
            volumeLabel->setString(std::to_string(percent) + "%");
        }
    });
    slider->addTouchEventListener([](Ref*, ui::Widget::TouchEventType event) {
        if (event == ui::Widget::TouchEventType::ENDED) {
            GameAudio::playMenuEffect();
        }
    });
    addChild(slider);

    text(*this, u8"显示模式", 24, center + Vec2(-188, -61));
    modeButton_ = button(*this, "", center + Vec2(100, -61), {266, 54}, Style::Slate, 21);
    modeButton_->addClickEventListener([this](Ref*) {
        toggleWindowMode();
        GameAudio::playMenuEffect();
    });

    setOnEnterCallback([] { GameAudio::playMenuMusic(); });
    auto preview = button(*this, u8"胜负演出", center + Vec2(-132, -200), {236, 60}, Style::Slate);
    preview->addClickEventListener([this](Ref*) {
        if (Director::getInstance()->getRunningScene() == this)
            if (auto scene = Finale::preview(0))
                Director::getInstance()->pushScene(scene);
    });
    auto back = button(*this, u8"返回主菜单", center + Vec2(132, -200), {236, 60}, Style::Gold);
    back->addClickEventListener([back](Ref*) {
        if (!back->isEnabled())
            return;
        back->setEnabled(false);
        GameAudio::playMenuEffect();
        Director::getInstance()->popScene();
    });
    feedback_ = text(*this, "", 19, center + Vec2(0, -129), gold);

    refreshWindowMode();
    return true;
}

void SettingsScene::refreshWindowMode() {
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
    const auto view = static_cast<GLViewImpl*>(Director::getInstance()->getOpenGLView());
    modeButton_->setEnabled(view != nullptr);
    modeButton_->setTitleText(view && view->isFullscreen() ? u8"全屏 · 切回窗口" : u8"窗口 · 切换全屏");
#elif CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID
    modeButton_->setTitleText(u8"横屏 · 自动适配");
    modeButton_->setEnabled(false);
#else
    modeButton_->setTitleText(u8"此平台不支持切换全屏");
    modeButton_->setEnabled(false);
#endif
}

void SettingsScene::toggleWindowMode() {
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
    const auto view = static_cast<GLViewImpl*>(Director::getInstance()->getOpenGLView());
    if (!view) {
        return;
    }

    const bool wasFullscreen = view->isFullscreen();
    if (wasFullscreen) {
        view->setWindowed(static_cast<int>(lastWindowSize.width), static_cast<int>(lastWindowSize.height));
    } else {
        lastWindowSize = view->getFrameSize();
        view->setFullscreen();
    }

    refreshWindowMode();
    feedback_->setString(wasFullscreen == view->isFullscreen() ? u8"无法切换显示模式。" : "");
#endif
}
