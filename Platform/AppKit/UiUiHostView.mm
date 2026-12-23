//
//  Created by ktiays on 2026/9/19.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#import "Platform/AppKit/include/UiUiHostView.h"
#import <QuartzCore/CAMetalLayer.h>
#import <QuartzCore/CADisplayLink.h>
#import <os/log.h>
#include "Source/Application/Internal/GlobalState.h"
#include "Metal/LayerRenderer.h"
#include "Metal/RenderThread.h"
#include "UiUi/Application/Application.h"
#include "Metal/RenderContext.h"
#include "Rendering/FrameMetrics.h"
#include "Platform/Apple/Presentation/FrameMetricsLog.h"
#include "Platform/Apple/Presentation/LayerOutput.h"
#include "Platform/Apple/Presentation/RenderThreadLayerOutput.h"
#include "Platform/Apple/Presentation/Signposts.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {

using uiui::detail::FrameStatistics;
using uiui::detail::installFrameMetricsHandler;
using uiui::detail::LayerOutput;
using uiui::detail::PresentationLog;
using uiui::detail::RenderThreadLayerOutput;
using uiui::detail::signpostLog;
using uiui::detail::usesMinimumPresentationDuration;
using uiui::detail::usesRenderThread;

void applyOpacityCullThreshold(ipr::metal::LayerRenderer &renderer) {
    if (const char *epsilon = getenv("UIUI_OPACITY_CULL_EPSILON")) {
        // Optional threshold override; the default exact-zero cull preserves spring tails
        // verbatim and only skips invisible layers.
        renderer.setOpacityCullThreshold(atof(epsilon));
    }
}

// Reads the Liquid Glass slider of macOS 27's settings, clear (0) to tinted (1), from AppKit's private
// NSGlassTintAmount default; no public API gives it. The default is missing on earlier systems.
void refreshGlassTintAmount() {
    using uiui::detail::GlobalState;
    double amount = GlobalState::defaultGlassTintAmount;
    const id value = [NSUserDefaults.standardUserDefaults objectForKey:@"NSGlassTintAmount"];
    // A launch argument sets the default as a string.
    if ([value isKindOfClass:NSNumber.class] || [value isKindOfClass:NSString.class]) {
        amount = [value doubleValue];
    }
    if (!(amount >= 0 && amount <= 1)) {
        amount = GlobalState::defaultGlassTintAmount;
    }
    GlobalState::shared().setGlassTintAmount(amount);
}

// Follows the amount for every host view of the process: now, and when the app becomes active, as the
// slider may have moved in System Settings.
void installGlassTintBridge() {
    static dispatch_once_t once;
    dispatch_once(&once, ^{
      [NSNotificationCenter.defaultCenter addObserverForName:NSApplicationDidBecomeActiveNotification
                                                      object:nil
                                                       queue:NSOperationQueue.mainQueue
                                                  usingBlock:^(NSNotification *) {
                                                    refreshGlassTintAmount();
                                                  }];
      refreshGlassTintAmount();
    });
}

uint32_t modifiers(NSEventModifierFlags flags) {
    uint32_t result = 0;
    if (flags & NSEventModifierFlagShift) {
        result |= uiui::Shift;
    }
    if (flags & NSEventModifierFlagControl) {
        result |= uiui::ControlModifier;
    }
    if (flags & NSEventModifierFlagOption) {
        result |= uiui::Option;
    }
    if (flags & NSEventModifierFlagCommand) {
        result |= uiui::Command;
    }
    if (flags & NSEventModifierFlagCapsLock) {
        result |= uiui::CapsLock;
    }
    return result;
}

// AppKit's gesture phase as the HID phase UIKit's scroll and transform events read: MayBegin (fingers rest
// on the trackpad), Began, Changed (and Stationary), Ended, Cancelled; None for an unphased event.
uiui::InputPhase phase(NSEventPhase value) {
    if (value & NSEventPhaseCancelled) {
        return uiui::InputPhase::Cancelled;
    }
    if (value & NSEventPhaseEnded) {
        return uiui::InputPhase::Ended;
    }
    if (value & NSEventPhaseBegan) {
        return uiui::InputPhase::Began;
    }
    if (value & NSEventPhaseMayBegin) {
        return uiui::InputPhase::MayBegin;
    }
    if (value & (NSEventPhaseChanged | NSEventPhaseStationary)) {
        return uiui::InputPhase::Changed;
    }
    return uiui::InputPhase::None;
}

constexpr double pointsPerWheelLine = 10;

// An unphased scroll sequence (a mouse wheel, or an old device's precise deltas) ends once no scroll has
// come for this long, a UiUi choice: AppKit reports no end for it, and UIKit's scroll events need one.
constexpr NSTimeInterval unphasedScrollPause = 0.12;

uiui::Key keyForEvent(NSEvent *event) {
    switch (event.keyCode) {
        case 53:
            return uiui::Key::Escape;
        case 36:
            return uiui::Key::Return;
        case 49:
            return uiui::Key::Space;
        case 48:
            return uiui::Key::Tab;
        case 123:
            return uiui::Key::Left;
        case 124:
            return uiui::Key::Right;
        case 125:
            return uiui::Key::Down;
        case 126:
            return uiui::Key::Up;
        case 51:
            return uiui::Key::Delete;
        default:
            return uiui::Key::Unknown;
    }
}

} // namespace

@interface UiUiDisplayLinkTarget : NSObject
@property(nonatomic, weak) UiUiHostView *view;
- (void)displayLinkDidFire:(CADisplayLink *)link;
@end

@interface UiUiHostView ()
- (void)displayLinkDidFire:(CADisplayLink *)link;
- (void)_frameDidComplete;
- (void)_drawableDidBecomeReady;
- (void)_wakeDisplayLink;
- (void)_setDisplayLinkPaused:(BOOL)paused;
- (void)_updateFrameRatePreference;
- (BOOL)_needsRedraw;
- (void)_updateRenderThreadSuspension;
@end

@implementation UiUiDisplayLinkTarget

- (void)displayLinkDidFire:(CADisplayLink *)link {
    [self.view displayLinkDidFire:link];
}

