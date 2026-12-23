//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#import "Platform/UIKit/include/UiUiHostView.h"
#import <QuartzCore/CAMetalLayer.h>
#import <dlfcn.h>
#import <objc/message.h>
#import <os/log.h>
#include "Platform/Apple/Presentation/FrameMetricsLog.h"
#include "Platform/Apple/Presentation/LayerOutput.h"
#include "Platform/Apple/Presentation/RenderThreadLayerOutput.h"
#include "Platform/Apple/Presentation/Signposts.h"
#include "Platform/UIKit/Internal/TouchFrameBuilder.h"
#include "Platform/UIKit/Internal/UIKitFeedbackPerformer.h"
#include "Metal/LayerRenderer.h"
#include "Metal/RenderThread.h"
#include "Source/Application/Internal/GlobalState.h"
#include "UiUi/Application/Application.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

using uiui::detail::FrameStatistics;
using uiui::detail::installFrameMetricsHandler;
using uiui::detail::LayerOutput;
using uiui::detail::PresentationLog;
using uiui::detail::RenderThreadLayerOutput;
using uiui::detail::signpostLog;
using uiui::detail::usesMinimumPresentationDuration;
using uiui::detail::usesRenderThread;

namespace {
uiui::UserInterfaceSizeClass sizeClass(UIUserInterfaceSizeClass sizeClass) {
    switch (sizeClass) {
        case UIUserInterfaceSizeClassCompact:
            return uiui::UserInterfaceSizeClass::Compact;
        case UIUserInterfaceSizeClassRegular:
            return uiui::UserInterfaceSizeClass::Regular;
        default:
            return uiui::UserInterfaceSizeClass::Unspecified;
    }
}

// Reads the Liquid Glass slider of iOS 27's settings, clear (0) to tinted (1), from UIKit's private
// UIViewGlassGetTintAmount; no public API gives it. The function is missing on earlier systems.
void refreshGlassTintAmount() {
    using uiui::detail::GlobalState;
    using GetTintAmount = NSNumber *(*)(void);
    static const auto getTintAmount =
        reinterpret_cast<GetTintAmount>(dlsym(RTLD_DEFAULT, "UIViewGlassGetTintAmount"));
    NSNumber *const value = getTintAmount ? getTintAmount() : nil;
    double amount = value ? value.doubleValue : GlobalState::defaultGlassTintAmount;
    if (!(amount >= 0 && amount <= 1)) {
        amount = GlobalState::defaultGlassTintAmount;
    }
    GlobalState::shared().setGlassTintAmount(amount);
}

// Follows the amount for every host view of the process.
void installGlassTintBridge() {
    static dispatch_once_t once;
    dispatch_once(&once, ^{
      const auto name = static_cast<NSString * __unsafe_unretained *>(
          dlsym(RTLD_DEFAULT, "UIViewGlassTintAmountDidChangeNotification")
      );
      if (name && *name) {
          [NSNotificationCenter.defaultCenter addObserverForName:*name
                                                          object:nil
                                                           queue:NSOperationQueue.mainQueue
                                                      usingBlock:^(NSNotification *) {
                                                        refreshGlassTintAmount();
                                                      }];
      }
      // Besides the first value, this call is what makes UIKit post the notification: until the first
      // UIViewGlassGetTintAmount, UIKit doesn't listen for the system's changes in an app without native
      // glass.
      refreshGlassTintAmount();
    });
}

uiui::ContentSizeCategory contentSizeCategory(UIContentSizeCategory category) {
    using uiui::ContentSizeCategory;
    static NSDictionary<UIContentSizeCategory, NSNumber *> *categories = @{
        UIContentSizeCategoryExtraSmall : @(int(ContentSizeCategory::ExtraSmall)),
        UIContentSizeCategorySmall : @(int(ContentSizeCategory::Small)),
        UIContentSizeCategoryMedium : @(int(ContentSizeCategory::Medium)),
        UIContentSizeCategoryLarge : @(int(ContentSizeCategory::Large)),
        UIContentSizeCategoryExtraLarge : @(int(ContentSizeCategory::ExtraLarge)),
        UIContentSizeCategoryExtraExtraLarge : @(int(ContentSizeCategory::ExtraExtraLarge)),
        UIContentSizeCategoryExtraExtraExtraLarge : @(int(ContentSizeCategory::ExtraExtraExtraLarge)),
        UIContentSizeCategoryAccessibilityMedium : @(int(ContentSizeCategory::AccessibilityMedium)),
        UIContentSizeCategoryAccessibilityLarge : @(int(ContentSizeCategory::AccessibilityLarge)),
        UIContentSizeCategoryAccessibilityExtraLarge : @(int(ContentSizeCategory::AccessibilityExtraLarge)),
        UIContentSizeCategoryAccessibilityExtraExtraLarge :
            @(int(ContentSizeCategory::AccessibilityExtraExtraLarge)),
        UIContentSizeCategoryAccessibilityExtraExtraExtraLarge :
            @(int(ContentSizeCategory::AccessibilityExtraExtraExtraLarge)),
    };
    NSNumber *value = category ? categories[category] : nil;
    return value ? ContentSizeCategory(value.intValue) : ContentSizeCategory::Unspecified;
}

// UIKeyModifierFlags as UiUi's KeyModifierFlags.
uiui::KeyModifierFlags keyModifierFlags(UIKeyModifierFlags flags) {
    auto modifierFlags = uiui::KeyModifierFlags::None;
    if (flags & UIKeyModifierAlphaShift) {
        modifierFlags = modifierFlags | uiui::KeyModifierFlags::AlphaShift;
    }
    if (flags & UIKeyModifierShift) {
        modifierFlags = modifierFlags | uiui::KeyModifierFlags::Shift;
    }
    if (flags & UIKeyModifierControl) {
        modifierFlags = modifierFlags | uiui::KeyModifierFlags::Control;
    }
    if (flags & UIKeyModifierAlternate) {
        modifierFlags = modifierFlags | uiui::KeyModifierFlags::Alternate;
    }
    if (flags & UIKeyModifierCommand) {
        modifierFlags = modifierFlags | uiui::KeyModifierFlags::Command;
    }
    if (flags & UIKeyModifierNumericPad) {
        modifierFlags = modifierFlags | uiui::KeyModifierFlags::NumericPad;
    }
    return modifierFlags;
}

// UITouchType as UiUi's touch type: a pointer's touch (UITouchTypeIndirectPointer, delivered with
// UIApplicationSupportsIndirectInputEvents) is IndirectPointer, a pencil Pen, and any other a direct
// touch.
uiui::PointerKind pointerKind(UITouchType type) {
    switch (type) {
        case UITouchTypeIndirectPointer:
            return uiui::PointerKind::IndirectPointer;
        case UITouchTypePencil:
            return uiui::PointerKind::Pen;
        default:
            return uiui::PointerKind::Touch;
    }
}

// A UIKit recognizer's state as the HID phase of the input it reports.
uiui::InputPhase inputPhase(UIGestureRecognizerState state) {
    switch (state) {
        case UIGestureRecognizerStateBegan:
            return uiui::InputPhase::Began;
        case UIGestureRecognizerStateChanged:
            return uiui::InputPhase::Changed;
        case UIGestureRecognizerStateEnded:
            return uiui::InputPhase::Ended;
        case UIGestureRecognizerStateCancelled:
        case UIGestureRecognizerStateFailed:
            return uiui::InputPhase::Cancelled;
        default:
            return uiui::InputPhase::None;
    }
}

double transformScaleValueForScale(double scale) {
    if (!(scale > 0)) {
        return 0;
    }
    if (scale >= 1) {
        return scale - 1;
    }
    return -std::pow((1 / scale - 1) / 1.9, 1 / 1.1);
}
} // namespace

