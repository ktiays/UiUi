//
//  UiUiWin32Host.cpp
//  The Windows host: a Win32 window presenting a WindowScene through IPR's WebGPU renderer on Dawn,
//  driven by the window's own message loop.
//

#include "UiUiWin32Host.h"
#include "Platform/Internal/FrameTargetClock.h"
#include "Platform/Web/Internal/WheelEventInterpreter.h"
#include "Diagnostics/Diagnostics.h"
#include "UiUi/Application/Application.h"
#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Feedback/FeedbackGenerator/FeedbackPerformer.h"
#include "WebGPU/Device.h"
#include "WebGPU/LayerRenderer.h"
#include "WebGPU/RenderOutput.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <webgpu/webgpu.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <deque>
#include <exception>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace uiui {

namespace {

constexpr const wchar_t *kWindowClassName = L"UiUiWin32HostWindow";
constexpr UINT kWindowWakeMessage = WM_APP + 0x51;
constexpr UINT kWindowTaskMessage = WM_APP + 0x52;
constexpr const char *kLogCategory = "UiUiWin32";

class Win32FeedbackPerformer final : public FeedbackPerformer {
    public:
    explicit Win32FeedbackPerformer(FeedbackGeneratorConfiguration configuration)
        : configuration_(std::move(configuration)) {}

    void prepare() override {}
    void activate() override {}
    void deactivate() override {}
    void perform(const Feedback &) override {}

    private:
    FeedbackGeneratorConfiguration configuration_;
};

bool systemPrefersDarkMode() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(
            HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0, KEY_READ, &key
        ) != ERROR_SUCCESS) {
        return false;
    }
    DWORD value = 1;
    DWORD size = sizeof(value);
    DWORD type = 0;
    const LONG result = RegQueryValueExW(key, L"AppsUseLightTheme", nullptr, &type, reinterpret_cast<LPBYTE>(&value), &size);
    RegCloseKey(key);
    if (result != ERROR_SUCCESS || type != REG_DWORD) {
        return false;
    }
    return value == 0;
}

void enablePerMonitorDpiAwareness() {
    static const bool done = [] {
        const HMODULE user32 = GetModuleHandleW(L"user32.dll");
        if (user32) {
            using SetProcessDpiAwarenessContextFunction = BOOL(WINAPI *)(DPI_AWARENESS_CONTEXT);
            const auto setContext = reinterpret_cast<SetProcessDpiAwarenessContextFunction>(
                GetProcAddress(user32, "SetProcessDpiAwarenessContext")
            );
            if (setContext) {
                setContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
                return true;
            }
        }
        SetProcessDPIAware();
        return true;
    }();
    (void)done;
}

} // namespace

struct Win32Host::State {
    Win32Host *host = nullptr;
    Options options;
    HWND hwnd = nullptr;
    HINSTANCE instance = nullptr;

    std::shared_ptr<WindowScene> windowScene;
    std::shared_ptr<Window> contentWindow;
    std::shared_ptr<ViewController> rootViewController;
    std::shared_ptr<View> rootView;

    std::shared_ptr<ipr::webgpu::DeviceRequest> request;
    std::shared_ptr<ipr::webgpu::Device> device;
    std::shared_ptr<ipr::webgpu::SurfaceOutput> output;
    std::unique_ptr<ipr::webgpu::LayerRenderer> renderer;
    bool deviceFailed = false;
    bool rendererPrepared = false;
    bool preparing = false;
    bool prepared = false;
    std::function<void(ipr::webgpu::Device &)> deviceReadyHandler;

    std::function<void()> wakeCallback;
    std::function<void(int, double)> hapticCallback;

    double displayScale = 1.0;
    bool systemDarkMode = false;
    bool rightToLeft = false;
    EdgeInsets safeAreaInsets{};
    double displayCornerRadius = 0.0;
    int pixelWidth = 0;
    int pixelHeight = 0;
    double pointWidth = 0.0;
    double pointHeight = 0.0;
    bool geometryApplied = false;
    bool sizeDirty = true;

    detail::FrameTargetClock frameClock;
    double lastInputTime = 0.0;
    detail::WheelEventInterpreter wheelInterpreter;

    struct ActiveContact {
        int pointerId = 0;
        TouchContact contact;
    };
    std::vector<ActiveContact> contacts;
    uint64_t nextIdentifier = 0;
    EventButtonMask buttons = EventButtonMask::None;
    KeyModifierFlags modifiers = KeyModifierFlags::None;

    bool trackingMouseLeave = false;
    ipr::Point lastHoverLocation{};
    bool paintRequested = false;
    bool focusless = false;

