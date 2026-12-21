//
//  Created by ktiays on 2026/11/18.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Platform/Android/include/UiUiAndroidHost.h"
#include "Platform/Internal/FrameTargetClock.h"
#include "Android/Diagnostics.h"
#include "Diagnostics/Diagnostics.h"
#include "UiUi/Application/Application.h"
#include "UiUi/Controllers/NavigationController/NavigationController.h"
#include "UiUi/Controllers/SplitViewController/SplitViewController.h"
#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Events/InputEvents.h"
#include "UiUi/Feedback/FeedbackGenerator/FeedbackPerformer.h"
#include "Vulkan/Device.h"
#include "Vulkan/LayerRenderer.h"
#include "Vulkan/RenderOutput.h"
#include <android/log.h>
#include <sys/system_properties.h>
#include <time.h>
#include <algorithm>
#include <cmath>
#include <exception>
#include <mutex>
#include <variant>
#include <vector>

namespace uiui {

namespace {

constexpr const char *kLogCategory = "UiUiAndroid";

enum AndroidHapticKind : int {
    HapticImpactLight = 0,
    HapticImpactMedium = 1,
    HapticImpactHeavy = 2,
    HapticImpactSoft = 3,
    HapticImpactRigid = 4,
    HapticSelection = 5,
    HapticNotificationSuccess = 6,
    HapticNotificationWarning = 7,
    HapticNotificationError = 8,
    HapticPressDown = 9,
    HapticPressUp = 10,
};

class AndroidFeedbackPerformer final : public FeedbackPerformer {
    public:
    AndroidFeedbackPerformer(
        FeedbackGeneratorConfiguration configuration, std::function<void(int, double)> invoke
    )
        : configuration_(std::move(configuration)), invoke_(std::move(invoke)) {}

    void prepare() override {}

    void activate() override {}

    void deactivate() override {}

    void perform(const Feedback &feedback) override {
        if (!invoke_) {
            return;
        }
        std::visit([this](const auto &occurrence) { dispatch(occurrence); }, feedback.occurrence);
    }

    private:
    void dispatch(const Feedback::Impact &impact) {
        int kind = HapticImpactMedium;
        if (const auto *config =
                std::get_if<FeedbackGeneratorConfiguration::Impact>(&configuration_.generator)) {
            switch (config->style) {
                case ImpactFeedbackStyle::Light:
                    kind = HapticImpactLight;
                    break;
                case ImpactFeedbackStyle::Medium:
                    kind = HapticImpactMedium;
                    break;
                case ImpactFeedbackStyle::Heavy:
                    kind = HapticImpactHeavy;
                    break;
                case ImpactFeedbackStyle::Soft:
                    kind = HapticImpactSoft;
                    break;
                case ImpactFeedbackStyle::Rigid:
                    kind = HapticImpactRigid;
                    break;
            }
        }
        invoke_(kind, std::clamp(impact.intensity, 0.0, 1.0));
    }

    void dispatch(const Feedback::SelectionChange &) {
        invoke_(HapticSelection, 1.0);
    }

    void dispatch(const Feedback::Alignment &) {
        invoke_(HapticSelection, 0.8);
    }

    void dispatch(const Feedback::PathCompletion &) {
        invoke_(HapticNotificationSuccess, 1.0);
    }

    void dispatch(const Feedback::Notification &notification) {
        switch (notification.type) {
            case NotificationFeedbackType::Success:
                invoke_(HapticNotificationSuccess, 1.0);
                break;
            case NotificationFeedbackType::Warning:
                invoke_(HapticNotificationWarning, 1.0);
                break;
            case NotificationFeedbackType::Error:
                invoke_(HapticNotificationError, 1.0);
                break;
        }
    }

    void dispatch(const Feedback::PressedDown &) {
        invoke_(HapticPressDown, 1.0);
    }

    void dispatch(const Feedback::PressedUp &) {
        invoke_(HapticPressUp, 1.0);
    }