@end

@implementation UiUiHostView {
    id<MTLDevice> _device;
    std::shared_ptr<uiui::View> _root;
    std::shared_ptr<uiui::WindowScene> _windowScene;
    std::shared_ptr<uiui::Window> _contentWindow;
    std::shared_ptr<uiui::EventDispatcher> _dispatcher;
    std::unique_ptr<ipr::metal::LayerRenderer> _renderer;
    std::shared_ptr<LayerOutput> _output;
    // Set instead of the renderer and its output under UIUI_RENDER_THREAD=1.
    std::unique_ptr<ipr::metal::RenderThread> _renderThread;
    std::shared_ptr<RenderThreadLayerOutput> _threadOutput;
    std::shared_ptr<FrameStatistics> _statistics;
    std::shared_ptr<PresentationLog> _presentationLog;
    CADisplayLink *_displayLink;
    dispatch_source_t _memoryPressure;
    NSTrackingArea *_trackingArea;
    uint64_t _nextPointer;
    uint64_t _mousePointer;
    uint32_t _buttons;
    // Whether the mouse press in progress is delivered as a touch (UiUi design).
    BOOL _mouseSimulatesTouch;
    BOOL _cancelsInputOnDeactivation;
    BOOL _prefersMaximumRefreshRate;
    double _fixedFrameInterval;
    std::shared_ptr<double> _fixedClock;
    // The unphased scroll sequence in progress, whose end the pause timer sends.
    BOOL _unphasedScrolling;
    uiui::ScrollFrame _lastUnphasedScroll;
    // Whether fingers rest on the trackpad in a phased scroll (MayBegin, Began or Changed), which tracks the
    // pointer as a pressed button does.
    BOOL _scrollTracking;
    BOOL _drawsPointer;
}

- (instancetype)initWithFrame:(NSRect)frame rootView:(std::shared_ptr<uiui::View>)root {
    return [self _initWithFrame:frame rootView:std::move(root) rootViewController:nullptr];
}

- (instancetype)initWithFrame:(NSRect)frame
           rootViewController:(std::shared_ptr<uiui::ViewController>)controller {
    return [self _initWithFrame:frame rootView:nullptr rootViewController:std::move(controller)];
}

- (instancetype)_initWithFrame:(NSRect)frame
                      rootView:(std::shared_ptr<uiui::View>)root
            rootViewController:(std::shared_ptr<uiui::ViewController>)controller {
    self = [super initWithFrame:frame];
    if (self) {
        _cancelsInputOnDeactivation = YES;
        _windowScene = std::make_shared<uiui::WindowScene>();
        // The host's layer is opaque: what no window covers shows black, and backdrops capture that
        // black (see the UIKit host).
        _windowScene->layer()->setBackgroundColor({0, 0, 0, 1});
        // Event handling measures time with the clock touches and display links share.
        _windowScene->setMediaTimeSource([] { return CACurrentMediaTime(); });
        // The scene's content asks for the drawn pointer (WindowScene::setPrefersDrawnPointer); the mouse
        // always hovers, so the view draws it whenever asked.
        __weak UiUiHostView *pointerOwner = self;
        _windowScene->setDrawnPointerRequestHandler([pointerOwner](bool prefers) {
            pointerOwner.drawsPointer = prefers;
        });
        if (const char *interval = getenv("UIUI_FIXED_FRAME_INTERVAL")) {
            // Measurement only: each display link tick advances the clock by this many seconds
            // whenever it fires, so a playback's states depend on the tick count alone and two
            // runs render the same frames (compared with IPR_FRAME_DIGEST=1). Animations run
            // slower than real time when ticks are missed.
            _fixedFrameInterval = atof(interval);
        }
        if (_fixedFrameInterval > 0) {
            // A common epoch also keeps animation-time subtraction identical across runs.
            _fixedClock = std::make_shared<double>(1.0);
            _windowScene->setMediaTimeSource([clock = _fixedClock] { return *clock; });
        }
        installGlassTintBridge();
        _contentWindow = std::make_shared<uiui::Window>();
        if (controller) {
            _contentWindow->setRootViewController(controller);
            _root = controller->view();
        } else {
            _root = std::move(root);
            _contentWindow->addSubview(_root);
        }
        _windowScene->addWindow(_contentWindow);
        [self _updateTraitCollection];
        _contentWindow->makeKeyAndVisible();
        _dispatcher = _contentWindow->eventDispatcher();
        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        if (!device) {
            return nil;
        }
        _device = device;
        self.wantsLayer = YES;
        auto layer = [self.layer isKindOfClass:CAMetalLayer.class] ? (CAMetalLayer *)self.layer : nil;
        layer.device = device;
        // Springs run at 60 Hz by default; the panel maximum costs proportionally more CPU and
        // GPU for the same trajectory end states. UIUI_MAX_REFRESH=1 restores the maximum.
        _prefersMaximumRefreshRate = getenv("UIUI_MAX_REFRESH") != nullptr;
        if (getenv("UIUI_FRAME_STATS")) {
            _statistics = std::make_shared<FrameStatistics>();
            _statistics->device = device;
        }
        __weak UiUiHostView *weakSelf = self;
        if (usesRenderThread()) {
            _threadOutput = std::make_shared<RenderThreadLayerOutput>(layer, _statistics);
            auto output = std::static_pointer_cast<ipr::metal::RenderOutput>(_threadOutput);
            auto samples = _statistics ? _statistics->completedFrames : nullptr;
            _renderThread = std::make_unique<ipr::metal::RenderThread>(
                device, [output, samples](ipr::metal::LayerRenderer &renderer) {
                    applyOpacityCullThreshold(renderer);
                    installFrameMetricsHandler(renderer, samples, false);
                    renderer.setOutput(output);
                }
            );
            if (PresentationLog::isEnabled()) {
                _presentationLog = std::make_shared<PresentationLog>();
            }
            ipr::metal::RenderThread *thread = _renderThread.get();
            const auto drawnCommitVersion = [thread] { return thread->appliedCommitVersion(); };
            _threadOutput->setWaker(_renderThread->waker());
            if (_presentationLog) {
                _threadOutput->setPresentationLog(_presentationLog, drawnCommitVersion);
            }
            _renderThread->setCommitRequestHandler([weakSelf] {
                UiUiHostView *view = weakSelf;
                if (view) {
                    view.needsDisplay = YES;
                    [view _wakeDisplayLink];
                }
            });
            _renderThread->setNotificationHandler([weakSelf] {
                // Render thread: the preparation states it found reach the model on the main thread.
                dispatch_async(dispatch_get_main_queue(), ^{
                  UiUiHostView *view = weakSelf;
                  if (view && view->_renderThread) {
                      view->_renderThread->processNotifications();
                  }
                });
            });
            _renderThread->setLayer(_windowScene->layer());
        } else {
            _renderer = std::make_unique<ipr::metal::LayerRenderer>(device);
            _output = std::make_shared<LayerOutput>(layer);
            if (_statistics) {
                _output->setStatistics(_statistics);
            }
            if (PresentationLog::isEnabled()) {
                _presentationLog = std::make_shared<PresentationLog>();
                _output->setPresentationLog(_presentationLog);
            }
            applyOpacityCullThreshold(*_renderer);
            installFrameMetricsHandler(
                *_renderer, _statistics ? _statistics->completedFrames : nullptr, false
            );
            _renderer->setOutput(_output);
            _renderer->setLayer(_windowScene->layer());
            _renderer->setRedrawHandler([weakSelf] {
                // The host display callback advances animations independently of invalidation.
                UiUiHostView *view = weakSelf;
                if (view) {
                    view.needsDisplay = YES;
                    [view _wakeDisplayLink];
                }
            });
            _renderer->setFrameCompletionHandler([weakSelf] {
                // Arbitrary thread: the renderer's state is only touched on the main thread.
                dispatch_async(dispatch_get_main_queue(), ^{
                  UiUiHostView *view = weakSelf;
                  if (view) {
                      [view _frameDidComplete];
                  }
                });
            });
        }
        [NSNotificationCenter.defaultCenter addObserver:self
                                               selector:@selector(_cancelForNotification:)
                                                   name:NSApplicationDidResignActiveNotification
                                                 object:nil];
        // Under memory pressure the renderer drops its transient pool, raster cache and decoded
        // image textures between frames and redraws from the model.
        _memoryPressure = dispatch_source_create(
            DISPATCH_SOURCE_TYPE_MEMORYPRESSURE,
            0,
            DISPATCH_MEMORYPRESSURE_WARN | DISPATCH_MEMORYPRESSURE_CRITICAL,
            dispatch_get_main_queue()
        );
        dispatch_source_set_event_handler(_memoryPressure, ^{
          UiUiHostView *view = weakSelf;
          if (view) {
              os_signpost_event_emit(
                  signpostLog(),
                  OS_SIGNPOST_ID_EXCLUSIVE,
                  "Memory Warning",
                  "footprint=%llu",
                  (unsigned long long)FrameStatistics::physicalFootprint()
              );
              [view releaseTransientResources];
          }
        });
        dispatch_resume(_memoryPressure);
        [self _updateSize];
    }
    return self;
}

