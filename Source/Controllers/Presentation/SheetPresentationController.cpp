//
//  Created by ktiays on 2026/11/11.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Controllers/Presentation/SheetPresentationController.h"
#include "Source/Application/Internal/GlobalState.h"
#include "Source/Controllers/Presentation/Internal/SheetLayout.h"
#include "Source/Glass/GlassGroupView/GlassGroupView.h"
#include "Source/Glass/GlassMaterialProvider/GlassMaterialProvider.h"
#include "UiUi/Animation/ViewAnimation/ViewAnimation.h"
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Colors/Color.h"
#include "UiUi/Controllers/Transition/AnimatedTransitioning.h"
#include "UiUi/Controllers/Transition/TransitionContext.h"
#include "UiUi/Controllers/ViewController.h"
#include "UiUi/Animation/Spring.h"
#include "UiUi/Gestures/PanGestureRecognizer/PanGestureRecognizer.h"
#include "UiUi/Gestures/TapGestureRecognizer/TapGestureRecognizer.h"
#include "UiUi/Views/Label/Label.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace uiui {
namespace detail::sheet {
double lerp(double t, double from, double to) {
    return from + (to - from) * t;
}

constexpr double defaultSheetMass = 3.0;
constexpr double defaultSheetStiffness = 1000.0;
constexpr double curveSevenDuration = 0.5;

double sheetSpringResponse() {
    static const double response = 2.0 * std::numbers::pi / std::sqrt(defaultSheetStiffness / defaultSheetMass);
    return response;
}

Spring sheetSpring(double dampingRatio = 1.0) {
    return Spring::fromResponse(sheetSpringResponse(), dampingRatio);
}

double curveSeven(double fraction) {
    const double omega = std::sqrt(defaultSheetStiffness / defaultSheetMass);
    const double t = curveSevenDuration * std::clamp(fraction, 0.0, 1.0);
    return fraction >= 1.0 ? 1.0 : 1.0 - std::exp(-omega * t) * (1.0 + omega * t);
}

// Visual appearance values computed from a sheet layout.
struct SheetAppearance {
    ipr::Rect frame;
    double scale = 1;
    double translationY = 0;
    ipr::CornerRadii radii;
    double percentDimmed = 0;
    double grabberAlpha = 0;
    ipr::Size grabberSize;
    bool largeBackground = true;

    static SheetAppearance of(const SheetLayout &layout) {
        return {
            layout.untransformedFrame(),
            layout.transformScale(),
            layout.transformTranslationY(),
            layout.cornerRadii(),
            layout.percentDimmed(),
            layout.grabberAlpha(),
            layout.grabberSize(),
            layout.usesLargeBackground(),
        };
    }

    static SheetAppearance interpolated(const SheetAppearance &from, const SheetAppearance &to, double t) {
        // Interpolate each layout property directly between the two sheet states.
        SheetAppearance result = to;
        result.frame = {
            lerp(t, from.frame.origin.x, to.frame.origin.x),
            lerp(t, from.frame.origin.y, to.frame.origin.y),
            lerp(t, from.frame.size.width, to.frame.size.width),
            lerp(t, from.frame.size.height, to.frame.size.height),
        };
        result.scale = lerp(t, from.scale, to.scale);
        result.translationY = lerp(t, from.translationY, to.translationY);
        result.radii = {
            lerp(t, from.radii.topLeft, to.radii.topLeft),
            lerp(t, from.radii.bottomLeft, to.radii.bottomLeft),
            lerp(t, from.radii.bottomRight, to.radii.bottomRight),
            lerp(t, from.radii.topRight, to.radii.topRight),
        };
        result.percentDimmed = lerp(t, from.percentDimmed, to.percentDimmed);
        result.grabberAlpha = lerp(t, from.grabberAlpha, to.grabberAlpha);
        return result;
    }
};

// Built-in cover-vertical sheet transition moving between dismissed and presented layouts along curve 7.
class SheetTransitionAnimator final : public AnimatedTransitioning {
    public:
    SheetTransitionAnimator(std::weak_ptr<SheetPresentationController> sheet, bool presenting)
        : sheet_(std::move(sheet)), presenting_(presenting) {}

    double transitionDuration(const TransitionContext &) const override;

    void animateTransition(const std::shared_ptr<TransitionContext> &context) override;

    private:
    std::weak_ptr<SheetPresentationController> sheet_;
    bool presenting_;
};

// Dimming backdrop view that forwards tap gestures to the sheet presentation controller.
class SheetDimmingView final : public View {
    public:
    std::function<void()> tapped;

    void handleTap() {
        if (tapped) {
            tapped();
        }
    }
};

// Capsule grabber whose hit-testing area expands to at least 44 x 44 points.
class SheetGrabberView final : public View {
    public:
    std::function<void()> tapped;

    void handleTap() {
        if (tapped) {
            tapped();
        }
    }

