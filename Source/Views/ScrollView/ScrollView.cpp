//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/ScrollView/ScrollView.h"
#include "UiUi/Feedback/ClickFeedbackGenerator/ClickFeedbackGenerator.h"
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Application/Window.h"
#include "Source/Views/ScrollView/Internal/ScrollEdgeEffectView.h"
#include "Source/Views/ScrollView/Internal/ScrollIndicatorView.h"
#include "Source/Views/ScrollView/Internal/ScrollPhysics.h"
#include "Source/Views/ScrollView/Internal/ScrollViewKnobLongPressGestureRecognizer.h"
#include "Source/Views/ScrollView/Internal/ScrollViewDelayedTouchesBeganGestureRecognizer.h"
#include "Source/Views/ScrollView/Internal/ScrollViewPanGestureRecognizer.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace uiui {
namespace {

bool finite(ipr::Point point) {
    return std::isfinite(point.x) && std::isfinite(point.y);
}

ipr::Point clamp(ipr::Point point, ipr::Point minimum, ipr::Point maximum) {
    return {std::clamp(point.x, minimum.x, maximum.x), std::clamp(point.y, minimum.y, maximum.y)};
}

// The default style is black at 0.35 in the light appearance and white at 0.5 in the dark one; the
// explicit styles are 0.5 black or white.
Color indicatorColor(ScrollViewIndicatorStyle style) {
    static const Color automatic = Color::dynamic([](const TraitCollection &traits) {
        return traits.userInterfaceStyle == UserInterfaceStyle::Dark ? Color::withWhite(1, 0.5f)
                                                                     : Color::withWhite(0, 0.35f);
    });
    switch (style) {
        case ScrollViewIndicatorStyle::Black:
            return Color::withWhite(0, 0.5f);
        case ScrollViewIndicatorStyle::White:
            return Color::withWhite(1, 0.5f);
        case ScrollViewIndicatorStyle::Default:
            break;
    }
    return automatic;
}

constexpr double indicatorInset = 3;
constexpr double indicatorMinimumLength = 36;
constexpr double indicatorMinimumOverscrolledLength = 7;
constexpr double indicatorVisibleFraction = 0.99;
constexpr double indicatorScrubReach = 20;
constexpr double indicatorScrubGrace = 0.4;
constexpr double indicatorHideDelay = 1.0;
constexpr double indicatorHideDuration = 0.25;
constexpr double indicatorFlashDuration = 0.5;
constexpr double knobPressDuration = 0.1;
constexpr double knobDelayedPressDuration = 0.25;

EdgeInsets add(EdgeInsets a, EdgeInsets b) {
    return {a.top + b.top, a.left + b.left, a.bottom + b.bottom, a.right + b.right};
}

// A CAMediaTimingFunction with control points (x1, y1) and (x2, y2): y at the curve's x = fraction.
double timingFunction(double x1, double y1, double x2, double y2, double fraction) {
    fraction = std::clamp(fraction, 0.0, 1.0);
    const auto bezier = [](double a, double b, double t) {
        const double inverse = 1 - t;
        return 3 * inverse * inverse * t * a + 3 * inverse * t * t * b + t * t * t;
    };
    double low = 0;
    double high = 1;
    for (int i = 0; i < 48; ++i) {
        const double t = (low + high) * 0.5;
        if (bezier(x1, x2, t) < fraction) {
            low = t;
        } else {
            high = t;
        }
    }
    return bezier(y1, y2, (low + high) * 0.5);
}

// _smoothDecelerationAnimation, the scroll-to-top animation: a critically damped spring of response
// 0.6 over 1.6 seconds, sampled along the cubic Bezier timing curve (0, 0.2, 1, 1).
constexpr double smoothDecelerationDuration = 1.6;

double smoothDecelerationProgress(double elapsed) {
    static const auto spring = Spring::fromResponse(0.6, 1);
    if (elapsed >= smoothDecelerationDuration) {
        return 1;
    }
    const double time =
        timingFunction(0, 0.2, 1, 1, elapsed / smoothDecelerationDuration) * smoothDecelerationDuration;
    return spring.value(1, time);
}

double distanceToRect(ipr::Point point, ipr::Rect rect) {
    const double dx = std::max({rect.origin.x - point.x, 0.0, point.x - (rect.origin.x + rect.size.width)});
    const double dy = std::max({rect.origin.y - point.y, 0.0, point.y - (rect.origin.y + rect.size.height)});
    return std::hypot(dx, dy);
}

// A scrub throws the content by the finger's speed scaled to the content extent.
double thrownScrubVelocity(double finger, double extent, double viewport, double scale) {
    const double roundedViewport = detail::roundToPixel(viewport, scale);
    return roundedViewport > 0 ? extent / roundedViewport * -0.66 * std::clamp(finger, -3.0, 3.0) : 0.0;
}

} // namespace

struct ScrollView::Storage {
    std::shared_ptr<detail::ScrollViewPanGestureRecognizer> pan_;
    std::shared_ptr<detail::ScrollViewDelayedTouchesBeganGestureRecognizer> delay_;
    bool delaysContentTouches_ = true;
    std::weak_ptr<ScrollViewDelegate> delegate_;
    std::vector<std::weak_ptr<ScrollViewDelegate>> observers_;
    ipr::Size contentSize_;
    ipr::Size viewportSize_;
    ScrollViewInsets inset_;
    // The safe area part of the adjusted content inset (_systemContentInset), recomputed whenever
    // one of its inputs changes.
    ScrollViewInsets systemInset_;
    // The safe area systemInset_ was computed from.
    EdgeInsets systemInsetSafeArea_;
    // edgesPropagatingSafeAreaInsetsToSubviews() as the subviews last saw it.
    ScreenEdge propagatedSafeAreaEdges_ = ScreenEdge::All;
    // _shouldAdjustLayoutToCollapseTopSpacing.
    bool collapsesTopSpacing_ = false;
    // _donatedTitleView's view.
    std::weak_ptr<View> donatedTitleView_;
    ScrollViewContentInsetAdjustmentBehavior adjustmentBehavior_ =
        ScrollViewContentInsetAdjustmentBehavior::Automatic;
    bool appliesVerticalSafeAreaToNonscrollingContent_ = false;
    ipr::Point dragOrigin_;
    ipr::Point translationOrigin_;
    // _horizontalVelocity / _verticalVelocity, in points per millisecond in the direction the offset
    // moves: the drag's velocity while dragging, the deceleration's while decelerating.
    ipr::Point velocity_;
    // The drag's velocity before its last update (_previousHorizontalVelocity / Vertical).
    ipr::Point previousVelocity_;
    // Decelerations toward a delegate's changed target, per axis (_adjustedDecelerationFactor).
    ipr::Point adjustedRate_;
    // The logarithm of each axis's decay, set as the deceleration starts (_decelerationLnFactorH / V).
    ipr::Point decelerationLnFactor_;
    // Repeated-fling acceleration (_fastScrollCount, _fastScrollMultiplier, _fastScrollStartMultiplier,
    // _fastScrollEndTime) and the signs of the last nonzero drag velocity.
    unsigned fastScrollCount_ = 0;
    double fastScrollMultiplier_ = 1;
    double fastScrollStartMultiplier_ = 1;
    double fastScrollEndTime_ = 0;
    // The discrete scroll's acceleration (_discreteFastScrollCount, _discreteFastScrollMultiplier,
    // _discreteFastScrollStartMultiplier, _discreteFastScrollEndTime,
    // _discreteFastScrollLastHighVelocityEventTime).
    unsigned discreteFastScrollCount_ = 0;
    double discreteFastScrollMultiplier_ = 1;
    double discreteFastScrollStartMultiplier_ = 1;
    double discreteFastScrollEndTime_ = 0;
    double discreteFastScrollLastHighVelocityEventTime_ = 0;
    // _currentScrollDeviceCategory: the device category of the scroll event that began tracking.
    ScrollDeviceCategory currentScrollDeviceCategory_ = ScrollDeviceCategory::Unknown;
    bool supportsPointerDragScrolling_ = false;
    bool lastVelocityPositiveX_ = false;
    bool lastVelocityPositiveY_ = false;
    // The direction each axis's paging deceleration heads toward its page.
    detail::PagingDirection pagingDirectionX_ = detail::PagingDirection::None;
    detail::PagingDirection pagingDirectionY_ = detail::PagingDirection::None;
    // _interpageSpacing and _pagingOrigin: the step between pages beyond the viewport size, and the
    // offset pages are counted from.
    ipr::Size interpageSpacing_;
    ipr::Point pagingOrigin_;
    // When the drag or the deceleration last moved the content (_lastUpdateTime), in media time.
    double lastUpdateTime_ = 0;
    // The deceleration's unrounded offset (_lastUpdateOffsetX / Y); the view shows it rounded.
    ipr::Point lastUpdateOffset_;
    bool geometryChanged_ = false;
    ipr::Point animationOrigin_;
    ipr::Point target_;
    std::optional<double> timestamp_;
    double animationElapsed_ = 0;
    // The running scroll animation's duration (_contentOffsetAnimationDuration when it started) and whether
    // it is a discrete scroll's (UIScrollViewScrollAnimation._forDiscreteScroll).
    double animationDuration_ = 0.3;
    bool animationForDiscreteScroll_ = false;
    double rate_ = DecelerationRateNormal;
    uint64_t revision_ = 0;
    bool enabled_ = true;
    bool bounces_ = true;
    bool alwaysHorizontal_ = false;
    bool alwaysVertical_ = false;
    bool directionalLock_ = false;
    bool paging_ = false;
    bool showsHorizontal_ = true;
    bool showsVertical_ = true;
    std::shared_ptr<View> indicatorContainer_;
    std::unique_ptr<ScrollEdgeEffect> topEdgeEffect_;
    std::shared_ptr<detail::ScrollEdgeEffectView> topEdgeEffectView_;
    std::optional<TopEdgeBar> topEdgeBar_;
    std::shared_ptr<detail::ScrollIndicatorView> horizontalIndicator_;
    std::shared_ptr<detail::ScrollIndicatorView> verticalIndicator_;
    // Indicator frames in bounds coordinates, when the axis needs one.
    std::optional<ipr::Rect> horizontalFrame_;
    std::optional<ipr::Rect> verticalFrame_;
    ScrollViewIndicatorStyle indicatorStyle_ = ScrollViewIndicatorStyle::Default;
    EdgeInsets indicatorInsets_;
    std::optional<EdgeInsets> verticalIndicatorInsets_;
    std::optional<EdgeInsets> horizontalIndicatorInsets_;
    bool adjustsIndicatorInsets_ = true;
    // A pending hide: its delay, when it was armed (on the next update), and its fade duration.
    std::optional<double> hideDelay_;
    std::optional<double> hideArmedAt_;
    double hideDuration_ = indicatorHideDuration;
    std::optional<double> indicatorClock_;
    std::optional<double> lastFadeTime_;
    // Scrubbing (the knob press and the pan together).
    std::shared_ptr<detail::ScrollViewKnobLongPressGestureRecognizer> knob_;
    // The axis being scrubbed; Neither when the pan drags normally.
    Axis scrubAxis_ = Axis::Neither;
    ipr::Point scrubStart_;
    std::optional<double> knobBeganAt_;
    // _knobFeedbackGenerator: the click of a press that starts scrubbing.
    std::shared_ptr<ClickFeedbackGenerator> knobFeedbackGenerator_;
    bool tracking_ = false;
    // What isDragging reports. _updatePanGesture sets it on every update; _endPanNormal: clears it at the
    // release when the view does not decelerate, is released outside its range or too slowly, so an
    // inertial deceleration keeps it until _stopScrollingNotify:pin:tramplingAnimationDependentFlags: ends
    // the scroll. _beginTrackingWithEvent: clears it when the view is not moving.
    bool dragging_ = false;
    bool panUpdated_ = false;
    bool skipsStartOffsetAdjustment_ = false;
    bool horizontalBouncing_ = false;
    bool verticalBouncing_ = false;
    bool decelerating_ = false;
    // While off, setContentOffset: and setContentOffset:animated: leave the offset alone.
    bool programmaticScrollEnabled_ = true;
    // A contact holds a decelerating view: it stays decelerating without moving until the drag ends.
    bool decelerationPaused_ = false;
    bool animating_ = false;
    bool scrollsToTop_ = true;
    // The running animation scrolls to the top: it uses the smooth
    // deceleration and ends with scrollViewDidScrollToTop.
    bool scrollingToTop_ = false;
    // Axes currently decelerating toward a delegate-adjusted target offset.
    bool targetsX_ = false;
    bool targetsY_ = false;
};

ScrollView::ScrollView() : storage_(std::make_unique<Storage>()) {
    layer()->setName("ScrollView");
    setClipsToBounds(true);
    setMultipleTouchEnabled(true);
}

ScrollView::~ScrollView() = default;

ipr::Point ScrollView::contentOffset() const {
    return bounds().origin;
}

ipr::Size ScrollView::contentSize() const {
    return storage_->contentSize_;
}

ScrollViewInsets ScrollView::contentInset() const {
    return storage_->inset_;
}

ScrollViewInsets ScrollView::adjustedContentInset() const {
    const auto &client = storage_->inset_;
    const auto &system = storage_->systemInset_;
    return {
        client.top_ + system.top_,
        client.left_ + system.left_,
        client.bottom_ + system.bottom_,
        client.right_ + system.right_
    };
}

ScrollViewContentInsetAdjustmentBehavior ScrollView::contentInsetAdjustmentBehavior() const {
    return storage_->adjustmentBehavior_;
}

