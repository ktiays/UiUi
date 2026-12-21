//
//  Created by ktiays on 2026/11/10.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Platform/Web/include/UiUiCanvasHost.h"
#include "Platform/Internal/FrameTargetClock.h"
#include "Platform/Web/Internal/AnimationFrameLoop.h"
#include "Platform/Web/Internal/WheelEventInterpreter.h"
#include "UiUi/Application/Application.h"
#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Events/InputEvents.h"
#include "UiUi/Events/Internal/ScrollEvent/ScrollEvent.h"
#include "UiUi/Events/PointerEvent.h"
#include "UiUi/Views/HomeGrabber/HomeGrabberView.h"
#include "UiUi/Views/ScrollView/ScrollView.h"
#if defined(UIUI_WEB_WEBGL)
#include "Diagnostics/Diagnostics.h"
#include "WebGL/Device.h"
#include "WebGL/LayerRenderer.h"
#include "WebGL/RenderOutput.h"
#else
#include "WebGPU/Device.h"
#include "WebGPU/Handle.h"
#include "WebGPU/LayerRenderer.h"
#include "WebGPU/RenderOutput.h"
#endif
#include <emscripten/emscripten.h>
#include <emscripten/html5.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>
#include <variant>
#include <vector>

// The page's events reach the host through listeners this file installs on the canvas and the window
// (Pointer Events for every pointer, wheel and key events), which call the exported functions below
// with the host's index. Pointer locations are CSS pixels from the canvas's top-left corner, the
// scene's points. Every input event carries its own time (Event.timeStamp, milliseconds on the clock
// emscripten_get_now reads), not the time the page handles it: a browser handles several events in one
// task and aligns them to its frames, and velocities measured from handling times are noise. Bodies use
// double-quoted strings only, as EM_JS stringifies them.

extern "C" {
EMSCRIPTEN_KEEPALIVE void uiui_canvas_pointer(
    int host,
    int phase,
    int pointer,
    int kind,
    double x,
    double y,
    double pressure,
    int buttons,
    int modifiers,
    double time
);
EMSCRIPTEN_KEEPALIVE void
uiui_canvas_hover(int host, double x, double y, int exited, int modifiers, double time);
EMSCRIPTEN_KEEPALIVE void uiui_canvas_wheel(
    int host,
    double x,
    double y,
    double deltaX,
    double deltaY,
    int mode,
    double wheelDeltaX,
    double wheelDeltaY,
    int modifiers,
    double time
);
EMSCRIPTEN_KEEPALIVE void uiui_canvas_gesture(
    int host, int phase, double x, double y, double scale, double rotation, int modifiers, double time
);
EMSCRIPTEN_KEEPALIVE int
uiui_canvas_key(int host, int key, int pressed, int repeats, int modifiers, int first, int second);
EMSCRIPTEN_KEEPALIVE void uiui_canvas_blur(int host);
EMSCRIPTEN_KEEPALIVE void uiui_canvas_draws_pointer(int host, int draws);
EMSCRIPTEN_KEEPALIVE void uiui_canvas_pointer_lock(int host, int locked);
EMSCRIPTEN_KEEPALIVE void uiui_canvas_wake(int host);
EMSCRIPTEN_KEEPALIVE void uiui_canvas_size_invalidated(int host);
}

