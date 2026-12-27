/****************************************************************************
 Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.

 http://www.cocos2d-x.org

 Permission is hereby granted, free of charge, to any person obtaining a copy
 of this software and associated documentation files (the "Software"), to deal
 in the Software without restriction, including without limitation the rights
 to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 copies of the Software, and to permit persons to whom the Software is
 furnished to do so, subject to the following conditions:

 The above copyright notice and this permission notice shall be included in
 all copies or substantial portions of the Software.

 THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 THE SOFTWARE.
 ****************************************************************************/

#include "AppDelegate.h"

#include "Audio/GameAudio.h"
#include "Scenes/CharacterSelectScene.h"
#include "Scenes/LobbyScene.h"
#include "Scenes/MainMenuScene.h"

USING_NS_CC;

namespace {

constexpr int designWidth = 1280;
constexpr int designHeight = 720;

} // namespace

AppDelegate::AppDelegate() = default;

AppDelegate::~AppDelegate() {
    GameAudio::shutdown();
}

void AppDelegate::initGLContextAttrs() {
    GLContextAttrs attributes = {8, 8, 8, 8, 24, 8, 0};
    GLView::setGLContextAttrs(attributes);
}

bool AppDelegate::applicationDidFinishLaunching() {
    auto director = Director::getInstance();
    auto view = director->getOpenGLView();
    if (!view) {
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32) || (CC_TARGET_PLATFORM == CC_PLATFORM_MAC) ||                  \
    (CC_TARGET_PLATFORM == CC_PLATFORM_LINUX)
        view = GLViewImpl::createWithRect(u8"向尽头", Rect(0.f, 0.f, designWidth, designHeight), 1.f, true);
#else
        view = GLViewImpl::create(u8"向尽头");
#endif
        if (!view) {
            return false;
        }
        director->setOpenGLView(view);
    }

    director->setDisplayStats(false);
    director->setAnimationInterval(1.0f / 60.0f);
    view->setDesignResolutionSize(designWidth, designHeight, ResolutionPolicy::SHOW_ALL);

    auto menu = MainMenuScene::createScene(
        [] {
            if (auto select = CharacterSelectScene::create()) {
                Director::getInstance()->pushScene(select);
            }
        },
        {},
        [] {
            if (auto lobby = LobbyScene::createScene()) {
                Director::getInstance()->pushScene(lobby);
            }
        });
    if (!menu) {
        return false;
    }
    director->runWithScene(menu);
    // The Win32 audio backend uses the Director scheduler during shutdown.
    director->getEventDispatcher()->addCustomEventListener(Director::EVENT_RESET,
                                                           [](EventCustom*) { GameAudio::shutdown(); });
    GameAudio::playMenuMusic();
    return true;
}

void AppDelegate::applicationDidEnterBackground() {
    Director::getInstance()->stopAnimation();
    GameAudio::pause();
}

void AppDelegate::applicationWillEnterForeground() {
    Director::getInstance()->startAnimation();
    GameAudio::resume();
}