void ScrollView::setContentInsetAdjustmentBehavior(ScrollViewContentInsetAdjustmentBehavior behavior) {
    if (behavior == storage_->adjustmentBehavior_) {
        return;
    }
    storage_->adjustmentBehavior_ = behavior;
    updateSystemContentInset();
}

void ScrollView::setAppliesVerticalSafeAreaToNonscrollingContent(bool applies) {
    if (applies == storage_->appliesVerticalSafeAreaToNonscrollingContent_) {
        return;
    }
    storage_->appliesVerticalSafeAreaToNonscrollingContent_ = applies;
    updateSystemContentInset();
}

ScreenEdge ScrollView::edgesApplyingSafeAreaInsetsToContentInset() const {
    const auto &s = *storage_;
    constexpr unsigned all = static_cast<unsigned>(ScreenEdge::All);
    constexpr unsigned vertical =
        static_cast<unsigned>(ScreenEdge::Top) | static_cast<unsigned>(ScreenEdge::Bottom);
    constexpr unsigned horizontal =
        static_cast<unsigned>(ScreenEdge::Left) | static_cast<unsigned>(ScreenEdge::Right);
    switch (s.adjustmentBehavior_) {
        case ScrollViewContentInsetAdjustmentBehavior::Never:
            return ScreenEdge::None;
        case ScrollViewContentInsetAdjustmentBehavior::Always:
            return ScreenEdge::All;
        case ScrollViewContentInsetAdjustmentBehavior::Automatic:
        case ScrollViewContentInsetAdjustmentBehavior::ScrollableAxes:
            break;
    }
    unsigned edges = 0;
    if (s.enabled_) {
        const auto size = bounds().size;
        edges = s.contentSize_.width > size.width + 0.0001 || contentScrollsAlongXAxis() ? all : vertical;
        if (s.contentSize_.height <= size.height + 0.0001 && !contentScrollsAlongYAxis()) {
            edges &= horizontal;
        }
    }
    if (s.adjustmentBehavior_ == ScrollViewContentInsetAdjustmentBehavior::Automatic &&
        s.appliesVerticalSafeAreaToNonscrollingContent_) {
        edges |= vertical;
    }
    return static_cast<ScreenEdge>(edges);
}

bool ScrollView::contentScrollsAlongXAxis() const {
    return storage_->alwaysHorizontal_;
}

bool ScrollView::contentScrollsAlongYAxis() const {
    return storage_->alwaysVertical_;
}

ScrollViewInsets ScrollView::computeSystemContentInset() const {
    const auto safe = safeAreaInsets();
    const auto edges = static_cast<unsigned>(edgesApplyingSafeAreaInsetsToContentInset());
    return {
        edges & static_cast<unsigned>(ScreenEdge::Top) ? safe.top : 0,
        edges & static_cast<unsigned>(ScreenEdge::Left) ? safe.left : 0,
        edges & static_cast<unsigned>(ScreenEdge::Bottom) ? safe.bottom : 0,
        edges & static_cast<unsigned>(ScreenEdge::Right) ? safe.right : 0
    };
}

void ScrollView::updateSystemContentInset() {
    auto &s = *storage_;
    if (weak_from_this().expired()) {
        return;
    }
    const auto safeArea = safeAreaInsets();
    const bool safeAreaChanged = safeArea != std::exchange(s.systemInsetSafeArea_, safeArea);
    // The applied edges follow the content size and the adjustment behavior; the subviews inherit
    // the others.
    if (const auto edges = edgesPropagatingSafeAreaInsetsToSubviews();
        edges != std::exchange(s.propagatedSafeAreaEdges_, edges)) {
        invalidateLayoutEnvironment();
    }
    const auto updated = computeSystemContentInset();
    if (updated == s.systemInset_) {
        return;
    }
    const auto lifetime = shared_from_this();
    const auto previous = std::exchange(s.systemInset_, updated);
    // An idle view keeps its content at the same distance from the safe area; a moving one is only
    // clamped. Idle is _shouldContentOffsetMaintainRelativeDistanceFromSafeArea: not tracking, not
    // decelerating, and not animating a scroll. The safe-area shift applies at every scroll position
    // without clamping; any other inset change only clamps.
    const bool idle = !s.tracking_ && !s.decelerating_ && !s.animating_;
    const bool shifts = safeAreaChanged && idle;
    if (shifts) {
        auto offset = contentOffset();
        offset.x -= updated.left_ - previous.left_;
        offset.y -= updated.top_ - previous.top_;
        applyContentOffset(offset);
    }
    ++s.revision_;
    if (!shifts) {
        s.geometryChanged_ = true;
        adjustContentOffsetIfNecessary();
    }
    updateScrollIndicators();
    notifyAdjustedContentInsetChange();
    // The subviews' safe area depends on the applied edges.
    setNeedsLayout();
}

void ScrollView::notifyAdjustedContentInsetChange() {
    adjustedContentInsetDidChange();
    notifyObservers([&](ScrollViewDelegate &observer) {
        observer.scrollViewDidChangeAdjustedContentInset(*this);
    });
}

void ScrollView::adjustedContentInsetDidChange() {}

void ScrollView::safeAreaInsetsDidChange() {
    View::safeAreaInsetsDidChange();
    updateSystemContentInset();
}

ScreenEdge ScrollView::edgesPropagatingSafeAreaInsetsToSubviews() const {
    // _edgesPropagatingSafeAreaInsetsToSubviews.
    if (!storage_->enabled_) {
        return ScreenEdge::All;
    }
    const auto applied = static_cast<unsigned>(edgesApplyingSafeAreaInsetsToContentInset());
    return static_cast<ScreenEdge>(~applied & static_cast<unsigned>(ScreenEdge::All));
}

EdgeInsets ScrollView::revealableContentPaddingIncludingContentWithCollapsedAffinity(
    bool includeContentWithCollapsedAffinity
) const {
    // The sum of what the scroll observers answer.
    EdgeInsets padding;
    for (const auto &entry : storage_->observers_) {
        if (const auto observer = entry.lock()) {
            const auto answer = observer->revealableContentPaddingForObservedScrollView(
                const_cast<ScrollView &>(*this), includeContentWithCollapsedAffinity
            );
            padding.top += answer.top;
            padding.left += answer.left;
            padding.bottom += answer.bottom;
            padding.right += answer.right;
        }
    }
    return padding;
}

EdgeInsets ScrollView::revealableContentPadding() const {
    return revealableContentPaddingIncludingContentWithCollapsedAffinity(true);
}

EdgeInsets ScrollView::collapsableContentPadding() const {
    // The sum of what the scroll observers answer.
    EdgeInsets padding;
    for (const auto &entry : storage_->observers_) {
        if (const auto observer = entry.lock()) {
            const auto answer =
                observer->collapsableContentPaddingForObservedScrollView(const_cast<ScrollView &>(*this));
            padding.top += answer.top;
            padding.left += answer.left;
            padding.bottom += answer.bottom;
            padding.right += answer.right;
        }
    }
    return padding;
}

double ScrollView::maxTopOffset() const {
    // The topmost offset, above the pixel-rounded top inset by the revealable padding, rounded again.
    const double scale = pixelScale();
    return detail::roundToPixel(
        detail::roundToPixel(-adjustedContentInset().top_, scale) - revealableContentPadding().top, scale
    );
}

double ScrollView::maxTopOffsetAdjustedForRevealableContentPadding(double maximum) const {
    const double scale = pixelScale();
    const auto reveal = revealableContentPaddingIncludingContentWithCollapsedAffinity(false);
    const double collapse = collapsableContentPadding().top;
    const auto inset = adjustedContentInset();
    const double height = bounds().size.height;
    const double extent = inset.top_ + reveal.bottom +
                          detail::roundToPixel(inset.bottom_ + storage_->contentSize_.height, scale);
    const double end =
        reveal.top + extent > height && extent - collapse < height ? collapse - inset.top_ : maximum;
    return std::max(end, detail::roundToPixel(detail::roundToPixel(-inset.top_, scale) - reveal.top, scale));
}

ipr::Point ScrollView::minimumScrollOffset() const {
    const double scale = pixelScale();
    const auto inset = adjustedContentInset();
    const auto reveal = revealableContentPadding();
    return {
        detail::roundToPixel(-inset.left_, scale) - reveal.left,
        detail::roundToPixel(-inset.top_, scale) - reveal.top
    };
}

ipr::Point ScrollView::maximumScrollOffset() const {
    // The upper ends of the same bounds: the pixel-rounded end of the content, beyond it by the revealable
    // padding, vertically as _maxTopOffsetAdjustedForRevealableContentPadding: allows. The horizontal end
    // never lies before the horizontal start.
    const double scale = pixelScale();
    const auto inset = adjustedContentInset();
    const auto reveal = revealableContentPadding();
    const auto size = bounds().size;
    const auto &content = storage_->contentSize_;
    const double minimumX = detail::roundToPixel(-inset.left_, scale) - reveal.left;
    return {
        std::max(
            minimumX, detail::roundToPixel(inset.right_ + content.width, scale) - size.width + reveal.right
        ),
        maxTopOffsetAdjustedForRevealableContentPadding(
            detail::roundToPixel(inset.bottom_ + content.height, scale) - size.height + reveal.bottom
        )
    };
}

ipr::Point ScrollView::clampScrollOffsetToBounds(ipr::Point offset) const {
    return clamp(offset, minimumScrollOffset(), maximumScrollOffset());
}

void ScrollView::setProgrammaticScrollEnabled(bool enabled) {
    storage_->programmaticScrollEnabled_ = enabled;
}

bool ScrollView::shouldAdjustLayoutToCollapseTopSpacing() const {
    return storage_->collapsesTopSpacing_;
}

void ScrollView::setShouldAdjustLayoutToCollapseTopSpacing(bool collapses) {
    // A change tells the view its layout adjustments changed.
    if (collapses == storage_->collapsesTopSpacing_) {
        return;
    }
    storage_->collapsesTopSpacing_ = collapses;
    layoutAdjustmentsDidChange();
}

void ScrollView::setFlipsHorizontalAxis(bool flips) {
    const bool previous = flipsHorizontalAxis();
    View::setFlipsHorizontalAxis(flips);
    if (flips != previous) {
        layoutDonatedTitleView();
    }
}

void ScrollView::setDonatedTitleView(const std::shared_ptr<View> &view) {
    storage_->donatedTitleView_ = view;
    layoutDonatedTitleView();
}

void ScrollView::layoutDonatedTitleView() {
    if (const auto view = storage_->donatedTitleView_.lock()) {
        view->setFlipsHorizontalAxis(flipsHorizontalAxis());
    }
}

void ScrollView::layoutAdjustmentsDidChange() {
}

ipr::Point ScrollView::minimumContentOffset() const {
    const auto inset = adjustedContentInset();
    return {-inset.left_, -inset.top_};
}

ipr::Point ScrollView::maximumContentOffset() const {
    const auto inset = adjustedContentInset();
    const auto minimum = minimumContentOffset();
    return {
        std::max(minimum.x, storage_->contentSize_.width + inset.right_ - bounds().size.width),
        std::max(minimum.y, storage_->contentSize_.height + inset.bottom_ - bounds().size.height)
    };
}

void ScrollView::addScrollObserver(const std::shared_ptr<ScrollViewDelegate> &observer) {
    removeScrollObserver(observer);
    storage_->observers_.push_back(observer);
}

void ScrollView::removeScrollObserver(const std::shared_ptr<ScrollViewDelegate> &observer) {
    auto &observers = storage_->observers_;
    observers.erase(
        std::remove_if(
            observers.begin(),
            observers.end(),
            [&](const auto &entry) { return entry.expired() || entry.lock() == observer; }
        ),
        observers.end()
    );
}

void ScrollView::notifyObservers(const std::function<void(ScrollViewDelegate &)> &notification) {
    // Observers hear first, so a navigation bar can retarget the end of a drag before the delegate sees
    // the target.
    const auto observers = storage_->observers_;
    for (const auto &entry : observers) {
        if (auto observer = entry.lock()) {
            notification(*observer);
        }
    }
    if (auto observer = delegate()) {
        notification(*observer);
    }
}

void ScrollView::setDelegate(const std::shared_ptr<ScrollViewDelegate> &delegate) {
    storage_->delegate_ = delegate;
}

std::shared_ptr<ScrollViewDelegate> ScrollView::delegate() const {
    return storage_->delegate_.lock();
}

void ScrollView::applyContentOffset(ipr::Point offset) {
    const double scale = pixelScale();
    offset = {detail::roundToPixel(offset.x, scale), detail::roundToPixel(offset.y, scale)};
    if (!storage_->programmaticScrollEnabled_ || contentOffset() == offset) {
        storage_->skipsStartOffsetAdjustment_ = false;
        return;
    }
    auto rect = bounds();
    rect.origin = offset;
    View::performWithoutAnimation([&] { setBounds(rect); });
    storage_->skipsStartOffsetAdjustment_ = false;
    updateScrollIndicators();
    updateTopEdgeEffect();
    notifyObservers([&](ScrollViewDelegate &observer) { observer.scrollViewDidScroll(*this); });
}