// clang-format off
EM_JS(void, uiui_canvas_install_input, (const char *selectorText, int host), {
    var canvas = document.querySelector(UTF8ToString(selectorText));
    if (!canvas) {
        return;
    }
    canvas.style.touchAction = "none";
    var active = new Set();
    var modifiers = function(event) {
        return (event.shiftKey ? 1 : 0) | (event.ctrlKey ? 2 : 0) | (event.altKey ? 4 : 0) | (event.metaKey ? 8 : 0) |
            (event.getModifierState && event.getModifierState("CapsLock") ? 16 : 0);
    };
    var cachedLayout = null;
    var invalidateLayout = function() {
        cachedLayout = null;
        _uiui_canvas_size_invalidated(host);
    };
    var layoutOf = function() {
        if (cachedLayout) {
            return cachedLayout;
        }
        var rect = canvas.getBoundingClientRect();
        var style = getComputedStyle(canvas);
        var cssW = parseFloat(style.width) || rect.width;
        var cssH = parseFloat(style.height) || rect.height;
        var scaleX = rect.width > 0 ? cssW / rect.width : 1;
        var scaleY = rect.height > 0 ? cssH / rect.height : 1;
        cachedLayout = {left: rect.left, top: rect.top, cssW: cssW, cssH: cssH, scaleX: scaleX, scaleY: scaleY};
        return cachedLayout;
    };
    var pointOf = function(event) {
        if (document.pointerLockElement === canvas) {
            return [virtualPoint[0], virtualPoint[1]];
        }
        var layout = layoutOf();
        virtualPoint = [(event.clientX - layout.left) * layout.scaleX, (event.clientY - layout.top) * layout.scaleY];
        return [virtualPoint[0], virtualPoint[1]];
    };
    var kind = function(event) {
        return event.pointerType == "touch" ? 1 : (event.pointerType == "pen" ? 2 : 0);
    };
    // UiUi design: while the scene's content asks for it (WindowScene::setPrefersDrawnPointer, off by
    // default) and the pointer is fine and hovers, UiUi draws the pointer (WindowScene::setDrawsPointer) and
    // the canvas hides the browser's cursor; a touch turns the drawn pointer off and a mouse or pen turns it
    // on again.
    var prefersDrawnPointer = false;
    var drawsPointer = false;
    var setDrawsPointer = function(draws) {
        if (draws == drawsPointer) {
            return;
        }
        drawsPointer = draws;
        canvas.style.cursor = draws ? "none" : "";
        _uiui_canvas_draws_pointer(host, draws ? 1 : 0);
    };
    var finePointer = function() {
        return !!window.matchMedia && (window.matchMedia("(hover: hover) and (pointer: fine)").matches ||
            window.matchMedia("(any-pointer: fine)").matches);
    };
    var followPointerType = function(event) {
        setDrawsPointer(prefersDrawnPointer && event.pointerType != "touch" && finePointer());
    };
    canvas.uiuiSetPrefersDrawnPointer = function(prefers) {
        prefersDrawnPointer = !!prefers;
        setDrawsPointer(prefersDrawnPointer && finePointer());
    };
    // While the canvas holds the pointer lock the browser reports movements, not positions. UiUi design for
    // the demo: a virtual pointer, clamped to the canvas, moves by them and stands for the pointer's location.
    var virtualPoint = [0, 0];
    var pointerLocked = function() {
        return document.pointerLockElement === canvas;
    };
    canvas.addEventListener("pointermove", function(event) {
        if (!pointerLocked()) {
            return;
        }
        var layout = layoutOf();
        var width = layout.cssW || canvas.clientWidth;
        var height = layout.cssH || canvas.clientHeight;
        virtualPoint = [Math.min(Math.max(virtualPoint[0] + (event.movementX || 0), 0), width),
            Math.min(Math.max(virtualPoint[1] + (event.movementY || 0), 0), height)];
    });
    canvas.addEventListener("pointermove", followPointerType);
    canvas.addEventListener("pointerdown", followPointerType);
    document.addEventListener("pointerlockchange", function() {
        _uiui_canvas_pointer_lock(host, pointerLocked() ? 1 : 0);
    });
    var send = function(event, phase) {
        var point = pointOf(event);
        var pressure = event.pointerType == "mouse" ? 0 : event.pressure;
        _uiui_canvas_pointer(host, phase, event.pointerId, kind(event), point[0], point[1], pressure,
            event.pointerType == "mouse" ? event.buttons : 0, modifiers(event), event.timeStamp);
    };
    // A mouse whose button is released hovers again where it is, as a pointer hovers once its touch ends: the
    // pointer interactions ask for their regions there, after the control that ended the touch updated
    // (a segmented control's new selection), without waiting for the mouse to move.
    var resumeHover = function(event) {
        if (event.pointerType != "mouse") {
            return;
        }
        var point = pointOf(event);
        _uiui_canvas_hover(host, point[0], point[1], 0, modifiers(event), event.timeStamp);
    };
    canvas.addEventListener("pointerdown", function(event) {
        event.preventDefault();
        if (event.pointerType != "touch" && document.activeElement !== canvas) {
            canvas.focus({preventScroll: true});
        }
        if (active.has(event.pointerId)) {
            send(event, 1);
            return;
        }
        active.add(event.pointerId);
        canvas.setPointerCapture(event.pointerId);
        send(event, 0);
    });
    canvas.addEventListener("pointermove", function(event) {
        if (active.has(event.pointerId)) {
            event.preventDefault();
            send(event, event.pointerType == "mouse" && event.buttons == 0 ? 2 : 1);
            if (event.pointerType == "mouse" && event.buttons == 0) {
                active.delete(event.pointerId);
                resumeHover(event);
            }
            return;
        }
        if (event.pointerType == "mouse") {
            var point = pointOf(event);
            _uiui_canvas_hover(host, point[0], point[1], 0, modifiers(event), event.timeStamp);
        }
    });
    canvas.addEventListener("pointerup", function(event) {
        if (!active.has(event.pointerId)) {
            return;
        }
        event.preventDefault();
        if (event.pointerType == "mouse" && event.buttons != 0) {
            send(event, 1);
            return;
        }
        active.delete(event.pointerId);
        send(event, 2);
        resumeHover(event);
    });
    canvas.addEventListener("pointercancel", function(event) {
        if (!active.has(event.pointerId)) {
            return;
        }
        active.delete(event.pointerId);
        send(event, 3);
    });
    canvas.addEventListener("pointerleave", function(event) {
        if (event.pointerType == "mouse" && !active.has(event.pointerId)) {
            var point = pointOf(event);
            _uiui_canvas_hover(host, point[0], point[1], 1, modifiers(event), event.timeStamp);
        }
    });
    canvas.addEventListener("contextmenu", function(event) {
        event.preventDefault();
    });
    // `?wheelLog` records the page's raw wheel events, for tuning the wheel interpretation
    // (Platform/Web/Internal/WheelEventInterpreter.h) against a real device: each event is printed to the
    // console as "uiui-wheel <timeStamp> <deltaX> <deltaY> <deltaMode> <wheelDeltaX> <wheelDeltaY> <ctrlKey>
    // <cancelable>" and kept in `uiuiWheelLog`, which copy(JSON.stringify(uiuiWheelLog)) takes from the
    // console.
    var wheelLog = typeof URLSearchParams == "function" && new URLSearchParams(location.search).has("wheelLog");
    canvas.addEventListener("wheel", function(event) {
        if (wheelLog) {
            var entry = [event.timeStamp, event.deltaX, event.deltaY, event.deltaMode, event.wheelDeltaX || 0,
                event.wheelDeltaY || 0, event.ctrlKey ? 1 : 0, event.cancelable ? 1 : 0];
            (window.uiuiWheelLog = window.uiuiWheelLog || []).push(entry);
            console.log("uiui-wheel " + entry.join(" "));
        }
        event.preventDefault();
        var point = pointOf(event);
        _uiui_canvas_wheel(host, point[0], point[1], event.deltaX, event.deltaY, event.deltaMode,
            event.wheelDeltaX || 0, event.wheelDeltaY || 0, modifiers(event), event.timeStamp);
    }, {passive: false});
    // Safari's trackpad pinch and rotation (GestureEvent), which would otherwise zoom the page.
    var gesture = function(phase) {
        return function(event) {
            event.preventDefault();
            var point = pointOf(event);
            _uiui_canvas_gesture(host, phase, point[0], point[1], event.scale, event.rotation, modifiers(event),
                event.timeStamp);
        };
    };
    canvas.addEventListener("gesturestart", gesture(0), {passive: false});
    canvas.addEventListener("gesturechange", gesture(1), {passive: false});
    canvas.addEventListener("gestureend", gesture(2), {passive: false});
    document.addEventListener("gesturestart", function(event) {
        event.preventDefault();
    }, {passive: false});
    var keys = {"Escape": 1, "Enter": 2, " ": 3, "Tab": 4, "ArrowLeft": 5, "ArrowRight": 6, "ArrowUp": 7,
        "ArrowDown": 8, "Backspace": 9, "Delete": 9};
    var key = function(event, pressed) {
        var target = event.target;
        if (target && (target.tagName == "INPUT" || target.tagName == "SELECT" || target.tagName == "TEXTAREA" ||
            target.isContentEditable)) {
            return;
        }
        var text = event.key.length <= 2 ? event.key : "";
        var handled = _uiui_canvas_key(host, keys[event.key] || 0, pressed ? 1 : 0, event.repeat ? 1 : 0,
            modifiers(event), text.length > 0 ? text.charCodeAt(0) : 0, text.length > 1 ? text.charCodeAt(1) : 0);
        if (handled) {
            event.preventDefault();
        }
    };
    window.addEventListener("keydown", function(event) {
        key(event, true);
    });
    window.addEventListener("keyup", function(event) {
        key(event, false);
    });
    window.addEventListener("blur", function() {
        active.clear();
        _uiui_canvas_blur(host);
    });
    // Changes the host reads without an event of its own wake its paused frame loop: the canvas's size (a
    // window resize, a layout change, the display's scale), and the appearance and safe area the page reports.
    var wake = function() {
        _uiui_canvas_wake(host);
    };
    window.addEventListener("resize", invalidateLayout);
    window.addEventListener("scroll", invalidateLayout, true);
    if (typeof ResizeObserver == "function") {
        new ResizeObserver(invalidateLayout).observe(canvas);
    }
    if (window.matchMedia) {
        var scheme = window.matchMedia("(prefers-color-scheme: dark)");
        if (scheme.addEventListener) {
            scheme.addEventListener("change", wake);
        }
    }
    document.addEventListener("visibilitychange", invalidateLayout);
});

EM_JS(int, uiui_canvas_frame_log_enabled, (), {
    return typeof URLSearchParams == "function" && globalThis.location &&
        new URLSearchParams(globalThis.location.search).has("frameLog") ? 1 : 0;
});