    FeedbackGeneratorConfiguration configuration_;
    std::function<void(int, double)> invoke_;
};

void installAndroidDiagnosticsOnce() {
    static std::once_flag once;
    std::call_once(once, [] { ipr::android::installDiagnosticSink(); });
}

bool androidFrameLogEnabled() {
    char value[PROP_VALUE_MAX] = {};
    const int length = __system_property_get("debug.uiui.frame_log", value);
    return length > 0 && value[0] == '1';
}

} // namespace

double AndroidHost::monotonicTimeSeconds() {
    struct timespec spec{};
    clock_gettime(CLOCK_MONOTONIC, &spec);
    return static_cast<double>(spec.tv_sec) + static_cast<double>(spec.tv_nsec) * 1e-9;
}

struct AndroidHost::State {
    Options options;
    std::shared_ptr<WindowScene> windowScene;
    std::shared_ptr<Window> contentWindow;
    std::shared_ptr<ViewController> rootViewController;
    std::shared_ptr<View> rootView;

    std::shared_ptr<ipr::vulkan::Device> device;
    std::shared_ptr<ipr::vulkan::WindowOutput> output;
    std::unique_ptr<ipr::vulkan::LayerRenderer> renderer;

    std::function<void()> wakeCallback;
    std::function<void(StatusBarStyle)> statusBarStyleCallback;
    std::function<void(bool)> homeIndicatorAutoHiddenCallback;
    std::function<void(int, double)> hapticCallback;

    double displayScale = 2.625;
    bool systemDarkMode = false;
    bool rightToLeft = false;
    EdgeInsets safeAreaInsets{};
    double displayCornerRadius = 0.0;
    int pixelWidth = 0;
    int pixelHeight = 0;
    double pointWidth = 0.0;
    double pointHeight = 0.0;

    detail::FrameTargetClock frameClock;
    double lastInputTime = 0.0;
    bool frameScheduled = false;
    bool frameLogEnabled = false;
    uint32_t frameLogCheckCounter = 0;
    VkFormat preparedFormat = VK_FORMAT_UNDEFINED;

    struct ActiveContact {
        int pointerId = 0;
        TouchContact contact;
    };

    std::vector<ActiveContact> contacts;
    uint64_t nextIdentifier = 0;
    EventButtonMask buttons = EventButtonMask::None;
    KeyModifierFlags modifiers = KeyModifierFlags::None;

