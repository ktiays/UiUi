//
//  Created by ktiays on 2026/10/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#import "Platform/UIKit/Internal/UIKitFeedbackPerformer.h"
#include <variant>

@protocol UiUiFeedbackGeneratorActivation
- (void)activateWithCompletionBlock:(nullable void (^)(void))completion;
- (void)deactivate;
@end

@protocol UiUiClickFeedbackGenerator
- (instancetype)initWithView:(UIView *)view;
- (void)pressedDown;
- (void)pressedDownAtLocation:(CGPoint)location;
- (void)pressedUp;
- (void)pressedUpAtLocation:(CGPoint)location;
@end

namespace uiui::detail {
namespace {
UIImpactFeedbackStyle impactStyle(ImpactFeedbackStyle style) {
    switch (style) {
        case ImpactFeedbackStyle::Light:
            return UIImpactFeedbackStyleLight;
        case ImpactFeedbackStyle::Medium:
            return UIImpactFeedbackStyleMedium;
        case ImpactFeedbackStyle::Heavy:
            return UIImpactFeedbackStyleHeavy;
        case ImpactFeedbackStyle::Soft:
            return UIImpactFeedbackStyleSoft;
        case ImpactFeedbackStyle::Rigid:
            return UIImpactFeedbackStyleRigid;
    }
    return UIImpactFeedbackStyleMedium;
}

UINotificationFeedbackType notificationType(NotificationFeedbackType type) {
    switch (type) {
        case NotificationFeedbackType::Success:
            return UINotificationFeedbackTypeSuccess;
        case NotificationFeedbackType::Warning:
            return UINotificationFeedbackTypeWarning;
        case NotificationFeedbackType::Error:
            return UINotificationFeedbackTypeError;
    }
    return UINotificationFeedbackTypeSuccess;
}

// A public UIKit generator class's instance: for `view` on iOS 17.5 and later, else as -init makes it.
UIFeedbackGenerator *_Nullable generatorForView(Class generatorClass, UIView *_Nullable view) {
    if (view) {
        if (@available(iOS 17.5, *)) {
            return [generatorClass feedbackGeneratorForView:view];
        }
    }
    return [[generatorClass alloc] init];
}

// The UIKit generator for each configuration. std::visit over these needs one for every configuration, so
// a new generator class does not compile until the UIKit host handles it.
UIFeedbackGenerator *_Nullable makeGenerator(
    const FeedbackGeneratorConfiguration::Impact &configuration, UIView *_Nullable view
) {
    const UIImpactFeedbackStyle style = impactStyle(configuration.style);
    if (view) {
        if (@available(iOS 17.5, *)) {
            return [UIImpactFeedbackGenerator feedbackGeneratorWithStyle:style forView:view];
        }
    }
    return [[UIImpactFeedbackGenerator alloc] initWithStyle:style];
}

UIFeedbackGenerator *_Nullable makeGenerator(
    const FeedbackGeneratorConfiguration::Selection &, UIView *_Nullable view
) {
    return generatorForView(UISelectionFeedbackGenerator.class, view);
}

UIFeedbackGenerator *_Nullable makeGenerator(
    const FeedbackGeneratorConfiguration::Notification &, UIView *_Nullable view
) {
    return generatorForView(UINotificationFeedbackGenerator.class, view);
}

UIFeedbackGenerator *_Nullable makeGenerator(
    const FeedbackGeneratorConfiguration::Canvas &, UIView *_Nullable view
) {
    if (@available(iOS 17.5, *)) {
        return generatorForView(UICanvasFeedbackGenerator.class, view);
    }
    return nil;
}

UIFeedbackGenerator *_Nullable makeGenerator(
    const FeedbackGeneratorConfiguration::Click &, UIView *_Nullable view
) {
    // The private class plays the click library patterns; without it the click plays nothing.
    Class clickClass = NSClassFromString(@"_UIClickFeedbackGenerator");
    if (![clickClass isSubclassOfClass:UIFeedbackGenerator.class]) {
        return nil;
    }
    if (view && [clickClass instancesRespondToSelector:@selector(initWithView:)]) {
        if (@available(iOS 17.5, *)) {
            return (UIFeedbackGenerator *)[(id<UiUiClickFeedbackGenerator>)[clickClass alloc]
                initWithView:view];
        }
    }
    return [[clickClass alloc] init];
}

class UIKitFeedbackPerformer final : public FeedbackPerformer {
    public:
    UIKitFeedbackPerformer(UIFeedbackGenerator *generator, UIView *_Nullable view)
        : generator_(generator), view_(view) {}

    ~UIKitFeedbackPerformer() override {
        // The view's interactions retain the generator +feedbackGeneratorForView: added.
        UIView *view = view_;
        if (view) {
            if (@available(iOS 17.5, *)) {
                [view removeInteraction:generator_];
            }
        }
    }