    bool pointInside(ipr::Point point) const override {
        const auto size = bounds().size;
        const double dx = std::max(0.0, (44 - size.width) / 2);
        const double dy = std::max(0.0, (44 - size.height) / 2);
        return point.x >= -dx && point.x <= size.width + dx && point.y >= -dy && point.y <= size.height + dy;
    }
};

class SheetPanHandler {
    public:
    std::weak_ptr<SheetPresentationController> sheet;

    void handlePan(PanGestureRecognizer &pan) {
        if (const auto controller = sheet.lock()) {
            controller->handlePan(pan);
        }
    }
};

class SheetPresentationState {
    public:
    // Resolves the sheet's glass for its size and traits: regular glass without outer refraction or edge
    // bleed.
    void resolveGlass() {
        const auto &traits = dropShadowView->traitCollection();
        auto glass = glass::GlassMaterialProvider::resolve(
            {glass::GlassVariant::Regular,
             glassSize,
             traits.userInterfaceStyle,
             std::nullopt,
             traits.displayScale}
        );
        glass.outerRefractionAmount = 0;
        glass.outerRefractionOpacity = 0;
        glass.bleedOpacity = 0;
        glassGroup->setResolvedGlass(glass);
    }

    std::optional<double> latestUserChosenOffset;
    std::shared_ptr<View> dropShadowView;
    std::shared_ptr<View> clippingView;
    // Sheet glass behind the content below the large detent: the sheet's own glass group, whose element
    // follows the clipping view's rounded shape.
    std::shared_ptr<glass::GlassGroupView> glassGroup;
    ipr::Size glassSize;
    Subscription glassTintSubscription;
    std::shared_ptr<SheetGrabberView> grabber;
    // The sheet's own dimming view (clear, receives taps) and its confined dimming view, which dims the
    // presenting view.
    std::shared_ptr<SheetDimmingView> dimmingView;
    std::shared_ptr<View> confinedDimmingView;
    bool presented = false;
    bool transitioning = false;
    std::optional<SheetAppearance> transitionFrom;
    std::optional<SheetAppearance> transitionTo;

    // The interaction: the sheet's top edge while a drag or a settle moves it, the drag's starting point
    // and the settle's spring.
    std::shared_ptr<PanGestureRecognizer> pan;
    std::shared_ptr<SheetPanHandler> panHandler;
    std::optional<double> currentOffset;
    bool dragging = false;
    double dragStart = 0;

    struct Settle {
        Spring spring;
        double start = 0;
        double delta = 0;
        double velocity = 0;
        double elapsed = 0;
        double timestamp = -1;
        size_t target = 0;
    };

    std::optional<Settle> settle;
    // A drag that ends in the dismiss detent hands its offset and spring to the dismissal.
    std::optional<Settle> dismissSettle;

    // Animated layout change transitioning from the drawn appearance to the new layout on the sheet spring.
    struct Change {
        SheetAppearance from;
        double elapsed = 0;
        double timestamp = -1;
    };

    std::optional<Change> change;
};

// The drop shadow view, which also ticks the interaction's settle.
class SheetDropShadowView final : public View {
    public:
    std::function<bool(double)> tick;
    std::function<void()> glassAppearanceDidChange;

    protected:
    bool advanceAnimations(double timestamp) override {
        const bool pending = tick ? tick(timestamp) : false;
        return View::advanceAnimations(timestamp) || pending;
    }

    void traitCollectionDidChange(const TraitCollection &previous) override {
        View::traitCollectionDidChange(previous);
        if (glassAppearanceDidChange &&
            (previous.userInterfaceStyle != traitCollection().userInterfaceStyle ||
             previous.displayScale != traitCollection().displayScale)) {
            glassAppearanceDidChange();
        }
    }
};

double SheetTransitionAnimator::transitionDuration(const TransitionContext &) const {
    const auto sheet = sheet_.lock();
    if (sheet && sheet->state_->dismissSettle) {
        const auto &settle = *sheet->state_->dismissSettle;
        return settle.spring.settlingDuration(1, settle.velocity, 0.001);
    }
    return curveSevenDuration;
}

void SheetTransitionAnimator::animateTransition(const std::shared_ptr<TransitionContext> &context) {
    const auto sheet = sheet_.lock();
    if (!sheet) {
        context->completeTransition(true);
        return;
    }
    // A dismissal released by a drag into the dismiss detent continues from the drag's offset on the
    // settle spring; any other presentation or dismissal follows curve 7.
    const auto settle = sheet->state_->dismissSettle;
    const double duration = transitionDuration(*context);
    sheet->beginTransition(presenting_);
    const auto weakSheet = sheet_;
    context->animate(duration, [weakSheet, settle, duration](double progress) {
        if (const auto sheet = weakSheet.lock()) {
            const double fraction = settle ? settle->spring.value(1.0, settle->velocity, progress * duration)
                                           : curveSeven(progress);
            sheet->applyTransitionProgress(progress >= 1 ? 1 : fraction);
        }
    });
}
} // namespace detail::sheet