    void wake() {
        if (!frameScheduled && wakeCallback) {
            frameScheduled = true;
            wakeCallback();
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

        const double width = pointWidth > 0.0 ? pointWidth : 393.0;
        const double height = pointHeight > 0.0 ? pointHeight : 852.0;
        const double shortestSide = std::min(width, height);
        const bool isPad = shortestSide >= 600.0;

        traits.userInterfaceIdiom = isPad ? UserInterfaceIdiom::Pad : UserInterfaceIdiom::Phone;
        traits.horizontalSizeClass =
            (isPad && width >= 700.0) ? UserInterfaceSizeClass::Regular : UserInterfaceSizeClass::Compact;
        traits.verticalSizeClass =
            (!isPad && height < 500.0) ? UserInterfaceSizeClass::Compact : UserInterfaceSizeClass::Regular;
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

    void applyGeometry() {
        if (pixelWidth <= 0 || pixelHeight <= 0 || displayScale <= 0.0) {
            return;
        }
        const double newPointWidth = static_cast<double>(pixelWidth) / displayScale;
        const double newPointHeight = static_cast<double>(pixelHeight) / displayScale;
        const bool changed =
            std::abs(newPointWidth - pointWidth) > 1e-4 || std::abs(newPointHeight - pointHeight) > 1e-4;
        pointWidth = newPointWidth;
        pointHeight = newPointHeight;
        if (renderer) {
            renderer->setRenderScale(displayScale);
            renderer->setNeedsRedraw();
        }
        if (changed) {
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

    double normalizeEventTime(double eventTimeSeconds) {
        const double now = AndroidHost::monotonicTimeSeconds();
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

    void reportStatusBarStyle() {
        if (statusBarStyleCallback && windowScene) {
            statusBarStyleCallback(windowScene->preferredStatusBarStyle());
        }
    }

    void reportHomeIndicatorAutoHidden() {
        if (homeIndicatorAutoHiddenCallback && windowScene) {
            homeIndicatorAutoHiddenCallback(windowScene->prefersHomeIndicatorAutoHidden());
        }
    }
};

AndroidHost::AndroidHost() : state_(std::make_unique<State>()) {}

AndroidHost::~AndroidHost() {
    detachSurface();
}

std::shared_ptr<AndroidHost> AndroidHost::create(
    const Options &options,
    std::function<void(ipr::vulkan::Device &)> deviceReadyHandler,
    std::function<std::shared_ptr<ViewController>()> makeRootViewController
) {
    installAndroidDiagnosticsOnce();

    auto host = std::shared_ptr<AndroidHost>(new AndroidHost());
    State &state = *host->state_;
    state.options = options;

    ipr::vulkan::Device::Options deviceOptions;
    deviceOptions.enablesValidation = options.enablesValidation;
    deviceOptions.enablesSurfaceExtensions = true;
    state.device = ipr::vulkan::Device::create(deviceOptions);
    if (!state.device) {
        IPR_REPORT_ERROR(kLogCategory, "Failed to create Vulkan device for UiUiAndroidHost");
        return nullptr;
    }
    if (options.enablesValidation && state.device->enablesValidation()) {
        IPR_TRACE(kLogCategory, "Khronos validation enabled");
    }

    state.output = std::make_shared<ipr::vulkan::WindowOutput>(*state.device);
    state.renderer = std::make_unique<ipr::vulkan::LayerRenderer>(state.device);
#if defined(IPR_DEBUG)
    state.renderer->frameEncoder().setValidatesUsages(true);
#endif

    if (deviceReadyHandler) {
        deviceReadyHandler(*state.device);
    }

    state.windowScene = std::make_shared<WindowScene>();
    state.windowScene->layer()->setBackgroundColor({0, 0, 0, 1});
    state.windowScene->setMediaTimeSource(&AndroidHost::monotonicTimeSeconds);

    State *rawState = &state;
    auto feedbackProvider =
        [rawState](const FeedbackGeneratorConfiguration &config) -> std::unique_ptr<FeedbackPerformer> {
        return std::make_unique<AndroidFeedbackPerformer>(config, [rawState](int kind, double intensity) {
            if (rawState->hapticCallback) {
                rawState->hapticCallback(kind, intensity);
            }
        });
    };
    state.windowScene->setFeedbackPerformerProvider(feedbackProvider);
    if (!Application::feedbackPerformerProvider()) {
        Application::setFeedbackPerformerProvider(feedbackProvider);
    }

    state.windowScene->setStatusBarAppearanceHandler([rawState] { rawState->reportStatusBarStyle(); });
    state.windowScene->setHomeIndicatorAutoHiddenHandler([rawState] {
        rawState->reportHomeIndicatorAutoHidden();
        rawState->wake();
    });

    state.contentWindow = std::make_shared<Window>();
    state.windowScene->addWindow(state.contentWindow);
    state.applyTraits();

    state.renderer->setLayer(state.windowScene->layer());
    state.renderer->setOutput(state.output);
    state.renderer->setRecordsFrameMetrics(false);
    state.renderer->setRedrawHandler([rawState] { rawState->wake(); });
    state.renderer->setCompletedFrameMetricsHandler([rawState](const ipr::FrameMetrics &completed) {
        if (!rawState->frameLogEnabled) {
            return;
        }
        __android_log_print(
            ANDROID_LOG_INFO,
            "IPR_ANDROID_FRAME",
            "GPU seq=%llu gpu=%.2f compLat=%.2f avail=%d",
            static_cast<unsigned long long>(completed.sequence),
            completed.gpuMS,
            completed.completionLatencyMS,
            completed.gpuTimeAvailable ? 1 : 0
        );
    });

    if (makeRootViewController) {
        state.rootViewController = makeRootViewController();
        if (state.rootViewController) {
            state.contentWindow->setRootViewController(state.rootViewController);
            state.rootView = state.rootViewController->view();
        }
    }
    state.contentWindow->makeKeyAndVisible();
    state.reportStatusBarStyle();
    state.reportHomeIndicatorAutoHidden();
    return host;
}

const std::shared_ptr<WindowScene> &AndroidHost::windowScene() const {
    return state_->windowScene;
}

const std::shared_ptr<Window> &AndroidHost::contentWindow() const {
    return state_->contentWindow;
}

ipr::vulkan::Device *AndroidHost::device() const {
    return state_->device.get();
}

ipr::vulkan::LayerRenderer *AndroidHost::renderer() const {
    return state_->renderer.get();
}

void AndroidHost::setWakeCallback(std::function<void()> callback) {
    state_->wakeCallback = std::move(callback);
}

void AndroidHost::setStatusBarStyleCallback(std::function<void(StatusBarStyle)> callback) {
    state_->statusBarStyleCallback = std::move(callback);
    state_->reportStatusBarStyle();
}

void AndroidHost::setHomeIndicatorAutoHiddenCallback(std::function<void(bool)> callback) {
    state_->homeIndicatorAutoHiddenCallback = std::move(callback);
    state_->reportHomeIndicatorAutoHidden();
}

void AndroidHost::setHapticCallback(std::function<void(int, double)> callback) {
    state_->hapticCallback = std::move(callback);
}

void AndroidHost::updateEnvironment(
    double displayScale,
    bool systemDarkMode,
    bool rightToLeft,
    EdgeInsets safeAreaInsets,
    double displayCornerRadius
) {
    State &state = *state_;
    const double sanitizedScale = (std::isfinite(displayScale) && displayScale > 0.0) ? displayScale : 1.0;
    const double sanitizedCorner =
        (std::isfinite(displayCornerRadius) && displayCornerRadius >= 0.0) ? displayCornerRadius : 0.0;

    const bool traitsChanged = std::abs(sanitizedScale - state.displayScale) > 1e-4 ||
                               systemDarkMode != state.systemDarkMode || rightToLeft != state.rightToLeft;
    const bool insetsChanged = safeAreaInsets != state.safeAreaInsets;
    const bool cornerChanged = std::abs(sanitizedCorner - state.displayCornerRadius) > 1e-4;

    state.displayScale = sanitizedScale;
    state.systemDarkMode = systemDarkMode;
    state.rightToLeft = rightToLeft;
    state.safeAreaInsets = safeAreaInsets;
    state.displayCornerRadius = sanitizedCorner;

    if (traitsChanged) {
        state.applyTraits();
        state.applyGeometry();
    }
    if (insetsChanged) {
        try {
            state.windowScene->setSafeAreaInsets(safeAreaInsets);
        } catch (const std::exception &error) {
            IPR_REPORT_ERROR(kLogCategory, "Safe area update failed: ", error.what());
        }
    }
    if (cornerChanged && state.pointWidth > 0.0 && state.pointHeight > 0.0) {
        try {
            state.windowScene->setDisplayCorners(
                state.displayCornerRadius, {0.0, 0.0, state.pointWidth, state.pointHeight}
            );
        } catch (const std::exception &error) {
            IPR_REPORT_ERROR(kLogCategory, "Display corner update failed: ", error.what());
        }
    }
    if (traitsChanged || insetsChanged || cornerChanged) {
        state.reportStatusBarStyle();
        state.wake();
    }
}

bool AndroidHost::attachSurface(ANativeWindow *window, int pixelWidth, int pixelHeight) {
    State &state = *state_;
    if (!window || !state.output || !state.device) {
        return false;
    }
    state.pixelWidth = pixelWidth;
    state.pixelHeight = pixelHeight;
    if (!state.output->attachWindow(window)) {
        return false;
    }
    if (pixelWidth > 0 && pixelHeight > 0) {
        state.output->resize(pixelWidth, pixelHeight);
    }
    state.applyGeometry();
    if (state.renderer) {
        const VkFormat surfaceFormat = state.output->format();
        if (surfaceFormat != VK_FORMAT_UNDEFINED && surfaceFormat != state.preparedFormat) {
            state.renderer->prepare(surfaceFormat);
            state.preparedFormat = surfaceFormat;
        }
        state.renderer->setNeedsRedraw();
    }
    state.frameClock.markPaused();
    state.wake();
    return true;
}

void AndroidHost::resizeSurface(int pixelWidth, int pixelHeight) {
    State &state = *state_;
    if (pixelWidth <= 0 || pixelHeight <= 0) {
        return;
    }
    state.pixelWidth = pixelWidth;
    state.pixelHeight = pixelHeight;
    if (state.output && state.output->hasWindow()) {
        state.output->resize(pixelWidth, pixelHeight);
        state.output->refreshSize();
        const VkExtent2D liveExtent = state.output->pixelSize();
        if (liveExtent.width > 0 && liveExtent.height > 0) {
            state.pixelWidth = static_cast<int>(liveExtent.width);
            state.pixelHeight = static_cast<int>(liveExtent.height);
        }
    }
    state.applyGeometry();
    state.wake();
}

void AndroidHost::detachSurface() {
    State &state = *state_;
    cancelAllInput();
    if (state.device) {
        state.device->waitUntilIdle();
    }
    if (state.output && state.output->hasWindow()) {
        state.output->detachWindow();
        IPR_TRACE(kLogCategory, "Surface detached");
    }
}

void AndroidHost::trimMemory() {
    State &state = *state_;
    if (state.renderer) {
        state.renderer->releaseTransientResources();
    }
}

bool AndroidHost::tick(double frameTimeSeconds) {
    State &state = *state_;
    state.frameScheduled = false;
    if (!state.device || !state.renderer || !state.output) {
        return false;
    }

    const double time = (std::isfinite(frameTimeSeconds) && frameTimeSeconds > 0.0) ? frameTimeSeconds
                                                                                    : monotonicTimeSeconds();
    const UpdateInfo updateInfo{time, state.frameClock.targetTimestamp(time)};

    if ((state.frameLogCheckCounter++ & 31u) == 0u) {
        const bool enabled = androidFrameLogEnabled();
        if (enabled != state.frameLogEnabled) {
            state.frameLogEnabled = enabled;
            state.renderer->setRecordsFrameMetrics(enabled);
            state.renderer->setRecordsGPUTimestamps(enabled);
        }
    }
    const bool logFrame = state.frameLogEnabled;
    const double t0 = logFrame ? monotonicTimeSeconds() : 0.0;

    try {
        if (state.output->hasWindow() && state.output->needsSwapchainRecreation()) {
            state.output->refreshSize();
            const VkExtent2D liveExtent = state.output->pixelSize();
            if (liveExtent.width > 0 && liveExtent.height > 0 &&
                (static_cast<int>(liveExtent.width) != state.pixelWidth ||
                 static_cast<int>(liveExtent.height) != state.pixelHeight)) {
                state.pixelWidth = static_cast<int>(liveExtent.width);
                state.pixelHeight = static_cast<int>(liveExtent.height);
                state.applyGeometry();
            }
        }
        const double t1 = logFrame ? monotonicTimeSeconds() : 0.0;
        state.windowScene->update(updateInfo);
        const double t2 = logFrame ? monotonicTimeSeconds() : 0.0;
        for (const auto &window : state.windowScene->windows()) {
            if (window->windowScene() == state.windowScene) {
                window->layoutIfNeeded();
            }
        }
        const double t3 = logFrame ? monotonicTimeSeconds() : 0.0;
        if (state.output->hasWindow() && state.pixelWidth > 0 && state.pixelHeight > 0) {
            if (state.renderer->needsRedraw()) {
                const bool rendered = state.renderer->renderIfNeeded();
                if (logFrame && rendered) {
                    const double t4 = monotonicTimeSeconds();
                    const ipr::FrameMetrics &m = state.renderer->frameMetrics();
                    auto reasonPasses = [&](ipr::RenderPassReason r) -> unsigned long long {
                        return static_cast<unsigned long long>(m.reasons[static_cast<size_t>(r)].passes);
                    };
                    auto reasonMpx = [&](ipr::RenderPassReason r) -> double {
                        return static_cast<double>(m.reasons[static_cast<size_t>(r)].allocatedPixels) * 1e-6;
                    };
                    auto reasonValidMpx = [&](ipr::RenderPassReason r) -> double {
                        return static_cast<double>(m.reasons[static_cast<size_t>(r)].validPixels) * 1e-6;
                    };
                    double totalAllocMpx = 0.0;
                    double totalValidMpx = 0.0;
                    for (size_t i = 0; i < ipr::renderPassReasonCount; ++i) {
                        totalAllocMpx += static_cast<double>(m.reasons[i].allocatedPixels) * 1e-6;
                        totalValidMpx += static_cast<double>(m.reasons[i].validPixels) * 1e-6;
                    }
                    __android_log_print(
                        ANDROID_LOG_INFO,
                        "IPR_ANDROID_FRAME",
                        "seq=%llu tick=%.2f ref=%.2f upd=%.2f lay=%.2f ren=%.2f "
                        "acq=%.2f ana=%.2f res=%.2f atl=%.2f cmp=%.2f fin=%.2f sub=%.2f pres=%.2f "
                        "rp=%llu blt=%llu cp=%llu seg=%llu draws=%llu inst=%llu "
                        "allocMpx=%.2f validMpx=%.2f "
                        "cm=%llu bc=%llu off=%llu poolHit=%llu poolAlloc=%llu poolEv=%llu "
                        "texAlloc=%llu bufAlloc=%llu resMB=%.1f "
                        "R(fin=%llu/%.1f bc=%llu/%.1f flt=%llu/%.1f fld=%llu/%.1f cm=%llu/%.1f cp=%llu/%.1f)",
                        static_cast<unsigned long long>(m.sequence),
                        (t4 - t0) * 1000.0,
                        (t1 - t0) * 1000.0,
                        (t2 - t1) * 1000.0,
                        (t3 - t2) * 1000.0,
                        (t4 - t3) * 1000.0,
                        state.renderer->lastAcquireMS(),
                        m.analysisMS,
                        m.resourcesMS,
                        m.atlasMS,
                        m.composeMS,
                        m.finalEncodeMS,
                        state.renderer->lastSubmitMS(),
                        state.renderer->lastPresentMS(),
                        static_cast<unsigned long long>(m.renderEncoders),
                        static_cast<unsigned long long>(m.blitEncoders),
                        static_cast<unsigned long long>(m.computeEncoders),
                        static_cast<unsigned long long>(m.frameTargetSegments),
                        static_cast<unsigned long long>(m.compositeDrawCalls),
                        static_cast<unsigned long long>(m.compositeInstances),
                        totalAllocMpx,
                        totalValidMpx,
                        static_cast<unsigned long long>(m.cornerMasks),
                        static_cast<unsigned long long>(m.backdropCaptures),
                        static_cast<unsigned long long>(m.offscreenGroups),
                        static_cast<unsigned long long>(m.poolHits),
                        static_cast<unsigned long long>(m.poolAllocations),
                        static_cast<unsigned long long>(m.poolEvictions),
                        static_cast<unsigned long long>(m.textureAllocations),
                        static_cast<unsigned long long>(m.bufferAllocations),
                        static_cast<double>(m.poolResidentBytes) / (1024.0 * 1024.0),
                        reasonPasses(ipr::RenderPassReason::final),
                        reasonMpx(ipr::RenderPassReason::final),
                        reasonPasses(ipr::RenderPassReason::backdrop),
                        reasonMpx(ipr::RenderPassReason::backdrop),
                        reasonPasses(ipr::RenderPassReason::filter),
                        reasonMpx(ipr::RenderPassReason::filter),
                        reasonPasses(ipr::RenderPassReason::field),
                        reasonMpx(ipr::RenderPassReason::field),
                        reasonPasses(ipr::RenderPassReason::cornerMask),
                        reasonMpx(ipr::RenderPassReason::cornerMask),
                        reasonPasses(ipr::RenderPassReason::copy),
                        reasonValidMpx(ipr::RenderPassReason::copy)
                    );
                }
            } else if (state.renderer->hasPendingWork()) {
                state.renderer->pollCompletedWork();
            }
        }
    } catch (const std::exception &error) {
        IPR_REPORT_ERROR(kLogCategory, "Frame tick failed: ", error.what());
    }

    const bool keepRunning =
        state.output->hasWindow() && (state.renderer->needsRedraw() || state.renderer->hasPendingWork() ||
                                      state.windowScene->hasPendingUpdates());
    if (keepRunning) {
        state.frameScheduled = true;
    } else {
        state.frameClock.markPaused();
    }
    return keepRunning;
}

void AndroidHost::pointerEvent(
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

void AndroidHost::hoverEvent(
    ipr::Point locationPoints, bool exited, int modifierBits, double eventTimeSeconds
) {
    State &state = *state_;
    const double timestamp = state.normalizeEventTime(eventTimeSeconds);
    try {
        state.windowScene->dispatchHover({
            locationPoints,
            exited,
            static_cast<uint32_t>(modifierBits),
            timestamp,
        });
    } catch (const std::exception &error) {
        IPR_REPORT_ERROR(kLogCategory, "Hover dispatch failed: ", error.what());
    }
    state.wake();
}

void AndroidHost::scrollWheelEvent(
    ipr::Point locationPoints, ipr::Point deltaPoints, int modifierBits, double eventTimeSeconds
) {
    State &state = *state_;
    const double timestamp = state.normalizeEventTime(eventTimeSeconds);
    try {
        ScrollFrame begin{};
        begin.location = locationPoints;
        begin.delta = {0.0, 0.0};
        begin.phase = InputPhase::Began;
        begin.source = ScrollSource::Mouse;
        begin.hasDigitizerSurface = false;
        begin.modifiers = static_cast<uint32_t>(modifierBits);
        begin.timestamp = timestamp;
        state.windowScene->dispatchScroll(begin);

        ScrollFrame changed = begin;
        changed.delta = deltaPoints;
        changed.phase = InputPhase::Changed;
        state.windowScene->dispatchScroll(changed);

        ScrollFrame end = begin;
        end.phase = InputPhase::Ended;
        state.windowScene->dispatchScroll(end);
    } catch (const std::exception &error) {
        IPR_REPORT_ERROR(kLogCategory, "Scroll dispatch failed: ", error.what());
    }
    state.wake();
}

void AndroidHost::cancelAllInput() {
    State &state = *state_;
    state.contacts.clear();
    state.buttons = EventButtonMask::None;
    if (state.windowScene) {
        try {
            state.windowScene->cancelAllPointers();
        } catch (const std::exception &error) {
            IPR_REPORT_ERROR(kLogCategory, "Cancel pointers failed: ", error.what());
        }
    }
}

bool AndroidHost::handleBackPressed() {
    State &state = *state_;
    if (!state.rootViewController) {
        return false;
    }
    try {
        std::shared_ptr<ViewController> topModal = state.rootViewController;
        while (topModal->presentedViewController()) {
            topModal = topModal->presentedViewController();
        }
        if (topModal != state.rootViewController) {
            if (!topModal->isModalInPresentation() && !topModal->isBeingDismissed() &&
                !topModal->isBeingPresented()) {
                topModal->dismiss(true);
                state.wake();
            }
            return true;
        }

        std::shared_ptr<NavigationController> navigation;
        if (const auto split = std::dynamic_pointer_cast<SplitViewController>(state.rootViewController)) {
            if (split->isCollapsed()) {
                navigation = split->navigationController(SplitViewController::Column::Primary);
            } else {
                navigation = split->navigationController(SplitViewController::Column::Secondary);
            }
        } else {
            navigation = std::dynamic_pointer_cast<NavigationController>(state.rootViewController);
        }

        if (navigation && navigation->viewControllers().size() > 1) {
            if (!navigation->isTransitioning()) {
                (void)navigation->popViewController(true);
                state.wake();
            }
            return true;
        }
    } catch (const std::exception &error) {
        IPR_REPORT_ERROR(kLogCategory, "Back navigation failed: ", error.what());
    }
    return false;
}

} // namespace uiui