void ScrollView::setBounds(ipr::Rect rect) {
    auto &s = *storage_;
    const auto previous = bounds();
    if (rect == previous) {
        return;
    }
    const bool moving = s.dragging_ || s.decelerating_ || s.animating_;
    if (moving && !s.skipsStartOffsetAdjustment_) {
        const ipr::Point delta{rect.origin.x - previous.origin.x, rect.origin.y - previous.origin.y};
        const auto shift = [&](ipr::Point &point) {
            point.x += delta.x;
            point.y += delta.y;
        };
        shift(s.dragOrigin_);
        if (s.animating_) {
            shift(s.animationOrigin_);
            shift(s.target_);
        } else if (s.paging_) {
            shift(s.target_);
        } else {
            if (s.targetsX_) {
                s.target_.x += delta.x;
            }
            if (s.targetsY_) {
                s.target_.y += delta.y;
            }
        }
        shift(s.lastUpdateOffset_);
    }
    s.skipsStartOffsetAdjustment_ = false;
    View::setBounds(rect);
}

void ScrollView::stopScrollingNotify(bool notify, bool pin) {
    // The velocity, the repeated-fling acceleration, the page directions, the bouncing flags and both
    // dragging flags reset, so isDragging reads NO from here. Pinning moves a paging view onto its page
    // (the one a stationary release selects when no deceleration chose one) and the content into its
    // range.
    auto &s = *storage_;
    const bool wasDecelerating = s.decelerating_;
    ++s.revision_;
    s.dragging_ = false;
    s.panUpdated_ = false;
    s.horizontalBouncing_ = false;
    s.verticalBouncing_ = false;
    s.decelerating_ = false;
    s.decelerationPaused_ = false;
    s.animating_ = false;
    s.scrollingToTop_ = false;
    s.targetsX_ = false;
    s.targetsY_ = false;
    s.velocity_ = {};
    s.timestamp_.reset();
    s.fastScrollCount_ = 0;
    s.fastScrollMultiplier_ = 1;
    s.pagingDirectionX_ = detail::PagingDirection::None;
    s.pagingDirectionY_ = detail::PagingDirection::None;
    if (pin) {
        if (s.paging_ && !contentOffsetIsAtPagingBoundary(contentOffset())) {
            if (!wasDecelerating) {
                prepareToPage({});
            }
            applyContentOffset(s.target_);
        }
        adjustContentOffsetIfNecessary();
    }
    if (wasDecelerating && notify) {
        notifyObservers([&](ScrollViewDelegate &observer) { observer.scrollViewDidEndDecelerating(*this); });
    }
}

void ScrollView::setContentOffset(ipr::Point offset, bool animated) {
    if (!finite(offset)) {
        throw std::invalid_argument("Content offset must be finite");
    }
    const auto lifetime = shared_from_this();
    auto &s = *storage_;
    if (!s.programmaticScrollEnabled_) {
        return;
    }
    if (s.decelerating_ || s.animating_) {
        const auto revision = s.revision_ + 1;
        stopScrollingNotify(true, false);
        if (revision != s.revision_) {
            return;
        }
    }
    if (!animated || contentOffset() == offset) {
        applyContentOffset(offset);
        return;
    }
    s.animationOrigin_ = contentOffset();
    s.target_ = offset;
    s.animationElapsed_ = 0;
    s.animationDuration_ = 0.3;
    s.animationForDiscreteScroll_ = false;
    s.animating_ = true;
    setNeedsAnimationUpdate();
}

void ScrollView::setContentOffset(
    ipr::Point offset, double duration, AnimationCurve, bool forDiscreteScroll
) {
    if (!finite(offset)) {
        throw std::invalid_argument("Content offset must be finite");
    }
    if (duration <= 0) {
        setContentOffset(offset, false);
        return;
    }
    const auto lifetime = shared_from_this();
    auto &s = *storage_;
    if (!s.programmaticScrollEnabled_) {
        return;
    }
    // _scrollHeartbeat: a running deceleration stops; a running animation stops without telling the
    // delegate
    // (_stopScrollingAndZoomingAnimationsPinningToContentViewport:tramplingAnimationDependentFlags:).
    if (s.decelerating_) {
        const auto revision = s.revision_ + 1;
        stopScrollingNotify(true, false);
        if (revision != s.revision_) {
            return;
        }
    }
    s.animating_ = false;
    const double scale = pixelScale();
    const ipr::Point rounded{detail::roundToPixel(offset.x, scale), detail::roundToPixel(offset.y, scale)};
    if (rounded == contentOffset()) {
        return;
    }
    if (!window()) {
        applyContentOffset(offset);
        return;
    }
    // _animateScrollToContentOffset:animationCurve:animationAdjustsForContentOffsetDelta:animation:
    // animationConfigurator:. Only the ease-in-out curve (0) is built.
    s.animationOrigin_ = contentOffset();
    s.target_ = offset;
    s.animationElapsed_ = 0;
    s.animationDuration_ = duration;
    s.animationForDiscreteScroll_ = forDiscreteScroll;
    s.animating_ = true;
    setNeedsAnimationUpdate();
}

bool ScrollView::supportsPointerDragScrolling() const {
    return storage_->supportsPointerDragScrolling_;
}

void ScrollView::setSupportsPointerDragScrolling(bool supports) {
    storage_->supportsPointerDragScrolling_ = supports;
}

void ScrollView::resetDiscreteFastScroll() {
    auto &s = *storage_;
    s.discreteFastScrollCount_ = 0;
    s.discreteFastScrollMultiplier_ = 1;
    s.discreteFastScrollEndTime_ = 0;
}

bool ScrollView::isBouncing() const {
    return storage_->horizontalBouncing_ || storage_->verticalBouncing_;
}

bool ScrollView::canScrubWithTouch(const Touch &touch) const {
    const auto self = std::const_pointer_cast<View>(shared_from_this());
    const auto location = touch.locationInView(self);
    const bool scrubs = location && scrubbingAxisForPoint(*location) != Axis::Neither;
    if (!touch.isPointerTouch()) {
        const auto &knob = storage_->knob_;
        return scrubs && knob && knob->state() != GestureState::Possible;
    }
    return scrubs;
}

void ScrollView::setContentSize(ipr::Size size) {
    if (!std::isfinite(size.width) || !std::isfinite(size.height) || size.width < 0 || size.height < 0) {
        throw std::invalid_argument("Content size must be finite and nonnegative");
    }
    auto &s = *storage_;
    if (size == s.contentSize_) {
        return;
    }
    if (s.tracking_) {
        const double scale = pixelScale();
        const auto inset = adjustedContentInset();
        const auto viewport = bounds().size;
        const auto offset = contentOffset();
        const auto translation =
            s.pan_ ? s.pan_->translationInView(shared_from_this()).value_or(ipr::Point{}) : ipr::Point{};
        const auto restarts =
            [&](double position, double before, double after, double length, double previous, double next) {
                const double minimum = detail::roundToPixel(-before, scale);
                if (position < minimum) {
                    return false;
                }
                const double previousEnd =
                    std::max(minimum, detail::roundToPixel(after + previous, scale) - length);
                if (position <= previousEnd) {
                    return false;
                }
                const double nextEnd = std::max(minimum, detail::roundToPixel(after + next, scale) - length);
                return position <= nextEnd;
            };
        if (size.width != s.contentSize_.width &&
            restarts(offset.x, inset.left_, inset.right_, viewport.width, s.contentSize_.width, size.width)) {
            s.dragOrigin_.x = offset.x + translation.x - s.translationOrigin_.x;
        }
        if (size.height != s.contentSize_.height &&
            restarts(
                offset.y, inset.top_, inset.bottom_, viewport.height, s.contentSize_.height, size.height
            )) {
            s.dragOrigin_.y = offset.y + translation.y - s.translationOrigin_.y;
        }
    }
    s.contentSize_ = size;
    s.geometryChanged_ = true;
    ++s.revision_;
    setNeedsLayout();
    adjustContentOffsetIfNecessary();
    updateSystemContentInset();
}

void ScrollView::setContentInset(ScrollViewInsets inset) {
    if (!std::isfinite(inset.top_) || !std::isfinite(inset.left_) || !std::isfinite(inset.bottom_) ||
        !std::isfinite(inset.right_)) {
        throw std::invalid_argument("Content inset must be finite");
    }
    if (inset == storage_->inset_) {
        return;
    }
    storage_->inset_ = inset;
    storage_->geometryChanged_ = true;
    ++storage_->revision_;
    setNeedsLayout();
    adjustContentOffsetIfNecessary();
    notifyAdjustedContentInsetChange();
}

void ScrollView::scrollRectToVisible(ipr::Rect rect, bool animated) {
    if (!finite(rect.origin) || !std::isfinite(rect.size.width) || !std::isfinite(rect.size.height) ||
        rect.size.width < 0 || rect.size.height < 0) {
        throw std::invalid_argument("Scroll rectangle must be finite and nonnegative");
    }
    const auto inset = adjustedContentInset();
    auto offset = contentOffset();
    const auto adjust =
        [](double offset, double start, double length, double viewport, double before, double after) {
            const double available = std::max(0.0, viewport - before - after);
            if (length > available) {
                length = available;
            }
            if (start < offset + before) {
                return start - before;
            }
            if (start + length > offset + viewport - after) {
                return start + length - viewport + after;
            }
            return offset;
        };
    offset.x =
        adjust(offset.x, rect.origin.x, rect.size.width, bounds().size.width, inset.left_, inset.right_);
    offset.y =
        adjust(offset.y, rect.origin.y, rect.size.height, bounds().size.height, inset.top_, inset.bottom_);
    setContentOffset(clamp(offset, minimumContentOffset(), maximumContentOffset()), animated);
}

bool ScrollView::isScrollEnabled() const {
    return storage_->enabled_;
}

void ScrollView::setScrollEnabled(bool enabled) {
    auto &s = *storage_;
    if (s.enabled_ == enabled) {
        return;
    }
    const auto lifetime = shared_from_this();
    s.enabled_ = enabled;
    if (s.pan_) {
        s.pan_->setEnabled(enabled);
    }
    if (s.delay_) {
        s.delay_->setEnabled(enabled && s.delaysContentTouches_);
    }
    if (s.knob_) {
        s.knob_->setEnabled(enabled);
    }
    if (!enabled) {
        // A drag in progress ends; a deceleration stops.
        const bool wasDragging = s.tracking_ && s.panUpdated_;
        s.tracking_ = false;
        stopScrollingNotify(true, false);
        if (wasDragging) {
            notifyObservers([&](ScrollViewDelegate &observer) {
                observer.scrollViewDidEndDragging(*this, false);
            });
        }
    }
    updateSystemContentInset();
    setNeedsLayout();
}

bool ScrollView::bounces() const {
    return storage_->bounces_;
}

void ScrollView::setBounces(bool value) {
    storage_->bounces_ = value;
}

bool ScrollView::alwaysBounceHorizontal() const {
    return storage_->alwaysHorizontal_;
}

void ScrollView::setAlwaysBounceHorizontal(bool enabled) {
    storage_->alwaysHorizontal_ = enabled;
    updateSystemContentInset();
}

bool ScrollView::alwaysBounceVertical() const {
    return storage_->alwaysVertical_;
}

void ScrollView::setAlwaysBounceVertical(bool enabled) {
    storage_->alwaysVertical_ = enabled;
    updateSystemContentInset();
}

bool ScrollView::isDirectionalLockEnabled() const {
    return storage_->directionalLock_;
}

void ScrollView::setDirectionalLockEnabled(bool enabled) {
    storage_->directionalLock_ = enabled;
}

bool ScrollView::isPagingEnabled() const {
    return storage_->paging_;
}

void ScrollView::setPagingEnabled(bool enabled) {
    if (storage_->paging_ == enabled) {
        return;
    }
    const auto lifetime = shared_from_this();
    stopScrollingNotify(true, false);
    storage_->paging_ = enabled;
}

bool ScrollView::showsHorizontalScrollIndicator() const {
    return storage_->showsHorizontal_;
}

void ScrollView::setShowsHorizontalScrollIndicator(bool visible) {
    storage_->showsHorizontal_ = visible;
    updateScrollIndicators();
}

bool ScrollView::showsVerticalScrollIndicator() const {
    return storage_->showsVertical_;
}

void ScrollView::setShowsVerticalScrollIndicator(bool visible) {
    storage_->showsVertical_ = visible;
    updateScrollIndicators();
}

ScrollViewIndicatorStyle ScrollView::indicatorStyle() const {
    return storage_->indicatorStyle_;
}

void ScrollView::setIndicatorStyle(ScrollViewIndicatorStyle style) {
    auto &s = *storage_;
    s.indicatorStyle_ = style;
    for (const auto &indicator : {s.horizontalIndicator_, s.verticalIndicator_}) {
        if (indicator) {
            indicator->setFillColor(indicatorColor(style));
        }
    }
}

EdgeInsets ScrollView::verticalScrollIndicatorInsets() const {
    return storage_->verticalIndicatorInsets_.value_or(storage_->indicatorInsets_);
}

void ScrollView::setVerticalScrollIndicatorInsets(EdgeInsets insets) {
    storage_->verticalIndicatorInsets_ = insets;
    updateScrollIndicators();
}

EdgeInsets ScrollView::horizontalScrollIndicatorInsets() const {
    return storage_->horizontalIndicatorInsets_.value_or(storage_->indicatorInsets_);
}

void ScrollView::setHorizontalScrollIndicatorInsets(EdgeInsets insets) {
    storage_->horizontalIndicatorInsets_ = insets;
    updateScrollIndicators();
}

void ScrollView::setScrollIndicatorInsets(EdgeInsets insets) {
    // Both axes follow the shared insets again.
    storage_->indicatorInsets_ = insets;
    storage_->verticalIndicatorInsets_.reset();
    storage_->horizontalIndicatorInsets_.reset();
    updateScrollIndicators();
}