const std::string SheetPresentationController::largeDetentIdentifier = "uiui.sheet.detent.large";
const std::string SheetPresentationController::mediumDetentIdentifier = "uiui.sheet.detent.medium";

SheetPresentationController::Detent SheetPresentationController::Detent::large() {
    // The maximum detent value.
    return Detent(largeDetentIdentifier, [](const DetentResolutionContext &context) {
        return std::optional<double>(context.maximumDetentValue);
    });
}

SheetPresentationController::Detent SheetPresentationController::Detent::medium() {
    // Inactive in a compact height, else 0.56 of the maximum (0.63 in a container 568 points tall or
    // less).
    return Detent(
        mediumDetentIdentifier, [](const DetentResolutionContext &context) -> std::optional<double> {
            if (context.containerTraitCollection.verticalSizeClass == UserInterfaceSizeClass::Compact) {
                return std::nullopt;
            }
            return context.maximumDetentValue * (context.containerHeight <= 568 ? 0.63 : 0.56);
        }
    );
}

SheetPresentationController::Detent
SheetPresentationController::Detent::custom(std::string identifier, Resolver resolver) {
    return Detent(std::move(identifier), std::move(resolver));
}

std::optional<double>
SheetPresentationController::Detent::resolvedValue(const DetentResolutionContext &context) const {
    return resolver_ ? resolver_(context) : std::nullopt;
}

SheetPresentationController::SheetPresentationController(
    std::shared_ptr<ViewController> presented,
    std::shared_ptr<ViewController> presenting,
    PresentationStyle style
)
    : PresentationController(std::move(presented), std::move(presenting), style), detents_{Detent::large()},
      mode_(style == PresentationStyle::PageSheet ? 0 : 1),
      state_(std::make_unique<detail::sheet::SheetPresentationState>()) {}

SheetPresentationController::~SheetPresentationController() = default;

void SheetPresentationController::setDetents(std::vector<Detent> detents) {
    detents_ = detents.empty() ? std::vector<Detent>{Detent::large()} : std::move(detents);
    invalidateLayout();
}

void SheetPresentationController::setSelectedDetentIdentifier(std::optional<std::string> identifier) {
    selectedDetentIdentifier_ = std::move(identifier);
    invalidateLayout();
}

void SheetPresentationController::setLargestUndimmedDetentIdentifier(std::optional<std::string> identifier) {
    largestUndimmedDetentIdentifier_ = std::move(identifier);
    invalidateLayout();
}

void SheetPresentationController::setPrefersGrabberVisible(bool visible) {
    prefersGrabberVisible_ = visible;
    invalidateLayout();
}

void SheetPresentationController::setPrefersPageSizing(bool prefers) {
    mode_ = prefers ? 0 : 1;
    invalidateLayout();
}

void SheetPresentationController::setPrefersEdgeAttachedInCompactHeight(bool prefers) {
    prefersEdgeAttachedInCompactHeight_ = prefers;
    invalidateLayout();
}

void SheetPresentationController::setWidthFollowsPreferredContentSizeWhenEdgeAttached(bool follows) {
    widthFollowsPreferredContentSizeWhenEdgeAttached_ = follows;
    invalidateLayout();
}

void SheetPresentationController::setPreferredCornerRadius(std::optional<double> radius) {
    preferredCornerRadius_ = radius;
    invalidateLayout();
}

void SheetPresentationController::animateChanges(const std::function<void()> &changes) {
    auto &state = *state_;
    const bool animates = containerView() && state.dropShadowView && state.presented && !state.transitioning;
    std::optional<detail::sheet::SheetAppearance> from;
    if (animates) {
        from = state.change ? currentChangeAppearance()
                            : detail::sheet::SheetAppearance::of(detail::sheet::SheetLayout(layoutInput()));
    }
    if (changes) {
        changes();
    }
    if (!animates) {
        invalidateLayout();
        return;
    }
    state.settle.reset();
    state.currentOffset.reset();
    state.change = detail::sheet::SheetPresentationState::Change{*from, 0, -1};
    state.dropShadowView->setNeedsAnimationUpdate();
}

detail::sheet::SheetAppearance SheetPresentationController::currentChangeAppearance() const {
    const auto &state = *state_;
    const auto to = detail::sheet::SheetAppearance::of(detail::sheet::SheetLayout(layoutInput()));
    if (!state.change) {
        return to;
    }
    const auto spring = detail::sheet::sheetSpring();
    const double fraction = state.change->elapsed >= spring.settlingDuration(1, 0, 0.001)
                                ? 1
                                : spring.value(1.0, 0, state.change->elapsed);
    return detail::sheet::SheetAppearance::interpolated(state.change->from, to, fraction);
}

