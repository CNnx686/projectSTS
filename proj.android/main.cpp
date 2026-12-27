#include "AppDelegate.h"

#include <jni.h>
#include <memory>

// Cocos 的 JNI_OnLoad 调用此入口。生命周期和场景仍由共享 AppDelegate 管理。
void cocos_android_app_init(JNIEnv*) {
    static const auto application = std::make_unique<AppDelegate>();
}
