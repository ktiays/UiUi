//
//  Created by ktiays on 2026/11/18.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Application/Internal/DefaultWritingDirection.h"
#include "Platform/Android/Internal/AndroidGraphicsBridge.h"

namespace uiui::detail {

bool defaultWritingDirectionIsRightToLeft() {
    JNIEnv *env = android::currentJNIEnv();
    jclass bridge = android::graphicsBridgeClass();
    if (!env || !bridge) {
        return false;
    }
    jmethodID method = env->GetStaticMethodID(bridge, "isDefaultLocaleRightToLeft", "()Z");
    if (!method) {
        android::clearJNIException(env);
        return false;
    }
    const jboolean result = env->CallStaticBooleanMethod(bridge, method);
    android::clearJNIException(env);
    return result == JNI_TRUE;
}

} // namespace uiui::detail