detail::sheet::SheetLayoutInput SheetPresentationController::layoutInput() const {
    detail::sheet::SheetLayoutInput input;
    const auto container = containerView();
    const auto presented = presentedViewController();
    if (!container) {
        return input;
    }
    input.containerBounds = container->bounds();
    input.safeArea = container->safeAreaInsets();
    input.traits = container->traitCollection();
    // The container is full screen, so its concentric radius matches the display's; the layout takes one
    // radius for every corner.
    input.displayCornerRadius = container->containerConcentricRadiusForCorner(CornerMask::MinXMaxY);
    input.mode = mode_;
    input.preferredSize = preferredSize();
    input.detents = detents_;
    input.selectedDetentIdentifier = selectedDetentIdentifier_;
    input.largestUndimmedDetentIdentifier = largestUndimmedDetentIdentifier_;
    input.latestUserChosenOffset = state_->latestUserChosenOffset;
    input.presented = state_->presented;
    input.currentOffset = state_->currentOffset;
    input.wantsGrabber = prefersGrabberVisible_;
    input.wantsEdgeAttachedInCompactHeight = prefersEdgeAttachedInCompactHeight_;
    input.widthFollowsPreferredContentSizeWhenEdgeAttached =
        widthFollowsPreferredContentSizeWhenEdgeAttached_;
    input.preferredCornerRadius = preferredCornerRadius_;
    input.dismissible = !(presented && presented->isModalInPresentation());
    return input;
}

ipr::Size SheetPresentationController::preferredSize() const {
    const auto container = containerView();
    const auto presented = presentedViewController();
    if (!container) {
        return {};
    }
    const auto bounds = container->bounds();
    if (mode_ == 0) {
        // The page sheet's readable width: 62 "M" in the body font rounded up to 8 points, plus a content
        // margin on each side (16 for a width of 402 points or less or with side safe insets, else 20);
        // the container's height.
        Label measure;
        measure.setFont(Font::preferredFont(FontTextStyle::Body, container->traitCollection()));
        measure.setText(std::string(62, 'M'));
        const double width = measure.sizeThatFits({1e9, 1e9}).width;
        const double readable = std::ceil(width / 8) * 8;
        const auto safe = container->safeAreaInsets();
        const double margin = readable + 32 <= 402 || (safe.left > 0 && safe.right > 0) ? 16 : 20;
        return {readable + 2 * margin, bounds.size.height};
    }
    const auto preferred = presented ? presented->preferredContentSize() : ipr::Size{};
    if (preferred.width > 0 && preferred.height > 0) {
        return preferred;
    }
    // The screen's size: the display the scene is on, else the container's.
    ipr::Size screen = bounds.size;
    if (const auto window = container->window(); window && window->windowScene()) {
        const auto display = window->windowScene()->displayFrame().size;
        if (display.width > 0 && display.height > 0) {
            screen = display;
        }
    }
    const double longer = std::max(screen.width, screen.height);
    if (longer >= 1590) {
        return {620, 680};
    }
    if (longer <= 1024) {
        return {540, 600};
    }
    return {580, 640};
}

void SheetPresentationController::ensureViews() {
    auto &state = *state_;
    if (state.dropShadowView) {
        return;
    }
    const auto presented = presentedViewController();
    auto dropShadowView = std::make_shared<detail::sheet::SheetDropShadowView>();
    state.dropShadowView = dropShadowView;
    state.dropShadowView->layer()->setName("SheetDropShadowView");
    state.clippingView = std::make_shared<View>();
    state.clippingView->layer()->setName("SheetDropShadowClippingView");
    state.clippingView->setClipsToBounds(true);
    state.clippingView->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
    state.glassGroup = std::make_shared<detail::glass::GlassGroupView>();
    state.glassGroup->layer()->setName("SheetGlassGroup");
    state.glassGroup->setUserInteractionEnabled(false);
    state.dropShadowView->addSubview(state.glassGroup);
    state.dropShadowView->addSubview(state.clippingView);
    state.glassGroup->addTrackedElement(state.clippingView);
    if (presented) {
        // The content fills the drop shadow view.
        state.clippingView->addSubview(presented->view());
    }
    state.dimmingView = std::make_shared<detail::sheet::SheetDimmingView>();
    state.dimmingView->layer()->setName("SheetDimmingView");
    auto tap = std::make_shared<TapGestureRecognizer>();
    tap->addTarget(state.dimmingView, &detail::sheet::SheetDimmingView::handleTap);
    state.dimmingView->addGestureRecognizer(tap);
    const auto weak =
        std::weak_ptr(std::static_pointer_cast<SheetPresentationController>(shared_from_this()));
    state.dimmingView->tapped = [weak] {
        if (const auto sheet = weak.lock()) {
            sheet->dismissFromGrabberOrDimmingViewIfPossible();
        }
    };
    state.confinedDimmingView = std::make_shared<View>();
    state.confinedDimmingView->layer()->setName("SheetConfinedDimmingView");
    state.confinedDimmingView->setUserInteractionEnabled(false);
    state.pan = std::make_shared<PanGestureRecognizer>();
    state.dropShadowView->addGestureRecognizer(state.pan);
    const auto handler = std::make_shared<detail::sheet::SheetPanHandler>();
    handler->sheet = weak;
    state.panHandler = handler;
    state.pan->addTarget(handler, &detail::sheet::SheetPanHandler::handlePan);
    dropShadowView->tick = [weak](double timestamp) {
        const auto sheet = weak.lock();
        return sheet ? sheet->advanceSettle(timestamp) : false;
    };
    const auto resolveGlass = [weak] {
        if (const auto sheet = weak.lock()) {
            sheet->state_->resolveGlass();
        }
    };
    dropShadowView->glassAppearanceDidChange = resolveGlass;
    state.glassTintSubscription = detail::GlobalState::shared().observeGlassTintAmount(resolveGlass);
}