- (void)releaseTransientResources {
    if (_renderThread) {
        _renderThread->perform([](ipr::metal::LayerRenderer &renderer) {
            renderer.releaseTransientResources();
        });
        return;
    }
    if (!_renderer) {
        return;
    }
    _renderer->releaseTransientResources();
    [self _wakeDisplayLink];
}

// Whether a frame is due: in render-thread mode, whether the model changed since the last commit.
- (BOOL)_needsRedraw {
    if (_renderThread) {
        return _renderThread->needsCommit();
    }
    return _renderer && _renderer->needsRedraw();
}

// A render thread encodes nothing while the view is hidden or has no window; it still applies
// commits and completes its frames.
- (void)_updateRenderThreadSuspension {
    if (!_renderThread) {
        return;
    }
    const BOOL visible = self.window && !self.hiddenOrHasHiddenAncestor;
    _renderThread->setSuspended(!visible);
    if (!visible) {
        _threadOutput->discard();
    }
}

- (CALayer *)makeBackingLayer {
    CAMetalLayer *layer = [CAMetalLayer layer];
    layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
    // Keep framebufferOnly enabled by default so Apple GPUs retain framebuffer-only optimizations;
    // set UIUI_SAMPLEABLE_DRAWABLE=1 to let backdrops sample the drawable directly.
    layer.framebufferOnly = getenv("UIUI_SAMPLEABLE_DRAWABLE") == nullptr;
    layer.opaque = YES;
    layer.presentsWithTransaction = NO;
    return layer;
}

- (BOOL)isFlipped {
    return YES;
}

- (BOOL)acceptsFirstResponder {
    return YES;
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    return YES;
}

- (BOOL)wantsUpdateLayer {
    return YES;
}

- (void)updateLayer {
    [self renderIfNeeded];
}

- (std::shared_ptr<uiui::View>)rootView {
    return _root;
}

- (id<MTLDevice>)device {
    return _device;
}

- (std::shared_ptr<uiui::WindowScene>)windowScene {
    return _windowScene;
}

- (std::shared_ptr<uiui::Window>)contentWindow {
    return _contentWindow;
}

- (std::shared_ptr<uiui::EventDispatcher>)eventDispatcher {
    return _dispatcher;
}

- (NSUInteger)presentedFrameCount {
    if (_threadOutput) {
        return _threadOutput->presentedFrames();
    }
    return _output ? _output->presentedFrames_ : 0;
}

- (void)viewWillMoveToWindow:(NSWindow *)window {
    [self cancelInput];
    if (_output) {
        _output->discard();
    }
    if (_renderThread && !window) {
        _renderThread->setSuspended(true);
        _threadOutput->discard();
    }
    [_displayLink invalidate];
    _displayLink = nil;
    if (_presentationLog) {
        _presentationLog->closeInterval();
    }
    if (self.window) {
        [NSNotificationCenter.defaultCenter removeObserver:self
                                                      name:NSWindowDidResignKeyNotification
                                                    object:self.window];
    }
    [super viewWillMoveToWindow:window];
}

