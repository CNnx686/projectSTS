#include "SettingsScene.h"

#include "Audio/GameAudio.h"
#include "MenuUI.h"

#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
#include "platform/desktop/CCGLViewImpl-desktop.h"
#endif

using namespace cocos2d;

#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
namespace {

Size lastWindowSize(1280.f, 720.f);

} // namespace
#endif

bool SettingsScene::init()
{
    if (!Scene::init())
    {
        return false;
    }

    MenuUI::addBackground(*this);
    const auto center = MenuUI::center();
    MenuUI::addLabel(*this, u8"设置", 42.f, center + Vec2(0.f, 220.f));
    MenuUI::addLabel(*this, u8"音量", 23.f, center + Vec2(-126.f, 131.f));

    auto volumeLabel = MenuUI::addLabel(*this, std::to_string(GameAudio::volumePercent()) + "%",
        23.f, center + Vec2(128.f, 131.f));

    auto slider = ui::Slider::create();
    slider->loadBarTexture("ui/slider-track.png");
    slider->loadProgressBarTexture("ui/slider-fill.png");
    slider->loadSlidBallTextures("ui/slider-thumb.png", "ui/slider-thumb.png", "ui/slider-thumb.png");
    slider->setScale9Enabled(true);
    slider->setContentSize({320.f, 26.f});
    slider->setMaxPercent(100);
    slider->setPercent(GameAudio::volumePercent());
    slider->setPosition(center + Vec2(0.f, 80.f));
    slider->addEventListener([slider, volumeLabel](Ref*, ui::Slider::EventType event) {
        if (event == ui::Slider::EventType::ON_PERCENTAGE_CHANGED)
        {
            const int percent = slider->getPercent();
            GameAudio::setVolumePercent(percent);
            volumeLabel->setString(std::to_string(percent) + "%");
        }
    });
    slider->addTouchEventListener([](Ref*, ui::Widget::TouchEventType event) {
        if (event == ui::Widget::TouchEventType::ENDED)
        {
            GameAudio::playMenuEffect();
        }
    });
    addChild(slider);

    modeButton_ = MenuUI::addButton(*this, "", center + Vec2(0.f, -20.f));
    modeButton_->addClickEventListener([this](Ref*) {
        toggleWindowMode();
        GameAudio::playMenuEffect();
    });

    auto back = MenuUI::addButton(*this, u8"返回主菜单", center + Vec2(0.f, -130.f));
    back->addClickEventListener([](Ref*) {
        GameAudio::playMenuEffect();
        Director::getInstance()->popScene();
    });
    feedback_ = MenuUI::addLabel(*this, "", 18.f, center + Vec2(0.f, -208.f));

    refreshWindowMode();
    return true;
}

void SettingsScene::refreshWindowMode()
{
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
    const auto view = static_cast<GLViewImpl*>(Director::getInstance()->getOpenGLView());
    modeButton_->setEnabled(view != nullptr);
    modeButton_->setTitleText(view && view->isFullscreen() ? u8"全屏 · 切回窗口" : u8"窗口 · 切换全屏");
#else
    modeButton_->setTitleText(u8"此平台不支持切换全屏");
    modeButton_->setEnabled(false);
#endif
}

void SettingsScene::toggleWindowMode()
{
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
    const auto view = static_cast<GLViewImpl*>(Director::getInstance()->getOpenGLView());
    if (!view)
    {
        return;
    }

    const bool wasFullscreen = view->isFullscreen();
    if (wasFullscreen)
    {
        view->setWindowed(static_cast<int>(lastWindowSize.width), static_cast<int>(lastWindowSize.height));
    }
    else
    {
        lastWindowSize = view->getFrameSize();
        view->setFullscreen();
    }

    refreshWindowMode();
    feedback_->setString(wasFullscreen == view->isFullscreen() ? u8"无法切换显示模式。" : "");
#endif
}