bool ScrollView::automaticallyAdjustsScrollIndicatorInsets() const {
    return storage_->adjustsIndicatorInsets_;
}

void ScrollView::setAutomaticallyAdjustsScrollIndicatorInsets(bool adjusts) {
    storage_->adjustsIndicatorInsets_ = adjusts;
    updateScrollIndicators();
}

double ScrollView::pixelScale() const {
    const double scale = traitCollection().displayScale;
    return scale > 0 ? scale : 0;
}

bool ScrollView::canScrollHorizontally() const {
    const auto &s = *storage_;
    const auto inset = adjustedContentInset();
    return s.contentSize_.width + inset.left_ + inset.right_ > bounds().size.width + 0.0001 ||
           (s.alwaysHorizontal_ && s.bounces_);
}

bool ScrollView::canScrollVertically() const {
    const auto &s = *storage_;
    const auto inset = adjustedContentInset();
    return s.contentSize_.height + inset.top_ + inset.bottom_ > bounds().size.height + 0.0001 ||
           (s.alwaysVertical_ && s.bounces_);
}

bool ScrollView::catchesScrollingAtTouchDown() const {
    const auto offset = contentOffset();
    return storage_->enabled_ &&
           (storage_->decelerationPaused_ || clampScrollOffsetToBounds(offset) != offset);
}

void ScrollView::flashScrollIndicators() {
    // The indicators fade in from transparent over 0.5 seconds and hide after a second.
    auto &s = *storage_;
    updateScrollIndicators();
    for (const auto &[indicator, frame] :
         {std::pair{s.verticalIndicator_, s.verticalFrame_},
          std::pair{s.horizontalIndicator_, s.horizontalFrame_}}) {
        if (!indicator || !frame) {
            continue;
        }
        View::performWithoutAnimation([&] { indicator->setAlpha(0); });
        View::animate(indicatorFlashDuration, 0, AnimationOptions(AnimationCurve::EaseInOut), [&] {
            indicator->setAlpha(1);
        });
    }
    scheduleScrollIndicatorHiding(indicatorHideDelay, indicatorFlashDuration);
}

void ScrollView::revealScrollIndicators() {
    // While a drag or deceleration runs the indicators are shown at once and pending hides are dropped.
    auto &s = *storage_;
    s.hideDelay_.reset();
    s.hideArmedAt_.reset();
    for (const auto &[indicator, frame] :
         {std::pair{s.verticalIndicator_, s.verticalFrame_},
          std::pair{s.horizontalIndicator_, s.horizontalFrame_}}) {
        if (indicator && frame && indicator->alpha() != 1) {
            View::performWithoutAnimation([&] { indicator->setAlpha(1); });
        }
    }
}

void ScrollView::scheduleScrollIndicatorHiding(double delay, double duration) {
    // _hideScrollIndicator:afterDelay:animated: runs from the next update.
    auto &s = *storage_;
    s.hideDelay_ = delay;
    s.hideArmedAt_.reset();
    s.hideDuration_ = duration;
    setNeedsAnimationUpdate();
}

void ScrollView::hideScrollIndicators(double duration) {
    // Indicators still showing fade out; the knob press is prompt again. The fade starts from the model
    // value.
    auto &s = *storage_;
    s.hideDelay_.reset();
    s.hideArmedAt_.reset();
    if (s.knob_) {
        s.knob_->setMinimumPressDuration(knobPressDuration);
    }
    const std::weak_ptr<View> weak = shared_from_this();
    for (const auto &indicator : {s.verticalIndicator_, s.horizontalIndicator_}) {
        if (!indicator || indicator->alpha() <= 0.05) {
            continue;
        }
        View::animate(
            duration,
            0,
            AnimationOptions(AnimationCurve::EaseInOut),
            [&] { indicator->setAlpha(0); },
            [weak, indicator](bool finished) {
                auto view = std::dynamic_pointer_cast<ScrollView>(weak.lock());
                if (!view || !finished) {
                    return;
                }
                view->storage_->lastFadeTime_ = view->storage_->indicatorClock_;
                if (view->storage_->scrubAxis_ == Axis::Neither) {
                    indicator->setExpanded(false, false);
                }
            }
        );
    }
}

void ScrollView::advanceScrollIndicators(double timestamp) {
    auto &s = *storage_;
    s.indicatorClock_ = timestamp;
    if (!s.hideDelay_) {
        return;
    }
    if (!s.hideArmedAt_) {
        s.hideArmedAt_ = timestamp;
    }
    if (timestamp - *s.hideArmedAt_ < *s.hideDelay_) {
        return;
    }
    if ((s.tracking_ && s.dragging_) || s.decelerating_ || s.scrubAxis_ != Axis::Neither) {
        // Shown while scrolling; the end of the scroll arms the hide again.
        s.hideDelay_.reset();
        s.hideArmedAt_.reset();
        return;
    }
    hideScrollIndicators(s.hideDuration_);
}

Axis ScrollView::scrubbingAxisForPoint(ipr::Point point) const {
    // Within 20 points of an indicator that shows, or faded less than 0.4 seconds ago; the vertical one
    // wins.
    const auto &s = *storage_;
    const bool recentlyFaded =
        s.lastFadeTime_ && s.indicatorClock_ && *s.indicatorClock_ - *s.lastFadeTime_ < indicatorScrubGrace;
    const auto reachable = [&](const std::shared_ptr<detail::ScrollIndicatorView> &indicator,
                               const std::optional<ipr::Rect> &frame) {
        return indicator && frame && (indicator->alpha() > 0 || recentlyFaded) &&
               distanceToRect(point, *frame) < indicatorScrubReach;
    };
    if (reachable(s.verticalIndicator_, s.verticalFrame_)) {
        return Axis::Vertical;
    }
    if (reachable(s.horizontalIndicator_, s.horizontalFrame_)) {
        return Axis::Horizontal;
    }
    return Axis::Neither;
}

void ScrollView::knobPressWillReceiveContact(ipr::Point point) {
    auto &s = *storage_;
    if (!s.knobFeedbackGenerator_) {
        // Both indicator visual styles answer -feedbackGeneratorWithView: with a click generator bound to
        // the scroll view.
        s.knobFeedbackGenerator_ = ClickFeedbackGenerator::create(shared_from_this());
    }
    if (!s.knobFeedbackGenerator_->isActive()) {
        s.knobFeedbackGenerator_->userInteractionStarted(point);
    }
}

void ScrollView::knobPressChanged() {
    auto &s = *storage_;
    const auto state = s.knob_->state();
    if (state == GestureState::Began) {
        s.scrubAxis_ = s.knob_->axis();
        s.scrubStart_ = contentOffset();
        s.knobBeganAt_ = s.indicatorClock_;
        revealScrollIndicators();
        if (const auto &indicator =
                s.scrubAxis_ == Axis::Vertical ? s.verticalIndicator_ : s.horizontalIndicator_) {
            indicator->setExpanded(true, true);
        }
        // -_beginDirectManipulationIfNecessaryWithGestureRecognizer: clicks once the press starts
        // scrubbing, at the press's location.
        if (s.knobFeedbackGenerator_) {
            const auto location = s.knob_->locationInView(shared_from_this()).value_or(ipr::Point{});
            s.knobFeedbackGenerator_->pressedDown(location);
        }
    } else if (state == GestureState::Ended || state == GestureState::Cancelled) {
        const Axis axis = s.scrubAxis_ != Axis::Neither ? s.scrubAxis_ : s.knob_->axis();
        if (axis != Axis::Neither) {
            if (const auto &indicator =
                    axis == Axis::Vertical ? s.verticalIndicator_ : s.horizontalIndicator_) {
                indicator->setExpanded(false, true);
            }
        }
        // A short press that barely moved makes the next press wait longer.
        const auto movement = s.pan_ ? s.pan_->contactMovement() : ipr::Point{};
        const bool shortTap = s.knobBeganAt_ && s.indicatorClock_ &&
                              *s.indicatorClock_ - *s.knobBeganAt_ < 0.1 &&
                              std::hypot(movement.x, movement.y) < 10;
        if (shortTap) {
            s.knob_->setMinimumPressDuration(knobDelayedPressDuration);
        }
        s.knobBeganAt_.reset();
        // -_didEndDirectManipulationWithScrubbingDirection: ends the click generator's interaction; the
        // release plays nothing.
        if (s.knobFeedbackGenerator_ && s.knobFeedbackGenerator_->isActive()) {
            s.knobFeedbackGenerator_->userInteractionEnded();
        }
        // pointerTrackingEnded() already clears tracking_ on touch-up before gesture actions run; keep
        // scrubAxis_ until endPanNormal() consumes it whenever the pan is active or ending for this drag.
        const auto panState = s.pan_ ? s.pan_->state() : GestureState::Possible;
        const bool panWillEndDrag = s.dragging_ && s.panUpdated_ &&
                                    (panState == GestureState::Began || panState == GestureState::Changed ||
                                     panState == GestureState::Ended || panState == GestureState::Cancelled);
        if (!panWillEndDrag) {
            s.scrubAxis_ = Axis::Neither;
            if (!s.decelerating_) {
                scheduleScrollIndicatorHiding(indicatorHideDelay, indicatorHideDuration);
            }
        }
    }
}

ipr::Point ScrollView::scrubbedContentOffset(ipr::Point translation) const {
    // The finger's movement along the track maps to the whole content extent; past the ends the offset
    // resists over 0.8 of the track.
    const auto &s = *storage_;
    const double scale = pixelScale();
    const auto round = [&](double value) {
        return scale > 0 ? std::floor(value) + std::round((value - std::floor(value)) * scale) / scale
                         : value;
    };
    const auto base = s.adjustsIndicatorInsets_ ? safeAreaInsets() : EdgeInsets{};
    const auto size = bounds().size;
    const auto inset = adjustedContentInset();
    auto offset = contentOffset();
    if (s.scrubAxis_ == Axis::Vertical) {
        const auto insets = add(base, verticalScrollIndicatorInsets());
        const double track =
            round(size.height) - (insets.top + indicatorInset) - (insets.bottom + indicatorInset);
        const double extent = inset.top_ + s.contentSize_.height + inset.bottom_;
        if (track > 0) {
            const double raw = s.scrubStart_.y + translation.y / track * extent;
            bool outside = false;
            offset.y = round(
                detail::rubberBandOffsetWithoutDecorationForOffset(
                    raw,
                    round(inset.bottom_ + s.contentSize_.height) - size.height,
                    round(-inset.top_),
                    0.8 * track,
                    outside
                )
            );
        }
    } else if (s.scrubAxis_ == Axis::Horizontal) {
        const auto insets = add(base, horizontalScrollIndicatorInsets());
        const double track =
            round(size.width) - (insets.left + indicatorInset) - (insets.right + indicatorInset);
        const double extent = inset.left_ + s.contentSize_.width + inset.right_;
        if (track > 0) {
            const double raw = s.scrubStart_.x + translation.x / track * extent;
            bool outside = false;
            offset.x = round(
                detail::rubberBandOffsetWithoutDecorationForOffset(
                    raw,
                    round(inset.right_ + s.contentSize_.width) - size.width,
                    round(-inset.left_),
                    0.8 * track,
                    outside
                )
            );
        }
    }
    return offset;
}