std::shared_ptr<View> SheetPresentationController::presentedView() const {
    const_cast<SheetPresentationController *>(this)->ensureViews();
    return state_->dropShadowView;
}

ipr::Rect SheetPresentationController::frameOfPresentedViewInContainerView() const {
    if (!containerView()) {
        return {};
    }
    auto input = layoutInput();
    input.presented = true;
    return detail::sheet::SheetLayout(std::move(input)).frameOfPresentedViewInContainerView();
}

void SheetPresentationController::presentationTransitionWillBegin() {
    ensureViews();
    const auto container = containerView();
    auto &state = *state_;
    // The dimming views sit below the sheet: the confined one over the presenting view, and the sheet's
    // own dimming view (3 x the container, centered) above it.
    container->insertSubview(state.confinedDimmingView, 0);
    container->insertSubview(state.dimmingView, 1);
    layoutDimmingViews();
    state.presented = false;
    applyAppearance(detail::sheet::SheetAppearance::of(detail::sheet::SheetLayout(layoutInput())));
}

void SheetPresentationController::presentationTransitionDidEnd(bool completed) {
    auto &state = *state_;
    state.transitioning = false;
    state.presented = completed;
    if (!completed) {
        removeDimmingViews();
        return;
    }
    applyLayout();
}

void SheetPresentationController::dismissalTransitionWillBegin() {}

void SheetPresentationController::dismissalTransitionDidEnd(bool completed) {
    auto &state = *state_;
    state.transitioning = false;
    state.presented = !completed;
    if (completed) {
        removeDimmingViews();
        return;
    }
    applyLayout();
}

void SheetPresentationController::containerViewWillLayoutSubviews() {
    if (state_->transitioning) {
        layoutDimmingViews();
        return;
    }
    applyLayout();
}

std::shared_ptr<AnimatedTransitioning>
SheetPresentationController::preferredAnimationController(bool presenting) {
    return std::make_shared<detail::sheet::SheetTransitionAnimator>(
        std::static_pointer_cast<SheetPresentationController>(shared_from_this()), presenting
    );
}

void SheetPresentationController::beginTransition(bool presenting) {
    auto &state = *state_;
    state.transitioning = true;
    state.settle.reset();
    auto input = layoutInput();
    input.presented = !presenting;
    state.transitionFrom = detail::sheet::SheetAppearance::of(detail::sheet::SheetLayout(input));
    input.presented = presenting;
    input.currentOffset.reset();
    state.transitionTo = detail::sheet::SheetAppearance::of(detail::sheet::SheetLayout(input));
    state.currentOffset.reset();
    state.dismissSettle.reset();
    applyAppearance(*state.transitionFrom);
}

void SheetPresentationController::applyTransitionProgress(double progress) {
    auto &state = *state_;
    if (!state.transitionFrom || !state.transitionTo) {
        return;
    }
    applyAppearance(
        detail::sheet::SheetAppearance::interpolated(*state.transitionFrom, *state.transitionTo, progress)
    );
}

void SheetPresentationController::applyLayout() {
    if (!containerView() || !state_->dropShadowView) {
        return;
    }
    layoutDimmingViews();
    const detail::sheet::SheetLayout layout(layoutInput());
    applyAppearance(state_->change ? currentChangeAppearance() : detail::sheet::SheetAppearance::of(layout));
    auto &state = *state_;
    // Enable tap handling on the dimming view only when dimming is active and not ignoring touches.
    state.dimmingView->setUserInteractionEnabled(
        layout.percentDimmed() > 0 && !layout.dimmingIgnoresTouches(false)
    );
}

