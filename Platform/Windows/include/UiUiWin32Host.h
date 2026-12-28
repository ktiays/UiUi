//
//  UiUiWin32Host.h
//  The Windows host: a Win32 window presenting a WindowScene through IPR's WebGPU renderer (Dawn,
//  D3D12), with mouse, wheel, hover and key input translated to UiUi events.
//

#pragma once

#include "UiUi/Application/Window.h"
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Controllers/ViewController.h"
#include "UiUi/Events/InputEvents.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace ipr::webgpu {
class Device;
class LayerRenderer;
} // namespace ipr::webgpu

namespace uiui {

class Win32Host final {
    public:
    // Internal state shared with the window procedure.
    struct State;

    struct Options {
        // The window title.
        std::wstring title = L"UiUi";
        // The initial client size in points (1/96 inch); the host scales it for the window's DPI.
        int width = 1280;
        int height = 800;
        bool enablesValidation = false;
        std::optional<UserInterfaceStyle> appearanceOverride;
    };

    ~Win32Host();

    Win32Host(const Win32Host &) = delete;

    Win32Host &operator=(const Win32Host &) = delete;

    // Creates the host and shows its window. The WebGPU device is requested immediately; it arrives
    // while `tick` (or `run`) processes events. Returns null when the window cannot be created.
    static std::shared_ptr<Win32Host> create(
        const Options &options,
        std::function<void(ipr::webgpu::Device &)> deviceReadyHandler,
        std::function<std::shared_ptr<ViewController>()> makeRootViewController
    );

    const std::shared_ptr<WindowScene> &windowScene() const;

    const std::shared_ptr<Window> &contentWindow() const;

    ipr::webgpu::Device *device() const;

    ipr::webgpu::LayerRenderer *renderer() const;

    // Whether the WebGPU device was lost or could not be created.
    bool hasFailed() const;

    // Called when the host needs the frame loop to run soon (from another source of change).
    void setWakeCallback(std::function<void()> callback);

    // Advances device callbacks, animations and rendering for one turn of the message loop. Returns
    // true while work is pending (device or pipelines starting, a redraw, animations, wheel phases).
    bool tick();

    // Runs the message loop until the window closes; returns the process exit code.
    int run();

    void requestClose();

    void cancelAllInput();

    // Resizes the client area to physical pixels (called from WM_SIZE).
    void resizeClient(int pixelWidth, int pixelHeight);

    // Input entry points, also usable by automated hosts. Times are monotonic seconds; a
    // non-positive or out-of-range time means now.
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

    void wheelEvent(
        ipr::Point locationPoints,
        ipr::Point delta,
        ipr::Point wheelDelta,
        int modifierBits,
        double eventTimeSeconds
    );

    void keyEvent(Key key, bool pressed, bool repeats, uint32_t modifiers, const std::string &characters = {});

    // Sends a user-defined callback request: posts a message that wakes the loop and calls `handler`
    // on the UI thread (used by native input dialogs and HTTP completion posted to the UI thread).
    void post(std::function<void()> task);

    static double monotonicTimeSeconds();

    // HWND and HINSTANCE of the host window.
    void *nativeWindowHandle() const;

    void *nativeInstanceHandle() const;

    private:
    Win32Host();

    std::unique_ptr<State> state_;
};

} // namespace uiui