void ScrollView::updateScrollIndicators() {
    // _adjustScrollerIndicators:alwaysShowingThem: with the iOS frame computations.
    auto &s = *storage_;
    if (weak_from_this().expired()) {
        return;
    }
    const double scale = pixelScale();
    const auto round = [&](double value) {
        return scale > 0 ? std::floor(value) + std::round((value - std::floor(value)) * scale) / scale
                         : value;
    };
    const auto b = bounds();
    const auto c = adjustedContentInset();
    const auto contentSize = s.contentSize_;
    const double fractionV =
        std::min(round(b.size.height) / std::max(round(c.top_ + c.bottom_ + contentSize.height), 1e-9), 1.0);
    const double fractionH =
        std::min(round(b.size.width) / std::max(round(c.left_ + c.right_ + contentSize.width), 1e-9), 1.0);
    const bool needsV = s.showsVertical_ && fractionV <= indicatorVisibleFraction;
    const bool needsH = s.showsHorizontal_ && fractionH <= indicatorVisibleFraction;
    const double cornerAdjust = needsV && needsH ? round(6.5 - indicatorInset) : 0;
    const auto base = s.adjustsIndicatorInsets_ ? safeAreaInsets() : EdgeInsets{};
    const auto padded = [&](EdgeInsets client) {
        const auto insets = add(base, client);
        return EdgeInsets{
            insets.top + indicatorInset,
            insets.left + indicatorInset,
            insets.bottom + indicatorInset,
            insets.right + indicatorInset
        };
    };
    const double maxX = b.origin.x + b.size.width;
    const double maxY = b.origin.y + b.size.height;

    s.verticalFrame_.reset();
    if (needsV) {
        const auto i = padded(verticalScrollIndicatorInsets());
        const double track = b.size.height - i.top - i.bottom;
        double length = std::max(round(fractionV * track), indicatorMinimumLength);
        const double minimum = round(-c.top_);
        const double extent = round(c.top_ + contentSize.height + c.bottom_);
        const double range = extent - round(b.size.height);
        const double progress = range > 0 ? (b.origin.y - minimum) / range : 0;
        double y = round(b.origin.y + i.top + (track - length) * progress);
        if (b.origin.y < minimum) {
            length = std::max(length - (minimum - b.origin.y), indicatorMinimumOverscrolledLength);
        } else if (const double end = round(contentSize.height + c.bottom_); maxY > end) {
            length = std::max(length - (maxY - end), indicatorMinimumOverscrolledLength);
            y += maxY - end;
        }
        const double x = std::clamp(
            maxX - i.right - indicatorInset + cornerAdjust,
            b.origin.x + i.left,
            std::max(b.origin.x + i.left, maxX - indicatorInset - i.right)
        );
        y = std::clamp(
            y, b.origin.y + i.top, std::max(b.origin.y + i.top, maxY - length - i.bottom - cornerAdjust)
        );
        s.verticalFrame_ = ipr::Rect{x, y, detail::ScrollIndicatorView::Thickness, length};
    }
    s.horizontalFrame_.reset();
    if (needsH) {
        auto i = padded(horizontalScrollIndicatorInsets());
        if (s.verticalFrame_) {
            i.right = std::max(i.right, maxX - s.verticalFrame_->origin.x);
        }
        const double track = b.size.width - i.left - i.right;
        double length = std::max(round(fractionH * track), indicatorMinimumLength);
        const double minimum = round(-c.left_);
        const double extent = round(c.left_ + contentSize.width + c.right_);
        const double range = extent - round(b.size.width);
        const double progress = range > 0 ? (b.origin.x - minimum) / range : 0;
        double x = round(b.origin.x + i.left + (track - length) * progress);
        if (b.origin.x < minimum) {
            length = std::max(length - (minimum - b.origin.x), indicatorMinimumOverscrolledLength);
        } else if (const double end = round(contentSize.width + c.right_); maxX > end) {
            length = std::max(length - (maxX - end), indicatorMinimumOverscrolledLength);
            x += maxX - end;
        }
        const double y = maxY - i.bottom - indicatorInset;
        x = std::clamp(
            x, b.origin.x + i.left, std::max(b.origin.x + i.left, maxX - length - i.right - cornerAdjust)
        );
        s.horizontalFrame_ = ipr::Rect{x, y, length, detail::ScrollIndicatorView::Thickness};
    }

    if (!needsV && !needsH && !s.indicatorContainer_) {
        return;
    }
    if (!s.indicatorContainer_) {
        // Private views above the content, in viewport coordinates.
        s.indicatorContainer_ = std::make_shared<View>();
        s.indicatorContainer_->layer()->setName("ScrollIndicators");
        s.indicatorContainer_->setUserInteractionEnabled(false);
        addPrivateSubview(s.indicatorContainer_);
    }
    // Vertical below horizontal, each created transparent.
    const auto place = [&](std::shared_ptr<detail::ScrollIndicatorView> &indicator,
                           bool vertical,
                           const std::optional<ipr::Rect> &frame,
                           bool shown) {
        if (!shown) {
            if (indicator) {
                indicator->removeFromSuperview();
                indicator.reset();
            }
            return;
        }
        if (!indicator) {
            indicator = std::make_shared<detail::ScrollIndicatorView>(vertical);
            indicator->setFillColor(indicatorColor(s.indicatorStyle_));
            View::performWithoutAnimation([&] { indicator->setAlpha(0); });
            if (vertical && s.horizontalIndicator_) {
                s.indicatorContainer_->insertSubview(indicator, 0);
            } else {
                s.indicatorContainer_->addSubview(indicator);
            }
        }
        if (!frame) {
            // The axis no longer needs an indicator: it hides at once.
            if (indicator->alpha() != 0) {
                View::performWithoutAnimation([&] { indicator->setAlpha(0); });
            }
            return;
        }
        View::performWithoutAnimation([&] {
            indicator->setFrame(
                {frame->origin.x - b.origin.x,
                 frame->origin.y - b.origin.y,
                 frame->size.width,
                 frame->size.height}
            );
        });
    };
    place(s.verticalIndicator_, true, s.verticalFrame_, s.showsVertical_);
    place(s.horizontalIndicator_, false, s.horizontalFrame_, s.showsHorizontal_);
    if ((s.tracking_ && s.dragging_) || s.decelerating_ || s.scrubAxis_ != Axis::Neither) {
        revealScrollIndicators();
    }
}

bool ScrollView::isTracking() const {
    return storage_->tracking_;
}

bool ScrollView::isDragging() const {
    return storage_->dragging_;
}

bool ScrollView::isDecelerating() const {
    return storage_->decelerating_;
}

ipr::Point ScrollView::scrollingVelocity() const {
    const auto &s = *storage_;
    if (s.dragging_ || s.decelerating_) {
        return {s.velocity_.x * 1000, s.velocity_.y * 1000};
    }
    return {};
}

double ScrollView::decelerationRate() const {
    return storage_->rate_;
}

void ScrollView::setDecelerationRate(double rate) {
    if (!std::isfinite(rate) || rate <= 0 || rate >= 1) {
        throw std::invalid_argument("Deceleration rate must be between zero and one");
    }
    storage_->rate_ = rate;
}

void ScrollView::ensurePanGestureRecognizer() {
    if (storage_->pan_) {
        return;
    }
    auto pan = std::make_shared<detail::ScrollViewPanGestureRecognizer>();
    pan->setEnabled(isScrollEnabled());
    pan->setDelaysTouchesEnded(false);
    const auto self = std::static_pointer_cast<ScrollView>(shared_from_this());
    pan->addTarget(self, &ScrollView::handlePan);
    // The knob press and the pan recognize together: the press starts scrubbing, the pan moves it.
    auto knob = std::make_shared<detail::ScrollViewKnobLongPressGestureRecognizer>();
    knob->setEnabled(isScrollEnabled());
    knob->addTarget(self, &ScrollView::knobPressChanged);
    const std::weak_ptr<GestureRecognizer> weakPan = pan;
    const std::weak_ptr<GestureRecognizer> weakKnob = knob;
    pan->setSimultaneousRecognition([weakKnob](const std::shared_ptr<GestureRecognizer> &other) {
        return other == weakKnob.lock();
    });
    knob->setSimultaneousRecognition([weakPan](const std::shared_ptr<GestureRecognizer> &other) {
        return other == weakPan.lock();
    });
    storage_->knob_ = knob;
    addGestureRecognizer(knob);
    storage_->pan_ = pan;
    addGestureRecognizer(pan);
    auto delay = std::make_shared<detail::ScrollViewDelayedTouchesBeganGestureRecognizer>();
    delay->setEnabled(isScrollEnabled() && storage_->delaysContentTouches_);
    storage_->delay_ = delay;
    addGestureRecognizer(delay);
}

bool ScrollView::delaysContentTouches() const {
    return storage_->delaysContentTouches_;
}

void ScrollView::setDelaysContentTouches(bool delays) {
    storage_->delaysContentTouches_ = delays;
    if (storage_->delay_) {
        storage_->delay_->setEnabled(delays && isScrollEnabled());
    }
}

std::shared_ptr<PanGestureRecognizer> ScrollView::panGestureRecognizer() {
    ensurePanGestureRecognizer();
    return storage_->pan_;
}

std::shared_ptr<View> ScrollView::hitTest(ipr::Point point) {
    ensurePanGestureRecognizer();
    return View::hitTest(point);
}

void ScrollView::rebaseDragging() {
    auto &s = *storage_;
    const auto minimum = minimumContentOffset();
    const auto maximum = maximumContentOffset();
    const auto offset = contentOffset();
    const auto size = bounds().size;
    s.dragOrigin_ = {
        detail::offsetWithoutDecorationForRubberBandOffset(offset.x, maximum.x, minimum.x, size.width),
        detail::offsetWithoutDecorationForRubberBandOffset(offset.y, maximum.y, minimum.y, size.height)
    };
    s.translationOrigin_ =
        s.pan_ ? s.pan_->translationInView(shared_from_this()).value_or(ipr::Point{}) : ipr::Point{};
}

void ScrollView::beginTrackingWithEvent(double timestamp, ScrollDeviceCategory category) {
    auto &s = *storage_;
    s.currentScrollDeviceCategory_ = category;
    if (s.tracking_ || (!canScrollHorizontally() && !canScrollVertically())) {
        return;
    }
    const auto offset = contentOffset();
    const bool outside = clamp(offset, minimumContentOffset(), maximumContentOffset()) != offset;
    const bool moving = s.decelerating_ && s.velocity_ != ipr::Point{};
    if (s.decelerating_ && !s.animating_ && !outside) {
        ++s.revision_;
        s.decelerationPaused_ = true;
        s.timestamp_.reset();
    } else {
        stopScrollingNotify(true, false);
    }
    // The touch starts a new drag: the pan has not updated yet, the bounce flags clear, and isDragging
    // stays set only while the caught view still has a velocity.
    s.panUpdated_ = false;
    s.horizontalBouncing_ = false;
    s.verticalBouncing_ = false;
    if (s.velocity_ == ipr::Point{}) {
        s.dragging_ = false;
    }
    // The acceleration of repeated flings carries over only to a drag that catches the moving view
    // within a second of the fast release that threw it.
    if (!s.decelerationPaused_ || !moving || timestamp > s.fastScrollEndTime_ + 1) {
        s.fastScrollCount_ = 0;
        s.fastScrollMultiplier_ = 1;
    }
    s.fastScrollStartMultiplier_ = s.fastScrollMultiplier_;
    // The discrete scroll's acceleration ends DiscreteFastScrollTimeout (1.5 s) after its last fast event.
    if (s.discreteFastScrollEndTime_ == 0 || timestamp > s.discreteFastScrollEndTime_ + 1.5) {
        resetDiscreteFastScroll();
    }
    s.discreteFastScrollStartMultiplier_ = s.discreteFastScrollMultiplier_;
    s.tracking_ = true;
    rebaseDragging();
    s.translationOrigin_ = {};
}

void ScrollView::pointerTrackingEnded() {
    auto &s = *storage_;
    const bool wasTracking = s.tracking_;
    s.tracking_ = false;
    if (s.decelerationPaused_ && !s.panUpdated_) {
        // A contact that never became a drag of this view releases the paused deceleration.
        stopScrollingNotify(true, false);
    }
    if (wasTracking && !s.panUpdated_ && !s.decelerating_ && !s.animating_ && s.enabled_ &&
        clampScrollOffsetToBounds(contentOffset()) != contentOffset()) {
        s.velocity_ = {};
        s.target_ = clampScrollOffsetToBounds(contentOffset());
        s.decelerating_ = true;
        // _startTimer: starts the clock at the media time the lift is handled.
        s.timestamp_ = mediaTime(s.pan_->eventTimestamp());
        s.lastUpdateOffset_ = contentOffset();
        startTimer(true);
    }
}

void ScrollView::cancelTouchTracking() {
    auto &s = *storage_;
    if (!s.tracking_) {
        return;
    }
    const auto lifetime = shared_from_this();
    const bool wasDragging = s.dragging_;
    s.tracking_ = false;
    s.dragging_ = false;
    s.scrubAxis_ = Axis::Neither;
    const auto revision = s.revision_ + 1;
    stopScrollingNotify(true, wasDragging);
    if (revision != s.revision_) {
        return;
    }
    scheduleScrollIndicatorHiding(indicatorHideDelay, indicatorHideDuration);
    if (!wasDragging || revision != s.revision_) {
        return;
    }
    const auto offset = contentOffset();
    auto target = offset;
    notifyObservers([&](ScrollViewDelegate &observer) {
        observer.scrollViewWillEndDragging(*this, {}, target);
    });
    if (revision != s.revision_) {
        return;
    }
    if (finite(target) && target != contentOffset()) {
        applyContentOffset(target);
    }
    notifyObservers([&](ScrollViewDelegate &observer) { observer.scrollViewDidEndDragging(*this, false); });
}

void ScrollView::handlePan() {
    // A beginning pan clears the velocity history before the update; an ending pan, and a cancelled one
    // alike, selects the page with the drag's last velocity and ends the pan. A cancelled touch has
    // already ended the drag through cancelTouchTracking.
    auto &s = *storage_;
    const auto state = s.pan_->state();
    if (state == GestureState::Ended || state == GestureState::Cancelled) {
        if (s.dragging_ && s.paging_) {
            ipr::Point pagingVelocity = s.velocity_;
            if (s.scrubAxis_ != Axis::Neither) {
                const double speed = s.velocity_.x * s.velocity_.x + s.velocity_.y * s.velocity_.y;
                if (speed < 0.0625) {
                    pagingVelocity = {};
                } else {
                    const double scale = pixelScale();
                    const auto inset = adjustedContentInset();
                    const auto size = bounds().size;
                    if (s.scrubAxis_ == Axis::Vertical) {
                        pagingVelocity = {
                            0,
                            thrownScrubVelocity(
                                s.velocity_.y,
                                inset.top_ + s.contentSize_.height + inset.bottom_,
                                size.height,
                                scale
                            )
                        };
                    } else {
                        pagingVelocity = {
                            thrownScrubVelocity(
                                s.velocity_.x,
                                inset.left_ + s.contentSize_.width + inset.right_,
                                size.width,
                                scale
                            ),
                            0
                        };
                    }
                }
            }
            prepareToPage(pagingVelocity);
        }
        endPanNormal(s.pan_->eventTimestamp());
        return;
    }
    if (state == GestureState::Began) {
        s.velocity_ = {};
        s.previousVelocity_ = {};
    }
    updatePanGesture();
}