void SheetPresentationController::applyAppearance(const detail::sheet::SheetAppearance &appearance) {
    auto &state = *state_;
    if (!state.dropShadowView) {
        return;
    }
    View::performWithoutAnimation([&] {
        const auto &frame = appearance.frame;
        auto &sheet = *state.dropShadowView;
        sheet.setTransform({});
        sheet.setBounds({0, 0, frame.size.width, frame.size.height});
        sheet.setCenter({frame.origin.x + frame.size.width / 2, frame.origin.y + frame.size.height / 2});
        // Floating-chrome inset: scale about the centre, then vertical translation.
        ipr::Transform3D transform;
        transform.m11 = appearance.scale;
        transform.m22 = appearance.scale;
        transform.m42 = appearance.translationY;
        sheet.setTransform(transform);
        state.clippingView->setFrame({0, 0, frame.size.width, frame.size.height});
        state.clippingView->layer()->setCornerRadii(appearance.radii);
        // Near full height, use the opaque large background (systemBackground); otherwise use the sheet's
        // glass, resolved for the sheet's size.
        state.glassGroup->setFrame({0, 0, frame.size.width, frame.size.height});
        state.glassGroup->setHidden(appearance.largeBackground);
        state.clippingView->setBackgroundColor(
            appearance.largeBackground ? Color::systemBackground() : Color(0, 0, 0, 0)
        );
        if (!appearance.largeBackground && state.glassSize != frame.size) {
            state.glassSize = frame.size;
            state.resolveGlass();
        }
        if (const auto presented = presentedViewController(); presented && presented->isViewLoaded()) {
            presented->view()->setFrame(state.clippingView->bounds());
        }
        layoutGrabber(appearance);
        // Dimming tint (black at 0.2 in light mode, 0.48 in dark mode) scaled by percentDimmed.
        const bool dark =
            state.confinedDimmingView->traitCollection().userInterfaceStyle == UserInterfaceStyle::Dark;
        state.confinedDimmingView->setBackgroundColor(
            Color(0, 0, 0, (dark ? 0.48 : 0.2) * appearance.percentDimmed)
        );
    });
}

void SheetPresentationController::layoutGrabber(const detail::sheet::SheetAppearance &appearance) {
    auto &state = *state_;
    if (appearance.grabberSize.width <= 0) {
        if (state.grabber) {
            state.grabber->setHidden(true);
        }
        return;
    }
    if (!state.grabber) {
        // Capsule grabber in tertiaryLabel.
        state.grabber = std::make_shared<detail::sheet::SheetGrabberView>();
        state.grabber->layer()->setName("SheetGrabber");
        state.grabber->setBackgroundColor(Color::tertiaryLabel());
        auto tap = std::make_shared<TapGestureRecognizer>();
        tap->addTarget(state.grabber, &detail::sheet::SheetGrabberView::handleTap);
        state.grabber->addGestureRecognizer(tap);
        const auto weak =
            std::weak_ptr(std::static_pointer_cast<SheetPresentationController>(shared_from_this()));
        state.grabber->tapped = [weak] {
            if (const auto sheet = weak.lock()) {
                sheet->grabberDidTriggerPrimaryAction();
            }
        };
        state.dropShadowView->addSubview(state.grabber);
    }
    // Centred, its top edge 6 points into the sheet.
    const auto size = appearance.grabberSize;
    const double spacing = 6;
    state.grabber->setHidden(false);
    state.grabber->setAlpha(appearance.grabberAlpha);
    state.grabber->setBounds({0, 0, size.width, size.height});
    state.grabber->setCenter({appearance.frame.size.width / 2, spacing + size.height / 2});
    state.grabber->layer()->setCornerRadius(size.height / 2);
}

void SheetPresentationController::layoutDimmingViews() {
    const auto container = containerView();
    auto &state = *state_;
    if (!container || !state.dimmingView) {
        return;
    }
    const auto bounds = container->bounds();
    View::performWithoutAnimation([&] {
        // Three times the container, centred.
        state.dimmingView->setFrame(
            {bounds.origin.x - bounds.size.width,
             bounds.origin.y - bounds.size.height,
             3 * bounds.size.width,
             3 * bounds.size.height}
        );
        state.confinedDimmingView->setFrame(bounds);
    });
}

void SheetPresentationController::removeDimmingViews() {
    auto &state = *state_;
    if (state.dimmingView) {
        state.dimmingView->removeFromSuperview();
    }
    if (state.confinedDimmingView) {
        state.confinedDimmingView->removeFromSuperview();
    }
}

bool SheetPresentationController::shouldDismiss() {
    // Disallowed while modal in presentation; otherwise defer to the delegate (default true).
    const auto presented = presentedViewController();
    if (presented && presented->isModalInPresentation()) {
        return false;
    }
    if (const auto delegate = delegate_.lock()) {
        return delegate->presentationControllerShouldDismiss(*this);
    }
    return true;
}