// The scene's pointer lock request (WindowScene::setPrefersPointerLocked): the canvas asks for the lock with
// unadjusted movement, and without it when the browser refuses that option; the browser grants it only
// during a user gesture. The result arrives as pointerlockchange (uiui_canvas_pointer_lock).
EM_JS(void, uiui_canvas_request_pointer_lock, (const char *selectorText, int lock), {
    var canvas = document.querySelector(UTF8ToString(selectorText));
    if (!canvas) {
        return;
    }
    if (!lock) {
        if (document.pointerLockElement === canvas) {
            document.exitPointerLock();
        }
        return;
    }
    var fallback = function() {
        try {
            var plain = canvas.requestPointerLock();
            if (plain && plain.catch) {
                plain.catch(function() {});
            }
        } catch (error) {
        }
    };
    try {
        var request = canvas.requestPointerLock({unadjustedMovement: true});
        if (request && request.catch) {
            request.catch(fallback);
        }
    } catch (error) {
        fallback();
    }
});

// The scene's drawn pointer request (WindowScene::setPrefersDrawnPointer); the canvas's input handlers
// decide whether UiUi draws the pointer.
EM_JS(void, uiui_canvas_request_drawn_pointer, (const char *selectorText, int prefers), {
    var canvas = document.querySelector(UTF8ToString(selectorText));
    if (canvas && canvas.uiuiSetPrefersDrawnPointer) {
        canvas.uiuiSetPrefersDrawnPointer(prefers != 0);
    }
});

// The canvas's CSS size, which transforms of its ancestors (a page scaling the canvas) do not
// change, unlike its bounding rectangle.
EM_JS(void, uiui_canvas_css_size, (const char *selectorText, double *out), {
    var canvas = document.querySelector(UTF8ToString(selectorText));
    var width = 0;
    var height = 0;
    if (canvas) {
        var style = getComputedStyle(canvas);
        width = parseFloat(style.width) || 0;
        height = parseFloat(style.height) || 0;
    }
    HEAPF64[out >> 3] = width;
    HEAPF64[(out >> 3) + 1] = height;
});

// The page's environment: the appearance (1 light, 2 dark), the safe area insets (top, left, bottom,
// right) and the display's corner radius, in points.
EM_JS(void, uiui_canvas_environment, (double *out), {
    var requested = globalThis.uiuiAppearance;
    var dark = requested == "dark";
    if (!dark && requested != "light" && globalThis.matchMedia) {
        if (!globalThis.uiuiDarkSchemeQuery) {
            globalThis.uiuiDarkSchemeQuery = globalThis.matchMedia("(prefers-color-scheme: dark)");
        }
        dark = globalThis.uiuiDarkSchemeQuery.matches;
    }
    var insets = globalThis.uiuiSafeAreaInsets || {};
    var number = function(value) {
        return typeof value == "number" && isFinite(value) && value > 0 ? value : 0;
    };
    var index = out >> 3;
    HEAPF64[index] = dark ? 2 : 1;
    HEAPF64[index + 1] = number(insets.top);
    HEAPF64[index + 2] = number(insets.left);
    HEAPF64[index + 3] = number(insets.bottom);
    HEAPF64[index + 4] = number(insets.right);
    HEAPF64[index + 5] = number(globalThis.uiuiDisplayCornerRadius);
});

EM_JS(void, uiui_canvas_status_bar_style, (int style), {
    if (typeof globalThis.uiuiStatusBarStyle == "function") {
        globalThis.uiuiStatusBarStyle(style == 1 ? "light" : (style == 2 ? "dark" : "default"));
    }
});

EM_JS(void, uiui_canvas_status, (const char *text, int failure), {
    if (typeof globalThis.uiuiHostStatus == "function") {
        globalThis.uiuiHostStatus(UTF8ToString(text), failure != 0);
    }
});

EM_JS(void, uiui_canvas_warn, (const char *text), {
    console.warn(UTF8ToString(text));
});

EM_JS(void, uiui_canvas_error, (const char *text), {
    console.error(UTF8ToString(text));
});
// clang-format on