void ScrollView::updatePanGesture() {
    auto &s = *storage_;
    auto pan = s.pan_;
    const auto scrollEvent = pan->activeScrollEvent();
    if (pan->numberOfTouches() != 0 && pan->firstActiveTouchIsPointerTouch() &&
        s.scrubAxis_ == Axis::Neither && !s.supportsPointerDragScrolling_) {
        return;
    }
    // It marks the touch sequence's first update and sets the flag isDragging reports on every update.
    s.panUpdated_ = true;
    s.dragging_ = true;
    if (pan->state() == GestureState::Began) {
        s.tracking_ = true;
        s.scrubStart_ = contentOffset();
        // A press on the indicator waits longer while the drag lasts (_setKnobInteractionGestureDelayed:).
        if (s.knob_ && s.scrubAxis_ == Axis::Neither) {
            s.knob_->setMinimumPressDuration(knobDelayedPressDuration);
        }
        revealScrollIndicators();
        const auto revision = s.revision_;
        notifyObservers([&](ScrollViewDelegate &observer) { observer.scrollViewWillBeginDragging(*this); });
        if (revision != s.revision_ || !s.enabled_ || !s.panUpdated_) {
            return;
        }
    }
    // The scroll velocity is the pan's, scaled by _velocityScaleFactor (0.001) and reversed, the previous
    // one kept for the release; an axis that cannot scroll has none. The offset is the start offset less
    // the translation, resisted past the ends.
    s.previousVelocity_ = s.velocity_;
    const auto panVelocity = pan->velocityInView(shared_from_this()).value_or(ipr::Point{});
    s.velocity_ = {-panVelocity.x * 0.001, -panVelocity.y * 0.001};
    // A discrete scroll animates each step to its offset over DiscreteScrollAnimationDuration (0.067 s) while
    // DiscreteScrollAnimationEnabled (on by default) holds, Reduce Motion is off and the view is in a
    // window; otherwise the offset is set at once. UiUi has no Reduce Motion setting.
    const bool discrete = scrollEvent && scrollEvent->scrollType() == ScrollType::Discrete;
    const bool animatesDiscreteScroll = discrete && window() != nullptr;
    const auto translation = pan->translationInView(shared_from_this()).value_or(ipr::Point{});
    auto offset = contentOffset();
    bool outsideX = false;
    bool outsideY = false;
    if (s.scrubAxis_ != Axis::Neither) {
        offset = scrubbedContentOffset(translation);
    } else {
        offset = rubberBandContentOffsetForOffset(
            {s.dragOrigin_.x - translation.x + s.translationOrigin_.x,
             s.dragOrigin_.y - translation.y + s.translationOrigin_.y},
            outsideX,
            outsideY
        );
    }
    if (!canScrollHorizontally()) {
        s.velocity_.x = 0;
    }
    if (!canScrollVertically()) {
        s.velocity_.y = 0;
    }
    // A paging drag clears a page direction its translation opposes. Reversing, moving past an end or
    // slower than 0.13 points per millisecond ends the acceleration of repeated flings; after three fast
    // flings it grows with the drag's distance, by 0.5 more per further fling.
    const auto velocity = s.velocity_;
    if (s.paging_) {
        const auto opposed = [](double movement, detail::PagingDirection &direction) {
            if ((movement > 0 && direction == detail::PagingDirection::Increasing) ||
                (movement < 0 && direction == detail::PagingDirection::Decreasing)) {
                direction = detail::PagingDirection::None;
            }
        };
        opposed(translation.x, s.pagingDirectionX_);
        opposed(translation.y, s.pagingDirectionY_);
    }
    if (velocity.x != 0 || velocity.y != 0) {
        const bool reversedX = velocity.x != 0 && (outsideX || (velocity.x >= 0) != s.lastVelocityPositiveX_);
        const bool reversedY = velocity.y != 0 && (outsideY || (velocity.y >= 0) != s.lastVelocityPositiveY_);
        if (reversedX || reversedY || velocity.x * velocity.x + velocity.y * velocity.y < 0.0169) {
            if (s.fastScrollCount_ >= 1) {
                s.fastScrollCount_ = 0;
                s.fastScrollMultiplier_ = 1;
            }
            s.pagingDirectionX_ = detail::PagingDirection::None;
            s.pagingDirectionY_ = detail::PagingDirection::None;
        }
    }
    if (velocity.x != 0) {
        s.lastVelocityPositiveX_ = velocity.x >= 0;
    }
    if (velocity.y != 0) {
        s.lastVelocityPositiveY_ = velocity.y >= 0;
    }
    if (discrete) {
        // A discrete scroll's acceleration: its velocity (or, on an axis without one, its translation)
        // reversing, moving past an end, or a speed under 0.13 points per millisecond ends it. Events at
        // DiscreteFastScrollTriggerVelocity (0.6 points per millisecond) or faster, at least
        // DiscreteFastScrollIntervalBetweenEvents (0.075 s) after the previous fast one, count; from three
        // the translation is multiplied by up to 16, by DiscreteFastScrollDistanceScale (240 points) of
        // distance, and the drag restarts from the current offset.
        const auto including =
            pan->velocityIncludingDiscreteScrollInView(shared_from_this()).value_or(ipr::Point{});
        const ipr::Point scaled{including.x * 0.001, including.y * 0.001};
        const double speed = std::hypot(scaled.x, scaled.y);
        const double directionX = scaled.x != 0 ? scaled.x : translation.x;
        const double directionY = scaled.y != 0 ? scaled.y : translation.y;
        const bool reversedX = directionX != 0 && (outsideX || (directionX >= 0) != s.lastVelocityPositiveX_);
        const bool reversedY = directionY != 0 && (outsideY || (directionY >= 0) != s.lastVelocityPositiveY_);
        if (reversedX || reversedY || (speed < 0.13 && speed > 0)) {
            resetDiscreteFastScroll();
        }
        if (directionX != 0) {
            s.lastVelocityPositiveX_ = directionX >= 0;
        }
        if (directionY != 0) {
            s.lastVelocityPositiveY_ = directionY >= 0;
        }
        if (speed >= 0.6) {
            const double eventTime = scrollEvent->timestamp();
            if (s.discreteFastScrollLastHighVelocityEventTime_ != 0 &&
                eventTime >= s.discreteFastScrollLastHighVelocityEventTime_ + 0.075) {
                ++s.discreteFastScrollCount_;
                s.discreteFastScrollEndTime_ = eventTime;
            }
            s.discreteFastScrollLastHighVelocityEventTime_ = eventTime;
        }
    }
    if (discrete && s.fastScrollCount_ <= 2) {
        if (s.discreteFastScrollCount_ >= 3) {
            const double distance = std::hypot(
                offset.x - (s.dragOrigin_.x + s.translationOrigin_.x),
                offset.y - (s.dragOrigin_.y + s.translationOrigin_.y)
            );
            if (distance > 0) {
                const double multiplier = std::min(
                    s.discreteFastScrollStartMultiplier_ +
                        ((s.discreteFastScrollCount_ - 3) * 0.5 + 1) * std::min(distance / 240.0, 0.9),
                    16.0
                );
                if (s.discreteFastScrollMultiplier_ != multiplier) {
                    s.discreteFastScrollMultiplier_ = multiplier;
                    s.dragOrigin_ = contentOffset();
                    s.translationOrigin_ = {};
                    pan->setTranslation({});
                    pan->setDiscreteFastScrollMultiplier(multiplier);
                }
            }
        }
    } else if (s.fastScrollCount_ >= 3) {
        const double dx = canScrollHorizontally() ? offset.x - (s.dragOrigin_.x + s.translationOrigin_.x) : 0;
        const double dy = canScrollVertically() ? offset.y - (s.dragOrigin_.y + s.translationOrigin_.y) : 0;
        const double distance = std::hypot(dx, dy);
        s.fastScrollMultiplier_ = std::min(
            s.fastScrollStartMultiplier_ +
                ((s.fastScrollCount_ - 3) * 0.5 + 1) * std::min(distance / 240.0, 0.9),
            16.0
        );
    }
    if (animatesDiscreteScroll) {
        // A step whose offset the running animation already heads for leaves it; otherwise the animation
        // is replaced (_beingReplacedForDiscreteScroll).
        if (!s.animating_ || s.target_ != offset) {
            setContentOffset(offset, 0.067, AnimationCurve::EaseInOut, true);
        }
    } else {
        s.skipsStartOffsetAdjustment_ = true;
        applyContentOffset(offset);
    }
    // _lastUpdateTime, which the release compares with its own time.
    s.lastUpdateTime_ = mediaTime(pan->eventTimestamp());
}

ipr::Point
ScrollView::rubberBandContentOffsetForOffset(ipr::Point offset, bool &outsideX, bool &outsideY) const {
    // An axis that cannot scroll keeps the current offset. Without bounces the offset is rounded to the
    // pixel and clamped to the range; with them it is resisted past the ends over the viewport's rounded
    // extent, then rounded.
    const auto &s = *storage_;
    const auto current = contentOffset();
    const auto minimum = minimumContentOffset();
    const auto maximum = maximumContentOffset();
    const auto size = bounds().size;
    const double scale = pixelScale();
    outsideX = false;
    outsideY = false;
    if (!canScrollHorizontally()) {
        offset.x = current.x;
    }
    if (!canScrollVertically()) {
        offset.y = current.y;
    }
    const auto axis = [&](double value, double low, double high, double range, bool &outside) {
        if (!s.bounces_) {
            return std::clamp(detail::roundToPixel(value, scale), low, std::max(low, high));
        }
        return detail::roundToPixel(
            detail::rubberBandOffsetWithoutDecorationForOffset(
                value, high, low, detail::roundToPixel(range, scale), outside
            ),
            scale
        );
    };
    return {
        axis(offset.x, minimum.x, maximum.x, size.width, outsideX),
        axis(offset.y, minimum.y, maximum.y, size.height, outsideY)
    };
}

double ScrollView::pagingSpringPull() const {
    const double width = std::min(bounds().size.width, 1024.0);
    const double fraction = (width - 320.0) / (1024.0 - 320.0);
    return std::lerp(0.0003, 0.00017, fraction);
}

double ScrollView::pagingFriction() const {
    const double width = std::min(bounds().size.width, 1024.0);
    const double fraction = (width - 320.0) / (1024.0 - 320.0);
    return std::lerp(0.97, 0.977, fraction);
}

ScrollView::PagingRange ScrollView::pagingRange() const {
    const auto inset = adjustedContentInset();
    const auto size = bounds().size;
    const double scale = pixelScale();
    return {
        {detail::roundToPixel(-inset.left_, scale), detail::roundToPixel(-inset.top_, scale)},
        {detail::roundToPixel(inset.right_ + storage_->contentSize_.width, scale) - size.width,
         detail::roundToPixel(inset.bottom_ + storage_->contentSize_.height, scale) - size.height}
    };
}

ipr::Size ScrollView::effectivePageSize() const {
    const auto size = bounds().size;
    const auto &spacing = storage_->interpageSpacing_;
    return {size.width + spacing.width, size.height + spacing.height};
}

void ScrollView::setInterpageSpacing(ipr::Size spacing) {
    storage_->interpageSpacing_ = spacing;
}

void ScrollView::setPagingOrigin(ipr::Point origin) {
    auto &s = *storage_;
    if (origin == s.pagingOrigin_) {
        return;
    }
    s.pagingOrigin_ = origin;
    prepareToPage({});
}

void ScrollView::prepareToPage(ipr::Point velocity) {
    auto &s = *storage_;
    const auto offset = contentOffset();
    const auto pageSize = effectivePageSize();
    const auto range = pagingRange();
    const auto axis = [](double position,
                         double speed,
                         double size,
                         double origin,
                         double minimum,
                         double maximum,
                         double &target,
                         detail::PagingDirection &direction) {
        if (size <= 0 || std::fmod(position - origin, size) == 0) {
            target = position;
            return;
        }
        double index = 0;
        if (speed > 0.3) {
            target = direction == detail::PagingDirection::Increasing ? target + size : position;
            index = std::ceil((target - origin) / size);
        } else if (speed < -0.3) {
            target = direction == detail::PagingDirection::Decreasing ? target - size : position;
            index = std::floor((target - origin) / size);
        } else {
            target = position;
            index = position >= maximum ? std::ceil((target - origin) / size)
                                        : std::floor((target - origin) / size + 0.5);
        }
        target = std::max(std::min(origin + index * size, maximum), minimum);
        if (speed > 0.3) {
            direction = detail::PagingDirection::Increasing;
        } else if (speed < -0.3 || target < position + origin) {
            direction = detail::PagingDirection::Decreasing;
        } else {
            direction = speed != 0 ? detail::PagingDirection::Increasing : detail::PagingDirection::None;
        }
    };
    axis(
        offset.x,
        velocity.x,
        pageSize.width,
        s.pagingOrigin_.x,
        range.minimum_.x,
        range.maximum_.x,
        s.target_.x,
        s.pagingDirectionX_
    );
    axis(
        offset.y,
        velocity.y,
        pageSize.height,
        s.pagingOrigin_.y,
        range.minimum_.y,
        range.maximum_.y,
        s.target_.y,
        s.pagingDirectionY_
    );
}

bool ScrollView::contentOffsetIsAtPagingBoundary(ipr::Point offset) const {
    const auto size = effectivePageSize();
    const auto &origin = storage_->pagingOrigin_;
    constexpr double boundaryTolerance = std::numeric_limits<float>::epsilon();
    return std::abs(std::fmod(offset.x - origin.x, size.width)) <= boundaryTolerance &&
           std::abs(std::fmod(offset.y - origin.y, size.height)) <= boundaryTolerance;
}