- (void)viewDidMoveToWindow {
    [super viewDidMoveToWindow];
    if (self.window) {
        self.window.acceptsMouseMovedEvents = YES;
        [NSNotificationCenter.defaultCenter addObserver:self
                                               selector:@selector(_cancelForNotification:)
                                                   name:NSWindowDidResignKeyNotification
                                                 object:self.window];
        UiUiDisplayLinkTarget *target = [UiUiDisplayLinkTarget new];
        target.view = self;
        _displayLink = [self displayLinkWithTarget:target selector:@selector(displayLinkDidFire:)];
        [self _updateFrameRatePreference];
        [_displayLink addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
        if (_presentationLog) {
            _presentationLog->openInterval();
        }
        [self _updateSize];
    }
    [self _updateRenderThreadSuspension];
}

- (void)viewDidHide {
    [super viewDidHide];
    if (_output) {
        _output->discard();
    }
    [self _updateRenderThreadSuspension];
}

- (void)viewDidUnhide {
    [super viewDidUnhide];
    [self _updateRenderThreadSuspension];
    [self _wakeDisplayLink];
}

- (void)dealloc {
    if (_memoryPressure) {
        dispatch_source_cancel(_memoryPressure);
    }
    [_displayLink invalidate];
    [NSNotificationCenter.defaultCenter removeObserver:self];
    // Waits for the render thread to finish its frame, drain the frames in flight and destroy
    // its renderer.
    _renderThread.reset();
    if (_threadOutput) {
        _threadOutput->discard();
    }
    if (_renderer) {
        _renderer->setFrameCompletionHandler({});
        _renderer->setRedrawHandler({});
        _renderer->setOutput(nullptr);
    }
    if (_output) {
        _output->discard();
    }
}

- (void)_frameDidComplete {
    if (!_renderer) {
        return;
    }
    // Outcomes are applied even while hidden or idle; only rendering depends on visibility.
    _renderer->processCompletedFrames();
    if (_renderer->needsRedraw()) {
        [self _wakeDisplayLink];
        [self renderIfNeeded];
    }
}

// The link runs only while something can change: it pauses after a tick that finds no pending
// redraw and no pending update, and every source of change wakes it again.
- (void)_wakeDisplayLink {
    if (_displayLink.paused) {
        [self _setDisplayLinkPaused:NO];
    }
}

// Every pause and resume goes through here so the presentation log's update-required intervals
// follow the host's state, including while the main thread is blocked and no tick arrives.
- (void)_setDisplayLinkPaused:(BOOL)paused {
    _displayLink.paused = paused;
    if (!_presentationLog) {
        return;
    }
    if (paused) {
        _presentationLog->closeInterval();
    } else {
        _presentationLog->openInterval();
    }
}

- (BOOL)isDisplayLinkPaused {
    return _displayLink == nil || _displayLink.paused;
}

- (void)_updateFrameRatePreference {
    if (!_displayLink || !self.window) {
        return;
    }
    const float maximum = std::max<NSInteger>(1, self.window.screen.maximumFramesPerSecond);
    if (_windowScene) {
        _windowScene->setMaximumFramesPerSecond(static_cast<int>(maximum));
    }
    // Pointer tracking (a pressed button, or fingers scrolling on the trackpad) keeps the panel maximum so
    // drags stay latency-free and the content follows every trackpad event; animations that run on their
    // own prefer 60 Hz unless the host asked for the maximum.
    const bool tracking = _buttons || _scrollTracking;
    const float preferred = (_prefersMaximumRefreshRate || tracking) ? maximum : std::min<float>(60, maximum);
    if (_presentationLog) {
        using Preference = PresentationLog::RefreshPreference;
        _presentationLog->setRefreshPreference(
            tracking ? Preference::pointer
                     : (_prefersMaximumRefreshRate ? Preference::maximum : Preference::spring60),
            preferred
        );
    }
    if (usesMinimumPresentationDuration()) {
        // One refresh of the preferred rate between presented drawables (a measurement switch).
        const double minimumDuration = 1.0 / preferred;
        if (_output) {
            _output->setMinimumPresentationDuration(minimumDuration);
        }
        if (_threadOutput) {
            _threadOutput->setMinimumPresentationDuration(minimumDuration);
        }
    }
    const CAFrameRateRange range =
        CAFrameRateRangeMake(std::min<float>(preferred, maximum), maximum, preferred);
    if (_displayLink.preferredFrameRateRange.minimum != range.minimum ||
        _displayLink.preferredFrameRateRange.maximum != range.maximum ||
        _displayLink.preferredFrameRateRange.preferred != range.preferred) {
        _displayLink.preferredFrameRateRange = range;
    }
}

// The drawable arrived. Render now if a frame is due, keep it for the next tick while updates are
// still pending, and release it otherwise so the layer's pool is not starved while idle.
- (void)_drawableDidBecomeReady {
    if (!_renderer || !_output) {
        return;
    }
    if (!self.window || self.hiddenOrHasHiddenAncestor) {
        _output->discard();
        return;
    }
    if (_renderer->needsRedraw() && _renderer->canSubmitFrame()) {
        [self renderIfNeeded];
        return;
    }
    if (_windowScene->hasPendingUpdates()) {
        return;
    }
    _output->discard();
}

- (void)_cancelForNotification:(NSNotification *)notification {
    if (_cancelsInputOnDeactivation) {
        [self cancelInput];
    }
}

- (BOOL)cancelsInputOnDeactivation {
    return _cancelsInputOnDeactivation;
}

- (void)setCancelsInputOnDeactivation:(BOOL)cancels {
    _cancelsInputOnDeactivation = cancels;
}

- (void)cancelInput {
    _buttons = 0;
    _scrollTracking = NO;
    if (_windowScene) {
        _windowScene->cancelAllPointers();
    }
}

- (BOOL)resignFirstResponder {
    [self cancelInput];
    return [super resignFirstResponder];
}

- (void)setFrameSize:(NSSize)size {
    [super setFrameSize:size];
    [self _updateSize];
}

- (void)viewDidChangeBackingProperties {
    [super viewDidChangeBackingProperties];
    [self _updateSize];
}

- (void)viewDidChangeEffectiveAppearance {
    [super viewDidChangeEffectiveAppearance];
    [self _updateTraitCollection];
}

// The scene's traits follow the view's effective appearance, which includes the increased
// contrast setting, and its window's backing scale.
- (void)_updateTraitCollection {
    if (!_windowScene) {
        return;
    }
    NSAppearanceName name = [self.effectiveAppearance bestMatchFromAppearancesWithNames:@[
        NSAppearanceNameAqua,
        NSAppearanceNameDarkAqua,
        NSAppearanceNameAccessibilityHighContrastAqua,
        NSAppearanceNameAccessibilityHighContrastDarkAqua
    ]];
    const BOOL dark = [name isEqualToString:NSAppearanceNameDarkAqua] ||
                      [name isEqualToString:NSAppearanceNameAccessibilityHighContrastDarkAqua];
    const BOOL highContrast = [name isEqualToString:NSAppearanceNameAccessibilityHighContrastAqua] ||
                              [name isEqualToString:NSAppearanceNameAccessibilityHighContrastDarkAqua];
    const double scale = self.window.backingScaleFactor ?: NSScreen.mainScreen.backingScaleFactor;
    uiui::TraitCollection traits;
    traits.userInterfaceStyle = dark ? uiui::UserInterfaceStyle::Dark : uiui::UserInterfaceStyle::Light;
    traits.userInterfaceLevel = uiui::UserInterfaceLevel::Base;
    traits.accessibilityContrast =
        highContrast ? uiui::AccessibilityContrast::High : uiui::AccessibilityContrast::Normal;
    traits.displayScale = scale > 0 ? scale : 1;
    // A Mac window is regular in both dimensions and has no Dynamic Type setting.
    traits.horizontalSizeClass = uiui::UserInterfaceSizeClass::Regular;
    traits.verticalSizeClass = uiui::UserInterfaceSizeClass::Regular;
    traits.userInterfaceIdiom = uiui::UserInterfaceIdiom::Mac;
    traits.preferredContentSizeCategory = uiui::ContentSizeCategory::Large;
    traits.legibilityWeight = uiui::LegibilityWeight::Regular;
    traits.layoutDirection = self.userInterfaceLayoutDirection == NSUserInterfaceLayoutDirectionRightToLeft
                                 ? uiui::TraitEnvironmentLayoutDirection::RightToLeft
                                 : uiui::TraitEnvironmentLayoutDirection::LeftToRight;
    try {
        // UiUi's application-wide direction is NSApp's, as UIKit's is UIApplication's. This host's scene
        // stands for UIKit's most active window scene, the base fallback environment: views created
        // outside a window start with its traits.
        uiui::Application::setUserInterfaceLayoutDirection(
            NSApp.userInterfaceLayoutDirection == NSUserInterfaceLayoutDirectionRightToLeft
                ? uiui::UserInterfaceLayoutDirection::RightToLeft
                : uiui::UserInterfaceLayoutDirection::LeftToRight
        );
        uiui::Application::setBaseFallbackTraitCollection(traits);
        _windowScene->setTraitCollection(traits);
    } catch (const std::exception &error) {
        os_log_error(OS_LOG_DEFAULT, "UiUi trait update failed: %{public}s", error.what());
        return;
    }
    if (_renderer || _renderThread) {
        [self _wakeDisplayLink];
    }
}

- (void)_updateSize {
    if ((!_renderer && !_renderThread) || !_root) {
        return;
    }
    [self _updateTraitCollection];
    const double scale = self.window.backingScaleFactor ?: NSScreen.mainScreen.backingScaleFactor;
    self.layer.contentsScale = scale > 0 ? scale : 1;
    const double renderScale = self.layer.contentsScale;
    if (_renderThread) {
        _renderThread->perform([renderScale](ipr::metal::LayerRenderer &renderer) {
            renderer.setRenderScale(renderScale);
        });
    } else {
        _renderer->setRenderScale(renderScale);
    }
    const ipr::Rect bounds{
        0, 0, std::max(0.0, self.bounds.size.width), std::max(0.0, self.bounds.size.height)
    };
    _root->setFrame(bounds);
    _contentWindow->setFrame(bounds);
    _windowScene->setBounds(bounds);
    if (_renderer) {
        _renderer->setNeedsRedraw();
    }
    [self _wakeDisplayLink];
}

- (void)displayLinkDidFire:(CADisplayLink *)link {
    if (!self.window || self.hiddenOrHasHiddenAncestor) {
        return;
    }
    [self _updateFrameRatePreference];
    os_signpost_interval_begin(
        signpostLog(),
        OS_SIGNPOST_ID_EXCLUSIVE,
        "Tick",
        "timestamp=%.6f target=%.6f buttons=%u",
        link.timestamp,
        link.targetTimestamp,
        (unsigned)_buttons
    );
    const double tickStart = _statistics ? CACurrentMediaTime() : 0;
    if (_statistics) {
        ++_statistics->ticks;
        if (_statistics->lastTickEnd > 0) {
            _statistics->maxGapSeconds =
                std::max(_statistics->maxGapSeconds, tickStart - _statistics->lastTickEnd);
        }
    }
    if (_renderThread) {
        _renderThread->processNotifications();
    } else {
        _renderer->processCompletedFrames();
    }
    if (_presentationLog) {
        _presentationLog->beginUpdate(
            PresentationLog::UpdateKind::tick,
            link.timestamp,
            link.targetTimestamp,
            [self _needsRedraw] || _windowScene->hasPendingUpdates()
        );
    }
    try {
        os_signpost_interval_begin(signpostLog(), OS_SIGNPOST_ID_EXCLUSIVE, "Update");
        if (_fixedClock) {
            *_fixedClock += _fixedFrameInterval;
            _windowScene->update(uiui::UpdateInfo{*_fixedClock, *_fixedClock + _fixedFrameInterval});
        } else {
            _windowScene->update(uiui::UpdateInfo{link.timestamp, link.targetTimestamp});
        }
        os_signpost_interval_end(signpostLog(), OS_SIGNPOST_ID_EXCLUSIVE, "Update");
        if (_statistics) {
            _statistics->updateSeconds += CACurrentMediaTime() - tickStart;
        }
        [self renderIfNeeded];
    } catch (const std::exception &error) {
        os_log_error(OS_LOG_DEFAULT, "UiUi display update failed: %{public}s", error.what());
    }
    // Nothing pending and nothing requested: stop ticking until an event, a redraw request, a
    // frame completion or a resize wakes the link. Frames in flight complete through their own
    // callback.
    if (![self _needsRedraw] && !_windowScene->hasPendingUpdates()) {
        [self _setDisplayLinkPaused:YES];
        if (_threadOutput) {
            _threadOutput->releaseHeldDrawable();
        }
        if (_statistics) {
            ++_statistics->pausedTicks;
        }
    }
    if (_statistics) {
        const double tickEnd = CACurrentMediaTime();
        const double duration = tickEnd - tickStart;
        _statistics->maxTickSeconds = std::max(_statistics->maxTickSeconds, duration);
        if (duration > 0.033) {
            ++_statistics->ticksOver33;
        }
        _statistics->lastTickEnd = tickEnd;
        _statistics->flushIfDue(tickEnd);
    }
    os_signpost_interval_end(signpostLog(), OS_SIGNPOST_ID_EXCLUSIVE, "Tick");
}

- (void)renderIfNeeded {
    if ((!_renderer && !_renderThread) || !self.window || self.hiddenOrHasHiddenAncestor ||
        NSIsEmptyRect(self.bounds)) {
        return;
    }
    // Input callbacks and asynchronous drawable delivery can render between display-link
    // updates. Complete deferred layout before inspecting invalidation or submitting layers.
    os_signpost_interval_begin(signpostLog(), OS_SIGNPOST_ID_EXCLUSIVE, "Layout");
    try {
        const auto windows = _windowScene->windows();
        for (const auto &window : windows) {
            if (window->windowScene() == _windowScene) {
                window->layoutIfNeeded();
            }
        }
    } catch (const std::exception &error) {
        os_signpost_interval_end(signpostLog(), OS_SIGNPOST_ID_EXCLUSIVE, "Layout");
        os_log_error(OS_LOG_DEFAULT, "UiUi layout failed: %{public}s", error.what());
        return;
    }
    os_signpost_interval_end(signpostLog(), OS_SIGNPOST_ID_EXCLUSIVE, "Layout");
    if (_renderThread) {
        // The render thread draws; this thread only posts what changed. `renderMs` is the time
        // spent building the commit.
        if (!_renderThread->needsCommit()) {
            if (_statistics) {
                ++_statistics->skippedNoRedraw;
            }
            if (_presentationLog) {
                _presentationLog->skip(PresentationLog::SkipReason::noRedraw);
            }
            return;
        }
        const double commitStart = _statistics ? CACurrentMediaTime() : 0;
        os_signpost_interval_begin(signpostLog(), OS_SIGNPOST_ID_EXCLUSIVE, "Commit");
        uint64_t version = 0;
        try {
            version = _renderThread->commitIfNeeded();
            if (_presentationLog) {
                _presentationLog->noteCommit(version);
            }
        } catch (const std::exception &error) {
            os_log_error(OS_LOG_DEFAULT, "UiUi commit failed: %{public}s", error.what());
        }
        os_signpost_interval_end(signpostLog(), OS_SIGNPOST_ID_EXCLUSIVE, "Commit", "version=%llu", version);
        if (_statistics) {
            _statistics->renderSeconds += CACurrentMediaTime() - commitStart;
        }
        return;
    }
    if (!_renderer->needsRedraw()) {
        if (_statistics) {
            ++_statistics->skippedNoRedraw;
        }
        if (_presentationLog) {
            _presentationLog->skip(PresentationLog::SkipReason::noRedraw);
        }
        if (!_windowScene->hasPendingUpdates()) {
            // A drawable kept for an animation that ended goes back to the pool.
            _output->discard();
        }
        return;
    }
    if (!_renderer->canSubmitFrame()) {
        // Frames in flight are at the limit: do not acquire a drawable that would wait for a slot.
        os_signpost_event_emit(signpostLog(), OS_SIGNPOST_ID_EXCLUSIVE, "Frame Deferred", "reason=inFlight");
        if (_statistics) {
            ++_statistics->deferredInFlight;
        }
        if (_presentationLog) {
            _presentationLog->skip(PresentationLog::SkipReason::inFlight);
        }
        return;
    }
    const auto size = _windowScene->layer()->bounds().size;
    const CGSize pixels = CGSizeMake(
        std::ceil(size.width * self.layer.contentsScale), std::ceil(size.height * self.layer.contentsScale)
    );
    __weak UiUiHostView *weakSelf = self;
    const auto ready = [weakSelf] {
        UiUiHostView *view = weakSelf;
        if (view) {
            [view _drawableDidBecomeReady];
        }
    };
    if (!_output->prepare(pixels, ready)) {
        os_signpost_event_emit(
            signpostLog(), OS_SIGNPOST_ID_EXCLUSIVE, "Frame Deferred", "reason=noDrawable"
        );
        if (_statistics) {
            ++_statistics->deferredNoDrawable;
        }
        if (_presentationLog) {
            _presentationLog->skip(PresentationLog::SkipReason::noDrawable);
        }
        return;
    }
    const double renderStart = _statistics ? CACurrentMediaTime() : 0;
    os_signpost_interval_begin(signpostLog(), OS_SIGNPOST_ID_EXCLUSIVE, "Render");
    try {
        _renderer->renderIfNeeded();
    } catch (const std::exception &error) {
        os_log_error(OS_LOG_DEFAULT, "UiUi frame failed: %{public}s", error.what());
    }
    os_signpost_interval_end(signpostLog(), OS_SIGNPOST_ID_EXCLUSIVE, "Render");
    if (_statistics) {
        _statistics->renderSeconds += CACurrentMediaTime() - renderStart;
    }
    // Request the next drawable while an animation continues so the next tick finds it ready.
    if (_windowScene->hasPendingUpdates() && _renderer->canSubmitFrame()) {
        _output->prepare(pixels, ready);
    }
}

// UiUi design: while UiUi draws the pointer (WindowScene::setDrawsPointer), the view's cursor rectangle
// shows an invisible cursor, so the system cursor is hidden over the view and only the drawn pointer shows.
// Cursor rectangles keep the cursor hidden however the mouse moves, which +[NSCursor
// setHiddenUntilMouseMoves:] does not.
+ (NSCursor *)_invisibleCursor {
    static NSCursor *cursor = [] {
        NSImage *image = [[NSImage alloc] initWithSize:NSMakeSize(1, 1)];
        [image lockFocus];
        [NSColor.clearColor set];
        NSRectFill(NSMakeRect(0, 0, 1, 1));
        [image unlockFocus];
        return [[NSCursor alloc] initWithImage:image hotSpot:NSZeroPoint];
    }();
    return cursor;
}

- (BOOL)drawsPointer {
    return _drawsPointer;
}

- (void)setDrawsPointer:(BOOL)drawsPointer {
    if (_drawsPointer == drawsPointer) {
        return;
    }
    _drawsPointer = drawsPointer;
    _windowScene->setDrawsPointer(drawsPointer);
    [self.window invalidateCursorRectsForView:self];
    [self _wakeDisplayLink];
}

- (void)resetCursorRects {
    [super resetCursorRects];
    if (_drawsPointer) {
        [self addCursorRect:self.visibleRect cursor:[UiUiHostView _invisibleCursor]];
    }
}

- (void)updateTrackingAreas {
    [super updateTrackingAreas];
    if (_trackingArea) {
        [self removeTrackingArea:_trackingArea];
    }
    _trackingArea =
        [[NSTrackingArea alloc] initWithRect:NSZeroRect
                                     options:NSTrackingMouseEnteredAndExited | NSTrackingMouseMoved |
                                             NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect
                                       owner:self
                                    userInfo:nil];
    [self addTrackingArea:_trackingArea];
}

- (ipr::Point)_location:(NSEvent *)event {
    NSPoint point = [self convertPoint:event.locationInWindow fromView:nil];
    return {point.x, point.y};
}

- (void)_pointer:(NSEvent *)event down:(BOOL)down up:(BOOL)up {
    [self _wakeDisplayLink];
    const uint32_t button = uint32_t(1) << std::min<NSInteger>(event.buttonNumber, 31);
    uiui::PointerPhase pointerPhase = uiui::PointerPhase::Moved;
    if (down) {
        [self.window makeFirstResponder:self];
        if (!_buttons) {
            _mousePointer = ++_nextPointer;
            pointerPhase = uiui::PointerPhase::Began;
            // UiUi design: while UiUi does not draw the pointer, a primary-button press is a touch, so
            // click-and-drag scrolls and drags as a finger does; other buttons stay pointer presses.
            _mouseSimulatesTouch = !_drawsPointer && event.buttonNumber == 0;
        }
        _buttons |= button;
    } else if (up) {
        if (!_buttons) {
            return;
        }
        _buttons &= ~button;
        if (!_buttons) {
            pointerPhase = uiui::PointerPhase::Ended;
        }
    } else if (!_buttons) {
        return;
    }
    os_signpost_event_emit(
        signpostLog(),
        OS_SIGNPOST_ID_EXCLUSIVE,
        "Pointer",
        "pointer=%llu phase=%{public}s timestamp=%.6f",
        (unsigned long long)_mousePointer,
        uiui::detail::pointerPhaseName(pointerPhase),
        event.timestamp
    );
    if (_presentationLog) {
        // A mouse event renders its effect at once, outside a display-link tick.
        _presentationLog->noteInput(event.timestamp);
        _presentationLog->beginUpdate(
            PresentationLog::UpdateKind::input,
            _displayLink.timestamp,
            _displayLink.targetTimestamp,
            [self _needsRedraw] || _windowScene->hasPendingUpdates()
        );
    }
    // The mouse is one contact: each mouse event is a digitizer frame of that contact alone.
    uiui::TouchContact contact;
    contact.identifier = _mousePointer;
    contact.phase = pointerPhase;
    contact.location = [self _location:event];
    contact.kind = _mouseSimulatesTouch ? uiui::PointerKind::Touch : uiui::PointerKind::Mouse;
    contact.pressure = event.pressure;
    if (!_mouseSimulatesTouch) {
        contact.pathIndex = 0;
    }
    // _buttons keeps bit n for NSEvent button number n, which is UIKit's button number n + 1. A press
    // simulating a touch carries no buttons.
    _windowScene->sendEvent(
        uiui::TouchesFrame{
            event.timestamp,
            {contact},
            static_cast<uiui::EventButtonMask>(_mouseSimulatesTouch ? 0 : _buttons),
            static_cast<uiui::KeyModifierFlags>(modifiers(event.modifierFlags))
        }
    );
    [self renderIfNeeded];
}

- (void)mouseDown:(NSEvent *)event {
    [self _pointer:event down:YES up:NO];
}

- (void)mouseDragged:(NSEvent *)event {
    [self _pointer:event down:NO up:NO];
}

- (void)mouseUp:(NSEvent *)event {
    [self _pointer:event down:NO up:YES];
    [self _resumeHover:event];
}

// A mouse whose button is released hovers again where it is, as a pointer hovers once its touch ends: the
// pointer interactions ask for their regions there, after the control that ended the touch updated (a
// segmented control's new selection), without waiting for the mouse to move.
- (void)_resumeHover:(NSEvent *)event {
    if (NSEvent.pressedMouseButtons != 0) {
        return;
    }
    _windowScene->dispatchHover(
        {[self _location:event], false, modifiers(event.modifierFlags), event.timestamp}
    );
}

- (void)rightMouseDown:(NSEvent *)event {
    [self _pointer:event down:YES up:NO];
}

- (void)rightMouseDragged:(NSEvent *)event {
    [self _pointer:event down:NO up:NO];
}

- (void)rightMouseUp:(NSEvent *)event {
    [self _pointer:event down:NO up:YES];
    [self _resumeHover:event];
}

- (void)otherMouseDown:(NSEvent *)event {
    [self _pointer:event down:YES up:NO];
}

- (void)otherMouseDragged:(NSEvent *)event {
    [self _pointer:event down:NO up:NO];
}

- (void)otherMouseUp:(NSEvent *)event {
    [self _pointer:event down:NO up:YES];
    [self _resumeHover:event];
}

// A scroll becomes the window's scroll event (UIScrollEvent). A precise scroll is continuous, a trackpad's
// (AppKit does not say which precise device it is); a wheel's is discrete, a low-resolution mouse without
// a touch surface. The fingers' phases pass through, MayBegin included. Events with a momentum phase are
// dropped: UIKit follows no system momentum, and its scroll view decelerates by itself from the drag's
// velocity. An unphased sequence begins with its first event, changes with the next ones and ends after a
// pause (unphasedScrollPause).
- (void)scrollWheel:(NSEvent *)event {
    [self _wakeDisplayLink];
    if (event.momentumPhase != NSEventPhaseNone) {
        return;
    }
    const bool precise = event.hasPreciseScrollingDeltas;
    const double scale = precise ? 1 : pointsPerWheelLine;
    uiui::ScrollFrame frame;
    frame.location = [self _location:event];
    frame.delta = {event.scrollingDeltaX * scale, event.scrollingDeltaY * scale};
    frame.timestamp = event.timestamp;
    frame.source = precise ? uiui::ScrollSource::Trackpad : uiui::ScrollSource::Mouse;
    frame.hasDigitizerSurface = precise;
    frame.directionInvertedFromDevice = event.isDirectionInvertedFromDevice;
    frame.modifiers = modifiers(event.modifierFlags);
    frame.phase = phase(event.phase);
    const BOOL scrollTracking = frame.phase == uiui::InputPhase::MayBegin ||
                                frame.phase == uiui::InputPhase::Began ||
                                frame.phase == uiui::InputPhase::Changed;
    if (scrollTracking != _scrollTracking) {
        _scrollTracking = scrollTracking;
        [self _updateFrameRatePreference];
    }
    if (frame.phase == uiui::InputPhase::None) {
        [NSObject cancelPreviousPerformRequestsWithTarget:self
                                                 selector:@selector(_endUnphasedScroll)
                                                   object:nil];
        frame.phase = _unphasedScrolling ? uiui::InputPhase::Changed : uiui::InputPhase::Began;
        _unphasedScrolling = YES;
        _lastUnphasedScroll = frame;
        [self performSelector:@selector(_endUnphasedScroll) withObject:nil afterDelay:unphasedScrollPause];
    } else if (_unphasedScrolling) {
        [NSObject cancelPreviousPerformRequestsWithTarget:self
                                                 selector:@selector(_endUnphasedScroll)
                                                   object:nil];
        [self _endUnphasedScroll];
    }
    _windowScene->dispatchScroll(frame);
}

- (void)_endUnphasedScroll {
    if (!_unphasedScrolling) {
        return;
    }
    _unphasedScrolling = NO;
    [self _wakeDisplayLink];
    auto end = _lastUnphasedScroll;
    end.delta = {};
    end.nonAcceleratedDelta.reset();
    end.phase = uiui::InputPhase::Ended;
    end.timestamp = NSProcessInfo.processInfo.systemUptime;
    _windowScene->dispatchScroll(end);
}

- (void)mouseMoved:(NSEvent *)event {
    [self _wakeDisplayLink];
    _windowScene->dispatchHover(
        {[self _location:event], false, modifiers(event.modifierFlags), event.timestamp}
    );
}

- (void)mouseEntered:(NSEvent *)event {
    [self mouseMoved:event];
}

- (void)mouseExited:(NSEvent *)event {
    [self _wakeDisplayLink];
    _windowScene->dispatchHover(
        {[self _location:event], true, modifiers(event.modifierFlags), event.timestamp}
    );
}

- (void)keyDown:(NSEvent *)event {
    [self _wakeDisplayLink];
    if (keyForEvent(event) == uiui::Key::Escape) {
        [self cancelInput];
    }
    if (!_windowScene->dispatchKey(
            {keyForEvent(event),
             true,
             bool(event.isARepeat),
             modifiers(event.modifierFlags),
             event.characters.UTF8String ?: ""}
        )) {
        [super keyDown:event];
    }
}

- (void)keyUp:(NSEvent *)event {
    [self _wakeDisplayLink];
    if (!_windowScene->dispatchKey(
            {keyForEvent(event),
             false,
             false,
             modifiers(event.modifierFlags),
             event.characters.UTF8String ?: ""}
        )) {
        [super keyUp:event];
    }
}

// A trackpad pinch becomes the scale component of the window's transform event (UITransformEvent), whose
// accumulated value AppKit's magnification adds to.
- (void)magnifyWithEvent:(NSEvent *)event {
    [self _wakeDisplayLink];
    uiui::TransformFrame frame;
    frame.location = [self _location:event];
    frame.timestamp = event.timestamp;
    frame.scalePhase = phase(event.phase);
    frame.scaleDelta = event.magnification;
    frame.modifiers = modifiers(event.modifierFlags);
    _windowScene->dispatchTransform(frame);
}

// A trackpad rotation becomes the rotation component, in radians, counterclockwise positive as AppKit's
// degrees are.
- (void)rotateWithEvent:(NSEvent *)event {
    [self _wakeDisplayLink];
    uiui::TransformFrame frame;
    frame.location = [self _location:event];
    frame.timestamp = event.timestamp;
    frame.rotationPhase = phase(event.phase);
    frame.rotationDelta = event.rotation * M_PI / 180.0;
    frame.modifiers = modifiers(event.modifierFlags);
    _windowScene->dispatchTransform(frame);
}

@end