    std::mutex taskMutex;
    std::deque<std::function<void()>> tasks;
    std::atomic<bool> taskPosted{false};

    void wake() {
        if (wakeCallback) {
            wakeCallback();
        }
        if (hwnd) {
            PostMessageW(hwnd, kWindowWakeMessage, 0, 0);
        }
    }

    UserInterfaceStyle effectiveAppearance() const {
        if (options.appearanceOverride) {
            return *options.appearanceOverride;
        }
        return systemDarkMode ? UserInterfaceStyle::Dark : UserInterfaceStyle::Light;
    }

    void applyTraits() {
        TraitCollection traits;
        traits.userInterfaceStyle = effectiveAppearance();
        traits.userInterfaceLevel = UserInterfaceLevel::Base;
        traits.accessibilityContrast = AccessibilityContrast::Normal;
        traits.displayScale = displayScale > 0.0 ? displayScale : 1.0;

        const bool regularWidth = pointWidth >= 700.0;
        traits.userInterfaceIdiom = regularWidth ? UserInterfaceIdiom::Pad : UserInterfaceIdiom::Phone;
        traits.horizontalSizeClass = regularWidth ? UserInterfaceSizeClass::Regular : UserInterfaceSizeClass::Compact;
        traits.verticalSizeClass = UserInterfaceSizeClass::Regular;
        traits.preferredContentSizeCategory = ContentSizeCategory::Large;
        traits.legibilityWeight = LegibilityWeight::Regular;
        traits.layoutDirection = rightToLeft ? TraitEnvironmentLayoutDirection::RightToLeft
                                             : TraitEnvironmentLayoutDirection::LeftToRight;
        try {
            Application::setBaseFallbackTraitCollection(traits);
            windowScene->setTraitCollection(traits);
        } catch (const std::exception &error) {
            IPR_REPORT_ERROR(kLogCategory, "Trait update failed: ", error.what());
        }
    }

    void applyGeometry(double scale) {
        if (pixelWidth <= 0 || pixelHeight <= 0 || !(scale > 0.0) || !windowScene || !contentWindow) {
            return;
        }
        displayScale = scale;
        const double newPointWidth = static_cast<double>(pixelWidth) / scale;
        const double newPointHeight = static_cast<double>(pixelHeight) / scale;
        const bool changed = !geometryApplied ||
                             std::abs(newPointWidth - pointWidth) > 1e-4 ||
                             std::abs(newPointHeight - pointHeight) > 1e-4;
        pointWidth = newPointWidth;
        pointHeight = newPointHeight;
        if (changed) {
            geometryApplied = true;
            const ipr::Rect bounds{0.0, 0.0, pointWidth, pointHeight};
            try {
                if (rootView) {
                    rootView->setFrame(bounds);
                }
                contentWindow->setFrame(bounds);
                windowScene->setBounds(bounds);
                applyTraits();
                windowScene->setDisplayCorners(std::max(0.0, displayCornerRadius), bounds);
            } catch (const std::exception &error) {
                IPR_REPORT_ERROR(kLogCategory, "Geometry update failed: ", error.what());
            }
        }
    }

    bool updateOutput() {
        if (!output || pixelWidth <= 0 || pixelHeight <= 0) {
            return false;
        }
        if (!output->configure(
                static_cast<uint32_t>(pixelWidth), static_cast<uint32_t>(pixelHeight),
                ipr::webgpu::SurfaceOutputOptions{.opaque = true, .sampleable = false}
            )) {
            if (!deviceFailed) {
                deviceFailed = true;
                IPR_REPORT_ERROR(kLogCategory, "The swapchain could not be configured");
            }
            return false;
        }
        return true;
    }