void SheetPresentationController::dismissFromGrabberOrDimmingViewIfPossible() {
    // Dismiss when allowed; otherwise, if a smaller undimmed detent exists, animate to that detent.
    if (state_->transitioning || !state_->presented) {
        return;
    }
    const detail::sheet::SheetLayout layout(layoutInput());
    const auto presenting = presentingViewController();
    // The detent after the dimming index (index 0 the largest): the largest undimmed detent, when it is not
    // the largest one.
    std::optional<std::string> undimmed;
    if (largestUndimmedDetentIdentifier_) {
        const auto &detents = layout.activeDetents();
        for (size_t i = 1; i < detents.size(); ++i) {
            if (detents[i].identifier == *largestUndimmedDetentIdentifier_) {
                undimmed = detents[i].identifier;
            }
        }
    }
    if (shouldDismiss()) {
        if (presenting) {
            presenting->dismiss(true);
        }
        return;
    }
    if (undimmed) {
        animateChanges([&] { setSelectedDetentIdentifier(undimmed); });
        if (const auto delegate = delegate_.lock()) {
            delegate->sheetPresentationControllerDidChangeSelectedDetentIdentifier(*this);
        }
    }
}

void SheetPresentationController::handlePan(PanGestureRecognizer &pan) {
    auto &state = *state_;
    if (!state.presented || state.transitioning) {
        return;
    }
    const detail::sheet::SheetLayout layout(layoutInput());
    const auto translation = pan.translation().y;
    switch (pan.state()) {
        case GestureState::Began: {
            // On drag begin, stop any running settle or change animation at its drawn state and start
            // dragging from there.
            state.settle.reset();
            state.change.reset();
            state.dragging = true;
            state.dragStart = layout.currentOffset() - translation;
            break;
        }
        case GestureState::Changed: {
            state.currentOffset = constrainedOffset(layout, state.dragStart + translation);
            applyLayout();
            break;
        }
        case GestureState::Ended:
        case GestureState::Cancelled:
        case GestureState::Failed: {
            if (!state.dragging) {
                return;
            }
            state.dragging = false;
            const double velocity = pan.state() == GestureState::Ended ? pan.velocity().y : 0;
            endDrag(layout, state.dragStart + translation, velocity);
            break;
        }
        default:
            break;
    }
}

double
SheetPresentationController::constrainedOffset(const detail::sheet::SheetLayout &layout, double point) const {
    // The drag region runs from the largest detent to the dismiss detent (or the smallest detent when not
    // dismissible); beyond it, apply rubber-banding e * (1 - 1 / (c * u / e + 1)) with coefficient 0.55.
    constexpr double coefficient = 0.55;
    const double minimum = layout.activeDetents().front().offset;
    const double maximum =
        layout.input().dismissible ? layout.dismissOffset() : layout.activeDetents().back().offset;
    const auto band = [](double overshoot, double extent) {
        return extent <= 0 ? 0.0 : extent * (1 - 1 / (coefficient * overshoot / extent + 1));
    };
    if (point < minimum) {
        return minimum - band(minimum - point, layout.rubberBandExtentBeyondMinimumOffset());
    }
    if (point > maximum) {
        return maximum + band(point - maximum, layout.rubberBandExtentBeyondMaximumOffset());
    }
    return point;
}