@interface UiUiDisplayLinkTarget : NSObject
@property(nonatomic, weak) UiUiHostView *view;
- (void)displayLinkDidFire:(CADisplayLink *)link;
@end

@interface UiUiHostView () <UIGestureRecognizerDelegate, UIPointerInteractionDelegate>
- (void)displayLinkDidFire:(CADisplayLink *)link;
- (void)_wakeDisplayLink;
- (void)_setDisplayLinkPaused:(BOOL)paused;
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
    double _renderScale;
    BOOL _renderThreadSuspended;
    std::shared_ptr<FrameStatistics> _statistics;
    std::shared_ptr<PresentationLog> _presentationLog;
    CADisplayLink *_displayLink;
    // The contacts UIKit has delivered to this view, turned into digitizer frames.
    uiui::detail::TouchFrameBuilder _touchFrames;
    BOOL _prefersMaximumRefreshRate;
    double _fixedFrameInterval;
    std::shared_ptr<double> _fixedClock;
    // The host view's recognizers of indirect scrolls and transforms, and what they last reported.
    UIPanGestureRecognizer *_discreteScrollRecognizer;
    UIPanGestureRecognizer *_continuousScrollRecognizer;
    UIPinchGestureRecognizer *_pinchRecognizer;
    UIRotationGestureRecognizer *_rotationRecognizer;
    CGPoint _lastScrollTranslation;
    double _lastTransformScaleValue;
    double _lastTransformRotation;
    std::optional<CGPoint> _pointerLocation;
    // UiUi design: while UiUi draws the pointer, a pointer interaction of the host view hides the system's.
    BOOL _drawsPointer;
    UIPointerInteraction *_hiddenPointerInteraction API_AVAILABLE(ios(13.4));
    BOOL _prefersPointerLocked;
}

+ (Class)layerClass {
    return CAMetalLayer.class;
}

- (instancetype)initWithFrame:(CGRect)frame rootView:(std::shared_ptr<uiui::View>)root {
    return [self _initWithFrame:frame rootView:std::move(root) rootViewController:nullptr];
}

- (instancetype)initWithFrame:(CGRect)frame
           rootViewController:(std::shared_ptr<uiui::ViewController>)controller {
    return [self _initWithFrame:frame rootView:nullptr rootViewController:std::move(controller)];
}