void ScrollView::endPanNormal(double timestamp) {
    auto &s = *storage_;
    if (!s.dragging_) {
        return;
    }
    s.tracking_ = false;
    const auto lifetime = shared_from_this();
    const auto offset = contentOffset();
    // The ordinary range with its ends rounded to the pixel, as _endPanNormal: tests it.
    const double scale = pixelScale();
    const auto inset = adjustedContentInset();
    const auto viewport = bounds().size;
    const ipr::Point low{detail::roundToPixel(-inset.left_, scale), detail::roundToPixel(-inset.top_, scale)};
    const ipr::Point high{
        std::max(low.x, detail::roundToPixel(inset.right_ + s.contentSize_.width, scale) - viewport.width),
        std::max(low.y, detail::roundToPixel(inset.bottom_ + s.contentSize_.height, scale) - viewport.height)
    };
    const bool outside = clamp(offset, low, high) != offset;
    // A release handled between 0.8 and 2.4 frames of the screen's maximum rate after the drag last moved
    // the content advances the deceleration by one such frame at once (handlePan: ends the pan with
    // _endPanNormal:YES). Both times are the host's media time, or the events' times without one.
    const double now = mediaTime(timestamp);
    const auto scene = window() ? window()->windowScene() : nullptr;
    const double frameDuration = 1.0 / (scene ? scene->maximumFramesPerSecond() : 60);
    const double sinceUpdate = now - s.lastUpdateTime_;
    const bool advancesAtRelease = sinceUpdate > frameDuration * 0.8 && sinceUpdate < frameDuration * 0.8 * 3;
    // _updateDecelerationLastOffsetScrollViewPoint:: the deceleration starts from here.
    s.lastUpdateOffset_ = offset;
    s.lastUpdateTime_ = now;
    auto &velocity = s.velocity_;
    auto &previous = s.previousVelocity_;
    if (!s.enabled_) {
        velocity = {};
        previous = {};
    }
    if (s.pan_->velocityInView(shared_from_this()).value_or(ipr::Point{}) == ipr::Point{}) {
        velocity = {};
    }
    const double speed = velocity.x * velocity.x + velocity.y * velocity.y;
    bool willDecelerate = true;
    if (outside) {
        s.dragging_ = false;
        s.fastScrollCount_ = 0;
        s.fastScrollMultiplier_ = 1;
    } else if (!s.panUpdated_ || speed < 0.0625) {
        s.dragging_ = false;
        velocity = {};
        previous = {};
        s.fastScrollCount_ = 0;
        s.fastScrollMultiplier_ = 1;
        willDecelerate = s.paging_ && !contentOffsetIsAtPagingBoundary(offset);
    } else if (speed < 0.36) {
        s.fastScrollCount_ = 0;
        s.fastScrollMultiplier_ = 1;
    } else if (!s.paging_) {
        ++s.fastScrollCount_;
        s.fastScrollEndTime_ = timestamp;
    }
    if (s.scrubAxis_ != Axis::Neither) {
        const auto size = bounds().size;
        if (s.scrubAxis_ == Axis::Vertical) {
            velocity = {
                0,
                thrownScrubVelocity(
                    velocity.y, inset.top_ + s.contentSize_.height + inset.bottom_, size.height, scale
                )
            };
        } else {
            velocity = {
                thrownScrubVelocity(
                    velocity.x, inset.left_ + s.contentSize_.width + inset.right_, size.width, scale
                ),
                0
            };
        }
        previous = {};
        if (!outside && velocity == ipr::Point{}) {
            s.dragging_ = false;
            willDecelerate = s.paging_ && !contentOffsetIsAtPagingBoundary(offset);
        }
        s.scrubAxis_ = Axis::Neither;
    }
    if (previous.x != 0 || previous.y != 0) {
        velocity = {previous.x * 0.75 + velocity.x * 0.25, velocity.y * 0.25 + previous.y * 0.75};
    }
    // The deceleration a caught drag held ends with the drag.
    const bool heldDeceleration = s.decelerationPaused_;
    s.decelerationPaused_ = false;
    if (heldDeceleration) {
        s.decelerating_ = false;
    }
    const auto revision = s.revision_;
    const bool decelerates = scrollViewWillEndDragging(willDecelerate);
    if (revision != s.revision_) {
        // A delegate stopped the scroll (which clears isDragging) or ended it otherwise.
        const bool wasDragging = s.dragging_;
        s.dragging_ = false;
        if (wasDragging) {
            notifyObservers([&](ScrollViewDelegate &observer) {
                observer.scrollViewDidEndDragging(*this, false);
            });
        }
        return;
    }
    s.decelerating_ = s.enabled_ && decelerates;
    // _startTimer: starts the deceleration's clock at CACurrentMediaTime as the release is handled, not at
    // the touch's timestamp.
    s.timestamp_ = now;
    notifyObservers([&](ScrollViewDelegate &observer) {
        observer.scrollViewDidEndDragging(*this, s.decelerating_);
    });
    if (revision != s.revision_) {
        return;
    }
    if (!s.decelerating_) {
        s.dragging_ = false;
        if (heldDeceleration) {
            notifyObservers([&](ScrollViewDelegate &observer) {
                observer.scrollViewDidEndDecelerating(*this);
            });
        }
        scheduleScrollIndicatorHiding(indicatorHideDelay, indicatorHideDuration);
        return;
    }
    startTimer(true);
    if (advancesAtRelease && s.decelerating_ && revision == s.revision_) {
        s.timestamp_ = now - frameDuration;
        smoothScrollSync(now);
    }
}

double ScrollView::mediaTime(double eventTime) const {
    // CACurrentMediaTime(), as UIScrollView reads it while it handles an event.
    const auto scene = window() ? window()->windowScene() : nullptr;
    return scene ? scene->currentMediaTime().value_or(eventTime) : eventTime;
}

void ScrollView::startTimer(bool beginsDeceleration) {
    // The deceleration runs on the host's animation updates with the logarithm of each axis's decay, and
    // the delegate hears it begin.
    auto &s = *storage_;
    s.decelerationLnFactor_ = {
        std::log(s.targetsX_ ? s.adjustedRate_.x : s.rate_),
        std::log(s.targetsY_ ? s.adjustedRate_.y : s.rate_)
    };
    setNeedsAnimationUpdate();
    if (beginsDeceleration) {
        notifyObservers([&](ScrollViewDelegate &observer) {
            observer.scrollViewWillBeginDecelerating(*this);
        });
    }
}

bool ScrollView::scrollViewWillEndDragging(bool willDecelerate) {
    auto &s = *storage_;
    const auto minimum = minimumScrollOffset();
    const auto maximum = maximumScrollOffset();
    const auto offset = contentOffset();
    const auto &velocity = s.velocity_;
    s.targetsX_ = false;
    s.targetsY_ = false;
    s.adjustedRate_ = {s.rate_, s.rate_};
    // The proposed target is the page, or the projection of a decelerating release rounded to the pixel,
    // or the offset. The projection is the offset where the velocity decays to 0.01 points per millisecond
    // in its direction (positive for no velocity), scaled by the fast-scroll multiplier.
    const double scale = pixelScale();
    const double multiplier = s.fastScrollMultiplier_;
    const auto project = [&](double position, double speed) {
        const double terminal = speed < 0 ? -0.01 : 0.01;
        return detail::roundToPixel(position - (speed - terminal) / std::log(s.rate_) * multiplier, scale);
    };
    ipr::Point proposed = offset;
    if (s.paging_) {
        proposed = s.target_;
    } else if (willDecelerate) {
        proposed = clamp({project(offset.x, velocity.x), project(offset.y, velocity.y)}, minimum, maximum);
    }
    auto target = proposed;
    const auto revision = s.revision_;
    const ipr::Point reported{velocity.x * 1000, velocity.y * 1000};
    notifyObservers([&](ScrollViewDelegate &observer) {
        observer.scrollViewWillEndDragging(*this, reported, target);
    });
    if (revision != s.revision_) {
        return false;
    }
    if (!finite(target)) {
        target = proposed;
    }
    if (target != proposed) {
        target = {detail::roundToPixel(target.x, scale), detail::roundToPixel(target.y, scale)};
    }
    target = clamp(target, minimum, maximum);
    // After the delegate an axis already at its target stops. When the delegate changed the target, a
    // paging axis takes the page nearest it; any other axis whose target lies in the range decelerates to
    // it: short of the proposed target by a faster decay (at most 0.999), beyond it or behind the release
    // by a new velocity at the normal decay, or at 0.985 when that velocity would be under 0.25 points per
    // millisecond. When both axes decelerate to a target, the one with the faster decay takes the other's,
    // so the content travels nearly straight toward the target. The view decelerates when the target
    // differs from the offset.
    constexpr double epsilon = std::numeric_limits<float>::epsilon();
    const bool unchanged =
        std::abs(target.x - proposed.x) < epsilon && std::abs(target.y - proposed.y) < epsilon;
    const ipr::Point distance{(target.x - offset.x) / multiplier, (target.y - offset.y) / multiplier};
    const ipr::Point terminal{s.velocity_.x < 0 ? -0.01 : 0.01, s.velocity_.y < 0 ? -0.01 : 0.01};
    if (s.paging_) {
        // A paging axis takes the page nearest the target: the paging origin plus a multiple of the
        // effective page size, rounded to the pixel and clamped to the range.
        const auto pageSize = effectivePageSize();
        const auto range = pagingRange();
        const double accuracy = pixelScale();
        const auto nearestPage = [&](double position, double size, double origin, double low, double high) {
            if (size <= 0) {
                return low;
            }
            const double page =
                detail::roundToPixel(origin + std::floor((position - origin) / size + 0.5) * size, accuracy);
            return std::max(std::min(page, high), low);
        };
        const auto selectPage = [&](double current,
                                    double changed,
                                    double size,
                                    double origin,
                                    double low,
                                    double high,
                                    double &speed,
                                    double &pageTarget) {
            if (std::abs(changed - current) / multiplier < epsilon) {
                speed = 0;
                pageTarget = nearestPage(current, size, origin, low, high);
            } else if (!unchanged && changed >= low && changed <= high) {
                pageTarget = nearestPage(changed, size, origin, low, high);
            }
        };
        selectPage(
            offset.x,
            target.x,
            pageSize.width,
            s.pagingOrigin_.x,
            range.minimum_.x,
            range.maximum_.x,
            s.velocity_.x,
            s.target_.x
        );
        selectPage(
            offset.y,
            target.y,
            pageSize.height,
            s.pagingOrigin_.y,
            range.minimum_.y,
            range.maximum_.y,
            s.velocity_.y,
            s.target_.y
        );
        return target != offset;
    }
    s.target_ = target;
    const auto adjust = [&](double original,
                            double changed,
                            double low,
                            double high,
                            double length,
                            double end,
                            double &speed,
                            double &rate) {
        if (std::abs(length) < epsilon) {
            speed = 0;
            return false;
        }
        if (unchanged || changed < low || changed > high) {
            return false;
        }
        if ((speed > 0 || changed >= original) && (speed < 0 || changed <= original)) {
            // Protective lower bound: a decay that underflows would never reach the target.
            rate = std::clamp(std::exp(-(speed - end) / length), 0.001, 0.999);
        } else {
            speed = end - length * std::log(rate);
            if (std::abs(speed) < 0.25) {
                rate = 0.985;
                speed = end - length * std::log(rate);
            }
        }
        return true;
    };
    s.targetsX_ = adjust(
        proposed.x, target.x, minimum.x, maximum.x, distance.x, terminal.x, s.velocity_.x, s.adjustedRate_.x
    );
    s.targetsY_ = adjust(
        proposed.y, target.y, minimum.y, maximum.y, distance.y, terminal.y, s.velocity_.y, s.adjustedRate_.y
    );
    if (s.targetsX_ && s.targetsY_) {
        if (s.adjustedRate_.x < s.adjustedRate_.y) {
            s.velocity_.x = terminal.x - distance.x * std::log(s.adjustedRate_.y);
            s.adjustedRate_.x = s.adjustedRate_.y;
        } else if (s.adjustedRate_.y < s.adjustedRate_.x) {
            s.velocity_.y = terminal.y - distance.y * std::log(s.adjustedRate_.x);
            s.adjustedRate_.y = s.adjustedRate_.x;
        }
    }
    return target != offset;
}