    void deviceDidArrive(std::unique_ptr<ipr::webgpu::Device> arrived) {
        if (!arrived) {
            deviceFailed = true;
            IPR_REPORT_ERROR(kLogCategory, "WebGPU is not available on this system");
            return;
        }
        device = std::move(arrived);
        WGPUSurfaceSourceWindowsHWND source = WGPU_SURFACE_SOURCE_WINDOWS_HWND_INIT;
        source.hinstance = instance;
        source.hwnd = hwnd;
        WGPUSurfaceDescriptor descriptor = WGPU_SURFACE_DESCRIPTOR_INIT;
        descriptor.nextInChain = &source.chain;
        const WGPUSurface surface = wgpuInstanceCreateSurface(device->instance(), &descriptor);
        if (!surface) {
            deviceFailed = true;
            IPR_REPORT_ERROR(kLogCategory, "The window cannot present WebGPU frames");
            return;
        }
        output = std::make_shared<ipr::webgpu::SurfaceOutput>(*device, surface);
        wgpuSurfaceRelease(surface);
        renderer = std::make_unique<ipr::webgpu::LayerRenderer>(device);
        renderer->setRecordsFrameMetrics(false);
        renderer->setRedrawHandler([this] { wake(); });
        renderer->setLayer(windowScene->layer());
        renderer->setOutput(output);
        // The window can receive its WM_SIZE before the device arrives, so the render scale set
        // there may have had no renderer yet: apply the current display scale here as well.
        renderer->setRenderScale(displayScale > 0.0 ? displayScale : 1.0);
        if (deviceReadyHandler) {
            deviceReadyHandler(*device);
        }
        if (updateOutput()) {
            preparing = true;
            renderer->prepareAsync(output->format(), [this](bool succeeded) {
                preparing = false;
                rendererPrepared = succeeded;
                prepared = succeeded;
                if (!succeeded) {
                    IPR_REPORT_ERROR(kLogCategory, "WebGPU pipeline preparation failed");
                }
                wake();
            });
        }
    }

    double normalizeEventTime(double eventTimeSeconds) {
        const double now = Win32Host::monotonicTimeSeconds();
        const double chosen = (std::isfinite(eventTimeSeconds) && eventTimeSeconds > 0.0 &&
                               eventTimeSeconds <= now + 0.05 && eventTimeSeconds > now - 2.0)
                                  ? eventTimeSeconds
                                  : now;
        lastInputTime = std::max(lastInputTime, chosen);
        return lastInputTime;
    }

    ActiveContact *findContact(int pointerId) {
        for (auto &entry : contacts) {
            if (entry.pointerId == pointerId) {
                return &entry;
            }
        }
        return nullptr;
    }

    void dispatchFrames(const std::vector<detail::WheelEventInterpreter::Frame> &frames) {
        for (const auto &frame : frames) {
            try {
                if (const auto *scroll = std::get_if<ScrollFrame>(&frame)) {
                    windowScene->dispatchScroll(*scroll);
                } else {
                    windowScene->dispatchTransform(std::get<TransformFrame>(frame));
                }
            } catch (const std::exception &error) {
                IPR_REPORT_ERROR(kLogCategory, "Scroll dispatch failed: ", error.what());
            }
        }
        if (!frames.empty()) {
            wake();
        }
    }

    void drainTasks() {
        std::deque<std::function<void()>> pending;
        {
            std::lock_guard lock(taskMutex);
            pending.swap(tasks);
        }
        taskPosted = false;
        for (auto &task : pending) {
            try {
                task();
            } catch (const std::exception &error) {
                IPR_REPORT_ERROR(kLogCategory, "Host task failed: ", error.what());
            }
        }
    }

    KeyModifierFlags currentModifiers() const {
        KeyModifierFlags flags = KeyModifierFlags::None;
        if (GetKeyState(VK_SHIFT) & 0x8000) {
            flags = flags | KeyModifierFlags::Shift;
        }
        if (GetKeyState(VK_CONTROL) & 0x8000) {
            flags = flags | KeyModifierFlags::Control;
        }
        if (GetKeyState(VK_MENU) & 0x8000) {
            flags = flags | KeyModifierFlags::Alternate;
        }
        if (GetKeyState(VK_CAPITAL) & 0x0001) {
            flags = flags | KeyModifierFlags::AlphaShift;
        }
        return flags;
    }

    ipr::Point pointFromClient(LPARAM lParam) const {
        const double scale = displayScale > 0.0 ? displayScale : 1.0;
        return {static_cast<double>(GET_X_LPARAM(lParam)) / scale,
                static_cast<double>(GET_Y_LPARAM(lParam)) / scale};
    }

    void updateHover(ipr::Point location) {
        lastHoverLocation = location;
        if (!trackingMouseLeave) {
            trackingMouseLeave = true;
            TRACKMOUSEEVENT event{};
            event.cbSize = sizeof(event);
            event.dwFlags = TME_LEAVE;
            event.hwndTrack = hwnd;
            TrackMouseEvent(&event);
        }
        const int modifierBits = static_cast<int>(static_cast<uint64_t>(currentModifiers()));
        const double now = Win32Host::monotonicTimeSeconds();
        try {
            windowScene->dispatchHover({location, false, static_cast<uint32_t>(modifierBits), now});
        } catch (const std::exception &error) {
            IPR_REPORT_ERROR(kLogCategory, "Hover dispatch failed: ", error.what());
        }
    }

