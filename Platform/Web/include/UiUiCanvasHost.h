//
//  Created by ktiays on 2026/11/10.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Application/Window.h"
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Controllers/ViewController.h"
#if defined(UIUI_WEB_WEBGL)
#include "WebGL/Device.h"
#else
#include <webgpu/webgpu.h>
#endif
#include <functional>
#include <memory>
#include <string>

namespace uiui {
class HomeGrabberView;

// The browser host: connects a WindowScene to an HTML canvas through IPR's WebGPU or WebGL 2 renderer, as
// UiUiHostView connects one to a CAMetalLayer on Apple platforms.
//
// The host acquires a WebGPU device or creates a WebGL 2 context, configures the canvas at its CSS size
// times the display's pixel ratio and follows both, advances updates and renders from requestAnimationFrame,
// and turns the page's touch, mouse, wheel and key events into UiUi events. Touches are digitizer frames of
// every finger down; the mouse is one contact whose buttons are the frame's button mask, and moving
// it without a button hovers. Wheel events become scroll phases: the first after a pause begins a
// scroll, and one ends on the onset of system inertia or after a pause of 140 ms.
//
// The scene follows the page, which may set these globals at any time (the host reads them a few
// times a second):
// - `uiuiAppearance`: "light" or "dark"; otherwise the browser's prefers-color-scheme;
// - `uiuiSafeAreaInsets`: {top, left, bottom, right} in points, the parts of the canvas the device's
//   display or system interface covers (CSS `env(safe-area-inset-*)`); zero otherwise;
// - `uiuiDisplayCornerRadius`: the display's corner radius in points, which container-concentric
//   corners follow; zero otherwise.
// The display scale comes from devicePixelRatio, and the idiom and size classes from the canvas's
// width, as an iPad app's window: from 700 points the pad idiom and a regular width, narrower the
// phone idiom and a compact width; the height is always regular.
//
// With a fine hovering pointer (matchMedia "(hover: hover) and (pointer: fine)" or "(any-pointer: fine)") the
// host hides the browser's cursor over the canvas and UiUi draws its own (WindowScene::setDrawsPointer, a
// UiUi design); a touch turns the drawn pointer off and a mouse or pen turns it on again. The scene's pointer
// lock requests (WindowScene::setPrefersPointerLocked) become requestPointerLock and exitPointerLock, and
// pointerlockchange reports the lock (WindowScene::setPointerLocked). While locked, a virtual pointer clamped
// to the canvas moves by the reported movements and stands for the pointer's location (a UiUi design).
//
// The host calls two optional functions the page defines: `uiuiHostStatus(text, failure)` with the
// adapter's description (`failure` false) or why the host cannot render (`failure` true), and
// `uiuiStatusBarStyle(style)` with the scene's preferred status bar style ("default", "light" or "dark")
// whenever it may have changed. Features the active backend has not ported are reported once each on the
// console. A host lives as long as the page.
class CanvasHost final {
    public:
    static std::shared_ptr<CanvasHost> start(
        std::string canvasSelector, std::function<std::shared_ptr<ViewController>()> makeRootViewController
    );

    static std::shared_ptr<CanvasHost>
    start(std::string canvasSelector, std::shared_ptr<ViewController> rootViewController);

    static std::shared_ptr<CanvasHost> start(std::string canvasSelector, std::shared_ptr<View> rootView);

    ~CanvasHost();

    CanvasHost(const CanvasHost &) = delete;

    CanvasHost &operator=(const CanvasHost &) = delete;

    const std::shared_ptr<WindowScene> &windowScene() const;

    const std::shared_ptr<Window> &contentWindow() const;

    const std::shared_ptr<HomeGrabberView> &homeGrabberView() const;

#if defined(UIUI_WEB_WEBGL)
    // The WebGL 2 device the host renders with, or null when WebGL 2 is unavailable. Encoders of encoded
    // contents (EncodedContentView) are registered on it with `ipr::webgl::registerContentEncoder` (IPR's
    // WebGL/Contents/ContentEncoder.h), their programs and textures created on it first.
    ipr::webgl::Device *device() const;

    // Called once with the device once it exists, at once when it already does. Register synchronous
    // encoders here.
    void setDeviceHandler(std::function<void(ipr::webgl::Device &device)> handler);

    // Called once with the device while the host prepares its WebGL 2 programs; the host withholds the first
    // frame and `uiuiHostStatus` until `completion` reports whether the client's programs succeeded.
    void setDevicePreparationHandler(
        std::function<void(ipr::webgl::Device &device, std::function<void(bool)> completion)> handler
    );
#else
    // The WebGPU device the host renders with, once the browser grants it; null before, and when WebGPU is
    // unavailable. Encoders of encoded contents (EncodedContentView) are registered on it with
    // `ipr::webgpu::registerContentEncoder` (IPR's WebGPU/Contents/ContentEncoder.h), their pipelines made on
    // it first. Code in JavaScript reaches the same device through emdawnwebgpu: in an `EM_JS` function or a
    // JavaScript library linked into the module, `WebGPU.getJsObject(device)` returns the `GPUDevice` for the
    // handle this returns, passed as a pointer. Encoders are C++ functions (`ContentEncoder::encode` receives
    // the pass as a `WGPURenderPassEncoder`, whose `GPURenderPassEncoder` the same call returns).
    WGPUDevice device() const;

    // Called once with the device when the browser grants it, at once when it already has. Register
    // synchronous encoders here.
    void setDeviceHandler(std::function<void(WGPUDevice device)> handler);

    // Called once with the device while the host prepares its WebGPU pipelines; the host withholds the
    // first frame and `uiuiHostStatus` until `completion` reports whether the client's pipelines succeeded.
    void setDevicePreparationHandler(
        std::function<void(WGPUDevice device, std::function<void(bool)> completion)> handler
    );
#endif

    struct State;

    private:
    CanvasHost();

    std::unique_ptr<State> state_;
};
} // namespace uiui