namespace uiui {
namespace {
double now() {
    return emscripten_get_now() / 1000;
}

// The time of a page's input event in seconds: its Event.timeStamp, on the clock `now` reads, or the time it
// is handled when the browser reports none, one from the future or one more than a second old.
double inputTime(double milliseconds) {
    const double handled = now();
    const double time = milliseconds / 1000;
    return std::isfinite(time) && time > 0 && time <= handled && time > handled - 1 ? time : handled;
}

// Every host started, which lives as long as the page, and its state by index for the page's
// listeners.
std::vector<std::shared_ptr<CanvasHost>> &hosts() {
    static std::vector<std::shared_ptr<CanvasHost>> value;
    return value;
}

std::vector<CanvasHost::State *> &hostStates() {
    static std::vector<CanvasHost::State *> value;
    return value;
}

void appendUTF8(std::string &out, char32_t code) {
    if (code < 0x80) {
        out.push_back(static_cast<char>(code));
    } else if (code < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (code >> 6)));
        out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
    } else if (code < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (code >> 12)));
        out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (code >> 18)));
        out.push_back(static_cast<char>(0x80 | ((code >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
    }
}

// The characters of a key: one or two UTF-16 code units.
std::string keyCharacters(int first, int second) {
    std::string result;
    if (first == 0) {
        return result;
    }
    if (first >= 0xD800 && first <= 0xDBFF && second >= 0xDC00 && second <= 0xDFFF) {
        appendUTF8(result, 0x10000 + ((char32_t(first) - 0xD800) << 10) + (char32_t(second) - 0xDC00));
        return result;
    }
    appendUTF8(result, char32_t(first));
    if (second != 0) {
        appendUTF8(result, char32_t(second));
    }
    return result;
}

// Pass-through system overlay window hosting the scene's HomeGrabberView above application windows,
// matching SpringBoard's home-affordance overlay window on iPadOS.
class HomeIndicatorWindow final : public Window {
    public:
    HomeIndicatorWindow() {
        setWindowLevel(AlertLevel + 100.0);
        setClipsToBounds(false);
    }

    std::shared_ptr<View> hitTest(ipr::Point point) override {
        const auto hit = Window::hitTest(point);
        return hit.get() == this ? nullptr : hit;
    }
};
} // namespace

struct CanvasHost::State {
    int index = -1;
    std::string selector;
    std::shared_ptr<WindowScene> windowScene;
    std::shared_ptr<Window> contentWindow;
    std::shared_ptr<Window> homeIndicatorWindow;
    std::shared_ptr<HomeGrabberView> homeGrabberView;
    std::shared_ptr<View> root;
#if defined(UIUI_WEB_WEBGL)
    std::shared_ptr<ipr::webgl::Device> device;
    std::shared_ptr<ipr::webgl::SurfaceOutput> output;
    std::unique_ptr<ipr::webgl::LayerRenderer> renderer;
    std::function<void(ipr::webgl::Device &)> deviceHandler;
    std::function<void(ipr::webgl::Device &, std::function<void(bool)>)> devicePreparationHandler;
#else
    std::shared_ptr<ipr::webgpu::DeviceRequest> request;
    std::shared_ptr<ipr::webgpu::Device> device;
    std::shared_ptr<ipr::webgpu::SurfaceOutput> output;
    std::unique_ptr<ipr::webgpu::LayerRenderer> renderer;
    std::function<void(WGPUDevice)> deviceHandler;
    std::function<void(WGPUDevice, std::function<void(bool)>)> devicePreparationHandler;
#endif
    double cssWidth = 0;
    double cssHeight = 0;
    double pixelRatio = 0;
    UserInterfaceStyle appearance = UserInterfaceStyle::Unspecified;
    EdgeInsets safeAreaInsets;
    double displayCornerRadius = -1;
    uint64_t ticks = 0;
    detail::FrameTargetClock frameClock;
    size_t reportedUnsupported = 0;
    size_t pendingPreparations = 0;
    bool outputConfigured = false;
    bool rendererScaleConfigured = false;
    bool startupPumpScheduled = false;
    bool pendingReadyReport = false;
    bool reportedReady = false;
    bool failed = false;
    bool reportedLoss = false;
    bool sizeDirty = true;
    bool frameLog = false;

    // The contacts down, by the page's pointer identifier.
    struct Contact {
        int pointer = 0;
        TouchContact contact;
    };

    std::vector<Contact> contacts;
    uint64_t nextIdentifier = 0;
    EventButtonMask buttons = EventButtonMask::None;
    KeyModifierFlags modifiers = KeyModifierFlags::None;
    double lastInputTime = 0;

    // The page's wheel and gesture events as scroll and transform input (detail::WheelEventInterpreter).
    detail::WheelEventInterpreter wheelInterpreter;
    // The requestAnimationFrame loop, which pauses while nothing is pending (detail::AnimationFrameLoop).
    detail::AnimationFrameLoop frameLoop;

    void report(const std::string &text, bool failure = false) const {
        uiui_canvas_status(text.c_str(), failure ? 1 : 0);
    }

    void fail(const std::string &text) {
        failed = true;
        report(text, true);
        std::fprintf(stderr, "UiUi: %s\n", text.c_str());
    }

    bool isReady() const {
        return device && renderer && pendingPreparations == 0 && !failed;
    }

    void finishPreparation(bool succeeded) {
        if (failed || pendingPreparations == 0) {
            return;
        }
        if (!succeeded) {
            pendingPreparations = 0;
#if defined(UIUI_WEB_WEBGL)
            fail("The WebGL 2 renderer could not create its programs.");
#else
            fail("The WebGPU renderer could not create its pipelines.");
#endif
            return;
        }
        --pendingPreparations;
        if (pendingPreparations > 0) {
            return;
        }
        renderer->setOutput(output);
        if (homeIndicatorWindow && homeGrabberView) {
            homeIndicatorWindow->eventDispatcher()->update(now());
            homeGrabberView->resetAutoHide();
        }
        if (!reportedReady) {
            pendingReadyReport = true;
        }
        wake();
    }

#if defined(UIUI_WEB_WEBGL)
    void deviceDidArrive(std::unique_ptr<ipr::webgl::Device> value) {
        if (!value) {
            fail("WebGL 2 is not available in this browser.");
            return;
        }
        device = std::shared_ptr<ipr::webgl::Device>(std::move(value));
        output = std::make_shared<ipr::webgl::SurfaceOutput>(*device);
        renderer = std::make_unique<ipr::webgl::LayerRenderer>(device);
        frameLog = uiui_canvas_frame_log_enabled() != 0;
        renderer->setRecordsFrameMetrics(frameLog);
        // A redraw request wakes the paused frame loop.
        renderer->setRedrawHandler([this] { wake(); });
        renderer->setLayer(windowScene->layer());
        updateSize();
        if (deviceHandler) {
            deviceHandler(*device);
        }
        ++pendingPreparations;
        if (devicePreparationHandler) {
            ++pendingPreparations;
        }
        renderer->prepareAsync(output->format(), [this](bool succeeded) { finishPreparation(succeeded); });
        if (devicePreparationHandler) {
            devicePreparationHandler(*device, [this](bool succeeded) { finishPreparation(succeeded); });
        }
    }
#else
    void deviceDidArrive(std::unique_ptr<ipr::webgpu::Device> value) {
        if (!value) {
            fail("WebGPU is not available in this browser.");
            return;
        }
        device = std::move(value);
        WGPUEmscriptenSurfaceSourceCanvasHTMLSelector canvas =
            WGPU_EMSCRIPTEN_SURFACE_SOURCE_CANVAS_HTML_SELECTOR_INIT;
        canvas.selector = ipr::webgpu::stringView(selector.c_str());
        WGPUSurfaceDescriptor descriptor = WGPU_SURFACE_DESCRIPTOR_INIT;
        descriptor.nextInChain = &canvas.chain;
        WGPUSurface surface = wgpuInstanceCreateSurface(device->instance(), &descriptor);
        if (!surface) {
            fail("The canvas " + selector + " cannot present WebGPU frames.");
            return;
        }
        output = std::make_shared<ipr::webgpu::SurfaceOutput>(*device, surface);
        wgpuSurfaceRelease(surface);
        renderer = std::make_unique<ipr::webgpu::LayerRenderer>(device);
        frameLog = uiui_canvas_frame_log_enabled() != 0;
        renderer->setRecordsFrameMetrics(frameLog);
        // A redraw request wakes the paused frame loop.
        renderer->setRedrawHandler([this] { wake(); });
        renderer->setLayer(windowScene->layer());
        // Configures the output when the canvas already has a size; the tick configures it later
        // otherwise. `prepareAsync` needs only the output's format.
        updateSize();
        if (deviceHandler) {
            deviceHandler(device->device());
        }
        ++pendingPreparations;
        if (devicePreparationHandler) {
            ++pendingPreparations;
        }
        renderer->prepareAsync(output->format(), [this](bool succeeded) { finishPreparation(succeeded); });
        if (devicePreparationHandler) {
            devicePreparationHandler(device->device(), [this](bool succeeded) {
                finishPreparation(succeeded);
            });
        }
    }
#endif

    // The trait collection of the page: its appearance, the display's scale and the canvas's size.
    // The canvas is an iPad app's window: from 700 points wide it has the pad idiom and a regular
    // width; narrower, it has the phone idiom and a compact width, because UiUi's components choose
    // their compact layouts (the tab bar's, for one) from the idiom. Its height is always regular,
    // as an iPad window's is.
    void updateTraits() {
        TraitCollection traits;
        traits.userInterfaceStyle = appearance;
        traits.userInterfaceLevel = UserInterfaceLevel::Base;
        traits.accessibilityContrast = AccessibilityContrast::Normal;
        traits.displayScale = pixelRatio > 0 ? pixelRatio : 1;
        const bool regularWidth = cssWidth >= 700;
        traits.horizontalSizeClass =
            regularWidth ? UserInterfaceSizeClass::Regular : UserInterfaceSizeClass::Compact;
        traits.verticalSizeClass = UserInterfaceSizeClass::Regular;
        traits.userInterfaceIdiom = regularWidth ? UserInterfaceIdiom::Pad : UserInterfaceIdiom::Phone;
        traits.preferredContentSizeCategory = ContentSizeCategory::Large;
        traits.legibilityWeight = LegibilityWeight::Regular;
        traits.layoutDirection = TraitEnvironmentLayoutDirection::LeftToRight;
        try {
            Application::setBaseFallbackTraitCollection(traits);
            windowScene->setTraitCollection(traits);
        } catch (const std::exception &error) {
            std::fprintf(stderr, "UiUi trait update failed: %s\n", error.what());
        }
    }

    // Reads the page's appearance, safe area and display corners, and applies what changed.
    void updateEnvironment() {
        double values[6] = {};
        uiui_canvas_environment(values);
        const auto style = values[0] == 2 ? UserInterfaceStyle::Dark : UserInterfaceStyle::Light;
        if (style != appearance) {
            appearance = style;
            updateTraits();
        }
        const EdgeInsets insets{values[1], values[2], values[3], values[4]};
        if (insets != safeAreaInsets) {
            safeAreaInsets = insets;
            dispatch([&] {
                windowScene->setSafeAreaInsets(insets);
                if (homeIndicatorWindow) {
                    homeIndicatorWindow->setHidden(insets.bottom <= 0);
                }
            });
        }
        if (values[5] != displayCornerRadius) {
            displayCornerRadius = values[5];
            dispatch([&] {
                windowScene->setDisplayCorners(displayCornerRadius, {0, 0, cssWidth, cssHeight});
            });
        }
    }

    void reportStatusBarStyle() {
        uiui_canvas_status_bar_style(static_cast<int>(windowScene->preferredStatusBarStyle()));
    }

    // Matches the canvas's backing store to its CSS size times the pixel ratio, and the scene's
    // bounds to its CSS size; false while the canvas has no size.
    bool updateSize() {
        const double ratio = emscripten_get_device_pixel_ratio();
        if (!sizeDirty && cssWidth > 0 && cssHeight > 0 && ratio == pixelRatio &&
            (!output || outputConfigured) && (!renderer || rendererScaleConfigured)) {
            return true;
        }
        double size[2] = {};
        uiui_canvas_css_size(selector.c_str(), size);
        const double width = size[0];
        const double height = size[1];
        if (!(width > 0) || !(height > 0)) {
            return false;
        }
        const bool geometryChanged = width != cssWidth || height != cssHeight || ratio != pixelRatio;
        const int pixelWidth = static_cast<int>(std::lround(width * ratio));
        const int pixelHeight = static_cast<int>(std::lround(height * ratio));
        if (geometryChanged) {
            cssWidth = width;
            cssHeight = height;
            pixelRatio = ratio;
            outputConfigured = false;
            rendererScaleConfigured = false;
            emscripten_set_canvas_element_size(selector.c_str(), pixelWidth, pixelHeight);
        }
        if (output && !outputConfigured) {
            // The scene fills the full-screen canvas opaquely and LayerRenderer renders into a
            // retained frame target before copying into the swapchain, so the swapchain needs
            // neither alpha compositing nor sampling/readback usages.
#if defined(UIUI_WEB_WEBGL)
            if (!output->configure(static_cast<uint32_t>(pixelWidth), static_cast<uint32_t>(pixelHeight))) {
                return false;
            }
#else
            if (!output->configure(
                    static_cast<uint32_t>(pixelWidth),
                    static_cast<uint32_t>(pixelHeight),
                    ipr::webgpu::SurfaceOutputOptions{.opaque = true, .sampleable = false}
                )) {
                return false;
            }
#endif
            outputConfigured = true;
        }
        if (geometryChanged) {
            const ipr::Rect bounds{0, 0, width, height};
            try {
                if (root) {
                    root->setFrame(bounds);
                }
                contentWindow->setFrame(bounds);
                if (homeIndicatorWindow) {
                    homeIndicatorWindow->setFrame(bounds);
                }
                if (homeGrabberView) {
                    homeGrabberView->setFrame(bounds);
                }
                windowScene->setBounds(bounds);
            } catch (const std::exception &error) {
                std::fprintf(stderr, "UiUi resize failed: %s\n", error.what());
            }
            updateTraits();
            dispatch([&] { windowScene->setDisplayCorners(std::max(0.0, displayCornerRadius), bounds); });
        }
        if (renderer && !rendererScaleConfigured) {
            renderer->setRenderScale(ratio);
            renderer->setNeedsRedraw();
            rendererScaleConfigured = true;
        }
        sizeDirty = false;
        return true;
    }

    void reportUnsupportedFeatures() {
        const auto &features = renderer->unsupportedFeatures();
        if (features.size() == reportedUnsupported) {
            return;
        }
        reportedUnsupported = features.size();
        std::string list;
        for (const std::string &feature : features) {
            list += (list.empty() ? "" : ", ") + feature;
        }
#if defined(UIUI_WEB_WEBGL)
        uiui_canvas_warn(("IPR: not supported on WebGL 2: " + list).c_str());
#else
        uiui_canvas_warn(("IPR: not supported on WebGPU: " + list).c_str());
#endif
    }

    void dispatchFrames(const std::vector<detail::WheelEventInterpreter::Frame> &frames) {
        for (const auto &frame : frames) {
            dispatch([&] {
                if (const auto *scroll = std::get_if<ScrollFrame>(&frame)) {
                    windowScene->dispatchScroll(*scroll);
                } else {
                    windowScene->dispatchTransform(std::get<TransformFrame>(frame));
                }
            });
        }
    }

    template <typename Body> void dispatch(Body &&body) {
        try {
            body();
        } catch (const std::exception &error) {
            std::fprintf(stderr, "UiUi event dispatch failed: %s\n", error.what());
        }
    }

    // Pumps WebGPU adapter, device and asynchronous pipeline callbacks on a short timer during
    // startup so resolved promises advance without waiting on animation-frame boundaries.
    void scheduleStartupPump() {
        if (failed || startupPumpScheduled || (device && pendingPreparations == 0)) {
            return;
        }
        startupPumpScheduled = true;
        emscripten_async_call(&State::pumpStartup, this, 1);
    }

    static void pumpStartup(void *data) {
        static_cast<State *>(data)->runStartupPump();
    }

    void runStartupPump() {
        startupPumpScheduled = false;
        if (failed) {
            return;
        }
        if (!device) {
#if !defined(UIUI_WEB_WEBGL)
            if (request) {
                request->processEvents();
            }
#endif
        } else if (pendingPreparations > 0) {
            device->processEvents();
        }
        if (!failed && (!device || pendingPreparations > 0)) {
            scheduleStartupPump();
        }
    }

    // Requests the frame loop when it is paused; every source of change calls this (AnimationFrameLoop).
    void wake() {
        if (!failed && frameLoop.wake()) {
            emscripten_request_animation_frame_loop(&State::animationFrame, this);
        }
    }

    static bool animationFrame(double milliseconds, void *data) {
        return static_cast<State *>(data)->tick(milliseconds);
    }

    bool tick(double milliseconds) {
        if (failed) {
            frameLoop.stop();
            return false;
        }
        if (!device) {
#if defined(UIUI_WEB_WEBGL)
            frameLoop.stop();
            return false;
#else
            // The device arrives in a callback inside `processEvents`.
            request->processEvents();
            if (failed) {
                frameLoop.stop();
            }
            return !failed;
#endif
        }
        device->processEvents();
        if (failed) {
            frameLoop.stop();
            return false;
        }
        if (device->isLost()) {
            if (!reportedLoss) {
                reportedLoss = true;
#if defined(UIUI_WEB_WEBGL)
                report("The WebGL 2 context was lost; reload the page.", true);
#else
                report("The WebGPU device was lost; reload the page.", true);
#endif
            }
            frameLoop.stop();
            return false;
        }
        if (pendingPreparations > 0) {
            return frameLoop.continueAfterTick(true);
        }
        if (frameLoop.takeResumed()) {
            // The first tick after a pause: its interval spans the pause; the environment is read at once.
            frameClock.markPaused();
            ticks = 0;
            sizeDirty = true;
        }
        if (!renderer || !updateSize()) {
            return frameLoop.continueAfterTick(true);
        }
        if (ticks++ % 15 == 0) {
            updateEnvironment();
        }
        const double time = milliseconds / 1000;
        const UpdateInfo updateInfo{time, frameClock.targetTimestamp(time)};
        dispatchFrames(wheelInterpreter.tick(now()));
        try {
            const double t0 = frameLog ? emscripten_get_now() : 0;
            windowScene->update(updateInfo);
            const double t1 = frameLog ? emscripten_get_now() : 0;
            for (const auto &window : windowScene->windows()) {
                if (window->windowScene() == windowScene) {
                    window->layoutIfNeeded();
                }
            }
            const double t2 = frameLog ? emscripten_get_now() : 0;
            if (renderer->needsRedraw()) {
                renderer->renderIfNeeded();
                if (frameLog) {
                    const double t3 = emscripten_get_now();
                    const auto &m = renderer->frameMetrics();
                    std::printf(
                        "IPR_WEB_FRAME seq=%llu upd=%.2f lay=%.2f ren=%.2f "
                        "[ana=%.2f res=%.2f atl=%.2f cmp=%.2f fin=%.2f enc=%.2f] "
                        "layers=%llu/%llu cull=%llu fullDmg=%d dmgR=%llu dmgPx=%llu drawnPx=%llu "
                        "rcHit=%llu rcMiss=(a=%llu p=%llu r=%llu rt=%llu g=%llu inel=%llu) "
                        "pool=(hit=%llu alloc=%llu ev=%llu resMB=%.1f) cm=%llu bc=%llu/%llu off=%llu "
                        "seg=%llu rp=%llu\n",
                        (unsigned long long)m.sequence,
                        t1 - t0,
                        t2 - t1,
                        t3 - t2,
                        m.analysisMS,
                        m.resourcesMS,
                        m.atlasMS,
                        m.composeMS,
                        m.finalEncodeMS,
                        m.encodeMS,
                        (unsigned long long)m.recomputedLayers,
                        (unsigned long long)m.analyzedLayers,
                        (unsigned long long)m.culledLayers,
                        m.fullDamage ? 1 : 0,
                        (unsigned long long)m.damageRects,
                        (unsigned long long)m.damageBoundsPixels,
                        (unsigned long long)m.damageDrawnPixels,
                        (unsigned long long)m.rasterCacheHits,
                        (unsigned long long)m.rasterCacheMissAbsent,
                        (unsigned long long)m.rasterCacheMissPending,
                        (unsigned long long)m.rasterCacheMissRevision,
                        (unsigned long long)m.rasterCacheMissRouting,
                        (unsigned long long)m.rasterCacheMissGeometry,
                        (unsigned long long)m.rasterCacheIneligible,
                        (unsigned long long)m.poolHits,
                        (unsigned long long)m.poolAllocations,
                        (unsigned long long)m.poolEvictions,
                        m.poolResidentBytes / (1024.0 * 1024.0),
                        (unsigned long long)m.cornerMasks,
                        (unsigned long long)m.partialBackdropCaptures,
                        (unsigned long long)m.backdropCaptures,
                        (unsigned long long)m.offscreenGroups,
                        (unsigned long long)m.frameTargetSegments,
                        (unsigned long long)m.renderEncoders
                    );
                }
            }
        } catch (const std::exception &error) {
            std::fprintf(stderr, "UiUi frame failed: %s\n", error.what());
        }
        if (pendingReadyReport && renderer->submittedFrameCount() > 0) {
            pendingReadyReport = false;
            reportedReady = true;
#if defined(UIUI_WEB_WEBGL)
            report("WebGL 2 — " + device->adapterDescription());
#else
            report("WebGPU — " + device->adapterDescription());
#endif
        }
        reportUnsupportedFeatures();
        // The canvas presents when this callback returns. The loop pauses once neither a redraw nor an update
        // is pending, nor an asynchronous GPU luma readback, nor a wheel sequence that waits for the pause
        // that ends it.
        return frameLoop.continueAfterTick(
            renderer->needsRedraw() || renderer->hasPendingWork() ||
#if defined(UIUI_WEB_WEBGL)
            device->hasPendingWork() ||
#endif
            windowScene->hasPendingUpdates() || wheelInterpreter.isActive()
        );
    }

    Contact *contact(int pointer) {
        for (auto &entry : contacts) {
            if (entry.pointer == pointer) {
                return &entry;
            }
        }
        return nullptr;
    }

    // One digitizer frame: the changed contact in its phase and every other contact down as Moved
    // at its last location.
    void pointer(
        PointerPhase phase,
        int pointer,
        PointerKind kind,
        ipr::Point location,
        double pressure,
        int buttonBits,
        int modifierBits,
        double time
    ) {
        if (phase == PointerPhase::Began) {
            std::erase_if(contacts, [&](const Contact &entry) { return entry.pointer == pointer; });
            Contact entry;
            entry.pointer = pointer;
            entry.contact.identifier = ++nextIdentifier;
            // UiUi design: while UiUi does not draw the pointer, a primary-button press of the mouse is a
            // touch, so click-and-drag scrolls and drags as a finger does; other buttons stay pointer
            // presses (a secondary click).
            const bool simulatesTouch = kind == PointerKind::Mouse && !windowScene->drawsPointer() &&
                                        static_cast<EventButtonMask>(buttonBits) == EventButtonMask::Primary;
            entry.contact.kind = simulatesTouch ? PointerKind::Touch : kind;
            if (entry.contact.kind == PointerKind::Mouse) {
                entry.contact.pathIndex = 0;
            }
            contacts.push_back(entry);
        }
        Contact *changed = contact(pointer);
        if (!changed) {
            return;
        }
        // A mouse press simulating a touch carries no buttons.
        kind = changed->contact.kind;
        changed->contact.phase = phase;
        changed->contact.location = location;
        changed->contact.pressure = pressure;
        if (kind == PointerKind::Mouse && (phase == PointerPhase::Began || phase == PointerPhase::Moved)) {
            buttons = static_cast<EventButtonMask>(buttonBits);
        }
        modifiers = static_cast<KeyModifierFlags>(modifierBits);
        TouchesFrame frame;
        frame.timestamp = time;
        frame.buttonMask = kind == PointerKind::Mouse ? buttons : EventButtonMask::None;
        frame.modifierFlags = modifiers;
        for (auto &entry : contacts) {
            if (&entry != changed) {
                entry.contact.phase = PointerPhase::Moved;
            }
            frame.contacts.push_back(entry.contact);
        }
        if (phase == PointerPhase::Ended || phase == PointerPhase::Cancelled) {
            std::erase_if(contacts, [&](const Contact &entry) { return entry.pointer == pointer; });
            if (kind == PointerKind::Mouse) {
                buttons = EventButtonMask::None;
            }
        }
        dispatch([&] {
            if (homeIndicatorWindow && !homeIndicatorWindow->isHidden() && homeGrabberView) {
                homeGrabberView->observeSceneTouches(frame);
            }
            windowScene->sendEvent(frame);
        });
    }

    bool isScrollOverscrolled(ipr::Point pageDelta) const {
        const ipr::Point delta{-pageDelta.x, -pageDelta.y};
        for (const auto &window : windowScene->windows()) {
            if (window->windowScene() != windowScene || window->isHidden()) {
                continue;
            }
            for (const auto &recognizer :
                 window->eventDispatcher()->scrollEvent()->keptGestureRecognizers()) {
                const auto scrollView = std::dynamic_pointer_cast<ScrollView>(recognizer->view());
                if (!scrollView || !scrollView->isTracking()) {
                    continue;
                }
                const auto offset = scrollView->contentOffset();
                const auto minimum = scrollView->minimumContentOffset();
                const auto maximum = scrollView->maximumContentOffset();
                if ((delta.x > 0 && offset.x < minimum.x - 0.5) ||
                    (delta.x < 0 && offset.x > maximum.x + 0.5) ||
                    (delta.y > 0 && offset.y < minimum.y - 0.5) ||
                    (delta.y < 0 && offset.y > maximum.y + 0.5)) {
                    return true;
                }
            }
        }
        return false;
    }

    void wheel(
        ipr::Point location, ipr::Point delta, int mode, ipr::Point wheelDelta, int modifierBits, double time
    ) {
        detail::WheelEventInterpreter::Wheel wheel;
        wheel.location = location;
        wheel.delta = delta;
        wheel.mode = static_cast<detail::WheelEventInterpreter::DeltaMode>(std::clamp(mode, 0, 2));
        wheel.wheelDelta = wheelDelta;
        wheel.controlKey = (modifierBits & ControlModifier) != 0;
        wheel.modifiers = static_cast<uint32_t>(modifierBits);
        wheel.timestamp = time;
        wheel.pageHeight = cssHeight;
        wheel.overscrolled = isScrollOverscrolled(delta);
        dispatchFrames(wheelInterpreter.wheel(wheel));
    }

    void
    gesture(int phase, ipr::Point location, double scale, double rotation, int modifierBits, double time) {
        detail::WheelEventInterpreter::Gesture gesture;
        gesture.phase = static_cast<detail::WheelEventInterpreter::GesturePhase>(std::clamp(phase, 0, 2));
        gesture.location = location;
        gesture.scale = scale;
        gesture.rotation = rotation;
        gesture.modifiers = static_cast<uint32_t>(modifierBits);
        gesture.timestamp = time;
        dispatchFrames(wheelInterpreter.gesture(gesture));
    }

    // An input event's time (inputTime), never earlier than the previous input's.
    double eventTime(double milliseconds) {
        lastInputTime = std::max(lastInputTime, inputTime(milliseconds));
        return lastInputTime;
    }

    void cancelInput() {
        contacts.clear();
        wheelInterpreter.cancel();
        buttons = EventButtonMask::None;
        dispatch([&] { windowScene->cancelAllPointers(); });
    }
};

CanvasHost::CanvasHost() : state_(std::make_unique<State>()) {}

CanvasHost::~CanvasHost() = default;

std::shared_ptr<CanvasHost> CanvasHost::start(
    std::string canvasSelector, std::function<std::shared_ptr<ViewController>()> makeRootViewController
) {
    auto host = std::shared_ptr<CanvasHost>(new CanvasHost());
    State &state = *host->state_;
    state.selector = std::move(canvasSelector);
    state.windowScene = std::make_shared<WindowScene>();
    // What no window covers shows black, as on the Apple hosts.
    state.windowScene->layer()->setBackgroundColor({0, 0, 0, 1});
    state.windowScene->setMediaTimeSource([] { return now(); });
    state.contentWindow = std::make_shared<Window>();
    state.windowScene->addWindow(state.contentWindow);
    state.homeIndicatorWindow = std::make_shared<HomeIndicatorWindow>();
    state.homeGrabberView = std::make_shared<HomeGrabberView>();
    state.windowScene->addWindow(state.homeIndicatorWindow);
    state.homeIndicatorWindow->addSubview(state.homeGrabberView);

    State *raw = &state;
#if defined(UIUI_WEB_WEBGL)
    ipr::setDiagnosticSink([](const ipr::Diagnostic &diagnostic) {
        if (diagnostic.level == ipr::DiagnosticLevel::Trace) {
            return;
        }
        const std::string line = std::string("IPR [") +
                                 (diagnostic.category ? diagnostic.category : "WebGL") +
                                 "]: " + std::string(diagnostic.message);
        uiui_canvas_error(line.c_str());
    });
#else
    // Start the browser's asynchronous adapter request before building the view hierarchy so GPU
    // discovery overlaps CPU setup.
    state.request = ipr::webgpu::DeviceRequest::start([raw](std::unique_ptr<ipr::webgpu::Device> device) {
        raw->deviceDidArrive(std::move(device));
    });
#endif

    State *statusOwner = &state;
    state.windowScene->setStatusBarAppearanceHandler([statusOwner] { statusOwner->reportStatusBarStyle(); });
    State *lockOwner = &state;
    state.windowScene->setPointerLockRequestHandler([lockOwner](bool prefers) {
        uiui_canvas_request_pointer_lock(lockOwner->selector.c_str(), prefers ? 1 : 0);
    });
    State *pointerOwner = &state;
    state.windowScene->setDrawnPointerRequestHandler([pointerOwner](bool prefers) {
        uiui_canvas_request_drawn_pointer(pointerOwner->selector.c_str(), prefers ? 1 : 0);
    });
    State *grabberOwner = &state;
    state.windowScene->setHomeIndicatorAutoHiddenHandler([grabberOwner] {
        if (grabberOwner->homeGrabberView) {
            grabberOwner->homeGrabberView->updateAutoHideState();
        }
        grabberOwner->wake();
    });
    state.index = static_cast<int>(hosts().size());
    hosts().push_back(host);
    hostStates().push_back(&state);
    uiui_canvas_install_input(state.selector.c_str(), state.index);

    // Apply the page's initial appearance, safe area and canvas size before building and attaching
    // the root view controller, so controllers and views configure once at their actual idiom,
    // size class, appearance and display scale.
    state.updateEnvironment();
    state.updateSize();
    state.homeIndicatorWindow->setHidden(state.safeAreaInsets.bottom <= 0);

    if (makeRootViewController) {
        if (const auto rootViewController = makeRootViewController()) {
            state.contentWindow->setRootViewController(rootViewController);
            state.root = rootViewController->view();
        }
    }
    state.reportStatusBarStyle();
    state.contentWindow->makeKeyAndVisible();
#if defined(UIUI_WEB_WEBGL)
    state.deviceDidArrive(
        ipr::webgl::Device::create(
            state.selector.c_str(), ipr::webgl::ContextOptions{.alpha = false, .highPerformance = true}
        )
    );
    if (state.failed) {
        return host;
    }
#else
    if (!state.request) {
        state.fail("WebGPU is not available in this browser.");
        return host;
    }
#endif
    raw->scheduleStartupPump();
    raw->wake();
    return host;
}

std::shared_ptr<CanvasHost>
CanvasHost::start(std::string canvasSelector, std::shared_ptr<ViewController> rootViewController) {
    return start(std::move(canvasSelector), [controller = std::move(rootViewController)]() mutable {
        return std::move(controller);
    });
}

std::shared_ptr<CanvasHost> CanvasHost::start(std::string canvasSelector, std::shared_ptr<View> rootView) {
    auto controller = std::make_shared<ViewController>();
    controller->setView(std::move(rootView));
    return start(std::move(canvasSelector), std::move(controller));
}

const std::shared_ptr<WindowScene> &CanvasHost::windowScene() const {
    return state_->windowScene;
}

const std::shared_ptr<Window> &CanvasHost::contentWindow() const {
    return state_->contentWindow;
}

const std::shared_ptr<HomeGrabberView> &CanvasHost::homeGrabberView() const {
    return state_->homeGrabberView;
}

#if defined(UIUI_WEB_WEBGL)
ipr::webgl::Device *CanvasHost::device() const {
    return state_->device.get();
}

void CanvasHost::setDeviceHandler(std::function<void(ipr::webgl::Device &device)> handler) {
    state_->deviceHandler = std::move(handler);
    if (state_->deviceHandler && state_->device && state_->renderer) {
        state_->deviceHandler(*state_->device);
        state_->renderer->setNeedsRedraw();
    }
}

void CanvasHost::setDevicePreparationHandler(
    std::function<void(ipr::webgl::Device &device, std::function<void(bool)> completion)> handler
) {
    state_->devicePreparationHandler = std::move(handler);
    if (state_->devicePreparationHandler && state_->device && state_->renderer && !state_->failed) {
        State *raw = state_.get();
        ++raw->pendingPreparations;
        raw->devicePreparationHandler(*raw->device, [raw](bool succeeded) {
            raw->finishPreparation(succeeded);
        });
        raw->scheduleStartupPump();
    }
}
#else
WGPUDevice CanvasHost::device() const {
    return state_->device ? state_->device->device() : nullptr;
}

void CanvasHost::setDeviceHandler(std::function<void(WGPUDevice device)> handler) {
    state_->deviceHandler = std::move(handler);
    if (state_->deviceHandler && state_->device && state_->renderer) {
        state_->deviceHandler(state_->device->device());
        state_->renderer->setNeedsRedraw();
    }
}

void CanvasHost::setDevicePreparationHandler(
    std::function<void(WGPUDevice device, std::function<void(bool)> completion)> handler
) {
    state_->devicePreparationHandler = std::move(handler);
    if (state_->devicePreparationHandler && state_->device && state_->renderer && !state_->failed) {
        State *raw = state_.get();
        ++raw->pendingPreparations;
        raw->devicePreparationHandler(raw->device->device(), [raw](bool succeeded) {
            raw->finishPreparation(succeeded);
        });
        raw->scheduleStartupPump();
    }
}
#endif
} // namespace uiui