    void beginMouseButton(EventButtonMask button, PointerKind kind, LPARAM lParam) {
        const ipr::Point location = pointFromClient(lParam);
        buttons = buttons | button;
        const int mask = static_cast<int>(static_cast<uint64_t>(buttons));
        const int modifierBits = static_cast<int>(static_cast<uint64_t>(currentModifiers()));
        SetCapture(hwnd);
        const double now = Win32Host::monotonicTimeSeconds();
        host->pointerEvent(PointerPhase::Began, 0, kind, location, button == EventButtonMask::Primary ? 1.0 : 0.0, mask,
                     modifierBits, now);
    }

    void endMouseButton(EventButtonMask button, LPARAM lParam) {
        const ipr::Point location = pointFromClient(lParam);
        const int modifierBits = static_cast<int>(static_cast<uint64_t>(currentModifiers()));
        const double now = Win32Host::monotonicTimeSeconds();
        host->pointerEvent(PointerPhase::Ended, 0, PointerKind::Mouse, location, 0.0, 0, modifierBits, now);
        buttons = static_cast<EventButtonMask>(static_cast<uint64_t>(buttons) & ~static_cast<uint64_t>(button));
        if (static_cast<uint64_t>(buttons) == 0 && GetCapture() == hwnd) {
            ReleaseCapture();
        }
    }