void SheetPresentationController::endDrag(
    const detail::sheet::SheetLayout &layout, double point, double velocity
) {
    auto &state = *state_;
    // Choose the detent (or dismiss detent) nearest the projected release point; a flick of 1000 points
    // per second or more advances at least one detent in the flick direction.
    std::vector<double> offsets;
    for (const auto &detent : layout.activeDetents()) {
        offsets.push_back(detent.offset);
    }
    const bool dismissible = layout.input().dismissible && shouldDismiss();
    if (dismissible) {
        offsets.push_back(layout.dismissOffset());
    }
    const double effective = std::abs(velocity) >= 250 ? velocity : 0;
    const double projected = point + 0.099 * effective;
    const auto nearest = [&](double y) {
        size_t index = 0;
        for (size_t i = 1; i < offsets.size(); ++i) {
            if (std::abs(offsets[i] - y) < std::abs(offsets[index] - y)) {
                index = i;
            }
        }
        return index;
    };
    const size_t closest = nearest(point);
    size_t target = nearest(projected);
    const double speed = std::abs(velocity);
    const bool away = (point >= offsets[closest]) != (velocity < 0);
    if (speed >= 1000 && closest == target && away) {
        const long next = static_cast<long>(closest) + (velocity >= 0 ? 1 : -1);
        target = static_cast<size_t>(std::clamp<long>(next, 0, static_cast<long>(offsets.size()) - 1));
    }
    // The sheet spring, or its high-speed variant (damping 0.8) for a flick; the initial velocity is the
    // release velocity over the distance left.
    const double dampingRatio = speed >= 1000 ? 0.8 : 1.0;
    const auto spring = detail::sheet::sheetSpring(dampingRatio);
    // The settle starts with the constrained velocity: beyond the region the rubber band's fraction f
    // scales it, so a hard stop (no extent) leaves none.
    double constrainedVelocity = effective;
    {
        constexpr double coefficient = 0.55;
        const double minimum = offsets.front();
        const double maximum = layout.input().dismissible ? layout.dismissOffset() : offsets.back();
        const auto fraction = [](double overshoot, double extent) {
            return extent <= 0 || overshoot <= 0
                       ? 0.0
                       : extent * (1 - 1 / (coefficient * overshoot / extent + 1)) / overshoot;
        };
        if (point < minimum) {
            constrainedVelocity *= fraction(minimum - point, layout.rubberBandExtentBeyondMinimumOffset());
        } else if (point > maximum) {
            constrainedVelocity *= fraction(point - maximum, layout.rubberBandExtentBeyondMaximumOffset());
        }
    }
    const double start = layout.currentOffset();
    double delta = offsets[target] - start;
    double startOffset = start;
    if (delta == 0 && constrainedVelocity != 0) {
        startOffset = start + constrainedVelocity * 0.001;
        delta = -constrainedVelocity * 0.001;
    }
    const double normalized = delta != 0 ? constrainedVelocity / delta : 0;
    detail::sheet::SheetPresentationState::Settle settle{
        spring, startOffset, delta, normalized, 0, -1, target
    };
    if (dismissible && target == offsets.size() - 1) {
        // The dismiss detent: the dismissal continues from here.
        state.dismissSettle = settle;
        if (const auto presenting = presentingViewController()) {
            presenting->dismiss(true);
        }
        return;
    }
    state.settle = settle;
    state.dropShadowView->setNeedsAnimationUpdate();
}

bool SheetPresentationController::advanceSettle(double timestamp) {
    auto &state = *state_;
    if (state.change) {
        auto &change = *state.change;
        if (change.timestamp >= 0) {
            change.elapsed += std::max(0.0, timestamp - change.timestamp);
        }
        change.timestamp = timestamp;
        const bool finished =
            change.elapsed >= detail::sheet::sheetSpring().settlingDuration(1, 0, 0.001);
        applyLayout();
        if (finished) {
            state.change.reset();
            applyLayout();
        }
        return !finished;
    }
    if (!state.settle) {
        return false;
    }
    auto &settle = *state.settle;
    if (settle.timestamp >= 0) {
        settle.elapsed += std::max(0.0, timestamp - settle.timestamp);
    }
    settle.timestamp = timestamp;
    const double duration = settle.spring.settlingDuration(1, settle.velocity, 0.001);
    const bool finished = settle.elapsed >= duration;
    const double fraction = finished ? 1 : settle.spring.value(1.0, settle.velocity, settle.elapsed);
    state.currentOffset = settle.start + settle.delta * fraction;
    if (finished) {
        // After settling from a drag, update the selected detent and record the user-chosen offset.
        const size_t target = settle.target;
        state.settle.reset();
        state.latestUserChosenOffset = state.currentOffset;
        state.currentOffset.reset();
        const detail::sheet::SheetLayout layout(layoutInput());
        if (target < layout.activeDetents().size()) {
            const auto identifier = layout.activeDetents()[target].identifier;
            if (identifier != selectedDetentIdentifier_) {
                selectedDetentIdentifier_ = identifier;
                if (const auto delegate = delegate_.lock()) {
                    delegate->sheetPresentationControllerDidChangeSelectedDetentIdentifier(*this);
                }
            }
        }
    }
    applyLayout();
    return !finished;
}

void SheetPresentationController::grabberDidTriggerPrimaryAction() {
    // Grabber tap advances to the next larger detent (wrapping from largest to smallest), or dismisses
    // when only one detent is active and dismissal is allowed.
    if (!state_->presented || state_->transitioning) {
        return;
    }
    const detail::sheet::SheetLayout layout(layoutInput());
    const auto &detents = layout.activeDetents();
    const size_t count = detents.size();
    const size_t current = layout.indexOfCurrentActiveDetent();
    const size_t tapIndex = (current + count - 1) % count;
    if (tapIndex == current) {
        dismissFromGrabberOrDimmingViewIfPossible();
        return;
    }
    const auto identifier = detents[tapIndex].identifier;
    animateChanges([&] {
        selectedDetentIdentifier_ = identifier;
        state_->latestUserChosenOffset.reset();
    });
    if (const auto delegate = delegate_.lock()) {
        delegate->sheetPresentationControllerDidChangeSelectedDetentIdentifier(*this);
    }
}

void SheetPresentationController::invalidateLayout() {
    if (const auto container = containerView()) {
        container->setNeedsLayout();
    }
}
} // namespace uiui
