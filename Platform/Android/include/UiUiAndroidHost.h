//
//  Created by ktiays on 2026/11/18.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Application/Window.h"
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Controllers/ViewController.h"
#include <android/native_window.h>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace ipr::vulkan {
class Device;
class LayerRenderer;
} // namespace ipr::vulkan

namespace uiui {

class AndroidHost final {
    public:
    struct Options {
        bool enablesValidation = false;
        std::optional<UserInterfaceStyle> appearanceOverride;
    };

    ~AndroidHost();

    AndroidHost(const AndroidHost &) = delete;
    AndroidHost &operator=(const AndroidHost &) = delete;

    static std::shared_ptr<AndroidHost> create(
        const Options &options,
        std::function<void(ipr::vulkan::Device &)> deviceReadyHandler,
        std::function<std::shared_ptr<ViewController>()> makeRootViewController
    );

    const std::shared_ptr<WindowScene> &windowScene() const;
    const std::shared_ptr<Window> &contentWindow() const;
    ipr::vulkan::Device *device() const;
    ipr::vulkan::LayerRenderer *renderer() const;

    void setWakeCallback(std::function<void()> callback);
    void setStatusBarStyleCallback(std::function<void(StatusBarStyle)> callback);
    void setHomeIndicatorAutoHiddenCallback(std::function<void(bool)> callback);
    void setHapticCallback(std::function<void(int kind, double intensity)> callback);

    void updateEnvironment(
        double displayScale,
        bool systemDarkMode,
        bool rightToLeft,
        EdgeInsets safeAreaInsets,
        double displayCornerRadius
    );

    bool attachSurface(ANativeWindow *window, int pixelWidth, int pixelHeight);
    void resizeSurface(int pixelWidth, int pixelHeight);
    void detachSurface();
    void trimMemory();

    // Advances animations, layouts, and Vulkan rendering for a Choreographer frame timestamp
    // (seconds on `CLOCK_MONOTONIC`). Returns true when another frame callback should be scheduled.
    bool tick(double frameTimeSeconds);

    void pointerEvent(
        PointerPhase phase,
        int pointerId,
        PointerKind kind,
        ipr::Point locationPoints,
        double pressure,
        int buttonBits,
        int modifierBits,
        double eventTimeSeconds
    );

    void hoverEvent(ipr::Point locationPoints, bool exited, int modifierBits, double eventTimeSeconds);

    void scrollWheelEvent(
        ipr::Point locationPoints, ipr::Point deltaPoints, int modifierBits, double eventTimeSeconds
    );

    void cancelAllInput();

    // Dismisses any presented alert/modal or pops the active navigation stack if deeper than root.
    // Returns true when handled inside UiUi, false when the Activity should finish/navigate back.
    bool handleBackPressed();

    static double monotonicTimeSeconds();

    private:
    AndroidHost();

    struct State;
    std::unique_ptr<State> state_;
};

} // namespace uiui
