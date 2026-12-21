//
//  Created by ktiays on 2026/11/18.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Diagnostics/Diagnostics.h"
#include "KitGallery/Darwin/KitGallery/Components/Alert/AlertDemo.h"
#include "KitGallery/Darwin/KitGallery/Gallery/GalleryScene.h"
#include "KitGallery/Darwin/KitGalleryIOS/Gallery/GalleryListViewController.h"
#include "KitGallery/Darwin/KitGalleryIOS/Gallery/GalleryPages.h"
#include "Platform/Android/Internal/AndroidGraphicsBridge.h"
#include "Platform/Android/include/UiUiAndroidHost.h"
#include "Source/Resources/Internal/ResourceLocation.h"
#include "Vulkan/Device.h"
#include "Vulkan/LayerRenderer.h"
#include <android/native_window_jni.h>
#include <jni.h>
#include <algorithm>
#include <cctype>
#include <memory>
#include <optional>
#include <string>

namespace uiui::detail {
std::span<const uint8_t> kitGalleryResourceArchive();
} // namespace uiui::detail

namespace {

constexpr const char *kLogCategory = "KitGalleryAndroid";

struct Session {
    std::shared_ptr<uiui::AndroidHost> host;
    std::shared_ptr<uiui::SplitViewController> splitController;
    jobject hostViewGlobalRef = nullptr;
    jmethodID scheduleFrameMethod = nullptr;
    jmethodID hapticMethod = nullptr;
    jmethodID statusBarStyleMethod = nullptr;
    jmethodID homeIndicatorMethod = nullptr;
    jmethodID drawsPointerMethod = nullptr;
    std::string pendingAlertName;
    std::optional<size_t> pendingComponentIndex;
    bool alertPresented = false;
    uint64_t lastLoggedFrame = 0;

