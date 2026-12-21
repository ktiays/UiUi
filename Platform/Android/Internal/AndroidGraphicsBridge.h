//
//  Created by ktiays on 2026/11/18.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include <jni.h>

namespace uiui::android {

// Registers the process JVM and static `me.ktiays.uiui.AndroidPlatformGraphics` class for UiUi's
// Android platform services (default writing direction, path rasterization, image decoding fallback,
// and Typeset text rendering).
void setJavaGraphicsBridge(JavaVM *vm, jclass graphicsClass);

JavaVM *javaVM();

JNIEnv *currentJNIEnv();

jclass graphicsBridgeClass();

void clearJNIException(JNIEnv *env);

} // namespace uiui::android