    void prepare() override {
        [generator_ prepare];
    }

    void activate() override {
        if ([generator_ respondsToSelector:@selector(activateWithCompletionBlock:)]) {
            [(id<UiUiFeedbackGeneratorActivation>)generator_ activateWithCompletionBlock:nil];
        } else {
            [generator_ prepare];
        }
    }

    void deactivate() override {
        if ([generator_ respondsToSelector:@selector(deactivate)]) {
            [(id<UiUiFeedbackGeneratorActivation>)generator_ deactivate];
        }
    }

    void perform(const Feedback &feedback) override {
        std::visit(
            [&](const auto &occurrence) { perform(occurrence, feedback.location); }, feedback.occurrence
        );
    }

    private:
    // Each overload casts the generator to the class its occurrence belongs to: a performer receives only
    // the occurrences of the configuration it was made for.

    // The location methods are iOS 17.5 API; earlier systems play the feedback without a location.
    static std::optional<CGPoint> point(const std::optional<ipr::Point> &location) {
        if (!location) {
            return std::nullopt;
        }
        return CGPointMake(location->x, location->y);
    }

    void perform(const Feedback::Impact &impact, const std::optional<ipr::Point> &location) {
        auto *generator = static_cast<UIImpactFeedbackGenerator *>(generator_);
        if (const auto at = point(location)) {
            if (@available(iOS 17.5, *)) {
                [generator impactOccurredWithIntensity:impact.intensity atLocation:*at];
                return;
            }
        }
        [generator impactOccurredWithIntensity:impact.intensity];
    }

    void perform(const Feedback::SelectionChange &, const std::optional<ipr::Point> &location) {
        auto *generator = static_cast<UISelectionFeedbackGenerator *>(generator_);
        if (const auto at = point(location)) {
            if (@available(iOS 17.5, *)) {
                [generator selectionChangedAtLocation:*at];
                return;
            }
        }
        [generator selectionChanged];
    }

    void perform(const Feedback::Notification &notification, const std::optional<ipr::Point> &location) {
        auto *generator = static_cast<UINotificationFeedbackGenerator *>(generator_);
        const UINotificationFeedbackType type = notificationType(notification.type);
        if (const auto at = point(location)) {
            if (@available(iOS 17.5, *)) {
                [generator notificationOccurred:type atLocation:*at];
                return;
            }
        }
        [generator notificationOccurred:type];
    }

    void perform(const Feedback::Alignment &, const std::optional<ipr::Point> &location) {
        if (@available(iOS 17.5, *)) {
            // UIKit's canvas generator takes a location only; a generator in no scene has none to give.
            const CGPoint at = point(location).value_or(CGPointZero);
            [static_cast<UICanvasFeedbackGenerator *>(generator_) alignmentOccurredAtLocation:at];
        }
    }

    void perform(const Feedback::PathCompletion &, const std::optional<ipr::Point> &location) {
        if (@available(iOS 17.5, *)) {
            const CGPoint at = point(location).value_or(CGPointZero);
            [static_cast<UICanvasFeedbackGenerator *>(generator_) pathCompletedAtLocation:at];
        }
    }

    void perform(const Feedback::PressedDown &, const std::optional<ipr::Point> &location) {
        auto click = (id<UiUiClickFeedbackGenerator>)generator_;
        const auto at = point(location);
        if (at && [generator_ respondsToSelector:@selector(pressedDownAtLocation:)]) {
            [click pressedDownAtLocation:*at];
        } else if ([generator_ respondsToSelector:@selector(pressedDown)]) {
            [click pressedDown];
        }
    }

    void perform(const Feedback::PressedUp &, const std::optional<ipr::Point> &location) {
        auto click = (id<UiUiClickFeedbackGenerator>)generator_;
        const auto at = point(location);
        if (at && [generator_ respondsToSelector:@selector(pressedUpAtLocation:)]) {
            [click pressedUpAtLocation:*at];
        } else if ([generator_ respondsToSelector:@selector(pressedUp)]) {
            [click pressedUp];
        }
    }

    UIFeedbackGenerator *generator_;
    __weak UIView *view_;
};
} // namespace

FeedbackPerformerProvider makeUIKitFeedbackPerformerProvider(UIView *_Nullable hostView) {
    __weak UIView *weakHostView = hostView;
    const bool forView = hostView != nil;
    return [weakHostView, forView](
               const FeedbackGeneratorConfiguration &configuration
           ) -> std::unique_ptr<FeedbackPerformer> {
        UIView *view = weakHostView;
        if (forView && !view) {
            return nullptr;
        }
        UIFeedbackGenerator *native = std::visit(
            [view](const auto &generator) { 
                return makeGenerator(generator, view); 
            }, 
            configuration.generator
        );
        if (!native) {
            return nullptr;
        }
        return std::make_unique<UIKitFeedbackPerformer>(native, view);
    };
}
} // namespace uiui::detail