- (instancetype)_initWithFrame:(CGRect)frame
                      rootView:(std::shared_ptr<uiui::View>)root
            rootViewController:(std::shared_ptr<uiui::ViewController>)controller {
    self = [super initWithFrame:frame];
    if (self) {
        _cancelsInputOnDeactivation = YES;
        self.multipleTouchEnabled = YES;
        // The pointer's hover reaches UiUi's hover event through a hover recognizer of the host view.
        [self
            addGestureRecognizer:[[UIHoverGestureRecognizer alloc] initWithTarget:self
                                                                           action:@selector(_handleHover:)]];
        [self _addIndirectInputRecognizers];
        self.opaque = YES;
        [UiUiHostView _updateApplicationLayoutDirection];
        _windowScene = std::make_shared<uiui::WindowScene>();
        // The host is opaque: what no window covers shows black, as the display does behind a UIKit
        // window without a background. Backdrops capture that black, as a CABackdropLayer does
        // (the navigation transition's capture behind a translucent page reads black live).
        _windowScene->layer()->setBackgroundColor({0, 0, 0, 1});
        // Event handling measures time with the clock touches and display links share.
        _windowScene->setMediaTimeSource([] { return CACurrentMediaTime(); });
        // UiUi's feedback generators play through UIKit's: those in this scene for this view, those
        // in no scene as UIKit's generators made without a view.
        _windowScene->setFeedbackPerformerProvider(uiui::detail::makeUIKitFeedbackPerformerProvider(self));
        if (!uiui::Application::feedbackPerformerProvider()) {
            uiui::Application::setFeedbackPerformerProvider(
                uiui::detail::makeUIKitFeedbackPerformerProvider(nil)
            );
        }
        if (const char *interval = getenv("UIUI_FIXED_FRAME_INTERVAL")) {
            // Measurement only, as on the AppKit host: each display link tick advances the clock by
            // this many seconds, so a scene's states depend on the tick count alone and two runs
            // render the same frames (compared with IPR_FRAME_DIGEST=1).
            _fixedFrameInterval = atof(interval);
        }
        if (_fixedFrameInterval > 0) {
            // A fixed epoch also makes floating-point animation arithmetic repeatable.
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
        [self _updateSafeAreaInsets];
        __weak UiUiHostView *statusBarOwner = self;
        _windowScene->setStatusBarAppearanceHandler([statusBarOwner] {
            // The view controller that owns this view reads preferredStatusBarStyle again.
            for (UIResponder *responder = statusBarOwner; responder; responder = responder.nextResponder) {
                if ([responder isKindOfClass:UIViewController.class]) {
                    [(UIViewController *)responder setNeedsStatusBarAppearanceUpdate];
                    break;
                }
            }
        });
        __weak UiUiHostView *homeIndicatorOwner = self;
        _windowScene->setHomeIndicatorAutoHiddenHandler([homeIndicatorOwner] {
            for (UIResponder *responder = homeIndicatorOwner; responder;
                 responder = responder.nextResponder) {
                if ([responder isKindOfClass:UIViewController.class]) {
                    [(UIViewController *)responder setNeedsUpdateOfHomeIndicatorAutoHidden];
                    break;
                }
            }
        });
        _contentWindow->makeKeyAndVisible();
        _dispatcher = _contentWindow->eventDispatcher();
        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        if (!device) {
            return nil;
        }
        _device = device;
        auto layer = [self.layer isKindOfClass:CAMetalLayer.class] ? (CAMetalLayer *)self.layer : nil;
        layer.device = device;
        layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
        // UIUI_SAMPLEABLE_DRAWABLE=1 is a measurement toggle, as on the AppKit host; frame digests
        // (IPR_FRAME_DIGEST=1) read the drawable and need it.
        layer.framebufferOnly = getenv("UIUI_SAMPLEABLE_DRAWABLE") == nullptr;
        self.layer.opaque = YES;
        // As on the AppKit host: animations that run on their own prefer 60 Hz, touches get the
        // screen's maximum, and UIUI_MAX_REFRESH=1 always requests the maximum.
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
                    installFrameMetricsHandler(renderer, samples, true);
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
            // Nothing is encoded until the view can render.
            _renderThread->setSuspended(true);
            _renderThreadSuspended = YES;
        } else {
            _output = std::make_shared<LayerOutput>(layer);
            if (_statistics) {
                _output->setStatistics(_statistics);
            }
            if (PresentationLog::isEnabled()) {
                _presentationLog = std::make_shared<PresentationLog>();
                _output->setPresentationLog(_presentationLog);
            }
            _renderer = std::make_unique<ipr::metal::LayerRenderer>(device);
            _renderer->setOutput(_output);
            _renderer->setLayer(_windowScene->layer());
            installFrameMetricsHandler(
                *_renderer, _statistics ? _statistics->completedFrames : nullptr, true
            );
            _renderer->setRedrawHandler([weakSelf] {
                // A paused display link resumes for any change that needs a frame.
                UiUiHostView *view = weakSelf;
                if (view) {
                    [view _wakeDisplayLink];
                }
            });
            _renderer->setFrameCompletionHandler([weakSelf] {
                dispatch_async(dispatch_get_main_queue(), ^{
                  UiUiHostView *view = weakSelf;
                  if (view && view->_renderer) {
                      view->_renderer->processCompletedFrames();
                      [view renderIfNeeded];
                  }
                });
            });
        }
        NSNotificationCenter *center = NSNotificationCenter.defaultCenter;
        [center addObserver:self
                   selector:@selector(_sceneWillDeactivate:)
                       name:UISceneWillDeactivateNotification
                     object:nil];
        [center addObserver:self
                   selector:@selector(_sceneDidActivate:)
                       name:UISceneDidActivateNotification
                     object:nil];
        [center addObserver:self
                   selector:@selector(_memoryWarning:)
                       name:UIApplicationDidReceiveMemoryWarningNotification
                     object:nil];
        // The scene's pointer lock reaches UiUi's hover events (WindowScene::setPointerLocked); UiUi's
        // requests (WindowScene::setPrefersPointerLocked) reach the view controller through
        // pointerLockPreferenceDidChange, whose prefersPointerLocked UIKit reads.
        if (@available(iOS 14.0, *)) {
            [center addObserver:self
                       selector:@selector(_pointerLockStateDidChange:)
                           name:UIPointerLockStateDidChangeNotification
                         object:nil];
        }
        // The scene's content asks for the drawn pointer (WindowScene::setPrefersDrawnPointer).
        __weak UiUiHostView *pointerOwner = self;
        _windowScene->setDrawnPointerRequestHandler([pointerOwner](bool prefers) {
            pointerOwner.drawsPointer = prefers;
        });
        __weak UiUiHostView *lockOwner = self;
        _windowScene->setPointerLockRequestHandler([lockOwner](bool prefers) {
            UiUiHostView *owner = lockOwner;
            if (!owner) {
                return;
            }
            owner->_prefersPointerLocked = prefers;
            if (owner.pointerLockPreferenceDidChange) {
                owner.pointerLockPreferenceDidChange();
            }
        });
        if (@available(iOS 17.0, *)) {
            [self registerForTraitChanges:@[
                UITraitUserInterfaceStyle.class,
                UITraitAccessibilityContrast.class,
                UITraitUserInterfaceLevel.class,
                UITraitDisplayScale.class,
                UITraitHorizontalSizeClass.class,
                UITraitVerticalSizeClass.class,
                UITraitPreferredContentSizeCategory.class,
                UITraitLegibilityWeight.class,
                UITraitLayoutDirection.class
            ]
                               withAction:@selector(_updateTraitCollection)];
        }
    }
    return self;
}