bool ScrollView::advanceAnimations(double timestamp) {
    auto &s = *storage_;
    if (!std::isfinite(timestamp)) {
        return (s.decelerating_ && !s.decelerationPaused_) || s.animating_ || s.hideDelay_.has_value();
    }
    advanceScrollIndicators(timestamp);
    if ((!s.decelerating_ || s.decelerationPaused_) && !s.animating_) {
        return s.hideDelay_.has_value();
    }
    if (!s.timestamp_) {
        s.timestamp_ = timestamp;
        return true;
    }
    if (timestamp <= *s.timestamp_) {
        return true;
    }
    if (!s.animating_) {
        smoothScrollSync(timestamp);
        return s.decelerating_ || s.animating_ || s.hideDelay_.has_value();
    }
    const double elapsed = timestamp - *s.timestamp_;
    s.timestamp_ = timestamp;
    const auto revision = s.revision_;
    s.animationElapsed_ += elapsed;
    const bool toTop = s.scrollingToTop_;
    const double t = toTop ? std::min(1.0, s.animationElapsed_ / smoothDecelerationDuration)
                           : std::clamp(s.animationElapsed_ / s.animationDuration_, 0.0, 1.0);
    const double progress = toTop ? smoothDecelerationProgress(s.animationElapsed_)
                                  : ViewAnimation::progress(AnimationCurve::EaseInOut, t);
    const auto offset = ipr::Point{
        s.animationOrigin_.x + (s.target_.x - s.animationOrigin_.x) * progress,
        s.animationOrigin_.y + (s.target_.y - s.animationOrigin_.y) * progress
    };
    if (t == 1) {
        s.animating_ = false;
    }
    s.skipsStartOffsetAdjustment_ = true;
    applyContentOffset(offset);
    if (revision == s.revision_ && t == 1) {
        // The indicators hide, and a scroll to the top tells scrollViewDidScrollToTop instead.
        if (toTop) {
            s.scrollingToTop_ = false;
            scheduleScrollIndicatorHiding(indicatorHideDelay, indicatorHideDuration);
            if (const auto delegate = s.delegate_.lock()) {
                delegate->scrollViewDidScrollToTop(*this);
            }
        } else if (s.animationForDiscreteScroll_) {
            // A discrete scroll's animation tells the delegate nothing; the indicators hide unless a drag
            // goes on.
            s.animationForDiscreteScroll_ = false;
            if (!s.dragging_ && !s.tracking_) {
                scheduleScrollIndicatorHiding(indicatorHideDelay, indicatorHideDuration);
            }
        } else {
            notifyObservers([&](ScrollViewDelegate &observer) {
                observer.scrollViewDidEndScrollingAnimation(*this);
            });
        }
    }
    return s.animating_ || s.decelerating_ || s.hideDelay_.has_value();
}

void ScrollView::smoothScrollSync(double updateTime) {
    auto &s = *storage_;
    const double timeInterval = (updateTime - *s.timestamp_) * 1000;
    s.timestamp_ = updateTime;
    if (timeInterval < 1) {
        return;
    }
    s.lastUpdateTime_ = updateTime;
    const auto revision = s.revision_;
    const auto minimum = minimumScrollOffset();
    const auto maximum = maximumScrollOffset();
    auto offset = s.lastUpdateOffset_;
    bool finished = false;
    if (s.paging_) {
        const double scale = pixelScale();
        finished = detail::getPagingDecelerationOffset(
            offset,
            timeInterval,
            s.velocity_,
            s.target_,
            s.pagingDirectionX_,
            s.pagingDirectionY_,
            pagingSpringPull(),
            pagingFriction(),
            scale > 0 ? scale : 1
        );
        if (!s.bounces_) {
            offset = clamp(offset, minimum, maximum);
        }
    } else {
        // An axis decelerating to a delegate's target that bounces, or whose offset lies outside the range
        // (after an inset change or a programmatic offset), settles against the target instead of the
        // range's far end: the end on the target's side moves to the target.
        const auto towardTarget = [&](double position, double target, double &low, double &high) {
            if (!(s.horizontalBouncing_ || s.verticalBouncing_) && position >= low && position <= high) {
                return;
            }
            if (position > target) {
                high = std::min(high, target);
            } else if (position < target) {
                low = std::max(low, target);
            }
        };
        const auto decelerate =
            [&](double &position, double &velocity, double low, double high, double factor, double lnFactor) {
                if (s.bounces_) {
                    return detail::getBouncingDecelerationOffset(
                        position,
                        timeInterval,
                        position,
                        low,
                        high,
                        factor,
                        lnFactor,
                        velocity,
                        s.fastScrollCount_,
                        s.fastScrollMultiplier_
                    );
                }
                if (velocity != 0) {
                    detail::getStandardDecelerationOffset(
                        position, timeInterval, low, high, factor, lnFactor, velocity, s.fastScrollMultiplier_
                    );
                }
                return false;
            };
        auto lowX = minimum.x;
        auto highX = maximum.x;
        if (s.targetsX_ && s.bounces_) {
            towardTarget(offset.x, s.target_.x, lowX, highX);
        }
        const bool outsideX = decelerate(
            offset.x,
            s.velocity_.x,
            lowX,
            highX,
            s.targetsX_ ? s.adjustedRate_.x : s.rate_,
            s.decelerationLnFactor_.x
        );
        s.horizontalBouncing_ = s.bounces_ && outsideX;
        auto lowY = minimum.y;
        auto highY = maximum.y;
        if (s.targetsY_ && s.bounces_) {
            towardTarget(offset.y, s.target_.y, lowY, highY);
        }
        const bool outsideY = decelerate(
            offset.y,
            s.velocity_.y,
            lowY,
            highY,
            s.targetsY_ ? s.adjustedRate_.y : s.rate_,
            s.decelerationLnFactor_.y
        );
        s.verticalBouncing_ = s.bounces_ && outsideY;
        if (!outsideX && !outsideY) {
            finished = s.velocity_.x * s.velocity_.x + s.velocity_.y * s.velocity_.y < 0.0001;
            const auto approach = [&](double &position, double &velocity, double target, double other) {
                if ((velocity > 0 && position >= target) || (velocity < 0 && position <= target)) {
                    position = target;
                    velocity = 0;
                    if (std::abs(other) < 0.01) {
                        finished = true;
                    }
                } else if (std::abs(velocity) < 0.01 && position != target) {
                    finished = false;
                    velocity = position < target ? 0.01 : -0.01;
                }
            };
            if (s.targetsX_) {
                approach(offset.x, s.velocity_.x, s.target_.x, s.velocity_.y);
            }
            if (s.targetsY_) {
                approach(offset.y, s.velocity_.y, s.target_.y, s.velocity_.x);
            }
        }
        if (finished) {
            offset = clamp(offset, minimum, maximum);
        }
    }
    // The last step is still part of the deceleration: what follows the offset (the top edge effect's fade)
    // animates; the scroll stops afterwards.
    s.lastUpdateOffset_ = offset;
    // The step's own offset change keeps the deceleration's reference offsets.
    s.skipsStartOffsetAdjustment_ = true;
    applyContentOffset(offset);
    if (finished && revision == s.revision_) {
        stopScrollingNotify(false, false);
        scheduleScrollIndicatorHiding(indicatorHideDelay, indicatorHideDuration);
        notifyObservers([&](ScrollViewDelegate &observer) { observer.scrollViewDidEndDecelerating(*this); });
    }
}

void ScrollView::layoutSubviews() {
    ensurePanGestureRecognizer();
    auto &s = *storage_;
    const bool resized = s.viewportSize_ != bounds().size;
    s.viewportSize_ = bounds().size;
    // The applied edges depend on the bounds size (setBounds: and setFrame: in UIKit).
    updateSystemContentInset();
    updateScrollIndicators();
    updateTopEdgeEffect();
    // A resize clamps the offset into the new range (setBounds: calls _adjustContentOffsetIfNecessary
    // when the size changes); a content size or inset change clamped when it was made. The drag's start
    // offset and the deceleration's reference offsets move only with the offset (setBounds:).
    const bool geometryChanged = resized || s.geometryChanged_;
    s.geometryChanged_ = false;
    if (geometryChanged) {
        adjustContentOffsetIfNecessary();
    }
}

void ScrollView::adjustContentOffsetIfNecessary() {
    applyContentOffset(clamp(contentOffset(), minimumContentOffset(), maximumContentOffset()));
}

ScrollEdgeEffect &ScrollView::topEdgeEffect() {
    auto &s = *storage_;
    if (!s.topEdgeEffect_) {
        s.topEdgeEffect_ = std::unique_ptr<ScrollEdgeEffect>(new ScrollEdgeEffect(*this));
    }
    return *s.topEdgeEffect_;
}

void ScrollView::setTopEdgeBar(std::optional<TopEdgeBar> bar, bool animated) {
    if (storage_->topEdgeBar_ == bar) {
        return;
    }
    storage_->topEdgeBar_ = bar;
    updateTopEdgeEffect(animated);
}

void ScrollView::updateTopEdgeEffect(bool variantAnimated) {
    auto &s = *storage_;
    if (weak_from_this().expired()) {
        return;
    }
    const auto &effect = topEdgeEffect();
    const auto &bar = s.topEdgeBar_;
    const double statusBar = bar ? bar->statusBarInset : safeAreaInsets().top;
    const bool reportsRow = bar && bar->reportsRow;
    const double inset = reportsRow ? std::max(statusBar, bar->barBottom) : statusBar;
    const bool floating = reportsRow && bar->hasFloatingElements && bar->barBottom > statusBar;
    detail::ScrollEdgeEffectConfiguration configuration;
    configuration.statusBarInset = statusBar;
    configuration.effectInset = inset;
    configuration.barHeight = bar ? bar->barHeight : 0;
    switch (effect.style()) {
        case ScrollEdgeEffectStyle::Automatic:
            configuration.variant = floating ? detail::ScrollEdgeEffectVariant::ThinFilm
                                             : detail::ScrollEdgeEffectVariant::StatusBar;
            break;
        case ScrollEdgeEffectStyle::Soft:
            configuration.variant = detail::ScrollEdgeEffectVariant::Soft;
            break;
        case ScrollEdgeEffectStyle::Hard:
            // A thin film where automatic would blur the status bar too; without a bar it blurs evenly.
            configuration.variant = detail::ScrollEdgeEffectVariant::ThinFilm;
            configuration.ramps = reportsRow;
            break;
    }
    if (inset <= 0 && !s.topEdgeEffectView_) {
        return;
    }
    const auto traits = traitCollection();
    configuration.width = bounds().size.width;
    configuration.dark = traits.userInterfaceStyle == UserInterfaceStyle::Dark;
    configuration.displayScale = traits.displayScale > 0 ? traits.displayScale : 1;
    // The tint is the scroll view's background color. A clear background would be captured below the
    // content and replayed (not provided).
    const auto background = backgroundColor().components(traits);
    if (background.alpha > 0) {
        configuration.tint = background;
    }
    if (!s.topEdgeEffectView_) {
        s.topEdgeEffectView_ = std::make_shared<detail::ScrollEdgeEffectView>();
        // Above the content and below the scroll indicators, in viewport coordinates.
        insertPrivateSubview(s.topEdgeEffectView_, 1);
    }
    const auto view = s.topEdgeEffectView_;
    // The view's frame never animates; its layers clip to it.
    View::performWithoutAnimation([&] {
        view->setFrame({0, 0, configuration.width, std::max(0.0, inset + 40)});
    });
    view->configure(configuration, variantAnimated);
    // Content, (0, 0, contentSize), must overlap the inset by more than 1e-4; the hard style always
    // shows. The visibility springs while the content is dragged, decelerates or animates.
    const double top = contentOffset().y;
    const bool underEdge = top + inset > 1e-4 && top < contentSize().height;
    const bool shown =
        !effect.isHidden() && inset > 0 && (effect.style() == ScrollEdgeEffectStyle::Hard || underEdge);
    view->setShown(shown, s.dragging_ || s.decelerating_ || s.animating_);
}

bool ScrollView::isScrollAnimating() const {
    return storage_->animating_;
}

void ScrollView::didMoveToWindow() {
    if (!window()) {
        // A drag in progress ends; a deceleration stops.
        const bool dragging = storage_->tracking_ && storage_->panUpdated_;
        storage_->tracking_ = false;
        storage_->scrubAxis_ = Axis::Neither;
        stopScrollingNotify(true, false);
        if (dragging) {
            notifyObservers([&](ScrollViewDelegate &observer) {
                observer.scrollViewDidEndDragging(*this, false);
            });
        }
    } else {
        ensurePanGestureRecognizer();
        registerAsScrollToTopViewIfPossible();
    }
}

bool ScrollView::scrollsToTop() const {
    return storage_->scrollsToTop_;
}

void ScrollView::setScrollsToTop(bool scrollsToTop) {
    storage_->scrollsToTop_ = scrollsToTop;
    registerAsScrollToTopViewIfPossible();
}

void ScrollView::registerAsScrollToTopViewIfPossible() {
    if (!storage_->scrollsToTop_ || !isUserInteractionEnabled()) {
        return;
    }
    if (const auto window = this->window()) {
        window->registerScrollToTopView(std::static_pointer_cast<ScrollView>(shared_from_this()));
    }
}

ipr::Point ScrollView::contentOffsetForScrollingToTop() const {
    // The top of the scroll range less the revealable content padding, the horizontal offset kept within
    // the range. UiUi has no first page offset (zero here).
    const auto inset = adjustedContentInset();
    const auto size = bounds().size;
    const double pixel = pixelScale() > 0 ? pixelScale() : 1;
    const auto round = [pixel](double value) { return std::round(value * pixel) / pixel; };
    const double minimumX = round(-inset.left_);
    const double maximumX =
        round(inset.right_ + contentSize().width) - std::min(size.width, contentSize().width);
    ipr::Point offset = contentOffset();
    offset.x = std::min(std::max(offset.x, minimumX), maximumX);
    offset.y = round(-inset.top_) - revealableContentPadding().top;
    return offset;
}

bool ScrollView::scrollToTopIfPossible(bool animated) {
    auto &s = *storage_;
    if (!s.scrollsToTop_ || !isUserInteractionEnabled()) {
        return false;
    }
    const auto target = contentOffsetForScrollingToTop();
    if (contentOffset().y == target.y || isTracking()) {
        return false;
    }
    if (const auto delegate = s.delegate_.lock(); delegate && !delegate->scrollViewShouldScrollToTop(*this)) {
        return false;
    }
    const auto lifetime = shared_from_this();
    setContentOffset(target, animated);
    if (animated && s.animating_) {
        s.scrollingToTop_ = true;
        revealScrollIndicators();
    }
    return true;
}

bool ScrollView::scrollToTopFromTouchAtScreenLocation(ipr::Point) {
    return scrollToTopIfPossible(true);
}

} // namespace uiui
