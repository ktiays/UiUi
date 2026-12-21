//
//  Created by ktiays on 2026/11/18.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Platform/Android/Internal/AndroidGraphicsBridge.h"
#include "Typeset/Platform/Android/AndroidText.h"
#include <mutex>

namespace uiui::android {

namespace {

struct State {
    std::mutex mutex;
    JavaVM *vm = nullptr;
    jclass graphicsClass = nullptr;
};

State &state() {
    static State instance;
    return instance;
}

} // namespace

void setJavaGraphicsBridge(JavaVM *vm, jclass graphicsClass) {
    State &s = state();
    {
        std::lock_guard<std::mutex> lock(s.mutex);
        s.vm = vm;
        if (vm && graphicsClass) {
            JNIEnv *env = nullptr;
            if (vm->GetEnv(reinterpret_cast<void **>(&env), JNI_VERSION_1_6) == JNI_OK && env) {
                if (s.graphicsClass) {
                    env->DeleteGlobalRef(s.graphicsClass);
                }
                s.graphicsClass = static_cast<jclass>(env->NewGlobalRef(graphicsClass));
            }
        }
    }
    typeset::android::setJavaBridge(vm, graphicsClass);
}

JavaVM *javaVM() {
    State &s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    return s.vm;
}

JNIEnv *currentJNIEnv() {
    JavaVM *vm = javaVM();
    if (!vm) {
        return nullptr;
    }
    JNIEnv *env = nullptr;
    const jint status = vm->GetEnv(reinterpret_cast<void **>(&env), JNI_VERSION_1_6);
    if (status == JNI_OK) {
        return env;
    }
    if (status == JNI_EDETACHED) {
        if (vm->AttachCurrentThread(&env, nullptr) == JNI_OK) {
            return env;
        }
    }
    return nullptr;
}

jclass graphicsBridgeClass() {
    State &s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    return s.graphicsClass;
}

void clearJNIException(JNIEnv *env) {
    if (env && env->ExceptionCheck()) {
        env->ExceptionClear();
    }
}

} // namespace uiui::android