    ~Session() {
        if (hostViewGlobalRef) {
            if (JNIEnv *env = uiui::android::currentJNIEnv()) {
                env->DeleteGlobalRef(hostViewGlobalRef);
            }
            hostViewGlobalRef = nullptr;
        }
    }
};

std::string toStdString(JNIEnv *env, jstring str) {
    if (!env || !str) {
        return {};
    }
    const char *utf = env->GetStringUTFChars(str, nullptr);
    if (!utf) {
        return {};
    }
    std::string result(utf);
    env->ReleaseStringUTFChars(str, utf);
    return result;
}

bool equalsIgnoreCase(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

std::optional<size_t> resolveComponentIndex(std::string_view requested) {
    if (requested.empty()) {
        return std::nullopt;
    }
    for (size_t index = 0; index < galleryComponentCount(); ++index) {
        if (equalsIgnoreCase(galleryComponentName(index), requested)) {
            return index;
        }
    }
    return std::nullopt;
}

Session *sessionFromHandle(jlong handle) {
    return reinterpret_cast<Session *>(handle);
}

void applyPendingComponent(Session &session) {
    if (!session.pendingComponentIndex || !session.splitController || !session.host) {
        return;
    }
    const auto navigation = std::dynamic_pointer_cast<uiui::NavigationController>(
        session.splitController->viewController(uiui::SplitViewController::Column::Primary)
    );
    if (!navigation || navigation->viewControllers().empty() || navigation->isTransitioning()) {
        return;
    }
    const auto list =
        std::dynamic_pointer_cast<GalleryListViewController>(navigation->viewControllers().front());
    if (!list) {
        session.pendingComponentIndex.reset();
        return;
    }
    const size_t index = *session.pendingComponentIndex;
    session.pendingComponentIndex.reset();
    try {
        list->setActiveComponent(index);
        if (session.splitController->isCollapsed()) {
            navigation->setViewControllers({list, makeGalleryPage(index)}, false);
        } else {
            list->showComponent(index, false);
        }
        if (auto *renderer = session.host->renderer()) {
            renderer->setNeedsRedraw();
        }
    } catch (const std::exception &error) {
        IPR_REPORT_ERROR(kLogCategory, "Component navigation failed: ", error.what());
    }
}

} // namespace

extern "C" {

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *vm, void *) {
    JNIEnv *env = nullptr;
    if (vm->GetEnv(reinterpret_cast<void **>(&env), JNI_VERSION_1_6) != JNI_OK || !env) {
        return JNI_ERR;
    }
    jclass graphicsClass = env->FindClass("me/ktiays/uiui/AndroidPlatformGraphics");
    if (graphicsClass) {
        uiui::android::setJavaGraphicsBridge(vm, graphicsClass);
        env->DeleteLocalRef(graphicsClass);
    } else {
        env->ExceptionClear();
    }
    uiui::detail::registerEmbeddedResource("KitGallery.resources", uiui::detail::kitGalleryResourceArchive());
    return JNI_VERSION_1_6;
}

JNIEXPORT jlong JNICALL Java_me_ktiays_kitgallery_MainActivity_nativeCreateSession(
    JNIEnv *env,
    jclass,
    jobject hostView,
    jstring componentExtra,
    jstring alertExtra,
    jstring appearanceExtra,
    jboolean enablesValidation
) {
    JavaVM *vm = nullptr;
    env->GetJavaVM(&vm);
    jclass graphicsClass = env->FindClass("me/ktiays/uiui/AndroidPlatformGraphics");
    if (graphicsClass) {
        uiui::android::setJavaGraphicsBridge(vm, graphicsClass);
        env->DeleteLocalRef(graphicsClass);
    } else {
        env->ExceptionClear();
    }

    const std::string requestedComponent = toStdString(env, componentExtra);
    const std::string requestedAlert = toStdString(env, alertExtra);
    const std::string requestedAppearance = toStdString(env, appearanceExtra);

    uiui::AndroidHost::Options options;
    options.enablesValidation = enablesValidation == JNI_TRUE;
    if (equalsIgnoreCase(requestedAppearance, "dark")) {
        options.appearanceOverride = uiui::UserInterfaceStyle::Dark;
    } else if (equalsIgnoreCase(requestedAppearance, "light")) {
        options.appearanceOverride = uiui::UserInterfaceStyle::Light;
    }

    std::optional<size_t> componentIndex = resolveComponentIndex(requestedComponent);
    if (!componentIndex && !requestedAlert.empty()) {
        componentIndex = resolveComponentIndex("Alert");
    }

    auto session = std::make_unique<Session>();
    session->pendingAlertName = requestedAlert;
    if (hostView) {
        session->hostViewGlobalRef = env->NewGlobalRef(hostView);
        jclass viewClass = env->GetObjectClass(hostView);
        if (viewClass) {
            session->scheduleFrameMethod = env->GetMethodID(viewClass, "scheduleFrame", "()V");
            session->hapticMethod = env->GetMethodID(viewClass, "performUiUiHaptic", "(ID)V");
            session->statusBarStyleMethod = env->GetMethodID(viewClass, "onStatusBarStyleFromNative", "(I)V");
            session->drawsPointerMethod = env->GetMethodID(viewClass, "setDrawsPointer", "(Z)V");
            session->homeIndicatorMethod =
                env->GetMethodID(viewClass, "onHomeIndicatorAutoHiddenFromNative", "(Z)V");
            env->DeleteLocalRef(viewClass);
        }
        uiui::android::clearJNIException(env);
    }

    Session *rawSession = session.get();
    session->host = uiui::AndroidHost::create(
        options,
        nullptr,
        [rawSession, componentIndex] {
            auto split = makeGallerySplitViewController(componentIndex);
            if (const auto navigation = std::dynamic_pointer_cast<uiui::NavigationController>(
                    split->viewController(uiui::SplitViewController::Column::Primary)
                )) {
                if (!navigation->viewControllers().empty()) {
                    navigation->viewControllers().front()->setTitle("UIKit Gallery");
                }
            }
            rawSession->splitController = split;
            return split;
        }
    );

    if (!session->host) {
        return 0;
    }

    session->host->setWakeCallback([rawSession] {
        JNIEnv *cbEnv = uiui::android::currentJNIEnv();
        if (cbEnv && rawSession->hostViewGlobalRef && rawSession->scheduleFrameMethod) {
            cbEnv->CallVoidMethod(rawSession->hostViewGlobalRef, rawSession->scheduleFrameMethod);
            uiui::android::clearJNIException(cbEnv);
        }
    });

    session->host->windowScene()->setDrawnPointerRequestHandler([rawSession](bool draws) {
        JNIEnv *env = uiui::android::currentJNIEnv();
        if (env && rawSession->hostViewGlobalRef && rawSession->drawsPointerMethod) {
            env->CallVoidMethod(
                rawSession->hostViewGlobalRef, rawSession->drawsPointerMethod, draws ? JNI_TRUE : JNI_FALSE
            );
            uiui::android::clearJNIException(env);
            rawSession->host->windowScene()->setDrawsPointer(draws);
        }
    });

    session->host->setHapticCallback([rawSession](int kind, double intensity) {
        JNIEnv *cbEnv = uiui::android::currentJNIEnv();
        if (cbEnv && rawSession->hostViewGlobalRef && rawSession->hapticMethod) {
            cbEnv->CallVoidMethod(
                rawSession->hostViewGlobalRef,
                rawSession->hapticMethod,
                static_cast<jint>(kind),
                static_cast<jdouble>(intensity)
            );
            uiui::android::clearJNIException(cbEnv);
        }
    });

    session->host->setStatusBarStyleCallback([rawSession](uiui::StatusBarStyle style) {
        JNIEnv *cbEnv = uiui::android::currentJNIEnv();
        if (cbEnv && rawSession->hostViewGlobalRef && rawSession->statusBarStyleMethod) {
            cbEnv->CallVoidMethod(
                rawSession->hostViewGlobalRef, rawSession->statusBarStyleMethod, static_cast<jint>(style)
            );
            uiui::android::clearJNIException(cbEnv);
        }
    });

    session->host->setHomeIndicatorAutoHiddenCallback([rawSession](bool autoHidden) {
        JNIEnv *cbEnv = uiui::android::currentJNIEnv();
        if (cbEnv && rawSession->hostViewGlobalRef && rawSession->homeIndicatorMethod) {
            cbEnv->CallVoidMethod(
                rawSession->hostViewGlobalRef,
                rawSession->homeIndicatorMethod,
                autoHidden ? JNI_TRUE : JNI_FALSE
            );
            uiui::android::clearJNIException(cbEnv);
        }
    });

    IPR_TRACE(
        kLogCategory,
        "Session created (component='",
        requestedComponent,
        "', appearance='",
        requestedAppearance,
        "', validation=",
        options.enablesValidation ? 1 : 0,
        ")"
    );
    return reinterpret_cast<jlong>(session.release());
}

JNIEXPORT void JNICALL
Java_me_ktiays_kitgallery_MainActivity_nativeDestroySession(JNIEnv *, jclass, jlong handle) {
    delete sessionFromHandle(handle);
}

JNIEXPORT void JNICALL Java_me_ktiays_kitgallery_MainActivity_nativeAttachSurface(
    JNIEnv *env, jclass, jlong handle, jobject surface, jint width, jint height
) {
    Session *session = sessionFromHandle(handle);
    if (!session || !session->host || !surface) {
        return;
    }
    ANativeWindow *window = ANativeWindow_fromSurface(env, surface);
    if (!window) {
        return;
    }
    session->host->attachSurface(window, width, height);
    ANativeWindow_release(window);
}

JNIEXPORT void JNICALL Java_me_ktiays_kitgallery_MainActivity_nativeResizeSurface(
    JNIEnv *, jclass, jlong handle, jint width, jint height
) {
    Session *session = sessionFromHandle(handle);
    if (!session || !session->host) {
        return;
    }
    session->host->resizeSurface(width, height);
}

JNIEXPORT void JNICALL
Java_me_ktiays_kitgallery_MainActivity_nativeDetachSurface(JNIEnv *, jclass, jlong handle) {
    Session *session = sessionFromHandle(handle);
    if (!session || !session->host) {
        return;
    }
    session->host->detachSurface();
}

JNIEXPORT void JNICALL
Java_me_ktiays_kitgallery_MainActivity_nativeTrimMemory(JNIEnv *, jclass, jlong handle) {
    Session *session = sessionFromHandle(handle);
    if (!session || !session->host) {
        return;
    }
    session->host->trimMemory();
}

JNIEXPORT jboolean JNICALL
Java_me_ktiays_kitgallery_MainActivity_nativeTick(JNIEnv *, jclass, jlong handle, jdouble frameTimeSeconds) {
    Session *session = sessionFromHandle(handle);
    if (!session || !session->host) {
        return JNI_FALSE;
    }

    applyPendingComponent(*session);

    if (!session->pendingAlertName.empty() && !session->alertPresented && session->splitController) {
        for (const auto &sample : alertDemoSamples()) {
            if (equalsIgnoreCase(sample.name, session->pendingAlertName)) {
                if (presentDemoAlert(session->splitController, sample, nullptr)) {
                    session->alertPresented = true;
                }
                break;
            }
        }
    }

    const bool keepRunning = session->host->tick(frameTimeSeconds);
    if (auto *renderer = session->host->renderer()) {
        const uint64_t submitted = renderer->submittedFrameCount();
        if (submitted > 0 && submitted != session->lastLoggedFrame &&
            (submitted == 1 || submitted % 60 == 0)) {
            session->lastLoggedFrame = submitted;
            uint64_t validationIssues = 0;
            if (auto *device = session->host->device()) {
                validationIssues = device->validationIssueCount();
            }
            IPR_TRACE(kLogCategory, "Presented frame=", submitted, " validationIssues=", validationIssues);
        }
    }
    return keepRunning ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_me_ktiays_kitgallery_MainActivity_nativeUpdateEnvironment(
    JNIEnv *,
    jclass,
    jlong handle,
    jdouble displayScale,
    jboolean systemDarkMode,
    jboolean rightToLeft,
    jdouble safeTop,
    jdouble safeLeft,
    jdouble safeBottom,
    jdouble safeRight,
    jdouble displayCornerRadius
) {
    Session *session = sessionFromHandle(handle);
    if (!session || !session->host) {
        return;
    }
    session->host->updateEnvironment(
        displayScale,
        systemDarkMode == JNI_TRUE,
        rightToLeft == JNI_TRUE,
        uiui::EdgeInsets{safeTop, safeLeft, safeBottom, safeRight},
        displayCornerRadius
    );
}

JNIEXPORT void JNICALL Java_me_ktiays_kitgallery_MainActivity_nativePointerEvent(
    JNIEnv *,
    jclass,
    jlong handle,
    jint phase,
    jint pointerId,
    jint kind,
    jdouble xPoints,
    jdouble yPoints,
    jdouble pressure,
    jint buttonBits,
    jint modifierBits,
    jdouble eventTimeSeconds
) {
    Session *session = sessionFromHandle(handle);
    if (!session || !session->host || phase < 0 || phase > 3) {
        return;
    }
    const auto pointerKind = (kind == 1) ? uiui::PointerKind::Touch
                                         : ((kind == 2) ? uiui::PointerKind::Pen : uiui::PointerKind::Mouse);
    session->host->pointerEvent(
        static_cast<uiui::PointerPhase>(phase),
        pointerId,
        pointerKind,
        {xPoints, yPoints},
        pressure,
        buttonBits,
        modifierBits,
        eventTimeSeconds
    );
}

JNIEXPORT void JNICALL Java_me_ktiays_kitgallery_MainActivity_nativeHoverEvent(
    JNIEnv *,
    jclass,
    jlong handle,
    jdouble xPoints,
    jdouble yPoints,
    jboolean exited,
    jint modifierBits,
    jdouble eventTimeSeconds
) {
    Session *session = sessionFromHandle(handle);
    if (!session || !session->host) {
        return;
    }
    session->host->hoverEvent({xPoints, yPoints}, exited == JNI_TRUE, modifierBits, eventTimeSeconds);
}

JNIEXPORT void JNICALL Java_me_ktiays_kitgallery_MainActivity_nativeScrollWheelEvent(
    JNIEnv *,
    jclass,
    jlong handle,
    jdouble xPoints,
    jdouble yPoints,
    jdouble deltaXPoints,
    jdouble deltaYPoints,
    jint modifierBits,
    jdouble eventTimeSeconds
) {
    Session *session = sessionFromHandle(handle);
    if (!session || !session->host) {
        return;
    }
    session->host->scrollWheelEvent(
        {xPoints, yPoints}, {deltaXPoints, deltaYPoints}, modifierBits, eventTimeSeconds
    );
}

JNIEXPORT jboolean JNICALL
Java_me_ktiays_kitgallery_MainActivity_nativeHandleBackPressed(JNIEnv *, jclass, jlong handle) {
    Session *session = sessionFromHandle(handle);
    if (!session || !session->host) {
        return JNI_FALSE;
    }
    return session->host->handleBackPressed() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_me_ktiays_kitgallery_MainActivity_nativeShowComponent(
    JNIEnv *env, jclass, jlong handle, jstring componentName
) {
    Session *session = sessionFromHandle(handle);
    if (!session || !session->splitController || !componentName) {
        return;
    }
    const std::string requested = toStdString(env, componentName);
    const auto index = resolveComponentIndex(requested);
    if (!index) {
        return;
    }
    session->pendingComponentIndex = *index;
    applyPendingComponent(*session);
    if (session->pendingComponentIndex && session->host) {
        if (auto *renderer = session->host->renderer()) {
            renderer->setNeedsRedraw();
        }
    }
}

} // extern "C"