// Before iOS 17 this deprecated callback is the only trait change notification.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

- (void)traitCollectionDidChange:(UITraitCollection *)previousTraitCollection {
    [super traitCollectionDidChange:previousTraitCollection];
    if (@available(iOS 17.0, *)) {
        return;
    }
    [self _updateTraitCollection];
}

#pragma clang diagnostic pop

// UIApplication.userInterfaceLayoutDirection, which UiUi's application-wide direction mirrors.
+ (void)_updateApplicationLayoutDirection {
    uiui::Application::setUserInterfaceLayoutDirection(
        UIApplication.sharedApplication.userInterfaceLayoutDirection ==
                UIUserInterfaceLayoutDirectionRightToLeft
            ? uiui::UserInterfaceLayoutDirection::RightToLeft
            : uiui::UserInterfaceLayoutDirection::LeftToRight
    );
}

// The scene's traits are this view's: the system appearance and contrast, the level of the
// presentation it is in, its screen's scale, its size classes, the device idiom and the preferred
// text size.
- (void)_updateTraitCollection {
    if (!_windowScene) {
        return;
    }
    UITraitCollection *native = self.traitCollection;
    uiui::TraitCollection traits;
    switch (native.userInterfaceStyle) {
        case UIUserInterfaceStyleLight:
            traits.userInterfaceStyle = uiui::UserInterfaceStyle::Light;
            break;
        case UIUserInterfaceStyleDark:
            traits.userInterfaceStyle = uiui::UserInterfaceStyle::Dark;
            break;
        default:
            break;
    }
    switch (native.userInterfaceLevel) {
        case UIUserInterfaceLevelBase:
            traits.userInterfaceLevel = uiui::UserInterfaceLevel::Base;
            break;
        case UIUserInterfaceLevelElevated:
            traits.userInterfaceLevel = uiui::UserInterfaceLevel::Elevated;
            break;
        default:
            break;
    }
    switch (native.accessibilityContrast) {
        case UIAccessibilityContrastNormal:
            traits.accessibilityContrast = uiui::AccessibilityContrast::Normal;
            break;
        case UIAccessibilityContrastHigh:
            traits.accessibilityContrast = uiui::AccessibilityContrast::High;
            break;
        default:
            break;
    }
    traits.displayScale = native.displayScale > 0 ? native.displayScale : 0;
    traits.horizontalSizeClass = sizeClass(native.horizontalSizeClass);
    traits.verticalSizeClass = sizeClass(native.verticalSizeClass);
    switch (native.userInterfaceIdiom) {
        case UIUserInterfaceIdiomPhone:
            traits.userInterfaceIdiom = uiui::UserInterfaceIdiom::Phone;
            break;
        case UIUserInterfaceIdiomPad:
            traits.userInterfaceIdiom = uiui::UserInterfaceIdiom::Pad;
            break;
        case UIUserInterfaceIdiomMac:
            traits.userInterfaceIdiom = uiui::UserInterfaceIdiom::Mac;
            break;
        default:
            break;
    }
    traits.preferredContentSizeCategory = contentSizeCategory(native.preferredContentSizeCategory);
    switch (native.legibilityWeight) {
        case UILegibilityWeightRegular:
            traits.legibilityWeight = uiui::LegibilityWeight::Regular;
            break;
        case UILegibilityWeightBold:
            traits.legibilityWeight = uiui::LegibilityWeight::Bold;
            break;
        default:
            break;
    }
    UITraitEnvironmentLayoutDirection direction = native.layoutDirection;
    if (direction == UITraitEnvironmentLayoutDirectionUnspecified) {
        direction = UIApplication.sharedApplication.userInterfaceLayoutDirection ==
                            UIUserInterfaceLayoutDirectionRightToLeft
                        ? UITraitEnvironmentLayoutDirectionRightToLeft
                        : UITraitEnvironmentLayoutDirectionLeftToRight;
    }
    traits.layoutDirection = direction == UITraitEnvironmentLayoutDirectionRightToLeft
                                 ? uiui::TraitEnvironmentLayoutDirection::RightToLeft
                                 : uiui::TraitEnvironmentLayoutDirection::LeftToRight;
    try {
        // This host's scene stands for UIKit's most active window scene, the base fallback environment:
        // views created outside a window start with its traits.
        [UiUiHostView _updateApplicationLayoutDirection];
        uiui::Application::setBaseFallbackTraitCollection(traits);
        _windowScene->setTraitCollection(traits);
    } catch (const std::exception &error) {
        os_log_error(OS_LOG_DEFAULT, "UiUi trait update failed: %{public}s", error.what());
        return;
    }
    [self _wakeDisplayLink];
}

- (void)safeAreaInsetsDidChange {
    [super safeAreaInsetsDidChange];
    [self _updateSafeAreaInsets];
}

// The scene's safe area is this view's: the status bar, sensor housing and home indicator it
// lies under.
- (void)_updateSafeAreaInsets {
    if (!_windowScene) {
        return;
    }
    const UIEdgeInsets insets = self.safeAreaInsets;
    _windowScene->setSafeAreaInsets({insets.top, insets.left, insets.bottom, insets.right});
    [self _wakeDisplayLink];
}

// The display's rounded corners, which transition cards and other container-concentric corners follow:
// UIScreen's private _displayCornerRadius, and where this view lies on the screen.
- (void)_updateDisplayCorners {
    UIScreen *screen = self.window.windowScene.screen;
    if (!_windowScene || !screen) {
        return;
    }
    double radius = 0;
    SEL selector = NSSelectorFromString(@"_displayCornerRadius");
    if ([screen respondsToSelector:selector]) {
        radius = ((double (*)(id, SEL))[screen methodForSelector:selector])(screen, selector);
    }
    const CGRect display = [screen.coordinateSpace convertRect:screen.bounds toCoordinateSpace:self];
    try {
        _windowScene->setDisplayCorners(
            std::isfinite(radius) && radius > 0 ? radius : 0,
            {display.origin.x, display.origin.y, display.size.width, display.size.height}
        );
    } catch (const std::exception &error) {
        os_log_error(OS_LOG_DEFAULT, "UiUi display corner update failed: %{public}s", error.what());
    }
}