namespace {
// The state of the host a page event is for. Every page event is a source of change: it wakes the host's
// paused frame loop.
uiui::CanvasHost::State *hostState(int host) {
    const auto &states = uiui::hostStates();
    auto *state =
        host >= 0 && static_cast<size_t>(host) < states.size() ? states[static_cast<size_t>(host)] : nullptr;
    if (state) {
        state->wake();
    }
    return state;
}

uiui::CanvasHost::State *readyHostState(int host) {
    auto *state = hostState(host);
    return state && state->isReady() ? state : nullptr;
}
} // namespace

extern "C" {
void uiui_canvas_pointer(
    int host,
    int phase,
    int pointer,
    int kind,
    double x,
    double y,
    double pressure,
    int buttons,
    int modifiers,
    double time
) {
    auto *state = readyHostState(host);
    if (!state || phase < 0 || phase > 3) {
        return;
    }
    const auto pointerKind = kind == 1 ? uiui::PointerKind::Touch
                                       : (kind == 2 ? uiui::PointerKind::Pen : uiui::PointerKind::Mouse);
    state->pointer(
        static_cast<uiui::PointerPhase>(phase),
        pointer,
        pointerKind,
        {x, y},
        pressure,
        buttons,
        modifiers,
        state->eventTime(time)
    );
}

void uiui_canvas_hover(int host, double x, double y, int exited, int modifiers, double time) {
    if (auto *state = readyHostState(host)) {
        const double timestamp = state->eventTime(time);
        state->dispatch([&] {
            state->windowScene->dispatchHover(
                {{x, y}, exited != 0, static_cast<uint32_t>(modifiers), timestamp}
            );
        });
    }
}

void uiui_canvas_wheel(
    int host,
    double x,
    double y,
    double deltaX,
    double deltaY,
    int mode,
    double wheelDeltaX,
    double wheelDeltaY,
    int modifiers,
    double time
) {
    if (auto *state = readyHostState(host)) {
        state->wheel(
            {x, y}, {deltaX, deltaY}, mode, {wheelDeltaX, wheelDeltaY}, modifiers, state->eventTime(time)
        );
    }
}

void uiui_canvas_gesture(
    int host, int phase, double x, double y, double scale, double rotation, int modifiers, double time
) {
    if (auto *state = readyHostState(host)) {
        state->gesture(phase, {x, y}, scale, rotation, modifiers, state->eventTime(time));
    }
}

int uiui_canvas_key(int host, int key, int pressed, int repeats, int modifiers, int first, int second) {
    auto *state = readyHostState(host);
    if (!state) {
        return 0;
    }
    const auto value = key >= 0 && key <= static_cast<int>(uiui::Key::Delete) ? static_cast<uiui::Key>(key)
                                                                              : uiui::Key::Unknown;
    if (value == uiui::Key::Escape && pressed) {
        state->cancelInput();
    }
    bool handled = false;
    state->dispatch([&] {
        handled = state->windowScene->dispatchKey(
            {value,
             pressed != 0,
             repeats != 0,
             static_cast<uint32_t>(modifiers),
             uiui::keyCharacters(first, second)}
        );
    });
    return handled ? 1 : 0;
}

void uiui_canvas_blur(int host) {
    if (auto *state = hostState(host)) {
        state->cancelInput();
    }
}

void uiui_canvas_draws_pointer(int host, int draws) {
    if (auto *state = hostState(host)) {
        state->dispatch([&] { state->windowScene->setDrawsPointer(draws != 0); });
    }
}

void uiui_canvas_pointer_lock(int host, int locked) {
    if (auto *state = hostState(host)) {
        state->dispatch([&] { state->windowScene->setPointerLocked(locked != 0); });
    }
}

void uiui_canvas_wake(int host) {
    hostState(host);
}

void uiui_canvas_size_invalidated(int host) {
    if (auto *state = hostState(host)) {
        state->sizeDirty = true;
    }
}
}