    LRESULT handleMessage(UINT message, WPARAM wParam, LPARAM lParam) {
        switch (message) {
            case WM_ERASEBKGND:
                return 1;
            case WM_PAINT: {
                PAINTSTRUCT paint{};
                BeginPaint(hwnd, &paint);
                EndPaint(hwnd, &paint);
                paintRequested = true;
                wake();
                return 0;
            }
            case WM_SIZE: {
                const int width = LOWORD(lParam);
                const int height = HIWORD(lParam);
                if (width > 0 && height > 0) {
                    const UINT dpi = GetDpiForWindow(hwnd);
                    const double scale = dpi > 0 ? static_cast<double>(dpi) / 96.0 : 1.0;
                    pixelWidth = width;
                    pixelHeight = height;
                    sizeDirty = true;
                    applyGeometry(scale);
                    if (output && width > 0 && height > 0) {
                        updateOutput();
                    }
                    if (renderer) {
                        renderer->setRenderScale(scale);
                        renderer->setNeedsRedraw();
                    }
                }
                wake();
                return 0;
            }
            case WM_DPICHANGED: {
                const RECT *suggested = reinterpret_cast<const RECT *>(lParam);
                if (suggested) {
                    SetWindowPos(
                        hwnd, nullptr, suggested->left, suggested->top, suggested->right - suggested->left,
                        suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE
                    );
                }
                sizeDirty = true;
                wake();
                return 0;
            }
            case WM_MOUSEMOVE: {
                const EventButtonMask held = static_cast<EventButtonMask>(static_cast<uint64_t>(
                    ((wParam & MK_LBUTTON) ? 1u : 0u) | ((wParam & MK_RBUTTON) ? 2u : 0u)
                ));
                const ipr::Point location = pointFromClient(lParam);
                if (static_cast<uint64_t>(buttons) == 0 && static_cast<uint64_t>(held) == 0) {
                    updateHover(location);
                    return 0;
                }
                const int mask = static_cast<int>(static_cast<uint64_t>(buttons));
                const int modifierBits = static_cast<int>(static_cast<uint64_t>(currentModifiers()));
                const double now = Win32Host::monotonicTimeSeconds();
                host->pointerEvent(PointerPhase::Moved, 0, PointerKind::Mouse, location,
                             (static_cast<uint64_t>(buttons) & 1u) ? 1.0 : 0.0, mask, modifierBits, now);
                return 0;
            }
            case WM_MOUSELEAVE: {
                trackingMouseLeave = false;
                const int modifierBits = static_cast<int>(static_cast<uint64_t>(currentModifiers()));
                try {
                    windowScene->dispatchHover(
                        {lastHoverLocation, true, static_cast<uint32_t>(modifierBits),
                         Win32Host::monotonicTimeSeconds()}
                    );
                } catch (const std::exception &error) {
                    IPR_REPORT_ERROR(kLogCategory, "Hover exit dispatch failed: ", error.what());
                }
                return 0;
            }
            case WM_LBUTTONDOWN:
                beginMouseButton(EventButtonMask::Primary, PointerKind::Mouse, lParam);
                return 0;
            case WM_LBUTTONUP:
                endMouseButton(EventButtonMask::Primary, lParam);
                return 0;
            case WM_RBUTTONDOWN:
                beginMouseButton(EventButtonMask::Secondary, PointerKind::Mouse, lParam);
                return 0;
            case WM_RBUTTONUP:
                endMouseButton(EventButtonMask::Secondary, lParam);
                return 0;
            case WM_MBUTTONDOWN:
                beginMouseButton(static_cast<EventButtonMask>(uint64_t(1) << 2), PointerKind::Mouse, lParam);
                return 0;
            case WM_MBUTTONUP:
                endMouseButton(static_cast<EventButtonMask>(uint64_t(1) << 2), lParam);
                return 0;
            case WM_MOUSEWHEEL: {
                POINT screen{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                ScreenToClient(hwnd, &screen);
                const double scale = displayScale > 0.0 ? displayScale : 1.0;
                const double wheelDelta = static_cast<double>(GET_WHEEL_DELTA_WPARAM(wParam));
                const double delta = -wheelDelta / 120.0 * 100.0;
                const KeyModifierFlags flags = currentModifiers();
                host->wheelEvent(
                    {static_cast<double>(screen.x) / scale, static_cast<double>(screen.y) / scale},
                    {0.0, delta}, {0.0, wheelDelta}, static_cast<int>(static_cast<uint64_t>(flags)),
                    Win32Host::monotonicTimeSeconds()
                );
                return 0;
            }
            case WM_MOUSEHWHEEL: {
                POINT screen{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                ScreenToClient(hwnd, &screen);
                const double scale = displayScale > 0.0 ? displayScale : 1.0;
                const double wheelDelta = static_cast<double>(GET_WHEEL_DELTA_WPARAM(wParam));
                const double delta = wheelDelta / 120.0 * 100.0;
                const KeyModifierFlags flags = currentModifiers();
                host->wheelEvent(
                    {static_cast<double>(screen.x) / scale, static_cast<double>(screen.y) / scale},
                    {delta, 0.0}, {-wheelDelta, 0.0}, static_cast<int>(static_cast<uint64_t>(flags)),
                    Win32Host::monotonicTimeSeconds()
                );
                return 0;
            }
            case WM_KEYDOWN:
            case WM_KEYUP: {
                Key key = Key::Unknown;
                switch (wParam) {
                    case VK_ESCAPE:
                        key = Key::Escape;
                        break;
                    case VK_RETURN:
                        key = Key::Return;
                        break;
                    case VK_SPACE:
                        key = Key::Space;
                        break;
                    case VK_TAB:
                        key = Key::Tab;
                        break;
                    case VK_LEFT:
                        key = Key::Left;
                        break;
                    case VK_RIGHT:
                        key = Key::Right;
                        break;
                    case VK_UP:
                        key = Key::Up;
                        break;
                    case VK_DOWN:
                        key = Key::Down;
                        break;
                    case VK_BACK:
                    case VK_DELETE:
                        key = Key::Delete;
                        break;
                    default:
                        break;
                }
                host->keyEvent(
                    key, message == WM_KEYDOWN, message == WM_KEYDOWN && (lParam & (1 << 30)) != 0,
                    static_cast<uint32_t>(static_cast<uint64_t>(currentModifiers()))
                );
                return 0;
            }
            case WM_CAPTURECHANGED:
                if (GetCapture() != hwnd && contacts.empty()) {
                    buttons = EventButtonMask::None;
                }
                return 0;
            case WM_CLOSE:
                DestroyWindow(hwnd);
                return 0;
            case WM_DESTROY:
                hwnd = nullptr;
                PostQuitMessage(0);
                return 0;
            case kWindowWakeMessage:
                return 0;
            case kWindowTaskMessage:
                drainTasks();
                return 0;
            default:
                break;
        }
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
};

namespace {
LRESULT CALLBACK hostWindowProcedure(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    Win32Host::State *state = nullptr;
    if (message == WM_NCCREATE) {
        const auto *create = reinterpret_cast<const CREATESTRUCTW *>(lParam);
        state = static_cast<Win32Host::State *>(create->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
        if (state) {
            state->hwnd = hwnd;
        }
    } else {
        state = reinterpret_cast<Win32Host::State *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (!state) {
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
    return state->handleMessage(message, wParam, lParam);
}
} // namespace

Win32Host::Win32Host() : state_(std::make_unique<State>()) {}

Win32Host::~Win32Host() {
    State &state = *state_;
    if (state.hwnd) {
        DestroyWindow(state.hwnd);
        state.hwnd = nullptr;
    }
    state.device.reset();
    state.renderer.reset();
    state.output.reset();
}

double Win32Host::monotonicTimeSeconds() {
    static const double frequency = [] {
        LARGE_INTEGER value{};
        QueryPerformanceFrequency(&value);
        return static_cast<double>(value.QuadPart);
    }();
    LARGE_INTEGER counter{};
    QueryPerformanceCounter(&counter);
    return static_cast<double>(counter.QuadPart) / frequency;
}

std::shared_ptr<Win32Host> Win32Host::create(
    const Options &options,
    std::function<void(ipr::webgpu::Device &)> deviceReadyHandler,
    std::function<std::shared_ptr<ViewController>()> makeRootViewController
) {
    enablePerMonitorDpiAwareness();
    auto host = std::shared_ptr<Win32Host>(new Win32Host());
    State &state = *host->state_;
    state.host = host.get();
    state.options = options;
    state.instance = GetModuleHandleW(nullptr);
    state.deviceReadyHandler = std::move(deviceReadyHandler);
    state.systemDarkMode = systemPrefersDarkMode();

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = hostWindowProcedure;
    windowClass.hInstance = state.instance;
    windowClass.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    windowClass.lpszClassName = kWindowClassName;
    RegisterClassExW(&windowClass);

    const UINT dpi = GetDpiForSystem();
    const double scale = dpi > 0 ? static_cast<double>(dpi) / 96.0 : 1.0;
    const int clientWidth = std::max(1, static_cast<int>(std::lround(options.width * scale)));
    const int clientHeight = std::max(1, static_cast<int>(std::lround(options.height * scale)));
    RECT windowRect{0, 0, clientWidth, clientHeight};
    AdjustWindowRectExForDpi(&windowRect, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi > 0 ? dpi : 96);
    const int windowWidth = windowRect.right - windowRect.left;
    const int windowHeight = windowRect.bottom - windowRect.top;
    const int screenWidth = GetSystemMetrics(SM_CXSCREEN);
    const int screenHeight = GetSystemMetrics(SM_CYSCREEN);
    const int x = std::max(0, (screenWidth - windowWidth) / 2);
    const int y = std::max(0, (screenHeight - windowHeight) / 2);
    const HWND hwnd = CreateWindowExW(
        0, kWindowClassName, options.title.c_str(), WS_OVERLAPPEDWINDOW, x, y, windowWidth, windowHeight, nullptr,
        nullptr, state.instance, &state
    );
    if (!hwnd) {
        IPR_REPORT_ERROR(kLogCategory, "CreateWindowExW failed");
        return nullptr;
    }

    state.windowScene = std::make_shared<WindowScene>();
    state.windowScene->layer()->setBackgroundColor({0, 0, 0, 1});
    state.windowScene->setMediaTimeSource(&Win32Host::monotonicTimeSeconds);
    state.windowScene->setFeedbackPerformerProvider([](const FeedbackGeneratorConfiguration &config) {
        return std::make_unique<Win32FeedbackPerformer>(config);
    });
    if (!Application::feedbackPerformerProvider()) {
        Application::setFeedbackPerformerProvider([](const FeedbackGeneratorConfiguration &config) {
            return std::make_unique<Win32FeedbackPerformer>(config);
        });
    }
    State *rawState = &state;
    state.windowScene->setHomeIndicatorAutoHiddenHandler([rawState] { rawState->wake(); });
    state.windowScene->setDrawsPointer(false);

    state.contentWindow = std::make_shared<Window>();
    state.windowScene->addWindow(state.contentWindow);

    RECT client{};
    GetClientRect(hwnd, &client);
    state.pixelWidth = std::max<int>(1, client.right - client.left);
    state.pixelHeight = std::max<int>(1, client.bottom - client.top);
    state.displayScale = scale;

    if (makeRootViewController) {
        state.rootViewController = makeRootViewController();
        if (state.rootViewController) {
            state.contentWindow->setRootViewController(state.rootViewController);
            state.rootView = state.rootViewController->view();
        }
    }
    state.contentWindow->makeKeyAndVisible();
    state.applyGeometry(scale);

    state.request = ipr::webgpu::DeviceRequest::start([rawState](std::unique_ptr<ipr::webgpu::Device> device) {
        rawState->deviceDidArrive(std::move(device));
        rawState->wake();
    });

    // Some launchers pass SW_SHOWMAXIMIZED in STARTUPINFO, which the first ShowWindow honours, and
    // the initial window rectangle can be adjusted by the shell: place the window at its intended
    // bounds explicitly.
    ShowWindow(hwnd, SW_SHOWNORMAL);
    ShowWindow(hwnd, SW_RESTORE);
    SetWindowPos(hwnd, nullptr, x, y, windowWidth, windowHeight, SWP_NOZORDER | SWP_NOACTIVATE);
    UpdateWindow(hwnd);
    return host;
}

const std::shared_ptr<WindowScene> &Win32Host::windowScene() const {
    return state_->windowScene;
}

const std::shared_ptr<Window> &Win32Host::contentWindow() const {
    return state_->contentWindow;
}

ipr::webgpu::Device *Win32Host::device() const {
    return state_->device.get();
}

ipr::webgpu::LayerRenderer *Win32Host::renderer() const {
    return state_->renderer.get();
}

bool Win32Host::hasFailed() const {
    return state_->deviceFailed;
}

void Win32Host::setWakeCallback(std::function<void()> callback) {
    state_->wakeCallback = std::move(callback);
}

void Win32Host::post(std::function<void()> task) {
    State &state = *state_;
    {
        std::lock_guard lock(state.taskMutex);
        state.tasks.push_back(std::move(task));
    }
    if (!state.taskPosted.exchange(true)) {
        if (state.hwnd) {
            PostMessageW(state.hwnd, kWindowTaskMessage, 0, 0);
        }
    }
}

void Win32Host::requestClose() {
    if (state_->hwnd) {
        PostMessageW(state_->hwnd, WM_CLOSE, 0, 0);
    }
}

bool Win32Host::tick() {
    State &state = *state_;
    if (!state.hwnd) {
        return false;
    }
    if (state.request && !state.device && !state.deviceFailed) {
        state.request->processEvents();
    }
    if (state.device) {
        state.device->processEvents();
        if (state.device->isLost() && !state.deviceFailed) {
            state.deviceFailed = true;
            IPR_REPORT_ERROR(kLogCategory, "The WebGPU device was lost");
        }
    }
    if (state.deviceFailed) {
        return false;
    }
    if (state.paintRequested) {
        state.paintRequested = false;
        if (state.renderer) {
            state.renderer->setNeedsRedraw();
        }
    }
    if (!state.device || !state.renderer || !state.output) {
        return true;
    }
    if (state.preparing) {
        return true;
    }
    if (!state.rendererPrepared) {
        return false;
    }

    state.dispatchFrames(state.wheelInterpreter.tick(monotonicTimeSeconds()));

    const double time = monotonicTimeSeconds();
    const UpdateInfo updateInfo{time, state.frameClock.targetTimestamp(time)};
    try {
        state.windowScene->update(updateInfo);
        for (const auto &window : state.windowScene->windows()) {
            if (window->windowScene() == state.windowScene) {
                window->layoutIfNeeded();
            }
        }
        if (state.renderer->needsRedraw()) {
            state.renderer->renderIfNeeded();
        }
    } catch (const std::exception &error) {
        IPR_REPORT_ERROR(kLogCategory, "Frame tick failed: ", error.what());
    }

    const bool keepRunning = state.renderer->needsRedraw() || state.renderer->hasPendingWork() ||
                             state.windowScene->hasPendingUpdates() || state.wheelInterpreter.isActive();
    if (!keepRunning) {
        state.frameClock.markPaused();
    }
    return keepRunning;
}

int Win32Host::run() {
    MSG message{};
    for (;;) {
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) {
                return static_cast<int>(message.wParam);
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (!state_->hwnd) {
            return 0;
        }
        const bool pending = tick();
        const DWORD timeout = pending ? 16 : INFINITE;
        MsgWaitForMultipleObjectsEx(0, nullptr, timeout, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    }
}

void Win32Host::resizeClient(int pixelWidth, int pixelHeight) {
    State &state = *state_;
    if (pixelWidth > 0 && pixelHeight > 0) {
        state.pixelWidth = pixelWidth;
        state.pixelHeight = pixelHeight;
        state.sizeDirty = true;
        state.applyGeometry(state.displayScale);
        if (state.output) {
            state.updateOutput();
        }
        if (state.renderer) {
            state.renderer->setNeedsRedraw();
        }
    }
    state.wake();
}

void Win32Host::pointerEvent(
    PointerPhase phase,
    int pointerId,
    PointerKind kind,
    ipr::Point locationPoints,
    double pressure,
    int buttonBits,
    int modifierBits,
    double eventTimeSeconds
) {
    State &state = *state_;
    const double timestamp = state.normalizeEventTime(eventTimeSeconds);

    if (phase == PointerPhase::Began) {
        std::erase_if(state.contacts, [&](const State::ActiveContact &entry) {
            return entry.pointerId == pointerId;
        });
        State::ActiveContact entry;
        entry.pointerId = pointerId;
        entry.contact.identifier = ++state.nextIdentifier;
        const bool simulatesTouch =
            kind == PointerKind::Mouse && !state.windowScene->drawsPointer() &&
            (buttonBits == 0 || static_cast<EventButtonMask>(buttonBits) == EventButtonMask::Primary);
        entry.contact.kind = simulatesTouch ? PointerKind::Touch : kind;
        if (entry.contact.kind == PointerKind::Mouse) {
            entry.contact.pathIndex = 0;
        }
        state.contacts.push_back(entry);
    }

    State::ActiveContact *changed = state.findContact(pointerId);
    if (!changed) {
        return;
    }

    kind = changed->contact.kind;
    changed->contact.phase = phase;
    changed->contact.location = locationPoints;
    changed->contact.pressure = pressure;
    if (kind == PointerKind::Mouse && (phase == PointerPhase::Began || phase == PointerPhase::Moved)) {
        state.buttons = static_cast<EventButtonMask>(buttonBits);
    }
    state.modifiers = static_cast<KeyModifierFlags>(modifierBits);

    TouchesFrame frame;
    frame.timestamp = timestamp;
    frame.buttonMask = kind == PointerKind::Mouse ? state.buttons : EventButtonMask::None;
    frame.modifierFlags = state.modifiers;
    for (auto &entry : state.contacts) {
        if (&entry != changed) {
            entry.contact.phase = PointerPhase::Moved;
        }
        frame.contacts.push_back(entry.contact);
    }

    if (phase == PointerPhase::Ended || phase == PointerPhase::Cancelled) {
        std::erase_if(state.contacts, [&](const State::ActiveContact &entry) {
            return entry.pointerId == pointerId;
        });
        if (kind == PointerKind::Mouse) {
            state.buttons = EventButtonMask::None;
        }
    }

    try {
        state.windowScene->sendEvent(frame);
    } catch (const std::exception &error) {
        IPR_REPORT_ERROR(kLogCategory, "Touch dispatch failed: ", error.what());
    }
    state.wake();
}

void Win32Host::hoverEvent(ipr::Point locationPoints, bool exited, int modifierBits, double eventTimeSeconds) {
    State &state = *state_;
    const double timestamp = state.normalizeEventTime(eventTimeSeconds);
    try {
        state.windowScene->dispatchHover(
            {locationPoints, exited, static_cast<uint32_t>(modifierBits), timestamp}
        );
    } catch (const std::exception &error) {
        IPR_REPORT_ERROR(kLogCategory, "Hover dispatch failed: ", error.what());
    }
    state.wake();
}

void Win32Host::wheelEvent(
    ipr::Point locationPoints,
    ipr::Point delta,
    ipr::Point wheelDelta,
    int modifierBits,
    double eventTimeSeconds
) {
    State &state = *state_;
    detail::WheelEventInterpreter::Wheel wheel;
    wheel.location = locationPoints;
    wheel.delta = delta;
    wheel.mode = detail::WheelEventInterpreter::DeltaMode::Pixel;
    wheel.wheelDelta = wheelDelta;
    wheel.controlKey = (modifierBits & static_cast<int>(InputModifier::ControlModifier)) != 0;
    wheel.modifiers = static_cast<uint32_t>(modifierBits);
    wheel.timestamp = state.normalizeEventTime(eventTimeSeconds);
    wheel.pageHeight = state.pointHeight;
    wheel.overscrolled = false;
    state.dispatchFrames(state.wheelInterpreter.wheel(wheel));
    state.wake();
}

void Win32Host::keyEvent(Key key, bool pressed, bool repeats, uint32_t modifiers, const std::string &characters) {
    State &state = *state_;
    try {
        state.windowScene->dispatchKey({key, pressed, repeats, modifiers, characters});
    } catch (const std::exception &error) {
        IPR_REPORT_ERROR(kLogCategory, "Key dispatch failed: ", error.what());
    }
    state.wake();
}

void Win32Host::cancelAllInput() {
    State &state = *state_;
    state.contacts.clear();
    state.buttons = EventButtonMask::None;
    state.wheelInterpreter.cancel();
    if (state.windowScene) {
        try {
            state.windowScene->cancelAllPointers();
        } catch (const std::exception &error) {
            IPR_REPORT_ERROR(kLogCategory, "Cancel pointers failed: ", error.what());
        }
    }
    state.wake();
}

void *Win32Host::nativeWindowHandle() const {
    return state_->hwnd;
}

void *Win32Host::nativeInstanceHandle() const {
    return state_->instance;
}

} // namespace uiui