- (UIStatusBarStyle)preferredStatusBarStyle {
    switch (_windowScene ? _windowScene->preferredStatusBarStyle() : uiui::StatusBarStyle::Default) {
        case uiui::StatusBarStyle::Default:
            return UIStatusBarStyleDefault;
        case uiui::StatusBarStyle::LightContent:
            return UIStatusBarStyleLightContent;
        case uiui::StatusBarStyle::DarkContent:
            return UIStatusBarStyleDarkContent;
    }
    return UIStatusBarStyleDefault;
}

- (BOOL)prefersHomeIndicatorAutoHidden {
    return _windowScene && _windowScene->prefersHomeIndicatorAutoHidden();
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

- (BOOL)_canRender {
    if (!self.window || self.window.windowScene.activationState != UISceneActivationStateForegroundActive) {
        return NO;
    }
    for (UIView *view = self; view; view = view.superview) {
        if (view.hidden || view.alpha == 0) {
            return NO;
        }
    }
    return YES;
}

static void UiUiSetScrollToTopRegistration(UIWindow *window, UIView *view, BOOL registered) {
    const SEL selector =
        NSSelectorFromString(registered ? @"_registerScrollToTopView:" : @"_unregisterScrollToTopView:");
    if (window && [window respondsToSelector:selector]) {
        ((void (*)(id, SEL, id))objc_msgSend)(window, selector, view);
    }
}

- (BOOL)isScrollEnabled {
    return YES;
}

- (void)_scrollToTopFromTouchAtScreenLocation:(CGPoint)location resultHandler:(void (^)(BOOL))resultHandler {
    BOOL scrolled = NO;
    const auto window = _windowScene ? (_windowScene->keyWindow() ?: _contentWindow) : nullptr;
    if (window && self.window) {
        const CGPoint point = [self convertPoint:[self.window convertPoint:location fromWindow:nil]
                                        fromView:self.window];
        try {
            scrolled = window->scrollToTopViewsUnderScreenPointIfNecessary({point.x, point.y});
        } catch (const std::exception &error) {
            os_log_error(OS_LOG_DEFAULT, "UiUi scroll to top failed: %{public}s", error.what());
        }
        [self _wakeDisplayLink];
    }
    if (resultHandler) {
        resultHandler(scrolled);
    }
}

- (void)willMoveToWindow:(UIWindow *)window {
    UiUiSetScrollToTopRegistration(self.window, self, NO);
    [self cancelInput];
    [_displayLink invalidate];
    _displayLink = nil;
    if (_presentationLog) {
        _presentationLog->closeInterval();
    }
    if (_output) {
        _output->discard();
    }
    if (_renderThread && !window) {
        _renderThread->setSuspended(true);
        _renderThreadSuspended = YES;
        _threadOutput->discard();
    }
    [super willMoveToWindow:window];
}

- (void)didMoveToWindow {
    [super didMoveToWindow];
    [self _updateTraitCollection];
    [self _updatePointerLockState];
    UiUiSetScrollToTopRegistration(self.window, self, YES);
    if (self.window) {
        UiUiDisplayLinkTarget *target = [UiUiDisplayLinkTarget new];
        target.view = self;
        _displayLink = [CADisplayLink displayLinkWithTarget:target selector:@selector(displayLinkDidFire:)];
        [self _updateFrameRatePreference];
        [self _setDisplayLinkPaused:![self _canRender]];
        [_displayLink addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
        [self setNeedsLayout];
    }
    [self _updateRenderThreadSuspension];
}

// Whether a frame is due: in render-thread mode, whether the model changed since the last commit.
- (BOOL)_needsRedraw {
    if (_renderThread) {
        return _renderThread->needsCommit();
    }
    return _renderer && _renderer->needsRedraw();
}

// A render thread encodes nothing while the view cannot render (no window, a scene that is not
// foreground active, or a hidden or transparent ancestor); it still applies commits and completes
// its frames.
- (void)_updateRenderThreadSuspension {
    if (!_renderThread) {
        return;
    }
    const BOOL suspended = ![self _canRender];
    if (suspended == _renderThreadSuspended) {
        return;
    }
    _renderThreadSuspended = suspended;
    _renderThread->setSuspended(suspended);
    if (suspended) {
        _threadOutput->discard();
    }
}

- (void)_sceneWillDeactivate:(NSNotification *)notification {
    if (notification.object != self.window.windowScene) {
        return;
    }
    os_signpost_event_emit(signpostLog(), OS_SIGNPOST_ID_EXCLUSIVE, "Scene Deactivation");
    if (self.cancelsInputOnDeactivation) {
        [self cancelInput];
    }
    // A backgrounded scene keeps no transient GPU memory; the next activation redraws.
    [self releaseTransientResources];
    [self _setDisplayLinkPaused:YES];
    if (_output) {
        _output->discard();
    }
    if (_renderThread) {
        _renderThread->setSuspended(true);
        _renderThreadSuspended = YES;
        _threadOutput->discard();
    }
}

- (void)_memoryWarning:(NSNotification *)notification {
    os_signpost_event_emit(
        signpostLog(),
        OS_SIGNPOST_ID_EXCLUSIVE,
        "Memory Warning",
        "footprint=%llu",
        (unsigned long long)FrameStatistics::physicalFootprint()
    );
    [self releaseTransientResources];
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

- (void)_updateFrameRatePreference {
    if (!_displayLink || !self.window) {
        return;
    }
    const float maximum = std::max<NSInteger>(1, self.window.screen.maximumFramesPerSecond);
    if (_windowScene) {
        _windowScene->setMaximumFramesPerSecond(static_cast<int>(maximum));
    }
    // Touch tracking keeps the screen's maximum so drags stay latency-free; animations that run on
    // their own prefer 60 Hz unless the host asked for the maximum.
    const float preferred = (_prefersMaximumRefreshRate || _touchFrames.contactCount() != 0)
                                ? maximum
                                : std::min<float>(60, maximum);
    if (_presentationLog) {
        using Preference = PresentationLog::RefreshPreference;
        _presentationLog->setRefreshPreference(
            _touchFrames.contactCount() != 0
                ? Preference::pointer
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
    const CAFrameRateRange current = _displayLink.preferredFrameRateRange;
    if (current.minimum != range.minimum || current.maximum != range.maximum ||
        current.preferred != range.preferred) {
        _displayLink.preferredFrameRateRange = range;
    }
}

- (void)_wakeDisplayLink {
    if (_displayLink.paused && [self _canRender]) {
        [self _setDisplayLinkPaused:NO];
    }
}

// Every pause and resume goes through here so the presentation log's update-required intervals
// follow the host's state, including while the main thread is blocked and no tick arrives.
- (void)_setDisplayLinkPaused:(BOOL)paused {
    _displayLink.paused = paused;
    if (!_presentationLog || !_displayLink) {
        return;
    }
    if (paused) {
        _presentationLog->closeInterval();
    } else {
        _presentationLog->openInterval();
    }
}

- (void)_sceneDidActivate:(NSNotification *)notification {
    if (notification.object != self.window.windowScene) {
        return;
    }
    // The slider may have moved while the app was suspended.
    refreshGlassTintAmount();
    [self _setDisplayLinkPaused:NO];
    if (_renderThread) {
        [self _updateRenderThreadSuspension];
        _renderThread->perform([](ipr::metal::LayerRenderer &renderer) { renderer.setNeedsRedraw(); });
    } else {
        _renderer->setNeedsRedraw();
    }
    [self setNeedsLayout];
}

- (void)layoutSubviews {
    [super layoutSubviews];
    if (!_renderer && !_renderThread) {
        return;
    }
    const double scale = self.window.screen.scale ?: self.traitCollection.displayScale;
    self.contentScaleFactor = scale > 0 ? scale : 1;
    if (_renderThread) {
        // Layout runs often; the render thread is only asked when the scale changed.
        const double renderScale = self.contentScaleFactor;
        if (renderScale != _renderScale) {
            _renderScale = renderScale;
            _renderThread->perform([renderScale](ipr::metal::LayerRenderer &renderer) {
                renderer.setRenderScale(renderScale);
            });
        }
    } else {
        _renderer->setRenderScale(self.contentScaleFactor);
    }
    const ipr::Rect bounds{0, 0, self.bounds.size.width, self.bounds.size.height};
    _root->setFrame(bounds);
    _contentWindow->setFrame(bounds);
    _windowScene->setBounds(bounds);
    [self _updateSafeAreaInsets];
    [self _updateDisplayCorners];
    if (_renderer) {
        _renderer->setNeedsRedraw();
    }
    [self _updateRenderThreadSuspension];
    [self renderIfNeeded];
}

- (void)displayLinkDidFire:(CADisplayLink *)link {
    if (![self _canRender]) {
        if (_output) {
            _output->discard();
        }
        [self _updateRenderThreadSuspension];
        return;
    }
    [self _updateRenderThreadSuspension];
    os_signpost_interval_begin(
        signpostLog(),
        OS_SIGNPOST_ID_EXCLUSIVE,
        "Tick",
        "timestamp=%.6f target=%.6f pointers=%zu",
        link.timestamp,
        link.targetTimestamp,
        _touchFrames.contactCount()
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
            [self _needsRedraw] || _windowScene->hasPendingUpdates() || _touchFrames.contactCount() != 0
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
    // Nothing pending and nothing requested: stop ticking until a touch, a redraw request, a frame
    // completion or a layout change wakes the link, as the AppKit host does.
    if (![self _needsRedraw] && !_windowScene->hasPendingUpdates() && _touchFrames.contactCount() == 0) {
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

- (void)_drawableDidBecomeReady {
    if (!_renderer || !_output) {
        return;
    }
    if (![self _canRender]) {
        _output->discard();
        return;
    }
    if (_renderer->needsRedraw() && _renderer->canSubmitFrame()) {
        [self renderIfNeeded];
    } else if (!_windowScene->hasPendingUpdates()) {
        _output->discard();
    }
}

- (void)renderIfNeeded {
    if ((!_renderer && !_renderThread) || !self.window || ![self _canRender] || CGRectIsEmpty(self.bounds)) {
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

- (void)cancelInput {
    _touchFrames.reset();
    if (_windowScene) {
        _windowScene->cancelAllPointers();
    }
}

// Each touches method contributes the touches it delivers; the first call of a new digitizer event also
// reads the event's touches for this view, so the event's Began and Moved touches form one frame.
- (void)_sendTouches:(NSSet<UITouch *> *)touches phase:(uiui::PointerPhase)phase event:(UIEvent *)event {
    std::vector<uiui::detail::TouchFrameBuilder::DeliveredTouch> delivered;
    for (UITouch *touch in touches) {
        const CGPoint point = [touch locationInView:self];
        auto kind = pointerKind(touch.type);
        if (kind == uiui::PointerKind::IndirectPointer && !_drawsPointer &&
            (event.buttonMask == 0 || event.buttonMask == UIEventButtonMaskPrimary)) {
            kind = uiui::PointerKind::Touch;
        }
        delivered.push_back(
            {(__bridge void *)touch,
             {point.x, point.y},
             touch.maximumPossibleForce > 0 ? touch.force / touch.maximumPossibleForce : 0,
             kind}
        );
        // The touch's own timestamp, so a recording relates it to the tick and frame that show it.
        os_signpost_event_emit(
            signpostLog(),
            OS_SIGNPOST_ID_EXCLUSIVE,
            "Pointer",
            "phase=%{public}s timestamp=%.6f",
            uiui::detail::pointerPhaseName(phase),
            touch.timestamp
        );
        if (_presentationLog) {
            // Touches are handled on the next tick, which consumes the earliest pending time.
            _presentationLog->noteInput(touch.timestamp);
            _presentationLog->touchDelivered(touch.timestamp);
        }
    }
    std::vector<uiui::detail::TouchFrameBuilder::ViewTouch> viewTouches;
    for (UITouch *touch in [event touchesForView:self]) {
        uiui::TouchPhase touchPhase;
        switch (touch.phase) {
            case UITouchPhaseBegan:
                touchPhase = uiui::TouchPhase::Began;
                break;
            case UITouchPhaseMoved:
                touchPhase = uiui::TouchPhase::Moved;
                break;
            case UITouchPhaseStationary:
                touchPhase = uiui::TouchPhase::Stationary;
                break;
            case UITouchPhaseEnded:
                touchPhase = uiui::TouchPhase::Ended;
                break;
            case UITouchPhaseCancelled:
                touchPhase = uiui::TouchPhase::Cancelled;
                break;
            default:
                continue;
        }
        const CGPoint point = [touch locationInView:self];
        viewTouches.push_back(
            {(__bridge void *)touch,
             touchPhase,
             {point.x, point.y},
             touch.maximumPossibleForce > 0 ? touch.force / touch.maximumPossibleForce : 0}
        );
    }
    if (auto frame = _touchFrames.touchesDelivered(phase, delivered, event.timestamp, viewTouches)) {
        // The event's buttons and modifier keys; UIEventButtonMask shares UiUi's bit layout.
        if (std::any_of(frame->contacts.begin(), frame->contacts.end(), [](const auto &contact) {
                return contact.kind == uiui::PointerKind::IndirectPointer;
            })) {
            frame->buttonMask = static_cast<uiui::EventButtonMask>(event.buttonMask);
        }
        frame->modifierFlags = keyModifierFlags(event.modifierFlags);
        _windowScene->sendEvent(*frame);
    }
    // UIKit delivers touches once per display frame; the display link's tick renders their effect,
    // so a frame is never encoded twice for one refresh.
    [self _updateFrameRatePreference];
    [self _wakeDisplayLink];
}

// The pointer over the view (UIHoverGestureRecognizer, with indirect input events): each change is a
// hover frame of the window scene, and the end or cancellation of the hover an exited one. The scene
// delivers it to UiUi's hover recognizers through its windows' hover events.
- (void)_handleHover:(UIHoverGestureRecognizer *)recognizer {
    if (!_windowScene) {
        return;
    }
    const CGPoint point = [recognizer locationInView:self];
    _pointerLocation = point;
    uiui::HoverFrame frame;
    frame.location = {point.x, point.y};
    frame.exited = recognizer.state == UIGestureRecognizerStateEnded ||
                   recognizer.state == UIGestureRecognizerStateCancelled ||
                   recognizer.state == UIGestureRecognizerStateFailed;
    frame.modifiers = static_cast<uint32_t>(keyModifierFlags(recognizer.modifierFlags));
    frame.buttonMask = static_cast<uiui::EventButtonMask>(recognizer.buttonMask);
    frame.timestamp = CACurrentMediaTime();
    _windowScene->dispatchHover(frame);
    [self _wakeDisplayLink];
}

// A trackpad's or a mouse's scrolls reach UiUi's scroll event through two pans of the host view that take
// scroll events only (maximumNumberOfTouches 0): UIKit does not publish a scroll event's type, so one pan
// allows discrete scrolls and the other continuous ones, and the pan that reports a scroll gives its type.
// The pan's translation changes become the frame's deltas; UIKit has already applied its acceleration, the
// discrete minimum and, for a continuous scroll, removed its hysteresis, so UiUi's pan begins later than
// UIKit's by its own hysteresis. A pan does not report MayBegin. The location is the pointer's last hover
// location (the pan's moves with the deltas). Pinches and rotations reach UiUi's transform event through a
// pinch and a rotation recognizer that take transform events only (no allowed touch types); their scale
// and rotation become the event's accumulated values.
- (void)_addIndirectInputRecognizers {
    _discreteScrollRecognizer = [[UIPanGestureRecognizer alloc] initWithTarget:self
                                                                        action:@selector(_handleScroll:)];
    _discreteScrollRecognizer.allowedScrollTypesMask = UIScrollTypeMaskDiscrete;
    _continuousScrollRecognizer = [[UIPanGestureRecognizer alloc] initWithTarget:self
                                                                          action:@selector(_handleScroll:)];
    _continuousScrollRecognizer.allowedScrollTypesMask = UIScrollTypeMaskContinuous;
    for (UIPanGestureRecognizer *pan in @[ _discreteScrollRecognizer, _continuousScrollRecognizer ]) {
        pan.maximumNumberOfTouches = 0;
        pan.cancelsTouchesInView = NO;
        pan.delaysTouchesEnded = NO;
        pan.delegate = self;
        [self addGestureRecognizer:pan];
    }
    _pinchRecognizer = [[UIPinchGestureRecognizer alloc] initWithTarget:self
                                                                 action:@selector(_handleTransform:)];
    _rotationRecognizer = [[UIRotationGestureRecognizer alloc] initWithTarget:self
                                                                       action:@selector(_handleTransform:)];
    for (UIGestureRecognizer *recognizer in @[ _pinchRecognizer, _rotationRecognizer ]) {
        recognizer.allowedTouchTypes = @[];
        recognizer.cancelsTouchesInView = NO;
        recognizer.delaysTouchesEnded = NO;
        recognizer.delegate = self;
        [self addGestureRecognizer:recognizer];
    }
}

- (BOOL)gestureRecognizer:(UIGestureRecognizer *)gestureRecognizer
    shouldRecognizeSimultaneouslyWithGestureRecognizer:(UIGestureRecognizer *)otherGestureRecognizer {
    return YES;
}

- (void)_handleScroll:(UIPanGestureRecognizer *)recognizer {
    if (!_windowScene) {
        return;
    }
    const CGPoint translation = [recognizer translationInView:self];
    if (recognizer.state == UIGestureRecognizerStateBegan) {
        _lastScrollTranslation = CGPointZero;
    }
    uiui::ScrollFrame frame;
    const CGPoint location = _pointerLocation.value_or([recognizer locationInView:self]);
    frame.location = {location.x, location.y};
    frame.delta = {translation.x - _lastScrollTranslation.x, translation.y - _lastScrollTranslation.y};
    _lastScrollTranslation = translation;
    frame.phase = inputPhase(recognizer.state);
    const bool discrete = recognizer == _discreteScrollRecognizer;
    frame.source = discrete ? uiui::ScrollSource::Mouse : uiui::ScrollSource::Trackpad;
    frame.hasDigitizerSurface = !discrete;
    frame.modifiers = static_cast<uint32_t>(keyModifierFlags(recognizer.modifierFlags));
    frame.timestamp = CACurrentMediaTime();
    _windowScene->dispatchScroll(frame);
    [self _wakeDisplayLink];
}

- (void)_handleTransform:(UIGestureRecognizer *)recognizer {
    if (!_windowScene) {
        return;
    }
    uiui::TransformFrame frame;
    const CGPoint location = [recognizer locationInView:self];
    frame.location = {location.x, location.y};
    frame.timestamp = CACurrentMediaTime();
    frame.modifiers = static_cast<uint32_t>(keyModifierFlags(recognizer.modifierFlags));
    if (recognizer == _pinchRecognizer) {
        if (recognizer.state == UIGestureRecognizerStateBegan) {
            _lastTransformScaleValue = 0;
        }
        const double value = transformScaleValueForScale(_pinchRecognizer.scale);
        frame.scalePhase = inputPhase(recognizer.state);
        frame.scaleDelta = value - _lastTransformScaleValue;
        _lastTransformScaleValue = value;
    } else {
        if (recognizer.state == UIGestureRecognizerStateBegan) {
            _lastTransformRotation = 0;
        }
        // UIRotationGestureRecognizer's rotation is clockwise positive, the event's counterclockwise.
        const double rotation = -_rotationRecognizer.rotation;
        frame.rotationPhase = inputPhase(recognizer.state);
        frame.rotationDelta = rotation - _lastTransformRotation;
        _lastTransformRotation = rotation;
    }
    _windowScene->dispatchTransform(frame);
    [self _wakeDisplayLink];
}

- (void)touchesBegan:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    [self _sendTouches:touches phase:uiui::PointerPhase::Began event:event];
}

- (void)touchesMoved:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    [self _sendTouches:touches phase:uiui::PointerPhase::Moved event:event];
}

- (void)touchesEnded:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    [self _sendTouches:touches phase:uiui::PointerPhase::Ended event:event];
}

- (void)touchesCancelled:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    [self _sendTouches:touches phase:uiui::PointerPhase::Cancelled event:event];
}

- (BOOL)drawsPointer {
    return _drawsPointer;
}

// UiUi design: UIKit draws the pointer out of process; with drawsPointer the host view's pointer
// interaction hides it (UIPointerStyle.hiddenPointerStyle) and UiUi's windows draw their own.
- (void)setDrawsPointer:(BOOL)drawsPointer {
    if (_drawsPointer == drawsPointer) {
        return;
    }
    _drawsPointer = drawsPointer;
    if (@available(iOS 13.4, *)) {
        if (drawsPointer && !_hiddenPointerInteraction) {
            _hiddenPointerInteraction = [[UIPointerInteraction alloc] initWithDelegate:self];
            [self addInteraction:_hiddenPointerInteraction];
        } else if (!drawsPointer && _hiddenPointerInteraction) {
            [self removeInteraction:_hiddenPointerInteraction];
            _hiddenPointerInteraction = nil;
        }
    }
    _windowScene->setDrawsPointer(drawsPointer);
    [self _wakeDisplayLink];
}

- (UIPointerStyle *)pointerInteraction:(UIPointerInteraction *)interaction
                        styleForRegion:(UIPointerRegion *)region API_AVAILABLE(ios(13.4)) {
    return [UIPointerStyle hiddenPointerStyle];
}

- (BOOL)prefersPointerLocked {
    return _prefersPointerLocked;
}

- (void)_pointerLockStateDidChange:(NSNotification *)notification {
    if (@available(iOS 14.0, *)) {
        if (notification.userInfo[UIPointerLockStateSceneUserInfoKey] != self.window.windowScene) {
            return;
        }
    }
    [self _updatePointerLockState];
}

- (void)_updatePointerLockState {
    if (!_windowScene) {
        return;
    }
    BOOL locked = NO;
    if (@available(iOS 14.0, *)) {
        locked = self.window.windowScene.pointerLockState.isLocked;
    }
    if (locked != _windowScene->isPointerLocked()) {
        _windowScene->setPointerLocked(locked);
        [self _wakeDisplayLink];
    }
}

- (void)dealloc {
    [_displayLink invalidate];
    [NSNotificationCenter.defaultCenter removeObserver:self];
    if (_windowScene) {
        _windowScene->cancelAllPointers();
    }
    // Waits for the render thread to finish its frame, drain the frames in flight and destroy
    // its renderer.
    _renderThread.reset();
    if (_threadOutput) {
        _threadOutput->discard();
    }
    if (_renderer) {
        _renderer->setFrameCompletionHandler({});
        _renderer->setOutput(nullptr);
    }
    if (_output) {
        _output->discard();
    }
}

@end
